# Rows proposed for `docs/functions/`

**Not reviewed by the user yet.** Nothing here is in `docs/functions/`: the rows go there only after the
user has read and agreed to them. They come from the agents who wrote multiplayer's code, checked
against it on 2026-12-30 (which functions have an entry or a body of ours; what a row says of the
original's inside is its author's reading). Delete this file once they're in.

Statuses follow `itc_recomp/tools/check_function_statuses.py`: a function with an entry of its own is
"Overridden", though the work is native. Where the agents' notes said otherwise, that was changed.
Two of theirs were the wrong way round, too: `sub_82263D80` is the "session ended" page and
`sub_82265668` the exchange, not the reverse.

## `network-mode.md`: the battle menu (screen 6)

Move here from `lifted.md`. Entries in `battle_menu_entries.cpp`.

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

## `network-mode.md`: search, create and lobby (screen 7)

Move here from `lifted.md`. Entries in `lobby_entries.cpp`.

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

## `network-mode.md`: the leaderboard (screen 8)

Move here from `lifted.md`. Entries in `leaderboard_entries.cpp`.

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

## `network-mode.md`: car select and results (screens 1 and 9)

Move here from `lifted.md`.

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

## `network-mode.md`: the race's set-up

Moves here from `lifted.md`.

| Address | Name | Status | Notes |
|---|---|---|---|
| `sub_82269018` | `NetworkMode::SetUpBattle` | Overridden | The battle's race: kind 6, type 8, the course with location 48; the host's car as racer 0 on both sides, then the guest's (`Car::Init`, 1,884 bytes copied, `Car::Refresh`, `Race::AddRacer`); 2 × wins + 3 stages; `Race::PlaceRacers`. From `sub_8226AB48`. Read in full. Ours: `multiplayer::race::SetUp` (`src/multiplayer/race/start.cpp`), from the server's RaceSetup. Seen in play. |

## `lifted.md`: answered by ours

Replace the rows there. The lifted function is still what's called, but its body was replaced by hand: don't lift these again.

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

## `lifted.md`: others

Replace the rows there.

| Address | Name | Status | Notes |
|---|---|---|---|
| `sub_8209E540` | `SignInWatch::OpenPrompt` | Lifted | State 2: asks the mode's interrupt (its +32 vtable's slot 0) with the reason; on 1 opens the dialog (`sub_82291060`: reason 0 page 0, 1 page 1, 2 and 3 page 8, 4 page 5, 5 page 6, 6 page 7), blocks the pads, state 3 (reasons 2, 3) or 4. Read. Seen in play. |
| `sub_8209E790` | `SignInWatch::Leave` | Lifted | State 9: once the fade is full (`[0x826A50D8]` 255), the mode's +32 vtable's slot 1 with the reason; state 10. Read. Seen in play. |
| `sub_82291060` | `SystemDialog::Open` | Lifted | r3 = the page: `[0x82638128]`, `[0x82816600]` = 1, its text (`sub_82290D48`). Read. Seen in play. |
| `sub_82290D48` | `SystemDialog::SetText` | Lifted | The page's string: 1 7523, 2 37, 3 38, 4 106, 5 7524, 6 7525 (opponent disconnected), 7 7526 (stopped responding), 8 108; 0 not read. Edited by hand: 7524 is our own text. Seen in play. |
| `sub_821059D0` | `RankPoints::Earned` | Lifted | A ranked match's points. No caller left: the formula is in `src/multiplayer/net/ranking.h`, for the server. Read in full. |
| `sub_8226B940` | `Screen7::ShowResult` (our name) | Lifted | r3 = the machine, r4 = a search result: movie 39's node (7, 4): the host's name, flag, points, average, wins/battles, course and match points; hides the numbers in player matches as `sub_8226BCB8`. Not read in detail. Seen in play. |
| `sub_8226B830` | `Screen7::ShowResultRows` (our name) | Lifted | r3 = the machine, r4 = the first result: the seven rows' flags and names, cleared past the count (+9704). Not read in detail. Seen in play. |
| `sub_822773E8` | `Dialog11::Opening` | Lifted | Fills in movie 41 for the result `[0x82816140]`: scene 8's nodes 7 to 9 the numbers, 10 to 12 their labels, hidden and grayed in player matches; `multiplayer/screens/lobby.cpp` shows them again. Read in full. Seen in play. |

## `system-services.md`

Replace the rows there.

| Address | Name | Status | Notes |
|---|---|---|---|
| `sub_8214D7A0` | `Network::Receive` | Native | The Live battle's receive and its dispatch by packet id (not system link). Its body was replaced by hand: `multiplayer::calls::Receive`, the connection's update and the session's tick. Not seen in play. |
| `sub_82576EE0` | `XUserMuteListQuery` | Dropped | r5 = the answer (out): always 0, not muted. |
| `sub_822952C8` | `XShowFriendsUI` | Dropped | Returns 0. |
| `sub_822952D0` | `XShowGamerCardUI` | Dropped | Returns 0. |
| `sub_822952D8` | `XShowPlayerReviewUI` | Dropped | Returns 0. |

These two add to the rows there: keep their notes on the headset check.

| Address | Name | Status | Notes |
|---|---|---|---|
| `sub_8226BCB8` | `Screen7::ShowHostPanel` (our name) | Lifted | r3 = the machine, r4 = 1 for the own player, r5 = 1 shown: movie 39's node (8, 12): name, flag, points (child 7), average (8), wins/battles (9), their labels (10 to 12), and the car. In a player match (`[0x82816110]` not 0) it hides children 7 to 9 and colors the labels 2; `multiplayer/screens/lobby.cpp` shows them again. Read in full. Seen in play. |
| `sub_8226EEC8` | `Screen7::ShowGuestPanel` (our name) | Lifted | As `sub_8226BCB8` for the guest, node (8, 19). Read in full. Seen in play. |

## `race-world.md`

Replaces the row there. It keeps "Wrapped": the entry in `hooks/race_world.cpp` still calls the original.

| Address | Name | Status | Notes |
|---|---|---|---|
| `sub_821743A8` | `RaceWorld::SyncCars` | Wrapped | Our name. r3 = the race world: the network battle's car sync, once a tick: sends the own car and puts the opponent's where its last packet said. Its only caller was `RaceWorld::Tick`, with +9608 set. Read in full. Replaced, not translated, by `multiplayer::race::CarSyncTick` and the calls around the steps (`src/multiplayer/race/car_sync.cpp`): nothing calls the original. |

## Additions to rows that stay

| File | Function | Change |
|---|---|---|
| `network-mode.md` | `sub_8214F620` | The answer is 1 now |
| `network-mode.md` | `sub_8225FFC8` | r3 is a region, not a car id: the answer is the flag's picture, 1 to 25, or 0 for a globe (all seen in play; `src/multiplayer/player_flags.h`) |
| `strings-and-font.md` | `sub_8210A850` | Add "Ours also writes multiplayer's own wording over the texts that name TrueSkill or Xbox Live (`src/multiplayer/texts.cpp`)." |
| `network-mode.md` | `sub_8227C658` | Add "Ours accepts only Battle." |
| `network-mode.md` | `sub_8227C9F0` | Add "Ours connects to the multiplayer server." |
| `network-mode.md` | `sub_8227C810` | Add "Ours always posts 6." |
| `network-mode.md` | `sub_8227CB38` | Add "Ours returns to page 0." |
| `system-services.md` | `sub_8214E268` | Add "Signs the player in with multiplayer's name and id while online, and runs `multiplayer::SessionTick` and `live::ReadTick`." |
| `race-world.md` | `sub_82174BC0` | Add "`sub_821743A8`'s place is taken by `multiplayer::race::CarSyncTick`." |
| `race-states.md` | `sub_82164228` | Add "In an online battle returns early for the opponent's car: its owner sends its SP." |
| `race-states.md` | `sub_821650A0` | Add "In an online battle the opponent's car isn't drained: its owner sends its SP." |
| `race-states.md` | `sub_821692C8` | Add "In a battle: no RacersNear, no 900 ticks; tells the server once settled, posts 26 at its start." |
| `race-states.md` | `sub_821674A0` | Add "In a battle: no RacersNear; ends 4 s after the server's start." |
| `mode-tick.md` | `sub_8209ED58` | Add "In a battle only the connection counts: reason 5, or 6 for silence or the server ending it." |
| `race-hud-machine.md` | `sub_8216D918` | Add "In a battle opens the pause menu's page 7 on Start, state 10, no message." |
| `race-hud-machine.md` | `sub_8216DB70` | Add "In a battle posts nothing: 1 closes, 4 and 5 retire." |
| `race-hud-machine.md` | `sub_8216E5B0` | Kinds 4 and 6 no longer depend on a flag |
| `race-screens-unseen.md` | `sub_822200E0` | Add "A battle's result comes from the server through `SettleRound`, in place of packet 23 and 900 draws." |
| `race-screens-unseen.md` | `sub_82220050` | Add "Also calls `ResultScreenOpened`." |
| `game-modes.md` | `sub_821077A8` | Add "Type 12 is always made." |
| `title-screen.md` | `sub_82222700` | From "The multiplayer bypass (the user's call, 2026-11-14)" to the end of the notes becomes "Ours: item 3 without `multiplayer::Available()` → `MenuSound::Play(3)` (refused), nothing else changed; item 4 has no row." |
| `title-screen.md` | `sub_82223B78`, `sub_82223C38` | Add "Ours: also sets Multiplayer's node (4, 8) to color 2 when it's refused, else 0." |
| `title-screen.md` | `sub_82222DD0`, `sub_82222E88` | Add "Ours: a refused Multiplayer row gets item 5's refused highlight." |

The "**Multiplayer bypassed**" paragraph of `title-screen.md` becomes:

> **Multiplayer's item** (3, the original's Xbox Live, the type 12 mode, [`network-mode.md`](../functions/network-mode.md))
> is refused unless `multiplayer::Available()` (`src/multiplayer/available.cpp`): color 2, the refused
> highlight (movies 26 and 27) and `MenuSound::Play(3)`, as item 5 has when `SaveSlots::State(0)` is 0
> (`RowRefused`, `src/title_screen/internal.h`).

## Also stale in `docs/functions/`

- `--multiplayer_menu_items` is gone, but still named in `game-modes.md`, `network-mode.md`,
  `race-hud-machine.md`, `race-screens-unseen.md`, `race-world.md` and `title-screen.md`.
- "System link" for what is the Live battle's, and other corrections: section 7 of
  [`transport.md`](transport.md), [`live-services.md`](live-services.md),
  [`menu-and-lobby.md`](menu-and-lobby.md), [`car-select-and-results.md`](car-select-and-results.md) and
  [`in-race.md`](in-race.md).
