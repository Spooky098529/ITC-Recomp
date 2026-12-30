// The server's connections: the handshake, logging in, and each logged-in
// player's messages handed to Matches (matches.h). No sockets and no clock of
// its own: main.cpp and the tests pass packets and the time in, and packets
// come out through `Send`.
//
// Logging out: there's no message for it, so an empty reliable one means it.
// Everything a connection could still say after that is ignored.

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "multiplayer/net/bytes.h"
#include "multiplayer/net/socket.h"
#include "src/bans.h"
#include "src/matches.h"
#include "src/names.h"
#include "src/ranks.h"

namespace server {

namespace net = multiplayer::net;

// Timeouts, in real time.
constexpr net::Micros kSilence = 10'000'000;      // nothing heard: the player is gone
// In a ranked race, where games ping four times a second, one unheard for this
// long has gone silent. If the other leaves, it's the silent one who left; two
// who went silent no further apart than this were lost at once, and it counts
// for neither.
constexpr net::Micros kUnheard = 3'000'000;
constexpr net::Micros kTimeToLogIn = 10'000'000;  // from the handshake's end

// How much is taken from others. The limits for one address don't count for
// this PC's own (127.x.x.x): a tunnel's players all come from there.
struct Limits {
  size_t players = 1000;             // logged in
  size_t half_open = 1000;           // connected, not logged in yet
  size_t half_open_per_address = 8;
  size_t open_per_address = 32;      // players behind one router
};

class Server {
 public:
  using Send = std::function<void(const net::Address& to, net::ByteView packet)>;

  // `names`, `bans` and `ranks` must outlive it. Without `ranks` ranked matches
  // don't count. nullptr without random bytes from the system.
  static std::unique_ptr<Server> Start(Names& names, const Limits& limits, Send send,
                                       const Bans* bans = nullptr, Ranks* ranks = nullptr);
  ~Server();

  // Every packet waiting, then one Tick: what the packets caused goes out in it.
  void Receive(const net::Address& from, net::ByteView packet, net::Micros now);
  void Tick(net::Micros now);
  // How long to wait for a packet before the next Tick, at most.
  net::Micros MostWait() const;

  // The server is stopping: tells the players in a match, and drops everyone.
  void Stop(net::Micros now);

  struct Online {
    std::string name;
    uint64_t player;
    net::Key key;
    net::Micros since;
    std::string doing;
  };
  std::vector<Online> online() const;  // by name
  // A logged-in player as a ban would have them. Compared without case.
  std::optional<Ban> Find(const std::string& name) const;
  // After every ban or unban: puts out everyone who's banned by now, and takes
  // them off the leaderboard. How many players it put out.
  size_t BansChanged();
  // Ranks::Undo, and tells the match's players who are online.
  bool Undo(uint64_t match);

  size_t players() const;      // logged in
  size_t connections() const;  // these, and those logging in or being closed
  const Matches& matches() const;

 private:
  struct State;
  explicit Server(std::unique_ptr<State> state);
  std::unique_ptr<State> state_;
};

}  // namespace server
