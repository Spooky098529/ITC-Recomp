// The host's float mode (x86-64's MXCSR, AArch64's FPCR), which our code
// switches where the original sets the 360's: flush-to-zero for vector work,
// off for scalar work, and the rounding mode. In place of the SDK's
// FPSCRPlatform (docs/archived_docs/rexglue-removal.md, "E4: the plan", step 2), with the
// same masks. The masks hold each CPU's own bits; callers use only them.

#pragma once

#if defined(__aarch64__)
#include <arm_acle.h>
#else
#include <xmmintrin.h>
#endif

#include <cstdint>

namespace base {

// Whether this thread's float mode rounds to nearest (its rounding bits
// clear), kept by FloatMode::setcsr, through which every write of ours goes (a
// thread starts to nearest): read where a check of the rounding mode would
// otherwise read the control register on every call (base::Fma).
inline thread_local bool t_rounds_to_nearest = true;

struct FloatMode {
#if defined(__aarch64__)
  // FPCR's rounding mode (bits 22-23: 0 nearest, 1 up, 2 down, 3 toward zero).
  static constexpr uint32_t RoundMaskVal = 0x00C00000;
  // Flush-to-zero (bit 24, FZ): flushes denormal inputs and results, as
  // MXCSR's FTZ and DAZ together.
  static constexpr uint32_t FlushMask = 0x01000000;
#else
  // MXCSR's rounding control (bits 13-14: 0 nearest, 1 down, 2 up, 3 toward
  // zero).
  static constexpr uint32_t RoundMaskVal = 0x6000;
  // Flush-to-zero (bit 15) and denormals-are-zero (bit 6).
  static constexpr uint32_t FlushMask = 0x8000 | 0x0040;
#endif
  // The bits the game's float mode sets: rounding and flushing (the
  // exception masks stay as the host has them).
  static constexpr uint32_t GuestMask = RoundMaskVal | FlushMask;

#if defined(__aarch64__)
  static uint32_t getcsr() noexcept { return uint32_t(__arm_rsr64("fpcr")); }
  static void setcsr(uint32_t csr) noexcept {
    __arm_wsr64("fpcr", csr);
    t_rounds_to_nearest = (csr & RoundMaskVal) == 0;
  }
#else
  static uint32_t getcsr() noexcept { return _mm_getcsr(); }
  static void setcsr(uint32_t csr) noexcept {
    _mm_setcsr(csr);
    t_rounds_to_nearest = (csr & RoundMaskVal) == 0;
  }
#endif
  static bool RoundsToNearest() noexcept { return t_rounds_to_nearest; }

  // The rounding mode as the 360's FPSCR numbers it (0 nearest, 1 toward
  // zero, 2 up, 3 down), from the host's, and back.
#if defined(__aarch64__)
  static constexpr uint32_t kRoundShift = 22;
  static constexpr uint32_t kHostToGuest[] = {0, 2, 3, 1};
  static constexpr uint32_t kGuestToHost[] = {0x000000, 0xC00000, 0x400000, 0x800000};
#else
  static constexpr uint32_t kRoundShift = 13;
  static constexpr uint32_t kHostToGuest[] = {0, 3, 2, 1};
  static constexpr uint32_t kGuestToHost[] = {0x0000, 0x6000, 0x4000, 0x2000};
#endif
  static uint32_t Rounding() noexcept {
    return kHostToGuest[(getcsr() & RoundMaskVal) >> kRoundShift];
  }
  static void SetRounding(uint32_t value) noexcept {
    setcsr((getcsr() & ~RoundMaskVal) | kGuestToHost[value & 3]);
  }

  // Flush-to-zero off (the scalar mode), written only when it's on.
  static void DisableFlush() noexcept {
    const uint32_t csr = getcsr();
    if ((csr & FlushMask) != 0) {
      setcsr(csr & ~FlushMask);
    }
  }

  // Puts back the game's bits of a mode read earlier, the rest as now.
  static void restoreGuestBits(uint32_t saved) noexcept {
    setcsr((getcsr() & ~GuestMask) | (saved & GuestMask));
  }
};

}  // namespace base
