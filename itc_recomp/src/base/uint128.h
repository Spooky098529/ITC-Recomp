#pragma once

// 128-bit integers and 64-bit high products. Where the compiler has
// __int128 (every 64-bit build), these are exactly __int128's operations.
// 32-bit targets (the 32-bit Windows build, ITC_WIN_X86) have none, so
// there base::u128 is a small struct with the operators its users need:
// + and * (low 128 bits), shifts, &, |, comparisons and conversion to a
// narrower integer by truncation.

#include <cstdint>

namespace base {

#if defined(__SIZEOF_INT128__)

using u128 = unsigned __int128;

// The high 64 bits of a * b, unsigned (mulhdu) and signed (mulhd).
inline uint64_t MulHighU64(uint64_t a, uint64_t b) {
  return uint64_t((unsigned __int128)a * (unsigned __int128)b >> 64);
}
inline int64_t MulHighS64(int64_t a, int64_t b) {
  return int64_t((__int128)a * (__int128)b >> 64);
}

#else

inline uint64_t MulHighU64(uint64_t a, uint64_t b) {
  const uint64_t a_lo = uint32_t(a), a_hi = a >> 32, b_lo = uint32_t(b), b_hi = b >> 32;
  const uint64_t lo_lo = a_lo * b_lo, hi_lo = a_hi * b_lo, lo_hi = a_lo * b_hi,
                 hi_hi = a_hi * b_hi;
  const uint64_t cross = (lo_lo >> 32) + uint32_t(hi_lo) + lo_hi;
  return hi_hi + (hi_lo >> 32) + (cross >> 32);
}
inline int64_t MulHighS64(int64_t a, int64_t b) {
  // The unsigned product, less b for a negative a and a for a negative b.
  uint64_t high = MulHighU64(uint64_t(a), uint64_t(b));
  high -= a < 0 ? uint64_t(b) : 0;
  high -= b < 0 ? uint64_t(a) : 0;
  return int64_t(high);
}

struct u128 {
  uint64_t lo = 0, hi = 0;

  constexpr u128() = default;
  constexpr u128(uint64_t value) : lo(value) {}
  constexpr u128(uint64_t high, uint64_t low) : lo(low), hi(high) {}

  template <typename T>
  constexpr explicit operator T() const {
    return T(lo);
  }

  friend constexpr u128 operator+(u128 a, u128 b) {
    const uint64_t lo = a.lo + b.lo;
    return {a.hi + b.hi + (lo < a.lo), lo};
  }
  friend constexpr u128 operator-(u128 a, u128 b) {
    return {a.hi - b.hi - (a.lo < b.lo), a.lo - b.lo};
  }
  friend inline u128 operator*(u128 a, u128 b) {
    return {MulHighU64(a.lo, b.lo) + a.hi * b.lo + a.lo * b.hi, a.lo * b.lo};
  }
  friend constexpr u128 operator<<(u128 a, unsigned n) {
    if (n == 0) return a;
    if (n >= 128) return {};
    if (n >= 64) return {a.lo << (n - 64), 0};
    return {a.hi << n | a.lo >> (64 - n), a.lo << n};
  }
  friend constexpr u128 operator>>(u128 a, unsigned n) {
    if (n == 0) return a;
    if (n >= 128) return {};
    if (n >= 64) return {0, a.hi >> (n - 64)};
    return {a.hi >> n, a.lo >> n | a.hi << (64 - n)};
  }
  friend constexpr u128 operator&(u128 a, u128 b) { return {a.hi & b.hi, a.lo & b.lo}; }
  friend constexpr u128 operator|(u128 a, u128 b) { return {a.hi | b.hi, a.lo | b.lo}; }
  friend constexpr bool operator==(u128 a, u128 b) { return a.hi == b.hi && a.lo == b.lo; }

  u128& operator<<=(unsigned n) { return *this = *this << n; }
  u128& operator>>=(unsigned n) { return *this = *this >> n; }
  u128& operator&=(u128 b) { return *this = *this & b; }
  u128& operator|=(u128 b) { return *this = *this | b; }
};

#endif

}  // namespace base
