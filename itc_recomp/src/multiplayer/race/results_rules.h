// What a battle's results mean, as plain values: a round's outcome for each
// side, and what the results screen shows of the match. No game state, so the
// unit tests run it alone.

#pragma once

#include <cstdint>
#include <optional>

#include "multiplayer/net/messages.h"

namespace multiplayer::race {

// A race record's end reason (+3924) in a battle, on both sides.
enum class EndReason : uint32_t { kHostWon = 1, kGuestWon = 2, kDraw = 3 };

// The result screen's outcome for this side.
enum class Outcome : uint32_t { kWon = 0, kLost = 1, kDraw = 2 };

constexpr net::Winner WinnerOf(uint32_t end_reason) {
  switch (EndReason(end_reason)) {
    case EndReason::kHostWon: return net::Winner::kHost;
    case EndReason::kGuestWon: return net::Winner::kGuest;
    default: return net::Winner::kDraw;
  }
}

constexpr EndReason ReasonOf(net::Winner winner) {
  switch (winner) {
    case net::Winner::kHost: return EndReason::kHostWon;
    case net::Winner::kGuest: return EndReason::kGuestWon;
    default: return EndReason::kDraw;
  }
}

constexpr Outcome OutcomeFor(net::Winner winner, bool host) {
  if (winner == net::Winner::kDraw) {
    return Outcome::kDraw;
  }
  return (winner == net::Winner::kHost) == host ? Outcome::kWon : Outcome::kLost;
}

// The mark over the results: the original's textures of the movie's node 25.
enum class Mark : uint32_t { kWon = 0, kLost = 1, kNone = 3 };

constexpr Mark MarkFor(Outcome outcome) {
  switch (outcome) {
    case Outcome::kWon: return Mark::kWon;
    case Outcome::kLost: return Mark::kLost;
    default: return Mark::kNone;
  }
}

// A player match's, by its rounds. `cut_short`: the original then showed no loss.
constexpr Mark PlayerMatchMark(uint32_t own_wins, uint32_t opponent_wins, bool cut_short) {
  if (own_wins > opponent_wins) {
    return Mark::kWon;
  }
  return own_wins < opponent_wins && !cut_short ? Mark::kLost : Mark::kNone;
}

// A ranked match's, always the server's word: the opponent leaving is a win
// whatever the rounds were, and without a result nothing is claimed.
constexpr Mark RankedMark(const std::optional<net::RankedResult>& result, bool host) {
  return result ? MarkFor(OutcomeFor(result->winner, host)) : Mark::kNone;
}

constexpr uint32_t PointsFor(const std::optional<net::RankedResult>& result, bool host) {
  return result ? result->points[host ? 0 : 1] : 0;
}

}  // namespace multiplayer::race
