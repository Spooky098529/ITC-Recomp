// The VR renderer's cabin, spliced (--vr_garage_interior): the cockpit's in front, with its lit console
// and working dials, the garage's behind. Both models' cabin is one shape, so each is cut where they
// meet as our renderer makes its mesh (CutTriangles).

#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "archive/archive.h"

namespace vr {

// A cockpit's files are asked for (car_models::CockpitLoadSetC): the garage's cabin for its car's
// `block` too, and its textures into the cockpit's second XPR2 slot, which the game leaves empty.
void LoadGarageCabin(uint32_t cockpit, uint32_t block, uint32_t pcr, const archive::LoadCall& load);
void ReleaseGarageCabin(uint32_t cockpit);
bool GarageCabinLoading(uint32_t cockpit);
// All there: its textures set, and the two cabins cut. `points`: the cockpit's interior's point block,
// `front` its cabin's model.
void FinishGarageCabin(uint32_t cockpit, uint32_t points, uint32_t front, uint32_t provider,
                       uint32_t texture);
// The garage's cabin to draw with an interior's point block (its model), 0 for none.
uint32_t GarageCabin(uint32_t points);

// The triangles of `model` on its side of the cut, the others taken out: `vertices` of `stride` bytes,
// each starting with its position (three floats). Whether it's a cut one.
bool IsCut(uint32_t model);
void CutTriangles(uint32_t model, const uint8_t* vertices, uint32_t stride,
                  std::vector<uint32_t>& triangles);

}  // namespace vr
