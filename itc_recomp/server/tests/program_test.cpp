// The real itc-server, over real sockets: main.cpp's part. (The fake player's
// tests play whole matches on it.)

#include <signal.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

#include "multiplayer/net/handshake.h"
#include "multiplayer/net/link.h"
#include "multiplayer/net/messages.h"
#include "multiplayer/net/socket.h"
#include "tests/test.h"

namespace {

namespace net = multiplayer::net;
constexpr uint32_t kThisPc = 0x7F000001;

class Program {
 public:
  explicit Program(std::vector<std::string> arguments) {
    arguments.insert(arguments.begin(), {ITC_SERVER_EXE, "--log=error"});
    std::vector<char*> raw;
    for (std::string& argument : arguments) {
      raw.push_back(argument.data());
    }
    raw.push_back(nullptr);
    pid_ = fork();
    if (pid_ == 0) {
      execv(raw[0], raw.data());
      _exit(127);
    }
  }
  ~Program() {
    if (pid_ > 0) {
      kill(pid_, SIGKILL);
      waitpid(pid_, nullptr, 0);
    }
  }
  void Signal(int signal) const { kill(pid_, signal); }
  // Its exit code; -1 when it didn't end by itself in time.
  int Wait(net::Micros most) {
    const net::Micros end = net::Now() + most;
    int status = 0;
    while (wait4(pid_, &status, WNOHANG, &used_) == 0) {
      if (net::Now() > end) {
        return -1;
      }
      usleep(5000);
    }
    pid_ = -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
  }

  // The processor time it took, once it ended.
  net::Micros CpuTime() const {
    return (used_.ru_utime.tv_sec + used_.ru_stime.tv_sec) * 1'000'000 + used_.ru_utime.tv_usec +
           used_.ru_stime.tv_usec;
  }

 private:
  pid_t pid_;
  rusage used_{};
};

class Folder {
 public:
  Folder() {
    std::string name = (std::filesystem::temp_directory_path() / "itc_program_XXXXXX").string();
    CHECK(mkdtemp(name.data()) != nullptr);
    path_ = name;
  }
  ~Folder() {
    std::error_code error;
    std::filesystem::remove_all(path_, error);
  }
  std::string data() const { return "--data=" + path().string(); }
  std::filesystem::path path() const { return path_ / "made" / "data"; }

 private:
  std::filesystem::path path_;
};

uint16_t FreePort() {
  const auto socket = net::Socket::Open(0);
  return socket ? socket->port() : 0;
}

class Client {
 public:
  Client(uint16_t port, const net::Identity& identity, const std::string& name)
      : server_{kThisPc, port}, socket_(net::Socket::Open(0)) {
    auto handshake = net::ClientHandshake::Start();
    const net::Micros end = net::Now() + 10'000'000;
    while (!handshake->keys() && net::Now() < end) {
      socket_->Send(server_, handshake->Hello());
      socket_->Wait(300'000);
      while (socket_->Receive(packet_)) {
        if (handshake->Receive(packet_) && !handshake->keys()) {
          socket_->Send(server_, handshake->Hello());
          socket_->Wait(300'000);
        }
      }
    }
    if (handshake->keys()) {
      const net::SessionKeys& keys = *handshake->keys();
      link_.emplace(handshake->connection(), keys.to_server, keys.to_client, net::Now());
      link_->Send(net::Write(net::Login{identity.public_key(),
                                        identity.Sign(net::LoginText(keys.transcript)), name}),
                  true);
    }
  }
  template <class M>
  void Send(const M& message, bool reliable = true) {
    link_->Send(net::Write(message), reliable);
    Flush();
  }
  // The next message of this kind; the ones before it are dropped.
  template <class M>
  std::optional<M> Get(net::Micros most = 5'000'000) {
    const net::Micros end = net::Now() + most;
    while (link_ && net::Now() < end) {
      while (!inbox_.empty()) {
        const auto read = net::Read<M>(inbox_.front());
        inbox_.pop_front();
        if (read) {
          return read;
        }
      }
      Flush();
      socket_->Wait(10'000);
      while (socket_->Receive(packet_)) {
        link_->Receive(packet_, net::Now());
      }
      for (net::Bytes& message : link_->TakeMessages()) {
        inbox_.push_back(std::move(message));
      }
    }
    return std::nullopt;
  }

 private:
  void Flush() {
    link_->Flush(net::Now(), [this](net::ByteView packet) { socket_->Send(server_, packet); });
  }
  net::Address server_;
  std::optional<net::Socket> socket_;
  std::optional<net::Link> link_;
  std::deque<net::Bytes> inbox_;
  net::Bytes packet_;
};

net::Player Someone() {
  net::Player player;
  player.name = "x";
  return player;
}

}  // namespace

TEST(program_match_and_stop) {
  const Folder folder;
  const std::string port = std::to_string(FreePort());
  const auto one = net::Identity::Make();
  const auto two = net::Identity::Make();
  {
    Program program({"--port=" + port, folder.data()});
    Client host(uint16_t(std::stoi(port)), *one, "Host");
    const auto in = host.Get<net::LoginAnswer>();
    CHECK(in && in->result == net::LoginResult::kOk);
    Client guest(uint16_t(std::stoi(port)), *two, "Guest");
    CHECK(guest.Get<net::LoginAnswer>());

    host.Send(net::CreateMatch{Someone(), {}});
    const auto made = host.Get<net::MatchCreated>();
    CHECK(made && made->match != 0);
    guest.Send(net::Join{made ? made->match : 0, Someone()});
    const auto joined = guest.Get<net::JoinAnswer>();
    CHECK(joined && joined->result == net::JoinResult::kOk && joined->match.host.name == "Host");

    // Stopping tells whoever is in a match, and ends well.
    program.Signal(SIGTERM);
    const auto left = guest.Get<net::OpponentLeft>();
    CHECK(left && left->why == net::LeftWhy::kServer);
    CHECK(program.Wait(5'000'000) == 0);
  }
  // Started again, it still knows whose the names are.
  Program program({"--port=" + port, folder.data()});
  Client other(uint16_t(std::stoi(port)), *two, "HOST");
  const auto taken = other.Get<net::LoginAnswer>();
  CHECK(taken && taken->result == net::LoginResult::kNameTaken);
  program.Signal(SIGINT);
  CHECK(program.Wait(5'000'000) == 0);
}

// What a second itc-server says, and its exit code.
std::pair<std::string, int> Ask(const std::string& words, const Folder& folder) {
  const std::string line = std::string(ITC_SERVER_EXE) + " " + words + " " + folder.data() + " 2>&1";
  std::FILE* const out = popen(line.c_str(), "r");
  std::string text;
  char bytes[256];
  while (std::fgets(bytes, sizeof bytes, out) != nullptr) {
    text += bytes;
  }
  const int status = pclose(out);
  return {text, WIFEXITED(status) ? WEXITSTATUS(status) : -1};
}

TEST(program_commands) {
  const Folder folder;
  const uint16_t port = FreePort();
  const auto key = net::Identity::Make();
  const std::string port_option = "--port=" + std::to_string(port);
  CHECK(Ask("list", folder).second == 1);  // none runs
  {
    Program program({port_option, folder.data()});
    Client client(port, *key, "Some One");
    CHECK(client.Get<net::LoginAnswer>());
    const auto [list, code] = Ask("list", folder);
    CHECK(code == 0 && list.starts_with("1 player online\n"));
    CHECK(list.find("Some One") != std::string::npos);
    CHECK(Ask("ban some one", folder).first.starts_with("Some One is banned"));
    CHECK(Ask("list", folder).first.starts_with("0 players"));
    program.Signal(SIGKILL);  // it leaves its socket behind
    CHECK(program.Wait(5'000'000) == -1);
  }
  Program program({port_option, folder.data()});
  Client client(port, *key, "Some One");
  CHECK(!client.Get<net::LoginAnswer>(1'500'000));
  CHECK(Ask("bans", folder).first.starts_with("1 banned\n"));
  CHECK(Ask("unban Some One", folder).second == 0);
  Client back(port, *key, "Some One");
  CHECK(back.Get<net::LoginAnswer>());
  program.Signal(SIGTERM);
  CHECK(program.Wait(5'000'000) == 0);
}

// A ranked race left by the guest; the owner's commands about it, also after
// a new start, and a damaged file.
TEST(program_ranked) {
  const Folder folder;
  const uint16_t port = FreePort();
  const std::string port_option = "--port=" + std::to_string(port);
  const auto one = net::Identity::Make();
  const auto two = net::Identity::Make();
  {
    Program program({port_option, folder.data()});
    Client host(port, *one, "Host One");
    CHECK(host.Get<net::LoginAnswer>());
    CHECK(host.Get<net::OwnRecord>());
    CHECK(Ask("top", folder).first == "0 players on the leaderboard\n");
    {
      Client guest(port, *two, "Guest");
      CHECK(guest.Get<net::LoginAnswer>());
      net::Rules rules;
      rules.ranked = 1;
      host.Send(net::CreateMatch{Someone(), rules});
      const auto made = host.Get<net::MatchCreated>();
      guest.Send(net::Join{made ? made->match : 0, Someone()});
      CHECK(guest.Get<net::JoinAnswer>());
      host.Send(net::Car{});
      guest.Send(net::Car{});
      CHECK(host.Get<net::Car>());
      CHECK(guest.Get<net::Car>());
      guest.Send(net::Ready{1});
      CHECK(host.Get<net::Ready>());
      host.Send(net::Start{});
      const auto setup = host.Get<net::RaceSetup>();
      CHECK(setup && guest.Get<net::RaceSetup>());
      const uint32_t race = setup ? setup->race : 0;
      host.Send(net::Loaded{race, 0});
      guest.Send(net::Loaded{race, 0});
      CHECK(guest.Get<net::RoundStart>());
      guest.Send(net::Leave{});
    }
    const auto result = host.Get<net::RankedResult>();
    CHECK(result && result->forfeit == 1 && result->points[0] == 300);
    CHECK(Ask("matches 'host one'", folder).first.find("Host One +300, Guest +0") !=
          std::string::npos);
    // A second server can't have the same folder.
    CHECK(Program({"--port=" + std::to_string(FreePort()), folder.data()}).Wait(5'000'000) == 1);
    CHECK(Ask("top", folder).second == 0);
    program.Signal(SIGTERM);
    CHECK(program.Wait(5'000'000) == 0);
  }
  {
    Program program({port_option, folder.data()});
    Client host(port, *one, "Other Name");
    const auto own = host.Get<net::OwnRecord>();
    CHECK(own && own->record.points == 300 && own->record.wins == 1 && own->record.rank == 1);
    CHECK(Ask("top", folder).first.starts_with("2 players"));
    CHECK(Ask("undo 1", folder).first.starts_with("Match 1 is undone"));
    program.Signal(SIGTERM);
    CHECK(program.Wait(5'000'000) == 0);
  }
  {
    Program program({port_option, folder.data()});
    Client host(port, *one, "Other Name");
    const auto own = host.Get<net::OwnRecord>();
    CHECK(own && own->record.points == 0);
    program.Signal(SIGTERM);
    CHECK(program.Wait(5'000'000) == 0);
  }
  const std::filesystem::path file = folder.path() / "ranks.db";
  std::filesystem::remove(folder.path() / "ranks.db-wal");  // none after a clean stop
  const std::string damaged(5000, 'x');
  std::ofstream(file, std::ios::binary) << damaged;
  CHECK(Program({port_option, folder.data()}).Wait(5'000'000) == 1);
  std::ifstream in(file, std::ios::binary);
  CHECK(std::string(std::istreambuf_iterator<char>(in), {}) == damaged);
}

TEST(program_fake_delay) {
  const Folder folder;
  const uint16_t port = FreePort();
  Program program({"--port=" + std::to_string(port), folder.data(), "--fake_delay=100"});
  Client client(port, *net::Identity::Make(), "Late");
  CHECK(client.Get<net::LoginAnswer>());
  const net::Micros sent = net::Now();
  client.Send(net::Ping{uint64_t(sent)}, false);
  const auto pong = client.Get<net::Pong>();
  const net::Micros trip = net::Now() - sent;
  CHECK(pong && pong->sent == uint64_t(sent));
  CHECK(trip >= 200'000);
  CHECK(trip < 400'000);
}

TEST(program_idle_sleeps) {
  const Folder folder;
  const uint16_t port = FreePort();
  Program program({"--port=" + std::to_string(port), folder.data()});
  usleep(1'500'000);
  program.Signal(SIGTERM);
  CHECK(program.Wait(3'000'000) == 0);
  CHECK(program.CpuTime() < 500'000);  // most of it the sanitizers' start
}

TEST(program_refuses_to_start) {
  const Folder folder;
  const auto held = net::Socket::Open(0);
  CHECK(Program({"--port=" + std::to_string(held->port()), folder.data()}).Wait(5'000'000) == 1);
  CHECK(Program({"--port=70000"}).Wait(5'000'000) == 2);
  CHECK(Program({"--what=1"}).Wait(5'000'000) == 2);
  CHECK(Program({"--data="}).Wait(5'000'000) == 2);
}
