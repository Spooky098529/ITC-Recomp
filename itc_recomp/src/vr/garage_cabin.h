// The VR renderer's garage car (--vr_garage_interior): the garage's cabin, body shell, fenders and
// engine drawn around the cockpit's model, a little deeper, so they're seen only where the cockpit's
// has nothing: behind the seats, on most cars, and through the gaps under the hood.

#pragma once

#include <array>
#include <cstdint>

#include "archive/archive.h"

namespace vr {

// The fenders and the engine's stage of the car whose cockpit is set up next
// (car_models::SceneModelBuild), as the garage's files count them.
void SetGarageParts(uint32_t fenders, uint32_t engine);
// A cockpit's files are asked for (car_models::CockpitLoadSetC): the garage's parts for its car's
// `block` too, and their textures into the cockpit's second XPR2 slot, which the game leaves empty.
void LoadGarageCabin(uint32_t cockpit, uint32_t block, uint32_t pcr, const archive::LoadCall& load);
void ReleaseGarageCabin(uint32_t cockpit);
bool GarageCabinLoading(uint32_t cockpit);
// All there: the textures and brightness set. `points`: the cockpit's interior's point block.
void FinishGarageCabin(uint32_t cockpit, uint32_t points, uint32_t provider, uint32_t texture);
// The garage's cabin to draw with an interior's point block (its model), 0 for none.
uint32_t GarageCabin(uint32_t points);
// The garage's steering wheels to draw in place of the cockpit's, 0 for
// none. At its own depth: the cockpit's isn't drawn.
uint32_t GarageWheel(uint32_t points);

// The garage's body shell, fenders and engine around a cockpit (0 for one that isn't there): their
// models, to paint as the cockpit's own, and the shape of each to draw (its windows and lamps not).
struct GaragePart {
  uint32_t model = 0, shape = 0;
};
using GarageParts = std::array<GaragePart, 3>;
GarageParts GarageBody(uint32_t cockpit);

// Whether `model` is one of the garage's, drawn deeper: its clip space's z times kDeeper (z is greater
// the nearer, so 1 centimeter a meter away).
bool IsGarageCabin(uint32_t model);
constexpr float kDeeper = 0.99f;

}  // namespace vr
