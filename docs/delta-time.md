# Delta time: the race simulation stepped every frame

The plan (2026-12-18, on `merged-objects`, not started) for the shader
rework's step 7 (`docs/shader-rework.md`), which replaced a new
interpolation by the user's call: instead of drawing in-between frames by
blending two ticks, the race's simulation runs every frame, stepped by
the frame's time, and the rest of the game keeps its fixed 30 Hz tick. The user's call (2026-12-18): the "no
behavior change" rule is dropped, so the game may change.

## Why

The game never measures time: each pass of `App::Run` is assumed to be
1/30 s (`docs/frame-interpolation.md`, "Fixed time step"). Above 30 fps the
frames between ticks repeat the tick's frame since the shader rework's
step 5 deleted the old interpolation. Stepping the simulation by the
frame's time gives a new pose every frame without keeping and blending two
ticks.

## What steps by delta and what keeps the tick

Only the race's simulation needs delta time (the user's call): the car
physics, the collision world and track collision, the vehicles, and
whatever moves the cars and the camera (the race cameras follow the cars,
so they step with them or they judder against them). The rest keeps the
fixed step and its frame counters: the UI and UI movies, the HUD, the
menus, the race's state machines (laps, positions, the countdown), the AI
drivers' decisions, the player's input (the action mappers, already once a
tick, `docs/pause-menu-fix.md`), the sounds' logic and the scenery's
streaming. Those read whatever state the simulation has reached.

The game runs all of a tick as one update, so in races the logic pass is
split: the simulation's calls every frame, the rest on ticks. Where the
split goes is the call tree under "The timers" below.

The controls are set once a tick (the AI's and the player's) and the
physics integrates them every frame, so input latency stays a tick (reading
the pad every frame could come later).

## The time functions

- `GetTimeDelta()`: the seconds the current frame's simulation step covers,
  set once at the start of the frame; every read in the frame gets the same
  value. Clamped (a hitch or a load mustn't give one huge step; a range
  such as 1/240 to 1/15 s, to be decided).
- `GetTimeScale()`: `GetTimeDelta() × 30`, for what the game counts in
  ticks (a counter's `+= 1` becomes `+= GetTimeScale()`, a per-tick factor
  `k` becomes `pow(k, GetTimeScale())`).
- Main thread only (the game logic); the audio and render threads keep
  their own clocks.
- Behind a flag (`--delta_time`, off by default) while callers are
  converted: off, `GetTimeDelta()` returns exactly 1/30 and the game runs as
  now, so each converted caller can be checked against the state digest's
  baseline (the arithmetic is the same with 1/30 in place of the constant).

## The fixed 30 Hz side: an accumulator

For what keeps the fixed step, an accumulator rather than a modulo test:

- Each frame adds its delta to a counter.
- While the counter is at least 1/30 s, one fixed tick of the 30 Hz side
  runs (UI, HUD, race state machines, AI decisions, input mappers) and 1/30
  is subtracted.
- On frames where the counter hasn't reached 1/30, that side is skipped.
- The simulation runs every frame with the full delta either way.

A modulo test doesn't work: frame deltas rarely divide 1/30 evenly (1/144
doesn't) and frame times jitter, so it would skip or double ticks.

Open: a cap on ticks a frame (after a hitch or a load), and whether the
simulation steps before or after a frame's tick (before: the logic sees the
newest state; after: the tick's controls apply to the step that follows).

## The frame pacer goes

The accumulator decides when the 30 Hz side runs, which is the job of the
frame pacer's tick grid (`src/frame_pacing/frame_pacer.*`, until step 1:
`WaitForNextFrame`, `WaitForNextTick`, `OnTickReleased`,
`RestartTickGrid`; the logic and render-only passes decided in
`renderer_hooks.cpp`), so the pacer is removed. What stays of its work:

- **The frame cap** (`--max_fps`): a plain frame limiter (a sleep before
  each frame), or presenting with vsync.
- **The menus** run on the same loop: drawn every frame, their tick run when
  the accumulator says, with no simulation step. Today they wait for each
  tick and draw at 30 fps (`WaitForNextTick`); this ends that. The menus'
  passes without a tick need checking (UI movie tracks already skip
  render-only passes, `--per_tick_ui_movie_tracks`).

### Step 1's state

Done 2026-12-18: the pacer is gone and the accumulator decides the passes,
with the game's passes unchanged (the flag off and on).

- **New files**: `src/frame_pacing/time_step.h` and `.cpp` (in place of
  `frame_pacer.*`, deleted).
- **The time functions**: `frame_pacing::GetTimeDelta()` (exactly
  `1.0f / 30`, bit for bit the game's `[0x820029EC]`, unless `--delta_time`;
  then the time since the last pass's start, clamped to 1/240 .. 1/15 s)
  and `GetTimeScale()` (`GetTimeDelta() × 30`, exactly 1.0 with the flag
  off). Nothing reads them yet.
- **The flag**: `--delta_time`, off by default. For now it changes only
  what the two functions return.
- **The accumulator** replaces the tick grid: `TimeStep_WaitForPass(in_race,
  skip_tick_wait)` (replacing `WaitForNextFrame`, `WaitForNextTick` and
  `RestartTickGrid`) sleeps and says whether the coming pass is a logic
  pass, and `TimeStep_StartPass(logic_pass)` (replacing `OnTickReleased` and
  `OnFrameStarted`) takes the tick off the accumulator, sets the delta and
  logs `--log_fps` (the same line). The accumulator is real time since the
  current tick's slot, in integer clock units, so every decision is the old
  grid's: an overdue tick first, at most one tick a pass, a backlog of up
  to one tick caught up and more dropped (counted as a grid restart).
- **The frame cap** (`--max_fps`): a plain limiter in the same function,
  the next frame slot counted from the last pass's start; in races a tick
  due before it wins.
- **The menus** still wait for each tick (30 fps), unpaced under
  `--skip_intro` before the first race; drawing them every frame is for
  later.
- **What else moved**: `SleepUntil` (Windows and POSIX), `max_fps`,
  `log_fps` into `time_step.cpp`; `kTickPeriod` and `kTicksPerSecond`
  namespace constants in `time_step.h`. `TickProgress`, `TickGridTime` and
  the `FramePacer` class are deleted (no users).
- **Checked** against a baseline from the build before (a swarm,
  `delta-time-step1`): two attract races' state digests the same tick for
  tick (871 ticks; one more with `--delta_time=true`), 0 of 150 dumped
  frames differing, the capped pacing the same (150 fps, 30 ticks/s), the
  uncapped within its run-to-run spread, a boot through the movies to the
  title screen at 30 fps, no error lines; the user clicked through the
  menus during the boot run and they stepped correctly.

## Left for later

- **Recorded inputs** (the user's call, 2026-12-18: fix later): attract
  races, the replays and the replay theater feed inputs tick by tick into a
  simulation that now steps by varying amounts, so they won't play back the
  same race. Until fixed they need the fixed step (the flag off).
- The state digest and frame dumps against a baseline only check "the same
  as before": with the flag on, the game changes by design.

## The timers

Every place in the race simulation's per-tick code that assumes the fixed
step was found by a swarm (2026-12-18, `find-sim-timers`), in four areas:
car physics, vehicle and collision, race cameras, and the race tick with
the AI. Each area was read by one agent and checked by another, which
confirmed or reclassified every finding (none were refuted) and added what
the first missed. **The full list, with file, line, function, kind, value,
what it does and how to convert it, and each area's call tree:
`docs/delta-time-timers.md`** (155 entries: 133 findings, 22 added by the
checkers). What follows is the summary a plan needs.

### Where the simulation runs in a tick

The race mode's Update handlers run on logic passes, in this order
(driving; `docs/pause-menu-fix.md`'s lists): the rival logo cutscene
(`821594B8`, the camera director), `RaceOverlays::OnUpdate`,
`RaceFlow::OnState7` (the racer controllers: the pad read and
`AiDriver::DriveCar`, filling the input records at `0x826C5B30`),
`RaceStates::FreeRunTick` (race progress), `RaceHudMachine::PreRaceUpdate`,
**`RaceWorld::Tick` `sub_82174BC0`** (the simulation), and
`RaceSounds::IdleTick`. The race states and the HUD run between the input
and the simulation and read the previous tick's state; the sounds after.
`RaceScene::Update` (`Car::TickUpdate` `sub_8215C780`, the vehicle's pose
copied to the car's draw block) runs once a tick after the race states.
`GameMessages::Dispatch` drops Update on render-only passes (except
`8215E150` and `82159948`), and `Modes::Tick` runs every pass.

`RaceWorld::Tick` (`src/race_world/race_stream.cpp` ~1038-1084): `Stream`
(logic: streaming, and unspawned racers moved along the route by tick
counting), `AiDrivers::UpdateAll` (the AI's perception, logic), then the
simulation:

1. `RaceManager::TickVehicles` `sub_821714D8`: `Vehicle::Tick`
   `sub_820C3020` (`src/vehicle/vehicle.cpp` ~1250) for each racer, traffic
   included (traffic cars are in the racers' list; no separate traffic
   tick). **Two physics steps a tick of 1/60** (`[0x82601838]`, .data,
   `G::step_seconds()`), each `ApplyInput`, `PhysicsStep` `sub_820B6498`,
   `UpdateTrackPositions`; then `VehicleStatus::Update` `sub_820C23E8`.
   Inside each step, **10 substeps of 1/600** (`substep_dt` and
   `substep_count`, set by `Vehicle::Reset` `sub_820B0EE8` from
   `[0x820029E4]`).
2. `TrackCollision::Tick` `sub_820FF050` -> `CollisionWorld::Update`
   `sub_820B92C8`, **once a tick with 1/30** (`[0x8260327C]`, .data,
   `G::tick_step()`, set at run time; 0 when the cars don't collide), after
   both vehicle steps. Then the contact flags (logic).
3. `RaceManager::RefreshVehicles` `sub_82171560` -> `Vehicle::RefreshFromBody`
   (no time terms).

The cameras run from the camera director (`CameraDirector::Update`, behind
`hooks::CameraModesUpdate` in `frame_pacing/per_frame_logic.cpp`'s entry
`821594B8`): on render-only passes only the rival logo is redrawn
(`--redraw_rival_logo`), so a per-frame camera step needs its own call
there or a new hook, not Update delivered more often. The director mixes
input, view switching and streaming with the camera updates: slot 0's
update and `Viewport::Update` are what would move to the frame.

### What converts, by kind

- **The steps** (most of the physics): the car physics is mostly written in
  seconds (`h->dt`, `h->substep_dt`, `RigidBody::Integrate`'s dt), so most
  of it converts by feeding the frame's delta through `Vehicle::Tick`'s
  loop and `BeginStep`: n = ceil(delta × 60) steps of delta / n, keeping
  each step at most 1/60. `substep_dt` must stay `dt / substep_count` (it's
  a fixed 1/600 today): `SuspensionSpring`'s -dv/dt and
  `AccumulateTireForces`' averaging (`substep_dt / dt`) assume it, and
  `UpdateTireForces`' minimum slip speed is 0.0006 / `substep_dt`.
- **Per physics step without dt** (these scale by dt × 60, since the step
  is 1/60, not by `GetTimeScale()`): traction control's counter (±1 a step,
  30 steps), the clutch's +0.05 a step, the nitrous drain, the turbo's
  spool (×0.1 toward the target) and blow-off (-3.0 / +throttle),
  `steering_smoothed` (half kept a step; read by `race_update.cpp` for the
  front wheels), the engine shake's phase, `TurnWheels`' per-step angle
  limit, the tire wear's per-step cap, the CVT ratio's per-step slew
  (one-gear cars), and the drivetrain's smoothed rpm `unknown_2224` (per
  1/600 substep: dt × 600).
- **The collision world** needs only its schedule: it must run after every
  simulation step with that step's dt (today once a tick over both
  steps), then `RefreshVehicles`. Inside it everything is in seconds (the
  pair clock `[0x826C2D80]`, the last step `[0x826C2D84]`,
  `CollisionPair::NextCheckTime`) or impulses (`ApplyImpulses(body, 1.0)`,
  positional push-outs). The world's stored 1/30 at +4 is never read.
- **The cameras** (no 1/30 anywhere in them): the chase camera's orbit
  smoothing (`ChaseCamera::Follow` `sub_82153640`, a quaternion blend of
  0.07 a tick) and its pull back (`ChaseCamera::Update` `sub_82154808`: a
  speed change in km/h per tick against ±0.1, ±0.04 a tick, a 10% decay
  clamped to 0.02 a tick; its state in globals `0x826D8224` and
  `0x826D8228`, shared by the TV view's fallback chase camera). Views 1
  and 2 (in-car, bumper) and the TV camera are positional: they just need
  to run after each step. No FOV change with speed, no TV switching timer
  (shots switch by route position).
- **Kept on the tick** (logic; convert "no"): the AI (perception, decisions
  and its per-tick integrators: steering and pedal slew 0.2 a tick, the
  stuck counter; held between ticks like a pad sampled at 30 Hz),
  `Vehicle::GetDistancePerFrame` `sub_820C0150` (1/30, only 30 Hz race
  progress reads it: don't switch it to `GetTimeDelta()`), the race states,
  `TrackCollision`'s off-ground counter, the intro camera's 30-tick shots
  and the cutscene's tick-baked camera animations (they set the race data's
  +0x59AE4 bit 0, which the race states read), and the recordings.
- **Fixed-step runs that must stay fixed**: the `Settle` loops
  (`race_start.cpp` ~119: 30 or 300 ticks in one call at load, standing
  starts and rolling starts; car 0, no `RefreshVehicles`) and the one-off
  placement step of a streamed traffic car (`[0x826193C8]`, 1/60).

### Tangled places (where a split is needed)

- `Vehicle::Tick` clears the input's edge flags (0x1, 0x2, 0x10000: shift
  up and down, the nitrous toggle) after the first step, so they act once a
  tick; with a varying step count they must still act once (and below 30
  fps, two ticks before one step must not lose one). The automatic shift
  request 0x2000 is never cleared.
- `VehicleStatus::Update` is tick logic (wrong way, odometer, gauges,
  temperatures) but writes two physics inputs: `brake_efficiency` (+2432,
  worn by distance braked with 1/30; read by `BrakeTorques`) and
  `oil_factor` (+2428, read by `UpdateEngineTorque`). They drift slowly, so
  they may stay on the tick (unsure).
- One-step pulse flags raised in the physics step and read once a tick by
  the car sounds and race overlays (backfire, `blow_off_open`,
  `unknown_2281`/`2282`/`2248`): they need latching across a tick's steps.
  `UpdateTurbo`'s blow-off both changes boost and triggers the sound.
- `AiDriver::ReadVehicle` (AI, tick) reads `inverse_dt` from `BeginStep`
  (yaw = angular velocity × `inverse_dt` × -1/60 `[0x82008E60]`): with a
  varying step it must read a fixed 60 or the step must not leak into it.
- The contacts: `CollisionWorld::Update` discards the contact list every
  update, and `TrackCollision::Tick`'s contact flags, `CountHits`,
  `Damage` and `RaceStates::RacersStill` (30 still ticks at standing
  starts) read them once a tick: with several world updates a tick they
  must accumulate.
- `Camera::ShakeRandom` (above 150 km/h) draws twice an update from the
  game's shared `rand()` seed: stepped per frame, it changes the random
  sequence the logic sees; draw once a tick or give it its own generator.
- Pause: `RaceWorld` goes to state 24, where nothing ticks: the per-frame
  simulation must not run there.

### Constants in .data the .rdata scan misses

`0x82601838` 1/60 (the vehicle's step), `0x8260327C` 1/30 (the collision
world's step, set at run time), `0x826193C8` 1/60 (the traffic placement
step), `0x82617730` 1/30 (`ReactToOthers`), `0x826193A4` 1/30
(`TickFraction`); in .rdata, `0x820029E4` 1/600 (the substep),
`0x82008E60` -1/60 (`ReadVehicle`'s yaw scale), `0x820099D4` 1.542857 =
30 × 3.6 / 70 (`MoveUnseen`'s ticks per meter at 70 km/h).

### Not covered

Each area's "Not read" in `docs/delta-time-timers.md`: mostly other areas'
functions, plus the glow's and screen objects' speed setters fed from
`RaceScene::Update` (any smoothing in them unknown) and the camera
director's order against the physics within a tick (unverified).
