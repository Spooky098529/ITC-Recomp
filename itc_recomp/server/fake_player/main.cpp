// itc-fake-player: players without the game, against a real server
// (player.h). Exits with 0 when all went as asked, 1 on trouble, 2 for a
// wrong option.

#include <algorithm>
#include <charconv>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "fake_player/player.h"
#include "multiplayer/net/socket.h"

namespace {

namespace net = multiplayer::net;
using fake_player::Driving;
using fake_player::kSecond;
using fake_player::Micros;
using fake_player::Plan;
using fake_player::Player;
using fake_player::Stage;

constexpr uint16_t kUsualPort = 21006;  // the server's

constexpr char kHelp[] =
    "itc-fake-player: a player without the game, for testing the multiplayer server\n"
    "\n"
    "  --server=127.0.0.1:21006   the server\n"
    "  --host                     makes a match and waits\n"
    "  --join                     searches and joins (the usual)\n"
    "  --pairs=N                  N hosts and N guests in this one program\n"
    "  --leavers=0                percent of the pairs' players that leave their first race midway\n"
    "  --ramp=50                  milliseconds between their starts\n"
    "  --name=NAME                the name (made up otherwise). Keep its key too:\n"
    "  --key=FILE                 the key file, made when it isn't there\n"
    "\n"
    "The match:\n"
    "  --course=0..5|any          the match's course, or the one searched for\n"
    "  --wins=1..3|any            wins needed, or searched for (hosting: 1)\n"
    "  --ranked                   a ranked match. There's no rematch: with --races each is a new match\n"
    "  --level=any                ranked searches: close, higher or lower points a battle than its own\n"
    "  --opponent=NAME            joins only this host\n"
    "  --races=1                  races, then it leaves; 0 goes on\n"
    "  --stay                     goes on when an opponent leaves, and waits for ever\n"
    "  --wait=120                 seconds with nothing new before it gives up; 0 for never\n"
    "  --car=FILE                 its car, 1884 bytes (the opponent's own is sent back otherwise)\n"
    "  --save_car=FILE            saves the opponent's car, for --car\n"
    "\n"
    "The rounds:\n"
    "  --winners=opponent         host, guest, draw, me or opponent; a list with commas, a round each\n"
    "  --round=60                 seconds until the loser's SP is gone (pairs: 5)\n"
    "  --sp_left=40               percent of its SP left when it wins a round\n"
    "  --route=0                  where the next round starts when it wins, as the game packs it\n"
    "  --loading=1 --lobby=0.5 --results=1   seconds it takes over each\n"
    "\n"
    "Driving:\n"
    "  --drive=mirror             beside the opponent, by its own updates\n"
    "         =straight           a made-up line from the map's origin\n"
    "         =still              stands beside where the opponent started\n"
    "         =FILE               plays a drive that was recorded\n"
    "  --side=4 --behind=0.25     meters to the side and seconds behind the opponent\n"
    "  --record=FILE              saves the opponent's drive (each race over the last)\n"
    "\n"
    "Going wrong, on purpose. POINT is waiting, lobby, loading, race, result or results,\n"
    "with seconds into it if wanted (race:5; the race's begin a second before its start):\n"
    "  --leave=POINT              leaves there\n"
    "  --silent=POINT             sends and hears nothing from there on\n"
    "  --silent_for=SECONDS       only for this long\n"
    "  --at_round=0               the round for these\n"
    "  --opponent_leaves          the opponent is meant to go: anything else is trouble\n"
    "  --fake_delay=0 --fake_jitter=0   milliseconds, each way\n"
    "  --fake_loss=0              percent\n"
    "  --quiet                    only trouble and the summary\n"
    "\n"
    "Ranked matches: its record is printed whenever the server says it, and checked: the\n"
    "points, the wins, and a loss for leaving a race that began.\n"
    "  --board=N                  prints the leaderboard's first N players before it logs out\n"
    "                             (--board: all). Without --host, --join or --pairs it plays no match\n";

struct Settings {
  std::string server = "127.0.0.1";
  std::string key_file;
  fake_player::Options player;
  int pairs = 0;
  Micros ramp = kSecond / 20;
  double leavers = 0;  // of 1
  bool quiet = false;
  bool round_set = false;
  bool drive_set = false;
  bool winners_set = false;
  bool play_set = false;
};

std::optional<double> Number(std::string_view text, double least, double most) {
  double value = 0;
  const auto [stop, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (error != std::errc() || stop != text.data() + text.size() ||
      !(value >= least && value <= most)) {
    return std::nullopt;
  }
  return value;
}
bool Seconds(std::string_view text, Micros& out) {
  const auto value = Number(text, 0, 1e6);
  out = Micros(value.value_or(0) * double(kSecond));
  return value.has_value();
}
template <class T>
bool Whole(std::string_view text, double least, double most, T& out) {
  const auto value = Number(text, least, most);
  if (!value || *value != double(int64_t(*value))) {
    return false;
  }
  out = T(int64_t(*value));
  return true;
}

bool PointOf(std::string_view text, fake_player::Point& out) {
  const size_t colon = text.find(':');
  if (colon != std::string_view::npos && !Seconds(text.substr(colon + 1), out.after)) {
    return false;
  }
  text = text.substr(0, colon);
  for (const Stage stage : {Stage::kWaiting, Stage::kLobby, Stage::kLoading, Stage::kRacing,
                            Stage::kReported, Stage::kResults}) {
    if (text == fake_player::NameOf(stage)) {
      out.stage = stage;
      return true;
    }
  }
  return false;
}

bool Winners(std::string_view text, std::vector<Plan>& out) {
  out.clear();
  while (true) {
    const size_t comma = text.find(',');
    const std::string_view word = text.substr(0, comma);
    if (word == "host") {
      out.push_back(Plan::kHost);
    } else if (word == "guest") {
      out.push_back(Plan::kGuest);
    } else if (word == "draw") {
      out.push_back(Plan::kDraw);
    } else if (word == "me") {
      out.push_back(Plan::kMe);
    } else if (word == "opponent") {
      out.push_back(Plan::kOpponent);
    } else {
      return false;
    }
    if (comma == std::string_view::npos) {
      return true;
    }
    text.remove_prefix(comma + 1);
  }
}

bool LoadCar(const std::string& file, std::optional<net::Car>& out) {
  std::ifstream stream(file, std::ios::binary);
  net::Car car;
  stream.read(reinterpret_cast<char*>(car.bytes.data()), std::streamsize(car.bytes.size()));
  if (!stream || stream.peek() != std::ifstream::traits_type::eof()) {
    return false;
  }
  out = car;
  return true;
}

// `course` and `wins` are set for hosting and searching both.
bool Set(Settings& s, std::string_view name, std::string_view value) {
  auto& p = s.player;
  const auto milliseconds = [&](Micros& out) {
    const auto number = Number(value, 0, 10'000);
    out = Micros(number.value_or(0) * 1000);
    return number.has_value();
  };
  if (name == "--server") {
    s.server = value;
    return !value.empty();
  } else if (name == "--host" || name == "--join") {
    p.host = name == "--host";
    s.play_set = true;
    return value.empty();
  } else if (name == "--pairs") {
    return Whole(value, 1, 10'000, s.pairs);
  } else if (name == "--leavers") {
    const auto percent = Number(value, 0, 100);
    s.leavers = percent.value_or(0) / 100;
    return percent.has_value();
  } else if (name == "--ramp") {
    return milliseconds(s.ramp);
  } else if (name == "--name") {
    p.name = value;
    return net::GoodName(value);
  } else if (name == "--key") {
    s.key_file = value;
    return !value.empty();
  } else if (name == "--course") {
    uint8_t course = net::kAnyCourse;
    const bool good = value == "any" || Whole(value, 0, net::kCourses - 1, course);
    p.rules.course = p.search.course = course;
    return good;
  } else if (name == "--wins") {
    uint8_t wins = 0;
    const bool good = value == "any" || Whole(value, 1, net::kMostWinsNeeded, wins);
    p.search.wins_needed = wins;
    p.rules.wins_needed = std::max<uint8_t>(1, wins);
    return good;
  } else if (name == "--ranked") {
    p.rules.ranked = p.search.ranked = 1;
    return value.empty();
  } else if (name == "--level") {
    p.search.level = value == "close"    ? net::Level::kClose
                     : value == "higher" ? net::Level::kHigher
                     : value == "lower"  ? net::Level::kLower
                                         : net::Level::kAny;
    return p.search.level != net::Level::kAny || value == "any";
  } else if (name == "--board") {
    p.board = 10'000'000;
    return value.empty() || Whole(value, 1, 1e7, p.board);
  } else if (name == "--opponent") {
    p.opponent = value;
    return net::GoodName(value);
  } else if (name == "--races") {
    return Whole(value, 0, 1e6, p.races);
  } else if (name == "--stay") {
    p.stay = true;
    p.patience = 0;
    return value.empty();
  } else if (name == "--wait") {
    return Seconds(value, p.patience);
  } else if (name == "--car") {
    return LoadCar(std::string(value), p.car);
  } else if (name == "--save_car") {
    p.save_car = value;
    return !value.empty();
  } else if (name == "--winners") {
    s.winners_set = true;
    return Winners(value, p.winners);
  } else if (name == "--round") {
    s.round_set = true;
    return Seconds(value, p.round_length);
  } else if (name == "--sp_left") {
    const auto percent = Number(value, 1, 100);
    p.sp_left = percent.value_or(0) / 100;
    return percent.has_value();
  } else if (name == "--route") {
    return Whole(value, 0, 4294967295.0, p.route_position);
  } else if (name == "--loading") {
    return Seconds(value, p.loading_time);
  } else if (name == "--lobby") {
    return Seconds(value, p.lobby_time);
  } else if (name == "--results") {
    return Seconds(value, p.results_time);
  } else if (name == "--drive") {
    s.drive_set = true;
    if (value == "mirror" || value == "straight" || value == "still") {
      p.driving = value == "mirror"     ? Driving::kMirror
                  : value == "straight" ? Driving::kStraight
                                        : Driving::kStill;
      return true;
    }
    auto drive = fake_player::Drive::Load(std::string(value));
    if (!drive) {
      return false;
    }
    p.driving = Driving::kPlay;
    p.play = std::move(*drive);
    return true;
  } else if (name == "--side") {
    const auto meters = Number(value, -50, 50);
    p.mirror_side = float(meters.value_or(0));
    return meters.has_value();
  } else if (name == "--behind") {
    return Seconds(value, p.mirror_delay) && p.mirror_delay <= 4 * kSecond;
  } else if (name == "--record") {
    p.record = value;
    return !value.empty();
  } else if (name == "--leave") {
    return PointOf(value, p.leave);
  } else if (name == "--silent") {
    return PointOf(value, p.silent);
  } else if (name == "--silent_for") {
    return Seconds(value, p.silent_for);
  } else if (name == "--at_round") {
    return Whole(value, 0, 8, p.at_round);
  } else if (name == "--opponent_leaves") {
    p.opponent_leaves = true;
    return value.empty();
  } else if (name == "--fake_delay") {
    return milliseconds(p.network.delay);
  } else if (name == "--fake_jitter") {
    return milliseconds(p.network.jitter);
  } else if (name == "--fake_loss") {
    const auto percent = Number(value, 0, 100);
    p.network.loss = percent.value_or(0) / 100;
    return percent.has_value();
  } else if (name == "--quiet") {
    s.quiet = true;
    return value.empty();
  }
  return false;
}

volatile std::sig_atomic_t stop_asked = 0;
void OnSignal(int) { stop_asked = 1; }

struct Running {
  std::string name;
  net::Socket socket;
  Micros starts;
  std::unique_ptr<Player> player;
};

// A name no other run has: a name belongs to the first key that used it.
std::string MadeUpName(const char* what, const net::Identity& identity) {
  char name[net::kMostNameBytes + 1];
  std::snprintf(name, sizeof name, "%s %08x", what,
                unsigned(net::PlayerId(identity.public_key()) & 0xffffffff));
  return name;
}

int Run(const Settings& settings) {
  const auto server = net::Resolve(settings.server, kUsualPort);
  if (!server) {
    std::fprintf(stderr, "itc-fake-player: can't find the server %s\n", settings.server.c_str());
    return 1;
  }
  const Micros began = net::Now();
  std::vector<Running> all;
  std::mt19937 random{std::random_device{}()};
  const int count = settings.pairs == 0 ? 1 : 2 * settings.pairs;
  for (int i = 0; i < count; i++) {
    fake_player::Options options = settings.player;
    options.seed = uint32_t(began) + uint32_t(i);
    if (settings.pairs != 0) {
      options.host = i % 2 == 0;
      // Every pair has the same plan, whoever meets whom.
      options.sure_winners = true;
      options.route_position = uint32_t(i + 1);
      if (!settings.winners_set) {
        options.winners = {Plan::kHost};
      }
      if (!settings.round_set) {
        options.round_length = 5 * kSecond;
      }
      if (std::uniform_real_distribution<double>(0, 1)(random) < settings.leavers) {
        std::uniform_real_distribution<double> when(0, double(options.round_length + kSecond));
        options.leave = {Stage::kRacing, Micros(when(random))};
      }
      if (!settings.drive_set && options.host) {
        options.driving = Driving::kStraight;  // the guest mirrors it
      }
    }
    const auto identity = settings.key_file.empty()
                              ? net::Identity::Make()
                              : net::Identity::LoadOrMake(settings.key_file);
    auto socket = net::Socket::Open(0);
    if (!identity || !socket) {
      std::fprintf(stderr, "itc-fake-player: can't %s\n",
                   identity ? "open a socket" : "read or make the key");
      return 1;
    }
    if (options.name.empty()) {
      options.name = MadeUpName(options.host ? "Host" : "Guest", *identity);
    }
    all.push_back({options.name, std::move(*socket), began + i * settings.ramp, nullptr});
    // `all` still grows: the player finds its socket by number.
    all.back().player = std::make_unique<Player>(
        options, *identity,
        [&all, i, to = *server](net::ByteView packet) { all[size_t(i)].socket.Send(to, packet); },
        [&settings, began, name = options.name](const std::string& text) {
          if (!settings.quiet || text.starts_with("TROUBLE")) {
            std::printf("%8.3f %s: %s\n", double(net::Now() - began) / double(kSecond),
                        name.c_str(), text.c_str());
            std::fflush(stdout);
          }
        });
  }

  std::signal(SIGINT, OnSignal);
  std::signal(SIGTERM, OnSignal);
  net::Bytes packet;
  bool stopping = false;
  Micros last_round = net::Now(), pause = 0;
  for (bool running = true; running;) {
    running = false;
    const Micros round = net::Now();
    pause = std::max(pause, round - std::exchange(last_round, round));
    if (stop_asked && !stopping) {
      stopping = true;
      for (Running& one : all) {
        one.player->Leave(net::Now());
      }
    }
    for (Running& one : all) {
      if (one.player->done()) {
        continue;
      }
      running = true;
      const Micros now = net::Now();
      if (now < one.starts) {
        continue;
      }
      while (const auto from = one.socket.Receive(packet)) {
        if (*from == *server) {
          one.player->Receive(packet, now);
        }
      }
      one.player->Tick(now);
    }
    if (all.size() == 1) {
      all[0].socket.Wait(5000);
    } else {
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
  }

  fake_player::Counts sum;
  size_t bad = 0;
  for (const Running& one : all) {
    const auto& counts = one.player->counts();
    bad += one.player->trouble().empty() ? 0 : 1;
    sum.races += counts.races;
    sum.rounds += counts.rounds;
    sum.wins += counts.wins;
    sum.updates_sent += counts.updates_sent;
    sum.updates_received += counts.updates_received;
    sum.updates_missed += counts.updates_missed;
    sum.updates_late += counts.updates_late;
    sum.age_total += counts.age_total;
    sum.age_most = std::max(sum.age_most, counts.age_most);
    for (size_t j = 0; j < sum.ages.size(); j++) {
      sum.ages[j] += counts.ages[j];
    }
    sum.ranked += counts.ranked;
    sum.points += counts.points;
  }
  const auto number = [](uint64_t n) { return static_cast<unsigned long long>(n); };
  std::printf("%zu players, %zu with trouble: %d races, %d rounds, %d races won\n", all.size(), bad,
              sum.races, sum.rounds, sum.wins);
  std::printf("updates: %llu sent, %llu received, %llu missed, %llu late; %.1f ms old, %.1f at most\n",
              number(sum.updates_sent), number(sum.updates_received), number(sum.updates_missed),
              number(sum.updates_late),
              double(sum.age_total) / double(std::max<uint64_t>(1, sum.updates_received)) / 1000,
              double(sum.age_most) / 1000);
  const auto oldest = [&](double part) {  // milliseconds that this part is younger than
    uint64_t left = uint64_t(double(sum.updates_received) * part);
    size_t age = 0;
    while (age + 1 < sum.ages.size() && left >= sum.ages[age]) {
      left -= sum.ages[age++];
    }
    return age + 1;
  };
  if (sum.updates_received != 0) {
    // Updates this old may be this program's own doing: the PC was busy.
    std::printf("ages: 99%% under %zu ms, 99.9%% under %zu ms; the longest pause here %.1f ms\n",
                oldest(0.99), oldest(0.999), double(pause) / 1000);
  }
  if (sum.ranked != 0) {
    std::printf("ranked: %d records changed, %llu points earned\n", sum.ranked, number(sum.points));
  }
  return bad == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  Settings settings;
  for (int i = 1; i < argc; i++) {
    const std::string_view argument = argv[i];
    if (argument == "--help" || argument == "-h") {
      std::fputs(kHelp, stdout);
      return 0;
    }
    const size_t equals = argument.find('=');
    if (!Set(settings, argument.substr(0, equals),
             equals == std::string_view::npos ? std::string_view() : argument.substr(equals + 1))) {
      std::fprintf(stderr,
                   "itc-fake-player: \"%s\" isn't an option, or its value or file is wrong (see --help)\n",
                   argv[i]);
      return 2;
    }
  }
  if (settings.pairs != 0 && (!settings.key_file.empty() || !settings.player.name.empty() ||
                              !settings.player.record.empty() || !settings.player.save_car.empty())) {
    std::fprintf(stderr, "itc-fake-player: --name, --key, --record and --save_car are for one player\n");
    return 2;
  }
  settings.player.no_match = settings.player.board != 0 && !settings.play_set && settings.pairs == 0;
  return Run(settings);
}
