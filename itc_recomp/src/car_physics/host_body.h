// A rigid body's vector and matrix words, reached through its host struct
// when the body is a host object (schema::RigidBody, storage "dual"), without
// the handle's lookup per word (2026-11-29: the car physics' copies of the
// body's vectors and matrices word by word were among the busiest raw
// host-object accesses). Since the host-order plan (wave A2, and its last
// pass for the force, the torque, the center of mass's offset, the inertia,
// the angular momentum, the gravity and the weight) the body keeps every
// vector and matrix in the host's order (lone f32 fields: BodyHostOrder
// below): a word read here is the word guest::LoadU32 gives through the
// handle. A body in guest memory, or an address that isn't the body's own
// handle, goes the way it went before (guest::LoadU32 and StoreU32,
// vector_library::Vec4Copy). The scalar fields are in host order, read
// through the view's accessors or the struct's members.

#pragma once

#include "guest.h"
#include "schema/car_physics.h"
#include "vehicle_accessors/vectors.h"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace car_physics {

// The vectors' and matrices' offsets in the body, all in host order:
constexpr uint32_t kBodyCenterOfMass = offsetof(schema::RigidBodyData, center_of_mass_x);
constexpr uint32_t kBodyVelocity = offsetof(schema::RigidBodyData, velocity_x);
constexpr uint32_t kBodyForce = offsetof(schema::RigidBodyData, force_x);
constexpr uint32_t kBodyOrientation = offsetof(schema::RigidBodyData, orientation_x);
constexpr uint32_t kBodyAngularVelocity = offsetof(schema::RigidBodyData, angular_velocity_x);
constexpr uint32_t kBodyTorque = offsetof(schema::RigidBodyData, torque_x);
constexpr uint32_t kBodyVelocityDirection = offsetof(schema::RigidBodyData, velocity_direction_x);
constexpr uint32_t kBodyMomentum = offsetof(schema::RigidBodyData, momentum_x);
constexpr uint32_t kBodyCenterOfMassOffset =
    offsetof(schema::RigidBodyData, center_of_mass_offset_x);
constexpr uint32_t kBodyOrigin = offsetof(schema::RigidBodyData, origin_x);
constexpr uint32_t kBodyOrientationMatrix = offsetof(schema::RigidBodyData, orientation_matrix_m00);
constexpr uint32_t kBodyMatrix = offsetof(schema::RigidBodyData, matrix_m00);
constexpr uint32_t kBodyInertia = offsetof(schema::RigidBodyData, inertia_x);
constexpr uint32_t kBodyInverseInertia = offsetof(schema::RigidBodyData, inverse_inertia_x);
constexpr uint32_t kBodyAngularMomentum = offsetof(schema::RigidBodyData, angular_momentum_x);
constexpr uint32_t kBodyWorldInverseInertia =
    offsetof(schema::RigidBodyData, world_inverse_inertia_m00);
constexpr uint32_t kBodyGravity = offsetof(schema::RigidBodyData, gravity_x);
constexpr uint32_t kBodyWeight = offsetof(schema::RigidBodyData, weight_x);

static_assert(kBodyVelocity == kBodyCenterOfMass + 16 &&
              kBodyAngularVelocity == kBodyOrientation + 16 &&
              kBodyOrientationMatrix == kBodyOrigin + 16 &&
              kBodyMatrix == kBodyOrientationMatrix + 64 &&
              kBodyOrientation == kBodyForce + 16 &&
              kBodyVelocityDirection == kBodyTorque + 16 &&
              kBodyCenterOfMassOffset == kBodyMomentum + 16 &&
              kBodyOrigin == kBodyCenterOfMassOffset + 16 &&
              kBodyInertia == kBodyMatrix + 64 &&
              kBodyInverseInertia == kBodyInertia + 16 &&
              kBodyWorldInverseInertia == kBodyAngularMomentum + 16 &&
              kBodyGravity == kBodyWorldInverseInertia + 64 &&
              kBodyWeight == kBodyGravity + 16);

// Whether the body's word at `at` is in one of its host-order vectors and
// matrices (car-physics.toml's RigidBody): every vector and matrix, the
// scalars between them left out.
constexpr bool BodyHostOrder(uint32_t at) {
  return (at >= kBodyCenterOfMass && at < kBodyVelocity + 16) ||
         (at >= kBodyForce && at < kBodyAngularVelocity + 16) ||
         (at >= kBodyTorque && at < kBodyVelocityDirection + 16) ||
         (at >= kBodyMomentum && at < kBodyInverseInertia + 16) ||
         (at >= kBodyAngularMomentum && at < kBodyWeight + 16);
}

// A host body's host-order vector or matrix at `at` (one of the host-order
// offsets above) as the vector library's host types. Code reaches the body's
// host-order words only through these (and the library's overloads, which
// copy through memcpy), never through the struct's float members, so the
// compiler sees one type for them.
inline vector_library::Vector& BodyVector(schema::RigidBodyData* d, uint32_t at) {
  return *reinterpret_cast<vector_library::Vector*>(reinterpret_cast<uint8_t*>(d) + at);
}
inline const vector_library::Vector& BodyVector(const schema::RigidBodyData* d, uint32_t at) {
  return *reinterpret_cast<const vector_library::Vector*>(reinterpret_cast<const uint8_t*>(d) +
                                                          at);
}
inline vector_library::Mat4& BodyMatrix(schema::RigidBodyData* d, uint32_t at) {
  return *reinterpret_cast<vector_library::Mat4*>(reinterpret_cast<uint8_t*>(d) + at);
}
inline const vector_library::Mat4& BodyMatrix(const schema::RigidBodyData* d, uint32_t at) {
  return *reinterpret_cast<const vector_library::Mat4*>(reinterpret_cast<const uint8_t*>(d) +
                                                        at);
}

// A body's vector at `at` (one of the offsets above) by its address: a host
// body's read in place (BodyVector), a body in guest memory through
// LoadVector at body + `at`. The same bits either way.
inline vector_library::Vector LoadBodyVector(uint32_t body, uint32_t at) {
  if (const schema::RigidBodyData* d = schema::RigidBody(body).direct()) {
    return BodyVector(d, at);
  }
  return vector_library::LoadVector(body + at);
}

struct BodyWords {
  uint32_t body;
  uint8_t* host;  // the host body's bytes, or null

  explicit BodyWords(uint32_t body_)
      : body(body_), host(reinterpret_cast<uint8_t*>(schema::RigidBody(body_).direct())) {}

  // The word at body + `at` (its bits, as guest::LoadU32 gives them).
  uint32_t Load(uint32_t at) const {
    if (!host) {
      return guest::LoadU32(body + at);
    }
    if (BodyHostOrder(at)) {
      uint32_t v;
      std::memcpy(&v, host + at, 4);
      return v;
    }
    return schema::host::LoadU32(host + at);
  }
  void Store(uint32_t at, uint32_t value) const {
    if (!host) {
      guest::StoreU32(body + at, value);
    } else if (BodyHostOrder(at)) {
      std::memcpy(host + at, &value, 4);
    } else {
      schema::host::StoreU32(host + at, value);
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
      Store(at + i, guest::LoadU32(from + i));
    }
  }
  // Vec4::Copy out of the body's vector at `at` into `to` (outside the body).
  void CopyOut(uint32_t to, uint32_t at) const {
    if (!host) {
      vector_library::Vec4Copy(to, body + at);
      return;
    }
    for (uint32_t i = 0; i < 16; i += 4) {
      guest::StoreU32(to + i, Load(at + i));
    }
  }
  // Vec4::Copy from one of the body's vectors to another (not overlapping).
  void CopyWithin(uint32_t to_at, uint32_t from_at) const {
    if (!host) {
      vector_library::Vec4Copy(body + to_at, body + from_at);
      return;
    }
    if (BodyHostOrder(to_at) == BodyHostOrder(from_at)) {
      std::memcpy(host + to_at, host + from_at, 16);
      return;
    }
    for (uint32_t i = 0; i < 16; i += 4) {
      Store(to_at + i, Load(from_at + i));
    }
  }
};

}  // namespace car_physics
