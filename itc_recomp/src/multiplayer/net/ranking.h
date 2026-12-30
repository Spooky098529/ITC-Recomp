// How ranked matches count, as plain values: the points a match earns and
// what the game's screens have room for. The server decides with it; the game
// only shows what it's told.

#pragma once

#include <algorithm>
#include <cstdint>

#include "multiplayer/net/messages.h"

namespace multiplayer::net {

// What the game's screens have room for.
constexpr uint32_t kMostPoints = 9'999'999;
constexpr uint32_t kMostBattles = 9'999;

// Average points a battle: what ranked searches compare.
constexpr uint32_t AveragePoints(const Record& record) {
  return record.battles != 0 ? record.points / record.battles : 0;
}

// One side's part of a race.
struct Tally {
  uint32_t rounds = 0;  // draws too
  uint32_t own_wins = 0;
  uint32_t opponent_wins = 0;
  uint64_t own_sp = 0;  // what was left, summed over the rounds
};

// What a match earns. The original's sub_821059D0, all integer. Its 12,000 is the SP of other
// battles; this one starts with 18,000, so a round won unhurt counts as 150%
// and only exactly 100% earns the highest rate, as in the original.
constexpr uint32_t PointsEarned(const Tally& tally, uint32_t own_points,
                                uint32_t opponent_points) {
  if (tally.rounds == 0) {
    return 0;
  }
  const uint64_t sp = tally.own_sp * 100 / 12000 / tally.rounds;
  const uint64_t sp_rate = sp == 100 ? 150 : sp >= 80 ? 130 : sp >= 60 ? 110 : 100;
  const int64_t ahead = int64_t(own_points) - int64_t(opponent_points);
  const uint64_t rank_rate = ahead <= -10000  ? 200
                             : ahead <= -5000 ? 150
                             : ahead <= -3000 ? 130
                             : ahead <= -1000 ? 110
                             : ahead < 1000   ? 100
                             : ahead < 3000   ? 95
                             : ahead < 5000   ? 90
                             : ahead < 10000  ? 80
                                              : 70;
  const uint64_t base =
      uint64_t(tally.own_wins) * 100 + (tally.own_wins > tally.opponent_wins ? 300 : 0);
  return uint32_t(base * rank_rate * sp_rate / 10000);
}

}  // namespace multiplayer::net
