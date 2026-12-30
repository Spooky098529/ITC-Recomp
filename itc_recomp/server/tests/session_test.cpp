// The game's session (src/multiplayer/session_core.h) without the game:
// two of them against the real matches, with messages held up at will.

#include <algorithm>
#include <deque>
#include <filesystem>
#include <memory>
#include <random>
#include <string>
#include <vector>

// The game's build has it; the server's hasn't.
#include "multiplayer/session_core.cpp"

#include "multiplayer/net/crypto.h"
#include "src/matches.h"
#include "src/ranks.h"
#include "tests/test.h"

namespace {

using namespace multiplayer;
using net::Micros;

template <class... M>
std::optional<Event> ReadAny(net::ByteView message, std::variant<M...>*) {
  std::optional<Event> event;
  ((event = event ? event : [&]() -> std::optional<Event> {
     if (const auto read = net::Read<M>(message)) {
       return Event(*read);
     }
     return std::nullopt;
   }()), ...);
  return event;
}

struct World;

struct Game {
  Game(World& in, uint64_t player, const std::string& called);
  void Tick();
  void Start() { core.Tick(online, now()); }
  Micros now() const;
  net::Player Own() const {
    net::Player own;
    own.name = name;
    own.record.points = 123;  // the server knows better
    return own;
  }

  World& world;
  uint64_t id;
  std::string name;
  Online online = Online::kYes;
  SessionCore::CarData car{};
  bool cars_are_good = true;
  std::optional<SessionCore::CarData> theirs;
  std::deque<net::Bytes> to_server, to_game;
  size_t sent = 0;
  bool hold_to_server = false, hold_to_game = false;
  bool closed = false;  // the server would close the connection
  SessionCore core;
};

net::Key KeyOf(uint64_t player) {
  net::Key key{};
  key[0] = uint8_t(player);
  return key;
}

// The ranks' file, gone at the end.
struct RanksFile {
  RanksFile() {
    net::Key random{};
    net::RandomBytes(random);
    folder = std::filesystem::temp_directory_path() /
             ("itc-session-test-" +
              std::to_string(random[0] | random[1] << 8 | random[2] << 16 | (random[3] & 63) << 24));
    std::filesystem::create_directories(folder);
    ranks = server::Ranks::Load(folder / "ranks.db");
  }
  ~RanksFile() {
    ranks.reset();
    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
  }
  std::filesystem::path folder;
  std::optional<server::Ranks> ranks;
};

struct World {
  World()
      : matches([this](uint64_t player, const net::Bytes& message, bool) {
          for (Game* game : games) {
            if (game->id == player) {
              game->to_game.push_back(message);
            }
          }
        }, 1, &*file.ranks) {}
  void Step(Micros passed = 33'333) {
    now += passed;
    for (Game* game : games) {
      game->Tick();
    }
    matches.Tick(now);
  }
  void Steps(int count) {
    for (int i = 0; i < count; i++) {
      Step();
    }
  }
  Micros now = 50'000'000;
  std::vector<Game*> games;
  RanksFile file;
  server::Matches matches;
};

Micros Game::now() const { return world.now; }

Game::Game(World& in, uint64_t player, const std::string& called)
    : world(in), id(player), name(called),
      core({
          .send = [this](const net::Bytes& message, bool) {
            if (online == Online::kYes) {
              to_server.push_back(message);
              sent++;
            }
            return online == Online::kYes;
          },
          .own_car = [this] { return std::optional(car); },
          .take_car = [this](const SessionCore::CarData& taken) {
            if (cars_are_good) {
              theirs = taken;
            }
            return cars_are_good;
          },
          .forget_car = [this] { theirs.reset(); },
          .log = [](const std::string&) {},
      }) {
  car[0] = uint8_t(player);
  world.games.push_back(this);
  world.matches.Joined(id, name, KeyOf(id));
}

void Game::Tick() {
  while (!hold_to_server && !to_server.empty()) {
    const net::Bytes message = to_server.front();
    to_server.pop_front();
    closed = !world.matches.Message(id, message, world.now) || closed;
  }
  while (!hold_to_game && !to_game.empty()) {
    const net::Bytes message = to_game.front();
    to_game.pop_front();
    if (const auto event = ReadAny(message, static_cast<Event*>(nullptr))) {
      core.Take(*event);
    }
  }
  core.Tick(online, world.now);
}

struct Pair {
  Pair() : host(world, 1, "Host"), guest(world, 2, "Guest") { world.Step(); }
  void Meet(net::Rules rules = {2, 1, 0}) {
    host.core.HostStart(host.Own(), rules);
    world.Steps(3);
    net::Search search;
    search.ranked = rules.ranked;
    guest.core.SearchStart(search);
    world.Steps(3);
    CHECK(guest.core.search_progress() == Progress::kDone);
    CHECK(guest.core.results().size() == 1);
    guest.core.JoinStart(guest.Own(), guest.core.results().at(0).match);
    world.Steps(3);
  }
  void Race() {
    guest.core.SetReady(true);
    world.Steps(3);
    CHECK(host.core.ready());
    host.core.StartRace();
    world.Steps(3);
    CHECK(host.core.setup().race != 0 && guest.core.setup().race == host.core.setup().race);
  }
  // Up to the round's start.
  void Load(uint8_t round) {
    host.core.SendLoaded(round);
    guest.core.SendLoaded(round);
    world.Steps(3);
    CHECK(host.core.StartOf(round) && guest.core.StartOf(round));
  }
  void Round(uint8_t round, net::Winner winner) {
    host.core.SendLoaded(round);
    guest.core.SendLoaded(round);
    world.Steps(3);
    const auto at = host.core.StartOf(round);
    CHECK(at && guest.core.StartOf(round) == at);
    // Too early: neither sent, nor fatal.
    host.core.SendRoundReport(round, winner, 100, 7, world.now);
    while (at && world.now < *at) {
      world.Step();
    }
    net::CarUpdate update;
    update.round = round;
    update.at = uint64_t(world.now);
    update.orientation = {0, 0, 0, 1};
    update.sp = 500;
    guest.core.SendCarUpdate(update);
    world.Steps(2);
    const auto got = host.core.NextOpponentUpdate(round);
    CHECK(got && got->number == 1 && got->sp == 500);
    CHECK(!host.core.NextOpponentUpdate(round));
    host.core.SendRoundReport(round, winner, 100, 7, world.now);
    guest.core.SendRoundReport(round, winner, 100, 7, world.now);
    guest.core.SendRoundReport(round, winner, 100, 7, world.now);
    world.Steps(3);
    CHECK(host.core.ResultOf(round) && guest.core.ResultOf(round));
    CHECK(host.core.ResultOf(round)->winner == winner);
  }
  bool Closed() const { return host.closed || guest.closed; }

  World world;
  Game host, guest;
};

TEST(session_lobby_race_and_rematch) {
  Pair pair;
  auto& [world, host, guest] = pair;
  pair.Meet();
  CHECK(host.core.word() == state_word::kLobby && guest.core.word() == state_word::kLobby);
  CHECK(host.core.host() && !guest.core.host());
  CHECK(host.core.opponent().name == "Guest" && host.core.opponent().record == net::Record{});
  CHECK(!host.core.ranked() && !guest.core.ranked());
  CHECK(guest.core.opponent().name == "Host" && guest.core.rules().course == 2);
  CHECK(host.theirs && (*host.theirs)[0] == 2 && guest.theirs && (*guest.theirs)[0] == 1);
  for (int again = 0; again < 2; again++) {
    pair.Race();
    CHECK(host.core.setup().course == 2);
    CHECK(host.core.word() == state_word::kStarting);
    pair.Round(0, net::Winner::kDraw);
    CHECK(host.core.word() == state_word::kRacing && !host.core.race_over());
    host.core.BackToLobby();  // not yet
    CHECK(host.core.setup().race != 0);
    host.core.SendLoaded(3);  // out of turn: kept from the server
    pair.Round(1, net::Winner::kGuest);
    CHECK(host.core.race_over() && guest.core.race_over());
    guest.core.BackToLobby();
    guest.core.SetReady(true);  // back first: the host learns of it later
    world.Steps(3);
    host.core.BackToLobby();
    CHECK(host.core.ready() && host.core.word() == state_word::kBackInLobby);
    guest.core.SetReady(false);
    world.Steps(3);
    CHECK(!host.core.ready());
  }
  CHECK(!host.core.ranked_result() && host.core.own_record() == net::Record{});
  CHECK(!pair.Closed());
}

TEST(session_ranked_race) {
  Pair pair;
  auto& [world, host, guest] = pair;
  host.core.HostStart(host.Own(), {2, 1, 0, 1});
  CHECK(host.core.ranked());
  world.Steps(3);
  guest.core.SearchStart({});  // for player matches
  world.Steps(3);
  CHECK(guest.core.results().empty());
  pair.Meet({2, 1, 0, 1});
  CHECK(guest.core.ranked() && host.core.in_session());
  host.core.ChangeRules({3, 1, 0, 0});  // the course; it stays ranked
  world.Steps(3);
  CHECK(host.core.rules().ranked == 1 && guest.core.rules() == host.core.rules());
  CHECK(guest.core.rules().course == 3);
  pair.Race();
  pair.Round(0, net::Winner::kDraw);
  CHECK(!host.core.ranked_result());
  pair.Round(1, net::Winner::kGuest);
  for (Game* game : {&host, &guest}) {
    const SessionCore& core = game->core;
    CHECK(core.ranked_result() && core.ranked_result()->winner == net::Winner::kGuest);
    CHECK(core.ranked_result()->forfeit == 0 && core.ranked_result()->points[0] == 0);
    CHECK(core.ranked_result()->points[1] > 0);
    CHECK(!core.in_session() && core.trouble() == Trouble::kNone && core.ranked());
    CHECK(core.ResultOf(1) && core.setup().race != 0);
    CHECK(core.own_record().battles == 1);
  }
  CHECK(host.core.opponent().name == "Guest" && guest.core.opponent().name == "Host");
  CHECK(guest.core.own_record().points == guest.core.ranked_result()->points[1]);
  CHECK(guest.core.own_record().wins == 1 && guest.core.own_record().rank == 1);
  CHECK(host.core.own_record().wins == 0 && host.core.own_record().rank == 2);
  CHECK(world.matches.match_count() == 0);
  const size_t sent = host.sent;
  host.core.BackToLobby();  // no rematch
  host.core.Leave();
  guest.core.Leave();
  CHECK(host.sent == sent);  // nothing to leave
  CHECK(!host.core.ranked_result() && !host.core.ranked());
  world.Steps(3);
  pair.Meet({2, 1, 0, 1});
  CHECK(host.core.opponent().record == guest.core.own_record());
  CHECK(guest.core.results()[0].host.record == host.core.own_record());
  CHECK(!pair.Closed());
}

TEST(session_ranked_leaving) {
  for (const bool host_leaves : {true, false}) {
    Pair pair;
    auto& [world, host, guest] = pair;
    Game& leaver = host_leaves ? host : guest;
    Game& other = host_leaves ? guest : host;
    // Before the start nothing counts, and a host goes on hosting.
    pair.Meet({2, 2, 0, 1});
    pair.Race();
    leaver.core.Leave();
    world.Steps(3);
    CHECK(!other.core.ranked_result() && other.core.trouble() == Trouble::kOpponentLeft);
    CHECK(other.core.in_session() == !host_leaves);
    CHECK(host.core.own_record() == net::Record{} && guest.core.own_record() == net::Record{});
    other.core.Leave();
    world.Steps(3);
    // After it, whoever leaves has lost.
    pair.Meet({2, 2, 0, 1});
    pair.Race();
    pair.Load(0);
    leaver.core.Leave();
    world.Steps(3);
    CHECK(other.core.ranked_result() && other.core.ranked_result()->forfeit == 1);
    CHECK(other.core.ranked_result()->winner ==
          (host_leaves ? net::Winner::kGuest : net::Winner::kHost));
    CHECK(!other.core.in_session() && other.core.trouble() == Trouble::kNone);
    CHECK(other.core.own_record().wins == 1 && other.core.own_record().battles == 1);
    CHECK(!leaver.core.ranked_result() && !leaver.core.ranked());
    CHECK(leaver.core.own_record().wins == 0 && leaver.core.own_record().battles == 1);
    CHECK(leaver.core.own_record().points == 0);
    CHECK(world.matches.match_count() == 0);
    CHECK(!pair.Closed());
  }
}

TEST(session_ranked_loading_never_finishes) {
  for (const bool host_loads : {true, false}) {
    Pair pair;
    auto& [world, host, guest] = pair;
    pair.Meet({2, 2, 0, 1});
    pair.Race();
    pair.Round(0, net::Winner::kDraw);
    Game& loads = host_loads ? host : guest;
    Game& stalls = host_loads ? guest : host;
    loads.core.SendLoaded(1);
    for (int i = 0; i < 100; i++) {
      world.Step(1'000'000);
    }
    CHECK(loads.core.ranked_result() && loads.core.ranked_result()->forfeit == 1);
    CHECK(!stalls.core.ranked_result() && !stalls.core.in_session());
    CHECK(stalls.core.trouble() == Trouble::kServer);
    CHECK(loads.core.own_record().wins == 1 && stalls.core.own_record().battles == 1);
    CHECK(world.matches.match_count() == 0);  // the host doesn't go on hosting
    CHECK(!pair.Closed());
  }
}

TEST(session_board) {
  Pair pair;
  auto& [world, host, guest] = pair;
  pair.Meet({2, 1, 0, 1});
  pair.Race();
  pair.Round(0, net::Winner::kHost);
  CHECK(host.core.board_progress() == Progress::kNone);
  host.core.BoardStart(0, 5000);  // as far as it goes: from 1, 100 rows
  const size_t sent = host.sent;
  host.core.BoardStart(0, 5000);
  CHECK(host.sent == sent && host.core.board_progress() == Progress::kBusy);
  world.Steps(3);
  CHECK(host.core.board_progress() == Progress::kDone && host.core.board().total == 2);
  CHECK(host.core.board().rows.size() == 2);
  CHECK(host.core.board().rows.at(0).name == "Host");
  CHECK(host.core.board().rows.at(0).record == host.core.own_record());
  // Another page before the first came: only the last asked for is taken.
  host.core.BoardStart(1, 1);
  host.core.BoardStart(2, 1);
  world.Steps(3);
  CHECK(host.core.board().rows.size() == 1 && host.core.board().rows.at(0).name == "Guest");
  host.core.BoardStart(3, 100);  // past the end
  world.Steps(3);
  CHECK(host.core.board_progress() == Progress::kDone && host.core.board().rows.empty());
  CHECK(host.core.board().total == 2);
  // No answer; then a late one, which changes nothing.
  host.hold_to_game = true;
  host.core.BoardStart(1, 100);
  world.Steps(330);
  CHECK(host.core.board_progress() == Progress::kFailed);
  host.hold_to_game = false;
  world.Steps(3);
  CHECK(host.core.board_progress() == Progress::kFailed && host.core.board().rows.empty());
  // Asked for while connecting: sent once online. And offline.
  host.online = Online::kConnecting;
  host.core.BoardStart(1, 100);
  world.Steps(500);
  CHECK(host.core.board_progress() == Progress::kBusy);
  host.online = Online::kYes;
  world.Steps(3);
  CHECK(host.core.board_progress() == Progress::kDone && host.core.board().rows.size() == 2);
  host.hold_to_game = true;
  host.core.BoardStart(1, 100);
  host.online = Online::kFailed;
  world.Steps(1);
  CHECK(host.core.board_progress() == Progress::kFailed);
  CHECK(host.core.own_record().points > 0);  // still known
  CHECK(!pair.Closed());
}

TEST(session_ready_crossing_a_change) {
  for (const bool rules : {true, false}) {
    Pair pair;
    auto& [world, host, guest] = pair;
    pair.Meet();
    host.hold_to_server = false;
    guest.hold_to_game = true;
    if (rules) {
      host.core.ChangeRules({4, 3, 0});
    } else {
      host.car[5] = 9;
      host.core.SendOwnCar();
    }
    world.Steps(2);
    guest.core.SetReady(true);  // for what the player still sees
    world.Steps(2);
    CHECK(host.core.ready());
    guest.hold_to_game = false;
    world.Steps(3);
    CHECK(!guest.core.ready() && !host.core.ready());
    CHECK(rules ? guest.core.rules().course == 4 : (*guest.theirs)[5] == 9);
    host.core.StartRace();
    world.Steps(3);
    CHECK(host.core.setup().race == 0);
    pair.Race();
    CHECK(!pair.Closed());
  }
}

TEST(session_rules_crossing_the_start) {
  Pair pair;
  auto& [world, host, guest] = pair;
  pair.Meet();
  guest.core.SetReady(true);
  world.Steps(3);
  host.hold_to_game = true;
  host.core.StartRace();
  host.core.ChangeRules({5, 1, 0});  // the race has started without it
  world.Steps(3);
  host.hold_to_game = false;
  world.Steps(3);
  CHECK(host.core.setup().race != 0 && host.core.setup().course == 2);
  host.core.ChangeRules({1, 1, 0});  // not in a race
  CHECK(host.core.rules().course == 5);
  pair.Round(0, net::Winner::kHost);
  host.core.BackToLobby();
  guest.core.BackToLobby();
  world.Steps(3);
  CHECK(host.core.rules().course == 5 && guest.core.rules().course == 5);
}

TEST(session_opponent_leaves) {
  Pair pair;
  auto& [world, host, guest] = pair;
  pair.Meet();
  guest.core.Leave();
  CHECK(guest.core.word() == state_word::kLeaving);
  world.Steps(3);
  CHECK(guest.core.word() == state_word::kNone && !guest.core.in_session());
  CHECK(host.core.in_session() && !host.core.opponent_here() && !host.theirs);
  CHECK(host.core.trouble() == Trouble::kOpponentLeft);
  // Another comes, and leaves in the race.
  guest.core.JoinStart(guest.Own(), host.core.match());
  world.Steps(3);
  CHECK(host.core.opponent_here() && host.theirs);
  pair.Race();
  guest.core.Leave();
  world.Steps(3);
  CHECK(host.core.in_session() && !host.core.opponent_here() && host.core.setup().race != 0);
  guest.core.JoinStart(guest.Own(), host.core.match());
  world.Steps(3);
  CHECK(guest.core.join_progress() == Progress::kFailed);
  CHECK(guest.core.trouble() == Trouble::kFull);
  host.core.BackToLobby();
  world.Steps(3);
  guest.core.JoinStart(guest.Own(), host.core.match());
  world.Steps(3);
  CHECK(guest.core.in_session());
  // The host's leaving ends the guest's.
  host.core.Leave();
  world.Steps(3);
  CHECK(!guest.core.in_session() && guest.core.ended());
  CHECK(guest.core.opponent().name == "Host");  // still readable
  guest.core.Leave();
  world.Steps(3);
  CHECK(world.matches.match_count() == 0);
  guest.core.JoinStart(guest.Own(), 77);
  world.Steps(3);
  CHECK(guest.core.trouble() == Trouble::kGone && guest.core.word() == state_word::kNone);
  CHECK(!pair.Closed());
}

TEST(session_loading_never_finishes) {
  Pair pair;
  auto& [world, host, guest] = pair;
  pair.Meet();
  pair.Race();
  host.core.SendLoaded(0);
  for (int i = 0; i < 100; i++) {
    world.Step(1'000'000);
  }
  CHECK(guest.core.ended() && guest.core.trouble() == Trouble::kServer);
  CHECK(host.core.in_session() && !host.core.opponent_here());
  host.core.BackToLobby();
  world.Steps(3);
  guest.core.JoinStart(guest.Own(), host.core.match());
  world.Steps(3);
  CHECK(guest.core.in_session() && host.core.opponent_here());
}

TEST(session_no_answer_and_offline) {
  Pair pair;
  auto& [world, host, guest] = pair;
  // Asked for while connecting: sent once online.
  host.online = Online::kConnecting;
  host.core.HostStart(host.Own(), {});
  world.Steps(500);
  CHECK(host.core.join_progress() == Progress::kBusy);
  host.online = Online::kYes;
  world.Steps(3);
  CHECK(host.core.in_session());
  // No answer within the time: given up, and the late answer changes nothing.
  guest.hold_to_game = true;
  guest.core.JoinStart(guest.Own(), host.core.match());
  world.Steps(330);
  CHECK(guest.core.join_progress() == Progress::kFailed);
  CHECK(guest.core.trouble() == Trouble::kNoAnswer);
  guest.hold_to_game = false;
  world.Steps(3);
  CHECK(!guest.core.in_session() && !host.core.opponent_here());
  guest.hold_to_game = true;
  guest.core.SearchStart({});
  guest.online = Online::kFailed;
  world.Steps(1);
  CHECK(guest.core.search_progress() == Progress::kFailed);
  host.online = Online::kFailed;
  world.Steps(1);
  CHECK(!host.core.in_session() && host.core.trouble() == Trouble::kOffline);
}

TEST(session_bad_car) {
  Pair pair;
  auto& [world, host, guest] = pair;
  guest.cars_are_good = false;
  pair.Meet();
  guest.core.SetReady(true);
  world.Steps(3);
  CHECK(!guest.core.ready() && !host.core.ready());
}

// Whatever the screens call and however messages cross, the server never has
// a reason to close the connection, and both agree once all has arrived.
TEST(session_random) {
  std::mt19937 random(7);
  uint32_t counted = 0;
  for (int run = 0; run < 200; run++) {
    Pair pair;
    auto& [world, host, guest] = pair;
    const uint8_t ranked = uint8_t(run % 2);
    pair.Meet({2, 1, 0, ranked});
    for (int i = 0; i < 300; i++) {
      Game& game = random() % 2 ? host : guest;
      game.hold_to_game = random() % 3 == 0;
      game.hold_to_server = random() % 3 == 0;
      const uint8_t round = uint8_t(random() % 3);
      switch (random() % 11) {
        case 0: game.core.SetReady(random() % 4 != 0); break;
        case 1: game.core.StartRace(); break;
        case 2: game.core.ChangeRules({uint8_t(random() % 7), 1, 0}); break;
        case 3: game.car[9] = uint8_t(random() % 2); game.core.SendOwnCar(); break;
        case 4: case 5: game.core.SendLoaded(round); break;
        case 6: case 7:
          game.core.SendRoundReport(round, net::Winner(random() % 3), 50, 0, world.now);
          break;
        case 8: game.core.BackToLobby(); break;
        case 9:
          if (random() % 60 == 0) {
            game.core.Leave();
          }
          break;
        default: {
          net::CarUpdate update;
          update.round = round;
          update.at = uint64_t(world.now);
          update.orientation = {0, 0, 0, 1};
          game.core.SendCarUpdate(update);
          game.core.NextOpponentUpdate(round);
        }
      }
      world.Step(300'000);
    }
    host.hold_to_game = host.hold_to_server = guest.hold_to_game = guest.hold_to_server = false;
    world.Steps(4);
    CHECK(!pair.Closed());
    CHECK(guest.core.in_session() == host.core.opponent_here());
    CHECK(host.core.in_session() == (world.matches.match_count() == 1));
    // One match at most: a ranked one is over after its race.
    const net::Record a = host.core.own_record(), b = guest.core.own_record();
    CHECK(a.battles == b.battles && a.battles <= ranked && a.wins + b.wins <= a.battles);
    CHECK(a == world.file.ranks->Of(KeyOf(1)) && b == world.file.ranks->Of(KeyOf(2)));
    CHECK(!(host.core.ranked_result() || guest.core.ranked_result()) || a.battles == 1);
    counted += a.battles;
    if (guest.core.in_session() && guest.core.setup().race == 0 && host.core.setup().race == 0) {
      CHECK(guest.core.ready() == host.core.ready());
      CHECK(guest.core.rules() == host.core.rules());
      CHECK(host.theirs == guest.car && guest.theirs == host.car);
    }
  }
  CHECK(counted > 5 && counted < 100);  // some raced, some didn't
}

}  // namespace
