// See car_data.h.

#include "multiplayer/car_data.h"

#include <algorithm>

#include "base/log.h"
#include "car_specs/car_specs.h"
#include "guest.h"
#include "schema/car_specs.h"

namespace multiplayer {

namespace {

constexpr uint32_t kCarSelectData = 0x82816180;  // -> screen 1's data; 0 outside the mode
constexpr uint32_t kPickedCar = 832;             // in it, a 1,968-byte garage car

// The original's packets 13 to 15 as received, and the car's bytes in them
// (docs/networking/menu-and-lobby.md, "The car on the wire").
constexpr uint32_t kPacket13 = 0x826C6B18;
constexpr uint32_t kPacket14 = 0x826C6E18;
constexpr uint32_t kPacket15 = 0x826C6FF8;
struct Piece {
  uint32_t to;
  uint16_t from, bytes;
};
constexpr Piece kPieces[] = {
    {kPacket13 + 0, 0, 6},        {kPacket13 + 6, 8, 4},        {kPacket13 + 12, 12, 276},
    {kPacket13 + 288, 1568, 316}, {kPacket13 + 604, 288, 160},  {kPacket14, 448, 480},
    {kPacket15, 928, 640},
};
// All of the car but the paint kind (+6), which the original left out, so
// OpponentsCar() is the better source for whoever builds the car.
static_assert([] {
  uint32_t sum = 0;
  for (const Piece& piece : kPieces) sum += piece.bytes;
  return sum == net::kCarBytes - 2;
}());

std::optional<CarBytes> opponents_car;

}  // namespace

std::string CarTrouble(const CarBytes& car) {
  if (car_specs::Exists() == 0) {
    return "the car specs aren't loaded";
  }
  const auto params = schema::CarSpecsGlobals::params();
  return CarTrouble(car, {.cars = params.spec_count(), .wheels = params.wheel_count()});
}

std::optional<CarBytes> OwnCar() {
  const uint32_t data = guest::LoadU32(kCarSelectData);
  if (data == 0) {
    ITC_LOG_WARN("multiplayer: no car picked: the car select isn't there");
    return std::nullopt;
  }
  CarBytes car;
  std::copy_n(guest::Pointer(data + kPickedCar), car.size(), car.begin());
  if (const std::string trouble = CarTrouble(car); !trouble.empty()) {
    ITC_LOG_WARN("multiplayer: the picked car can't be used: {}", trouble);
    return std::nullopt;
  }
  return car;
}

bool TakeOpponentsCar(const CarBytes& car) {
  if (const std::string trouble = CarTrouble(car); !trouble.empty()) {
    ITC_LOG_WARN("multiplayer: the opponent's car refused: {}", trouble);
    return false;
  }
  for (const Piece& piece : kPieces) {
    std::copy_n(car.begin() + piece.from, piece.bytes, guest::Pointer(piece.to));
  }
  opponents_car = car;
  ITC_LOG_INFO("multiplayer: the opponent's car is here, id {}", CarId(car));
  return true;
}

void ClearOpponentsCar() { opponents_car.reset(); }

const CarBytes* OpponentsCar() { return opponents_car ? &*opponents_car : nullptr; }

uint32_t CarId(const CarBytes& car) {
  return uint32_t(car[12]) << 24 | uint32_t(car[13]) << 16 | uint32_t(car[14]) << 8 | car[15];
}

}  // namespace multiplayer
