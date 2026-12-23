# Delta time ("Unlock FPS")

The game logic runs at a fixed 30 ticks a second, and the original game
assumes every pass of its main loop is 1/30 s. By default, frames above
30 fps between two ticks show the same frame again. `--delta_time`
(`delta_time` in `itc.toml`, "Unlock FPS" in the settings window, off by
default, marked experimental) runs the race simulation on every main-loop
pass instead, stepped by the time that pass covers. The simulation covers
the car physics, the collision world and track collision, the vehicles, the
race cameras, and the copy of the cars' pose to what's drawn. Everything
else stays on the 30 Hz tick: the UI and HUD, menus, the race's state
machines, the AI's decisions, input, sounds and streaming. With the flag off,
every changed path takes the original's arithmetic exactly, so the game
plays as it does on the console.

## Where it lives

| Path | What |
|---|---|
| `itc_recomp/src/frame_pacing/time_step.*` | The main loop's pacing: the 30 Hz accumulator, the frame cap, `GetTimeDelta()`, `GetTimeScale()`, `DeltaTimeOn()`, the `delta_time`, `max_fps` and `log_fps` flags |
| `itc_recomp/src/frame_pacing/sim_step.*` | The simulation step for each pass: what runs on render-only passes, the notes about what the latest logic pass ran, the replay resets |
| `itc_recomp/src/frame_pacing/game_messages.cpp` | The race mode's message dispatch: calls `SimStep_BeforeDraw` on render-only passes, and drops Update there |
| `itc_recomp/src/frame_pacing/per_frame_logic.cpp` | Render-only pass handling (the UI movie replay, the race overlays moved for recording, the light trails) |
| `itc_recomp/src/race_world/race_stream.cpp`, `race_world.cpp` | `RaceWorld::Tick` runs a pass's steps in place of its three simulation calls (`race_world::SimSteps`) |
| `itc_recomp/src/vehicle/vehicle.cpp` | `VehicleSimStep` (one step of any length), `DeltaSubsteps`, the latched input edges, the status snapshot and update once a tick |
| `itc_recomp/src/car_physics/step_scale.h` | `DeltaStepScope`, `DeltaStep()`, `StepScale()`, `SubstepScale()`, `DeltaStepState`, the collision world's shares |
| `itc_recomp/src/track_collision/track_world.cpp` | `TrackCollisionWorldStep` (the world update after each step), `TrackCollisionFlags` (the tick's contacts) |
| `itc_recomp/src/camera_modes/director.cpp`, `views.cpp` | `DirectorCameraUpdate` (the camera alone on render-only passes), `DirectorCameraPass` (intro and cutscene cameras), `LookAngleNow` (the cockpit look) |
| `itc_recomp/src/replays/` | Delta time's own replay entries (record and play) |
| `itc_recomp/src/accessories/swing.*` | The interior accessory's swing, stepped by the pass's time |
| `itc_recomp/src/debug/step_harness.*` | The step harness (see "Debugging") |
| `itc_recomp/unit_tests/` | The physics' unit tests ([unit-tests.md](unit-tests.md)) |

## Passes and the accumulator

The main loop (`FrameDriver::WaitForFrame`) calls
`TimeStep_WaitForPass(in_race)` and then
`TimeStep_StartPass(logic_pass)` once per pass. Each pass is either:

- a **logic pass**, which runs the whole game tick (`App::Run` as the
  original does), or
- a **render-only pass**, which only happens in races. The dispatcher drops
  the Update message on these passes, except for a few whitelisted
  handlers (the race overlays, the rival logo's redraw). Draw is still
  delivered.

The accumulator holds real time since the current tick's slot, in integer
clock units, so it never drifts. In races, a tick that's due always runs
first. Otherwise the pass waits for whichever comes first: the next tick or
the next frame slot (`--max_fps`, counted from the last pass's start;
`max_fps` defaults to 0, unlimited, in code, and to 144 in the shipped
`itc.toml`; without `--delta_time` it's set to 30 at start-up, `app/main.cpp`).
At most one tick runs per pass. A backlog of more than one tick
(a loading screen, say) is dropped, not caught up. `--log_fps` counts these
drops as "grid restarts", and ticks released more than a quarter tick late
as "late".

Outside races (menus, the front end) every pass is a logic pass that first
waits for its tick, so **menus run at 30 fps** with or without delta time.
"In a race" is the game's mode (`game_state::g_state`, `kRace`) once the race runs;
while it loads it's 30 fps too. A replay from the theater plays in the race's mode (seen at 144).

This pacing is the same with the flag off. Delta time only changes what
render-only passes do in a race.

## The time functions

- `frame_pacing::GetTimeDelta()`: the seconds this pass's simulation step
  covers, set once at the start of the pass. With the flag off it's exactly
  `1.0f / 30` (bit for bit the game's constant `[0x820029EC]`). With it on,
  it's how far the simulation's clock should move. That clock is the logic
  passes run × 1/30 plus how far into the current tick real time is (the
  accumulator, at most one tick), so the simulation never gains on the
  ticks. Each delta is capped at 1/15 s. A delta under 1/1000 s returns 0
  and is banked for the next pass (at very high uncapped frame rates, some
  passes take no step).
- `GetTimeScale()`: `GetTimeDelta() × 30`, exactly 1.0 with the flag off.
- `DeltaTimeOn()`: whether the flag is on.
- Main thread only. The audio and render threads keep their own clocks.

Below 30 fps the accumulator drops the backlog, and the simulation drops it
too, so **the race runs in slow motion below 30 fps**, as the original
does. This was kept on purpose.

## What steps on every pass

A pass takes one step of its whole delta up to 19.2 ms (15% over the
original's 1/60 s), two equal steps past that, however late the frame, and none
for a banked delta of 0 (`frame_pacing::SimStep_Count`). Until 2026-12-22 a
delta over 1/60 s was split into steps of at most 1/60 s, so a frame slightly
over 16.67 ms ran the simulation twice (most render-only passes at a 60 fps cap)
and a late one up to four times. Always one step was tried and dropped the same
day: cars went through each other more often (at a closing speed of 30 m/s, 15
of 320 test crashes at 25 ms frames and 25 at 66.7 ms, against 3 and 0 split).
With two at most, only 50 ms frames are worse than the old split: their 25 ms
steps leave 50 ms between the pairs' solves
(`collision_long_steps_passed_through`). Each step does three things:

1. Every racer runs `vehicle::VehicleSimStep(dt)`, one iteration of
   `Vehicle::Tick`'s loop: `ApplyInput`, the edge flags, the physics step
   inside a `DeltaStepScope`, and the track positions. The substeps stay
   about the original's 1/600 s each (`vehicle::DeltaSubsteps`, at least
   one), and `substep_dt` is set to match. `BeginStep`'s `dt` and
   `inverse_dt` are put back to 1/60 and 60 after the step, so the AI's yaw
   reading and the fixed-step runs see the original's values.
2. The collision world updates with the step's dt
   (`track_collision::TrackCollisionWorldStep`), inside a scope with
   `car_physics::g_world_share` = dt × 30.
3. `RaceManager::RefreshVehicles` runs.

After the steps:

- the race camera's own update runs (`DirectorCameraUpdate`: the cameras'
  slot 0 and `Viewport::Update`, views 0, 1, 2 and 4), plus the intro
  (view 3) and cutscene (view 5) cameras (`DirectorCameraPass`, below);
- the camera passes are set again from the viewports
  (`course_scenery::RefreshCameraPasses`, `Scenery::Update`'s pass loop
  alone), so the cars are drawn with this pass's camera;
- `Car::TickUpdate` runs without its logic (`hooks::RaceUpdateSimTickUpdate`),
  copying the pose, the wheels and the gauges to the cars' draw blocks.

**Where it runs.** On a logic pass, `RaceWorld::Tick` runs the pass's steps
in place of its three simulation calls. The camera and the pose copy then
run where they always ran, later in the same pass, so the tick's order is
kept: input, simulation, camera, race states, scene. On a render-only pass,
`SimStep_BeforeDraw` runs the same steps, then the camera and the copy.
Dispatch calls it before the render-only Update handlers, so the race
overlays record after the step, and it runs at most once a pass.

**When a render-only pass steps.** Only when the latest logic pass ran
`RaceWorld::Tick` on the same dispatcher (`SimStep_NoteWorld`, cleared when
a logic pass starts and on a mode change) and the race world is still in
state 7. Pausing (state 24), the race's end and loading make no notes, so
nothing steps there. The camera runs only if the director's update ran on
that logic pass, and the copy only if `RaceScene::Update` did.

**What stays on the logic passes:** `RaceWorld::Tick`'s streaming and
`AiDrivers::UpdateAll`; the vehicles' status snapshot (before the steps) and
`VehicleStatus::Update` (after them); `TrackCollision`'s contact flags and
off-ground counter; the racer controllers (pad and AI); the director's
input, view switching and TV tracking; the race states, HUD, sounds,
overlays' own updates and the rest of `RaceScene::Update`. The controls are
set once a tick and integrated on every step, so input latency is still one
tick.

**Fixed-step runs that stay fixed:** the `Settle` loops at load and at
standing and rolling starts (`race_world/race_start.cpp`), the one-off
placement step of a streamed traffic car or a newly given opponent vehicle
(1/60 from `[0x826193C8]`), and the lifted entries of `Vehicle::Tick` and
`TrackCollision::Tick`. They call the unchanged originals outside any
`DeltaStepScope`.

## The physics' conversions

A step can be longer than the original's 1/60 s: up to 19.2 ms in slightly late
frames, and up to 1/30 s after a hitch (two steps of the delta's cap, 1/15 s).
`StepScale()` is then above 1 and most conversions hold as they are. Three do a
step's several 1/60 s at once: the rev limiter (the throttle's share of the
step, and the time past a cycle's end off the next cut), the engine shake (runs
as often as whole 1/60 s are owed) and the tip correction (the torque's 1/60 s
share). The unit tests named `long_steps_*` and `*_long_step*` hold them, whole
cars, walls and crashes to the original at these steps, most to 1/15 s.

Inside a `DeltaStepScope` (`car_physics::DeltaStep()` true), each value the
original changed by a fixed amount per 1/60 s step scales with the step.
The scale is `StepScale()` = dt × 60 (`SubstepScale()` = `substep_dt` × 600
for each substep). Increments are multiplied by the scale, kept factors are
raised to its power, and lerps become 1 - pow(1 - k, scale). Outside a
scope (the flag off, `Settle`, the placement steps), every caller keeps the
original's constants and arithmetic. Values kept beside the vehicle (the
traction counter as a float, the engine shake's owed steps, the tip
correction's window) live in `DeltaStepState`, keyed by the vehicle's
address. It's erased at set-up and when the vehicle is destroyed, and
cleared at the replay resets. [delta-time-timers.md](delta-time-timers.md)
lists each converted value and each value kept on the tick.

Changes in the collision world, all under `DeltaStep()`:

- The car-to-car pairs are solved once per 1/30 s of game time with the
  time owed (`g_world_pairs_owed`, `g_pairs_share`), so a crash settles as
  it did once a tick. The ground and the walls still respond on every
  update.
- The tick's contacts are kept across its updates
  (`TrackCollisionWorldStep` notes them, `TrackCollisionFlags` puts them
  back). Flags are ORed and strengths summed, so the tick's readers (the hit
  sounds, damage and hit counts, the HUD) see every step's hits.
- The wall query's move allowances are divided by the world share (a
  tick's move, as the original's update saw it).
- `UpdateAtRest`'s contact strength and rest speed are scaled to the step.
- Input edges (shift up and down, the nitrous toggle) are latched until a
  step applies them (`VehicleLatchInputEdges`), because a logic pass whose
  delta is banked takes no step. The automatic gearbox's request 0x2000
  holds for every step of the tick, as in the original.

## The draw side and the fixes

What's drawn from a car's pose follows it on every pass. `Car::TickUpdate`
rewrites the draw block on every stepped pass, and every car part, the
headlight projectors, the car lighting, the shadows and the minimap's
markers are built from it at draw time. The parts below needed work of
their own. Each is behind `DeltaTimeOn()`:

- **The camera passes**: set again after the camera's step (above), so the
  interior doesn't judder against the car.
- **The race overlays** (`per_frame_logic.cpp`): on a render-only pass that
  stepped, the overlays record with this pass's camera passes
  (`SimStep_CurrentCameraPasses`). The marker above opponents is moved by
  its car's movement since the logic pass, then put back.
- **The light trails** (`ParticlesB`, the head and tail lights' particles):
  each particle is moved by its velocity × the tick's share simulated so
  far (`SimStep_TickFraction`). Sizes and fades are taken that share
  further. A head is added where the next tick's particle will appear, from
  the lamp's point now (`race_overlays::LampPointNow`), so the trail
  doesn't pop. Everything is put back after recording. No emission, `rand`
  call or counter runs on render-only passes.
- **The red trails behind the lights** (`ParticlesC`, four a car at the
  model's points 14-17, `--car_light_trails`;
  `race_overlays::ParticlesCStep` in `src/race_overlays/race_overlays.cpp`,
  called by the race overlays' handler in `per_frame_logic.cpp` after the
  updates and before the recording). The game emits an entry a tick at each
  light, ages the entries a tick at a time (life 20 ticks, fading over all
  20, alpha 20) and puts each entry a fixed link (speed × a scale × the
  table's size) behind the next. With delta time they step on every race
  pass that simulated time, logic and render-only, by
  `SimStep_RaceStepDelta()` × 30 (the pass's share of a tick; 0 when
  paused, on a banked pass or outside a race, where nothing steps): an entry
  at the light now (origin the emitter's previous place, as `Emit`) when in
  front of the camera, standing for the pass's share; every entry aged by
  the share (a fractional age, so the fade is smooth and a trail lasts as
  long in seconds as at 30 fps); the alpha taken from the continuous age and
  multiplied by the entry's share (the draw adds the quads, source alpha and
  one, so the trail's total brightness matches; the whole-number alphas
  carry their rounding to the next entry); the newest at the light, so the
  front is always on it, and each link times the newer entry's share. The
  entries use all 300 slots of the host struct (`Init` sets the capacity to
  300 and keeps the game's 20 as `tick_capacity`); entries are at least
  life / 298 ticks apart, and a shorter pass (above ~450 fps) adds its share
  to the newest instead, so about life × fps / 30 are live (~100 at 144
  fps, ~200 uncapped) and the slots don't run out (logged once if they
  would). On ticks, `UpdateParticlesC` only notes its emit and
  `ParticlesC::Update` only ages a ring of its own (a bit a tick,
  `tick_emits`) holding what the game's would, to draw `rand() % 3` as many
  times as the game does and only on ticks (`tick_jitter`, used by the
  entries of that tick), so the game's random sequence doesn't depend on
  the frame rate. Replay resets (`SimStep_ResetForReplay`) and mode changes
  empty the trails (`SimStep_ResetEpoch`), as does the game's own reset.
  Without delta time the game's once-a-tick code runs as before.
- **The glow's history** (`post_effects/record.cpp`, `GlowRecord`): the
  bloom's afterimage, blended over the bright pass by the tick's weight w
  (history = w × history + (1 − w) × current), was written back only when
  `RaceScene::Update` had set +48, on logic passes, so every light's glow
  and the star streaks built from it moved at 30 Hz. On a render-only pass
  that stepped it's written too, with w raised to the pass's share of a
  tick (w^s, s = delta × 30), so it fades as fast in time as at 30 fps.
  At 30 fps every pass is a logic pass, as the original.
- **The motion blur's previous view-projection**
  (`post_effects/record.cpp`) is taken between the tick's pair by the
  tick's share, so the blur stays a tick long.
- **The chase camera's follow** (`camera_modes/chase.cpp`,
  `ChaseFollow`): the share of the way to the car's turn the camera takes
  each call is taken for the pass's time, 1 - pow(1 - w, scale). Taken once
  a pass, a long frame turned the car three times as far while the camera
  closed the usual share, so the car's angle on screen snapped in sharp
  turns on uneven frame rates (the in-car views, fixed to the body, never
  did).
- **The chase camera's pull-back** (`ChaseUpdate`, the pull in global
  `0x826D8224`, the speed last seen in `0x826D8228`): the speed change is
  divided by the pass's share of a tick before the ±0.1 km/h thresholds,
  the ±0.04 push is scaled by the share, and the 10% easing is compounded
  over it (1 - 0.9^share, its 0.02 cap scaled by the share); a pass with no
  step keeps the pull. Taken once a pass, a frame's small speed change
  rarely passed the thresholds while the easing ran every frame, so at
  144 fps the camera hardly dropped back when speeding up (4% of a drive at
  the limit, against 50% at 30 fps) and came in further when braking.
- **The chase camera's speed shake** (`Camera::ShakeRandom`): the offset is
  drawn on logic passes only, and render-only passes put the tick's offset
  and amount back, so it snaps 30 times a second as the original does.
- **The look-back** (button 0x80) is set again by `DirectorCameraUpdate`
  when the latest tick set it, so holding it doesn't flicker.
- **The cockpit look on the right stick** (view 1): the look angle is set on
  every pass from the stick as it is now (`camera_modes::LookAngleNow` →
  `racer_controllers::CameraStickNow` → `action_mappers::AnalogRawNow`,
  over `input::XInput_PeekGamepad` and `input::Keyboard_PeekRace`, which
  read without counting packets or presses). It runs through the same
  scaling and dead zone the tick's `PlayerControl::ReadPad` uses. The input
  record and everything the logic reads stay on the tick. The racer's tick
  angle is kept when its latest logic pass didn't read its pad (AI-driven,
  frozen, paused, a disconnected pad, the pad replay playing).
- **The intro and cutscene cameras** (views 3 and 5, the rival intro): the
  tick notes what it placed. On a render-only pass that stepped,
  `DirectorCameraPass` places the shot again through the car's body matrix
  as it is now. For the intro's orbit it adds the tick's share to the
  frame count. For a cutscene it blends between the shot's animation at its
  time and at time + 1. No shot, cut, timer, fade cue or script advances on
  render-only passes, and the rival logo is unchanged.
- **The cockpit dials** (`hooks/cockpit_dials.cpp`, `--native_cockpit_dials`,
  on by default; the needles' native pose update): with delta time the
  gauges (car +696 to +720) are read on every pass, because
  `Car::TickUpdate` writes them every pass. The needles are placed on the
  car's pose now. Without delta time they read the logic pass's gauges and
  step once a tick, as on the 360. `--lift_pod_needles` (on) and
  `--check_native_cockpit_dials` (off) are the dials' own options.
- **The interior accessory's swing** (`accessories::StepDelta`, from
  `SceneModel::Update` in `hooks/scene_models.cpp`): stepped by
  `SimStep_PassDelta()`, the time the race simulated on that pass. That's 0
  on a banked or paused pass, and outside races 1/30 s on a logic pass and 0
  in between. At dt = 1/30 it stores exactly what the original does.

## Render-only passes and the 30 Hz side (with or without delta time)

Some flags keep render-only passes from advancing what should only move
once a tick. They matter at any frame rate above 30, delta time or not.
They live in `frame_pacing/per_frame_logic.cpp` unless noted, and are all on
by default:

| Flag | What it does |
|---|---|
| `--input_mappers_by_tick` (`hooks/input.cpp`) | The action mappers' update (`sub_8210B018`) runs on logic passes only, so input repeats (the pause menu's held direction) count ticks, not frames. This fixed the pause menu's too-fast repeat. |
| `--per_tick_ui_movies` | UI movie updates on render-only passes replay from the logic pass's saved state instead of advancing again. |
| `--per_tick_changed_ui_movies` | A UI movie changed after the logic pass's update (an animation started later in that pass) runs from its current state, which is then put back. |
| `--per_tick_ui_movie_tracks` | On render-only passes, animation tracks that add to a value the update doesn't put back are skipped (the pause sub-menus' arrow slid ~5× too far without it). On logic passes, each adding track's target is noted as put back or not. |
| `--per_tick_blink_timers`, `--per_tick_texture_animations`, `--per_tick_minimap_blink`, `--per_tick_play_time` | The car blink timers, texture animations, the minimap's blink clock and play time advance once a tick. |
| `--delta_model_animations` | The course's model animations (`Model::Animate`, from `Scenery::Draw` every pass: the signs' scrolling textures) advance by the pass's simulated time in ticks (`SimStep_PassDelta()` × 30) instead of one tick a pass, which ran them ~5× fast at 144 fps. |
| `--game_rand_by_tick` (`game_messages.cpp`) | Render-only passes don't advance the game's random seed (`sub_82293568`). Otherwise the TV camera's draws would make traffic depend on the frame rate. |
| `--redraw_race_overlays`, `--redraw_rival_logo` (`game_messages.cpp`) | The race overlays and the rival intro's logo are recorded on render-only passes too. |

## Replays

With delta time, the race and its replay would step by their own frames'
times and drift apart. So with the flag on, a replay also keeps a list of
entries of its own (`itc_recomp/src/replays/`), one for each pass that fed
the simulation. An entry holds the pass's delta (the exact float), its
flags (logic pass, input taken, simulated) and player 0's 20-byte input
record.

- **Recording** starts on the pass after the race's anchor
  (`RaceStates::OnCountdown`, which calls `RaceReplay::SaveStart`) and runs
  until the replay starts or `Replay::Keep` runs at the race's end. Pauses
  and fades aren't recorded.
- **Resets**: `SimStep_ResetForReplay` puts delta time's own state back to
  its start at `SaveStart`, `RestoreStart`, `RestoreEnd` and the replay's
  anchor. That covers the kept contacts, the pairs' owed time, the world's
  shares, the latched edges, every `DeltaStepState` and the notes. Then
  `TimeStep_RestartForReplay` makes the next pass a logic pass with nothing
  owed.
- **Playback** takes the entries' deltas in place of the frame's, and plays
  the entries due by real time (`replays::PlanPass`). A pass plays at most
  16 entries, and a lag of more than 0.25 s is dropped. The viewer's pause
  leaves "driving" until a pass uses an entry again. When the entries run
  out, the frame's own delta is used again.
- **Copies**: the race's, the kept replay's (the theater) and the save
  buffers' (`Replay::CopyFrom`).
- **Saved files** (`saves/slot_steps.cpp`): our own header (`ITRP`), the
  game's bytes unchanged, then the entries (`ITCR`, 28 bytes each; about
  1 MB per 5 minutes at 144 fps). A file without the header (older, or
  written with the flag off) plays its own records as before. A build with
  the flag off skips the header. Old replays played with the flag on
  desync, as accepted.

## Flags

| Flag | Default | What |
|---|---|---|
| `--delta_time` | false (`itc.toml`: false) | The mode itself |
| `--max_fps` | 0 (`itc.toml`: 144) | Frame cap; 0 is unlimited; set to 30 at start-up without `--delta_time` |
| `--log_fps` | false | fps, ticks/s, late ticks and grid restarts, once a second |
| `--log_sim_steps` | false | Once a second: passes, mean delta and steps by pass type, skipped passes, and the last 6 passes with the followed car's position |
| `--log_light_trails` | false | The first car's light trail head (`ParticlesB`) on every race pass, and once a second the first car's first red trail (`ParticlesC`): live entries, the newest's gap to the light and the mean scale by pass type |
| `--log_cutscene_motion` | false | One line a pass during views 3 and 5 (shot, time, camera moved or not, the cars' positions) |
| `--log_camera_stick` | false | Each change of the stick read now, with the pass type, the view and the tick's record |
| `--log_replay_steps` | false | Delta time replays: recording and playback starts, dropouts, mismatches, and positions at fixed ticks in the race and in the replay |
| `--log_camera_pass_records` | false | Which camera passes are recorded on logic and on render-only passes |
| `--smooth_chase_camera` | false | Ours: an exponential average of the chase camera's speed change before its pull-back thresholds |

## Testing and debugging

- An attract race with the flag on:
  `itc_recomp/tools/attract_race.sh 40 --delta_time=true --max_fps=144
  --log_sim_steps=true`. The log shows render-only passes stepping and the
  car moving on them. Attract races don't reach replays, camera intros or
  the cockpit view: those need a drive or the pad replay
  ([testing.md](testing.md)).
- With the flag off, the attract race's state digest and frame dumps should
  match a baseline from the build before a change. With it on they differ by
  design, so only "the same as before" checks apply to the flag-off path.
- **Unit tests**: [unit-tests.md](unit-tests.md) compares delta time's
  forms with the fixed step, function by function and on whole cars.
- **The step harness** (`--step_harness=vehicle|function|world|audit|all`,
  off by default; it needs `--delta_time=false` and refuses otherwise).
  Inside a logic pass's `RaceWorld::Tick`, it copies the simulation's state
  (the vehicles, bodies, collision world, input records and delta time's
  statics). It then steps the same game time the original way and delta
  time's way at several step rates, compares the results, and restores the
  state (checked by hash). Run it with
  `itc_recomp/tools/attract_race.sh 40 --step_harness=all`. Its lines start
  with `step harness:`. The tuning flags are `--step_harness_ticks`
  (default `120:90`), `--step_harness_k` (`1,30`), `--step_harness_steps`
  (`60,120,144,240,1000`), `--step_harness_sets`
  (`held,left,brake,throttle`), `--step_harness_order` (`tick`),
  `--step_harness_racers` (`player`), `--step_harness_uneven` and
  `--step_harness_trace`. The verdicts are explained in
  `itc_recomp/src/debug/step_harness.cpp`'s comments and in the archived
  doc.

## What's left / known limits

- Below 30 fps the race runs in slow motion (as the original does). Menus
  run at 30 fps.
- Kept on the tick, possibly worth moving: `brake_efficiency` and
  `oil_factor` wear in `VehicleStatus::Update` (slow drifts that the
  physics reads).
- Pulse flags raised for one physics step (backfire, `blow_off_open`,
  `unknown_2248`) aren't latched across a tick's steps, so the car sounds
  and overlays sample only the last step's. `UpdateBackfire`'s throttle-drop
  test compares consecutive steps, so a drop spread over short steps fires
  less often.
- The TV view's shot change can fall on a render-only pass.
- The marker and the light trails are moved by translation only. The light
  sprites (`UpdateLightSprites`, never seen in play), the skid-mark trails
  and the exhaust particles keep their tick positions.
- The glow's and screen objects' speed follow (`RaceScene::Update`: the
  glow's strength and history weight) is set once a tick, and whether it
  steps visibly hasn't been checked.
- The physics step's lifted fallback (taken only when the collision world's
  callback isn't known) runs unscaled.
- `--find_per_frame_state` and `FrameStateDiff` don't wrap the per-pass
  step.

History: the plan, the steps, the physics audit and the measurements behind
them are in `docs/archived_docs/delta-time.md`. Frame interpolation, which
delta time replaced, is in `docs/archived_docs/frame-interpolation.md` and
`docs/archived_docs/tick-replay.md`. The pause menu's input repeat and the
sub-menus' arrow are in `docs/archived_docs/pause-menu-fix.md`, and the
cockpit dials in `docs/archived_docs/cockpit-dial-interpolation.md`.
