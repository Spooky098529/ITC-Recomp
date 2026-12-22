// The wall query's per-wall tests (track_collision/track_wall_query.cpp):
// WallQuery::CornersThroughWall and EdgesAcrossWall, with their allowances
// measured in the last world update's move (delta time divides the step's
// move by its share of the tick, so the allowance is a tick's move again).
// No mesh is loaded, so the wall is given to the query as TestCell gives a
// mesh wall (its ends, direction, normal, spans and distance), and the query
// runs after each world update on the car's shape record (its previous and
// current copies as the world's update placed them, as TestCell sees them
// inside the update). The world itself has no planes: the box moves through
// the wall untouched, and the query's hits are what's compared: whether the
// tick found the wall (any update did), by which test, and its normal.
//
// Cases named "..._step_dependence" found the delta form really different
// from the old: their failing checks are the finding.

#include "unit_tests/fixtures_collision.h"

#include "frame_pacing/sim_step.h"

namespace unit_tests {
namespace {

using namespace collision_fixtures;
namespace tc = track_collision;

// A vertical wall from (ax, az) to (bx, bz) in x and z. Wall{x, za, zb}
// runs along z at x (its normal toward -x for za < zb: the box starts on
// the -x side, moving +x).
struct Wall {
  float ax, az, bx, bz;
  Wall(float x, float za, float zb) : ax(x), az(za), bx(x), bz(zb) {}
  Wall(float ax_, float az_, float bx_, float bz_) : ax(ax_), az(az_), bx(bx_), bz(bz_) {}
};

// The query on `wall` as TestCell sets it up from a mesh wall: the
// direction from a to b, the normal its cross with up ((-dz, 0, dx)), the
// spans the ends along the direction, the distance the normal's at b.
tc::HostWallQuery QueryFor(const Car& car, const Wall& wall) {
  tc::HostWallQuery wq{};
  wq.hits = va::CollisionWorldWord64();
  wq.record = schema::CollisionWorldObject(ObjectOf(car)).shape_record_address();
  wq.time = 2.0f;
  wq.hit_point.w = wq.hit_normal.w = wq.hit_push.w = 1.0f;
  wq.wall_a = {wall.ax, 0.0f, wall.az, 0.0f};
  wq.wall_b = {wall.bx, 0.0f, wall.bz, 0.0f};
  const float length = std::hypot(wall.bx - wall.ax, wall.bz - wall.az);
  const float dx = (wall.bx - wall.ax) / length, dz = (wall.bz - wall.az) / length;
  wq.direction = {dx, 0.0f, dz, 1.0f};
  wq.negated = {-dx, 0.0f, -dz, 1.0f};
  wq.normal = {-dz, 0.0f, dx, 1.0f};
  wq.span_a = dx * wall.ax + dz * wall.az;
  wq.span_b = dx * wall.bx + dz * wall.bz;
  wq.normal_distance = -dz * wall.bx + dx * wall.bz;
  return wq;
}

// What the query found over a tick.
struct Found {
  int corner_updates = 0;  // updates CornersThroughWall found the wall in
  int edge_updates = 0;    // updates only EdgesAcrossWall found it in
  float normal_x = 0.0f;   // the last hit's normal (+16) and push (+32)
  float push_x = 0.0f;
  float push_z = 0.0f;
};

// Runs the two tests as TestCell does (edges only when no corner hit) on the
// world's current placement, under the update's DeltaStep (the delta form's
// share is below 1: the scope reopened for the query as it's open inside the
// update). `scaled` false runs the delta form's query without the scope (the
// allowance in the step's own move, as before the fix).
void QueryAfterUpdate(const Car& car, const Wall& wall, Found& found, bool scaled = true,
                      const std::function<void(tc::HostWallQuery&)>& adjust = {}) {
  tc::HostWallQuery wq = QueryFor(car, wall);
  if (adjust) {
    adjust(wq);
  }
  const bool delta = cp::g_world_share != 1.0 && scaled;
  const bool was = cp::g_delta_step;
  cp::g_delta_step = delta;
  uint32_t hit = 0;
  CHECK(tc::WallQueryCornersThroughWall(wq, &hit), "a box: tested");
  if (hit != 0) {
    found.corner_updates++;
  } else {
    CHECK(tc::WallQueryEdgesAcrossWall(wq, &hit), "a box: tested");
    if (hit != 0) {
      found.edge_updates++;
    }
  }
  cp::g_delta_step = was;
  if (hit != 0) {
    const schema::CollisionHit h(wq.hits + 80 * (wq.hit_count - 1));
    found.normal_x = LoadF(h.normal_address());
    found.push_x = LoadF(h.push_address());
    found.push_z = LoadF(h.push_address() + 8);
    CHECK_EQ(h.surface_bits(), 0x01000000u, "a wall hit's surface bits");
  }
}

// The box (±2.2 x, ±0.5 y, ±0.85 z) with its front face at `front` and
// center z `z`, moving +x at `speed`; the wall query after every update.
WorldScenario WallScenario(Car& car, WorldPlanes& planes, Found& found, float front, float z,
                           float speed, const Wall& wall, float heading = 0.0f,
                           const std::function<void(tc::HostWallQuery&)>& adjust = {}) {
  WorldScenario s;
  s.planes = &planes;
  s.setup = [&car, &found, front, z, speed, heading] {
    car = MakeCar({}, 0);
    SetCarBox(car);
    PlaceBox(car, front - 2.2f, 2.0f, z, heading, speed, 0.0f, 0.0f);
    found = {};
  };
  s.move = [&car](double dt) { Drift(car, dt); };
  s.after_update = [&car, &found, wall, adjust] { QueryAfterUpdate(car, wall, found, true, adjust); };
  s.record = [&found](Recorder& r) {
    r.Add("found", double(found.corner_updates + found.edge_updates > 0));
    r.Add("by_corner", double(found.corner_updates > 0));
    r.Add("by_edge", double(found.edge_updates > 0 && found.corner_updates == 0));
    r.Add("normal.x", found.normal_x);
  };
  return s;
}

const std::vector<Tolerance> kFoundExact = {
    {"found", 0.0, "the wall found in the tick either way (the allowance is a tick's move)"},
    {"by_corner", 0.0, "by the same test"},
    {"by_edge", 0.0, "by the same test"},
    {"normal.x", 0.0, "the wall's normal"},
};

constexpr float kWallX = 10.0f;
constexpr float kSpeed = 6.0f;  // a tick's move: 0.2 m

TEST(collision_wall_query_constants) {
  using G = schema::CollisionWorldGlobals;
  Note(std::format("corner reach {} margin {} slope floor {} outward {} depth scale {}",
                   G::corner_reach(), G::corner_margin(), G::slope_floor(), G::outward(),
                   G::hit_depth_scale()));
  CHECK_NEAR(G::corner_reach(), 1.1, 1e-6, "the corner allowance: 1.1 x the move");
}

// A corner crossing the wall during the tick (its front 0.13 m before it,
// moving 0.2 m): found in the tick in both forms, by the corner test.
TEST(collision_wall_query_corner_crossing) {
  WorldPlanes planes;
  Car car;
  Found found;
  const Wall wall{kWallX, -5.0f, 5.0f};
  CompareWorld(WallScenario(car, planes, found, kWallX - 0.13f, 0.0f, kSpeed, wall), kFoundExact);
  CHECK(found.corner_updates > 0, "found by the corners");
}

// The allowance: the front starting the tick 0.15 m behind the wall
// (moving 0.2 m a tick, the reach 1.1 x 0.2 = 0.22 m): the old update finds
// it (started within a tick's move behind); the delta form's steps measure
// the reach in a tick's move (into / share) and find it too.
TEST(collision_wall_query_corner_started_behind) {
  WorldPlanes planes;
  Car car;
  Found found;
  const Wall wall{kWallX, -5.0f, 5.0f};
  CompareWorld(WallScenario(car, planes, found, kWallX + 0.15f, 0.0f, kSpeed, wall), kFoundExact);
  // Without the division (DeltaStep off in the query), 4 x 1/120's first
  // step reaches only 1.1 x 0.05 m behind: the wall missed.
  Found unscaled;
  WorldScenario s = WallScenario(car, planes, found, kWallX + 0.15f, 0.0f, kSpeed, wall);
  s.after_update = [&] { QueryAfterUpdate(car, wall, unscaled, false); };
  RunWorldDelta(s, Split{"4x1/120", {1.0 / 120, 1.0 / 120, 1.0 / 120, 1.0 / 120}});
  CHECK_EQ(unscaled.corner_updates, 0, "unscaled: the step's own move misses the corner");
}

// Started further behind than the reach (0.3 m > 0.22 m): not found in
// either form (the box is taken to have been there before the tick).
TEST(collision_wall_query_corner_too_far_behind) {
  WorldPlanes planes;
  Car car;
  Found found;
  const Wall wall{kWallX, -5.0f, 5.0f};
  CompareWorld(WallScenario(car, planes, found, kWallX + 0.3f, 0.0f, kSpeed, wall), kFoundExact);
  CHECK_EQ(found.corner_updates + found.edge_updates, 0, "too far behind: none");
}

// One step longer than a tick (under 30 fps for a frame, the delta's cap): a
// car starting in front of the wall is found however far past it the step
// takes it, at 300 km/h 5.6 m, more than its own length.
TEST(collision_wall_query_long_step_no_tunneling) {
  WorldPlanes planes;
  Car car;
  Found found;
  const Wall wall{kWallX, -5.0f, 5.0f};
  for (float kmh : {30.0f, 100.0f, 200.0f, 300.0f}) {
    for (double dt : {1.0 / 50, 1.0 / 30, 0.05, 1.0 / 15}) {
      const float speed = kmh / 3.6f;
      const float front = kWallX - 0.5f * speed * float(dt);
      RunWorldDelta(WallScenario(car, planes, found, front, 0.0f, speed, wall), Split{"one", {dt}});
      CHECK(found.corner_updates + found.edge_updates > 0,
            std::format("the wall found at {} km/h in a {:.1f} ms step", kmh, dt * 1000));
    }
  }
}

// Moving away from the wall, and not moving in x and z (falling): no hit.
TEST(collision_wall_query_not_moving_into) {
  WorldPlanes planes;
  Car car;
  Found found;
  const Wall wall{kWallX, -5.0f, 5.0f};
  CompareWorld(WallScenario(car, planes, found, kWallX + 0.05f, 0.0f, -kSpeed, wall), kFoundExact);
  CHECK_EQ(found.corner_updates + found.edge_updates, 0, "moving away: none");
  WorldScenario s = WallScenario(car, planes, found, kWallX + 0.05f, 0.0f, 0.0f, wall);
  s.setup = [&] {
    car = MakeCar({}, 0);
    SetCarBox(car);
    PlaceBox(car, kWallX + 0.05f - 2.2f, 2.0f, 0.0f, 0.0f, 0.0f, -3.0f, 0.0f);
    found = {};
  };
  CompareWorld(s, kFoundExact);
  CHECK_EQ(found.corner_updates + found.edge_updates, 0, "falling: none");
}

// The corner pushed back onto the wall outside the wall's span (the wall a
// short piece 3 m off to the side): not found; and with the spans the other
// way round (lo > hi, TestCell's direction never gives it, set here), the
// reversed test, in and out of the span.
TEST(collision_wall_query_corner_span) {
  WorldPlanes planes;
  Car car;
  Found found;
  const Wall off{kWallX, 3.0f, 5.0f};
  CompareWorld(WallScenario(car, planes, found, kWallX - 0.13f, 0.0f, kSpeed, off), kFoundExact);
  CHECK_EQ(found.corner_updates, 0, "outside the span: no corner hit");
  for (float lo_hi : {1.0f, 3.0f}) {
    Note(std::format("reversed spans, the wall from {} to -{}", lo_hi, lo_hi));
    const Wall wall{kWallX, -5.0f, 5.0f};
    auto reverse = [lo_hi](tc::HostWallQuery& wq) {
      wq.span_a = lo_hi;
      wq.span_b = -lo_hi;
    };
    CompareWorld(WallScenario(car, planes, found, kWallX - 0.13f, 0.0f, kSpeed, wall, 0.0f,
                              reverse),
                 kFoundExact);
  }
}

// A short post (0.6 m of wall) inside the box's width: no corner within its
// span, so the edges' test finds it, pushing the post's ends out of the
// front face (the edge crossing it without an end through: its "neither"
// path). Both forms find it.
TEST(collision_wall_query_edge_post) {
  WorldPlanes planes;
  Car car;
  Found found;
  const Wall post{kWallX, -0.3f, 0.3f};
  CompareWorld(WallScenario(car, planes, found, kWallX - 0.13f, 0.0f, kSpeed, post),
               {{"found", 0.0, "the post found in the tick either way"},
                {"by_corner", 0.0, "never by a corner"},
                {"by_edge", 0.0, "by the edges"},
                {"normal.x", 0.0, "the wall's normal"}});
  CHECK(found.edge_updates > 0, "found by the edges");
}

// A wall end inside the box, the other outside (the wall from z 0.3 to 5):
// the end inside pushed out of the front face (one end used).
TEST(collision_wall_query_edge_one_end) {
  WorldPlanes planes;
  Car car;
  Found found;
  for (const Wall& w : {Wall{kWallX, 0.3f, 5.0f}, Wall{kWallX, -5.0f, -0.3f}}) {
    Note(std::format("the wall from z {} to {}", w.az, w.bz));
    CompareWorld(WallScenario(car, planes, found, kWallX - 0.13f, 0.4f, kSpeed, w), kFoundExact);
  }
}

// An edge's end through the wall without a corner hit: the box turned, so
// one corner leads; the wall's span holds only part of the box. The edge's
// end allowance (its move, divided by the share under delta time, clamped
// to the slope floor when small) decides. Swept over headings (either end
// of an edge leading), starting places around the wall and two speeds,
// each compared: found by the same test in both forms.
TEST(collision_wall_query_edge_end_through) {
  WorldPlanes planes;
  Car car;
  Found found;
  int by_edge = 0, places = 0;
  for (float heading : {0.5236f, -0.5236f, 2.618f, -2.618f}) {
    for (float start : {-0.13f, -0.02f, 0.0f, 0.02f, 0.06f, 0.1f, 0.15f}) {
      for (float speed : {kSpeed, 0.6f}) {
        const Wall wall{kWallX, -1.4f, 0.2f};
        // The leading corner's x from the center: the box's furthest +x.
        const float c = std::cos(heading), sn = std::sin(heading);
        const float lead = 2.2f * std::fabs(c) + 0.85f * std::fabs(sn);
        WorldScenario s = WallScenario(car, planes, found, 0.0f, 0.0f, speed, wall, heading);
        s.setup = [&, lead, start, speed, heading] {
          car = MakeCar({}, 0);
          SetCarBox(car);
          PlaceBox(car, kWallX + start - lead, 2.0f, 0.0f, heading, speed, 0.0f, 0.0f);
          found = {};
        };
        if (!CompareWorld(s, kFoundExact)) {
          Note(std::format("heading {}, the leading corner {} from the wall, {} m/s", heading,
                           start, speed));
        }
        by_edge += found.edge_updates > 0 ? 1 : 0;
        places++;
      }
    }
  }
  Note(std::format("{} of the {} places found by the edges", by_edge, places));
}

// A wall with one end inside the box (from z 0.3 out to 5, or -5 to -0.3)
// that the corners don't find (the box started the tick further behind it
// than their reach): only a side edge crosses it, neither of its ends gone
// through within the allowance, and the side edges push along their side
// faces (+z, -z), square to the wall's normal: not found, in either form.
TEST(collision_wall_query_edge_end_inside) {
  WorldPlanes planes;
  Car car;
  Found found;
  int by_edge = 0;
  for (const Wall& w : {Wall{kWallX, 0.3f, 5.0f}, Wall{kWallX, -5.0f, -0.3f}}) {
    for (float behind : {0.3f, 0.5f, 1.0f}) {
      for (float speed : {kSpeed, 0.6f}) {
        if (!CompareWorld(WallScenario(car, planes, found, kWallX + behind, 0.0f, speed, w),
                          kFoundExact)) {
          Note(std::format("the wall from z {} to {}, {} behind, {} m/s", w.az, w.bz, behind,
                           speed));
        }
        by_edge += found.edge_updates > 0 ? 1 : 0;
      }
    }
  }
  CHECK_EQ(by_edge, 0, "the side edges don't push across the wall");
}

// Walls at an angle with one end (or both) inside the box's footprint: the
// front edge crossing them, the corners' and the edges' paths all met over
// a sweep of angles, places and speeds; each compared, found by the same
// test in both forms.
TEST(collision_wall_query_angled_walls) {
  WorldPlanes planes;
  Car car;
  Found found;
  int by_edge = 0, by_corner = 0, places = 0;
  const float x = kWallX;
  const std::vector<Wall> walls = {
      {x - 0.3f, 0.2f, x + 1.0f, 3.0f},   {x - 0.3f, -0.2f, x + 1.0f, -3.0f},
      {x + 1.0f, -3.0f, x - 0.3f, -0.2f}, {x - 0.6f, 0.1f, x + 0.6f, 0.5f},
      {x - 0.2f, -0.4f, x + 0.2f, 0.4f},  {x + 0.3f, 0.4f, x - 0.3f, -0.4f},
      {x - 0.5f, 0.5f, x + 0.5f, -0.5f},  {x - 2.0f, 0.3f, x + 2.0f, 0.4f},
  };
  // Each also with its spans the other way round (lo > hi: never from
  // TestCell's direction, set here for the reversed tests).
  auto reverse = [](tc::HostWallQuery& wq) { std::swap(wq.span_a, wq.span_b); };
  for (const Wall& w : walls) {
    for (float start : {-0.25f, -0.1f, 0.0f, 0.1f, 0.25f, 0.5f}) {
      for (float speed : {kSpeed, 0.6f}) {
        CompareWorld(WallScenario(car, planes, found, kWallX + start, 0.0f, speed, w, 0.0f,
                                  reverse),
                     kFoundExact);
        if (!CompareWorld(WallScenario(car, planes, found, kWallX + start, 0.0f, speed, w),
                          kFoundExact)) {
          Note(std::format("the wall ({}, {}) to ({}, {}), the front {} from x {}, {} m/s", w.ax,
                           w.az, w.bx, w.bz, start, x, speed));
        }
        by_edge += found.edge_updates > 0 ? 1 : 0;
        by_corner += found.corner_updates > 0 ? 1 : 0;
        places++;
      }
    }
  }
  Note(std::format("{} places: {} found by the corners, {} by the edges", places, by_corner,
                   by_edge));
}

// Segments::Intersect2D's own cases: crossing, parallel, apart, touching
// at an end.
TEST(collision_wall_query_segments) {
  float ox = -9.0f, oz = -9.0f;
  CHECK_EQ(tc::SegmentsIntersect2D(0, -1, 0, 1, -1, 0, 1, 0, &ox, &oz), 1u, "a cross");
  CHECK_NEAR(ox, 0.0, 1e-6, "at x 0");
  CHECK_NEAR(oz, 0.0, 1e-6, "at z 0");
  ox = oz = -9.0f;
  CHECK_EQ(tc::SegmentsIntersect2D(0, 0, 1, 0, 0, 1, 1, 1, &ox, &oz), 0u, "parallel");
  CHECK_NEAR(ox, -9.0, 0.0, "not written");
  CHECK_EQ(tc::SegmentsIntersect2D(0, -1, 0, 1, 1, 0, 2, 0, &ox, &oz), 0u, "apart");
  CHECK_EQ(tc::SegmentsIntersect2D(0, -1, 0, 1, 2, -1, 2, 1, &ox, &oz), 0u, "apart, parallel");
  CHECK_EQ(tc::SegmentsIntersect2D(0, -1, 0, 1, 3, 3, 1, 1, &ox, &oz), 0u, "apart, the line beyond");
}

// Posts and wall ends driven into at frames of each length, stepped as the
// game steps them (SimStep_Count), from 20 starting distances (where in a step
// the wall is met): never missed more often than by the original's update once
// a tick, which itself misses a post at 80 m/s with the car turned.
TEST(collision_wall_query_ends_by_frame_time) {
  WorldPlanes planes;
  Car car;
  Found found;
  const Wall walls[] = {{kWallX, -0.3f, 0.3f}, {kWallX, 0.65f, 5.0f}, {kWallX, 0.2f, kWallX + 1.3f, 3.0f}};
  constexpr int kStarts = 20;
  for (const Wall& wall : walls) {
    for (float heading : {0.0f, 0.3f, 1.0f}) {
      for (float speed : {10.0f, 50.0f, 80.0f}) {
        auto missed = [&](double frame) {
          int count = 0;
          for (int i = 0; i < kStarts; i++) {
            const float gap = 2.4f + speed * float(i) / float(kStarts) / 15.0f;
            WorldScenario s = WallScenario(car, planes, found, 0.0f, 0.0f, speed, wall);
            s.setup = [&] {
              car = MakeCar({}, 0);
              SetCarBox(car);
              PlaceBox(car, kWallX - gap, 2.0f, 0.0f, heading, speed, 0.0f, 0.0f);
              found = {};
            };
            const double span = (double(gap) + 8.0) / speed;
            if (frame == 0.0) {
              s.ticks = int(std::ceil(span * 30));
              RunWorldOld(s);
            } else {
              s.ticks = int(std::ceil(span / frame));
              const int n = frame_pacing::SimStep_Count(frame);
              RunWorldDelta(s, Split{"", std::vector<double>(size_t(n), frame / n)});
            }
            count += found.corner_updates + found.edge_updates == 0;
          }
          return count;
        };
        const int old = missed(0.0);
        for (double frame : {1.0 / 60, 0.019, 0.025, 1.0 / 30, 0.05, 1.0 / 15}) {
          const int now = missed(frame);
          CHECK(now <= old, std::format("the wall from ({}, {}), heading {}, {} m/s, {:.1f} ms frames: missed {} "
                                        "of {}, the original {}",
                                        wall.ax, wall.az, heading, speed, frame * 1000, now, kStarts, old));
        }
      }
    }
  }
}

}  // namespace
}  // namespace unit_tests
