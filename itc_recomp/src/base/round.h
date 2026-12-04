// std::lround without the C runtime's call. Windows' lroundf calls roundf,
// which calls _fd_int (~3% of the render thread under Wine with
// itc-compat.exe, which has no SSE4.1 roundss); this is a truncation and two
// compares. The same results as std::lround (halves away from zero) for
// every value in long's range.

#pragma once

#include <cstdint>

namespace base {

inline long LRound(float x) {
  // Within ±2^23 x - t is exact; above, every float is whole (x == t).
  const float t = float(int64_t(x));
  const float d = x - t;
  return long(int64_t(t) + (d >= 0.5f) - (d <= -0.5f));
}

inline long LRound(double x) {
  // Within ±2^52 x - t is exact; above, every double is whole.
  const double t = double(int64_t(x));
  const double d = x - t;
  return long(int64_t(t) + (d >= 0.5) - (d <= -0.5));
}

}  // namespace base
