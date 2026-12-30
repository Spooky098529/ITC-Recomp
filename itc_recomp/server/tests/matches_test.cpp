// src/matches.h: hosting, searching, joining, the lobby and the way in and
// out of a race. The race's own rounds: race_test.cpp.

#include "tests/test.h"

#include <algorithm>
#include <functional>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "src/matches.h"

using namespace multiplayer::net;
using server::Matches;

namespace {

constexpr Micros kSecond = 1'000'000;

// The server and what it sent each player. Time passes with every message,
// so that no test here meets the limit on requests by accident.
struct Lobby {
  explicit Lobby(uint64_t seed = 1)
      : matches(
            [this](uint64_t player, const Bytes& message, bool) {
              inbox[player].push_back(message);
              if (on_send) {
                on_send(player);
              }
            },
            seed) {}

  template <class M>
  bool Say(uint64_t player, const M& message) {
    now += kSecond;
    return matches.Message(player, Write(message), now);
  }
  // The oldest message, which has to be an M.
  template <class M>
  std::optional<M> Next(uint64_t player) {
    auto& waiting = inbox[player];
    if (waiting.empty()) {
      return std::nullopt;
    }
    const auto read = Read<M>(waiting.front());
    waiting.erase(waiting.begin());
    return read;
  }
  bool Quiet() const {
    return std::all_of(inbox.begin(), inbox.end(), [](const auto& e) { return e.second.empty(); });
  }
  void Forget() { inbox.clear(); }

  uint64_t Host(uint64_t player, Rules rules = {}) {
    Say(player, CreateMatch{{0, "x"}, rules});
    const auto made = Next<MatchCreated>(player);
    return made ? made->match : 0;
  }
  std::vector<Listing> Find(uint64_t player, Search search = {}) {
    Say(player, search);
    const auto found = Next<Listings>(player);
    return found ? found->matches : std::vector<Listing>{};
  }
  JoinResult Enter(uint64_t player, uint64_t match) {
    Say(player, Join{match, {0, "x"}});
    const auto answer = Next<JoinAnswer>(player);
    return answer ? answer->result : JoinResult::kGone;
  }
  // 1 hosts, 2 is in and ready, both cars are there; nothing left to read.
  uint64_t ReadyPair(Rules rules = {}) {
    matches.Joined(1, "Host");
    matches.Joined(2, "Guest");
    const uint64_t match = Host(1, rules);
    Enter(2, match);
    Say(1, CarOf(1));
    Say(2, CarOf(2));
    Say(2, Ready{1});
    Forget();
    return match;
  }
  static Car CarOf(uint8_t fill) {
    Car car;
    car.bytes.fill(fill);
    return car;
  }

  std::map<uint64_t, std::vector<Bytes>> inbox;
  std::function<void(uint64_t)> on_send;
  Micros now = 0;
  Matches matches;
};

// Plays the race to its end: the host wins every round.
void PlayRace(Lobby& lobby, uint32_t race) {
  for (uint8_t round = 0; lobby.matches.race_count() != 0 && round < 9; round++) {
    lobby.Say(1, Loaded{race, round});
    lobby.Say(2, Loaded{race, round});
    lobby.now += 10 * kSecond;
    lobby.Say(1, RoundReport{race, round, Winner::kHost, kFullSp, 0});
    lobby.Say(2, RoundReport{race, round, Winner::kHost, 0, 0});
  }
}

}  // namespace

TEST(matches_create) {
  Lobby lobby;
  lobby.matches.Joined(1, "Host");
  const uint64_t match = lobby.Host(1);
  CHECK(match != 0);
  CHECK(lobby.matches.match_count() == 1);
  CHECK(lobby.Host(1) == 0);  // one a player
  CHECK(lobby.matches.match_count() == 1);
  lobby.Say(1, Leave{});
  CHECK(lobby.matches.match_count() == 0);
  CHECK(lobby.Host(1) != 0);
  CHECK(lobby.Quiet());
}

TEST(matches_names_are_the_servers) {
  Lobby lobby;
  lobby.matches.Joined(1, "Host");
  lobby.matches.Joined(2, "Guest");
  lobby.Say(1, CreateMatch{{99, "Liar", 7, {0, 100, 3, 5}}, {2, 3, 0}});
  const auto made = lobby.Next<MatchCreated>(1);
  const auto found = lobby.Find(2);
  const Listing wanted{made->match, {1, "Host", 7, {0, 100, 3, 5}}, {2, 3, 0}};
  CHECK(found.size() == 1 && found[0] == wanted);
  lobby.Say(2, Join{made->match, {1, "Host", 8, {0, 1, 2, 3}}});
  const auto answer = lobby.Next<JoinAnswer>(2);
  CHECK(answer && answer->result == JoinResult::kOk && answer->match == wanted);
  const auto joined = lobby.Next<OpponentJoined>(1);
  CHECK(joined && joined->guest == (Player{2, "Guest", 8, {0, 1, 2, 3}}));
}

TEST(matches_search) {
  Lobby lobby;
  for (uint64_t player = 1; player <= 20; player++) {
    lobby.matches.Joined(player, "P" + std::to_string(player));
  }
  std::vector<uint64_t> made;
  for (uint64_t player = 1; player <= 15; player++) {
    const bool random = player == 3;
    made.push_back(lobby.Host(player, {random ? kAnyCourse : uint8_t(player % 2),
                                       uint8_t(player % 3 + 1), uint8_t(player == 4)}));
  }
  const auto all = lobby.Find(20, {.request = 5});
  CHECK(all.size() == kMostListings);
  for (size_t i = 0; i < all.size(); i++) {
    CHECK(all[i].match == made[i]);  // longest waiting first
  }
  CHECK(lobby.Find(1)[0].match == made[1]);  // never one's own
  for (const Listing& listing : lobby.Find(20, {.course = 1})) {
    CHECK(listing.rules.course == 1);  // not the random one either
  }
  const auto exact = lobby.Find(20, {.course = 0, .wins_needed = 2, .other_cars = 1});
  CHECK(exact.size() == 1 && exact[0].match == made[3]);
  CHECK(lobby.Find(20, {.course = 5}).empty());

  // Full ones aren't listed; one whose guest left is again, at the end.
  CHECK(lobby.Enter(19, made[0]) == JoinResult::kOk);
  CHECK(lobby.Find(20)[0].match == made[1]);
  CHECK(lobby.Enter(18, made[0]) == JoinResult::kFull);
  lobby.Say(19, Leave{});
  CHECK(lobby.Enter(18, made[0]) == JoinResult::kOk);
  lobby.Say(18, Leave{});
  CHECK(lobby.Find(20, {.course = 1, .wins_needed = 2}).back().match == made[0]);

  lobby.Forget();
  lobby.Say(20, Search{.request = 77});
  const auto answer = lobby.Next<Listings>(20);
  CHECK(answer && answer->request == 77);
}

TEST(matches_join_refused) {
  Lobby lobby;
  for (uint64_t player = 1; player <= 3; player++) {
    lobby.matches.Joined(player, "P");
  }
  const uint64_t match = lobby.Host(1);
  CHECK(lobby.Enter(2, match + 1) == JoinResult::kGone);
  CHECK(lobby.Enter(2, 0) == JoinResult::kGone);
  CHECK(lobby.Enter(1, match) == JoinResult::kGone);  // one's own
  const uint64_t other = lobby.Host(3);
  CHECK(lobby.Enter(3, match) == JoinResult::kGone);  // hosting already
  CHECK(lobby.Enter(2, match) == JoinResult::kOk);
  CHECK(lobby.Enter(2, other) == JoinResult::kGone);  // in one already
  CHECK(lobby.Host(2) == 0);
  lobby.Next<OpponentJoined>(1);
  CHECK(lobby.Quiet());
}

TEST(matches_cars) {
  Lobby lobby;
  for (uint64_t player = 1; player <= 3; player++) {
    lobby.matches.Joined(player, "P");
  }
  const uint64_t match = lobby.Host(1);
  lobby.Say(1, Lobby::CarOf(1));
  lobby.Say(1, Lobby::CarOf(2));
  lobby.Say(2, Lobby::CarOf(3));  // before joining
  CHECK(lobby.Quiet());
  lobby.Enter(2, match);
  const auto hosts = lobby.Next<Car>(2);
  CHECK(hosts && hosts->bytes[0] == 2);
  lobby.Next<OpponentJoined>(1);
  const auto guests = lobby.Next<Car>(1);
  CHECK(guests && guests->bytes[0] == 3);

  // Either side's new car makes the guest not ready, and the host is told.
  for (const uint64_t player : {1, 2}) {
    lobby.Say(2, Ready{1});
    CHECK(lobby.Next<Ready>(1)->ready == 1);
    lobby.Say(player, Lobby::CarOf(9));
    CHECK(lobby.Next<Ready>(1)->ready == 0);
    CHECK(lobby.Next<Car>(3 - player)->bytes[0] == 9);
    CHECK(lobby.Quiet());
  }

  // Whoever joins next gets the host's last.
  lobby.Say(2, Leave{});
  lobby.Forget();
  lobby.Enter(3, match);
  CHECK(lobby.Next<Car>(3)->bytes[0] == 9);
  lobby.Next<OpponentJoined>(1);
  CHECK(lobby.Quiet());  // 3 has sent none
}

TEST(matches_rules) {
  Lobby lobby;
  const uint64_t match = lobby.ReadyPair();
  lobby.Say(1, ChangeRules{{4, 2, 0}});
  CHECK(lobby.Next<Ready>(1)->ready == 0);
  const auto rules = lobby.Next<RulesChanged>(2);
  CHECK(rules && rules->rules == (Rules{4, 2, 0}));
  lobby.Say(1, Start{});  // not ready any more
  CHECK(lobby.Next<Ready>(1)->ready == 0);
  CHECK(lobby.matches.race_count() == 0);
  CHECK(lobby.Say(2, ChangeRules{{1, 1, 0}}));  // not the guest's to change
  CHECK(lobby.Quiet());
  lobby.Say(2, Leave{});
  lobby.Forget();
  const auto found = lobby.Find(2);
  CHECK(found.size() == 1 && found[0].match == match && found[0].rules == (Rules{4, 2, 0}));
}

TEST(matches_start) {
  Lobby lobby;
  lobby.matches.Joined(1, "Host");
  lobby.matches.Joined(2, "Guest");
  const uint64_t match = lobby.Host(1, {3, 2, 0});
  lobby.Say(1, Start{});  // alone
  lobby.Enter(2, match);
  lobby.Say(1, Start{});  // guest not ready
  lobby.Say(2, Ready{1});
  lobby.Say(1, Start{});  // no cars
  CHECK(lobby.matches.race_count() == 0);
  lobby.Say(1, Lobby::CarOf(1));
  lobby.Say(2, Ready{1});
  lobby.Say(1, Start{});  // no guest's car
  CHECK(lobby.matches.race_count() == 0);
  lobby.Say(2, Lobby::CarOf(2));
  lobby.Say(2, Ready{1});
  lobby.Say(2, Start{});  // not the guest's to start
  CHECK(lobby.matches.race_count() == 0);
  lobby.Forget();
  lobby.Say(1, Start{});
  CHECK(lobby.matches.race_count() == 1);
  for (const uint64_t player : {1, 2}) {
    const auto setup = lobby.Next<RaceSetup>(player);
    CHECK(setup && setup->race != 0 && setup->course == 3 && setup->wins_needed == 2);
  }
  // Nothing of the lobby's counts now.
  CHECK(lobby.Say(1, Start{}) && lobby.Say(1, ChangeRules{}) && lobby.Say(2, Ready{1}) &&
        lobby.Say(1, BackToLobby{}));
  CHECK(lobby.matches.race_count() == 1);
  CHECK(lobby.Quiet());
}

TEST(matches_random_course) {
  std::set<uint8_t> seen;
  for (uint64_t seed = 0; seed < 100; seed++) {
    Lobby lobby(seed);
    lobby.ReadyPair();
    lobby.Say(1, Start{});
    const auto setup = lobby.Next<RaceSetup>(1);
    CHECK(setup && lobby.Next<RaceSetup>(2)->course == setup->course);
    seen.insert(setup->course);
  }
  CHECK(seen.size() == kCourses);
}

TEST(matches_rematch) {
  Lobby lobby;
  const uint64_t match = lobby.ReadyPair({1, 1, 0});
  lobby.matches.Joined(3, "Third");
  lobby.Say(1, Start{});
  const uint32_t race = lobby.Next<RaceSetup>(1)->race;
  CHECK(lobby.Find(3).empty());
  CHECK(lobby.Enter(3, match) == JoinResult::kFull);
  PlayRace(lobby, race);
  CHECK(lobby.matches.race_count() == 0);
  CHECK(lobby.Say(2, CarUpdate{.race = race}));  // late
  CHECK(lobby.Say(2, Loaded{race, 0}));
  lobby.Forget();
  lobby.Say(1, Start{});  // nobody said ready since
  CHECK(lobby.matches.race_count() == 0);
  lobby.Say(2, BackToLobby{});
  lobby.Say(2, Ready{1});
  lobby.Say(1, BackToLobby{});  // after the guest: still ready
  lobby.Forget();
  lobby.Say(1, Start{});
  const auto again = lobby.Next<RaceSetup>(1);
  CHECK(again && again->race != race);
  CHECK(lobby.matches.race_count() == 1);
}

TEST(matches_leaving) {
  // The guest, in the lobby.
  {
    Lobby lobby;
    const uint64_t match = lobby.ReadyPair();
    lobby.matches.Left(2, LeftWhy::kLost);
    const auto left = lobby.Next<OpponentLeft>(1);
    CHECK(left && left->why == LeftWhy::kLost);
    CHECK(lobby.Quiet());
    lobby.matches.Joined(3, "Third");
    CHECK(lobby.Enter(3, match) == JoinResult::kOk);
    lobby.Forget();
    lobby.Say(1, Start{});  // the new guest isn't ready
    CHECK(lobby.matches.race_count() == 0);
  }
  // The guest, in a race: listed again once the host is back in the lobby.
  {
    Lobby lobby;
    const uint64_t match = lobby.ReadyPair();
    lobby.Say(1, Start{});
    lobby.Forget();
    lobby.Say(2, Leave{});
    CHECK(lobby.matches.race_count() == 0);
    CHECK(lobby.Next<OpponentLeft>(1).has_value());
    CHECK(lobby.Find(2).empty());
    CHECK(lobby.Enter(2, match) == JoinResult::kFull);
    lobby.Say(1, BackToLobby{});
    CHECK(lobby.Find(2).size() == 1);
    CHECK(lobby.Enter(2, match) == JoinResult::kOk);
  }
  // The host, in the lobby and in a race.
  for (const bool racing : {false, true}) {
    Lobby lobby;
    const uint64_t match = lobby.ReadyPair();
    if (racing) {
      lobby.Say(1, Start{});
    }
    lobby.Forget();
    lobby.Say(1, Leave{});
    const auto left = lobby.Next<OpponentLeft>(2);
    CHECK(left && left->why == LeftWhy::kLeft);
    CHECK(lobby.matches.match_count() == 0 && lobby.matches.race_count() == 0);
    // What the guest sent before it knew.
    CHECK(lobby.Say(2, Ready{0}) && lobby.Say(2, Leave{}) && lobby.Say(2, BackToLobby{}));
    CHECK(lobby.Quiet());
    CHECK(lobby.Enter(2, match) == JoinResult::kGone);
    CHECK(lobby.Host(2) != 0);
  }
}

TEST(matches_loading_never_ends) {
  Lobby lobby;
  const uint64_t match = lobby.ReadyPair();
  lobby.Say(1, Start{});
  lobby.Forget();
  for (int second = 0; second < 600 && lobby.matches.race_count() != 0; second++) {
    lobby.now += kSecond;
    lobby.matches.Tick(lobby.now);
  }
  CHECK(lobby.matches.race_count() == 0);
  for (const uint64_t player : {1, 2}) {
    const auto left = lobby.Next<OpponentLeft>(player);
    CHECK(left && left->why == LeftWhy::kServer);
  }
  CHECK(lobby.Quiet());
  CHECK(lobby.Find(2).empty());
  lobby.Say(1, BackToLobby{});
  CHECK(lobby.Enter(2, match) == JoinResult::kOk);
}

TEST(matches_bad_messages) {
  Lobby lobby;
  lobby.matches.Joined(1, "Host");
  const auto say = [&](uint64_t player, const Bytes& message) {
    lobby.now += kSecond;
    return lobby.matches.Message(player, message, lobby.now);
  };
  CHECK(!say(1, {}));
  CHECK(!say(2, Write(Search{})));  // not logged in
  CHECK(!say(1, {0}));
  CHECK(!say(1, {200}));
  CHECK(!say(1, Write(Ping{})));
  CHECK(!say(1, Write(RaceSetup{1, 0, 1})));  // the server's
  CHECK(!say(1, {uint8_t(Type::kLoaded), 1}));
  CHECK(!say(1, {uint8_t(Type::kCarUpdate)}));
  CHECK(!say(1, {uint8_t(Type::kRoundReport)}));
  Bytes longer = Write(Leave{});
  longer.push_back(0);
  CHECK(!say(1, longer));
  Bytes search = Write(Search{});
  search[5] = 7;  // no such course
  CHECK(!say(1, search));
  CHECK(lobby.Quiet());
}

TEST(matches_too_many_requests) {
  Lobby lobby;
  lobby.ReadyPair();
  int taken = 0;
  while (taken < 1000 && lobby.matches.Message(2, Write(Ready{uint8_t(taken % 2)}), lobby.now)) {
    taken++;
  }
  CHECK(taken >= 20 && taken < 100);
  // Ten a second is always fine, for as long as it lasts.
  lobby.now += 60 * kSecond;
  bool good = true;
  for (int i = 0; i < 1000; i++) {
    lobby.now += kSecond / 10;
    good = good && lobby.matches.Message(2, Write(Ready{uint8_t(i % 2)}), lobby.now);
  }
  CHECK(good);
}

// `send` finding a connection dead logs the player out inside the call.
TEST(matches_left_while_sending) {
  for (const uint64_t dead : {1, 2}) {
    Lobby lobby;
    lobby.ReadyPair();
    lobby.on_send = [&](uint64_t player) {
      if (player == dead) {
        lobby.matches.Left(dead, LeftWhy::kLost);
      }
    };
    lobby.Say(1, Start{});
    CHECK(lobby.matches.race_count() == 0);
    CHECK(lobby.matches.match_count() == (dead == 1 ? 0 : 1));
    CHECK(lobby.inbox[dead].size() == 1);  // nothing more once it's gone
    lobby.on_send = nullptr;
    lobby.now += kSecond;
    lobby.matches.Tick(lobby.now);
  }
}

// Forty players do anything at any time; a model kept from the messages alone
// has to agree with the server.
TEST(matches_random_players) {
  constexpr uint64_t kPlayers = 40;
  struct Seen {
    bool here = false;
    uint64_t match = 0;
    bool host = false;
    uint64_t opponent = 0;
    bool ready = false;      // the guest's, as the host was told
    bool racing = false;
    bool at_results = false;
    uint32_t race = 0;
    uint8_t round = 0;
    uint8_t car = 0;         // the last sent
    uint8_t opponents_car = 0;
  };
  for (uint32_t seed = 1; seed <= 8; seed++) {
    Lobby lobby(seed);
    std::mt19937 random(seed);
    std::map<uint64_t, Seen> seen;
    std::set<uint64_t> numbers;
    size_t races = 0;
    size_t finished = 0;
    size_t joins = 0;
    bool good = true;
    const auto expect = [&](bool ok) { good = good && ok; };

    const auto take = [&](uint64_t player, const Bytes& message) {
      Seen& me = seen[player];
      expect(me.here);
      if (const auto m = Read<MatchCreated>(message)) {
        expect((m->match == 0) == (me.match != 0));
        if (m->match != 0) {
          expect(numbers.insert(m->match).second);
          me.match = m->match;
          me.host = true;
        }
      } else if (const auto m = Read<Listings>(message)) {
        for (const Listing& listing : m->matches) {
          const Seen& host = seen[listing.host.id];
          expect(listing.host.id != player && host.here && host.host &&
                 host.match == listing.match && host.opponent == 0 && !host.racing &&
                 !host.at_results);
          expect(listing.host.name == "P" + std::to_string(listing.host.id));
        }
      } else if (const auto m = Read<JoinAnswer>(message)) {
        if (m->result == JoinResult::kOk) {
          joins++;
          expect(me.match == 0);
          me.match = m->match.match;
          me.host = false;
          me.opponent = m->match.host.id;
          me.opponents_car = 0;
        }
      } else if (const auto m = Read<OpponentJoined>(message)) {
        expect(me.host && me.opponent == 0);
        me.opponent = m->guest.id;
        me.opponents_car = 0;
        me.ready = false;
      } else if (const auto m = Read<OpponentLeft>(message)) {
        expect(me.opponent != 0);
        me.at_results = me.at_results || me.racing;
        me.opponent = 0;
        me.ready = me.racing = false;
        if (!me.host) {
          me = {.here = true, .car = me.car};
        }
      } else if (const auto m = Read<Ready>(message)) {
        expect(me.host && me.opponent != 0 && !me.racing);
        me.ready = m->ready != 0;
      } else if (const auto m = Read<Car>(message)) {
        expect(me.opponent != 0);
        me.opponents_car = m->bytes[0];
      } else if (Read<RulesChanged>(message)) {
        expect(!me.host && me.opponent != 0);
      } else if (const auto m = Read<RaceSetup>(message)) {
        expect(me.opponent != 0 && !me.racing && me.car != 0 && me.opponents_car != 0);
        expect(!me.host || me.ready);
        races += me.host;
        me.racing = true;
        me.ready = false;
        me.race = m->race;
        me.round = 0;
      } else if (const auto m = Read<RoundResult>(message)) {
        expect(me.racing && m->race == me.race);
        me.round = uint8_t(m->round + 1);
        if (m->race_over != 0) {
          finished += me.host;
          me.racing = false;
          me.at_results = true;
        }
      } else {
        expect(Read<RoundStart>(message).has_value() || Read<CarUpdate>(message).has_value());
      }
    };
    const auto settle = [&] {
      for (auto& [player, messages] : lobby.inbox) {
        for (const Bytes& message : messages) {
          take(player, message);
        }
      }
      lobby.Forget();
      std::set<uint64_t> hosted;
      size_t racing = 0;
      for (const auto& [player, me] : seen) {
        if (me.host) {
          hosted.insert(me.match);
          racing += me.racing;
        }
        if (me.opponent != 0) {
          const Seen& other = seen[me.opponent];
          expect(other.here && other.opponent == player && other.match == me.match &&
                 other.host != me.host && other.racing == me.racing &&
                 other.opponents_car == me.car);
        }
      }
      expect(lobby.matches.match_count() == hosted.size());
      expect(lobby.matches.race_count() == racing);
    };

    for (int step = 0; step < 40'000 && good; step++) {
      const uint64_t player = 1 + random() % kPlayers;
      Seen& me = seen[player];
      lobby.now += Micros(random() % 200'000);
      if (!me.here) {
        me = {.here = true};
        lobby.matches.Joined(player, "P" + std::to_string(player));
        settle();
        continue;
      }
      switch (random() % 24) {
        case 0:
          if (random() % 4 == 0) {
            me = {};
            lobby.matches.Left(player, LeftWhy::kLost);
          }
          break;
        case 1:
          lobby.Say(player, CreateMatch{{0, "x"}, {uint8_t(random() % 7), 1, 0}});
          break;
        case 2:
          lobby.Say(player, Search{});
          break;
        case 3:
        case 4:
        case 5: {
          uint64_t match = random();
          for (const auto& [id, other] : seen) {
            if (other.host && random() % 3 == 0) {
              match = other.match;
            }
          }
          lobby.Say(player, Join{match, {0, "x"}});
          break;
        }
        case 6:
          if (random() % 6 == 0) {
            me = {.here = true, .car = me.car};
            lobby.Say(player, Leave{});
          }
          break;
        case 7:
        case 8:
          me.car = uint8_t(1 + random() % 255);
          lobby.Say(player, Lobby::CarOf(me.car));
          break;
        case 9:
          me.at_results = me.at_results && (!me.host || me.racing);
          lobby.Say(player, ChangeRules{{uint8_t(random() % 7), 1, 0}});
          break;
        case 10:
        case 11:
        case 12:
          lobby.Say(player, Ready{uint8_t(random() % 4 != 0)});
          break;
        case 13:
        case 14:
        case 15:
          me.at_results = me.at_results && (!me.host || me.racing);
          lobby.Say(player, Start{});
          break;
        case 16:
          me.at_results = me.at_results && me.racing;
          lobby.Say(player, BackToLobby{});
          break;
        case 17:
          lobby.Say(player, CarUpdate{.race = me.race, .round = me.round});
          break;
        case 18:
          lobby.matches.Tick(lobby.now);
          break;
        default:  // the race goes on
          if (me.racing) {
            const uint64_t other = me.opponent;
            const uint32_t race = me.race;
            const uint8_t round = me.round;
            lobby.Say(player, Loaded{race, round});
            lobby.Say(other, Loaded{race, round});
            lobby.now += 5 * kSecond;
            lobby.Say(player, RoundReport{race, round, Winner(random() % 3), 100, 0});
            lobby.Say(other, RoundReport{race, round, Winner(random() % 3), 100, 0});
          }
          break;
      }
      settle();
    }
    CHECK(good);
    CHECK(joins > 100 && races > 50 && finished > 20);
  }
}
