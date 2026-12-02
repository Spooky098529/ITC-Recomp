// The two early chains' taps mixed into the two buffers the network reads
// (reverb_core.cpp's "The two chains' taps mixed"; reverb_native.h).
//
// For each of the 256 frames, from the frame buffers the prologue filled:
//   first  (r1 + 6640) = ((mix * g_a + chain2_tap * g_b) + chain1_tap2) * level
//   second (r1 + 3520) = ((chain2_out * g_c + chain1_tap * g_d) + chain2_tap2) * level
// with the same roundings as the original's schedule (one frame in eight
// adds its terms in another order, kept as it is). No output buffer overlaps
// an input, so one loop over the frames does what the original's 32 passes
// of 8 did. The original's frame words at r1 + 80 to 200 (its pointers as
// differences from the mix buffer) are dropped: the network writes each one
// before it reads it.

#include "xaudio/reverb_native.h"

namespace xaudio::reverb_native {

void Mix(const Ctx& c) {
  // The scalar unit's work: the mode the orchestrator set (flush off).
  const uint32_t r1 = c.r1;

  // The gains: probably each chain's taps' levels, then the overall level.
  const double level = LoadF(c.C(96));       // chain_mix_level
  const double g_a = LoadF(c.C(0x200EC));    // the first chain's main line
  const double g_b = LoadF(c.C(0x247B0));    // the second chain's Delay512 tap
  const double g_c = LoadF(c.C(0x247B4));    // the second chain's main line
  const double g_d = LoadF(c.C(0x200E8));    // the first chain's Delay512 tap

  // The inputs: the first chain's Delay2048 line after its all-passes (mix),
  // its Delay512 taps (1440, 5600); the second chain's Delay512 taps (2480,
  // 400) and its Delay2048 output (4560).
  const uint8_t* mix = c.F(c.mix);
  const uint8_t* chain1_tap = c.F(r1 + 1440);
  const uint8_t* chain1_tap2 = c.F(r1 + 5600);
  const uint8_t* chain2_tap = c.F(r1 + 2480);
  const uint8_t* chain2_tap2 = c.F(r1 + 400);
  const uint8_t* chain2_out = c.F(r1 + 4560);
  uint8_t* first = c.F(r1 + 6640);
  uint8_t* second = c.F(r1 + 3520);

  // Four frames a vector (simd in reverb_native.h): every frame's both
  // sums, the other order's kept in lane 1 of every other vector (the second
  // frame of each eight).
  using namespace simd;
  const F4 v_level = Splat(level), v_a = Splat(g_a), v_b = Splat(g_b), v_c = Splat(g_c),
           v_d = Splat(g_d);
  const F4 second_of_eight = simde_mm_castsi128_ps(simde_mm_setr_epi32(0, -1, 0, 0));
  for (uint32_t i = 0; i < kChannelBytes; i += 16) {
    const F4 m = Load(mix + i), t2 = Load(chain2_tap + i), t1b = Load(chain1_tap2 + i);
    F4 a = simde_mm_add_ps(Fmadds(t2, v_b, simde_mm_mul_ps(m, v_a)), t1b);
    if ((i & 31) == 0) {
      const F4 other = Fmadds(m, v_a, Fmadds(t2, v_b, t1b));
      a = simde_mm_or_ps(simde_mm_and_ps(second_of_eight, other),
                         simde_mm_andnot_ps(second_of_eight, a));
    }
    F4 b = Fmadds(Load(chain1_tap + i), v_d, simde_mm_mul_ps(Load(chain2_out + i), v_c));
    b = simde_mm_add_ps(b, Load(chain2_tap2 + i));
    Store(first + i, simde_mm_mul_ps(a, v_level));
    Store(second + i, simde_mm_mul_ps(b, v_level));
  }
}

}  // namespace xaudio::reverb_native
