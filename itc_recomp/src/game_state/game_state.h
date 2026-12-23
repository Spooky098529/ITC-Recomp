// Where the game is now, for anything to read at any time, the renderer included: the mode it's in,
// which parking area, and the surfaces its 3D view is drawn to. The game sets it in the tick it
// enters a mode (Modes::Tick, mode_tick/modes_tick.cpp), and it stays until the next one's entered.
// The render thread draws the frame before the one being recorded: it reads this once a frame.

#pragma once

#include <atomic>
#include <cstdint>

namespace game_state {

// The game's own numbers for its modes (docs/functions/game-modes.md).
enum class Mode : uint32_t {
  kNone = 0,
  kRace = 1,
  kGarage = 2,  // the career's garage and its menus
  kBoot = 3,
  kTitle = 4,
  kParkingArea = 5,
  kCarStand6 = 6,  // these two show the player's car on a stand; not known by name
  kCarStand7 = 7,
  kTwoPlayer = 8,  // probably; never made in play
  kTodaysResult = 9,
  kReplayTheater = 10,
  kNetwork = 12,
};

struct State {
  std::atomic<Mode> mode{Mode::kNone};
  std::atomic<uint32_t> parking_area{0};  // 1 to 6 (--parking_area's), 0 elsewhere
  // The 3D view's color and depth surfaces (their addresses, as they're bound); 0 where the mode
  // draws none of its own.
  std::atomic<uint32_t> view_color{0}, view_depth{0};
};
inline State g_state;

// The game's, as it enters the mode `type`.
void Enter(uint32_t type);

}  // namespace game_state
