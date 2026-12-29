// The server's matches: who hosts, who joined, the lobby, the race's rounds.
// No sockets and no clock of its own, so tests drive it directly: the
// connections' side (server.h) passes in logged-in players' messages and the
// time, and sends what comes out.

#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include "multiplayer/net/messages.h"

namespace server {

namespace net = multiplayer::net;

class Matches {
 public:
  // To one player, reliably or not.
  using Send = std::function<void(uint64_t player, const net::Bytes& message, bool reliable)>;

  // `seed`: for match numbers and random courses.
  Matches(Send send, uint64_t seed);
  ~Matches();

  void Joined(uint64_t player, const std::string& name);
  void Left(uint64_t player, net::LeftWhy why);  // logged out, or went silent
  // One of a logged-in player's messages, all but Login and Ping. False when
  // it's malformed or makes no sense from anyone: the connection is closed. A
  // message that's only late (for a race that has ended) is ignored: true.
  bool Message(uint64_t player, net::ByteView message, net::Micros now);
  // What's due by time: round starts, a report that never came. Often.
  void Tick(net::Micros now);

  // What a logged-in player is doing, for the owner's list.
  std::string Doing(uint64_t player) const;

  size_t match_count() const;
  size_t race_count() const;

 private:
  struct State;
  std::unique_ptr<State> state_;
};

}  // namespace server
