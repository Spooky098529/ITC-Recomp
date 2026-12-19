// SSE instructions our hand-written vector code uses that NEON has no single
// instruction for, built from NEON with the same results (docs/archived_docs/arm-port.md).
// AArch64 only; the x86 paths use the instructions.

#pragma once

#if defined(__aarch64__)

#include <arm_neon.h>

#include <cstdint>

namespace base::neon {

// movmskps: each lane's top bit, lane 0 in bit 0.
inline int MoveMaskPs(uint32x4_t lanes) {
  const uint32x4_t bits = {1, 2, 4, 8};
  return int(vaddvq_u32(vandq_u32(vshrq_n_u32(lanes, 31), bits)));
}

// dpps a, b, kImm: each lane in kImm's high nibble multiplied (+0 for the
// others, whose products aren't made), summed as (t0 + t1) + (t2 + t3), and
// the sum put in the lanes of its low nibble (+0 in the others).
template <int kImm>
inline float32x4_t DotPs(float32x4_t a, float32x4_t b) {
  constexpr uint32_t kAll = 0xFFFFFFFFu;
  const uint32x4_t in = {(kImm & 0x10) ? kAll : 0, (kImm & 0x20) ? kAll : 0,
                         (kImm & 0x40) ? kAll : 0, (kImm & 0x80) ? kAll : 0};
  const uint32x4_t out = {(kImm & 0x1) ? kAll : 0, (kImm & 0x2) ? kAll : 0,
                          (kImm & 0x4) ? kAll : 0, (kImm & 0x8) ? kAll : 0};
  const float32x4_t t =
      vreinterpretq_f32_u32(vandq_u32(vreinterpretq_u32_f32(vmulq_f32(a, b)), in));
  const float sum = (vgetq_lane_f32(t, 0) + vgetq_lane_f32(t, 1)) +
                    (vgetq_lane_f32(t, 2) + vgetq_lane_f32(t, 3));
  return vreinterpretq_f32_u32(vandq_u32(vreinterpretq_u32_f32(vdupq_n_f32(sum)), out));
}

}  // namespace base::neon

#endif
