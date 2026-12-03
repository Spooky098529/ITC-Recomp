// XAudio's reverb core (ReverbCore::Process, sub_82463B90) as native code:
// its delay lines, all-passes, filters and mixes as loops over host bytes,
// in place of the translated schedule (reverb_core.cpp, reverb_stages.cpp:
// the 360's registers, spills and guest addresses), with the same float
// operations in the same order, so the results are the same bit for bit
// (--check_reverb_native runs both and compares).
//
// The core (309,712 bytes, in the heap), the original's stack frame and the
// input and output buffers stay in the guest's byte order (big endian): the
// game's memory, and the buffers the parts hand each other in the frame. Each
// part reaches them through host pointers translated once (Ctx).
//
// Built with strict floating point and no contraction (CMakeLists.txt), as
// the translated code: ppc_float.h's Round, Fma and vector operations, and its
// Mode for the flush to zero (off for the scalar unit's work, on for the
// vector unit's).

#pragma once

#include "xaudio/ppc_float.h"

#include <bit>
#include <cstdint>
#include <cstring>

namespace xaudio {

// The translated ReverbCore::Process (reverb_core.cpp): the reference the
// native one is checked against, and its fallback.
uint64_t ReverbCoreProcessTranslated(uint64_t core, uint32_t inputs, uint32_t outputs,
                                     uint32_t sp);

namespace reverb_native {

using ppc_float::Vec;

constexpr uint32_t kCoreBytes = 309712;   // schema/xaudio-objects.toml's ReverbCore
constexpr uint32_t kFrameBytes = 17888;   // the original's stwu r1,-17888(r1)
constexpr uint32_t kFrameSpan = kFrameBytes + 64;  // to sp + 64 (the caller's words at sp + 20)
constexpr uint32_t kChannelBytes = 1024;  // 256 frames of one channel, as floats

// Big-endian words and floats at host pointers.
inline uint32_t LoadW(const uint8_t* p) {
  uint32_t v;
  std::memcpy(&v, p, 4);
  return __builtin_bswap32(v);
}
inline void StoreW(uint8_t* p, uint32_t value) {
  const uint32_t v = __builtin_bswap32(value);
  std::memcpy(p, &v, 4);
}
// lfs: the float widened.
inline double LoadF(const uint8_t* p) { return double(std::bit_cast<float>(LoadW(p))); }
// stfs: rounded to a float.
inline void StoreF(uint8_t* p, double value) { StoreW(p, std::bit_cast<uint32_t>(float(value))); }

// lvx and stvx at host pointers (aligned down to 16 bytes, as the guest
// address would be: Ctx's translations keep each address's low four bits).
inline const uint8_t* Align16(const uint8_t* p) {
  return reinterpret_cast<const uint8_t*>(reinterpret_cast<uintptr_t>(p) & ~uintptr_t(15));
}
inline uint8_t* Align16(uint8_t* p) {
  return reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(p) & ~uintptr_t(15));
}
#if defined(ITC_COMPAT_CPU)
[[gnu::always_inline]] inline Vec Lvx(const uint8_t* p) {
  return vector_helpers::ReverseBytesSse2(
      simde_mm_load_si128(reinterpret_cast<const Vec*>(Align16(p))));
}
[[gnu::always_inline]] inline void Stvx(uint8_t* p, Vec value) {
  simde_mm_store_si128(reinterpret_cast<Vec*>(Align16(p)),
                       vector_helpers::ReverseBytesSse2(value));
}
#else
[[gnu::always_inline]] inline Vec Lvx(const uint8_t* p) {
  return simde_mm_shuffle_epi8(
      simde_mm_load_si128(reinterpret_cast<const Vec*>(Align16(p))),
      simde_mm_load_si128(reinterpret_cast<const Vec*>(vector_helpers::VectorMaskL)));
}
[[gnu::always_inline]] inline void Stvx(uint8_t* p, Vec value) {
  simde_mm_store_si128(
      reinterpret_cast<Vec*>(Align16(p)),
      simde_mm_shuffle_epi8(value, simde_mm_load_si128(
                                       reinterpret_cast<const Vec*>(vector_helpers::VectorMaskL))));
}
#endif

// Four frames a vector (the stages without a recurrence from frame to frame
// but their lines'): floats in host order, the lanes in memory order. Each
// scalar step's vector form gives the same float bit for bit, under the same
// mode (the scalar unit's: no flush to zero):
//   Round(a * b), Round(a + b) on floats held as doubles: mulps, addps (the
//     double's result is exact or rounds once more harmlessly: a double holds
//     over twice a float's precision plus two bits);
//   Fma (fmadds' fast path, always taken on floats): a x b + c in doubles,
//     two lanes at a time, rounded to a float (FmaddsV).
namespace simd {

using F4 = simde__m128;

// The four big-endian words of a vector byte-swapped in place.
[[gnu::always_inline]] inline Vec SwapWords(Vec x) {
#if defined(ITC_COMPAT_CPU)
  // Five SSE2 instructions, the shifts pinned (else the compiler sees a byte
  // swap and makes it nine: unpacked to words, reversed, packed again).
  x = simde_mm_or_si128(ppc_float::Pin(simde_mm_slli_epi16(x, 8)),
                        ppc_float::Pin(simde_mm_srli_epi16(x, 8)));
  return simde_mm_shufflehi_epi16(simde_mm_shufflelo_epi16(x, 0xB1), 0xB1);
#else
  return simde_mm_shuffle_epi8(
      x, simde_mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12));
#endif
}
// Four big-endian floats at p (any alignment).
[[gnu::always_inline]] inline F4 Load(const uint8_t* p) {
  return simde_mm_castsi128_ps(SwapWords(simde_mm_loadu_si128(reinterpret_cast<const Vec*>(p))));
}
[[gnu::always_inline]] inline void Store(uint8_t* p, F4 v) {
  simde_mm_storeu_si128(reinterpret_cast<Vec*>(p), SwapWords(simde_mm_castps_si128(v)));
}
// Four floats from four big-endian words (gathered).
[[gnu::always_inline]] inline F4 Gather(const uint8_t* p0, const uint8_t* p1, const uint8_t* p2,
                                        const uint8_t* p3) {
  return simde_mm_castsi128_ps(simde_mm_setr_epi32(int32_t(LoadW(p0)), int32_t(LoadW(p1)),
                                                   int32_t(LoadW(p2)), int32_t(LoadW(p3))));
}
// A float (held as a double) in every lane.
inline F4 Splat(double value) { return simde_mm_set1_ps(float(value)); }
// fmadds on four lanes: a x b (exact in a double) + c, rounded to a double,
// then to a float; mulsd then addsd's operand order (NaNs as theirs).
[[gnu::always_inline]] inline F4 Fmadds(F4 a, F4 b, F4 c) {
  const simde__m128d lo =
      simde_mm_add_pd(simde_mm_mul_pd(simde_mm_cvtps_pd(a), simde_mm_cvtps_pd(b)),
                      simde_mm_cvtps_pd(c));
  const simde__m128d hi = simde_mm_add_pd(
      simde_mm_mul_pd(simde_mm_cvtps_pd(simde_mm_movehl_ps(a, a)),
                      simde_mm_cvtps_pd(simde_mm_movehl_ps(b, b))),
      simde_mm_cvtps_pd(simde_mm_movehl_ps(c, c)));
  return simde_mm_movelh_ps(simde_mm_cvtpd_ps(lo), simde_mm_cvtpd_ps(hi));
}
// [carry, v0, v1, v2]: a stage's outputs a frame late.
[[gnu::always_inline]] inline F4 Late(F4 v, F4 carry) {
  return simde_mm_move_ss(
      simde_mm_castsi128_ps(simde_mm_slli_si128(simde_mm_castps_si128(v), 4)), carry);
}
// Lane 3 in lane 0.
[[gnu::always_inline]] inline F4 Last(F4 v) { return simde_mm_shuffle_ps(v, v, 0xFF); }

}  // namespace simd

// The scalar unit's float work in single precision (the recurrences: the
// network, the low-pass): every operand is a float, so fmuls, fadds and
// fsubs (the double's result rounded to a float) give what the float
// operation gives (a double holds over twice a float's precision plus two
// bits, so rounding twice changes nothing), and fmadds is its fast path
// (base::Fmadds: a x b exact in a double, + c rounded to a double, then to a
// float) without checking that its operands are floats. Round marks where
// the original rounds to a float: the float operation inside it already has.
namespace single {
inline float Round(float value) { return value; }
inline float Fma(float a, float b, float c) {
  return float(double(a) * double(b) + double(c));
}
// lfs and stfs on big-endian bytes.
inline float L(const uint8_t* p) { return std::bit_cast<float>(LoadW(p)); }
inline void S(uint8_t* p, float value) { StoreW(p, std::bit_cast<uint32_t>(value)); }
}  // namespace single

// What every part is handed: the core, the frame and the buffers, each as
// its guest address and its host bytes (translated once by the orchestrator,
// reverb_native_core.cpp, which falls back to the translated code when any
// of them isn't plain host memory with the guest address's low four bits).
struct Ctx {
  uint32_t core = 0;            // the translated code's r30 on entry
  uint8_t* core_bytes = nullptr;  // [core, core + kCoreBytes)
  uint32_t r1 = 0;              // the frame: sp - kFrameBytes
  uint8_t* frame = nullptr;     // [r1, r1 + kFrameSpan)
  // The input channels as the prologue picks them by the core's stereo
  // flag: a (the frame's word at 148, the first early chain's input) and b
  // (the word at 144, the second's). 256 floats each.
  uint32_t input_a = 0, input_b = 0;
  const uint8_t* input_a_bytes = nullptr;
  const uint8_t* input_b_bytes = nullptr;
  // The outputs (256 floats each), as the frame's words at 316, 308, 300
  // and 292 hold them: front left, front right, back left, back right.
  uint32_t front_left = 0, front_right = 0, back_left = 0, back_right = 0;
  uint8_t* front_left_bytes = nullptr;
  uint8_t* front_right_bytes = nullptr;
  uint8_t* back_left_bytes = nullptr;
  uint8_t* back_right_bytes = nullptr;
  // The aligned frame buffers the prologue works out (and stores in the
  // frame's words named): mix = (r1 + 16559) & ~0x7F (the translated
  // code's r31 for the first chain's Delay2048 and the mixing loop);
  // w220 = (r1 + 15391) & ~0x7F, w216 = ((r1 + 14223) & ~0x7F) + 8 (the
  // first chain's Delay1024 outputs); w208 = w204 = (r1 + 9967) & ~0x7F,
  // w212 = ((r1 + 7791) & ~0x7F) + 8 (the second chain's).
  uint32_t mix = 0, w220 = 0, w216 = 0, w208 = 0, w212 = 0;

  // The host bytes of a core offset, and of a guest address in the frame.
  uint8_t* C(uint32_t offset) const { return core_bytes + offset; }
  uint8_t* F(uint32_t address) const { return frame + (address - r1); }
};

// The early chains' stages (reverb_stages.cpp's, on host bytes; same
// arguments in the same order, each guest address as its host bytes).
// reverb_native_filters.cpp:
void LowPass(uint8_t* state, const uint8_t* in, uint8_t* out, uint32_t count);
void Delay512(uint8_t* line, const uint8_t* in, uint8_t* out_a, uint8_t* out_b);
void Delay2048(uint8_t* line, const uint8_t* in, uint8_t* out_a, uint8_t* out_b);
void Delay1024(uint8_t* line, const uint8_t* in, uint8_t* out_a, uint8_t* out_b);
// reverb_native_allpass.cpp:
void AllPass128(uint8_t* state, uint8_t* p);
void AllPass256(uint8_t* state, uint8_t* p);
void AllPass512(uint8_t* state, uint8_t* p);
// Its last output also goes one float past `in` (in + 1024), as the original.
void AllPass512To(uint8_t* state, uint8_t* in, uint8_t* out);
// reverb_native_crossfade.cpp (the translated ones' sp: their own frame
// below it, locals here):
void CrossfadeDelay(uint8_t* state, const uint8_t* in, uint8_t* out);
void CrossfadeDelay256(uint8_t* state, const uint8_t* in, uint8_t* out);

// Process's parts after the prologue, in order:
// reverb_native_mix.cpp: the two chains' taps mixed (reverb_core.cpp's
// "The two chains' taps mixed", 32 passes of 8 frames).
void Mix(const Ctx& c);
// reverb_native_network.cpp: the frame-at-a-time network (256 frames).
void Network(const Ctx& c);
// reverb_native_tail.cpp: the four all-passes, the two crossfading lines and
// the outputs; returns the translated code's r3 (Process's return value).
uint64_t Tail(const Ctx& c);

}  // namespace reverb_native
}  // namespace xaudio
