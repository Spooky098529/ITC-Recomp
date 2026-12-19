// XAudio's per-sample kernels as native code: the resampler's kernels
// (sub_8246E208, sub_8246E4C8, sub_82473E48, sub_82474188) and the matrix's
// ramped mix (objects.cpp's MatrixMixRamp, sub_82466310), as loops over host
// bytes with SSE vectors (simde: SSE4.1 on the main build, SSE2 on compat,
// NEON on ARM). They were translated from the original's vector code and
// keep its float operations in its order; they're the only versions now.
//
// The mix buffers and the input's 16-bit samples are in the host's byte
// order (docs/audio.md, "Byte order"): plain loads and stores, the lanes in
// memory order.

#pragma once

#include <cstdint>
#include <optional>

namespace xaudio::kernels_native {

// The resampler's vector paths (sub_8246E208, sub_8246E4C8): `input` at the
// position, `output` at the frames written, `frames` left (a multiple of 8).
std::optional<uint64_t> ResampleMonoVector(uint32_t state, uint64_t input, uint64_t output,
                                           uint64_t frames);
std::optional<uint64_t> ResampleStereoVector(uint32_t state, uint64_t input, uint64_t output,
                                             uint64_t frames);
// Their scalar paths (sub_82473E48, sub_82474188), a frame at a time.
std::optional<uint64_t> ResampleMonoScalar(uint32_t state);
std::optional<uint64_t> ResampleStereoScalar(uint32_t state);
// XAudioMatrix::MixRamp (sub_82466310): out += in x the ramped level
// (nullopt when a channel isn't plain host memory).
std::optional<uint64_t> MatrixMixRamp(uint64_t out, uint64_t in, uint32_t start, uint32_t step,
                                      uint32_t frames);
// The same from XAudioMatrix::Mix's values (the floats' bits), without its
// frame: the start `level` + `first` x the lanes' constants (0x82000A34,
// 0x82000A30, 0x820021E8, 0x820021E4), stepping by `step` a vector.
std::optional<uint64_t> MatrixMixRampFrom(uint64_t out, uint64_t in, uint32_t first,
                                          uint32_t level, uint32_t step, uint32_t frames);
// XAudioMatrix::Mix's overwrite (its own loop): out = in x the level, from
// MatrixMixRampFrom's values, 256 frames (1,024 bytes each). The level steps
// one vector after another as the original's loop does (the translated
// loop's results bit for bit). False when a channel isn't plain host memory.
bool MatrixMixRampOver(uint32_t out, uint32_t in, uint32_t first, uint32_t level,
                       uint32_t step);

// --xaudio_accumulate_mixes (objects.cpp): MatrixMixRampFrom's 256 frames
// into a sum of the host's own (256 floats in host byte order, 16-byte
// aligned) instead of the guest's channel, `in` the input channel's host
// bytes (1,024); and such a sum added into a guest channel (`out`'s host
// bytes, the same size), out = out + sum.
void MatrixMixRampInto(float* sum, const uint8_t* in, uint32_t first, uint32_t level,
                       uint32_t step);
// The same for a channel's first entry in a stage: sum = in x the level (no
// clear, and no load of the sum).
void MatrixMixRampSet(float* sum, const uint8_t* in, uint32_t first, uint32_t level,
                      uint32_t step);
void AddSum(uint8_t* out, const float* sum);

}  // namespace xaudio::kernels_native
