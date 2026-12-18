// Delta time's car-to-car pairs solved once per 1/30 s of game time
// (car_physics/step_scale.h, g_world_pairs_owed; collision_world.cpp,
// CollisionWorld::Update and SolveBox): the unit tests found a crash
// settling 2x to 33x faster with the world after every step, and its
// strength summed over the tick (test_collision_world.cpp's head-on crash,
// test_collision_narrow.cpp's vertical drop, test_collision_track.cpp's
// crash flags). Here the window itself: when the solve runs, the time it's
// given, the boxes' placement at the window's start standing in for the
// previous one, and the cases around it (a box placed anew in the window, an
// object added in it, an empty world).

#include "unit_tests/fixtures_collision.h"

namespace unit_tests {
namespace {

using namespace collision_fixtures;

double Clock() {
  return double(LoadF(schema::CarPhysicsGlobals::pair_clock_address()));
}
double LastStep() {
  return double(LoadF(schema::CarPhysicsGlobals::last_step_address()));
}

void TwoApart(Car& a, Car& b) {
  a = MakeCar({}, 0);
  b = MakeCar({}, 1);
  SetCarBox(a);
  SetCarBox(b);
  PlaceBox(a, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
  PlaceBox(b, 0.0f, 2.0f, 30.0f, 0.0f, 0.0f, 0.0f, 0.0f);
}

// The solve runs on the update that brings the owed shares to a tick (within
// 1e-3), with the time owed: the clock and the last step move only there.
// 4 x 1/120: the 4th; an uneven 20 + 20 + 13.3 + 13.3 + 6.7 ms: the 2nd
// (owed 1.2, given 40 ms), then the 5th (owed 0.4 + 0.4 + 0.2, given a
// tick). The old form (no scope) solves every update.
TEST(collision_pairs_window_solve_schedule) {
  WorldPlanes planes;
  const auto guest = planes.Guest();
  Car a, b;
  {
    TwoApart(a, b);
    ResetWorldClock();
    const double t = TickDt();
    std::vector<double> clocks;
    for (int k = 0; k < 4; k++) {
      DeltaWorldUpdate(t / 4, guest);
      clocks.push_back(Clock());
    }
    for (int k = 0; k < 3; k++) {
      CHECK_EQ_BITS(float(clocks[size_t(k)]), 0.0f, std::format("4 x 1/120: no solve on update {}", k + 1));
    }
    CHECK_NEAR(clocks[3], t, 1e-7, "4 x 1/120: the 4th solves with the tick's time");
    CHECK_NEAR(LastStep(), t, 1e-8, "the solve's step: the tick");
    CHECK_EQ_BITS(cp::g_world_pairs_owed, 0.0, "nothing owed after the solve");
    DestroyAllCars();
  }
  {
    TwoApart(a, b);
    ResetWorldClock();
    const double t = TickDt();
    const double steps[] = {0.02, 0.02, t * 0.4, t * 0.4, t * 0.2};
    std::vector<double> clocks;
    for (double h : steps) {
      DeltaWorldUpdate(h, guest);
      clocks.push_back(Clock());
    }
    CHECK_EQ_BITS(float(clocks[0]), 0.0f, "uneven: no solve on the 1st (owed 0.6)");
    CHECK_NEAR(clocks[1], 0.04, 1e-7, "uneven: the 2nd solves (owed 1.2) with 40 ms");
    CHECK_NEAR(clocks[2], 0.04, 1e-7, "uneven: no solve on the 3rd (owed 0.4)");
    CHECK_NEAR(clocks[3], 0.04, 1e-7, "uneven: no solve on the 4th (owed 0.8)");
    CHECK_NEAR(clocks[4], 0.04 + t, 1e-6, "uneven: the 5th solves (owed 1.0) with a tick");
    CHECK_NEAR(LastStep(), t, 1e-7, "the last solve's step: the time owed, a tick");
    DestroyAllCars();
  }
  {
    // The old form: a solve each update, its own step.
    TwoApart(a, b);
    ResetWorldClock();
    OldWorldUpdate(TickDt(), guest);
    CHECK_NEAR(Clock(), TickDt(), 1e-8, "old: solved with the tick");
    CHECK_EQ_BITS(cp::g_world_pairs_owed, 0.0, "old: nothing owed (no scope)");
    cp::g_world_share = 1.0;
  }
}

// A box placed anew (CollisionObject::ResetTransform: placed twice) inside
// the window: its placement at the window's start is stale, so it's dropped
// (CollisionWorldForgetSolveBox) and the solve takes the last update's
// previous placement, as the old form, whose update follows the placement.
// B jumps from 30 m ahead of A to 0.05 m off its side, closing at 3 m/s: the
// solve finds the side impact either way (the same velocity-based rebound);
// with the stale placement B would sweep from 30 m ahead, into A's end.
TEST(collision_pairs_window_placed_anew) {
  WorldPlanes planes;
  Car a, b;
  WorldScenario s;
  s.planes = &planes;
  int moves = 0, teleport_at = 0;
  s.setup = [&] {
    TwoApart(a, b);
    PlaceBox(b, 30.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    moves = 0;
  };
  s.move = [&](double dt) {
    if (++moves == teleport_at) {
      PlaceBox(b, 0.0f, 2.0f, 1.75f, 0.0f, 0.0f, 0.0f, -3.0f);
    }
    Drift(a, dt);
    Drift(b, dt);
  };
  s.record = [&](Recorder& r) {
    RecordBody(r, "a", a);
    RecordBody(r, "b", b);
  };
  const std::vector<Tolerance> t = {
      {"a.pos", 0.02, "the impact found from the last update's placement: within a step's move"},
      {"b.pos", 0.02, "as a.pos"},
      {"a.vel", 0.03, "velocity-based: 1% of the 3 m/s closing"},
      {"b.vel", 0.03, "as a.vel"},
      {"a.spin", 0.05, "the corner picked in a face-to-face contact"},
      {"b.spin", 0.05, "as a.spin"}};
  teleport_at = 1;  // the old form: before its update (the tick's first move)
  const Recorder old = RunWorldOld(s);
  CHECK(Velocity(b).z > -2.9f, "old: the impact found");
  teleport_at = 2;  // after the window's first update
  for (const Split& split : {WorldSplits()[1], WorldSplits()[3]}) {
    CheckOutputs(old, RunWorldDelta(s, split), t, split.label);
  }
}

// An object added to the world inside the window (not among the kept
// boxes): the solve leaves its previous placement as the last update's. C
// made 40 m away after the window's first update; A and B as they were.
TEST(collision_pairs_window_object_added) {
  WorldPlanes planes;
  const auto guest = planes.Guest();
  Car a, b;
  TwoApart(a, b);
  ResetWorldClock();
  const double t = TickDt();
  DeltaWorldUpdate(t / 4, guest);
  Car c = MakeCar({}, 2);
  SetCarBox(c);
  PlaceBox(c, 40.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
  for (int k = 0; k < 3; k++) {
    DeltaWorldUpdate(t / 4, guest);
  }
  cp::g_world_share = 1.0;
  CHECK_NEAR(Clock(), t, 1e-7, "solved once, with the tick");
  CHECK_EQ_BITS(Velocity(c).x, 0.0f, "C untouched");
  CHECK_EQ_BITS(Position(c).x, 40.0f, "C where it was put");
  CHECK(Contacts(ObjectOf(c)).empty(), "C: no contact");
}

// No objects in the world: nothing kept, the solve (owed a tick at once)
// moves only the clock.
TEST(collision_pairs_window_empty_world) {
  WorldPlanes planes;
  DestroyAllCars();
  ResetWorldClock();
  DeltaWorldUpdate(TickDt(), planes.Guest());
  cp::g_world_share = 1.0;
  CHECK_NEAR(Clock(), TickDt(), 1e-8, "the clock moved by the tick");
  CHECK_EQ_BITS(cp::g_world_pairs_owed, 0.0, "nothing owed");
}

// A mode change (TrackCollisionClearTickContacts) drops what's owed: the
// next window starts from nothing.
TEST(collision_pairs_window_cleared_on_mode_change) {
  WorldPlanes planes;
  Car a, b;
  TwoApart(a, b);
  ResetWorldClock();
  DeltaWorldUpdate(TickDt() / 2, planes.Guest());
  cp::g_world_share = 1.0;
  CHECK_NEAR(cp::g_world_pairs_owed, 0.5, 1e-9, "half a tick owed");
  track_collision::TrackCollisionClearTickContacts();
  CHECK_EQ_BITS(cp::g_world_pairs_owed, 0.0, "dropped on a mode change");
}

// The step harness's copy of the window: put back, the solve runs on the
// same update as without the detour.
TEST(collision_pairs_window_saved_and_restored) {
  WorldPlanes planes;
  const auto guest = planes.Guest();
  Car a, b;
  TwoApart(a, b);
  ResetWorldClock();
  DeltaWorldUpdate(TickDt() / 2, guest);
  const auto window = cp::CollisionWorldSaveWindow();
  DeltaWorldUpdate(TickDt() / 2, guest);
  CHECK_EQ_BITS(cp::g_world_pairs_owed, 0.0, "solved");
  cp::CollisionWorldRestoreWindow(*window);
  cp::g_world_share = 1.0;
  CHECK_NEAR(cp::g_world_pairs_owed, 0.5, 1e-9, "half a tick owed again");
  StoreF(schema::CarPhysicsGlobals::pair_clock_address(), 0.0f);
  DeltaWorldUpdate(TickDt() / 2, guest);
  cp::g_world_share = 1.0;
  CHECK_NEAR(Clock(), TickDt(), 1e-7, "solved on the same update, with the tick");
}

}  // namespace
}  // namespace unit_tests
