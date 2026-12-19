// The reverb's all-pass stages (sub_82462DC8, sub_82463130, sub_824632A0,
// sub_82463410) on host bytes, in place of reverb_stages.cpp's translated
// ones: the same order of loads and stores on each address; four frames a
// vector where the tap allows (a multiply then an add for each fmadds, so
// not the original's floats bit for bit), else the original's operations.
// Under the flush to zero Run sets (reverb_native_core.cpp).
//
// The state (schema's ReverbAllPass, big endian): +0 the tap (entries behind
// the write index), +4 the output gain, +8 the feedback gain, +12 the last
// output, +16 the write index, the line's floats at +24 (128, 256 or 512).
//
// Each frame: x the input, d the line at the write index less the tap (the
// byte index masked), v = feedback x d + x written to the line at the write
// index (not masked), and y = output gain x v + d the output, a frame late:
// the first output is the last call's y, and the call's last y goes one
// float past the buffer and into +12.

#include "xaudio/reverb_native.h"

namespace xaudio::reverb_native {

namespace {

using ppc_float::Fma;

constexpr uint32_t kTap = 0;
constexpr uint32_t kGainOutput = 4;
constexpr uint32_t kGainFeedback = 8;
constexpr uint32_t kLastOutput = 12;
constexpr uint32_t kWriteIndex = 16;
constexpr uint32_t kLine = 24;

// `count` frames from `in` to `out` (the same buffer for the in-place
// stages): the line written from entry `write` on, read from entry `read` on
// (its byte index masked by `mask`). `carried` is the output owed to the
// first frame; returns the one owed to the frame after the last.
double Run(uint8_t* state, uint32_t mask, const uint8_t* in, uint8_t* out, uint32_t write,
           uint32_t read, int count, double carried) {
  uint8_t* line = state + kLine;
  const double feedback = LoadF(state + kGainFeedback);
  const double gain = LoadF(state + kGainOutput);
  // Four frames a vector when no frame reads what an earlier one of its four
  // writes: the tap (masked to the line) not 1 to 3 entries back. A write
  // past the line's end (unmasked) is never read back by a masked read.
  const uint32_t tap = (write - read) & (mask >> 2);
  if (tap == 0 || tap >= 4) {
    using namespace simd;
    const F4 fb = Splat(feedback), g = Splat(gain);
    F4 carry = Splat(carried);
    for (uint32_t i = 0; i < uint32_t(count); i += 4) {
      const F4 x = Load(in + 4 * i);
      const uint32_t r = ((read + i) << 2) & mask;
      const F4 d = r + 12 <= mask
                       ? Load(line + r)
                       : Gather(line + r, line + (((read + i + 1) << 2) & mask),
                                line + (((read + i + 2) << 2) & mask),
                                line + (((read + i + 3) << 2) & mask));
      const F4 v = Fmadds(fb, d, x);
      Store(line + ((write + i) << 2), v);
      const F4 y = Fmadds(g, v, d);
      Store(out + 4 * i, Late(y, carry));
      carry = Last(y);
    }
    return double(simde_mm_cvtss_f32(carry));
  }
  for (int k = 0; k < count; k++) {
    const uint32_t i = uint32_t(k);
    const double x = LoadF(in + 4 * i);
    StoreF(out + 4 * i, carried);
    const double d = LoadF(line + (((read + i) << 2) & mask));
    const double v = Fma(feedback, d, x);
    StoreF(line + ((write + i) << 2), v);
    carried = Fma(gain, v, d);
  }
  return carried;
}

// sub_82463130 (256 entries) and sub_824632A0 (512): 256 frames in place,
// the write index kept by `wrap`.
void Block(uint8_t* state, uint8_t* p, uint32_t mask, uint32_t wrap) {
  const uint32_t write = LoadW(state + kWriteIndex);
  const uint32_t tap = LoadW(state + kTap);
  const double last =
      Run(state, mask, p, p, write, write - tap, 256, LoadF(state + kLastOutput));
  StoreF(state + kLastOutput, last);
  StoreF(p + kChannelBytes, last);
  StoreW(state + kWriteIndex, (write + 256) & wrap);
}

}  // namespace

// sub_82462DC8: 256 frames in place through a 128-entry line, the first 128
// written from the write index, the next 128 from the line's start; the write
// index left at 0.
void AllPass128(uint8_t* state, uint8_t* p) {
  const uint32_t write = LoadW(state + kWriteIndex);
  const uint32_t tap = LoadW(state + kTap);
  double y = Run(state, 0x1FC, p, p, write, write - tap, 128, LoadF(state + kLastOutput));
  p += 512;
  y = Run(state, 0x1FC, p, p, 0, 0 - tap, 128, y);
  StoreF(state + kLastOutput, y);
  StoreF(p + 512, y);
  StoreW(state + kWriteIndex, 0);
}

void AllPass256(uint8_t* state, uint8_t* p) { Block(state, p, 0x3FC, 0xFF); }

void AllPass512(uint8_t* state, uint8_t* p) { Block(state, p, 0x7FC, 0x1FF); }

// sub_82463410: 256 frames from `in` to `out`; as the original, the last
// output also goes one float past `in` (not `out`).
void AllPass512To(uint8_t* state, uint8_t* in, uint8_t* out) {
  const uint32_t write = LoadW(state + kWriteIndex);
  const uint32_t tap = LoadW(state + kTap);
  const double last =
      Run(state, 0x7FC, in, out, write, write - tap, 256, LoadF(state + kLastOutput));
  StoreF(state + kLastOutput, last);
  StoreF(in + kChannelBytes, last);
  StoreW(state + kWriteIndex, (write + 256) & 0x1FF);
}

}  // namespace xaudio::reverb_native
