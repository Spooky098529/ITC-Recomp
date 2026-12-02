// The reverb core's frame-at-a-time network (reverb_native.h; the translated
// one is reverb_core.cpp's "The frame-at-a-time network (256 frames)").
//
// 26 elements in a row in the core, from +0x28E78 to +0x49130: all-passes
// over rings, two-tap delay lines and one- or two-sample delays with gains.
// Each frame, every element works from the outputs the others left the
// frame before (one frame of latency between any two), so the order between
// elements doesn't matter, only the order of each one's own loads and
// stores. It reads the two chains' mixed buffers in the frame (r1 + 6640,
// 3520, 12016, 13056) and the Delay1024 outputs (w220, w216, w212, w208),
// and writes those four in place: the tail's inputs.
//
// The state's words (indices, short delays' samples, outputs) are kept in
// locals across the 256 frames and written back once at the end; the rings
// are read and written in place. Floats kept as their bits, as memory holds
// them.

#include "xaudio/reverb_native.h"

#include "guest.h"

#include <bit>

namespace xaudio::reverb_native {
namespace {

// The scalar unit's float work in single precision: every operand is a
// float, so fmuls, fadds and fsubs (the double's result rounded to a float)
// give what the float operation gives (a double holds over twice a float's
// precision plus two bits, so rounding twice changes nothing), and fmadds
// is its fast path (base::Fmadds: a x b exact in a double, + c rounded to a
// double, then to a float) without checking that its operands are floats.
// Round marks where the original rounds to a float: the float operation
// inside it already has.
inline float Round(float value) { return value; }
inline float Fma(float a, float b, float c) {
  return float(double(a) * double(b) + double(c));
}

// lfs from a float's bits, and stfs's bits.
inline float D(uint32_t bits) { return std::bit_cast<float>(bits); }
inline uint32_t B(float value) { return std::bit_cast<uint32_t>(value); }
inline float L(const uint8_t* p) { return std::bit_cast<float>(LoadW(p)); }
inline void S(uint8_t* p, float value) { StoreW(p, std::bit_cast<uint32_t>(value)); }

// A ring of floats: its write index word, the entries 8 bytes after it.
struct Ring {
  uint8_t* index_word;
  uint32_t mask;
  uint32_t index;

  Ring(uint8_t* word, uint32_t m) : index_word(word), mask(m), index(LoadW(word)) {}
  // The entry `delay` frames back.
  float Tap(uint32_t delay) const {
    return L(index_word + ((((index - delay) & mask) + 2u) << 2));
  }
  // This frame's entry written, the index moved on.
  void Push(float value) {
    S(index_word + ((index + 2u) << 2), value);
    index = (index + 1u) & mask;
  }
  void Save() const { StoreW(index_word, index); }
};

// An all-pass over a ring: +0 its delay, +4 and +8 its gains, +12 its
// output, +16 the ring's index, the ring from +24.
struct AllPass {
  uint8_t* base;
  uint32_t delay;
  float g4, g8;
  uint32_t out;
  Ring ring;

  AllPass(uint8_t* b, uint32_t mask)
      : base(b), delay(LoadW(b)), g4(L(b + 4)), g8(L(b + 8)), out(LoadW(b + 12)),
        ring(b + 16, mask) {}
  float Tap() const { return ring.Tap(delay); }
  void Save() const {
    StoreW(base + 12, out);
    ring.Save();
  }
};

// An all-pass with three gains: +0 its delay, +4, +8 and +12 its gains, +16
// its output, +20 the ring's index, the ring from +28.
struct AllPass3 {
  uint8_t* base;
  uint32_t delay;
  float g4, g8, g12;
  uint32_t out;
  Ring ring;

  AllPass3(uint8_t* b, uint32_t mask)
      : base(b), delay(LoadW(b)), g4(L(b + 4)), g8(L(b + 8)), g12(L(b + 12)),
        out(LoadW(b + 16)), ring(b + 20, mask) {}
  float Tap() const { return ring.Tap(delay); }
  void Save() const {
    StoreW(base + 16, out);
    ring.Save();
  }
};

// A delay line with two taps (4096 entries): +0 and +12 the taps' delays,
// +4 and +16 their gains, +8 and +20 their outputs, +24 the index, the ring
// from +32.
struct TwoTap {
  uint8_t* base;
  uint32_t delay_a, delay_b;
  float gain_a, gain_b;
  uint32_t out_a, out_b;
  Ring ring;

  explicit TwoTap(uint8_t* b)
      : base(b), delay_a(LoadW(b)), delay_b(LoadW(b + 12)), gain_a(L(b + 4)),
        gain_b(L(b + 16)), out_a(LoadW(b + 8)), out_b(LoadW(b + 20)), ring(b + 24, 0xFFFu) {}
  void Save() const {
    StoreW(base + 8, out_a);
    StoreW(base + 20, out_b);
    ring.Save();
  }
};

// A one- or two-sample delay: +0's low bit picks the sample (0: one frame
// back, 1: two), its two samples at +z and +z + 4, its output at +out, its
// gains at the offsets the caller reads.
struct Short {
  uint8_t* base;
  uint32_t z_offset, out_offset;
  bool two;
  uint32_t z1, z2, out;

  Short(uint8_t* b, uint32_t z, uint32_t o)
      : base(b), z_offset(z), out_offset(o), two((LoadW(b) & 1u) != 0), z1(LoadW(b + z)),
        z2(LoadW(b + z + 4)), out(LoadW(b + o)) {}
  float G(uint32_t offset) const { return L(base + offset); }
  float Tap() const { return D(two ? z2 : z1); }
  void Shift(uint32_t in) {
    z2 = z1;
    z1 = in;
  }
  void Save() const {
    StoreW(base + z_offset, z1);
    StoreW(base + z_offset + 4, z2);
    StoreW(base + out_offset, out);
  }
};

}  // namespace

void Network(const Ctx& c) {
  uint8_t* k = c.core_bytes;
  // The image's two constants: the short delays' feed gain into the two-tap
  // lines (0x82000C34) and the outputs' gain (0x820021E8).
  const float feed = D(guest::LoadU32(0x82000000u + 3124));
  const float gain = D(guest::LoadU32(0x82000000u + 8680));

  AllPass a1(k + 0x28E78, 0x1FF);
  AllPass a2(k + 0x29690, 0x1FF);
  Short s1(k + 0x29EA8, 16, 8);
  const float s1_g4 = s1.G(4);
  Short s2(k + 0x29EC0, 24, 16);
  const float s2_g4 = s2.G(4), s2_g8 = s2.G(8), s2_g12 = s2.G(12);
  Short s3(k + 0x29EE0, 20, 4);
  const float s3_g8 = s3.G(8), s3_g12 = s3.G(12);
  TwoTap d1(k + 0x29EFC);
  Short s4(k + 0x2DF1C, 16, 8);
  const float s4_g4 = s4.G(4);
  AllPass a3(k + 0x2DF34, 0x1FF);
  AllPass a4(k + 0x2E74C, 0x1FF);
  Short s5(k + 0x2EF64, 16, 8);
  const float s5_g4 = s5.G(4);
  Short s6(k + 0x2EF7C, 24, 16);
  const float s6_g4 = s6.G(4), s6_g8 = s6.G(8), s6_g12 = s6.G(12);
  Short s7(k + 0x2EF9C, 20, 4);
  const float s7_g8 = s7.G(8), s7_g12 = s7.G(12);
  TwoTap d2(k + 0x2EFB8);
  Short s8(k + 0x32FD8, 16, 8);
  const float s8_g4 = s8.G(4);
  AllPass a5(k + 0x32FF0, 0x7FF);
  AllPass3 a6(k + 0x35008, 0x7FF);
  AllPass a7(k + 0x37024, 0x7FF);
  AllPass a8(k + 0x3903C, 0x3FF);
  TwoTap d3(k + 0x3A054);
  Short s9(k + 0x3E074, 20, 4);
  const float s9_g8 = s9.G(8), s9_g12 = s9.G(12);
  AllPass a9(k + 0x3E090, 0x7FF);
  AllPass3 a10(k + 0x400A8, 0x7FF);
  AllPass a11(k + 0x420C4, 0x7FF);
  AllPass a12(k + 0x440DC, 0x3FF);
  TwoTap d4(k + 0x450F4);
  Short s10(k + 0x49114, 20, 4);
  const float s10_g8 = s10.G(8), s10_g12 = s10.G(12);

  // The frame's buffers: the mixed taps (Mix's) and the Delay1024 outputs,
  // the last four rewritten in place.
  const uint8_t* mix_6640 = c.F(c.r1 + 6640);
  const uint8_t* mix_3520 = c.F(c.r1 + 3520);
  const uint8_t* mix_12016 = c.F(c.r1 + 12016);
  const uint8_t* mix_13056 = c.F(c.r1 + 13056);
  uint8_t* b220 = c.F(c.w220);
  uint8_t* b216 = c.F(c.w216);
  uint8_t* b212 = c.F(c.w212);
  uint8_t* b208 = c.F(c.w208);

  for (uint32_t o = 0; o < 1024; o += 4) {
    // Every element's output from the frame before.
    const uint32_t p_a1 = a1.out, p_a2 = a2.out, p_a3 = a3.out, p_a4 = a4.out;
    const uint32_t p_a5 = a5.out, p_a6 = a6.out, p_a7 = a7.out, p_a8 = a8.out;
    const uint32_t p_a9 = a9.out, p_a10 = a10.out, p_a11 = a11.out, p_a12 = a12.out;
    const uint32_t p_s1 = s1.out, p_s2 = s2.out, p_s3 = s3.out, p_s4 = s4.out, p_s5 = s5.out;
    const uint32_t p_s6 = s6.out, p_s7 = s7.out, p_s8 = s8.out, p_s9 = s9.out, p_s10 = s10.out;
    const uint32_t p_d1a = d1.out_a, p_d1b = d1.out_b, p_d2a = d2.out_a, p_d2b = d2.out_b;
    const uint32_t p_d3a = d3.out_a, p_d3b = d3.out_b, p_d4a = d4.out_a, p_d4b = d4.out_b;

    const float x6640 = L(mix_6640 + o);
    const float x3520 = L(mix_3520 + o);
    const float x12016 = L(mix_12016 + o);
    const float x13056 = L(mix_13056 + o);
    const float x220 = L(b220 + o);
    const float x216 = L(b216 + o);
    const float x212 = L(b212 + o);
    const float x208 = L(b208 + o);

    // The first chain's side.
    {  // a1, fed by w220 and s9's and s10's outputs
      const float tap = a1.Tap();
      float w = Fma(a1.g8, tap, D(p_s10));
      w = Round(w + D(p_s9));
      w = Round(w + x220);
      a1.ring.Push(w);
      a1.out = B(Fma(a1.g4, w, tap));
    }
    {  // a2, fed by a1
      const float tap = a2.Tap();
      const float w = Fma(a2.g8, tap, D(p_a1));
      a2.ring.Push(w);
      a2.out = B(Fma(w, a2.g4, tap));
    }
    {  // s1, fed by the mix at 12016 and a2
      const float in = Round(x12016 + D(p_a2));
      const float tap = s1.Tap();
      s1.Shift(B(in));
      s1.out = B(Fma(tap, s1_g4, in));
    }
    {  // s2, fed by s1
      const float tap = s2.Tap();
      const float a = Fma(s2_g8, tap, D(p_s1));
      s2.Shift(B(a));
      const float t = Round(a * s2_g4);
      s2.out = B(Fma(tap, s2_g12, t));
    }
    {  // s3, fed by s2
      const float tap = s3.Tap();
      const float a = Fma(tap, s3_g12, D(p_s2));
      s3.Shift(B(a));
      s3.out = B(Round(a * s3_g8));
    }
    {  // d1, fed by s3
      const float ta = d1.ring.Tap(d1.delay_a);
      const float tb = d1.ring.Tap(d1.delay_b);
      d1.out_a = B(Round(ta * d1.gain_a));
      d1.out_b = B(Round(tb * d1.gain_b));
      d1.ring.Push(Round(D(p_s3) * feed));
    }
    {  // s4, fed by d1's first tap (its bits)
      const float tap = s4.Tap();
      s4.out = B(Round(tap * s4_g4));
      s4.Shift(p_d1a);
    }
    {  // a3, fed by w208 and s10's and s9's outputs
      const float x = Round(D(p_s10) - D(p_s9));
      const float tap = a3.Tap();
      float w = Fma(a3.g8, tap, x);
      w = Round(w + x208);
      a3.ring.Push(w);
      a3.out = B(Fma(w, a3.g4, tap));
    }
    {  // a4, fed by a3
      const float tap = a4.Tap();
      const float w = Fma(a4.g8, tap, D(p_a3));
      a4.ring.Push(w);
      a4.out = B(Fma(w, a4.g4, tap));
    }
    {  // s5, fed by the mix at 13056 and a4
      const float in = Round(x13056 + D(p_a4));
      const float tap = s5.Tap();
      s5.Shift(B(in));
      s5.out = B(Fma(tap, s5_g4, in));
    }
    {  // s6, fed by s5
      const float tap = s6.Tap();
      const float t = Round(tap * s6_g12);
      const float a = Fma(tap, s6_g8, D(p_s5));
      s6.Shift(B(a));
      s6.out = B(Fma(s6_g4, a, t));
    }
    {  // s7, fed by s6
      const float tap = s7.Tap();
      const float a = Fma(tap, s7_g12, D(p_s6));
      s7.Shift(B(a));
      s7.out = B(Round(s7_g8 * a));
    }
    {  // d2, fed by s7
      const float ta = d2.ring.Tap(d2.delay_a);
      const float tb = d2.ring.Tap(d2.delay_b);
      d2.out_a = B(Round(d2.gain_a * ta));
      d2.out_b = B(Round(tb * d2.gain_b));
      d2.ring.Push(Round(D(p_s7) * feed));
    }
    {  // s8, fed by d2's first tap (its bits)
      const float tap = s8.Tap();
      s8.out = B(Round(tap * s8_g4));
      s8.Shift(p_d2a);
    }

    // The second chain's side.
    {  // a5, fed by w212, s8 and s4
      const float tap = a5.Tap();
      float w = Fma(tap, a5.g8, x212);
      w = Round(w + D(p_s8));
      w = Round(w + D(p_s4));
      a5.ring.Push(w);
      a5.out = B(Fma(w, a5.g4, tap));
    }
    {  // a6, fed by w216 and a5
      const float x = Round(x216 + D(p_a5));
      const float tap = a6.Tap();
      const float t = Round(tap * a6.g12);
      a6.out = B(Fma(a6.g4, x, t));
      a6.ring.Push(Fma(tap, a6.g8, x));
    }
    {  // a7, fed by a6
      const float tap = a7.Tap();
      const float w = Fma(tap, a7.g8, D(p_a6));
      a7.ring.Push(w);
      a7.out = B(Fma(w, a7.g4, tap));
    }
    {  // a8, fed by w216 and a7
      const float tap = a8.Tap();
      float w = Fma(tap, a8.g8, x216);
      w = Round(w + D(p_a7));
      a8.ring.Push(w);
      a8.out = B(Fma(w, a8.g4, tap));
    }
    {  // d3, fed by the mix at 12016 and a8
      const float in = Round(x12016 + D(p_a8));
      const float ta = d3.ring.Tap(d3.delay_a);
      const float tb = d3.ring.Tap(d3.delay_b);
      d3.out_a = B(Round(d3.gain_a * ta));
      d3.out_b = B(Round(d3.gain_b * tb));
      d3.ring.Push(in);
    }
    {  // s9, fed by d3's first tap (its bits)
      const float t = Round(s9_g8 * D(p_d3a));
      const float tap = s9.Tap();
      s9.out = B(Fma(tap, s9_g12, t));
      s9.Shift(p_d3a);
    }
    {  // a9, fed by w216, s8 and s4
      const float x = Round(D(p_s8) - D(p_s4));
      const float tap = a9.Tap();
      float w = Fma(tap, a9.g8, x);
      w = Round(w + x216);
      a9.ring.Push(w);
      a9.out = B(Fma(w, a9.g4, tap));
    }
    {  // a10, fed by w212 and a9
      const float x = Round(x212 + D(p_a9));
      const float tap = a10.Tap();
      const float t = Round(a10.g12 * tap);
      const float w = Fma(tap, a10.g8, x);
      a10.out = B(Fma(x, a10.g4, t));
      a10.ring.Push(w);
    }
    {  // a11, fed by a10
      const float tap = a11.Tap();
      const float w = Fma(tap, a11.g8, D(p_a10));
      a11.ring.Push(w);
      a11.out = B(Fma(a11.g4, w, tap));
    }

    // The tail's inputs, rewritten in place: w208 and w220 the mixes at 3520
    // and 6640 with two two-tap lines' second taps, scaled; w216 and w212
    // d1's and d2's second taps (their bits).
    S(b208 + o, Round(Round(Round(x3520 + D(p_d3b)) + D(p_d2b)) * gain));
    S(b220 + o, Round(Round(Round(x6640 + D(p_d4b)) + D(p_d1b)) * gain));
    StoreW(b216 + o, p_d1b);
    StoreW(b212 + o, p_d2b);

    {  // a12, fed by w212 and a11
      const float tap = a12.Tap();
      float w = Fma(tap, a12.g8, x212);
      w = Round(w + D(p_a11));
      a12.ring.Push(w);
      a12.out = B(Fma(a12.g4, w, tap));
    }
    {  // d4, fed by the mix at 13056 and a12
      const float in = Round(x13056 + D(p_a12));
      const float ta = d4.ring.Tap(d4.delay_a);
      const float tb = d4.ring.Tap(d4.delay_b);
      d4.out_a = B(Round(ta * d4.gain_a));
      d4.out_b = B(Round(d4.gain_b * tb));
      d4.ring.Push(in);
    }
    {  // s10, fed by d4's first tap (its bits)
      const float t = Round(s10_g8 * D(p_d4a));
      const float tap = s10.Tap();
      s10.out = B(Fma(tap, s10_g12, t));
      s10.Shift(p_d4a);
    }
  }

  a1.Save();
  a2.Save();
  s1.Save();
  s2.Save();
  s3.Save();
  d1.Save();
  s4.Save();
  a3.Save();
  a4.Save();
  s5.Save();
  s6.Save();
  s7.Save();
  d2.Save();
  s8.Save();
  a5.Save();
  a6.Save();
  a7.Save();
  a8.Save();
  d3.Save();
  s9.Save();
  a9.Save();
  a10.Save();
  a11.Save();
  a12.Save();
  d4.Save();
  s10.Save();
}

}  // namespace xaudio::reverb_native
