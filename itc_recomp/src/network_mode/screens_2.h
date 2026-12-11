// The type12-2 unit's hand ports (docs/multiplayer.md, "The netcode made native"):
// the type 12 mode's screens 6, 7 and 9's pages, steps and draws
// (docs/functions/network-mode.md), plain C++ over the original's stack
// pointer `sp` and r13 (for the guest calls it makes), each registered at its
// address in screens_2.cpp.

#pragma once

#include <cstdint>

namespace network_mode::screens2 {

// The stack pointer and r13 a port was entered with, for its guest calls.
struct Cx {
  uint32_t sp;
  uint64_t r13;
};

}  // namespace network_mode::screens2
