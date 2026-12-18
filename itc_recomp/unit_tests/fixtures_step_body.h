// The step and body tests' own helpers (test_step_body_*.cpp): standalone
// rigid bodies (a host one, as every body in play, and one in the heap's
// guest memory, the "address way" rigid_body.cpp keeps for it), their
// snapshots, the old form against delta time's for a body alone (compare.h's
// CompareForms takes a car), and recorders for a car's wheels and body.
//
// Kept apart from fixtures.h (shared by every test file) so the shared one
// isn't edited.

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
#include "memory/heap.h"
#include "schema/car_physics.h"
#include "vehicle_accessors/vectors.h"

#include <cmath>
#include <cstring>
#include <format>
#include <functional>
#include <string>
#include <vector>

namespace unit_tests::step_body {

namespace cp = car_physics;
namespace vl = vector_library;

inline vl::Vector V(float x, float y, float z, float w = 0.0f) {
  return {x, y, z, w};
}

// A vector written to the stack's scratch area (a guest address for the
// functions that take one): `slot` 0 to 15, 16 bytes each, 4 KiB below
// Frame()'s lowest callee frame use (Frame() - 16 KiB).
inline uint32_t Scratch(uint32_t slot) {
  return Frame() - 16384 - 16 * (slot + 1);
}
inline uint32_t PutVector(uint32_t slot, const vl::Vector& v) {
  const uint32_t at = Scratch(slot);
  vl::StoreVector(at, v);
  return at;
}
inline vl::Vector GetVector(uint32_t at) {
  return vl::LoadVector(at);
}

// --- Standalone bodies ---

// A rigid body in host memory (schema::RigidBody::New, as
// Vehicle::SetUpPhysics makes them), constructed (RigidBody::RigidBody:
// mass 1, inertia 0.4, identity orientation, gravity -9.8).
inline uint32_t HostBody() {
  const uint32_t body = schema::RigidBody::New().address;
  cp::RigidBodyConstruct(body, Frame());
  return body;
}
// The same in the heap's guest memory (memory::Alloc, not a handle:
// schema::RigidBody::direct() is null, so rigid_body.cpp takes its address
// way). None in play; the tests check that way gives the host way's bits.
inline uint32_t GuestBody() {
  const uint32_t body = memory::Alloc(schema::RigidBody::kSize, memory::kHeapZeroMemory);
  cp::RigidBodyConstruct(body, Frame());
  return body;
}
inline bool IsHostBody(uint32_t body) {
  return schema::RigidBody(body).direct() != nullptr;
}

// A body's 528 bytes (the host struct, or the guest words).
struct BodyBytes {
  std::vector<uint8_t> bytes;
};
inline BodyBytes TakeBody(uint32_t body) {
  BodyBytes b;
  b.bytes.resize(schema::RigidBody::kSize);
  if (auto* d = schema::RigidBody(body).direct()) {
    std::memcpy(b.bytes.data(), d, schema::RigidBody::kSize);
  } else {
    for (uint32_t i = 0; i < schema::RigidBody::kSize; i += 4) {
      const uint32_t w = guest::LoadU32(body + i);
      std::memcpy(b.bytes.data() + i, &w, 4);
    }
  }
  return b;
}
inline void RestoreBody(uint32_t body, const BodyBytes& b) {
  if (auto* d = schema::RigidBody(body).direct()) {
    std::memcpy(d, b.bytes.data(), schema::RigidBody::kSize);
  } else {
    for (uint32_t i = 0; i < schema::RigidBody::kSize; i += 4) {
      uint32_t w;
      std::memcpy(&w, b.bytes.data() + i, 4);
      guest::StoreU32(body + i, w);
    }
  }
}

// A body's vector at one of host_body.h's offsets (either way: through the
// view's words, which give a host body's host-order words too).
inline vl::Vector BodyVec(uint32_t body, uint32_t offset) {
  if (auto* d = schema::RigidBody(body).direct()) {
    return cp::BodyVector(d, offset);
  }
  return vl::LoadVector(body + offset);
}
inline void SetBodyVec(uint32_t body, uint32_t offset, const vl::Vector& v) {
  if (auto* d = schema::RigidBody(body).direct()) {
    cp::BodyVector(d, offset) = v;
    return;
  }
  vl::StoreVector(body + offset, v);
}

// The body's state recorded as "<prefix>.<what>.<axis>".
inline void RecordVec(Recorder& r, const std::string& name, const vl::Vector& v, bool w = false) {
  r.Add(name + ".x", v.x);
  r.Add(name + ".y", v.y);
  r.Add(name + ".z", v.z);
  if (w) {
    r.Add(name + ".w", v.w);
  }
}
inline void RecordBody(Recorder& r, uint32_t body, const std::string& prefix = "body") {
  RecordVec(r, prefix + ".position", BodyVec(body, cp::kBodyCenterOfMass));
  RecordVec(r, prefix + ".velocity", BodyVec(body, cp::kBodyVelocity));
  RecordVec(r, prefix + ".momentum", BodyVec(body, cp::kBodyMomentum));
  RecordVec(r, prefix + ".spin", BodyVec(body, cp::kBodyAngularVelocity));
  RecordVec(r, prefix + ".angular_momentum", BodyVec(body, cp::kBodyAngularMomentum));
  RecordVec(r, prefix + ".orientation", BodyVec(body, cp::kBodyOrientation), true);
  RecordVec(r, prefix + ".force", BodyVec(body, cp::kBodyForce));
  RecordVec(r, prefix + ".torque", BodyVec(body, cp::kBodyTorque));
  RecordVec(r, prefix + ".origin", BodyVec(body, cp::kBodyOrigin));
  r.Add(prefix + ".speed", schema::RigidBody(body).speed());
}

// The old form against delta time's for a body alone: as CompareForms (the
// old form one step of FixedDt(), each split's steps inside a
// DeltaStepScope), the body put back after each run.
inline Comparison CompareBodyForms(uint32_t body, const std::function<void(double)>& step,
                                   const std::function<void(Recorder&)>& record,
                                   const std::vector<Tolerance>& tolerances,
                                   const std::vector<Split>& splits = StandardSplits(),
                                   int spans = 1, const char* file = __builtin_FILE(),
                                   int line = __builtin_LINE()) {
  Comparison result;
  const BodyBytes start = TakeBody(body);
  Recorder old;
  for (int n = 0; n < spans; n++) {
    step(FixedDt());
  }
  record(old);
  RestoreBody(body, start);
  for (const auto& v : old.values()) {
    result.worst.push_back({v.name, 0.0});
  }
  for (const Split& split : splits) {
    for (int n = 0; n < spans; n++) {
      for (double dt : split.steps) {
        const cp::DeltaStepScope scaled;
        step(dt);
      }
    }
    Recorder delta;
    record(delta);
    RestoreBody(body, start);
    for (size_t i = 0; i < old.values().size(); i++) {
      const auto& a = old.values()[i];
      const auto& b = delta.values()[i];
      const std::string what = std::format("{} [{}]", a.name, split.label);
      const Tolerance* best = nullptr;
      for (const Tolerance& t : tolerances) {
        if (a.name.compare(0, t.prefix.size(), t.prefix) == 0 &&
            (!best || t.prefix.size() > best->prefix.size())) {
          best = &t;
        }
      }
      if (!best) {
        Fail(what + ": no tolerance stated", file, line);
        result.ok = false;
        continue;
      }
      const double allowed = best->abs + best->rel * std::fabs(a.value);
      const bool both_nan = std::isnan(a.value) && std::isnan(b.value);
      const double diff = std::fabs(a.value - b.value);
      const bool ok = both_nan || diff <= allowed;
      if (!both_nan) {
        result.worst[i].value = std::max(result.worst[i].value, diff);
      }
      CheckTrue(ok,
                std::format("{}: old {:.9g}, delta {:.9g} (diff {:.3g}, allowed {:.3g}: {})", what,
                            a.value, b.value, diff, allowed, best->why),
                file, line);
      result.ok &= ok;
    }
  }
  return result;
}

// Notes the largest difference of each output (over the splits), for -v.
inline void NoteWorst(const Comparison& c) {
  for (const auto& w : c.worst) {
    if (w.value != 0.0) {
      Note(std::format("  worst |old - delta| {}: {:.3g}", w.name, w.value));
    }
  }
}

// --- A car's wheels ---

// Wheel w's float field (a pointer to member) recorded as "<name>.<w>".
inline void RecordWheels(Recorder& r, const Car& car, const std::string& name,
                         float schema::VehicleWheelData::*field) {
  for (uint32_t w = 0; w < 4; w++) {
    r.Add(std::format("{}.{}", name, w), car.wheel(w)->*field);
  }
}
inline void RecordWheelCounts(Recorder& r, const Car& car, const std::string& name,
                              uint32_t schema::VehicleWheelData::*field) {
  for (uint32_t w = 0; w < 4; w++) {
    r.Add(std::format("{}.{}", name, w), double(car.wheel(w)->*field));
  }
}
// The vehicle's five accumulators (+2544: the four wheels' and the body's),
// x, y and z.
inline void RecordAccumulators(Recorder& r, const Car& car, const std::string& name = "accum") {
  for (uint32_t i = 0; i < 5; i++) {
    const vl::Vector v = cp::HVec(cp::HAt(car.h->wheel_accumulators_0_x, 16 * i));
    RecordVec(r, std::format("{}.{}", name, i), v);
  }
}

// Every wheel's fields the physics step writes: an input state for the
// single-function cases (each step starts from it, as the step's earlier
// functions would rebuild it).
struct WheelInputs {
  std::vector<schema::VehicleWheelData> wheels;
};
inline WheelInputs TakeWheels(const Car& car) {
  WheelInputs s;
  for (uint32_t w = 0; w < 4; w++) {
    s.wheels.push_back(*car.wheel(w));
  }
  return s;
}
inline void RestoreWheels(Car& car, const WheelInputs& s) {
  for (uint32_t w = 0; w < 4; w++) {
    *car.wheel(w) = s.wheels[w];
  }
}

// The substep loop of Vehicle::PhysicsStep for one function: `per_step`
// once (BeginStep's and the step's resets), then `substep` substep_count
// times, as VehiclePhysicsStep runs its substeps.
inline void Substeps(Car& car, const std::function<void()>& substep) {
  for (uint32_t i = 0; i < car.h->substep_count; i++) {
    substep();
  }
}

// One delta step of 1/60 s (a DeltaStepScope with share 1.0): for paths
// that a shorter step can't share with the old form (see the cases).
inline Split OneStep() {
  return EvenSplit(1);
}

}  // namespace unit_tests::step_body
