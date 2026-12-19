// Windows' build for older CPUs (itc-compat, ITC_COMPAT_CPU; docs/archived_docs/windows.md
// "Older CPUs"): SSE4.1 operations whose simde fallback doesn't give the
// native instruction's result, done with SSE2 the instruction's way. Force-
// included in that build only (CMakeLists.txt); other builds have SSE4.1.
//
// dpps: simde's fallback sums the products in order, ((p0 + p1) + p2) + p3;
// the instruction sums them in pairs, (p0 + p1) + (p2 + p3). Different
// roundings: the compat build's game state drifted from the first tick of the
// tick replay (2026-11-29). Here: the selected products (others +0.0), each
// pair summed, then the pairs, each step rounded to a float as dpps does.

#pragma once

#if defined(ITC_COMPAT_CPU) && !defined(__SSE4_1__)

#include <simde/x86/sse4.1.h>

namespace itc_compat {

inline simde__m128 DotProduct(simde__m128 a, simde__m128 b, int imm8) {
  const simde__m128 in = simde_mm_castsi128_ps(
      simde_mm_set_epi32((imm8 & 0x80) ? -1 : 0, (imm8 & 0x40) ? -1 : 0, (imm8 & 0x20) ? -1 : 0,
                         (imm8 & 0x10) ? -1 : 0));
  const simde__m128 out = simde_mm_castsi128_ps(
      simde_mm_set_epi32((imm8 & 0x08) ? -1 : 0, (imm8 & 0x04) ? -1 : 0, (imm8 & 0x02) ? -1 : 0,
                         (imm8 & 0x01) ? -1 : 0));
  const simde__m128 p = simde_mm_and_ps(simde_mm_mul_ps(a, b), in);
  // Lanes 0 and 1: p0 + p1; lanes 2 and 3: p2 + p3.
  const simde__m128 pairs = simde_mm_add_ps(p, simde_mm_shuffle_ps(p, p, SIMDE_MM_SHUFFLE(2, 3, 0, 1)));
  // Every lane: (p0 + p1) + (p2 + p3).
  const simde__m128 sum =
      simde_mm_add_ps(pairs, simde_mm_shuffle_ps(pairs, pairs, SIMDE_MM_SHUFFLE(1, 0, 3, 2)));
  return simde_mm_and_ps(sum, out);
}

}  // namespace itc_compat

#define simde_mm_dp_ps(a, b, imm8) ::itc_compat::DotProduct((a), (b), (imm8))

#endif
