// The game's render queue's entries, forwarding to draws::DrawOrder
// (src/hooks/draw_order.cpp).

#pragma once

#include <cstdint>

namespace hooks {

// RenderQueue::Add (sub_8258EDC8, the queue's slot 4) as the game's callers
// see it: r3 = the queue, r4 = the chunk, r5 = the bucket, f1 = the key.
// Returns the r3 the original left: the queue for a chunk of 0, else 1 when
// placed (a bucket below 1,024) and 0 when not. f1 is left as given.
uint64_t DrawOrderAdd(uint32_t queue, uint32_t chunk, uint32_t bucket, double key);

}  // namespace hooks
