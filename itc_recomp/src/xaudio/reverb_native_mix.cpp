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
  using ppc_float::Fma;
  using ppc_float::Round;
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

  for (uint32_t i = 0; i < kChannelBytes; i += 4) {
    double a;
    if ((i & 31) == 4) {
      // The second frame of each eight: the tap and line in the other order.
      a = Fma(LoadF(chain2_tap + i), g_b, LoadF(chain1_tap2 + i));
      a = Fma(LoadF(mix + i), g_a, a);
    } else {
      a = Fma(LoadF(chain2_tap + i), g_b, Round(LoadF(mix + i) * g_a));
      a = Round(a + LoadF(chain1_tap2 + i));
    }
    double b = Fma(LoadF(chain1_tap + i), g_d, Round(LoadF(chain2_out + i) * g_c));
    b = Round(b + LoadF(chain2_tap2 + i));
    StoreF(first + i, Round(a * level));
    StoreF(second + i, Round(b * level));
  }
}

}  // namespace xaudio::reverb_native
