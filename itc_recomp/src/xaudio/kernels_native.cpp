// XAudio's per-sample kernels as native code (kernels_native.h).

#include "xaudio/kernels_native.h"

#include "base/flags.h"
#include "base/log.h"
#include "c_runtime/math.h"
#include "guest.h"
#include "lifted/vector_helpers.h"
#include "schema/xaudio_objects.h"
#include "xaudio/ppc_float.h"

#include <simde/x86/sse4.1.h>

#include <atomic>
#include <bit>
#include <climits>
#include <cmath>
#include <cstring>
#include <vector>

ITC_FLAG_BOOL(xaudio_kernels_native, true, "Audio",
              "XAudio's resampler and matrix mix kernels as native code (false: the "
              "translated ones)");
ITC_FLAG_BOOL(check_xaudio_kernels, false, "Audio",
              "Run the translated resampler and matrix mix kernels and the native ones on the "
              "same memory each call, and log where they differ (a diagnostic, slow)");

namespace xaudio::kernels_native {

bool On() { return ITC_FLAG(xaudio_kernels_native); }
bool Checking() { return ITC_FLAG(check_xaudio_kernels); }


namespace {

using namespace ppc_float;
using schema::ConverterState;

// --- Host bytes ---

// A guest range's host bytes when it's plain host memory, else nullptr.
uint8_t* Bytes(uint32_t address, uint64_t size) {
  if (size == 0 || size > 0x100000) {
    return nullptr;
  }
  return guest::PlainRange(address, uint32_t(size));
}

int32_t Sample(const uint8_t* p) {  // a big-endian 16-bit sample
  uint16_t v;
  std::memcpy(&v, p, 2);
  return int16_t(__builtin_bswap16(v));
}
void StoreWord(uint8_t* p, uint32_t value) {
  value = __builtin_bswap32(value);
  std::memcpy(p, &value, 4);
}

// The four big-endian words of a vector, byte-swapped in place (the lanes in
// memory order).
[[gnu::always_inline]] inline Vec SwapWords(Vec x) {
#if defined(ITC_COMPAT_CPU)
  // The halfwords' bytes swapped, then the words' halfwords: five SSE2
  // instructions. The shifts pinned, or the compiler sees a byte swap and
  // makes it nine (unpacked to words, reversed, packed again).
  x = simde_mm_or_si128(Pin(simde_mm_slli_epi16(x, 8)), Pin(simde_mm_srli_epi16(x, 8)));
  return simde_mm_shufflehi_epi16(simde_mm_shufflelo_epi16(x, 0xB1), 0xB1);
#else
  return simde_mm_shuffle_epi8(
      x, simde_mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12));
#endif
}
[[gnu::always_inline]] inline Vec Load(const uint8_t* p) {
  return SwapWords(simde_mm_loadu_si128(reinterpret_cast<const Vec*>(p)));
}
[[gnu::always_inline]] inline void Store(uint8_t* p, Vec v) {
  simde_mm_storeu_si128(reinterpret_cast<Vec*>(p), SwapWords(v));
}
Vec Splat(uint32_t bits) { return simde_mm_set1_epi32(int32_t(bits)); }
Vec SplatFloat(double value) { return Splat(std::bit_cast<uint32_t>(float(value))); }
uint32_t Lane0(Vec v) { return uint32_t(simde_mm_cvtsi128_si32(v)); }
// Four guest words as a vector, in memory order.
Vec GuestVector(uint32_t address) {
  return simde_mm_setr_epi32(int32_t(guest::LoadU32(address)), int32_t(guest::LoadU32(address + 4)),
                             int32_t(guest::LoadU32(address + 8)),
                             int32_t(guest::LoadU32(address + 12)));
}

// --- The vector unit's steps, as the translated kernels do them ---

constexpr uint32_t kSample = 0x38000000;    // 2^-15: a 16-bit sample to a float
constexpr uint32_t kFraction = 0x30000000;  // 2^-31: half a 32-bit fraction to a float

Vec SignedToFloat(Vec v, uint32_t scale) {  // vcfsx
  return I(simde_mm_mul_ps(simde_mm_cvtepi32_ps(Pin(v)), simde_mm_castsi128_ps(Splat(scale))));
}
Vec UnsignedToFloat(Vec v, uint32_t scale) {  // vcfux
  return I(simde_mm_mul_ps(vector_helpers::simde_mm_cvtepu32_ps_(Pin(v)),
                           simde_mm_castsi128_ps(Splat(scale))));
}
Vec Reciprocal(Vec v) { return I(simde_mm_div_ps(simde_mm_set1_ps(1), F(v))); }
Vec ToFloat(Vec v) { return I(simde_mm_cvtepi32_ps(Pin(v))); }
template <int bytes>
Vec Sld(Vec a, Vec b) {
  return simde_mm_alignr_epi8(a, b, bytes);
}
// vmsum4fp as the translated code makes it: a's lane 3 replaced by b's,
// then the products of lanes 1 to 3 summed into every lane.
Vec Blend3(Vec a, Vec b) { return I(simde_mm_blend_ps(F(a), simde_mm_permute_ps(F(b), 228), 8)); }
Vec Dot(Vec a, Vec b) { return I(simde_mm_dp_ps(F(a), F(b), 0xEF)); }

// fctidz as the translated code does it.
int64_t ToInt64(double x) {
  return std::isnan(x)           ? int64_t(0x8000000000000000ull)
         : x > double(LLONG_MAX) ? LLONG_MAX
                                 : simde_mm_cvttsd_si64(simde_mm_load_sd(&x));
}

// --- The image's constants the kernels read ---

struct Constants {
  double two_32;        // 0x8204D240: 2^32, the position's fixed point
  double two_minus_32;  // 0x820022B0
  double per_pass;      // 0x82000C34: the volume steps a pass of 8 frames takes
  double one;           // 0x82002250: the scalar paths' fraction unscaled by it
  double sample;        // 0x8204D160: a kept sample's scale
  Vec low_frames;       // 0x8204D260: frames 0 to 3's share of the volume step
  Vec high_frames;      // 0x8204D250: frames 4 to 7's
};
double GuestDouble(uint32_t address) {
  return std::bit_cast<double>((uint64_t(guest::LoadU32(address)) << 32) |
                               guest::LoadU32(address + 4));
}
double GuestSingle(uint32_t address) { return double(guest::LoadFloat(address)); }
const Constants& K() {
  static const Constants k = [] {
    Constants c;
    c.two_32 = GuestDouble(0x8204D240);
    c.two_minus_32 = GuestDouble(0x820022B0);
    c.per_pass = GuestSingle(0x82000C34);
    c.one = GuestDouble(0x82002250);
    c.sample = GuestSingle(0x8204D160);
    c.low_frames = GuestVector(0x8204D260);
    c.high_frames = GuestVector(0x8204D250);
    return c;
  }();
  return k;
}

// The end of each kernel: the position (+8, at most the end) and the frames
// written (+28, at most the output's), from the input and output reached.
void StorePositions(const ConverterState& s, uint64_t input, uint64_t output) {
  const uint32_t divisor = uint32_t(s.channels()) << 1;
  const uint32_t bytes = uint32_t(input - s.input());
  const uint32_t frames = divisor != 0 ? bytes / divisor : 0;
  const uint32_t end = s.input_end();
  s.set_position(frames < end ? frames : end);
  const uint32_t written = uint32_t(output - s.output()) >> 2;
  const uint32_t limit = s.output_frames();
  s.set_frames_written(written < limit ? written : limit);
}

// --- The vector paths: 8 frames a pass ---

// What both channels' passes share: the volume ramp over the frames left
// (+36 to +40, +36 set to +40 at once) and the 32.32 position.
struct Ramp {
  Vec volume_low, volume_high;  // frames 0 to 3's and 4 to 7's volume
  Vec per_pass;                 // their step a pass
  Vec fraction_low, fraction_high;  // the frames' position fractions
  Vec fraction_step;                // their step a pass (8 frames' worth)
  uint64_t position;            // r3: the fraction x 2^32
  uint64_t step;                // the ratio x 2^32
};

// The prologue sub_8246E208 and sub_8246E4C8 share, before any write;
// nullopt when the position or step is out of the range a pass can take.
std::optional<Ramp> StartRamp(const ConverterState& s, uint64_t frames, double& delta_frame) {
  const Constants& k = K();
  const double ratio = double(s.ratio());
  const double fraction = double(s.fraction());
  const int64_t position = ToInt64(fraction * k.two_32);
  const int64_t step = ToInt64(ratio * k.two_32);
  if (position < 0 || step < 0 || step > (int64_t(1) << 40)) {
    return std::nullopt;
  }
  const double volume = double(s.volume());
  const double target = double(s.target_volume());
  const double frames_f = Round(double(int64_t(int32_t(uint32_t(frames)))));
  delta_frame = Round(Round(target - volume) / frames_f);
  const double delta_pass = Round(delta_frame * k.per_pass);
  Ramp r;
  r.position = uint64_t(position);
  r.step = uint64_t(step);
  const Vec start = Splat(guest::LoadU32(s.volume_address()));
  const Vec delta = SplatFloat(delta_frame);
  r.per_pass = SplatFloat(delta_pass);
  const uint32_t f = uint32_t(position), st = uint32_t(step);
  r.fraction_low = simde_mm_setr_epi32(int32_t(f), int32_t(f + st), int32_t(f + 2 * st),
                                       int32_t(f + 3 * st));
  r.fraction_high = simde_mm_add_epi32(r.fraction_low, Splat(4 * st));
  r.fraction_step = Splat(8 * st);
  Mode mode;
  mode.Vector();
  r.volume_low = Add(start, Mul(delta, k.low_frames));
  r.volume_high = Add(start, Mul(delta, k.high_frames));
  return r;
}

// The input's bytes a run of `passes` passes reads: the last frame's index
// and the one after it, at `stride` bytes a frame.
uint64_t InputBytes(const Ramp& r, uint64_t passes, uint32_t stride) {
  const unsigned __int128 last =
      (unsigned __int128)r.position + (unsigned __int128)r.step * (passes * 8 - 1);
  const uint64_t index = uint64_t(last >> 32);
  return index > 0x10000 ? 0 : (index + 2) * stride;
}

// The epilogue: the fraction left (+48) and the positions; returns __ultod's
// double as the original's r3.
uint64_t FinishRamp(const ConverterState& s, uint64_t position, uint64_t input_end,
                    uint64_t output_end) {
  StorePositions(s, input_end, output_end);
  const double low = c_runtime::U64ToDouble(position & 0xFFFFFFFF);
  Mode mode;
  mode.Scalar();
  s.set_fraction(float(Round(low * K().two_minus_32)));
  return std::bit_cast<uint64_t>(low);
}

// One channel's 8 frames: linear between each frame's sample (a) and the next
// (b) by its fraction, times its volume.
struct Eight {
  Vec low, high;
};
[[gnu::always_inline]] inline Eight Interpolate(const int32_t* a, const int32_t* b,
                                                Vec fraction_low, Vec fraction_high,
                                                Vec volume_low, Vec volume_high) {
  const Vec a_low = SignedToFloat(simde_mm_setr_epi32(a[0], a[1], a[2], a[3]), kSample);
  const Vec b_low = SignedToFloat(simde_mm_setr_epi32(b[0], b[1], b[2], b[3]), kSample);
  const Vec a_high = SignedToFloat(simde_mm_setr_epi32(a[4], a[5], a[6], a[7]), kSample);
  const Vec b_high = SignedToFloat(simde_mm_setr_epi32(b[4], b[5], b[6], b[7]), kSample);
  const Vec weighted_low = Mul(fraction_low, volume_low);
  const Vec weighted_high = Mul(fraction_high, volume_high);
  return {Madd(Sub(b_low, a_low), weighted_low, Mul(a_low, volume_low)),
          Madd(Sub(b_high, a_high), weighted_high, Mul(a_high, volume_high))};
}

template <bool stereo>
std::optional<uint64_t> ResampleVector(uint32_t state, uint64_t input, uint64_t output,
                                       uint64_t frames) {
  if (int32_t(uint32_t(frames)) <= 0 || (output & 15) != 0) {
    return std::nullopt;
  }
  const ConverterState s(state);
  Mode mode;
  mode.Scalar();
  double delta_frame = 0;
  const std::optional<Ramp> ramp = StartRamp(s, frames, delta_frame);
  if (!ramp) {
    return std::nullopt;
  }
  const uint64_t passes = (uint32_t(frames) + 7) / 8;
  constexpr uint32_t kStride = stereo ? 4 : 2;
  const uint64_t in_bytes = InputBytes(*ramp, passes, kStride);
  const uint8_t* in = Bytes(uint32_t(input), in_bytes);
  uint8_t* out = Bytes(uint32_t(output), (stereo ? 1024 : 0) + passes * 32);
  if (in == nullptr || out == nullptr) {
    return std::nullopt;
  }
  // The volume moves to the target at once (the ramp's start kept above).
  guest::StoreU32(s.volume_address(), guest::LoadU32(s.target_volume_address()));
  Ramp r = *ramp;
  uint64_t position = r.position;
  mode.Vector();
  for (uint64_t pass = 0; pass < passes; pass++) {
    int32_t a[8], b[8], a2[8], b2[8];  // a, b: left (or mono); a2, b2: right
    for (int k = 0; k < 8; k++) {
      const uint8_t* p = in + uint32_t(position >> 32) * kStride;
      position += r.step;
      if constexpr (stereo) {
        a[k] = Sample(p);
        a2[k] = Sample(p + 2);
        b[k] = Sample(p + 4);
        b2[k] = Sample(p + 6);
      } else {
        a[k] = Sample(p);
        b[k] = Sample(p + 2);
      }
    }
    const Vec fraction_low = UnsignedToFloat(simde_mm_srli_epi32(r.fraction_low, 1), kFraction);
    const Vec fraction_high =
        UnsignedToFloat(simde_mm_srli_epi32(r.fraction_high, 1), kFraction);
    uint8_t* o = out + pass * 32;
    if constexpr (stereo) {
      const Eight right =
          Interpolate(a2, b2, fraction_low, fraction_high, r.volume_low, r.volume_high);
      Store(o + 1024, right.low);
      Store(o + 1040, right.high);
    }
    const Eight left = Interpolate(a, b, fraction_low, fraction_high, r.volume_low, r.volume_high);
    Store(o, left.low);
    Store(o + 16, left.high);
    r.volume_low = Add(r.volume_low, r.per_pass);
    r.volume_high = Add(r.volume_high, r.per_pass);
    r.fraction_low = simde_mm_add_epi32(r.fraction_low, r.fraction_step);
    r.fraction_high = simde_mm_add_epi32(r.fraction_high, r.fraction_step);
  }
  const uint64_t input_end = uint64_t(uint32_t(position >> 32) * kStride) + input;
  return FinishRamp(s, position, input_end, output + passes * 32);
}

// --- The scalar paths: a frame at a time ---

#if defined(ITC_COMPAT_CPU)
// itc-compat's route (SSE2 only): simde emulates dp_ps, blend_ps, alignr and
// vsr's insert_ps there with many instructions each, while only lane 0 of
// the frame's sum is kept. The same values worked out as floats: every lane
// of a, b, the volume and the fraction's bits is the same, so
//   vsr's lanes 0 and 1: g = (f >> 1) | (f << 31) (the next lane's low bit);
//   the weights: (volume, volume, fraction x -volume, fraction x volume);
//   Blend3: (a, a, a, b);
//   dp_ps with mask 0xEF: (0 + p1) + (p2 + p3), with p1 to p3 the products
//     of lanes 1 to 3. simde's SSE2 dp_ps is a loop summing lane by lane,
//     but its pragma (clang loop vectorize) lets the compiler reorder it, and
//     in the translated kernel it's vectorized as the pairwise sum the
//     hardware's dpps makes (checked in the executable; a test program that
//     inlined it otherwise summed in order).
// The same float operations under the same mode, so the same bits
// (--check_xaudio_kernels, against the translated kernel through simde).
struct FrameWeights {
  float volume, low, high;  // the weights' lanes 1, 2 and 3
};
inline float LaneFloat(Vec v) { return simde_mm_cvtss_f32(simde_mm_castsi128_ps(v)); }
// vector_helpers::simde_mm_cvtepu32_ps_ on one lane: values with the top bit
// set by its integer route, the others converted as signed.
inline float UnsignedToFloatLane(uint32_t x) {
  if (int32_t(x) < 0) {
    const int32_t bits = (int32_t(x + 127u + ((x >> 8) & 1u)) >> 8) + 0x4F800000;
    return std::bit_cast<float>(bits);
  }
  return float(int32_t(x));
}
[[gnu::always_inline]] inline FrameWeights Weights(Vec fraction_bits, Vec volume) {
  const uint32_t f = Lane0(fraction_bits);
  const uint32_t g = (f >> 1) | (f << 31);
  const float fraction = UnsignedToFloatLane(g) * std::bit_cast<float>(kFraction);
  const float v = LaneFloat(volume);
  const float negative = 0.0f - v;
  return {v, fraction * negative, fraction * v};
}
[[gnu::always_inline]] inline uint32_t Frame(Vec a, Vec b, FrameWeights w) {
  const float sa = LaneFloat(a), sb = LaneFloat(b);
  const float low = 0.0f + sa * w.volume;
  const float high = sa * w.low + sb * w.high;
  return std::bit_cast<uint32_t>(low + high);
}
#else
// A frame's output: linear between `a` and `b` (sample vectors, every lane the
// sample) by `fraction` (the position's bits, every lane), times `volume`, as
// the translated code makes it with vmsum4fp.
[[gnu::always_inline]] inline uint32_t Frame(Vec a, Vec b, Vec weights) {
  return Lane0(Dot(Blend3(a, b), weights));
}
// The weights a frame's two samples share: the fraction's bits shifted right
// as one 128-bit value (vsr: each lane takes the low bit of the next), then
// (volume, volume, -volume x fraction, volume x fraction).
[[gnu::always_inline]] inline Vec Weights(Vec fraction_bits, Vec volume) {
  const Vec fraction = UnsignedToFloat(
      vector_helpers::simde_mm_vsr(fraction_bits, simde_mm_set1_epi8(char(1))), kFraction);
  const Vec negative = Sub(simde_mm_setzero_si128(), volume);
  return Sld<8>(Mul(fraction, Sld<12>(volume, negative)), volume);
}

#endif

template <bool stereo>
std::optional<uint64_t> ResampleScalar(uint32_t state) {
  const ConverterState s(state);
  const Constants& k = K();
  constexpr uint32_t kStride = stereo ? 4 : 2;
  const uint32_t written = s.frames_written();
  const uint64_t out_guest = uint64_t(uint32_t(written << 2)) + s.output();
  const uint32_t position_frames = s.position();
  const int64_t offset = int64_t(int32_t(s.channels())) * int64_t(int32_t(position_frames));
  const uint64_t in_guest = uint64_t(uint32_t(uint64_t(offset)) << 1) + s.input();
  uint64_t left = uint64_t(s.output_frames()) - written;  // r8 (r7 in stereo)
  const uint64_t available = uint64_t(s.input_end()) - position_frames;  // r25
  if (int32_t(uint32_t(left)) <= 0 || uint32_t(left) > 4096 || uint32_t(available) == 0 ||
      uint32_t(available) > 0x10000) {
    return std::nullopt;
  }
  const uint64_t in_bytes = uint64_t(uint32_t(available)) * kStride;
  const uint8_t* in = Bytes(uint32_t(in_guest), in_bytes);
  uint8_t* out = Bytes(uint32_t(out_guest), (stereo ? 1024 : 0) + uint64_t(uint32_t(left)) * 4);
  if (in == nullptr || out == nullptr) {
    return std::nullopt;
  }
  const uint32_t kept = s.last_sample_0_address();
  // A sample at a byte offset from the input: from the host bytes resolved
  // above (every read the loops make lies in them), through guest:: if not.
  const auto at = [&](uint32_t offset) {
    return Splat(uint32_t(offset + 2 <= in_bytes
                              ? Sample(in + offset)
                              : int32_t(int16_t(guest::LoadU16(uint32_t(in_guest) + offset)))));
  };
  Mode mode;
  mode.Vector();
  // The volume's step a frame: (target - volume) / the frames left.
  const Vec volume_start = Splat(guest::LoadU32(s.volume_address()));
  const Vec delta = Mul(Sub(Splat(guest::LoadU32(s.target_volume_address())), volume_start),
                        Reciprocal(ToFloat(Splat(uint32_t(left)))));
  mode.Scalar();
  const double two_32 = double(int64_t(1) << 32);
  const double unscale = k.one / two_32;
  int64_t position = ToInt64(double(s.fraction()) * two_32);  // r11
  const uint64_t step = uint64_t(ToInt64(double(s.ratio()) * two_32));  // r4
  Vec fraction = Splat(uint32_t(position));
  const Vec fraction_step = Splat(uint32_t(step));
  Vec volume = volume_start;
  uint8_t* o = out;
  mode.Vector();
  // Before the first input frame: between the kept one (+52, +56) and it.
  if (position < 0) {
    do {
      if (int32_t(uint32_t(left)) <= 0) {
        break;
      }
      const auto weights = Weights(fraction, volume);
      position = int64_t(uint64_t(position) + step);
      volume = Add(volume, delta);
      fraction = simde_mm_add_epi32(fraction, fraction_step);
      left--;
      if constexpr (stereo) {
        const Vec right = SignedToFloat(at(2), kSample);
        StoreWord(o + 1024, Frame(Splat(guest::LoadU32(kept + 4)), right, weights));
      }
      const Vec first = SignedToFloat(at(0), kSample);
      StoreWord(o, Frame(Splat(guest::LoadU32(kept)), first, weights));
      o += 4;
    } while (position < 0);
  }
  const uint64_t last = available - 1;                       // r24
  const int64_t last_index = int64_t(int32_t(uint32_t(last)));  // r30
  uint64_t index = uint64_t((position >> 32) - (position >> 63));  // r10
  bool ended = false;  // out of output frames inside the loop
  if (int64_t(index) < last_index) {
    do {
      if (int32_t(uint32_t(left)) == 0) {
        ended = true;
        break;
      }
      const uint32_t frame = uint32_t(index) * kStride;
      const auto weights = Weights(fraction, volume);
      position = int64_t(uint64_t(position) + step);
      volume = Add(volume, delta);
      fraction = simde_mm_add_epi32(fraction, fraction_step);
      left--;
      if constexpr (stereo) {
        const Vec a = SignedToFloat(at(frame + 2), kSample);
        const Vec b = SignedToFloat(at(frame + kStride + 2), kSample);
        StoreWord(o + 1024, Frame(a, b, weights));
      }
      const Vec a = SignedToFloat(at(frame), kSample);
      const Vec b = SignedToFloat(at(frame + kStride), kSample);
      StoreWord(o, Frame(a, b, weights));
      o += 4;
      index = uint64_t(position >> 32);
    } while (int64_t(index) < last_index);
  }
  if (!ended && int32_t(uint32_t(left)) != 0) {
    if (int64_t(index) == last_index) {
      // The last input frame kept for the next pass (the second channel's
      // first).
      const uint32_t p = uint32_t(last) * kStride;
      index = index + 1;
      mode.Scalar();
      if constexpr (stereo) {
        const int32_t right = int32_t(Lane0(at(p + 2)));
        s.set_last_sample_1(float(Round(Round(double(int64_t(right))) * k.sample)));
      }
      const int32_t first = int32_t(Lane0(at(p)));
      s.set_last_sample_0(float(Round(Round(double(int64_t(first))) * k.sample)));
    } else {
      const int64_t end = int64_t(int32_t(uint32_t(available)));
      if (int64_t(index) > end) {
        position = int64_t(((index - uint64_t(end)) << 32) + uint64_t(position));
      }
    }
  }
  guest::StoreU32(s.volume_address(), Lane0(volume));
  const uint64_t input_end = uint64_t(uint32_t(uint32_t(index) * kStride)) + in_guest;
  position = int64_t(uint64_t(position) - (index << 32));
  mode.Scalar();
  s.set_fraction(float(double(position) * unscale));
  StorePositions(s, input_end, out_guest + uint64_t(o - out));
  return state;
}

// --- The check ---

constexpr int kMaxRegions = 4;
thread_local struct {
  uint8_t* bytes[kMaxRegions];
  Region region[kMaxRegions];
  std::vector<uint8_t> before[kMaxRegions], after[kMaxRegions];
} t_check;
std::atomic<uint64_t> g_calls{0}, g_differed{0};
std::atomic<int> g_logged{0};

}  // namespace

bool Snapshot::Take(std::initializer_list<Region> regions) {
  count_ = 0;
  for (const Region& r : regions) {
    uint8_t* p = Bytes(r.guest, r.size);
    if (p == nullptr || count_ == kMaxRegions) {
      return false;
    }
    t_check.bytes[count_] = p;
    t_check.region[count_] = r;
    t_check.before[count_].assign(p, p + r.size);
    count_++;
  }
  return true;
}

void Snapshot::KeepTranslated() {
  for (int i = 0; i < count_; i++) {
    t_check.after[i].assign(t_check.bytes[i], t_check.bytes[i] + t_check.region[i].size);
  }
}

namespace {
bool Written(const Region& r, uint32_t at) { return r.written == 0 || ((r.written >> (at / 4)) & 1) != 0; }
// The written words of `from` copied over `to`.
void CopyWritten(const Region& r, uint8_t* to, const uint8_t* from) {
  if (r.written == 0) {
    std::memcpy(to, from, r.size);
    return;
  }
  for (uint32_t at = 0; at + 4 <= r.size; at += 4) {
    if (Written(r, at)) {
      std::memcpy(to + at, from + at, 4);
    }
  }
}
std::atomic<uint64_t> g_raced{0};
}  // namespace

void Snapshot::Restore() {
  for (int i = 0; i < count_; i++) {
    CopyWritten(t_check.region[i], t_check.bytes[i], t_check.before[i].data());
  }
}

void Snapshot::RestoreTranslated() {
  for (int i = 0; i < count_; i++) {
    CopyWritten(t_check.region[i], t_check.bytes[i], t_check.after[i].data());
  }
}

void Snapshot::Compare(const char* name, uint64_t translated, uint64_t native) {
  // Inputs another thread changed while the two ran: not comparable.
  for (int i = 0; i < count_; i++) {
    const Region& r = t_check.region[i];
    for (uint32_t at = 0; at + 4 <= r.size; at += 4) {
      if (Written(r, at)) {
        continue;
      }
      const uint8_t* before = t_check.before[i].data() + at;
      if (std::memcmp(before, t_check.after[i].data() + at, 4) != 0 ||
          std::memcmp(before, t_check.bytes[i] + at, 4) != 0) {
        g_raced++;
        return;
      }
    }
  }
  bool differed = translated != native;
  if (differed && g_logged++ < 40) {
    ITC_LOG_ERROR("xaudio kernels check: {} returned {:016X} translated, {:016X} native", name,
                  translated, native);
  }
  for (int i = 0; i < count_; i++) {
    const Region& r = t_check.region[i];
    const uint8_t* a = t_check.after[i].data();
    const uint8_t* b = t_check.bytes[i];
    uint32_t first = r.size, words = 0;
    for (uint32_t at = 0; at + 4 <= r.size; at += 4) {
      if (Written(r, at) && std::memcmp(a + at, b + at, 4) != 0) {
        first = first == r.size ? at : first;
        words++;
      }
    }
    if (words != 0) {
      differed = true;
      if (g_logged++ < 40) {
        uint32_t x, y, z;
        std::memcpy(&x, a + first, 4);
        std::memcpy(&y, b + first, 4);
        std::memcpy(&z, t_check.before[i].data() + first, 4);
        ITC_LOG_ERROR(
            "xaudio kernels check: {} differs in {} words of region {}, the first at +{} (guest "
            "{:08X}): {:08X} before, {:08X} translated, {:08X} native",
            name, words, i, first, r.guest + first, __builtin_bswap32(z), __builtin_bswap32(x),
            __builtin_bswap32(y));
      }
    }
  }
  const uint64_t calls = ++g_calls;
  const uint64_t bad = differed ? ++g_differed : g_differed.load();
  if (calls % 20000 == 0) {
    ITC_LOG_INFO("xaudio kernels check: {} calls checked, {} differed ({} skipped: inputs set "
                 "by another thread meanwhile)",
                 calls, bad, g_raced.load());
  }
}

std::optional<uint64_t> ResampleMonoVector(uint32_t state, uint64_t input, uint64_t output,
                                           uint64_t frames) {
  return ResampleVector<false>(state, input, output, frames);
}
std::optional<uint64_t> ResampleStereoVector(uint32_t state, uint64_t input, uint64_t output,
                                             uint64_t frames) {
  return ResampleVector<true>(state, input, output, frames);
}
std::optional<uint64_t> ResampleMonoScalar(uint32_t state) { return ResampleScalar<false>(state); }
std::optional<uint64_t> ResampleStereoScalar(uint32_t state) {
  return ResampleScalar<true>(state);
}

namespace {

// out += in x the level, 16 frames a block, the level stepping by
// `per_vector` every 4 frames (MixRamp's loop).
std::optional<uint64_t> RampLoop(uint64_t out, uint64_t in, Vec level0, Vec per_vector,
                                 uint32_t frames, Mode& mode) {
  const uint32_t vectors = frames >> 2;
  if (vectors == 0) {
    return out;
  }
  const uint32_t blocks = ((vectors - 1) >> 2) + 1;  // 16 frames each
  if (((uint32_t(out) | uint32_t(in)) & 15) != 0) {
    return std::nullopt;
  }
  uint8_t* o = Bytes(uint32_t(out), uint64_t(blocks) * 64);
  const uint8_t* i = Bytes(uint32_t(in), uint64_t(blocks) * 64);
  if (o == nullptr || i == nullptr) {
    return std::nullopt;
  }
  mode.Vector();
  const Vec two = Add(per_vector, per_vector);
  Vec level1 = Add(level0, per_vector);
  const Vec three = Add(two, per_vector);
  const Vec four = Add(two, two);
  Vec level2 = Add(level0, two);
  Vec level3 = Add(level0, three);
  for (uint32_t b = 0; b < blocks; b++, o += 64, i += 64) {
    const Vec in0 = Load(i), in1 = Load(i + 16), in2 = Load(i + 32), in3 = Load(i + 48);
    const Vec out0 = Load(o), out1 = Load(o + 16), out2 = Load(o + 32), out3 = Load(o + 48);
    Store(o, Madd(in0, level0, out0));
    Store(o + 16, Madd(in1, level1, out1));
    Store(o + 32, Madd(in2, level2, out2));
    Store(o + 48, Madd(in3, level3, out3));
    level0 = Add(level0, four);
    level1 = Add(level1, four);
    level2 = Add(level2, four);
    level3 = Add(level3, four);
  }
  return in + uint64_t(blocks - 1) * 64;
}

}  // namespace

std::optional<uint64_t> MatrixMixRamp(uint64_t out, uint64_t in, uint32_t start, uint32_t step,
                                      uint32_t frames) {
  Mode mode;
  return RampLoop(out, in, GuestVector(start & ~15u), GuestVector(step & ~15u), frames, mode);
}

namespace {
// The lanes' constants MatrixMix's ramp starts from.
Vec RampConstants() {
  static const Vec constants = simde_mm_setr_epi32(
      int32_t(guest::LoadU32(0x82000A34)), int32_t(guest::LoadU32(0x82000A30)),
      int32_t(guest::LoadU32(0x820021E8)), int32_t(guest::LoadU32(0x820021E4)));
  return constants;
}
}  // namespace

std::optional<uint64_t> MatrixMixRampFrom(uint64_t out, uint64_t in, uint32_t first,
                                          uint32_t level, uint32_t step, uint32_t frames) {
  Mode mode;
  mode.Vector();
  const Vec start = Madd(Splat(first), RampConstants(), Splat(level));
  return RampLoop(out, in, start, Splat(step), frames, mode);
}

std::optional<uint64_t> MatrixMixRamps(const RampEntry* entries, uint32_t count) {
  constexpr uint32_t kBytes = 1024;  // 256 frames
  if (count == 0) {
    return 0;
  }
  if (count > kMaxRampEntries) {
    return std::nullopt;
  }
  // The distinct channels, each entry's indices into them.
  uint8_t* outs[kMaxRampEntries];
  const uint8_t* ins[kMaxRampEntries];
  uint32_t out_guest[kMaxRampEntries], in_guest[kMaxRampEntries];
  uint32_t out_of[kMaxRampEntries], in_of[kMaxRampEntries];
  uint32_t n_out = 0, n_in = 0;
  for (uint32_t e = 0; e < count; e++) {
    const RampEntry& r = entries[e];
    if (((r.out | r.in) & 15) != 0) {
      return std::nullopt;
    }
    uint32_t o = 0;
    while (o < n_out && out_guest[o] != r.out) o++;
    if (o == n_out) {
      outs[n_out] = Bytes(r.out, kBytes);
      if (outs[n_out] == nullptr) return std::nullopt;
      out_guest[n_out++] = r.out;
    }
    uint32_t i = 0;
    while (i < n_in && in_guest[i] != r.in) i++;
    if (i == n_in) {
      ins[n_in] = Bytes(r.in, kBytes);
      if (ins[n_in] == nullptr) return std::nullopt;
      in_guest[n_in++] = r.in;
    }
    out_of[e] = o;
    in_of[e] = i;
  }
  bool overlap = false;
  for (uint32_t o = 0; o < n_out; o++) {
    for (uint32_t i = 0; i < n_in; i++) {
      overlap |= outs[o] < ins[i] + kBytes && ins[i] < outs[o] + kBytes;
    }
  }
  if (overlap) {
    // One pass per entry, as the original.
    std::optional<uint64_t> last;
    for (uint32_t e = 0; e < count; e++) {
      const RampEntry& r = entries[e];
      last = MatrixMixRampFrom(r.out, r.in, r.first, r.level, r.step, 256);
    }
    return last;
  }
  Mode mode;
  mode.Vector();
  // Each entry's four level vectors and its step a block, as RampLoop's.
  Vec level[kMaxRampEntries][4], four[kMaxRampEntries];
  for (uint32_t e = 0; e < count; e++) {
    const RampEntry& r = entries[e];
    const Vec per_vector = Splat(r.step);
    const Vec level0 = Madd(Splat(r.first), RampConstants(), Splat(r.level));
    const Vec two = Add(per_vector, per_vector);
    level[e][0] = level0;
    level[e][1] = Add(level0, per_vector);
    const Vec three = Add(two, per_vector);
    four[e] = Add(two, two);
    level[e][2] = Add(level0, two);
    level[e][3] = Add(level0, three);
  }
  Vec in_v[kMaxRampEntries][4], out_v[kMaxRampEntries][4];
  for (uint32_t at = 0; at < kBytes; at += 64) {
    for (uint32_t i = 0; i < n_in; i++) {
      for (int j = 0; j < 4; j++) in_v[i][j] = Load(ins[i] + at + 16 * j);
    }
    for (uint32_t o = 0; o < n_out; o++) {
      for (int j = 0; j < 4; j++) out_v[o][j] = Load(outs[o] + at + 16 * j);
    }
    for (uint32_t e = 0; e < count; e++) {
      Vec* const ov = out_v[out_of[e]];
      const Vec* const iv = in_v[in_of[e]];
      for (int j = 0; j < 4; j++) {
        ov[j] = Madd(iv[j], level[e][j], ov[j]);
        level[e][j] = Add(level[e][j], four[e]);
      }
    }
    for (uint32_t o = 0; o < n_out; o++) {
      for (int j = 0; j < 4; j++) Store(outs[o] + at + 16 * j, out_v[o][j]);
    }
  }
  return 0;
}

}  // namespace xaudio::kernels_native
