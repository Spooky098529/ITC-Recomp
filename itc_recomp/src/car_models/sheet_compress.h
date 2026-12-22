// The vinyl sheet compressed to DXT5 with stb_dxt, in place of the game's
// XGCompressSurface (src/texture_compression/), whose encoder is many times
// slower (docs/functions/texture-compression.md).

#pragma once

#include <cstdint>

namespace car_models {

// `sheet`: `width` x `height` pixels (multiples of 4) of A, R, G, B bytes,
// `sheet_pitch` bytes a row. `blocks`: DXT5 blocks, `block_pitch` bytes a row
// of them, in the GPU's byte order (kVinylFormat isn't byte-swapped). The
// colors are multiplied by their alpha first, as the game's were (its flag 1).
void CompressSheet(const uint8_t* sheet, uint32_t sheet_pitch, uint32_t width,
                   uint32_t height, uint8_t* blocks, uint32_t block_pitch);

}  // namespace car_models
