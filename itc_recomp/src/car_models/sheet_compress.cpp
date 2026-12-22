// The vinyl sheet compressed with stb_dxt (see sheet_compress.h).

#include "car_models/sheet_compress.h"

#include <cstddef>

#define STB_DXT_STATIC
#define STB_DXT_IMPLEMENTATION
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#endif
#include <stb/stb_dxt.h>
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

namespace car_models {

void CompressSheet(const uint8_t* sheet, uint32_t sheet_pitch, uint32_t width,
                   uint32_t height, uint8_t* blocks, uint32_t block_pitch) {
  for (uint32_t y = 0; y < height; y += 4) {
    uint8_t* block = blocks + size_t(y / 4) * block_pitch;
    for (uint32_t x = 0; x < width; x += 4, block += 16) {
      alignas(4) uint8_t pixels[64];  // red, green, blue, alpha
      uint8_t* to = pixels;
      for (uint32_t row = 0; row < 4; row++) {
        const uint8_t* from = sheet + size_t(y + row) * sheet_pitch + 4 * x;
        for (uint32_t column = 0; column < 4; column++, from += 4, to += 4) {
          const uint32_t alpha = from[0];
          for (uint32_t c = 0; c < 3; c++) {
            to[c] = uint8_t((from[1 + c] * alpha + 127) / 255);
          }
          to[3] = uint8_t(alpha);
        }
      }
      stb_compress_dxt_block(block, pixels, 1, STB_DXT_HIGHQUAL);
    }
  }
}

}  // namespace car_models
