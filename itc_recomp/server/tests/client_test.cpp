// The game's own connection (src/multiplayer/connection.h) against the real
// server, over real sockets on this PC and in real time.

#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

// The game's build has it; the server's hasn't.
#include "multiplayer/connection.cpp"

#include "src/names.h"
#include "src/ranks.h"
#include "src/server.h"
#include "tests/test.h"

namespace {

using namespace multiplayer;

// A folder for the keys and names, gone at the end.
struct Folder {
  Folder() {
    net::Key random{};
    net::RandomBytes(random);
    path = std::filesystem::temp_directory_path() /
           ("itc-client-test-" + std::to_string(random[0] | random[1] << 8 | random[2] << 16));
    std::filesystem::create_directories(path);
  }
  ~Folder() {
    std::error_code ignored;
    std::filesystem::remove_all(path, ignored);
  }
  std::filesystem::path path;
};

struct Host {
  Host() : names(server::Names::Load(folder.path / "names.txt")),
           ranks(server::Ranks::Load(folder.path / "ranks.db")), socket(net::Socket::Open(0)) {
    Start();
  }
  void Start() {
    server = server::Server::Start(*names, limits, [this](const net::Address& to, net::ByteView p) {
      socket->Send(to, p);
    }, nullptr, &*ranks);
  }
  void Step() {
    net::Bytes packet;
    while (const auto from = socket->Receive(packet)) {
      if (server) {
        server->Receive(*from, packet, net::Now());
      }
    }
    if (server) {
      server->Tick(net::Now());
    }
  }
  Connection::Settings Player(const std::string& name) const {
    Connection::Settings settings;
    settings.server = "127.0.0.1:" + std::to_string(socket->port());
    settings.usual_port = 1;
    settings.name = name;
    settings.key_file = folder.path / (name + ".key");
    return settings;
  }
  // Runs everything until `done`, `most` at the longest. A game's frames are
  // `frame` apart.
  bool Until(const std::vector<Connection*>& games, const std::function<bool()>& done,
             net::Micros most = 5'000'000, net::Micros frame = 7'000) {
    const net::Micros start = net::Now();
    net::Micros next = start;
    while (net::Now() - start < most) {
      Step();
      if (net::Now() >= next) {
        next += frame;
        for (Connection* game : games) {
          game->Update();
        }
        if (done()) {
          return true;
        }
      }
      std::this_thread::sleep_for(std::chrono::microseconds(500));
    }
    return false;
  }
  Folder folder;
  server::Limits limits;
  std::optional<server::Names> names;
  std::optional<server::Ranks> ranks;
  std::optional<net::Socket> socket;
  std::unique_ptr<server::Server> server;
};

bool Yes(const Connection& game) { return game.state() == Online::kYes; }
bool FailedAs(const Connection& game, Failure why) {
  return game.state() == Online::kFailed && game.failure() == why;
}

template <class M>
std::optional<M> Wait(Host& host, std::vector<Connection*> games, Connection& at) {
  std::optional<M> found;
  host.Until(games, [&] {
    while (auto event = at.NextEvent()) {
      if (M* message = std::get_if<M>(&*event)) {
        found = *message;
        return true;
      }
    }
    return false;
  });
  return found;
}

net::Player Named(const std::string& name) {
  net::Player player;
  player.name = name;
  return player;
}

template <class M>
bool Tell(Connection& game, const M& message) {
  return game.SendBytes(net::Write(message), M::kType != net::Type::kCarUpdate);
}

}  // namespace

TEST(client_logs_in_and_out) {
  Host host;
  Connection game(host.Player("One"));
  CHECK(game.state() == Online::kConnecting && game.player() == 0 && game.ServerNow() == 0);
  CHECK(!Tell(game, net::Leave{}));
  CHECK(host.Until({&game}, [&] { return Yes(game); }));
  CHECK(game.player() != 0 && host.server->players() == 1);
  // At 30 frames a second too the clock is right to a few milliseconds.
  Connection slow(host.Player("Two"));
  host.Until({&slow}, [&] { return false; }, 1'500'000, 33'333);
  CHECK(Yes(slow));
  const net::Micros off = slow.ServerNow() - net::Now();
  CHECK(off > -5'000 && off < 5'000);
  game.Leave();
  CHECK(game.state() == Online::kOff && !Tell(game, net::Leave{}));
  // Counted out at once, not after the silence.
  CHECK(host.Until({&game}, [&] { return host.server->players() == 1; }, 300'000));
  CHECK(host.Until({&game}, [&] { return game.Left(); }, 300'000));
}

TEST(client_plays_through_a_match_on_a_bad_network) {
  Host host;
  auto settings = host.Player("Host");
  settings.bad_network = {30'000, 20'000, 0.1, 0.05};
  Connection a(settings);
  settings = host.Player("Guest");
  settings.bad_network = {30'000, 20'000, 0.1, 0.05};
  Connection b(settings);
  const std::vector<Connection*> both = {&a, &b};
  CHECK(host.Until(both, [&] { return Yes(a) && Yes(b); }));
  CHECK(Tell(a, net::CreateMatch{Named("Host"), {2, 1, 0}}));
  const auto created = Wait<net::MatchCreated>(host, both, a);
  CHECK(created && created->match != 0);
  CHECK(Tell(b, net::Search{7}));
  const auto found = Wait<net::Listings>(host, both, b);
  CHECK(found && found->request == 7 && found->matches.size() == 1);
  if (!created || !found || found->matches.empty()) {
    return;
  }
  CHECK(found->matches[0].host.name == "Host" && found->matches[0].host.id == a.player());
  CHECK(Tell(b, net::Join{found->matches[0].match, Named("Guest")}));
  const auto joined = Wait<net::JoinAnswer>(host, both, b);
  CHECK(joined && joined->result == net::JoinResult::kOk);
  CHECK(Wait<net::OpponentJoined>(host, both, a).has_value());
  net::Car car;
  car.bytes[1883] = 9;
  CHECK(Tell(a, car) && Tell(b, car));
  const auto car_a = Wait<net::Car>(host, both, a);
  const auto car_b = Wait<net::Car>(host, both, b);
  CHECK(car_a && car_b && car_b->bytes == car.bytes);
  CHECK(Tell(b, net::Ready{1}));
  CHECK(Wait<net::Ready>(host, both, a).has_value());
  CHECK(Tell(a, net::Start{}));
  const auto race_a = Wait<net::RaceSetup>(host, both, a);
  const auto race_b = Wait<net::RaceSetup>(host, both, b);
  CHECK(race_a && race_b && race_a->race == race_b->race && race_a->course == 2);
  if (!race_a) {
    return;
  }
  CHECK(Tell(a, net::Loaded{race_a->race, 0}) && Tell(b, net::Loaded{race_a->race, 0}));
  const auto start_a = Wait<net::RoundStart>(host, both, a);
  const auto start_b = Wait<net::RoundStart>(host, both, b);
  CHECK(start_a && start_b && start_a->at == start_b->at);
  CHECK(start_a && net::Micros(start_a->at) > a.ServerNow());
  // The host quits: the guest is told at once, not after the silence.
  a.Leave();
  const net::Micros left = net::Now();
  CHECK(Wait<net::OpponentLeft>(host, both, b).has_value());
  CHECK(net::Now() - left < 1'000'000);
  CHECK(host.server->matches().match_count() == 0);
  CHECK(host.server->players() == 1);
}

// The full board is the largest message to a game: many parts, some lost.
TEST(client_ranked_match_and_board_on_a_bad_network) {
  Host host;
  for (uint32_t i = 0; i < 150; i++) {
    server::RankedMatch match;
    for (size_t side = 0; side < 2; side++) {
      match.racers[side].key[0] = uint8_t(i);
      match.racers[side].key[1] = uint8_t(1 + side);
      match.racers[side].name = "FifteenLett" + std::to_string(1000 + i);
    }
    match.racers[0].tally = {1, 1, 0, 18000};
    match.winner = net::Winner::kHost;
    host.ranks->Add(match, 1);
  }
  auto settings = host.Player("Host");
  settings.bad_network = {30'000, 20'000, 0.1, 0.05};
  Connection a(settings);
  settings = host.Player("Guest");
  settings.bad_network = {30'000, 20'000, 0.1, 0.05};
  Connection b(settings);
  const std::vector<Connection*> both = {&a, &b};
  CHECK(host.Until(both, [&] { return Yes(a) && Yes(b); }));
  const auto fresh = Wait<net::OwnRecord>(host, both, a);
  CHECK(fresh && fresh->record == net::Record{});  // by itself, after logging in
  CHECK(Tell(a, net::ReadBoard{5, 1, 100}));
  const auto board = Wait<net::Board>(host, both, a);
  CHECK(board && board->request == 5 && board->total == 300 && board->rows.size() == 100);
  CHECK(Tell(a, net::CreateMatch{Named("Host"), {2, 1, 0, 1}}));
  const auto created = Wait<net::MatchCreated>(host, both, a);
  CHECK(created && Tell(b, net::Join{created->match, Named("Guest")}));
  const auto joined = Wait<net::JoinAnswer>(host, both, b);
  CHECK(joined && joined->match.rules.ranked == 1);
  CHECK(Tell(a, net::Car{}) && Tell(b, net::Car{}));
  CHECK(Wait<net::Car>(host, both, b) && Wait<net::Car>(host, both, a));
  CHECK(Tell(b, net::Ready{1}) && Wait<net::Ready>(host, both, a));
  CHECK(Tell(a, net::Start{}));
  const auto race = Wait<net::RaceSetup>(host, both, a);
  CHECK(race && Tell(a, net::Loaded{race->race, 0}) && Tell(b, net::Loaded{race->race, 0}));
  CHECK(Wait<net::RoundStart>(host, both, b).has_value());
  a.Leave();  // and so loses
  const auto result = Wait<net::RankedResult>(host, both, b);
  CHECK(result && result->forfeit == 1 && result->winner == net::Winner::kGuest);
  const auto own = Wait<net::OwnRecord>(host, both, b);
  CHECK(own && result && own->record.wins == 1 && own->record.points == result->points[1]);
}

TEST(client_says_why_it_failed) {
  Host host;
  Connection first(host.Player("Taken"));
  CHECK(host.Until({&first}, [&] { return Yes(first); }));
  auto settings = host.Player("Other");
  settings.name = "taken";
  Connection second(settings);
  CHECK(host.Until({&first, &second}, [&] { return FailedAs(second, Failure::kNameTaken); }));
  // The same key again: the older one goes.
  Connection again(host.Player("Taken"));
  CHECK(host.Until({&first, &again},
                   [&] { return Yes(again) && FailedAs(first, Failure::kElsewhere); }));
  CHECK(!first.NextEvent() && first.ServerNow() == 0 && first.player() == 0);

  settings = host.Player("Other");
  settings.name = " bad";
  CHECK(FailedAs(Connection(settings), Failure::kBadName));
  settings = host.Player("Other");
  settings.key_file = host.folder.path;  // a folder
  CHECK(FailedAs(Connection(settings), Failure::kKeyFile));
  settings = host.Player("Other");
  settings.server = "127.0.0.1:0";
  Connection nowhere(settings);
  CHECK(host.Until({&nowhere}, [&] { return FailedAs(nowhere, Failure::kNoServer); }));

  host.limits.players = 0;
  host.Start();
  Connection full(host.Player("Late"));
  CHECK(host.Until({&full}, [&] { return FailedAs(full, Failure::kFull); }));
}

TEST(client_gives_up_on_a_silent_server) {
  Host host;
  Connection game(host.Player("One"));
  CHECK(host.Until({&game}, [&] { return Yes(game); }));
  host.server.reset();
  Connection late(host.Player("Two"));
  const net::Micros start = net::Now();
  CHECK(host.Until({&game, &late}, [&] { return FailedAs(late, Failure::kNoServer); }, 12'000'000));
  CHECK(host.Until({&game, &late}, [&] { return FailedAs(game, Failure::kLost); }, 12'000'000));
  CHECK(net::Now() - start > 8'500'000 && net::Now() - start < 11'500'000);
}
