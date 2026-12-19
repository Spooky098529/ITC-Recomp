// The audio library's XMA object as plain C++ (B2 in
// docs/archived_docs/rexglue-removal.md; the functions in
// docs/functions/audio.md) over our own decoding (audio/xma_stream.h): no
// XMA contexts, registers or hardware. A source voice's XMA object (the XMA
// codec's +184) is an opaque handle (a small block from our allocation
// layer) for an object here, and the voice reaches it only through these
// functions: the XMA voice's plain C++ (audio/xma_voice.h) directly, other
// game code through the entries in src/hooks/xma.cpp. Each stream decodes
// its sound into one flat buffer of 16-bit samples in the host's byte order
// in game memory (the voice's resampler kernels read the samples there),
// and answers "how many ready, where, how many taken" from a position.
// "Ready" is capped at the size of the output ring the object would have
// had, so the voice never sees more than it could on the 360. Lock, wait
// and unlock have nothing to wait for; unlock decodes ahead a step at a
// time, and the reads decode at once only what they'd otherwise lack.
//
// A handle or stream that isn't ours is logged and answers as the entries
// did (`none` below).
//
// --log_xma logs each sound's start, loop and end, and the buffers made.

#pragma once

#include <cstdint>

namespace audio::xma_object {

// XmaObject::Create (sub_8245C650): an object with `count` streams, each
// from a 12-byte description at `descriptions` (sample rate +0, output ring
// samples +4, channels +8); "contexts made" unless `flags` bit 0. Its handle
// to [out]. Returns 0, or 0x8007000E with no memory for the handle.
uint32_t Create(uint32_t count, uint32_t descriptions, uint32_t flags, uint32_t out);
// XmaObject::Destroy (sub_8245C880): its decoded buffers and handle freed.
void Destroy(uint32_t handle);
// XmaObject::ReleaseContexts (sub_8245C8D0, false) and MakeContexts
// (sub_8245D138, true): only the "made" state is kept.
void SetContextsMade(uint32_t handle, bool made);
// sub_8245C948: the "made" state (false for a handle not ours).
bool ContextsMade(uint32_t handle);

// XmaObject::SetInputBuffer (sub_8245C958): starts the sound at `data`
// (`size` bytes); a second one given while one plays waits its turn.
// Returns 0, or 0x80070005 when both are taken (or none: not ours).
uint32_t SetInputBuffer(uint32_t handle, uint32_t stream, uint32_t data, uint32_t size);
// sub_8245CA30: the sound at `address` is still playing or waiting (none:
// false).
bool InputValid(uint32_t handle, uint32_t stream, uint32_t address);
// sub_8245CA90: not both input slots taken (none: false).
bool HasFreeInput(uint32_t handle, uint32_t stream);
// sub_8245CAE0: no sound playing or waiting (none: true).
bool Idle(uint32_t handle, uint32_t stream);
// sub_8245CB38: samples ready from the position (none: 0).
uint32_t Ready(uint32_t handle, uint32_t stream);
// sub_8245CD68: the position's address in the decoded buffer to [address]
// (left alone for none), the samples readable there in one go (none: 0).
uint32_t ReadPosition(uint32_t handle, uint32_t stream, uint32_t* address);
// sub_8245CBB0: takes up to `count` samples; where they were read from to
// [address] (as ReadPosition); returns how many (none: 0).
uint32_t Take(uint32_t handle, uint32_t stream, uint32_t count, uint32_t* address);
// sub_8245D050: samples taken since the sound started (none: 0).
uint32_t Consumed(uint32_t handle, uint32_t stream);
// XmaObject::ResetStream (sub_8245CE98): the sound stopped.
void ResetStream(uint32_t handle, uint32_t stream);
// sub_8245CF60: the error status: none.
inline uint32_t ErrorStatus(uint32_t, uint32_t) { return 0; }
// XmaObject::SetLoopData (sub_8245CF98): the loop's bit offsets (26 bits
// each), the subframes played in the last frame - 1 (2 bits), the
// subframes skipped at the start (3 bits), the count (255 forever).
void SetLoop(uint32_t handle, uint32_t stream, uint32_t start_bit, uint32_t end_bit,
             uint32_t end_subframe, uint32_t skip_subframes, uint32_t count);
// sub_8245D0E0: where playing starts: the frame at bit `bit` (26 bits), less
// `skip` subframes (3 bits).
void SetStart(uint32_t handle, uint32_t stream, uint32_t bit, uint32_t skip);
// XmaObject::Unlock (sub_8245D4D0): each stream decoded ahead a step (at
// most 20 ms a call, toward a second) and a finished sound moved on.
void Unlock(uint32_t handle);

}  // namespace audio::xma_object
