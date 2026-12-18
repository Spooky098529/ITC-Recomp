// Vehicle::UpdateEngineTorque (the rev limiter, the clutch's cut, nitrous,
// engine braking, the output by gear), Vehicle::UpdateTurbo (the spool, the
// cap, the blow-off valve, the wastegate, the torque factor) and
// Vehicle::UpdateBackfire (vehicle_update.cpp): every branch from a set-up
// the case writes, the old form (one 1/60 s step) against delta time's (the
// same 1/60 s cut shorter, each step in a DeltaStepScope).
//
// The pedals are written again before each step (ApplyInput's job in the
// game); the engine's rpm stays where the case puts it (UpdateDrivetrain,
// which moves it, isn't called). Torques are compared both as the last
// step's value and as their impulse over the span (torque x dt summed):
// the impulse is what the car gets, the last value is what a reader sees.

#include "unit_tests/fixtures_update.h"

namespace unit_tests {
namespace {

using namespace update;

// --- UpdateEngineTorque ---

struct EngineSetUp {
  int32_t gear = 2;
  int32_t gear_previous = 2;
  float rpm = 0.5f;  // over the maximum (0.9 the limiter's, 0.1125 idle)
  float throttle = 0.7f;
  float reverse_throttle = 0.0f;
  float clutch = 1.0f;
  float handbrake = 0.0f;
  float rev_limiter = 0.0f;
  uint8_t nitrous_on = 0;
  float nitrous_value = 0.0f;
  float nitrous_factor = 1.5f;
};

void SetUpEngine(Car& car, const EngineSetUp& s) {
  car.h->gear = s.gear;
  car.h->gear_previous = s.gear_previous;
  car.h->rpm = s.rpm;
  car.h->clutch = s.clutch;
  car.h->handbrake = s.handbrake;
  car.h->rev_limiter = s.rev_limiter;
  car.h->unknown_2248 = s.rev_limiter > 0.0f ? 1 : 0;
  car.h->nitrous_on = s.nitrous_on;
  car.h->nitrous_value = s.nitrous_value;
  car.h->nitrous_factor = s.nitrous_factor;
}

// The engine's outputs over `spans` 1/60 s spans; `extra` adds tolerances.
void CompareEngine(Car& car, const EngineSetUp& s, std::vector<Tolerance> extra = {},
                   int spans = 1, const char* file = __builtin_FILE(),
                   int line = __builtin_LINE()) {
  SetUpEngine(car, s);
  Sum impulse;
  // The case's own tolerances first: they win over the defaults below for
  // the same output (the first of equal prefixes is taken).
  std::vector<Tolerance> tolerances = extra;
  const std::vector<Tolerance> defaults = {
      {"torque", 0.0, "no state but the pedals and the rpm, which the case holds: the same bits"},
      {"torque_2236", 0.0, "the same"},
      {"throttle_used", 0.0, "the pedal or 0: the same"},
      {"impulse", 1e-7, "a constant torque x the dt's summed: their float sums", 1e-6},
      {"limiter", 1e-7, "the timer runs down by dt: float sums", 1e-6},
      {"limiter_on", 0.0, "set and cleared at the same points"},
      {"nitrous_value", 2e-5, "drained by the throttle x the step's share: float sums of ~100"},
      {"nitrous_on", 0.0, "stopped at the same points"},
  };
  tolerances.insert(tolerances.end(), defaults.begin(), defaults.end());
  CompareForms(
      car,
      {
          .step =
              [&, s](double dt) {
                car.h->throttle = s.throttle;
                car.h->reverse_throttle = s.reverse_throttle;
                car_physics::VehicleUpdateEngineTorque(car.h);
                impulse.Add(double(car.h->engine_torque) * dt);
              },
          .record =
              [&](Recorder& r) {
                r.Add("torque", car.h->engine_torque);
                r.Add("torque_2236", car.h->engine_torque_2236);
                r.Add("throttle_used", car.h->throttle_used);
                r.Add("impulse", impulse.Take());
                r.Add("limiter", car.h->rev_limiter);
                r.Add("limiter_on", car.h->unknown_2248);
                r.Add("nitrous_value", car.h->nitrous_value);
                r.Add("nitrous_on", car.h->nitrous_on);
              },
          .spans = spans,
      },
      tolerances, StandardSplits(), file, line);
}

// A forward gear, the clutch in, below the limiter (its timer cleared), no
// nitrous: the torque from the curve less engine braking, +2236 the same.
TEST(vupdate_engine_forward_gear) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareEngine(car, {});
}

// The output's other arms: neutral (gear 0), the clutch out (0.0) in a gear,
// and reverse (the reverse pedal, +2236 x -1).
TEST(vupdate_engine_neutral_clutch_out_reverse) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareEngine(car, {.gear = 0, .gear_previous = 0});
  CompareEngine(car, {.clutch = 0.0f});
  CompareEngine(car, {.gear = -1, .gear_previous = -1, .throttle = 0.0f, .reverse_throttle = 0.6f});
}

// The clutch's cut (clutch between 0 and 1, no handbrake, shifting up from a
// gear): no throttle. And each test of it false: the handbrake on, shifting
// down (previous above), from neutral (previous 0), into neutral (gear 0).
TEST(vupdate_engine_clutch_cut) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareEngine(car, {.gear = 3, .gear_previous = 2, .clutch = 0.5f});
  CompareEngine(car, {.gear = 3, .gear_previous = 2, .clutch = 0.5f, .handbrake = 1.0f});
  CompareEngine(car, {.gear = 3, .gear_previous = 4, .clutch = 0.5f});
  CompareEngine(car, {.gear = 3, .gear_previous = 0, .clutch = 0.5f});
  CompareEngine(car, {.gear = 0, .gear_previous = 2, .clutch = 0.5f});
}

// The limiter's timer running down inside the cut window (0.04 < 0.05):
// both forms cut the throttle; not expiring (left > 0).
TEST(vupdate_engine_rev_limiter_counting_down) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareEngine(car, {.rpm = 0.95f, .rev_limiter = 0.04f});
}

// The limiter's timer expiring inside the span (0.01 left). Both forms cut
// the throttle for whole steps while the timer is above 0: the old form's
// one step is cut in full (0.0067 s past the timer), delta's 4 x 1/240 frees
// its last step (the timer already run out: cleared to 0, throttle kept).
// +2248 cleared either way. With 2 x 1/120 and 7 ms + 9.67 ms the expiry
// falls in the last step and the forms agree. Not a step dependence to fix:
// the cut's end is resolved to the step in both forms (delta's is the
// closer to 0.01 s), so the forms differ by at most one old step's
// remainder past the timer; in play the old form's timer always runs out on
// a step's boundary. Tolerances: the last step free or cut (the torque, the
// pedal), the impulse by the torque (~140) x up to 1/60 - 0.01 s, the timer
// by up to that remainder.
TEST(vupdate_engine_rev_limiter_expires) {
  Car car = MakeCar();
  Settle(car, 0.5);
  const char* why = "the cut's end resolved to the step: the last step free or cut";
  CompareEngine(car, {.rpm = 0.5f, .rev_limiter = 0.01f},
                {{"torque", 150.0, why},
                 {"torque_2236", 150.0, why},
                 {"throttle_used", 0.7, why},
                 {"impulse", 1.0, "the torque (~140) x up to 1/60 - 0.01 s cut or free"},
                 {"limiter", 1.0 / 60.0, "run below 0 by up to the old step's remainder"}});
}

// The limiter set at its rpm (0.95 >= 0.9, the timer clear): old 0.05 and
// the step keeps the throttle; delta 0.05 + (1/60 - dt) with the throttle
// cut only below 0.05, so the free window is 1/60 s either way. Over 6
// span: the timer set, the throttle kept.
TEST(vupdate_engine_rev_limiter_sets) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareEngine(car, {.rpm = 0.95f}, {}, 1);
}

// Found by the unit tests and fixed: the limiter's cycle held at its rpm
// for 12 spans (0.2 s). The old form's timer, 0.05 less three float 1/60 s
// steps, ends just below 0, so its cycle is 4 steps (one free, three cut:
// 1/15 s). Delta time's 0.05 + (1/60 - dt) less its steps ended just above
// 0 at 1/120 (and other splits), one more step cut before the timer was
// seen at 0 and set again: a longer cycle (9 x 1/120 = 0.075 s at 2 x
// 1/120), ~10% less drive on the limiter. Under the scope a timer left
// under 1e-5 s now ends the window (vehicle_update.cpp,
// UpdateEngineTorque).
TEST(vupdate_engine_rev_limiter_cycle) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareEngine(car, {.rpm = 0.95f}, {}, 12);
}

// Nitrous on above idle x 1.2 with the throttle past 0.5 and shots left:
// the torque x factor x throttle, the shots drained by the throttle a 1/60
// s step (delta: x the step's share; linear, so float sums).
TEST(vupdate_engine_nitrous_drains) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareEngine(car, {.throttle = 0.9f, .nitrous_on = 1, .nitrous_value = 100.0f});
}

// Nitrous kept on without draining: no shots left (0.0), or the throttle
// at most 0.5. Stopped below the rpm (idle x 1.2 not below the rpm).
TEST(vupdate_engine_nitrous_held_and_stopped) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareEngine(car, {.throttle = 0.9f, .nitrous_on = 1, .nitrous_value = 0.0f});
  CompareEngine(car, {.throttle = 0.4f, .nitrous_on = 1, .nitrous_value = 50.0f});
  CompareEngine(car, {.rpm = 0.12f, .throttle = 0.9f, .nitrous_on = 1, .nitrous_value = 50.0f});
}

// Nitrous running out exactly at the span's end (0.9 shots at throttle
// 0.9): old 0.9 - 0.9 = 0 stops it, delta's last step's share does too.
TEST(vupdate_engine_nitrous_runs_out_at_span_end) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareEngine(car, {.throttle = 0.9f, .nitrous_on = 1, .nitrous_value = 0.9f});
}

// Nitrous running out inside the span (0.5 shots at throttle 0.9). The old
// form's one step boosts the whole 1/60 s and drains 0.9 (more than was
// left); delta time's steps boost only while shots are left, so the boosted
// impulse is less and the last step's torque unboosted. Not a step
// dependence to fix: when the shots run out is resolved to the step in both
// forms (delta's the closer), so they differ by at most the boost over one
// old step past the shots (the factor 1.5's extra half of the torque, ~80,
// and of its impulse, ~80 / 60 x the part of the step past them).
TEST(vupdate_engine_nitrous_runs_out_mid_span) {
  Car car = MakeCar();
  Settle(car, 0.5);
  const char* why = "nitrous's end resolved to the step: the last step boosted or not";
  CompareEngine(car, {.throttle = 0.9f, .nitrous_on = 1, .nitrous_value = 0.5f},
                {{"torque", 80.0, why},
                 {"torque_2236", 80.0, why},
                 {"impulse", 0.4, "the boost's extra (~80) over up to the old step's part past "
                                  "the shots (0.4 of 1/60 s here)"}});
}

// --- UpdateTurbo ---

struct TurboSetUp {
  int32_t gear = 3;
  float throttle = 1.0f;
  float reverse_throttle = 0.0f;
  float shift_timer = 0.0f;
  float rpm = 0.5f;
  float boost = 0.8f;
  float blow_off = 0.0f;
  float rpm_raw = 5000.0f;  // +2220 (the blow-off's test against the limit x 0.5)
};

void SetUpTurbo(Car& car, const TurboSetUp& s) {
  car.h->gear = s.gear;
  car.h->shift_timer = s.shift_timer;
  car.h->rpm = s.rpm;
  car.h->boost = s.boost;
  car.h->blow_off = s.blow_off;
  car.h->unknown_2220 = s.rpm_raw;
  car.h->wastegate = 0.0f;
  car.h->wastegate_open = 0;
  car.h->blow_off_open = 0;
}

// The boost after the span, compared at `boost_tol` (the case says why).
void CompareTurbo(Car& car, const TurboSetUp& s, std::vector<Tolerance> tolerances,
                  const char* file = __builtin_FILE(), int line = __builtin_LINE()) {
  SetUpTurbo(car, s);
  Sum opened;
  CompareForms(
      car,
      {
          .step =
              [&, s](double) {
                car.h->throttle = s.throttle;
                car.h->reverse_throttle = s.reverse_throttle;
                car_physics::VehicleUpdateTurbo(car.h);
                opened.Max(car.h->blow_off_open);
              },
          .record =
              [&](Recorder& r) {
                r.Add("boost", car.h->boost);
                r.Add("blow_off", car.h->blow_off);
                r.Add("blow_off_opened", opened.Take());
                r.Add("wastegate", car.h->wastegate);
                r.Add("wastegate_open", car.h->wastegate_open);
                r.Add("factor", car.h->turbo_torque_factor);
              },
      },
      tolerances, StandardSplits(), file, line);
}

CarSpec TurboCar(bool blow_off = false) {
  CarSpec spec;
  spec.turbo = true;
  spec.blow_off = blow_off;
  return spec;
}

// No turbo (max boost 1.0): the throttle on, boost below 1 (linear
// pressure), the spool an increment of 0.1 x pressure a 1/60 s step (delta:
// x the share, linear), below the cap. Returns before the turbo's parts.
TEST(vupdate_turbo_none_spools_linearly) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareTurbo(car, {.throttle = 0.5f, .boost = 0.6f},
               {{"boost", 1e-7, "an increment linear in the step: float sums", 1e-6},
                {"blow_off", 0.0, "not reached without a turbo"},
                {"wastegate", 0.0, "not reached without a turbo"},
                {"factor", 0.0, "not reached without a turbo"}});
}

// No turbo, no throttle: the boost lerps 0.1 toward the floor (0.6) a 1/60
// s step; delta 1 - 0.9^s, which composes to the same 0.1 over the span.
TEST(vupdate_turbo_none_toward_floor) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareTurbo(car, {.throttle = 0.0f, .boost = 0.9f},
               {{"boost", 1e-7, "pow(0.9, s) over shares summing to 1: 0.9; float rounding", 1e-6},
                {"blow_off", 0.0, "not reached"},
                {"wastegate", 0.0, "not reached"},
                {"factor", 0.0, "not reached"}});
}

// A turbo (max 1.2), boost above 1 (the quadratic pressure), below the cap:
// a linear increment; the wastegate's target not below 1 (closed, 0.0); the
// torque factor below 1.
TEST(vupdate_turbo_quadratic_pressure_below_cap) {
  Car car = MakeCar(TurboCar());
  Settle(car, 0.5);
  CompareTurbo(car, {.boost = 1.1f},
               {{"boost", 1e-7, "an increment linear in the step: float sums", 1e-6},
                {"blow_off", 0.0, "no valve"},
                {"wastegate", 0.0, "the target past 1: closed either way"},
                {"factor", 1e-7, "from the boost: float rounding", 1e-6}});
}

// Above the cap with the throttle on: old adds 0.1 x pressure and pulls 0.4
// toward the cap; delta takes that affine map's fractional iterate (settling
// at cap + 0.15 pressure), equal over the span. The torque factor past 1
// clamped.
TEST(vupdate_turbo_above_cap_settles) {
  Car car = MakeCar(TurboCar());
  Settle(car, 0.5);
  CompareTurbo(car, {.boost = 1.3f},
               {{"boost", 1e-7, "the map's iterate composes exactly; float rounding", 1e-6},
                {"blow_off", 0.0, "no valve"},
                {"wastegate", 0.0, "closed"},
                {"factor", 0.0, "clamped to 1 either way"}});
}

// Crossing the cap inside the span (1.195 + 0.1 x 0.125 > 1.2): the old form
// adds then pulls the whole step; delta's first step adds half and pulls by
// the scaled rate, the next settles. The pull is applied to the part past
// the cap only once it's past: the part of the span's increment past the cap
// (0.1 x 0.125 - 0.005 = 0.0075) is pulled 0.4 at a different time, so the
// boost differs by at most 0.4 x 0.0075 = 0.003.
TEST(vupdate_turbo_crossing_cap) {
  Car car = MakeCar(TurboCar());
  Settle(car, 0.5);
  CompareTurbo(car, {.boost = 1.195f},
               {{"boost", 3e-3, "the cap crossed inside the span: 0.4 x the 0.0075 past it, pulled at another time"},
                {"blow_off", 0.0, "no valve"},
                {"wastegate", 0.0, "closed"},
                {"factor", 3e-3, "follows the boost (x 0.5 / 0.6)"}});
}

// The throttle cut between gears (gear 3, the shift timer running): toward
// the floor. In first gear the timer doesn't cut it (increment). Reverse and
// neutral cap at 1.0: above it with the throttle on, the settling map with
// cap 1.
TEST(vupdate_turbo_shift_cut_first_gear_reverse_neutral) {
  Car car = MakeCar(TurboCar());
  Settle(car, 0.5);
  const std::vector<Tolerance> lerp = {
      {"boost", 1e-7, "a lerp or an increment, composed exactly; float rounding", 1e-6},
      {"blow_off", 0.0, "no valve"},
      {"wastegate", 0.2,
       "read from the boost at the last step's start: x 0.5 of the boost moved since (< 0.03)"},
      {"wastegate_open", 0.0, "the same side of its threshold"},
      {"factor", 1e-7, "from the boost: float rounding", 1e-6}};
  CompareTurbo(car, {.gear = 3, .shift_timer = 0.1f, .boost = 0.9f}, lerp);
  CompareTurbo(car, {.gear = 1, .shift_timer = 0.1f, .boost = 0.9f}, lerp);
  CompareTurbo(car, {.gear = -1, .throttle = 0.0f, .reverse_throttle = 0.8f, .boost = 1.05f}, lerp);
  CompareTurbo(car, {.gear = 0, .boost = 1.05f}, lerp);
}

// The wastegate (a turbo without the valve): no throttle (the target the
// floor, below 1) and the boost past 1 + (max - 1) x 0.65: open, its value
// (boost - 1) x 0.5 within 0 .. 1; past 1 clamped (boost 3.5); the boost not
// far enough past 1: closed (0.0). Its value reads the boost before the
// step: delta's last step starts after the earlier steps' spool.
TEST(vupdate_turbo_wastegate) {
  Car car = MakeCar(TurboCar());
  Settle(car, 0.5);
  const std::vector<Tolerance> t = {
      {"boost", 1e-6, "a lerp toward the floor, composed exactly; float rounding", 1e-6},
      {"blow_off", 0.0, "no valve"},
      // Old reads the boost at the span's start, delta at its last step's
      // (moved by up to 0.1 x (boost - floor) x (1 - 1/n) = 0.045): x 0.5.
      {"wastegate", 0.03, "read from the boost at the last step's start (x 0.5)"},
      {"wastegate_open", 0.0, "the same side of its threshold"},
      {"factor", 1e-6, "from the boost: float rounding", 1e-6}};
  CompareTurbo(car, {.throttle = 0.0f, .boost = 1.2f}, t);
  CompareTurbo(car, {.throttle = 0.0f, .boost = 1.05f}, t);
  // Past 1 clamped (boost 3.5, far past the cap: the spool toward the floor
  // and the pull toward the cap both run each step).
  CompareTurbo(car, {.throttle = 0.0f, .boost = 3.5f},
               {// Two lerps toward different targets (0.1 to the floor, then
                // 0.4 to the cap) interleaved over the steps don't compose
                // to the one step's pair: second order, about 0.1 x 0.4 x
                // (cap - floor) x (1 - 1/n) / 2 <= 0.012.
                {"boost", 0.012, "the spool and the cap's pull interleaved: second order"},
                {"blow_off", 0.0, "no valve"},
                // The boost moves ~1.1 a span here: read at the last step's
                // start, (boost - 1) x 0.5 is below 1 by then with 4 steps.
                {"wastegate", 0.45, "read from the boost at the last step's start (x 0.5 of ~0.8)"},
                {"wastegate_open", 0.0, "open either way"},
                {"factor", 0.012, "from the boost (x 0.5 / 0.6)"}});
}

// The blow-off valve's hold: + the throttle a 1/60 s step (delta x share)
// and its clamps: past 100 (99.5 + 1), not (10 + 1); no throttle, - 3.0 a
// step below 0 (2 - 3 -> 0). The valve doesn't open (the throttle on, or
// boost past 0.8 x max).
TEST(vupdate_turbo_blow_off_hold) {
  Car car = MakeCar(TurboCar(true));
  Settle(car, 0.5);
  const std::vector<Tolerance> t = {
      {"boost", 1e-6, "an increment or a lerp, composed exactly; float rounding", 1e-6},
      {"blow_off", 1e-5, "linear in the step, clamped at the same ends: float sums", 1e-6},
      {"blow_off_opened", 0.0, "not opened"},
      {"wastegate", 0.0, "not reached with a valve"},
      {"factor", 1e-6, "from the boost: float rounding", 1e-6}};
  CompareTurbo(car, {.boost = 1.05f, .blow_off = 99.5f}, t);
  CompareTurbo(car, {.boost = 1.05f, .blow_off = 10.0f}, t);
  CompareTurbo(car, {.throttle = 0.0f, .boost = 1.05f, .blow_off = 2.0f, .rpm_raw = 1000.0f}, t);
}

// The pressure's formula switches at boost 1.0 (k x rpm at or below it, k
// x rpm^2 above: 1.0 against 0.5 at rpm 0.5 here, the car data's k 2.0).
// From exactly 1.0 with the throttle on, the old form's one step uses the
// linear pressure for the whole 1/60 s (+0.1); delta's first step lifts the
// boost past 1 and the rest use the quadratic one (+0.05 + 0.025 at 2 x
// 1/120). Not a step dependence to fix: a formula with a jump, crossed
// inside the span, is taken at the step's start in both forms (delta's
// the closer); they differ by at most one old step's increment of the two
// formulas' difference, 0.1 x (1.0 - 0.5) = 0.05, and the factor by that x
// 0.5 / 0.6.
TEST(vupdate_turbo_pressure_switch_at_one) {
  Car car = MakeCar(TurboCar(true));
  Settle(car, 0.5);
  CompareTurbo(car, {.boost = 1.0f, .blow_off = 10.0f},
               {{"boost", 0.05, "the jump at 1.0 taken at a step's start: one old step's "
                                "0.1 x (linear - quadratic pressure)"},
                {"factor", 0.042, "from the boost (x 0.5 / 0.6)"},
                {"blow_off", 1e-5, "linear in the step: float sums", 1e-6},
                {"wastegate", 0.0, "not reached with a valve"}});
}

// The valve opening: no throttle, the boost falling (before > after) and
// between (max - 1) x 0.5 and max x 0.8, the rpm past the limit x 0.5. Its
// test grows the boost by 1 + hold x 0.005 twice against max x 0.5: past it
// at the first (boost ~0.9), at the second (max 1.5: limit 0.75, boost
// ~0.7, hold 10), or never (~0.65). Open, the boost x (1 + (factor - 1) x
// 0.4) a 1/60 s step (delta: that raised to the share); past the cap
// (neutral: cap 1.0) pulled back.
TEST(vupdate_turbo_blow_off_opens) {
  const std::vector<Tolerance> t = {
      // The spool toward the floor and the valve's multiply don't commute:
      // the old form spools then multiplies once; delta interleaves halves.
      {"boost", 2e-3, "the spool and the valve's factor interleaved: second order in the step"},
      {"blow_off", 1e-5, "- 3 a step, clamped at 0 the same: float sums", 1e-6},
      {"blow_off_opened", 0.0, "opened (or not) in some step either way"},
      {"wastegate", 0.0, "not reached with a valve"},
      {"factor", 3e-3, "from the boost (x 0.5 / (max - 0.6))"}};
  {
    Car car = MakeCar(TurboCar(true));
    Settle(car, 0.5);
    // At the first growth (hold 20 -> 17: factor 1.085), the boost staying
    // below max x 0.8 through the span.
    CompareTurbo(car, {.throttle = 0.0f, .boost = 0.9f, .blow_off = 20.0f}, t);
  }
  {
    CarSpec spec = TurboCar(true);
    spec.boost_1620 = 1.5f;
    Car car = MakeCar(spec);
    Settle(car, 0.5);
    // At the second growth; never.
    CompareTurbo(car, {.throttle = 0.0f, .boost = 0.711f, .blow_off = 13.0f}, t);
    CompareTurbo(car, {.throttle = 0.0f, .boost = 0.655f, .blow_off = 13.0f}, t);
  }
}

// The valve opened with a large hold (100 -> 97: factor 1.485). Its push raises the boost (x 1.19 a
// 1/60 s step) past max x 0.8 = 0.96, one of its own conditions. The old
// form tests once, at the span's start (0.87), and pushes the whole step
// (to 1.039); delta's steps push until the boost passes 0.96, then the valve
// stays shut and the boost lerps to the floor (0.991 at 4 x 1/240). In
// neutral (cap 1.0) the same, and the old form's push past the cap is pulled
// back (1.036 against 0.969 at 2 x 1/120). Not a step dependence to fix:
// the valve's own limit, crossed inside the span, is tested at the step's
// start in both forms (delta's the closer); they differ by at most one old
// step's push past max x 0.8 (the boost x 0.19 a step, less the floor's
// pull: 0.07 here), the factor by that x 0.5 / 0.6.
TEST(vupdate_turbo_blow_off_crosses_own_limit) {
  Car car = MakeCar(TurboCar(true));
  Settle(car, 0.5);
  const std::vector<Tolerance> t = {
      {"boost", 0.08, "the valve's limit tested at a step's start: up to one old step's push "
                      "past max x 0.8"},
      {"blow_off", 1e-5, "- 3 a step: float sums", 1e-6},
      {"blow_off_opened", 0.0, "opened in some step either way"},
      {"wastegate", 0.0, "not reached with a valve"},
      {"factor", 0.07, "from the boost (x 0.5 / 0.6)"}};
  CompareTurbo(car, {.throttle = 0.0f, .boost = 0.9f, .blow_off = 100.0f}, t);
  CompareTurbo(car, {.gear = 0, .throttle = 0.0f, .boost = 0.92f, .blow_off = 100.0f}, t);
}

// The valve's five tests each false on its own: the boost past max x 0.8;
// not past (max - 1) x 0.5; the throttle on; the boost rising (below the
// floor, spooling up); the rpm below the limit x 0.5.
TEST(vupdate_turbo_blow_off_tests_false) {
  Car car = MakeCar(TurboCar(true));
  Settle(car, 0.5);
  const std::vector<Tolerance> t = {
      {"boost", 1e-6, "a lerp or an increment, composed exactly; float rounding", 1e-6},
      {"blow_off", 1e-5, "linear, clamped the same: float sums", 1e-6},
      {"blow_off_opened", 0.0, "not opened"},
      {"wastegate", 0.0, "not reached"},
      {"factor", 1e-6, "from the boost", 1e-6}};
  CompareTurbo(car, {.throttle = 0.0f, .boost = 1.1f, .blow_off = 50.0f}, t);
  CompareTurbo(car, {.throttle = 0.0f, .boost = 0.05f, .blow_off = 50.0f}, t);
  CompareTurbo(car, {.throttle = 0.3f, .boost = 0.9f, .blow_off = 50.0f}, t);
  CompareTurbo(car, {.throttle = 0.0f, .boost = 0.5f, .blow_off = 50.0f}, t);
  CompareTurbo(car, {.throttle = 0.0f, .boost = 0.9f, .blow_off = 50.0f, .rpm_raw = 1000.0f}, t);
}

// --- UpdateBackfire ---

struct BackfireSetUp {
  uint8_t enabled = 1;  // +2512
  float throttle = 0.9f;
  float throttle_previous = -1.0f;  // < 0: the same as the throttle
  float rpm = 0.8f;
  int32_t gear = 3;
  int32_t gear_previous = 3;
  uint8_t latch = 0;
  int32_t count = 4;  // +2524
  float charge = 0.0f;
  uint8_t shifted = 0;  // +2281
};

void SetUpBackfire(Car& car, const BackfireSetUp& s) {
  car.h->unknown_2512 = s.enabled;
  car.h->rpm = s.rpm;
  car.h->gear = s.gear;
  car.h->gear_previous = s.gear_previous;
  car.h->backfire_latch = s.latch;
  car.h->unknown_2524 = uint32_t(s.count);
  car.h->backfire_charge = s.charge;
  car.h->unknown_2281 = s.shifted;
  car.h->throttle_used = s.throttle;
  car.h->throttle_used_previous = s.throttle_previous < 0.0f ? s.throttle : s.throttle_previous;
  car.h->backfire = 0;
  car.h->backfire_strength = 0.0f;
}

void CompareBackfire(Car& car, const BackfireSetUp& s, std::vector<Tolerance> extra = {},
                     const char* file = __builtin_FILE(), int line = __builtin_LINE()) {
  SetUpBackfire(car, s);
  Sum fired, strength;
  CompareForms(
      car,
      {
          .step =
              [&, s](double) {
                car.h->throttle_used = s.throttle;
                car_physics::VehicleUpdateBackfire(car.h, Frame());
                fired.Max(car.h->backfire);
                strength.Max(car.h->backfire_strength);
                // PhysicsStep's end: the throttle used kept for the next.
                car.h->throttle_used_previous = car.h->throttle_used;
              },
          .record =
              [&](Recorder& r) {
                r.Add("charge", car.h->backfire_charge);
                r.Add("fired", fired.Take());
                r.Add("strength", strength.Take());
                r.Add("latch", car.h->backfire_latch);
              },
      },
      [&] {
        std::vector<Tolerance> t = {
            {"charge", 1e-6,
             "built by count x dt / gear and run down by dt: linear, float sums; the cap's "
             "margin a 1/60 s step's either way",
             1e-6},
            {"fired", 0.0, "fired in some step of the span either way"},
            {"strength", 0.0, "from the rpm, the count and the gear: no dt"},
            {"latch", 0.0, "cleared at the same points"},
        };
        // A case's own tolerance replaces the default of the same name.
        for (const Tolerance& e : extra) {
          std::erase_if(t, [&](const Tolerance& x) { return x.prefix == e.prefix; });
          t.push_back(e);
        }
        return t;
      }(),
      StandardSplits(), file, line);
}

// Off (+2512 clear): everything cleared.
TEST(vupdate_backfire_disabled) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareBackfire(car, {.enabled = 0, .charge = 3.0f});
}

// Charging (throttle past 0.8, rpm past half, a forward gear, not latched):
// + count x dt / gear x 1/3 (a turbo's x its max boost), below 5: no fire.
TEST(vupdate_backfire_charging) {
  {
    Car car = MakeCar();
    Settle(car, 0.5);
    CompareBackfire(car, {.charge = 1.0f});
  }
  {
    Car car = MakeCar(TurboCar());
    Settle(car, 0.5);
    CompareBackfire(car, {.charge = 1.0f});
  }
}

// Running down (each of the charge's tests false: the throttle, the rpm,
// the gear, the latch's case is below): - dt; below 0 clamped (0.01).
TEST(vupdate_backfire_running_down) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareBackfire(car, {.throttle = 0.5f, .charge = 3.0f});
  CompareBackfire(car, {.rpm = 0.3f, .charge = 3.0f});
  CompareBackfire(car, {.gear = 0, .gear_previous = 0, .charge = 3.0f});
  CompareBackfire(car, {.throttle = 0.5f, .charge = 0.01f});
}

// Charged past the cap (5.5 > 5 + 4 x count x 1/60): clamped to it (delta
// keeps the 1/60 s margin, so the same cap); not fired (no drop, no shift,
// not latched): the latch cleared, no strength.
TEST(vupdate_backfire_capped_not_fired) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareBackfire(car, {.charge = 5.5f});
}

// Fired by a throttle drop (1.0 to 0.1, past 0.2) while charged: the
// strength (rpm - 0.7 x top) / top x count / gear, the charge cleared. In
// delta's form it fires in the first step; the next runs the cleared charge
// down (below 5: nothing).
TEST(vupdate_backfire_fires_on_drop) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareBackfire(car, {.throttle = 0.1f, .throttle_previous = 1.0f, .charge = 5.2f});
}

// Fired by a shift (+2281 set, the previous gear not 0); not with the
// previous gear 0 (and no drop, no latch: nothing).
TEST(vupdate_backfire_fires_on_shift) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareBackfire(car, {.throttle = 0.5f, .charge = 5.2f, .shifted = 1});
  CompareBackfire(car, {.throttle = 0.5f, .gear_previous = 0, .charge = 5.2f, .shifted = 1});
}

// Fired by the latch (set elsewhere; it also stops the charging, the
// throttle on): charged, so it fires; below 5 latched, the charge is
// cleared (the throttle off).
TEST(vupdate_backfire_latch) {
  Car car = MakeCar();
  Settle(car, 0.5);
  // Fired in the first step either way, the latch cleared; with the
  // throttle on, delta's later steps start charging again (count x dt /
  // gear / 3 each), which the old form starts in its next step: at most
  // 4 / 3 / 3 x (1/60 - the first step) = 0.0074 more charge.
  CompareBackfire(car, {.latch = 1, .charge = 5.2f}, {{"charge", 0.0075,
                  "after the fire, delta's later steps charge again; the old form's next step does"}});
  CompareBackfire(car, {.throttle = 0.5f, .latch = 1, .charge = 3.0f});
}

// Fired but blocked: the rpm not past 0.7 x top, or not a forward gear
// (reverse, with a drop): the charge cleared, no strength.
TEST(vupdate_backfire_fire_blocked) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareBackfire(car, {.throttle = 0.1f, .throttle_previous = 1.0f, .rpm = 0.6f, .charge = 5.2f});
  CompareBackfire(car, {.throttle = 0.1f, .throttle_previous = 1.0f, .gear = -1,
                        .gear_previous = -1, .charge = 5.2f});
}

}  // namespace
}  // namespace unit_tests
