#include "src/commands.h"

#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <utility>

#include "src/files.h"
#include "src/log.h"

namespace server {

namespace {

constexpr size_t kMostLine = 200;
constexpr size_t kMostCallers = 8;
constexpr size_t kMostRows = 20;  // of the leaderboard, and of matches
constexpr net::Micros kTimeToAsk = 5'000'000;

constexpr char kUsage[] =
    "list           who's online, with their rank and points\n"
    "ban NAME       puts a player out and keeps them out, by key and IP address\n"
    "unban NAME     lets them in again\n"
    "bans           who's banned\n"
    "top            the leaderboard's first 20\n"
    "matches        the last 20 ranked matches; matches NAME: one player's\n"
    "undo NUMBER    takes a ranked match's points, win and battles back\n";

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

std::string List(const Server& server, const Ranks& ranks, net::Micros now) {
  const std::vector<Server::Online> online = server.online();
  std::string text = std::to_string(online.size()) + (online.size() == 1 ? " player" : " players") +
                     " online\n";
  for (const Server::Online& player : online) {
    const net::Record record = ranks.Of(player.key);
    const std::string rank =
        record.rank == 0 ? "-"
                         : "#" + std::to_string(record.rank) + ", " + std::to_string(record.points) +
                               " points";
    char line[200];
    std::snprintf(line, sizeof line, "  %-15s  %016" PRIx64 "  %-11s  %-22s  %s\n",
                  player.name.c_str(), player.player, TimeText(now - player.since).c_str(),
                  rank.c_str(), player.doing.c_str());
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
  const size_t dropped = server.BansChanged();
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

std::string Unban(const std::string& name, Server& server, Bans& bans) {
  const std::vector<Ban> found = bans.WithName(name);
  if (found.empty()) {
    return "Nobody called " + name + " is banned.\n";
  }
  const bool saved = bans.Remove(name);
  server.BansChanged();
  Log(LogLevel::kInfo, "%s isn't banned any more", found[0].name.c_str());
  return found[0].name + " isn't banned any more.\n" + (saved ? "" : kNotSaved);
}

std::string Top(const Ranks& ranks) {
  const size_t players = ranks.size();
  std::string text = std::to_string(players) + (players == 1 ? " player" : " players") +
                     " on the leaderboard\n";
  for (const net::Player& player : ranks.Board(1, kMostRows)) {
    char line[160];
    std::snprintf(line, sizeof line, "  %3u  %-15s  %016" PRIx64 "  %7u points  %u of %u won\n",
                  unsigned(player.record.rank), player.name.c_str(), player.id,
                  unsigned(player.record.points), unsigned(player.record.wins),
                  unsigned(player.record.battles));
    text += line;
  }
  return text;
}

std::string MatchList(const Ranks& ranks, const std::string& name) {
  const std::vector<PastMatch> matches = ranks.Matches(name, kMostRows);
  if (matches.empty()) {
    return "No ranked matches" + (name.empty() ? "" : " by " + name) + ".\n";
  }
  std::string text;
  for (const PastMatch& match : matches) {
    const std::time_t at = std::time_t(match.at);
    std::tm utc{};  // as the log's times
    gmtime_r(&at, &utc);
    char when[32];
    std::strftime(when, sizeof when, "%Y-%m-%d %H:%M", &utc);
    const std::string end =
        match.winner == net::Winner::kDraw
            ? "a draw"
            : match.names[match.winner == net::Winner::kHost ? 0 : 1] + " won" +
                  (match.forfeit ? ", the other left" : "");
    char line[200];
    std::snprintf(line, sizeof line, "  %6" PRIu64 "  %s  %s +%u, %s +%u: %s%s\n", match.number,
                  when, match.names[0].c_str(), unsigned(match.points[0]), match.names[1].c_str(),
                  unsigned(match.points[1]), end.c_str(), match.undone ? " (undone)" : "");
    text += line;
  }
  return text;
}

std::string UndoMatch(const std::string& digits, Server& server) {
  uint64_t number = 0;
  const char* const last = digits.data() + digits.size();
  const auto [stop, error] = std::from_chars(digits.data(), last, number);
  if (error != std::errc() || stop != last) {
    return "\"" + digits + "\" isn't a match's number: the command matches shows them.\n";
  }
  if (!server.Undo(number)) {
    return "There's no match " + digits + ", or it was undone before.\n";
  }
  Log(LogLevel::kInfo, "ranked match %" PRIu64 " is undone", number);
  return "Match " + std::to_string(number) + " is undone: its points, win and battles are taken back.\n";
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
                       Ranks& ranks, net::Micros now) {
  const std::string text = Trimmed(line);
  const size_t space = text.find(' ');
  const std::string command = text.substr(0, space);
  const std::string rest = space == std::string::npos ? "" : Trimmed(text.substr(space));
  if (command == "list" && rest.empty()) {
    return List(server, ranks, now);
  }
  if (command == "bans" && rest.empty()) {
    return BanList(bans);
  }
  if (command == "ban" && !rest.empty()) {
    return BanPlayer(rest, server, names, bans);
  }
  if (command == "unban" && !rest.empty()) {
    return Unban(rest, server, bans);
  }
  if (command == "top" && rest.empty()) {
    return Top(ranks);
  }
  if (command == "matches") {
    return MatchList(ranks, rest);
  }
  if (command == "undo" && !rest.empty()) {
    return UndoMatch(rest, server);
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

void Commands::ReadTyped(Server& server, const Names& names, Bans& bans, Ranks& ranks,
                    net::Micros now) {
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
      std::fputs(RunCommand(line, server, names, bans, ranks, now).c_str(), stdout);
      std::fflush(stdout);
    }
  }
  if (typed_.size() > kMostLine) {
    typed_.clear();
  }
}

void Commands::Tick(Server& server, const Names& names, Bans& bans, Ranks& ranks,
                    net::Micros now) {
  if (typing_) {
    ReadTyped(server, names, bans, ranks, now);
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
          RunCommand(caller.text.substr(0, end), server, names, bans, ranks, now);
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
