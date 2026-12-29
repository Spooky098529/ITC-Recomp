# The original: networking inside the race

Part of [`../networking.md`](../networking.md), whose "Where the parts disagree" wins over this file.
Written 2026-12-29 from the original code alone: nothing here was seen running.

Everything here comes from reading the original code and `src/`; nothing was run. "Read in full" and "in outline" are said per function in section 6. Field names in quotes are ours. All guest data is big-endian. "The flag" F is a racer record's word +3888 (copied to the vehicle's +6148 and the manager's entry).

## 1. Summary

- Two Live races exist, both race kind 6 (`[0x826C5B2C]` + 0xA3AF0): the **network battle** (type 8 at +0xA3AF4, an SP battle of two cars) and the ranked **time attack** (type 7, one car, no traffic between machines during the race). The code tells them apart by the current stage's word +0: 1 is the time attack. Everything below is about the battle unless it says otherwise.
- The battle is peer to peer, not lockstep and not host-simulated. Each machine simulates both cars, owns its own car and sends it 30 times a second (packet 12: time, input, SP, orientation, position). The receiver snaps the opponent's car to each snapshot and drives it with the last input in between.
- Only three packets are used in a race: **12** (car state), **21** (ready to count down), **23** (round result). The host's result wins.
- Nothing random has to agree: no traffic, no rivals, no shared seed. Car data, course and the start position are exchanged beforehand (packets 13, 14, 15, 24 and 23).
- There is no pause in the battle. A lost peer, a 30 s wait for packet 21 or 23, or a sign-out goes through the sign-in watch (`0x826BAB3C`) to a message and back to mode 12 or the title.
- In today's port nothing is sent or received, and the result screen is skipped unless `--multiplayer_menu_items` is on; the rest of the in-race code is present (native or lifted) and looks faithful.

## 2. How it works

### Set-up (`sub_82269018`, read in full)

Both machines build the same race in the same order:

1. `RaceData::ResetGlobal`, `Stages::Clear`; kind = 6, type = 8.
2. Course: the byte `[0x826C6B14]` (packet 24): 1 to 5 is used as is, anything else is 0; `Race::SetRoute(route, 48)`.
3. Racer 0 is **always the host's car**, racer 1 **always the client's**. `Race::AddRacer` (0x821017C0) gives the first F 0x1 and the second 0x80; the remote one also gets **0x400**.
4. The own car: 1,884 bytes from `[0x82816180]` + 832, `Car::Init`, a copy, `Car::Refresh`. The opponent's: `sub_82260468` rebuilds the 1,884 bytes from the three received blocks: `0x826C6B18` (764 bytes, packet 13), `0x826C6E18` (480, packet 14), `0x826C6FF8` (640, packet 15), then `Car::Refresh`.
5. `sub_820FF918(0)`: race data +0x59618 = 0, no traffic. No rivals.
6. Stages: count = 2 x wins needed (`[0x826C7280]`, packet 25) + 3; each a battle (stage type 0) of racers 0 and 1 on the same course.
7. `Race::PlaceRacers`.

The time attack's race is set up by `ModeType12::NextMode` (0x8227B930): kind 6, type 7, own car only.

### Loading and the start

| Step | Where | What |
|---|---|---|
| Load | `RaceStates::StageLoadTick` 0x82166B40 | Local only. Posts 27 to state 21. No network wait. |
| Place | `RaceStart::Place` 0x82165E20 | Both cars side by side (lane = order placed mod 2, limited to the road's lanes). The host starts at its own progress +7244; the client at halfwords `[0x826C6B0E]`, `[0x826C6B10]` (the position in the last packet 23). Moved to the main road. The cars then settle for 300 ticks instead of 30, all inside the call. |
| Enter 21 | `OnStandingStart` 0x821643B0 | Clears `[0x826C6B04]` (peer ready) and the machine's +9636, +9640. |
| State 21 | `StandingStartTick` 0x821692C8 | Waits for the local cars to be still (`RacersStill`, 30 ticks) and the fades; skips `RacersClose` and `AllSettled`. +9636 = 1. Then sends packet 21 every tick: the first by the reliable channel (`sub_8214AB48`), the rest by UDP (`sub_8214AA70`), counting +9640. When `[0x826C6B04]` is 1: `[0x826C6B0C]` = 255 (no result), posts 26: the countdown. |
| Timeout | same | +9640 above 900 (30 s): watch state 1, reason 6. |
| State 22, 23 | countdown, race | Each machine runs its own. |

So the "clock sync" is only this handshake. Each side starts its countdown on the tick after both are ready as seen from there: the difference is about one one-way latency plus a tick. Race time then counts local ticks (progress +6116, 30 a second).

Because the first 21 can arrive before the receiver enters state 21 (which clears the word), the repeated UDP sends are what makes it safe. Once a side leaves state 21 it stops sending. If its later 21s are all lost and the peer entered state 21 after its reliable one, the peer times out after 30 s. A port should resend 21 until the peer's first in-race packet 12, or treat a 12 as ready.

### During the race (`RaceWorld::Tick` 0x82174BC0, `sub_821743A8`, both read in full)

`RaceWorld::Init` (0x82174D28) sets world +9608 when the kind is 6 and the stage has two racers. With it set, once a logic tick:

1. Racing (race data +0x59AE4 bit 0x20) and `[0x826C6B0C]` not 255: a result came in. Byte 0 (the sender won): the own car's SP = 0. Byte 1: the opponent's SP = 0. Other: both 0. The normal SP check then ends the race.
2. Otherwise `sub_821743A8`, the car sync:
   - **Remote car (F 0x400), racing:** if `[0x826C609C]` (the latest received time) is new, the snapshot goes to a free slot of a 30-slot ring. The slot whose time equals the local race time is taken, else the newest one older than the local time and newer than the last used. If one was taken: position and orientation are set directly (`RigidBody::SetPosition`, `SetOrientation`, `Vehicle::SyncFromBody`, `CollisionObject::ResetTransform`) and SP is copied. Every tick the current snapshot's input goes into the remote car's input record. Older slots are dropped.
   - **Not racing:** the ring and the current snapshot are cleared.
   - **Own car:** packet 12 is built and sent by UDP, every tick, also before the race starts. The host sends to every peer, the client to the host.
3. The rest of the tick (streaming, drivers, vehicles, collisions) as in any race.

Consequences:

- **Prediction:** the remote car runs the full local physics from its last input. **Smoothing:** none. **Latency compensation:** none. A snapshot from the "future" (the peer's clock is ahead) waits for the local clock; one from the past is applied late, so the car is pulled back by the latency.
- Velocity isn't sent; what the local physics had stays.
- **Collisions** are resolved on each side with its own idea of both cars; each side's result for its own car is what counts.
- **SP (the life bars):** 18,000 at the start (12,000 x 150 / 100 for type 8, `RaceStates::SetUpStage` 0x821654F8; it also scales by the record's level +3924, which the set-up passes as 0 for both cars: 100 percent). Both sides run `Damage` (0x82164228: hits) and `DrainSp` (0x821650A0: the car behind loses SP by the gap above 50 m, up to 200) for both cars; the opponent's SP is overwritten by each snapshot. `DrainSp` handles exactly the pairs F 0x1 and 0x80.
- A snapshot is held in single globals, not a queue: two packets 12 in one tick keep only the last.
- Original bug: when the ring is full the "replace the oldest" branch tests count - 1 == 30 and never runs, so new snapshots are dropped until slots expire.

### Controls and pause

- `RaceFlow::Init` (0x82160AE0): kind 6 gives both racers pad 0. `PlayerControl::Update` (0x821604C8) clears the input of a racer with 0x400 instead of reading the pad (the car sync writes it).
- `ReadPad` (0x8215FCA8): no pause for a disconnected pad or the system UI in the battle.
- `RaceFlow::OnSetUp`, `OnState16`, `OnState22`, `OnState23` use `PlayersAndAiNoPause`. **The battle can't be paused.** The time attack can (`PauseUpdate` 0x8216DB70 has the type 7 case).
- `PauseMenu::MainPage` (0x8220D898) has separate quit prompts for the host and the client (word +140 = 4 or 5). `OpenPauseByStage` (0x8216C798) opens the pause menu as kind 7 for battle stages (0, 2), 6 for stage types 1 and 3.

### Finish, results, next round

1. `RaceStates::RaceTick` (0x82167610): a car at 0 SP ends it: progress +6104 the reason, +6108 the winner (1 = racer 0 = host, 2 = client). A normal end is posted as message 34.
2. `OnRaceEnd` (0x821644D8): type 8: progress +7244 = the winner's route position, where the next round starts.
3. `ShowKind6Results` (0x8216D7B8): record +3924 (1 host won, 2 client won, 3 draw) is mapped to an outcome for this side: 0 won, 1 lost, 2 draw; `SplitResults::Open(outcome, 1)`.
4. `SplitResults::Draw` (0x822200E0), each frame until exchanged: sends packet 23 (outcome, +7244), the first reliably, then by UDP. Waits for `[0x826C6B0C]` not 255. The **client** then takes the host's result: 0 gives +3924 = 1 and "lost", 1 gives +3924 = 2 and "won", other gives +3920 = 0 and "draw". The host keeps its own. Above 900 ticks: watch state 1, reason 6. The screen closes 210 ticks (7 s) later.
5. `NextMessage` (0x82164B50) counts wins over the records (a draw isn't counted). At `(stages - 3) / 2` wins: 48 (end), else 41 (the next round, from "Place" above).
6. `ModeAfterRace` (0x82150E00): kind 6 goes to mode 12. `ModeType12::Init` picks the screen by `[0x8281611C]`: 0 the battle's results and lobby (screen 9), 1 screen 7.

A side that finishes first ends the other's race through step 1 of the tick, so both reach the results together.

### Disconnects

| Cause | Seen by | Reason |
|---|---|---|
| Host: the peer list is empty; client: `[0x826C7878]` not 0 | `SignInWatch::CheckIdle` 0x8209ED58 | 5 |
| The player isn't in the Live mask `[0x826C795C]` | same | 4 |
| Signed out, or a sign-in changed | same | 0, 1 |
| An invite was accepted (`[0x82816118]` = 1, probably) | same | 2 |
| 30 s without packet 21 or 23 | `StandingStartTick`, `SplitResults::Draw` | 6 |

`Modes::SetChecks` (0x82106868) turns every watch on in the battle; the time attack has two of them off. A failed send also calls `sub_82149DC0` (network manager), which marks the host lost or drops the peer.

The watch's machine at `0x826BAB3C`: 1 start, 2 ask the mode, 3 invite, 4 message, 9 fade, 10 done (5 to 8 read in outline only). State 2 calls the race mode's slots at +32 (vtable `0x82006D28`):

- **Interrupt** `sub_821511B8`(reason): answers 0 ("later") unless the machine at +848 is in state 7 and no race dialog is open. Otherwise it stops the race's updates (mode +167260 = 0) and sets a race flag: 0x8000 (go to the title) for reasons 0, 1, 4; 0x10000 (go to mode 12) for 2, 3, 5, 6. It leaves the session with `sub_82260800` for reasons 0 to 3 (battle only) and 4 (always).
- **ForceExit** `sub_821512F0`: every race machine to its end state, updates on again, `Session::Free`.
- **Resume** `sub_82151388`: both flags cleared, updates on again.

`sub_82260800` sends **packet 9** (leaving) by UDP to the host or every peer, clears the block from `0x826C7828` (60 bytes), the lost word, `[0x826C6AE8]` and the host's address, and calls `sub_8214B330(4108)`.

`ModeAfterRace` then: 0x10000 gives `Session::Free` and mode 12; 0x8000 gives mode 4.

There is no "win by disconnect" in this code: a dropped battle ends with a message and no result.

### What must agree on both sides

| Thing | How |
|---|---|
| Course, wins needed | Packets 24 and 25 before the race |
| Both cars' data | Packets 13 to 15 before the race. Physics tables come from each side's own game files. |
| Start position of round 2 and later | Packet 23 |
| Clock | Packet 21 only, then local ticks |
| SP | Owner's value, in packet 12 |
| Result | The host's, in packet 23 |
| Traffic, rivals | None |
| Random numbers | No need seen: `rand` feeds effects, camera shake and music here (not every caller was checked) |

## 3. Data

| Address | Type | What |
|---|---|---|
| `0x826C5B2C` | ptr | Race data: +0x595E0 racers, +0x59614 racers added, +0x59618 traffic, +0x59620 stages, +0x59AE4 flags, +0xA3AF0 kind, +0xA3AF4 type |
| `0x826C5B30` | ptr[] | Input records by vehicle index, 20 bytes each |
| `0x826C609C` | u32 | Received: race time in ms (-1 none) |
| `0x826C61A4` | f32 x 3 | Received: position (also written locally by `NoteMarkedRacer` 0x82172F90) |
| `0x826C62B4` | f32 x 4 | Received: orientation |
| `0x826C62CC` | 20 bytes | Received: input (also read by the opponent's horn) |
| `0x826C659C` | u32 | Received: SP |
| `0x826C6B04` | u32 | Peer is ready (packet 21) |
| `0x826C6B0C` | u8 | Received round result: 0 the sender won, 1 lost, 2 draw, 255 none |
| `0x826C6B0E`, `0x826C6B10` | u16 x 2 | Received route position, the client's next start |
| `0x826C6B14` | u8 | Course (packet 24) |
| `0x826C6B18`, `0x826C6E18`, `0x826C6FF8` | 764, 480, 640 bytes | The opponent's car (packets 13, 14, 15) |
| `0x826C7280` | u32 | Wins needed |
| `0x826C7308` | list | Peers: +4 begin, +8 end, 384 bytes each (+0 u64 XUID, +8 address, +272 last heard, +296 ready) |
| `0x826C7318`, `0x826C7320` | u64, u32 | The host's XUID and address |
| `0x826C7326` | wide string | The host's name (HUD) |
| `0x826C7670` + 32 x user | | Own user table: +0 u64 XUID, +14 the name |
| `0x826C7824` | u32 | **Host flag:** nonzero on the host |
| `0x826C7878` | u32 | The host is lost |
| `0x82816E3C` | ptr | The Live session block (time attack; the battle only checks and frees it) |
| `0x8281611C` | u32 | Which mode 12 screen to return to |

Race world (`RaceWorld`): +9608 u32 two network cars; +9612 the current snapshot (72 bytes); +9684 the ring (30 x 72 bytes); +11844 its count; +11848 the last buffered time.

A snapshot (72 bytes): +0 16 bytes not written by the sync, +16 u32 time in ms (-1: free), +20 CarInput (20), +40 u32 SP, +44 f32 x 4 orientation, +60 f32 x 3 position.

CarInput (20 bytes): +0 u32 flags, +4 u16 throttle, +6 u16 brake, +8 s16 steering, +10 u16 clutch or handbrake axis, +12 s16 camera stick, +14, +15, +16 u8 rates, +17 u8 kind (1 a wheel), +18 2 bytes.

Race time in packet 12: `RaceTime::FromTicks(progress + 6116)` turned into milliseconds, `((min x 60 + sec) x 1000 + ms)`.

## 4. Messages

A packet buffer: +0 u16 length, +2 u8 id, +3 payload. Sizes count the id and the payload; the length word adds 2 on the wire. Offsets are in the buffer and unaligned.

| Id | Size | Layout | Sender, when | Channel | Effect |
|---|---|---|---|---|---|
| 12 | 73 | +3 u64 the sender's XUID, +11 u64 (`[0x826C7700 + 8 x slot]`), +19 u32 time in ms, +23 CarInput (20), +43 u32 SP, +47 f32 x 4 orientation, +63 f32 x 3 position | Both, every logic tick in the race world (30 a second) | UDP 1000 | `sub_8214A488`, only in session state 4103 and from a known XUID: the "Received" globals above |
| 21 | 1 | none | Both, every tick of state 21 until the peer's | First reliable (TCP 1006), then UDP | `[0x826C6B04]` = 1 |
| 23 | 7 | +3 u8 outcome for the **sender**, +4 u8 never written, +5 u32 route position | Both, every frame of the result screen until exchanged | First reliable, then UDP | 6 bytes copied to `0x826C6B0C` |
| 9 | 1 | none | A side leaving (`sub_82260800`) | UDP | `sub_82149DC0`: the peer is dropped |

Notes:

- Packet 12 isn't filled when no user is signed in (`[0x826C7954]` = 0), but it's still sent.
- Packet 9 is a single unreliable send; a lost one leaves the peer to find out by a timeout.
- Bandwidth: about 75 bytes x 30 a second each way before headers.

## 5. Services needed

The in-race code itself calls no Live function for the battle. It needs from the network layer:

| Need | Used by | On failure |
|---|---|---|
| Send unreliable to the peer (`sub_8214AA70`) | `sub_821743A8`, `StandingStartTick`, `SplitResults::Draw`, `sub_82260800` | The peer is dropped or the host marked lost |
| Send reliable to the peer (`sub_8214AB48`) | `StandingStartTick`, `SplitResults::Draw` | Same |
| Receive before each logic tick | the "Received" globals | Nothing new: the car coasts on its last input |
| Peer list and host-lost word kept current | `SignInWatch::CheckIdle` | Reason 5 |
| Signed-in mask `[0x826C7954]` and Live mask `[0x826C795C]` nonzero for the player | packet 12, `CheckIdle` | No packet 12; reason 4 ends the race |
| Names: own (`0x826C767E` + 32 x user), host (`0x826C7326`), peer | HUD (`sub_82213A70`, `sub_82215520`) | Blank names |

The time attack's result upload and replay go through the session block `0x82816E3C` (`Kind6Menu`, `sub_82293358`): the Live wrappers' area, not read here.

**For the master server:** the race needs nothing from it. Either the two games talk directly, or the server relays packets 12, 21, 23 and 9 without reading them.

## 6. Functions

| Address | Name | Read | Notes |
|---|---|---|---|
| `sub_82269018` | Network battle's race set-up | In full | Only lifted (`src/lifted/batch_038.cpp`) |
| `sub_82260468` | The opponent's car from packets 13 to 15 | In outline | Only lifted |
| `sub_82260800` | Leave the session (packet 9, state 4108) | In outline | Only lifted (`batch_013.cpp`) |
| `sub_821017C0` | `Race::AddRacer` | In full | F 0x1, 0x80, 0x400 |
| `sub_82174D28` | `RaceWorld::Init` | Its network part | Native, `race_world/race_world_init.cpp:324` |
| `sub_82174BC0` | `RaceWorld::Tick` | In full | Native, `race_world/race_stream.cpp:1041`, faithful |
| `sub_821743A8` | Car sync, once a tick | In full | The original runs (`hooks/race_world.cpp:581`) |
| `sub_82174338` | `RaceManager::Stream` | In full | Native; type 8 is `StreamNear` |
| `sub_82172F90` | `RaceManager::NoteMarkedRacer` | In outline | Native, `race_world/race_world.cpp:330`; writes the remote car's position to `0x826C61A4` |
| `sub_8214A488` | Packet 12 received | In full | Only lifted; network manager |
| `sub_8214AA70`, `sub_8214AB48` | Send by UDP, send reliably | In outline | Overridden to do nothing |
| `sub_821654F8` | `RaceStates::SetUpStage` | Its network part | Only lifted (`batch_008.cpp`) |
| `sub_82166B40` | `RaceStates::StageLoadTick` | In outline | Only lifted; no network wait |
| `sub_821643B0` | `RaceStates::OnStandingStart` | In full | Native |
| `sub_821692C8` | `RaceStates::StandingStartTick` | In full | Native, but the battle's wait falls back to the original |
| `sub_82165E20` | `RaceStart::Place` | Its network part | Native, `race_world/race_start.cpp:285-317, 357-362`, faithful |
| `sub_82167610` | `RaceStates::RaceTick` | In outline | Native, `race_states/follow_route.cpp` |
| `sub_82164228`, `sub_821650A0` | `RaceProgress::Damage`, `DrainSp` | Native read in full | Native, `race_states/race_checks.cpp` |
| `sub_821649B8` | `RaceProgress::SetChecks` | In full | Native; the battle: race checks 0x3, entry checks 0x481 |
| `sub_821644D8` | `RaceStates::OnRaceEnd` | Its network part | Overridden, moddable |
| `sub_82164B50` | `RaceStates::NextMessage` | In outline | Only lifted |
| `sub_82150E00` | `RaceMode::ModeAfterRace` | In full | Native, `race_end/race_end.cpp` |
| `sub_821511B8`, `sub_821512F0`, `sub_82151388` | `RaceMode::Interrupt`, `ForceExit`, `Resume` (our names) | First in full, others from their rows | Only lifted (`batch_007.cpp`) |
| `sub_82211E90` | May the race be interrupted | In full | Only lifted; 0 while a race dialog is busy |
| `sub_8209ED58` | `SignInWatch::CheckIdle` | In full | Only lifted (`batch_036.cpp`), as are the watch's state handlers `sub_8209E4F0` to `sub_8209ECC8` |
| `sub_82106868` | `Modes::SetChecks` | In full | Native, `mode_tick/mode_tick.cpp:296-317` |
| `sub_82160AE0`, `sub_8215F728`, `sub_8215FB90`, `sub_82160948`, `sub_821609E0` | `RaceFlow::Init`, `OnSetUp`, `OnState16`, `OnState22`, `OnState23` | Their kind 6 parts | Native, `racer_controllers/racer_controllers.cpp:158, 1219` and nearby |
| `sub_821604C8`, `sub_8215FCA8` | `PlayerControl::Update`, `ReadPad` | Their network parts | Native, same file (`:726`) |
| `sub_8216D7B8` | `RaceHudMachine::ShowKind6Results` | In full | Only lifted |
| `sub_822200E0`, `sub_8221FE70` | `SplitResults::Draw`, `MainPage` | In full, in outline | Native, `race_screens/results.cpp:400, 284` |
| `sub_8216DA40`, `sub_8216D600`, `sub_8216C798` | `OpenRacePause`, `OpenPause`, `OpenPauseByStage` | Network parts, last in full | Kind 6 goes to the originals |
| `sub_8216DB70` | `RaceHudMachine::PauseUpdate` | In outline | Type 7: the session's screen |
| `sub_8220D898` | `PauseMenu::MainPage` | Its network part | Native, `race_screens/options.cpp:98` |
| `sub_822155C0`, `sub_82213A70`, `sub_82215520` | The battle HUD's set-up, own name, opponent's name | First two in full, third in outline | Only lifted (`batch_012.cpp`) |
| `sub_820C4FB8`, `sub_820C5DE8`, `sub_820DAB58` | `CarScene::PlayerModel`, `Draw`, `SceneModel::IsNearPlayerHeight` | Their network parts | Native, `car_scene_draw/lights.cpp:134`, `scene_draw.cpp:826`, `car_draw/car_draw.cpp:312`: on the client the player's car is number 1 |
| `sub_82153A50`, `sub_821596B0`, `sub_821597F0` | `ViewCamera1::Update`, `CameraDirector::OnRaceStart`, `Resume` | Same | Native, `camera_modes/chase.cpp:932`, `director.cpp:638, 710`: same rule |
| `sub_8215C780`, `sub_8215D2B0` | `Car::TickUpdate`, `RaceScene::Update` | Same | Native, `race_update/race_update.cpp:438, 616`: same rule |
| `sub_8228E788`, `sub_820F5740` | `TrackZones::Create`, `Minimap::Draw` | Same | Native, `track_zones/track_zones.cpp:865`, `minimap/draw.cpp:323`: same rule |
| `sub_8210F118`, `sub_8210F820` | `HornSound::Update`, `CarSound::Update3D` | Same | Native, `car_sounds/car_sound_parts.cpp:1112`, `car_sound_3d.cpp:180`; the opponent's horn reads the received input |
| `sub_82176C10` | `RaceSounds::AfterRaceTick` | Same | Native, `race_sounds/race_sounds_ticks.cpp:338`: win or lose music by the host flag |
| `sub_820DF308`, `sub_820DF458` | `PartsPoints::DrawFrontBumper`, `DrawRearBumper` | Not read | Read the type and the session pointer |
| `sub_82290788` | `Achievements::Check` | In outline | Reads network wins from the user table |

## 7. Corrections to existing docs

- `docs/functions/system-services.md`: `sub_8214AA70` and `sub_8214AB48` aren't system link sends. They are the Live battle's peer-to-peer sends, and `sub_8214D7A0` is its receive.
- `docs/functions/race-world.md`: `sub_821743A8` isn't cars put at recorded places. It's the network battle's car sync.
- `race_states/race_states.h:281`, `racers.cpp:290` and `hooks/race_states.h:117`: "the System Link case" is the Live battle.
- `docs/functions/race-screens-unseen.md` and `race_hud_machine/handlers.cpp:866`: kind 6 isn't only the Live time attack; type 8 is the battle. The "id" from +7244 in packet 23 is the winner's route position.
- `0x826C7824` is the host flag. The schemas call it `human_flag`, `second_human`, `two_player`, `followed`, `network_active` and `net_peer_mode`.
- `schema/race_world.h`: `start_byte` (`0x826C6B0C`) is the received result, `marked_racer` (`0x826C61A4`) the remote car's position. `schema/race_states.h`: `settled_word` (`0x826C6B04`) is "the peer is ready".
- `docs/functions/app-start-up.md:61` and `system-services.md:95-97` give session states 0x1000 to 0x100C to "system link and Live code". They are the Live battle's: 4103 (0x1007) in the race, 4108 (0x100C) when leaving.
- `docs/functions/race-loading.md`, `sub_821511B8`: `sub_82260800` leaves the session.

## 8. Gaps, risks and open questions

### Left out or cut off in today's port

| Where (under `itc_recomp/src/`) | What |
|---|---|
| `hooks/race_screens_unseen.cpp:446, 453` | Both sends do nothing: packets 12, 21, 23 and 9 never leave |
| `race_screens/results.cpp:430-447` | Packet 23 is built, never sent. Every battle would end in the 30 s timeout |
| `hooks/network.cpp:30, 152` | No socket is made and the network update is stubbed: nothing is received, masks stay 0. Reason 4 would end a battle at once |
| `race_hud_machine/handlers.cpp:866-880` | No result screen for kind 6 without `--multiplayer_menu_items` |
| `game_modes/game_modes.cpp:845, 896`; `hooks/title_screen_native.cpp:57, 325` | Mode 12 isn't made without the flag |
| `race_states/racers.cpp:204` (used at `hooks/race_states.cpp:236`) | The start handshake is the original's; works once the sends do |
| `race_hud_machine/handlers.cpp:352, 414, 618, 639, 733` | Kind 6 cases fall back to the originals; work, but not native |
| `race_world/race_stream.cpp:1049`, `hooks/race_world.cpp:581` | The car sync is the original's. It writes the vehicle directly, so any host-side cache of a car's pose must be refreshed after it (to be checked in play) |

No native branch was found that gives a wrong answer for the battle: the "which car is the player" rule (host 0, client 1) is kept in all the natives listed in section 6. The one exception is a log: `frame_pacing/sim_step.cpp:103` always notes car 0.

### `--delta_time`

The race world's tick, the car sync and the race clock stay at 30 a second, so matching snapshots by time still holds. The risks:

- **Judder.** Snapshots land only on logic passes; between them the opponent's car is simulated each frame and then snapped. At 144 fps this shows more than at 30. Fix: keep the snapshot as a target and blend the drawn pose over the next frames, or correct the body a share per step.
- **Step length.** The sent pose is the end of the sender's last step, not exactly a tick boundary, and steps of different lengths give slightly different physics. Snapping hides the difference; it can't accumulate.
- **State kept between steps.** `vehicle/vehicle.cpp` (`VehicleSimStep`, latched inputs, status snapshots) and the contact caches aren't told about the snap. Not tested.
- **Slow motion.** Below 30 fps both modes drop ticks (`docs/delta-time.md:81`), and a delta is capped at 1/15 s (`frame_pacing/time_step.cpp:36`). The slower side's clock falls behind for good: it gets snapshots from the future (up to 30 wait in the ring, then new ones are dropped), and the faster side gets ones from the past. A loading hitch or a dragged window does the same once.
- **`SplitResults::Draw` counts frames.** Its 900-count timeout and the sends are per draw (`race_screens/results.cpp:412, 447`; the 7 s before the screen closes are counted in Update, so they keep their length). It is called from the draw message (`RaceHudMachine::ResultsDraw`), which render-only passes also get in a race, and nothing in `src/` holds its counter to the tick. So at 144 fps the 30 s wait probably becomes about 6 s, with 144 packets a second. Count these on logic passes.
- Two players with different `--delta_time` settings should work, since only snapshots are shared.

### Frame interpolation

The old frame interpolation is gone: `interpolation/transform.h` is only the math, used by one test. Nothing smooths the opponent's car today. Those helpers could serve for the blending above.

### Mods

- **Logic mods** (`docs/logic-mods.md`) can replace the physics of every car, `RaceGo`, `RaceEnd` and `CourseRoute`. A physics mod on one side makes that player's own car faster on both screens (the owner is trusted) and the opponent's copy wrong between snapshots. `CourseRoute` on one side puts the two in different races.
- **Data mods** (`docs/data-mods.md`) can replace car specs and the course. Car ids beyond the original ones (planned) would break the opponent's `Car::Refresh`.
- Recommended: refuse mods in multiplayer, or have both sides exchange a hash of the mods and a build version when they join. There is no check of either in the original.
- SP, position and the result are all trusted; there is no cheat protection.

### Suggested for the native version

1. Keep the packets' contents and the 30-a-second rate; add a sequence number and a small queue so two packets in one tick both count.
2. Write the car sync natively with smoothing, and add the velocity to packet 12.
3. Measure the clock difference (a ping) instead of trusting the packet 21 handshake.
4. Don't draw or trust an opponent's car that hasn't been heard from; the original lets it drive on its last input until the timeout.

### Open

- The keepalive timeout that empties the peer list, so how long a silent peer goes on driving: the network manager's area.
- The other 8 bytes of packet 12 (+11, `0x826C7700`).
- Whether the camera, the drawing and the previous-frame matrices show a one-frame streak when the opponent's car is snapped.
- What the player is told for each reason (`sub_82291060`: messages 7, 6, 5, 8, 1, 0): not read.
