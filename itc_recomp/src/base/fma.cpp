#include "base/fmadds.h"

#include "base/fma_emulated.h"
#include "base/float_mode.h"

#include <cstdint>
#if defined(__aarch64__)
// AArch64 always has fused multiply-add (fmadd).
#elif defined(_MSC_VER)
#include <immintrin.h>
#include <intrin.h>
#else
#include <immintrin.h>
#include <cpuid.h>
#endif

namespace base {
namespace {

// The FMA instruction is usable: the CPU has it (CPUID 1, ECX bit 12) and
// the OS saves the AVX state it runs in (OSXSAVE, AVX, XCR0's SSE and AVX
// bits).
bool HasFma() {
#if defined(__aarch64__)
  return true;
#else
  uint32_t ecx;
#if defined(_MSC_VER)
  int info[4];
  __cpuid(info, 1);
  ecx = uint32_t(info[2]);
#else
  uint32_t eax, ebx, edx;
  if (!__get_cpuid(1, &eax, &ebx, &ecx, &edx)) {
    return false;
  }
#endif
  constexpr uint32_t kFma = 1u << 12, kOsxsave = 1u << 27, kAvx = 1u << 28;
  if ((ecx & (kFma | kOsxsave | kAvx)) != (kFma | kOsxsave | kAvx)) {
    return false;
  }
  uint32_t lo, hi;
  __asm__ volatile("xgetbv" : "=a"(lo), "=d"(hi) : "c"(0));
  return (lo & 6) == 6;
#endif
}

}  // namespace

namespace fma_detail {

extern const bool g_has_fma = HasFma();

// Only CPUs without FMA come here (base::Fma takes the instruction inline
// otherwise), and AArch64 never does.
double Checked(double a, double b, double c) {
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

float Fma(float a, float b, float c) {
#pragma clang fp contract(off)
  if (FloatMode::RoundsToNearest()) [[likely]] {
    if (std::isfinite(a) && std::isfinite(b) && std::isfinite(c)) [[likely]] {
      const double s = fma_detail::FloatSumToOdd(a, b, c);
      // A normal float's range (or zero): no denormal result to flush or
      // round in a smaller precision, no overflow.
      if (s == 0.0 || (std::fabs(s) >= 0x1p-126 && std::fabs(s) < 0x1p127)) [[likely]] {
        return float(s);
      }
    }
  }
  return std::fma(a, b, c);
}

}  // namespace base
