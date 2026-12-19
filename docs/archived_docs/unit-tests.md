# Unit tests

The physics' unit tests (`itc_recomp/unit_tests/`, the target
`itc_unit_tests`, since 2026-12-18 on `merged-objects`): the car physics'
functions called directly, without the game, on cars made from scratch, to
check delta time's forms (`docs/archived_docs/delta-time.md`) against the old fixed step
and to see which paths the tests reach. They run in a fraction of a second:
no window, no game data, no other threads, no race.

The executable is built from the physics' own sources (`src/car_physics/`,
`src/vehicle/vehicle.cpp`, `src/collision/`, `src/track_collision/`,
`src/matrix_math/`, `src/c_runtime/math.cpp`, and since `accessory-draw`
the interior accessory's swing, `src/accessories/swing.cpp`) and what they reach
(`src/vehicle_accessors/`, `src/base/`, `src/memory/`, `src/image/`, the C
runtime's string and array helpers), with the game's float rules for the
physics (the same `-ffp-model=strict` list as `itc_recomp/CMakeLists.txt`)
and its CPU flags (`-march=x86-64-v2 -msse4.1`). It doesn't link
`src/lifted/` or the rest of the game: where the physics reaches them, a stub
stops the run (see "The stubs").

## Running them

From the repo root:

```sh
itc_recomp/tools/unit_tests.sh [build dir] [test name filter...]
```

It configures `itc_recomp/unit_tests/` as a project of its own in the build
dir (default `itc_recomp/out/build/unit-tests`; RelWithDebInfo, clang, no
LTO, instrumented for clang's source-based coverage), builds only
`itc_unit_tests` (about 10 s from scratch on 16 cores, a second or two after
a change to one file), runs it, and writes the coverage (next section). It
exits with the tests' status: 0 when every check passed.

- Filters pick the tests whose names contain any of them; the build dir
  comes first (`unit_tests.sh itc_recomp/out/build/unit-tests steering`).
  The coverage is then only theirs.
- Writers working at the same time each use a build folder of their own:
  `unit_tests.sh itc_recomp/out/build/unit-tests-<name>`.
- The executable on its own: `<build dir>/itc_unit_tests [-v] [--list]
  [filter...]`. `-v` prints every check, not only the failed ones.
- The game's build (`itc_recomp/out/build/linux-amd64-release`, target
  `itc`) isn't touched. The tests can also be added to the game's project
  with `-DITC_UNIT_TESTS=ON` (off by default; the target is left out of
  `all`), but the script's own folder is the usual way.

Each test prints `PASS` or `FAIL`, its check count and time, and under a
failure the failed checks (file, line, what, the values). A test with no
checks fails. The last line sums the run.

## Reading the coverage

`<build dir>/coverage/`, for `src/car_physics/`, `src/vehicle/vehicle.cpp`,
`src/track_collision/` and `src/collision/`:

- `summary.txt`: per file, the regions, functions, lines and branches
  covered (`llvm-cov report`).
- `functions.txt`: the same per function (`llvm-cov report
  -show-functions`).
- `uncovered.txt`: per function, the lines never run (as llvm-cov counts
  lines), the branches with an outcome never taken (`643:14 never true`: the
  condition at line 643, column 14, was never true), and the functions never
  called, by file and line (`itc_recomp/tools/unit_tests_coverage.py` over
  `llvm-cov export`'s JSON, `coverage.json`). Fully covered functions are
  left out.
- `tests.txt`: the run's output.

For a line-by-line view of one file: `llvm-cov show
-instr-profile=<build dir>/coverage/unit_tests.profdata <build
dir>/itc_unit_tests itc_recomp/src/car_physics/vehicle_update.cpp
-show-branches=count`.

## Writing a case

Add a `test_<area>.cpp` to `itc_recomp/unit_tests/` (the build picks up
every `.cpp` there; nothing else to change). `test_example.cpp` is the
pattern:

```cpp
#include "unit_tests/compare.h"
#include "unit_tests/environment.h"
#include "unit_tests/fixtures.h"
#include "unit_tests/framework.h"
#include "car_physics/car_physics.h"

namespace unit_tests {
namespace {

TEST(example_update_steering_smoothed) {
  Car car = MakeCar();
  Settle(car, 1.0);
  car.h->steering_input = 0.3f;
  car.h->steering_smoothed = 0.0f;
  CompareForms(car,
               {.step = [&](double) { car_physics::VehicleUpdateSteering(car.h, Frame() - 160); },
                .record = [&](Recorder& r) { r.Add("steering_smoothed", car.h->steering_smoothed); }},
               {{"steering_smoothed", 0.0, "half kept either way; float rounding", 1e-6}});
}

}  // namespace
}  // namespace unit_tests
```

The checks (`framework.h`): `CHECK_NEAR(a, b, tolerance, what)` (two NaNs
match), `CHECK_EQ_BITS(a, b, what)` (floats as floats, doubles as doubles),
`CHECK_EQ(a, b, what)` (integers), `CHECK(condition, what)`; `Note(text)`
prints a line under the test (with `-v` or when it fails). Checks report and
go on; a test fails when any of its checks failed.

Each test starts from no cars and delta time's state cleared (`BeginTest`):
no `DeltaStepScope` open, `DeltaStepStates()` empty, the collision world's
share 1.0, the latched input edges dropped, the ground flat at y = 0. After
it, every car's physics is destroyed (`EndTest`). Tests run in one process,
one after another, in no promised order.

The functions' `frame` arguments: `Frame()` (a stack frame with room above
and below; pass `Frame() - <the caller's offset>` as `VehiclePhysicsStep`
does, or just `Frame()`: the functions write their temporaries before they
read them).

### The comparison (`compare.h`)

`CompareForms(car, forms, tolerances[, splits])` runs the same 1/60 s from
the car's current state:

- the old form: `forms.step(FixedDt())` once, with no `DeltaStepScope`
  (`DeltaStep()` false: the original's constants and arithmetic);
- for each split, the steps one after another, each inside a
  `DeltaStepScope`, with the vehicle's `dt`, `inverse_dt` and `substep_dt`
  set as `VehicleBeginStep` and `VehicleSimStep` set them (1/dt, dt / the
  substep count), put back to the fixed step's after each step;

then calls `forms.record` after each run and checks every recorded output
against the old form's, within the tolerance whose name prefix matches it
best (`{prefix, abs, why, rel}`: |old - delta| <= abs + rel x |old|). An
output with no tolerance fails ("no tolerance stated"); say in `why` what
the difference comes from (or why it's exact). The car is put back to where
it started (`Take` and `Restore`), so several comparisons can follow from
one set-up.

The splits: `StandardSplits()` gives `2x1/120`, `4x1/240` and `7ms+9.67ms`
(uneven); `EvenSplit(k)` gives k x 1/(60 k); or list your own
(`{"label", {0.004, 0.0126667}}`, summing to 1/60). `forms.spans = n` runs n
spans of 1/60 s each way (the old form n steps). `forms.set_step_fields =
false` leaves the step fields alone (for a step that calls
`VehicleBeginStep` itself, as `PhysicsStep` does). `RunOld` and `RunDelta`
give one run's recorded outputs for other comparisons.

Whole steps for `forms.step`: `FixedStep(car)` (the old form's whole tick
step: `ApplyInput`, the edge flags cleared, `VehiclePhysicsStep`, the track
positions; its dt is the fixed one whatever it's passed),
`DeltaSimStep(car, dt)` (`vehicle::VehicleSimStep`: its own scope and step
fields, so with `set_step_fields = false`), `PhysicsStep(car, dt)`
(`VehiclePhysicsStep` alone, the substep's dt set for it). Comparing
`FixedStep` with `DeltaSimStep` compares the two forms of a whole step; a
single function (`VehicleUpdateSteering`, `VehicleUpdateDrivetrain`...)
isolates one change.

## The fixtures (`fixtures.h`)

A car is one of the seven vehicles in the game's own block
(`Vehicles::Create`'s, at `0x826C2E34`), set up as `Vehicle::SetUp`'s
physics part does it: its car data record (vehicle +3376) filled from a
`CarSpec`'s raw values (degrees, rpm, a torque curve normalized to its peak,
as `Vehicle::SetupFromCar` copies them from a car's specs), finished by the
game's own `CarData::ConvertUnits` and `CarData::Derive`, then
`Vehicle::SetUpPhysics` (the rigid body, its box, the collision object in
the world, the gearing) and the rest of `Vehicle::SetUp` the step reads.
The spec's defaults are a plausible rear-drive coupe (1,200 kg body, 2.6 m
wheelbase, 200 N m, six-speed manual, no turbo); they aren't any car of the
game's. With them the car settles on its four wheels in about a second,
pulls to ~8 m/s in two seconds of full throttle in first gear and turns
(`test_fixtures.cpp` checks it). Each field's comment in `fixtures.h` says
where it goes and what's known of it.

- `MakeCar(spec = {}, slot = 0)` returns a `Car`: its addresses (`vehicle`,
  `data`, `body`, `input`) and host structs (`h` the vehicle's
  `schema::VehicleData`, `cd` its car data, `rb` its rigid body, `in` its
  input record; `wheel(w)`, `front_axle()`, `rear_axle()`). It's placed at
  rest above the origin facing +x, wheels touching the ground.
- `Settle(car, seconds)`: that many fixed steps with the input as it is.
- Setters: `Place(car, x, y, z, heading)`, `SetVelocity`,
  `SetAngularVelocity`, `SetForwardSpeed(car, m/s)`, `MatchWheelSpins` (the
  wheels rolling at the car's speed), `SetRpm(car, rpm)`, `SetGear(car, g)`
  (-1 reverse, 0 neutral). Anything else: write the field on `car.h`,
  `car.wheel(w)`, `car.cd` or `car.rb` directly (the schema's names,
  `itc_recomp/src/schema/car_physics.h`).
- Input: `SetInput(car, {.kind, .steering, .throttle, .brake, .handbrake,
  .flags, ...rates})`, kinds `InputKind::kPad` (steering through
  `SteerTowards`), `kWheel`, `kAi` (`SetSteering`), `kNone`; flags
  `kInputShiftUp`, `kInputShiftDown`, `kInputReverse`, `kInputGearRequest`,
  `kInputNitrous`, `kInputDigitalSteer`, `kInputDigitalThrottle`,
  `kInputDigitalBrake`, `kInputDigitalHandbrake`. The record is the one
  `VehicleSimStep` reads for the car's slot (`[0x826C5B30 + 4 x slot]`).
- Gearboxes: `spec.gearbox` `Gearbox::kManual`, `kAutomatic` or `kCvt`;
  `spec.turbo`, `spec.blow_off`, `spec.nitrous`, `spec.drive_type` (0
  front, 1 rear, 2 all-wheel) for the other paths.
- Snapshots: `Take(car)` and `Restore(car, snapshot)` copy everything a step
  touches for one car (the vehicle's 6,272 bytes, its rigid body, its
  collision object's 320 bytes, its input record, its `DeltaStepState`);
  the steps after a restore repeat bit for bit.
- The ground: flat at y = 0 under every wheel and the body (the wheels'
  track positions stay 0, which `TrackCollision::Ground` answers with its
  flat plane). `SetGroundPlane({.set = true, .nx, .ny, .nz, .height,
  .surface})` (`stubs.h`) gives another plane (a slope, a surface value);
  `ResetGround()` the flat one.

## The environment (`environment.h`)

Set up once by the test main as the game's start-up does: the memory blocks
(`memory::MapGuest`: the heap, the image's block, the physical memory, the
handles), the image's data copied in (`image::CopyInto`: the .rdata
constants and the .data tables, such as the tires' magic formula
coefficients at `0x82600D00` and `0x82600D10` and the axle tables at
`0x8260181C`), the process heap's word, a 1 MiB stack (`memory::t_stack`),
the collision world (`CollisionWorld::Setup`, with the game's ground
callback) and the seven vehicles (`Vehicles::Create`). The log goes to
stderr at the error level.

## The stubs (`stubs.cpp`)

Where the physics reaches code that isn't linked, a stub prints `unit tests:
<what> reached` and aborts the run (a test that gets there needs a fixture,
or the path isn't one the tests take):

- `lifted::Call` (any lifted function: the refusals' originals);
- `ai_drivers::BranchMasksFor`, `minimap::RaceRacerVehicle`,
  `camera_modes::MatrixFromFloats`, `race_setup::RaceDataEntryConstruct`,
  `race_overlays::ParticleConstruct`, `c_runtime::AtexitFrom` (reached only
  through paths the tests don't take: the race's set-up, the static
  initializers);
- the course's route (`track_route::`: `SlicePoint`, `LanePoint`,
  `Normalize`, `Point`, `Follow`, the route file's copy): no course is
  loaded.

Two functions are wrapped with the linker's `--wrap` (the physics' calls go
to the stub, which may call the real one):

- `TrackCollisionGroundCallback`: the real one for the flat plane, the stub's
  plane when `SetGroundPlane` set one; a track position other than 0 stops
  the run (no track mesh);
- `TrackPositionUpdate`: does nothing (the wheels' track positions stay 0).

The fixtures' own guest calls (a refusal's original from
`VehiclePhysicsStep`, `VehicleApplyInput`'s `SteerTowards` fallback) stop
the run the same way.

## The cases by group

368 tests (62,380 checks before the accessory swing's 3 were added, about
1 s), by file:

- **Fixtures** (`test_fixtures.cpp`, 4; `test_example.cpp`, 1): the made-up
  car settles, pulls away and turns; snapshots restore bit for bit.
- **Step and body** (`test_step_body_scale.cpp` 7, `_rigid.cpp` 13,
  `_step.cpp` 18, `_physics.cpp` 15): `step_scale.h`'s scale and scopes; the
  rigid body (`Integrate`, impulses, set velocities); the step's callees
  one at a time (AntiLock, the brakes' torques, wheel loads, rolling
  resistance, the tire forces' accumulation); `VehiclePhysicsStep` and
  `VehicleSimStep` whole (at rest, driving, braking with ABS, airborne,
  upside down, tan's error path, the low-speed limit cycle, the physics
  step's refusal).
- **Vehicle state** (`test_state_input.cpp` 31, `_reset.cpp` 5,
  `_suspension.cpp` 14, `_drivetrain.cpp` 21, `_gearbox.cpp` 48):
  `ApplyInput`'s pieces (pad, wheel and AI steering, digital and analog
  pedals, the ramps), `SteerTowards`, the reset, the suspension's spring
  and wheel (droop, the ground's jump, no substeps), the drivetrain (one
  and both axles, reverse, neutral, the partial clutch, below idle, past the
  limit, the driven and free axles) and the gearbox (manual, automatic and
  CVT, shifts by request and by speed, pulling away, reverse, the clutch's
  ramps, held out while braking, the handbrake).
- **Per-step updates** (`test_update_engine.cpp` 31, `_turbo` and nitrous
  in it, `_steering.cpp` 15, `_tires.cpp` 19, `_brakes.cpp` 5,
  `_body.cpp` 19): traction control, the engine's torque (the rev limiter
  and its cycle, nitrous, the throttle's cut), the turbo (spool, cap,
  blow-off), `UpdateSteering`, `TurnWheels`, tire forces, grip and wear,
  backfire, brake heat, `UpdateAero`'s engine shake, `ApplyForces` (the tip
  correction on the ground, in the air, the tipped flag), `UpdateAtRest`.
- **Whole cars** (`test_input_whole_apply.cpp` 27, `_car.cpp` 24): the
  input path into `VehicleSimStep` (the latched edges, the gear request,
  the step fields put back), and whole cars over 1 and 30 ticks at 1/60
  (scoped), 1/120, 1/144, 1/240, 1/1000 and 7 + 11 + 15.3 ms: cruising,
  quarter and full lock (pad and AI), full brake (gentle, locking with and
  without ABS), from rest (manual, automatic, CVT), turbo, nitrous,
  reverse, dropped, tipped, at rest.
- **Collision** (`test_collision_world.cpp` 18, `_pairs_window.cpp` 6,
  `_narrow.cpp` 5, `_track.cpp` 7, `_wall_query.cpp` 12): the world's
  update against planes (resting, into a wall, scraping it, the surface
  paths), the pair clock and its wrap, crashes (head-on, into a fixed box,
  one-sided, a sweep of the narrow phase's corner, edge and overlap paths,
  the vertical drop), the push-out shares, the pairs' once-a-tick window
  (when the solve runs and with what time, a box placed anew or added in the
  window, an empty world, the mode change, the step harness's copy), the track's flags and kept
  contacts, the wall query's corner and edge tests with their allowances.
- **The interior accessory's swing** (`test_accessory_swing.cpp` 3, on
  `accessory-draw`): `SwingStep` at a whole tick against a transcription of
  the originals (`sub_820F0120`, `sub_820EFD70`), the swing angle with the
  anchor at rest under any cut of a tick, and a swerving path with each tick
  cut into shorter and uneven steps against whole ticks.

## The coverage

Over the physics' files (`unit_tests.sh`'s `summary.txt`, 2026-12-18):

| File | Lines | Branches |
|---|---|---|
| car_physics/vehicle_update.cpp | 99.72% | 88.84% |
| car_physics/vehicle_state.cpp | 98.98% | 87.80% |
| car_physics/vehicle_step.cpp | 98.98% | 74.11% |
| car_physics/rigid_body.cpp | 100% | 76.62% |
| car_physics/car_data.cpp | 96.50% | 69.67% |
| car_physics/vehicle_physics.cpp | 94.68% | 62.00% |
| car_physics/collision_world.cpp | 85.75% | 61.70% |
| track_collision/track_world.cpp | 89.39% | 74.66% |
| collision/box_box.cpp | 92.20% | 67.33% |
| collision/pairs.cpp | 98.91% | 75.00% |
| track_collision/track_wall_query.cpp | 52.91% | 41.42% |
| collision/impacts.cpp | 44.56% | 44.31% |
| vehicle/vehicle.cpp | 17.17% | 13.44% |
| track_collision/track_ground.cpp | 9.06% | 5.65% |
| track_cell.cpp, track_mesh.cpp, car_setup.cpp | 0% | 0% |
| Total | 64.15% | 51.51% |

The branch figures count about 4 branches a function from the
`ITC_NATIVE_RUNNING` logging macro, which never go both ways in one run.
`vehicle.cpp`'s step-path functions (`VehicleSimStep`, `ApplyInput`,
`SetSteering`, the edges) are fully covered; the rest of the file is set-up
and the route. `car_setup.cpp` is tuning, not the step.

Not reached, and why (`uncovered.txt` lists them by line):

- Unreachable on the step's path: dead conditions (`UpdateGearbox`'s
  `f12 < f0` after `!(f0 > f12)`, brake and throttle in neutral after line
  1328's test, `AxleReactionTorque`'s and `UpdateFreeAxle`'s `first >=
  first + 2`, `UpdateDrivetrain`'s rpm below idle after the spin's clamp,
  `UpdateTurbo`'s wastegate below 0, `EngineTorque`'s `i == 32`,
  `PhysicsStep`'s `UpdateTorqueSplit` returning false, `SetSteering`'s
  steer above 1), `UpdateTireForces`' slip-across clamps (|side| / max(...)
  is at most 1), the fallbacks for bodies, hits and objects that aren't host
  objects, the refusals for shapes that aren't boxes (cars are boxes,
  including `KeepSolveBoxes`' and the solve boxes' own), `Merge` and
  `Respond` with no hits, the contact pool running out, operator new
  failing.
- Reachable in play, not tested: the mesh-backed track queries
  (`track_cell.cpp`, `track_mesh.cpp`, most of `track_ground.cpp`, parts of
  `track_wall_query.cpp` and `track_walls.cpp`: `WallQueryTestCell`,
  `QueryWalls`, `GatherCells`, the ground under a track position). The tests
  answer the world's queries with planes; these need a synthetic mesh file
  (`plain::g_host_mesh`, a section with slices, triangles, walls and an
  outline). The wall query's dt-dependent allowances are tested directly
  (`test_collision_wall_query.cpp`). `VehicleTick` and `VehicleTickStatus`
  need a loaded route (`RoutePositionStep`); their steps are `FixedStep`,
  covered.

## What the tests found

Run together on 2026-12-18 the first suite (359 tests) failed 26: 14 were
test mistakes (a stated bound that didn't allow an inherent difference),
12 real step dependences or caused by one. Each fix is behind `DeltaStep()`
or in code only `--delta_time` runs (the flag off's arithmetic bit for bit
as before); `docs/archived_docs/delta-time.md`, "The unit tests", has the list.

1. **The clutch's coupling was per substep** (`UpdateDrivetrain`): the
   solve closes the clutch squared's share of the engine-to-wheels gap each
   substep; now 1 - pow(1 - c², the substep's share).
2. **The clutch held out while braking read one step's ramp**
   (`UpdateGearbox`): set to 0, then the end's ramp added 0.05 × the step's
   share in the same call, a level the drivetrain reads; now the whole
   0.05.
3. **Car-to-car crashes settled per world update** (`CollisionWorld::Update`,
   `SolvePairs`): a crash finished 2× to 33× faster in game time, and the
   narrow phase saw a step's move, not a tick's (a drop onto a roof read as
   an overlap, no impulse). The pairs are now solved once per 1/30 s of game
   time with the time owed, each box's placement at the window's start as
   its previous one; the ground and the walls every update.
4. **The crash strength was summed over the tick** (follows from 3, gone with
   it).
5. **The rev limiter's float residual** (`UpdateEngineTorque`): the timer
   ended just above 0, one more step cut each cycle (~10% less drive on the
   limiter); a timer under 1e-5 s now ends the window.
6. **The tip correction's rescale multiplied impulses** (`ApplyForces`): the
   torque divided by the step's share also scaled a wheel's droop impulse
   (a force ~1/dt); the torques' angular momentum is now carried over each
   1/60 s window's steps.
7. **The substeps shrank with the step** (`VehicleSimStep`): 10 a step,
   10,000 a second at 1 kHz, so per-substep behavior without dt (ABS's on
   and off, the clutch's share, the undriven wheels' tire loop) ran faster;
   now about the original's 1/600 s (`vehicle::DeltaSubsteps`).

Judged not conversions, given stated tolerances:

- The wall scrape (`collision_world_wall_scrape`): friction stops the slide
  at the hit point, which is the corner where the query found it, behind
  the wall by the closing speed × the update's step; the push-out moves the
  body, not the point, so friction's lever arm follows the penetration
  (1.616 m/s once a tick, 1.551 at 33 updates: the continuum's).
- The locking brakes' rpm (the clutch-out threshold crossed while the locked
  wheels drag the engine down, resolved to the step in both forms) and ABS's
  spins (one phase of a bang-bang cycle); the car's speed agrees.
- The low-speed front wheels' two-substep limit cycle (the 1/600 s
  substeps' own numerics, read at either phase).
- Thresholds crossed inside one step (the rev limiter's expiry, nitrous
  running out, the turbo's switch at boost 1 and its blow-off), first-tick
  turn-in (the old step's lead while the yaw builds), the resting bounce (e
  g dt), a ground jump at once.

**Steering**: no step dependence on its path. On the flat test ground delta
time turns slightly slower than the old form after 1 s at 100 km/h (full
lock, pad: -0.75% at 1/120, -1.00% at 1/144, -1.31% at 1/240, -1.72% at
1/1000; AI: -0.38% to -0.92%), shrinking toward the old form's numerics
as the step nears 1/60. What a player feels as too-fast turns comes from
outside what these tests reach (the track's ground and mesh, the camera,
step 3b's drawn pose, the inputs on the 30 Hz side).
