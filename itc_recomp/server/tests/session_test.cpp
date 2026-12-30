// The game's session (src/multiplayer/session_core.h) without the game:
// two of them against the real matches, with messages held up at will.

#include <algorithm>
#include <deque>
#include <memory>
#include <random>
#include <string>
#include <vector>

// The game's build has it; the server's hasn't.
#include "multiplayer/session_core.cpp"

#include "src/matches.h"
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
    own.record.points = 123;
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
  bool hold_to_server = false, hold_to_game = false;
  bool closed = false;  // the server would close the connection
  SessionCore core;
};

struct World {
  World()
      : matches([this](uint64_t player, const net::Bytes& message, bool) {
          for (Game* game : games) {
            if (game->id == player) {
              game->to_game.push_back(message);
            }
          }
        }, 1) {}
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
  server::Matches matches;
};

Micros Game::now() const { return world.now; }

Game::Game(World& in, uint64_t player, const std::string& called)
    : world(in), id(player), name(called),
      core({
          .send = [this](const net::Bytes& message, bool) {
            if (online == Online::kYes) {
              to_server.push_back(message);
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
  world.matches.Joined(id, name);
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
    guest.core.SearchStart({});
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
  CHECK(host.core.opponent().name == "Guest" && host.core.opponent().record.points == 123);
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
  for (int run = 0; run < 200; run++) {
    Pair pair;
    auto& [world, host, guest] = pair;
    pair.Meet();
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
    if (guest.core.in_session() && guest.core.setup().race == 0 && host.core.setup().race == 0) {
      CHECK(guest.core.ready() == host.core.ready());
      CHECK(guest.core.rules() == host.core.rules());
      CHECK(host.theirs == guest.car && guest.theirs == host.car);
    }
  }
}

}  // namespace
