// fake_player/player.h against the real Server, in memory and on a made-up
// clock: whole matches, rematches, bad networks, leaving and going silent at
// every point, and drives recorded and played back.

#include "tests/test.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "fake_player/player.h"
#include "src/names.h"
#include "src/ranks.h"
#include "src/server.h"

using namespace fake_player;

namespace {

struct Arena {
  Arena() {
    std::array<uint8_t, 8> random{};
    net::RandomBytes(random);
    std::string text = "itc-fake-player-test-";
    for (const uint8_t b : random) {
      text += char('a' + b % 26);
    }
    folder = std::filesystem::temp_directory_path() / text;
    std::filesystem::create_directory(folder);
    names.emplace(*server::Names::Load(folder / "names.txt"));
    ranks.emplace(*server::Ranks::Load(folder / "ranks.db"));
    server = server::Server::Start(
        *names, {},
        [this](const net::Address& to, net::ByteView packet) {
          waiting.emplace_back(size_t(to.port - 1), net::Bytes(packet.begin(), packet.end()));
        },
        nullptr, &*ranks);
  }
  ~Arena() {
    players.clear();
    server.reset();
    ranks.reset();
    names.reset();
    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
  }

  // `identity`: someone who was here before, by the same name.
  Player& Add(Options options, const std::string& name = {},
              const std::optional<net::Identity>& identity = std::nullopt) {
    const size_t index = players.size();
    options.name = (options.host ? "Host " : "Guest ") + std::to_string(++named);  // a name stays its first key's
    if (!name.empty()) {
      options.name = name;
    }
    options.seed = uint32_t(index + 1);
    logs.emplace_back();
    const net::Address from{0x7F000001, uint16_t(index + 1)};
    players.push_back(std::make_unique<Player>(
        options, identity ? *identity : *net::Identity::Make(),
        [this, from](net::ByteView packet) { server->Receive(from, packet, now); },
        [this, index](const std::string& line) { logs[index] += "    " + line + "\n"; }));
    return *players.back();
  }

  // Until all are done; false when they aren't after `most`.
  bool Run(Micros most, Micros step = 5'000) {
    for (const Micros end = now + most; now < end; now += step) {
      bool all = true;
      for (const auto& player : players) {
        player->Tick(now);
        all = all && player->done();
      }
      server->Tick(now);
      for (const auto& [to, packet] : std::exchange(waiting, {})) {
        players[to]->Receive(packet, now);
      }
      if (all) {
        return true;
      }
    }
    return false;
  }

  // No player had trouble, or each log is shown.
  bool Fine() const {
    bool fine = true;
    for (const auto& player : players) {
      fine = fine && player->done() && player->trouble().empty();
    }
    for (size_t i = 0; !fine && i < players.size(); i++) {
      std::printf("  player %zu, %s:\n%s", i, NameOf(players[i]->stage()), logs[i].c_str());
    }
    return fine;
  }

  Micros now = 50 * kSecond;
  int named = 0;
  std::filesystem::path folder;
  std::optional<server::Names> names;
  std::optional<server::Ranks> ranks;
  std::vector<std::unique_ptr<Player>> players;
  std::vector<std::string> logs;
  std::vector<std::pair<size_t, net::Bytes>> waiting;
  std::unique_ptr<server::Server> server;
};

Options Short(bool host) {
  Options options;
  options.host = host;
  options.round_length = 3 * kSecond;
  options.sure_winners = true;
  options.winners = {Plan::kHost};
  options.route_position = host ? 0x10002 : 0x30004;
  if (host) {
    options.driving = Driving::kStraight;
  }
  return options;
}

}  // namespace

TEST(fake_player_match) {
  Arena arena;
  Options host = Short(true), guest = Short(false);
  host.rules = {2, 3, 0};
  host.winners = guest.winners = {Plan::kHost, Plan::kDraw, Plan::kGuest, Plan::kHost, Plan::kHost};
  guest.search.course = 2;
  guest.search.wins_needed = 3;
  const Player& a = arena.Add(host);
  const Player& b = arena.Add(guest);
  CHECK(arena.Run(120 * kSecond));
  CHECK(arena.Fine());
  for (const Player* player : {&a, &b}) {
    CHECK(player->counts().races == 1);
    CHECK(player->counts().rounds == 5);
    CHECK(player->counts().updates_missed == 0);
    CHECK(player->counts().updates_late == 0);
    // 4 s a round and a little more, 30 a second.
    CHECK(player->counts().updates_sent > 550 && player->counts().updates_sent < 700);
  }
  CHECK(a.counts().wins == 1 && b.counts().wins == 0);
  CHECK(arena.server->players() == 0);
  CHECK(arena.server->matches().match_count() == 0);
}

// Nothing but draws: the race ends at 2 x wins + 3 rounds, won by nobody.
TEST(fake_player_draws) {
  Arena arena;
  Options host = Short(true), guest = Short(false);
  host.winners = guest.winners = {Plan::kDraw};
  const Player& a = arena.Add(host);
  arena.Add(guest);
  CHECK(arena.Run(120 * kSecond));
  CHECK(arena.Fine());
  CHECK(a.counts().rounds == 5 && a.counts().wins == 0);
}

TEST(fake_player_rematches) {
  Arena arena;
  Options host = Short(true), guest = Short(false);
  host.races = guest.races = 3;
  guest.results_time = 3 * kSecond;  // the host is back first
  const Player& a = arena.Add(host);
  const Player& b = arena.Add(guest);
  CHECK(arena.Run(120 * kSecond));
  CHECK(arena.Fine());
  CHECK(a.counts().races == 3 && b.counts().races == 3);
  arena.players.clear();
  arena.logs.clear();
  std::swap(host.results_time, guest.results_time);
  const Player& c = arena.Add(host);
  arena.Add(guest);
  CHECK(arena.Run(120 * kSecond));
  CHECK(arena.Fine());
  CHECK(c.counts().races == 3);
}

// Both send back what they get and mirror each other: neither waits for ever.
TEST(fake_player_two_alike) {
  Arena arena;
  Options host = Short(true), guest = Short(false);
  host.driving = guest.driving = Driving::kMirror;
  host.round_length = guest.round_length = 8 * kSecond;
  host.sure_winners = guest.sure_winners = false;
  host.winners = guest.winners = {Plan::kOpponent};
  arena.Add(host);
  const Player& b = arena.Add(guest);
  CHECK(arena.Run(120 * kSecond));
  CHECK(arena.Fine());
  CHECK(b.counts().updates_sent > 100);
}

TEST(fake_player_bad_networks) {
  for (const net::BadNetworkSettings& network :
       {net::BadNetworkSettings{100'000, 50'000, 0.05, 0.02},
        net::BadNetworkSettings{20'000, 100'000, 0.2, 0.1},
        net::BadNetworkSettings{250'000, 0, 0, 0}}) {
    Arena arena;
    Options host = Short(true), guest = Short(false);
    host.network = guest.network = network;
    host.races = guest.races = 2;
    host.rules.wins_needed = 2;
    host.winners = guest.winners = {Plan::kGuest, Plan::kDraw, Plan::kHost, Plan::kGuest};
    arena.Add(host);
    const Player& b = arena.Add(guest);
    CHECK(arena.Run(300 * kSecond));
    CHECK(arena.Fine());
    CHECK(b.counts().races == 2 && b.counts().rounds == 8);
    CHECK(network.loss == 0 || b.counts().updates_missed != 0);
  }
}

TEST(fake_player_leaves_or_goes_silent_anywhere) {
  for (const Stage stage : {Stage::kLobby, Stage::kLoading, Stage::kRacing, Stage::kReported,
                            Stage::kResults}) {
    for (const bool host_goes : {true, false}) {
      for (const bool silently : {true, false}) {
        Arena arena;
        Options host = Short(true), guest = Short(false);
        host.rules.wins_needed = 2;
        host.races = guest.races = 2;  // so the results aren't the end
        Options& goes = host_goes ? host : guest;
        Options& stays = host_goes ? guest : host;
        (silently ? goes.silent : goes.leave) = {stage, 0};
        goes.at_round = stage == Stage::kResults ? 1 : 0;
        stays.opponent_leaves = true;
        arena.Add(host);
        arena.Add(guest);
        CHECK(arena.Run(60 * kSecond));
        if (!arena.Fine()) {
          std::printf("  %s %s at %s\n", host_goes ? "host" : "guest",
                      silently ? "silent" : "leaves", NameOf(stage));
          CHECK(false);
        }
        CHECK(arena.Run(15 * kSecond));
        CHECK(arena.server->players() == 0);
        CHECK(arena.server->matches().match_count() == 0);
      }
    }
  }
}

// Silent for less than the server's limit: the race goes on.
TEST(fake_player_silent_for_a_while) {
  Arena arena;
  Options host = Short(true), guest = Short(false);
  host.round_length = guest.round_length = 12 * kSecond;
  guest.silent = {Stage::kRacing, 2 * kSecond};
  guest.silent_for = 5 * kSecond;
  const Player& a = arena.Add(host);
  arena.Add(guest);
  CHECK(arena.Run(120 * kSecond));
  CHECK(arena.Fine());
  CHECK(a.counts().rounds == 1);
}

// With `stay` a host waits for the next guest, a guest looks for another host.
TEST(fake_player_stays) {
  Arena arena;
  Options host = Short(true);
  host.stay = true;
  host.races = 2;
  Options leaver = Short(false);
  leaver.leave = {Stage::kRacing, kSecond};
  arena.Add(host);
  arena.Add(leaver);
  arena.Run(12 * kSecond);
  CHECK(arena.players[1]->done() && !arena.players[0]->done());
  Options guest = Short(false);
  guest.races = 2;
  arena.Add(guest);
  CHECK(arena.Run(120 * kSecond));
  CHECK(arena.Fine());
  CHECK(arena.players[0]->counts().races == 2);
}

// A guest that never finishes loading: the server gives up, the host keeps its
// match and plays the next guest.
TEST(fake_player_never_loads) {
  Arena arena;
  Options host = Short(true), slow = Short(false), guest = Short(false);
  host.stay = true;
  slow.loading_time = 1000 * kSecond;
  slow.opponent_leaves = true;
  slow.patience = 200 * kSecond;
  arena.Add(host);
  arena.Add(slow);
  CHECK(!arena.Run(110 * kSecond, 10'000));
  CHECK(arena.players[1]->done() && arena.players[1]->trouble().empty());
  CHECK(arena.players[0]->stage() == Stage::kWaiting);
  arena.Add(guest);
  CHECK(arena.Run(60 * kSecond));
  CHECK(arena.Fine());
}

// Expectations that fail are said, not passed over.
TEST(fake_player_sees_trouble) {
  {
    Arena arena;  // both run out of SP, though the host's plan is to lose alone
    Options host = Short(true), guest = Short(false);
    host.winners = {Plan::kGuest};
    guest.winners = {Plan::kDraw};
    arena.Add(host);
    arena.Add(guest);
    CHECK(arena.Run(60 * kSecond));
    CHECK(!arena.players[0]->trouble().empty());
  }
  {
    Arena arena;
    Options host = Short(true), guest = Short(false);
    guest.leave = {Stage::kLoading, 0};
    arena.Add(host);
    arena.Add(guest);
    CHECK(arena.Run(60 * kSecond));
    CHECK(!arena.players[0]->trouble().empty());
  }
  {
    Arena arena;  // nobody to play
    Options guest = Short(false);
    guest.patience = 5 * kSecond;
    arena.Add(guest);
    CHECK(arena.Run(20 * kSecond));
    CHECK(!arena.players[0]->trouble().empty());
  }
}

// What the guest records of the host's drive, played back, is the same drive;
// a mirror of it keeps to the side.
TEST(fake_player_records_and_plays) {
  Arena arena;
  Options host = Short(true), guest = Short(false);
  host.rules = {4, 2, 0};
  host.round_length = guest.round_length = 8 * kSecond;
  host.record = arena.folder / "mirror";
  guest.record = arena.folder / "straight";
  arena.Add(host);
  arena.Add(guest);
  CHECK(arena.Run(120 * kSecond));
  CHECK(arena.Fine());
  const auto straight = Drive::Load(arena.folder / "straight");
  const auto mirror = Drive::Load(arena.folder / "mirror");
  CHECK(straight && mirror);
  if (!straight || !mirror) {
    return;
  }
  CHECK(straight->course == 4 && straight->updates.size() > 450);
  CHECK(straight->updates.back().round == 1);
  for (const net::CarUpdate& update : mirror->updates) {
    CHECK(std::abs(update.position[0] - 4) < 0.01f);
    // Both at 50 m/s by 5.5 s: the mirror a quarter second behind.
    const double seconds = double(update.at) / double(kSecond);
    if (seconds > 5.5) {
      CHECK(std::abs(update.position[2] - 50 * (seconds - 2.5 - 0.25)) < 0.1);
    }
  }

  arena.players.clear();
  arena.logs.clear();
  host.driving = Driving::kPlay;
  host.play = *straight;
  host.record.clear();
  guest.record = arena.folder / "again";
  arena.Add(host);
  arena.Add(guest);
  CHECK(arena.Run(120 * kSecond));
  CHECK(arena.Fine());
  const auto again = Drive::Load(arena.folder / "again");
  CHECK(again.has_value());
  if (again) {
    CHECK(again->updates.size() > 450);
    for (const net::CarUpdate& update : again->updates) {
      const double seconds = double(update.at) / double(kSecond);
      if (seconds > 5.5 && seconds < 8) {  // steps of an update, 1.7 m
        CHECK(std::abs(update.position[2] - 50 * (seconds - 2.5)) < 2);
      }
    }
  }
  if (!again) {
    return;
  }
  // Cut short, it isn't a drive.
  std::filesystem::resize_file(arena.folder / "again",
                               std::filesystem::file_size(arena.folder / "again") - 1);
  CHECK(!Drive::Load(arena.folder / "again"));
  CHECK(!Drive::Load(arena.folder / "nothing"));
}

TEST(fake_player_cars) {
  Arena arena;
  Options host = Short(true), guest = Short(false);
  host.car.emplace();
  for (size_t i = 0; i < host.car->bytes.size(); i++) {
    host.car->bytes[i] = uint8_t(i * 7);
  }
  guest.save_car = arena.folder / "car";
  host.save_car = arena.folder / "echo";
  arena.Add(host);
  arena.Add(guest);
  CHECK(arena.Run(60 * kSecond));
  CHECK(arena.Fine());
  for (const char* file : {"car", "echo"}) {
    std::ifstream stream(arena.folder / file, std::ios::binary);
    const net::Bytes bytes{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
    CHECK(std::ranges::equal(bytes, host.car->bytes));
  }
}

// --- Ranked. The player checks its points, record and board itself: these
// check that they come at all, and what the server kept. ---

namespace {

Options Ranked(bool host) {
  Options options = Short(host);
  options.rules.ranked = options.search.ranked = 1;
  return options;
}

}  // namespace

TEST(fake_player_ranked_match) {
  Arena arena;
  Options host = Ranked(true), guest = Ranked(false);
  host.rules.wins_needed = 2;
  host.winners = guest.winners = {Plan::kHost, Plan::kDraw, Plan::kGuest, Plan::kGuest};
  host.sp_left = 1.0 / 3;  // 6,000: half of the formula's 12,000
  guest.sp_left = 1;
  guest.board = 50;
  const Player& a = arena.Add(host);
  const Player& b = arena.Add(guest);
  CHECK(arena.Run(120 * kSecond));
  CHECK(arena.Fine());
  // The host: a round won, 6,000 SP over 4 rounds, 12%. The guest: two and
  // the match, 36,000 over 4, 75%.
  CHECK(a.record() && a.record()->points == 100 && a.record()->wins == 0 &&
        a.record()->battles == 1);
  CHECK(b.record() && b.record()->points == 550 && b.record()->wins == 1 &&
        b.record()->battles == 1 && b.record()->rank == 1);
  CHECK(b.board().size() == 2 && b.board()[0].record.points == 550 &&
        b.board()[1].record.points == 100);
  CHECK(arena.ranks->Matches("", 10).size() == 1);
  CHECK(arena.server->matches().match_count() == 0);
}

TEST(fake_player_ranked_draw) {
  Arena arena;
  Options host = Ranked(true), guest = Ranked(false);
  host.rules.wins_needed = 2;  // 7 rounds at most
  host.winners = guest.winners = {Plan::kHost, Plan::kGuest, Plan::kDraw, Plan::kDraw,
                                  Plan::kDraw, Plan::kDraw,  Plan::kDraw};
  const Player& a = arena.Add(host);
  const Player& b = arena.Add(guest);
  CHECK(arena.Run(120 * kSecond));
  CHECK(arena.Fine());
  for (const Player* player : {&a, &b}) {
    CHECK(player->record() && player->record()->points == 100 && player->record()->wins == 0 &&
          player->record()->battles == 1);
  }
}

// No rematch: each race is a match of its own.
TEST(fake_player_ranked_again) {
  Arena arena;
  Options host = Ranked(true), guest = Ranked(false);
  host.races = guest.races = 4;
  const Player& a = arena.Add(host);
  const Player& b = arena.Add(guest);
  CHECK(arena.Run(120 * kSecond));
  CHECK(arena.Fine());
  CHECK(a.counts().ranked == 4 && a.record()->battles == 4 && a.record()->wins == 4);
  CHECK(b.counts().ranked == 4 && b.record()->battles == 4 && b.record()->points == 0);
  CHECK(arena.ranks->Matches("", 10).size() == 4);
}

TEST(fake_player_ranked_and_player_never_meet) {
  Arena arena;
  Options host = Ranked(true), guest = Short(false);
  host.patience = guest.patience = 5 * kSecond;
  arena.Add(host);
  arena.Add(guest);
  CHECK(arena.Run(30 * kSecond));
  CHECK(!arena.players[0]->trouble().empty() && !arena.players[1]->trouble().empty());
  CHECK(arena.server->players() == 0);
}

// From the first RoundStart on, going away loses; before it nothing counts.
TEST(fake_player_ranked_leaves_or_goes_silent_anywhere) {
  for (const Stage stage : {Stage::kLobby, Stage::kLoading, Stage::kRacing, Stage::kReported}) {
    for (const int round : {0, 1}) {
      for (const bool host_goes : {true, false}) {
        for (const bool silently : {true, false}) {
          if (round == 1 && stage == Stage::kLobby) {
            continue;
          }
          Arena arena;
          Options host = Ranked(true), guest = Ranked(false);
          host.rules.wins_needed = 2;
          Options& goes = host_goes ? host : guest;
          Options& stays = host_goes ? guest : host;
          (silently ? goes.silent : goes.leave) = {stage, 0};
          goes.at_round = round;
          // Never the last round's result: that ends the match itself.
          goes.round_length = stage == Stage::kReported ? 2 * kSecond : 3 * kSecond;
          host.winners = guest.winners = {host_goes ? Plan::kHost : Plan::kGuest};
          if (round == 1) {
            host.winners = guest.winners = {Plan::kHost, Plan::kGuest};
          }
          stays.opponent_leaves = true;
          const Player& a = arena.Add(host);
          const Player& b = arena.Add(guest);
          const bool ended = arena.Run(60 * kSecond);
          const bool counts = round == 1 || stage >= Stage::kRacing;
          const Player& stayed = host_goes ? b : a;
          const net::Record record = stayed.record().value_or(net::Record{});
          const auto kept = arena.ranks->Matches("", 10);
          const bool good =
              arena.Fine() && ended && kept.size() == size_t(counts) &&
              (!counts || (kept[0].forfeit && kept[0].points[host_goes ? 0 : 1] == 0)) &&
              record.battles == uint32_t(counts) && record.wins == uint32_t(counts) &&
              (record.points >= 300) == counts;
          if (!good) {
            std::printf("  %s %s at %s of round %d: %u points, %zu kept\n",
                        host_goes ? "host" : "guest", silently ? "silent" : "leaves",
                        NameOf(stage), round, record.points, kept.size());
            CHECK(false);
          }
          arena.Run(15 * kSecond);
          CHECK(arena.server->players() == 0);
          CHECK(arena.server->matches().match_count() == 0);
        }
      }
    }
  }
}

// Ours kept for the next log-in, and a search by it.
TEST(fake_player_ranked_levels) {
  Arena arena;
  const auto good = net::Identity::Make(), bad = net::Identity::Make();
  Options host = Ranked(true), guest = Ranked(false);
  arena.Add(host, "Good", good);
  arena.Add(guest, "Bad", bad);
  CHECK(arena.Run(60 * kSecond));
  CHECK(arena.Fine());

  // Good hosts with 440 points a battle: Bad, with 0, finds them only as higher.
  for (const auto& [level, finds] :
       {std::pair(net::Level::kClose, false), std::pair(net::Level::kLower, false),
        std::pair(net::Level::kHigher, true)}) {
    arena.players.clear();
    arena.logs.clear();
    host.patience = guest.patience = 8 * kSecond;
    guest.search.level = level;
    const Player& a = arena.Add(host, "Good", good);
    const Player& b = arena.Add(guest, "Bad", bad);
    CHECK(arena.Run(60 * kSecond));
    CHECK(a.counts().races == int(finds) && b.counts().races == int(finds));
    CHECK(!finds || arena.Fine());
    CHECK(a.record() && a.record()->battles == (finds ? 2 : 1));
  }
}

TEST(fake_player_ranked_bad_network) {
  Arena arena;
  Options host = Ranked(true), guest = Ranked(false);
  host.network = guest.network = {80'000, 60'000, 0.1, 0.05};
  host.races = guest.races = 3;
  host.rules.wins_needed = 2;
  const Player& a = arena.Add(host);
  arena.Add(guest);
  CHECK(arena.Run(300 * kSecond));
  CHECK(arena.Fine());
  CHECK(a.record() && a.record()->battles == 3 && a.record()->wins == 3);
}

TEST(fake_player_ranked_many) {
  Arena arena;
  for (int i = 0; i < 40; i++) {
    Options options = Ranked(i % 2 == 0);
    options.races = 3;
    options.sp_left = 0.2 + 0.02 * i;
    arena.Add(options);
  }
  CHECK(arena.Run(200 * kSecond));
  CHECK(arena.Fine());
  uint64_t battles = 0, wins = 0;
  for (const auto& player : arena.players) {
    battles += player->record()->battles;
    wins += player->record()->wins;
  }
  CHECK(battles == 120 && wins == 60);
  CHECK(arena.ranks->Matches("", 100).size() == 60);

  arena.players.clear();
  arena.logs.clear();
  Options reader;
  reader.no_match = true;
  reader.board = 1000;
  const Player& last = arena.Add(reader);
  CHECK(arena.Run(20 * kSecond));
  CHECK(arena.Fine());
  CHECK(last.board().size() == 40);
}

TEST(fake_player_many) {
  Arena arena;
  for (int i = 0; i < 40; i++) {
    Options options = Short(i % 2 == 0);
    options.races = 2;
    options.network = {30'000, 20'000, 0.02, 0};
    arena.Add(options);
  }
  CHECK(arena.Run(200 * kSecond));
  CHECK(arena.Fine());
  CHECK(arena.server->players() == 0);
}
