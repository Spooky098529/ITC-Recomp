// A rigid body's vector and matrix words, reached through its host struct
// when the body is a host object (schema::RigidBody, storage "dual"), without
// the handle's lookup per word (2026-11-29: the car physics' copies of the
// body's vectors and matrices word by word were among the busiest raw
// host-object accesses). Since the host-order plan's wave A2 the body keeps
// most of its vectors and matrices in the host's order (lone f32 fields:
// BodyHostOrder below) and the rest (the force, the torque, the center of
// mass's offset, the inertia, the angular momentum, the gravity, the weight)
// in the guest's: a word read here is the word guest::LoadU32 gives through
// the handle either way. A body in guest memory, or an address that isn't the
// body's own handle, goes the way it went before (guest::LoadU32 and
// StoreU32, vector_library::Vec4Copy). The scalar fields are in host order,
// read through the view's accessors or the struct's members.

#pragma once

#include "guest.h"
#include "schema/car_physics.h"
#include "vehicle_accessors/vectors.h"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace car_physics {

// The vectors' and matrices' offsets in the body. Host order:
constexpr uint32_t kBodyCenterOfMass = offsetof(schema::RigidBodyData, center_of_mass_x);
constexpr uint32_t kBodyVelocity = offsetof(schema::RigidBodyData, velocity_x);
constexpr uint32_t kBodyOrientation = offsetof(schema::RigidBodyData, orientation_x);
constexpr uint32_t kBodyAngularVelocity = offsetof(schema::RigidBodyData, angular_velocity_x);
constexpr uint32_t kBodyVelocityDirection = offsetof(schema::RigidBodyData, velocity_direction_x);
constexpr uint32_t kBodyMomentum = offsetof(schema::RigidBodyData, momentum_x);
constexpr uint32_t kBodyOrigin = offsetof(schema::RigidBodyData, origin_x);
constexpr uint32_t kBodyOrientationMatrix = offsetof(schema::RigidBodyData, orientation_matrix_m00);
constexpr uint32_t kBodyMatrix = offsetof(schema::RigidBodyData, matrix_m00);
constexpr uint32_t kBodyInverseInertia = offsetof(schema::RigidBodyData, inverse_inertia_x);
constexpr uint32_t kBodyWorldInverseInertia =
    offsetof(schema::RigidBodyData, world_inverse_inertia_m00);
// The guest's order (bytes fields):
constexpr uint32_t kBodyForce = offsetof(schema::RigidBodyData, force);
constexpr uint32_t kBodyTorque = offsetof(schema::RigidBodyData, torque);
constexpr uint32_t kBodyCenterOfMassOffset =
    offsetof(schema::RigidBodyData, center_of_mass_offset);
constexpr uint32_t kBodyInertia = offsetof(schema::RigidBodyData, inertia);
constexpr uint32_t kBodyAngularMomentum = offsetof(schema::RigidBodyData, angular_momentum);
constexpr uint32_t kBodyWeight = offsetof(schema::RigidBodyData, weight);

static_assert(kBodyVelocity == kBodyCenterOfMass + 16 &&
              kBodyAngularVelocity == kBodyOrientation + 16 &&
              kBodyOrientationMatrix == kBodyOrigin + 16 &&
              kBodyMatrix == kBodyOrientationMatrix + 64);

// Whether the body's word at `at` is in one of its host-order vectors and
// matrices (car-physics.toml's RigidBody).
constexpr bool BodyHostOrder(uint32_t at) {
  return (at >= kBodyCenterOfMass && at < kBodyVelocity + 16) ||
         (at >= kBodyOrientation && at < kBodyAngularVelocity + 16) ||
         (at >= kBodyVelocityDirection && at < kBodyVelocityDirection + 16) ||
         (at >= kBodyMomentum && at < kBodyMomentum + 16) ||
         (at >= kBodyOrigin && at < kBodyMatrix + 64) ||
         (at >= kBodyInverseInertia && at < kBodyInverseInertia + 16) ||
         (at >= kBodyWorldInverseInertia && at < kBodyWorldInverseInertia + 64);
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

// A host body's guest-order vector at `at` (one of the guest-order offsets
// above) read as floats, and stored: the bits LoadVector and StoreVector give
// and take at its address.
inline vector_library::Vector BodyGuestVector(const schema::RigidBodyData* d, uint32_t at) {
  const uint8_t* p = reinterpret_cast<const uint8_t*>(d) + at;
  return {std::bit_cast<float>(schema::host::LoadU32(p)),
          std::bit_cast<float>(schema::host::LoadU32(p + 4)),
          std::bit_cast<float>(schema::host::LoadU32(p + 8)),
          std::bit_cast<float>(schema::host::LoadU32(p + 12))};
}
inline void SetBodyGuestVector(schema::RigidBodyData* d, uint32_t at,
                               const vector_library::Vector& v) {
  uint8_t* p = reinterpret_cast<uint8_t*>(d) + at;
  schema::host::StoreU32(p, std::bit_cast<uint32_t>(v.x));
  schema::host::StoreU32(p + 4, std::bit_cast<uint32_t>(v.y));
  schema::host::StoreU32(p + 8, std::bit_cast<uint32_t>(v.z));
  schema::host::StoreU32(p + 12, std::bit_cast<uint32_t>(v.w));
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
