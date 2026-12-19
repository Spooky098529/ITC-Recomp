// The XMA source voice's update as plain C++ (docs/functions/audio.md,
// XmaVoice::Update and its two sides): XAudio's XMA codec (schema
// XmaCodec, xaudio-objects.toml) reading its decoded samples from the XMA
// object (audio/xma_object.h, called directly) into the mix through the
// resampler (xaudio/resampler.h), once a mix frame for each playing XMA
// voice (the music and the menu sounds). The codec and its packet entries
// stay in the 360 layout in game memory, so they're taken by address.
//
// The game's locks are taken as the original takes them: the codec's own
// spin lock (+268) around the whole update, the voice lists' spin lock
// (0x82954F10) around each part that reads the packet queue or the
// converters, both released around the packet-done calls
// (xaudio::SpinTakeAt and SpinReleaseAt). The calls the codec makes through
// its vtables (the codec base's SetFlags and CompletePacket, the codec's
// Stop) run XAudio's plain C++ where the slot holds the game's own
// function, else through `call`.
//
// Mix-buffer samples are only cleared here (order-neutral); the resampler
// writes them in the host's byte order (docs/audio.md, "Byte order").

#pragma once

#include "xaudio/voices.h"

#include <cstdint>

namespace audio::xma_voice {

// XmaVoice::Update (sub_8246C320): `codec` the XMA codec, `iface` the mix
// buffer's interface, `thread` r13, `frame` the original's 208-byte frame
// (the buffer's format is read into its +88). Returns 0; 1 when the voice
// isn't playing or is starved (its output cleared); the buffer's error when
// its format or clear fails.
uint32_t Update(uint32_t codec, uint32_t iface, uint32_t thread, uint32_t frame,
                const xaudio::GuestCall& call);

// The input side (sub_8246B480): finished packets marked done (4) and, but
// for the last one while playing, completed; new packets (0) handed to the
// XMA object with their start and loop, marked 3. `frame` its 224 bytes.
// Returns 1 while a stream still has input (or no free input slot), else 0.
uint32_t InputSide(uint32_t codec, uint32_t thread, uint32_t frame,
                   const xaudio::GuestCall& call);

// The output side (sub_8246BB98), with sample regions (submit mode 2): for
// the first handed-over packet with an end (+32), once its loops have run
// out, a loop from its end - 128 samples to the data's end, once; once every
// stream is idle, the output moves (sub_8245CE10, never seen: logged).
void OutputSide(uint32_t codec, uint32_t thread, const xaudio::GuestCall& call);

}  // namespace audio::xma_voice
