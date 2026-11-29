// A rigid body's vector and matrix words, reached through its host struct
// when the body is a host object (schema::RigidBody, storage "dual"): its
// bytes fields keep the guest's byte order on the host, so a word read from
// them is the word guest::LoadU32 gives through the handle, without the
// handle's lookup per word (2026-11-29: the car physics' copies of the body's
// vectors and matrices word by word were among the busiest raw host-object
// accesses). A body in guest memory, or an address that isn't the body's own
// handle, goes the way it went before (guest::LoadU32 and StoreU32,
// vector_library::Vec4Copy). Only for the bytes fields (vectors, matrices):
// the scalar fields are in host order, read through the view's accessors.

#pragma once

#include "guest.h"
#include "schema/car_physics.h"
#include "vehicle_accessors/vectors.h"

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace car_physics {

// The bytes fields' offsets in the body.
constexpr uint32_t kBodyCenterOfMass = offsetof(schema::RigidBodyData, center_of_mass);
constexpr uint32_t kBodyVelocity = offsetof(schema::RigidBodyData, velocity);
constexpr uint32_t kBodyOrientation = offsetof(schema::RigidBodyData, orientation);
constexpr uint32_t kBodyAngularVelocity = offsetof(schema::RigidBodyData, angular_velocity);
constexpr uint32_t kBodyVelocityDirection = offsetof(schema::RigidBodyData, velocity_direction);
constexpr uint32_t kBodyMomentum = offsetof(schema::RigidBodyData, momentum);
constexpr uint32_t kBodyOrigin = offsetof(schema::RigidBodyData, origin);
constexpr uint32_t kBodyOrientationMatrix = offsetof(schema::RigidBodyData, orientation_matrix);
constexpr uint32_t kBodyMatrix = offsetof(schema::RigidBodyData, matrix);
constexpr uint32_t kBodyInverseInertia = offsetof(schema::RigidBodyData, inverse_inertia);
constexpr uint32_t kBodyWorldInverseInertia =
    offsetof(schema::RigidBodyData, world_inverse_inertia);

struct BodyWords {
  uint32_t body;
  uint8_t* host;  // the host body's bytes, or null

  explicit BodyWords(uint32_t body_)
      : body(body_), host(reinterpret_cast<uint8_t*>(schema::RigidBody(body_).direct())) {}

  // The word at body + `at`.
  uint32_t Load(uint32_t at) const {
    return host ? schema::host::LoadU32(host + at) : guest::LoadU32(body + at);
  }
  void Store(uint32_t at, uint32_t value) const {
    if (host) {
      schema::host::StoreU32(host + at, value);
    } else {
      guest::StoreU32(body + at, value);
    }
  }
  // Vec4::Copy into the body's vector at `at` from `from` (outside the body:
  // a frame or another object), the four words' bits.
  void CopyIn(uint32_t at, uint32_t from) const {
    if (!host) {
      vector_library::Vec4Copy(body + at, from);
      return;
    }
    for (uint32_t i = 0; i < 16; i += 4) {
      schema::host::StoreU32(host + at + i, guest::LoadU32(from + i));
    }
  }
  // Vec4::Copy out of the body's vector at `at` into `to` (outside the body).
  void CopyOut(uint32_t to, uint32_t at) const {
    if (!host) {
      vector_library::Vec4Copy(to, body + at);
      return;
    }
    for (uint32_t i = 0; i < 16; i += 4) {
      guest::StoreU32(to + i, schema::host::LoadU32(host + at + i));
    }
  }
  // Vec4::Copy from one of the body's vectors to another (not overlapping).
  void CopyWithin(uint32_t to_at, uint32_t from_at) const {
    if (!host) {
      vector_library::Vec4Copy(body + to_at, body + from_at);
      return;
    }
    std::memcpy(host + to_at, host + from_at, 16);
  }
};

}  // namespace car_physics
