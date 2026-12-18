// Vehicle::UpdateTireGrip, Vehicle::UpdateTorqueSplit (with
// Vehicle::AxleTableShare), Vehicle::UpdateTireForces, Vehicle::UpdateTireWear
// and Vehicle::UpdateWheelAxes (vehicle_update.cpp): every branch from a
// set-up the case writes, the old form (one 1/60 s step) against delta
// time's (the same 1/60 s cut shorter, each step in a DeltaStepScope).
//
// Grip, the torque split, the tire forces and the wheel axes have no dt and
// keep no state of their own: from the same inputs each step gives the same
// bits, so the forms agree exactly (the tire forces' low-speed floor is
// 0.0006 / the substep with the fixed 1/600 s substep, and the 1/600 s
// constant with delta time's: the same number). The tire wear builds by dt.

#include "unit_tests/fixtures_update.h"

#include <format>
#include <limits>

namespace unit_tests {
namespace {

using namespace update;

// --- UpdateTireGrip ---

void CompareGrip(Car& car, const char* file = __builtin_FILE(), int line = __builtin_LINE()) {
  CompareForms(
      car,
      {
          .step = [&](double) { car_physics::VehicleUpdateTireGrip(car.h); },
          .record =
              [&](Recorder& r) {
                for (uint32_t w = 0; w < 4; w++) {
                  r.Add(std::format("grip{}", w), car.wheel(w)->grip);
                  r.Add(std::format("limit{}", w), car.wheel(w)->force_limit);
                }
              },
      },
      {{"grip", 0.0, "no dt, no state: the same bits"}, {"limit", 0.0, "no dt, no state"}},
      StandardSplits(), file, line);
}

// Wheel 0 off the ground (grip and limit 0); wheel 1 loaded past the rated
// load (the ratio clamped to 0.3); wheel 2 pulled (a negative load past the
// rated: clamped to -0.3); wheel 3 between.
TEST(vupdate_tire_grip_ratio_clamps) {
  Car car = MakeCar();
  Settle(car, 0.5);
  car.wheel(0)->on_ground = 0;
  car.wheel(1)->load = 20000.0f;
  car.wheel(2)->load = -20000.0f;
  car.wheel(3)->load = 2500.0f;
  CompareGrip(car);
}

// A camber past 1.57 rad (the loss past 1): the grip below 0, clamped to 0.
TEST(vupdate_tire_grip_negative_clamped) {
  Car car = MakeCar();
  Settle(car, 0.5);
  for (uint32_t w = 0; w < 4; w++) {
    car.wheel(w)->camber = w < 2 ? 3.0f : 0.2f;
  }
  CompareGrip(car);
}

// --- UpdateTorqueSplit ---

struct SplitSetUp {
  uint32_t mode = 2;          // the vehicle's +2240 drive type
  float front_share = 0.4f;   // car data +180
  int32_t gear = 2;
  float spins[4] = {10.0f, 10.0f, 10.0f, 10.0f};
  float loads[4] = {3000.0f, 3000.0f, 3000.0f, 3000.0f};
  float u80 = 0.0f;  // +80 (AxleTableShare's f1)
};

void CompareSplit(Car& car, const SplitSetUp& s, const char* file = __builtin_FILE(),
                  int line = __builtin_LINE()) {
  car.h->drive_type = s.mode;
  car.cd->front_torque_share = s.front_share;
  car.h->gear = s.gear;
  car.h->unknown_80 = s.u80;
  for (uint32_t w = 0; w < 4; w++) {
    car.wheel(w)->spin = s.spins[w];
    car.wheel(w)->load = s.loads[w];
  }
  CompareForms(
      car,
      {
          .step =
              [&](double) {
                CHECK(car_physics::VehicleUpdateTorqueSplit(car.h, Frame()), "native path");
              },
          .record =
              [&](Recorder& r) {
                r.Add("front", car.front_axle()->torque_share);
                r.Add("rear", car.rear_axle()->torque_share);
              },
      },
      {{"front", 0.0, "no dt, no state: the same bits"}, {"rear", 0.0, "no dt, no state"}},
      StandardSplits(), file, line);
}

// No split (front share 0 or 1): the shares written, returned early.
TEST(vupdate_torque_split_none) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareSplit(car, {.front_share = 0.0f});
  CompareSplit(car, {.front_share = 1.0f});
}

// All-wheel (mode 2) in a forward gear: the front share moved by the axle
// table's share of the spin difference. Small (no clamps, the table's
// interpolation: x below 1); large (front past 0.5, rear below: both
// clamped; x past 1: the table's last entry, index 15).
TEST(vupdate_torque_split_mode2_forward) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareSplit(car, {.front_share = 0.3f, .spins = {10.0f, 10.0f, 10.2f, 10.2f}, .u80 = 5.0f});
  CompareSplit(car, {.front_share = 0.4f, .spins = {10.0f, 10.0f, 60.0f, 60.0f}, .u80 = 1e6f});
}

// All-wheel not in a forward gear (neutral): the car data's shares.
TEST(vupdate_torque_split_mode2_neutral) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareSplit(car, {.front_share = 0.4f, .gear = 0});
}

// Mode 3 (by load): the front's load share's complement kept to the car
// data's share .. 0.5: the front loaded (below the least: the least), the
// rear (past 0.5: 0.5), between; no load (both 1.0); no front load with
// rear load (the first test's second half false); the loads summing to 0.
TEST(vupdate_torque_split_mode3_by_load) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareSplit(car, {.mode = 3, .front_share = 0.3f, .loads = {5000.0f, 5000.0f, 1000.0f, 1000.0f}});
  CompareSplit(car, {.mode = 3, .front_share = 0.3f, .loads = {1000.0f, 1000.0f, 5000.0f, 5000.0f}});
  CompareSplit(car, {.mode = 3, .front_share = 0.3f, .loads = {3000.0f, 3000.0f, 2000.0f, 2000.0f}});
  CompareSplit(car, {.mode = 3, .front_share = 0.3f, .loads = {0.0f, 0.0f, 0.0f, 0.0f}});
  CompareSplit(car, {.mode = 3, .front_share = 0.3f, .loads = {0.0f, 0.0f, 2000.0f, 2000.0f}});
  CompareSplit(car, {.mode = 3, .front_share = 0.3f, .loads = {500.0f, 500.0f, -500.0f, -500.0f}});
}

// Modes 4 and 5 (the rear's load share, at most 0.5) in a forward gear: past
// 0.5 clamped, below kept, no load (0.5); not in a forward gear: the car
// data's share.
TEST(vupdate_torque_split_mode4_mode5) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareSplit(car, {.mode = 4, .front_share = 0.3f, .loads = {1000.0f, 1000.0f, 5000.0f, 5000.0f}});
  CompareSplit(car, {.mode = 4, .front_share = 0.3f, .loads = {5000.0f, 5000.0f, 1000.0f, 1000.0f}});
  CompareSplit(car, {.mode = 5, .front_share = 0.3f, .loads = {0.0f, 0.0f, 0.0f, 0.0f}});
  CompareSplit(car, {.mode = 5, .front_share = 0.3f, .gear = -1});
}

// Other modes with a split (1 and 6): nothing past the shares written.
TEST(vupdate_torque_split_other_modes) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareSplit(car, {.mode = 1, .front_share = 0.3f});
  CompareSplit(car, {.mode = 6, .front_share = 0.3f});
}

// --- UpdateTireForces ---

void CompareTireForces(Car& car, const char* file = __builtin_FILE(), int line = __builtin_LINE()) {
  CompareForms(
      car,
      {
          .step =
              [&](double) { car_physics::VehicleUpdateTireForces(car.h, Frame() - 272); },
          .record =
              [&](Recorder& r) {
                r.Add("inertia.front", car.front_axle()->inertia);
                r.Add("inertia.rear", car.rear_axle()->inertia);
                for (uint32_t w = 0; w < 4; w++) {
                  const schema::VehicleWheelData* hw = car.wheel(w);
                  r.Add(std::format("w{}.slip_speed", w), hw->slip_speed);
                  r.Add(std::format("w{}.slip_long", w), hw->slip_long);
                  r.Add(std::format("w{}.slip_side", w), hw->slip_side);
                  r.Add(std::format("w{}.slip_angle", w), hw->slip_angle);
                  r.Add(std::format("w{}.long", w), hw->longitudinal_force);
                  r.Add(std::format("w{}.lat", w), hw->lateral_force);
                  r.Add(std::format("w{}.long2", w), hw->longitudinal_force_2);
                }
              },
      },
      {{"inertia", 0.0, "no dt, no state: the same bits"},
       {"w", 0.0, "no dt, no state; the low-speed floor 0.36 m/s either way"}},
      StandardSplits(), file, line);
}

// At rest (no spin, no velocity): every wheel's slip 0, the zero arm. The
// drive types' inertias: front (0), rear (1), all-wheel (2), with the clutch
// half out.
TEST(vupdate_tire_forces_at_rest_drive_types) {
  for (uint32_t mode : {0u, 1u, 2u}) {
    Car car = MakeCar();
    Settle(car, 0.5);
    SetVelocity(car, 0.0f, 0.0f, 0.0f);
    SetAngularVelocity(car, 0.0f, 0.0f, 0.0f);
    car.h->drive_type = mode;
    car.h->clutch = 0.5f;
    car.h->unknown_2320 = 0.3f;
    car.front_axle()->torque_share = 0.4f;
    car.rear_axle()->torque_share = 0.6f;
    for (uint32_t w = 0; w < 4; w++) {
      car.wheel(w)->spin = 0.0f;
    }
    CompareTireForces(car);
  }
}

// Rolling at 20 m/s with the wheels matched: a little slip (below the
// 0.36 m/s floor: raised to it), the speed above it; the forces not
// normalized (their length below 1).
TEST(vupdate_tire_forces_rolling) {
  Car car = MakeCar();
  Settle(car, 0.5);
  SetForwardSpeed(car, 20.0f);
  MatchWheelSpins(car);
  car_physics::VehicleUpdateWheelAxes(car.h, Frame() - 256);
  CompareTireForces(car);
}

// Creeping (0.1 m/s, wheels still): both the slip and the speed below the
// floor (raised to it).
TEST(vupdate_tire_forces_creeping) {
  Car car = MakeCar();
  Settle(car, 0.5);
  SetForwardSpeed(car, 0.1f);
  for (uint32_t w = 0; w < 4; w++) {
    car.wheel(w)->spin = 0.0f;
  }
  car_physics::VehicleUpdateWheelAxes(car.h, Frame() - 256);
  CompareTireForces(car);
}

// Rolling backward with the wheels spinning forward (the slip along past
// 1: clamped; the ground's along below 0: the slip negated), and forward
// with them spinning backward (below -1).
TEST(vupdate_tire_forces_spin_against_motion) {
  Car car = MakeCar();
  Settle(car, 0.5);
  SetForwardSpeed(car, -15.0f);
  for (uint32_t w = 0; w < 4; w++) {
    car.wheel(w)->spin = 15.0f / 0.31f;
  }
  car_physics::VehicleUpdateWheelAxes(car.h, Frame() - 256);
  CompareTireForces(car);
  SetForwardSpeed(car, 15.0f);
  for (uint32_t w = 0; w < 4; w++) {
    car.wheel(w)->spin = -15.0f / 0.31f;
  }
  car_physics::VehicleUpdateWheelAxes(car.h, Frame() - 256);
  CompareTireForces(car);
}

// Sliding sideways and forward with the wheels locked: both slips large,
// the forces' length past 1 (normalized).
TEST(vupdate_tire_forces_sliding_normalized) {
  Car car = MakeCar();
  Settle(car, 0.5);
  SetVelocity(car, 12.0f, 0.0f, 12.0f);
  car_physics::VehicleRefreshFromBody(car.h, Frame());
  for (uint32_t w = 0; w < 4; w++) {
    car.wheel(w)->spin = 0.0f;
  }
  car_physics::VehicleUpdateWheelAxes(car.h, Frame() - 256);
  CompareTireForces(car);
}

// A NaN spin (a broken input, no real path gives one): the slip and the
// forces NaN, and the normalization's "not past 1" test true for the NaN
// (the original's ble). With the image's magic formula coefficients (their
// peaks 0.99999994 and 0.995) the forces' length is below 1 for any real
// slip, so this is the only way to the normalization. Two NaNs match.
TEST(vupdate_tire_forces_nan_spin_normalizes) {
  Car car = MakeCar();
  Settle(car, 0.5);
  SetForwardSpeed(car, 10.0f);
  MatchWheelSpins(car);
  car.wheel(1)->spin = std::numeric_limits<float>::quiet_NaN();
  car_physics::VehicleUpdateWheelAxes(car.h, Frame() - 256);
  CompareTireForces(car);
}

// --- UpdateTireWear ---

struct WearSetUp {
  uint32_t mode = 1;            // +2620 (0: no wear)
  float wear[4] = {0.1f, 0.2f, 0.3f, 0.4f};
  float slip_speed = 10.0f;     // every wheel's +356
  float mix = 0.3f;             // +2628
  uint8_t u2625 = 0;            // no loss
  uint8_t u2383 = 0;            // the brake's x 1.25
  float brake = 0.0f;
};

void CompareWear(Car& car, const WearSetUp& s, double wear_tol = 1e-7,
                 const char* why = "linear in dt (cap scaled too): float sums",
                 const char* file = __builtin_FILE(), int line = __builtin_LINE()) {
  car.h->tire_wear_mode = s.mode;
  car.h->unknown_2628 = s.mix;
  car.h->unknown_2625 = s.u2625;
  car.h->unknown_2383 = s.u2383;
  car.h->brake = s.brake;
  for (uint32_t w = 0; w < 4; w++) {
    car.wheel(w)->tire_wear = s.wear[w];
    car.wheel(w)->slip_speed = s.slip_speed;
  }
  CompareForms(
      car,
      {
          .step = [&](double) { car_physics::VehicleUpdateTireWear(car.h, Frame() - 112); },
          .record =
              [&](Recorder& r) {
                for (uint32_t w = 0; w < 4; w++) {
                  r.Add(std::format("wear{}", w), car.wheel(w)->tire_wear);
                }
                r.Add("grip.front", car.front_axle()->grip);
                r.Add("grip.rear", car.rear_axle()->grip);
              },
      },
      {{"wear", wear_tol, why},
       {"grip", 1e-6, "from the wear (its square squared): follows the wear", 1e-5}},
      StandardSplits(), file, line);
}

// No wear (mode 0): every wheel's wear 0, the grips from it.
TEST(vupdate_tire_wear_off) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareWear(car, {.mode = 0});
}

// Wearing: mode 1 (x 0.15625), mode 2 (x 0.3125), mode 3 (no factor); the
// four shares' mean added to every wheel; the brake's x 1.25 with +2383 set
// and the brake past 1, not with the brake at 1; no loss with +2625 set.
TEST(vupdate_tire_wear_modes_and_grip) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareWear(car, {.mode = 1});
  CompareWear(car, {.mode = 2});
  CompareWear(car, {.mode = 3, .u2383 = 1, .brake = 1.5f});
  CompareWear(car, {.mode = 3, .u2625 = 1, .u2383 = 1, .brake = 1.0f});
}

// A step's wear past the cap (0.05 a 1/60 s step, delta: its share) and
// below 0 (a negative slip speed): clamped.
TEST(vupdate_tire_wear_clamps) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareWear(car, {.mode = 3, .slip_speed = 10000.0f});
  CompareWear(car, {.mode = 3, .slip_speed = -10.0f});
}

// A worn-out wheel (1.0: skipped, its share 0; then clamped back to 1 when
// the mean is added); the others wear on.
TEST(vupdate_tire_wear_worn_out_wheel) {
  Car car = MakeCar();
  Settle(car, 0.5);
  CompareWear(car, {.mode = 3, .wear = {1.0f, 0.2f, 0.3f, 0.4f}});
}

// --- UpdateWheelAxes ---

// The toes from the travel's angles and +16 (the force integral), the axes
// turned by the steering (front) and not (rear), the contact speeds on a
// moving, turning car, the cambers and quaternions (wheels 0 and 2: atan2
// of +24, 1 and 3: of -+24). No dt, no state.
TEST(vupdate_wheel_axes) {
  Car car = MakeCar();
  Settle(car, 0.5);
  SetForwardSpeed(car, 15.0f);
  SetAngularVelocity(car, 0.1f, 0.3f, -0.05f);
  car_physics::VehicleRefreshFromBody(car.h, Frame());
  car.h->front_left_angle = 0.2f;
  car.h->front_right_angle = 0.17f;
  car.h->steering = 0.18f;
  for (uint32_t w = 0; w < 4; w++) {
    car.wheel(w)->travel = 0.02f * float(w + 1);
    car.wheel(w)->force_integral_2 = 1000.0f * float(w + 1);
  }
  for (schema::CarDataAxleData* axle :
       {cp::HCarDataFrontAxleOf(car.cd), cp::HCarDataRearAxleOf(car.cd)}) {
    axle->angles_z = 0.01f;     // the toe
    axle->unknown_48 = 0.3f;    // the camber's change with travel
    axle->angles_y = 0.02f;
  }
  CompareForms(
      car,
      {
          .step = [&](double) { car_physics::VehicleUpdateWheelAxes(car.h, Frame() - 256); },
          .record =
              [&](Recorder& r) {
                for (uint32_t w = 0; w < 4; w++) {
                  const schema::VehicleWheelData* hw = car.wheel(w);
                  const std::string n = std::format("w{}.", w);
                  r.Add(n + "toe", hw->toe);
                  r.Add(n + "camber", hw->camber);
                  r.Add(n + "forward_speed", hw->forward_speed);
                  r.Add(n + "side_speed", hw->side_speed);
                  AddVector(r, n + "forward_axis", cp::HVec(hw->forward_axis_x));
                  AddVector(r, n + "side_axis", cp::HVec(hw->side_axis_x));
                  AddVector(r, n + "contact_velocity", cp::HVec(hw->contact_velocity_x));
                  const vl::Vector q = cp::HVec(hw->quaternion_x);
                  AddVector(r, n + "quaternion", q);
                  r.Add(n + "quaternion.w", q.w);
                }
                AddVector(r, "rear_forward", cp::HVec(car.rear_axle()->forward_axis_x));
                AddVector(r, "rear_side", cp::HVec(car.rear_axle()->side_axis_x));
              },
      },
      {{"w", 0.0, "no dt, no state: the same bits"}, {"rear", 0.0, "copies of the vehicle's axes"}});
  // forward_speed_previous (+324) is the step before's forward speed: a
  // history field, a shorter step ago with delta time's step (not compared).
}

}  // namespace
}  // namespace unit_tests
