// The audio library's XMA layer (B2 in docs/archived_docs/rexglue-removal.md;
// the functions in docs/functions/audio.md): the entries for the XMA
// object's helpers (their plain C++ in audio/xma_object.cpp, over our own
// decoding: no XMA contexts, registers or hardware) and the XMA voice's
// update (audio/xma_voice.cpp), which the codec's vtable reaches.

#include "guest.h"
#include "hooks/native_entry.h"
#include "hooks/xaudio.h"

#include "audio/xma_object.h"
#include "audio/xma_packets.h"
#include "audio/xma_voice.h"
#include "schema/audio.h"

#include "base/log.h"

namespace xo = audio::xma_object;

// XmaObject::Create (r3 the stream count, r4 their descriptions, 12 bytes
// each: sample rate +0, output ring samples +4, channels +8; r5 flags, bit 0
// = contexts made later; r6 out): the object and its handle.
ITC_NATIVE_ENTRY_ALWAYS(8245C650) {
  ctx.r3.u64 = xo::Create(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32);
}

// XmaObject::Destroy (r3 the object).
ITC_NATIVE_ENTRY_ALWAYS(8245C880) {
  xo::Destroy(ctx.r3.u32);
  ctx.r3.u64 = 0;
}

// XmaObject::ReleaseContexts and MakeContexts: only the "made" state is
// kept (sub_8245C948 reads it).
ITC_NATIVE_ENTRY_ALWAYS(8245C8D0) {
  xo::SetContextsMade(ctx.r3.u32, false);
  ctx.r3.u64 = 0;
}

ITC_NATIVE_ENTRY_ALWAYS(8245D138) {
  xo::SetContextsMade(ctx.r3.u32, true);
  ctx.r3.u64 = 0;
}

ITC_NATIVE_ENTRY_ALWAYS(8245C948) {
  ctx.r3.u64 = xo::ContextsMade(ctx.r3.u32) ? 1 : 0;
}

// XmaObject::SetInputBuffer (object, stream, data, size in bytes).
ITC_NATIVE_ENTRY_ALWAYS(8245C958) {
  ctx.r3.u64 = xo::SetInputBuffer(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32);
}

// (object, stream, address): 1 if a sound at that address is still playing.
ITC_NATIVE_ENTRY_ALWAYS(8245CA30) {
  ctx.r3.u64 = xo::InputValid(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32) ? 1 : 0;
}

// (object, stream): 1 unless both input slots are taken.
ITC_NATIVE_ENTRY_ALWAYS(8245CA90) {
  ctx.r3.u64 = xo::HasFreeInput(ctx.r3.u32, ctx.r4.u32) ? 1 : 0;
}

// (object, stream): 1 if no sound is playing.
ITC_NATIVE_ENTRY_ALWAYS(8245CAE0) {
  ctx.r3.u64 = xo::Idle(ctx.r3.u32, ctx.r4.u32) ? 1 : 0;
}

// (object, stream): samples ready.
ITC_NATIVE_ENTRY_ALWAYS(8245CB38) {
  ctx.r3.u64 = xo::Ready(ctx.r3.u32, ctx.r4.u32);
}

// (object, stream, out address): where to read (to r5) and the samples
// readable there in one go.
ITC_NATIVE_ENTRY_ALWAYS(8245CD68) {
  const schema::XmaReadOut out(ctx.r5.u32);
  uint32_t address = out.read_address();  // left as it is for an object not ours
  ctx.r3.u64 = xo::ReadPosition(ctx.r3.u32, ctx.r4.u32, &address);
  out.set_read_address(address);
}

// (object, stream, samples, out address): takes up to that many samples;
// where they were read from to r6; returns how many.
ITC_NATIVE_ENTRY_ALWAYS(8245CBB0) {
  const schema::XmaReadOut out(ctx.r6.u32);
  uint32_t address = out.read_address();  // left as it is for an object not ours
  ctx.r3.u64 = xo::Take(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, &address);
  out.set_read_address(address);
}

// (object, stream): samples taken so far.
ITC_NATIVE_ENTRY_ALWAYS(8245D050) {
  ctx.r3.u64 = xo::Consumed(ctx.r3.u32, ctx.r4.u32);
}

// XmaObject::ResetStream (object, stream): the sound stopped.
ITC_NATIVE_ENTRY_ALWAYS(8245CE98) {
  xo::ResetStream(ctx.r3.u32, ctx.r4.u32);
  ctx.r3.u64 = 0;
}

// (object, stream): the error status; none.
ITC_NATIVE_ENTRY_ALWAYS(8245CF60) {
  ctx.r3.u64 = xo::ErrorStatus(ctx.r3.u32, ctx.r4.u32);
}

// XmaObject::SetLoopData (object, stream, r5 the loop data: start bit +0,
// end bit +4 (26 bits each), subframes played in the last frame - 1 +8,
// subframes skipped at the start +9, count +10).
ITC_NATIVE_ENTRY_ALWAYS(8245CF98) {
  const schema::XmaLoopData loop(ctx.r5.u32);
  xo::SetLoop(ctx.r3.u32, ctx.r4.u32, loop.start_bit(), loop.end_bit(), loop.end_subframe(),
              loop.skip_subframes(), loop.count());
  ctx.r3.u64 = 0;
}

// (object, stream, r5 the start's bit offset, r6 subframes to skip).
ITC_NATIVE_ENTRY_ALWAYS(8245D0E0) {
  xo::SetStart(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32);
  ctx.r3.u64 = 0;
}

// XmaObject::Lock, IsLocked: nothing to wait for.
ITC_NATIVE_ENTRY_ALWAYS(8245D208) {
  ctx.r3.u64 = 0;
}

ITC_NATIVE_ENTRY_ALWAYS(8245D350) {
  ctx.r3.u64 = 1;
}

// The hardware wait (r3 the object; polled sub_8245D350, and after an eighth
// of a second reset the XMA hardware through its registers): nothing to wait
// for, 0 (answered at once).
ITC_NATIVE_ENTRY_ALWAYS(8245D288) {
  ctx.r3.u64 = 0;
}

// XmaObject::Unlock: decodes ahead (at most 20 ms a call, toward a second)
// and moves finished streams on.
ITC_NATIVE_ENTRY_ALWAYS(8245D4D0) {
  xo::Unlock(ctx.r3.u32);
  ctx.r3.u64 = 0;
}

// Reads the XMA registers' context array address at boot: no hardware.
ITC_NATIVE_ENTRY_ALWAYS(8245C638) {
}

// Never called in play (docs/functions/audio.md): logged if one ever is.
ITC_NATIVE_ENTRY_ALWAYS(8245CE10) {
  ITC_LOG_ERROR("xma: sub_8245CE10 called (from {:08X}), not handled", uint32_t(ctx.lr));
  ctx.r3.u64 = 1;
}

ITC_NATIVE_ENTRY_ALWAYS(8245D010) {
  ITC_LOG_ERROR("xma: sub_8245D010 called (from {:08X}), not handled", uint32_t(ctx.lr));
  ctx.r3.u64 = 0;
}

ITC_NATIVE_ENTRY_ALWAYS(8245D070) {
  ITC_LOG_ERROR("xma: sub_8245D070 called (from {:08X}), not handled", uint32_t(ctx.lr));
  const schema::XmaInputPosition position(ctx.r5.u32);
  position.set_input_buffer(0);
  position.set_read_offset(0);
  position.set_format_bits(0);
  ctx.r3.u64 = 0;
}

// The frame walk, sample to bit offset (r3 the data, r4 its size, r5 the
// stream, r6 the sample).
ITC_NATIVE_ENTRY_ALWAYS(8246A5F8) {
  ctx.r3.u64 =
      audio::xma::BitOffsetOfSample(guest::Pointer(ctx.r3.u32), ctx.r4.u32, ctx.r5.u32, ctx.r6.u32);
}

// XmaVoice::Update (r3 the XMA codec, r5 the mix buffer's interface), from
// the codec base's vtable: its plain C++ in the original's 208-byte frame.
ITC_NATIVE_ENTRY_ALWAYS(8246C320) {
  const uint32_t codec = ctx.r3.u32, iface = ctx.r5.u32, thread = ctx.r13.u32;
  hooks::XAudioFramed(ctx, 208, [&](const xaudio::GuestCall& call, uint32_t frame) {
    return audio::xma_voice::Update(codec, iface, thread, frame, call);
  });
}
