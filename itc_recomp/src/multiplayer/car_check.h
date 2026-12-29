// The check of a car received from the other player (car_data.h): every id,
// index, count and number the game loads or indexes with, which it does
// without checks of its own. Plain C++ over the bytes, with no game data, so
// the unit tests can run it (unit_tests/test_car_check.cpp).

#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "multiplayer/net/messages.h"

namespace multiplayer {

using CarBytes = std::array<uint8_t, net::kCarBytes>;

// The sizes that come from the game's tables.
struct CarLimits {
  uint32_t cars = 0;    // car specs (72); ids from 0
  uint32_t wheels = 0;  // aftermarket wheels (178); numbers from 1, 0 stock
};

// The first thing wrong with the car, or "".
std::string CarTrouble(const CarBytes& car, const CarLimits& limits);

}  // namespace multiplayer
