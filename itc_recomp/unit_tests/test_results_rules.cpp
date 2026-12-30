// A battle's results (multiplayer/race/results_rules.h): the outcomes, the
// original's points (net/ranking.h), and what the results screen shows.

#include "unit_tests/framework.h"

#include "multiplayer/net/ranking.h"
#include "multiplayer/race/results_rules.h"

namespace unit_tests {
namespace {

using namespace multiplayer::race;
using multiplayer::net::PointsEarned;
using multiplayer::net::Winner;
namespace net = multiplayer::net;

TEST(results_outcomes) {
  for (const Winner winner : {Winner::kHost, Winner::kGuest, Winner::kDraw}) {
    CHECK(WinnerOf(uint32_t(ReasonOf(winner))) == winner, "a winner's end reason reads back");
  }
  CHECK(WinnerOf(0) == Winner::kDraw, "no end reason is a draw");
  CHECK(WinnerOf(77) == Winner::kDraw, "an unknown end reason is a draw");
  CHECK(OutcomeFor(Winner::kHost, true) == Outcome::kWon, "the host won, seen by the host");
  CHECK(OutcomeFor(Winner::kHost, false) == Outcome::kLost, "the host won, seen by the guest");
  CHECK(OutcomeFor(Winner::kGuest, true) == Outcome::kLost, "the guest won, seen by the host");
  CHECK(OutcomeFor(Winner::kGuest, false) == Outcome::kWon, "the guest won, seen by the guest");
  CHECK(OutcomeFor(Winner::kDraw, true) == Outcome::kDraw &&
            OutcomeFor(Winner::kDraw, false) == Outcome::kDraw,
        "a draw is one on both sides");
}

TEST(results_points) {
  // One win at a time: 400 before the rates.
  const auto won = [](uint64_t sp, uint32_t own, uint32_t opponent) {
    return PointsEarned({.rounds = 1, .own_wins = 1, .opponent_wins = 0, .own_sp = sp}, own,
                        opponent);
  };
  CHECK(won(12000, 0, 0) == 600, "exactly 100% SP");
  CHECK(won(18000, 0, 0) == 520, "more than 100% SP");
  CHECK(won(9600, 0, 0) == 520, "80%");
  CHECK(won(7200, 0, 0) == 440, "60%");
  CHECK(won(7199, 0, 0) == 400, "below 60%");
  CHECK(won(1, 0, 10000) == 800, "an opponent far ahead");
  CHECK(won(1, 0, 5000) == 600, "5,000 behind");
  CHECK(won(1, 0, 3000) == 520, "3,000 behind");
  CHECK(won(1, 0, 1000) == 440, "1,000 behind");
  CHECK(won(1, 0, 999) == 400 && won(1, 999, 0) == 400, "about even");
  CHECK(won(1, 1000, 0) == 380, "1,000 ahead");
  CHECK(won(1, 3000, 0) == 360, "3,000 ahead");
  CHECK(won(1, 5000, 0) == 320, "5,000 ahead");
  CHECK(won(1, 10000, 0) == 280, "10,000 ahead");
  CHECK(won(1, 0, 0xFFFFFFFFu) == 800 && won(1, 0xFFFFFFFFu, 0) == 280, "any points at all");

  CHECK(PointsEarned({}, 0, 0) == 0, "no rounds");
  CHECK(PointsEarned({.rounds = 3, .own_wins = 1, .opponent_wins = 2, .own_sp = 0}, 0, 0) == 100,
        "a lost battle keeps its rounds' points");
  CHECK(PointsEarned({.rounds = 2, .own_wins = 1, .opponent_wins = 1, .own_sp = 24000}, 0, 0) ==
            150,
        "no bonus when even, SP averaged over the rounds");
}

TEST(results_of_a_player_match) {
  CHECK(PlayerMatchMark(2, 1, false) == Mark::kWon && PlayerMatchMark(1, 2, false) == Mark::kLost &&
            PlayerMatchMark(1, 1, false) == Mark::kNone,
        "by its rounds");
  CHECK(PlayerMatchMark(1, 0, true) == Mark::kWon && PlayerMatchMark(0, 1, true) == Mark::kNone,
        "cut short: no loss");
}

TEST(results_of_a_ranked_match) {
  const net::RankedResult won{.race = 1, .winner = Winner::kHost, .forfeit = 0, .points = {520, 100}};
  CHECK(RankedMark(won, true) == Mark::kWon && PointsFor(won, true) == 520, "the host's side");
  CHECK(RankedMark(won, false) == Mark::kLost && PointsFor(won, false) == 100, "the guest's side");
  const net::RankedResult left{.race = 1, .winner = Winner::kGuest, .forfeit = 1, .points = {0, 450}};
  CHECK(RankedMark(left, false) == Mark::kWon && PointsFor(left, false) == 450,
        "the opponent leaving is a win");
  const net::RankedResult draw{.race = 1, .winner = Winner::kDraw, .forfeit = 0, .points = {150, 0}};
  CHECK(RankedMark(draw, true) == Mark::kNone && PointsFor(draw, true) == 150,
        "a draw keeps its rounds' points");
  CHECK(RankedMark(std::nullopt, true) == Mark::kNone && PointsFor(std::nullopt, true) == 0,
        "nothing from the server, nothing claimed");
}

}  // namespace
}  // namespace unit_tests
