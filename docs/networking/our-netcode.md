# Our multiplayer: the files and the rules

What the game and the server do between them, with the limits they hold each other to. What it's for
and what was decided: [`../networking.md`](../networking.md). Ranked matches:
[`ranked.md`](ranked.md). The numbers are constants in the files named; the code wins where they
differ.

## The files

### Shared: `itc_recomp/src/multiplayer/net/`

No game code, so the server and the tests build it too.

| File | What |
|---|---|
| `messages.h` | Every message and its fields. Reading checks lengths, ranges and that floats are finite |
| `handshake.*` | Opening a connection; `kProtocolVersion` (2). Goes up with any change on the wire |
| `link.*` | An open connection: numbered, encrypted packets, resent when they must arrive |
| `crypto.*` | Players' keys and the encryption, over Monocypher |
| `clock.h` | The server's clock as a game sees it, from its pings. Never runs backward |
| `ranking.h` | A ranked match's points |
| `bytes.h`, `socket.*`, `bad_network.h` | Reading and writing bytes, the UDP socket, the made-up bad connection |

### The game's side: `itc_recomp/src/multiplayer/`

| File | What |
|---|---|
| `available.cpp` | Whether the Multiplayer item can be chosen, and the two settings |
| `client.*`, `connection.*` | The connection to the server: address, log-in, pings, messages. A thread of its own receives |
| `session_core.*` | The battle's session without the game: what was asked, what was answered |
| `session.*` | The same as the game sees it: writes the original's own globals (state word `0x826C6AA8`, players, rules, search results) |
| `session_calls.h`, `live_answers.*` | What the original's code still asks its network manager and Xbox Live |
| `car_data.*`, `car_check.*` | The car sent and received (the garage car's first 1,884 bytes). Every id, index and number of a received one is checked: the game doesn't |
| `texts.*` | Our words for the texts that name Microsoft's services |
| `screens/battle_menu*`, `dialogs.cpp` | The battle's menu (screen 6) and its dialogs |
| `screens/search.cpp`, `lobby*` | Search, create and the lobby (screen 7) |
| `screens/car_select*` | The parts of car select (screen 1) that choose the car |
| `screens/leaderboard*` | The leaderboard (screen 8) |
| `race/start*` | The race's set-up, each round's start, retiring, the opponent or server gone |
| `race/car_sync*` | The two cars kept together, in place of the original's `sub_821743A8` |
| `race/results*` | Each round reported and settled, and the results (screen 9) |

### The server: `itc_recomp/server/`

| File | What |
|---|---|
| `src/server.*` | Connections, log-ins, limits on packets |
| `src/matches.*` | Matches: create, search, join, the lobby |
| `src/race.*` | One race: loading, starts, updates, results |
| `src/names.*`, `src/bans.*`, `src/ranks.*` | Who owns a name, who's banned, the leaderboard |
| `src/commands.*`, `src/main.cpp` | The owner's commands, the options, the main loop |
| `fake_player/` | `itc-fake-player`: an opponent without a game ([`../testing.md`](../testing.md)) |
| `tests/` | [`../unit-tests.md`](../unit-tests.md) |

## The connection

Opening one takes two round trips. The server keeps nothing for a caller until a cookie shows it
receives at its address, and never answers with more bytes than it got, so it can't be turned on
someone else. The log-in signs that exchange with the player's key.

| What | Limit |
|---|---|
| A packet | 1,200 bytes |
| An unreliable message | 1,000 bytes |
| A reliable one | 16 parts of 1,000 bytes |
| Looking up the address | 15 s |
| The server's answer | 8 s |
| Silence, on both sides | 10 s |
| Hello, until answered | every 0.5 s |
| Ping | every 1 s; every 0.25 s in a race, and until the first 8 are answered |

What the server takes from one player before it drops packets or closes the connection
(`server.cpp`), as a rate and what may come at once:

| What | A second | At once |
|---|---|---|
| Packets | 300 | 600 |
| Packets before logging in | 5 | 30 |
| Messages, by cost: car updates and the like 1, others 5 | 200 | 600 |
| New connections from one address | 0.2 | 20 |
| New connections in all | 200 | 400 |
| Requests in the menus and lobby (`matches.cpp`) | 10 | 40 |

A game sends about 100 packets a second in a race.

## The lobby's rules

- **The host keeps the match.** `OpponentLeft` tells a guest that the match is over, and a host only
  that the guest is gone, whatever the reason.
- After a player match's race the match is hidden from searches until the host sends `BackToLobby`. Every way out of
  a race must reach `BackToLobby` or `LeaveSession`.
- The car goes before `Ready`: on entering the lobby, and after each change.
- New rules, or a new car on either side, make the guest not ready. The guest's game answers them with
  `Ready` 0 unless the player presses it again: a ready that crossed them would count for rules the
  player hasn't seen.
- `Start` with a guest who isn't ready is answered with `Ready` 0. With a car missing it's only
  logged. The host's game waits 5 s for a start.
- After a ranked race the match is over ([`ranked.md`](ranked.md)).
- The name in `CreateMatch` and `Join` must be a good one, or the connection closes. The server puts in
  the name the player logged in with.

## The race's rules

- **Rounds count from 0**, in every message.
- A round's `RoundStart` comes when both have loaded, and names a moment 1 s ahead. The countdown is
  4 s from then. A game that waits 110 s for it gives up.
- Loading a round may take 90 s, the results screen before it included. If it never ends, both get
  `OpponentLeft` with "server" as the reason: the guest is out, the host keeps the match. A ranked race
  that had started is different: [`ranked.md`](ranked.md).
- `Loaded` or `RoundReport` for a round that can't be yet, or a report before the round's start (0.5 s
  is allowed), closes the connection. Late ones are ignored.
- **Car updates** pass only between `RoundStart` and `RoundResult`, the countdown included. A game keeps
  sending after its own report.

An update is dropped, and the first one in a race logged, when:

| What | Limit |
|---|---|
| Its time | over 2 s behind the server's clock, over 0.5 s ahead, or before the last one's |
| Speed | over 250 m/s |
| Rotation | over 100 rad/s |
| Place | over 50 km from the map's origin on an axis |
| A jump | over 100 m more than 250 m/s explains |
| Orientation's length | not 0.9 to 1.1 |
| SP | more than the round's last |
| How many | over 60 a second (60 at once) |

**Who won a round.** The server waits 3 s for the second report, then settles it (`Race::Decide`):

1. One car at 0 SP by its owner's word: the other wins.
2. Both at 0: a draw, unless both reports name the same winner.
3. Neither at 0: what the two agree on. If they don't, the car with more SP; the same SP is a draw.
4. Only one report: it's taken as it is.

The original took the host's word. A game waits 30 s for the result.

The race ends when one has the wins needed, or after 2 x wins needed + 3 rounds.

A battle can't be paused: Start opens the menu (go on, or retire) over the running race. Retiring
sets the own SP to 0. The original's battle ignored Start.

## The opponent's car

![How far off the opponent's car is, by lag, ours and the original's](../images/multiplayer-car-sync.svg)

From `itc_recomp/unit_tests/test_car_sync.cpp`.

`race/car_sync_path.h`, plain math that the unit tests run:

| Constant | Value |
|---|---|
| Position's error blended out over | 0.045 s |
| Velocity's | 0.030 s |
| Placed anew when off by | 4 m, or 0.8 rad |
| Coasts after no update for | 250 ms |
| An update moved forward at most | 500 ms |
| Acceleration read from updates | at most 120 ms apart, at most 25 m/s² |
| After a hit, corrections wait until it settles | 50 ms, at most 350 ms |
| The frame's clock against the server's | at most 15 ms off |

At each round's end the log has how it went (`car sync: race 1 round 0: ...`): updates received and
refused, how far the car was off on average and at most, and how often it was placed anew.

## What's left of the original's code

The screens' transitions, panels and movies are lifted code (`src/lifted/`) around ours. Some lifted
functions have a body written by hand that asks ours, in batches 007, 013, 036, 037, 038 and 041:
**don't run `lift.py` on those again**, or the changes are lost. By address:

- The network manager's: `0x82148B60`, `0x82148FD8`, `0x821492B8`, `0x821495E8`, `0x8214AC68`,
  `0x8214AFE8`, `0x8214B330`, `0x8214D7A0`, `0x8214E778`, `0x8214E850`, `0x8214E908`, `0x8214E9C8`,
  `0x8214EB28`, `0x8214ED30`, `0x8214F938`, `0x8214FA20`, `0x8214FF78`.
- Others: `0x82260800` (leave the session), `0x822601F0` (the own row), `0x822952C8`, `0x822952D0`,
  `0x822952D8`, `0x82576EE0`. In `0x82290D48` one text is ours (string 7524 speaks of Xbox Live).
  `0x82263840` and `0x82263E20` have edits for the results.

Could go later: `RequestSessionState`, `ModifySession`, `JoinSession`, `LeaveSession` and `ReadSkill` in
`live_answers`, once the lifted wrappers that call them (`0x8214ED30`, `0x8214E778`, `0x8214E850`,
`0x8214E908`, `0x8214E9C8`, `0x8214EB28`, `0x821492B8`) and their own dead callers (`0x8214A618`,
`0x8214B870`, `0x8214B260`, `0x8214D560`) are removed. `0x82148D00` and `0x8214B0A8` have no callers
left.

No reachable screen of the original's reads the leaderboard any more: the menu and the leaderboard screen
ask the session. `live::ReadBoard`, `ReadOwnRow` and `TakeOwnRow` are left for `0x8209E860` and
`0x8209E9A8` (an accepted invite, which can't come) and for state 0xB. A fixed answer would do.
