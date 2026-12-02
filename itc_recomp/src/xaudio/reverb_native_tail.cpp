// ReverbCore::Process's tail (reverb_core.cpp, from "Four 512-entry
// all-passes in place" to its return): the late network's four all-passes,
// its two crossfading delay lines, and the four outputs mixed from the dry
// inputs and the network's lines by the core's gain.

#include "xaudio/reverb_native.h"

namespace xaudio::reverb_native {

namespace {

// lvlx then vspltw 0 at a host pointer: the word at p (bytes past the
// 16-byte block read as zero, as lvlx shifts them in) in every lane.
Vec SplatWordAt(const uint8_t* p) {
  const uint8_t* block = Align16(p);
  const uint32_t skip = uint32_t(p - block);
  uint32_t word = 0;
  for (uint32_t i = 0; i < 4; i++) {
    const uint32_t byte = skip + i < 16 ? block[skip + i] : 0;
    word = (word << 8) | byte;
  }
  return simde_mm_set1_epi32(int32_t(word));
}

}  // namespace

uint64_t Tail(const Ctx& c) {
  using ppc_float::Add;
  using ppc_float::Madd;
  using ppc_float::Mul;
  using ppc_float::Sub;

  // The late network's lines (core offsets as the translated code's r31 +
  // 327680 less N). A and B are the two chains' Delay1024 first outputs
  // (the frame's words 220 and 208, as the prologue stored them; nothing
  // after it rewrites them); the crossfading lines read the second outputs
  // (words 216 and 212) and write each to its input less 8.
  uint8_t* const a = c.F(c.w220);
  uint8_t* const b = c.F(c.w208);
  // Four 512-entry all-passes in place: +0x49130 and +0x49948 on A,
  // +0x4A160 and +0x4A978 on B.
  AllPass512(c.C(327680 - 28368), a);
  AllPass512(c.C(327680 - 26296), a);
  AllPass512(c.C(327680 - 24224), b);
  AllPass512(c.C(327680 - 22152), b);
  // The two crossfading 256-entry delay lines (+0x4B190 and +0x4B5B0).
  const uint32_t x1 = c.w216 - 8;
  const uint32_t x2 = c.w212 - 8;
  uint8_t* const line1 = c.F(x1);
  uint8_t* const line2 = c.F(x2);
  CrossfadeDelay256(c.C(327680 - 20080), c.F(c.w216), line1);
  CrossfadeDelay256(c.C(327680 - 19024), c.F(c.w212), line2);

  // Process's return value, the original's r3 as it leaves it: the word at
  // 216 less 8, less the word at 208, in 64 bits.
  const uint64_t result = (uint64_t(c.w216) - 8) - uint64_t(c.w208);

  // The outputs. gain: the core's +92 in every lane; dry = the vector at
  // 0x8264D540 less it; wet = twice it.
  //   front left  = dry x input a + gain x A
  //   front right = dry x input b + gain x B
  //   back left   = wet x the first crossfaded line
  //   back right  = wet x the second
  const Vec gain = SplatWordAt(c.C(92));
  const Vec constant = ppc_float::Lvx(0x8264D540u);
  ppc_float::Mode mode;
  mode.Vector();
  const Vec dry = Sub(constant, gain);
  const Vec wet = Add(gain, gain);
  const uint8_t* const in_a = c.input_a_bytes;
  const uint8_t* const in_b = c.input_b_bytes;
  // Eight frames a pass (two vectors per buffer, at i and i + 16), 32
  // passes; each pass's loads before its stores, as the original's.
  for (uint32_t i = 0; i < kChannelBytes; i += 32) {
    const Vec a0 = Mul(gain, Lvx(a + i));
    const Vec a1 = Mul(gain, Lvx(a + i + 16));
    const Vec b1 = Mul(gain, Lvx(b + i + 16));
    const Vec in_a0 = Lvx(in_a + i);
    const Vec l1_0 = Mul(wet, Lvx(line1 + i));
    const Vec b0 = Mul(gain, Lvx(b + i));
    const Vec l2_0 = Mul(wet, Lvx(line2 + i));
    const Vec in_b0 = Lvx(in_b + i);
    const Vec in_a1 = Lvx(in_a + i + 16);
    const Vec l1_1 = Mul(wet, Lvx(line1 + i + 16));
    const Vec l2_1 = Mul(wet, Lvx(line2 + i + 16));
    const Vec in_b1 = Lvx(in_b + i + 16);
    const Vec fl0 = Madd(dry, in_a0, a0);
    const Vec fl1 = Madd(dry, in_a1, a1);
    const Vec fr1 = Madd(dry, in_b1, b1);
    const Vec fr0 = Madd(dry, in_b0, b0);
    Stvx(c.back_left_bytes + i, l1_0);
    Stvx(c.back_right_bytes + i, l2_0);
    Stvx(c.back_left_bytes + i + 16, l1_1);
    Stvx(c.back_right_bytes + i + 16, l2_1);
    Stvx(c.front_left_bytes + i, fl0);
    Stvx(c.front_left_bytes + i + 16, fl1);
    Stvx(c.front_right_bytes + i + 16, fr1);
    Stvx(c.front_right_bytes + i, fr0);
  }
  return result;
}

}  // namespace xaudio::reverb_native
