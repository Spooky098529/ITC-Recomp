// The battle's two cars as the players exchange them: the first 1,884 bytes of
// a garage car (docs/known-data.md, "garage car"), big-endian. Reads the
// player's own, checks the opponent's, and puts it where the original's
// packets 13 to 15 did. Main thread only, and only once the game's car specs
// are loaded (they are before the title screen).

#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "multiplayer/car_check.h"

namespace multiplayer {

// The car picked in the car select ([0x82816180] + 832), or nullopt with the
// reason logged: no car picked yet, or one the opponent would refuse.
std::optional<CarBytes> OwnCar();

// Why a received car can't be used, or "" when every id, index, count and
// number in it that the game loads or indexes with is in range (car_check.h).
std::string CarTrouble(const CarBytes& car);

// Checks a received car and, when it's good, puts it where the original kept
// the opponent's (0x826C6B18, 0x826C6E18, 0x826C6FF8), from which
// sub_82260468 builds it for the lobby and the race. False, with the reason
// logged and the last car left as it was, when it isn't.
bool TakeOpponentsCar(const CarBytes& car);

// Forgets it: when the opponent leaves or a session starts.
void ClearOpponentsCar();

// The last one taken, or nullptr.
const CarBytes* OpponentsCar();

// The car's model id (+12), for the listing's logo and the like.
uint32_t CarId(const CarBytes& car);

}  // namespace multiplayer
