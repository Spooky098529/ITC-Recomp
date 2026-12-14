#pragma once

#include <cstdint>

namespace debug {

// A NaN sort key given to the render queue (PassList::Add): its replay's
// run of equal keys then finds none and loops for good, as the original's
// does (the Athlon's freeze, 2026-12-14). Logs the first few with our
// code's call stack (offsets in the executable, for its map) and counts
// the rest.
void NanKeyAdded(uint32_t list, uint32_t chunk, uint32_t bucket, uint32_t key_bits);

}  // namespace debug
