// The narrow phase between two cars' boxes (collision/box_box.cpp,
// impacts.cpp, pairs.cpp): CollisionPair::Solve's corner and edge impacts,
// the push-outs of boxes already overlapping (corners, edges), and the pair's
// response, reached through the world's update. The narrow phase itself
// takes no step (it compares the boxes' previous and current placements),
// so what's compared between the old once-a-tick world and the per-step
// world is what the crash did: whether the boxes touched in the tick and
// which way the hit pushed the second box. Swept over headings and offsets
// so the corner, edge and push-out paths are all met.
//
// Cases named "..._step_dependence" found the delta form really different
// from the old: their failing checks are the finding (none left: the one
// found, collision_narrow_vertical, is fixed).

#include "unit_tests/fixtures_collision.h"

namespace unit_tests {
namespace {

using namespace collision_fixtures;

struct Crash {
  float heading_a, heading_b;
  float bx, bz;   // B's place (A at the origin)
  float vx, vz;   // B's velocity (A at rest)
};

// What the tick did to B: whether its velocity changed (a hit), and the
// change's direction along A-to-B and across it (its sign).
WorldScenario CrashScenario(Car& a, Car& b, WorldPlanes& planes, const Crash& c) {
  WorldScenario s;
  s.planes = &planes;
  s.setup = [&a, &b, c] {
    a = MakeCar({}, 0);
    b = MakeCar({}, 1);
    SetCarBox(a);
    SetCarBox(b);
    PlaceBox(a, 0.0f, 2.0f, 0.0f, c.heading_a, 0.0f, 0.0f, 0.0f);
    PlaceBox(b, c.bx, 2.0f, c.bz, c.heading_b, c.vx, 0.0f, c.vz);
  };
  s.move = [&a, &b](double dt) {
    Drift(a, dt);
    Drift(b, dt);
  };
  s.record = [&b, c](Recorder& r) {
    const vl::Vector& v = Velocity(b);
    const double dvx = v.x - c.vx, dvz = v.z - c.vz;
    const double len = std::hypot(double(c.bx), double(c.bz));
    const double ux = c.bx / len, uz = c.bz / len;
    const double along = dvx * ux + dvz * uz;
    const double change = std::hypot(dvx, dvz);
    const bool hit = change > 0.05;
    r.Add("hit", double(hit));
    r.Add("push_away", hit ? double(along > 0.0) : 0.0);
  };
  return s;
}

const std::vector<Tolerance> kCrashSame = {
    {"hit", 0.0, "the narrow phase finds the touch whatever the step"},
    {"push_away", 0.0, "the response pushes B away from A either way"},
};

// Approaching crashes: B coming at A from in front, beside and on the
// diagonals, turned 0, 30, 45 and 90 degrees (corner-to-face, edge-to-edge
// and face-to-face impacts), starting apart and closing within the tick.
TEST(collision_narrow_approaching) {
  WorldPlanes planes;
  Car a, b;
  int hits = 0, cases = 0;
  for (float hb : {0.0f, 0.5236f, 0.7854f, 1.5708f}) {
    for (float ha : {0.0f, 0.3f}) {
      // From +x (front to front), +z (side to side), the diagonal.
      for (int from = 0; from < 3; from++) {
        const float ux = from == 1 ? 0.0f : (from == 2 ? 0.7071f : 1.0f);
        const float uz = from == 0 ? 0.0f : (from == 2 ? 0.7071f : 1.0f);
        // Just apart along that direction, closing at 9 m/s (0.3 m a tick).
        // (0.2 m past touching at the tick's end: not on the edge of it.)
        const float gap = from == 1 ? 1.8f : (from == 2 ? 3.6f : 4.5f);
        const Crash c{ha, hb, ux * gap, uz * gap, -9.0f * ux, -9.0f * uz};
        if (!CompareWorld(CrashScenario(a, b, planes, c), kCrashSame)) {
          Note(std::format("A turned {}, B turned {} from ({}, {})", ha, hb, c.bx, c.bz));
        }
        cases++;
        hits += Velocity(b).x != c.vx || Velocity(b).z != c.vz ? 1 : 0;
      }
    }
  }
  Note(std::format("{} of {} crashes touched", hits, cases));
}

// Boxes already overlapping at the tick's start (deeper than a step's
// move): the push-outs (corners, then edges when no corner is inside),
// both forms pushing B away from A. Turned so edges cross (45 degrees: no
// corner of either inside the other for the crossed X) and so corners are
// inside (0 and 30 degrees, offset).
TEST(collision_narrow_overlapping) {
  WorldPlanes planes;
  Car a, b;
  int cases = 0, hits = 0;
  for (float hb : {0.0f, 0.5236f, 0.7854f, 1.5708f}) {
    for (float bx : {0.0f, 1.0f, 2.5f, 3.8f}) {
      for (float bz : {0.6f, 1.2f, 1.5f}) {
        // B creeping toward A (0.3 m/s): a body at rest isn't tested.
        const float len = std::hypot(bx, bz);
        const Crash c{0.0f, hb, bx, bz, -0.3f * bx / len, -0.3f * bz / len};
        if (!CompareWorld(CrashScenario(a, b, planes, c), kCrashSame)) {
          Note(std::format("B turned {} at ({}, {})", hb, bx, bz));
        }
        cases++;
        hits += std::hypot(Velocity(b).x - c.vx, Velocity(b).z - c.vz) > 0.05 ? 1 : 0;
      }
    }
  }
  Note(std::format("{} of {} overlaps pushed apart", hits, cases));
}

// One box above the other (vertical contact): B dropped at 6 m/s onto A's
// roof from 0.05 m above it (A held at rest, no gravity). Both forms find
// the roof and slow B; how much B is slowed in the tick should be one
// impact's (the closing speed's), within 0.3 m/s, and its height within
// 0.02 m.
//
// Found by the unit tests and fixed: the per-step world slowed B more the
// more steps the tick had (B's vertical velocity -5.44 once a tick against
// -4.85 at 2 x 1/60, -4.49 at 4, -3.58 at 8 and -2.73 at 33, at B straight
// above; turned 45 degrees and offset 1.5 m: -5.26 against -4.60, -3.99,
// -3.43, -3.20): the pair's response ran in every update the boxes stayed in
// contact, each taking a share of the closing speed, as in the head-on crash
// (test_collision_world.cpp). Delta time's world now solves the pairs once
// per 1/30 s, each box's previous placement the one at the last solve (with
// the last update's, B at x 1.5 read as already overlapping: no impact, no
// impulse).
TEST(collision_narrow_vertical) {
  WorldPlanes planes;
  Car a, b;
  for (float hb : {0.0f, 0.7854f}) {
    for (float bx : {0.0f, 1.5f}) {
      WorldScenario s = CrashScenario(a, b, planes, {0.0f, hb, bx, 0.0f, 0.0f, 0.0f});
      s.setup = [&, hb, bx] {
        a = MakeCar({}, 0);
        b = MakeCar({}, 1);
        SetCarBox(a);
        SetCarBox(b);
        PlaceBox(a, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
        PlaceBox(b, bx, 3.05f, 0.1f, hb, 0.0f, -6.0f, 0.0f);
      };
      s.record = [&](Recorder& r) {
        r.Add("b.vel.y", Velocity(b).y);
        r.Add("b.pos.y", Position(b).y);
        r.Add("hit", double(Velocity(b).y > -5.95f));
        r.Add("push_away", double(Velocity(b).y > Velocity(a).y));
      };
      Note(std::format("B turned {} at x {}", hb, bx));
      CompareWorld(s, {{"b.vel", 0.3, "one impact's slowing: the same closing speed"},
                       {"b.pos", 0.02, "the same impact's push"},
                       {"hit", 0.0, "the roof found either way"},
                       {"push_away", 0.0, "B stopped above A either way"}});
    }
  }
}

// Overlapping with one body fixed (RigidBody's byte +0): the push-out moves
// only the other (CollisionPair::Respond's fixed shares), the fixed one
// never moves. Only the fixed body is compared (exact): the moving one's
// impulse takes the fixed body's term from the original's stack words
// (collision_world_crash_into_fixed_box in test_collision_world.cpp).
TEST(collision_narrow_overlap_fixed) {
  WorldPlanes planes;
  for (int fixed = 0; fixed < 2; fixed++) {
    Car a, b;
    WorldScenario s;
    s.planes = &planes;
    s.setup = [&] {
      a = MakeCar({}, 0);
      b = MakeCar({}, 1);
      SetCarBox(a);
      SetCarBox(b);
      PlaceBox(a, 0.0f, 2.0f, 0.0f, 0.0f, 0.3f, 0.0f, 0.0f);
      PlaceBox(b, 3.8f, 2.0f, 0.4f, 0.0f, -0.3f, 0.0f, 0.0f);
      (fixed == 0 ? a : b).rb->fixed = 1;
    };
    s.move = [&](double dt) {
      Drift(a, dt);
      Drift(b, dt);
    };
    const char* name = fixed == 0 ? "a" : "b";
    s.record = [&, name](Recorder& r) { RecordBody(r, name, fixed == 0 ? a : b); };
    Note(std::format("{} fixed", name));
    CompareWorld(s, {{name, 1e-6, "fixed: never pushed (its own drift only, float sums)"}});
  }
}

// Two boxes on the same center (B dropped exactly onto A, turned): the
// push-out's direction from B's center to A's is too short and falls back
// to +x. Compared: pushed apart or not, and B's side along x. Square to
// each other both forms push B ahead along +x; turned 45 degrees neither
// form separates them in the tick.
TEST(collision_narrow_same_center) {
  WorldPlanes planes;
  Car a, b;
  for (float hb : {0.0f, 0.7854f}) {
    WorldScenario s;
    s.planes = &planes;
    s.setup = [&, hb] {
      a = MakeCar({}, 0);
      b = MakeCar({}, 1);
      SetCarBox(a);
      SetCarBox(b);
      PlaceBox(a, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
      PlaceBox(b, 0.0f, 2.0f, 0.0f, hb, 0.0f, 0.0f, 0.0f);
      // The bodies moving (a body at rest isn't tested), the centers kept
      // together: both at the same velocity.
      SetVelocity(a, 0.3f, 0.0f, 0.0f);
      SetVelocity(b, 0.3f, 0.0f, 0.0f);
    };
    s.move = [&](double dt) {
      Drift(a, dt);
      Drift(b, dt);
    };
    s.record = [&](Recorder& r) {
      const double dx = double(Position(b).x) - double(Position(a).x);
      r.Add("apart", double(std::fabs(dx) > 1e-4));
      r.Add("b_ahead", double(dx > 0.0));
    };
    Note(std::format("B turned {}", hb));
    CompareWorld(s, {{"apart", 0.0, "pushed apart either way"},
                     {"b_ahead", 0.0, "the same way along x"}});
  }
}

}  // namespace
}  // namespace unit_tests
