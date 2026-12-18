// The vehicle's input side (vehicle_step.cpp's setters and ramps,
// vehicle_state.cpp's SetSteering and SteerTowards with SteerRecord::Fill
// and Curve): each case compares the old form (one 1/60 s step) with delta
// time's (the same 1/60 s cut into shorter steps, each with its own dt).
//
// None of these functions has a DeltaStep() branch: what scales with the
// step is the dt its caller passes (VehicleApplyInput passes the step's dt:
// the ramps' time and SteerTowards' rate are dt times a rate), and the rest
// is stateless (the setters, SetSteering, the steer record and curve).

#include "unit_tests/fixtures_state.h"

#include "c_runtime/math.h"

#include <cmath>
#include <limits>

namespace unit_tests {
namespace {

using namespace state;

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

// --- The setters (SetBrake, SetThrottle, SetHandbrake): the value clamped
// to [0, 1], a NaN kept. Stateless: the same value either way. ---

void SetterCase(const char* name, double value, double expected) {
  Car car = MakeCar();
  Settle(car, 0.5);
  double returned[3] = {};
  CompareForms(car,
               {.step =
                    [&](double) {
                      returned[0] = cp::VehicleSetBrake(car.h, value);
                      returned[1] = cp::VehicleSetThrottle(car.h, value);
                      returned[2] = cp::VehicleSetHandbrake(car.h, value);
                    },
                .record =
                    [&](Recorder& r) {
                      r.Add("brake", car.h->brake);
                      r.Add("throttle", car.h->throttle);
                      r.Add("handbrake", car.h->handbrake);
                      r.Add("returned_brake", returned[0]);
                      r.Add("returned_throttle", returned[1]);
                      r.Add("returned_handbrake", returned[2]);
                    }},
               {{"", 0.0, "the clamp has no state and no dt: the same bits"}});
  cp::VehicleSetBrake(car.h, value);
  cp::VehicleSetThrottle(car.h, value);
  cp::VehicleSetHandbrake(car.h, value);
  CHECK_NEAR(car.h->brake, expected, 0.0, std::string(name) + ": brake");
  CHECK_NEAR(car.h->throttle, expected, 0.0, std::string(name) + ": throttle");
  CHECK_NEAR(car.h->handbrake, expected, 0.0, std::string(name) + ": handbrake");
}

TEST(state_setters_below_zero) {
  SetterCase("-0.5", -0.5, 0.0);
}
TEST(state_setters_in_range) {
  SetterCase("0.375", 0.375, 0.375);
}
TEST(state_setters_above_one) {
  SetterCase("1.7", 1.7, 1.0);
}
TEST(state_setters_nan_kept) {
  SetterCase("NaN", kNaN, kNaN);
}

// --- The shift requests and SetValue2388 (+2388 clamped to [0, 1], its
// flag byte, the traction limit 1 - 0.9 value clamped to [0, 1]): stateless
// setters, the same bits either way. ---

void Value2388Case(double value, uint32_t flag, double expected, double limit) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareForms(car,
               {.step =
                    [&](double) {
                      cp::VehicleRequestShiftUp(car.h);
                      cp::VehicleRequestShiftDown(car.h);
                      cp::VehicleRequest2286(car.h);
                      cp::VehicleSetValue2388(car.h, value, flag);
                    },
                .record =
                    [&](Recorder& r) {
                      r.Add("value2388", car.h->value2388);
                      r.Add("value2388_set", car.h->value2388_set);
                      r.Add("traction_limit", car.h->traction_limit);
                      r.Add("requests", car.h->shift_up_request + car.h->shift_down_request +
                                            car.h->unknown_2286);
                    }},
               {{"", 0.0, "no state and no dt: the same bits"}});
  cp::VehicleRequestShiftUp(car.h);
  cp::VehicleRequestShiftDown(car.h);
  cp::VehicleRequest2286(car.h);
  cp::VehicleSetValue2388(car.h, value, flag);
  CHECK_NEAR(car.h->value2388, expected, 0.0, "+2388");
  CHECK_EQ(uint32_t(car.h->value2388_set), flag & 0xFF, "its flag byte");
  CHECK_NEAR(car.h->traction_limit, limit, 1e-7, "the traction limit");
  CHECK_EQ(uint32_t(car.h->shift_up_request + car.h->shift_down_request + car.h->unknown_2286), 3u,
           "the three requests set");
}

TEST(state_setters_value2388_and_requests) {
  Value2388Case(-0.5, 1, 0.0, 1.0);   // below 0; the limit above 1 clamped
  Value2388Case(0.4, 0x101, 0.4f, 1.0 - 0.9f * 0.4);
  Value2388Case(1.5, 0, 1.0, 0.0);    // above 1; the limit below 0 clamped
}

// --- The ramps: +rate x time while `on` (the byte), capped at 1.0; off:
// 0.0. ApplyInput passes time = k x the step's dt (k: the brake's and
// throttle's rate byte factor, 4 for the handbrake, 1 for reverse), so the
// ramp's rise over 1/60 s is the same sum in any cut. ---

enum class RampKind { kBrake, kThrottle, kHandbrake, kReverse };

float& RampField(Car& car, RampKind kind) {
  switch (kind) {
    case RampKind::kBrake: return car.h->brake;
    case RampKind::kThrottle: return car.h->throttle;
    case RampKind::kHandbrake: return car.h->handbrake;
    case RampKind::kReverse: return car.h->reverse_throttle;
  }
  return car.h->brake;
}

void CallRamp(Car& car, RampKind kind, uint32_t on, double time) {
  switch (kind) {
    case RampKind::kBrake: cp::VehicleRampBrake(car.h, on, time); break;
    case RampKind::kThrottle: cp::VehicleRampThrottle(car.h, on, time); break;
    case RampKind::kHandbrake: cp::VehicleRampHandbrake(car.h, on, time); break;
    case RampKind::kReverse: cp::VehicleRampReverseThrottle(car.h, on, time); break;
  }
}

// `k`: the time's factor of the step's dt, as ApplyInput passes it.
void RampCase(RampKind kind, uint32_t on, float start, double k, double expected_lo,
              double expected_hi, double tolerance, const char* why, int32_t gear = 1) {
  Car car = MakeCar();
  Settle(car, 0.5);
  SetGear(car, gear);
  RampField(car, kind) = start;
  CompareForms(car,
               {.step = [&](double dt) { CallRamp(car, kind, on, k * dt); },
                .record = [&](Recorder& r) { r.Add("value", RampField(car, kind)); }},
               {{"value", tolerance, why}});
  CallRamp(car, kind, on, k * FixedDt());
  const double v = RampField(car, kind);
  CHECK(v >= expected_lo && v <= expected_hi,
        std::format("ramp's value {} in [{}, {}]", v, expected_lo, expected_hi));
}

constexpr const char* kRampSum =
    "linear in the time: n adds of rate x k x dt / n; float rounding of the field between steps";

TEST(state_ramp_brake_rises) {
  // The brake's ramp reads the handbrake's rate (+128: 1/0.5 s = 2 a
  // second): 0.2 + 2 x 1.25 / 60.
  RampCase(RampKind::kBrake, 1, 0.2f, 1.25, 0.2, 0.3, 2e-7, kRampSum);
}
TEST(state_ramp_brake_caps_at_one) {
  RampCase(RampKind::kBrake, 1, 0.99f, 1.25, 1.0, 1.0, 0.0,
           "capped at 1.0 in the last step of either form: 1.0 exactly");
}
TEST(state_ramp_brake_off) {
  RampCase(RampKind::kBrake, 0, 0.6f, 1.25, 0.0, 0.0, 0.0, "off: 0.0 at once, no dt");
}
TEST(state_ramp_brake_on_byte_only) {
  // Only the low byte of `on` counts (0x100: off).
  RampCase(RampKind::kBrake, 0x100, 0.6f, 1.25, 0.0, 0.0, 0.0, "off: 0.0 at once, no dt");
}
TEST(state_ramp_throttle_rises) {
  // The throttle's ramp reads +1264 (the reverse ramp's rate).
  RampCase(RampKind::kThrottle, 1, 0.1f, 1.5, 0.1, 0.2, 2e-7, kRampSum);
}
TEST(state_ramp_throttle_caps_at_one) {
  RampCase(RampKind::kThrottle, 1, 0.98f, 1.5, 1.0, 1.0, 0.0,
           "capped at 1.0 in the last step of either form: 1.0 exactly");
}
TEST(state_ramp_throttle_off) {
  RampCase(RampKind::kThrottle, 0, 0.5f, 1.5, 0.0, 0.0, 0.0, "off: 0.0 at once, no dt");
}
TEST(state_ramp_throttle_in_reverse) {
  RampCase(RampKind::kThrottle, 1, 0.5f, 1.5, 0.0, 0.0, 0.0,
           "in reverse (gear -1): 0.0 at once, no dt", -1);
}
TEST(state_ramp_handbrake_rises) {
  // ApplyInput's digital handbrake: dt x 4.
  RampCase(RampKind::kHandbrake, 1, 0.0f, 4.0, 0.1, 0.2, 2e-7, kRampSum);
}
TEST(state_ramp_handbrake_caps_and_off) {
  RampCase(RampKind::kHandbrake, 1, 0.9f, 4.0, 1.0, 1.0, 0.0,
           "capped at 1.0 in the last step of either form: 1.0 exactly");
  RampCase(RampKind::kHandbrake, 0, 0.9f, 4.0, 0.0, 0.0, 0.0, "off: 0.0 at once, no dt");
}
TEST(state_ramp_reverse_rises_caps_and_off) {
  RampCase(RampKind::kReverse, 1, 0.3f, 1.0, 0.3, 0.4, 2e-7, kRampSum);
  RampCase(RampKind::kReverse, 1, 0.995f, 1.0, 1.0, 1.0, 0.0,
           "capped at 1.0 in the last step of either form: 1.0 exactly");
  RampCase(RampKind::kReverse, 0, 0.7f, 1.0, 0.0, 0.0, 0.0, "off: 0.0 at once, no dt");
}

// --- SetSteering (an AI driver's, input kind 2): the input clamped to
// [-1, 1] into +280, +3108 from the front wheels' lateral forces and spins.
// No state, no dt. ---

void SetSteeringCase(double steer, float spin0, float spin1, double expected_input) {
  Car car = MakeCar();
  Settle(car, 0.5);
  car.wheel(0)->spin = spin0;
  car.wheel(1)->spin = spin1;
  car.wheel(0)->lateral_force = 900.0f;
  car.wheel(1)->lateral_force = -300.0f;
  double full = 0.0;
  CompareForms(car,
               {.step = [&](double) { full = cp::VehicleSetSteering(car.h, steer); },
                .record =
                    [&](Recorder& r) {
                      r.Add("steering_input", car.h->steering_input);
                      r.Add("steering_result", car.h->steering_result);
                      r.Add("speed_sensitive_steering", car.h->speed_sensitive_steering);
                      r.Add("full", full);
                    }},
               {{"", 0.0, "no state and no dt: the same bits"}});
  cp::VehicleSetSteering(car.h, steer);
  CHECK_NEAR(car.h->steering_input, expected_input, 0.0, "the clamped input");
}

TEST(state_set_steering_below_minus_one_slow) {
  // The wheels' spin term below 1.0 (the scale is the spin).
  SetSteeringCase(-1.5, 0.2f, 0.1f, -1.0);
}
TEST(state_set_steering_in_range_fast) {
  // The spin term above 1.0 (the scale capped at 1.0).
  SetSteeringCase(0.3, 30.0f, 29.0f, double(float(0.3)));
}
TEST(state_set_steering_above_one) {
  SetSteeringCase(2.0, 30.0f, -29.0f, 1.0);
}

// --- SteerTowards (the pad's, kind 0, and a steering wheel's, kind 1): +280
// moved toward the target by at most +316 x dt (the rate toward) or +320 x
// dt (back, when the car turns the other way), times the speed's factor,
// clamped to [-1, 1]; +3108 the steer record's curve of the front wheels'
// slip. The move is linear in dt, so n steps of dt / n move the same as one
// while the rate limits them, and reach the same target when it doesn't. ---

struct SteerSetup {
  float steering_input = 0.0f;  // +280 at the start
  double target = 0.0;
  uint32_t left = 0, right = 0;
  float steering = 0.0f;   // +304 (turning = +304 - +92)
  float slip_term = 0.0f;  // +92
  float speed = 0.0f;      // +48 (above 1.3 m/s the factor grows)
  float slip = 0.05f;      // the front wheels' +264 (both)
  float load = 3000.0f;    // the front wheels' +280 (both)
  double f3 = 1.0;
};

Car SteerCar(const SteerSetup& s) {
  Car car = MakeCar();
  Settle(car, 0.5);
  // Known rates: 3 a second toward the target, 6 back.
  car.cd->steering_316 = 3.0f;
  car.cd->steering_320 = 6.0f;
  car.h->steering_input = s.steering_input;
  car.h->steering = s.steering;
  car.h->slip_term = s.slip_term;
  car.h->speed = s.speed;
  for (uint32_t w = 0; w < 2; w++) {
    car.wheel(w)->slip_side = s.slip;
    car.wheel(w)->load = s.load;
  }
  return car;
}

// The steer record (+3044's) and the outputs.
void AddSteer(Recorder& r, const Car& car, double f1, bool ok) {
  const schema::SteerRecordData* s = cp::HSteerOf(car.h);
  r.Add("steering_input", car.h->steering_input);
  r.Add("steering_result", car.h->steering_result);
  r.Add("curve", f1);
  r.Add("native", ok ? 1.0 : 0.0);
  r.Add("speed_sensitive_steering", car.h->speed_sensitive_steering);
  r.Add("record_load_product", s->load_product);
  r.Add("record_scaled", s->scaled);
  r.Add("record_value", s->value);
  r.Add("record_times", s->times);
  r.Add("record_ratio_a", s->ratio_a);
  r.Add("record_ratio_b", s->ratio_b);
  r.Add("record_ratio_c", s->ratio_c);
}

// Runs the comparison; returns the old form's +280 after one step.
double SteerCase(const SteerSetup& s, double input_tolerance, const char* why) {
  Car car = SteerCar(s);
  double f1 = 0.0;
  bool ok = true;
  CompareForms(car,
               {.step =
                    [&](double dt) {
                      ok = cp::VehicleSteerTowards(car.h, s.target, dt, s.f3, s.left, s.right, &f1);
                    },
                .record = [&](Recorder& r) { AddSteer(r, car, f1, ok); }},
               {{"", 0.0, "the curve and the record: the front wheels' slip and load, no state"},
                {"steering_input", input_tolerance, why}});
  double out = 0.0;
  cp::VehicleSteerTowards(car.h, s.target, FixedDt(), s.f3, s.left, s.right, &out);
  return car.h->steering_input;
}

constexpr const char* kRateSum =
    "rate-limited every step: n moves of rate x dt / n sum to one of rate x dt; float rounding";

TEST(state_steer_towards_right_toward_rate) {
  // Move > 0, turning <= 0: the rate toward (3 / s: 0.05 a 1/60 s step).
  const double v = SteerCase({.target = 0.5}, 2e-7, kRateSum);
  CHECK_NEAR(v, 0.05, 1e-6, "moved by 3 x 1/60");
}
TEST(state_steer_towards_right_back_rate) {
  // Move > 0, turning > 0: the rate back (6 / s).
  const double v = SteerCase({.target = 0.5, .steering = 0.2f}, 2e-7, kRateSum);
  CHECK_NEAR(v, 0.1, 1e-6, "moved by 6 x 1/60");
}
TEST(state_steer_towards_left_back_rate) {
  // Move < 0, turning < 0: the rate back.
  const double v = SteerCase({.target = -0.5, .steering = -0.2f}, 2e-7, kRateSum);
  CHECK_NEAR(v, -0.1, 1e-6, "moved by -6 x 1/60");
}
TEST(state_steer_towards_left_toward_rate) {
  // Move < 0, turning >= 0: the rate toward.
  const double v = SteerCase({.steering_input = 0.3f, .target = -0.5, .slip_term = -0.1f}, 2e-7,
                             kRateSum);
  CHECK_NEAR(v, 0.25, 1e-6, "moved by -3 x 1/60");
}
TEST(state_steer_towards_reaches_target) {
  // The move smaller than the rate: the target reached in the first step
  // of either form, then no move.
  const double v = SteerCase({.steering_input = 0.48f, .target = 0.5}, 0.0,
                             "the target reached in either form: its bits");
  CHECK_NEAR(v, 0.5, 1e-7, "at the target");
}
TEST(state_steer_towards_digital_left_right) {
  // The pad's digital steering: the left byte sets the target to -1, the
  // right byte to +1 (right wins when both); only the low byte counts.
  double v = SteerCase({.target = 0.0, .left = 1}, 2e-7, kRateSum);
  CHECK_NEAR(v, -0.05, 1e-6, "left: toward -1");
  v = SteerCase({.target = 0.0, .left = 1, .right = 1}, 2e-7, kRateSum);
  CHECK_NEAR(v, 0.05, 1e-6, "both: toward +1");
  v = SteerCase({.target = 0.0, .left = 0x100, .right = 0x200}, 0.0,
                "no byte set: the target 0.0 reached at once");
  CHECK_NEAR(v, 0.0, 0.0, "high bytes only: no digital target");
}
TEST(state_steer_towards_clamps_to_range) {
  // +280 outside [-1, 1] (as a snapshot or a larger input could leave it):
  // the move toward the target is limited, the result clamped. The old form
  // clamps once, the delta form's first step already clamps: the same.
  double v = SteerCase({.steering_input = 1.5f, .target = 1.0, .steering = -0.5f}, 0.0,
                       "clamped to 1.0 in either form");
  CHECK_NEAR(v, 1.0, 0.0, "clamped to 1.0");
  v = SteerCase({.steering_input = -1.5f, .target = -1.0, .steering = 0.5f}, 0.0,
                "clamped to -1.0 in either form");
  CHECK_NEAR(v, -1.0, 0.0, "clamped to -1.0");
}
TEST(state_steer_towards_fast_factor) {
  // Above 1.3 m/s the speed lowers the rate ((s + v - 1.3) / (s f3)); f3
  // from a slower rate byte.
  SteerCase({.target = 0.8, .speed = 25.0f, .f3 = 1.6}, 2e-7, kRateSum);
  SteerCase({.target = -0.8, .speed = -25.0f, .f3 = 0.7}, 2e-7, kRateSum);
}
TEST(state_steer_towards_heavy_load) {
  // The front load above the tire's knee (+28) and so high that the
  // record's g = +16 - +20 x is not positive (the floor 0.001 taken).
  Car probe = MakeCar();
  const double knee = cp::HCarDataFrontAxleOf(probe.cd)->tire_28;
  const double t16 = cp::HCarDataFrontAxleOf(probe.cd)->tire_16;
  const double t20 = cp::HCarDataFrontAxleOf(probe.cd)->tire_20;
  Note(std::format("front tire: knee {}, tire_16 {}, tire_20 {}", knee, t16, t20));
  // x = knee + (load - knee) x 0.2 past t16 / t20.
  const double x = t16 / t20 * 1.5;
  const float load = float(knee + (x - knee) / 0.2);
  SteerCase({.target = 0.4, .load = load}, 2e-7, kRateSum);
  // Just above the knee, g still positive.
  SteerCase({.target = 0.4, .load = float(knee * 1.1)}, 2e-7, kRateSum);
}
TEST(state_steer_towards_curve_branches) {
  // The curve's angle outside +-pi/2 (negated by CurveAngle), a negative
  // tangent (the value negated), and |tan| past the curve's limit (x stays
  // 3.0).
  SteerCase({.target = 0.4, .slip = 2.0f}, 2e-7, kRateSum);
  SteerCase({.target = 0.4, .slip = -2.0f}, 2e-7, kRateSum);
  SteerCase({.target = 0.4, .slip = -0.3f}, 2e-7, kRateSum);
  SteerCase({.target = 0.4, .slip = 1.4f, .load = 50.0f}, 2e-7, kRateSum);
}
TEST(state_steer_towards_tan_error_path) {
  // The front slip infinite: tan takes its _except1 path, SteerTowards
  // returns false and changes nothing (the caller runs the original).
  const double v = SteerCase({.steering_input = 0.2f,
                              .target = 0.5,
                              .slip = std::numeric_limits<float>::infinity()},
                             0.0, "nothing done in either form");
  CHECK_NEAR(v, 0.2, 1e-7, "+280 unchanged");
  Car car = SteerCar({.slip = std::numeric_limits<float>::infinity()});
  double f1 = 0.0;
  CHECK(!cp::VehicleSteerTowards(car.h, 0.5, FixedDt(), 1.0, 0, 0, &f1), "refused");
}
TEST(state_steer_record_curve_refuses_nan) {
  // SteerRecord::Curve's own refusal (unreachable from SteerTowards, which
  // tests the same angle first): a NaN angle.
  Car car = SteerCar({});
  double result = 1.0;
  CHECK(!cp::SteerRecordCurve(cp::HSteerOf(car.h), kNaN, &result), "NaN: refused");
  CHECK_NEAR(result, 1.0, 0.0, "result untouched");
  CHECK(cp::SteerRecordCurve(cp::HSteerOf(car.h), 0.0, &result), "0.0: tan's own answer");
}

}  // namespace
}  // namespace unit_tests
