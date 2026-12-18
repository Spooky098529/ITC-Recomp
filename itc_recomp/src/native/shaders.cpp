#include "shaders.h"

#include "base/hash.h"

namespace native {

uint64_t MicrocodeHash(const uint8_t* ucode, uint32_t size_bytes) {
  return base::Hash64(ucode, size_bytes);
}

}  // namespace native
