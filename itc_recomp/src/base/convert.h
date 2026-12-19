// Double conversions as x86-64's SSE2 instructions do them, on each CPU
// (docs/archived_docs/arm-port.md). x86 uses the instructions. AArch64's conversions
// (fcvtzs) saturate and give 0 for NaN where x86 gives the smallest integer
// for NaN and every value out of range, so its paths give that answer
// themselves; it rounds by the float mode first (frintx) where x86 rounds by
// MXCSR (cvtsd2si).

#pragma once

#include <cmath>
#include <cstdint>

#if defined(__aarch64__)
#include <arm_neon.h>
#else
#include <emmintrin.h>
#endif

namespace base {

// cvttsd2si, 32-bit: toward zero.
inline int32_t TruncToI32(double x) {
#if defined(__aarch64__)
  if (std::isnan(x) || x >= 0x1p31) {
    return INT32_MIN;
  }
  const int64_t wide = vcvtd_s64_f64(x);
  return wide < INT32_MIN ? INT32_MIN : int32_t(wide);
#else
  return _mm_cvttsd_si32(_mm_set_sd(x));
#endif
}

// cvttsd2si, 64-bit: toward zero.
inline int64_t TruncToI64(double x) {
#if defined(__aarch64__)
  if (std::isnan(x) || x >= 0x1p63) {
    return INT64_MIN;
  }
  return vcvtd_s64_f64(x);
#else
  return _mm_cvttsd_si64(_mm_set_sd(x));
#endif
}

// cvtsd2si, 64-bit: by the float mode's rounding.
inline int64_t RoundToI64(double x) {
#if defined(__aarch64__)
  const double rounded = vget_lane_f64(vrndx_f64(vdup_n_f64(x)), 0);
  if (std::isnan(rounded) || rounded >= 0x1p63) {
    return INT64_MIN;
  }
  return vcvtd_s64_f64(rounded);
#else
  return _mm_cvtsd_si64(_mm_set_sd(x));
#endif
}

// sqrtsd.
inline double SqrtSd(double x) {
#if defined(__aarch64__)
  return vgetq_lane_f64(vsqrtq_f64(vdupq_n_f64(x)), 0);
#else
  return _mm_cvtsd_f64(_mm_sqrt_sd(_mm_setzero_pd(), _mm_set_sd(x)));
#endif
}

}  // namespace base
