// The PowerPC's fused multiply-adds as the translated code computes them.
//
// Fma: a x b + c rounded once to a double, exactly as std::fma, without the
// C runtime's software fma where it can be avoided: the FMA instruction,
// inline, on CPUs that have it; else (base/fma.cpp) an exact emulation
// (base/fma_emulated.h), taken only while rounding to nearest and for
// operands in a range where nothing overflows, underflows or is denormal,
// and std::fma for anything else. Windows' builds don't target FMA, so std::fma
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

#include "base/float_mode.h"
#include "base/fma_emulated.h"

namespace base {

namespace fma_detail {
// The CPU has the FMA instruction and the OS saves its state (CPUID and
// XGETBV, read once at start-up; false until then, which only means the
// checked path).
extern const bool g_has_fma;
// Only CPUs without FMA come here, and AArch64 never does. Inline, with the
// emulation (2026-12-13): where the game does several fmas in a row with an
// operand in common (the C runtime's polynomials), the compiler splits that
// operand, checks its range and reads the rounding mode once, and overlaps
// independent chains; as a call, each fma redid all of it.
[[gnu::always_inline]] inline double Checked(double a, double b, double c) {
#pragma clang fp contract(off)
  // a and b floats widened to doubles (as the game's operands often are):
  // a x b is exact in a double, so a * b + c rounds once, std::fma's double
  // in any rounding mode (as Fmadds).
  if (double(float(a)) == a && double(float(b)) == b) [[likely]] {
    return a * b + c;
  }
  // Rounding to nearest (the float mode's rounding bits clear, as FloatMode keeps it
  // known without reading it), and each operand zero or
  // in the emulation's range: no denormal anywhere, so flushing changes
  // nothing and both ways give std::fma's double.
  if (FloatMode::RoundsToNearest()) [[likely]] {
    if (a == 0.0 || b == 0.0) {
      return a * b + c;  // the product exact (a signed zero)
    }
    if (InRange(a) && InRange(b)) [[likely]] {
      if (c == 0.0) {
        return a * b;  // a nonzero product's rounding, ± 0 added
      }
      if (InRange(c)) [[likely]] {
        return Emulated(a, b, c);
      }
    }
  }
  return std::fma(a, b, c);
}
}  // namespace fma_detail

// On CPUs with FMA, the instruction itself, inline: it rounds once in every
// rounding mode, as std::fma. The builds target x86-64-v2 (no FMA), so the
// compiler won't emit it in their code: written as inline assembly, taken
// only when the CPU has it (2026-12-13: before, every call went through
// base/fma.cpp's checks and then a second function holding the
// instruction, about 35 instructions a call).
[[gnu::always_inline]] inline double Fma(double a, double b, double c) {
#if defined(__aarch64__)
  return __builtin_fma(a, b, c);  // AArch64 always has fmadd
#else
  if (fma_detail::g_has_fma) [[likely]] {
    __asm__("vfmadd231sd %2, %1, %0" : "+x"(c) : "x"(a), "x"(b));
    return c;
  }
  return fma_detail::Checked(a, b, c);
#endif
}

// The float one (std::fma's float overload, rounded once to a float).
float Fma(float a, float b, float c);

[[gnu::always_inline]] inline double Fmadds(double a, double b, double c) {
#pragma clang fp contract(off)
  if (double(float(a)) == a && double(float(b)) == b) [[likely]] {
    return double(float(a * b + c));
  }
  return double(float(Fma(a, b, c)));
}

// fnmadds and fnmsubs: the sum negated before the rounding to a float.
[[gnu::always_inline]] inline double FmaddsNegated(double a, double b, double c) {
#pragma clang fp contract(off)
  if (double(float(a)) == a && double(float(b)) == b) [[likely]] {
    return double(float(-(a * b + c)));
  }
  return double(float(-Fma(a, b, c)));
}

}  // namespace base
