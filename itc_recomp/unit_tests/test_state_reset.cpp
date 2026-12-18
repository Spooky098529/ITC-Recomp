// The vehicle state's set-up and copies (vehicle_state.cpp's Reset,
// SetUpGearing, Wheel::Copy and WheelRecord2::Copy). None of them is on the
// physics step's path (Reset and SetUpGearing run at set-up, the copies for
// the replay snapshots) and none reads dt: each case still runs them in both
// forms (once in the old, once a step in each split) and checks the same
// bits, which shows they hold no step state.

#include "unit_tests/fixtures_state.h"

#include <cmath>
#include <algorithm>
#include <cstring>
#include <vector>

namespace unit_tests {
namespace {

using namespace state;

TEST(state_reset_fields) {
  Car car = MakeCar();
  Settle(car, 0.5);
  SetForwardSpeed(car, 12.0f);
  SetGear(car, 3);
  double f1 = 0.0;
  CompareForms(car,
               {.step = [&](double) { cp::VehicleReset(car.vehicle, Frame() - 240, &f1); },
                .record =
                    [&](Recorder& r) {
                      const schema::VehicleData* h = car.h;
                      r.Add("f1", f1);
                      r.Add("dt", h->dt);
                      r.Add("inverse_dt", h->inverse_dt);
                      r.Add("substep_dt", h->substep_dt);
                      r.Add("substep_count", h->substep_count);
                      r.Add("automatic", h->automatic);
                      r.Add("gear", h->gear);
                      r.Add("speed", h->speed);
                      r.Add("ground_up_y", h->ground_up_y);
                      r.Add("body_matrix_m00", h->body_matrix_m00);
                      r.Add("matrix_3312_m00", h->matrix_3312_m00);
                      r.Add("matrix_3312_m01", cp::HAt(h->matrix_3312_m00, 4));
                      r.Add("wheels_by_load_3", h->wheels_by_load_3);
                      r.Add("engine_shake", h->engine_shake);
                      for (uint32_t w = 0; w < 4; w++) {
                        r.Add(std::format("w{}_quaternion_w", w), car.wheel(w)->quaternion_w);
                        r.Add(std::format("w{}_ground_normal_y", w), car.wheel(w)->ground_normal_y);
                        r.Add(std::format("w{}_travel", w), car.wheel(w)->travel);
                      }
                    },
                // Reset writes dt, 1/dt and substep_dt itself: the
                // comparison doesn't set or put them back.
                .set_step_fields = false},
               {{"", 0.0, "constants written: no dt, no state, the same bits"}});
  const Snapshot before = Take(car);
  cp::VehicleReset(car.vehicle, Frame() - 240, &f1);
  CHECK_EQ(car.h->substep_count, 10u, "10 substeps");
  CHECK_EQ(car.h->automatic, 1u, "the automatic byte set");
  CHECK_NEAR(car.h->dt, 1.0 / 60.0, 1e-8, "dt the fixed step");
  CHECK_NEAR(car.h->inverse_dt, 60.0, 0.0, "1 / dt");
  CHECK_NEAR(car.h->speed, 0.0, 0.0, "speed cleared");
  CHECK_NEAR(car.wheel(2)->ground_normal_y, 1.0, 0.0, "the wheels' normals up");
  CHECK_NEAR(car.h->matrix_3312_m00, 1.0, 0.0, "+3312 the identity");
  // The reset cleared the car data's address: the car put back for
  // EndTest's teardown.
  Restore(car, before);
}

// SetUpGearing: the driven wheels' radius and the axle's inertia by the
// drive type (front, rear, the mean of both), +2328, the gear values, the
// shift-up speeds (+2632 on: for each gear the speed where the next gear's
// torque x 0.9 passes this one's, or where this one reaches 0.95 of the rev
// limit, or none by 130 m/s), and the torque peak's rpm.
void GearingCase(const CarSpec& spec, uint32_t slot) {
  Car car = MakeCar(spec, slot);
  CompareForms(car,
               {.step = [&](double) { cp::VehicleSetUpGearing(car.vehicle, Frame()); },
                .record =
                    [&](Recorder& r) {
                      const schema::VehicleData* h = car.h;
                      r.Add("driven_wheel_radius", h->driven_wheel_radius);
                      r.Add("axle_radius", h->axle_radius);
                      r.Add("unknown_2328", h->unknown_2328);
                      r.Add("unknown_2292", h->unknown_2292);
                      r.Add("unknown_2296", h->unknown_2296);
                      r.Add("unknown_2300", h->unknown_2300);
                      r.Add("total_ratio", h->total_ratio);
                      for (uint32_t i = 0; i < 8; i++) {
                        r.Add(std::format("shift_up_{}", i), cp::HAt(h->shift_up_speeds_0, 4 * i));
                      }
                    }},
               {{"", 0.0, "set-up from the car data: no dt, the same bits"}});
}

TEST(state_set_up_gearing_drive_types) {
  GearingCase({.drive_type = 0}, 1);
  GearingCase({.drive_type = 1}, 2);
  GearingCase({.drive_type = 2, .front_torque_share = 0.4f}, 3);
}
TEST(state_set_up_gearing_shift_point_kinds) {
  // Close ratios: the next gear's torque passes (here < there). Wide ones:
  // the rev limit first. Tiny ones: neither by 130 m/s (no shift point
  // stored past the zeros).
  GearingCase({.gear_ratios = {3.3f, 3.0f, 2.8f, 2.6f}}, 1);
  GearingCase({.gear_ratios = {3.3f, 4.0f, 1.0f, 0.3f}}, 2);
  GearingCase({.gear_ratios = {3.3f, 0.02f, 0.01f}}, 3);
  GearingCase({.gearbox = Gearbox::kCvt, .gear_ratios = {3.3f, 2.0f}}, 4);
}
TEST(state_set_up_gearing_torque_falls_off) {
  // A torque curve falling steeply past its middle, with close ratios: the
  // next gear's torque x 0.9 passes this one's before the rev limit.
  std::vector<float> curve(32, 0.05f);
  for (uint32_t i = 0; i < 32; i++) {
    curve[i] = i <= 12 ? 1.0f : std::max(0.05f, 1.0f - 0.2f * float(i - 12));
  }
  GearingCase({.gear_ratios = {3.3f, 3.0f, 2.7f, 2.4f}, .torque_curve = curve}, 1);
}

// Wheel::Copy and WheelRecord2::Copy (the replay snapshots' copies): the
// record's words (and bytes) copied.
TEST(state_wheel_copies) {
  Car car = MakeCar();
  Settle(car, 0.5);
  SetForwardSpeed(car, 7.0f);
  MatchWheelSpins(car);
  car.wheel(0)->travel = 0.0123f;
  car.wheel(0)->on_ground = 1;
  car.wheel(0)->unknown_16 = 1;
  car.wheel(0)->slip_speed = 3.5f;
  car.wheel(0)->reaction_torque = -12.0f;
  car.wheel(1)->on_ground = 0;
  const uint32_t w0 = car.vehicle + 416, w1 = car.vehicle + 416 + 368, w3 = car.vehicle + 416 + 3 * 368;
  CompareForms(car,
               {.step = [&](double) { cp::WheelCopy(w1, w0); },
                .record =
                    [&](Recorder& r) {
                      r.Add("travel", car.wheel(1)->travel);
                      r.Add("on_ground", car.wheel(1)->on_ground);
                      r.Add("spin", car.wheel(1)->spin);
                      r.Add("quaternion_y", car.wheel(1)->quaternion_y);
                      r.Add("slip_speed", car.wheel(1)->slip_speed);
                      r.Add("reaction_torque", car.wheel(1)->reaction_torque);
                    }},
               {{"", 0.0, "a copy: the same bits"}});
  cp::WheelCopy(w1, w0);
  const auto* a = reinterpret_cast<const uint8_t*>(car.wheel(0));
  const auto* b = reinterpret_cast<const uint8_t*>(car.wheel(1));
  // The copied ranges (+0 to +360, the 36 bytes of +100 to +111 and +40 to
  // +47 left out by the original, which copies by field).
  CHECK(std::memcmp(a, b, 40) == 0, "+0 to +40 copied");
  CHECK(std::memcmp(a + 48, b + 48, 52) == 0, "+48 to +100 copied");
  CHECK(std::memcmp(a + 112, b + 112, 248) == 0, "+112 to +360 copied");
  cp::WheelRecord2Copy(w3, w0);
  const auto* d = reinterpret_cast<const uint8_t*>(car.wheel(3));
  CHECK(std::memcmp(a, d, 120) == 0, "WheelRecord2::Copy's 120 bytes copied");
}

}  // namespace
}  // namespace unit_tests
