// A race car's motion and input read for a CarUpdate, and a received one's put
// into the opponent's car: car_sync.cpp's work on the game's own structs. The
// unit tests run it on real cars.

#pragma once

#include <array>
#include <cstdint>

#include "multiplayer/race/car_sync_path.h"

namespace schema {
struct VehicleData;
struct CarInputData;
}  // namespace schema

namespace multiplayer::race {

Motion ReadMotion(const schema::VehicleData* car);
// `vehicle`: its address, for the parts of the physics that still take it.
// `frame`: a stack frame of the game's, with 1 KB below it.
void Correct(uint32_t vehicle, schema::VehicleData* car, const Correction& correction,
             uint32_t frame);

// The input record in the original's byte order. Its last two bytes, which the
// game never uses, carry the gear and the nitrous: the record itself has only
// the presses that change them, and one lost would leave the car in the wrong
// gear for good.
std::array<uint8_t, 20> WriteInput(const schema::CarInputData& input,
                                   const schema::VehicleData* car);

// The opponent's input, one a car. Reset it at the round's start.
class OpponentInput {
 public:
  void Reset() { wrong_gear_ = 0; }
  // Before each frame's steps. `update`: the last received, or null to coast.
  void Apply(const net::CarUpdate* update, double stepped, schema::CarInputData& input,
             schema::VehicleData* car);

 private:
  void MatchGear(int gear, double stepped, schema::CarInputData& input, schema::VehicleData* car);
  double wrong_gear_ = 0;  // seconds
};

}  // namespace multiplayer::race
