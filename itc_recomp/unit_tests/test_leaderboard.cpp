// The leaderboard's window (multiplayer/screens/leaderboard_window.h): where
// the cursor goes, what's read for it, and that a read always has what's shown.

#include "unit_tests/framework.h"

#include "multiplayer/screens/leaderboard_window.h"

namespace unit_tests {
namespace {

using namespace multiplayer::leaderboard;

constexpr uint32_t kSizes[] = {0, 1, 2, 6, 7, 8, 13, 14, 15, 50, 99, 100, 101, 107, 150, 199, 200, 5000};

// Every place the screen can be at: any row, on any line that Fit allows.
template <class F>
void EveryPlace(uint32_t total, F each) {
  for (uint32_t row = 0; row < std::max(total, 1u); row++) {
    for (uint32_t line = 0; line < kRowsShown; line++) {
      each(Fit(row, line, total));
    }
  }
}

TEST(leaderboard_fit) {
  for (const uint32_t total : kSizes) {
    bool good = true;
    EveryPlace(total, [&](const Place& at) {
      const uint32_t shown = std::min(total, kRowsShown);
      good = good && at.line < kRowsShown && at.line <= at.row && at.top() + shown <= total &&
             Fit(at.row, at.line, total) == at;
    });
    CHECK(good, "the screen is always full, and a good place stays");
    CHECK(Fit(total + 5, 6, total).row == (total == 0 ? 0 : total - 1), "past the end is the last");
  }
}

TEST(leaderboard_reads_hold_what_is_shown) {
  for (const uint32_t total : kSizes) {
    bool good = true;
    EveryPlace(total, [&](const Place& at) {
      const uint32_t first = ReadFrom(at.row, total);
      const uint32_t count = std::min(kRowsHeld, total - first);
      good = good && Holds(first, count, at, total) && TotalFrom(first, count, total) == total;
    });
    CHECK(good, "one read is enough for any place");
  }
  CHECK(!Holds(0, 100, Fit(93, 0, 101), 101), "the row that would slide in is missing");
  CHECK(Holds(0, 100, Fit(93, 0, 100), 100), "there's none to slide in");
}

TEST(leaderboard_pages) {
  for (const uint32_t total : kSizes) {
    Place at = Fit(0, 0, total);
    uint32_t pages = 0;
    while (at.row + 1 < total && pages < 2000) {
      const Place next = PageDown(at, total);
      if (next.row <= at.row) {
        break;
      }
      at = next;
      pages++;
    }
    CHECK(total == 0 || at.row == total - 1, "paging down ends on the last row");
    while (at.row != 0 && pages < 4000) {
      at = PageUp(at, total);
      pages++;
    }
    CHECK(at == Place{}, "and paging up on the first");
  }
}

TEST(leaderboard_total) {
  CHECK(TotalFrom(0, 0, 0) == 0, "an empty board");
  CHECK(TotalFrom(4900, 100, 5000) == 5000, "what the server says");
  CHECK(TotalFrom(4900, 100, 10) == 5000, "never less than what came");
  CHECK(TotalFrom(100, 1, 5000) == 101, "a short answer is the end");
  CHECK(TotalFrom(100, 0, 60) == 60, "the board got shorter");
  CHECK(TotalFrom(100, 0, 5000) == 100, "nothing from there on");
}

}  // namespace
}  // namespace unit_tests
