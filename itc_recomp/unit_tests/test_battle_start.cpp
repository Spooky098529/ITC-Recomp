// A battle round's start on the server's clock (multiplayer/race/
// start_timing.h): two games with clocks of their own, uneven pings and
// different frame rates go within a tick of each other.

#include "unit_tests/framework.h"

#include "multiplayer/net/clock.h"
#include "multiplayer/race/start_timing.h"

#include <algorithm>
#include <cstdio>
#include <optional>
#include <random>

namespace unit_tests {
namespace {

using multiplayer::net::Micros;
using multiplayer::race::StartWait;
namespace race = multiplayer::race;

constexpr Micros kSecond = 1'000'000;
constexpr Micros kTick = kSecond / 30;

struct Side {
  Micros clock;         // its steady clock against the server's
  Micros frame;         // a frame's length
  Micros loaded;        // the server's time it stands still at
  Micros hitch = 0;     // one long frame, in the countdown
};

// The server's time at which `side` goes, with the start named at `at` and
// known there from `known`.
Micros GoesAt(const Side& side, Micros at, Micros known, std::mt19937& random) {
  multiplayer::net::ServerClock clock;
  const auto delay = [&] { return Micros(20'000 + random() % 30'000); };
  StartWait wait;
  bool counting = false, hitched = false;
  Micros next_ping = 0, next_tick = Micros(random() % uint32_t(kTick));
  for (Micros now = 0; now < 30 * kSecond; now += side.frame) {
    if (counting && !hitched && side.hitch != 0) {
      hitched = true;
      now += side.hitch;
    }
    if (now >= next_ping) {
      const Micros out = delay(), back = delay();
      clock.Note(now + side.clock, now + out + back + side.clock, now + out);
      next_ping = now + kSecond / 4;
    }
    const Micros server = clock.ServerNow(now + side.clock);
    if (now < next_tick || now < side.loaded) {
      continue;
    }
    next_tick = std::max(next_tick + kTick, now);
    const std::optional<Micros> start = now >= known ? std::optional(at) : std::nullopt;
    if (!counting) {
      counting = wait.Next(start, server, now + side.clock) == StartWait::Step::kCountDown;
    } else if (race::CountdownIsOver(start, server)) {
      return now;
    }
  }
  return -1;
}

TEST(battle_start_together) {
  std::mt19937 random(1);
  Micros worst = 0, worst_late = 0;
  for (int i = 0; i < 400; i++) {
    const Micros at = 6 * kSecond + Micros(random() % 1'000'000);
    const Side fast{Micros(random()) * 1000, kSecond / 144, 2 * kSecond};
    const Side slow{Micros(random()), kSecond / 30, 5 * kSecond, i % 2 != 0 ? kSecond / 2 : 0};
    const Micros a = GoesAt(fast, at, at - kSecond, random);
    const Micros b = GoesAt(slow, at, at - kSecond + 80'000, random);
    CHECK(a > 0 && b > 0, "both go");
    worst = std::max(worst, a > b ? a - b : b - a);
    worst_late = std::max({worst_late, a - at - race::kCountdown, b - at - race::kCountdown});
  }
  std::printf("battle start: at most %lld ms apart, %lld ms after the server's moment\n",
              (long long)(worst / 1000), (long long)(worst_late / 1000));
  // A tick, a frame at 30, and half the pings' unevenness.
  CHECK(worst <= 2 * kTick + 20'000, "the two go within two ticks");
}

TEST(battle_start_loaded_once) {
  StartWait wait;
  CHECK(wait.Next(std::nullopt, 0, 5) == StartWait::Step::kSendLoaded, "told once");
  CHECK(wait.Next(std::nullopt, 0, 6) == StartWait::Step::kWait, "then waits");
  CHECK(wait.Next(1000, 999, 7) == StartWait::Step::kWait, "not before the moment");
  CHECK(wait.Next(1000, 1000, 8) == StartWait::Step::kCountDown, "at the moment");
}

TEST(battle_start_gives_up) {
  StartWait wait;
  wait.Next(std::nullopt, 0, 0);
  CHECK(wait.Next(std::nullopt, 0, race::kMostWait) == StartWait::Step::kWait, "still waiting");
  CHECK(wait.Next(std::nullopt, 0, race::kMostWait + 1) == StartWait::Step::kGiveUp, "gives up");
  CHECK(!race::CountdownIsOver(std::nullopt, 1'000'000'000), "no start: no go");
}

}  // namespace
}  // namespace unit_tests
