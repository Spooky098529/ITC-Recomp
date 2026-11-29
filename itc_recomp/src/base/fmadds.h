// The PowerPC's fused multiply-adds as the translated code computes them.
//
// Fma: a x b + c rounded once to a double, exactly as std::fma, without the
// C runtime's software fma where it can be avoided (base/fma.cpp): the FMA
// instruction on CPUs that have it, else an exact emulation
// (base/fma_emulated.h), both taken only while rounding to nearest and for
// operands in a range where nothing overflows, underflows or is denormal;
// anything else is std::fma. Windows' builds don't target FMA, so std::fma
// was the C runtime's software one on every CPU (2026-11-29: ~9% of the
// main thread of itc-compat.exe under Wine on a CPU with FMA). The lifter
// writes the game's std::fma as base::Fma (tools/lift.py, own_spelling).
//
// Fmadds: the single-precision ones, a x b + c rounded to a double, then to
// a float. When a and b are floats (as nearly always: single-precision
// operands), a x b is exact in a double, so a * b + c rounds to the same
// double as std::fma in any rounding mode: done that way, in every build
// (first only in itc-compat, the build for CPUs without SSSE3; faster
// everywhere, as a call to std::fma or the C runtime's software fma). Checked
// bit for bit against std::fma's on 30 million random and special values.
// The lifter writes the game's `double(float(std::fma(...)))` as Fmadds and
// `double(float(-std::fma(...)))` as FmaddsNegated.

#pragma once

#include <cmath>

namespace base {

double Fma(double a, double b, double c);
// The float one (std::fma's float overload, rounded once to a float).
float Fma(float a, float b, float c);

inline double Fmadds(double a, double b, double c) {
#pragma clang fp contract(off)
  if (double(float(a)) == a && double(float(b)) == b) [[likely]] {
    return double(float(a * b + c));
  }
  return double(float(Fma(a, b, c)));
}

// fnmadds and fnmsubs: the sum negated before the rounding to a float.
inline double FmaddsNegated(double a, double b, double c) {
#pragma clang fp contract(off)
  if (double(float(a)) == a && double(float(b)) == b) [[likely]] {
    return double(float(-(a * b + c)));
  }
  return double(float(-Fma(a, b, c)));
}

}  // namespace base
