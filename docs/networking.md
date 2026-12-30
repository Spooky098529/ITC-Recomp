# Multiplayer

**Status (2026-12-30): player matches and ranked matches work**, between two copies of the game through
our own server, Linux and Windows (under Wine) included. What was checked of ranked ones and their
leaderboard is in [`networking/ranked.md`](networking/ranked.md). Time attack, private sessions and hits decided by the
server aren't built. What hasn't been tried is in [`known-issues.md`](known-issues.md), "Multiplayer".

Two players battle over the internet as the original did over Xbox Live. The game's networking is
native C++ in `itc_recomp/src/multiplayer/`, and a server of ours stands in for Live's matchmaking and
runs the matches, doing only what the game needs. Two settings in `itc.toml`: the server's address and
port, and the player's name, which lobbies show.

| For | Read |
|---|---|
| Playing, and running a server | [`multiplayer.md`](multiplayer.md) |
| The settings | [`config.md`](config.md), "Multiplayer" |
| How ours works: files, limits, the server's rules | [`networking/our-netcode.md`](networking/our-netcode.md) |
| Ranked matches and the leaderboard | [`networking/ranked.md`](networking/ranked.md) |
| Testing it on one PC | [`testing.md`](testing.md), "Multiplayer on one PC" |
| The original's functions behind it | [`functions/multiplayer.md`](functions/multiplayer.md) |

## The map of the original

| File | What |
|---|---|
| [`networking/transport.md`](networking/transport.md) | Sockets, the session state word, player records, timeouts, all 27 packets with layouts |
| [`networking/live-services.md`](networking/live-services.md) | Every Live call, matchmaking's fields and filters, stats, what a master server must answer |
| [`networking/menu-and-lobby.md`](networking/menu-and-lobby.md) | The battle's menu, search, session creation, lobby and dialogs; the time attack's screens |
| [`networking/car-select-and-results.md`](networking/car-select-and-results.md) | Car select, results and points, names, the car's bytes |
| [`networking/in-race.md`](networking/in-race.md) | A battle's set-up, start, car sync, results and disconnects; where ours differs |

They describe the original, read from its code before ours was written. Each has a table of its
functions, with where each one's work is done now. The rows in `docs/functions/` keep the exact status.

### How a battle works

1. Mode select, car select (screen 1), the battle's menu (screen 6): ranked or player match, then
   quick match, custom match or create session.
2. The host's session is advertised on Live. The guest searches (10 results at most; quick match
   offers the first alone) and joins by asking the host directly. The host accepts or refuses.
3. The lobby (screen 7): the two exchange cars, course and rules. The guest says ready; the host
   starts. There is no countdown and no kick.
4. The race: `2 x wins needed + 3` rounds at most, an SP battle. Each game simulates both cars and
   owns its own. 30 times a second it sends that car's state, and the other game snaps its copy to it.
5. Results (screen 9), then back to the lobby (player match) or out (ranked).

Always **one host and one guest, connected directly**. Live carries no game data. The host leaving
ends the session. Nothing in this code is System Link's, whatever older docs and comments say.

### Where the parts disagree

Checked against the code:

- **The battle's leaderboard is view 18 (0x12)** (`0x821495E8` writes it as a constant), not view 1.
- **Property `0x10000002` is the player's region**, not a car maker or a car id. Its source
  `0x826C7288` and the player record's +0x13C both hold the profile's gamercard region (`CopyRegion`,
  `itc_recomp/src/hooks/network.cpp`). `0x8225FFC8`
  (still called `Leaderboard::CarLogo` in the code) turns it into one of 25 flags, or a globe. With no
  Xbox profile, the `player_flag` setting gives it (`itc_recomp/src/multiplayer/player_flags.h`). The ranking's third column is the same number.
- **The player record's +0x15C is battles and +0x16C wins** (`0x822601F0` fills them from the
  ranking's columns 2 and 1).
- **Packet 12's two ids are the machine id (+3) and the XUID (+11)**: +11 is read from
  `0x826C7700`, the user table's XUIDs.
- **Packet 23's last four bytes are the course position** where the next round starts.

### Not known

- Who set session states 2, 4, 7, 0xB and 0x100E, and what entered the session object's state 12.
- What marked a car part as missing, so whether a lost one was ever asked for again.
- What the race data's +670412 is: with it set and the player not ahead, the original earned no points
  and its results showed a third mark. Probably "the match was cut short".
- The time zones' order in the time attack, and what error 0x80159002 there means.

Settled since: the ranked search's choices are any, close, higher and lower, in that order (the option
texts); the sign-in watch's reasons 5 and 6 tell the player that the opponent disconnected or stopped
responding ([`networking/in-race.md`](networking/in-race.md)); and how the opponent's car looks is
measured below.

## What the original can't give us

Why ours isn't a port of it:

| Original | Trouble |
|---|---|
| UDP port 1000 and TCP port 1006 on the host | Home routers block both; two copies on one PC clash |
| Players told apart by IP address | Fails for two players behind one router |
| Join, ranked start and car parts sent once by UDP | One lost packet stalls the lobby |
| Any short send drops the player | A full buffer ends the match |
| Encryption left to the Xbox | Anyone could send packets |
| Clocks matched once, at the start | They drift when one game runs slow |
| The opponent snapped to each update, no velocity sent | Judder above 30 fps; the car always lags behind |
| The result's timeout counts drawn frames | 30 s becomes about 6 s at 144 fps |
| Received data copied straight into the car | A bad packet can crash the game |

We don't talk to real consoles, so the wire format is ours to change.

## The design

**A dedicated server runs the match; each game simulates its cars.** Players connect only to the
server, never to each other: no port forwarding, no host's advantage, no addresses shown to the
opponent. Not chosen: peer to peer (routers, and the host settles everything); a server that
simulates the race (it needs the course's data, and a player's own steering would have to be
corrected); rollback or lockstep (steps vary in length with `--delta_time`).

| Decides | What |
|---|---|
| The server | Matchmaking, the lobby, the race clock, the start, round results, ranked points. Later: hits between cars |
| Each game | Its own car's driving, its contact with the road and walls, and for now its hits and its SP |

The game's code still has a host and a guest: the host is the player who made the session, and
racer 0 on both sides. It has no say over the guest.

### Connection

- One UDP socket a game, to the server. Nothing is sent to the opponent's address.
- Car updates are unreliable: a late or repeated one is dropped. Everything else (lobby, cars'
  data, start, hits, results) is numbered and resent until it arrives, and split when long.
- Packets are encrypted with keys made for each connection, so strangers can't read or forge them.
  The player's identity is checked; the server's isn't.
- Everything received is checked before use: sizes, car ids, part indexes, numbers that aren't
  finite.
- Timeouts count real time, never ticks or frames.
- An empty reliable message logs out. A player silent for 10 s is dropped.
- A player whose address changes is followed after a packet that decrypts. Until the new address is
  proven, it gets no more bytes than it sent.

### The race

- **Clock.** Pings through the whole match keep both games on the server's race clock. The server
  names the moment the countdown starts.
- **Car updates**, 30 a second in real time at any frame rate: a number, the race time, input,
  position (of the center of mass), orientation, velocity and rotation speed. The input carries the
  gear and nitrous too.
- **The opponent's car is predicted to the present.** It runs the game's physics on its last input.
  Each update is moved forward to now and compared with it: small errors are blended out over about
  100 ms, large ones snap.
- **Silence.** After about 250 ms without an update the car coasts; after about 10 s the match ends
  with no result.

The numbers are named constants in `race/car_sync_path.h`, to be tuned. How far the copy is off, against
the original's way, on a made-up drive at 60 fps with delay, jitter and loss (the unit test
`test_car_sync.cpp` prints the numbers; redraw the chart when the constants change):

![Multiplayer's car sync against the original's](images/multiplayer-car-sync.svg)

- **SP** comes with the updates: each game reckons its own car's only, the opponent's is what its owner
  last said. So a gap or a hit never drains the other's car here.

### Hits between cars

**Today each game decides the hits on its own car** (step 1 below), so the two can see a hit differently.
The rest of this part is the plan for step 2. Its message, `Hit`, has a number and a layout but nobody
sends it.

Both players must end up with the same hit. The server lines both cars up at the same race time and
runs the game's own box against box code (`src/collision/`, which the unit tests already run without
the game or its data) with the cars' boxes, masses and inertia, sent before the race. It sends both
games one result: the push and spin on each car, the SP lost, the time.

A game reacts to a hit at once with its own answer, then settles into the server's; a hit the server
doesn't find is undone. The screens can differ for about a round trip, never in the outcome.

Built in two steps:

1. Built: each game decides hits on its own car, and the server passes updates on.
2. Not begun: the server decides. Cars leaning on each other are the hard case (a stream of small contacts):
   tested with fake lag against step 1. If it feels bad, light rubbing stays with each game.

### Testing

- Fake delay, jitter and loss: `--multiplayer_fake_delay`, `_jitter` and `_loss` in the game, and
  `--fake_*` in the server and the fake player.
- `itc_recomp/tools/server_tests.sh`: the server, the connection and the game's session, without the
  game. The car sync, the received car's check, the start's timing and the results' rules are among the
  unit tests ([`unit-tests.md`](unit-tests.md)).
- `itc-fake-player`, an opponent without a game, and two copies of the game on one PC
  ([`testing.md`](testing.md)).

## The server

One small program, native C++, no game data. It's for Linux only, by decision: on Windows it runs in WSL.
Anyone can run one; players choose it by address. A
match costs it roughly 160 kbit/s in all (measured with 200 matches). When it stops, its races end. Reported positions
are trusted within limits: impossible ones are refused.

| Request | Answer |
|---|---|
| Log in: name, version, key | A player id |
| Create, update, leave a match | Its id. A player who goes silent is dropped |
| Search: ranked or not, course, wins needed, other cars | Up to 10 open matches, each with all of a listing's fields |
| Join a match | Accepted, full or gone; the other player is told |
| Lobby: car, course, rules, ready, start | Checked and passed on |
| Race: loaded, updates with SP, the round as seen | The start time, the opponent's updates, the round's result |
| Read the leaderboard | Up to 100 rows |

A listing's fields: host's name and id, region, course, wins needed, other cars, points, wins,
battles. The game reads past the end when one is missing, so every result carries them all. Full,
private and racing matches aren't listed.

The game answers for itself, with fixed values (`live_answers.cpp`): signed in to Live once the server
knows the player, privileges granted, session create, modify, start and end done at once, everyone's
skill a beginner's, nobody muted. Dropped: voice, invites, friends, gamer cards, player reviews,
presence, arbitration. A failed leaderboard read stopped the original's search; an empty one didn't.

The owner of a server can ban players, by key and by IP address
([`multiplayer.md`](multiplayer.md)). A banned player's packets aren't answered.

Its data folder has `names.txt` (each name with its owner's public key; deleting a line while the server
is stopped frees the name; 50,000 at most), `bans.txt` and `ranks.db` (with the newest matches in
`ranks.db-wal` while it runs). A damaged file stops the server from starting, and is left alone.

## Players' identity

The first time a player goes online the game makes a random secret key and saves it in
`multiplayer.key`, beside `itc.toml`. The server sees only its public half, and each connection
signs a fresh challenge with it, so the secret is never sent. The player's id is made from the
public half. Nothing about the PC is sent.

- A name belongs to the first key that used it on a server. A key keeps its last 3 names.
- Copying the file moves the identity to another PC. Losing it loses the identity.
- Nothing stops someone from making a second one. That's accepted.

## Decided

| Question | Answer |
|---|---|
| Ranked matches | The server keeps the points and the leaderboard. No rematch after one. All of it: [`networking/ranked.md`](networking/ranked.md) |
| Points | From ranked matches only, as in the original. (The first version gave them for player matches, kept by the game itself) |
| Time attack boards | Later: the server would have only the player's word for a lap |
| Search | As the original asks for it: an exact course, wins needed and other cars, or any. A search for one course doesn't find a host set to random. The original's own rule ran on Microsoft's servers and can't be seen |
| Mods | With any mod loaded, the Multiplayer item is grayed out |
| Private sessions | The item stays, grayed out, until there's a way to join one |
| Xbox Live in pictures | The words "XBOX LIVE" drawn into images (the mode select's and the battle menu's banners) stay for now. The mode select's are in asset 22581, an XMD holding an XPR of 46 textures |
| "TrueSkill" | Microsoft's name: texts say "Leaderboard" |
| Voice, friends, invites, gamer cards | Left out, and their items grayed out or hidden |
| The server's system | Linux only. The game's side builds for Windows too (XP and Vista included) and ARM Linux |
| Banned players | By key and IP address. They aren't told |

## Code

| Path | What |
|---|---|
| `itc_recomp/src/multiplayer/net/` | What the game and the server share: the messages, the connection, encryption, the clock, the ranked points. No game code |
| `itc_recomp/src/multiplayer/` | The game's side |
| `itc_recomp/server/` | The server, `itc-server`, and the fake player, `itc-fake-player`, built on their own |

File by file: [`networking/our-netcode.md`](networking/our-netcode.md).
