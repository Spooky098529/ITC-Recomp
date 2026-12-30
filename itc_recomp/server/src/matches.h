// The server's matches: who hosts, who joined, the lobby, the race's rounds,
// and what a ranked match counts for. No sockets and no clock of its own (but
// for the date a ranked match is kept with), so tests drive it directly: the
// connections' side (server.h) passes in logged-in players' messages and the
// time, and sends what comes out.
//
// A ranked match counts from its race's first RoundStart on: whoever leaves
// after that, for any reason but LeftWhy::kServer, has lost it, unless the round
// just reported had decided it.

#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include "multiplayer/net/messages.h"
#include "src/ranks.h"

namespace server {

namespace net = multiplayer::net;

class Matches {
 public:
  // To one player, reliably or not.
  using Send = std::function<void(uint64_t player, const net::Bytes& message, bool reliable)>;

  // `seed`: for match numbers and random courses. `ranks` outlives this;
  // without one ranked matches are played, but nothing is counted and
  // everyone's record is zeros.
  Matches(Send send, uint64_t seed, Ranks* ranks = nullptr);
  ~Matches();

  // Logged in, the answer sent: OwnRecord goes out. `key`: whose record it is.
  void Joined(uint64_t player, const std::string& name, const net::Key& key = {});
  // Logged out, or went silent. kServer: nobody's to blame, so nothing counts
  // (the server stops, or both were lost at once).
  void Left(uint64_t player, net::LeftWhy why);
  // Before asking about a player who's leaving, and part of Left but for
  // kServer: a round of a ranked race that only one has reported is settled.
  // The match may be over with it.
  void SettleReported(uint64_t player);
  // Who would win if this player left now; 0 when nothing would count.
  uint64_t WinnerWithout(uint64_t player) const;

  // In a ranked race that counts by now: this player has left it, though still
  // connected. For one gone silent whose opponent won't wait any longer.
  void HoldAsLeft(uint64_t player);

  // Ranks::Undo, and OwnRecord to the match's players who are online.
  bool Undo(uint64_t number);
  // OwnRecord again, for a rank that changed without a match.
  void TellRecord(uint64_t player);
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
