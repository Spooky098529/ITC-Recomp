# Delta time: the fixed-step timers, by area

This is a reference list of the places in the race simulation's per-tick
code that assume the fixed step (1/30 s a tick, 1/60 s a physics step,
1/600 s a substep), with what [delta-time.md](delta-time.md)'s
`--delta_time` does with each one now. It covers four areas: car physics,
vehicle and collision, race cameras, and the race tick with the AI. The
original list came from a two-pass read of the code (a finder and a checker
for each area). Its statuses are updated here to the code on this branch.
Search by function name: the code has moved since, so line numbers aren't
given.

Status values:

- **dt**: already in seconds (uses `h->dt`, `substep_dt` or a passed dt).
  Correct once the step's dt is fed through; no change needed.
- **scaled**: converted under `car_physics::DeltaStep()` (inside a
  `DeltaStepScope`, so only delta time's steps). Increments × `StepScale()`
  (dt × 60), factors `pow(k, scale)`, lerps `1 - pow(1 - k, scale)`. The
  original's arithmetic is kept outside a scope.
- **scheduled**: no arithmetic change. It now runs after every step, or
  once per 1/30 s of game time.
- **per pass**: moved to every pass by delta time's own code (render-only
  passes included).
- **tick**: logic that keeps the 30 Hz tick on purpose. It reads whatever
  state the simulation has reached.
- **left**: not converted yet; see "What's left" in
  [delta-time.md](delta-time.md).
- **no reader**: written but never read; nothing to do.

## Constants

| Address | Value | What |
|---|---|---|
| `0x820029EC` (.rdata) | 1/30 | The tick (`GetTimeDelta()` returns this exact float with the flag off) |
| `0x82601838` (.data) | 1/60 | The vehicle's physics step (`G::step_seconds()`) |
| `0x820029E4` (.rdata) | 1/600 | The substep (`Vehicle::Reset`) |
| `0x820029E8` / `0x82002978` | 1/60 / 60 | `Vehicle::Reset`'s `dt` and `inverse_dt` |
| `0x8260327C` (.data) | 1/30, set at run time | The collision world's step (`G::tick_step()`, 0 when cars don't collide) |
| `0x826193C8` (.data) | 1/60 | One-off placement step of a streamed traffic car / opponent |
| `0x82617730` (.data) | 1/30 | `AiDriver::ReactToOthers` |
| `0x826193A4` (.data) | 1/30 | `RaceProgress::TickFraction` |
| `0x82008E60` (.rdata) | -1/60 | `AiDriver::ReadVehicle`'s yaw scale |
| `0x820099D4` (.rdata) | 1.542857 = 30 × 3.6 / 70 | `MoveUnseen`'s ticks per meter at 70 km/h |

## Car physics

`src/car_physics/` (the physics step and its callees, the rigid body, the
collision world) and the parts of `src/vehicle/vehicle.cpp` that drive it.

| Function | What assumes the step | Status |
|---|---|---|
| `sub_820C3020` Vehicle::Tick | 2 steps of 1/60 a tick | Replaced, with the flag on, by `VehicleSimStep`: the pass's delta in one step to 19.2 ms, two past it (`SimStep_Count`) |
| `sub_820C3020` Vehicle::Tick | Edge flags 0x1, 0x2, 0x10000 cleared after the first step | scaled: latched by input record until a step applies them (`VehicleLatchInputEdges`) |
| `sub_820BFD30` Vehicle::ApplyInput | dt 1/60 for steering, ramps, handbrake (dt × 4) | dt: passed the step's dt |
| `sub_820AFAE8` Vehicle::BeginStep | Stores `dt`, `inverse_dt` | dt. Pinned back to 1/60 and 60 after each delta step (the AI reads `inverse_dt`) |
| `sub_820B0EE8` Vehicle::Reset | `substep_dt` 1/600 × 10 substeps | scaled: `DeltaSubsteps` keeps substeps about 1/600 s, `substep_dt` = dt / count |
| `sub_820B0198` SuspensionSpring, `sub_820B0908` AccumulateTireForces, RollingResistance, UpdateFreeAxle, UpdateDrivenAxle | `substep_dt` loops, `substep_dt / dt` averaging | dt (correct once `substep_dt` follows dt) |
| `sub_820B3F80` UpdateTireForces | Minimum slip 0.0006 / `substep_dt` | scaled: held at 0.36 m/s |
| `sub_820B4778` UpdateDrivetrain | `unknown_2224` smoothed rpm, × 0.2 kept a substep | scaled: `pow(0.2, SubstepScale())` |
| `sub_820B4778` UpdateDrivetrain | Clutch coupling c² as a share per substep | scaled: `1 - pow(1 - c², substep share)` |
| `sub_820B0718` AntiLock | `abs_count` per substep; on/off per substep | no reader (count). On/off rate follows the substeps, ~600 Hz kept by `DeltaSubsteps` |
| `sub_820B1790` TractionControl | Counter ±1 a step, cap 30 | scaled: a float in `DeltaStepState`, ± the scale; the field holds its whole part |
| `sub_820B22D8` UpdateEngineTorque | Rev limiter timer 0.05 s | scaled: the free window kept at 1/60 s at any step (a longer step gets that share of the throttle); a timer under 1e-5 s ends |
| `sub_820B22D8` UpdateEngineTorque | Nitrous drain = throttle a step | scaled |
| `sub_820B4CF0` UpdateGearbox | Shift timer | dt |
| `sub_820B4CF0` UpdateGearbox | Clutch +0.05 a step (both ramps) | scaled. Held-out-while-braking gets the whole 0.05 (a level read the same step) |
| `sub_820B4CF0` UpdateGearbox (CVT, one gear) | Ratio slew ×0.99654 / ×1.00347 a step | scaled (bounds raised to the scale) |
| `sub_820B5FD8` SteerTowards, `Ramp*` | rate × dt | dt |
| `sub_820B18B8` UpdateSteering | `steering_smoothed` half kept a step | scaled: `pow(0.5, scale)`; also on tan's error path |
| `sub_820B24A8` UpdateTurbo | Spool 0.1, cap 0.4 | scaled: spool with throttle as an increment 0.1 × pressure × scale; above the cap the 1/60 map's fractional iterate |
| `sub_820B24A8` UpdateTurbo | Blow-off -3.0 / +throttle a step, cut factor | scaled. The opening test still looks two 1/60 s steps ahead |
| `sub_820B24A8` UpdateTurbo | `blow_off_open` one-step pulse (car sounds read it once a tick) | left (not latched) |
| `sub_820B35C8` UpdateBrakeHeat | Heat, cooling, fade recovery × dt | dt (no reader outside the function) |
| `sub_820B35C8` UpdateBrakeHeat | Fade build-up without dt | scaled (no reader) |
| `sub_820B3788` UpdateBackfire | Cap 5 + 4 × dt × count | scaled: 1/60 in place of dt |
| `sub_820B3788` UpdateBackfire | Fires on a throttle drop of 0.2 between steps; `backfire` one-step pulse | left |
| `sub_820B39C8` UpdateTireWear | Wear × dt, cap 0.05 a step | scaled (cap) |
| `sub_820B2A48` UpdateAero | Engine shake phase + rpm × 5 a step, one-step push | scaled: runs once per whole 1/60 s owed (several in a longer step), push × 1/scale (same impulse); the extra part taken out of `unknown_80/84` |
| `sub_820AFDA8` TurnWheels | Drawn wheel angle limit ±0.52 rad a step | scaled |
| `sub_820B7658` RigidBody::Integrate | dt-explicit; damping terms never run for cars | dt |
| ApplyForces | Tip correction sets the spin every step | scaled: torques' angular momentum carried over each 1/60 s window, a longer step's torque cut to 1/60 s of it (`tip_window`, `tip_built`) |
| UpdateAtRest | Contact strength (an impulse) < 70; rest speed 0.08 m/s | scaled: strength / (step × 30), speed × the step's share |
| `sub_820B87B0` SolvePairs | Pair clock += dt, next check < clock + dt | dt (clock in seconds) |
| `sub_820B87B0` SolvePairs | Push-out shares (x, z all; y a quarter) a solve | scheduled: pairs solved once per 1/30 s of game time with the time owed; shares by `g_pairs_share` |
| `sub_820B92C8` CollisionWorld::Update | Once a tick after both steps; impulses with factor 1.0 | scheduled: after every step (`TrackCollisionWorldStep`); impulses unchanged |
| `sub_820B8D30` CollisionWorld::Create | World +4 = 1/30 | no reader |
| `sub_820C23E8` VehicleStatus::Update | `brake_efficiency` worn by speed × 1/30; `oil_factor` wear a tick (both read by the physics) | tick (left: slow drifts) |
| `sub_820C23E8` VehicleStatus::Update | Temperatures eased × 1/30; odometer speed × 1/30 | tick |
| `sub_820C0150` Vehicle::GetDistancePerFrame | speed × 1/30 | tick (only 30 Hz race progress reads it; must stay 1/30) |
| BeginStep `step_count`, `sub_820C0118` Vehicle::Refresh's f1 | Step counter; 1/60 in f1 | no reader |

## Vehicle and collision

`src/vehicle`, `src/vehicle_accessors`, `src/racer_controllers`,
`src/collision`, `src/track_collision`, and the collision world's schedule.

| Function | What assumes the step | Status |
|---|---|---|
| `sub_820FF050` TrackCollision::Tick | World update with 1/30 (or 0) once a tick | scheduled: `TrackCollisionWorldStep` each step with `g_world_share` = dt × 30 |
| `sub_820FF050` TrackCollision::Tick | Off-ground counter +1 a tick (landing at 10) | tick (`TrackCollisionFlags`) |
| `sub_820FF050` TrackCollision::Tick | Contact flags and status +76 rebuilt from the last update's contacts | scheduled: each update's contacts noted, flags ORed, strengths summed, restored for the tick's readers |
| `sub_820B92C8` CollisionWorld::Update | Contact list cleared every update | scheduled (as above) |
| `sub_820BBB20` CollisionPair::NextCheckTime | Seconds; default one step on | dt |
| `sub_820BB758` CollisionShape::Place, FindImpact (`impact_time_limit` 1.01) | Sweep from the last update's placement; fractions of the move | dt. For pairs, each box's placement at the 1/30 s window's start stands in for its previous one (`CollisionWorldForgetSolveBox` for a box placed anew) |
| Wall query (`track_wall_query.cpp`): CornersThroughWall, EdgesAcrossWall | Allowances from the last update's move | scaled: moves divided by the world share |
| `sub_820BFD30` ApplyInput | Flag 0x2000 (automatic's request) never cleared | Kept for every step of the tick, as the original keeps it for both steps |
| `sub_8215FCA8` PlayerControl::ReadPad | Pad to input record once a tick; reverse from speed and gear | tick |
| `sub_821604C8` PlayerControl::Update → InputRecording::Append / Next | One record a tick (54,000 max) | tick. With `--delta_time` the replay also keeps entries for each pass (`src/replays/`) |
| PedalCurve (in ApplyInput) | Response curve | Not time |
| Settle (`race_start.cpp`) | 30 or 300 ticks in one call at load and starts | Fixed on purpose (no scope) |
| RaceManager::Stream (in RaceWorld::Tick) | Unspawned racers' slot and slice counters a tick | tick |

## Race cameras

`src/camera_modes/` and `src/cameras/`. There's no 1/30 constant in them:
each update assumes one call per tick. With delta time,
`DirectorCameraUpdate` calls the views' updates on every stepped pass.

| Function | What assumes the step | Status |
|---|---|---|
| `sub_82153640` ChaseCamera::Follow | Orbit quaternion blend 0.07 a call (least 0.1) | left: applied per pass, so tighter at high frame rates |
| `sub_82154808` ChaseCamera::Update | Pull back: speed change per call vs ±0.1 km/h, ±0.04 a call, 10% decay capped 0.02 (globals `0x826D8224`, `0x826D8228`, shared with the TV view's fallback chase camera) | scaled: change ÷ share before the thresholds, push × share, decay 1 - 0.9^share (cap × share); a pass with no step keeps the pull |
| `sub_82152BD8` Camera::ShakeRandom | Two `rand()` draws an update above 150 km/h | tick: drawn on logic passes; render-only passes put the tick's offset and amount back (no draws), so the shake snaps 30 times a second |
| `sub_82154808` ChaseCamera::Update | Look-back (+380) for one update | per pass: set again by `DirectorCameraUpdate` when the tick set it |
| `sub_821594B8` CameraDirector::Update | Buttons, view switching, `SetMode`, TV tracking | tick |
| `sub_821594B8` CameraDirector::Update | View 1's look angle from the tick's input record | per pass: `LookAngleNow` from the stick read now |
| `sub_82155E58` IntroCamera::Update | Orbit t = frames × 1/60; frames +1 a tick | per pass: the tick's share added to the frames on render-only passes; the counter itself stays on the tick |
| `sub_82152E78` IntroCamera::StepShot | 30-tick shots | tick. The shot is placed through the car's matrix again each pass |
| `sub_82155800` CutsceneShot::Step, CameraAnims (baked one sample a tick) | time +1 a tick; integer sample index | per pass: blended between time and time + 1 by the share; time advances on the tick |
| `sub_82155A28` Cutscene::Step, `sub_82152290` FadeCue::Step | Frame counters, fades in ticks | tick |
| `sub_821593D8` TvCamera::Update | `rand() % 4` filter pick a tick; fallback chase camera updated each tick | tick (filter); fallback chase as the chase camera above |
| `sub_821562F8` TvCamera::Step | Positional along the route | Not time (runs after each step) |
| Views 1 and 2 (in-car, bumper) | Positional | Not time |
| CameraTarget::Track, Viewport::UpdateEntries | Previous update's values | Follow reads them per update, as above |

## The race tick and the AI

The race mode's dispatch (`docs/functions/game-modes.md`) delivers Update to
its machines in this order: +848 course set-up, +97548 RaceFlow (the racer
controllers), +116812 RaceWorld (`RaceWorld::Tick`, the simulation), +10528
the camera director, +107168 race states, +87936 race scene
(`Car::TickUpdate`), +128664 HUD, +138284 sounds, +147944 overlays.

| Function | What assumes the step | Status |
|---|---|---|
| `sub_82174BC0` RaceWorld::Tick | Stream, AI update, TickVehicles, TrackCollision::Tick, RefreshVehicles in one call | Split: the three simulation calls replaced by `race_world::SimSteps`; streaming and AI stay on the tick |
| `sub_821714D8` RaceManager::TickVehicles | One tick per call | Replaced as above (flag on) |
| `sub_821724F8` StreamTraffic, `sub_821706E8` GiveVehicle | One 1/60 placement step | Fixed on purpose |
| StreamTraffic, MoveUnseen | Slot ages, traffic every 90 ticks, slice ticks, 70 km/h virtual speed | tick |
| `sub_8213AEF0` AiDriver::UpdateSteering, `sub_8213A428` UpdatePedals | Slew 0.2 a tick, yaw corrections | tick (the AI's outputs are held between ticks like a pad sampled at 30 Hz) |
| `sub_821467F0` AiDriver::ReadVehicle | yaw = `inverse_dt` × angular velocity × -1/60 | tick: `inverse_dt` pinned back to 60 after each delta step |
| AiOther::Update, PlanReaction, ReactToOthers, UpdateTimer | Closing rates in meters a tick, 120-tick timers | tick |
| AiSkill::Update / TriggerEnds | 150-tick triggers | tick |
| `sub_82146608` AiDriver::UpdateAgainstPlayer | Stuck counter a tick | tick |
| `sub_8213B058` AiDriver::Drive | Reversing steering × -0.5 a tick | tick |
| RaceTime::FromTicks, RaceStates::RaceTick, RaceProgress::CountTime | 30 ticks a second | tick |
| RaceProgress::FollowRoute, TickFraction | Distance a tick, sub-tick timing with 1/30 | tick |
| RaceProgress::CountHits, Damage, DrainSp | Per-tick holds and costs | tick (read the tick's kept contacts) |
| RaceStates: countdown (120), standing start (900), RacersStill (30), DemoTick (1,800), FreeStartTick (90), LinkTick stats | Tick counts | tick |
| `sub_8215C780` Car::TickUpdate | Copies the pose, wheels, gauges to the draw block once a tick | per pass: `RaceUpdateSimTickUpdate` without the logic (no model remade) |
| ScreenFades::Update | Fades in ticks | tick |
| `sub_82107910` Modes::Tick | Play time +1 a pass | tick (`--per_tick_play_time`) |

History: the full findings with the finder's and checker's call trees and
notes are in `docs/archived_docs/delta-time-timers.md`, and the plan they
fed is in `docs/archived_docs/delta-time.md`.
