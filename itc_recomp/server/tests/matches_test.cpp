// src/matches.h: hosting, searching, joining, the lobby, the way in and out of
// a race, and what a ranked one counts for. The race's own rounds:
// race_test.cpp; the points and the file: ranks_test.cpp.

#include "tests/test.h"

#include <algorithm>
#include <filesystem>
#include <functional>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>

#include <unistd.h>

#include "src/matches.h"
#include "src/ranks.h"

using namespace multiplayer::net;
using server::Matches;
using server::RankedMatch;
using server::Ranks;

namespace {

constexpr Micros kSecond = 1'000'000;

// The server and what it sent each player. Time passes with every message,
// so that no test here meets the limit on requests by accident.
struct Lobby {
  explicit Lobby(uint64_t seed = 1, Ranks* ranks = nullptr)
      : matches(
            [this](uint64_t player, const Bytes& message, bool) {
              const auto own = Read<OwnRecord>(message);
              if (own) {
                own_records[player] = own->record;
              }
              if (!own || keep_own_records) {
                inbox[player].push_back(message);
              }
              if (on_send) {
                on_send(player);
              }
            },
            seed, ranks) {}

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
    Say(player, CreateMatch{{0, "x", 0, {}}, rules});
    const auto made = Next<MatchCreated>(player);
    return made ? made->match : 0;
  }
  std::vector<Listing> Find(uint64_t player, Search search = {}) {
    Say(player, search);
    const auto found = Next<Listings>(player);
    return found ? found->matches : std::vector<Listing>{};
  }
  JoinResult Enter(uint64_t player, uint64_t match) {
    Say(player, Join{match, {0, "x", 0, {}}});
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

  // The messages waiting for a player, by type, all taken.
  std::vector<Type> Types(uint64_t player) {
    std::vector<Type> types;
    for (const Bytes& message : inbox[player]) {
      types.push_back(*TypeOf(message));
    }
    inbox[player].clear();
    return types;
  }

  std::map<uint64_t, std::vector<Bytes>> inbox;
  std::map<uint64_t, Record> own_records;  // the last each was sent
  bool keep_own_records = false;           // in `inbox` too: every log-in brings one
  std::function<void(uint64_t)> on_send;
  Micros now = 0;
  Matches matches;
};

Key KeyOf(uint64_t player) {
  Key key{};
  for (size_t i = 0; i < 8; i++) {
    key[i] = uint8_t(player >> (8 * i));
  }
  key[31] = 1;
  return key;
}

// An empty leaderboard in a folder of its own.
struct TestBoard {
  TestBoard() {
    std::string name = (std::filesystem::temp_directory_path() / "itc_matches_XXXXXX").string();
    folder = ::mkdtemp(name.data());
    ranks = Ranks::Load(folder / "ranks.db");
    CHECK(ranks.has_value());
  }
  ~TestBoard() {
    ranks.reset();
    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
  }
  TestBoard(const TestBoard&) = delete;
  Record Of(uint64_t player) const { return ranks->Of(KeyOf(player)); }
  // One battle, `won` to `lost` with little SP, against someone new.
  void Battle(uint64_t player, uint32_t won, uint32_t lost) {
    RankedMatch match;
    const uint64_t other = next_other++;
    match.racers[0] = {KeyOf(player), "P" + std::to_string(player), 0, {won + lost, won, lost, 0}};
    match.racers[1] = {KeyOf(other), "Other", 0, {won + lost, lost, won, 0}};
    match.winner = won > lost ? Winner::kHost : won < lost ? Winner::kGuest : Winner::kDraw;
    ranks->Add(match, 1);
  }
  std::filesystem::path folder;
  std::optional<Ranks> ranks;
  uint64_t next_other = 1'000'000;
};

// 1 and 2 in a ranked race that was just set up, with nothing left to read.
struct RankedLobby : TestBoard, Lobby {
  explicit RankedLobby(uint8_t wins_needed = 1, bool with_ranks = true)
      : Lobby(1, with_ranks ? &*ranks : nullptr) {
    keep_own_records = true;
    matches.Joined(1, "Host", KeyOf(1));
    matches.Joined(2, "Guest", KeyOf(2));
    Forget();
    match = Host(1, {3, wins_needed, 0, 1});
    Enter(2, match);
    Say(1, CarOf(1));
    Say(2, CarOf(2));
    Say(2, Ready{1});
    Forget();
    Say(1, Start{});
    const auto setup = Next<RaceSetup>(1);
    CHECK(setup.has_value());
    race = setup ? setup->race : 0;
    Forget();
  }
  void Load(uint8_t round) {
    Say(1, Loaded{race, round});
    Say(2, Loaded{race, round});
  }
  void Round(uint8_t round, Winner winner, uint32_t host_sp = 500, uint32_t guest_sp = 500) {
    Load(round);
    now += 10 * kSecond;
    Say(1, RoundReport{race, round, winner, host_sp, 0});
    Say(2, RoundReport{race, round, winner, guest_sp, 0});
  }
  void Wait(int seconds) {
    for (int i = 0; i < seconds; i++) {
      now += kSecond;
      matches.Tick(now);
    }
  }
  uint64_t match = 0;
  uint32_t race = 0;
};

// The rank left out: it moves with everyone else's.
bool Has(const Record& record, uint32_t points, uint32_t wins, uint32_t battles) {
  return record.points == points && record.wins == wins && record.battles == battles;
}

using Types = std::vector<Type>;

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
  const Listing wanted{made->match, {1, "Host", 7, {}}, {2, 3, 0}};  // nor its record
  CHECK(found.size() == 1 && found[0] == wanted);
  lobby.Say(2, Join{made->match, {1, "Host", 8, {0, 1, 2, 3}}});
  const auto answer = lobby.Next<JoinAnswer>(2);
  CHECK(answer && answer->result == JoinResult::kOk && answer->match == wanted);
  const auto joined = lobby.Next<OpponentJoined>(1);
  CHECK(joined && joined->guest == (Player{2, "Guest", 8, {}}));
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

TEST(matches_ranked_race) {
  for (const bool with_ranks : {true, false}) {
    RankedLobby lobby(2, with_ranks);
    lobby.Round(0, Winner::kGuest);
    lobby.Round(1, Winner::kHost);
    CHECK(lobby.matches.match_count() == 1 && lobby.Of(1) == Record{});
    lobby.Forget();
    lobby.Round(2, Winner::kGuest, 0, 12000);
    // Guest: 2 rounds and the match, 13,000 SP over 3 rounds is 36%.
    const uint32_t host = with_ranks ? 100 : 0;
    const uint32_t guest = with_ranks ? 500 : 0;
    for (const uint64_t player : {1, 2}) {
      auto inbox = lobby.inbox[player];
      CHECK(lobby.Types(player) == (Types{Type::kRoundStart, Type::kRoundResult,
                                          Type::kRankedResult, Type::kOwnRecord}));
      const auto result = inbox.size() == 4 ? Read<RankedResult>(inbox[2]) : std::nullopt;
      CHECK(result && result->race == lobby.race && result->winner == Winner::kGuest &&
            result->forfeit == 0 && result->points == (std::array{host, guest}));
    }
    CHECK(Has(lobby.own_records[1], host, 0, with_ranks));
    CHECK(Has(lobby.own_records[2], guest, with_ranks, with_ranks));
    CHECK(lobby.own_records[1] == lobby.Of(1) && lobby.own_records[2] == lobby.Of(2));
    CHECK(lobby.own_records[2].rank == (with_ranks ? 1 : 0));
    // It's over for both: no rematch, nothing more to lose, and whatever was
    // still on its way changes nothing.
    CHECK(lobby.matches.match_count() == 0 && lobby.matches.race_count() == 0);
    CHECK(lobby.Say(2, Ready{1}) && lobby.Say(1, BackToLobby{}) && lobby.Say(1, Start{}) &&
          lobby.Say(1, ChangeRules{}) && lobby.Say(2, Loaded{lobby.race, 3}) &&
          lobby.Say(1, RoundReport{lobby.race, 2, Winner::kHost, 1, 0}) && lobby.Say(2, Leave{}));
    lobby.matches.Left(1, LeftWhy::kLost);
    CHECK(lobby.Quiet());
    CHECK(Has(lobby.Of(1), host, 0, with_ranks));
    CHECK(lobby.Host(2) != 0);
  }
}

TEST(matches_ranked_draw) {
  RankedLobby lobby(2);
  for (uint8_t round = 0; round < 7; round++) {
    CHECK(lobby.matches.match_count() == 1);
    lobby.Round(round, round == 1   ? Winner::kHost
                       : round == 4 ? Winner::kGuest
                                    : Winner::kDraw);
  }
  CHECK(lobby.matches.match_count() == 0);
  const auto types = lobby.inbox[1];
  const auto result = Read<RankedResult>(types[types.size() - 2]);
  CHECK(result && result->winner == Winner::kDraw && result->points == (std::array{100u, 100u}));
  CHECK(Has(lobby.Of(1), 100, 0, 1) && Has(lobby.Of(2), 100, 0, 1));

  // One round ahead after the most rounds wins the match.
  RankedLobby ahead(2);
  for (uint8_t round = 0; round < 7; round++) {
    ahead.Round(round, round == 3 ? Winner::kGuest : Winner::kDraw);
  }
  CHECK(Has(ahead.Of(1), 0, 0, 1) && Has(ahead.Of(2), 400, 1, 1));
}

// Leaving at each moment, by each side, in each way.
TEST(matches_ranked_leaving) {
  enum When { kSetUp, kOneLoaded, kStarted, kBetweenRounds, kSecondRound, kOneReported, kWhens };
  for (int when = 0; when < kWhens; when++) {
    for (const uint64_t leaver : {1, 2}) {
      for (const int way : {0, 1, 2}) {  // Leave, lost, the server stops
        RankedLobby lobby(2);
        const uint64_t other = 3 - leaver;
        uint32_t others_wins = 0;
        if (when == kOneLoaded) {
          lobby.Say(1, Loaded{lobby.race, 0});
        } else if (when == kStarted) {
          lobby.Load(0);
        } else if (when >= kBetweenRounds) {
          // The one who stays has won one, at 100% SP: the highest rate.
          lobby.Round(0, other == 1 ? Winner::kHost : Winner::kGuest, 12000, 12000);
          others_wins = 1;
          if (when >= kSecondRound) {
            lobby.Load(1);
          }
          if (when == kOneReported) {
            lobby.now += 5 * kSecond;
            lobby.Say(leaver, RoundReport{lobby.race, 1, Winner::kDraw, 5, 0});
          }
        }
        lobby.Forget();
        if (way == 0) {
          lobby.Say(leaver, Leave{});
        } else {
          lobby.matches.Left(leaver, way == 1 ? LeftWhy::kLost : LeftWhy::kServer);
        }
        CHECK(lobby.matches.race_count() == 0);
        const bool counts = when >= kStarted && way != 2;
        // The round the leaver had reported is settled first, a draw that
        // halves the other's average SP.
        const bool settled = counts && when == kOneReported;
        const uint32_t points = !counts            ? 0
                                : others_wins == 0 ? 300
                                : settled          ? 400
                                                   : 400 * 150 / 100;
        const auto result =
            counts ? Read<RankedResult>(lobby.inbox[other][settled ? 1 : 0]) : std::nullopt;
        Types others = counts ? Types{Type::kRankedResult, Type::kOwnRecord, Type::kOpponentLeft}
                              : Types{Type::kOpponentLeft};
        Types leavers = counts && way == 0 ? Types{Type::kOwnRecord} : Types{};
        if (settled) {
          others.insert(others.begin(), Type::kRoundResult);
          if (way == 0) {
            leavers.insert(leavers.begin(), Type::kRoundResult);
          }
        }
        CHECK(lobby.Types(other) == others);
        CHECK(lobby.Types(leaver) == leavers);
        if (counts) {
          CHECK(result && result->race == lobby.race && result->forfeit == 1 &&
                result->winner == (other == 1 ? Winner::kHost : Winner::kGuest) &&
                result->points[other - 1] == points && result->points[leaver - 1] == 0);
        }
        CHECK(Has(lobby.Of(leaver), 0, 0, counts));
        CHECK(Has(lobby.Of(other), points, counts, counts));
        // A match that counted is over for the host too.
        CHECK(lobby.matches.match_count() == (counts || leaver == 1 ? 0 : 1));
        // The other leaving as well, a moment later: nothing to lose any more.
        lobby.matches.Left(other, LeftWhy::kLost);
        CHECK(Has(lobby.Of(other), points, counts, counts));
        CHECK(lobby.matches.match_count() == 0);
        CHECK(lobby.ranks->Matches("", 100).size() == (counts ? 1u : 0u));
      }
    }
  }
}

// Leaving while a round only one of them reported waits for the other's: it's
// settled first, and a match it decides is a finished one.
TEST(matches_ranked_leaving_after_a_report) {
  enum Way { kLeave, kLost, kElsewhere, kBothLost, kStop, kWays };
  for (const uint64_t leaver : {1, 2}) {
    for (const uint64_t reporter : {1, 2}) {
      for (const uint64_t winner : {1, 2}) {
        for (const bool decides : {true, false}) {
          for (int way = 0; way < kWays; way++) {
            RankedLobby lobby(decides ? 1 : 2);
            const uint64_t other = 3 - leaver;
            lobby.Load(0);
            lobby.now += 5 * kSecond;
            // Out of SP, as its own updates say.
            CarUpdate beaten{.race = lobby.race, .number = 1, .at = uint64_t(lobby.now + kSecond)};
            beaten.orientation[3] = 1;
            lobby.Say(3 - winner, beaten);
            lobby.Say(reporter, RoundReport{lobby.race, 0,
                                            winner == 1 ? Winner::kHost : Winner::kGuest,
                                            reporter == winner ? 100u : 0u, 0});
            lobby.Forget();
            switch (way) {
              case kLeave: lobby.Say(leaver, Leave{}); break;
              case kLost: lobby.matches.Left(leaver, LeftWhy::kLost); break;
              case kElsewhere: lobby.matches.Joined(leaver, "Again", KeyOf(leaver)); break;
              case kBothLost:
                lobby.matches.SettleReported(leaver);
                CHECK(lobby.matches.WinnerWithout(leaver) == (decides ? 0 : other));
                lobby.matches.Left(leaver, LeftWhy::kServer);
                break;
              default: lobby.matches.Left(leaver, LeftWhy::kServer); break;
            }
            CHECK(lobby.matches.race_count() == 0);
            const bool finished = decides && way != kStop;
            const bool forfeit = !decides && way < kBothLost;
            std::optional<RankedResult> result;
            for (const Bytes& message : lobby.inbox[other]) {
              result = result ? result : Read<RankedResult>(message);
            }
            const Types types = lobby.Types(other);
            CHECK((std::ranges::find(types, Type::kOpponentLeft) != types.end()) == !finished);
            CHECK(result.has_value() == (finished || forfeit));
            const uint64_t won = finished ? winner : other;
            if (result) {
              CHECK(result->forfeit == forfeit);
              CHECK(result->winner == (won == 1 ? Winner::kHost : Winner::kGuest));
              CHECK(result->points[won - 1] == (winner == won ? 400 : 300));
              CHECK(result->points[2 - won] == 0);
            }
            CHECK(lobby.Of(won).wins == (result ? 1 : 0) && lobby.Of(3 - won).wins == 0);
            CHECK(lobby.Of(1).battles == (result ? 1 : 0) &&
                  lobby.Of(2).battles == lobby.Of(1).battles);
            CHECK(lobby.ranks->Matches("", 9).size() == (result ? 1u : 0u));
          }
        }
      }
    }
  }
}

TEST(matches_ranked_loading_never_ends) {
  for (const uint8_t round : {0, 1}) {
    for (const uint64_t loads : {0, 1, 2}) {  // 0: neither
      RankedLobby lobby(2);
      if (round == 1) {
        lobby.Round(0, Winner::kDraw);
      }
      if (loads != 0) {
        lobby.Say(loads, Loaded{lobby.race, round});
      }
      lobby.Forget();
      lobby.Wait(100);
      CHECK(lobby.matches.race_count() == 0);
      const bool counts = round == 1 && loads != 0;
      for (const uint64_t player : {1, 2}) {
        const auto last = Read<OpponentLeft>(lobby.inbox[player].back());
        const bool won = counts && player == loads;
        CHECK(last && last->why == (won ? LeftWhy::kLost : LeftWhy::kServer));
        CHECK(lobby.Types(player) ==
              (won      ? Types{Type::kRankedResult, Type::kOwnRecord, Type::kOpponentLeft}
               : counts ? Types{Type::kOwnRecord, Type::kOpponentLeft}
                        : Types{Type::kOpponentLeft}));
        CHECK(Has(lobby.Of(player), won ? 300 : 0, won, counts));
      }
      // A host who wasn't told RankedResult still has the match, as after any
      // race that failed.
      CHECK(lobby.matches.match_count() == (counts && loads == 1 ? 0 : 1));
      CHECK(lobby.Host(2) != 0);
    }
  }
}

TEST(matches_ranked_stays_ranked) {
  TestBoard board;
  Lobby lobby(1, &*board.ranks);
  for (uint64_t player = 1; player <= 3; player++) {
    lobby.matches.Joined(player, "P", KeyOf(player));
  }
  const uint64_t ranked = lobby.Host(1, {1, 1, 0, 1});
  const uint64_t plain = lobby.Host(2, {1, 1, 0, 0});
  auto found = lobby.Find(3, {.ranked = 1});
  CHECK(found.size() == 1 && found[0].match == ranked && found[0].rules.ranked == 1);
  found = lobby.Find(3);
  CHECK(found.size() == 1 && found[0].match == plain && found[0].rules.ranked == 0);
  lobby.Enter(3, ranked);
  lobby.Forget();
  lobby.Say(1, ChangeRules{{2, 3, 0, 0}});
  CHECK(lobby.Next<RulesChanged>(3)->rules == (Rules{2, 3, 0, 1}));
  lobby.Say(3, Leave{});
  lobby.Say(2, ChangeRules{{2, 3, 0, 1}});
  lobby.Forget();
  CHECK(lobby.Find(3, {.ranked = 1})[0].rules == (Rules{2, 3, 0, 1}));
  CHECK(lobby.Find(3)[0].rules == (Rules{2, 3, 0, 0}));
}

TEST(matches_ranked_levels) {
  TestBoard board;
  Lobby lobby(1, &*board.ranks);
  // Won and lost rounds of each one's only battle, so its average: 0, 100,
  // 200, 400, 500, 600, 700. Player 8 hasn't played, 9 has an average of 200
  // from two battles.
  const std::pair<uint32_t, uint32_t> rounds[] = {{0, 1}, {1, 2}, {2, 3}, {1, 0}, {2, 0}, {3, 0}, {4, 0}};
  for (uint64_t player = 1; player <= 7; player++) {
    board.Battle(player, rounds[player - 1].first, rounds[player - 1].second);
  }
  board.Battle(9, 1, 0);
  board.Battle(9, 0, 1);
  for (uint64_t player = 1; player <= 9; player++) {
    lobby.matches.Joined(player, "P" + std::to_string(player), KeyOf(player));
    lobby.matches.Joined(100 + player, "S" + std::to_string(player), KeyOf(player));  // to search
    CHECK(lobby.Host(player, {1, 1, 0, 1}) != 0);
  }
  using Found = std::vector<uint64_t>;
  const auto find = [&](uint64_t like, Level level) {
    Found found;
    for (const Listing& listing : lobby.Find(100 + like, {.ranked = 1, .level = level})) {
      found.push_back(listing.host.id);
    }
    return found;
  };
  CHECK(AveragePoints(board.Of(5)) == 500 && AveragePoints(board.Of(9)) == 200);
  CHECK(find(5, Level::kAny).size() == 9);
  CHECK(find(5, Level::kClose) == (Found{4, 5, 6}));  // 400 and 600 included
  CHECK(find(5, Level::kHigher) == (Found{5, 6, 7}));
  CHECK(find(5, Level::kLower) == (Found{1, 2, 3, 4, 5, 8, 9}));
  CHECK(find(3, Level::kClose) == (Found{3, 9}));
  for (const uint64_t zero : {1, 8}) {
    CHECK(find(zero, Level::kClose) == (Found{1, 2, 8}));
    CHECK(find(zero, Level::kHigher).size() == 9);
    CHECK(find(zero, Level::kLower) == (Found{1, 8}));
  }
  // Never by an old average: after a battle, and after one is undone.
  board.Battle(4, 0, 1);  // 400 becomes 200
  CHECK(find(5, Level::kClose) == (Found{5, 6}));
  CHECK(find(3, Level::kClose) == (Found{3, 4, 9}));
  CHECK(lobby.matches.Undo(board.ranks->Matches("P4", 1)[0].number));
  CHECK(find(5, Level::kClose) == (Found{4, 5, 6}));
  board.Battle(5, 0, 1);  // the searcher's: 500 becomes 250
  CHECK(find(5, Level::kClose) == (Found{3, 5, 9}));
  // The level of a search that isn't ranked means nothing.
  lobby.matches.Joined(50, "Plain", KeyOf(50));
  lobby.Host(50);
  CHECK(lobby.Find(105, {.level = Level::kHigher}).size() == 1);
}

// The server's word on everyone's record, in player matches too.
TEST(matches_records_shown) {
  TestBoard board;
  board.Battle(1, 2, 0);
  board.Battle(2, 1, 0);
  Lobby lobby(1, &*board.ranks);
  lobby.keep_own_records = true;
  lobby.matches.Joined(1, "Host", KeyOf(1));
  CHECK(lobby.Next<OwnRecord>(1)->record == (Record{1, 500, 1, 1}));
  lobby.matches.Joined(2, "Guest", KeyOf(2));
  CHECK(lobby.Next<OwnRecord>(2)->record == (Record{2, 400, 1, 1}));
  lobby.Say(1, CreateMatch{{0, "x", 4, {9, 9, 9, 9}}, {}});
  const uint64_t match = lobby.Next<MatchCreated>(1)->match;
  const Player host{1, "Host", 4, {1, 500, 1, 1}};
  CHECK(lobby.Find(2)[0].host == host);
  lobby.Say(2, Join{match, {0, "x", 5, {9, 9, 9, 9}}});
  CHECK(lobby.Next<JoinAnswer>(2)->match.host == host);
  CHECK(lobby.Next<OpponentJoined>(1)->guest == (Player{2, "Guest", 5, {2, 400, 1, 1}}));
  // As it is now, not as it was when the match was made.
  lobby.Say(2, Leave{});
  lobby.Forget();
  board.Battle(1, 1, 0);
  CHECK(lobby.Find(2)[0].host.record == board.Of(1) && board.Of(1).battles == 2);

  // A player match counts for nothing, whoever wins or leaves it.
  for (const bool leave : {false, true}) {
    lobby.Enter(2, match);
    lobby.Say(1, Lobby::CarOf(1));
    lobby.Say(2, Lobby::CarOf(1));
    lobby.Say(2, Ready{1});
    lobby.Forget();
    lobby.Say(1, Start{});
    const uint32_t race = lobby.Next<RaceSetup>(1)->race;
    if (leave) {
      lobby.Say(1, Loaded{race, 0});
      lobby.Say(2, Loaded{race, 0});
      lobby.Say(2, Leave{});
    } else {
      PlayRace(lobby, race);
      lobby.Say(2, Leave{});
      lobby.Say(1, BackToLobby{});
    }
    for (const uint64_t player : {1, 2}) {
      for (const Type type : lobby.Types(player)) {
        CHECK(type != Type::kRankedResult && type != Type::kOwnRecord);
      }
    }
    CHECK(lobby.matches.match_count() == 1);
  }
  CHECK(board.Of(1).battles == 2 && board.Of(2).battles == 1);
}

TEST(matches_new_name_on_the_board) {
  TestBoard board;
  board.Battle(1, 1, 0);
  Lobby lobby(1, &*board.ranks);
  lobby.matches.Joined(1, "Renamed", KeyOf(1));
  lobby.matches.Joined(2, "Never Played", KeyOf(2));
  const auto rows = board.ranks->Board(1, 10);
  CHECK(rows.size() == 2 && rows[0].name == "Renamed" && rows[1].name == "Other");
}

TEST(matches_read_board) {
  TestBoard board;
  for (uint64_t player = 1; player <= 150; player++) {
    board.Battle(player, 1 + player % 5, 0);
  }
  const uint32_t total = uint32_t(board.ranks->size());
  Lobby lobby(1, &*board.ranks);
  lobby.matches.Joined(1, "Reader", KeyOf(1));
  const auto read = [&](ReadBoard ask) {
    CHECK(lobby.Say(1, ask));
    return lobby.Next<multiplayer::net::Board>(1).value_or(multiplayer::net::Board{});
  };
  auto page = read({7, 1, 100});
  CHECK(page.request == 7 && page.total == total && page.rows.size() == 100);
  for (size_t i = 0; i < page.rows.size(); i++) {
    CHECK(page.rows[i].record.rank == i + 1);
    CHECK(i == 0 || page.rows[i].record.points <= page.rows[i - 1].record.points);
  }
  page = read({8, total - 4, 100});
  CHECK(page.request == 8 && page.rows.size() == 5);
  CHECK(read({9, 3, 1}).rows.size() == 1);
  CHECK(read({9, total + 1, 100}).rows.empty() && read({9, UINT32_MAX, 100}).rows.empty());
  // Counted with the other requests.
  int taken = 0;
  while (taken < 1000 && lobby.matches.Message(1, Write(ReadBoard{}), lobby.now)) {
    taken++;
  }
  CHECK(taken >= 20 && taken < 100);

  Lobby without;
  without.matches.Joined(1, "Reader");
  without.Say(1, ReadBoard{5});
  const auto empty = without.Next<multiplayer::net::Board>(1);
  CHECK(empty && empty->request == 5 && empty->total == 0 && empty->rows.empty());
}

// A connection found dead by the very messages that end the match, or start it.
TEST(matches_ranked_left_while_sending) {
  for (const uint64_t dead : {1, 2}) {
    RankedLobby lobby;
    lobby.on_send = [&](uint64_t player) {
      if (player == dead && TypeOf(lobby.inbox[dead].back()) == Type::kRoundResult) {
        lobby.matches.Left(dead, LeftWhy::kLost);
      }
    };
    lobby.Round(0, Winner::kHost);
    CHECK(Has(lobby.Of(1), 400, 1, 1) && Has(lobby.Of(2), 0, 0, 1));
    CHECK(lobby.Types(3 - dead) == (Types{Type::kRoundStart, Type::kRoundResult,
                                          Type::kRankedResult, Type::kOwnRecord}));

    RankedLobby start;
    start.on_send = [&](uint64_t player) {
      if (player == dead) {
        start.matches.Left(dead, LeftWhy::kLost);
      }
    };
    start.Load(0);
    CHECK(Has(start.Of(dead), 0, 0, 1) && Has(start.Of(3 - dead), 300, 1, 1));
    CHECK(start.matches.match_count() == 0);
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
    bool asked_ranked = false;
    bool ranked = false;
    bool started = false;    // the race's first round
    bool loaded = false;     // said so for the round that's loading
    uint32_t wins = 0;       // the race's rounds
    uint32_t opponents_wins = 0;
    uint32_t rounds = 0;
    bool leaving = false;    // said so: what crossed it still comes
  };
  for (uint32_t seed = 1; seed <= 8; seed++) {
    TestBoard board;
    Lobby lobby(seed, &*board.ranks);
    std::map<uint64_t, Record> records;    // what each should have, but for the rank
    std::map<uint32_t, std::vector<RankedResult>> counted;  // by race, a result a message
    std::vector<uint32_t> new_counted;
    std::set<uint32_t> whole;       // ranked races driven to their end
    std::set<uint32_t> offline;     // those left by logging out: one less to tell
    std::set<uint32_t> left_races;  // and those someone left after the start
    size_t stalls = 0;      // and those someone stopped loading in
    size_t forfeits = 0;    // as told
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
          me.ranked = me.asked_ranked;
        }
      } else if (const auto m = Read<Listings>(message)) {
        for (const Listing& listing : m->matches) {
          const Seen& host = seen[listing.host.id];
          expect(listing.host.id != player && host.here && host.host &&
                 host.match == listing.match && host.opponent == 0 && !host.racing &&
                 !host.at_results);
          expect(listing.host.name == "P" + std::to_string(listing.host.id));
          expect(host.ranked == (listing.rules.ranked != 0));
          expect(listing.host.record == board.Of(listing.host.id));
        }
      } else if (const auto m = Read<JoinAnswer>(message)) {
        if (m->result == JoinResult::kOk) {
          joins++;
          expect(me.match == 0);
          me.match = m->match.match;
          me.host = false;
          me.ranked = m->match.rules.ranked != 0;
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
        // One that stops loading alone has left: the loaded one had to win.
        expect(m->why != LeftWhy::kServer || !me.ranked || !me.started || !me.loaded);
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
      } else if (const auto m = Read<RulesChanged>(message)) {
        expect(!me.host && me.opponent != 0 && me.ranked == (m->rules.ranked != 0));
      } else if (const auto m = Read<RaceSetup>(message)) {
        expect(me.opponent != 0 && !me.racing && me.car != 0 && me.opponents_car != 0);
        expect(!me.host || me.ready);
        races += me.host;
        me.racing = true;
        me.ready = false;
        me.race = m->race;
        me.round = 0;
        me.started = me.loaded = false;
        me.wins = me.opponents_wins = me.rounds = 0;
      } else if (const auto m = Read<RoundResult>(message)) {
        expect(me.racing && m->race == me.race);
        me.round = uint8_t(m->round + 1);
        me.loaded = false;
        me.rounds++;
        me.wins += m->winner == (me.host ? Winner::kHost : Winner::kGuest);
        me.opponents_wins += m->winner == (me.host ? Winner::kGuest : Winner::kHost);
        if (m->race_over != 0) {
          if (me.ranked) {
            whole.insert(m->race);
            left_races.erase(m->race);  // decided by a round already reported
          }
          finished += me.host;
          me.racing = false;
          me.at_results = true;
        }
      } else if (const auto m = Read<RoundStart>(message)) {
        me.started = true;
      } else if (const auto m = Read<RankedResult>(message)) {
        expect(me.ranked && me.started && m->race == me.race && me.racing == (m->forfeit != 0));
        auto& told = counted[m->race];
        told.push_back(*m);
        const size_t own = me.host ? 0 : 1;
        if (told.size() == 1) {
          new_counted.push_back(m->race);
          Record& mine = records[player];
          Record& theirs = records[me.opponent];
          // Every report says 100 SP: the lowest rate, always.
          const auto points = [&](uint32_t wins, bool won, const Record& a, const Record& b) {
            const uint32_t rank_rate = PointsEarned({1, 1, 0, 0}, a.points, b.points) / 4;
            return (wins * 100 + (won ? 300 : 0)) * rank_rate / 100;
          };
          const bool won = m->forfeit != 0 || me.wins > me.opponents_wins;
          const bool lost = m->forfeit != 0 ? false : me.wins < me.opponents_wins;
          const uint32_t earned = points(me.wins, won, mine, theirs);
          const uint32_t others = m->forfeit != 0 ? 0 : points(me.opponents_wins, lost, theirs, mine);
          expect(m->points[own] == earned && m->points[1 - own] == others);
          expect(m->winner == (won    ? Winner(own)
                               : lost ? Winner(1 - own)
                                      : Winner::kDraw));
          mine.points += earned;
          theirs.points += others;
          mine.wins += won;
          theirs.wins += lost;
          mine.battles++;
          theirs.battles++;
        } else {
          expect(Write(told[0]) == Write(*m) && m->forfeit == 0);
        }
        if (m->forfeit != 0) {
          forfeits++;
          if (!left_races.contains(m->race)) {
            stalls++;
            expect(me.loaded);
          }
          me.host = false;  // OpponentLeft, right after, ends it for a host too
        } else {
          me = {.here = true, .car = me.car};
        }
      } else {
        expect(Read<CarUpdate>(message).has_value());
      }
    };
    const auto settle = [&] {
      for (auto& [player, messages] : lobby.inbox) {
        for (const Bytes& message : messages) {
          take(player, message);
        }
      }
      lobby.Forget();
      for (const uint32_t race : new_counted) {
        expect(counted[race].size() == (counted[race][0].forfeit != 0 || offline.contains(race) ? 1 : 2));
      }
      new_counted.clear();
      for (auto& [player, me] : seen) {
        if (me.leaving) {
          me = {.here = true, .car = me.car};
        }
      }
      const size_t races_whole = counted.size() - forfeits;
      expect(races_whole == whole.size() && forfeits == left_races.size() + stalls);
      for (const auto& [player, me] : seen) {
        if (me.here) {
          const Record& own = records[player];
          expect(Has(lobby.own_records[player], own.points, own.wins, own.battles));
        }
      }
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

    for (int step = 0; step < 100'000 && good; step++) {
      const uint64_t player = 1 + random() % kPlayers;
      Seen& me = seen[player];
      lobby.now += Micros(random() % 200'000);
      if (!me.here) {
        me = {.here = true};
        lobby.matches.Joined(player, "P" + std::to_string(player), KeyOf(player));
        settle();
        continue;
      }
      const bool loses = me.ranked && me.racing && me.started;
      switch (random() % 30) {
        case 0:
          if (random() % (me.racing ? 2 : 4) == 0) {
            if (loses) {
              left_races.insert(me.race);
              offline.insert(me.race);
            }
            me = {};
            lobby.matches.Left(player, LeftWhy::kLost);
          }
          break;
        case 1:
          if (me.match == 0) {
            me.asked_ranked = random() % 2 == 0;
          }
          lobby.Say(player, CreateMatch{{0, "x", 0, {}},
                                        {uint8_t(random() % 7), uint8_t(1 + random() % 2), 0,
                                         uint8_t(me.asked_ranked)}});
          break;
        case 2:
          lobby.Say(player, Search{.ranked = uint8_t(random() % 2)});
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
          lobby.Say(player, Join{match, {0, "x", 0, {}}});
          break;
        }
        case 6:
          if (random() % (me.racing ? 2 : 6) == 0) {
            if (loses) {
              left_races.insert(me.race);
            }
            me.leaving = true;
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
          lobby.Say(player, ChangeRules{{uint8_t(random() % 7), uint8_t(1 + random() % 2), 0,
                                         uint8_t(random() % 2)}});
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
          if (random() % 30 == 0) {
            lobby.now += 100 * kSecond;  // everyone who's loading gives up
          }
          lobby.matches.Tick(lobby.now);
          break;
        case 19:  // the opponent may never
          if (me.racing) {
            me.loaded = true;
            lobby.Say(player, Loaded{me.race, me.round});
          }
          break;
        default:  // the race goes on
          if (me.racing) {
            const uint64_t other = me.opponent;
            const uint32_t race = me.race;
            const uint8_t round = me.round;
            me.loaded = seen[other].loaded = true;
            lobby.Say(player, Loaded{race, round});
            lobby.Say(other, Loaded{race, round});
            if (random() % 2 == 0) {
              break;  // racing on, for someone to leave
            }
            lobby.now += 5 * kSecond;
            lobby.Say(player, RoundReport{race, round, Winner(random() % 3), 100, 0});
            if (random() % 3 == 0) {
              break;  // the other's may be late, or never come
            }
            lobby.Say(other, RoundReport{race, round, Winner(random() % 3), 100, 0});
          }
          break;
      }
      settle();
    }
    CHECK(good);
    CHECK(joins > 100 && races > 50 && finished > 20);
    CHECK(whole.size() > 10 && left_races.size() > 5 && stalls > 0);
    CHECK(board.ranks->Matches("", 100'000).size() == counted.size());
    for (const auto& [player, record] : records) {
      CHECK(Has(board.Of(player), record.points, record.wins, record.battles));
    }
  }
}
