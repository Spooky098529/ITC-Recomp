// Whole cars on the flat ground (docs/archived_docs/unit-tests.md): the same game time (1
// tick and 30 ticks) stepped the old way (Vehicle::Tick's two FixedSteps of
// 1/60 a tick) and delta time's (VehicleSimStep with steps of 1/60 inside
// the scope, 1/120, 1/144, 1/240, 1/1000 and an uneven 7 + 11 + 15.3 ms a
// tick), from synthetic set-ups.
//
// Tolerances (TOLERANCES below): a whole car is a stiff, nonlinear system
// stepped semi-implicitly, so its result depends on the step at first order
// (the error ~ C x h, C set by the fastest response the step resolves: the
// tires' slip and the suspension, tens of ms); delta time's conversions keep
// the per-step constants right but can't make the integration exact. The
// tolerances say how far from the 1/60 s run a converted car may end up
// before the difference counts as a step dependence a player would notice:
// position within 2% of the distance moved (+2 cm), heading within 3% of the
// turn (+0.001 rad, 0.06 degrees), yaw rate 3% (+0.01 rad/s), speed 1.5%
// (+0.1 m/s), wheel spins as the speed (rad/s: +0.5), rpm 2% (+50), the
// steering 0.01 rad, boost 0.02. At 1 tick (2 x 1/60) the error has had
// little time to build: the same numbers apply. Integers (gear, wheels on
// the ground) exact. Delta time's code at the original's schedule (two
// scoped 1/60 steps a tick) must match far tighter (fixtures_input_whole.h,
// kScopedSixtieth). Cases that fail are kept and named
// "..._found_step_dependence" (what each shows is at the case); none is
// left: those found were fixed or, where not a conversion, given a stated
// tolerance (the locking brakes, the tipped car).

#include "unit_tests/fixtures_input_whole.h"

#include <cmath>
#include <format>

namespace unit_tests {
namespace {

using namespace input_whole;

constexpr float kKmh100 = 100.0f / 3.6f;

std::vector<Tolerance> Tolerances() {
  return {
      {"pos", 0.02, "first-order step error: 2% of the distance moved + 2 cm", 0.02},
      {"heading", 0.001, "3% of the turn + 0.001 rad", 0.03},
      {"yaw_rate", 0.01, "3% + 0.01 rad/s", 0.03},
      {"speed", 0.1, "1.5% + 0.1 m/s", 0.015},
      {"spin", 0.5, "as the speed: 1.5% + 0.5 rad/s", 0.015},
      {"rpm", 50.0, "2% + 50 rpm", 0.02},
      {"steering", 0.01, "the wheels' angle, 0.01"},
      {"boost", 0.02, "the turbo's boost, 0.02"},
      {"gear", 0.0, "an integer: exact"},
      {"wheels_on_ground", 0.0, "an integer: exact"},
      {"x_", 0.0, "the case's own (see it)"},
  };
}

Car Cruising(float speed, int32_t gear, float rpm, const CarSpec& spec = {}) {
  Car car = MakeCar(spec);
  Settle(car, 1.0);
  SetForwardSpeed(car, speed);
  MatchWheelSpins(car);
  SetGear(car, gear);
  SetRpm(car, rpm);
  SetInput(car, {});
  return car;
}

// The rpm the wheels' spin gives in `gear` (the default car).
float RpmAt(const Car& car, float speed, uint32_t gear) {
  const CarSpec spec;
  const double wheel = double(speed) / double(spec.rear_tire.radius);
  return float(wheel * spec.final_drive * spec.gear_ratios[gear] / 0.10471976);
}

// While one is alive, the cases below run at LongSchedules' steps.
bool g_long_steps = false;
struct LongSteps {
  LongSteps() { g_long_steps = true; }
  ~LongSteps() { g_long_steps = false; }
};

void Whole(Car& car, WholeRun run, std::vector<Tolerance> extra = {},
           const char* file = __builtin_FILE(), int line = __builtin_LINE()) {
  run.long_steps = g_long_steps;
  // The case's own first: the first of equal prefixes wins.
  std::vector<Tolerance> t = extra;
  const std::vector<Tolerance> general = Tolerances();
  t.insert(t.end(), general.begin(), general.end());
  CompareWhole(car, run, t, file, line);
}

// --- Full lock left at 100 km/h ---

void FullLock(InputKind kind, int ticks, std::vector<Tolerance> extra = {},
              const char* file = __builtin_FILE(), int line = __builtin_LINE()) {
  Car car = Cruising(kKmh100, 4, 0.0f);
  SetRpm(car, RpmAt(car, kKmh100, 4));
  const WholeRun run = {
      .ticks = ticks,
      .on_tick = [kind](Car& c,
                        int) { SetInput(c, {.kind = kind, .steering = -1.0f, .throttle = 0.3f}); },
      .long_steps = g_long_steps,
  };
  std::vector<Tolerance> t = extra;  // the case's own first (the first prefix wins)
  const std::vector<Tolerance> general = Tolerances();
  t.insert(t.end(), general.begin(), general.end());
  const std::vector<WholeState> states = CompareWhole(car, run, t, file, line);
  // The heading after the span at each step size (the user's "turns too
  // fast" at high frame rates): old, then WholeSchedules' order.
  const std::vector<Schedule> schedules =
      g_long_steps ? LongSchedules(ticks) : WholeSchedules(ticks);
  std::string line_text = std::format("heading after {} ticks: old {:.5f}", ticks, states[0].heading);
  for (size_t k = 0; k < schedules.size(); k++) {
    line_text += std::format(", {} {:.5f} ({:+.2f}%)", schedules[k].label, states[k + 1].heading,
                             100.0 * (states[k + 1].heading / states[0].heading - 1.0));
  }
  Note(line_text);
}

TEST(input_whole_quarter_lock_pad_30_ticks) {
  // A quarter of the lock (the pad's -0.25), to see whether the heading's
  // dependence on the step follows the lock.
  Car car = Cruising(kKmh100, 4, 0.0f);
  SetRpm(car, RpmAt(car, kKmh100, 4));
  const WholeRun run = {
      .ticks = 30,
      .on_tick =
          [](Car& c, int) {
            SetInput(c, {.kind = InputKind::kPad, .steering = -0.25f, .throttle = 0.3f});
          },
  };
  const std::vector<WholeState> states = CompareWhole(car, run, Tolerances());
  const std::vector<Schedule> schedules = WholeSchedules(30);
  std::string text = std::format("heading after 30 ticks (quarter lock): old {:.5f}", states[0].heading);
  for (size_t k = 0; k < schedules.size(); k++) {
    text += std::format(", {} {:.5f} ({:+.2f}%)", schedules[k].label, states[k + 1].heading,
                        100.0 * (states[k + 1].heading / states[0].heading - 1.0));
  }
  Note(text);
}

// The first tick's turn-in. From straight ahead at 100 km/h, full lock,
// the old form's yaw rate after one tick is 0.148 rad/s; delta time's 0.132
// (1/120), 0.129 (1/144), 0.122 (1/240), 0.113 (1/1000): the shorter the
// step, the slower the yaw builds in the first 1/30 s (the heading 0.0036
// rad old, 0.0016 at 1/1000). It closes within a second (the 30-tick case
// passes: -0.5% to -1.7% heading). Not a step dependence to fix (first kept
// as one; a test mistake): the results converge as the step shrinks, so
// it's the old 1/60 s step's own first-order lead while the yaw builds from
// 0 (forces held over the step, the load transfer a step behind), not a
// conversion; the whole-car percentages don't apply to a turn of 0.2
// degrees. FirstTick() allows that lead.
std::vector<Tolerance> FirstTick() {
  return {{"heading", 0.0025,
           "the old step's first-order lead while the yaw builds from 0: up to 0.14 degrees "
           "in the first 1/30 s"},
          {"yaw_rate", 0.04, "as the heading: the yaw rate's build-up, 0.04 rad/s"}};
}
TEST(input_whole_full_lock_pad_1_tick) {
  FullLock(InputKind::kPad, 1, FirstTick());
}
TEST(input_whole_full_lock_pad_30_ticks) {
  FullLock(InputKind::kPad, 30);
}
// As the pad's, smaller (the AI's steering is set at once): the heading
// after one tick 0.0040 rad old, 0.0027 at 1/1000. Not a step dependence to
// fix (as the pad's).
TEST(input_whole_full_lock_ai_1_tick) {
  FullLock(InputKind::kAi, 1, FirstTick());
}
TEST(input_whole_full_lock_ai_30_ticks) {
  FullLock(InputKind::kAi, 30);
}

// --- Full brake from top speed ---

void FullBrake(int ticks, bool abs, float brakes, std::vector<Tolerance> extra = {},
               const char* file = __builtin_FILE(), int line = __builtin_LINE()) {
  const float top = 200.0f / 3.6f;
  Car car = Cruising(top, 5, 0.0f, CarSpec{.front_brake = brakes, .rear_brake = brakes, .abs = abs});
  SetRpm(car, RpmAt(car, top, 5));
  const WholeRun run = {
      .ticks = ticks,
      .on_tick = [](Car& c, int) { SetInput(c, {.kind = InputKind::kAi, .brake = 1.0f}); },
  };
  Whole(car, run, extra, file, line);
}

// The default brakes (+132, +136 at 1.0) don't lock the wheels at full
// brake, so ABS never acts (the ABS and no-ABS runs are the same); at 4.0
// the wheels lock without ABS and ABS releases them.
TEST(input_whole_full_brake_abs_1_tick) {
  FullBrake(1, true, 1.0f);
}
TEST(input_whole_full_brake_abs_30_ticks) {
  FullBrake(30, true, 1.0f);
}
// With brakes that lock (4.0): first found as step dependences, now fixed
// as far as they were conversions (the clutch's coupling and its held-out
// level while braking, vehicle_state.cpp; the substeps about the original's
// 1/600 s, vehicle::DeltaSubsteps, so ABS acts at its rate). What's left
// isn't a constant to convert:
// - The rpm: the locked wheels drag the engine down ~900 rpm a tick until
//   it's under twice the idle, when the gearbox holds the clutch out; that
//   test is made at each step's start, so the crossing is resolved to the
//   step in both forms (the old form's up to a 1/60 s step late, ~450 rpm
//   further down), and the free spin-down after it keeps ~0.7 of the gap:
//   1090 old against 1159 to 1188 delta (no ABS), 1309 against 1380 to
//   1429 (ABS). Before the fixes 1372 to 1725 (no ABS). Within 200 rpm (half
//   an old step's drop at the crossing).
// - With ABS, the wheels' spins after 1 s: one phase of the release cycle
//   (a bang-bang loop, the spin swinging 10 to 28 rad/s), 24.4 rad/s old
//   front against 20.5 to 25.0 delta; within the swing (9 rad/s). The car's
//   speed, what ABS does, agrees within 0.1 m/s.
std::vector<Tolerance> LockingBrakes() {
  return {{"rpm", 200.0, "the clutch-out threshold crossed while the locked wheels drag the "
                         "engine down: resolved to the step (half an old step's drop)"},
          {"spin", 9.0, "ABS's release cycle: one phase of its swing at the span's end"}};
}
TEST(input_whole_full_brake_strong_abs_30_ticks) {
  FullBrake(30, true, 4.0f, LockingBrakes());
}
TEST(input_whole_full_brake_strong_no_abs_30_ticks) {
  FullBrake(30, false, 4.0f, LockingBrakes());
}

// --- Full throttle from rest through the gears ---

void FromRest(Gearbox gearbox, int ticks, std::vector<Tolerance> extra = {},
              const char* file = __builtin_FILE(), int line = __builtin_LINE()) {
  Car car = MakeCar(CarSpec{.gearbox = gearbox});
  Settle(car, 1.0);
  SetGear(car, 1);
  const bool manual = gearbox == Gearbox::kManual;
  const WholeRun run = {
      .ticks = ticks,
      .on_tick =
          [manual](Car& c, int) {
            // The manual: shift up past 6,500 rpm (a player's shift, read on
            // the car's own state at the tick).
            uint32_t flags = 0;
            if (manual && double(c.h->rpm) * double(c.cd->max_rpm) > 6500.0 && c.h->gear < 5) {
              flags |= kInputShiftUp;
            }
            SetInput(c, {.kind = InputKind::kAi, .throttle = 1.0f, .flags = flags});
          },
  };
  Whole(car, run, extra, file, line);
}

// The undriven front wheels at low speed: the 1/600 s substeps put their
// tire-wheel loop in a two-substep limit cycle (step_body_physics_step_
// front_wheel_limit_cycle). The old form's 10 substeps a step read one
// phase of it at the step's end; delta time's substeps are about 1/600 s
// too (vehicle::DeltaSubsteps), but their count a step varies (5 at 1/120,
// 4 at 1/144, 2 at 1/240, 1 at 1/1000), so the end reads either phase. The
// original's numerics, not a conversion: the cases below were first kept as
// step dependences (a test mistake). The cycle's full swing and the wheels'
// lag behind the road: 3.2 rad/s.
std::vector<Tolerance> FrontLimitCycle() {
  return {{"spin0", 3.2, "the 1/600 s substeps' limit cycle on the undriven front wheels: "
                         "either phase of it, and their lag behind the road"},
          {"spin1", 3.2, "as spin0"}};
}

// The undriven front wheels' spin-up. After one
// tick from rest at full throttle the front wheels spin at -0.76 rad/s old
// (backward, the car moving forward at 0.20 m/s: rolling would be +0.65)
// and +0.44 to +0.58 delta.
TEST(input_whole_from_rest_manual_1_tick) {
  FromRest(Gearbox::kManual, 1, FrontLimitCycle());
}
// The same after 1 s: the front wheels 11.72 rad/s
// old, 13.12 to 13.25 delta, with the car at 4.15 m/s (rolling: 13.38): the
// old form's front wheels lag the road by 12%, delta time's by 1%. Gone by
// 150 ticks (that case passes).
TEST(input_whole_from_rest_manual_30_ticks) {
  FromRest(Gearbox::kManual, 30, FrontLimitCycle());
}
TEST(input_whole_from_rest_manual_150_ticks) {
  FromRest(Gearbox::kManual, 150);
}
// As the manual's (still in first gear at 1 s).
TEST(input_whole_from_rest_automatic_30_ticks) {
  FromRest(Gearbox::kAutomatic, 30, FrontLimitCycle());
}
TEST(input_whole_from_rest_automatic_150_ticks) {
  FromRest(Gearbox::kAutomatic, 150);
}

// --- On the rev limiter in top gear ---

void RevLimiter(int ticks, const char* file = __builtin_FILE(), int line = __builtin_LINE()) {
  const CarSpec spec;
  // The speed at the rev limit in sixth.
  const float speed = float(double(spec.rev_limit) * 0.10471976 /
                            (spec.final_drive * spec.gear_ratios[5]) * spec.rear_tire.radius);
  Car car = Cruising(speed, 5, spec.rev_limit + 50.0f);
  const WholeRun run = {
      .ticks = ticks,
      .on_tick = [](Car& c, int) { SetInput(c, {.kind = InputKind::kAi, .throttle = 1.0f}); },
      .record = [](Car& c, Recorder& r) { r.Add("x_rev_limiter", c.h->rev_limiter); },
  };
  Whole(car, run, {{"x_rev_limiter", 1.0, "the limiter's cut, on or off (0 to 1)"}}, file, line);
}

TEST(input_whole_rev_limiter_1_tick) {
  RevLimiter(1);
}
TEST(input_whole_rev_limiter_30_ticks) {
  RevLimiter(30);
}

// --- Nitrous ---

void Nitrous(int ticks, const char* file = __builtin_FILE(), int line = __builtin_LINE()) {
  Car car = Cruising(15.0f, 3, 0.0f, CarSpec{.nitrous = 390.0f});
  SetRpm(car, RpmAt(car, 15.0f, 3));
  const WholeRun run = {
      .ticks = ticks,
      .on_tick =
          [](Car& c, int tick) {
            SetInput(c, {.kind = InputKind::kAi, .throttle = 1.0f,
                         .flags = tick == 0 ? kInputNitrous : 0u});
          },
      .record =
          [](Car& c, Recorder& r) {
            r.Add("x_nitrous_on", c.h->nitrous_on);
            r.Add("x_nitrous_value", c.h->nitrous_value);
          },
  };
  Whole(car, run,
        {{"x_nitrous_on", 0.0, "a flag: on for the span either way"},
         {"x_nitrous_value", 0.05,
          "drained by the throttle x the step's share (StepScale): the same at full throttle "
          "but for float rounding"}},
        file, line);
}

TEST(input_whole_nitrous_1_tick) {
  Nitrous(1);
}
TEST(input_whole_nitrous_30_ticks) {
  Nitrous(30);
}

// --- Dropped from 1 m ---

void Dropped(int ticks, const char* file = __builtin_FILE(), int line = __builtin_LINE()) {
  Car car = MakeCar();
  Settle(car, 1.0);
  const vector_library::Vector p = cp::BodyVector(car.rb, cp::kBodyCenterOfMass);
  Place(car, p.x, p.y + 1.0f, p.z, 0.0f);
  const WholeRun run = {
      .ticks = ticks,
      .on_tick = [](Car& c, int) { SetInput(c, {.kind = InputKind::kAi}); },
      .record =
          [](Car& c, Recorder& r) {
            r.Add("x_velocity_y", cp::BodyVector(c.rb, cp::kBodyVelocity).y);
          },
  };
  Whole(car, run, {{"x_velocity_y", 0.1, "the fall's speed: gravity x t, exact in the limit; the landing's spring 0.1 m/s"}},
        file, line);
}

TEST(input_whole_dropped_1_tick) {
  Dropped(1);
}
TEST(input_whole_dropped_30_ticks) {
  Dropped(30);
}

// --- Tipped on its side ---

void Tipped(int ticks, const char* file = __builtin_FILE(), int line = __builtin_LINE()) {
  Car car = MakeCar();
  // Rolled 80 degrees about the car's forward axis (+x), 0.9 m up: in the
  // air ApplyForces' tip correction sets the spin (up x the ground's up),
  // then the low side's wheels land and it rolls back on its wheels. (At
  // exactly 90 degrees the flat-ground stub's ground frame under the wheels
  // is degenerate and Vehicle::RefreshFromBody's slip_term comes out NaN, in
  // either form: not a step dependence, a fixture limit.)
  Settle(car, 1.0);
  const float a = float(80.0 * std::numbers::pi / 360.0);
  cp::RigidBodySetOrientation(car.body, {std::sin(a), 0.0f, 0.0f, std::cos(a)}, Frame());
  cp::RigidBodySetCenterOfMassPosition(car.body, {0.0f, 0.9f, 0.0f, 1.0f}, Frame());
  cp::VehicleRefreshFromBody(car.h, Frame());
  const WholeRun run = {
      .ticks = ticks,
      .on_tick = [](Car& c, int) { SetInput(c, {.kind = InputKind::kAi}); },
      .record =
          [](Car& c, Recorder& r) {
            r.Add("x_tipped", c.h->tipped);
            const vector_library::Vector& w = cp::BodyVector(c.rb, cp::kBodyAngularVelocity);
            r.Add("x_roll_rate", w.x);
            const vector_library::Mat4& m = cp::BodyMatrix(c.rb, cp::kBodyMatrix);
            r.Add("x_up_y", m.r[1].y);
          },
  };
  Whole(car, run,
        {{"x_tipped", 0.0, "a flag"},
         {"x_roll_rate", 0.05, "the tip correction's set spin (up x ground up): no dt in it"},
         {"x_up_y", 0.02, "the roll's angle: the set spin integrated, first-order"}},
        file, line);
}

// Found by the unit tests and fixed: the tip correction's torque rescale
// met an impulse. In the air, ApplyForces sets the spin (up x the ground's
// up), and under the scope it divided the step's torque by the step's
// share so the spin was the original's set one + the torque / 60. On the
// tick's last step a wheel reaches its droop and its force is an impulse
// over the step (wheel 0's accumulator -190 N over a 1/60 step, -3,229 over
// 1/1020: ~1/dt), so the rescale counted the step twice: the roll rate
// after the tick was -0.985 rad/s old, -0.987 (1/120), -0.993 (1/240),
// -1.036 (34 x 1/1020) and -1.148 (1/1000, whose last step is 0.33 ms).
// Now the torques' angular momentum is carried over each 1/60 s window's
// steps instead (vehicle_update.cpp): -0.980 to -0.984.
TEST(input_whole_tipped_1_tick) {
  Tipped(1);
}
TEST(input_whole_tipped_30_ticks) {
  Tipped(30);
}

// --- At rest on flat ground ---

void AtRest(int ticks, const char* file = __builtin_FILE(), int line = __builtin_LINE()) {
  Car car = MakeCar();
  Settle(car, 2.0);
  const WholeRun run = {
      .ticks = ticks,
      .on_tick = [](Car& c, int) { SetInput(c, {.kind = InputKind::kAi}); },
      .record = [](Car& c, Recorder& r) { r.Add("x_at_rest", c.h->at_rest); },
  };
  Whole(car, run, {{"x_at_rest", 0.0, "a flag: at rest either way"}}, file, line);
}

TEST(input_whole_at_rest_1_tick) {
  AtRest(1);
}
TEST(input_whole_at_rest_30_ticks) {
  AtRest(30);
}

// --- Steps longer than 1/60 s (slightly late frames, and hitches) ---

TEST(long_steps_full_lock_pad_30_ticks) {
  const LongSteps on;
  FullLock(InputKind::kPad, 30);
}
TEST(long_steps_full_lock_ai_30_ticks) {
  const LongSteps on;
  FullLock(InputKind::kAi, 30);
}
TEST(long_steps_full_brake_30_ticks) {
  const LongSteps on;
  FullBrake(30, true, 1.0f);
}
// As LockingBrakes, for longer steps: the clutch's test comes up to a longer
// step late, and the ABS's phase can be any of its swing (10 to 28 rad/s).
// The speed, what they do, holds as everywhere.
std::vector<Tolerance> LongLockingBrakes() {
  return {{"rpm", 300.0, "the clutch-out threshold crossed up to a 1/30 s step late"},
          {"spin", 18.0, "ABS's release cycle: any phase of its swing"}};
}
TEST(long_steps_full_brake_strong_abs_30_ticks) {
  const LongSteps on;
  FullBrake(30, true, 4.0f, LongLockingBrakes());
}
TEST(long_steps_full_brake_strong_no_abs_30_ticks) {
  const LongSteps on;
  FullBrake(30, false, 4.0f, LongLockingBrakes());
}
TEST(long_steps_from_rest_manual_150_ticks) {
  const LongSteps on;
  FromRest(Gearbox::kManual, 150);
}
TEST(long_steps_from_rest_automatic_150_ticks) {
  const LongSteps on;
  FromRest(Gearbox::kAutomatic, 150);
}
TEST(long_steps_rev_limiter_30_ticks) {
  const LongSteps on;
  RevLimiter(30);
}
TEST(long_steps_nitrous_30_ticks) {
  const LongSteps on;
  Nitrous(30);
}
TEST(long_steps_dropped_30_ticks) {
  const LongSteps on;
  Dropped(30);
}
TEST(long_steps_tipped_1_tick) {
  const LongSteps on;
  Tipped(1);
}
TEST(long_steps_tipped_30_ticks) {
  const LongSteps on;
  Tipped(30);
}
TEST(long_steps_at_rest_30_ticks) {
  const LongSteps on;
  AtRest(30);
}

// A second at each speed, coasting, on the throttle and braking, at steps up
// to the delta's cap (1/15 s): the ride stays as level as at 1/60 s (nothing
// swings itself up) and the speed the original's. Braking, any one run can
// lose 1.3 m/s in a dip of ~1 cm, at any step (the original's own 1/60 s has
// it at 200 km/h, brake 0.5): its chance, not the step's length, so the speed
// is held to 1.5 m/s there.
TEST(long_steps_stable) {
  struct Pedals {
    float brake, throttle;
  };
  for (const Pedals pedals : {Pedals{0.0f, 0.0f}, Pedals{0.0f, 1.0f}, Pedals{0.5f, 0.0f}, Pedals{1.0f, 0.0f}}) {
    for (float kmh : {60.0f, 130.0f, 200.0f}) {
      Car car = Cruising(kmh / 3.6f, 5, 0.0f);
      SetRpm(car, RpmAt(car, kmh / 3.6f, 5));
      const Snapshot start = Take(car);
      auto run = [&](double dt, const std::string& at) {
        const int steps = int(std::lround(1.0 / (dt == 0.0 ? FixedDt() : dt)));
        for (int i = 0; i < steps; i++) {
          SetInput(car, {.kind = InputKind::kAi, .throttle = pedals.throttle, .brake = pedals.brake});
          if (dt == 0.0) {
            FixedStep(car);
          } else {
            DeltaSimStep(car, dt);
          }
          const double y = cp::BodyVector(car.rb, cp::kBodyCenterOfMass).y;
          if (!(y > 0.23 && y < 0.27)) {
            CHECK(false, std::format("the ride height{}, step {}: {}", at, i, y));
            break;
          }
        }
        const double speed = car.h->speed;
        Restore(car, start);
        return speed;
      };
      const std::string at = std::format(" at {} km/h, brake {}, throttle {}", kmh, pedals.brake, pedals.throttle);
      const double old = run(0.0, at);
      for (double dt : {1.0 / 60, 0.02, 0.025, 1.0 / 30, 0.04, 0.05, 1.0 / 15}) {
        const std::string step = std::format("{}, {:.1f} ms", at, dt * 1000);
        CHECK_NEAR(run(dt, step), old, pedals.brake > 0.0f ? 1.5 : 0.1, "the speed" + step);
      }
    }
  }
}

}  // namespace
}  // namespace unit_tests
