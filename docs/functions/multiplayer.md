# Known functions: multiplayer

The game's Xbox Live battle, as the port runs it against our own server
(`src/multiplayer/`; the design is in [`our-netcode.md`](../networking/our-netcode.md),
ranked matches in [`ranked.md`](../networking/ranked.md), the original's
networking in [`networking.md`](../networking.md)). These are the original's
functions: what's only ours has no address and no row, and is described
in those docs.

The front-end mode around these screens (type 12: its set-up, the mode
select, the machines' common handlers) is in
[`network-mode.md`](network-mode.md); the race's changes for a battle are
on the race's own rows ([`race-states.md`](race-states.md),
[`race-world.md`](race-world.md), [`race-hud-machine.md`](race-hud-machine.md),
[`race-screens-unseen.md`](race-screens-unseen.md)).

"(state, message)" in the notes is a handler's key in its screen's state
machine. The statuses are defined at the top of [`functions.md`](functions.md).

## The battle menu (screen 6)

Entries in `battle_menu_entries.cpp`.

| Address | Name | Status | Notes |
|---|---|---|---|
| `sub_82265C58` | `BattleMenu::Open` | Overridden | (9, 12), r3 = the machine. `src/multiplayer/screens/battle_menu.cpp`. |
| `sub_82265CA8` | `BattleMenu::Unload` | Overridden | (5, 26). Finishes the movie's animations. `src/multiplayer/screens/battle_menu.cpp`. |
| `sub_82265CE8` | `BattleMenu::Unloaded` | Overridden | (8, 3), r3 = the machine, r4 = the dispatcher. Posts the next screen: 13 the lobby, 6 car select, 5 mode select, 14 the leaderboard. `src/multiplayer/screens/battle_menu.cpp`. |
| `sub_82267A48` | `BattleMenu::Update` | Overridden | (5, 0). The transitions and the car's stand. `src/multiplayer/screens/battle_menu.cpp`. |
| `sub_82267CD0` | `BattleMenu::Start` | Overridden | (4, 1). `src/multiplayer/screens/battle_menu.cpp`. |
| `sub_82267EA0` | `BattleMenu::DialogClosed` | Overridden | (5, 38). The next page by the answer. `src/multiplayer/screens/battle_menu.cpp`. |
| `sub_82268720` | `BattleMenu::Draw` | Overridden | (5, 1). Runs the page. `src/multiplayer/screens/battle_menu.cpp`. |
| `sub_822681D0` | `BattleMenu::TypePage` | Merged | Into `BattleMenu::Draw`. Page 0: ranked match, player match or exit. No harness. |
| `sub_82266028` | `BattleMenu::ModePage` | Merged | Into `BattleMenu::Draw`. Page 1: quick match, custom match, create session, car select, and the leaderboard in ranked matches. No harness. |
| `sub_82266658` | `BattleMenu::SearchingPage` | Merged | Into `BattleMenu::Draw`. Page 4. No harness. |
| `sub_82266750` | `BattleMenu::JoiningPage` | Merged | Into `BattleMenu::Draw`. Page 5. No harness. |
| `sub_82265930` | `BattleMenu::SearchPage` | Merged | Into `BattleMenu::Draw`. Page 7: starts the quick search. Ours waits for the server first. No harness. |
| `sub_822662F0` | `BattleMenu::JoinPage` | Merged | Into `BattleMenu::Draw`. Page 9. No harness. |
| `sub_82265E80` |  | Merged | Into `BattleMenu::Update`: a transition or part of the look. Read in outline. No harness. |
| `sub_82266908` |  | Merged | Into `BattleMenu::Update`: a transition or part of the look. Read in outline. No harness. |
| `sub_82266AC0` |  | Merged | Into `BattleMenu::Update`: a transition or part of the look. Read in outline. No harness. |
| `sub_82266C80` |  | Merged | Into `BattleMenu::Update`: a transition or part of the look. Read in outline. No harness. |
| `sub_82266E68` |  | Merged | Into `BattleMenu::Update`: a transition or part of the look. Read in outline. No harness. |
| `sub_822670D0` |  | Merged | Into `BattleMenu::Update`: a transition or part of the look. Read in outline. No harness. |
| `sub_82267210` |  | Merged | Into `BattleMenu::Update`: a transition or part of the look. Read in outline. No harness. |
| `sub_82267470` |  | Merged | Into `BattleMenu::Update`: a transition or part of the look. Read in outline. No harness. |
| `sub_82267540` |  | Merged | Into `BattleMenu::Update`: a transition or part of the look. Read in outline. No harness. |
| `sub_822677C0` |  | Merged | Into `BattleMenu::Update`: a transition or part of the look. Read in outline. No harness. |
| `sub_82267820` |  | Merged | Into `BattleMenu::Update`: a transition or part of the look. Read in outline. No harness. |
| `sub_822678D0` |  | Merged | Into `BattleMenu::Update`: a transition or part of the look. Read in outline. No harness. |
| `sub_822679A0` |  | Merged | Into `BattleMenu::Update`: a transition or part of the look. Read in outline. No harness. |
| `sub_822659F0` |  | Dropped | Page 6: starts Live's leaderboard read before screen 8. Ours reads it in screen 8. |
| `sub_822663E0` |  | Dropped | Page 2: the wait for the own row. As `sub_822659F0`. |
| `sub_82266548` |  | Dropped | Page 3: the wait for the leaderboard. As `sub_822659F0`. |
| `sub_82267738` |  |  | A transition never queued; removed. Read in outline. |

## Search, create and lobby (screen 7)

Entries in `lobby_entries.cpp`.

| Address | Name | Status | Notes |
|---|---|---|---|
| `sub_822702C0` | `Screen7::Draw` | Overridden | The session screen's frame: runs the page. `src/multiplayer/screens/lobby.cpp`. |
| `sub_82277928` | `Dialog11::Draw` | Overridden | "Would you like to join this session?" `src/multiplayer/screens/dialogs.cpp`. The original's X showed the host's gamer card. |
| `sub_82277178` | `Dialog11::AskPage` | Merged | Into `Dialog11::Draw`. The question. |
| `sub_82277340` | `Dialog11::ClosedPage` | Merged | Into `Dialog11::Draw`. Posts 31, then 38. |
| `sub_82269988` | `Screen7::CriteriaPage` | Merged | Into `Screen7::Draw`. Page 0, `src/multiplayer/screens/search.cpp`. |
| `sub_82269DD0` | `Screen7::CreatePage` | Merged | Into `Screen7::Draw`. Page 1, `src/multiplayer/screens/search.cpp`. |
| `sub_822692D8` | `Screen7::RulesPage` | Merged | Into `Screen7::Draw`. Page 2, `src/multiplayer/screens/lobby.cpp`. |
| `sub_8226A210` | `Screen7::ResultsPage` | Merged | Into `Screen7::Draw`. Page 3, `src/multiplayer/screens/search.cpp`. |
| `sub_8226F708` | `Screen7::HostPage` | Merged | Into `Screen7::Draw`. Page 4, `src/multiplayer/screens/lobby.cpp`. |
| `sub_8226F470` | `Screen7::GuestPage` | Merged | Into `Screen7::Draw`. Page 5, `src/multiplayer/screens/lobby.cpp`. |
| `sub_8226FE68` | `Screen7::GuestReadyPage` | Merged | Into `Screen7::Draw`. Page 6, `src/multiplayer/screens/lobby.cpp`. |
| `sub_8226A500` | `Screen7::OwnStatsPage` | Merged | Into `Screen7::Draw`. Page 7, `src/multiplayer/screens/search.cpp`. |
| `sub_8226A660` | `Screen7::SearchingPage` | Merged | Into `Screen7::Draw`. Page 8, `src/multiplayer/screens/search.cpp`. |
| `sub_8226A940` | `Screen7::CreatingPage` | Merged | Into `Screen7::Draw`. Page 9, `src/multiplayer/screens/search.cpp`. |
| `sub_8226A778` | `Screen7::JoiningPage` | Merged | Into `Screen7::Draw`. Page 10, `src/multiplayer/screens/search.cpp`. |
| `sub_82268928` | `Screen7::StartSearchPage` | Merged | Into `Screen7::Draw`. Page 11, `src/multiplayer/screens/search.cpp`. |
| `sub_82268A78` | `Screen7::MakeSessionPage` | Merged | Into `Screen7::Draw`. Page 12, `src/multiplayer/screens/search.cpp`. |
| `sub_8226AA48` | `Screen7::JoinPage` | Merged | Into `Screen7::Draw`. Page 13, `src/multiplayer/screens/search.cpp`. |
| `sub_8226AB48` | `Screen7::RacePage` | Merged | Into `Screen7::Draw`. Page 18, `src/multiplayer/screens/lobby.cpp`. |
| `sub_82270790` |  | Merged | Into the pages. An option's next value, no wrap. |
| `sub_822707A8` |  | Merged | Into the pages. An option's previous value (probably), no wrap. |
| `sub_822710C0` | `LobbySend::CarA` | Dropped | The lobby's packets to the peer; the server's messages replace them. |
| `sub_822712B8` | `LobbySend::CarB` | Dropped | The lobby's packets to the peer; the server's messages replace them. |
| `sub_82271460` | `LobbySend::CarC` | Dropped | The lobby's packets to the peer; the server's messages replace them. |
| `sub_82271630` | `LobbySend::Course` | Dropped | The lobby's packets to the peer; the server's messages replace them. |
| `sub_82271718` | `LobbySend::Rules` | Dropped | The lobby's packets to the peer; the server's messages replace them. |
| `sub_822717D0` | `LobbySend::Voice` | Dropped | The lobby's packets to the peer; the server's messages replace them. |
| `sub_822718C0` | `LobbySend::Update` | Dropped | The lobby's packets to the peer; the server's messages replace them. |

## The leaderboard (screen 8)

Entries in `leaderboard_entries.cpp`.

| Address | Name | Status | Notes |
|---|---|---|---|
| `sub_822609F0` | `Leaderboard::Resume` | Overridden | Message 44: fades out and leaves. Not seen in play. `src/multiplayer/screens/leaderboard.cpp`. |
| `sub_82261250` | `Leaderboard::Open` | Overridden | Message 14: state 4 when the movie is loaded, else 1. `src/multiplayer/screens/leaderboard.cpp`. |
| `sub_822612A0` | `Leaderboard::Unload` | Overridden | Message 28: movie 42's animations finished. `src/multiplayer/screens/leaderboard.cpp`. |
| `sub_822612E0` | `Leaderboard::Unloaded` | Overridden | (8, 3), r3 = the machine, r4 = the dispatcher. Posts 12 (the battle menu, `[0x8281615C]` = 1), or 13 when +9632 is 1; state 9. `src/multiplayer/screens/leaderboard.cpp`. |
| `sub_82261CE8` | `Leaderboard::Start` | Overridden | The frame and the menu set up. Ours also starts the first read; the original's menu had read before. `src/multiplayer/screens/leaderboard.cpp`. |
| `sub_82261E38` | `Leaderboard::DialogClosed` | Overridden | Message 38: the read's rows shown, or the screen left after a failure. Nothing while the mode is being left. `src/multiplayer/screens/leaderboard.cpp`. |
| `sub_82262E10` | `Leaderboard::Draw` | Overridden | The page's work: the list, reading, failure (dialog 12 text 8), leaving (posts 28). The gamer cards (A and X) are left out. `src/multiplayer/screens/leaderboard.cpp`. |
| `sub_82262F20` | `Leaderboard::Update` | Overridden | Runs the transition or the movie. `src/multiplayer/screens/leaderboard.cpp`. |
| `sub_82260A30` | `Leaderboard::StartPageRead` | Merged | Into `src/multiplayer/screens/leaderboard.cpp`. Page 3. |
| `sub_82260AE8` | `Leaderboard::PageUp` | Merged | Into `src/multiplayer/screens/leaderboard.cpp`. 7 rows. |
| `sub_82260BC0` | `Leaderboard::PageDown` | Merged | Into `src/multiplayer/screens/leaderboard.cpp`. 7 rows. |
| `sub_82260CB8` | `Leaderboard::GoFirst` | Merged | Into `src/multiplayer/screens/leaderboard.cpp`. |
| `sub_82260D38` | `Leaderboard::GoLast` | Merged | Into `src/multiplayer/screens/leaderboard.cpp`. |
| `sub_82260DF0` | `Leaderboard::GoTop` | Merged | Into `src/multiplayer/screens/leaderboard.cpp`. Of the rows held. |
| `sub_82260E90` | `Leaderboard::GoBottom` | Merged | Into `src/multiplayer/screens/leaderboard.cpp`. Of the rows held. |
| `sub_82260F58` | `Leaderboard::GoOwn` | Merged | Into `src/multiplayer/screens/leaderboard.cpp`. Y. |
| `sub_82261418` | `Leaderboard::SetFrame` | Merged | Into `src/multiplayer/screens/leaderboard.cpp`. |
| `sub_822614C0` | `Leaderboard::OwnRowPage` | Merged | Into `src/multiplayer/screens/leaderboard.cpp`. Page 1. |
| `sub_82261600` | `Leaderboard::RowsPage` | Merged | Into `src/multiplayer/screens/leaderboard.cpp`. Page 2. |
| `sub_82261710` | `Leaderboard::FadeOut` | Merged | Into `src/multiplayer/screens/leaderboard.cpp`. Transition 3. |
| `sub_822617C0` | `Leaderboard::DrawRows` (probably) | Merged | Into `src/multiplayer/screens/leaderboard.cpp`. |
| `sub_82261A08` | `Leaderboard::DrawOwnRow` | Merged | Into `src/multiplayer/screens/leaderboard.cpp`. |
| `sub_82261C20` | `Leaderboard::BeginLoad` | Merged | Into `src/multiplayer/screens/leaderboard.cpp`. |
| `sub_82262040` | `Leaderboard::ListPage` | Merged | Into `src/multiplayer/screens/leaderboard.cpp`. Page 0. |
| `sub_822624C0` |  | Merged | Into `src/multiplayer/screens/leaderboard.cpp`. Transition 0. |
| `sub_82262678` |  | Merged | Into `src/multiplayer/screens/leaderboard.cpp`. Transition 1. |
| `sub_82262820` |  | Merged | Into `src/multiplayer/screens/leaderboard.cpp`. Transition 2. |

## Car select and results (screens 1 and 9)

| Address | Name | Status | Notes |
|---|---|---|---|
| `sub_82272B80` | `Type12Screen1::PageCommit` (probably) | Overridden | Page 3 of the car select, r3 = the dispatcher: GarageCar::Reset on the data's +832, then the garage's car at the list row (save +104736 = the row) or Car::SetModelAndClass with the list's spec copy's id (+8432) and the color (+0; the old +0 into +2; +4 when it was -1); data +8, +12 = 0; posts 21. Read in full. Ours: `multiplayer::car_select::Commit` (`src/multiplayer/screens/car_select.cpp`), which also bounds the pick and logs it. |
| `sub_822726C8` | `Type12Screen1::Unloaded` (probably) | Overridden | (8, 3), r3 = the machine, r4 = the dispatcher: by data +804: 0 posts 13 with the session state `[0x826C6AA8]` in 4096 to 4108, else 12; 1 copies the car to `0x82816688` when +2816 is set and posts 9; 2 posts 5; state 9. Read in full. Ours: `multiplayer::car_select::Unloaded`. |
| `sub_82260468` | `PeerCar::Assemble` (probably) | Lifted | r3 = a car: Car::Clear, then the 1,884 bytes from the packets' blocks `0x826C6B18`, `0x826C6E18` and `0x826C6FF8`; the paint kind (+6) isn't among them. Its caller in the race's set-up, `sub_82269018`, is native and takes `multiplayer::OpponentsCar()`. Read in full. |
| `sub_82264B90` | `Type12Screen9::Start` | Overridden | Battle results' start: rounds tallied, own car copied back, menu reset, music by the outcome. A ranked match's points come from the server (waited for up to 10 s) and its session is left here. `src/multiplayer/race/results_screen.cpp`. Achievements left out. Seen in play (ranked and player matches). |
| `sub_822657D8` | `Type12Screen9::Draw` | Overridden | Its pages: menu (Exit only after a ranked match), waiting for the points, session ended, unload. `src/multiplayer/race/results_screen.cpp`. Player review and gamer card left out. Seen in play. |
| `sub_822651A0` | `Type12Screen9::MenuPage` | Merged | Into `Type12Screen9::Draw`. Page 0. |
| `sub_82263D80` | `Type12Screen9::EndedPage` | Merged | Into `Type12Screen9::Draw`. Page 1: dialog 12 with "Session was ended." |
| `sub_82265668` | `Type12Screen9::ExchangePage` | Dropped | Page 5: a ranked match's stats written to Live (`sub_8214A728`), then state 4106. The server keeps them. |
| `sub_82263840` | `Type12Screen9::SetHelp` (probably) | Lifted | The help text, by the row and the outcome. Edited by hand: the outcome is `multiplayer::race::MarkIsWon` and `MarkIsLost`. Don't lift it again. |
| `sub_82263E20` | `Type12Screen9::Intro` (probably) | Lifted | Transition 0: both names, points and the outcome's mark (node 25: texture 0 won, 1 lost, 3 "NO COUNT"). Edited by hand: Exit in the second row, and the mark from `MarkIsWon`/`MarkIsLost`. Seen in play. |
| `sub_82263508` | `Type12Screen9::ShowCursor` (probably) | Lifted | Transition 1: the menu's cursor, the flags' and the mark's animations (61 won, 62 lost, 64 neither). Edited by hand: the mark from `MarkIsWon`/`MarkIsLost`. Seen in play. |

## The race's set-up

| Address | Name | Status | Notes |
|---|---|---|---|
| `sub_82269018` | `NetworkMode::SetUpBattle` | Overridden | The battle's race: kind 6, type 8, the course with location 48; the host's car as racer 0 on both sides, then the guest's (`Car::Init`, 1,884 bytes copied, `Car::Refresh`, `Race::AddRacer`); 2 × wins + 3 stages; `Race::PlaceRacers`. From `sub_8226AB48`. Read in full. Ours: `multiplayer::race::SetUp` (`src/multiplayer/race/start.cpp`), from the server's RaceSetup. Seen in play. |

## The session, the records and voice

The lifted function is still what's called, but its body was replaced by hand: don't lift these again. `RankPoints::Earned` at the end is the exception, still as lifted.

| Address | Name | Status | Notes |
|---|---|---|---|
| `sub_82148B60` | `Session::SetProperties` | Native | The hosted match's rules (`0x826C727C`, `7280`, `7284`) and the host's record, published to Live. Ours: `multiplayer::calls::PublishRules` (`src/multiplayer/session.cpp`). Read in full. Not seen in play. |
| `sub_82148FD8` | `Session::BeginJoin` | Native | r3 = a private slot; joins the session at `0x826C7828` as the guest. Ours: `multiplayer::calls::BeginJoin`: the match's id is the first 8 bytes there. Read in full. Not seen in play. |
| `sub_8214AFE8` | `Session::SendStart` | Native | The host starts the race (packet 4 to each peer and itself). Ours: `multiplayer::StartRace`. Read in full. Not seen in play. |
| `sub_8214B330` | `Session::SetState` | Native | r3 = the new state for `0x826C6AA8`: exit work by the old state, entry work by the new. Ours: `multiplayer::calls::SetState`: 3, 5, 8, 9 and 0x100C leave, host, search and leave with our server, 0xB reads the leaderboard, others are stored. Read in full. |
| `sub_82260800` | `Session::Leave` (probably) | Native | Tells the peers, closes the socket, clears the session's words, state 0x100C. Ours: `multiplayer::LeaveSession`. Read in full. Not seen in play. |
| `sub_821492B8` | `Skill::Read` | Native | r3 = a player record. Mean 3.0 and deviation 1.0 for each of its users (`live::ReadSkill`, `src/multiplayer/live_answers.cpp`). |
| `sub_821495E8` | `Battle::ReadBoard` | Native | r3 = the first rank, or 0 for the rows around the player r4 (only ever the own one). Up to 100 rows of board 18 from our server into `[0x826C6AD4]`, the request at `0x826C6080` 997 meanwhile (`live::ReadBoard`, `live::ReadOwnRow`). Not seen in play. |
| `sub_822601F0` | `Battle::TakeOwnRow` | Native | The own row of the read into the user table (points `0x826C77BC`, battles `0x826C77CC`, wins `0x826C77DC`), rank `0x82816120` and average `0x82816124`; not in the rows: the server's own record (`live::TakeOwnRow`). r3 (which signed-in user) is ignored: there's one. Not seen in play. |
| `sub_822603D8` | `Battle::ReadOwnRow` | Native | Starts the read around the own player (`live::ReadOwnRow`). r3 as in `sub_822601F0`. Not seen in play. |
| `sub_8214ED30` | `Session::SetState` | Native | r3 = the session, r4 = the state, r5 = invited. Requests are done at once (`live::RequestSessionState`, `src/multiplayer/live_answers.cpp`). |
| `sub_8214E778` | `Session::Modify` | Native | r4 = the flags; 0x710 can change (`live::ModifySession`, `src/multiplayer/live_answers.cpp`). |
| `sub_8214E850` | `Session::JoinLocal` | Native | Counts the slots in use (`live::JoinSession`, `src/multiplayer/live_answers.cpp`). |
| `sub_8214E908` | `Session::JoinRemote` | Native | As `sub_8214E850`. |
| `sub_8214E9C8` | `Session::LeaveLocal` | Native | Counts the slots in use (`live::LeaveSession`, `src/multiplayer/live_answers.cpp`); no forfeit written. |
| `sub_8214EB28` | `Session::LeaveRemote` | Native | As `sub_8214E9C8`. |
| `sub_8214AC68` | `Voice::SendMuteList` (probably) | Dropped | No voice. |
| `sub_8214F938` | `Voice::RegisterTalkers` (probably) | Dropped | No voice. |
| `sub_8214FA20` |  | Dropped | Voice, not read in detail. |
| `sub_8214FF78` | `Voice::UpdateMute` (probably) | Dropped | No voice. |
| `sub_821059D0` | `RankPoints::Earned` | Lifted | A ranked match's points. No caller left: the formula is in `src/multiplayer/net/ranking.h`, for the server. Read in full. |
