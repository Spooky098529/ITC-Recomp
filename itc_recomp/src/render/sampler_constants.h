// The image's constants the sampler states are worked out with (the
// graphics library's, read from the game's image; not the device object).
// Their readers: render/state.cpp (the stages' fetch words) and
// native/scene_draws.cpp (the samplers' anisotropy).

#pragma once

#include <cstdint>

#include "guest.h"

namespace render::sampler_constants {

// MaxAnisotropy -> the filter's bits: 0, 0, 2, 2, 3, 3, 3, 4, 4, 4, 4, 4, 4,
// 5, 5, 5, 5 (17 words at 0x82013628).
inline uint32_t AnisotropyFilter(uint32_t max_anisotropy) {
  return guest::LoadU32(0x82013628u + 4 * max_anisotropy);
}

// MipMapLodBias to the GPU's fixed point (0x820029CC).
inline float MipMapLodBiasScale() { return guest::LoadFloat(0x820029CCu); }

// AnisotropyBias to the GPU's fixed point (0x82000F18).
inline float AnisotropyBiasScale() { return guest::LoadFloat(0x82000F18u); }

}  // namespace render::sampler_constants
