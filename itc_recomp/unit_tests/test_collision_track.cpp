// The collision world's owner (track_collision/track_world.cpp):
// TrackCollision::Tick, the old once-a-tick world update with the racers'
// contact flags, against delta time's split, TrackCollisionWorldStep after
// every step (the world share, the scope, the tick's contacts noted) and
// TrackCollisionFlags once a tick (the kept contacts put back, the summed
// strengths, the flags, the off-ground counter); Racers::CarsCollide and
// Race::RacerCount. The world's queries answer from planes
// (fixtures_collision.h), the race's records are RaceRecords'.
//
// Cases named "..._step_dependence" found the delta form really different
// from the old: their failing checks are the finding.

#include "unit_tests/fixtures_collision.h"

namespace unit_tests {
namespace {

using namespace collision_fixtures;

schema::Vehicle Veh(const Car& car) {
  return schema::Vehicle(car.vehicle);
}
schema::VehicleStatus Status(const Car& car) {
  return schema::VehicleStatus(Veh(car).status_address());
}

// The tick's outputs the readers see: the flags, the status' contact
// strength (+76), its off-ground count (+80) and landing ticks (+72), and
// the first contact's strength of each reader's mask (track 0xFF000000,
// objects 0x00FFFFFF; -1 for none).
void RecordFlags(Recorder& r, const std::string& name, const Car& car) {
  r.Add(name + ".flags", double(Veh(car).collision_flags()));
  r.Add(name + ".strength76", double(Status(car).unknown_76()));
  r.Add(name + ".off_ground", double(Status(car).unknown_80()));
  r.Add(name + ".landing", double(Status(car).landing_ticks()));
  const uint32_t object = ObjectOf(car);
  const uint32_t track = va::CollisionObjectFirstContact(object, 0xFF000000);
  const uint32_t other = va::CollisionObjectFirstContact(object, 0x00FFFFFF);
  r.Add(name + ".track_strength", track ? double(va::ContactStrength(track)) : -1.0);
  r.Add(name + ".object_strength", other ? double(va::ContactStrength(other)) : -1.0);
}

void ResetStatus(const Car& car) {
  Veh(car).set_collision_flags(0);
  Status(car).set_unknown_76(0.0f);
  Status(car).set_unknown_80(0);
  Status(car).set_landing_ticks(0);
}

// --- Not loaded, not colliding ---

// The mesh or the route not loaded (state other than 2): Tick, WorldStep
// and Flags do nothing (no world update: the box keeps falling into the
// ground plane untouched; no flags written). Exact either way.
TEST(collision_track_not_loaded) {
  for (int which = 0; which < 2; which++) {
    WorldPlanes planes;
    planes.grounds.push_back({0.0f, 1.0f, 0.0f, 0.0f, 0x04000000, 7});
    Car a;
    std::vector<Car*> cars = {&a};
    a = MakeCar({}, 0);
    RaceRecords race(cars);
    (which == 0 ? race.SetMeshState(1) : race.SetRouteState(0));
    WorldScenario s;
    s.planes = &planes;
    s.via = Via::kTrack;
    s.ticks = 2;
    s.setup = [&] {
      a = MakeCar({}, 0);
      SetCarBox(a);
      PlaceBox(a, 0.0f, 0.40f, 0.0f, 0.0f, 0.0f, -1.0f, 0.0f);
      ResetStatus(a);
      Veh(a).set_collision_flags(0x40);
    };
    s.move = [&](double dt) { Drift(a, dt); };
    s.record = [&](Recorder& r) {
      RecordBody(r, "a", a);
      r.Add("a.flags", double(Veh(a).collision_flags()));
    };
    CompareWorld(s, {{"a.pos", 2e-6, "untouched: free motion, float sums"},
                     {"a.vel", 1e-6, "untouched"},
                     {"a.spin", 0.0, "untouched"},
                     {"a.flags", 0.0, "not written: the 0x40 set before stays"}});
    CHECK_EQ(Veh(a).collision_flags(), 0x40u, which == 0 ? "mesh not loaded" : "route not loaded");
  }
}

// Racers::CarsCollide: one car in the race, or a car with flag 0x8, makes
// the world's step 0.0 (no pairs solved: two overlapping boxes aren't
// pushed apart), the planes still collided (CollideAll). The world share is
// taken before the step is zeroed. The same in both forms: the pair's
// push-out never runs, and the ground holds the boxes the same way.
TEST(collision_track_cars_dont_collide) {
  for (int which = 0; which < 2; which++) {
    WorldPlanes planes;
    planes.grounds.push_back({0.0f, 1.0f, 0.0f, 0.0f, 0x04000000, 7});
    Car a, b;
    a = MakeCar({}, 0);
    b = MakeCar({}, 1);
    std::vector<Car*> cars = {&a, &b};
    RaceRecords race(cars);
    if (which == 0) {
      race.SetCarCount(1);
    } else {
      race.SetCarFlags(1, 0x8);
    }
    CHECK_EQ(track_collision::RacersCarsCollide(race.records()), 0u, "Racers::CarsCollide: no");
    CHECK_EQ(track_collision::RaceRacerCount(), 2u, "Race::RacerCount");
    WorldScenario s;
    s.planes = &planes;
    s.via = Via::kTrack;
    s.ticks = 2;
    s.setup = [&] {
      a = MakeCar({}, 0);
      b = MakeCar({}, 1);
      SetCarBox(a);
      SetCarBox(b);
      PlaceBox(a, 0.0f, 0.44f, 0.0f, 0.0f, 0, 0, 0, true);
      PlaceBox(b, 1.0f, 0.44f, 0.5f, 0.0f, 0, 0, 0, true);
      ResetStatus(a);
      ResetStatus(b);
      Veh(a).set_wheels_on_ground(4);
      Veh(b).set_wheels_on_ground(4);
    };
    s.record = [&](Recorder& r) {
      RecordBody(r, "a", a);
      RecordBody(r, "b", b);
      r.Add("a.flags", double(Veh(a).collision_flags()));
      r.Add("clock", double(LoadF(schema::CarPhysicsGlobals::pair_clock_address())));
    };
    s.move = [&](double dt) {
      Drift(a, dt);
      Drift(b, dt);
    };
    // Resting under gravity: the velocity left is the restitution's hop
    // (e g h, a found step dependence: collision_world_resting_on_ground_
    // step_dependence), so the velocities are compared within e g / 30.
    CompareWorld(s, {{"a.pos", 1e-4, "the ground's push-out only (no pair): the same plane"},
                     {"b.pos", 1e-4, "as a.pos"},
                     {"a.vel", 0.0165, "at rest on the plane but for the hop (e g / 30)"},
                     {"b.vel", 0.0165, "as a.vel"},
                     {"a.spin", 1e-4, "symmetric"},
                     {"b.spin", 1e-4, "symmetric"},
                     {"a.flags", 0.0, "the track bit (2) either way"},
                     {"clock", 0.0, "the pairs' clock untouched (no SolvePairs)"}});
    CHECK_EQ(Veh(a).collision_flags(), 2u, "the ground's contact: the track bit");
  }
  // Two cars, none flagged: they collide.
  Car a = MakeCar({}, 0), b = MakeCar({}, 1);
  std::vector<Car*> cars = {&a, &b};
  RaceRecords race(cars);
  CHECK_EQ(track_collision::RacersCarsCollide(race.records()), 1u, "Racers::CarsCollide: yes");
}

// --- The flags and the kept contacts ---

// A box resting on the ground under gravity for 6 ticks (wheels on the
// ground): every update has a track contact. The flags (2), and the
// strengths the readers see: once a tick, the impulse that cancels a tick's
// gravity (m g / 30); with the world after every step each update's is a
// step's (m g h), summed over the tick by TrackCollisionWorldStep to the
// same m g / 30. The restitution's hop (test_collision_world.cpp, a found
// step dependence) moves the impulse by e (5%): the strengths are compared
// within 6%.
TEST(collision_track_resting_strength) {
  WorldPlanes planes;
  planes.grounds.push_back({0.0f, 1.0f, 0.0f, 0.0f, 0x04000000, 7});
  Car a = MakeCar({}, 0);
  std::vector<Car*> cars = {&a};
  RaceRecords race(cars);
  WorldScenario s;
  s.planes = &planes;
  s.via = Via::kTrack;
  s.ticks = 6;
  s.setup = [&] {
    a = MakeCar({}, 0);
    SetCarBox(a);
    PlaceBox(a, 0.0f, 0.44f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, true);
    ResetStatus(a);
    Veh(a).set_wheels_on_ground(4);
  };
  s.move = [&](double dt) { Drift(a, dt); };
  s.record = [&](Recorder& r) {
    RecordFlags(r, "a", a);
    r.Add("a.pos.y", Position(a).y);
  };
  CompareWorld(s, {{"a.flags", 0.0, "the track bit either way"},
                   {"a.strength76", 0.0, "a relative tolerance below", 0.06},
                   {"a.track_strength", 0.0, "summed steps' impulses = the tick's; e's 5%", 0.06},
                   {"a.object_strength", 0.0, "a track contact's flags meet 0x00FFFFFF? no: -1"},
                   {"a.off_ground", 0.0, "on the ground: 0"},
                   {"a.landing", 0.0, "never set"},
                   {"a.pos.y", 1e-4, "held on the plane"}});
  CHECK(Veh(a).collision_flags() == 2, "resting: the track bit");
}

// Two boxes crashing head-on (each its own racer): the object bit (1) and
// the object contact's strength. A crash's impulse is its own
// (velocity-based), found in one update of either form; later updates in
// contact add their (small) impulses to the delta form's sum. Within 10%.
//
// Found by the unit tests and fixed: the crash's strength the tick's readers
// saw was ~41% to ~50% higher (4,751 once a tick against 6,725 at 2 x 1/60
// and 7,110 at 33 steps): the pair's response is spread over the solves in
// contact (the closing speed 12 -> 3.8 -> 0.3 m/s over three ticks once a
// tick), and the delta form's later updates within the tick took more of it,
// all summed into this tick's strength. With the pairs solved once per 1/30
// s the tick's one object contact is the old form's.
TEST(collision_track_crash_flags) {
  WorldPlanes planes;
  Car a = MakeCar({}, 0), b = MakeCar({}, 1);
  std::vector<Car*> cars = {&a, &b};
  RaceRecords race(cars);
  WorldScenario s;
  s.planes = &planes;
  s.via = Via::kTrack;
  s.ticks = 1;
  s.setup = [&] {
    a = MakeCar({}, 0);
    b = MakeCar({}, 1);
    SetCarBox(a);
    SetCarBox(b);
    PlaceBox(a, -2.25f, 2.0f, 0.0f, 0.0f, 6.0f, 0.0f, 0.0f);
    PlaceBox(b, 2.25f, 2.0f, 0.0f, 0.0f, -6.0f, 0.0f, 0.0f);
    ResetStatus(a);
    ResetStatus(b);
    Veh(a).set_wheels_on_ground(4);
    Veh(b).set_wheels_on_ground(4);
  };
  s.move = [&](double dt) {
    Drift(a, dt);
    Drift(b, dt);
  };
  s.record = [&](Recorder& r) {
    RecordFlags(r, "a", a);
    RecordFlags(r, "b", b);
  };
  CompareWorld(s, {{"a.flags", 0.0, "the object bit either way"},
                   {"b.flags", 0.0, "as a"},
                   {"a.strength76", 0.0, "no track contact: never written"},
                   {"b.strength76", 0.0, "as a"},
                   {"a.track_strength", 0.0, "none: -1"},
                   {"b.track_strength", 0.0, "none: -1"},
                   {"a.object_strength", 0.0, "the crash's impulse, summed over the updates", 0.10},
                   {"b.object_strength", 0.0, "as a", 0.10},
                   {"a.off_ground", 0.0, "0"},
                   {"b.off_ground", 0.0, "0"},
                   {"a.landing", 0.0, "0"},
                   {"b.landing", 0.0, "0"}});
}

// A contact only early in the tick: the box falls onto the ground and the
// wall pushes it away, so the delta form's last update finds no contact; the
// tick's contacts (noted by TrackCollisionWorldStep) are put back by
// TrackCollisionFlags, a kind the last update lacks, so the readers see the
// tick's hit as the old form does (its one update found it). The box
// bounces off a wall plane at 8 m/s with e = 1 (C set to 1.9): gone before
// the tick ends.
TEST(collision_track_early_contact_kept) {
  WorldPlanes planes;
  planes.walls.push_back({-1.0f, 0.0f, 0.0f, -5.0f, 0x01000000, 9});
  Car a = MakeCar({}, 0);
  std::vector<Car*> cars = {&a};
  RaceRecords race(cars);
  cp::CollisionSurfaceSetC(0x01000000, 1.9);
  WorldScenario s;
  s.planes = &planes;
  s.via = Via::kTrack;
  s.setup = [&] {
    a = MakeCar({}, 0);
    SetCarBox(a);
    PlaceBox(a, 2.78f, 2.0f, 0.0f, 0.0f, 8.0f, 0.0f, 0.0f);
    ResetStatus(a);
    Veh(a).set_wheels_on_ground(4);
  };
  s.move = [&](double dt) { Drift(a, dt); };
  s.record = [&](Recorder& r) {
    RecordFlags(r, "a", a);
    r.Add("a.contacts", double(Contacts(ObjectOf(a)).size()));
  };
  CompareWorld(s, {{"a.flags", 0.0, "the track bit kept for the tick"},
                   {"a.strength76", 0.0, "the impact's impulse (velocity-based)", 0.02},
                   {"a.track_strength", 0.0, "as strength76", 0.02},
                   {"a.object_strength", 0.0, "none: -1"},
                   {"a.contacts", 0.0, "the hit's contacts, restored (the latest update's)"},
                   {"a.off_ground", 0.0, "0"},
                   {"a.landing", 0.0, "0"}});
  RestoreSurfaces();
}

// A car and a wall at once, then only the car: both kinds noted, the last
// update's object contact live, the track's restored, and the first contact
// of each mask holding its kind's summed strength (the track's restored
// entry ahead of the list, the object's live one). Compared with 10% on the
// strengths (impulses, velocity-based, plus the later updates' small ones).
TEST(collision_track_both_kinds) {
  WorldPlanes planes;
  planes.walls.push_back({0.0f, 0.0f, -1.0f, -1.3f, 0x01000000, 9});
  Car a = MakeCar({}, 0), b = MakeCar({}, 1);
  std::vector<Car*> cars = {&a, &b};
  RaceRecords race(cars);
  WorldScenario s;
  s.planes = &planes;
  s.via = Via::kTrack;
  s.setup = [&] {
    a = MakeCar({}, 0);
    b = MakeCar({}, 1);
    SetCarBox(a);
    SetCarBox(b);
    PlaceBox(a, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 6.0f);
    PlaceBox(b, 0.0f, 2.0f, -1.75f, 0.0f, 0.0f, 0.0f, 6.0f);
    ResetStatus(a);
    ResetStatus(b);
    Veh(a).set_wheels_on_ground(4);
    Veh(b).set_wheels_on_ground(4);
  };
  s.move = [&](double dt) {
    Drift(a, dt);
    Drift(b, dt);
  };
  s.record = [&](Recorder& r) {
    RecordFlags(r, "a", a);
    RecordFlags(r, "b", b);
  };
  CompareWorld(s, {{"a.flags", 0.0, "the bits ORed over the tick"},
                   {"b.flags", 0.0, "as a"},
                   {"a.strength76", 0.0, "impulses", 0.10},
                   {"b.strength76", 0.0, "impulses", 0.10},
                   {"a.track_strength", 0.0, "impulses", 0.10},
                   {"b.track_strength", 0.0, "impulses", 0.10},
                   {"a.object_strength", 0.0, "impulses", 0.10},
                   {"b.object_strength", 0.0, "impulses", 0.10},
                   {"a.off_ground", 0.0, "0"},
                   {"b.off_ground", 0.0, "0"},
                   {"a.landing", 0.0, "0"},
                   {"b.landing", 0.0, "0"}});
}

// The off-ground counter (+80): counted once a tick while no wheel is on
// the ground (12 ticks), then on landing, past 10, the landing bit (4) and
// +72 = the count, +80 back to 0. Once a tick in both forms (Flags runs
// once a tick): exact.
TEST(collision_track_landing_counter) {
  WorldPlanes planes;
  Car a = MakeCar({}, 0);
  std::vector<Car*> cars = {&a};
  RaceRecords race(cars);
  for (int airborne : {12, 5}) {
    WorldScenario s;
    s.planes = &planes;
    s.via = Via::kTrack;
    s.ticks = airborne + 1;
    int tick = 0;
    s.setup = [&] {
      tick = 0;
      a = MakeCar({}, 0);
      SetCarBox(a);
      PlaceBox(a, 0.0f, 5.0f, 0.0f, 0.0f, 0, 0, 0);
      ResetStatus(a);
      Veh(a).set_wheels_on_ground(0);
    };
    // The wheels on the ground from tick `airborne` on (`move` runs before
    // each update; the tick it's in from the game time so far).
    auto old_move = [&](double) { Veh(a).set_wheels_on_ground(tick >= airborne ? 4 : 0); };
    s.record = [&](Recorder& r) { RecordFlags(r, "a", a); };
    double game_time = 0.0;
    s.move = [&](double dt) {
      tick = int(game_time / TickDt() + 1e-3);  // the tick this update is in
      game_time += dt;
      old_move(dt);
    };
    s.setup = [&, setup = s.setup] {
      game_time = 0.0;
      setup();
    };
    CompareWorld(s, {{"a.", 0.0, "counted once a tick in both forms: exact"}});
    if (airborne == 12) {
      CHECK_EQ(Veh(a).collision_flags() & 4u, 4u, "landed after 12 ticks: the landing bit");
      CHECK_EQ(Status(a).landing_ticks(), 12u, "the landing ticks: the count");
    } else {
      CHECK_EQ(Veh(a).collision_flags() & 4u, 0u, "5 ticks: no landing bit");
    }
  }
}

}  // namespace
}  // namespace unit_tests
