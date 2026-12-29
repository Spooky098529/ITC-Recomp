# Multiplayer

**Status (2026-12-29): the original is mapped and the design written; nothing is built.**

The goal: two players battle over the internet as the original did over Xbox Live. The game's
networking becomes native C++ in `itc_recomp/src/multiplayer/`, and a server of ours stands in for
Live's matchmaking and runs the matches, doing only what the game needs. Two settings in `itc.toml`:
the server's address and port, and the player's name, which lobbies show.

## The map of the original

| File | What |
|---|---|
| [`networking/transport.md`](networking/transport.md) | Sockets, the session state word, player records, timeouts, all 27 packets with layouts |
| [`networking/live-services.md`](networking/live-services.md) | Every Live call, matchmaking's fields and filters, stats, what a master server must answer |
| [`networking/menu-and-lobby.md`](networking/menu-and-lobby.md) | The battle's menu, search, session creation, lobby and dialogs; the time attack's screens |
| [`networking/car-select-and-results.md`](networking/car-select-and-results.md) | Car select, results and points, names, the car's bytes |
| [`networking/in-race.md`](networking/in-race.md) | A battle's set-up, start, car sync, results and disconnects; what today's port leaves out |

Each has a table of its functions. The rows in `docs/functions/` keep the status of each.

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
- **Property `0x10000002` picks the car maker's logo** (`0x8226B940` hands it to
  `Leaderboard::CarLogo`), and so does the ranking's third column. It isn't a region or a car id.
  Where its value comes from (`0x826C7288`, the player record's +0x13C) still needs checking.
- **The player record's +0x15C is battles and +0x16C wins** (`0x822601F0` fills them from the
  ranking's columns 2 and 1).
- **Packet 12's two ids are the machine id (+3) and the XUID (+11)**: +11 is read from
  `0x826C7700`, the user table's XUIDs.
- **Packet 23's last four bytes are the course position** where the next round starts.

### Not known

- Who sets session states 2, 4, 7, 0xB and 0x100E, and what enters the session object's state 12.
- What marks a car part as missing, so whether a lost one was ever asked for again.
- Which of the ranked search's "higher" and "lower" is query 2 and which is 3.
- What each sign-in watch reason tells the player.
- How the game looks when the opponent's car is moved between ticks: to be seen in play.

## What the original can't give us

| Original | Trouble today |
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
| The server | Matchmaking, the lobby, the race clock, the start, hits between cars, SP, round results |
| Each game | Its own car's driving, and its contact with the road and walls |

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

The numbers are starting points to tune.

### Hits between cars

Both players must end up with the same hit. The server lines both cars up at the same race time and
runs the game's own box against box code (`src/collision/`, which the unit tests already run without
the game or its data) with the cars' boxes, masses and inertia, sent before the race. It sends both
games one result: the push and spin on each car, the SP lost, the time.

A game reacts to a hit at once with its own answer, then settles into the server's; a hit the server
doesn't find is undone. The screens can differ for about a round trip, never in the outcome.

Built in two steps:

1. Each game decides hits on its own car, and the server passes updates on. Playable early.
2. The server decides. Cars leaning on each other are the hard case (a stream of small contacts):
   tested with fake lag against step 1. If it feels bad, light rubbing stays with each game.

### Testing

- Settings for fake delay, jitter and loss.
- A test that plays a recorded drive through them and measures how far the predicted car is off.
- The server's hits against the unit tests' cars.

## The server

One small program for Linux, native C++, no game data. Anyone can run one; players choose it by address. A
match costs it roughly 160 kbit/s in all (measured with 200 matches). When it stops, its races end. Reported positions
are trusted within limits: impossible ones are refused.

| Request | Answer |
|---|---|
| Log in: name, version, key | A player id |
| Create, update, leave a match | Its id. A player who goes silent is dropped |
| Search: type, course, wins needed, other cars | Up to 10 open matches, each with all of a listing's fields |
| Join a match | Accepted, full or gone; the other player is told |
| Lobby: car, course, rules, ready, start | Checked and passed on |
| Race: loaded, updates, hits, SP | The start time, the opponent's updates, hits, the round's result |

A listing's fields: host's name and id, car maker, course, wins needed, other cars, points, wins,
battles. The game reads past the end when one is missing, so every result carries them all. Full,
private and racing matches aren't listed.

The game answers for itself, with fixed values: sign-in (Live), privileges, session create, modify,
start and end, arbitration, skill, mute lists, and an empty leaderboard (a failed read stops the
search; an empty one doesn't). Dropped: voice, invites, friends, gamer cards, presence.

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
| Ranked matches | After normal battles work. The key is there from the start |
| Time attack boards | Later: the server would have only the player's word for a lap |
| Search | As the original asks for it: an exact course, wins needed and other cars, or any. A search for one course doesn't find a host set to random. The original's own rule ran on Microsoft's servers and can't be seen |
| Mods | With any mod loaded, the Multiplayer item is grayed out |
| Private sessions | The item stays, grayed out, until there's a way to join one |

## Code

| Path | What |
|---|---|
| `itc_recomp/src/multiplayer/net/` | What the game and the server share: the messages, the connection, encryption, the clock. No game code |
| `itc_recomp/src/multiplayer/` | The game's side |
| `itc_recomp/server/` | The server, `itc-server`, built on its own |
