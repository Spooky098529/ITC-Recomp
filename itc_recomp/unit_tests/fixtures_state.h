// Helpers for the vehicle state's unit tests (test_state_*.cpp:
// vehicle_state.cpp's functions and the setters, ramps and axle functions
// beside them in vehicle_step.cpp), kept apart from the shared fixtures.

#pragma once

#include "unit_tests/compare.h"
#include "unit_tests/environment.h"
#include "unit_tests/fixtures.h"
#include "unit_tests/framework.h"

#include "car_physics/car_physics.h"
#include "car_physics/vehicle_host.h"
#include "car_physics/vehicle_rdata.h"

#include <cstdint>
#include <format>
#include <string>

namespace unit_tests::state {

namespace cp = car_physics;
namespace rd = car_physics::rdata;

// Which step of a run is being taken (0 for the first): reset by the record
// callback, so the old form and every split start counting from 0. For
// cases where something happens on the span's first step only (a shift
// request, set as VehicleSimStep applies the latched edges on its first
// step of a tick).
struct StepCounter {
  int n = 0;
  int Next() { return n++; }
  void Reset() { n = 0; }
};

// A wheel's suspension and spin fields, named "<prefix><field>".
inline void AddWheelSuspension(Recorder& r, const Car& car, uint32_t w, const std::string& prefix) {
  const schema::VehicleWheelData* hw = car.wheel(w);
  r.Add(prefix + "travel", hw->travel);
  r.Add(prefix + "travel_speed", hw->travel_speed);
  r.Add(prefix + "suspension_force", hw->suspension_force);
  r.Add(prefix + "on_ground", hw->on_ground);
}

inline void AddWheelSpin(Recorder& r, const Car& car, uint32_t w, const std::string& prefix) {
  const schema::VehicleWheelData* hw = car.wheel(w);
  r.Add(prefix + "spin", hw->spin);
  r.Add(prefix + "spin_momentum", hw->spin_momentum);
  r.Add(prefix + "brake_force", hw->brake_force);
}

// The car data axle record for wheel w (+2160 + 4 w) and the vehicle's axle
// record (+2144 + 4 w).
inline schema::CarDataAxleData* AxleData(const Car& car, uint32_t w) {
  return cp::HCarDataAxle(cp::HAt(car.h->wheel_axle_data_0, 4 * w));
}
inline schema::VehicleAxleData* AxleRecord(const Car& car, uint32_t w) {
  return cp::HAxle(cp::HAt(car.h->wheel_axles_0, 4 * w));
}
// The car data axle's suspension words (+96 + at: 0 the mass, 4 its
// inverse, 12 the spring, 16 the bump damping, 20 the rebound, 24 the
// travel limit, 32 the force when the wheel leaves the ground, 36 the anti
// roll).
inline float& Suspension(const Car& car, uint32_t w, uint32_t at) {
  return cp::HFloat(AxleData(car, w), 96 + at);
}

// Every substep of one step: `body` called substep_count times (as
// PhysicsStep's substep loop calls the drivetrain).
template <typename F>
void Substeps(const Car& car, F&& body) {
  for (uint32_t i = 0; i < car.h->substep_count; i++) {
    body();
  }
}

}  // namespace unit_tests::state
