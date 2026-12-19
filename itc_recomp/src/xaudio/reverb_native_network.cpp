// The reverb core's frame-at-a-time network (reverb_native.h; the translated
// one is reverb_core.cpp's "The frame-at-a-time network (256 frames)").
//
// 26 elements in a row in the core, from +0x28E78 to +0x49130: all-passes
// over rings, two-tap delay lines and one- or two-sample delays with gains.
// Each frame, every element works from the outputs the others left the
// frame before (one frame of latency between any two), so within a frame the
// elements are independent: they run four at a time, in SIMD groups of
// elements with the same shape (below), each group's inputs shuffled from
// the groups' outputs of the frame before. It reads the two chains' mixed
// buffers in the frame (r1 + 6640, 3520, 12016, 13056) and the Delay1024
// outputs (w220, w216, w212, w208), and writes those four in place: the
// tail's inputs.
//
// The groups (a: all-passes, s: short delays, d: two-tap lines; the two
// chains' elements mirror each other, so a group holds mirrored pairs):
//   V1 [a1 a3 a5 a9]    all-passes fed by sums of the short delays' outputs
//   V2 [a2 a4 a8 a12]   all-passes fed by V1's first two and V3's last two
//   V3 [a6 a10 a7 a11]  a6 and a10 three-gain all-passes (output from their
//                       input, not the ring's), a7 and a11 plain
//   S1 [s1 s5 s2 s6], S2 [s3 s7 s4 s8], S3 [s9 s10 - -]
//                       short delays, all one form with gains (some 0 or 1)
//   D  [d1 d2 d3 d4]    two-tap lines
// All-pass:  w = g8 x tap + x; w into the ring; out = g4 x w + tap (a6 and
//            a10: out = g4 x x + g12 x tap).
// Short:     a = gA x tap + in; a shifted in; out = gB x tap + gC x a.
// Two-tap:   out_a = gain_a x tap_a, out_b = gain_b x tap_b; the input
//            into the ring.
//
// Plain float multiplies and adds (no fused multiply-add, and the sums of an
// element's inputs in another order than the original's here and there):
// not the translated code's results bit for bit, within float rounding of
// them. The rings' taps and writes are scalar gathers and scatters; the
// elements' state is kept in vectors across the 256 frames and written back
// once at the end.

#include "xaudio/reverb_native.h"

#include "guest.h"

#include <bit>

namespace xaudio::reverb_native {
namespace {

using simd::F4;

// Big-endian words as they are in memory, swapped four at a time (SwapWords:
// pshufb on x86-64-v2, five SSE2 instructions on compat, NEON on ARM; one
// bswap per word was slower on compat).
inline uint32_t Raw(const uint8_t* p) {
  uint32_t v;
  std::memcpy(&v, p, 4);
  return v;
}
inline void PutRaw(uint8_t* p, uint32_t v) { std::memcpy(p, &v, 4); }
// Four big-endian floats from four addresses.
[[gnu::always_inline]] inline F4 Gather4(const uint8_t* p0, const uint8_t* p1, const uint8_t* p2,
                                         const uint8_t* p3) {
  return simde_mm_castsi128_ps(simd::SwapWords(
      simde_mm_setr_epi32(int32_t(Raw(p0)), int32_t(Raw(p1)), int32_t(Raw(p2)), int32_t(Raw(p3)))));
}
// Four floats to four addresses, big endian.
[[gnu::always_inline]] inline void Scatter4(F4 v, uint8_t* p0, uint8_t* p1, uint8_t* p2,
                                            uint8_t* p3) {
  alignas(16) uint32_t w[4];
  simde_mm_store_si128(reinterpret_cast<Vec*>(w), simd::SwapWords(simde_mm_castps_si128(v)));
  PutRaw(p0, w[0]);
  PutRaw(p1, w[1]);
  PutRaw(p2, w[2]);
  PutRaw(p3, w[3]);
}

inline F4 Add(F4 a, F4 b) { return simde_mm_add_ps(a, b); }
inline F4 Mul(F4 a, F4 b) { return simde_mm_mul_ps(a, b); }
// [a[i], a[j], b[k], b[l]].
#define ITC_PICK(a, b, i, j, k, l) simde_mm_shuffle_ps((a), (b), SIMDE_MM_SHUFFLE(l, k, j, i))

// A float's bits as a float.
inline float D(uint32_t bits) { return std::bit_cast<float>(bits); }

// The four rows of 4 floats transposed (row r's lane c to row c's lane r).
[[gnu::always_inline]] inline void Transpose(F4& r0, F4& r1, F4& r2, F4& r3) {
  const F4 t0 = simde_mm_unpacklo_ps(r0, r1), t1 = simde_mm_unpacklo_ps(r2, r3);
  const F4 t2 = simde_mm_unpackhi_ps(r0, r1), t3 = simde_mm_unpackhi_ps(r2, r3);
  r0 = simde_mm_movelh_ps(t0, t1);
  r1 = simde_mm_movehl_ps(t1, t0);
  r2 = simde_mm_movelh_ps(t2, t3);
  r3 = simde_mm_movehl_ps(t3, t2);
}

// A ring of floats: its write index word, the entries 8 bytes after it.
struct Ring {
  uint8_t* index_word = nullptr;
  uint32_t mask = 0;
  uint32_t index = 0;

  void Init(uint8_t* word, uint32_t m) {
    index_word = word;
    mask = m;
    index = LoadW(word);
  }
  // The entry `delay` frames back.
  const uint8_t* At(uint32_t delay) const {
    return index_word + ((((index - delay) & mask) + 2u) << 2);
  }
  // This frame's entry (the index moved on by Advance).
  uint8_t* Slot() const { return index_word + ((index + 2u) << 2); }
  void Advance() { index = (index + 1u) & mask; }
  void Save() const { StoreW(index_word, index); }
};

// A float in each lane.
inline F4 Set(float a, float b, float c, float d) { return simde_mm_setr_ps(a, b, c, d); }

// Four lanes' floats, out of a vector.
struct Lanes {
  alignas(16) float f[4];
  explicit Lanes(F4 v) { simde_mm_store_ps(f, v); }
};

// Four all-passes. Each lane: an all-pass at `base` (+0 its delay, then its
// gains, its output, the ring's index and the ring; the plain ones' g4 at
// +4, g8 at +8, output at +12, index at +16; the three-gain ones' g12 at
// +12, output at +16, index at +20).
struct AllPasses {
  uint8_t* base[4];
  uint32_t out_offset[4];
  uint32_t delay[4];
  Ring ring[4];
  F4 g4, g8, g12;
  F4 out;  // the last frame's outputs

  void Init(int lane, uint8_t* b, uint32_t mask, bool three, float g[3], float o[4]) {
    base[lane] = b;
    delay[lane] = LoadW(b);
    g[0] = single::L(b + 4);
    g[1] = single::L(b + 8);
    g[2] = three ? single::L(b + 12) : 1.0f;
    out_offset[lane] = three ? 16 : 12;
    o[lane] = single::L(b + out_offset[lane]);
    ring[lane].Init(b + (three ? 20 : 16), mask);
  }
  F4 Tap() const {
    return Gather4(ring[0].At(delay[0]), ring[1].At(delay[1]), ring[2].At(delay[2]),
                   ring[3].At(delay[3]));
  }
  void Push(F4 w) {
    Scatter4(w, ring[0].Slot(), ring[1].Slot(), ring[2].Slot(), ring[3].Slot());
    for (Ring& r : ring) {
      r.Advance();
    }
  }
  void Save() const {
    const Lanes o(out);
    for (int i = 0; i < 4; i++) {
      single::S(base[i] + out_offset[i], o.f[i]);
      ring[i].Save();
    }
  }
};

// Four short delays (or fewer: lanes with no base are zeros). Each: +0's
// low bit picks the sample (0: one frame back, 1: two), its two samples at
// +z and +z + 4, its output at +out.
struct Shorts {
  uint8_t* base[4] = {};
  uint32_t z_offset[4] = {}, out_offset[4] = {};
  F4 two;  // all ones in the lanes two frames back
  F4 z1, z2;
  F4 ga, gb, gc;
  F4 out;

  struct Lane {
    uint8_t* base;
    uint32_t z, out;
    float ga, gb, gc;
  };
  void Init(const Lane (&lanes)[4]) {
    alignas(16) int32_t t[4] = {};
    alignas(16) float a1[4] = {}, a2[4] = {}, o[4] = {}, a[4] = {}, b[4] = {}, c[4] = {};
    for (int i = 0; i < 4; i++) {
      const Lane& l = lanes[i];
      base[i] = l.base;
      if (l.base == nullptr) {
        continue;
      }
      z_offset[i] = l.z;
      out_offset[i] = l.out;
      t[i] = (LoadW(l.base) & 1u) != 0 ? -1 : 0;
      a1[i] = single::L(l.base + l.z);
      a2[i] = single::L(l.base + l.z + 4);
      o[i] = single::L(l.base + l.out);
      a[i] = l.ga;
      b[i] = l.gb;
      c[i] = l.gc;
    }
    two = simde_mm_castsi128_ps(simde_mm_load_si128(reinterpret_cast<const Vec*>(t)));
    z1 = simde_mm_load_ps(a1);
    z2 = simde_mm_load_ps(a2);
    out = simde_mm_load_ps(o);
    ga = simde_mm_load_ps(a);
    gb = simde_mm_load_ps(b);
    gc = simde_mm_load_ps(c);
  }
  [[gnu::always_inline]] void Step(F4 in) {
    const F4 tap = simde_mm_or_ps(simde_mm_and_ps(two, z2), simde_mm_andnot_ps(two, z1));
    const F4 a = Add(Mul(ga, tap), in);
    z2 = z1;
    z1 = a;
    out = Add(Mul(gb, tap), Mul(gc, a));
  }
  void Save() const {
    const Lanes a(z1), b(z2), o(out);
    for (int i = 0; i < 4; i++) {
      if (base[i] != nullptr) {
        single::S(base[i] + z_offset[i], a.f[i]);
        single::S(base[i] + z_offset[i] + 4, b.f[i]);
        single::S(base[i] + out_offset[i], o.f[i]);
      }
    }
  }
};

// Four delay lines with two taps (4096 entries): +0 and +12 the taps'
// delays, +4 and +16 their gains, +8 and +20 their outputs, +24 the index,
// the ring from +32.
struct TwoTaps {
  uint8_t* base[4];
  uint32_t delay_a[4], delay_b[4];
  Ring ring[4];
  F4 gain_a, gain_b;
  F4 out_a, out_b;

  explicit TwoTaps(uint8_t* const (&b)[4]) {
    alignas(16) float ga[4], gb[4], oa[4], ob[4];
    for (int i = 0; i < 4; i++) {
      base[i] = b[i];
      delay_a[i] = LoadW(b[i]);
      delay_b[i] = LoadW(b[i] + 12);
      ga[i] = single::L(b[i] + 4);
      gb[i] = single::L(b[i] + 16);
      oa[i] = single::L(b[i] + 8);
      ob[i] = single::L(b[i] + 20);
      ring[i].Init(b[i] + 24, 0xFFFu);
    }
    gain_a = simde_mm_load_ps(ga);
    gain_b = simde_mm_load_ps(gb);
    out_a = simde_mm_load_ps(oa);
    out_b = simde_mm_load_ps(ob);
  }
  [[gnu::always_inline]] void Step(F4 in) {
    const F4 ta = Gather4(ring[0].At(delay_a[0]), ring[1].At(delay_a[1]), ring[2].At(delay_a[2]),
                          ring[3].At(delay_a[3]));
    const F4 tb = Gather4(ring[0].At(delay_b[0]), ring[1].At(delay_b[1]), ring[2].At(delay_b[2]),
                          ring[3].At(delay_b[3]));
    out_a = Mul(ta, gain_a);
    out_b = Mul(tb, gain_b);
    Scatter4(in, ring[0].Slot(), ring[1].Slot(), ring[2].Slot(), ring[3].Slot());
    for (Ring& r : ring) {
      r.Advance();
    }
  }
  void Save() const {
    const Lanes a(out_a), b(out_b);
    for (int i = 0; i < 4; i++) {
      single::S(base[i] + 8, a.f[i]);
      single::S(base[i] + 20, b.f[i]);
      ring[i].Save();
    }
  }
};

}  // namespace

void Network(const Ctx& c) {
  uint8_t* k = c.core_bytes;
  // The image's two constants: the short delays' feed gain into the two-tap
  // lines (0x82000C34) and the outputs' gain (0x820021E8).
  const float feed = D(guest::LoadU32(0x82000000u + 3124));
  const float gain = D(guest::LoadU32(0x82000000u + 8680));

  // The all-passes: V1 [a1 a3 a5 a9], V2 [a2 a4 a8 a12], V3 [a6 a10 a7 a11].
  AllPasses v1, v2, v3;
  {
    float g[3][4], o[4];
    float gl[3];
    auto init = [&](AllPasses& v, int lane, uint32_t offset, uint32_t mask, bool three) {
      v.Init(lane, k + offset, mask, three, gl, o);
      g[0][lane] = gl[0];
      g[1][lane] = gl[1];
      g[2][lane] = gl[2];
    };
    auto finish = [&](AllPasses& v) {
      v.g4 = Set(g[0][0], g[0][1], g[0][2], g[0][3]);
      v.g8 = Set(g[1][0], g[1][1], g[1][2], g[1][3]);
      v.g12 = Set(g[2][0], g[2][1], g[2][2], g[2][3]);
      v.out = Set(o[0], o[1], o[2], o[3]);
    };
    init(v1, 0, 0x28E78, 0x1FF, false);  // a1
    init(v1, 1, 0x2DF34, 0x1FF, false);  // a3
    init(v1, 2, 0x32FF0, 0x7FF, false);  // a5
    init(v1, 3, 0x3E090, 0x7FF, false);  // a9
    finish(v1);
    init(v2, 0, 0x29690, 0x1FF, false);  // a2
    init(v2, 1, 0x2E74C, 0x1FF, false);  // a4
    init(v2, 2, 0x3903C, 0x3FF, false);  // a8
    init(v2, 3, 0x440DC, 0x3FF, false);  // a12
    finish(v2);
    init(v3, 0, 0x35008, 0x7FF, true);   // a6
    init(v3, 1, 0x400A8, 0x7FF, true);   // a10
    init(v3, 2, 0x37024, 0x7FF, false);  // a7
    init(v3, 3, 0x420C4, 0x7FF, false);  // a11
    finish(v3);
  }

  // The short delays, their gains as the form's gA, gB, gC (the element's
  // offsets as the original reads them).
  uint8_t* const s1 = k + 0x29EA8;
  uint8_t* const s2 = k + 0x29EC0;
  uint8_t* const s3 = k + 0x29EE0;
  uint8_t* const s4 = k + 0x2DF1C;
  uint8_t* const s5 = k + 0x2EF64;
  uint8_t* const s6 = k + 0x2EF7C;
  uint8_t* const s7 = k + 0x2EF9C;
  uint8_t* const s8 = k + 0x32FD8;
  uint8_t* const s9 = k + 0x3E074;
  uint8_t* const s10 = k + 0x49114;
  using single::L;
  Shorts h1, h2, h3;
  // s1, s5: out = tap x g4 + in.  s2, s6: a = g8 x tap + in, out = g12 x
  // tap + g4 x a.
  h1.Init({{s1, 16, 8, 0.0f, L(s1 + 4), 1.0f},
           {s5, 16, 8, 0.0f, L(s5 + 4), 1.0f},
           {s2, 24, 16, L(s2 + 8), L(s2 + 12), L(s2 + 4)},
           {s6, 24, 16, L(s6 + 8), L(s6 + 12), L(s6 + 4)}});
  // s3, s7: a = g12 x tap + in, out = g8 x a.  s4, s8: in shifted in, out =
  // g4 x tap.
  h2.Init({{s3, 20, 4, L(s3 + 12), 0.0f, L(s3 + 8)},
           {s7, 20, 4, L(s7 + 12), 0.0f, L(s7 + 8)},
           {s4, 16, 8, 0.0f, L(s4 + 4), 0.0f},
           {s8, 16, 8, 0.0f, L(s8 + 4), 0.0f}});
  // s9, s10: in shifted in, out = g12 x tap + g8 x in.
  h3.Init({{s9, 20, 4, 0.0f, L(s9 + 12), L(s9 + 8)},
           {s10, 20, 4, 0.0f, L(s10 + 12), L(s10 + 8)},
           {nullptr, 0, 0, 0, 0, 0},
           {nullptr, 0, 0, 0, 0, 0}});

  TwoTaps d({k + 0x29EFC, k + 0x2EFB8, k + 0x3A054, k + 0x450F4});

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

  // The inputs a frame takes, transposed four frames at a time:
  // in1 [w220 w208 w212 w216], in2 [mix 12016, mix 13056, w216, w212].
  alignas(16) F4 in1[256], in2[256];
  for (uint32_t f = 0; f < 256; f += 4) {
    const uint32_t o = 4 * f;
    F4 r0 = simd::Load(b220 + o), r1 = simd::Load(b208 + o), r2 = simd::Load(b212 + o),
       r3 = simd::Load(b216 + o);
    Transpose(r0, r1, r2, r3);
    in1[f] = r0, in1[f + 1] = r1, in1[f + 2] = r2, in1[f + 3] = r3;
    r0 = simd::Load(mix_12016 + o), r1 = simd::Load(mix_13056 + o), r2 = simd::Load(b216 + o),
    r3 = simd::Load(b212 + o);
    Transpose(r0, r1, r2, r3);
    in2[f] = r0, in2[f + 1] = r1, in2[f + 2] = r2, in2[f + 3] = r3;
  }
  // Each frame's two-tap lines' second outputs from the frame before (the
  // tail's inputs, [d1b d2b d3b d4b]), mixed into the buffers after the loop.
  alignas(16) F4 tail[256];

  const F4 zero = simde_mm_setzero_ps();
  const F4 low = simde_mm_castsi128_ps(simde_mm_setr_epi32(-1, -1, 0, 0));
  // [+, -, +, -]: a3's and a9's differences.
  const F4 odd_sign = simde_mm_castsi128_ps(
      simde_mm_setr_epi32(0, int32_t(0x80000000u), 0, int32_t(0x80000000u)));
  const F4 v_feed = Set(feed, feed, 1.0f, 1.0f);

  for (uint32_t f = 0; f < 256; f++) {
    const F4 x1 = in1[f];  // [w220 w208 w212 w216]
    const F4 x2 = in2[f];  // [m12016 m13056 w216 w212]
    tail[f] = d.out_b;

    // Every input from the groups' outputs of the frame before.
    // V1: a1 s10 + s9 + w220, a3 s10 - s9 + w208, a5 s8 + s4 + w212,
    //     a9 s8 - s4 + w216.
    const F4 in_v1 =
        Add(Add(ITC_PICK(h3.out, h2.out, 1, 1, 3, 3),
                simde_mm_xor_ps(ITC_PICK(h3.out, h2.out, 0, 0, 2, 2), odd_sign)),
            x1);
    // V2: a2 a1, a4 a3, a8 w216 + a7, a12 w212 + a11.
    const F4 in_v2 = Add(ITC_PICK(v1.out, v3.out, 0, 1, 2, 3), simde_mm_andnot_ps(low, x2));
    // V3: a6 w216 + a5, a10 w212 + a9, a7 a6, a11 a10.
    const F4 in_v3 = Add(ITC_PICK(v1.out, v3.out, 2, 3, 0, 1), simde_mm_movehl_ps(zero, x2));
    // S1: s1 m12016 + a2, s5 m13056 + a4, s2 s1, s6 s5.
    const F4 in_h1 = Add(ITC_PICK(v2.out, h1.out, 0, 1, 0, 1), simde_mm_and_ps(low, x2));
    // S2: s3 s2, s7 s6, s4 d1a, s8 d2a.  S3: s9 d3a, s10 d4a.
    const F4 in_h2 = ITC_PICK(h1.out, d.out_a, 2, 3, 0, 1);
    const F4 in_h3 = ITC_PICK(d.out_a, d.out_a, 2, 3, 2, 3);
    // D: d1 s3 x feed, d2 s7 x feed, d3 m12016 + a8, d4 m13056 + a12.
    const F4 in_d =
        Add(Mul(ITC_PICK(h2.out, v2.out, 0, 1, 2, 3), v_feed), simde_mm_movelh_ps(zero, x2));

    {  // V1 and V2: plain all-passes.
      const F4 tap1 = v1.Tap(), tap2 = v2.Tap();
      const F4 w1 = Add(Mul(v1.g8, tap1), in_v1);
      const F4 w2 = Add(Mul(v2.g8, tap2), in_v2);
      v1.Push(w1);
      v2.Push(w2);
      v1.out = Add(Mul(v1.g4, w1), tap1);
      v2.out = Add(Mul(v2.g4, w2), tap2);
    }
    {  // V3: a6 and a10's outputs from their input, a7 and a11's from the
       // ring's (their g12 is 1).
      const F4 tap = v3.Tap();
      const F4 w = Add(Mul(v3.g8, tap), in_v3);
      v3.Push(w);
      v3.out = Add(Mul(v3.g4, ITC_PICK(in_v3, w, 0, 1, 2, 3)), Mul(v3.g12, tap));
    }
    h1.Step(in_h1);
    h2.Step(in_h2);
    h3.Step(in_h3);
    d.Step(in_d);
  }

  // The tail's inputs, rewritten in place: w208 and w220 the mixes at 3520
  // and 6640 with two two-tap lines' second taps, scaled; w216 and w212 d1's
  // and d2's second taps.
  const F4 v_gain = simde_mm_set1_ps(gain);
  for (uint32_t f = 0; f < 256; f += 4) {
    const uint32_t o = 4 * f;
    F4 d1b = tail[f], d2b = tail[f + 1], d3b = tail[f + 2], d4b = tail[f + 3];
    Transpose(d1b, d2b, d3b, d4b);
    simd::Store(b208 + o, Mul(Add(Add(simd::Load(mix_3520 + o), d3b), d2b), v_gain));
    simd::Store(b220 + o, Mul(Add(Add(simd::Load(mix_6640 + o), d4b), d1b), v_gain));
    simd::Store(b216 + o, d1b);
    simd::Store(b212 + o, d2b);
  }

  v1.Save();
  v2.Save();
  v3.Save();
  h1.Save();
  h2.Save();
  h3.Save();
  d.Save();
}

#undef ITC_PICK

}  // namespace xaudio::reverb_native
