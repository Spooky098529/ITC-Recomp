// The race HUD's sides: see sides.h.

#include "race_hud_object/sides.h"

#include "guest.h"
#include "schema/ui_movies_game.h"
#include "ui_movies/game.h"

namespace race_hud_object {

namespace {

using draws::ui::Side;
constexpr Side kTop{0, -1}, kTopLeft{-1, -1}, kTopRight{1, -1}, kBottomLeft{-1, 1},
    kBottomRight{1, 1};

constexpr NodeSide kDashboard[] = {
    {0, kBottomRight},  // the rev counter, the boost gauge, the extra gauges
    {1, kTop},          // the road signs
    {2, kBottomRight},  // the speed, the gear, the bar, the assist light
    {3, kTopLeft},      // the map and the place's name
    {4, kTop},          // the mirror's frame
    {5, kTopLeft},      // the notice under the map (the replay's recording is full)
};
constexpr NodeSide kRacers[] = {
    {0, kTopRight},  // the rivals' pictures, and the item's
    {1, kTopLeft},   // the player's bar and name
    {2, kTopRight},  // the rivals' (the item's name is the first one's)
    {3, kTopRight},
    {4, kTopRight},
};
constexpr NodeSide kTimer[] = {
    {0, kTopLeft},   // the place in the race
    {1, kTop},       // the distance
    {2, kTop},       // the time
    {3, kTopRight},  // the rivals' pictures
    {26, kTopLeft},  // the player's name
    {27, kTopRight}, {28, kTopRight}, {29, kTopRight}, {30, kTopRight},  // the rivals'
};
constexpr NodeSide kSplits[] = {
    {0, kTop},       // the split just made
    {1, kTop},       // its label
    {21, kTopLeft},  // the labels of the times below
    {22, kTop},
    {23, kTopRight},
    {24, kTopRight},
    {3, kTopLeft},   // three times: left, middle and the splits' list
    {4, kTop},
    {5, kTopRight}, {6, kTopRight}, {7, kTopRight}, {8, kTopRight},
};
constexpr NodeSide kMovie19[] = {{0, kTopLeft}, {1, kTopRight}};
// The alternate HUD (alt_hud/), a replay's.
constexpr NodeSide kAlternate[] = {
    {0, kTopLeft},      // the logo or title
    {1, kBottomLeft},   // the buttons' help
    {2, kBottomRight},  // the speed alone
    {6, kBottomLeft},   // the steering, the throttle and the brake
    {7, kBottomRight},  // the gauges
    {8, kBottomRight},  // the speed and the gear
};

constexpr struct {
  uint32_t movie;  // its id in the movie table
  std::span<const NodeSide> sides;
} kMovies[] = {{0, kDashboard}, {10, kRacers},  {13, kTimer},
               {12, kSplits},   {19, kMovie19}, {22, kAlternate}};

}  // namespace

std::span<const NodeSide> SidesOf(uint32_t scene) {
  for (const auto& m : kMovies) {
    const uint32_t movie = guest::LoadU32(ui_movies::PairsFindKey(ui_movies::kMovieTable, m.movie));
    if (movie && schema::UiMovie(movie).live_scene() == scene) {
      return m.sides;
    }
  }
  return {};
}

}  // namespace race_hud_object
