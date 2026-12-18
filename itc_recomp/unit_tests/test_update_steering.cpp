// Vehicle::TractionControl and Vehicle::UpdateSteering (vehicle_update.cpp):
// each branch reached from a set-up the case writes, the old form (one 1/60 s
// step, DeltaStep() false) against delta time's (the same 1/60 s cut into
// shorter steps, each in a DeltaStepScope).
//
// TractionControl's counter moves 1 a 1/60 s step (old: an integer, +1 or
// -1 kept to 0 .. 30); delta time's moves the step's share of 1 as a float
// (DeltaStepState::traction), the field its whole part. Over a whole 1/60 s
// the two land on the same count when the shares add up to 1 in float.
// The throttle it cuts is set again before each step (ApplyInput writes it
// each step in the game).

#include "unit_tests/fixtures_update.h"

#include <cmath>
#include <limits>

namespace unit_tests {
namespace {

using namespace update;

// --- TractionControl ---

struct TractionSetUp {
  float throttle = 0.8f;
  float limit = 0.2f;
  uint32_t counter = 10;
  // The rear pair's and the front pair's slip and spin.
  float rear_slip = 0.5f, rear_spin = 70.0f;
  float front_slip = 0.0f, front_spin = 0.0f;
  float front_share = 0.0f;  // car data +180 (< 0.5: the rear pair is read)
};

void SetUpTraction(Car& car, const TractionSetUp& s) {
  car.h->traction_limit = s.limit;
  car.h->traction_counter = s.counter;
  car.h->traction_active = 0;
  car.cd->front_torque_share = s.front_share;
  for (uint32_t w = 0; w < 4; w++) {
    car.wheel(w)->slip_long = w < 2 ? s.front_slip : s.rear_slip;
    car.wheel(w)->spin = w < 2 ? s.front_spin : s.rear_spin;
  }
}

Comparison CompareTraction(Car& car, float throttle, const char* file = __builtin_FILE(),
                           int line = __builtin_LINE()) {
  return CompareForms(
      car,
      {
          .step =
              [&](double) {
                car.h->throttle = throttle;
                car_physics::VehicleTractionControl(car.h, Frame());
              },
          .record =
              [&](Recorder& r) {
                r.Add("counter", car.h->traction_counter);
                r.Add("throttle", car.h->throttle);
                r.Add("active", car.h->traction_active);
              },
      },
      {
          {"counter", 0.0,
           "whole 1/60 s: the shares add to 1 (float), the field its whole part"},
          {"throttle", 1e-7, "the same count; float rounding of the cut", 1e-6},
          {"active", 0.0, "set whenever the cut changes the throttle"},
      },
      StandardSplits(), file, line);
}

// Rising (the rear pair slips past the limit and spins past 30 x 2), below
// the cap: old 10 -> 11 (11 > 30 false), delta 10 + the shares (min not
// taken). The counter's first delta step takes it from the field (no state
// yet: the resync), the next ones keep the float.
TEST(vupdate_traction_rising_rear_pair) {
  Car car = MakeCar();
  Settle(car, 0.5);
  SetUpTraction(car, {});
  CompareTraction(car, 0.8f);
}

// The front pair read (front share 0.7 >= 0.5): its slip below the limit
// (falling) while the rear's would rise: old 10 -> 9 (not below 0), delta
// max(10 - the shares, 0) not taken.
TEST(vupdate_traction_falling_front_pair) {
  Car car = MakeCar();
  Settle(car, 0.5);
  SetUpTraction(car, {.front_slip = 0.05f, .front_spin = 70.0f, .front_share = 0.7f});
  CompareTraction(car, 0.8f);
}

// Rising past the slip limit but the pair's spin at most 30 x 2 rad/s:
// falling (the &&'s second test false).
TEST(vupdate_traction_slip_without_spin_falls) {
  Car car = MakeCar();
  Settle(car, 0.5);
  SetUpTraction(car, {.rear_spin = 20.0f});
  CompareTraction(car, 0.8f);
}

// At the cap and rising: old 31 > 30 sets 30, delta min(30 + s, 30). The cut
// 1 - 30 x 0.033333335 is just below 0: the scale's < 0 arm (throttle 0,
// active set).
TEST(vupdate_traction_rising_at_cap) {
  Car car = MakeCar();
  Settle(car, 0.5);
  SetUpTraction(car, {.counter = 30});
  CompareTraction(car, 0.8f);
  car.h->throttle = 0.8f;
  car_physics::VehicleTractionControl(car.h, Frame());
  CHECK_EQ_BITS(car.h->throttle, 0.0f, "the full count cuts the throttle to 0");
  CHECK_EQ(car.h->traction_active, 1u, "the cut flagged");
}

// At 0 and falling: old -1 < 0 sets 0, delta max(0 - s, 0). Nothing cut:
// active stays clear (throttle == cut).
TEST(vupdate_traction_falling_at_floor) {
  Car car = MakeCar();
  Settle(car, 0.5);
  SetUpTraction(car, {.counter = 0, .rear_slip = 0.0f});
  CompareTraction(car, 0.8f);
  car.h->throttle = 0.8f;
  car_physics::VehicleTractionControl(car.h, Frame());
  CHECK_EQ(car.h->traction_active, 0u, "no cut, not flagged");
}

// The old form alone: a counter that wrapped (0xFFFFFFFE rising gives -1,
// whose float is below the threshold), so the scale's > 1 arm (1 + 1/30)
// keeps the throttle whole. Delta time's counter is kept to 0 .. 30, so this
// arm is the old form's only (no comparison).
TEST(vupdate_traction_old_wrapped_counter_scale_above_one) {
  Car car = MakeCar();
  Settle(car, 0.5);
  SetUpTraction(car, {.counter = 0xFFFFFFFEu});
  car.h->throttle = 0.6f;
  car_physics::VehicleTractionControl(car.h, Frame());
  CHECK_EQ(car.h->traction_counter, 0xFFFFFFFFu, "the count wrapped to -1");
  CHECK_EQ_BITS(car.h->throttle, 0.6f, "scale clamped to 1: the throttle kept");
  CHECK_EQ(car.h->traction_active, 0u, "not flagged");
}

// --- UpdateSteering ---

struct SteeringSetUp {
  float speed = 0.0f;           // the vehicle's +2196 (|v|)
  float input = 0.3f;           // steering_input
  uint8_t speed_sensitive = 1;  // +2384
  float slip_term = 0.0f;       // +92 (the counter-steer's term)
  float yaw = 0.0f;             // the body's angular velocity about its y
  float smoothed = 0.0f;
  float ground_velocity_x = 0.0f;  // +384 (unknown_3116's)
};

void SetUpSteering(Car& car, const SteeringSetUp& s) {
  SetAngularVelocity(car, 0.0f, s.yaw, 0.0f);
  car.h->speed = s.speed;
  car.h->steering_input = s.input;
  car.h->speed_sensitive_steering = s.speed_sensitive;
  car.h->slip_term = s.slip_term;
  car.h->steering_smoothed = s.smoothed;
  car.h->ground_velocity_x = s.ground_velocity_x;
}

void CompareSteering(Car& car, bool expect_native = true, const char* file = __builtin_FILE(),
                     int line = __builtin_LINE()) {
  CompareForms(
      car,
      {
          .step =
              [&, expect_native](double) {
                const bool native = car_physics::VehicleUpdateSteering(car.h, Frame() - 160);
                CHECK(native == expect_native, "UpdateSteering's native path (or tan's refusal)");
              },
          .record =
              [&](Recorder& r) {
                r.Add("steering", car.h->steering);
                r.Add("angle.right", car.h->front_right_angle);
                r.Add("angle.left", car.h->front_left_angle);
                r.Add("limit.left", car.h->steering_limit_left);
                r.Add("limit.right", car.h->steering_limit_right);
                r.Add("smoothed", car.h->steering_smoothed);
                r.Add("u3116", car.h->unknown_3116);
              },
      },
      {
          {"steering", 0.0, "the input x the limit: no state, the same bits"},
          {"angle", 0.0, "from the steering alone (Ackermann's tan and atan)"},
          {"limit", 0.0, "from the speed and the yaw: no state"},
          // pow(0.5, s) over shares summing to 1 keeps 0.5 overall exactly;
          // each step's float store rounds.
          {"smoothed", 1e-7, "half kept a 1/60 s step either way; float rounding", 1e-6},
          {"u3116", 0.0, "+384 / the wheelbase x the steering: no state"},
      },
      StandardSplits(), file, line);
  // steering_previous (+3096) is the step before's steering: a history
  // field, a shorter step ago with delta time's step (not compared).
}

// Speed-sensitive (+2384 1) at 20 m/s: the limit k / (k + over) x full, not
// clamped; no yaw (the counter-steer between the limits); a positive input
// (steer = input x left, negative: the right wheel's angle the steer).
TEST(vupdate_steering_speed_sensitive_positive_input) {
  Car car = MakeCar();
  Settle(car, 0.5);
  SetUpSteering(car, {.speed = 20.0f, .input = 0.3f, .smoothed = 0.1f, .ground_velocity_x = 20.0f});
  CompareSteering(car);
}

// Not speed-sensitive, at rest (over < 0.0 -> 0.0), a negative input (steer =
// -(input x right): the left wheel's angle the steer).
TEST(vupdate_steering_full_limit_negative_input) {
  Car car = MakeCar();
  Settle(car, 0.5);
  SetUpSteering(car, {.speed = 0.5f, .input = -0.6f, .speed_sensitive = 0, .smoothed = -0.2f});
  CompareSteering(car);
}

// The limit below 0 (a negative +328: k / (k + over) < 0 -> 0): no steer,
// so the inner wheel's tan is skipped (steer == 0).
TEST(vupdate_steering_negative_limit_clamped_to_zero) {
  Car car = MakeCar();
  Settle(car, 0.5);
  car.cd->steering_328 = -5.0f;
  SetUpSteering(car, {.speed = 10.0f, .input = 0.5f, .smoothed = 0.3f});
  CompareSteering(car);
}

// The limit above the full angle (k + over negative and small: > full ->
// full).
TEST(vupdate_steering_limit_above_full_clamped) {
  Car car = MakeCar();
  Settle(car, 0.5);
  car.cd->steering_328 = -5.0f;
  SetUpSteering(car, {.speed = 5.0f, .input = 0.5f});
  CompareSteering(car);
}

// The counter-steer past the left limit (slip term -2 rad): left = the
// counter, then the floor (-full); and between the floor (-0.3 against a
// smaller limit at speed).
TEST(vupdate_steering_counter_steer_left) {
  Car car = MakeCar();
  Settle(car, 0.5);
  SetUpSteering(car, {.speed = 30.0f, .input = 0.4f, .slip_term = -2.0f});
  CompareSteering(car);
  SetUpSteering(car, {.speed = 30.0f, .input = 0.4f, .slip_term = -0.3f});
  CompareSteering(car);
}

// The counter-steer past the right limit: right = the counter, then full
// (2 rad); and below full (0.3). The yaw rate takes part (counter = slip
// term - yaw).
TEST(vupdate_steering_counter_steer_right) {
  Car car = MakeCar();
  Settle(car, 0.5);
  SetUpSteering(car, {.speed = 30.0f, .input = -0.4f, .slip_term = 2.0f});
  CompareSteering(car);
  SetUpSteering(car, {.speed = 30.0f, .input = -0.4f, .slip_term = 0.5f, .yaw = 0.2f});
  CompareSteering(car);
}

// An input past 1 either way: the steering past the full angle, the
// smoothing's clamp to -full (input 2: steer -2 x left... below -full) and to
// +full (input -2).
TEST(vupdate_steering_input_past_full_clamps_smoothing) {
  Car car = MakeCar();
  Settle(car, 0.5);
  SetUpSteering(car, {.speed = 0.5f, .input = 2.0f, .speed_sensitive = 0});
  CompareSteering(car);
  SetUpSteering(car, {.speed = 0.5f, .input = -2.0f, .speed_sensitive = 0});
  CompareSteering(car);
}

// A full angle near 90 degrees (1.4 rad after the units): the wheelbase over
// tan less the track not above 0, so the inner wheel's angle is pi/2.
TEST(vupdate_steering_inner_angle_span_not_positive) {
  Car car = MakeCar();
  Settle(car, 0.5);
  car.cd->max_steering_angle = 1.4f;
  SetUpSteering(car, {.speed = 0.5f, .input = 1.0f, .speed_sensitive = 0});
  CompareSteering(car);
  SetUpSteering(car, {.speed = 0.5f, .input = -1.0f, .speed_sensitive = 0});
  CompareSteering(car);
}

// Tan's error path: a NaN input (and one too large for tan) gives a NaN or
// huge steer; c_runtime::Tan refuses and UpdateSteering returns false
// before writing anything (VehiclePhysicsStep calls the lifted original
// then). Every field as it was, either way.
TEST(vupdate_steering_tan_refuses) {
  Car car = MakeCar();
  Settle(car, 0.5);
  SetUpSteering(car, {.speed = 0.5f, .input = std::numeric_limits<float>::quiet_NaN(),
                      .speed_sensitive = 0, .smoothed = 0.25f});
  CompareSteering(car, false);
  SetUpSteering(car, {.speed = 0.5f, .input = 1e30f, .speed_sensitive = 0, .smoothed = 0.25f});
  CompareSteering(car, false);
}

}  // namespace
}  // namespace unit_tests
