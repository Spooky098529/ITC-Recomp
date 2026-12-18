// The fixtures' own checks: the default car settles on the flat ground,
// drives and turns, and a snapshot puts it back bit for bit. If these fail,
// the other cases' results mean nothing.

#include "unit_tests/environment.h"
#include "unit_tests/fixtures.h"
#include "unit_tests/framework.h"

#include "car_physics/host_body.h"

#include <cmath>
#include <cstring>

namespace unit_tests {
namespace {

namespace cp = car_physics;

const vector_library::Vector& Position(const Car& car) {
  return cp::BodyVector(car.rb, cp::kBodyCenterOfMass);
}
const vector_library::Vector& Velocity(const Car& car) {
  return cp::BodyVector(car.rb, cp::kBodyVelocity);
}

TEST(fixtures_car_settles) {
  Car car = MakeCar();
  Settle(car, 2.0);
  CHECK_EQ(car.h->wheels_on_ground, 4u, "all four wheels on the ground");
  CHECK_NEAR(Velocity(car).y, 0.0, 0.05, "at rest vertically");
  CHECK_NEAR(Position(car).y, 0.25, 0.05, "the body's center near its set-up height");
  double load = 0.0;
  for (uint32_t w = 0; w < 4; w++) {
    CHECK(car.wheel(w)->on_ground != 0, "wheel on the ground");
    load += car.wheel(w)->load;
  }
  CHECK_NEAR(load, double(car.cd->mass) * 9.8, double(car.cd->mass) * 9.8 * 0.15,
             "the wheels carry the car's weight");
}

TEST(fixtures_car_drives_and_turns) {
  Car car = MakeCar();
  Settle(car, 1.0);
  SetGear(car, 1);
  SetInput(car, {.throttle = 1.0f});
  Settle(car, 2.0);
  CHECK(Velocity(car).x > 5.0f, "full throttle in first gear: past 5 m/s in 2 s");
  CHECK(car.h->rpm > car.cd->idle_rpm, "the engine above idle");
  SetInput(car, {.steering = -0.5f, .throttle = 0.3f});
  Settle(car, 2.0);
  CHECK(std::fabs(Position(car).z) > 1.0f, "steering turns the car");
  CHECK(std::isfinite(Position(car).x) && std::isfinite(Velocity(car).z), "no NaN");
}

TEST(fixtures_snapshot_restores_bits) {
  Car car = MakeCar();
  Settle(car, 1.0);
  SetForwardSpeed(car, 20.0f);
  MatchWheelSpins(car);
  SetGear(car, 3);
  SetRpm(car, 5000.0f);
  SetInput(car, {.steering = 0.2f, .throttle = 0.8f});
  const Snapshot start = Take(car);
  Settle(car, 0.5);
  const Snapshot moved = Take(car);
  CHECK(moved.vehicle != start.vehicle, "the step changed the vehicle");
  Restore(car, start);
  const Snapshot back = Take(car);
  CHECK(back.vehicle == start.vehicle, "vehicle bytes restored");
  CHECK(back.body == start.body, "body bytes restored");
  CHECK(back.object == start.object, "collision object bytes restored");
  // The same steps again give the same bits.
  Settle(car, 0.5);
  const Snapshot again = Take(car);
  CHECK(again.vehicle == moved.vehicle && again.body == moved.body, "the steps repeat bit for bit");
}

TEST(fixtures_delta_sim_step_runs) {
  Car car = MakeCar();
  Settle(car, 1.0);
  SetGear(car, 1);
  SetInput(car, {.throttle = 1.0f});
  for (int i = 0; i < 120; i++) {
    DeltaSimStep(car, 1.0 / 120.0);
  }
  CHECK(Velocity(car).x > 2.0f, "delta time's step drives the car too");
  CHECK_EQ(car.h->wheels_on_ground, 4u, "on the ground");
}

}  // namespace
}  // namespace unit_tests
