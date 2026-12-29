// When a battle's round starts, as plain values: no game state, so the unit
// tests run it alone. Both games count from one moment on the server's clock,
// so they start together at any frame rate, and a hitch in the countdown
// doesn't leave its player behind.

#pragma once

#include <optional>

#include "multiplayer/net/link.h"

namespace multiplayer::race {

// From the countdown's first number to the go: the original's 120 ticks.
constexpr net::Micros kCountdown = 4'000'000;

// The server gives up on a round that isn't loaded after 90 s and says so.
// This is for when even that doesn't come.
constexpr net::Micros kMostWait = 110'000'000;

// Standing at the start of a round, from the state's start to the go.
class StartWait {
 public:
  enum class Step { kWait, kSendLoaded, kCountDown, kGiveUp };

  // Each tick once the car stands still. `at`: the server's word on when the
  // countdown starts, if it's in. `local`: this PC's steady clock.
  Step Next(std::optional<net::Micros> at, net::Micros server_now, net::Micros local) {
    if (!sent_at_) {
      sent_at_ = local;
      return Step::kSendLoaded;
    }
    if (at && server_now >= *at) {
      return Step::kCountDown;
    }
    return !at && local - *sent_at_ > kMostWait ? Step::kGiveUp : Step::kWait;
  }

 private:
  std::optional<net::Micros> sent_at_;
};

// Whether the countdown is over. No start known (the match has ended): never,
// the sign-in watch takes the player out.
constexpr bool CountdownIsOver(std::optional<net::Micros> at, net::Micros server_now) {
  return at && server_now >= *at + kCountdown;
}

}  // namespace multiplayer::race
