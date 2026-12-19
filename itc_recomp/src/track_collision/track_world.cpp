// The collision world's owner (docs/functions/collision-world.md): see
// track_collision.h.

#include "track_collision/track_collision.h"

#include "car_physics/car_physics.h"
#include "car_physics/float_ops.h"
#include "car_physics/step_scale.h"

#include "base/log.h"
#include "schema/car_physics.h"
#include "schema/collision_world.h"
#include "schema/minimap.h"
#include "schema/race_setup.h"
#include "schema/race_states.h"
#include "schema/race_world.h"
#include "schema/track_route.h"
#include "schema/vehicle.h"
#include "vehicle_accessors/vehicle_accessors.h"

#include <array>
#include <unordered_map>
#include <vector>

namespace track_collision {

using namespace car_physics::ops;
namespace cp = car_physics;
using G = schema::CollisionWorldGlobals;

uint32_t TimesThreePlus(uint32_t a, uint32_t b) {
  ITC_NATIVE_RUNNING("sub_8228F090 TimesThreePlus");
  return a * 3 + b;
}

uint32_t RaceRacerCount() {
  ITC_NATIVE_RUNNING("sub_821705F8 Race::RacerCount");
  return G::racers_manager().racer_count();
}

uint32_t RacersCarsCollide(uint32_t records) {
  ITC_NATIVE_RUNNING("sub_820FEFF8 Racers::CarsCollide");
  // r3 is the racers object at the race data's +48 (the measure's fault:
  // its car count is RaceData's +0x59610).
  const int32_t count = int32_t(schema::RaceData(records).fault_car_count());
  if (count == 1) {
    return 0;
  }
  for (int32_t i = 0; i < count; i++) {
    if ((schema::Car(records + 3936 * uint32_t(i)).flags() & 0x8) != 0) {
      return 0;
    }
  }
  return 1;
}

void TrackCollisionTick(uint32_t frame, const cp::CollisionGuestCall& guest) {
  ITC_NATIVE_RUNNING("sub_820FF050 TrackCollision::Tick");
  namespace va = vehicle_accessors;
  const uint32_t records = G::race_data().racer_records_address();
  double dt = double(G::tick_step());
  if (schema::TrackMesh(kMesh).state() != 2 || schema::TrackRoute(kRoute).state() != 2) {
    return;
  }
  const uint32_t collide = RacersCarsCollide(records);
  if (collide == 0) {
    dt = Lfs(kZero);
  }
  cp::CollisionWorldUpdate(dt, frame - 176, collide, guest);
  for (int32_t i = 0; i < int32_t(RaceRacerCount()); i++) {
    const schema::MinimapRacerEntry racer(guest::LoadU32(G::racers_manager().racers_address() + 4 * uint32_t(i)));
    const schema::Vehicle vehicle(va::VehicleGet(racer.vehicle_index()));
    const schema::VehicleStatus status(vehicle.status_address());
    uint32_t contact =
        schema::CollisionWorldObject(vehicle.collision_object()).first_contact().address;
    vehicle.set_collision_flags(0);
    while (contact != 0) {
      if (va::ContactObject(contact) != 0) {
        vehicle.set_collision_flags(vehicle.collision_flags() | 1);
      } else {
        va::ContactOtherObject(contact);
        vehicle.set_collision_flags(vehicle.collision_flags() | 2);
        Stfs(status.unknown_76_address(), double(va::ContactStrength(contact)));
      }
      contact = va::ContactNext(contact, 0xFFFFFFFF);
    }
    const uint32_t off_ground = status.unknown_80();
    if (vehicle.wheels_on_ground() == 0) {
      status.set_unknown_80(off_ground + 1);
      continue;
    }
    if (int32_t(off_ground) >= 10) {
      vehicle.set_collision_flags(vehicle.collision_flags() | 4);
      status.set_landing_ticks(status.unknown_80());
    }
    status.set_unknown_80(0);
  }
}

// Delta time's split of TrackCollision::Tick (docs/archived_docs/delta-time.md, step 2).

namespace {

// The tick's contacts (docs/archived_docs/delta-time.md, "The physics audit"): every
// world update throws the contact list away, and with delta time the world
// runs after every step while the tick's readers (the flags below, the hit
// sounds, the race states' damage and hit counts, the HUD) read only the
// last update's list. What the tick's updates found is kept here by
// collision object, from TrackCollisionWorldStep's updates until the next
// TrackCollisionFlags.
using ContactWords = std::array<uint32_t, schema::CollisionContact::kSize / 4>;
struct TickContacts {
  uint32_t bits = 0;  // the flags' 1 (an object) and 2 (the track)
  bool has_76 = false;
  double strength_76 = 0.0;  // status +76's strength (the original's rule), summed
  bool has_track = false, has_object = false;
  double track = 0.0;   // the first contact with flags 0xFF000000's strength, summed
  double object = 0.0;  // the first contact with flags 0x00FFFFFF's strength, summed
  std::vector<ContactWords> kept_object, kept_track;  // the latest update's, in list order
};
std::unordered_map<uint32_t, TickContacts> g_tick_contacts;

constexpr uint32_t kNextOffset = 68;  // the contact's next (+68)

ContactWords CopyContact(uint32_t contact) {
  ContactWords words{};
  const schema::CollisionContact c(contact);
  for (uint32_t i = 0; i < words.size(); i++) {
    words[i] = uint32_t(c.load_at(4 * i, 4));
  }
  return words;
}

// After one of TrackCollisionWorldStep's updates: the racers' contacts
// added to the tick's.
void NoteTickContacts() {
  namespace va = vehicle_accessors;
  for (int32_t i = 0; i < int32_t(RaceRacerCount()); i++) {
    const schema::MinimapRacerEntry racer(
        guest::LoadU32(G::racers_manager().racers_address() + 4 * uint32_t(i)));
    const schema::Vehicle vehicle(va::VehicleGet(racer.vehicle_index()));
    const uint32_t object = vehicle.collision_object();
    if (object == 0) {
      continue;
    }
    uint32_t contact = schema::CollisionWorldObject(object).first_contact().address;
    if (contact == 0) {
      continue;
    }
    TickContacts& tick = g_tick_contacts[object];
    std::vector<ContactWords> objects, track;
    bool has_76 = false;
    double strength_76 = 0.0;
    for (; contact != 0; contact = va::ContactNext(contact, 0xFFFFFFFF)) {
      if (va::ContactObject(contact) != 0) {
        tick.bits |= 1;
        objects.push_back(CopyContact(contact));
      } else {
        tick.bits |= 2;
        track.push_back(CopyContact(contact));
        has_76 = true;
        strength_76 = double(va::ContactStrength(contact));
      }
    }
    if (has_76) {
      tick.has_76 = true;
      tick.strength_76 += strength_76;
    }
    if (const uint32_t first = va::CollisionObjectFirstContact(object, 0xFF000000)) {
      tick.has_track = true;
      tick.track += double(va::ContactStrength(first));
    }
    if (const uint32_t first = va::CollisionObjectFirstContact(object, 0x00FFFFFF)) {
      tick.has_object = true;
      tick.object += double(va::ContactStrength(first));
    }
    if (!objects.empty()) {
      tick.kept_object = std::move(objects);
    }
    if (!track.empty()) {
      tick.kept_track = std::move(track);
    }
  }
}

// Before TrackCollisionFlags reads `object`'s contacts: a kind the last
// update didn't find but an earlier one of the tick did is put back into
// the world's contacts (the latest update's of that kind, ahead of the
// list), and the first contact of each reader's mask holds its strengths
// summed over the tick's updates: a sustained contact's (the force x the
// step) sums to the original's once-a-tick impulse, a crash keeps its own.
// The pool's entries go with the next world update, as the list does.
void RestoreTickContacts(uint32_t object, const TickContacts& tick) {
  namespace va = vehicle_accessors;
  bool live_object = false, live_track = false;
  for (uint32_t c = schema::CollisionWorldObject(object).first_contact().address; c != 0;
       c = va::ContactNext(c, 0xFFFFFFFF)) {
    (va::ContactObject(c) != 0 ? live_object : live_track) = true;
  }
  auto restore = [&](const std::vector<ContactWords>& kept) {
    for (size_t k = kept.size(); k-- > 0;) {
      const uint32_t contact = va::CollisionWorldNewContact();
      if (contact == 0) {
        return;
      }
      const schema::CollisionContact c(contact);
      for (uint32_t i = 0; i < kept[k].size(); i++) {
        if (4 * i != kNextOffset) {
          c.store_at(4 * i, 4, kept[k][i]);
        }
      }
      c.store_at(kNextOffset, 4, schema::CollisionWorldObject(object).first_contact().address);
      schema::CollisionWorldObject(object).set_first_contact(contact);
    }
  };
  if (!live_object) {
    restore(tick.kept_object);
  }
  if (!live_track) {
    restore(tick.kept_track);
  }
  uint32_t first_track = 0;
  if (tick.has_track) {
    first_track = va::CollisionObjectFirstContact(object, 0xFF000000);
    if (first_track != 0) {
      schema::CollisionContact(first_track).set_strength(float(tick.track));
    }
  }
  if (tick.has_object) {
    const uint32_t first = va::CollisionObjectFirstContact(object, 0x00FFFFFF);
    if (first != 0 && first != first_track) {
      schema::CollisionContact(first).set_strength(float(tick.object));
    }
  }
}

}  // namespace

void TrackCollisionWorldStep(double dt, uint32_t frame, const cp::CollisionGuestCall& guest) {
  const uint32_t records = G::race_data().racer_records_address();
  if (schema::TrackMesh(kMesh).state() != 2 || schema::TrackRoute(kRoute).state() != 2) {
    return;
  }
  // The update's share of the original's once-a-tick update (taken before
  // dt is zeroed for cars that don't collide), for the world's conversions
  // under the scope (car_physics/step_scale.h). Nothing the world reaches
  // reads the vehicle step's DeltaStep() conversions.
  cp::g_world_share = dt / double(G::tick_step());
  const uint32_t collide = RacersCarsCollide(records);
  if (collide == 0) {
    dt = Lfs(kZero);
  }
  {
    const cp::DeltaStepScope scaled;
    cp::CollisionWorldUpdate(dt, frame - 176, collide, guest);
  }
  NoteTickContacts();
}

void TrackCollisionClearTickContacts() {
  g_tick_contacts.clear();
  // The pairs' owed solve time is the old world's too (step_scale.h).
  cp::g_world_pairs_owed = 0.0;
}

void TrackCollisionFlags() {
  namespace va = vehicle_accessors;
  if (schema::TrackMesh(kMesh).state() != 2 || schema::TrackRoute(kRoute).state() != 2) {
    return;
  }
  for (int32_t i = 0; i < int32_t(RaceRacerCount()); i++) {
    const schema::MinimapRacerEntry racer(guest::LoadU32(G::racers_manager().racers_address() + 4 * uint32_t(i)));
    const schema::Vehicle vehicle(va::VehicleGet(racer.vehicle_index()));
    const schema::VehicleStatus status(vehicle.status_address());
    // The tick's contacts, kept over its world updates (above).
    const auto tick = g_tick_contacts.find(vehicle.collision_object());
    if (tick != g_tick_contacts.end()) {
      RestoreTickContacts(vehicle.collision_object(), tick->second);
    }
    uint32_t contact =
        schema::CollisionWorldObject(vehicle.collision_object()).first_contact().address;
    vehicle.set_collision_flags(0);
    while (contact != 0) {
      if (va::ContactObject(contact) != 0) {
        vehicle.set_collision_flags(vehicle.collision_flags() | 1);
      } else {
        va::ContactOtherObject(contact);
        vehicle.set_collision_flags(vehicle.collision_flags() | 2);
        Stfs(status.unknown_76_address(), double(va::ContactStrength(contact)));
      }
      contact = va::ContactNext(contact, 0xFFFFFFFF);
    }
    if (tick != g_tick_contacts.end()) {
      vehicle.set_collision_flags(vehicle.collision_flags() | tick->second.bits);
      if (tick->second.has_76) {
        Stfs(status.unknown_76_address(), tick->second.strength_76);
      }
    }
    const uint32_t off_ground = status.unknown_80();
    if (vehicle.wheels_on_ground() == 0) {
      status.set_unknown_80(off_ground + 1);
      continue;
    }
    if (int32_t(off_ground) >= 10) {
      vehicle.set_collision_flags(vehicle.collision_flags() | 4);
      status.set_landing_ticks(status.unknown_80());
    }
    status.set_unknown_80(0);
  }
  g_tick_contacts.clear();
}

uint32_t TrackCollisionResetWorld() {
  ITC_NATIVE_RUNNING("sub_820FEAF8 TrackCollision::ResetWorld");
  const uint32_t r3 = cp::CollisionWorldReset();
  constexpr uint32_t kBit25 = 0x02000000, kBit24 = 0x01000000, kBit26 = 0x04000000;
  const double zero = Lfs(kZero);
  cp::CollisionSurfaceSetC(kBit25, zero);
  cp::CollisionSurfaceSetC(kBit24, zero);
  cp::CollisionSurfaceSetC(kBit26, zero);
  cp::CollisionSurfaceSetD(kBit25, zero);
  const double one = Lfs(kOne);
  cp::CollisionSurfaceSetD(kBit24, one);
  cp::CollisionSurfaceSetD(kBit26, one);
  cp::CollisionSurfaceSetA(kBit25, zero);
  cp::CollisionSurfaceSetA(kBit24, double(G::half()));
  cp::CollisionSurfaceSetA(kBit26, double(G::quarter()));
  cp::CollisionSurfaceSetB(kBit25, zero);
  cp::CollisionSurfaceSetB(kBit24, zero);
  cp::CollisionSurfaceSetB(kBit26, zero);
  return r3;
}

}  // namespace track_collision
