// The float steps XAudio's translated kernels share (resampler.cpp,
// reverb_stages.cpp, reverb_core.cpp): the host's flush to zero as the
// translated code sets it, the scalar unit's roundings and the vector unit's
// loads, stores and operations, each as the translated code does it, so the
// plain C++ gets the original's float results bit for bit.

#pragma once

#include "guest.h"

#include "base/float_mode.h"
#include "base/fmadds.h"
#include "lifted/vector_helpers.h"
#include <simde/x86/sse4.1.h>

#include <cmath>
#include <cstdint>

namespace xaudio::ppc_float {

using Fpscr = ::base::FloatMode;
using Vec = simde__m128i;

// The host's flush to zero (and denormals as zero) as the translated code
// sets it: on for the vector unit's float operations, off for the scalar
// unit's; the setting found on entry put back on return. MXCSR is written
// only when the value changes (ldmxcsr, with setcsr's thread-local, was ~15%
// of the ramped mix's samples in itc-compat under Wine, most of them writing
// what was already there).
class Mode {
 public:
  Mode() : saved_(Fpscr::getcsr()) {}
  ~Mode() { Set(Fpscr::getcsr(), saved_); }
  Mode(const Mode&) = delete;
  Mode& operator=(const Mode&) = delete;
  void Vector() {
    const uint32_t now = Fpscr::getcsr();
    Set(now, now | uint32_t(Fpscr::FlushMask));
  }
  void Scalar() {
    const uint32_t now = Fpscr::getcsr();
    Set(now, now & ~uint32_t(Fpscr::FlushMask));
  }

 private:
  static void Set(uint32_t now, uint32_t csr) {
    if (now != csr) {
      Fpscr::setcsr(csr);
    }
  }
  uint32_t saved_;
};

// Mode for a body whose calls leave MXCSR as they found it (a nested Mode
// puts its own back): MXCSR read once, at the start, and what it sets kept,
// so a change costs no stmxcsr (the resampler's kernels changed the mode four
// to six times a call, each read ~a quarter of the scalar path's samples in
// itc-compat under Wine).
class HeldMode {
 public:
  HeldMode() : saved_(Fpscr::getcsr()), now_(saved_) {}
  ~HeldMode() { Set(saved_); }
  HeldMode(const HeldMode&) = delete;
  HeldMode& operator=(const HeldMode&) = delete;
  void Vector() { Set(now_ | uint32_t(Fpscr::FlushMask)); }
  void Scalar() { Set(now_ & ~uint32_t(Fpscr::FlushMask)); }

 private:
  void Set(uint32_t csr) {
    if (csr != now_) {
      Fpscr::setcsr(csr);
      now_ = csr;
    }
  }
  uint32_t saved_, now_;
};

// Flush to zero off for the scalar unit's float work, as the translated code
// sets it; the setting found on entry put back on return.
class ScalarMode {
 public:
  ScalarMode() { mode_.Scalar(); }

 private:
  Mode mode_;
};

// fmuls, fadds and fsubs: the double result rounded to a float.
inline double Round(double value) { return double(float(value)); }
// fmadds: a x b + c, rounded to a double and then to a float (base/fmadds.h).
inline double Fma(double a, double b, double c) { return ::base::Fmadds(a, b, c); }

#if defined(ITC_COMPAT_CPU)
// lvx, lvlx and stvx in Windows' build for older CPUs (itc-compat): the
// same bytes as below, VectorMaskL's rows done directly with SSE2 (the
// reversal; lvlx's then moved up by the address's low four bits), inlined.
// Out of line through the general shuffle they were a third of XAudio's
// threads' time there (2026-11-29).
[[gnu::always_inline]] inline Vec Lvx(uint32_t address) {
  return vector_helpers::ReverseBytesSse2(
      simde_mm_load_si128(reinterpret_cast<const Vec*>(guest::Pointer(address & ~0xFu))));
}
[[gnu::always_inline]] inline Vec Lvlx(uint32_t address) {
  return vector_helpers::ShiftBytesUp(
      vector_helpers::ReverseBytesSse2(
          simde_mm_load_si128(reinterpret_cast<const Vec*>(guest::Pointer(address & ~0xFu)))),
      address & 0xFu);
}
[[gnu::always_inline]] inline void Stvx(uint32_t address, Vec value) {
  simde_mm_store_si128(reinterpret_cast<Vec*>(guest::Pointer(address & ~0xFu)),
                       vector_helpers::ReverseBytesSse2(value));
}
#else
// lvx, lvlx and stvx (aligned down, the words byte-swapped, the lanes in the
// translated code's order).
inline Vec Lvx(uint32_t address) {
  return simde_mm_shuffle_epi8(
      simde_mm_load_si128(reinterpret_cast<const Vec*>(guest::Pointer(address & ~0xFu))),
      simde_mm_load_si128(reinterpret_cast<const Vec*>(vector_helpers::VectorMaskL)));
}
inline Vec Lvlx(uint32_t address) {
  return simde_mm_shuffle_epi8(
      simde_mm_load_si128(reinterpret_cast<const Vec*>(guest::Pointer(address & ~0xFu))),
      simde_mm_load_si128(
          reinterpret_cast<const Vec*>(&vector_helpers::VectorMaskL[(address & 0xF) * 16])));
}
inline void Stvx(uint32_t address, Vec value) {
  simde_mm_store_si128(
      reinterpret_cast<Vec*>(guest::Pointer(address & ~0xFu)),
      simde_mm_shuffle_epi8(value,
                            simde_mm_load_si128(reinterpret_cast<const Vec*>(vector_helpers::VectorMaskL))));
}

#endif

// Each value passed through an empty asm so nothing moves across the
// control word's changes.
inline Vec Pin(Vec value) {
#if defined(__aarch64__)
  asm volatile("" : "+w"(value));
#else
  asm volatile("" : "+x"(value));
#endif
  return value;
}
inline simde__m128 F(Vec v) { return simde_mm_castsi128_ps(Pin(v)); }
inline Vec I(simde__m128 v) { return Pin(simde_mm_castps_si128(v)); }

inline Vec Splat0(Vec v) { return simde_mm_shuffle_epi32(v, 0xFF); }  // vspltw 0
inline Vec Add(Vec a, Vec b) { return I(simde_mm_add_ps(F(a), F(b))); }
inline Vec Sub(Vec a, Vec b) { return I(simde_mm_sub_ps(F(a), F(b))); }
inline Vec Mul(Vec a, Vec b) { return I(simde_mm_mul_ps(F(a), F(b))); }
inline Vec Madd(Vec a, Vec b, Vec c) { return Add(Mul(a, b), c); }  // vmaddfp: a x b, then + c

}  // namespace xaudio::ppc_float
