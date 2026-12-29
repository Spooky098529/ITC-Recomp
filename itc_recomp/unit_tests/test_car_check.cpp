// The check of a car received from the other player
// (src/multiplayer/car_check.cpp): good cars pass, and one bad id, index or
// number anywhere refuses the car.

#include "unit_tests/framework.h"

#include "multiplayer/car_check.h"

#include <cstdint>
#include <cstring>
#include <format>
#include <limits>
#include <random>
#include <string>
#include <vector>

namespace unit_tests {
namespace {

using multiplayer::CarBytes;
using multiplayer::CarLimits;
using multiplayer::CarTrouble;

constexpr CarLimits kLimits = {.cars = 72, .wheels = 178};

void SetWord(CarBytes& car, uint32_t at, uint32_t value) {
  for (uint32_t i = 0; i < 4; i++) {
    car[at + i] = uint8_t(value >> (24 - 8 * i));
  }
}
void SetHalf(CarBytes& car, uint32_t at, uint16_t value) {
  car[at] = uint8_t(value >> 8);
  car[at + 1] = uint8_t(value);
}
void SetFloat(CarBytes& car, uint32_t at, float value) {
  uint32_t bits;
  std::memcpy(&bits, &value, 4);
  SetWord(car, at, bits);
}

// A stock car as Car::Clear and Car::SetModel leave it.
CarBytes StockCar(uint32_t id = 4) {
  CarBytes car{};
  SetHalf(car, 4, 0xFFFF);
  SetWord(car, 12, id);
  SetFloat(car, 36, 4.08f);
  constexpr float kGears[8] = {2.91f, 1.94f, 1.43f, 1.1f, 0.87f, 0.69f, 0, 0};
  for (uint32_t i = 0; i < 8; i++) {
    SetFloat(car, 40 + 4 * i, kGears[i]);
  }
  constexpr uint8_t kSettings[6] = {0, 2, 0, 0, 3, 9};
  std::memcpy(&car[72], kSettings, 6);
  car[93] = 50;
  for (uint32_t i = 0; i < 46; i++) {
    SetFloat(car, 96 + 32 * i, 1);
    SetFloat(car, 100 + 32 * i, 1);
    SetWord(car, 96 + 32 * i + 24, 0xFFFFFFFF);
  }
  constexpr uint8_t kPlate[11] = {13, 3, 3, 0, 10, 9, 9, 9, 2, 2, 2};
  std::memcpy(&car[1569], kPlate, 11);
  SetWord(car, 1816, 3);
  for (uint32_t i = 0; i < 5; i++) {
    SetWord(car, 1824 + 12 * i, 1);
  }
  return car;
}

void Passes(const CarBytes& car, const std::string& what) {
  const std::string trouble = CarTrouble(car, kLimits);
  CHECK(trouble.empty(), what + ": " + trouble);
}
void Refused(const CarBytes& car, const std::string& what) {
  CHECK(!CarTrouble(car, kLimits).empty(), what);
}

struct Field {
  uint32_t at;
  int32_t min, max;
};

}  // namespace

TEST(car_check_good_cars) {
  for (uint32_t id = 0; id < 72; id++) {
    Passes(StockCar(id), std::format("stock car {}", id));
  }
}

TEST(car_check_words) {
  constexpr Field kFields[] = {
      {12, 0, 71},   {1648, 0, 3},  {1656, 0, 9},   {1664, 0, 6},  {1668, 0, 4},  {1676, 0, 6},
      {1692, 0, 6},  {1700, 0, 2},  {1704, 0, 3},   {1708, 0, 6},  {1712, 0, 3},  {1716, 0, 4},
      {1720, 0, 3},  {1724, 0, 4},  {1728, 0, 178}, {1732, 0, 4},  {1736, 0, 178}, {1740, 0, 4},
      {1744, 0, 12}, {1748, 0, 12}, {1752, 0, 12},  {1756, -1, 12}, {1760, 0, 7}, {1764, 0, 2},
      {1768, 0, 11}, {1772, 0, 3},  {1776, 0, 3},   {1780, 0, 5},  {1784, 0, 2},  {1792, 0, 1},
      {1796, 0, 5},  {1800, 0, 4},  {1804, 0, 3},   {1808, 0, 3},  {1812, 0, 5},  {1816, 0, 3},
      {1820, 0, 5},  {1588, 0, 11}, {1592, 0, 7},   {1628, 0, 11}, {120, -1, 25}, {216, -1, 193},
      {312, -1, 198}, {1560, -1, 198}, {124, 0, 1}, {1832, 0, 4},  {1880, 0, 4},
  };
  for (const Field& field : kFields) {
    CarBytes car = StockCar();
    for (const int32_t good : {field.min, field.max}) {
      SetWord(car, field.at, uint32_t(good));
      Passes(car, std::format("+{} = {}", field.at, good));
    }
    for (const int32_t bad : {field.min - 1, field.max + 1, INT32_MIN, INT32_MAX}) {
      SetWord(car, field.at, uint32_t(bad));
      Refused(car, std::format("+{} = {}", field.at, bad));
    }
  }
}

TEST(car_check_halves_and_bytes) {
  constexpr Field kHalves[] = {{0, -2, 12}, {2, -2, 12}, {4, -2, 12}, {6, 0, 1}, {8, 0, 360}};
  for (const Field& field : kHalves) {
    CarBytes car = StockCar();
    for (const int32_t good : {field.min, field.max}) {
      SetHalf(car, field.at, uint16_t(good));
      Passes(car, std::format("+{} = {}", field.at, good));
    }
    for (const int32_t bad : {field.min - 1, field.max + 1, -32768, 32767}) {
      SetHalf(car, field.at, uint16_t(bad));
      Refused(car, std::format("+{} = {}", field.at, bad));
    }
  }
  constexpr Field kBytes[] = {{72, -10, 10}, {92, -10, 10},  {93, 0, 100},
                              {1568, 0, 2},  {1569, 0, 68},  {1570, 0, 9},
                              {1573, 0, 37}, {1579, 0, 37}};
  for (const Field& field : kBytes) {
    CarBytes car = StockCar();
    for (const int32_t good : {field.min, field.max}) {
      car[field.at] = uint8_t(good);
      Passes(car, std::format("+{} = {}", field.at, good));
    }
    for (const int32_t bad : {field.min - 1, field.max + 1, -128, 127}) {
      car[field.at] = uint8_t(bad);
      Refused(car, std::format("+{} = {}", field.at, bad));
    }
  }
}

TEST(car_check_floats) {
  std::vector<uint32_t> at;
  for (uint32_t i = 36; i < 72; i += 4) at.push_back(i);
  for (uint32_t i = 0; i < 46; i++) {
    for (uint32_t k = 0; k < 20; k += 4) at.push_back(96 + 32 * i + k);
  }
  for (uint32_t i = 0; i < 3; i++) {
    for (uint32_t k = 8; k < 20; k += 4) at.push_back(1588 + 20 * i + k);
  }
  constexpr float kInfinity = std::numeric_limits<float>::infinity();
  for (const uint32_t offset : at) {
    for (const float bad : {kInfinity, -kInfinity, std::numeric_limits<float>::quiet_NaN(), 1e30f,
                            -1e30f}) {
      CarBytes car = StockCar();
      SetFloat(car, offset, bad);
      Refused(car, std::format("+{} = {}", offset, bad));
    }
  }
  CarBytes car = StockCar();
  SetFloat(car, 36, 0);
  Refused(car, "a final drive of 0");
  car = StockCar();
  SetFloat(car, 96, 0);
  Passes(car, "no decal, of no size");
  SetWord(car, 120, 0);
  Refused(car, "a decal of no size");
}

TEST(car_check_combinations) {
  // Aero kits only on the cars the kit table has.
  CarBytes car = StockCar(22);
  SetWord(car, 1784, 1);
  Passes(car, "a kit on car 22");
  SetWord(car, 12, 23);
  Refused(car, "a kit on car 23");
  // A gauge with a kind needs a maker.
  car = StockCar();
  SetWord(car, 1824, 0);
  Passes(car, "no gauge");
  SetWord(car, 1832, 1);
  Refused(car, "a gauge with no maker");
  car = StockCar();
  car[1570] = 38;
  Passes(car, "a blank plate digit");
  // Nothing loaded: every car refused.
  CHECK(!CarTrouble(StockCar(), {}).empty(), "no specs");
}

TEST(car_check_noise) {
  // Random bytes never pass, and never read outside the car (ASan builds).
  std::mt19937 random(1);
  for (int i = 0; i < 2000; i++) {
    CarBytes car;
    for (uint8_t& byte : car) byte = uint8_t(random());
    Refused(car, "noise");
  }
}

}  // namespace unit_tests
