// Scrapes along a wall and car-to-car crashes by the frame's length: each
// frame stepped as the game steps it (frame_pacing::SimStep_Count), against
// the original's world update once a tick. When in a step a hit comes matters
// as much as the step's length, so every case runs from several starting
// distances (over the longest frame's travel) and their means are compared.

#include "unit_tests/fixtures_collision.h"

#include "frame_pacing/sim_step.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <numbers>

namespace unit_tests {
namespace {

using namespace collision_fixtures;

constexpr double kFrames[] = {1.0 / 144, 1.0 / 60, 0.018, 0.019, 1.0 / 50, 0.025, 1.0 / 30, 0.05, 1.0 / 15};

// `cars` driven for `span` seconds at `frame` s a frame (0: the original).
// `split_all`: the steps of at most 1/60 s used before 2026-12-22.
void Run(std::vector<Car>& cars, WorldPlanes& planes, const std::function<void()>& set_up, double span,
         double frame, bool split_all = false) {
  WorldScenario s;
  s.planes = &planes;
  s.setup = set_up;
  s.move = [&](double dt) {
    for (Car& c : cars) {
      Drift(c, dt);
    }
  };
  s.record = [](Recorder&) {};
  if (frame == 0.0) {
    s.ticks = int(std::ceil(span * 30 - 1e-6));
    RunWorldOld(s);
    return;
  }
  s.ticks = int(std::ceil(span / frame - 1e-6));
  const int n = split_all ? int(std::ceil(frame * 60.0 - 1e-3)) : frame_pacing::SimStep_Count(frame);
  RunWorldDelta(s, Split{"", std::vector<double>(size_t(n), frame / n)});
}

// A car running into a wall at 5 to 60 degrees, turned the way it goes: the
// speed it keeps, its bounce off the wall and its spin after 0.4 s, and never
// past the wall. Against the range of the original's outcomes, not their mean:
// at 40 m/s and 60 degrees it has two (about 9.5 or 16 m/s kept), by how far
// into the wall its check once a tick finds the car; steps of 1/60 s always
// give the second.
TEST(collision_long_steps_scrape) {
  WorldPlanes planes;
  planes.walls.push_back({-1.0f, 0.0f, 0.0f, -5.0f, 0x01000000, 9});
  constexpr int kStarts = 8;
  for (float speed : {15.0f, 40.0f}) {
    for (float degrees : {5.0f, 15.0f, 30.0f, 60.0f}) {
      const float a = degrees * float(std::numbers::pi) / 180.0f;
      struct Mean {
        double speed = 0.0, away = 0.0, spin = 0.0, furthest = -1e9;
        double low[3] = {1e9, 1e9, 1e9}, high[3] = {-1e9, -1e9, -1e9};
      };
      auto mean = [&](double frame) {
        Mean m;
        for (int i = 0; i < kStarts; i++) {
          std::vector<Car> cars(1);
          const float corner = 2.2f * std::sin(a) + 0.85f * std::cos(a);
          const float gap = speed * std::sin(a) / 15.0f * float(i) / float(kStarts);
          Run(cars, planes, [&] {
            cars[0] = MakeCar({}, 0);
            SetCarBox(cars[0]);
            PlaceBox(cars[0], 4.99f - corner - gap, 2.0f, 0.0f, a - float(std::numbers::pi) / 2.0f,
                     speed * std::sin(a), 0.0f, speed * std::cos(a));
          }, 0.4, frame);
          const vl::Vector& v = Velocity(cars[0]);
          const double values[3] = {std::hypot(v.x, v.z), v.x, Spin(cars[0]).y};
          m.speed += values[0] / kStarts;
          m.away += values[1] / kStarts;
          m.spin += values[2] / kStarts;
          for (size_t k = 0; k < 3; k++) {
            m.low[k] = std::min(m.low[k], values[k]);
            m.high[k] = std::max(m.high[k], values[k]);
          }
          m.furthest = std::max(m.furthest, double(Position(cars[0]).x));
        }
        return m;
      };
      const Mean old = mean(0.0);
      for (double frame : kFrames) {
        const Mean m = mean(frame);
        const std::string at = std::format(", {} m/s at {} degrees, {:.1f} ms frames", speed, degrees, frame * 1000);
        const double now[3] = {m.speed, m.away, m.spin};
        const double margin[3] = {0.01 * speed + 0.1, 0.01 * speed, 0.03};
        const char* const names[3] = {"the speed kept", "the bounce off the wall", "the spin"};
        for (size_t k = 0; k < 3; k++) {
          CHECK_NEAR(now[k], std::clamp(now[k], old.low[k], old.high[k]), margin[k], names[k] + at);
        }
        CHECK(m.furthest < 5.0 - 0.8, std::format("the car's middle short of the wall{}: {}", at, m.furthest));
      }
    }
  }
}

struct Crash {
  const char* name;
  float bx, bz, heading;  // B, from A (heading +x)
  float a_speed;
  float b_vx, b_vz;
};

// Rear, side, corner and offset crashes: the speeds both cars leave with.
TEST(collision_long_steps_crashes) {
  WorldPlanes planes;
  constexpr int kStarts = 8;
  const Crash crashes[] = {
      {"rear end", 4.45f, 0.0f, 0.0f, 40.0f, 25.0f, 0.0f},
      {"rear end, offset", 4.45f, 1.2f, 0.0f, 40.0f, 25.0f, 0.0f},
      {"the side", 3.1f, 0.0f, 1.5708f, 25.0f, 0.0f, 0.0f},
      {"the side at the tail", 3.1f, 1.8f, 1.5708f, 25.0f, 0.0f, 0.0f},
      {"a corner at 45 degrees", 4.4f, 0.8f, 0.7854f, 25.0f, 0.0f, 0.0f},
      {"a sideswipe", 1.0f, 1.75f, 0.0f, 40.0f, 38.0f, -4.0f},
      {"head-on, offset", 4.45f, 1.0f, 3.1416f, 25.0f, -25.0f, 0.0f},
  };
  for (const Crash& c : crashes) {
    auto mean = [&](double frame) {
      std::vector<double> m(4, 0.0);
      for (int i = 0; i < kStarts; i++) {
        std::vector<Car> cars(2);
        const float time = float(i) / float(kStarts) / 15.0f;
        Run(cars, planes, [&] {
          cars[0] = MakeCar({}, 0);
          cars[1] = MakeCar({}, 1);
          SetCarBox(cars[0]);
          SetCarBox(cars[1]);
          PlaceBox(cars[0], -(c.a_speed - c.b_vx) * time, 2.0f, c.b_vz * time, 0.0f, c.a_speed, 0.0f, 0.0f);
          PlaceBox(cars[1], c.bx, 2.0f, c.bz, c.heading, c.b_vx, 0.0f, c.b_vz);
        }, 0.4, frame);
        m[0] += Velocity(cars[0]).x / kStarts;
        m[1] += Velocity(cars[0]).z / kStarts;
        m[2] += Velocity(cars[1]).x / kStarts;
        m[3] += Velocity(cars[1]).z / kStarts;
      }
      return m;
    };
    const std::vector<double> old = mean(0.0);
    const double closing = std::hypot(c.a_speed - c.b_vx, c.b_vz);
    for (double frame : kFrames) {
      const std::vector<double> now = mean(frame);
      const char* const names[] = {"A's x", "A's z", "B's x", "B's z"};
      for (size_t k = 0; k < 4; k++) {
        CHECK_NEAR(now[k], old[k], 0.03 * closing,
                   std::format("{}: {} speed at {:.1f} ms frames", c.name, names[k], frame * 1000));
      }
    }
  }
}

// How often cars go through each other. The original's solve once a tick
// already lets them at high closing speeds, a thin overlap most. Against the
// steps of at most 1/60 s used before 2026-12-22: no more often, except at
// 50 ms frames, whose two steps of 25 ms leave 50 ms between solves (there up
// to 13 of 160 more, the cost of at most two steps).
TEST(collision_long_steps_passed_through) {
  WorldPlanes planes;
  struct Meeting {
    float bz, heading;
    bool parked;
  };
  const Meeting meetings[] = {{0.0f, 3.1416f, false}, {1.0f, 3.1416f, false}, {1.4f, 3.1416f, false},
                              {0.0f, 1.5708f, true},  {1.8f, 1.5708f, true},  {0.8f, 0.7854f, true},
                              {0.0f, 0.0f, true},     {1.2f, 0.0f, true}};
  constexpr int kStarts = 20;
  for (float closing : {10.0f, 20.0f, 30.0f, 40.0f, 60.0f}) {
    auto passed = [&](double frame, bool split_all) {
      int count = 0;
      for (const Meeting& m : meetings) {
        for (int i = 0; i < kStarts; i++) {
          std::vector<Car> cars(2);
          const float va = m.parked ? closing : closing / 2;
          Run(cars, planes, [&] {
            cars[0] = MakeCar({}, 0);
            cars[1] = MakeCar({}, 1);
            SetCarBox(cars[0]);
            SetCarBox(cars[1]);
            PlaceBox(cars[0], -closing * float(i) / float(kStarts) / 15.0f, 2.0f, 0.0f, 0.0f, va, 0.0f, 0.0f);
            PlaceBox(cars[1], 4.6f, 2.0f, m.bz, m.heading, m.parked ? 0.0f : -closing / 2, 0.0f, 0.0f);
          }, 0.1 + 9.0 / closing, frame, split_all);
          count += Velocity(cars[0]).x > 0.95f * va;
        }
      }
      return count;
    };
    std::string text = std::format("closing at {} m/s, of {}: original {}; split before/now:", closing,
                                   std::size(meetings) * kStarts, passed(0.0, false));
    for (double frame : kFrames) {
      const int now = passed(frame, false);
      const bool same_steps = int(std::ceil(frame * 60.0 - 1e-3)) == frame_pacing::SimStep_Count(frame);
      const int before = same_steps ? now : passed(frame, true);
      text += std::format(" {:.1f}ms {}/{}", frame * 1000, before, now);
      const int more = frame == 0.05 ? 13 : 1;
      CHECK(now <= before + more, std::format("closing at {} m/s, {:.1f} ms frames: {} through, {} before", closing,
                                              frame * 1000, now, before));
    }
    Note(text);
  }
}

}  // namespace
}  // namespace unit_tests
