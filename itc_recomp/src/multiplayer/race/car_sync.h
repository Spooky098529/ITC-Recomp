// The two cars of an online race kept together (docs/networking.md, "The
// race"), in place of the original's sub_821743A8: the own car sent
// kUpdatesPerSecond times a second, the opponent's predicted to now
// (car_sync_path.h). Each game decides the hits and the SP of its own car
// alone. Called by race_world::Tick and SimSteps; nothing outside an online
// race. Main thread only.

#pragma once

#include <cstdint>

namespace multiplayer::race {

// Once a game tick, before its steps. `two_cars`: the race world's word that
// says it's a battle over the network.
void CarSyncTick(bool two_cars);

// Around a frame's simulation steps, `seconds` in all (0: none taken).
// `frame`: a stack frame of the game's.
void CarSyncBeforeSteps(double seconds);
void CarSyncAfterStep();  // each of them
void CarSyncAfterSteps(double seconds, uint32_t frame);

// Whether the car with these flags (Vehicle's car_flags) is the opponent's in
// an online race: its owner's updates set its SP, never our own reckoning.
bool OwnerSetsSp(uint32_t car_flags);

}  // namespace multiplayer::race
