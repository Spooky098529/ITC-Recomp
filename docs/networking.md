# Multiplayer

**Status (2026-12-29): the original is mapped; nothing is built.** The netcode below is a draft to
plan from, not a decision.

The goal: two players battle over the internet as the original did over Xbox Live. The game's
networking becomes native C++ in `itc_recomp/src/multiplayer/`, and a small master server of ours
stands in for Live's matchmaking, doing only what the game needs. Two settings in `itc.toml`: the
master server's address and port, and the player's name, which lobbies show.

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

## Netcode (draft, to be planned)

**Kept from the original:** the lobby, ready, start, round results and leaving, as messages with
the same meaning. Each side owns its car and SP; the host owns the rounds' results.

**Connection.** One UDP socket a game, for the master server and the opponent both: a router's
opening made by talking to the server is then the one the opponent comes in by. The server
introduces the two, both try each other's public and local addresses, and if neither gets through
the server relays. Unreliable messages for cars, reliable ones (numbered, resent, split when long)
for everything else. A secret from the server tags each packet, so strangers can't inject any; it
isn't encryption.

**Clock.** Pings through the whole match keep a shared race clock. The host names the moment the
countdown starts, so both start together. Timeouts count real time.

**Car updates.** At a fixed rate in real time, whatever the frame rate: a number, the shared time,
input, SP, position, orientation, and new: velocity and rotation speed.

**The opponent's car.** Each step, the newest update is moved forward to the present, and the car
is steered toward it, snapping only when far off.

**Contact.** Each game decides a hit's effect on its own car.

Open: how far to predict, how to correct, and what happens in a hit. See the plan when it's agreed.

## The master server (draft)

| Request | Answer |
|---|---|
| Hello: name, version | A player id, a secret, the address the server sees |
| Host, update, remove a match | Its id. A match whose host goes silent is dropped |
| Search: type, course, wins needed, other cars | Up to 10 open matches, each with all of a listing's fields |
| Join a match | Both players get each other's addresses and the match's secret |
| Relay | Packets passed on between the two, unread |

A listing's fields: host's name and id, car maker, course, wins needed, other cars, points, wins,
battles. The game reads past the end when one is missing, so every result carries them all, and the
game checks what it receives. Full, private and racing matches aren't listed.

The game answers for itself, with fixed values: sign-in (Live), privileges, session create, modify,
start and end, arbitration, skill, mute lists, and an empty leaderboard (a failed read stops the
search; an empty one doesn't). Dropped: voice, invites, friends, gamer cards, presence.

## Decisions to make

| Question | Leaning |
|---|---|
| Ranked matches and time attack boards | Later: a name in a file proves nothing about who is playing |
| Does a search for one course find a host set to any? | Yes, few players will be online |
| Mods | Only players with the same ones meet |
| Private sessions | Hidden at first: joining one took an invite |
