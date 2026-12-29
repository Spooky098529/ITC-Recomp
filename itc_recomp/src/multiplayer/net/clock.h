// The server's clock as a client sees it, from its pings (messages.h's Ping
// and Pong): the offset comes from the quickest recent round trips, which
// the network delayed least. ServerNow never runs backward: a correction
// slows or hurries it a little, or, when it's over a quarter second, jumps
// forward or waits.

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>

#include "multiplayer/net/link.h"

namespace multiplayer::net {

class ServerClock {
 public:
  // A pong: when the ping left and the pong came (this side's clock), and
  // the server's time in it.
  void Note(Micros sent, Micros received, Micros server) {
    // Both came in a packet: keep the sums below from overflowing.
    constexpr Micros kMost = Micros(1) << 60;
    if (received < sent || sent < -kMost || server < -kMost || server > kMost) {
      return;
    }
    samples_[next_++ % samples_.size()] = {received - sent,
                                           server - (sent + (received - sent) / 2)};
    const size_t count = std::min(next_, samples_.size());
    const auto best = std::min_element(samples_.begin(), samples_.begin() + ptrdiff_t(count),
                                       [](const Sample& a, const Sample& b) { return a.trip < b.trip; });
    target_ = best->offset;
    trip_ = best->trip;
    if (count == 1) {
      offset_ = target_;
    }
  }
  bool ready() const { return next_ != 0; }
  Micros best_round_trip() const { return trip_; }

  // The server's time now. Call it with this side's time, never going back.
  Micros ServerNow(Micros now) {
    if (last_local_) {
      const Micros passed = std::max<Micros>(0, now - *last_local_);
      const Micros off = target_ - offset_;
      const Micros most = passed / 50;  // 2 percent
      offset_ += off > kJump || off < -kJump ? off : std::clamp(off, -most, most);
    }
    last_local_ = now;
    last_answer_ = std::max(last_answer_.value_or(now + offset_), now + offset_);
    return *last_answer_;
  }

 private:
  static constexpr Micros kJump = 250'000;
  struct Sample {
    Micros trip;
    Micros offset;
  };
  std::array<Sample, 16> samples_{};
  size_t next_ = 0;
  Micros target_ = 0;
  Micros offset_ = 0;
  Micros trip_ = 0;
  std::optional<Micros> last_local_;
  std::optional<Micros> last_answer_;
};

}  // namespace multiplayer::net
