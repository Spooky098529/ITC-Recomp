// The XMA source voice's update (audio/xma_voice.h), translated from the
// original (sub_8246C320, sub_8246B480, sub_8246BB98 in generated/).

#include "audio/xma_voice.h"

#include "guest.h"

#include "audio/xma_object.h"
#include "audio/xma_packets.h"
#include "base/log.h"
#include "lifted/functions.h"
#include "schema/xaudio.h"
#include "schema/xaudio_objects.h"
#include "xaudio/engine.h"
#include "xaudio/objects.h"
#include "xaudio/resampler.h"

#include <cstring>
#include <initializer_list>

namespace audio::xma_voice {

namespace {

namespace xo = audio::xma_object;
using schema::ConverterState;
using schema::PacketEntry;
using schema::XmaCodec;
using xaudio::GuestCall;

// The codec's words with no schema field yet.
constexpr uint32_t kCodecLock = 268;        // the codec's own spin lock (16 bytes)
constexpr uint32_t kQueuedHead = 20;        // the queued packets' list head (next, prev, node offset)
constexpr uint32_t kRefillMarks = 254;      // a stream's u16 each: the samples left at or under
                                            // which the update unlocks the XMA object
constexpr uint32_t kRestartStarts = 120;    // nonzero: each stream's start (+120 + 8i) and its
                                            // skip (u16 +124 + 8i, >> 7) to set again

// The game's functions the codec's vtables hold, run as plain C++ here.
constexpr uint32_t kSetFlagsFunction = 0x82467078;        // CodecBase::SetFlags
constexpr uint32_t kCompletePacketFunction = 0x824674D8;  // CodecBase::CompletePacket
constexpr uint32_t kBufferClearThunkFunction = 0x8245FA10;
constexpr uint32_t kFloatZero = 0x82000A34;  // the original's f31 constant (0.0f)

// A packet entry's state (+116, "retired" in the schema): 0 new, 3 handed
// to the XMA object, 4 played.
constexpr uint8_t kHandedOver = 3;
constexpr uint8_t kPlayed = 4;

// The codec's state (+172) bits.
constexpr uint8_t kPlaying = 0x01;
constexpr uint8_t kJustStarted = 0x02;
constexpr uint8_t kStopping = 0x04;
constexpr uint8_t kEndOfStream = 0x08;
constexpr uint8_t kStarved = 0x10;

xaudio::Regs Args(std::initializer_list<uint64_t> r) {
  xaudio::Regs regs;
  for (const uint64_t value : r) {
    regs.r[regs.count++] = value;
  }
  return regs;
}

xaudio::Regs At(uint32_t sp, xaudio::Regs regs) {
  regs.sp = sp;
  return regs;
}

uint32_t ListsLock() {
  return schema::XaudioGlobals::spin_lock_address();
}

ConverterState Stream(const XmaCodec& c, uint32_t i) {
  return ConverterState(c.streams().address + ConverterState::kSize * i);
}

// Stream i's channels in the codec's format (8 bytes a stream).
uint8_t StreamChannels(const XmaCodec& c, uint32_t i) {
  return guest::LoadU8(c.stream_channels_address() + 8 * i);
}

// The entry after `entry` in the list at `head` (0: the first), or 0 at
// the end.
uint32_t EntryAfter(uint32_t head, uint32_t entry) {
  const uint32_t offset = guest::LoadU32(head + 8);
  const uint32_t next = guest::LoadU32(entry != 0 ? entry + offset : head);
  return next == head ? 0 : next - offset;
}

// memset (sub_825A71D0) with 0.
void Clear(uint32_t address, uint32_t bytes) {
  guest::ForEachHostPart(address, bytes, [](uint8_t* host, uint32_t, uint32_t part) {
    std::memset(host, 0, part);
  });
}

void CopyFloat(uint32_t destination, uint32_t source) {
  guest::StoreU32(destination, guest::LoadU32(source));
}

uint32_t BitOffset(uint32_t data, uint32_t size, uint32_t stream, uint32_t sample) {
  return audio::xma::BitOffsetOfSample(guest::Pointer(data), size, stream, sample);
}

// The codec base's slot +84 (SetFlags) with `mask` and `bits`.
void SetFlags(uint32_t base, uint32_t mask, uint32_t bits, uint32_t return_address,
              uint32_t thread, uint32_t frame, const GuestCall& call) {
  const uint32_t target = xaudio::Method(base, 84);
  if (target == kSetFlagsFunction) {
    call(0, 0, Args({base, mask, bits}));
    xaudio::FrameBelow(frame, 144);
    xaudio::CodecSetFlags(base, mask, bits, thread, call);
  } else {
    call(target, return_address, At(frame, Args({base, mask, bits})));
  }
}

// The codec base's slot +92 (CompletePacket) with the entry and 0.
void CompletePacket(uint32_t base, uint32_t entry, uint32_t return_address, uint32_t thread,
                    uint32_t frame, const GuestCall& call) {
  const uint32_t target = xaudio::Method(base, 92);
  if (target == kCompletePacketFunction) {
    call(0, 0, Args({base, entry, 0}));
    xaudio::CodecCompletePacket(base, entry, 0, thread, xaudio::FrameBelow(frame, 128), call);
  } else {
    call(target, return_address, At(frame, Args({base, entry, 0})));
  }
}

// The codec's slot +52 (Stop) with 1 (at once).
void Stop(uint32_t codec, uint32_t return_address, uint32_t frame, const GuestCall& call) {
  call(xaudio::Method(codec, 52), return_address, At(frame, Args({codec, 1})));
}

// The packet at `entry` completed with both locks released (the codec's
// own and the voice lists'), then both taken again, as the original does.
void CompleteUnlocked(uint32_t codec, uint32_t entry, uint32_t return_address, uint32_t thread,
                      uint32_t frame, const GuestCall& call) {
  const uint32_t lock = codec + kCodecLock;
  xaudio::SpinReleaseAt(ListsLock(), thread, call);
  xaudio::SpinReleaseAt(lock, thread, call);
  CompletePacket(XmaCodec(codec).base_vtable_address(), entry, return_address, thread, frame,
                 call);
  xaudio::SpinTakeAt(lock, thread, call);
  xaudio::SpinTakeAt(ListsLock(), thread, call);
}

}  // namespace

void OutputSide(uint32_t codec, uint32_t thread, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8246BB98 XmaVoice::OutputSide");
  const XmaCodec c(codec);
  const uint32_t xma = c.xma_object();
  bool all_idle = true;
  for (uint32_t s = 0; s < c.channels(); s = (s + 1) & 0xFF) {
    if (!xo::Idle(xma, s)) {
      all_idle = false;
      break;
    }
  }
  xaudio::SpinTakeAt(ListsLock(), thread, call);
  const uint32_t entry = EntryAfter(codec + kQueuedHead, 0);
  const PacketEntry p(entry);
  if (entry != 0 && p.retired() != 0 && p.play_end() != 0) {
    if (p.unknown_118() != 0) {
      if (all_idle && p.unknown_119() == 0) {
        for (uint32_t s = 0; s < c.channels(); s = (s + 1) & 0xFF) {
          // sub_8245CE10 (xma, s, 128): never called in play (Dropped).
          ITC_LOG_ERROR("xma voice: the output move (sub_8245CE10) asked for, not handled");
        }
        p.set_unknown_119(1);
      }
    } else {
      bool loops_done = true;
      if (p.loop_count() != 0) {
        for (uint32_t s = 0; s < c.channels(); s = (s + 1) & 0xFF) {
          // sub_8245D010 (the loop count left): never called in play
          // (Dropped), answered 0.
          ITC_LOG_ERROR("xma voice: the loop count left (sub_8245D010) asked for, not handled");
        }
      }
      if (loops_done) {
        for (uint32_t s = 0; s < c.channels(); s = (s + 1) & 0xFF) {
          const uint32_t data = p.data(), size = p.length();
          const uint32_t end_sample = p.play_end() - 128;
          const uint32_t end_bit = BitOffset(data, size, s, end_sample);
          const uint32_t start_bit = uint32_t(lifted::f8246A698(data, size, s));
          xo::SetLoop(xma, s, start_bit, end_bit, (end_sample >> 7) & 3, 3, 1);
        }
        p.set_unknown_118(1);
      }
    }
  }
  xaudio::SpinReleaseAt(ListsLock(), thread, call);
}

uint32_t InputSide(uint32_t codec, uint32_t thread, uint32_t frame, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8246B480 XmaVoice::InputSide");
  const XmaCodec c(codec);
  const uint32_t xma = c.xma_object();
  const uint32_t head = codec + kQueuedHead;
  bool all_idle = true;
  bool start_new = false;
  for (uint32_t s = 0; s < c.channels(); s = (s + 1) & 0xFF) {
    if (!xo::HasFreeInput(xma, s)) {
      return 1;
    }
    if (!xo::Idle(xma, s)) {
      all_idle = false;
    }
  }

  // Handed-over packets the XMA object no longer plays are done; each done
  // one is completed, but for the last one while the voice plays.
  xaudio::SpinTakeAt(ListsLock(), thread, call);
  for (uint32_t entry = EntryAfter(head, 0); entry != 0;) {
    if (guest::LoadU32(entry) == entry) {
      break;
    }
    const uint32_t next = EntryAfter(head, entry);
    const PacketEntry p(entry);
    if (p.retired() != 0) {
      bool playing = false;
      for (uint32_t s = 0; s < c.channels(); s = (s + 1) & 0xFF) {
        if (xo::InputValid(xma, s, p.data()) && (xo::ErrorStatus(xma, s) & 8) == 0) {
          playing = true;
          break;
        }
      }
      if (!playing) {
        p.set_retired(kPlayed);
      }
    } else {
      start_new = true;
    }
    if (p.retired() == kPlayed) {
      const uint8_t state = c.state();
      if (next != 0 || (state & kPlaying) == 0 || (state & kStarved) != 0) {
        CompleteUnlocked(codec, entry, 0x8246B6FC, thread, frame, call);
      }
    }
    entry = next;
  }
  if (c.submit_mode() == 2 && !all_idle) {
    start_new = false;
  }
  xaudio::SpinReleaseAt(ListsLock(), thread, call);

  // New packets handed to the XMA object, each stream's with its start and
  // loop, while every stream has a free input slot.
  if (start_new) {
    xaudio::SpinTakeAt(ListsLock(), thread, call);
    for (uint32_t entry = EntryAfter(head, 0); entry != 0;) {
      if (guest::LoadU32(entry) == entry) {
        break;
      }
      const uint32_t next = EntryAfter(head, entry);
      const PacketEntry p(entry);
      if (p.retired() == 0) {
        bool more = true;
        for (uint32_t s = 0; s < c.channels(); s = (s + 1) & 0xFF) {
          const bool regions = c.submit_mode() == 2;
          // As the original: stream 0's start is set only with regions.
          const bool set_start = regions || (s != 0 && xo::Idle(xma, s));
          xo::SetInputBuffer(xma, s, p.data(), p.length());
          if (set_start) {
            if (c.submit_mode() == 2) {
              const uint32_t begin = p.play_begin();
              xo::SetStart(xma, s, BitOffset(p.data(), p.length(), s, begin), (begin >> 7) & 3);
            } else {
              xo::SetStart(xma, s, (s << 14) + 32, 0);
            }
          }
          const uint32_t loops = p.loop_count();
          if (loops != 0) {
            uint32_t start_bit, end_bit, end_subframe, skip;
            if (c.submit_mode() == 2) {
              const uint32_t data = p.data(), size = p.length();
              const uint32_t end_sample = p.loop_end() - 128;
              end_bit = BitOffset(data, size, s, end_sample);
              const uint32_t start = p.loop_start();
              skip = (start >> 7) & 3;
              if (skip != 0) {
                start_bit = BitOffset(data, size, s, start);
              } else if (start >= 512) {
                start_bit = BitOffset(data, size, s, start - 512);
                skip = 4;
              } else {
                start_bit = BitOffset(data, size, s, 0);
              }
              end_subframe = (end_sample >> 7) & 3;
            } else {
              // The packet's region: 12 bytes a stream (start bit, end bit,
              // end subframe, skip).
              const uint32_t region = p.xma_region_address() + 12 * s;
              start_bit = guest::LoadU32(region);
              end_bit = guest::LoadU32(region + 4);
              end_subframe = guest::LoadU8(region + 8);
              skip = guest::LoadU8(region + 9);
            }
            xo::SetLoop(xma, s, start_bit, end_bit, end_subframe, skip, loops & 0xFF);
          }
          if (c.submit_mode() == 2 || !xo::HasFreeInput(xma, s)) {
            more = false;
          }
        }
        p.set_retired(kHandedOver);
        if (!more) {
          break;
        }
      }
      entry = next;
    }
    xaudio::SpinReleaseAt(ListsLock(), thread, call);
  }

  if (guest::LoadU32(codec + kRestartStarts) != 0) {
    for (uint32_t s = 0; s < c.channels(); s = (s + 1) & 0xFF) {
      const uint32_t at = codec + kRestartStarts + 8 * s;
      xo::SetStart(xma, s, guest::LoadU32(at), guest::LoadU16(at + 4) >> 7);
    }
    guest::StoreU32(codec + kRestartStarts, 0);
  }

  for (uint32_t s = 0; s < c.channels(); s = (s + 1) & 0xFF) {
    if (!xo::Idle(xma, s) && (xo::ErrorStatus(xma, s) & 8) == 0) {
      return 1;
    }
  }
  return 0;
}

uint32_t Update(uint32_t codec, uint32_t iface, uint32_t thread, uint32_t frame,
                const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8246C320 XmaVoice::Update");
  const XmaCodec c(codec);
  const uint32_t lock = codec + kCodecLock;
  const uint32_t lists = ListsLock();
  const uint32_t base = c.base_vtable_address();
  const uint32_t format = frame + 88;  // the buffer's format (12 bytes)

  xaudio::SpinTakeAt(lock, thread, call);
  const uint32_t xma = c.xma_object();
  if (!xo::ContextsMade(xma)) {
    xaudio::SpinReleaseAt(lock, thread, call);
    return 0;
  }
  // XmaObject::Lock (sub_8245D208): nothing to lock (it answers 0).

  // The mix buffer's format, its channels the streams' sum, the buffer
  // cleared for it.
  xaudio::SpinTakeAt(lists, thread, call);
  uint32_t result = xaudio::BufferGetFormatThunk(iface, format);
  if (int32_t(result) >= 0) {
    uint32_t channels = 0;
    for (uint32_t s = 0; s < c.channels(); s = (s + 1) & 0xFF) {
      channels += StreamChannels(c, s);
    }
    guest::StoreU8(format + 1, uint8_t(channels));
    if (const auto cleared = xaudio::BufferClearThunk(iface, format, 1)) {
      result = *cleared;
    } else {
      call(kBufferClearThunkFunction, 0x8246C4AC, At(frame, Args({iface, format, 1})));
      result = uint32_t(xaudio::LastCallR3());
    }
  }
  if (int32_t(result) < 0) {
    xaudio::SpinReleaseAt(lists, thread, call);
    xaudio::SpinReleaseAt(lock, thread, call);
    return result;
  }

  // Each stream's converter writes into its channels of the buffer.
  uint32_t samples = guest::LoadU32(format + 8);
  for (uint32_t s = 0; s < c.channels(); s = (s + 1) & 0xFF) {
    const ConverterState conv = Stream(c, s);
    conv.set_output(samples);
    conv.set_output_frames(256);
    conv.set_frames_written(0);
    samples += uint32_t(StreamChannels(c, s)) << 10;
  }

  const uint8_t state = c.state();
  if ((state & kPlaying) == 0 || (state & kStarved) != 0) {
    // Not playing, or starved: the output cleared, 1.
    for (uint32_t s = 0; s < c.channels(); s = (s + 1) & 0xFF) {
      const ConverterState conv = Stream(c, s);
      const uint32_t frames = conv.output_frames();
      const uint32_t channels = conv.channels();
      if (frames != 0) {
        for (uint32_t k = 0; k < channels; k++) {
          Clear(conv.output() + 1024 * k, frames << 2);
        }
      }
    }
    xaudio::SpinReleaseAt(lists, thread, call);
    xaudio::SpinReleaseAt(lock, thread, call);
    return 1;
  }
  if ((state & kJustStarted) != 0) {
    // Just started: the volume at once, the converters' kept frames and
    // fraction reset, the bit cleared.
    for (uint32_t s = 0; s < c.channels(); s = (s + 1) & 0xFF) {
      const ConverterState conv = Stream(c, s);
      CopyFloat(conv.target_volume_address(), c.volume_address());
      CopyFloat(conv.volume_address(), conv.target_volume_address());
      for (uint32_t k = 0; k < 6; k++) {
        guest::StoreU32(conv.last_sample_0_address() + 4 * k, 0);
      }
      CopyFloat(conv.fraction_address(), kFloatZero);
    }
    SetFlags(base, kJustStarted, 0, 0x8246C89C, thread, frame, call);
  }
  if ((c.state() & kStopping) != 0) {
    // Stopping: the volume (stream 0's) times the fade step a pass until the
    // count runs out, then 0, for every stream.
    const float volume = Stream(c, 0).target_volume();
    const uint32_t count = (uint32_t(c.fade_passes()) + 0xFFFF) & 0xFFFF;
    c.set_fade_passes(uint16_t(count));
    const float target = count != 0 ? volume * schema::XaudioObjectsGlobals::fade_step()
                                    : guest::LoadFloat(kFloatZero);
    for (uint32_t s = 0; s < c.channels(); s = (s + 1) & 0xFF) {
      Stream(c, s).set_target_volume(target);
    }
  }
  xaudio::SpinReleaseAt(lists, thread, call);

  // The hardware wait (sub_8245D288): nothing to wait for.
  if (c.submit_mode() == 2) {
    OutputSide(codec, thread, call);
  }

  // Each stream's decoded samples through its converter until its output
  // is full or nothing more is ready; the rest of its output cleared.
  bool refill = false;
  bool short_output = false;
  for (uint32_t s = 0; s < c.channels(); s = (s + 1) & 0xFF) {
    const ConverterState conv = Stream(c, s);
    const uint32_t ready = xo::Ready(xma, s);
    uint32_t used = 0;
    if (ready != 0) {
      uint32_t address = 0;
      uint32_t contiguous = xo::ReadPosition(xma, s, &address);
      while (contiguous != 0) {
        conv.set_input(address);
        conv.set_input_end(contiguous);
        conv.set_position(0);
        const uint32_t frames =
            uint32_t(xaudio::ResamplerProcess(conv.address, xaudio::FrameBelow(frame, 128), call));
        used += frames;
        xo::Take(xma, s, frames, &address);
        if (conv.output_frames() - conv.frames_written() == 0) {
          break;
        }
        contiguous = xo::ReadPosition(xma, s, &address);
      }
    }
    if (ready - used <= guest::LoadU16(codec + kRefillMarks + 2 * s)) {
      refill = true;
    }
    xaudio::AddStat(4, ready);
    xaudio::AddStat(5, used);
    c.set_frames_played(xo::Consumed(xma, 0));
    const uint32_t written = conv.frames_written();
    const uint32_t left = conv.output_frames() - written;
    if (left != 0) {
      const uint32_t channels = conv.channels();
      for (uint32_t k = 0; k < channels; k++) {
        Clear(conv.output() + (written << 2) + 1024 * k, left << 2);
      }
      short_output = true;
    }
    if (s == 0) {
      xaudio::AddStat(3, 1);
    }
  }

  const uint32_t input = InputSide(codec, thread, xaudio::FrameBelow(frame, 224), call);

  xaudio::SpinTakeAt(lists, thread, call);
  for (uint32_t s = 0; s < c.channels(); s = (s + 1) & 0xFF) {
    const ConverterState conv = Stream(c, s);
    CopyFloat(conv.volume_address(), conv.target_volume_address());
  }
  if (short_output) {
    // A stream ran short: with no packet left unplayed, starved; at the
    // end of the stream with no input left, stopped.
    const uint8_t now = c.state();
    if ((now & kEndOfStream) == 0) {
      bool unplayed = false;
      for (uint32_t entry = EntryAfter(codec + kQueuedHead, 0); entry != 0;
           entry = EntryAfter(codec + kQueuedHead, entry)) {
        unplayed |= PacketEntry(entry).retired() != kPlayed;
      }
      if (!unplayed) {
        SetFlags(base, kStarved, kStarved, 0x8246CAAC, thread, frame, call);
      }
    } else if (input == 0 && (now & kStarved) == 0) {
      Stop(codec, 0x8246CADC, frame, call);
    }
  }
  {
    const uint8_t now = c.state();
    if ((now & kStopping) != 0 && (c.fade_passes() == 0 || (now & kStarved) != 0)) {
      Stop(codec, 0x8246CB20, frame, call);
    }
  }
  {
    // Not playing, or starved: each played packet completed.
    const uint8_t now = c.state();
    if ((now & kPlaying) == 0 || (now & kStarved) != 0) {
      const uint32_t head = codec + kQueuedHead;
      for (uint32_t entry = EntryAfter(head, 0); entry != 0;) {
        const uint32_t current = entry;
        entry = EntryAfter(head, current);
        if (PacketEntry(current).retired() == kPlayed) {
          CompleteUnlocked(codec, current, 0x8246CC58, thread, frame, call);
        }
      }
    }
  }
  xaudio::SpinReleaseAt(lists, thread, call);

  // XmaObject::Unlock (decoding ahead) when a stream is down to its mark.
  if (refill && xo::ContextsMade(xma)) {
    xo::Unlock(xma);
  }
  xaudio::SpinReleaseAt(lock, thread, call);
  return 0;
}

}  // namespace audio::xma_voice
