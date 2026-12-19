// XAudio's sample rate converter as plain C++ (resampler.h;
// docs/functions/xaudio-objects.md): Resampler::Process and its dispatch to
// the native kernels (kernels_native.h for any ratio; the equal-rate stereo
// copy, CopyStereo and CopyStereoScalar, below). The input's 16-bit samples
// and the planar float output are in the host's byte order (docs/audio.md,
// "Byte order"); a kernel of the game's own (the lifted ones, not seen in
// play) has its output swapped to the host's order after it.

#include "xaudio/resampler.h"
#include "xaudio/kernels_native.h"
#include "base/fmadds.h"

#include "base/log.h"
#include "c_runtime/math.h"
#include "guest.h"
#include "schema/xaudio_objects.h"
#include "xaudio/ppc_float.h"

#include "base/float_mode.h"
#include "lifted/vector_helpers.h"
#include <simde/x86/sse4.1.h>

#include <atomic>
#include <bit>
#include <climits>
#include <cmath>
#include <cstring>
#include <optional>

namespace xaudio {

using schema::ConverterState;

namespace {

using namespace ppc_float;

double LoadSingle(uint32_t address) {
  return double(guest::LoadFloat(address));
}
uint64_t Ext(uint32_t value) { return uint64_t(int64_t(int32_t(value))); }  // extsw
// A frame count by a byte count (the channels x 2): divwu, 0 for 0 (the
// original traps there; these kernels are picked for one or two channels).
uint32_t Frames(uint32_t bytes, uint32_t channels) {
  const uint32_t divisor = channels << 1;
  return divisor != 0 ? bytes / divisor : 0;
}

// A frame's slots that only these kernels read and write (the integer and
// float moves through memory, the volume words loaded into vector lanes), as
// host bytes in the guest's order: `at` is the byte offset from the first
// slot, a 16-byte-aligned stack address in the original (r1 is kept 16-byte
// aligned), so lvlx's lanes come out the same. Zeroed: the lanes lvlx loads
// from bytes the original never wrote are the ones vspltw leaves out.
struct Slots {
  alignas(16) uint8_t bytes[16] = {};

  void StoreU32(uint32_t at, uint32_t value) {
    value = std::byteswap(value);
    std::memcpy(bytes + at, &value, 4);
  }
  uint32_t LoadU32(uint32_t at) const {
    uint32_t value;
    std::memcpy(&value, bytes + at, 4);
    return std::byteswap(value);
  }
  void StoreU64(uint32_t at, uint64_t value) {
    StoreU32(at, uint32_t(value >> 32));
    StoreU32(at + 4, uint32_t(value));
  }
  uint64_t LoadU64(uint32_t at) const { return (uint64_t(LoadU32(at)) << 32) | LoadU32(at + 4); }
  void StoreFloat(uint32_t at, float value) { StoreU32(at, std::bit_cast<uint32_t>(value)); }
  // lvlx at the slot `at` (within the first 16 bytes).
  Vec Lvlx(uint32_t at) const {
    return simde_mm_shuffle_epi8(
        simde_mm_load_si128(reinterpret_cast<const Vec*>(bytes)),
        simde_mm_load_si128(reinterpret_cast<const Vec*>(&vector_helpers::VectorMaskL[at * 16])));
  }
};

// The end of each kernel: the position (+8, at most the end), the frames
// written (+28, at most the output's) from the input and output pointers.
void StorePositions(uint32_t state, uint64_t input, uint64_t output) {
  const ConverterState s(state);
  const uint32_t channels = s.channels();
  const uint32_t frames = Frames(uint32_t(input - s.input()), channels);
  const uint32_t end = s.input_end();
  s.set_position(frames < end ? frames : end);
  const uint32_t written = uint32_t(output - s.output()) >> 2;
  const uint32_t limit = s.output_frames();
  s.set_frames_written(written < limit ? written : limit);
}

}  // namespace


// --- The kernels for any ratio (entries 81 and 82, 6 and 7) ---
//
// Native code (kernels_native.h): the vector paths (sub_8246E208,
// sub_8246E4C8, 8 frames a pass) and the scalar ones (sub_82473E48,
// sub_82474188, a frame at a time: entries 6 and 7, and the vector paths'
// fallback). The translated kernels were removed when the mix buffers went
// to the host's byte order (docs/audio.md, "Byte order").

namespace {

// The rest of the converter's output zeroed (each channel, from the frames
// written) and counted written, so the codec's loop ends: for a kernel that
// couldn't run (its memory not plain host memory, or an input past 256 K
// frames; not seen).
void Silence(const ConverterState& s, const char* kernel) {
  static std::atomic<int> logged{0};
  if (logged.fetch_add(1) < 4) {
    ITC_LOG_ERROR("xaudio: {} couldn't run (converter {:08X}); its output left silent", kernel,
                  s.address);
  }
  const uint32_t written = s.frames_written();
  const uint32_t frames = s.output_frames();
  if (written >= frames || frames > 256) {
    return;
  }
  const uint32_t channels = s.channels();
  for (uint32_t c = 0; c < channels && c < 8; c++) {
    if (uint8_t* p = guest::PlainRange(s.output() + c * 1024 + written * 4, (frames - written) * 4)) {
      std::memset(p, 0, (frames - written) * 4);
    }
  }
  s.set_frames_written(frames);
}

template <bool stereo>
uint64_t Scalar(uint32_t state) {
  const std::optional<uint64_t> done = stereo ? kernels_native::ResampleStereoScalar(state)
                                              : kernels_native::ResampleMonoScalar(state);
  if (done) [[likely]] {
    return *done;
  }
  Silence(ConverterState(state), stereo ? "the stereo resampler" : "the mono resampler");
  return state;
}

// sub_8247E188 and sub_8247E260 (the same steps over their two paths): the
// vector path when the output (+20 + 4 x +28) is 16-byte aligned, the
// frames left (+24 - +28) a multiple of 8, the last input frame's index
// (+4 - +8 - 1) past the position's end (+44 x the frames + +48) and the
// fraction not below 0.0 (the float at 0x82000A34); else the scalar path.
template <bool stereo>
uint64_t Resample(uint32_t state, uint32_t sp) {
  const ConverterState s(state);
  Slots slots;  // the original's frame (112 bytes) +80 to +95
  HeldMode mode;
  mode.Scalar();
  const uint64_t written = s.frames_written();
  const double f13 = double(s.fraction());
  const uint64_t frames = s.output_frames();
  const uint64_t position = s.position();
  uint64_t r5 = uint64_t(uint32_t(written) << 2);
  const uint32_t channels = s.channels();
  const uint64_t r6 = frames - written;
  const uint64_t end = s.input_end();
  const int64_t offset = int64_t(int32_t(channels)) * int64_t(int32_t(uint32_t(position)));
  const uint64_t input = s.input();
  const uint64_t output = s.output();
  const uint64_t r4 = end - position;
  const uint64_t r3 = uint64_t(uint32_t(uint64_t(offset)) << 1) + input;
  r5 = r5 + output;
  bool vector = (((uint32_t(r6) & 7) | uint32_t(r5)) & 0xF) == 0;
  if (vector) {
    const uint64_t left = Ext(uint32_t(r6));
    const double ratio = double(s.ratio());
    const uint64_t last = Ext(uint32_t(r4 - 1));
    slots.StoreU64(0, left);
    slots.StoreU64(8, last);
    double f12 = double(int64_t(slots.LoadU64(0)));
    double f11 = double(int64_t(slots.LoadU64(8)));
    f12 = double(float(f12));
    f11 = double(float(f11));
    const double reach = double(float(base::Fma(ratio, f12, f13)));
    vector = f11 > reach && !(f13 < LoadSingle(0x82000A34));
  }
  (void)sp;
  if (vector) {
    const std::optional<uint64_t> done =
        stereo ? kernels_native::ResampleStereoVector(state, r3, r5, r6)
               : kernels_native::ResampleMonoVector(state, r3, r5, r6);
    if (done) [[likely]] {
      return *done;
    }
  }
  return Scalar<stereo>(state);
}

}  // namespace

uint64_t ResampleMono(uint32_t state, uint32_t sp) {
  ITC_NATIVE_RUNNING("sub_8247E188 the mono resampler");
  return Resample<false>(state, sp);
}

uint64_t ResampleStereo(uint32_t state, uint32_t sp) {
  ITC_NATIVE_RUNNING("sub_8247E260 the stereo resampler");
  return Resample<true>(state, sp);
}

// sub_82473E48 (entry 6) and sub_82474188 (entry 7): a frame at a time,
// linear between the input frame at the position and the next (the last
// input frame kept at +52, and +56 for the second channel, for a position
// before the first), the volume ramp added a frame at a time.
uint64_t ResampleMonoScalar(uint32_t state, uint32_t /*sp*/) {
  ITC_NATIVE_RUNNING("sub_82473E48 the mono resampler's scalar path");
  return Scalar<false>(state);
}
uint64_t ResampleStereoScalar(uint32_t state, uint32_t /*sp*/) {
  ITC_NATIVE_RUNNING("sub_82474188 the stereo resampler's scalar path");
  return Scalar<true>(state);
}

// --- Equal rates (entries 107 and 32) ---
//
// Native code, not translated: a 16-bit stereo input copied to the planar
// float output, each sample x 2^-15 x its frame's volume. No MXCSR changes
// and no stack slots. The samples come out as the original's except where a
// volume is below 2^-95 or a product is subnormal (the original flushed
// those to zero); the scalar path's volumes are the vector path's lanes
// rather than a sum a frame at a time, so they can differ from the
// original's in the last bits during a ramp.

namespace {

// The image's constants the vector path's ramp uses.
struct CopyConstants {
  float low_frames[4];  // 0x8204D260: frames 0 to 3's share of the volume step
  float four;           // 0x820021F8: frames 4 to 7's above them (probably 4.0)
};
const CopyConstants& CopyK() {
  static const CopyConstants k = [] {
    CopyConstants c;
    for (int i = 0; i < 4; i++) {
      c.low_frames[i] = guest::LoadFloat(0x8204D260 + 4 * uint32_t(i));
    }
    c.four = guest::LoadFloat(0x820021F8);
    return c;
  }();
  return k;
}

// The volume ramp over a call, 8 frames a pass: frames 0 to 3 at `low`, 4 to
// 7 at low + `four`, `low` stepping by `eight` a pass (the original vector
// path's float steps).
struct CopyRamp {
  alignas(16) float low[4];
  float four;
  float eight;
};
CopyRamp StartCopyRamp(float volume, float step) {
  const CopyConstants& k = CopyK();
  CopyRamp r;
  for (int i = 0; i < 4; i++) {
    r.low[i] = volume + step * k.low_frames[i];
  }
  r.four = step * k.four;
  r.eight = r.four + r.four;
  return r;
}

// `passes` passes of 8 frames: from `in` (32 bytes a pass: left and right
// 16-bit samples) to `left` and `right` (32 bytes a pass each: floats), the
// ramp's `low` moved on; all in the host's byte order. The samples are
// converted with their value in a word's top half on x86 (x 2^16, so the
// scale is 2^-31) and as they are on ARM and in the scalar loop: exact
// either way, and the scale folded into the volume.
void CopyPasses(const uint8_t* in, uint8_t* left, uint8_t* right, uint32_t passes,
                CopyRamp& ramp) {
#if defined(__SSE2__)
  __m128 low = _mm_load_ps(ramp.low);
  const __m128 four = _mm_set1_ps(ramp.four);
  const __m128 eight = _mm_set1_ps(ramp.eight);
  const __m128 scale = _mm_set1_ps(0x1p-31f);
  const __m128i top = _mm_set1_epi32(int32_t(0xFFFF0000u));
  for (uint32_t p = 0; p < passes; p++, in += 32, left += 32, right += 32) {
    const __m128 high = _mm_add_ps(low, four);
    const __m128 volumes[2] = {_mm_mul_ps(low, scale), _mm_mul_ps(high, scale)};
    for (int h = 0; h < 2; h++) {
      // Each frame's word: the left sample in its bottom half, the right in
      // its top; each moved to (or kept in) the top half over zeros.
      const __m128i x = _mm_loadu_si128(reinterpret_cast<const __m128i*>(in + 16 * h));
      const __m128i l = _mm_slli_epi32(x, 16);
      const __m128i r = _mm_and_si128(x, top);
      _mm_storeu_ps(reinterpret_cast<float*>(left + 16 * h), _mm_mul_ps(_mm_cvtepi32_ps(l), volumes[h]));
      _mm_storeu_ps(reinterpret_cast<float*>(right + 16 * h), _mm_mul_ps(_mm_cvtepi32_ps(r), volumes[h]));
    }
    low = _mm_add_ps(low, eight);
  }
  _mm_store_ps(ramp.low, low);
#elif defined(__aarch64__)
  float32x4_t low = vld1q_f32(ramp.low);
  const float32x4_t four = vdupq_n_f32(ramp.four);
  const float32x4_t eight = vdupq_n_f32(ramp.eight);
  const float32x4_t scale = vdupq_n_f32(0x1p-15f);
  const auto store = [](uint8_t* p, float32x4_t v) { vst1q_f32(reinterpret_cast<float*>(p), v); };
  for (uint32_t p = 0; p < passes; p++, in += 32, left += 32, right += 32) {
    // The 8 frames' left samples and right samples, apart.
    const int16x8x2_t x = vld2q_s16(reinterpret_cast<const int16_t*>(in));
    const int16x8_t l = x.val[0];
    const int16x8_t r = x.val[1];
    const float32x4_t volume_low = vmulq_f32(low, scale);
    const float32x4_t volume_high = vmulq_f32(vaddq_f32(low, four), scale);
    store(left, vmulq_f32(vcvtq_f32_s32(vmovl_s16(vget_low_s16(l))), volume_low));
    store(left + 16, vmulq_f32(vcvtq_f32_s32(vmovl_s16(vget_high_s16(l))), volume_high));
    store(right, vmulq_f32(vcvtq_f32_s32(vmovl_s16(vget_low_s16(r))), volume_low));
    store(right + 16, vmulq_f32(vcvtq_f32_s32(vmovl_s16(vget_high_s16(r))), volume_high));
    low = vaddq_f32(low, eight);
  }
  vst1q_f32(ramp.low, low);
#else
  const auto sample = [](const uint8_t* p) {
    int16_t v;
    std::memcpy(&v, p, 2);
    return float(v);
  };
  const auto store = [](uint8_t* p, float v) { std::memcpy(p, &v, 4); };
  for (uint32_t p = 0; p < passes; p++, in += 32, left += 32, right += 32) {
    for (int k = 0; k < 8; k++) {
      const float volume = (k < 4 ? ramp.low[k] : ramp.low[k - 4] + ramp.four) * 0x1p-15f;
      store(left + 4 * k, sample(in + 4 * k) * volume);
      store(right + 4 * k, sample(in + 4 * k + 2) * volume);
    }
    for (int i = 0; i < 4; i++) {
      ramp.low[i] += ramp.eight;
    }
  }
#endif
}

// `frames` frames from the guest's `input` (4 bytes a frame) to `output`
// (left) and output + 1,024 (right), the volume from `volume` by `step` a
// frame. Through host bytes when both ranges are plain host memory, else
// gathered and scattered through guest:: a pass at a time (the bytes as they
// lie).
void CopyStereoFrames(uint32_t input, uint32_t output, uint32_t frames, float volume,
                      float step) {
  CopyRamp ramp = StartCopyRamp(volume, step);
  const uint8_t* in = frames <= 0x10000 ? guest::PlainRange(input, frames * 4) : nullptr;
  uint8_t* out = frames <= 0x10000 ? guest::PlainRange(output, 1024 + frames * 4) : nullptr;
  const uint32_t whole = frames / 8;
  if (in != nullptr && out != nullptr) {
    CopyPasses(in, out, out + 1024, whole, ramp);
    const uint32_t rest = frames % 8;
    if (rest != 0) {
      alignas(16) uint8_t tail_in[32] = {};
      alignas(16) uint8_t tail_left[32], tail_right[32];
      std::memcpy(tail_in, in + whole * 32, rest * 4);
      CopyPasses(tail_in, tail_left, tail_right, 1, ramp);
      std::memcpy(out + whole * 32, tail_left, rest * 4);
      std::memcpy(out + 1024 + whole * 32, tail_right, rest * 4);
    }
    return;
  }
  for (uint32_t done = 0; done < frames; done += 8) {
    const uint32_t count = frames - done < 8 ? frames - done : 8;
    alignas(16) uint8_t pass_in[32] = {};
    alignas(16) uint8_t pass_left[32], pass_right[32];
    for (uint32_t j = 0; j < count; j++) {
      guest::StoreU32At(pass_in + 4 * j, guest::LoadU32(input + 4 * (done + j)));
    }
    CopyPasses(pass_in, pass_left, pass_right, 1, ramp);
    for (uint32_t j = 0; j < count; j++) {
      uint32_t l, r;
      std::memcpy(&l, pass_left + 4 * j, 4);
      std::memcpy(&r, pass_right + 4 * j, 4);
      guest::StoreU32(output + 4 * (done + j), __builtin_bswap32(l));
      guest::StoreU32(output + 1024 + 4 * (done + j), __builtin_bswap32(r));
    }
  }
}

// What both paths start from: the input at the position, the output at the
// frames written, the frames to copy (the input's or the output's left,
// whichever is fewer, as signed words), and the volume's step a frame
// ((+40 - +36) / the output's frames left).
struct CopyCall {
  uint32_t input, output;
  int32_t frames;
  float volume, step;
};
CopyCall StartCopy(const ConverterState& s) {
  const uint32_t position = s.position();
  const uint32_t written = s.frames_written();
  const int32_t available = int32_t(s.input_end() - position);
  const int32_t left = int32_t(s.output_frames() - written);
  const uint32_t offset = uint32_t(int64_t(int32_t(s.channels())) * int64_t(int32_t(position)));
  CopyCall c;
  c.input = (offset << 1) + uint32_t(s.input());
  c.output = (written << 2) + uint32_t(s.output());
  c.frames = available < left ? available : left;
  c.volume = s.volume();
  c.step = (s.target_volume() - c.volume) / float(left);
  return c;
}

}  // namespace

// sub_82478E60: a frame at a time in the original; the volume ends the
// frames' steps on (the sum a frame at a time in the original).
uint64_t CopyStereoScalar(uint32_t state, uint32_t /*sp*/) {
  const ConverterState s(state);
  ITC_NATIVE_RUNNING("sub_82478E60 the stereo copy's scalar path");
  const CopyCall c = StartCopy(s);
  const uint32_t frames = c.frames > 0 ? uint32_t(c.frames) : 0;
  if (frames != 0) {
    CopyStereoFrames(c.input, c.output, frames, c.volume, c.step);
  }
  StorePositions(state, uint64_t(c.input) + frames * 4, uint64_t(c.output) + frames * 4);
  s.set_volume(c.volume + float(frames) * c.step);
  return state;
}

// sub_8247F558: 8 frames a pass when the frames to copy are a multiple of 8
// and the input and output 16-byte aligned, else sub_82478E60. As in the
// original, the volume is set before the copy to the frames' steps on twice
// over (+36 + 2 x frames x step; the scalar path takes them once).
uint64_t CopyStereo(uint32_t state, uint32_t sp) {
  const ConverterState s(state);
  ITC_NATIVE_RUNNING("sub_8247F558 the stereo copy");
  const CopyCall c = StartCopy(s);
  if (((uint32_t(c.frames & 7) | c.output | c.input) & 0xF) != 0) {
    return CopyStereoScalar(state, sp - 160);
  }
  const double twice = double(float(double(int64_t(int32_t(uint32_t(c.frames) << 1)))));
  s.set_volume(float(base::Fma(twice, double(c.step), double(c.volume))));
  const uint32_t frames = c.frames > 0 ? uint32_t(c.frames) : 0;
  if (frames != 0) {
    CopyStereoFrames(c.input, c.output, frames, c.volume, c.step);
  }
  StorePositions(state, uint64_t(c.input) + frames * 4, uint64_t(c.output) + frames * 4);
  return state;
}

namespace {
// The frames a lifted kernel wrote (from `before` to the frames written, each
// channel) byte-swapped in place.
void SwapToHost(const ConverterState& s, uint32_t before) {
  const uint32_t after = s.frames_written();
  if (after <= before || after > 256) {
    return;
  }
  const uint32_t count = after - before;
  for (uint32_t c = 0; c < s.channels() && c < 8; c++) {
    uint8_t* p = guest::PlainRange(s.output() + c * 1024 + before * 4, count * 4);
    if (p == nullptr) {
      continue;
    }
    for (uint32_t i = guest::SwapWords(p, p, count); i < count; i++) {
      uint32_t v;
      std::memcpy(&v, p + 4 * i, 4);
      v = __builtin_bswap32(v);
      std::memcpy(p + 4 * i, &v, 4);
    }
  }
}
}  // namespace

uint64_t ResamplerProcess(uint32_t state, uint32_t frame, const GuestCall& call) {
  const ConverterState s(state);
  ITC_NATIVE_RUNNING("sub_8246F140 Resampler::Process");
  const uint32_t end = s.input_end();
  const uint32_t start = s.position();
  if (!(start < end)) {
    return 0;
  }
  if (!(s.frames_written() < s.output_frames())) {
    return 0;
  }
  const uint32_t changed = s.changed();
  if (changed != 0) {
    if ((changed & 3) != 0) {
      Slots slots;  // the caller's frame +80 to +95 (Framed's 128 bytes)
      Mode mode;
      const uint32_t out_rate = s.output_rate();
      const uint32_t in_rate = s.input_rate();
      const uint32_t flags = s.flags();
      slots.StoreU64(0, in_rate);
      slots.StoreU64(8, out_rate);
      mode.Scalar();
      double f0 = double(int64_t(slots.LoadU64(0)));
      double f13 = double(int64_t(slots.LoadU64(8)));
      f0 = double(float(f0));
      f13 = double(float(f13));
      f0 = double(float(f0 / f13));
      s.set_ratio(float(f0));
      // The case: 3 any ratio, 4 equal rates, 5 two to one (with flags bit
      // 0); 3 less with bit 7 (the scalar set).
      const uint64_t scalar = (flags & 0x80) != 0 ? 0xFFFFFFFFFFFFFFFDull : 0;
      uint64_t kind = scalar + 3;
      if ((flags & 1) != 0) {
        if (in_rate == out_rate) {
          kind = scalar + 4;
        } else if (uint32_t(in_rate << 1) == out_rate) {
          kind = scalar + 5;
        }
      }
      const uint64_t channels = s.channels();
      const uint64_t format = s.format();
      uint64_t code = 0;
      switch (uint32_t(channels - 1)) {
        case 0:
        case 1:
        case 3:
        case 5:
          code = (uint32_t(channels) >> 1) + 1;
          break;
        default:
          break;
      }
      uint64_t index = kind * 5 + format;
      index = index * 5 + code;
      const uint32_t entry = uint32_t(index << 2) + schema::XaudioObjectsGlobals::resampler_kernels_address();
      s.set_kernel(guest::LoadU32(entry));
    }
    s.set_changed(0);
  }
  const uint32_t kernel = s.kernel();
  switch (kernel) {
    case 0x8247E188:
      ResampleMono(state, frame);
      break;
    case 0x8247E260:
      ResampleStereo(state, frame);
      break;
    case 0x8247F558:
      CopyStereo(state, frame);
      break;
    case 0x82473E48:
      ResampleMonoScalar(state, frame);
      break;
    case 0x82474188:
      ResampleStereoScalar(state, frame);
      break;
    case 0x82478E60:
      CopyStereoScalar(state, frame);
      break;
    default: {
      // A kernel of the game's own (lifted; none seen in play): its output
      // (big-endian floats) swapped to the host's order after it. Its input
      // is read as the original reads it: right for 8-bit samples, while
      // 16-bit ones are host order now (all of the game's PCM is 16-bit mono
      // and takes the kernels above).
      static std::atomic<int> logged{0};
      if (logged.fetch_add(1) < 4) {
        ITC_LOG_WARN("xaudio: the resampler's kernel {:08X} (lifted) ran; format {}, {} "
                        "channels",
                        kernel, uint32_t(s.format()), uint32_t(s.channels()));
      }
      const uint32_t before = s.frames_written();
      Regs regs;
      regs.r[regs.count++] = state;
      regs.sp = frame;
      call(kernel, 0x8246F2DC, regs);
      SwapToHost(s, before);
      break;
    }
  }
  return uint64_t(s.position()) - uint64_t(start);
}

}  // namespace xaudio
