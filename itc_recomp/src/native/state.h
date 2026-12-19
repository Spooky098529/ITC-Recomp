// The physical memory's addresses (the draw's state is the renderer's own,
// render/state.h).

#pragma once

#include <cstdint>
#include <vector>
#include "guest.h"

namespace native {

// The GPU's physical address for a guest address, as the graphics library
// converts it (IM_LOAD, SetTexture, SetStreamSource).
inline uint32_t GpuPhysicalAddress(uint32_t address) {
  return (address & 0x1FFFFFFFu) + (((address >> 20) + 0x200u) & 0x1000u);
}

// The physical memory: 512 MB of host memory of its own (memory::g_physical,
// E5 step 7).
constexpr uint32_t kPhysicalMemorySize = 0x20000000u;

inline uint8_t* PhysicalHostAddress(uint32_t physical) {
  return memory::g_physical + physical;
}

}  // namespace native
