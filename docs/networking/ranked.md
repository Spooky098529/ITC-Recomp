# Ranked matches and the leaderboard

How ranked matches work here, and what was decided. The original's side is in
[`car-select-and-results.md`](car-select-and-results.md) (points, results, the ranking's rows) and
[`live-services.md`](live-services.md) (Live's stats). The rest of multiplayer:
[`../networking.md`](../networking.md).

**Status (2026-12-30): built, and works between two copies of the game.** What was checked is in "What's built"
at the end.

## What was decided

- **Ranked Match works from the battle menu**, beside Player Match. The two never find each other.
- **Points come only from ranked matches.** The original did the same.
- **The server computes and keeps them.** The game shows what it's told, and keeps no record of its
  own: the earlier local `multiplayer_record.txt` goes away. Everyone starts at zero.
- **Points never go down**, but for the owner's `undo`.
- **After a ranked race the match is over**: no rematch, as in the original.
- **Banned players are hidden** from the leaderboard, and nobody's rank counts them.
- **It's called "Leaderboard".** "TrueSkill Ranking" is Microsoft's name: it's replaced wherever it's
  a text. Words drawn into pictures stay as they are.
- **No more is done against cheating** than what's here: the server settles each round from both
  sides' reports, and a player is a key ([`../networking.md`](../networking.md), "Players'
  identity"). Two friends can still lose to each other on purpose. That's accepted.

## Points

`net/ranking.h` has the formula, the original's `sub_821059D0`, in whole numbers:

    base   = rounds won x 100, + 300 for winning the match
    points = base x rank rate x SP rate / 10000

| Own points less the opponent's | Rank rate, % |
|---|---|
| -10,000 or less | 200 |
| -5,000 or less | 150 |
| -3,000 or less | 130 |
| -1,000 or less | 110 |
| less than 1,000 | 100 |
| less than 3,000 | 95 |
| less than 5,000 | 90 |
| less than 10,000 | 80 |
| 10,000 or more | 70 |

| Average SP left over the rounds, % of 12,000 | SP rate, % |
|---|---|
| exactly 100 | 150 |
| 80 or more | 130 |
| 60 or more | 110 |
| less | 100 |

- The points compared are both players' totals before this match.
- 12,000 is the SP of other battles; this one starts with 18,000. So a round won unhurt counts as
  150%, and only exactly 100% earns the highest rate. The original has it so, and it's kept.
- A race with no finished rounds earns 0 by the formula. A win by the opponent leaving is the
  exception, below.
- The screens have room for 9,999,999 points and 9,999 battles (`kMostPoints`, `kMostBattles`).
- **Average points** is points / battles, 0 with no battles.

## Which matches count

The line is the race's first `RoundStart`, the moment the server names the first countdown.

| What happens | What counts |
|---|---|
| The race is driven to its end | A battle each, the winner's win, points for both by the formula |
| The most rounds are driven (2 x wins needed + 3) | Whoever won more rounds wins. With as many each it's a draw: a battle each, points for the rounds each won, no win |
| One leaves, loses the connection, is banned, or logs in elsewhere with the same key after the line | A loss for them: a battle and 0 points. The other gets a battle, the win, and what they'd have earned |
| In a later round one never finishes loading, and the other did | The one who didn't has left: as above |
| One leaves before the line | Nothing |
| Neither finishes loading, or the server stops | Nothing |
| Both go silent within 3 s of each other (`kUnheard`, `server.h`) | Nothing: they were probably lost at once, by the server's own connection. Someone the server still hears is never lost together |
| Both go silent, the second more than 3 s after the first | A loss for the first, as if only they had left |
| One leaves or logs out when the other has been silent for 3 s or more | A loss for the silent one. A ban or a login elsewhere stays that player's own loss |

A round only one of them has reported when someone leaves is settled first, from that report. If it
decides the match, the match is finished and nobody left it. A report nobody contradicts is believed.

What the one who stayed would have earned: their rounds so far plus the 300 for the match, with the
average SP over the finished rounds. With none finished the SP rate is 100%.

## Searching by level

The ranked search compares the host's average points with the searcher's (`net::Level`):

| Choice | Finds hosts with an average |
|---|---|
| Any | of anything |
| Close | from 0.8 to 1.2 times the searcher's. A searcher with 0 finds those with 0 to 100 |
| Higher | at least the searcher's |
| Lower | at most the searcher's |

The other criteria (course, wins needed, other cars) work as in a player match.

## The messages

All in `itc_recomp/src/multiplayer/net/messages.h`, protocol version 2 (`net/handshake.h`). A game
and a server with different versions don't talk: both are updated together.

| Message | To | What |
|---|---|---|
| `Rules.ranked` | both | A match is made ranked or not, and stays so: `ChangeRules` can't change it |
| `Search.ranked`, `Search.level` | server | |
| `Player.record` | game | Rank, points, wins and battles of a player, wherever one is named. The server fills it in, whatever a game sent |
| `OwnRecord` | game | After logging in, and whenever a ranked match changed it. Rank 0: not on the board |
| `RankedResult` | game | The winner, whether it was by forfeit, and the points each racer earned |
| `ReadBoard` | server | Up to 100 rows from a rank on |
| `Board` | game | Those rows, and how many players the board has |

The order they come in:

| What happened | Messages |
|---|---|
| The race was driven to its end | The last `RoundResult`, `RankedResult`, `OwnRecord`. The match is over; no `OpponentLeft` |
| One left after the line | The other gets `RankedResult`, `OwnRecord`, `OpponentLeft` |
| The guest alone never finished loading a later round | The host: the same. The guest: `OwnRecord`, `OpponentLeft` |
| The host alone never did | The guest: the same. The host: `OwnRecord`, `OpponentLeft` with "server" as the reason, and no `RankedResult`. It keeps the match, hidden from searches, until it leaves |
| Nothing counts | `OpponentLeft` only. After both went silent together: with "server" as the reason, to one who comes back in time |

`OwnRecord` also comes again:

- after an `undo`, to the match's two players, if they're online;
- to the opponent of a race that a ban ended, after `OpponentLeft`: the first one's rank still counted
  the banned player.

## What the server keeps

One SQLite file, `ranks.db`, in the server's data folder: the players by key, so a new name keeps
the points, and every ranked match. SQLite because it's one file beside the server with nothing to
install; it's in the public domain. The server's build downloads its source and checks it
(`itc_recomp/server/CMakeLists.txt`). The interface is `itc_recomp/server/src/ranks.h`.

- Everything is in memory too, and one thread of its own writes the file: nothing in a race waits
  for the disk. Killing the server loses at most the last seconds and never damages the file.
- A damaged file, or one from a newer server, stops the start and is left as it is. A full disk is
  tried again and logged once.
- Rank 1 has the most points. Of players with the same, the one who got there first is ahead.
- The aim is under 1 ms for each question with 50,000 players.
- It keeps the last 100,000 matches and 100,000 players (`kMostMatchesKept`, `kMostRanked`). When it's
  full, the last on the board makes room, banned ones first.
- One server a data folder: a second one doesn't start.

The owner's commands, beside `list`, `ban`, `unban` and `bans`
([`../multiplayer-server.md`](../multiplayer-server.md)):

| Command | What |
|---|---|
| `top` | The leaderboard's first 20 |
| `matches [NAME]` | The last 20 ranked matches, of everyone or by a name used at the time, each with its number |
| `undo NUMBER` | Takes a match's points, win and battles back from both players |

## In the game

`session.h`'s "Ranked matches" part is what the screens use: `IsRanked`, `OwnRecord`,
`RankedOutcome`, `BoardStart`, `BoardProgress` and `Board`. The session is over once
`RankedOutcome` has an answer: `InSession` is false with no `Trouble`.

- The match type word `0x826C6E14` is 0 in a ranked match and 1 in a player match.
- The leaderboard is the original's screen 8. The original read it from Live as
  view 18, in rows of 48 bytes.
- Gamer cards aren't there: they were the Xbox's.
- The leaderboard screen holds 100 rows at a time and reads others when the cursor nears their end.
- A game whose opponent left a decided race shows the results screen, with the points, then leaves. A
  host whose guest left before the line keeps the match.

## What's built

| Part | Where |
|---|---|
| Points, players, matches, the file | `itc_recomp/server/src/ranks.*` |
| What counts, the order of messages, the level search | `itc_recomp/server/src/matches.*`, `race.*` |
| Silence, bans, the commands | `itc_recomp/server/src/server.*`, `commands.*` |
| The fake player's `--ranked`, `--level`, `--board` | `itc_recomp/server/fake_player/` |
| The session and the match type | `itc_recomp/src/multiplayer/session*` |
| The original's reads of the leaderboard | `live_answers.*` |
| The leaderboard screen | `screens/leaderboard*` |
| The menu's items, the texts | `screens/battle_menu.cpp`, `texts.*` |
| Search and lobby | `screens/search.cpp`, `screens/lobby.cpp` |
| Results | `race/results*` |

Checked on 2026-12-30: the server's tests, 180 of them, passed with the address and undefined behavior
sanitizers. They cover what counts, the order of messages, the file (damaged, full, killed at any
moment), the commands, and the fake player in ranked matches. A power cut wasn't tested.

Between two copies of the game, with every number on screen compared with `ranks.db`: whole matches,
retiring, a killed game, the opponent leaving or going silent (fake players), "Close to me", the
leaderboard, and a player match with its rematch. The single-player attract race's digest is the same
as before multiplayer.

Known, and left:

- A drawn match's results say NO COUNT, though it counts. So do those of a player who lost their own
  connection, probably (not tried): their game can't tell it from the server stopping, and the server
  counts a loss.
- "YOU WIN" can show over "YOU LOSE" for half a second as the results fade in. The cause isn't known.
- "Higher than me" was tried against a fake player only. A ban or a server's restart during a race
  wasn't tried with real games.
