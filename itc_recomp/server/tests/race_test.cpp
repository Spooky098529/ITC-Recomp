// src/race.h: loading, starts, updates passed on or refused, results.

#include "src/race.h"

#include <cmath>
#include <limits>
#include <random>
#include <vector>

#include "tests/test.h"

using namespace multiplayer::net;
using server::Race;

namespace {

constexpr uint32_t kRace = 77;
constexpr Micros kSecond = 1'000'000;
constexpr Micros kBegin = 5000 * kSecond;

struct Sent {
  int racer;
  Bytes message;
  bool reliable;
};

struct Fixture {
  explicit Fixture(uint8_t wins_needed = 1)
      : race(kRace, Rules{3, wins_needed, 0}, 3,
             [this](int racer, const Bytes& message, bool reliable) {
               sent.push_back({racer, message, reliable});
             }) {}

  template <class M>
  bool Say(int racer, const M& message) {
    return race.Message(racer, Write(message), now);
  }
  // The last M sent to `racer`.
  template <class M>
  std::optional<M> Got(int racer) const {
    for (auto it = sent.rbegin(); it != sent.rend(); ++it) {
      if (it->racer == racer && TypeOf(it->message) == M::kType) {
        return Read<M>(it->message);
      }
    }
    return std::nullopt;
  }
  template <class M>
  int Count(int racer) const {
    int count = 0;
    for (const Sent& one : sent) {
      count += one.racer == racer && TypeOf(one.message) == M::kType ? 1 : 0;
    }
    return count;
  }
  void Wait(Micros time) {
    for (const Micros end = now + time; now < end;) {
      now = std::min(end, now + 50'000);
      race.Tick(now);
    }
  }
  void Load(uint8_t round) {
    CHECK(Say(0, Loaded{kRace, round}));
    CHECK(Say(1, Loaded{kRace, round}));
  }
  // Loaded, and past the start.
  void Go(uint8_t round) {
    Load(round);
    Wait(2 * kSecond);
  }
  CarUpdate Update(uint8_t round, uint32_t number, uint32_t sp = kFullSp) const {
    CarUpdate update;
    update.race = kRace;
    update.round = round;
    update.number = number;
    update.at = uint64_t(now);
    update.sp = sp;
    update.orientation = {0, 0, 0, 1};
    return update;
  }
  bool Passed(int racer, const CarUpdate& update) {
    const int before = Count<CarUpdate>(1 - racer);
    CHECK(Say(racer, update));
    return Count<CarUpdate>(1 - racer) == before + 1;
  }
  void Report(int racer, uint8_t round, Winner winner, uint32_t own_sp, uint32_t route = 0) {
    CHECK(Say(racer, RoundReport{kRace, round, winner, own_sp, route}));
  }
  void Both(uint8_t round, Winner winner) {
    Report(0, round, winner, winner == Winner::kGuest ? 0 : 500, 100u + round);
    Report(1, round, winner, winner == Winner::kHost ? 0 : 500, 200u + round);
  }

  std::vector<Sent> sent;
  Micros now = kBegin;
  Race race;
};

}  // namespace

TEST(race_start_waits_for_both) {
  Fixture f(2);
  for (int racer = 0; racer < 2; racer++) {
    const auto setup = f.Got<RaceSetup>(racer);
    CHECK(setup && setup->race == kRace && setup->course == 3 && setup->wins_needed == 2);
  }
  CHECK(f.Say(1, Loaded{kRace, 0}));
  CHECK(f.Say(1, Loaded{kRace, 0}));
  CHECK(!f.Got<RoundStart>(0));
  f.Wait(10 * kSecond);
  CHECK(!f.Got<RoundStart>(0));
  CHECK(f.Say(0, Loaded{kRace, 0}));
  const auto host = f.Got<RoundStart>(0);
  const auto guest = f.Got<RoundStart>(1);
  CHECK(host && guest && host->at == guest->at && host->round == 0 && host->race == kRace);
  CHECK(host && host->at >= uint64_t(f.now + kSecond / 2) && host->at <= uint64_t(f.now + 5 * kSecond));
  CHECK(f.Say(0, Loaded{kRace, 0}));  // again: no second start
  CHECK(f.Count<RoundStart>(0) == 1);
  for (const Sent& one : f.sent) {
    CHECK(one.reliable);
  }
}

TEST(race_loading_never_finishes) {
  Fixture f;
  f.Wait(80 * kSecond);
  CHECK(!f.race.over());
  CHECK(f.Say(0, Loaded{kRace, 0}));
  f.Wait(20 * kSecond);
  CHECK(f.race.over() && f.race.failed());
  CHECK(!f.Got<RoundStart>(0) && !f.Got<RoundResult>(0));
  CHECK(f.Say(1, Loaded{kRace, 0}));  // too late
  CHECK(!f.Got<RoundStart>(0));

  // A later round's loading counts from the result before it.
  Fixture g(2);
  g.Go(0);
  g.Wait(300 * kSecond);  // a long round is no trouble
  g.Both(0, Winner::kHost);
  g.Wait(80 * kSecond);
  CHECK(!g.race.over());
  g.Wait(20 * kSecond);
  CHECK(g.race.over() && g.race.failed());
}

TEST(race_updates_passed_on) {
  Fixture f;
  CHECK(!f.Passed(0, f.Update(0, 1)));  // nobody has loaded
  f.Load(0);
  CHECK(f.Passed(0, f.Update(0, 1, 0)));  // before the start the SP may be an old one
  f.Wait(2 * kSecond);
  const CarUpdate update = f.Update(0, 2);
  CHECK(f.Passed(0, update));
  CHECK(f.sent.back().racer == 1 && !f.sent.back().reliable && f.sent.back().message == Write(update));
  CHECK(f.Passed(1, f.Update(0, 1)));
  CHECK(!f.Passed(0, f.Update(0, 2)));  // repeated
  CHECK(!f.Passed(0, f.Update(0, 1)));  // late
  CHECK(!f.Passed(0, f.Update(1, 3)));  // another round's
  CarUpdate other = f.Update(0, 3);
  other.race = kRace - 1;
  CHECK(!f.Passed(0, other));
  CHECK(f.Passed(0, f.Update(0, 3)));
  // Still after the own report: the opponent is racing on.
  f.Report(0, 0, Winner::kGuest, 0);
  CHECK(f.Passed(0, f.Update(0, 4, 0)));
  f.Report(1, 0, Winner::kGuest, 500);
  CHECK(!f.Passed(0, f.Update(0, 5, 0)));
}

TEST(race_impossible_updates_refused) {
  Fixture f;
  f.Go(0);
  CHECK(f.Passed(0, f.Update(0, 1, 9000)));
  f.Wait(kSecond / 10);
  uint32_t number = 2;
  const auto refused = [&](auto change) {
    CarUpdate update = f.Update(0, number++, 9000);
    change(update);
    return !f.Passed(0, update);
  };
  CHECK(!refused([](CarUpdate&) {}));
  CHECK(refused([](CarUpdate& u) { u.sp = 9001; }));
  CHECK(refused([](CarUpdate& u) { u.velocity = {200, 0, 200}; }));
  CHECK(refused([](CarUpdate& u) { u.velocity = {3e38f, 3e38f, 3e38f}; }));
  CHECK(refused([](CarUpdate& u) { u.spin = {0, -101, 0}; }));
  CHECK(refused([](CarUpdate& u) { u.orientation = {}; }));
  CHECK(refused([](CarUpdate& u) { u.orientation = {1, 1, 1, 1}; }));
  CHECK(refused([](CarUpdate& u) { u.position = {500, 0, 0}; }));
  CHECK(refused([](CarUpdate& u) { u.position = {0, -3e38f, 0}; }));
  CHECK(refused([](CarUpdate& u) { u.at += 3 * kSecond; }));
  CHECK(refused([](CarUpdate& u) { u.at -= 3 * kSecond; }));
  CHECK(refused([](CarUpdate& u) { u.at -= kSecond / 5; }));  // before the last one's
  CHECK(refused([](CarUpdate& u) { u.at = 0; }));
  CHECK(refused([](CarUpdate& u) { u.at = UINT64_MAX; }));
  CHECK(!refused([](CarUpdate& u) { u.velocity = {90, -20, 90}; }));
  CHECK(!refused([](CarUpdate& u) { u.position = {60, 0, 0}; }));  // put back on the road
  // Far, but there was time to get there.
  f.Wait(3 * kSecond);
  CHECK(!refused([](CarUpdate& u) { u.position = {700, 0, 0}; }));

  // Not finite: no game writes that.
  CarUpdate bad = f.Update(0, number);
  bad.position[1] = std::numeric_limits<float>::quiet_NaN();
  CHECK(!f.Say(0, bad));
}

TEST(race_updates_limited) {
  Fixture f;
  f.Go(0);
  // A game's rate, bunched up by the network a second at a time.
  int passed = 0;
  uint32_t number = 1;
  for (int second = 0; second < 20; second++) {
    for (int i = 0; i < 30; i++) {
      passed += f.Passed(0, f.Update(0, number++)) ? 1 : 0;
    }
    f.Wait(kSecond);
  }
  CHECK(passed == 600);
  // A flood.
  passed = 0;
  for (int i = 0; i < 100'000; i++) {
    f.now += 100;
    const size_t sent = f.sent.size();
    f.Say(0, f.Update(0, number++));
    passed += f.sent.size() > sent ? 1 : 0;
  }
  CHECK(passed >= 600 && passed <= 700);  // 10 s
  CHECK(f.Passed(1, f.Update(0, 1)));      // the other isn't held back
}

TEST(race_wins_and_draws) {
  Fixture f(2);
  f.Go(0);
  f.Both(0, Winner::kHost);
  auto result = f.Got<RoundResult>(1);
  CHECK(result && result->winner == Winner::kHost && result->host_wins == 1 &&
        result->guest_wins == 0 && result->race_over == 0 && result->round == 0 &&
        result->route_position == 100);  // the winner's
  CHECK(!f.race.over());
  f.Go(1);
  f.Both(1, Winner::kDraw);
  result = f.Got<RoundResult>(0);
  CHECK(result && result->winner == Winner::kDraw && result->host_wins == 1 &&
        result->guest_wins == 0 && result->route_position == 101);
  f.Go(2);
  f.Both(2, Winner::kGuest);
  result = f.Got<RoundResult>(0);
  CHECK(result && result->guest_wins == 1 && result->route_position == 202 && !result->race_over);
  f.Go(3);
  f.Both(3, Winner::kGuest);
  result = f.Got<RoundResult>(0);
  CHECK(result && result->guest_wins == 2 && result->race_over == 1);
  CHECK(f.race.over() && !f.race.failed());
  // Late ones change nothing and close nothing.
  const size_t sent = f.sent.size();
  f.Report(0, 3, Winner::kHost, 500);
  CHECK(f.Say(0, Loaded{kRace, 4}));
  CHECK(f.Say(0, f.Update(3, 9)));
  f.Wait(200 * kSecond);
  CHECK(f.sent.size() == sent && !f.race.failed());
}

TEST(race_all_draws_end) {
  for (uint8_t wins = 1; wins <= kMostWinsNeeded; wins++) {
    Fixture f(wins);
    uint8_t round = 0;
    while (!f.race.over() && round < 50) {
      f.Go(round);
      f.Both(round, Winner::kDraw);
      round++;
    }
    CHECK(round == 2 * wins + 3);
    CHECK(f.Got<RoundResult>(0)->race_over == 1 && f.Got<RoundResult>(0)->host_wins == 0);
  }
}

TEST(race_reports_settled) {
  struct Case {
    Winner host_says;
    uint32_t host_sp;
    Winner guest_says;
    uint32_t guest_sp;
    Winner settled;
  };
  const Winner h = Winner::kHost, g = Winner::kGuest, d = Winner::kDraw;
  const Case cases[] = {
      {h, 10, h, 0, h},      {g, 0, g, 10, g},     {h, 10, g, 0, h},  // an owner's 0 counts first
      {h, 0, g, 10, g},      {h, 0, g, 0, d},      {g, 0, h, 0, d},
      {h, 0, h, 0, h},       {d, 0, d, 0, d},      {h, 10, g, 20, g},  // the same for both sides
      {h, 20, g, 10, h},     {h, 10, g, 10, d},    {d, 10, h, 5, h},
      {h, 10, h, 20, h},
  };
  for (const Case& c : cases) {
    for (const int first : {0, 1}) {  // whichever comes first
      Fixture f;
      f.Go(0);
      for (const int racer : {first, 1 - first}) {
        CHECK(!f.Got<RoundResult>(0));
        f.Report(racer, 0, racer == 0 ? c.host_says : c.guest_says,
                 racer == 0 ? c.host_sp : c.guest_sp);
      }
      CHECK(f.Got<RoundResult>(0) && f.Got<RoundResult>(0)->winner == c.settled);
      CHECK(f.Got<RoundResult>(1) && f.Got<RoundResult>(1)->winner == c.settled);
    }
  }
}

TEST(race_lone_report) {
  // Taken as it is after a while.
  Fixture f;
  f.Go(0);
  CHECK(f.Passed(1, f.Update(0, 1, 4000)));
  f.Report(0, 0, Winner::kHost, 500, 42);
  f.Report(0, 0, Winner::kGuest, 500, 43);  // the first counts
  f.Wait(kSecond);
  CHECK(!f.Got<RoundResult>(0));
  f.Wait(4 * kSecond);
  auto result = f.Got<RoundResult>(1);
  CHECK(result && result->winner == Winner::kHost && result->route_position == 42 && f.race.over());

  // The silent one's last update said 0: the owner's word.
  Fixture g;
  g.Go(0);
  CHECK(g.Passed(1, g.Update(0, 1, 0)));
  g.Report(0, 0, Winner::kDraw, 500);
  g.Wait(5 * kSecond);
  CHECK(g.Got<RoundResult>(0) && g.Got<RoundResult>(0)->winner == Winner::kHost);

  // A report can't take back the 0 an update said.
  Fixture k;
  k.Go(0);
  CHECK(k.Passed(1, k.Update(0, 1, 0)));
  k.Report(1, 0, Winner::kGuest, 9000);
  k.Report(0, 0, Winner::kHost, 500);
  CHECK(k.Got<RoundResult>(0) && k.Got<RoundResult>(0)->winner == Winner::kHost);

  // Nor does the last round's SP count in the next.
  Fixture m(2);
  m.Go(0);
  CHECK(m.Passed(1, m.Update(0, 1, 0)));
  m.Both(0, Winner::kHost);
  m.Go(1);
  m.Report(0, 1, Winner::kGuest, 500);
  m.Wait(5 * kSecond);
  CHECK(m.Got<RoundResult>(0) && m.Got<RoundResult>(0)->winner == Winner::kGuest);
}

// What the points are made from.
TEST(race_tally) {
  Fixture f(2);
  CHECK(!f.race.started());
  CHECK(f.Say(0, Loaded{kRace, 0}));
  CHECK(!f.race.started());
  f.Go(0);
  CHECK(f.race.started() && f.race.tally(0).rounds == 0);
  CHECK(f.Passed(1, f.Update(0, 1, 7000)));
  f.Report(0, 0, Winner::kHost, 9000);
  CHECK(f.race.tally(0).rounds == 0);       // not settled yet
  f.Report(1, 0, Winner::kHost, 8000);      // more than its update said
  CHECK(f.race.started());
  f.Go(1);
  f.Report(0, 1, Winner::kDraw, 5);
  f.Report(1, 1, Winner::kDraw, 6);
  f.Go(2);
  f.Report(1, 2, Winner::kGuest, 100);      // and nothing at all from the host
  f.Wait(5 * kSecond);
  const Tally host = f.race.tally(0);
  const Tally guest = f.race.tally(1);
  CHECK(host.rounds == 3 && host.own_wins == 1 && host.opponent_wins == 1 && host.own_sp == 9005);
  CHECK(guest.rounds == 3 && guest.own_wins == 1 && guest.opponent_wins == 1 &&
        guest.own_sp == 7106);
  CHECK(!f.race.over() && !f.race.stalled());
}

TEST(race_stalled) {
  for (const uint8_t round : {0, 1}) {
    for (const int loads : {-1, 0, 1}) {
      Fixture f(2);
      if (round == 1) {
        f.Go(0);
        f.Both(0, Winner::kHost);
      }
      if (loads >= 0) {
        CHECK(f.Say(loads, Loaded{kRace, round}));
      }
      f.Wait(80 * kSecond);
      CHECK(!f.race.stalled());
      f.Wait(20 * kSecond);
      CHECK(f.race.failed() && f.race.started() == (round == 1));
      CHECK(f.race.stalled() == (loads < 0 ? std::nullopt : std::optional(1 - loads)));
    }
  }
}

TEST(race_nonsense_and_late) {
  Fixture f(2);
  CHECK(!f.Say(0, Ping{}));
  CHECK(!f.race.Message(0, {}, f.now));
  CHECK(!f.race.Message(2, Write(Loaded{kRace, 0}), f.now));
  const Bytes cut = {uint8_t(Type::kLoaded), 1};
  CHECK(!f.race.Message(0, cut, f.now));
  CHECK(!f.Say(0, Loaded{kRace, 1}));                                // a round that can't be yet
  CHECK(!f.Say(0, RoundReport{kRace, 0, Winner::kHost, 1, 0}));      // before it started
  CHECK(f.Say(0, Loaded{kRace - 1, 5}));                             // the last race's
  CHECK(f.Say(0, RoundReport{kRace - 1, 0, Winner::kHost, 1, 0}));
  f.Load(0);
  CHECK(!f.Say(0, RoundReport{kRace, 0, Winner::kHost, 1, 0}));
  f.Wait(2 * kSecond);
  f.Both(0, Winner::kHost);
  CHECK(f.Say(1, RoundReport{kRace, 0, Winner::kGuest, 1, 0}));
  CHECK(f.Say(1, Loaded{kRace, 0}));
  CHECK(f.Count<RoundResult>(0) == 1 && f.Count<RoundStart>(0) == 1);
}

// Anything at any time: both always get the same starts and results, and
// every race ends once the racers do what they should.
TEST(race_random) {
  std::mt19937 random(5);
  int finished = 0;
  int failed = 0;
  for (int run = 0; run < 400; run++) {
    const uint8_t wins = uint8_t(1 + random() % 3);
    Fixture f(wins);
    for (int step = 0; step < 3000 && !f.race.over(); step++) {
      const int racer = int(random() % 2);
      const uint8_t round = uint8_t(f.Count<RoundResult>(0) + (random() % 8 == 0 ? int(random() % 3) - 1 : 0));
      switch (random() % 6) {
        case 0:
          f.Say(racer, Loaded{kRace, round});
          break;
        case 1:
          f.Say(racer, f.Update(round, uint32_t(step), uint32_t(random() % 3 * 9000)));
          break;
        case 2:
          f.Say(racer, RoundReport{kRace, round, Winner(random() % 3), uint32_t(random() % 2 * 9000), uint32_t(step)});
          break;
        case 3: {
          Bytes bytes = Write(f.Update(round, uint32_t(step)));
          bytes[random() % bytes.size()] ^= uint8_t(1u << (random() % 8));
          f.race.Message(racer, bytes, f.now);
          break;
        }
        default:
          f.Wait(Micros(random() % (run % 10 == 0 ? 60'000'000 : 1'000'000)));
      }
    }
    CHECK(f.race.over());
    (f.race.failed() ? failed : finished)++;
    CHECK(f.Count<RoundResult>(0) == f.Count<RoundResult>(1));
    CHECK(f.Count<RoundStart>(0) == f.Count<RoundStart>(1));
    CHECK(f.Count<RoundResult>(0) <= 2 * wins + 3);
    const auto host = f.Got<RoundResult>(0);
    const auto guest = f.Got<RoundResult>(1);
    CHECK(host.has_value() == guest.has_value());
    if (host && guest) {
      CHECK(Write(*host) == Write(*guest));
      CHECK(bool(host->race_over) == !f.race.failed());
      CHECK(host->host_wins <= wins && host->guest_wins <= wins);
    }
  }
  CHECK(finished > 100 && failed > 0);
}
