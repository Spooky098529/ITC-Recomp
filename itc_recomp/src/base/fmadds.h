// The PowerPC's single-precision fused multiply-adds as the translated code
// computes them: a x b + c rounded to a double (std::fma), then to a float.
// Only Windows' build for older CPUs (itc-compat, ITC_COMPAT_CPU) takes the
// fast path below; every other build is std::fma, as before. When a and b are floats (as nearly always: single-precision operands), a x b
// is exact in a double, so a * b + c rounds to the same double as std::fma in
// any rounding mode: done that way. CPUs without an FMA instruction (AMD's
// K10, an Athlon II, 2026-11-29) run std::fma in software, dozens of cycles
// each, and the translated code has ~1,200 of them (physics, cameras, the
// reverb's per-sample loops). Checked bit for bit against std::fma's on 30
// million random and special values. The lifter writes the game's
// `double(float(std::fma(...)))` as Fmadds and `double(float(-std::fma(...)))`
// as FmaddsNegated (tools/lift.py, own_spelling).

#pragma once

#include <cmath>

namespace base {

inline double Fmadds(double a, double b, double c) {
#if defined(ITC_COMPAT_CPU)
#pragma clang fp contract(off)
  if (double(float(a)) == a && double(float(b)) == b) [[likely]] {
    return double(float(a * b + c));
  }
#endif
  return double(float(std::fma(a, b, c)));
}

// fnmadds and fnmsubs: the sum negated before the rounding to a float.
inline double FmaddsNegated(double a, double b, double c) {
#if defined(ITC_COMPAT_CPU)
#pragma clang fp contract(off)
  if (double(float(a)) == a && double(float(b)) == b) [[likely]] {
    return double(float(-(a * b + c)));
  }
#endif
  return double(float(-std::fma(a, b, c)));
}

}  // namespace base
