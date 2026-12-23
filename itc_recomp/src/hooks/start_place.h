// --parking_area, --garage, --car_stand and --attract_race: the game started in one of the career's parking
// areas, in its garage or another menu with a car, or in an attract race (see start_place.cpp).

#pragma once

#include <cstdint>

#include "lifted/sdk.h"

namespace hooks {

// Whether a flag names a place: the boot's movie is skipped.
bool StartPlaceAsked();

// Main thread, the boot's movies over: the mode to go to in place of `type`
// (the title). The place's once the new game is ready for it, 0 to ask again
// next tick (the data tables still load), or `type` without the flags and
// after the first time. `sp` is the caller's frame.
uint32_t StartPlaceMode(lifted::Regs& ctx, uint32_t sp, uint32_t type);

}  // namespace hooks
