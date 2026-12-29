#include "src/commands.h"

#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <utility>

#include "src/files.h"
#include "src/log.h"

namespace server {

namespace {

constexpr size_t kMostLine = 200;
constexpr size_t kMostCallers = 8;
constexpr net::Micros kTimeToAsk = 5'000'000;

constexpr char kUsage[] =
    "list           who's online\n"
    "ban NAME       puts a player out and keeps them out, by key and IP address\n"
    "unban NAME     lets them in again\n"
    "bans           who's banned\n";

std::string Trimmed(const std::string& text) {
  const size_t from = text.find_first_not_of(" \t\r\n");
  return from == std::string::npos
             ? std::string()
             : text.substr(from, text.find_last_not_of(" \t\r\n") - from + 1);
}

std::string TimeText(net::Micros time) {
  const int64_t minutes = time / 60'000'000;
  return minutes < 60 ? std::to_string(minutes) + " min"
                      : std::to_string(minutes / 60) + " h " + std::to_string(minutes % 60) + " min";
}

std::string List(const Server& server, net::Micros now) {
  const std::vector<Server::Online> online = server.online();
  std::string text = std::to_string(online.size()) + (online.size() == 1 ? " player" : " players") +
                     " online\n";
  for (const Server::Online& player : online) {
    char line[160];
    std::snprintf(line, sizeof line, "  %-15s  %016" PRIx64 "  %-11s  %s\n", player.name.c_str(),
                  player.player, TimeText(now - player.since).c_str(), player.doing.c_str());
    text += line;
  }
  return text;
}

std::string BanList(const Bans& bans) {
  std::string text = std::to_string(bans.all().size()) + " banned\n";
  for (const Ban& ban : bans.all()) {
    char line[160];
    std::snprintf(line, sizeof line, "  %-15s  %016" PRIx64 "  %s\n", ban.name.c_str(),
                  net::PlayerId(ban.key), ban.ip ? IpText(*ban.ip).c_str() : "key only");
    text += line;
  }
  return text;
}

constexpr char kNotSaved[] =
    "It couldn't be saved to bans.txt: it's forgotten when the server stops.\n";

std::string BanPlayer(const std::string& name, Server& server, const Names& names, Bans& bans) {
  Ban ban;
  bool online = true;
  if (const auto player = server.Find(name)) {
    ban = *player;
  } else if (const auto owner = names.OwnerOf(name)) {
    ban = *owner;
    online = false;
  } else {
    return "Nobody called " + name + " has played here.\n";
  }
  const bool saved = bans.Add(ban);
  const size_t dropped = server.DropBanned();
  Log(LogLevel::kInfo, "%s (%016" PRIx64 ") is banned", ban.name.c_str(), net::PlayerId(ban.key));
  std::string text = ban.name + " is banned, by key" + (ban.ip ? " and IP address" : "") + ".";
  if (!online) {
    text += " They're offline, so their IP address isn't known.";
  } else if (!ban.ip) {
    text += " They play from this PC, so its address isn't banned.";
  }
  if (dropped > 1) {
    text += " " + std::to_string(dropped - 1) + " more at that address put out.";
  }
  return text + "\n" + (saved ? "" : kNotSaved);
}

std::string Unban(const std::string& name, Bans& bans) {
  const std::vector<Ban> found = bans.WithName(name);
  if (found.empty()) {
    return "Nobody called " + name + " is banned.\n";
  }
  const bool saved = bans.Remove(name);
  Log(LogLevel::kInfo, "%s isn't banned any more", found[0].name.c_str());
  return found[0].name + " isn't banned any more.\n" + (saved ? "" : kNotSaved);
}

std::optional<sockaddr_un> SocketAddress(const std::filesystem::path& path) {
  sockaddr_un address{};
  address.sun_family = AF_UNIX;
  if (path.native().size() >= sizeof address.sun_path) {
    return std::nullopt;
  }
  std::memcpy(address.sun_path, path.c_str(), path.native().size());
  return address;
}

std::filesystem::path SocketPath(const std::filesystem::path& data) { return data / "commands"; }

}  // namespace

std::string RunCommand(const std::string& line, Server& server, const Names& names, Bans& bans,
                       net::Micros now) {
  const std::string text = Trimmed(line);
  const size_t space = text.find(' ');
  const std::string command = text.substr(0, space);
  const std::string rest = space == std::string::npos ? "" : Trimmed(text.substr(space));
  if (command == "list" && rest.empty()) {
    return List(server, now);
  }
  if (command == "bans" && rest.empty()) {
    return BanList(bans);
  }
  if (command == "ban" && !rest.empty()) {
    return BanPlayer(rest, server, names, bans);
  }
  if (command == "unban" && !rest.empty()) {
    return Unban(rest, bans);
  }
  return kUsage;
}

Commands::Commands(const std::filesystem::path& data) : path_(SocketPath(data)) {
  const auto address = SocketAddress(path_);
  if (address) {
    unlink(path_.c_str());  // one left by a server that was killed
    listener_ = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    const mode_t old = umask(0177);
    const bool ok = listener_ >= 0 &&
                    bind(listener_, reinterpret_cast<const sockaddr*>(&*address),
                         sizeof *address) == 0 &&
                    listen(listener_, int(kMostCallers)) == 0;
    umask(old);
    if (ok) {
      return;
    }
  }
  if (listener_ >= 0) {
    close(listener_);
    listener_ = -1;
  }
  Log(LogLevel::kError, "commands can only be typed here: no socket in the data folder (%s)",
      address ? std::strerror(errno) : "its path is too long");
}

Commands::~Commands() {
  for (const Caller& caller : callers_) {
    close(caller.handle);
  }
  if (listener_ >= 0) {
    close(listener_);
    unlink(path_.c_str());
  }
}

void Commands::ReadTyped(Server& server, const Names& names, Bans& bans, net::Micros now) {
  // In the background of a terminal, what's typed is for something else.
  if (isatty(STDIN_FILENO) && tcgetpgrp(STDIN_FILENO) != getpgrp()) {
    return;
  }
  pollfd waiting{STDIN_FILENO, POLLIN, 0};
  if (poll(&waiting, 1, 0) <= 0) {
    return;
  }
  char bytes[512];
  const ssize_t count = read(STDIN_FILENO, bytes, sizeof bytes);
  if (count <= 0) {
    typing_ = count < 0 && (errno == EINTR || errno == EAGAIN);
    return;
  }
  typed_.append(bytes, size_t(count));
  size_t end;
  while ((end = typed_.find('\n')) != std::string::npos) {
    const std::string line = typed_.substr(0, end);
    typed_.erase(0, end + 1);
    if (!Trimmed(line).empty()) {
      std::fputs(RunCommand(line, server, names, bans, now).c_str(), stdout);
      std::fflush(stdout);
    }
  }
  if (typed_.size() > kMostLine) {
    typed_.clear();
  }
}

void Commands::Tick(Server& server, const Names& names, Bans& bans, net::Micros now) {
  if (typing_) {
    ReadTyped(server, names, bans, now);
  }
  while (listener_ >= 0 && callers_.size() < kMostCallers) {
    const int handle = accept4(listener_, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
    if (handle < 0) {
      break;
    }
    callers_.push_back({handle, now, {}});
  }
  std::erase_if(callers_, [&](Caller& caller) {
    char bytes[kMostLine];
    const ssize_t count = recv(caller.handle, bytes, sizeof bytes, 0);
    if (count > 0) {
      caller.text.append(bytes, size_t(count));
    }
    const size_t end = caller.text.find('\n');
    if (end != std::string::npos) {
      const std::string answer =
          RunCommand(caller.text.substr(0, end), server, names, bans, now);
      // The system's buffer takes it whole, with 1,000 players too.
      (void)!send(caller.handle, answer.data(), answer.size(), MSG_NOSIGNAL);
    } else if (caller.text.size() <= kMostLine && now - caller.since < kTimeToAsk &&
               (count > 0 || (count < 0 && (errno == EAGAIN || errno == EINTR)))) {
      return false;
    }
    close(caller.handle);
    return true;
  });
}

std::optional<std::string> AskServer(const std::filesystem::path& data, const std::string& line) {
  const auto address = SocketAddress(SocketPath(data));
  const int handle = address ? socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0) : -1;
  if (handle < 0) {
    return std::nullopt;
  }
  const timeval most{10, 0};
  setsockopt(handle, SOL_SOCKET, SO_RCVTIMEO, &most, sizeof most);
  const std::string text = line + '\n';
  std::optional<std::string> answer;
  if (connect(handle, reinterpret_cast<const sockaddr*>(&*address), sizeof *address) == 0 &&
      send(handle, text.data(), text.size(), MSG_NOSIGNAL) == ssize_t(text.size())) {
    std::string all;
    char bytes[4096];
    ssize_t count;
    while ((count = recv(handle, bytes, sizeof bytes, 0)) > 0) {
      all.append(bytes, size_t(count));
    }
    if (count == 0 && !all.empty()) {
      answer = std::move(all);
    }
  }
  close(handle);
  return answer;
}

}  // namespace server
