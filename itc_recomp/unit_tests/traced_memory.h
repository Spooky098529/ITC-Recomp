// The 32-bit loads and stores of the lifted functions extract_lifted.py
// copies: the game's own, each followed by a call a test can set. A test of
// two threads' code runs one side's in it, so it lands between any two of the
// other's accesses, the same way every time.

#pragma once

#include "guest.h"

#include <cstdint>
#include <functional>

namespace unit_tests {

inline std::function<void()> g_after_access;  // empty: nothing

inline void AfterAccess() {
  if (g_after_access) {
    g_after_access();
  }
}

}  // namespace unit_tests

namespace guest {

inline uint32_t TracedLoadU32(uint32_t address) {
  const uint32_t value = LoadU32(address);
  unit_tests::AfterAccess();
  return value;
}

inline void TracedStoreU32(uint32_t address, uint32_t value) {
  StoreU32(address, value);
  unit_tests::AfterAccess();
}

}  // namespace guest
