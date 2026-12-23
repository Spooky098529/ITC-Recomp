// The VR renderer's cabin (--vr_garage_interior): the garage's drawn around the cockpit's, a little
// deeper, so it's seen only where the cockpit's has nothing: behind the seats, on most cars.

#pragma once

#include <cstdint>

#include "archive/archive.h"

namespace vr {

// A cockpit's files are asked for (car_models::CockpitLoadSetC): the garage's cabin for its car's
// `block` too, and its textures into the cockpit's second XPR2 slot, which the game leaves empty.
void LoadGarageCabin(uint32_t cockpit, uint32_t block, uint32_t pcr, const archive::LoadCall& load);
void ReleaseGarageCabin(uint32_t cockpit);
bool GarageCabinLoading(uint32_t cockpit);
// All there: its textures and brightness set. `points`: the cockpit's interior's point block.
void FinishGarageCabin(uint32_t cockpit, uint32_t points, uint32_t provider, uint32_t texture);
// The garage's cabin to draw with an interior's point block (its model), 0 for none.
uint32_t GarageCabin(uint32_t points);

// Whether `model` is a garage's cabin, drawn deeper: its clip space's z times kDeeper (z is greater
// the nearer, so 1 centimeter a meter away).
bool IsGarageCabin(uint32_t model);
constexpr float kDeeper = 0.99f;

}  // namespace vr
