// The game's shader objects' microcode, known by its hash (XXH3-64 of the
// raw big-endian words): the draws pick their programs by the hashes of the
// game's shaders (docs/archived_docs/shaders.md).

#pragma once

#include <cstdint>

namespace native {

// A shader's microcode (as in guest memory) hashed.
uint64_t MicrocodeHash(const uint8_t* ucode, uint32_t size_bytes);

}  // namespace native
