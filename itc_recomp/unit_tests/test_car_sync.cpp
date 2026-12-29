// The opponent's car online (multiplayer/race/car_sync_path.h): one real car
// driven on one "PC", its updates sent through a made-up bad connection, and
// its copy on another PC stepped by the same physics and corrected as the game
// does it. How far the copy is off where the driven car really was at that
// time is printed for each connection and frame rate (-v), and checked.

#include "unit_tests/environment.h"
#include "unit_tests/fixtures.h"
#include "unit_tests/fixtures_collision.h"
#include "unit_tests/framework.h"

#include "frame_pacing/sim_step.h"
#include "multiplayer/net/bad_network.h"
#include "multiplayer/race/car_sync_car.h"
#include "multiplayer/race/car_sync_path.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <format>
#include <functional>
#include <numbers>
#include <random>
#include <vector>

namespace unit_tests {
namespace {

namespace cp = car_physics;
namespace net = multiplayer::net;
namespace race = multiplayer::race;
using net::Micros;

constexpr double kSecond = 1e6;

// --- A PC: frames at a rate, each a little early or late, and its cars ---

struct Pc {
  double fps = 60;
  bool fixed = false;         // no Unlock FPS: two 1/60 s steps a frame
  Micros clock_error = 0;     // its idea of the server's clock
  std::mt19937 random{7};
  Micros next = 0;
  double since = 0;           // when the last frame began, seconds
  race::PoseClock clock;

  // The frame that begins at `next`: its simulated seconds.
  double Begin() {
    const double now = double(next) / kSecond;
    const double stepped = fixed ? 1.0 / 30 : std::min(now - since, 1.0 / 15);
    since = now;
    return stepped;
  }
  void End() {
    const double uneven = (double(random()) / 4294967296.0 - 0.5) * 0.2;
    next += Micros(kSecond / fps * (1 + uneven));
  }
};

void StepCar(Car& car, double seconds, bool fixed) {
  if (fixed) {
    FixedStep(car);
    FixedStep(car);
    return;
  }
  const int steps = frame_pacing::SimStep_Count(seconds);
  for (int i = 0; i < steps; i++) {
    DeltaSimStep(car, seconds / steps);
  }
}

// --- The drive: 20 s of what a player does ---

InputSpec Drive(double t) {
  InputSpec in;
  in.throttle = 1.0f;
  const auto during = [&](double from, double to) { return t >= from && t < to; };
  if (during(4.0, 5.2)) {  // into a long bend
    in.steering = 0.25f;
  } else if (during(5.2, 5.6)) {
    in.steering = -0.1f;
  } else if (during(6.5, 7.6)) {  // hard on the brakes
    in.throttle = 0.0f;
    in.brake = 1.0f;
  } else if (during(7.6, 8.8)) {  // a tight corner
    in.throttle = 0.3f;
    in.steering = -0.6f;
  } else if (during(10.0, 10.5)) {  // a quick change of lane and back
    in.steering = 0.35f;
  } else if (during(10.5, 11.0)) {
    in.steering = -0.35f;
  } else if (during(12.5, 13.0)) {  // a stab of the brakes
    in.throttle = 0.0f;
    in.brake = 0.8f;
  } else if (during(14.0, 14.6)) {  // the handbrake
    in.throttle = 0.0f;
    in.handbrake = 1.0f;
    in.steering = 0.4f;
  } else if (during(14.6, 15.2)) {
    in.steering = -0.3f;
  } else if (t >= 17.0) {  // weaving
    in.steering = float(0.2 * std::sin((t - 17.0) * 4.0));
  }
  return in;
}
constexpr double kDriveSeconds = 20.0;

struct Truth {
  double at;  // microseconds
  race::Motion motion;
};
// Where the driven car was at `at`: between the two frames around it.
bool TruthAt(const std::vector<Truth>& path, double at, race::Motion& out) {
  const auto after = std::lower_bound(path.begin(), path.end(), at,
                                      [](const Truth& t, double v) { return t.at < v; });
  if (after == path.begin() || after == path.end()) {
    return false;
  }
  const Truth& a = *(after - 1);
  const Truth& b = *after;
  const double share = b.at > a.at ? (at - a.at) / (b.at - a.at) : 0.0;
  out = a.motion;
  out.position = a.motion.position + (b.motion.position - a.motion.position) * share;
  out.orientation = race::Turned(
      a.motion.orientation, race::TurnBetween(a.motion.orientation, b.motion.orientation) * share);
  return true;
}

enum class Way {
  kOurs,
  kOriginal,  // the 360's: each update's position as it is, when it comes
};

struct Result {
  double mean = 0, p95 = 0, most = 0;  // meters off
  double angle_p95 = 0;                // degrees off
  double jerk_p95 = 0;                 // m: how unevenly it moved, a frame against its speed
  uint32_t snaps = 0;
  int refused = 0;
  double top_speed = 0, turned = 0;  // of the driven car: m/s, degrees in all
};

struct Case {
  const char* name;
  net::BadNetworkSettings network;
};

double Percentile(std::vector<double>& v, double share) {
  if (v.empty()) {
    return 0;
  }
  const size_t at = std::min(v.size() - 1, size_t(double(v.size()) * share));
  std::nth_element(v.begin(), v.begin() + ptrdiff_t(at), v.end());
  return v[at];
}

Result Play(const net::BadNetworkSettings& network, double sender_fps, double receiver_fps,
            bool fixed, Way way, Micros clock_error = 3000) {
  const CarSpec fast{.gearbox = Gearbox::kAutomatic, .torque = 300.0f};
  Car mine = MakeCar(fast, 0);
  Car copy = MakeCar(fast, 1);
  Place(copy, race::ReadMotion(mine.h).position.x, race::ReadMotion(mine.h).position.y,
        race::ReadMotion(mine.h).position.z);
  for (Car* c : {&mine, &copy}) {
    Settle(*c);
    SetForwardSpeed(*c, 50.0f);
    MatchWheelSpins(*c);
    SetGear(*c, 4);
  }

  Pc sender{.fps = sender_fps, .fixed = fixed, .random = std::mt19937(3)};
  Pc receiver{.fps = receiver_fps, .fixed = fixed, .clock_error = clock_error,
              .random = std::mt19937(5), .next = 4000};
  net::BadNetwork<net::CarUpdate> wire(network, 11);
  race::SendTimer timer;
  race::OpponentPath path;
  race::OpponentInput input;
  std::vector<Truth> truth;
  struct Seen {
    double at;
    race::Motion motion;
    double stepped;
  };
  std::vector<Seen> seen;
  Result result;
  uint32_t number = 0;

  while (double(sender.next) < kDriveSeconds * kSecond) {
    if (sender.next <= receiver.next) {
      const Micros now = sender.next;
      const double stepped = sender.Begin();
      SetInput(mine, Drive(double(now) / kSecond));
      StepCar(mine, stepped, fixed);
      const Micros at = sender.clock.Advance(stepped, now);
      const race::Motion motion = race::ReadMotion(mine.h);
      truth.push_back({double(at), motion});
      if (timer.Due(now)) {
        net::CarUpdate update;
        update.number = ++number;
        update.at = uint64_t(at);
        update.input = race::WriteInput(*mine.in, mine.h);
        race::SetMotion(update, motion);
        wire.Put(update, now);
      }
      sender.End();
      continue;
    }
    const Micros now = receiver.next, server = now + receiver.clock_error;
    const double stepped = receiver.Begin();
    std::optional<net::CarUpdate> newest;
    while (auto update = wire.Take(now)) {
      // The session leaves the late ones out.
      if (path.last() && update->number <= path.last()->number) {
        continue;
      }
      result.refused += path.Receive(*update, server) ? 0 : 1;
      newest = update;
    }
    if (path.heard()) {
      input.Apply(path.Coasting(server) ? nullptr : path.last(), stepped, *copy.in, copy.h);
    }
    if (way == Way::kOriginal && newest) {
      const race::Motion from = race::MotionOf(*newest), car = race::ReadMotion(copy.h);
      race::Correction c;
      c.move = from.position - car.position;
      c.turn = race::TurnBetween(car.orientation, from.orientation);
      race::Correct(copy.vehicle, copy.h, c, Frame());
    }
    StepCar(copy, stepped, fixed);
    const Micros at = receiver.clock.Advance(stepped, server);
    if (way == Way::kOurs) {
      if (const auto c = path.Step(race::ReadMotion(copy.h), at, stepped)) {
        race::Correct(copy.vehicle, copy.h, *c, Frame());
      }
    }
    // Against the real time, so the clock's own error counts.
    seen.push_back({double(at - receiver.clock_error), race::ReadMotion(copy.h), stepped});
    receiver.End();
  }

  std::vector<double> off, angle, jerk;
  for (size_t i = 0; i < seen.size(); i++) {
    race::Motion was;
    if (seen[i].at < 1.0 * kSecond || !TruthAt(truth, seen[i].at, was)) {
      continue;
    }
    off.push_back(race::Length(seen[i].motion.position - was.position));
    angle.push_back(race::Length(race::TurnBetween(seen[i].motion.orientation, was.orientation)) *
                    180 / std::numbers::pi);
    if (i > 0) {
      const race::Vec3 moved = seen[i].motion.position - seen[i - 1].motion.position;
      const race::Vec3 expected =
          (seen[i].motion.velocity + seen[i - 1].motion.velocity) * (seen[i].stepped / 2);
      jerk.push_back(race::Length(moved - expected));
    }
  }
  for (const double d : off) {
    result.mean += d / double(off.size());
    result.most = std::max(result.most, d);
  }
  result.p95 = Percentile(off, 0.95);
  result.angle_p95 = Percentile(angle, 0.95);
  result.jerk_p95 = Percentile(jerk, 0.95);
  for (size_t i = 1; i < truth.size(); i++) {
    result.top_speed = std::max(result.top_speed, race::Length(truth[i].motion.velocity));
    result.turned += race::Length(race::TurnBetween(truth[i - 1].motion.orientation,
                                                    truth[i].motion.orientation)) *
                     180 / std::numbers::pi;
  }
  result.snaps = path.snaps();
  return result;
}

std::string Show(const Result& r) {
  return std::format("mean {:.3f} m, 95% under {:.3f} m, most {:.3f} m; angle 95% {:.2f} deg; uneven "
                     "95% {:.4f} m; {} snaps",
                     r.mean, r.p95, r.most, r.angle_p95, r.jerk_p95, r.snaps);
}

constexpr Micros kMs = 1000;
constexpr Case kConnections[] = {
    {"no delay", {}},
    {"25 ms, 5 jitter", {.delay = 25 * kMs, .jitter = 5 * kMs}},
    {"50 ms, 15 jitter, 1% lost", {.delay = 50 * kMs, .jitter = 15 * kMs, .loss = 0.01}},
    {"100 ms, 30 jitter, 5% lost", {.delay = 100 * kMs, .jitter = 30 * kMs, .loss = 0.05}},
    {"150 ms, 60 jitter, 10% lost", {.delay = 150 * kMs, .jitter = 60 * kMs, .loss = 0.10}},
};
// Meters: the mean and the most allowed for each connection above.
constexpr double kMeanLimit[] = {0.2, 0.2, 0.2, 0.25, 0.3};
constexpr double kMostLimit[] = {0.5, 0.5, 0.6, 0.8, 1.0};

TEST(car_sync_prediction_error) {
  {
    const Result drive = Play({}, 60, 60, false, Way::kOurs);
    Note(std::format("the drive: up to {:.0f} m/s, {:.0f} degrees turned in all", drive.top_speed,
                     drive.turned));
    CHECK(drive.top_speed > 45 && drive.turned > 180, "the drive is worth following");
  }
  for (const double fps : {30.0, 60.0, 144.0}) {
    for (size_t i = 0; i < std::size(kConnections); i++) {
      const Case& c = kConnections[i];
      const Result ours = Play(c.network, fps, fps, fps == 30.0, Way::kOurs);
      const Result original = Play(c.network, fps, fps, fps == 30.0, Way::kOriginal);
      Note(std::format("{:3.0f} fps, {}: {}", fps, c.name, Show(ours)));
      Note(std::format("         the original's way: {}", Show(original)));
      const std::string at = std::format(" at {} fps, {}", fps, c.name);
      CHECK(ours.mean < kMeanLimit[i], std::format("mean {:.3f} m{}", ours.mean, at));
      CHECK(ours.most < kMostLimit[i], std::format("most {:.3f} m{}", ours.most, at));
      CHECK(ours.refused == 0, "no real update refused" + at);
      if (i > 0) {
        CHECK(ours.mean < original.mean / 2, "half the original's error at most" + at);
      }
    }
  }
}

// Two PCs with different frame rates.
TEST(car_sync_mixed_frame_rates) {
  for (const auto& [a, b] : {std::pair{144.0, 40.0}, std::pair{40.0, 144.0}, std::pair{60.0, 144.0}}) {
    const Result r = Play(kConnections[2].network, a, b, false, Way::kOurs);
    Note(std::format("{} fps seen at {} fps, {}: {}", a, b, kConnections[2].name, Show(r)));
    CHECK(r.mean < 0.2, std::format("mean {:.3f} m, {} to {} fps", r.mean, a, b));
    CHECK(r.most < 0.6, std::format("most {:.3f} m, {} to {} fps", r.most, a, b));
  }
}

// Nothing for four seconds in the middle: the copy coasts, then is put back.
TEST(car_sync_silence) {
  race::OpponentPath path;
  net::CarUpdate update;
  update.orientation = {0, 0, 0, 1};
  update.velocity = {40, 0, 0};
  update.at = 1'000'000;
  CHECK(path.Coasting(1'000'000), "coasting before the first update");
  CHECK(path.Receive(update, 1'050'000), "a real update is taken");
  CHECK(!path.Coasting(1'250'000), "still driven after 200 ms");
  CHECK(path.Coasting(1'350'000), "coasting after 300 ms");

  // 4 s later, 160 m on: placed anew, at once.
  race::Motion car;
  car.orientation = {0, 0, 0, 1};
  (void)path.Step(car, 1'050'000, 1.0 / 60);
  update.at = 5'000'000;
  update.position = {160, 0, 0};
  CHECK(path.Receive(update, 5'050'000), "the updates are back");
  const auto c = path.Step(car, 5'050'000, 1.0 / 60);
  CHECK(c && c->snap, "a large error snaps");
  CHECK_NEAR(c ? c->move.x : 0.0, 162.0, 0.01, "to where the update says the car is by now");

  // An old one, a repeated one, and what no car does.
  CHECK(!path.Receive(update, 5'060'000), "a repeated update is left out");
  update.at = 6'000'000;
  update.velocity = {400, 0, 0};
  CHECK(!path.Receive(update, 6'000'000), "too fast");
  update.velocity = {40, 0, 0};
  update.orientation = {0, 0, 0, 0};
  CHECK(!path.Receive(update, 6'000'000), "no orientation");
}

TEST(car_sync_send_rate) {
  for (const double fps : {20.0, 30.0, 45.0, 60.0, 144.0, 1000.0}) {
    race::SendTimer timer;
    Pc pc{.fps = fps};
    int sent = 0;
    while (double(pc.next) < 20 * kSecond) {
      sent += timer.Due(pc.next) ? 1 : 0;
      pc.End();
    }
    CHECK_NEAR(sent / 20.0, std::min(fps, 30.0), 0.5, std::format("updates a second at {} fps", fps));
  }
}

// In slow motion the steps fall behind the server's clock; the times sent don't.
TEST(car_sync_clock) {
  race::PoseClock clock;
  Micros last = 0, off = 0;
  for (int i = 0; i < 200; i++) {
    const Micros server = 1'000'000 + i * 50'000;
    const Micros at = clock.Advance(1.0 / 30, server);
    CHECK(at >= last, "it never goes back");
    off = std::max(off, server - at);
    last = at;
  }
  CHECK(off <= race::kMostClockOff, std::format("{} us behind at most", off));
}

// A shift the driver makes by hand reaches the copy, though the update with
// the press itself never says so.
TEST(car_sync_gears) {
  Car mine = MakeCar({}, 0);
  Car copy = MakeCar({}, 1);
  for (Car* c : {&mine, &copy}) {
    Settle(*c);
    SetForwardSpeed(*c, 15.0f);
    MatchWheelSpins(*c);
    SetGear(*c, 2);
  }
  race::OpponentInput input;
  const auto run = [&](double seconds) {
    for (int i = 0; i < int(seconds * 60); i++) {
      net::CarUpdate update;
      update.input = race::WriteInput(*mine.in, mine.h);
      input.Apply(&update, 1.0 / 60, *copy.in, copy.h);
      DeltaSimStep(mine, 1.0 / 60);
      DeltaSimStep(copy, 1.0 / 60);
    }
  };
  SetInput(mine, {.throttle = 1.0f});
  run(0.3);
  SetInput(mine, {.throttle = 1.0f, .flags = kInputShiftUp});
  run(0.1);
  CHECK(mine.h->gear == 3, std::format("the driven car shifted: {}", mine.h->gear));
  CHECK(copy.h->gear == 3, std::format("its copy too: {}", copy.h->gear));
  SetGear(copy, 1);
  run(1.0);
  CHECK(copy.h->gear == mine.h->gear, std::format("two gears off is put right: {}", copy.h->gear));

  // One from a sender that doesn't say its gear: the presses as they are.
  net::CarUpdate plain;
  const int gear = copy.h->gear;
  input.Apply(&plain, 1.0 / 60, *copy.in, copy.h);
  CHECK(copy.h->gear == gear && copy.in->flags == 0, "no gear said, none changed");
}

// --- Two games, each with its own car and the other's copy, running into each
// other: each decides the hit for its own car, and both must end up agreeing ---

struct Bump {
  const char* name;
  float bx, bz, b_heading;  // the second car, from the first (heading +x)
  float a_speed, b_speed;
  float a_steers = 0;  // from 0.3 s to 0.7 s: the other game hears of it late
};

struct Agreement {
  double after_hit = 0;  // meters, the most from 0.5 s after the first touch on
  double at_most = 0;    // meters, the most ever
  double at_end = 0;     // meters, over the last half second
  uint32_t snaps = 0;
  bool touched[2] = {};
};

Agreement RunBump(const Bump& bump, Micros delay) {
  // Both games in one collision world, a kilometer apart, in step.
  constexpr double kApart = 1000;
  collision_fixtures::WorldPlanes planes;  // none: no walls
  Car own[2] = {MakeCar({}, 0), MakeCar({}, 1)};
  Car copy[2] = {MakeCar({}, 2), MakeCar({}, 3)};  // copy[g]: in game g, of the other's car
  const auto place = [&](Car& c, int which, int game) {
    const float z = float(game * kApart);
    const float height = float(race::ReadMotion(c.h).position.y);
    Place(c, which == 0 ? 0.0f : bump.bx, height, (which == 0 ? 0.0f : bump.bz) + z,
          which == 0 ? 0.0f : bump.b_heading);
    Settle(c, 0.5);
    collision_fixtures::SetCarBox(c);
    cp::CollisionObjectResetTransform(c.h->collision_object, Frame());
    SetForwardSpeed(c, which == 0 ? bump.a_speed : bump.b_speed);
    MatchWheelSpins(c);
    SetGear(c, 3);
    SetInput(c, {.throttle = 0.3f});
  };
  place(own[0], 0, 0);
  place(copy[0], 1, 0);
  place(own[1], 1, 1);
  place(copy[1], 0, 1);
  collision_fixtures::ResetWorldClock();
  collision_fixtures::RaceRecords records({&own[0], &own[1], &copy[0], &copy[1]});

  net::BadNetwork<net::CarUpdate> wire[2] = {
      net::BadNetwork<net::CarUpdate>({.delay = delay, .jitter = delay / 5}, 1),
      net::BadNetwork<net::CarUpdate>({.delay = delay, .jitter = delay / 5}, 2)};
  race::OpponentPath path[2];
  race::OpponentInput input[2];
  race::SendTimer timer[2];
  Agreement result;
  Micros first_touch = 0;
  const cp::CollisionGuestCall guest = planes.Guest();
  constexpr double kStep = 1.0 / 60;
  constexpr int kFrames = 240;
  for (int i = 1; i <= kFrames; i++) {
    const Micros now = 1'000'000 + Micros(i * kStep * kSecond);
    SetInput(own[0], {.steering = i >= 18 && i < 42 ? bump.a_steers : 0.0f, .throttle = 0.3f});
    for (int g = 0; g < 2; g++) {
      while (auto update = wire[1 - g].Take(now)) {
        // Into this game's part of the world.
        update->position[2] += float(g == 0 ? -kApart : kApart);
        path[g].Receive(*update, now);
      }
      if (path[g].heard()) {
        input[g].Apply(path[g].last(), kStep, *copy[g].in, copy[g].h);
      }
      DeltaSimStep(own[g], kStep);
      DeltaSimStep(copy[g], kStep);
    }
    collision_fixtures::DeltaWorldUpdate(kStep, guest);
    for (int g = 0; g < 2; g++) {
      for (const auto& contact : collision_fixtures::Contacts(own[g].h->collision_object)) {
        if (contact.other != 0) {
          path[g].NoteTouch(now);
          result.touched[g] = true;
          first_touch = first_touch == 0 ? now : first_touch;
        }
      }
      if (const auto c = path[g].Step(race::ReadMotion(copy[g].h), now, kStep)) {
        race::Correct(copy[g].vehicle, copy[g].h, *c, Frame());
      }
      if (timer[g].Due(now)) {
        net::CarUpdate update;
        update.number = uint32_t(i);
        update.at = uint64_t(now);
        update.input = race::WriteInput(*own[g].in, own[g].h);
        race::SetMotion(update, race::ReadMotion(own[g].h));
        wire[g].Put(update, now);
      }
    }
    for (int g = 0; g < 2; g++) {
      race::Vec3 there = race::ReadMotion(copy[1 - g].h).position;
      there.z += g == 0 ? -kApart : kApart;
      const double off = race::Length(there - race::ReadMotion(own[g].h).position);
      result.at_most = std::max(result.at_most, off);
      if (first_touch != 0 && now - first_touch > 500'000) {
        result.after_hit = std::max(result.after_hit, off);
      }
      if (i > kFrames - 30) {
        result.at_end = std::max(result.at_end, off);
      }
    }
  }
  result.snaps = path[0].snaps() + path[1].snaps();
  return result;
}

TEST(car_sync_hits) {
  const Bump bumps[] = {
      {"rear end", 6.0f, 0.0f, 0.0f, 30.0f, 22.0f},
      {"rear end, offset", 6.0f, 1.0f, 0.0f, 30.0f, 22.0f},
      {"a sideswipe", 0.5f, 2.6f, 0.08f, 30.0f, 30.0f},
      {"leaning on each other", 0.3f, 2.0f, 0.02f, 30.0f, 30.0f},
      {"a sudden swerve into the other", 0.5f, 2.4f, 0.0f, 35.0f, 34.0f, 0.5f},
      {"a sudden swerve across its nose", -4.0f, 2.4f, 0.0f, 35.0f, 37.0f, 0.5f},
  };
  for (const Bump& bump : bumps) {
    for (const Micros delay : {Micros(30'000), Micros(80'000)}) {
      const Agreement a = RunBump(bump, delay);
      const std::string at = std::format("{}, {} ms", bump.name, delay / 1000);
      Note(std::format("{}: the games differ by {:.2f} m at most, {:.2f} m from 0.5 s after the hit, "
                       "{:.2f} m at the end; {} snaps; touched {} {}",
                       at, a.at_most, a.after_hit, a.at_end, a.snaps, a.touched[0], a.touched[1]));
      CHECK(a.touched[0] && a.touched[1], "both games saw the hit: " + at);
      CHECK(a.at_most < 0.4, std::format("{:.2f} m apart at most: {}", a.at_most, at));
      CHECK(a.at_end < 0.1, std::format("{:.2f} m apart at the end: {}", a.at_end, at));
    }
  }
}

}  // namespace
}  // namespace unit_tests
