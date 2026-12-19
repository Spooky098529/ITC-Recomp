// The early chains' filters and delay lines on host bytes (reverb_native.h):
// the one-pole low-pass (sub_82462BC8), the three-tap delay lines of 512 and
// 2,048 entries (sub_82462CF8, sub_82463060) and the two-tap line of 1,024
// (sub_82463578), with reverb_stages.cpp's operations in the same order
// (the vector paths' fmadds a multiply then an add, the low-pass in plain
// floats), under the flush to zero Run sets (reverb_native_core.cpp).

#include "xaudio/reverb_native.h"

#include "guest.h"

namespace xaudio::reverb_native {

namespace {

using ppc_float::Fma;
using ppc_float::Round;

// A float's bits copied (lwz, stw).
inline void CopyWord(uint8_t* destination, const uint8_t* source) {
  std::memcpy(destination, source, 4);
}

// Four frames a vector (simd in reverb_native.h), their reads before their
// writes, need every tap, masked to
// the line's `entries` (a power of two, less one), 0 or 4 and more entries
// behind the write index: then no frame reads what an earlier one of its
// four writes (writes past the line's end, unmasked, aren't read back).
inline bool Apart(uint32_t tap, uint32_t entries) {
  const uint32_t t = tap & entries;
  return t == 0 || t >= 4;
}

// Or with each group's four inputs written first: right when every tap is 1
// to `entries` - 3 entries back (a frame then reads an earlier frame's input
// of its four, as the original, and none reads a later one's). The lines'
// entries are the inputs' words copied, so the order only decides which
// frames see which.
inline bool Behind(uint32_t tap, uint32_t entries) {
  const uint32_t t = tap & entries;
  return t != 0 && t <= entries - 3;
}

// Four frames of a line from entry `read` on, the byte index masked.
[[gnu::always_inline]] inline simd::F4 Taps(const uint8_t* data, uint32_t read,
                                             uint32_t index_mask) {
  const uint32_t r = (read << 2) & index_mask;
  if (r + 12 <= index_mask) {
    return simd::Load(data + r);
  }
  return simd::Gather(data + r, data + (((read + 1) << 2) & index_mask),
                      data + (((read + 2) << 2) & index_mask),
                      data + (((read + 3) << 2) & index_mask));
}

// One frame of the low-pass after the block's first: the state s and the
// output y advanced by the input's term x (already x times the gain).
//   s' = term * (1 - c) + round(c * s)
//   y' = g13 * s + round(c * y)
inline void LowPassFrame(float c, float one_minus_c, float g13, float term, float& s,
                         float& y) {
  using single::Fma;
  using single::Round;
  const float previous = s;
  s = Round(c * s);
  s = Fma(term, one_minus_c, s);
  const float decayed = Round(c * y);
  y = Fma(g13, previous, decayed);
}

// The three-tap delay lines (ReverbDelayLine): +0 tap 1, +4 gain 1, +8 the
// last out_a, +12 tap 2, +16 gain 2, +24 tap 3, +28 gain 3, +32 the last
// out_b, +36 the write index, the line's floats at +44. Each of 256 frames:
// out_a = line[w - tap 1] * gain 1 + round(line[w - tap 2] * gain 2),
// out_b = line[w - tap 3] * gain 3, then the input written at w. The outputs
// are a frame late: their first word is the last block's.
// `index_mask` masks the byte index, `wrap` the write index.
void DelayThreeTaps(uint8_t* line, const uint8_t* in, uint8_t* out_a, uint8_t* out_b,
                    uint32_t index_mask, uint32_t wrap) {
  const uint32_t tap_1 = LoadW(line + 0);
  const double gain_1 = LoadF(line + 4);
  const uint32_t tap_2 = LoadW(line + 12);
  const double gain_2 = LoadF(line + 16);
  const uint32_t tap_3 = LoadW(line + 24);
  const double gain_3 = LoadF(line + 28);
  const uint32_t write = LoadW(line + 36);
  uint8_t* const data = line + 44;
  CopyWord(out_a, line + 8);
  CopyWord(out_b, line + 32);
  const uint32_t read_1 = write - tap_1;
  const uint32_t read_2 = write - tap_2;
  const uint32_t read_3 = write - tap_3;
  uint8_t* write_at = data + uint32_t(write << 2);
  const uint32_t entries = index_mask >> 2;
  const bool read_first = Apart(tap_1, entries) && Apart(tap_2, entries) && Apart(tap_3, entries);
  if (read_first || (Behind(tap_1, entries) && Behind(tap_2, entries) && Behind(tap_3, entries))) {
    using namespace simd;
    const F4 g1 = Splat(gain_1), g2 = Splat(gain_2), g3 = Splat(gain_3);
    F4 a = simde_mm_setzero_ps(), b = simde_mm_setzero_ps();
    for (uint32_t k = 0; k < 256; k += 4) {
      if (!read_first) {
        std::memcpy(write_at + 4 * k, in + 4 * k, 16);
      }
      const F4 second = Taps(data, read_2 + k, index_mask);
      a = simde_mm_mul_ps(second, g2);
      const F4 first = Taps(data, read_1 + k, index_mask);
      const F4 third = Taps(data, read_3 + k, index_mask);
      if (read_first) {
        std::memcpy(write_at + 4 * k, in + 4 * k, 16);
      }
      b = simde_mm_mul_ps(third, g3);
      Store(out_b + 4 * (k + 1), b);
      a = Fmadds(first, g1, a);
      Store(out_a + 4 * (k + 1), a);
    }
    StoreF(line + 8, simde_mm_cvtss_f32(Last(a)));
    StoreF(line + 32, simde_mm_cvtss_f32(Last(b)));
    StoreW(line + 36, (write + 256) & wrap);
    return;
  }
  double a = 0, b = 0;
  for (uint32_t k = 0; k < 256; k++) {
    const double second = LoadF(data + (((read_2 + k) << 2) & index_mask));
    a = Round(second * gain_2);
    const double first = LoadF(data + (((read_1 + k) << 2) & index_mask));
    const double third = LoadF(data + (((read_3 + k) << 2) & index_mask));
    CopyWord(write_at + 4 * k, in + 4 * k);
    b = Round(third * gain_3);
    StoreF(out_b + 4 * (k + 1), b);
    a = Fma(first, gain_1, a);
    StoreF(out_a + 4 * (k + 1), a);
  }
  StoreF(line + 8, a);
  StoreF(line + 32, b);
  StoreW(line + 36, (write + 256) & wrap);
}

}  // namespace

// The one-pole low-pass (schema ReverbLowPass): +16 the state s, +20 the
// last output y, +24 the gain g, +28 the coefficient c; out[0] is the last
// block's y, out[1..count] this block's. Each frame, with x the input:
//   s' = c * s + x * g * (1 - c),  y' = g * (1 - c) * s + c * y,
// four frames a block, then the rest one at a time (the original's rounding
// differs between a block's first frame, its others and the single frames).
void LowPass(uint8_t* state, const uint8_t* in, uint8_t* out, uint32_t count) {
  // The recurrence in single precision (reverb_native.h).
  using single::Fma;
  using single::L;
  using single::Round;
  using single::S;
  float y = L(state + 20);
  float s = L(state + 16);
  uint32_t next = 1;  // the first frame the single-frame loop takes (1-based)
  CopyWord(out, state + 20);
  uint8_t* o = out + 4;
  const float one = guest::LoadFloat(0x82000A30);
  bool ran = false;
  if (int32_t(count) >= 4) {
    ran = true;
    const float c = L(state + 28);
    uint32_t blocks = count >> 2;
    const float one_minus_c = Round(one - c);
    const float g = L(state + 24);
    next = (blocks << 2) + 1;
    const float g13 = Round(g * one_minus_c);
    do {
      const float term_0 = Round(L(in) * g13);
      const float term_1 = Round(L(in + 4) * g);
      const float term_2 = Round(L(in + 8) * g);
      const float x_3 = L(in + 12);
      in += 16;
      // The block's first frame: the input's term weighted by g (1 - c).
      const float previous = s;
      const float decayed = Round(c * y);
      s = Fma(c, s, term_0);
      y = Fma(g13, previous, decayed);
      S(o + 0, y);
      const float term_3 = Round(x_3 * g);
      LowPassFrame(c, one_minus_c, g13, term_1, s, y);
      S(o + 4, y);
      LowPassFrame(c, one_minus_c, g13, term_2, s, y);
      S(o + 8, y);
      LowPassFrame(c, one_minus_c, g13, term_3, s, y);
      S(o + 12, y);
      o += 16;
    } while (--blocks != 0);
  }
  if (!(next > count)) {
    ran = true;
    const float c = L(state + 28);
    uint32_t left = count - next + 1;
    const float one_minus_c = Round(one - c);
    const float g13 = Round(one_minus_c * L(state + 24));
    do {
      const float previous = s;
      s = Round(c * s);
      const float decayed = Round(c * y);
      const float x = L(in);
      in += 4;
      s = Fma(g13, x, s);
      y = Fma(g13, previous, decayed);
      S(o, y);
      o += 4;
    } while (--left != 0);
  }
  if (ran) {
    S(state + 16, s);
    S(state + 20, y);
  }
  // With no frames the state is left as it was.
}

void Delay512(uint8_t* line, const uint8_t* in, uint8_t* out_a, uint8_t* out_b) {
  DelayThreeTaps(line, in, out_a, out_b, 0x7FC, 0x1FF);
}

void Delay2048(uint8_t* line, const uint8_t* in, uint8_t* out_a, uint8_t* out_b) {
  DelayThreeTaps(line, in, out_a, out_b, 0x1FFC, 0x7FF);
}

// The two-tap 1,024-entry delay line (schema ReverbDelay1024): +0 tap a,
// +4 gain a, +8 the last out_a, +12 tap b, +16 gain b, +20 the last out_b,
// +24 the write index, the line's floats at +32. Each of 256 frames:
// out_a = line[w - tap a] * gain a, out_b = line[w - tap b] * gain b, then
// the input written at w; the outputs a frame late, as the three-tap lines'.
void Delay1024(uint8_t* line, const uint8_t* in, uint8_t* out_a, uint8_t* out_b) {
  const uint32_t write = LoadW(line + 24);
  uint8_t* const data = line + 32;
  const uint32_t tap_b = LoadW(line + 12);
  const uint32_t tap_a = LoadW(line + 0);
  uint8_t* write_at = data + uint32_t(write << 2);
  const uint32_t read_b = write - tap_b;
  const uint32_t read_a = write - tap_a;
  const double gain_a = LoadF(line + 4);
  const double gain_b = LoadF(line + 16);
  CopyWord(out_a, line + 8);
  CopyWord(out_b, line + 20);
  if (Apart(tap_a, 0x3FF) && Apart(tap_b, 0x3FF)) {
    using namespace simd;
    const F4 ga = Splat(gain_a), gb = Splat(gain_b);
    F4 a = simde_mm_setzero_ps(), b = simde_mm_setzero_ps();
    for (uint32_t k = 0; k < 256; k += 4) {
      a = Taps(data, read_a + k, 0xFFC);
      b = Taps(data, read_b + k, 0xFFC);
      a = simde_mm_mul_ps(a, ga);
      std::memcpy(write_at + 4 * k, in + 4 * k, 16);
      b = simde_mm_mul_ps(b, gb);
      Store(out_a + 4 * (k + 1), a);
      Store(out_b + 4 * (k + 1), b);
    }
    StoreF(line + 8, simde_mm_cvtss_f32(Last(a)));
    StoreF(line + 20, simde_mm_cvtss_f32(Last(b)));
    StoreW(line + 24, (write + 256) & 0x3FF);
    return;
  }
  double a = 0, b = 0;
  for (uint32_t k = 0; k < 256; k++) {
    a = LoadF(data + (((read_a + k) << 2) & 0xFFC));
    b = LoadF(data + (((read_b + k) << 2) & 0xFFC));
    a = Round(a * gain_a);
    CopyWord(write_at + 4 * k, in + 4 * k);
    b = Round(b * gain_b);
    StoreF(out_a + 4 * (k + 1), a);
    StoreF(out_b + 4 * (k + 1), b);
  }
  StoreF(line + 8, a);
  StoreF(line + 20, b);
  StoreW(line + 24, (write + 256) & 0x3FF);
}

}  // namespace xaudio::reverb_native
