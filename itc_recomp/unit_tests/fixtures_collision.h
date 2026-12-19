// The collision tests' fixtures (test_collision*.cpp; docs/archived_docs/unit-tests.md):
// cars as free boxes in the collision world, the world's two queries pointed
// at flat planes the tests lay down, the race's few records
// TrackCollision::Tick and its delta time split read, and the old
// once-a-tick world against delta time's world after every step.
//
// The world's queries (CarPhysicsGlobals' 0x826C2D78 and 0x826C2D7C) are
// TrackCollision::WallHits and GroundHits in the game, which read the
// course's mesh; the unit tests load no mesh, so a WorldPlanes points them at
// two addresses no code has and answers them in its guest call: every corner
// of the queried box behind a plane is one hit (the point, the plane's
// normal as the normal and the push, the depth behind it, the plane's
// surface bits and key), the records CollisionObject::Respond merges and
// answers. The wall query's own math (track_wall_query.cpp) is tested apart,
// on a mesh the tests build (test_collision_walls.cpp).
//
// The world's forms (RunWorld): the same span of game time
//  - old: the original's schedule, the bodies stepped by two 1/60 s halves
//    then the world once with the tick's step (1/30, CollisionWorld::Update
//    as TrackCollision::Tick calls it, no DeltaStepScope, g_world_share 1);
//  - delta: for each of the split's steps h, the bodies stepped by h then
//    the world with h, as TrackCollisionWorldStep runs it (g_world_share =
//    h / the tick, inside a DeltaStepScope).
// Each form starts from the scenario's own set-up (the cars made again and
// placed), so nothing carries from one form to the next; the pair clock and
// the last step (.data) are reset by the set-up too.

#pragma once

#include "unit_tests/compare.h"
#include "unit_tests/environment.h"
#include "unit_tests/fixtures.h"
#include "unit_tests/framework.h"
#include "unit_tests/stubs.h"

#include "car_physics/car_physics.h"
#include "car_physics/host_body.h"
#include "car_physics/step_scale.h"
#include "collision/collision.h"
#include "guest.h"
#include "memory/heap.h"
#include "schema/car_physics.h"
#include "schema/collision_world.h"
#include "schema/minimap.h"
#include "schema/race_setup.h"
#include "schema/race_states.h"
#include "schema/race_world.h"
#include "schema/track_route.h"
#include "schema/vehicle.h"
#include "track_collision/track_collision.h"
#include "vehicle_accessors/vectors.h"
#include "vehicle_accessors/vehicle_accessors.h"

#include <bit>
#include <cmath>
#include <cstdio>
#include <format>
#include <functional>
#include <string>
#include <vector>

namespace unit_tests::collision_fixtures {

namespace cp = car_physics;
namespace vl = vector_library;
namespace va = vehicle_accessors;
namespace co = collision;

// The two query targets the planes answer (no function has these addresses).
constexpr uint32_t kPlaneWalls = 0x00F0A110u;
constexpr uint32_t kPlaneGround = 0x00F0A120u;

// The original's once-a-tick world step (the float at 0x8260327C, 1/30).
inline double TickDt() {
  return double(schema::CollisionWorldGlobals::tick_step());
}

// A plane n . p = d: a corner p is behind it when n . p < d.
struct Plane {
  float nx = 0.0f, ny = 1.0f, nz = 0.0f;
  float d = 0.0f;
  uint32_t surface = 0;  // the hits' surface bits (+56)
  uint32_t key = 1;      // the hits' key (+60: hits with one key are merged)
};

inline void StoreF(uint32_t at, float value) {
  vl::StoreWord(at, std::bit_cast<uint32_t>(value));
}
inline float LoadF(uint32_t at) {
  return std::bit_cast<float>(vl::LoadWord(at));
}

// The world's queries answered by planes for the test's lifetime (the
// pointers put back after).
class WorldPlanes {
 public:
  std::vector<Plane> walls, grounds;
  int wall_queries = 0, ground_queries = 0;

  WorldPlanes()
      : saved_walls_(schema::CarPhysicsGlobals::query_walls()),
        saved_ground_(schema::CarPhysicsGlobals::query_ground()) {
    schema::CarPhysicsGlobals::set_query_walls(kPlaneWalls);
    schema::CarPhysicsGlobals::set_query_ground(kPlaneGround);
  }
  ~WorldPlanes() {
    schema::CarPhysicsGlobals::set_query_walls(saved_walls_);
    schema::CarPhysicsGlobals::set_query_ground(saved_ground_);
  }
  WorldPlanes(const WorldPlanes&) = delete;
  WorldPlanes& operator=(const WorldPlanes&) = delete;

  // The world's guest call: the planes' queries; anything else (a refusal's
  // original) stops the run.
  cp::CollisionGuestCall Guest() {
    return [this](uint32_t address, uint32_t r3, uint32_t r4, uint32_t, uint32_t, uint32_t,
                  uint32_t lr) -> uint32_t {
      if (address == kPlaneWalls) {
        wall_queries++;
        // r4 the shape record: its current copy.
        uint32_t box = 0;
        if (!co::CollisionShapeCurrent(r4, &box)) {
          Reached("the planes' wall query on a shape that isn't a box");
        }
        return Hits(r3, box, walls);
      }
      if (address == kPlaneGround) {
        ground_queries++;
        // r4 the current copy itself (CollisionObject::Collide's WordAt8).
        return Hits(r3, r4, grounds);
      }
      char what[96];
      std::snprintf(what, sizeof(what), "lifted %08X (the collision world's guest call, lr %08X)",
                    address, lr);
      Reached(what);
    };
  }

 private:
  static uint32_t Hits(uint32_t hits, uint32_t box, const std::vector<Plane>& planes) {
    const uint32_t room = va::CollisionWorldWord60();
    uint32_t count = 0;
    for (const Plane& p : planes) {
      for (uint32_t i = 0; i < co::BoxCornerCount() && count < room; i++) {
        const vl::Vector c = vl::LoadVector(co::BoxCorner(box, i));
        const double dist = double(p.nx) * c.x + double(p.ny) * c.y + double(p.nz) * c.z - p.d;
        if (!(dist < 0.0)) {
          continue;
        }
        const uint32_t h = hits + 80 * count++;
        StoreF(h + 0, c.x);
        StoreF(h + 4, c.y);
        StoreF(h + 8, c.z);
        StoreF(h + 12, 1.0f);
        for (uint32_t at : {h + 16, h + 32}) {
          StoreF(at + 0, p.nx);
          StoreF(at + 4, p.ny);
          StoreF(at + 8, p.nz);
          StoreF(at + 12, 0.0f);
        }
        StoreF(h + 48, float(-dist));
        StoreF(h + 52, float(-dist));
        vl::StoreWord(h + 56, p.surface);
        vl::StoreWord(h + 60, p.key);
        StoreF(h + 64, 2.0f);
      }
    }
    return count;
  }

  uint32_t saved_walls_, saved_ground_;
};

// --- Cars as boxes ---

inline uint32_t ObjectOf(const Car& car) {
  return car.h->collision_object;
}
inline schema::CollisionWorldObject Obj(const Car& car) {
  return schema::CollisionWorldObject(ObjectOf(car));
}
inline const vl::Vector& Position(const Car& car) {
  return cp::BodyVector(car.rb, cp::kBodyCenterOfMass);
}
inline const vl::Vector& Velocity(const Car& car) {
  return cp::BodyVector(car.rb, cp::kBodyVelocity);
}
inline const vl::Vector& Spin(const Car& car) {
  return cp::BodyVector(car.rb, cp::kBodyAngularVelocity);
}

// The car's collision box (the template its shape record places, the
// vehicle's +344) set to the box from `lo` to `hi` (body axes, from the
// body's origin) by BoxShape::SetCorners, its surface values (+16 to +28)
// kept. The copies take it at the next placement (PlaceBox).
inline void SetBox(Car& car, const vl::Vector& lo, const vl::Vector& hi) {
  const uint32_t scratch = Frame() + 8192;
  vl::StoreVector(scratch, lo);
  vl::StoreVector(scratch + 16, hi);
  co::BoxSetCorners(schema::Vehicle(car.vehicle).box(), scratch, scratch + 16, Frame());
}
// A car-sized box centered on the body: 4.4 x 1.0 x 1.7 m.
inline void SetCarBox(Car& car) {
  SetBox(car, {-2.2f, -0.5f, -0.85f, 0.0f}, {2.2f, 0.5f, 0.85f, 0.0f});
}

// The car's body placed (its center of mass; heading about +y), moving
// with (vx, vy, vz), its gravity off unless `gravity` (the body's own +480
// and +496, which RigidBody::Integrate adds), and its shape's two copies
// placed there (CollisionObject::ResetTransform: no motion from the set-up's
// placement; it also marks the object moved, so its pairs are tested).
inline void PlaceBox(Car& car, float x, float y, float z, float heading, float vx, float vy,
                     float vz, bool gravity = false) {
  Place(car, x, y, z, heading);
  if (!gravity) {
    car.rb->gravity_x = car.rb->gravity_y = car.rb->gravity_z = 0.0f;
    car.rb->weight_x = car.rb->weight_y = car.rb->weight_z = 0.0f;
  }
  SetVelocity(car, vx, vy, vz);
  if (!cp::CollisionObjectResetTransform(ObjectOf(car), Frame())) {
    Reached("CollisionObject::ResetTransform's refusal");
  }
}

// The body moved by `dt` (RigidBody::Integrate: no forces but its gravity).
inline void Drift(Car& car, double dt) {
  cp::RigidBodyIntegrate(car.body, dt, Frame());
}

// The pair clock and the last step (.data, 0x826C2D80 and 0x826C2D84) back
// to 0.0, and the tick's contacts dropped: each form's start.
inline void ResetWorldClock() {
  StoreF(schema::CarPhysicsGlobals::pair_clock_address(), 0.0f);
  StoreF(schema::CarPhysicsGlobals::last_step_address(), 0.0f);
  track_collision::TrackCollisionClearTickContacts();
}

// The contacts on an object (its +240 list) as (strength, flags, other).
struct ContactInfo {
  float strength;
  uint32_t flags, other;
};
inline std::vector<ContactInfo> Contacts(uint32_t object) {
  std::vector<ContactInfo> out;
  for (uint32_t c = schema::CollisionWorldObject(object).first_contact().address; c != 0;
       c = va::ContactNext(c, 0xFFFFFFFF)) {
    out.push_back({va::ContactStrength(c), schema::CollisionContact(c).flags(),
                   va::ContactObject(c)});
  }
  return out;
}

// The surface settings back to CollisionWorld::Setup's (the defaults, then
// C 0.0 for the three bits, D 0.0, 1.0, 1.0, A 0.0, 0.5, 0.25, B 0.0), after
// a test changed them. (TrackCollision::ResetWorld sets the same, but it
// also resets the world's object lists, which the cars are in.)
inline void RestoreSurfaces() {
  cp::CollisionSurfacesReset();
  cp::CollisionSurfaceSetC(0x02000000, 0.0);
  cp::CollisionSurfaceSetC(0x01000000, 0.0);
  cp::CollisionSurfaceSetC(0x04000000, 0.0);
  cp::CollisionSurfaceSetD(0x02000000, 0.0);
  cp::CollisionSurfaceSetD(0x01000000, 1.0);
  cp::CollisionSurfaceSetD(0x04000000, 1.0);
  cp::CollisionSurfaceSetA(0x02000000, 0.0);
  cp::CollisionSurfaceSetA(0x01000000, double(schema::CollisionWorldGlobals::half()));
  cp::CollisionSurfaceSetA(0x04000000, double(schema::CollisionWorldGlobals::quarter()));
  cp::CollisionSurfaceSetB(0x02000000, 0.0);
  cp::CollisionSurfaceSetB(0x01000000, 0.0);
  cp::CollisionSurfaceSetB(0x04000000, 0.0);
}

// --- The race's records TrackCollision::Tick and its split read ---

// The mesh and the route marked loaded (state 2), the race data with its
// racer records' car count and flags, and the racers' manager listing one
// racer per car (its vehicle index the car's slot); all put back after.
class RaceRecords {
 public:
  explicit RaceRecords(const std::vector<Car*>& cars) {
    saved_mesh_ = schema::TrackMesh(track_collision::kMesh).state();
    saved_route_ = schema::TrackRoute(track_collision::kRoute).state();
    saved_race_ = guest::LoadU32(schema::CollisionWorldGlobals::race_data_address());
    saved_manager_ = guest::LoadU32(schema::CollisionWorldGlobals::racers_manager_address());
    guest::StoreU32(track_collision::kMesh + 8, 2);
    guest::StoreU32(track_collision::kRoute + 8, 2);
    // The race data: its records at +48, their car count at records +366048.
    race_ = Zeroed(48 + 366048 + 16);
    schema::CollisionWorldGlobals::set_race_data(race_);
    manager_ = Zeroed(2368);
    entries_ = Zeroed(28 * 8);
    schema::CollisionWorldGlobals::set_racers_manager(manager_);
    for (size_t i = 0; i < cars.size(); i++) {
      const uint32_t entry = entries_ + 28 * uint32_t(i);
      schema::MinimapRacerEntry(entry).set_vehicle_index(cars[i]->slot);
      guest::StoreU32(manager_ + 2308 + 4 * uint32_t(i), entry);
    }
    guest::StoreU32(manager_ + 2364, uint32_t(cars.size()));
    SetCarCount(uint32_t(cars.size()));
  }
  ~RaceRecords() {
    guest::StoreU32(track_collision::kMesh + 8, saved_mesh_);
    guest::StoreU32(track_collision::kRoute + 8, saved_route_);
    schema::CollisionWorldGlobals::set_race_data(saved_race_);
    schema::CollisionWorldGlobals::set_racers_manager(saved_manager_);
    memory::Free(race_);
    memory::Free(manager_);
    memory::Free(entries_);
    track_collision::TrackCollisionClearTickContacts();
  }
  RaceRecords(const RaceRecords&) = delete;
  RaceRecords& operator=(const RaceRecords&) = delete;

  uint32_t records() const { return race_ + 48; }
  // Racers::CarsCollide's count (1: no collisions) and a car's flags (0x8:
  // none either).
  void SetCarCount(uint32_t n) const { guest::StoreU32(records() + 366048, n); }
  void SetCarFlags(uint32_t i, uint32_t flags) const {
    guest::StoreU32(records() + 3936 * i + 3888, flags);
  }
  void SetMeshState(uint32_t s) const { guest::StoreU32(track_collision::kMesh + 8, s); }
  void SetRouteState(uint32_t s) const { guest::StoreU32(track_collision::kRoute + 8, s); }

 private:
  static uint32_t Zeroed(uint32_t bytes) {
    const uint32_t at = memory::Alloc(bytes, 0);
    if (at == 0) {
      Reached("the race records' allocation");
    }
    for (uint32_t i = 0; i < bytes; i += 4) {
      guest::StoreU32(at + i, 0);
    }
    return at;
  }
  uint32_t saved_mesh_ = 0, saved_route_ = 0, saved_race_ = 0, saved_manager_ = 0;
  uint32_t race_ = 0, manager_ = 0, entries_ = 0;
};

// --- The world's forms ---

// The world's splits of one tick (1/30 s): 2 x 1/60 (the original's
// vehicle steps, the world after each), 4 x 1/120, 8 x 1/240, 33 steps (~1
// kHz) and an uneven 7 ms + the rest.
inline std::vector<Split> WorldSplits() {
  const double t = TickDt();
  auto even = [&](int k) {
    Split s;
    s.label = std::format("{}x1/{}", k, 30 * k);
    s.steps.assign(size_t(k), t / k);
    return s;
  };
  return {even(2), even(4), even(8), even(33), {"7ms+26.3ms", {0.007, t - 0.007}}};
}

// How a form steps the world: the world update itself (the direct forms) or
// through the track's owner (TrackCollision::Tick in the old form,
// TrackCollisionWorldStep then TrackCollisionFlags after the tick's steps
// in the delta form: needs a RaceRecords).
enum class Via { kWorld, kTrack };

struct WorldScenario {
  // Makes the cars and places them; called before each form.
  std::function<void()> setup;
  // The bodies moved by dt between world updates (default: nothing).
  std::function<void(double dt)> move;
  // The outputs at the end.
  std::function<void(Recorder&)> record;
  // Called after each world update (old and delta alike).
  std::function<void()> after_update;
  Via via = Via::kWorld;
  int ticks = 1;
  WorldPlanes* planes = nullptr;
};

inline cp::CollisionGuestCall NoGuest() {
  return [](uint32_t address, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
            uint32_t lr) -> uint32_t {
    char what[96];
    std::snprintf(what, sizeof(what), "lifted %08X (the collision world's guest call, lr %08X)",
                  address, lr);
    Reached(what);
  };
}

// The old form's world update (TrackCollision::Tick's: dt the tick's step).
inline void OldWorldUpdate(double dt, const cp::CollisionGuestCall& guest) {
  cp::g_world_share = 1.0;
  cp::CollisionWorldUpdate(dt, Frame(), 0, guest);
}
// The delta form's (TrackCollisionWorldStep's: the share, the scope).
inline void DeltaWorldUpdate(double dt, const cp::CollisionGuestCall& guest) {
  cp::g_world_share = dt / TickDt();
  const cp::DeltaStepScope scaled;
  cp::CollisionWorldUpdate(dt, Frame(), 0, guest);
}

inline Recorder RunWorldOld(const WorldScenario& s) {
  s.setup();
  ResetWorldClock();
  const cp::CollisionGuestCall guest = s.planes ? s.planes->Guest() : NoGuest();
  for (int t = 0; t < s.ticks; t++) {
    if (s.move) {
      s.move(FixedDt());
      s.move(FixedDt());
    }
    if (s.via == Via::kTrack) {
      track_collision::TrackCollisionTick(Frame(), guest);
    } else {
      OldWorldUpdate(TickDt(), guest);
    }
    if (s.after_update) {
      s.after_update();
    }
  }
  cp::g_world_share = 1.0;
  Recorder r;
  s.record(r);
  return r;
}

inline Recorder RunWorldDelta(const WorldScenario& s, const Split& split) {
  s.setup();
  ResetWorldClock();
  const cp::CollisionGuestCall guest = s.planes ? s.planes->Guest() : NoGuest();
  for (int t = 0; t < s.ticks; t++) {
    for (double h : split.steps) {
      if (s.move) {
        s.move(h);
      }
      if (s.via == Via::kTrack) {
        track_collision::TrackCollisionWorldStep(h, Frame(), guest);
      } else {
        DeltaWorldUpdate(h, guest);
      }
      if (s.after_update) {
        s.after_update();
      }
    }
    if (s.via == Via::kTrack) {
      track_collision::TrackCollisionFlags();
    }
  }
  cp::g_world_share = 1.0;
  Recorder r;
  s.record(r);
  return r;
}

inline const Tolerance* FindTolerance(const std::vector<Tolerance>& tolerances,
                                      const std::string& name) {
  const Tolerance* best = nullptr;
  for (const Tolerance& t : tolerances) {
    if (name.compare(0, t.prefix.size(), t.prefix) == 0 &&
        (!best || t.prefix.size() > best->prefix.size())) {
      best = &t;
    }
  }
  return best;
}

// Each of `got`'s outputs against `want`'s within its tolerance (the
// longest matching prefix; an output without one fails), named "<output>
// [<label>]". Returns whether all were within.
inline bool CheckOutputs(const Recorder& want, const Recorder& got,
                         const std::vector<Tolerance>& tolerances, const std::string& label,
                         const char* file = __builtin_FILE(), int line = __builtin_LINE()) {
  bool ok = true;
  if (want.values().size() != got.values().size()) {
    Fail(std::format("[{}] {} outputs against {}", label, got.values().size(),
                     want.values().size()),
         file, line);
    return false;
  }
  for (size_t i = 0; i < want.values().size(); i++) {
    const auto& w = want.values()[i];
    const auto& g = got.values()[i];
    const std::string what = std::format("{} [{}]", w.name, label);
    const Tolerance* t = FindTolerance(tolerances, w.name);
    if (!t) {
      Fail(what + ": no tolerance stated", file, line);
      ok = false;
      continue;
    }
    const double allowed = t->abs + t->rel * std::fabs(w.value);
    const bool both_nan = std::isnan(w.value) && std::isnan(g.value);
    if (!both_nan && !(std::fabs(w.value - g.value) <= allowed)) {
      ok = false;
    }
    CheckNear(w.value, g.value, allowed, what, file, line);
  }
  return ok;
}

// The old form against each split (WorldSplits() by default).
inline bool CompareWorld(const WorldScenario& s, const std::vector<Tolerance>& tolerances,
                         const std::vector<Split>& splits = WorldSplits(),
                         const char* file = __builtin_FILE(), int line = __builtin_LINE()) {
  const Recorder old = RunWorldOld(s);
  bool ok = true;
  for (const Split& split : splits) {
    const Recorder delta = RunWorldDelta(s, split);
    ok = CheckOutputs(old, delta, tolerances, split.label, file, line) && ok;
  }
  return ok;
}

// A car's body recorded under `name`: position, velocity and spin.
inline void RecordBody(Recorder& r, const std::string& name, const Car& car) {
  const vl::Vector& p = Position(car);
  const vl::Vector& v = Velocity(car);
  const vl::Vector& w = Spin(car);
  r.Add(name + ".pos.x", p.x);
  r.Add(name + ".pos.y", p.y);
  r.Add(name + ".pos.z", p.z);
  r.Add(name + ".vel.x", v.x);
  r.Add(name + ".vel.y", v.y);
  r.Add(name + ".vel.z", v.z);
  r.Add(name + ".spin.x", w.x);
  r.Add(name + ".spin.y", w.y);
  r.Add(name + ".spin.z", w.z);
}

}  // namespace unit_tests::collision_fixtures
