// XAudio's per-sample kernels as native code: the resampler's kernels
// (resampler.cpp's translated ones, sub_8246E208, sub_8246E4C8, sub_82473E48,
// sub_82474188) and the matrix's ramped mix (objects.cpp's MatrixMixRamp,
// sub_82466310), as loops over host bytes with SSE vectors, in place of the
// translated code's register-shaped steps through guest addresses. The same
// float operations in the same order and under the same flush to zero, so
// the results are the same bit for bit; --check_xaudio_kernels runs the
// translated kernel and the native one on the same memory and compares.
//
// The buffers stay in the guest's byte order (big endian): each word is
// byte-swapped on load and store, its lanes kept in memory order (the
// translated code reverses a vector's lanes as lvx does; every operation
// here is lane by lane, so the order only has to be the same for all).

#pragma once

#include <cstdint>
#include <initializer_list>
#include <optional>

namespace xaudio::kernels_native {

// --xaudio_kernels_native and --check_xaudio_kernels.
bool On();
bool Checking();

// A guest range a kernel may write, compared by the check.
struct Region {
  uint32_t guest;
  uint32_t size;
  // The words the kernel writes (bit n: the word at +4n), 0 for all. The
  // others are its inputs, which other threads may set while the check runs
  // (the converter's rates, target volume and changed bits): a call whose
  // inputs changed between the runs isn't compared, and only the written
  // words are put back between them.
  uint32_t written = 0;
};
// The converter state's words the resampler's kernels write: the position
// (+8), the frames written (+28), the volume (+36), the fraction (+48) and
// the kept samples (+52, +56).
constexpr uint32_t kConverterWritten =
    (1u << 2) | (1u << 7) | (1u << 9) | (1u << 12) | (1u << 13) | (1u << 14);

// The check's memory: the regions' bytes before the translated kernel, and
// after it, put back around the native one.
class Snapshot {
 public:
  bool Take(std::initializer_list<Region> regions);  // false: not plain host memory
  void KeepTranslated();   // the regions as the translated kernel left them
  void Restore();          // back to before
  void RestoreTranslated();
  void Compare(const char* name, uint64_t translated, uint64_t native);

 private:
  int count_ = 0;
};

// The native kernel when the flag is on and its memory resolves (native()
// returns nullopt when it doesn't), else the translated one; with the check
// on, both on the same memory, the native one's result kept.
template <class T, class N>
uint64_t Run(const char* name, std::initializer_list<Region> regions, T&& translated,
             N&& native) {
  if (!On()) {
    return translated();
  }
  if (Checking()) [[unlikely]] {
    Snapshot snapshot;
    if (!snapshot.Take(regions)) {
      return translated();
    }
    const uint64_t t = translated();
    snapshot.KeepTranslated();
    snapshot.Restore();
    const std::optional<uint64_t> n = native();
    if (!n) {
      snapshot.RestoreTranslated();
      return t;
    }
    snapshot.Compare(name, t, *n);
    return *n;
  }
  if (const std::optional<uint64_t> n = native()) [[likely]] {
    return *n;
  }
  return translated();
}

// The resampler's vector paths (sub_8246E208, sub_8246E4C8): `input` at the
// position, `output` at the frames written, `frames` left (a multiple of 8).
std::optional<uint64_t> ResampleMonoVector(uint32_t state, uint64_t input, uint64_t output,
                                           uint64_t frames);
std::optional<uint64_t> ResampleStereoVector(uint32_t state, uint64_t input, uint64_t output,
                                             uint64_t frames);
// Their scalar paths (sub_82473E48, sub_82474188), a frame at a time.
std::optional<uint64_t> ResampleMonoScalar(uint32_t state);
std::optional<uint64_t> ResampleStereoScalar(uint32_t state);
// XAudioMatrix::MixRamp (sub_82466310): out += in x the ramped level.
std::optional<uint64_t> MatrixMixRamp(uint64_t out, uint64_t in, uint32_t start, uint32_t step,
                                      uint32_t frames);
// The same from XAudioMatrix::Mix's values (the floats' bits), without its
// frame: the start `level` + `first` x the lanes' constants (0x82000A34,
// 0x82000A30, 0x820021E8, 0x820021E4), stepping by `step` a vector.
std::optional<uint64_t> MatrixMixRampFrom(uint64_t out, uint64_t in, uint32_t first,
                                          uint32_t level, uint32_t step, uint32_t frames);
// XAudioMatrix::Mix's overwrite (its own loop): out = in x the level, from
// MatrixMixRampFrom's values, 256 frames (1,024 bytes each). The level steps
// one vector after another as the original's loop does, so the result is
// the translated loop's bit for bit. False when a channel isn't plain host
// memory or 16-byte aligned (the translated loop then).
bool MatrixMixRampOver(uint32_t out, uint32_t in, uint32_t first, uint32_t level,
                       uint32_t step);

// --xaudio_accumulate_mixes (objects.cpp): MatrixMixRampFrom's 256 frames
// into a sum of the host's own (256 floats in host byte order, 16-byte
// aligned) instead of the guest's channel, `in` the input channel's host
// bytes (1,024, 16-byte aligned); and such a sum added into a guest channel
// (`out`'s host bytes, the same size), out = out + sum.
void MatrixMixRampInto(float* sum, const uint8_t* in, uint32_t first, uint32_t level,
                       uint32_t step);
// The same for a channel's first entry in a stage: sum = in x the level (no
// clear, and no load of the sum).
void MatrixMixRampSet(float* sum, const uint8_t* in, uint32_t first, uint32_t level,
                      uint32_t step);
void AddSum(uint8_t* out, const float* sum);

}  // namespace xaudio::kernels_native
