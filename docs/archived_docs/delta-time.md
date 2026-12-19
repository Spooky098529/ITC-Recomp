# Delta time: the race simulation stepped every frame

The plan (2026-12-18, on `merged-objects`, merged into `main` the same day;
steps 1 to 3, the physics audit and the unit tests' fixes done, see their
states below; `--delta_time`, off by default) for the shader rework's step 7 (`docs/archived_docs/shader-rework.md`), which replaced a new
interpolation by the user's call: instead of drawing in-between frames by
blending two ticks, the race's simulation runs every frame, stepped by
the frame's time, and the rest of the game keeps its fixed 30 Hz tick. The user's call (2026-12-18): the "no
behavior change" rule is dropped, so the game may change.

## Why

The game never measures time: each pass of `App::Run` is assumed to be
1/30 s (`docs/archived_docs/frame-interpolation.md`, "Fixed time step"). Above 30 fps the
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
tick, `docs/archived_docs/pause-menu-fix.md`), the sounds' logic and the scenery's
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
  value. Clamped (a hitch or a load mustn't give one huge step): 1/1000 to
  1/15 s (`kMinDelta`, `kMaxDelta` in `frame_pacing/time_step.cpp`).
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

Decided since: at most one tick a pass, a larger backlog dropped
(`frame_pacing/time_step.cpp`). Open: whether the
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
  then the time since the last pass's start, clamped to 1/240 .. 1/15 s;
  1/1000 .. 1/15 since step 2)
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

### Step 2's state

Done 2026-12-18 as a prototype, checked in attract races (below): with
`--delta_time=true`, in a race, the simulation runs on every main-loop
pass stepped by `GetTimeDelta()`, and the rest of the race keeps the logic
passes. With the flag off every path is the one before (the split
functions are new code beside the originals, which are unchanged).

- **What steps every pass**: n = ceil(delta × 60) steps (at most 1/60
  each; `SimStep_Count`, an epsilon keeping a jittery 1/30 at 2) of delta /
  n, each: every racer's `ApplyInput`, the edge flags' clear, the physics
  step and `UpdateTrackPositions` (`vehicle::VehicleSimStep`, one iteration
  of `Vehicle::Tick`'s loop), then the collision world's update with the
  step's dt (`track_collision::TrackCollisionWorldStep`, `TrackCollision::
  Tick`'s world part), then `RaceManager::RefreshVehicles`
  (`race_world::SimSteps`). After the steps, the race camera's own update
  (`camera_modes::DirectorCameraUpdate`: the cameras' slot 0 and
  `Viewport::Update`, split out of the end of `DirectorUpdate`; views 0, 1,
  2 and 4 only) and the pose copied to the cars' draw blocks
  (`Car::TickUpdate` with `with_logic` false: no model remade, no pool index
  released).
- **Where it runs** (the design's "shape B"): on a logic pass,
  `RaceWorld::Tick` (`race_stream.cpp`) runs the pass's steps in place of
  its three simulation calls, and the camera and the pose copy run where
  they always ran, later in the same pass (the director's and
  `RaceScene::Update`'s own calls), so the logic pass keeps its order:
  input, simulation, camera, race states, scene. On a render-only pass,
  `SimStep_BeforeDraw` (`src/frame_pacing/sim_step.cpp`), called by the
  dispatch just before Draw (`game_messages.cpp`), runs the steps, the
  camera (`hooks::CameraModesSimStep`) and the copy
  (`hooks::RaceUpdateSimTickUpdate`). Once a pass either way, before the
  pass's Draw.
- **When it runs on render-only passes**: only when the latest logic pass
  ran `RaceWorld::Tick` on the same dispatcher (the notes,
  `SimStep_NoteWorld`, `NoteDirector`, `NoteScene`, cleared when a logic
  pass starts) and the world is still in state 7. The pause (state 24) and
  the race's end are delivered after the logic pass's Draw, so the state
  check keeps the next render-only passes from stepping into them; menus and
  loading make no notes. The camera runs only if the director's update ran
  on that logic pass, the copy only if `RaceScene::Update` did.
- **What stays on the logic passes**: `RaceWorld::Tick`'s `Stream` and
  `AiDrivers::UpdateAll`; the status snapshot (speed and route position,
  `VehicleTickSnapshot`, before the steps) and `VehicleStatus::Update`
  (`VehicleTickStatus`, after them: once a tick, now after every racer's
  steps and the world update rather than per racer before the world);
  `TrackCollision`'s contact flags and off-ground counter
  (`TrackCollisionFlags`, from the last world update's contacts); the racer
  controllers; the director's input, view switching, `SetMode` and TV
  tracking; the race states, HUD, sounds, overlays and the rest of
  `RaceScene::Update`.
- **Two step-3 changes the prototype needed** (in `VehicleSimStep`):
  `substep_dt` is set to dt / `substep_count` around the physics step and
  put back after (with 1/600 kept, the suspension's -dv/dt and the tire
  forces' averaging would see the wrong span), and `BeginStep`'s `dt` and
  `inverse_dt` are pinned back to the fixed step's after it
  (`AiDriver::ReadVehicle` reads `inverse_dt` once a tick for the AI's yaw;
  the pin also leaves `Settle` and the placement steps their values).
- **Untouched fixed-step runs**: `Settle` (`race_start.cpp`), the lifted
  entries of `Vehicle::Tick` and `TrackCollision::Tick`, `StreamTraffic`'s
  and `GiveVehicle`'s placement step: they call the unchanged originals
  (`VehicleTick`, `TrackCollisionTick`, `VehicleApplyInput`'s four-argument
  form, which passes 1/60).
- **The simulation's clock follows the logic's** (`TimeStep_StartPass`,
  fixed after the first check): with the flag on, `GetTimeDelta()` is how
  far a clock reading the logic passes run × 1/30 plus the current tick's
  elapsed part (the accumulator, at most a tick) has moved since the last
  delta handed out, at most 1/15 s. Under 1/1000 s it's 0 and banked for
  the next pass (no step that pass: uncapped at ~1,400 fps the passes step
  every other time), where the first version raised every delta to the
  floor and simulated ~1.37 s a second. Below 30 fps, when the accumulator
  drops the backlog, the simulation drops it too, where the first version
  stepped the clamped 66.7 ms a tick (twice the logic's time). Checked: the
  deltas add up to the ticks' time within one tick over a whole race
  (uncapped, at 144, and through a frame dump's 12 fps stretch: 33.333 ms
  a logic pass).
- **The notes cleared when the mode changes** (`SimStep_OnModeChange`, from
  `Modes::Tick` before the old mode is deleted), and the world checked to
  be one of the delivering dispatcher's machines before a render-only pass
  steps it, so a race mode torn down between logic passes is never stepped.
- **The cockpit needles** are placed on the car's draw-block world every
  pass with the flag on (`hooks/cockpit_dials.cpp`, `InputsFor`; the gauges
  stay per tick), so they don't lag the dash in the in-car view.
- **Smaller changes**: `frame_pacing::DeltaTimeOn()`;
  `GameMessages_CurrentDispatcher()` (the dispatcher being delivered,
  nesting-safe).
- **Checked** (2026-12-18, `itc_recomp/out/delta_time/step2/` and
  `step2_fix/`): flag off, the state digest tick for tick and a 150-frame
  dump the same as before; flag on, attract races at 144 and uncapped and
  a boot through the intro with no errors, the car moving on every
  render-only pass. Flag on at 30 fps the digest differs from the flag off
  from the first ticks by design (the collision world now updates after
  every step, the status after the world). At the 144 cap a logic pass's
  delta is ~5.3 ms against ~7.0 for render-only passes: step 1's pacing
  (the tick comes due between frame slots), not a drift.
- **`--log_sim_steps`** (off by default): once a second, by pass type
  (logic, render-only), the passes, their mean delta and the steps run,
  the render-only passes skipped (not simulating, or the world's state not
  7), and a line with the last 6 passes (number, type, delta, n, the
  followed car's body position), so a log shows the car moving on
  render-only passes.

Known not done (step 3, as met):

- The per-step constants without dt: traction control's counter, the
  clutch's +0.05, the nitrous drain, the turbo's spool and blow-off,
  `steering_smoothed`, the engine shake (its impulse scales with dt too),
  `TurnWheels`' limit, the tire wear's cap, the CVT's slew, `unknown_2224`
  (per substep, and substeps now vary), `UpdateTireForces`' minimum slip
  (0.0006 / `substep_dt`), `SolvePairs`' vertical push-out quarter (now n
  times a tick).
- Uncapped, the simulation's steps shrink to ~0.7-1.4 ms (12 times as
  many as at 60 Hz), so the per-step constants above weigh most there: the
  uncapped race trails the 144 one by ~25 m after 27 s (the 144 one the
  flag off by ~12 m).
- The chase camera's smoothing (0.07 a call), its pull-back thresholds on
  the speed change a call (`0x826D8224`, `0x826D8228`) and the shake now
  apply per pass: tighter at high frame rates. The TV view's shot change
  and filter pick can now happen on a render-only pass (its `rand` draw
  there discarded by `--game_rand_by_tick`).
- Contacts aren't accumulated: the tick's flags, `CountHits`, `Damage` and
  `RacersStill` see only the last world update's. Pulse flags (backfire,
  `blow_off_open`, `unknown_2281`/`2282`/`2248`) aren't latched: only the
  last step's reaches the sounds and overlays. The automatic shift request
  0x2000 acts every step.
- `brake_efficiency` and `oil_factor` still wear on the tick.
- Render-only passes don't update what reads the tick's state: the race
  overlays (the marker above opponents and the light trails record with the
  logic pass's camera and slot 4's positions, and record during Update,
  before a pass's step: a pass behind), the cockpit dials' gauges (read on
  logic passes only; their placement follows the car), `RaceScene::Update`'s
  lights and camera passes (probably the headlight beam, not yet looked at
  in a frame), the motion blur's
  view-projection pair (moved only on logic passes: its length grows
  through a tick), the look-back (+380, used by the logic pass's camera
  only: holding it flickers at 30 Hz). The intro (view 3) and cutscene
  (view 5) cameras stay at 30 Hz against a smoothly moving car.
- Recorded inputs (attract races, replays, the theater) diverge with the
  flag on (already "Left for later"; the replays and the theater are
  fixed since, "Replays" under "Delta time fixes").
- The state digest and the frame dumps differ by design with the flag on;
  `--find_per_frame_state` and `FrameStateDiff` don't wrap the new step.

**The user's drive** (2026-12-18, `itc_7644`, `--delta_time=true` at 144
fps): the menus, pausing, the pause menu and the HUD fine; 30 logic and
121 render-only passes a second in the race, a step each, no errors. But
the handling felt broken (the per-step constants without dt now act about
2.4 times as often: 7 ms steps instead of 1/60; the 0x2000 shift request
every step), and the car interior juddered a lot, and the headlights and
light trails juddered and lagged behind the car: only the body, the wheels
and the camera move every pass, and what's drawn from the car's pose
(interior and accessories, the lights and projectors from
`RaceScene::Update`, the race overlays recorded during Update before the
step) still comes from the tick's pose. Step 3 is split for it: **3a** the
handling (the per-step constants, the 0x2000 request), **3b** every
consumer of the car's pose computed on the tick for drawing moved to every
pass after the step (to be listed first: the timers swarm covered only the
simulation).

### Step 3a's state

Done 2026-12-18 (built and driven the same day, the user's drive at 144
fps): the handling's per-step values
without dt scale with the step. With `--delta_time=false` nothing changes:
`VehicleSimStep` (run only with the flag on) opens a
`car_physics::DeltaStepScope` around the physics step
(`src/car_physics/step_scale.h`), and each conversion takes the original's
constants and arithmetic unless `DeltaStep()` (so the flag on's fixed-step
runs, `Settle` and the placement steps, keep them too). The scale is
`StepScale()` = dt × 60 a physics step (1.0 at 1/60, ~0.42 at 144 fps, at
most 1), `SubstepScale()` = `substep_dt` × 600 a substep (`substep_dt` is
dt / 10 with the flag on, set by `VehicleSimStep`).

- **Traction control** (`TractionControl`): the counter is a float kept
  beside the vehicle (`DeltaStepState`), moved by ± the scale and kept to
  0 .. 30; the field (a `u32` the replay snapshots copy) holds its whole
  part, and a field that no longer matches (a snapshot's restore) is taken
  back; the cut is 1 - the float / 30. `DeltaStepState` is kept by the
  vehicle's address and erased by `Vehicle::DestroyPhysics`, so a vehicle
  made later at that address doesn't inherit it.
- **The clutch's** +0.05 a step (`UpdateGearbox`, both ramps): 0.05 × the
  scale. **The CVT's** slew bounds (×0.99654 and ×1.00347 a step):
  raised to the scale.
- **The nitrous drain** (`UpdateEngineTorque`): the throttle × the scale.
- **The turbo** (`UpdateTurbo`): the spool's 0.1 and the cap's 0.4 (also
  the cap's pull after the blow-off's cut) as 1 - pow(1 - k, scale); the
  blow-off's cut, a factor of boost a step (1 + (factor - 1) × 0.4: its
  target moves with boost), raised to the scale; the blow-off's -3.0 and
  + throttle × the scale; its opening test still looks two 1/60 s steps
  ahead (a threshold).
- **`steering_smoothed`** (`UpdateSteering`): pow(0.5, scale) kept, the
  rest the clamped steering.
- **The engine shake** (`UpdateAero`): the original's shake runs once each
  whole 1/60 s step owed (a float of steps owed beside the vehicle), its
  push × 1 / the scale (a force over the shorter step: the same impulse).
- **`TurnWheels`' limit**: the step's angle reshaped as a 1/60 s step's
  (divided by the scale, reshaped, multiplied back).
- **The tire wear's cap** (`UpdateTireWear`): 0.05 × the scale (the wear
  itself has dt).
- **`unknown_2224`** (`UpdateDrivetrain`, a substep's): pow(0.2, the
  substep scale) kept, the rest +2220.
- **`UpdateTireForces`' minimum slip** (0.0006 / `substep_dt`): 0.0006 /
  (1/600) = 0.36 m/s, as at the fixed step (shorter substeps raised it to
  ~0.86 m/s at 144 fps and ~8.6 uncapped).
- **`UpdateBackfire`'s cap** (5 + 4 × dt × count): 1/60 s in place of dt
  (the charge runs down by dt a step, so its hold above 5 kept 4 × count
  steps, not seconds).
- **`UpdateBrakeHeat`'s fade build-up** (dead state): × the scale.
- **The automatic gearbox's request 0x2000** stays in the input record for
  every step of the tick, as `VehicleTick` keeps it for both of its steps
  (first cleared after the tick's first step with the edge flags; changed
  by the physics audit below: `UpdateGearbox` clears +2286 every step, so
  the request holds it for the whole tick).
- **`dt` and `inverse_dt`** stay pinned back to 1/60 and 60 after each
  step: `AiDriver::ReadVehicle` keeps its fixed 60 for the yaw, and nothing
  else reads them between steps (`ApplyInput` takes the step's dt).

Left: the pulse flags' latching (backfire, `blow_off_open`,
`unknown_2248`; `unknown_2281`/`2282` have no reader outside the step, see
the physics audit); the edge flags below 30 fps (two ticks before one
step); `brake_efficiency`
and `oil_factor` on the tick; the physics step's lifted fallback (taken
only when the collision world's callback isn't known) runs unscaled.

### Step 3b's state

Done 2026-12-18 (built and driven the same day): what's drawn from the cars'
pose follows them on every pass. Most of it already did: `Car::TickUpdate`
rewrites the draw block (+16's world, the wheels, +696 to +720) on every
pass, and every car part, the headlight projectors, the car lighting's
slots, the shadows and the minimap's markers are built from it at draw
time. What lagged was the camera and the race overlays. With
`--delta_time=false` nothing changes (each change is behind
`DeltaTimeOn()`, or runs only from delta time's own per-pass code).

- **The camera passes** (the likeliest cause of the interior's judder):
  they were set from the viewports only by `Scenery::Update` (logic passes,
  in `RaceScene::Update`) and `RecordHeadlightProjectors` (inside
  `Scenery::Draw`, after `CarScene::Draw`), so on render-only passes the
  cars (every part's matrices, the lamps' glows, the paint's view and eye,
  the mirror's pass 3, the reflection map's 4 to 9) were drawn with the
  last Draw's camera, one pass behind. `SimStep_BeforeDraw` now runs
  `Scenery::Update`'s pass loop alone after the camera's step
  (`course_scenery::RefreshCameraPasses`, split out of `Update` unchanged,
  behind `hooks::CourseSceneryRefreshCameraPasses`; the table at
  `0x82602F80` covers passes 0 to 10, 13, 16 and 19), also on passes whose
  delta is banked (no step).
- **The race overlays' order**: on a render-only pass their recording runs
  in Update, before Draw, so `SimStep_BeforeDraw` is also called before
  the render-only Update's handlers (`game_messages.cpp`; once a pass:
  Draw's call finds it ran).
- **The overlays' camera**: on a render-only pass that stepped, the passes
  just set are kept for the recording instead of the logic pass's
  (`SimStep_CurrentCameraPasses`, a bit a pass; the rest still put back as
  the logic pass had them, then everything as Draw left it).
- **The marker above opponents**: moved for the recording by its car's
  body movement since the logic pass (`OverlayTick`, the cars' positions
  noted after the logic pass's updates), its camera position (+272) by the
  followed car's, then put back (`per_frame_logic.cpp`).
- **The light trails** (`ParticlesB`, the head and tail lights' particles,
  points 4-7): `ParticlesB::Update` moves each particle by its velocity
  (+16) once a tick; for a render-only recording every particle is moved by
  that times the tick's share simulated so far (`SimStep_TickFraction`),
  then put back. No emission, `rand` or counter on render-only passes.
- **The motion blur's previous view-projection**: on a render-only pass
  that stepped (no history reset), taken between the pair (+8144 at 0,
  +8080 at 1) by the tick's share, so the blur stays a tick long instead
  of growing to two through each tick (`post_effects/record.cpp`).
- **The cockpit dials' gauges** read on every pass (`InputsFor`), since
  `TickUpdate` writes them on every pass.
- **The look-back**: `DirectorCameraUpdate` sets view 0's state again when
  the latest `DirectorUpdate` did (the tick's button 0x80), so holding it
  no longer flickers at 30 Hz.

Left (ranked by what's seen):

1. Check it in a drive and with `--log_camera_pass_records`: which passes
   are set where (a pass outside the table that the cars use, if any, would
   still be one Draw old).
2. The light sprites (`UpdateLightSprites`, points 4-7) aren't moved:
   `LightSprite::Show` never ran in play (the vehicle's +2504 stays 0).
   The skid-mark `Trail` and the exhausts' `ParticlesC` keep their tick
   positions (rare, and small).
3. The marker and the trails are moved by translation only (the car's
   turn within a tick isn't applied to the marker's offset).
4. The glow's and the screen objects' speed (`RaceScene::Update`'s
   follow) are set once a tick; not checked whether they step.
5. The intro (view 3) and cutscene (view 5) cameras: fixed on
   `delta-time-fixes` (they move with the cars every pass; driven, see
   "The intro and cutscene cameras" below); `Scenery::Update`'s visible lists use the
   tick's eye.

### The physics audit

Done 2026-12-18 (built, then driven: handling correct at 144 fps): a
second pass over every line of
the per-step physics, the collision world and the step loop, after the
drive found turns too fast and "some of the physics off" (the first
swarm's list had missed `UpdateTireForces`' minimum slip). With
`--delta_time=false` nothing changes: each change takes the original's
arithmetic unless `DeltaStep()`, or lives in code that runs only with the
flag on (`VehicleSimStep`, `TrackCollisionWorldStep`,
`TrackCollisionFlags`). The collision world now runs inside a
`DeltaStepScope` too (opened by `TrackCollisionWorldStep` around
`CollisionWorldUpdate`), with its own scale, `car_physics::g_world_share`
(`step_scale.h`): the update's step × 30, its share of the original's
once-a-tick (1/30 s) update, taken before dt is zeroed for cars that
don't collide. `h->dt` and `StepScale()` don't apply there (dt is pinned
back to 1/60 after the vehicle step).

The fixes:

- **The rev limiter** (`vehicle_update.cpp`, `UpdateEngineTorque`): the
  step that reaches the limiter's rpm sets the 0.05 s timer and keeps the
  throttle; the throttle is cut while the timer runs. That free window was
  one step long, so on the limiter the engine got ~25% throttle at 1/60,
  ~11% at 144 fps and ~2% uncapped. Now the timer is set 1/60 - dt above
  0.05 and the throttle is cut only once it's below 0.05: the free window
  stays 1/60 s at any step (exactly the original's 1 on, 3 off at 1/60).
- **The turbo's spool with the throttle on** (`UpdateTurbo`): its target
  is boost + pressure, so the 0.1 is an increment of 0.1 × pressure a 1/60
  s step, not a lerp: now 0.1 × the step's share (the pow form stays for
  no throttle, toward the fixed floor; the lerp form spooled ~3% fast at
  144 fps, ~5% uncapped). Above the cap with the throttle on, a 1/60 s
  step's add-then-pull map (excess e → 0.6 e + 0.06 pressure, settling at
  0.15 × pressure) is applied as its fractional iterate, cap + E + 0.6^s
  (e - E), so the settling point doesn't drift with the step (the split
  form settled at ~0.18 to 0.20 × pressure).
- **The tip correction** (`ApplyForces`): while tipped (wheels down more
  than ~26° from world up, or in the air), the angular velocity is set (not
  added to) every step, so the spin torques build never carries over: the
  step keeps only torque × dt. The original's was the set spin + torque /
  60 (in inverse-inertia units). When the set ran this step, the body's
  torque is divided by the step's share before `Integrate`, which gives
  the original's spin, turned over this step (2.4× to 17× stronger turning
  and righting while tipped than before the fix).
- **The at-rest contact test** (`UpdateAtRest`): a contact's strength is
  the world update's impulse, and for a resting or sliding contact that's
  the force × the world's step: ~1/5 of the original's (one update a tick)
  at 144 fps, ~1/33 uncapped, so contacts read as weak (< 70) far more
  easily and slow cars froze at rest. The strength is now divided by the
  step × 30 before the test (the scale is × 30, not × 60: the original's
  world update followed two 1/60 s steps).
- **The at-rest speed** (`UpdateAtRest`, 0.08 m/s): the speed a stopped
  car regains in a step (gravity along the slope × the step) is per step,
  so on short steps no slope ever beat it and cars on steep slopes stayed
  frozen. Now 0.08 × the step's share (the slopes a car rolls away on stay
  the original's). To watch in a drive: a car should still settle at rest
  on flat ground uncapped (a threshold of ~0.004 m/s there).
- **The engine shake in +80/+84** (`UpdateAero`, `ApplyForces`): the
  shake's push on wheels 0 and 1 is scaled up by 1 / the step's share (the
  same impulse over the shorter step); that inflated force also went into
  the ground-frame sum `unknown_80`/`84` are made from (read by
  `UpdateTorqueSplit`'s mode 2). The part above the 1/60 s push is kept in
  `DeltaStepState::shake_extra` and taken back out of the sum.
- **`steering_smoothed` on tan's error path** (`vehicle_physics.cpp`,
  `PhysicsStep`): when the native `UpdateSteering` refuses and the lifted
  original runs, its halving is redone from the value before as the native
  one does (pow(0.5, the step's share)). Never seen in play.
- **`DeltaStepState` at set-up** (`vehicle_physics.cpp`, `SetUp`, under
  `SetUpPhysics` and `ResetPhysics`): erased, so a respawn's or
  placement's reset (or a vehicle at the address of one destroyed by the
  lifted fallback) doesn't inherit the traction counter's or the shake's
  fraction.
- **The gearbox request 0x2000** (`vehicle.cpp`, `VehicleSimStep`): kept
  for every step of the tick (see step 3a's bullet), so `unknown_2286`
  holds for the whole tick as in the original, not 1 step in n.
- **The edge flags on a banked logic pass** (`vehicle.cpp`,
  `VehicleLatchInputEdges`, called by `race_world::TickVehiclesSnapshot`
  each logic pass): uncapped, a logic pass often takes no step (its delta
  banked under 1 ms), and the controllers rebuild the record on the next
  tick, so a shift or nitrous press could be lost. The record's edges (0x1,
  0x2, 0x10000) are latched by input record until a step applies them
  (`VehicleSimStep` ORs them back before `ApplyInput`); dropped on a mode
  change (`SimStep_OnModeChange`).
- **`SolvePairs`' push-out shares** (`collision_world.cpp`): each pass
  fixes the push scale's share of a car-to-car overlap (x and z all, y a
  quarter) an update; with the world after every step, 0.75^n of the
  vertical overlap was left a tick instead of 0.75. Now each share is 1 -
  (1 - s)^share (1.0 stays exactly 1.0).
- **The wall query's move allowances** (`track_wall_query.cpp`):
  `CornersThroughWall` counts a corner behind the wall as a hit only if
  its previous placement was at most 1.1 × its move into the wall behind
  the plane; `EdgesAcrossWall`'s through tests allow the ends' moves (at
  least 0.2 m). The moves are the last update's, a step's now: they're
  divided by the world share (a tick's move, as the original's update
  saw), so corners left behind the wall by the averaged push are caught
  again (likely seen as cars sinking into or snagging on walls while
  scraping).
- **The tick's contacts** (`track_world.cpp`): every world update throws
  the contact list away, and the tick's readers (`TrackCollisionFlags`'
  flags and status +76, the hit sounds' `Impact` and `Scrape`, the race
  states' damage and hit counts, the HUD's gauge) read only the last
  update's, so a hit in any earlier step of the tick was lost (~4 of 5 at
  144 fps, ~29 of 30 uncapped), and a sustained contact's strength (an
  impulse, the force × the step) read 5× to 33× small. Now
  `TrackCollisionWorldStep` notes each update's racer contacts: the flags'
  bits ORed, the strengths summed (status +76's by the original's rule, the
  last track contact walked; and the first contact of each reader's mask,
  0xFF000000 and 0x00FFFFFF), and the latest update's contacts of each kind
  (an object, the track) copied. `TrackCollisionFlags` then puts a kind the
  last update lacks back into the world's contacts (new pool entries, ahead
  of the list), writes the summed strengths into the first contact of each
  mask and +76, ORs the bits, and drops what's kept (also on a mode
  change). A sustained contact's summed strength is the original's
  once-a-tick impulse; a crash's is its own (impulses are velocity-based).
  The responses themselves are untouched. The restored contacts and summed
  strengths stay until the next world update, so the next step's
  `UpdateAtRest` may read one tick's summed strength once (it then holds
  its at-rest state for that step).

Judged not real, or not changed:

- **The collision world's end-of-update push** (`CollisionWorldUpdate`'s
  `ApplyImpulses(body, 1.0)`): its push isn't a penalty from penetration
  but the largest per-axis pair impulse (`CollisionPair::Respond`'s
  contact impulse × its scale, through `AccumulateForce`), velocity-based
  like `Respond`'s, so it doesn't stack with more updates. Scaling it by
  the world share would have made car-to-car pushes too weak.
- **The shift pulse flags `unknown_2281`/`2282`**: no reader outside the
  step (2281 is read only by `UpdateBackfire` in the same step, natively
  and in its lifted original; 2282 by nothing in our code), so there's
  nothing once a tick to latch for.
- **ABS** (`AntiLock`): on/off per substep, now at ~1.4 to ~14 kHz instead
  of 600 Hz; not a constant to scale. If braking with ABS feels different,
  log the mean of the wheels' brake over a tick at 144 fps and uncapped
  first.
- **`SimStep_Count`'s 1e-3 tolerance**: a step can run 0.1% over 1/60 s
  (`StepScale()` up to ~1.001); nothing relies on it being at most 1
  (`step_scale.h`'s comment says so now).
- Already right (checked, not to convert): the rigid body (every rate × the
  dt it's given, no damping), the suspension, axles and drivetrain (dt or
  `substep_dt` throughout), `SteerTowards`' slew (a rate × dt),
  `UpdateSteering`'s counter-steer (rad/s), the impulses and restitution,
  friction (bounded by the normal impulse), the positional push-outs, the
  pair clock, `AiDriver::ReadVehicle`'s pinned 60 (angular velocity is in
  rad/s).

Left:

1. Driven 2026-12-18: the handling was correct at 144 fps. (Before: none of
   the fixes is a clear cause of turns feeling too fast
   at ordinary angles: no auditor found a per-step term left on the
   steering path (pad, `ApplyInput`, `SteerTowards`, `UpdateSteering`,
   `UpdateWheelAxes`, the tire forces, `ApplyForces`). What remains is
   inherent to stepping finer: the body is integrated once a step with the
   tire and suspension forces held over it, and `SuspensionTorques` takes
   the previous step's mean tire force for load transfer, so the tire-body
   loop and the load transfer's lag are 2.4× to 17× shorter. If turn-in
   still feels off, a test is to step the body at a fixed 1/60 and
   interpolate.)
2. `UpdateBackfire` fires on a throttle drop of 0.2 between consecutive
   steps: a drop spread over n short steps (the traction cut is a float
   moved by the step's share) fires it less often. Not changed: check what
   feeds `throttle_used` first.
3. The tick's readers' order against the logic pass's world steps isn't
   checked: a reader running before `RaceWorld::Tick` in the same pass would
   see the last render-only pass's update, not the kept contacts.
4. The wall query reads `g_world_share` under any `DeltaStep()`: if it
   also runs inside the vehicle's step (a ground probe), the share there is
   the last world update's (the same step length within a pass).
5. The physics step's lifted fallback (when the world's callback isn't
   known) still runs unscaled (step 3a's "Left").

### The step harness

Built 2026-12-18 (`src/debug/step_harness.*`, hooked into
`race_world/race_stream.cpp`'s `RaceWorld::Tick`): attract races, driven
by the AI, can't show whether delta time's math is right, so the harness
steps the same game time the original way and delta time's way, from the
same state, and compares the results. It runs inside a logic pass's
`RaceWorld::Tick`, after the AI drivers' update and before the tick's own
simulation, with `--delta_time=false` (it refuses otherwise: "needs
--delta_time=false"). Off (the default), the hook is one check of the flag
and the game is bit for bit as before.

**The state.** Each run starts from raw copies of the simulation's state
(about 115 KB, 36 regions in an attract race): the seven vehicles (with
their wheels, axles, steering record, car data, track positions, status),
every vehicle's rigid body and box, the collision world, its objects'
block, pairs, contacts and query hits, the active objects' shape records'
boxes (template, previous, current), the input records, `.data`'s pair
clock and last step, `TrackPosition::SearchLinked`'s scratch and
`SlipWheelValue`'s latch, and the statics `DeltaStepStates()`,
`g_world_share`, `g_pending_edges` and `g_tick_contacts` (the last two
cleared). The copies go back with `memcpy` after the last run (each handle
checked to name the same object first: "self region <name> moved" aborts),
and the regions' hash must match the one taken first ("self restore ok").
The replay snapshots aren't used (they copy part of this and their restore
resets the world).

**What it compares** (`--step_harness=<list>`):

- `vehicle`: whole racers over K ticks. REF is the flag-off path
  (`TickVehicles`, `TrackCollisionTick`, `RefreshVehicles`), run twice
  ("self determinism ok|FAIL": the second must match bit for bit). C0 is
  delta time's code at the original's schedule (the status snapshot, two
  `SimStepVehicles` of 1/60, the status, `TrackCollisionTick` once,
  `RefreshVehicles`): the conversions at scale 1. C(h) is the game's delta
  path (`SimSteps` of h, the status and the flags after the tick's steps,
  or after its first with `--step_harness_order=game`), for each rate in
  `--step_harness_steps` (h = (K/30)/round(K/30 x rate); at 60 the fixed
  step's float, as C0's). For K > 1 every tick rewrites the input records
  from the first state (the edge bits on the first tick only; the AI isn't
  run, its decisions held), and the sets replace the followed car's record
  every tick: `held` (as it was), `left` (the pad's kind 0, full left and
  full throttle), `left_ai` (the same as kind 2), `brake`, `throttle`
  (0x2000 and the rate bytes kept). Recorded per racer at the end:
  position, velocity, angular velocity, orientation (heading, pitch, roll,
  and the angle between the two orientations), `yaw.mean` (the unwrapped
  heading change over the span / the span: the "turns too fast" number),
  steering, each wheel's spin, travel, slips, load, contact, angle and wear,
  the engine (rpm, gear, clutch, CVT, boost, nitrous, traction counter,
  throttle used, rev limiter, torque), speed, at rest, tipped, wear,
  collision flags, the status' contact strength and off-ground count, the
  route position, the pair clock and contacts used.
- `function`: one callee of the physics step at a time. A replica of
  `VehiclePhysicsStep` (checked once a block against the real step, byte
  for byte: "self replica ok|FAIL") builds the state just before the callee
  (P) after `ApplyInput`. REF calls it once (dt 1/60, no scope), IDENT once
  inside a `DeltaStepScope` (must match REF), and the candidates m calls of
  1/60 / m (m 2, 4, 8) and "uneven" (1/144 then the rest), each from P's
  held inputs with the callee's own state carried between calls.
  Accumulated outputs (the wheel and body accumulators) are compared as
  impulses (sum of output x dt against REF's x 1/60), stateless ones call by
  call, and the stateless unconverted callees (`AntiLock`, `BrakeTorques`,
  `WheelLoads`, `UpdateTireGrip`, `UpdateTorqueSplit`, `SuspensionTorques`,
  `UpdateWheelAxes`, `SyncFromBody`, `ProbeGround`, and `UpdateTireForces`)
  also by the whole vehicle and body after each call ("whole_state" lines
  name the differing words). Covered: `TractionControl`,
  `UpdateEngineTorque`, `UpdateTurbo`, `UpdateSteering`, `ShiftGears` (the
  gearbox; the shift edges on the first call only), `UpdateDrivetrain`,
  `UpdateTireWear`, `UpdateAero`, `TurnWheels`, `UpdateTireForces`,
  `ApplyForces` (the wheels' contact points moved with the body between
  calls; position lines carry "expect", a semi-implicit step's difference
  with the acceleration held), `UpdateAtRest` (the contact's strength
  scaled to each call's world step, strength x 30 x dt), `UpdateBrakeHeat`,
  `UpdateBackfire` (`throttle_used_previous` set after each call as the step
  does), `RampThrottle`, `RampReverseThrottle`, `SteerTowards` (full left),
  `AccumulateTireForces`, `RollingResistance`. The followed car and the
  first AI (`--step_harness_racers=all`: every racer). Not done yet: the
  6-step windows for the rev limiter's duty and the backfire's count,
  `SuspensionSpring` alone, `UpdateAtRest`'s scaled-speed variant.
- `world`: after REF's vehicle steps of the first tick, the collision world
  once with 1/30 (`TrackCollisionTick`) against m updates of 1/(30 m) (m 2,
  4, 8, 33) and `TrackCollisionFlags`, the bodies not stepped between:
  velocities, angular velocities, positions, collision flags, the status'
  +76 and landing ticks, the pair clock and last step.
- `audit`: before trusting the regions, the memory REF K=1 writes outside
  them: `.data` byte by byte, every live host object by hash, the heap by
  4 KB page, less what changes while nothing runs (other threads) and the
  main thread's stack; changed pages are run again to name the bytes.
  First run (2026-12-18): nothing outside the regions (one byte of
  XAudio's stats at `0x82954F57` once, the audio thread's).
- `all`: `vehicle`, `function` and `world`.

**Flags**: `--step_harness_ticks=first:every[:count]` (race ticks as the
state digest counts them; default `120:90`), `--step_harness_k=1,30`,
`--step_harness_steps=60,120,144,240,1000` (add 480 for the convergence
ratio over 120, 240 and 480), `--step_harness_sets=held,left,brake,throttle`,
`--step_harness_order=tick|game`, `--step_harness_racers=player|all`,
`--step_harness_uneven` (also 1/144 steps with a shorter last one a tick),
`--step_harness_trace` (the followed car after every tick of every run).

**How to run it**: `itc_recomp/tools/attract_race.sh 40
--step_harness=all` (a block takes ~0.7 s; the long passes change only the
wall time, so compare digests by tick). Lines start with `step harness:`.

**Reading the lines**:

- `<kind> <quantity> <racer> step <h> ref <v> cand <v> diff <d> rel <r>`:
  kind is `vehicle/K<K>/<set>/<C0|delta|delta_game|uneven>`,
  `vehicle/.../delta_vs_C0` (C(1/60) against C0), `function/<Name>/<ident|m|
  uneven>` or `world/<m>`; the racer `v<index>`, `*` for the followed car,
  `/free` or `/contact` (a collision flag at any tick of REF). Only
  differing quantities are logged (every racer's for C0, the key ones and
  the followed car's otherwise). rel is |diff| over max(|ref|, a floor):
  positions over the distance moved (at least 0.01 m), velocities 0.1 m/s,
  rpm 10, angles |diff| / pi, integers 1 when they differ.
- `growth <kind> <quantity> <racer> d60 .. d1000 conv <r> d0 <d> verdict`:
  d(h) = C(h) - REF; conv is |C(120) - C(240)| / |C(240) - C(480)| (or
  |C(60) - C(120)| / |C(120) - C(240)| without 480), about 2 for a
  first-order error; d0 = 2 d(1/240) - d(1/120), the continuum's estimated
  difference. Verdicts: `grows` (|d1000| > 2 |d120| + floor: a per-step
  term left unscaled), `bias` (|d0| > 2 |d60| + floor: the limit is
  farther from the original than the 1/60 run), `nonconv` (conv < 1.3).
- `suspect ...`: C0 departing from REF (rel above 1e-6 at K = 1, 1e-2 over
  longer spans, where ulps grow with the cars' own sensitivity; at_rest
  noted as the known coupling), C(1/60) differing from C0 for a free racer
  (tick order only), a growth verdict, or a function expected exact
  differing (rel above 1e-6 for IDENT, 1e-4 for the candidates).
- `function/<Name>/<variant> <racer> outputs <n> differ <k> max_rel <r>`:
  each callee's verdict line.
- `summary <kind> <quantity> step <h> n .. max_abs .. max_rel .. worst ..
  tick ..`: cumulative over the race, after each block (only what has
  differed).
- `self determinism|replica|restore`, `skip <reason>`.

**First run** (2026-12-18, an attract race of 4 racers, 7 blocks at ticks
120 to 660):

- Restore: the state digest with `--step_harness=vehicle,function,world`
  the same as without it tick for tick (720 ticks), and both the same as
  `itc_recomp/out/delta_time/base/race1.digest`; self restore, replica and
  determinism ok in every block.
- C0 against REF: ulp-level differences at K = 1 (rel ~1e-7: the scale
  isn't exactly 1.0, dt x 60 of the float 1/60, so the pow forms move the
  last bit), growing to a few suspects over 30 ticks.
- C(1/60) against C0: identical for every free racer (the schedule alone
  changes nothing without contacts).
- Functions: every callee matches within rounding (rel under 5e-6) for its
  candidates except the expected ones: `UpdateDrivetrain` (O(h), rel to
  ~2e-3 at m = 8), `ApplyForces` (position as the "expect" formula, the
  orientation's small components). No whole-state difference in the
  unconverted callees.
- World: no difference (no racer in contact at the blocks' ticks).
- Whole racers: `grows` and `bias` suspects in every set; at K = 1 the
  growing ones are under `brake` (the wheels' slip and spin, `unknown_2224`,
  `yaw.mean`), and `left` shows yaw.mean moving steadily with the step
  (d120 -0.014, d1000 -0.022 rad/s, d0 -0.024 for the followed car).

### The unit tests

`docs/archived_docs/unit-tests.md` (2026-12-18): the physics called on made-up cars
without the game, each case run in the old form (1/60 s, no scope) and in
delta time's (the same game time split into steps of 1/120 to 1/1000 s,
uneven ones, each in a `DeltaStepScope`), compared with stated tolerances.
Their first run found these, now fixed behind `DeltaStep()` (or in code
only `--delta_time` runs; the flag off's arithmetic as before):

- `UpdateDrivetrain` (`vehicle_state.cpp`): the clutch's coupling c² is a
  share of the gap closed per substep; under delta time 1 - pow(1 - c²,
  the substep's share).
- `UpdateGearbox` (`vehicle_state.cpp`): the clutch held out while braking
  near idle on a request gets the whole 0.05 from the end's ramp (a level
  the drivetrain reads in the same step), not 0.05 × the step's share.
- `CollisionWorld::Update` and `SolvePairs` (`collision_world.cpp`): the
  car-to-car pairs are solved once per 1/30 s of game time
  (`g_world_pairs_owed` in `step_scale.h`, dropped at a mode change by
  `TrackCollisionClearTickContacts`) with the time owed, each box's
  placement at the window's start standing in for its previous one (a box
  placed anew in the window keeps its own: `CollisionWorldForgetSolveBox`
  from `ResetTransform`), +moved kept until the solve, the push-out shares
  by the time owed (`g_pairs_share`). Before, a crash settled 2× to 33×
  faster, its strength summed over the tick, and a drop onto a roof was
  read as an overlap. The ground and walls stay every update. This
  replaces the audit's push-out share and the end-of-update push for pairs.
- `UpdateEngineTorque` (`vehicle_update.cpp`): the rev limiter's timer
  ending a float's residual above 0 cut one more step each cycle; a timer
  under 1e-5 s ends it.
- `ApplyForces` (`vehicle_update.cpp`): the tip correction's torque no
  longer divided by the step's share (it multiplied a wheel's droop
  impulse); the torques' angular momentum is carried over each 1/60 s of
  game time (`DeltaStepState::tip_window`, `tip_built`), the window's
  overshoot carried by its fraction. Replaces the audit's rescale.
- `VehicleSimStep` (`vehicle.cpp`): the substeps are about the original's
  1/600 s (`vehicle::DeltaSubsteps`, at least 1), not 10 a step: ABS's on
  and off, the clutch's share and the undriven wheels' loop count
  substeps.

Steering: full lock at 100 km/h on the flat after 1 s turns 0.75% (1/120)
to 1.72% (1/1000) less than the old form for the pad (0.38% to 0.92% for
the AI), shrinking toward 1/60 (before the fixes 0.86% to 1.72%: the
handling's path had none). The too-fast turns a drive felt aren't on the
paths the tests reach.

Left, with tolerances stated in the cases: the wall scrape's friction
(its lever arm at the penetrated corner follows the update's step, 1.616
against 1.551 m/s), thresholds crossed inside one step (the clutch's
release under 2× idle while locked wheels drag the engine down, the rev
limiter's expiry, nitrous, the turbo's switch), ABS's and the low-speed
front wheels' limit-cycle phases, the first tick's turn-in. Untested: the
mesh-backed track queries (a synthetic mesh file needed) and `VehicleTick`
(a route needed).

**The user's drive** (2026-12-18, after the unit tests' fixes,
`--delta_time=true` at 144 fps): the handling feels correct. Left, worked
on `delta-time-fixes`: the cockpit view's look on the right stick is
choppy (its angle set from the tick's input record), the light trails
step at 30 Hz, and the cars judder in animations such as the rival intro.

### Delta time fixes

On `delta-time-fixes` (2026-12-18), after the user's drive above: what
still stepped at 30 Hz with `--delta_time` at 144 fps, each behind
`DeltaTimeOn()`. The user drove all three (2026-12-18, the cockpit look,
a night race's trails, a rival intro with its cutscene): fixed.

#### The light trails

The head and tail lights' trails (`ParticlesB`, points 4 to 7: a ring of
up to 15 entries, one particle each, drawn by `ParticlesB::Record` as
separate camera-facing quads, sized by +100, colored from +80 with the
alpha as an integer at +92). `--log_light_trails` (with `--delta_time`,
off by default) logs on every race pass the first car's trail: its newest
particle's distance to the lamp as of the pass, the emitter's (the lamp at
the tick), the added head's, the ring's count and its oldest entries' size
and alpha. An attract race (night, the red tail-light trail seen in a frame
dump) showed what stepped at 30 Hz: not the positions (step 3b's velocity
share keeps the newest within ~0.1-0.2 m of the lamp while the lamp itself
moves ~1.5 m a tick: the particles move at nearly the car's speed, the
trail ~1 m long), but everything else the tick advances: an entry emitted
only on logic passes (a new particle popping in at full alpha once a tick,
with its random spread, so the head jumped ~0.1 m), each particle's size
growing once a tick (the table's 15-tick life, 0.2 to 0.7 m: steps of 5 to
17%), and the last 10 ticks' fade in tenths.

The fix (`per_frame_logic.cpp`, `MoveOverlayForRecording`, for a
render-only recording that stepped, everything put back after it; no emit,
`rand` or counter): each entry's size taken the tick's share further
(`+ share / (2 x the table's life)`) and its fade computed from its life
less the share (the alpha and its integer); and a head added in the ring's
free slot when the next emit will find room (the ring not full, the newest
emitted this tick or the one before): a copy of the newest moved by the
lamp's movement since the tick (`race_overlays::LampPointNow`, the lamp's
world point as `UpdateParticlesB` places it, on scratch guest stack below
the recording's frame), as the next emit's particle after its update (the
size, life) and faded in by the share, so the next tick's real particle
appears where the added head was. The log after it: the added head's
distance to the lamp stays the same through each tick (e.g. 0.147 m on
all four render-only passes) while the newest's grows (0.147 to 0.213 m);
sizes go 0.633, 0.640, 0.647, 0.654, 0.661 m over a tick. Attract races
with and without `--delta_time` ran with no error lines. Not checked: a
frame dump of a render-only pass (the dump takes the next frame, which
can be either), and a drive.

#### The intro and cutscene cameras (the rival intro)

The race start's intro (view 3, `IntroCamera::Update`) and the cutscenes
(view 5, `Cutscene::Update` and `Cutscene::Step`, the rival intro among
them) place the camera relative to a car: each shot's eye and target (the
intro's base eye and target, its orbit, the cutscene's animation evaluated
at the shot's time) go through that car's body matrix (`Vec4Transform`).
They run once a tick, in the director's update on logic passes, and
`SimStep_BeforeDraw` left them out ("count ticks and stay on them", step
3b's "Left" 5). The race world runs `RaceWorld::Tick` (state 7) through
the race intro (`docs/functions/race-world.md`), so on render-only passes
the cars moved while the camera kept the tick's place: the car the camera
is on crept forward through each tick and snapped back at the next, and the
animation's own move stepped at 30 Hz. Read from the code; no run reached
a camera intro (attract races and `race_test.jsonl`'s race have none:
`IntroCamera::Update` never logged as running), so the log flag below is
for a drive.

The fix (`src/camera_modes/views.cpp`): the tick notes what it placed
(`IntroUpdate`: the shot stepped, or the orbit's frames since the shots
ended and whether the count went on; `CutsceneTick`: the shot, its time
evaluated, whether the next tick evaluates time + 1 of the same shot (not
ending, not held by flag 0x10), the eye and target in the car's frame as
`CutsceneShot::Step` transformed them, the roll and zoom as set; cleared
at each tick's start). On a render-only pass that stepped,
`SimStep_BeforeDraw` calls `camera_modes::DirectorCameraPass` for views 3
and 5 with the tick's share simulated after this pass's steps:

- **The intro's shots**: the base eye and target through the car's body
  matrix where it is now (`IntroStepShot`'s placement, without its frame
  count or phase).
- **The intro's orbit**: its frames since the shots ended plus the share
  (when the tick counted a frame), then through the body matrix.
- **The cutscene**: the shot's animation evaluated at time + 1 too (as the
  next tick will), flipped and swapped as `Step` does, eye, target, roll
  and zoom taken between the tick's and it by the share (only the tick's
  where the shot ends or holds, or where the animation's camera falls back
  to its original), through the car's body matrix; the zoom's near plane
  and the roll as `Cutscene::Step` sets them.

Then `Viewport::Update`, and the camera passes are set from the viewport
after it as for the other views. No shot, cut, timer, fade cue or script
moves on render-only passes; the rival logo is untouched. With
`--delta_time=false` none of it runs (the notes are written only with the
flag on).

`--log_cutscene_motion` (off by default, with `--delta_time`): during
views 3 and 5, one line a pass (the pass's number and type, the view, the
world's state, the steps, whether the camera was moved on a render-only
pass, its eye and target, the tick's shot and time or orbit frames, and the
first four cars' positions). It shows which case a drive meets: the cars'
positions changing on render-only passes with "moved" and an eye that
follows them is the fix working; a world state other than 7 on render-only
passes (no steps, nothing moving between ticks) would mean the intro isn't
simulated there at all.

Checked: built; attract races with `--delta_time` ran with no error lines
(no view 3 or 5 in them). Not checked: a rival intro in a drive.

#### The cockpit view's look (the right stick)

In the cockpit view (the director's view 1, `ViewCamera1`), the right stick
turns the look: `CameraDirector::Update` sets the camera's look angle
(director +12960, the camera's +1104, which its update reads directly, no
easing) from the followed racer's input record's halfword +12, which
`PlayerControl::ReadPad` (or `RacerControl::DriveByAiWithPad`) writes once
a tick from the action mappers, themselves updated once a tick
(`--input_mappers_by_tick`) from the physical pads read once a tick. The
angle is an absolute function of the stick, so it stepped at 30 Hz however
smoothly the stick moved.

The fix: on every pass (logic and render-only), the look angle is set from
the stick read now, through the same chain the tick takes, so it matches
the tick's when the pad hasn't moved; the input record and everything the
logic reads stay on the tick.

- `camera_modes::LookAngleNow` (`camera_modes/director.cpp`), from
  `DirectorUpdate` (after Update's own angle) and `DirectorCameraUpdate`
  (render-only passes): in view 1, `racer_controllers::CameraStickNow` of
  the followed racer (`followed_input`'s low byte), then Update's
  `Single(value) × [0x82002BD4] × [0x820093CC]`.
- `CameraStickNow` (`racer_controllers.cpp`): only while the racer's latest
  logic pass read its pad (`ReadPad` and `DriveByAiWithPad` note the
  player, keyboard or not, and the wheel's map half; `PlayerUpdate` forgets
  it first, so a frozen or AI-driven racer, a pad that isn't connected or a
  paused race keep the tick's angle). The keys: Swing left and right held
  now (`input::Keyboard_PeekRace`, without the pressed counts
  `Keyboard_ReadRace` keeps). The pad: the control map's +48 control
  (ControlTo's actions, the second read when the first is 0, negated),
  each action's `PlayerInput::Read` kind 3 from the mapper read now; then
  ReadPad's scaling (× -110 / 100, ±32,767, the 7,500 dead zone, × 32,767 /
  25,267, ±32,767). Left to the tick's record: control 0 or above 30
  (ReadPad's word keeps the handbrake's there), a read slot other than
  `ActionMapper::AnalogRaw`, the pad by tick playing.
- `action_mappers::AnalogRawNow`: what `AnalogRaw` would answer were the
  mapper updated now: the mapper's own logical pad (its player's, checked
  against its pad values pointer) from `input::XInput_PeekGamepad` (the
  gamepad or the keys' pad as `XInput_GetState` gives it, no packet counted
  and nothing recorded for the pad by tick; `xinput.cpp`'s conversion now
  shared by both) through `PhysicalPad_Analogs` (the read's sticks and
  triggers) and the logical pad's add and clamp, then `ActionMapper::Update`'s
  raw values (the buttons as the tick's listener holds them) and
  `Analog`'s kind and link for the action.

`--log_camera_stick` (with `--delta_time`, off by default) logs, in every
view, each change of the stick read now with the pass's type, the view and
the tick's record. Checked with the virtual pad (`race_test.jsonl` with
the right stick held at 20,000 from 85 s, then a 2 s sine of ±30,000 from
95 to 115 s; `scripted_run.sh` as it is no longer finds its boot mark, so
a copy waiting for `sub_822AFA58 Device::Resolve`): the race reached views
0, 1 and 2; the stick read now changed on every render-only pass (e.g. in
view 1: -31,586 on a logic pass, -31,442, -31,135, -30,803, -30,627 on the
four render-only passes, -30,256 on the next logic pass, its record's
-30,256); on 189 of the 265 logged logic passes it equaled the tick's
record exactly (the rest: the stick moved between the tick's pad read and
the director's update), and the held 20,000 gave the record's -18,801. No
error lines, with the flag and without (an attract race). Not checked: a
drive in the cockpit view.

#### Replays

On `delta-time-fixes` (2026-12-18, by a swarm; the user's design; driven
the same day: a 74 s race's replay played all 11,065 entries with every
sampled tick's position identical to the race's, `apart 0.0000`): the
game's replay is the countdown's snapshot (`RaceReplay::SaveStart`,
`RestoreStart`, `docs/functions/replay-snapshots.md`) and player 0's input
record once a tick (`InputRecording::Append` and `Next`), the AI driving
live. With the flag on, the race and its replay step the simulation by
their own frames' times, so the replay drifted. Now, with `--delta_time`,
a replay is a list of entries of our own, one per main-loop pass that fed
the simulation (`src/replays/`). With the flag off none of it runs (the
attract race's state digest matches the baseline tick for tick).

- **An entry** (`replays::ReplayEntry`, `replay_entries.h`): the pass's
  delta (the float `GetTimeDelta()` gave it, bit for bit: the step count,
  step length, substeps and the collision world's share all follow from
  it; 0 for a banked pass), its flags (`kLogic`: a 30 Hz logic pass, so the
  input, the AI, the edge latch and the race states fall on the same
  entries; `kInput`: PlayerUpdate took a record on it; `kSimulated`: the
  world ticked, or `SimStep_BeforeDraw` stepped or banked) and player 0's
  20-byte `CarInput` record (as the record branch appends it; on entries
  without `kInput`, the one in effect).
- **Recording** (`replay_play.cpp`): from the pass after the race's anchor
  (`RaceStates::OnCountdown` calling `SaveStart`) to the replay's start
  (`SaveEnd`) or `Replay::Keep` (`RaceStates::OnRaceEnd`), whichever comes
  first. Each pass notes its delta and kind at its start
  (`TimeStep_StartPass`), what simulated (`SimStep_NoteWorld`,
  `SimStep_BeforeDraw`) and the input (`PlayerUpdate`'s 0x20 branch), and is
  recorded at its end if it simulated or took input; the pause and the fades
  aren't. At the end the entries after the last input are cut at the first
  logic entry past it (the replay ends, as the original's, on the tick that
  finds no record).
- **The anchors and the resets**: the replay's anchor is the same
  `OnCountdown` with the race data's flag 0x80 (a hand edit in
  `lifted/batch_008.cpp`'s `f821643E0`, which skips `SaveStart` there).
  `frame_pacing::SimStep_ResetForReplay()` puts delta time's own per-race
  state back to its start at `SaveStart`, `RestoreStart`, `RestoreEnd` and
  the replay's anchor: the track collision's tick contacts and the pairs'
  owed time, the world's shares, the latched input edges, every vehicle's
  `DeltaStepState`, the world, director and scene notes; then
  `TimeStep_RestartForReplay()` makes the next pass a logic pass with
  nothing owed (and the rest of the anchor's pass 1/30 s). Neither anchor's
  pass is in the timeline, so entry 0 is the first logic pass after it on
  both sides.
- **Playback**: from the replay's anchor, the passes take the entries'
  deltas instead of the frame's. While "driving", each pass plays the
  entries due by real time (`replays::PlanPass`: entry i is due once real
  time since the start reaches the simulated time it brings the world to):
  a logic pass exactly when the next entry is a logic one, else a
  render-only pass playing the render-only entries due, in order, each its
  own steps (at most 16 a pass when the replay's frames come slower than
  the race's; the camera then moves once for them). The pass sleeps until
  the next entry is due, keeping the `--max_fps` slot, so the replay moves
  every frame at the race's speed; more than 0.25 s behind (a hitch), the
  lag is dropped, not caught up. PlayerUpdate's 0x40 branch takes the
  entry's input in place of the game's record (the game's own record is
  still read, keeping its position, and compared), then keeps the viewer's
  0xC0 flags and camera halfword as before. A driven pass that consumes
  nothing (the viewer's pause) leaves driving: the accumulator runs the
  passes, each logic pass taking the next logic entry on trial, and the
  first that consumes it drives again; render-only entries left when the
  viewer paused are stepped at once, so the next entry is a tick's. When the
  entries run out, the frame's own delta again; with none (an old replay)
  the game's records play as before.
- **The copies**: three stores, one per copy the game keeps (`Slot`): the
  race's (played by the replay after the race and by the theater), the kept
  replay's (`Keep` at `OnRaceEnd`), and the save buffers' (`Replay::CopyFrom`,
  `race_screens/dialog.cpp`, both ways: the save and the load). The theater
  takes the kept replay's after `Replay::SetUpRace` (`type10_mode/theater.cpp`).
  A mode change stops recording and playback (`Modes::Tick`); the kept and
  saved ones stay.
- **The saved file** (`saves/slot_steps.cpp`, with the flag on): our own
  header of four little-endian words (`ITRP`, version 1, the game's byte
  count, the entries' byte count), the game's 1,296,624 bytes unchanged, then
  the entries (`replays::Serialize`: `ITCR`, version 1, 28 bytes an entry,
  the count; each the delta's bits, the flags, three zero bytes, the input):
  about 1 MB per 5 minutes at 144 fps. The game still sees only its own
  bytes and size. A file without the header (older ones, or written with the
  flag off) loads as before and plays its records; a flag-off build reading
  one of ours skips the header and plays the records. Old replays break
  under the flag (the user's call).
- **`--log_replay_steps`** (with `--delta_time`, off by default): the
  recording's start and its count, the playback's start, the world ticks
  between `RestoreStart` and the replay's anchor (should be 0), any world
  tick after an anchor in its own pass, the first dropouts, resumes and
  divergences as they happen, and at the replay's end the entries played,
  the mismatch counts (simulated or not unlike the race, inputs not taken,
  PlayerUpdate on an entry without input or with no entry, the game's
  records unlike the entries) and the player car's position at ticks 1, 30,
  150, 300, 600, 900, 1,800, 3,600, 5,400 and 7,200 in the race and in the
  replay, with the distance between them.

Checked: the build, the unit tests (365, all pass), the attract race's
state digest with the flag off against the baseline (equal on all 871
ticks), an attract race with the flag on at 144 fps (no errors, 30 ticks a
second; attract races don't reach replays). A race and its replay were
driven after ("Replays" above: identical positions). Replays with the flag
on, the theater's included, work (the user, 2026-12-19).

## Left for later

- **Below 30 fps the race runs in slow motion, as the original did** (the
  user's call, 2026-12-18: kept for now). `GetTimeDelta()` is how far the
  logic's clock (`logic_time` plus the current tick's part) moved since the
  last pass, not the frame's real time; below 30 fps one tick runs a pass
  and the backlog is dropped, so the delta is 33.3 ms a pass. Look at it
  again if, say, the menus are uncapped too: then the frame's real time,
  with the ticks catching up.

- The state digest and frame dumps against a baseline only check "the same
  as before": with the flag on, the game changes by design.

#### The interior accessory's swing

On `accessory-draw` (2026-12-18; fixed, the user, 2026-12-19): the hanging ornament
juddered at 144 fps. Its anchor already followed the car on every pass.
`SceneModel::Update` runs once a Draw, after the pass's `Car::TickUpdate`.
The swing, though, took one 30 Hz tick per Draw (`Accessory::Step`). With
the flag on, `SceneModelUpdate`'s step calls `accessories::StepDelta`
(`src/accessories/swing.*`) instead, by `SimStep_PassDelta()`: the time the
race stepped on that pass. That is 0 on a banked or paused pass, and outside
races 1/30 s on a logic pass and 0 between. It is still reached once a pass
and nowhere else. The swing's per-tick amounts are times dt × 30, its kept
factors raised to that power (0.9, 0.5), the anchor's acceleration taken per
tick, and the angle's tick map raised to the power exactly. At dt = 1/30 it
stores what the original does. Tests: `test_accessory_swing.cpp`.

## The timers

Every place in the race simulation's per-tick code that assumes the fixed
step was found by a swarm (2026-12-18, `find-sim-timers`), in four areas:
car physics, vehicle and collision, race cameras, and the race tick with
the AI. Each area was read by one agent and checked by another, which
confirmed or reclassified every finding (none were refuted) and added what
the first missed. **The full list, with file, line, function, kind, value,
what it does and how to convert it, and each area's call tree:
`docs/archived_docs/delta-time-timers.md`** (155 entries: 133 findings, 22 added by the
checkers). What follows is the summary a plan needs.

### Where the simulation runs in a tick

The race mode's dispatcher delivers each message to its state machines in
the order `RaceMode::Init` adds them (`docs/functions/game-modes.md`,
`sub_82151D20`; `Deliver` in `game_messages.cpp` walks them in table
order): +848 the course set-up, +97548 `RaceFlow` (`RaceFlow::OnState7`,
the racer controllers: the pad read and `AiDriver::DriveCar`, filling the
input records at `0x826C5B30`), **+116812 `RaceWorld`
(`RaceWorld::Tick` `sub_82174BC0`, the simulation)**, +10528 the camera
director (`821594B8`, through the rival logo's wrapper), +107168 the race
states (`RaceStates::FreeRunTick`, race progress), +87936 the race scene
(`RaceScene::Update`: `Car::TickUpdate` `sub_8215C780`, the vehicle's pose
copied to the car's draw block), +128664 the HUD, +138284 the sounds and
+147944 the overlays. So the race states, the HUD and the sounds read this
tick's simulation. (An earlier version of this section, from a handler
list sorted by address, had the race states and the HUD before the
simulation: wrong.)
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

Each area's "Not read" in `docs/archived_docs/delta-time-timers.md`: mostly other areas'
functions, plus the glow's and screen objects' speed setters fed from
`RaceScene::Update` (any smoothing in them unknown) and the camera
director's order against the physics within a tick (unverified).
