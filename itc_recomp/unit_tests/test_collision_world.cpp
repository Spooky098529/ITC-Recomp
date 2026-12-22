// The collision world's update (car_physics/collision_world.cpp:
// CollisionWorld::Update, SolvePairs with the pair clock and the push-out
// shares, CollideAll, Collide, CollisionObject::Respond and
// CollisionRecords::Merge), the old once-a-tick world (1/30) against delta
// time's world after every step (2 x 1/60, 4 x 1/120, 8 x 1/240, 33 steps
// and 7 ms + the rest; fixtures_collision.h, "The world's forms").
//
// The cars are free boxes (4.4 x 1.0 x 1.7 m, SetCarBox) moved between
// updates by RigidBody::Integrate; the world's two queries answer from flat
// planes (WorldPlanes): a ground's hits carry 0x04000000 and a wall's
// 0x01000000, as TrackCollision::GroundHits' and WallHits' do.
//
// Cases named "..._step_dependence" found the delta form really different
// from the old (the physics depends on the world's step, not the test):
// their failing checks are the finding, kept as they are. None is left: the
// crashes' were fixed (the pairs solved once per 1/30 s), the wall scrape's
// is friction's lever arm at the penetrated corner (not a conversion).

#include "unit_tests/fixtures_collision.h"

#include "car_physics/float_ops.h"

namespace unit_tests {
namespace {

using namespace collision_fixtures;

struct TwoCars {
  Car a, b;
};

void RecordContacts(Recorder& r, const std::string& name, const Car& car) {
  const std::vector<ContactInfo> contacts = Contacts(ObjectOf(car));
  uint32_t flags = 0;
  for (const ContactInfo& c : contacts) {
    flags |= c.flags;
  }
  r.Add(name + ".contact.any", contacts.empty() ? 0.0 : 1.0);
  r.Add(name + ".contact.flags", double(flags));
}

double PairNextCheck() {
  const uint32_t world = schema::CarPhysicsGlobals::collision_world().address;
  return double(schema::CollisionPair(schema::CollisionWorld(world).pairs().address).next_check());
}
double PairClock() {
  return double(LoadF(schema::CarPhysicsGlobals::pair_clock_address()));
}
double LastStep() {
  return double(LoadF(schema::CarPhysicsGlobals::last_step_address()));
}

// --- Free motion and the pair clock ---

// Two boxes 20 m apart moving side by side: the pair is due (ResetTransform
// marks the objects moved) but CollisionPair::NextCheckTime puts its next
// check past the step (`next < clock + step` false), so nothing is solved;
// later updates find it not due (the clock under +28) until the clock
// passes it, when it's worked out again. The bodies' motion is
// RigidBody::Integrate's (linear without forces: the same to rounding), the
// clock sums the steps (float), and each next check is the clock when it was
// worked out plus the time the gap takes at the speed caps: that time is the
// same either way (when the checks fall depends on the updates, by design).
TEST(collision_world_apart_no_contact) {
  WorldPlanes planes;
  TwoCars c;
  WorldScenario s;
  s.planes = &planes;
  s.ticks = 3;
  double checked_at = 0.0, last_next = -1.0;
  s.after_update = [&] {
    if (PairNextCheck() != last_next) {
      last_next = PairNextCheck();
      checked_at = PairClock();
    }
  };
  s.setup = [&] {
    checked_at = 0.0;
    last_next = -1.0;
    c.a = MakeCar({}, 0);
    c.b = MakeCar({}, 1);
    SetCarBox(c.a);
    SetCarBox(c.b);
    PlaceBox(c.a, 0.0f, 2.0f, 0.0f, 0.0f, 5.0f, 0.0f, 0.0f);
    PlaceBox(c.b, 0.0f, 2.0f, 20.0f, 0.0f, 5.0f, 0.0f, 0.0f);
  };
  s.move = [&](double dt) {
    Drift(c.a, dt);
    Drift(c.b, dt);
  };
  s.record = [&](Recorder& r) {
    RecordBody(r, "a", c.a);
    RecordBody(r, "b", c.b);
    RecordContacts(r, "a", c.a);
    r.Add("clock", PairClock());
    r.Add("next_check", PairNextCheck() - checked_at);
  };
  CompareWorld(s, {{"a.pos", 2e-5, "Integrate's v x dt summed in floats (33 steps: ~33 ulp of 1.5 m)"},
                   {"b.pos", 2e-5, "as a.pos"},
                   {"a.vel", 1e-6, "no force: momentum x inverse mass, rounding"},
                   {"b.vel", 1e-6, "as a.vel"},
                   {"a.spin", 0.0, "no torque: zero"},
                   {"b.spin", 0.0, "no torque: zero"},
                   {"a.contact", 0.0, "none either way"},
                   {"clock", 1e-6, "the steps summed in floats against 3 x 1/30"},
                   {"next_check", 1e-5, "(gap - radii) / caps: the same geometry; float"}});
  // The last step (0x826C2D84) is the solve's: delta time's world solves the
  // pairs once per 1/30 s (step_scale.h, g_world_pairs_owed) with the time
  // owed since the last solve, the tick's, as the old form's.
  RunWorldDelta(s, WorldSplits()[1]);
  CHECK_NEAR(LastStep(), TickDt(), 1e-8, "the last step is the solve's: a tick");
}

// The clock wraps past 3,600 s (each pair's +28 wrapped with it): from
// 3,599.99 one tick takes it over in both forms. Near 3,600 a float's ulp
// is 2.4e-4 s, so each addition rounds by up to half of that. Delta time's
// world adds to the clock once per solve (once per 1/30 s, the time owed),
// so it rounds as the old form does; the tolerance (33 half-ulps) is the
// bound for an addition each step.
TEST(collision_world_pair_clock_wraps) {
  WorldPlanes planes;
  TwoCars c;
  WorldScenario s;
  s.planes = &planes;
  s.setup = [&] {
    c.a = MakeCar({}, 0);
    c.b = MakeCar({}, 1);
    SetCarBox(c.a);
    SetCarBox(c.b);
    PlaceBox(c.a, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    PlaceBox(c.b, 0.0f, 2.0f, 30.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    // Not moved, so the pair keeps its +28 unless due.
    Obj(c.a).set_moved(0);
    Obj(c.b).set_moved(0);
  };
  s.record = [&](Recorder& r) {
    r.Add("clock", PairClock());
    r.Add("next_check", PairNextCheck());
  };
  auto run = [&](bool old, const Split& split) {
    s.setup();
    ResetWorldClock();
    StoreF(schema::CarPhysicsGlobals::pair_clock_address(), 3599.99f);
    const uint32_t world = schema::CarPhysicsGlobals::collision_world().address;
    schema::CollisionPair(schema::CollisionWorld(world).pairs().address).set_next_check(3700.0f);
    const auto guest = planes.Guest();
    if (old) {
      OldWorldUpdate(TickDt(), guest);
    } else {
      for (double h : split.steps) {
        DeltaWorldUpdate(h, guest);
      }
    }
    cp::g_world_share = 1.0;
    Recorder r;
    s.record(r);
    return r;
  };
  const Recorder old = run(true, {});
  CHECK_NEAR(old.values()[0].value, 3599.99f + float(TickDt()) - 3600.0f, 2.5e-4,
             "the old clock wrapped");
  CHECK_NEAR(old.values()[1].value, 100.0, 2.5e-4, "the pair's +28 wrapped with it");
  for (const Split& split : WorldSplits()) {
    CheckOutputs(old, run(false, split),
                 {{"clock", 33 * 1.25e-4, "33 float additions near 3,600 (half-ulp 1.2e-4 each)"},
                  {"next_check", 0.0, "wrapped once by the same 3,600, not due"}},
                 split.label);
  }
}

// A pair that is due by its clock alone (its +28 at or under the clock,
// neither object moved) is tested again (CollisionPair::NextCheckTime). The
// pair's objects with no queries (+272) put the next check at clock + step
// (no sphere test): the step is the solve's, a tick in both forms (delta
// time's world solves the pairs once per 1/30 s with the time owed), so the
// next check is one tick ahead either way; the clock agrees.
TEST(collision_world_pair_due_by_clock) {
  WorldPlanes planes;
  TwoCars c;
  for (int variant = 0; variant < 3; variant++) {
    WorldScenario s;
    s.planes = &planes;
    double first_clock = -1.0;
    double last_next = -1.0;
    s.after_update = [&] {
      // The clock when the next check was last worked out (a solve).
      if (PairNextCheck() != last_next) {
        last_next = PairNextCheck();
        first_clock = PairClock();
      }
    };
    s.setup = [&] {
      first_clock = -1.0;
      last_next = -1.0;
      c.a = MakeCar({}, 0);
      c.b = MakeCar({}, 1);
      SetCarBox(c.a);
      SetCarBox(c.b);
      PlaceBox(c.a, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
      PlaceBox(c.b, 0.0f, 2.0f, 30.0f, 0.0f, 0.0f, 0.0f, 0.0f);
      Obj(c.a).set_moved(0);
      Obj(c.b).set_moved(0);
      if (variant == 1) {
        Obj(c.b).set_no_queries(1);  // NextCheckTime: clock + step; CollideAll skips it
      } else if (variant == 2) {
        // Both speed caps 0 (RigidBody::Float48): clock + step.
        c.a.rb->speed_cap = 0.0f;
        c.b.rb->speed_cap = 0.0f;
      }
    };
    s.record = [&](Recorder& r) {
      r.Add("clock", PairClock());
      // The next check less the clock: a tick ahead (variants 1 and 2: due
      // every solve), or the time to touch from when it was last worked out
      // (variant 0).
      r.Add("ahead", PairNextCheck() - (variant == 0 ? first_clock : PairClock()));
    };
    if (variant == 0) {
      CompareWorld(s, {{"clock", 1e-6, "float sums of the steps"},
                       {"ahead", 1e-5, "(gap - radii) / caps: the same geometry"}});
    } else {
      const Recorder old = RunWorldOld(s);
      CHECK_NEAR(old.values()[1].value, TickDt(), 1e-6, "old: one tick ahead");
      for (const Split& split : WorldSplits()) {
        const Recorder delta = RunWorldDelta(s, split);
        CHECK_NEAR(delta.values()[0].value, old.values()[0].value, 1e-6, "clock [" + split.label + "]");
        CHECK_NEAR(delta.values()[1].value, TickDt(), 1e-6,
                   "delta: one tick ahead (the solve's step) [" + split.label + "]");
      }
    }
  }
}

// --- Cars against each other ---

// A head-on crash at 12 m/s closing (6 m/s each, 0.1 m apart): the pair's
// impact (CollisionPair::Solve's FindImpact), push-outs and impulses
// (CollisionPair::Respond), the objects' accumulated pushes applied at the
// update's end, over 4 ticks (the boxes part after ~3). Symmetric: each form
// conserves momentum exactly (checked apart). Expected to agree: the impulse
// is velocity-based, so the rebound along x should match to ~1% of the
// closing speed (0.06 m/s), and the positions to 1 cm (the overlap resolved
// to touching either way, the rebound's drift under 1 cm a tick); the
// lateral parts (y, z, spins) come only from which corner the narrow phase
// picks in a face-to-face contact: 0.05 m/s and 0.1 rad/s.
//
// Found by the unit tests and fixed: the rebound along x was ~-0.21 m/s
// with the world after every step (all splits) against -0.158 m/s once a
// tick. The response is spread over the solves while the boxes still touch
// (6 -> 1.89 -> 0.17 -> -0.158 m/s once a tick), and a solve every update
// settled it faster. Delta time's world now solves the pairs once per 1/30 s
// (step_scale.h, g_world_pairs_owed) with each box's move since the last
// solve (collision_world.cpp, SolveBox): the same solves as the old form.
// The lateral parts are a tie (a face-to-face contact's corner): +-0.0296
// m/s whose sign flips with the positions' float rounding (the uneven split),
// so their tolerance is twice that.
TEST(collision_world_head_on_crash) {
  WorldPlanes planes;
  TwoCars c;
  WorldScenario s;
  s.planes = &planes;
  s.ticks = 4;
  s.setup = [&] {
    c.a = MakeCar({}, 0);
    c.b = MakeCar({}, 1);
    SetCarBox(c.a);
    SetCarBox(c.b);
    PlaceBox(c.a, -2.25f, 2.0f, 0.0f, 0.0f, 6.0f, 0.0f, 0.0f);
    PlaceBox(c.b, 2.25f, 2.0f, 0.0f, 0.0f, -6.0f, 0.0f, 0.0f);
  };
  s.move = [&](double dt) {
    Drift(c.a, dt);
    Drift(c.b, dt);
  };
  s.record = [&](Recorder& r) {
    RecordBody(r, "a", c.a);
    RecordBody(r, "b", c.b);
    r.Add("momentum.x", double(Velocity(c.a).x) + double(Velocity(c.b).x));
  };
  CompareWorld(s, {{"a.pos", 0.01, "touching either way; rebound drift under 1 cm a tick"},
                   {"b.pos", 0.01, "as a.pos"},
                   {"a.vel.x", 0.06, "velocity-based impulse: 1% of the 12 m/s closing"},
                   {"b.vel.x", 0.06, "as a.vel.x"},
                   {"a.vel", 0.065, "lateral: the corner picked in a face-to-face contact, a "
                                    "tie: +-0.0296 m/s either sign"},
                   {"b.vel", 0.065, "as a.vel"},
                   {"a.spin", 0.1, "as a.vel"},
                   {"b.spin", 0.1, "as a.vel"},
                   {"momentum", 1e-5, "equal masses, equal and opposite impulses"}});
}

// The crash at steps longer than a tick (the solve given the step's time):
// the boxes stop each other and part, none passing through, the momentum kept.
TEST(collision_world_head_on_crash_long_steps) {
  WorldPlanes planes;
  for (float speed : {6.0f, 20.0f}) {
    for (double dt : {1.0 / 50, 1.0 / 30, 0.05, 1.0 / 15}) {
      TwoCars c;
      WorldScenario s;
      s.planes = &planes;
      s.ticks = 12;
      s.setup = [&] {
        c.a = MakeCar({}, 0);
        c.b = MakeCar({}, 1);
        SetCarBox(c.a);
        SetCarBox(c.b);
        PlaceBox(c.a, -2.25f, 2.0f, 0.0f, 0.0f, speed, 0.0f, 0.0f);
        PlaceBox(c.b, 2.25f, 2.0f, 0.0f, 0.0f, -speed, 0.0f, 0.0f);
      };
      s.move = [&](double h) {
        Drift(c.a, h);
        Drift(c.b, h);
      };
      s.record = [&](Recorder& r) { RecordBody(r, "a", c.a); };
      RunWorldDelta(s, Split{"one", {dt}});
      const std::string at = std::format(" at {} m/s each, {:.1f} ms", speed, dt * 1000);
      CHECK(Position(c.a).x < Position(c.b).x - 4.0f, "still apart, not through each other" + at);
      CHECK(Velocity(c.a).x <= 0.0f && Velocity(c.a).x > -0.1f * speed,
            std::format("A's rebound{}: {}", at, Velocity(c.a).x));
      CHECK_NEAR(double(Velocity(c.a).x) + double(Velocity(c.b).x), 0.0, 1e-4, "the momentum" + at);
    }
  }
}

// The same crash with B's body fixed (RigidBody's byte +0): Respond's push
// moves only A (B's share -1, push_b off), and B stays put, exactly, in both
// forms. A's impulse isn't compared: RigidBody::ContactImpulseWith leaves a
// fixed body's term as the stack's words (the original's), so A's response
// against a fixed body depends on what the stack held (no fixed body takes
// part in a pair in play: the cars' bodies aren't fixed).
TEST(collision_world_crash_into_fixed_box) {
  WorldPlanes planes;
  TwoCars c;
  WorldScenario s;
  s.planes = &planes;
  s.ticks = 4;
  s.setup = [&] {
    c.a = MakeCar({}, 0);
    c.b = MakeCar({}, 1);
    SetCarBox(c.a);
    SetCarBox(c.b);
    PlaceBox(c.a, -2.25f, 2.0f, 0.0f, 0.0f, 6.0f, 0.0f, 0.0f);
    PlaceBox(c.b, 2.25f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    c.b.rb->fixed = 1;
  };
  s.move = [&](double dt) {
    Drift(c.a, dt);
    Drift(c.b, dt);
  };
  s.record = [&](Recorder& r) {
    RecordBody(r, "b", c.b);
  };
  CompareWorld(s, {{"b.", 0.0, "fixed: never moved or pushed"}});
  CHECK(c.b.rb->fixed == 1, "B still fixed");
}

// A at an angle (30 degrees) into B's side, B's push-out bits not meeting
// A's groups (only A pushed out), A's response bits not meeting B's (only B
// takes the impulse): Respond's one-sided branches, a corner-first impact.
// Expected as the crash: 1% of 6 m/s, 2 cm.
//
// Found by the unit tests and fixed (as the head-on crash): B was pushed far
// harder with the world after every step (its z velocity 1.89 m/s once a
// tick, 2.94 at 2 x 1/60, 4.67 at 33 steps): A takes no impulse, so it keeps
// driving into B, and each solve that found them overlapping gave B another
// impulse. The pairs are now solved once per 1/30 s. (The cars' response
// bits are all set in play: this one-sided pair is the response's math, not
// a case seen in a race.)
TEST(collision_world_one_sided_pair) {
  WorldPlanes planes;
  TwoCars c;
  WorldScenario s;
  s.planes = &planes;
  s.ticks = 3;
  s.setup = [&] {
    c.a = MakeCar({}, 0);
    c.b = MakeCar({}, 1);
    SetCarBox(c.a);
    SetCarBox(c.b);
    PlaceBox(c.a, 0.0f, 2.0f, -2.95f, 0.5236f, 0.0f, 0.0f, 6.0f);
    PlaceBox(c.b, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    Obj(c.b).set_push_out_bits(0);   // B never pushed out of A
    Obj(c.a).set_response_bits(0);  // A takes no impulse
  };
  s.move = [&](double dt) {
    Drift(c.a, dt);
    Drift(c.b, dt);
  };
  s.record = [&](Recorder& r) {
    RecordBody(r, "a", c.a);
    RecordBody(r, "b", c.b);
  };
  CompareWorld(s, {{"a.pos", 0.02, "the push-out after a corner impact: up to a step's overlap"},
                   {"b.pos", 0.02, "as a.pos"},
                   {"a.vel", 0.06, "1% of 6 m/s"},
                   {"b.vel", 0.06, "1% of 6 m/s"},
                   {"a.spin", 0.1, "the corner picked"},
                   {"b.spin", 0.1, "the corner picked"}});
}

// --- The push-out shares (SolvePairs' second pass) ---

// B resting 0.2 m into A from above, at rest: Solve finds no impact, pushes
// them apart along y (FindPushOut), and SolvePairs moves each by its push
// scale's share of its push-out: y a quarter (as the game's cars), x and z
// all. Once a tick the overlap left is 0.75 of it; with the world after
// every step each update takes 1 - 0.75^share of what's left, so the tick
// leaves 0.75 again: exact, but for the epsilon (the float at 0x8200222C)
// Respond adds to each push's depth, m times instead of once: a stated
// m x epsilon x share (under 1e-4 m).
TEST(collision_world_push_out_shares_vertical) {
  WorldPlanes planes;
  TwoCars c;
  WorldScenario s;
  s.planes = &planes;
  s.setup = [&] {
    c.a = MakeCar({}, 0);
    c.b = MakeCar({}, 1);
    SetCarBox(c.a);
    SetCarBox(c.b);
    PlaceBox(c.a, 0.0f, 2.0f, 0.0f, 0.0f, 0, 0, 0);
    PlaceBox(c.b, 0.0f, 2.8f, 0.0f, 0.0f, 0, 0, 0);
    for (Car* car : {&c.a, &c.b}) {
      Obj(*car).set_push_scale_y(0.25f);
    }
  };
  s.record = [&](Recorder& r) {
    RecordBody(r, "a", c.a);
    RecordBody(r, "b", c.b);
  };
  CompareWorld(s, {{"a.pos", 1e-4, "(1 - 0.75^share) compounds to 0.75; m epsilons"},
                   {"b.pos", 1e-4, "as a.pos"},
                   {"a.vel", 1e-5, "at rest: no impulse (no closing velocity)"},
                   {"b.vel", 1e-5, "as a.vel"},
                   {"a.spin", 1e-5, "as a.vel"},
                   {"b.spin", 1e-5, "as a.vel"}});
}

// The same with B offset 0.5 m along x: the push direction from the
// centers, weighted by the objects' push scales ((1, 0.0625, 1)), is
// mostly x, and FindPushOut's depth along it isn't linear in the overlap
// left, so each update's share of it isn't the tick's compounded: a small
// stated error (a few mm), the overlap measured again each update.
TEST(collision_world_push_out_shares_offset) {
  WorldPlanes planes;
  TwoCars c;
  WorldScenario s;
  s.planes = &planes;
  s.setup = [&] {
    c.a = MakeCar({}, 0);
    c.b = MakeCar({}, 1);
    SetCarBox(c.a);
    SetCarBox(c.b);
    PlaceBox(c.a, 0.0f, 2.0f, 0.0f, 0.0f, 0, 0, 0);
    PlaceBox(c.b, 0.5f, 2.8f, 0.0f, 0.0f, 0, 0, 0);
    for (Car* car : {&c.a, &c.b}) {
      Obj(*car).set_push_scale_y(0.25f);
    }
  };
  s.record = [&](Recorder& r) {
    RecordBody(r, "a", c.a);
    RecordBody(r, "b", c.b);
  };
  CompareWorld(s, {{"a.pos", 2e-3, "the push's depth re-measured along a skewed direction"},
                   {"b.pos", 2e-3, "as a.pos"},
                   {"a.vel", 1e-5, "at rest: no impulse"},
                   {"b.vel", 1e-5, "as a.vel"},
                   {"a.spin", 1e-5, "as a.vel"},
                   {"b.spin", 1e-5, "as a.vel"}});
}

// Side by side, overlapping 0.2 m along z, push scale 1 on every axis: the
// first update pushes them fully apart (1 - (1 - 1)^share = 1.0 exactly),
// later ones find nothing.
TEST(collision_world_push_out_full_share) {
  WorldPlanes planes;
  TwoCars c;
  WorldScenario s;
  s.planes = &planes;
  s.setup = [&] {
    c.a = MakeCar({}, 0);
    c.b = MakeCar({}, 1);
    SetCarBox(c.a);
    SetCarBox(c.b);
    PlaceBox(c.a, 0.0f, 2.0f, 0.0f, 0.0f, 0, 0, 0);
    PlaceBox(c.b, 0.0f, 2.0f, 1.5f, 0.0f, 0, 0, 0);
  };
  s.record = [&](Recorder& r) {
    RecordBody(r, "a", c.a);
    RecordBody(r, "b", c.b);
  };
  CompareWorld(s, {{"a.pos", 1e-5, "a share of 1.0 stays 1.0: pushed out by the first update"},
                   {"b.pos", 1e-5, "as a.pos"},
                   {"a.vel", 1e-5, "at rest: no impulse"},
                   {"b.vel", 1e-5, "as a.vel"},
                   {"a.spin", 1e-5, "as a.vel"},
                   {"b.spin", 1e-5, "as a.vel"}});
}

// --- Against the planes (Collide, Respond, Merge) ---

// A box resting on the ground under gravity for 10 ticks: each update's
// ground hits (four corners, one key: merged) push it out and cancel the
// velocity gravity gave it since the last update, with the restitution
// bias (e = (C + 0.1) / 2 = 0.05 on 0x04000000). Expected: the same height
// (the push-out holds it on the plane) and the same vertical velocity.
//
// The box leaves each update moving up at e x g x the update's step
// (0.0156 m/s once a tick, 0.0078 at 2 x 1/60, 0.0005 at 33 steps): the
// restitution bounces the velocity gravity gave it over the step, so a
// resting car's hop shrinks with the step. Not a step dependence to fix
// (first kept as one; a test mistake): the restitution is velocity-based
// and right at any step, the speed it bounces is gravity's over the step
// (its limit is 0, resting); the hop's height (e g dt^2) is under 0.3 mm
// either way. The vertical velocity's tolerance is the old update's e x g /
// 30 (0.0164 m/s).
TEST(collision_world_resting_on_ground) {
  WorldPlanes planes;
  planes.grounds.push_back({0.0f, 1.0f, 0.0f, 0.0f, 0x04000000, 7});
  Car a;
  WorldScenario s;
  s.planes = &planes;
  s.ticks = 10;
  s.setup = [&] {
    a = MakeCar({}, 0);
    SetCarBox(a);
    PlaceBox(a, 0.0f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, true);
  };
  s.move = [&](double dt) { Drift(a, dt); };
  s.record = [&](Recorder& r) {
    RecordBody(r, "a", a);
    RecordContacts(r, "a", a);
  };
  CompareWorld(s, {{"a.pos", 1e-4, "held on the plane by the push-out"},
                   {"a.vel.y", 0.0164,
                    "the restitution's bounce of gravity's speed over the update: e x g x "
                    "its step, at most 0.05 x 9.8 / 30"},
                   {"a.vel", 1e-4, "the impulse cancels what gravity gave: velocity-based"},
                   {"a.spin", 1e-5, "four corners, symmetric"},
                   {"a.contact", 0.0, "in contact either way, the ground's bits"}});
}

// A box driving straight into a wall plane (x = 5) at 8 m/s, no sliding:
// the wall's hits (the first query: Respond's flag 1, the hit points' y
// set to the body's for 0x01000000) push it out and bounce it (e = 0.05).
// Expected: the bounce is velocity-based (1% of 8 m/s); the position
// touching the wall but for the bounce's drift after the impact, which
// lands up to a tick later once a tick: 0.4 m/s x 1/30 s, 1.5 cm.
TEST(collision_world_into_wall) {
  WorldPlanes planes;
  planes.walls.push_back({-1.0f, 0.0f, 0.0f, -5.0f, 0x01000000, 9});
  Car a;
  WorldScenario s;
  s.planes = &planes;
  s.ticks = 4;
  s.setup = [&] {
    a = MakeCar({}, 0);
    SetCarBox(a);
    PlaceBox(a, 2.75f, 2.0f, 0.0f, 0.0f, 8.0f, 0.0f, 0.0f);
  };
  s.move = [&](double dt) { Drift(a, dt); };
  s.record = [&](Recorder& r) {
    RecordBody(r, "a", a);
    RecordContacts(r, "a", a);
  };
  CompareWorld(s, {{"a.pos", 0.015, "the bounce's drift over up to a tick (0.4 m/s x 1/30 s)"},
                   {"a.vel", 0.08, "velocity-based bounce: 1% of 8 m/s"},
                   {"a.spin", 0.05, "four corners at once: none"},
                   {"a.contact", 1.0, "the last update may or may not still touch"}});
}

// The same wall at steps longer than a tick, to the delta's cap: the box is
// put back in front of it with the same bounce (e = 0.05), from 30 to 300
// km/h.
TEST(collision_world_into_wall_long_steps) {
  WorldPlanes planes;
  planes.walls.push_back({-1.0f, 0.0f, 0.0f, -5.0f, 0x01000000, 9});
  for (float kmh : {30.0f, 100.0f, 300.0f}) {
    const float speed = kmh / 3.6f;
    for (double dt : {1.0 / 50, 1.0 / 30, 0.05, 1.0 / 15}) {
      Car a;
      WorldScenario s;
      s.planes = &planes;
      s.ticks = 6;
      s.setup = [&] {
        a = MakeCar({}, 0);
        SetCarBox(a);
        PlaceBox(a, 2.75f, 2.0f, 0.0f, 0.0f, speed, 0.0f, 0.0f);
      };
      s.move = [&](double h) { Drift(a, h); };
      s.record = [&](Recorder& r) { RecordBody(r, "a", a); };
      RunWorldDelta(s, Split{"one", {dt}});
      const std::string at = std::format(" at {} km/h, {:.1f} ms", kmh, dt * 1000);
      CHECK(Position(a).x < 2.85f, "in front of the wall" + at);
      CHECK_NEAR(Velocity(a).x, -0.05 * speed, 0.01 * speed, "the bounce" + at);
    }
  }
}

// Scraping the wall at an angle (8 m/s in, 2 m/s along it, heading 0.3
// rad): a corner hits first, the box turns (the surface's torque, D 1.0 for
// 0x01000000, x pow(0.85, speed)), friction (A 0.5) takes some of the
// sliding. Expected as the straight case: 1% of the speed, 1 cm.
//
// First found as a step dependence; not one to convert (a test mistake):
// the sliding speed left is 1.616 m/s once a tick against 1.584 at 2 x
// 1/60 and 1.551 at 33 steps, and the position along the wall 2.5 cm
// apart. Traced update by update: the first contact's normal impulse is the
// same in every form (velocity-based; strength 10,027) and so is the
// rebound, but friction takes more of the slide with more updates.
// RigidBody::FrictionImpulse stops the slide at the hit point (under its
// mu x J bound here), and the hit point is the corner where the query found
// it, behind the wall by the closing speed x the update's step (0.37 m
// once a tick, 0.11 at 1/120); the push-out moves the body, not the point,
// so the point's lever arm about the center of mass, and with it the
// friction's share of linear against angular impulse, follows the
// penetration. Finer updates find the corner nearer the surface (the
// continuum's answer, 1.55 m/s); once a tick the original read it 1/30 s
// deep. The position follows the slide's loss coming up to a tick sooner
// (0.4 m/s x 1/30 s) plus the slide's difference over the span: within 3
// cm.
TEST(collision_world_wall_scrape) {
  WorldPlanes planes;
  planes.walls.push_back({-1.0f, 0.0f, 0.0f, -5.0f, 0x01000000, 9});
  Car a;
  WorldScenario s;
  s.planes = &planes;
  s.ticks = 6;
  s.setup = [&] {
    a = MakeCar({}, 0);
    SetCarBox(a);
    PlaceBox(a, 2.75f, 2.0f, 0.0f, 0.3f, 8.0f, 0.0f, 2.0f);
  };
  s.move = [&](double dt) { Drift(a, dt); };
  s.record = [&](Recorder& r) { RecordBody(r, "a", a); };
  CompareWorld(s, {{"a.pos", 0.03, "the slide's loss up to a tick sooner and its difference"},
                   {"a.vel", 0.08, "velocity-based, but for friction's lever arm at the "
                                   "penetrated corner: 1% of 8 m/s"},
                   {"a.spin", 0.08, "the corner's torque: 1% of its spin scale"}});
}

// Respond's surface paths, one plane at a time under a box pressed into it
// (falling at 1 m/s onto the ground plane, one update so the forms see the
// same hits): 0x02000000 (friction against the slide, its torque
// subtracted; A and B 0.0 with the box's own friction), 0x04000000 (no
// surface torque), 0x01000000 (the hit point's y replaced by the body's),
// the restitution clamped below 0 and above 1 (C set to -1 and 5), the
// box's own friction only (+280), no friction at all, the push-out bits not
// meeting (no Translate), the response bits not meeting (no impulse), and a
// hit moving away (no impulse). Each compared old against delta over one
// tick, the box sliding at 3 m/s along x: velocity-based responses, the
// same to 1% of the speeds; the friction over several updates found apart
// (the wall scrape).
TEST(collision_world_respond_surface_paths) {
  struct Variant {
    const char* name;
    uint32_t surface;
    std::function<void(Car&)> set;
    double vel_tol;
  };
  const std::vector<Variant> variants = {
      // Setup's friction (A) for bit 25 is 0: given some, so its friction
      // term (subtracted) runs.
      {"bit25_friction_subtracted", 0x02000000, [](Car&) { cp::CollisionSurfaceSetA(0x02000000, 0.5); },
       0.04},
      {"bit26_no_torque", 0x04000000, [](Car&) {}, 0.04},
      {"bit24_point_y", 0x01000000, [](Car&) {}, 0.04},
      {"restitution_below_0", 0x04000000, [](Car&) { cp::CollisionSurfaceSetC(0x04000000, -1.0); },
       0.04},
      {"restitution_above_1", 0x04000000, [](Car&) { cp::CollisionSurfaceSetC(0x04000000, 5.0); },
       0.04},
      {"box_friction_only", 0x04000000,
       [](Car& car) {
         Obj(car).set_box_friction(1);
         vehicle_accessors::Object344SetFloat28(schema::Vehicle(car.vehicle).box(), 0.3);
       },
       0.04},
      {"no_friction", 0x02000000,
       [](Car& car) { vehicle_accessors::Object344SetFloat28(schema::Vehicle(car.vehicle).box(), 0.0); },
       0.04},
      {"no_push_out", 0x04000000, [](Car& car) { Obj(car).set_push_out_bits(0); }, 0.04},
      {"no_response", 0x04000000, [](Car& car) { Obj(car).set_response_bits(0); }, 0.0},
      {"moving_away", 0x04000000, [](Car& car) { SetVelocity(car, 3.0f, 1.0f, 0.0f); }, 1e-5},
  };
  for (const Variant& v : variants) {
    WorldPlanes planes;
    planes.grounds.push_back({0.0f, 1.0f, 0.0f, 0.0f, v.surface, 7});
    Car a;
    WorldScenario s;
    s.planes = &planes;
    s.setup = [&] {
      a = MakeCar({}, 0);
      SetCarBox(a);
      PlaceBox(a, 0.0f, 0.40f, 0.0f, 0.0f, 3.0f, -1.0f, 0.0f);
      v.set(a);
    };
    // Contacts not compared: the delta form's last update may find the box
    // already pushed clear (kept for the tick by TrackCollisionWorldStep).
    s.record = [&](Recorder& r) { RecordBody(r, "a", a); };
    Note(v.name);
    CompareWorld(s, {{"a.pos", 0.01, std::string(v.name) + ": the push-out, touching either way"},
                     {"a.vel", v.vel_tol, "velocity-based; friction per update (the scrape)"},
                     {"a.spin", 0.1, "the surface torque per update"}});
    RestoreSurfaces();
  }
}

// Respond's skip: the wall query's hits (flag 1) don't answer a slow body
// (speed +160 under 4) whose flags (+516) have 0x1 and 0x2, moving into
// the wall (the hits' normal against its velocity direction above 0.5):
// pushed out, no impulse. Both forms skip, so the velocity is kept exactly.
TEST(collision_world_respond_skips_slow_flagged_body) {
  WorldPlanes planes;
  planes.walls.push_back({-1.0f, 0.0f, 0.0f, -5.0f, 0x01000000, 9});
  Car a;
  WorldScenario s;
  s.planes = &planes;
  s.ticks = 2;
  s.setup = [&] {
    a = MakeCar({}, 0);
    SetCarBox(a);
    PlaceBox(a, 2.85f, 2.0f, 0.0f, 0.0f, 2.0f, 0.0f, 0.0f);
    a.rb->flags = 0x3;
  };
  s.move = [&](double dt) { Drift(a, dt); };
  s.record = [&](Recorder& r) {
    RecordBody(r, "a", a);
    RecordContacts(r, "a", a);
  };
  CompareWorld(s, {{"a.pos", 0.01, "pushed out onto the wall either way"},
                   {"a.vel", 1e-6, "skipped: no impulse either way"},
                   {"a.spin", 1e-6, "skipped: no torque"},
                   {"a.contact", 0.0, "no contact recorded either way"}});
}

// The merge (CollisionRecords::Merge): two planes with different keys (two
// records kept: the summary their average, over those with surface bits),
// one plane's hits without bits (skipped by the summary and by Respond's
// mask), and two opposite planes sharing a key (their pushes cancel: the
// merged push of length 0, NormalizePush's zero branch). One update each.
TEST(collision_world_merge_paths) {
  struct Variant {
    const char* name;
    std::vector<Plane> grounds;
    float vy;
  };
  // The opposite planes hold the box between them (the same depth above and
  // below, not moving vertically), so both forms merge the same zero push.
  const std::vector<Variant> variants = {
      {"two_keys", {{0.0f, 1.0f, 0.0f, 0.0f, 0x04000000, 7}, {-1.0f, 0.0f, 0.0f, -4.0f, 0x01000000, 8}}, -0.5f},
      {"bits_and_none", {{0.0f, 1.0f, 0.0f, 0.0f, 0, 7}, {-1.0f, 0.0f, 0.0f, -4.0f, 0x04000000, 8}}, -0.5f},
      {"opposite_same_key", {{0.0f, 1.0f, 0.0f, 0.0f, 0x04000000, 7}, {0.0f, -1.0f, 0.0f, -0.92f, 0x04000000, 7}}, 0.0f},
  };
  for (const Variant& v : variants) {
    WorldPlanes planes;
    planes.grounds = v.grounds;
    Car a;
    WorldScenario s;
    s.planes = &planes;
    s.setup = [&] {
      a = MakeCar({}, 0);
      SetCarBox(a);
      PlaceBox(a, 2.0f, 0.40f, 0.0f, 0.0f, 0.5f, v.vy, 0.0f);
    };
    // The contacts aren't compared: a world update's list is its own, and
    // the delta form's last update may find the box already pushed clear
    // (the tick's contacts are kept by TrackCollisionWorldStep,
    // test_collision_track.cpp).
    s.record = [&](Recorder& r) { RecordBody(r, "a", a); };
    Note(v.name);
    CompareWorld(s, {{"a.pos", 0.01, std::string(v.name) + ": the push-out, touching either way"},
                     {"a.vel", 0.02, "velocity-based: 1% of the speeds (friction per update)"},
                     {"a.spin", 0.05, "the surface torque per update"}});
  }
}

// The world's contact pool empty (its capacity set to 0 for the test):
// CollisionWorld::NewContact gives 0, so Respond and the pair's response
// record nothing, and the update's push (an object with pushes but no
// contact) is skipped: the crash's impulses are lost the same way in both
// forms; the pair's push-outs still move the boxes.
TEST(collision_world_contact_pool_exhausted) {
  WorldPlanes planes;
  planes.grounds.push_back({0.0f, 1.0f, 0.0f, 0.0f, 0x04000000, 7});
  TwoCars c;
  const uint32_t world = schema::CarPhysicsGlobals::collision_world().address;
  const uint32_t capacity = schema::CollisionWorld(world).contact_capacity();
  schema::CollisionWorld(world).set_contact_capacity(0);
  WorldScenario s;
  s.planes = &planes;
  s.ticks = 2;
  s.setup = [&] {
    c.a = MakeCar({}, 0);
    c.b = MakeCar({}, 1);
    SetCarBox(c.a);
    SetCarBox(c.b);
    PlaceBox(c.a, -2.25f, 2.0f, 0.0f, 0.0f, 6.0f, 0.0f, 0.0f);
    PlaceBox(c.b, 2.25f, 2.0f, 0.0f, 0.0f, -6.0f, 0.0f, 0.0f);
  };
  s.move = [&](double dt) {
    Drift(c.a, dt);
    Drift(c.b, dt);
  };
  s.record = [&](Recorder& r) {
    RecordBody(r, "a", c.a);
    RecordContacts(r, "a", c.a);
  };
  CompareWorld(s, {{"a.pos", 0.02, "the push-outs alone: up to a step's overlap"},
                   {"a.vel", 0.06, "no impulse from the pair's pushes; Solve's own as the crash"},
                   {"a.spin", 0.1, "the corner picked"},
                   {"a.contact", 0.0, "none recorded either way"}});
  schema::CollisionWorld(world).set_contact_capacity(capacity);
}

// An object marked unmoved (+284) keeps its placed shape (Update's Place
// skipped) and an object with no queries (+272) isn't collided with the
// planes (CollideAll): neither form touches them.
TEST(collision_world_unmoved_and_no_queries) {
  WorldPlanes planes;
  planes.grounds.push_back({0.0f, 1.0f, 0.0f, 0.0f, 0x04000000, 7});
  TwoCars c;
  WorldScenario s;
  s.planes = &planes;
  s.ticks = 2;
  s.setup = [&] {
    c.a = MakeCar({}, 0);
    c.b = MakeCar({}, 1);
    SetCarBox(c.a);
    SetCarBox(c.b);
    PlaceBox(c.a, 0.0f, 0.4f, 0.0f, 0.0f, 0, -1.0f, 0);
    PlaceBox(c.b, 0.0f, 0.4f, 20.0f, 0.0f, 0, -1.0f, 0);
    Obj(c.a).set_unmoved(1);
    Obj(c.b).set_no_queries(1);
  };
  s.move = [&](double dt) {
    Drift(c.a, dt);
    Drift(c.b, dt);
  };
  s.record = [&](Recorder& r) {
    RecordBody(r, "a", c.a);
    RecordBody(r, "b", c.b);
    RecordContacts(r, "b", c.b);
  };
  CompareWorld(s, {{"a.pos", 0.01, "the stale shape's hits: pushed out the same"},
                   {"a.vel", 0.02, "velocity-based"},
                   {"a.spin", 0.05, "the corner picked"},
                   {"b.pos", 2e-5, "no queries: free motion (Integrate, float sums)"},
                   {"b.vel", 1e-6, "no queries: untouched"},
                   {"b.spin", 0.0, "untouched"},
                   {"b.contact", 0.0, "none"}});
}

// --- The surface settings ---

// CollisionSurface::A to D read the bit's value, else the default (D's
// default is B's); the setters write the default too when any bit is set.
// Not step-dependent (settings, not physics): checked as values.
TEST(collision_world_surface_settings) {
  cp::CollisionSurfacesReset();
  CHECK_EQ_BITS(float(cp::CollisionSurfaceA(0)), 0.5f, "A default 0.5");
  CHECK_EQ_BITS(float(cp::CollisionSurfaceB(0)), 1.0f, "B default 1.0");
  CHECK_EQ_BITS(float(cp::CollisionSurfaceC(0)), 0.5f, "C default 0.5");
  CHECK_EQ_BITS(float(cp::CollisionSurfaceD(0)), 1.0f, "D default: B's");
  cp::CollisionSurfaceSetD(0x02000000, 0.25);
  CHECK_EQ_BITS(float(cp::CollisionSurfaceOfD(0x02000000)), 0.25f, "D bit 25");
  CHECK_EQ_BITS(float(cp::CollisionSurfaceOfD(0)), 1.0f, "D's default stays B's");
  cp::CollisionSurfaceSetA(0x04000000, 0.75);
  CHECK_EQ_BITS(float(cp::CollisionSurfaceOfA(0x04000000)), 0.75f, "A bit 26");
  CHECK_EQ_BITS(float(cp::CollisionSurfaceOfA(0)), 0.75f, "A's default written with it");
  cp::CollisionSurfaceSetB(0x01000000, 0.125);
  CHECK_EQ_BITS(float(cp::CollisionSurfaceOfB(0x01000000)), 0.125f, "B bit 24");
  cp::CollisionSurfaceSetC(0, 9.0);
  CHECK_EQ_BITS(float(cp::CollisionSurfaceOfC(0)), 0.5f, "no bits: nothing written");
  RestoreSurfaces();
  CHECK_EQ_BITS(float(cp::CollisionSurfaceOfA(0x04000000)), 0.25f, "Setup's: A bit 26 0.25");
}

}  // namespace
}  // namespace unit_tests
