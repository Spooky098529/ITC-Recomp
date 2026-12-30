// The owner's commands: who's online, banning, and the leaderboard. Typed where the server
// runs, or given to a second `itc-server`, which passes them on through a
// socket in the data folder (so only who can open that folder gives any).

#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "multiplayer/net/bytes.h"
#include "src/bans.h"
#include "src/names.h"
#include "src/ranks.h"
#include "src/server.h"

namespace server {

// One command's answer, with its line ends.
std::string RunCommand(const std::string& line, Server& server, const Names& names, Bans& bans,
                       Ranks& ranks, net::Micros now);

class Commands {
 public:
  // It works without the socket too, when that can't be made (it says so).
  explicit Commands(const std::filesystem::path& data);
  ~Commands();
  Commands(const Commands&) = delete;
  Commands& operator=(const Commands&) = delete;

  // Runs what has come in. Never waits.
  void Tick(Server& server, const Names& names, Bans& bans, Ranks& ranks, net::Micros now);

 private:
  struct Caller {
    int handle;
    net::Micros since;
    std::string text;
  };
  void ReadTyped(Server& server, const Names& names, Bans& bans, Ranks& ranks, net::Micros now);

  std::filesystem::path path_;
  int listener_ = -1;
  std::vector<Caller> callers_;
  bool typing_ = true;
  std::string typed_;
};

// The second itc-server's part: the running one's answer, nullopt when none
// runs with this data folder.
std::optional<std::string> AskServer(const std::filesystem::path& data, const std::string& line);

}  // namespace server
