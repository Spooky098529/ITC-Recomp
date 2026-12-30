// itc-server: the multiplayer server (docs/multiplayer-server.md).

#include <fcntl.h>
#include <sys/file.h>

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "itc_version.h"
#include "multiplayer/net/bad_network.h"
#include "multiplayer/net/handshake.h"
#include "multiplayer/net/socket.h"
#include "src/bans.h"
#include "src/commands.h"
#include "src/log.h"
#include "src/names.h"
#include "src/ranks.h"
#include "src/server.h"

namespace {

namespace net = multiplayer::net;
using server::Log;
using server::LogLevel;

constexpr uint16_t kUsualPort = 21006;
// Packets taken in a row before the matches get their turn again.
constexpr int kMostPacketsATurn = 2000;
// What may wait while the server is held up: over a second of a full server's
// packets. The usual 208 KB lost some of 200 matches' in 20 ms.
constexpr size_t kReceiveRoom = 4 << 20;
// With nobody connected: how long a command waits at most.
constexpr net::Micros kMostWaitForCommands = 250'000;
constexpr net::Micros kBetweenSummaries = 60'000'000;

constexpr char kHelp[] =
    "itc-server: the multiplayer server for Import Tuner Challenge\n"
    "\n"
    "  --port=21006                 the UDP port players connect to\n"
    "  --data=itc-server-data       the folder for what it keeps: names.txt, bans.txt,\n"
    "                               ranks.db\n"
    "  --players=1000               the most players at once\n"
    "  --log=info                   error, info or debug (debug shows players' IP addresses)\n"
    "\n"
    "To try the game on a bad connection, for every packet each way:\n"
    "  --fake_delay=0               milliseconds late\n"
    "  --fake_jitter=0              up to this many milliseconds more\n"
    "  --fake_loss=0                percent lost\n"
    "\n"
    "Ctrl+C stops it. While it runs, type a command, or give it to a second\n"
    "itc-server with the same --data (itc-server list --data=...):\n"
    "  list                         who's online\n"
    "  ban NAME                     puts a player out and keeps them out, by key and IP address\n"
    "  unban NAME                   lets them in again\n"
    "  bans                         who's banned\n"
    "  top                          the leaderboard's first 20\n"
    "  matches                      the last 20 ranked matches; matches NAME: one player's\n"
    "  undo NUMBER                  takes a ranked match's points, win and battles back\n";

struct Options {
  uint16_t port = kUsualPort;
  std::filesystem::path data = "itc-server-data";
  uint32_t players = 1000;
  LogLevel log = LogLevel::kInfo;
  net::BadNetworkSettings fake;
};

std::optional<uint32_t> Number(std::string_view text, uint32_t least, uint32_t most) {
  uint32_t value = 0;
  const auto [stop, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (error != std::errc() || stop != text.data() + text.size() || value < least || value > most) {
    return std::nullopt;
  }
  return value;
}

bool Set(Options& options, std::string_view name, std::string_view value) {
  std::optional<uint32_t> number;
  if (name == "--port") {
    number = Number(value, 1, 65535);
    options.port = uint16_t(number.value_or(0));
  } else if (name == "--data") {
    options.data = value;
    return !value.empty();
  } else if (name == "--players") {
    number = Number(value, 1, 100'000);
    options.players = number.value_or(0);
  } else if (name == "--log") {
    options.log = value == "error" ? LogLevel::kError
                  : value == "debug" ? LogLevel::kDebug
                                     : LogLevel::kInfo;
    return value == "error" || value == "info" || value == "debug";
  } else if (name == "--fake_delay") {
    number = Number(value, 0, 10'000);
    options.fake.delay = net::Micros(number.value_or(0)) * 1000;
  } else if (name == "--fake_jitter") {
    number = Number(value, 0, 10'000);
    options.fake.jitter = net::Micros(number.value_or(0)) * 1000;
  } else if (name == "--fake_loss") {
    number = Number(value, 0, 100);
    options.fake.loss = double(number.value_or(0)) / 100;
  }
  return number.has_value();
}

// --- Stopping: Ctrl+C, a service manager's stop, or the terminal closed ---

volatile std::sig_atomic_t stop_asked = 0;

void OnSignal(int) { stop_asked = 1; }
void CatchStops() {
  std::signal(SIGINT, OnSignal);
  std::signal(SIGTERM, OnSignal);
  if (std::signal(SIGHUP, OnSignal) == SIG_IGN) {
    std::signal(SIGHUP, SIG_IGN);  // started with nohup
  }
  std::signal(SIGTTIN, SIG_IGN);  // put in the background: it goes on, without typed commands
  std::signal(SIGPIPE, SIG_IGN);  // the log's reader can go away
}

// --- Packets, through the made-up bad connection when it's on ---

class Network {
 public:
  Network(net::Socket socket, const net::BadNetworkSettings& fake)
      : socket_(std::move(socket)), fake_(fake), in_(fake, 1), out_(fake, 2) {}

  void Send(const net::Address& to, net::ByteView packet) {
    if (fake_.on()) {
      out_.Put({to, net::Bytes(packet.begin(), packet.end())}, net::Now());
    } else {
      socket_.Send(to, packet);
    }
  }

  // The packets that are here, a turn's worth at most: true when that was all.
  template <class Take>
  bool Receive(const Take& take) {
    for (int i = 0; i < kMostPacketsATurn; i++) {
      const auto from = socket_.Receive(packet_);
      if (!from) {
        while (auto due = in_.Take(net::Now())) {
          take(due->first, due->second);
        }
        return true;
      }
      if (fake_.on()) {
        in_.Put({*from, packet_}, net::Now());
      } else {
        take(*from, packet_);
      }
    }
    return false;
  }

  void SendDue() {
    while (const auto due = out_.Take(net::Now())) {
      socket_.Send(due->first, due->second);
    }
  }

  void Wait(net::Micros most) const {
    socket_.Wait(std::clamp<net::Micros>(most, 1000, fake_.on() ? 1000 : 1'000'000));
  }

  // The last packets still on their made-up way.
  void SendRest() {
    const net::Micros end = net::Now() + fake_.delay + fake_.jitter;
    while (fake_.on() && net::Now() <= end) {
      SendDue();
      Wait(1000);
      while (socket_.Receive(packet_)) {
      }
    }
    SendDue();
  }

 private:
  using Packet = std::pair<net::Address, net::Bytes>;
  net::Socket socket_;
  net::BadNetworkSettings fake_;
  net::BadNetwork<Packet> in_;
  net::BadNetwork<Packet> out_;
  net::Bytes packet_;
};

// How busy it is, when that changed, once a minute at most.
class Summary {
 public:
  void Tick(const server::Server& server, net::Micros now) {
    const Counts counts{server.players(), server.matches().match_count(),
                        server.matches().race_count()};
    if (counts == told_ || now < next_) {
      return;
    }
    Log(LogLevel::kInfo, "%zu players online, %zu matches, %zu of them racing", counts.players,
        counts.matches, counts.races);
    told_ = counts;
    next_ = now + kBetweenSummaries;
  }

 private:
  struct Counts {
    size_t players = 0;
    size_t matches = 0;
    size_t races = 0;
    bool operator==(const Counts&) const = default;
  };
  Counts told_;
  net::Micros next_ = 0;
};

int Run(const Options& options) {
  // The port first: a second copy stops here, before it touches the names.
  auto socket = net::Socket::Open(options.port);
  if (!socket) {
    Log(LogLevel::kError, "can't open UDP port %u: is another server using it?",
        unsigned(options.port));
    return 1;
  }
  const size_t room = socket->SetReceiveRoom(kReceiveRoom);
  std::error_code error;
  std::filesystem::create_directories(options.data, error);
  if (error) {
    Log(LogLevel::kError, "can't make the data folder: %s", error.message().c_str());
    return 1;
  }
  // One server a folder: two would each write their own leaderboard over the
  // other's. Held until the program ends, however it ends.
  const int folder = open(options.data.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
  if (folder >= 0 && flock(folder, LOCK_EX | LOCK_NB) != 0 && errno == EWOULDBLOCK) {
    Log(LogLevel::kError, "another server is using this data folder: give each its own --data");
    return 1;
  }
  auto names = server::Names::Load(options.data / "names.txt");
  if (!names) {
    return 1;  // it said why
  }
  auto bans = server::Bans::Load(options.data / "bans.txt");
  if (!bans) {
    return 1;  // the same
  }
  auto ranks = server::Ranks::Load(options.data / "ranks.db");
  if (!ranks) {
    return 1;  // the same
  }

  Network network(std::move(*socket), options.fake);
  server::Limits limits;
  limits.players = options.players;
  const auto server = server::Server::Start(
      *names, limits,
      [&network](const net::Address& to, net::ByteView packet) { network.Send(to, packet); },
      &*bans, &*ranks);
  if (!server) {
    Log(LogLevel::kError, "the system gives no random numbers");
    return 1;
  }
  CatchStops();
  server::Commands commands(options.data);
  Log(LogLevel::kInfo, "itc-server %s (protocol %u) on UDP port %u, %u players at most, %zu names, "
      "%zu on the leaderboard",
      ITC_VERSION, unsigned(net::kProtocolVersion), unsigned(options.port),
      unsigned(options.players), names->size(), ranks->size());
  if (room < kReceiveRoom / 2) {
    Log(LogLevel::kInfo, "the system gives only %zu KB for waiting packets, not %zu: with many "
        "players some can be lost (net.core.rmem_max, see the docs)",
        room / 1024, kReceiveRoom / 1024);
  }
  if (options.fake.on()) {
    Log(LogLevel::kInfo, "a bad connection is made up: %d ms late, up to %d ms more, %d%% lost",
        int(options.fake.delay / 1000), int(options.fake.jitter / 1000),
        int(options.fake.loss * 100 + 0.5));
  }

  Summary summary;
  while (!stop_asked) {
    const bool all = network.Receive([&server](const net::Address& from, net::ByteView packet) {
      server->Receive(from, packet, net::Now());
    });
    commands.Tick(*server, *names, *bans, *ranks, net::Now());
    server->Tick(net::Now());
    network.SendDue();
    summary.Tick(*server, net::Now());
    if (all) {
      network.Wait(std::min(server->MostWait(), kMostWaitForCommands));
    }
  }
  Log(LogLevel::kInfo, "stopping, with %zu players online", server->players());
  server->Stop(net::Now());
  network.SendRest();
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  Options options;
  std::string command;
  for (int i = 1; i < argc; i++) {
    const std::string_view argument = argv[i];
    if (argument == "--help" || argument == "-h") {
      std::fputs(kHelp, stdout);
      return 0;
    }
    if (argument == "--version") {
      std::printf("itc-server %s, protocol %u\n", ITC_VERSION, unsigned(net::kProtocolVersion));
      return 0;
    }
    if (!argument.starts_with("--")) {
      command += (command.empty() ? "" : " ") + std::string(argument);
      continue;
    }
    const size_t equals = argument.find('=');
    if (equals == std::string_view::npos ||
        !Set(options, argument.substr(0, equals), argument.substr(equals + 1))) {
      std::fprintf(stderr, "itc-server: \"%s\" isn't an option, or its value is wrong (see --help)\n",
                   argv[i]);
      return 2;
    }
  }
  if (!command.empty()) {
    const auto answer = server::AskServer(options.data, command);
    if (!answer) {
      std::fprintf(stderr, "itc-server: no server answers in \"%s\": give the running one's --data, "
                   "as the user it runs as\n", options.data.c_str());
      return 1;
    }
    std::fputs(answer->c_str(), stdout);
    return 0;
  }
  server::SetLogLevel(options.log);
  const int result = Run(options);  // what it keeps is written when it returns
  if (result == 0) {
    Log(LogLevel::kInfo, "stopped");
  }
  return result;
}
