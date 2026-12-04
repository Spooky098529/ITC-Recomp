// Hashes for integer keys. MSVC's std::hash for integers and pointers is
// FNV-1a over the key's bytes (eight dependent multiplies for a 64-bit key);
// libstdc++'s returns the key unchanged. Both were slow somewhere: FNV-1a on
// every lookup on Windows (~10% of an Athlon II's main thread in the flat
// tables' probes), and libstdc++'s identity in maps whose keys differ only in
// their high bits. These cost one multiply.

#pragma once

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace base {

// The key's bits mixed (a multiply and two shifts): every bit reaches the
// low and the high ones.
inline uint64_t MixBits(uint64_t x) {
  x ^= x >> 32;
  x *= 0xD6E8FEB86659FD93ull;
  x ^= x >> 32;
  return x;
}

// For std::unordered_map and the like with integer, enum or pointer keys.
struct IntHash {
  template <typename T>
  size_t operator()(T value) const noexcept {
    if constexpr (std::is_pointer_v<T>) {
      return size_t(MixBits(uint64_t(reinterpret_cast<uintptr_t>(value))));
    } else {
      return size_t(MixBits(uint64_t(value)));
    }
  }
};

// The key itself, for tables that mix the hash themselves (a multiply and
// its high bits, like interpolation's flat tables): libstdc++'s std::hash on
// every platform.
struct IdentityHash {
  template <typename T>
  size_t operator()(T value) const noexcept {
    return size_t(value);
  }
};

}  // namespace base
