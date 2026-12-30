# Unit tests

The physics' unit tests (`itc_recomp/unit_tests/`, the executable
`itc_unit_tests`) call the car physics, the collision world and the track
collision directly, without the game, on cars made from scratch. Most cases
compare [delta-time.md](delta-time.md)'s forms (the same game time split
into shorter or uneven steps, each in a `DeltaStepScope`) with the original
fixed 1/60 s step, within stated tolerances. There are 438 tests, and they
run in about 8 seconds, most of it one test
(`collision_long_steps_passed_through`): no window, no game data, no other threads, no race.
`itc_recomp/tools/unit_tests.sh` builds them in a folder of their own and
writes clang source-based coverage reports. No CI workflow runs them; they
run locally.

## Where it lives

| Path | What |
|---|---|
| `itc_recomp/unit_tests/CMakeLists.txt` | The target: the physics' sources, what they link against, the game's float and CPU flags |
| `itc_recomp/unit_tests/framework.*`, `main.cpp` | `TEST`, the checks, the runner (filters, `-v`, `--list`) |
| `itc_recomp/unit_tests/environment.*` | The process set-up (memory blocks, image data, stack, collision world, the seven vehicles), `BeginTest`, `EndTest`, `Frame()` |
| `itc_recomp/unit_tests/fixtures.*` | `MakeCar`, the `CarSpec`, setters, input, whole steps, snapshots |
| `itc_recomp/unit_tests/fixtures_*.h` | Helpers for each group (state, update, step and body, collision, whole-car input) |
| `itc_recomp/unit_tests/compare.*` | `CompareForms`, the splits, tolerances, `RunOld`/`RunDelta` |
| `itc_recomp/unit_tests/stubs.*` | Stubs where the physics reaches code that isn't linked; the ground plane |
| `itc_recomp/unit_tests/extract_lifted.py`, `traced_memory.h` | Lifted functions copied out of their batch at build time, with a call after each of their 32-bit loads and stores that a test can set ("Lifted code and threads") |
| `itc_recomp/unit_tests/test_*.cpp` | The cases |
| `itc_recomp/tools/unit_tests.sh` | Configure, build, run, coverage |
| `itc_recomp/tools/unit_tests_coverage.py` | `uncovered.txt` from `llvm-cov export`'s JSON |

What the executable is built from (`CMakeLists.txt`):

- **The physics**, with the game's float rules (`-ffp-model=strict
  -ffp-contract=off`, as in `itc_recomp/CMakeLists.txt`):
  `src/car_physics/`, `src/vehicle/vehicle.cpp`, `src/collision/`,
  `src/track_collision/`, `src/matrix_math/matrix_math.cpp`,
  `src/c_runtime/math.cpp` and `src/accessories/swing.cpp`; and
  `src/race_event/conditions.cpp` (the unlock tests), under the same rules.
- **What they reach**, with default float rules: the C runtime's string and
  array helpers, `src/vehicle_accessors/`, `src/data_tables/`, parts of `src/base/`,
  `src/memory/` and `src/image/`.
- **CPU flags**: on x86-64, the game's (`-march=x86-64-v2` when built on its
  own, `-msse4.1`), so the arithmetic matches the game's.
- Every `*.cpp` in the folder, picked up by a glob.

It doesn't link `src/lifted/` or the rest of the game; the lifted functions a
test needs are copied out of their batch ("Lifted code and threads").

## Running them

From the repo root:

```sh
itc_recomp/tools/unit_tests.sh [build dir] [test name filter...]
```

- It configures `itc_recomp/unit_tests/` as a top-level project in the build
  dir (default `itc_recomp/out/build/unit-tests`; RelWithDebInfo, clang,
  Ninja if found, `ITC_UNIT_TESTS_COVERAGE=ON`). It builds only
  `itc_unit_tests`, runs it, and writes the coverage. It exits with the
  tests' status (0 when every check passed).
- It needs `clang++`, `llvm-cov` and `llvm-profdata`, with or without a
  version suffix (llvm-cov must match the compiler).
- Filters pick the tests whose names contain any of them. The build dir
  comes first: `unit_tests.sh itc_recomp/out/build/unit-tests steering`.
  The coverage then covers only those tests.
- Agents or people working at the same time should each use their own
  folder: `itc_recomp/out/build/unit-tests-<name>`.
- The game's build (`itc_recomp/out/build/linux-amd64-release`) isn't
  touched. The target can also be added to the game's project with
  `-DITC_UNIT_TESTS=ON` (off by default; it's left out of `all`).
- To run the executable on its own: `<build dir>/itc_unit_tests [-v]
  [--list] [filter...]`. `-v` prints every check, not only the failures.

Each test prints `PASS` or `FAIL`, its check count and time. Failed checks
follow, with file, line, what and the values. A test with no checks fails.
The last line sums up the run.

## Coverage reports

`<build dir>/coverage/` covers `src/car_physics/`, `src/vehicle/vehicle.cpp`,
`src/track_collision/` and `src/collision/`:

- `summary.txt`: regions, functions, lines and branches covered for each
  file (`llvm-cov report`).
- `functions.txt`: the same for each function.
- `uncovered.txt`: for each function, the lines never run, the branches with
  an outcome never taken (`643:14 never true`), and the functions never
  called. Fully covered functions are left out.
- `tests.txt`: the run's output.

For one file line by line:

```sh
llvm-cov show -instr-profile=<build dir>/coverage/unit_tests.profdata \
  <build dir>/itc_unit_tests itc_recomp/src/car_physics/vehicle_update.cpp \
  -show-branches=count
```

The tests build as RelWithDebInfo, so the `ITC_NATIVE_RUNNING` logging
macro is compiled out and adds no branches (before 2026-12-19 it added
about 4 a function).

## Writing a case

Add a `test_<area>.cpp` to `itc_recomp/unit_tests/`. The glob picks it up
(rerun the script; `CONFIGURE_DEPENDS` reconfigures). `test_example.cpp` is
the pattern:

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

**Checks** (`framework.h`):

- `CHECK_NEAR(a, b, tolerance, what)`: two NaNs match.
- `CHECK_EQ_BITS(a, b, what)`: floats compared as floats, doubles as
  doubles.
- `CHECK_EQ(a, b, what)`: integers.
- `CHECK(condition, what)`.
- `Note(text)` prints a line under the test (shown with `-v` or when the
  test fails).

A failed check is reported and the test goes on. The test fails if any of
its checks failed.

**Isolation.** Each test starts from no cars and delta time's state cleared
(`BeginTest`): no scope open, `DeltaStepStates()` empty, the world share
1.0, latched edges dropped, flat ground at y = 0. Afterward every car's
physics is destroyed (`EndTest`). Tests share one process and run in no
promised order.

**Frames.** Pass `Frame()` (a stack frame with room above and below), or
`Frame() - <the caller's offset>` as `VehiclePhysicsStep` does, to the
functions' `frame` arguments.

### Lifted code and threads

A lifted batch reaches too much of the game to link, so `CMakeLists.txt` runs
`extract_lifted.py` to copy named functions out of it, at every build where the
batch changed. The test gives stand-ins for what they call
(`lifted::entry::e<address>`).

The copies' 32-bit loads and stores call `g_after_access` (`traced_memory.h`)
when it's set. To test two threads' code, run one side there: it lands between
any two of the other's accesses, the same way every time, with no threads and no
luck. Check that such a test fails on the code before the fix.
`test_rival_logo_load.cpp` is the pattern.

### Comparing the forms (`compare.h`)

`CompareForms(car, forms, tolerances[, splits])` runs the same 1/60 s from
the car's current state, two ways:

- **the old form**: `forms.step(FixedDt())` once, with no scope (the
  original's arithmetic);
- **each split**: the split's steps in order, each inside a
  `DeltaStepScope`, with the vehicle's `dt`, `inverse_dt` and `substep_dt`
  set as `VehicleSimStep` sets them, and put back after each step.

`forms.record` runs after each run. Each output is checked against the old
form's, using the tolerance whose name prefix matches best (`{prefix, abs,
why, rel}`: |old - delta| <= abs + rel × |old|). An output with no
tolerance fails, and `why` must say where the difference comes from. The car
is restored afterward (`Take`/`Restore`), so several comparisons can follow
one set-up.

- **Splits**: `StandardSplits()` gives 2 × 1/120, 4 × 1/240, and 7 ms then
  the rest. `EvenSplit(k)` gives k × 1/(60 k). You can also list your own
  steps, summing to 1/60.
- `forms.spans = n` runs n spans of 1/60 s each way.
  `forms.set_step_fields = false` leaves the step fields alone, for steps
  that set them themselves.
- `RunOld` and `RunDelta` return one run's recorded outputs for other
  comparisons.
- **Whole steps**: `FixedStep(car)` is the old whole step (`ApplyInput`,
  edges, `VehiclePhysicsStep`, track positions at the fixed dt).
  `DeltaSimStep(car, dt)` is `vehicle::VehicleSimStep`, with its own scope
  and step fields, so use `set_step_fields = false` with it.
  `PhysicsStep(car, dt)` runs `VehiclePhysicsStep` alone.

### Fixtures (`fixtures.h`)

- `MakeCar(spec = {}, slot = 0)`: one of the game's seven vehicles, set up
  as `Vehicle::SetUp`'s physics part does it. Its car data comes from a
  `CarSpec`'s raw values, run through the game's own
  `CarData::ConvertUnits` and `Derive`, then `Vehicle::SetUpPhysics`. The
  defaults are a plausible rear-drive coupe (1,200 kg, 2.6 m wheelbase,
  200 N m, six-speed manual, no turbo), not one of the game's cars. It
  starts at rest above the origin facing +x. `Car` exposes the addresses
  (`vehicle`, `data`, `body`, `input`), the host structs (`h`, `cd`, `rb`,
  `in`) and `wheel(w)`, `front_axle()`, `rear_axle()`.
- `spec.gearbox` (`kManual`, `kAutomatic`, `kCvt`), `spec.turbo`,
  `spec.blow_off`, `spec.nitrous` and `spec.drive_type` (0 front, 1 rear,
  2 all-wheel) select the other paths.
- `Settle(car, seconds)` runs fixed steps with the input as it is.
- Setters: `Place`, `SetVelocity`, `SetAngularVelocity`, `SetForwardSpeed`,
  `MatchWheelSpins`, `SetRpm`, `SetGear` (-1 reverse, 0 neutral). For
  anything else, write the schema field directly
  (`itc_recomp/src/schema/car_physics.h`).
- Input: `SetInput(car, {.kind, .steering, .throttle, .brake, .handbrake,
  .flags, ...})`. The kinds are `kPad`, `kWheel`, `kAi` and `kNone`. The
  flags are `kInputShiftUp`, `kInputShiftDown`, `kInputReverse`,
  `kInputGearRequest`, `kInputNitrous` and the `kInputDigital*` set.
- `Take(car)` and `Restore(car, snapshot)` copy everything a step touches
  for one car, so steps after a restore repeat bit for bit.
- Ground: flat at y = 0. `SetGroundPlane({...})` (`stubs.h`) sets a slope or
  a surface value, and `ResetGround()` restores the flat plane.

### Stubs (`stubs.cpp`)

Where the physics reaches code that isn't linked, a stub prints `unit tests:
<what> reached` and aborts. Either the test needs a fixture, or the path
isn't one the tests can take. The stubbed code: `lifted::Call` (any lifted
fallback), the AI's branch masks, the minimap's racer vehicle, the camera
matrix helper, the race data entry and particle constructors, `atexit`, and
the course route's functions (no course is loaded). Two functions are
wrapped with the linker's `--wrap`:

- `TrackCollisionGroundCallback` answers with the flat or set plane. A
  track position other than 0 stops the run, because there's no track mesh.
- `TrackPositionUpdate` does nothing.

## What's covered

The groups, by file (test counts as of this writing):

- **Fixtures** (`test_fixtures.cpp` 4, `test_example.cpp` 1): the made-up
  car settles, pulls away and turns; snapshots restore bit for bit.
- **Step and body** (`test_step_body_scale.cpp` 7, `_rigid.cpp` 13,
  `_step.cpp` 18, `_physics.cpp` 15): `step_scale.h`, the rigid body, the
  step's callees one at a time, and `VehiclePhysicsStep` and
  `VehicleSimStep` whole (at rest, driving, ABS braking, airborne, upside
  down, the error and refusal paths).
- **Vehicle state** (`test_state_input.cpp` 31, `_reset.cpp` 5,
  `_suspension.cpp` 14, `_drivetrain.cpp` 21, `_gearbox.cpp` 48):
  `ApplyInput`'s pieces, `SteerTowards`, the reset, the suspension, the
  drivetrain and the gearbox (manual, automatic, CVT, the clutch's ramps).
- **Per-step updates** (`test_update_engine.cpp` 31, `_steering.cpp` 15,
  `_tires.cpp` 19, `_brakes.cpp` 5, `_body.cpp` 19): traction control, the
  rev limiter, nitrous, the turbo, `UpdateSteering`, `TurnWheels`, tires,
  backfire, brake heat, the engine shake, `ApplyForces`' tip correction,
  `UpdateAtRest`.
- **Whole cars** (`test_input_whole_apply.cpp` 27, `_car.cpp` 24): the
  input path into `VehicleSimStep` (latched edges, the gear request), and
  whole cars over 1 and 30 ticks at 1/60, 1/120, 1/144, 1/240, 1/1000 and
  uneven steps: cruising, steering (pad and AI), braking (with and without
  ABS), from rest with each gearbox, turbo, nitrous, reverse, dropped,
  tipped, at rest.
- **Long steps** (`test_long_steps.cpp` 6, `long_steps_*` in
  `test_input_whole_car.cpp` 14): steps over 1/60 s, as in late frames
  (`LongSchedules`: 17 ms to 1/30 s; to 1/15 s where a case says so): the number
  of steps a frame, the rev limiter's duty, the engine shake, the tip correction, whole
  cars against the original, and the ride's stability.
- **Collision** (`test_collision_world.cpp` 20, `_pairs_window.cpp` 6,
  `_narrow.cpp` 5, `_track.cpp` 7, `_wall_query.cpp` 14,
  `_long_steps.cpp` 3): world updates
  against planes (resting, walls, scraping), the pair clock, crashes and the
  narrow phase's paths, push-out shares, the pairs' once-per-1/30 s window,
  the track's kept contacts, the wall query's allowances; and by the frame's
  length, stepped as the game steps it: scrapes, crashes at angles, how often
  cars go through each other, posts and wall ends.
- **The interior accessory's swing** (`test_accessory_swing.cpp` 3):
  `SwingStep` at a whole tick against a transcription of the originals
  (`sub_820F0120`, `sub_820EFD70`), and shorter or uneven steps against
  whole ticks.
- **The final bosses' unlocks** (`test_race_event_unlocks.cpp` 4), not
  physics: `src/race_event/conditions.cpp` on a save made from scratch with
  everyone but the eight final bosses beaten. The order they open in, which
  unbeaten opponents keep an area's boss waiting, early saves, and the level.
- **The opponent's car online** (`test_car_sync.cpp` 7): a car driven on one
  made-up PC and its copy on another, with delay, jitter and loss between
  them at 30, 60 and 144 fps; `-v` prints how far the copy is off. Two games
  whose cars run into each other, silence, gears, the sending rate.
- **The rest of multiplayer**, not physics ([networking.md](networking.md)): the start's timing
  (`test_battle_start.cpp` 3), the check of a received car (`test_car_check.cpp` 6), Live's answers
  (`test_live_answers.cpp` 6), the results' rules (`test_results_rules.cpp` 4), the session's globals
  (`test_session.cpp` 3) and the leaderboard's rows (`test_leaderboard.cpp` 4).
- **The rival logo's load** (`test_rival_logo_load.cpp` 1), not physics: the
  loader finishing at every point of `RivalLogo::LoadXpr`, whose "loaded" mark
  must stay ([race-conditions.md](race-conditions.md), R5). It fails on the code
  before the fix.

Coverage over the physics' files (measured 2026-12-18; rerun the script for
current numbers): `vehicle_update.cpp`, `vehicle_state.cpp`,
`vehicle_step.cpp` and `rigid_body.cpp` were 99-100% of lines and 74-89% of
branches. `collision_world.cpp` and `track_world.cpp` were 86-89% of lines.
The total was 64% of lines and 52% of branches, pulled down by code the
tests can't reach (below).

**Not covered:**

- **Mesh-backed track queries** (`track_cell.cpp`, `track_mesh.cpp`, most of
  `track_ground.cpp`, parts of `track_wall_query.cpp` and
  `track_walls.cpp`). Testing them would need a synthetic mesh file. The
  wall query's dt-dependent allowances are tested directly.
- **`VehicleTick` and `VehicleTickStatus`**, which need a loaded route.
  Their steps are covered through `FixedStep`. Most of `vehicle.cpp` is
  set-up and route code. Its step path (`VehicleSimStep`, `ApplyInput`,
  `SetSteering`, the edges) is fully covered. `car_setup.cpp` is tuning,
  not the step.
- **Dead or unreachable branches** on the step's path, listed by line in
  `uncovered.txt`.

**Accepted differences, with tolerances stated in the cases:** friction
during a wall scrape (its lever arm follows the update's step), thresholds
crossed inside one step (the clutch release while locked wheels drag the
engine, the rev limiter's expiry, nitrous running out, the turbo's switch),
the limit-cycle phases of ABS and of the front wheels at low speed, and the
first tick's turn-in. Steering has no step dependence on its path: on flat
ground at full lock and 100 km/h, delta time turns slightly less after 1 s
(about 0.75% at 1/120 to 1.7% at 1/1000 for the pad), and the gap shrinks
toward 1/60.

History: the first run, the 12 step dependences it found and how each was
fixed are in `docs/archived_docs/unit-tests.md` ("What the tests found") and
`docs/archived_docs/delta-time.md` ("The unit tests").

## The multiplayer server's tests

A program of their own, `itc_server_tests` (`itc_recomp/server/tests/`), for the server, the connection and
the game's session. No game, no window.

```sh
itc_recomp/tools/server_tests.sh [build dir] [test name filter...]
```

It builds with the address and undefined behavior sanitizers in
`itc_recomp/out/build/server-tests`; people or agents working at once each give their own folder.

| File | Tests | What |
|---|---|---|
| `server_test.cpp` | 31 | Connections, log-ins, silence, limits, bans |
| `hostile_test.cpp` | 18 | What strangers and bad clients send |
| `client_test.cpp` | 5 | The game's connection against a real server |
| `race_test.cpp` | 13 | A race's rounds, limits and results |
| `matches_test.cpp` | 24 | Matches, the lobby, ranked rules, random players |
| `bans_test.cpp` | 3 | The ban list |
| `ranks_test.cpp` | 11 | The leaderboard and its file, killed at any moment included |
| `program_test.cpp` | 6 | The program itself: options, commands, files |
| `fake_player_test.cpp` | 21 | The fake player, against the server |
| `session_test.cpp` | 12 | The game's session without the game |
| `names_test.cpp` | 10 | Who owns a name |
| `net_test.cpp` | 17 | Messages, the handshake, the link, the clock, points |
