// Which of the leaderboard's rows are on the screen and which are held, as
// plain arithmetic (unit_tests/test_leaderboard.cpp). Rows count from 0: the
// row of rank 1.

#pragma once

#include <algorithm>
#include <cstdint>

namespace multiplayer::leaderboard {

constexpr uint32_t kRowsShown = 7;
constexpr uint32_t kRowsHeld = 100;  // the most one read gives

// The cursor's row on the board and its line on the screen.
struct Place {
  uint32_t row = 0;
  uint32_t line = 0;
  uint32_t top() const { return row - line; }
  bool operator==(const Place&) const = default;
};

// The nearest place there is on a board of `total` rows: the screen is full
// when enough rows are there.
constexpr Place Fit(uint32_t row, uint32_t line, uint32_t total) {
  if (total == 0) {
    return {};
  }
  row = std::min(row, total - 1);
  const uint32_t last_top = total - std::min(total, kRowsShown);
  const uint32_t top = std::min(row - std::min({row, line, kRowsShown - 1}), last_top);
  return {row, row - top};
}

// The first row to read, for a place in the middle of what's held.
constexpr uint32_t ReadFrom(uint32_t row, uint32_t total) {
  const uint32_t last = total - std::min(total, kRowsHeld);
  return std::min(row - std::min(row, kRowsHeld / 2), last);
}

// Whether `count` rows from `first` on have all that a place shows, and the
// row above and below it, which slide in when the cursor moves on.
constexpr bool Holds(uint32_t first, uint32_t count, const Place& place, uint32_t total) {
  const uint32_t from = place.top() - std::min(place.top(), 1u);
  const uint32_t to = std::min(total - std::min(total, place.top()), kRowsShown + 1) + place.top();
  return from >= first && to <= first + count;
}

constexpr Place PageUp(const Place& at, uint32_t total) {
  return at.top() >= kRowsShown ? Fit(at.row - kRowsShown, at.line, total) : Fit(0, 0, total);
}
constexpr Place PageDown(const Place& at, uint32_t total) {
  return total >= 2 * kRowsShown && at.top() <= total - 2 * kRowsShown
             ? Fit(at.row + kRowsShown, at.line, total)
             : Fit(total, kRowsShown - 1, total);
}

// How many rows the board has, from what a read of kRowsHeld rows from
// `first` on gave: fewer than asked for are its last ones.
constexpr uint32_t TotalFrom(uint32_t first, uint32_t count, uint32_t said) {
  if (count >= kRowsHeld) {
    return std::max(said, first + count);
  }
  return count != 0 ? first + count : std::min(said, first);
}

}  // namespace multiplayer::leaderboard
