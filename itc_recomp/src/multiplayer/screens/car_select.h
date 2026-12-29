// The type 12 mode's car select (its screen 1): the parts of it that decide
// which car is raced and where the player goes next, natively in place of
// sub_82272B80 and sub_822726C8 (docs/networking/car-select-and-results.md,
// 2.3). Its lists, pages and movies stay lifted. The car is read back through
// car_data.h's OwnCar. Entries: car_select_entries.cpp.

#pragma once

#include <cstdint>

#include "network_mode/network_mode.h"

namespace multiplayer::car_select {

// Page 3: the chosen car (a stock one of the save's unlocked, or the garage's
// own) into the screen's data at +832, then the screen's movies unload.
void Commit(uint32_t dispatcher, uint32_t sp, const network_mode::Calls& calls);

// Once they have: on to the lobby (with a session), the battle's menu, the
// time attack menu or back to the mode select.
void Unloaded(uint32_t machine, uint32_t dispatcher);

}  // namespace multiplayer::car_select
