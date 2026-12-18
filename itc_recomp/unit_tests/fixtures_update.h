// Helpers for the vehicle_update.cpp cases (test_update_*.cpp): a few set-ups
// the shared fixtures don't have (a rolled car, a contact on the car's
// collision object, a float global put back after a case) and the sums a
// case keeps over a span (forces applied for a step add up as impulses:
// force x dt summed, which the old and delta forms must agree on).

#pragma once

#include "unit_tests/compare.h"
#include "unit_tests/environment.h"
#include "unit_tests/fixtures.h"
#include "unit_tests/framework.h"

#include "car_physics/car_physics.h"
#include "car_physics/host_body.h"
#include "car_physics/step_scale.h"
#include "car_physics/vehicle_host.h"
#include "guest.h"
#include "schema/car_physics.h"
#include "schema/vehicle_accessors.h"
#include "vehicle_accessors/vectors.h"

#include <cmath>
#include <string>

namespace unit_tests::update {

namespace cp = car_physics;
namespace vl = vector_library;

// The body's velocity, angular velocity, center of mass and orientation.
inline const vl::Vector& BodyVelocity(const Car& car) {
  return cp::BodyVector(car.rb, cp::kBodyVelocity);
}
inline const vl::Vector& BodyAngularVelocity(const Car& car) {
  return cp::BodyVector(car.rb, cp::kBodyAngularVelocity);
}
inline const vl::Vector& BodyPosition(const Car& car) {
  return cp::BodyVector(car.rb, cp::kBodyCenterOfMass);
}
inline const vl::Vector& BodyOrientation(const Car& car) {
  return cp::BodyVector(car.rb, cp::kBodyOrientation);
}

// The car turned about its forward axis (body x) by `roll` radians, its
// center of mass where it was, at rest; the vehicle's copies of the body
// refreshed (Vehicle::RefreshFromBody).
inline void Roll(Car& car, float roll) {
  const vl::Vector at = BodyPosition(car);
  const vl::Vector q = {std::sin(roll * 0.5f), 0.0f, 0.0f, std::cos(roll * 0.5f)};
  cp::RigidBodySetOrientation(car.body, q, Frame());
  cp::RigidBodySetCenterOfMassPosition(car.body, {at.x, at.y, at.z, 1.0f}, Frame());
  SetVelocity(car, 0.0f, 0.0f, 0.0f);
  SetAngularVelocity(car, 0.0f, 0.0f, 0.0f);
  cp::VehicleRefreshFromBody(car.h, Frame());
}

// A contact (CollisionContact, 80 bytes) put first on the car's collision
// object's list (+240) with `flags` (FirstContact's mask is tested against
// them) at `position`; the list and the contact put back when it goes.
class ScopedContact {
 public:
  ScopedContact(const Car& car, uint32_t flags, const vl::Vector& position)
      : object_(car.h->collision_object),
        contact_(schema::CollisionContact::New()),
        was_(schema::CollisionObject(object_).first_contact().address) {
    contact_.set_flags(flags);
    contact_.set_next(was_);
    vl::StoreVector(contact_.position_address(), position);
    schema::CollisionObject(object_).set_first_contact(contact_.address);
  }
  ~ScopedContact() {
    schema::CollisionObject(object_).set_first_contact(was_);
    contact_.Delete();
  }
  ScopedContact(const ScopedContact&) = delete;
  ScopedContact& operator=(const ScopedContact&) = delete;
  void SetStrength(float s) const { contact_.set_strength(s); }

 private:
  uint32_t object_;
  schema::CollisionContact contact_;
  uint32_t was_;
};

// A float in the image's .data (a global the physics reads) set for a case
// and put back after it.
class ScopedFloat {
 public:
  ScopedFloat(uint32_t at, float value) : at_(at), was_(guest::LoadFloat(at)) {
    guest::StoreFloat(at, value);
  }
  ~ScopedFloat() { guest::StoreFloat(at_, was_); }
  ScopedFloat(const ScopedFloat&) = delete;
  ScopedFloat& operator=(const ScopedFloat&) = delete;

 private:
  uint32_t at_;
  float was_;
};

// A sum kept over one run of a span (an impulse: a step's force x its dt;
// or an event seen in any step): a case's step adds, its record reads and
// clears it (CompareForms records after each run, so each run starts from
// zero).
struct Sum {
  double value = 0.0;
  void Add(double v) { value += v; }
  void Max(double v) { value = std::max(value, v); }
  double Take() {
    const double v = value;
    value = 0.0;
    return v;
  }
};

// Records a vector's x, y, z as "<name>.x" and so on.
inline void AddVector(Recorder& r, const std::string& name, const vl::Vector& v) {
  r.Add(name + ".x", v.x);
  r.Add(name + ".y", v.y);
  r.Add(name + ".z", v.z);
}

}  // namespace unit_tests::update
