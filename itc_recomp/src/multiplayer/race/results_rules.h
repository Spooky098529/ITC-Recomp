// What a battle's results mean, as plain values: a round's outcome for each
// side, the points earned, and the player's record as it's saved. No game
// state, so the unit tests run it alone.

#pragma once

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

#include "multiplayer/net/messages.h"
#include "multiplayer/net/ranking.h"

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

using net::PointsEarned;
using net::Tally;

// The player's battles so far.
struct Record {
  uint32_t points = 0;
  uint32_t wins = 0;
  uint32_t battles = 0;
  bool operator==(const Record&) const = default;
};

// What the game's screens have room for.
constexpr uint32_t kMostPoints = 9'999'999;
constexpr uint32_t kMostBattles = 9'999;

constexpr Record AddBattle(Record record, bool won, uint32_t points) {
  record.points = uint32_t(std::min<uint64_t>(uint64_t(record.points) + points, kMostPoints));
  // Both stop together, so wins never pass battles.
  if (record.battles < kMostBattles) {
    record.battles++;
    record.wins += won ? 1 : 0;
  }
  return record;
}

inline std::string RecordText(const Record& record) {
  return "# Multiplayer battles, kept by the game.\npoints = " + std::to_string(record.points) +
         "\nwins = " + std::to_string(record.wins) +
         "\nbattles = " + std::to_string(record.battles) + "\n";
}

// nullopt unless all three are there, once, and make sense.
inline std::optional<Record> ReadRecord(std::string_view text) {
  std::optional<uint32_t> points, wins, battles;
  while (!text.empty()) {
    const size_t end = text.find('\n');
    std::string_view line = text.substr(0, end);
    text = end == std::string_view::npos ? std::string_view() : text.substr(end + 1);
    if (line.ends_with('\r')) {
      line.remove_suffix(1);
    }
    if (line.empty() || line.starts_with('#')) {
      continue;
    }
    const size_t equals = line.find(" = ");
    if (equals == std::string_view::npos) {
      return std::nullopt;
    }
    const std::string_view name = line.substr(0, equals);
    const std::string_view digits = line.substr(equals + 3);
    std::optional<uint32_t>* const field = name == "points"    ? &points
                                           : name == "wins"    ? &wins
                                           : name == "battles" ? &battles
                                                               : nullptr;
    uint32_t value = 0;
    const char* const stop = digits.data() + digits.size();
    const auto [at, error] = std::from_chars(digits.data(), stop, value);
    if (field == nullptr || field->has_value() || error != std::errc() || at != stop) {
      return std::nullopt;
    }
    *field = value;
  }
  if (!points || !wins || !battles || *points > kMostPoints || *battles > kMostBattles ||
      *wins > *battles) {
    return std::nullopt;
  }
  return Record{*points, *wins, *battles};
}

}  // namespace multiplayer::race
