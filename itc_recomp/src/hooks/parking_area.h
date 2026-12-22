// --parking_area: the game started in one of the career's parking areas (see
// parking_area.cpp).

#pragma once

#include <cstdint>

#include "lifted/sdk.h"

namespace hooks {

// Whether --parking_area names one: the boot's movie is skipped.
bool ParkingAreaAsked();

// Main thread, the boot's movies over: the mode to go to in place of `type`
// (the title). The parking area's once its event is set up, 0 to ask again
// next tick (the data tables still load), or `type` without the flag and
// after the first time. `sp` is the caller's frame.
uint32_t ParkingAreaMode(lifted::Regs& ctx, uint32_t sp, uint32_t type);

}  // namespace hooks
