// The gearbox (vehicle_state.cpp's UpdateGearbox through ShiftGears, once a
// physics step): each case compares the old form (one 1/60 s step) with
// delta time's (the same 1/60 s cut into shorter steps), over one span or
// two where an event's follow-up needs the next step.
//
// UpdateGearbox's DeltaStep() conversions: the clutch's +0.05 a step (both
// ramps) times the step's share, and the CVT's slew bounds (x0.99654 and
// x1.00347 a step) raised to it. The shift timer counts down by dt. The
// rest are decisions on the state (shift points, requests, pedals): the
// same decisions in both forms when the state doesn't cross a threshold
// within the span. Where a decision starts something (a shift: the timer
// set, the clutch out), the old form's next 1/60 s step continues it while
// the delta form's next short step does: the delta form is ahead by the
// rest of the span after its first step (at most 1/60 s less on the timer;
// stated per case). Shift requests are on the span's first step only (the
// tick's edges, applied by VehicleSimStep's first step); the automatic's
// request (+2286) on every step (VehicleSimStep keeps 0x2000 for the
// tick). The pulse flags +2281/+2282 (1 on a shift's step, cleared on the
// next) are compared as "seen in the span".

#include "unit_tests/fixtures_state.h"

#include <cmath>
#include <functional>

namespace unit_tests {
namespace {

using namespace state;

struct GearSetup {
  CarSpec spec;
  int32_t gear = 2;
  float speed = 15.0f;      // forward, the wheels rolling at it
  float clutch = 1.0f;
  float throttle = 0.0f, brake = 0.0f, handbrake = 0.0f, reverse = 0.0f;
  float rpm = 0.0f;         // 0: the wheels' speed through the gearing
  float shift_timer = 0.0f;
  int32_t gear_previous = -2;  // -2: the gear
  float slip = 0.0f;        // every wheel's +268
  float ground_velocity_x = NAN;  // +384 (NaN: the speed)
  bool up_request = false, down_request = false;  // the span's first step
  bool request_2286 = false;                       // every step
  uint8_t forced_rest = 0;
  std::function<void(Car&)> more;  // anything else
};

constexpr double kSpan = 1.0 / 60.0;

void AddGearbox(Recorder& r, const Car& car, int seen_shift) {
  const schema::VehicleData* h = car.h;
  r.Add("gear", h->gear);
  r.Add("gear_previous", h->gear_previous);
  r.Add("clutch", h->clutch);
  r.Add("shift_timer", h->shift_timer);
  r.Add("cvt_ratio", h->cvt_ratio);
  r.Add("total_ratio", h->total_ratio);
  r.Add("gear_value", h->gear_value);
  r.Add("direction", h->direction);
  r.Add("flag_2276", h->unknown_2276);
  r.Add("flag_2277", h->unknown_2277);
  r.Add("flag_2260", h->unknown_2260);
  r.Add("flag_2272", h->unknown_2272);
  r.Add("shift_seen", seen_shift);
  r.Add("requests", h->shift_up_request + h->shift_down_request + h->unknown_2286);
  for (uint32_t i = 0; i < 9; i++) {
    r.Add(std::format("shift_rate_{}", i), cp::HAt(car.cd->shift_rates_0, 4 * i));
  }
}

// The default tolerances: the decisions and what they set exactly the same;
// the clutch's ramp and the timer's count are linear in the step (float
// rounding). Cases override by prefix.
std::vector<Tolerance> Exact(std::vector<Tolerance> more = {}) {
  std::vector<Tolerance> t = {
      {"", 0.0, "the same decisions and values in both forms"},
      {"clutch", 1e-6, "+0.05 x the step's share a step: linear; float rounding"},
      {"shift_timer", 1e-6, "-dt a step: linear; float rounding"}};
  for (const Tolerance& m : more) {
    bool replaced = false;
    for (Tolerance& x : t) {
      if (x.prefix == m.prefix) {
        x = m;
        replaced = true;
      }
    }
    if (!replaced) t.push_back(m);
  }
  return t;
}

Recorder GearCase(const GearSetup& s, const std::vector<Tolerance>& tolerances, int spans = 1) {
  Car car = MakeCar(s.spec);
  Settle(car, 0.5);
  SetForwardSpeed(car, s.speed);
  MatchWheelSpins(car);
  SetGear(car, s.gear);
  car.h->gear_previous = s.gear_previous == -2 ? s.gear : s.gear_previous;
  car.h->clutch = s.clutch;
  car.h->shift_timer = s.shift_timer;
  car.h->throttle = s.throttle;
  car.h->brake = s.brake;
  car.h->handbrake = s.handbrake;
  car.h->reverse_throttle = s.reverse;
  car.h->forced_rest = s.forced_rest;
  car.h->ground_velocity_x = std::isnan(s.ground_velocity_x) ? s.speed : s.ground_velocity_x;
  car.h->driven_axle_spin = car.wheel(2)->spin;
  const float ratio = car.h->total_ratio != 0.0f ? car.h->total_ratio : 1.0f;
  SetRpm(car, s.rpm != 0.0f ? s.rpm : std::fabs(car.wheel(2)->spin * ratio) * 9.5492966f);
  for (uint32_t w = 0; w < 4; w++) {
    car.wheel(w)->slip_long = s.slip;
  }
  if (s.more) {
    s.more(car);
  }
  StepCounter steps;
  int seen = 0;
  const StepForms forms = {
      .step =
          [&](double) {
            if (steps.Next() == 0) {
              car.h->shift_up_request = s.up_request ? 1 : 0;
              car.h->shift_down_request = s.down_request ? 1 : 0;
            }
            car.h->unknown_2286 = s.request_2286 ? 1 : 0;
            cp::VehicleShiftGears(car.h, Frame() - 96);
            seen |= car.h->unknown_2281;
          },
      .record =
          [&](Recorder& r) {
            AddGearbox(r, car, seen);
            steps.Reset();
            seen = 0;
          },
      .spans = spans};
  const Recorder old = RunOld(car, forms);
  for (const auto& v : old.values()) {
    if (v.name.rfind("shift_rate", 0) != 0) {
      Note(std::format("old {}: {:.6g}", v.name, v.value));
    }
  }
  const Comparison c = CompareForms(car, forms, tolerances);
  for (const auto& v : c.worst) {
    if (v.value != 0.0) {
      Note(std::format("worst |old - delta| of {}: {:.6g}", v.name, v.value));
    }
  }
  return old;
}

double Value(const Recorder& r, const std::string& name) {
  for (const auto& v : r.values()) {
    if (v.name == name) return v.value;
  }
  Fail("no recorded value " + name, __FILE__, __LINE__);
  return 0.0;
}

// --- The early exits ---

TEST(state_gearbox_forced_rest) {
  // +2384 set: the clutch out, neutral.
  const Recorder old = GearCase({.forced_rest = 1}, Exact());
  CHECK_EQ(uint32_t(Value(old, "gear")), 0u, "neutral");
}
TEST(state_gearbox_reversing_engaged) {
  // In reverse with the reverse throttle and the clutch in: nothing but the
  // requests cleared.
  const Recorder old = GearCase({.gear = -1, .speed = -2.0f, .reverse = 0.6f, .up_request = true},
                                Exact());
  CHECK_EQ(uint32_t(Value(old, "requests")), 0u, "requests cleared");
}
TEST(state_gearbox_brake_and_throttle_in_neutral) {
  // Both pedals in neutral: the clutch out (L4F44).
  const Recorder old = GearCase({.gear = 0, .clutch = 0.7f, .throttle = 0.5f, .brake = 0.5f}, Exact());
  CHECK_NEAR(Value(old, "clutch"), 0.0, 0.0, "clutch out");
}

// --- The shift timer (+2268) ---

TEST(state_gearbox_pulling_away_clutch_slips_in) {
  // Pulling away (gear_previous 0) with the timer running: the clutch = 1 -
  // rate x timer, linear in the timer (dt off it a step).
  GearCase({.gear = 1, .speed = 2.0f, .throttle = 0.6f, .rpm = 3000.0f, .shift_timer = 0.2f,
            .gear_previous = 0, .more = [](Car& car) { car.cd->shift_rates_0 = 1.0f / 0.3f; }},
           Exact({{"clutch", 1e-6, "1 - rate x the timer: linear in the timer; float rounding"}}));
}
TEST(state_gearbox_pulling_away_abandoned) {
  // The timer running from neutral, but the engine below 2,000 rpm with no
  // throttle or reverse: back to neutral, the timer stopped, the clutch in.
  const Recorder old = GearCase(
      {.gear = 1, .speed = 0.5f, .rpm = 1200.0f, .shift_timer = 0.2f, .gear_previous = 0}, Exact());
  CHECK_EQ(uint32_t(Value(old, "gear")), 0u, "neutral");
  CHECK_NEAR(Value(old, "clutch"), 1.0, 0.0, "clutch in");
}
TEST(state_gearbox_downshift_timer) {
  // A downshift running (gear_previous 3 > gear 2): the engine's +2212 above
  // the rev limit x 0.0838 ends it (the timer 0.0, the clutch in), else the
  // timer just runs.
  GearCase({.gear = 2, .rpm = 6000.0f, .shift_timer = 0.2f, .gear_previous = 3}, Exact());
  GearCase({.gear = 2, .rpm = 1000.0f, .shift_timer = 0.2f, .gear_previous = 3}, Exact());
}
TEST(state_gearbox_upshift_timer) {
  // An upshift running (gear_previous 2 < gear 3): the engine's +2212 below
  // the wheels' speed through gear 3 ends it, else the timer just runs.
  GearCase({.gear = 3, .shift_timer = 0.2f, .gear_previous = 2,
            .more = [](Car& car) { car.h->unknown_2212 = 50.0f; }},
           Exact());
  GearCase({.gear = 3, .shift_timer = 0.2f, .gear_previous = 2,
            .more = [](Car& car) { car.h->unknown_2212 = 1e5f; }},
           Exact());
}
TEST(state_gearbox_same_gear_timer) {
  // The timer running with gear_previous == gear: on to the shift points
  // (the clutch ramped).
  GearCase({.gear = 3, .clutch = 0.5f, .shift_timer = 0.2f}, Exact());
}
TEST(state_gearbox_timer_expires) {
  // The timer below a step: it runs out in the old form's step, in the
  // delta form's second (or later) step: then 0.0, the flags cleared, the
  // clutch in, on to the shift points. Both end the span with the clutch in.
  GearCase({.gear = 3, .clutch = 0.5f, .shift_timer = 0.009f, .gear_previous = 2,
            .more = [](Car& car) {
              car.h->unknown_2276 = 1;
              car.h->unknown_2212 = 1e5f;  // the upshift's end test fails: the timer runs out
            }},
           Exact({{"clutch", 0.0, "in (1.0) once the timer is out, in both"},
                  {"flag_", 0.0, "cleared when it runs out"}}));
}

// --- The automatic's shifts by speed (the automatic byte set, r4 = 0) ---

GearSetup Automatic(GearSetup s) {
  s.spec.gearbox = Gearbox::kAutomatic;
  return s;
}

// After a shift, the old form's next step is the second span's first;
// the delta form continues within the first span: two spans let both carry
// it on, and the delta form stays ahead by the rest of its first span after
// its first step.
// A shift to neutral (or another clutch-out event) on the span's first
// step: the clutch 0.0 there, then ramped by the delta form's later steps in
// the span (and by the old form's next step, in the next span).
const Tolerance kClutchAfterOut = {
    "clutch", 0.05 + 1e-6,
    "out on the event's step, then ramped by the delta form's later steps: up to one 1/60 s "
    "step's ramp (0.05) ahead"};

// Two events a step apart (neutral, then pulling away from it): the delta
// form ahead by up to two 1/60 s steps less two of its own.
const std::vector<Tolerance> kTwoEvents = {
    {"shift_timer", 2.0 * kSpan, "set to 0.3 a step after the first event, then -dt: the delta "
                                 "form up to two 1/60 s steps ahead"},
    {"clutch", 2.0 * kSpan / 0.3 + 1e-6, "1 - rate x the timer: the timer's lead x 1 / 0.3"}};

const std::vector<Tolerance> kAfterShift = {
    {"shift_timer", kSpan, "set on the shift's step, then -dt a step: the delta form's count "
                           "runs from its first step's end (at most 1/60 s ahead)"},
    {"clutch", kSpan / 0.25 + 0.05, "out at the shift, then slipping in by the rate (1 / 0.25 s) "
                                    "x the timer: the timer's lead x the rate, and a step's ramp"}};

TEST(state_gearbox_automatic_upshift) {
  // The driven wheels past gear 2's shift-up speed (+2640), the clutch in,
  // no slip: up to gear 3 (+2272 = 0.2, the timer and rate from gear 2's
  // shift time).
  const Recorder old = GearCase(
      Automatic({.gear = 2, .speed = 15.0f,
                 .more = [](Car& car) {
                   const float up = car.h->shift_up_speeds_2;
                   for (uint32_t w = 2; w < 4; w++) car.wheel(w)->spin = up + 5.0f;
                 }}),
      Exact(kAfterShift), 2);
  CHECK_EQ(uint32_t(Value(old, "gear")), 3u, "up to 3");
}
TEST(state_gearbox_automatic_upshift_blocked_by_slip) {
  // The same, but the driven wheels slipping (mean +268 >= 0.1): no shift.
  const Recorder old = GearCase(
      Automatic({.gear = 2, .slip = 0.3f,
                 .more = [](Car& car) {
                   const float up = car.h->shift_up_speeds_2;
                   for (uint32_t w = 2; w < 4; w++) car.wheel(w)->spin = up + 5.0f;
                 }}),
      Exact());
  CHECK_EQ(uint32_t(Value(old, "gear")), 2u, "stays in 2");
}
TEST(state_gearbox_automatic_downshift) {
  // The driven wheels below 0.8 of gear 3's previous shift-up speed (+2640
  // x 0.8): down to gear 2.
  const Recorder old = GearCase(
      Automatic({.gear = 3, .speed = 2.0f,
                 .more = [](Car& car) {
                   for (uint32_t w = 2; w < 4; w++) car.wheel(w)->spin = 1.0f;
                 }}),
      Exact(kAfterShift), 2);
  CHECK_EQ(uint32_t(Value(old, "gear")), 2u, "down to 2");
}
TEST(state_gearbox_automatic_request_held) {
  // The automatic's request (+2286, every step of the tick): no shift by
  // speed; braking near idle above first gear takes the clutch out.
  GearCase(Automatic({.gear = 3, .speed = 2.0f, .brake = 0.8f, .rpm = 900.0f,
                      .request_2286 = true}),
           Exact({{"clutch", 0.05 + 1e-6,
                   "out, then one step's add, the whole 0.05 either way "
                   "(state_gearbox_clutch_out)"}}));
}
TEST(state_gearbox_automatic_top_gear_up) {
  // Past the top gear's shift-up speed in the top gear: no gear above
  // (L5438's limit).
  const Recorder old = GearCase(
      Automatic({.gear = 5, .speed = 40.0f,
                 .more = [](Car& car) {
                   for (uint32_t w = 2; w < 4; w++) car.wheel(w)->spin = car.h->shift_up_speeds_5 + 10.0f;
                 }}),
      Exact());
  CHECK_EQ(uint32_t(Value(old, "gear")), 5u, "stays in the top gear");
}

// --- The manual's requests (r4 = 1) ---

TEST(state_gearbox_manual_request_up) {
  const Recorder old = GearCase({.gear = 2, .up_request = true}, Exact(kAfterShift), 2);
  CHECK_EQ(uint32_t(Value(old, "gear")), 3u, "up to 3");
}
TEST(state_gearbox_manual_request_down) {
  const Recorder old = GearCase({.gear = 3, .speed = 8.0f, .down_request = true}, Exact(kAfterShift), 2);
  CHECK_EQ(uint32_t(Value(old, "gear")), 2u, "down to 2");
}
TEST(state_gearbox_manual_request_down_in_first) {
  // Down from first: not taken (r7 > 1); the pedals' paths follow.
  const Recorder old = GearCase({.gear = 1, .speed = 5.0f, .down_request = true}, Exact());
  CHECK_EQ(uint32_t(Value(old, "gear")), 1u, "stays in 1");
}
TEST(state_gearbox_clutch_out) {
  // Found by the unit tests and fixed. Braking near idle above first gear
  // with the manual: "the clutch" sets it to 0.0, then the end's ramp (rear
  // drive, in gear) adds +0.05 in the same call. So while braking the clutch
  // the drivetrain sees is one step's add, a level held every step, not 0.0:
  // 0.05 at 1/60 s; with the ramp's conversion (0.05 x the step's share) it
  // was 0.025 at 1/120 and 0.0125 at 1/240 (the drivetrain takes the clutch
  // squared, 0.0025 against 0.00016: the engine wound down more slowly with
  // the wheels locked, 1090 rpm old against 1725 at 1/1000 after 1 s). When
  // "the clutch" takes it out, the end's add is now the whole 0.05 under the
  // scope (vehicle_state.cpp, UpdateGearbox).
  GearCase({.gear = 3, .speed = 3.0f, .clutch = 0.6f, .brake = 0.7f, .rpm = 1000.0f}, Exact());
}

// --- The clutch's ramp and the pedals ---

TEST(state_gearbox_clutch_ramps_in) {
  // No events: +0.05 x the step's share at "the clutch", and again at the
  // end (rear drive, in gear, no handbrake): linear in the step.
  GearCase({.gear = 3, .clutch = 0.3f}, Exact());
  // Capped at 1.0 in both.
  GearCase({.gear = 3, .clutch = 0.97f}, Exact({{"clutch", 0.0, "capped at 1.0 in both"}}));
}
TEST(state_gearbox_handbrake_no_throttle) {
  // The handbrake on with no throttle (rear drive, in gear): the clutch out.
  GearCase({.gear = 2, .clutch = 0.8f, .handbrake = 0.5f}, Exact());
}
TEST(state_gearbox_front_drive_skips_end_ramp) {
  // Front drive (r5 0): the end's ramp skipped; the driven wheels are the
  // front pair (and with every +268 at -1.0, the mean slip taken as 1.0).
  GearCase({.spec = {.drive_type = 0}, .gear = 3, .clutch = 0.3f}, Exact());
  GearCase({.spec = {.drive_type = 0}, .gear = 3, .clutch = 0.3f, .slip = -1.0f}, Exact());
}
TEST(state_gearbox_all_wheel_drive_slip) {
  // All-wheel drive: the four wheels' mean spin x 0.25 and slip; all +268 at
  // -1.0 (none counted: 1.0); rear drive's none-counted too.
  GearCase({.spec = {.drive_type = 2, .front_torque_share = 0.4f}, .gear = 3, .clutch = 0.3f,
            .slip = 0.02f},
           Exact());
  GearCase({.spec = {.drive_type = 2, .front_torque_share = 0.4f}, .gear = 3, .clutch = 0.3f,
            .slip = -1.0f},
           Exact());
  GearCase({.gear = 3, .clutch = 0.3f, .slip = -1.0f}, Exact());
}
TEST(state_gearbox_brake_and_throttle_in_gear) {
  // Both pedals in gear: on to reverse and neutral's tests (L5390).
  GearCase({.gear = 2, .throttle = 0.5f, .brake = 0.5f}, Exact());
}

// --- Pulling away, reverse, neutral ---

TEST(state_gearbox_pulling_away_low_revs) {
  // In neutral with the throttle: first gear; the rpm under half the rev
  // limit, so +2276 (the timer 0.3 s, from neutral).
  const Recorder old = GearCase({.gear = 0, .speed = 0.0f, .throttle = 0.5f, .rpm = 1500.0f},
                                Exact({{"shift_timer", kSpan, "set to 0.3 on the shift's step, "
                                                              "then -dt: the delta form's count "
                                                              "runs from its first step's end"},
                                       {"clutch", kSpan / 0.3 + 1e-6,
                                        "1 - rate x the timer: the timer's lead x 1 / 0.3"}}),
                                2);
  CHECK_EQ(uint32_t(Value(old, "gear")), 1u, "first");
  CHECK_EQ(uint32_t(Value(old, "flag_2276")), 1u, "+2276");
}
TEST(state_gearbox_pulling_away_high_revs) {
  // The rpm over half the rev limit: +2277 (the timer from gear 0's shift
  // time, and clutch = 1 - rate x timer only while gear_previous is 0: the
  // same here).
  const Recorder old = GearCase({.gear = 0, .speed = 0.0f, .throttle = 0.5f, .rpm = 6000.0f},
                                Exact({{"shift_timer", kSpan, "set on the shift's step, then -dt: "
                                                              "the delta form runs from its first "
                                                              "step's end"},
                                       {"clutch", kSpan / 0.25 + 1e-6,
                                        "1 - rate x the timer: the timer's lead x 1 / 0.25"}}),
                                2);
  CHECK_EQ(uint32_t(Value(old, "flag_2277")), 1u, "+2277");
}
TEST(state_gearbox_into_reverse) {
  // The reverse throttle while slow: into reverse (a shift: the clutch out,
  // the timer from gear 0's shift time); already in reverse (clutch out):
  // nothing more.
  const Recorder old = GearCase({.gear = 0, .speed = 0.2f, .reverse = 0.5f},
                                Exact({{"shift_timer", kSpan, "set on the shift's step, then -dt"},
                                       {"clutch", kSpan / 0.25 + 0.1,
                                        "out at the shift, then slipping in: the timer's lead x "
                                        "the rate, and the steps' ramps"}}),
                                2);
  CHECK_NEAR(Value(old, "gear"), -1.0, 0.0, "reverse");
  CHECK_NEAR(Value(old, "direction"), -1.0, 0.0, "direction -1");
  GearCase({.gear = -1, .speed = -0.5f, .clutch = 0.4f, .reverse = 0.5f}, Exact());
}
TEST(state_gearbox_stall_to_neutral) {
  // The clutch in, the rpm under 1.5 x idle, no throttle: to neutral; in
  // reverse with no reverse throttle too.
  GearCase({.gear = 2, .speed = 1.0f, .rpm = 1000.0f}, Exact({kClutchAfterOut}));
  GearCase({.gear = -1, .speed = -0.3f, .rpm = 1000.0f}, Exact({kClutchAfterOut}));
}
TEST(state_gearbox_rolling_back_in_first) {
  // First gear rolling backward (+384 < -1) with the throttle: to neutral
  // (gear_previous 1), and the next step pulls away into first again (two
  // events a step apart, over two spans).
  const Recorder old = GearCase(
      {.gear = 1, .speed = -3.0f, .throttle = 0.3f, .rpm = 3000.0f, .ground_velocity_x = -3.0f},
      Exact(kTwoEvents), 2);
  CHECK_EQ(uint32_t(Value(old, "gear")), 1u, "first again, after neutral");
}

// --- The CVT (one gear: +2288 between the car data's +300 and +328) ---

GearSetup Cvt(GearSetup s, float low = 3.0f, float high = 0.8f) {
  s.spec.gearbox = Gearbox::kCvt;
  s.spec.gear_ratios = {3.3f, low};
  const std::function<void(Car&)> more = s.more;
  s.more = [=](Car& car) {
    car.cd->gear_ratios_copy_1 = low;
    car.cd->gear_ratios_copy_8 = high;
    if (more) more(car);
  };
  return s;
}

// The CVT's ratio moves toward its target by at most x0.99654 or x1.00347 a
// 1/60 s step (raised to the step's share with delta time's step): a
// geometric slew, so any cut of 1/60 s moves it by the same factor while it
// slews, and reaches the same target when it doesn't.
const std::vector<Tolerance> kCvt = {
    {"cvt_ratio", 0.0, "a geometric slew: pow(k, share) n times is k; float rounding", 2e-6},
    {"total_ratio", 0.0, "the ratio x the final drive", 2e-6}};

TEST(state_cvt_slews_down) {
  // In gear with the throttle half on: the target between the ratios; the
  // ratio above it slews down (x0.99654 a step).
  GearCase(Cvt({.gear = 1, .speed = 20.0f, .throttle = 0.5f,
                .more = [](Car& car) { car.h->cvt_ratio = 2.5f; }}),
           Exact(kCvt));
}
TEST(state_cvt_slews_up) {
  // The ratio below the target: up (x1.00347 a step).
  GearCase(Cvt({.gear = 1, .speed = 20.0f, .throttle = 0.9f,
                .more = [](Car& car) { car.h->cvt_ratio = 1.0f; }}),
           Exact(kCvt));
}
TEST(state_cvt_reaches_target) {
  // The ratio within a step of the target: it's taken (in either form).
  GearCase(Cvt({.gear = 1, .speed = 20.0f, .throttle = 0.5f,
                .more = [](Car& car) { car.h->cvt_ratio = 1.9f; }}),
           Exact(kCvt));
}
TEST(state_cvt_no_throttle_low_revs) {
  // No throttle, +2220 under 2,500: the low ratio (+300) taken as the
  // target; the ratio negative (the bounds swapped).
  GearCase(Cvt({.gear = 1, .speed = 3.0f, .rpm = 1500.0f,
                .more = [](Car& car) { car.h->cvt_ratio = -1.0f; }}),
           Exact(kCvt));
}
TEST(state_cvt_no_throttle_high_revs) {
  // No throttle, +2220 at 2,500 or more: the lerp with the throttle 0.0 (the
  // high ratio).
  GearCase(Cvt({.gear = 1, .speed = 20.0f, .rpm = 4000.0f,
                .more = [](Car& car) { car.h->cvt_ratio = 1.5f; }}),
           Exact(kCvt));
}
TEST(state_cvt_reversed_ratios) {
  // The ratios the other way (+300 below +328): the target floored at +328.
  GearCase(Cvt({.gear = 1, .speed = 3.0f, .rpm = 1500.0f,
                .more = [](Car& car) { car.h->cvt_ratio = 2.0f; }},
               0.8f, 3.0f),
           Exact(kCvt));
}
TEST(state_cvt_rev_limit_target) {
  // Driven fast: the rev limit's ratio (+1280 x 0.09 / (final x spin))
  // between the bounds taken as the target.
  GearCase(Cvt({.gear = 1, .speed = 45.0f, .throttle = 0.2f,
                .more = [](Car& car) {
                  car.h->cvt_ratio = 1.0f;
                  car.h->driven_axle_spin = 60.0f;
                }}),
           Exact(kCvt));
}
TEST(state_cvt_low_speed_idle_ratio) {
  // Slow: the idle's ratio above the target, so the target becomes 1.0
  // (r11's float).
  GearCase(Cvt({.gear = 1, .speed = 0.5f, .throttle = 0.5f,
                .more = [](Car& car) {
                  car.h->cvt_ratio = 1.2f;
                  car.h->driven_axle_spin = 1.5f;
                }}),
           Exact(kCvt));
}
TEST(state_cvt_neutral) {
  // Gear <= 0: the low ratio's values directly.
  GearCase(Cvt({.gear = 0, .speed = 0.0f, .rpm = 900.0f}), Exact(kCvt));
}

// --- More branches ---

TEST(state_gearbox_automatic_clutch_slipping_no_shift) {
  // The automatic past the shift-up speed, or below the shift-down one, but
  // the clutch not fully in: no shift (the clutch ramped).
  GearCase(Automatic({.gear = 2, .clutch = 0.5f,
                      .more = [](Car& car) {
                        for (uint32_t w = 2; w < 4; w++) car.wheel(w)->spin = car.h->shift_up_speeds_2 + 5.0f;
                      }}),
           Exact());
  GearCase(Automatic({.gear = 3, .speed = 2.0f, .clutch = 0.5f, .throttle = 0.3f,
                      .more = [](Car& car) {
                        for (uint32_t w = 2; w < 4; w++) car.wheel(w)->spin = 1.0f;
                      }}),
           Exact());
}
TEST(state_gearbox_braking_near_idle_kept) {
  // Braking near idle: in first (r7 not above 1), and with the automatic and
  // no request: the clutch ramped, not taken out.
  GearCase({.gear = 1, .speed = 2.0f, .clutch = 0.5f, .brake = 0.7f, .rpm = 1000.0f}, Exact());
  GearCase(Automatic({.gear = 3, .speed = 2.0f, .clutch = 0.5f, .brake = 0.7f, .rpm = 1000.0f}),
           Exact());
}
TEST(state_gearbox_up_request_in_neutral) {
  // An up request in neutral (r7 0): not a shift by request; neutral's own
  // tests follow.
  GearCase({.gear = 0, .speed = 0.0f, .rpm = 900.0f, .up_request = true}, Exact());
}
TEST(state_gearbox_rolling_back_in_second) {
  // Rolling backward in second with the throttle: not first, so no drop to
  // neutral.
  const Recorder old = GearCase(
      {.gear = 2, .speed = -3.0f, .throttle = 0.3f, .rpm = 3000.0f, .ground_velocity_x = -3.0f},
      Exact());
  CHECK_EQ(uint32_t(Value(old, "gear")), 2u, "stays in 2");
}
TEST(state_gearbox_upshift_with_stale_pull_away_flag) {
  // +2276 left set (from pulling away) at an upshift from gear 2: the
  // timer from the shift table, not 0.3.
  GearCase({.gear = 2, .up_request = true, .more = [](Car& car) { car.h->unknown_2276 = 1; }},
           Exact(kAfterShift), 2);
}
TEST(state_gearbox_handbrake_with_throttle) {
  // The handbrake with the throttle: the clutch kept (ramped).
  GearCase({.gear = 2, .clutch = 0.5f, .throttle = 0.3f, .handbrake = 0.5f, .rpm = 3000.0f}, Exact());
}
TEST(state_gearbox_reverse_forward_pedal_low_revs) {
  // In reverse with the forward throttle, no reverse throttle, the clutch
  // in, the rpm under 1.5 x idle: to neutral (r7 -1 and the reverse
  // throttle 0.0); with the throttle still on, the next step pulls away
  // into first (the timer 0.3 s). Two events in a row: each one step after
  // the last, a 1/60 s step in the old form and a short one in the delta
  // form, so the delta form's timer is ahead by up to two spans less two of
  // its steps (here 6/240 s at 4x1/240).
  const Recorder old = GearCase({.gear = -1, .speed = -0.3f, .throttle = 0.4f, .rpm = 1000.0f},
                                Exact(kTwoEvents), 2);
  CHECK_EQ(uint32_t(Value(old, "gear")), 1u, "first, after neutral");
}
TEST(state_gearbox_eighth_gear) {
  // An eighth gear: its shift-up speed read past +2660 (+2664, the
  // surfaces' byte and what follows, as the original reads it).
  GearCase({.spec = {.gear_ratios = {3.3f, 3.5f, 2.6f, 2.0f, 1.6f, 1.3f, 1.1f, 0.95f, 0.8f}},
            .gear = 8,
            .speed = 30.0f},
           Exact());
}
TEST(state_cvt_slow_driven_axle) {
  // The driven axle at 1 rad/s or less: the rev limit's ratio not tried.
  GearCase(Cvt({.gear = 1, .speed = 0.5f, .throttle = 0.5f,
                .more = [](Car& car) {
                  car.h->cvt_ratio = 1.2f;
                  car.h->driven_axle_spin = 0.5f;
                }}),
           Exact(kCvt));
}
TEST(state_cvt_reversed_ratios_no_throttle_high_revs) {
  // The ratios the other way, no throttle, +2220 at 2,500 or more: the lerp
  // gives the high ratio (+328), above the low: the low taken.
  GearCase(Cvt({.gear = 1, .speed = 20.0f, .rpm = 4000.0f,
                .more = [](Car& car) { car.h->cvt_ratio = 1.5f; }},
               0.8f, 3.0f),
           Exact(kCvt));
}
TEST(state_cvt_rev_limit_below_high_ratio) {
  // The driven axle so fast the rev limit's ratio is below the high ratio:
  // not taken.
  GearCase(Cvt({.gear = 1, .speed = 45.0f, .throttle = 0.2f,
                .more = [](Car& car) {
                  car.h->cvt_ratio = 1.0f;
                  car.h->driven_axle_spin = 5000.0f;
                }}),
           Exact(kCvt));
}

}  // namespace
}  // namespace unit_tests
