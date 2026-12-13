// XAudio's factory objects natively: adapters in front of
// src/xaudio/objects.h (docs/functions/xaudio-objects.md), with the register
// steps the harness shares (hooks/xaudio_objects.h). Most are reached
// through the objects' vtables and the class tables, so these adapters stay
// until their callers are native.

#include "hooks/xaudio_objects.h"
#include "lifted/originals.h"
#include "hooks/native_entry.h"

#include "base/flags.h"
#include "base/log.h"
#include "hooks/guest_call.h"
#include "hooks/xaudio.h"
#include "xaudio/objects.h"
#include "xaudio/resampler.h"
#include "xaudio/reverb_core.h"
#include "xaudio/reverb_stages.h"
#include "lifted/sdk.h"
#include "schema/xaudio_engine.h"
#include "schema/xaudio_objects.h"

ITC_FLAG_BOOL(native_xaudio_objects, true, "ITC",
              "Run the parts of XAudio's factory objects made native "
              "(docs/functions/xaudio-objects.md: the class tables' sizes sub_82466B78, "
              "sub_82466840, sub_82463B78 and sub_825A60E0; the GetInfo slots sub_82466E80, "
              "sub_82465BE0 and sub_825A5778, XAudioCodec::GetState sub_8246A920, "
              "XAudioMatrix::SetOverwrite sub_82465C08, ReverbCore::SetStereo sub_824679F8, "
              "XAudioObject::Release sub_8246CE70; the codecs' construction XAudioCodec::Create "
              "sub_82466BA0 and CodecBase::Init sub_82469978, their destruction "
              "XAudioCodec::Destruct sub_82466EE8 and the inner destructors sub_8246CE68, "
              "sub_8246A918 and sub_82465BD8 (the XMA object's release stays the translated "
              "code's); XAudioMatrix::Create sub_82466888, VolumeMeter::Create sub_825A6460 and "
              "Init sub_825A6138; under the voice lists' spin lock (taken as the original does) "
              "the packet queue's SetFlags sub_82467078, RetirePacket sub_8246A430, "
              "CompletePacket sub_824674D8, FlushPackets sub_824699E0 (and sub_8246CEC8), "
              "SetFormat sub_82469E58, SubmitPacket sub_82469EF8 (and sub_8246CEB8) and "
              "SubmitRegion sub_8246A1C0, the PCM codec's SetFormat sub_8246CFA8, Start "
              "sub_8246D410, Stop sub_8246D500, SetVolume sub_8246D008, SetPitch sub_8246D0C8 and "
              "SetFrequencyRatio sub_8246D1E0 (and sub_8246D320), XAudioCodec::EndOfStream "
              "sub_8246D630, the XMA codec's SubmitRegion sub_8246A860, SetVolume sub_8246AB48 "
              "and SetPitch sub_8246AC40; the output matrix's Init sub_82465C30, SetMatrix "
              "sub_82465E50, SetLevels sub_82466188 and Mix sub_82466440; VolumeMeter::Process "
              "sub_825A6210; the render driver's set-up sub_824657C8; the reverb's destructor "
              "sub_82465410 and sub_824656B8, ReverbCore::Defaults sub_82467538, "
              "LargestPrimeBelow sub_8246DFE8, FilterCoefficient sub_824675B8 and the delay "
              "lines' fills sub_82467720 to sub_82467990; the resampler's Resampler::Process "
              "sub_8246F140 and its kernels sub_8247E188, sub_8247E260 (with their vector paths "
              "sub_8246E208 and sub_8246E4C8), sub_82473E48, sub_82474188, sub_8247F558 and "
              "sub_82478E60; ReverbCore::Process sub_82463B90 with its stages, the native ones "
              "reached only from it: sub_82462BC8, sub_82462CF8, sub_82463060 and sub_82463578, "
              "the all-passes sub_82462DC8, sub_82463130, sub_824632A0 and sub_82463410, and the "
              "crossfading delay lines sub_824624F8 and sub_82463620; Reverb::SetParameters "
              "sub_82462148 under the voice lists' spin lock, taken as the original does, and "
              "I3dl2::ToNative sub_82469418; PcmCodec::Process sub_8246D860 under the voice lists' "
              "spin lock, taken as the original does; ReverbCore::Apply sub_82467A18 and Init sub_82468848; the reverb's construction "
              "I3dl2Params::I3dl2Params sub_82469848, Reverb::Reverb sub_82465608 and "
              "Reverb::Create sub_82465710; under the voice lists' spin lock, taken as the original "
              "does, its pass Reverb::Process sub_82465428, Reverb::Run sub_82465258 (with "
              "ReverbCore::SetGain sub_82467A00 merged) and I3dl2::SetParameter sub_824696F0) natively instead of through the "
              "translated code (the same reads and writes; checked by "
              "--run_harnesses=xaudio_objects)");

namespace hooks {

namespace xa = xaudio;

namespace {

// A body with calls, run in a frame of the original's size (0: none, the
// body given the stack pointer); its r3, in full, to r3.
template <typename Body>
void Framed(lifted::Regs& ctx, uint32_t frame_bytes, Body body) {
  const uint64_t lr = ctx.lr;
  uint64_t r3 = 0;
  const uint32_t floor = xa::StackFloor();
  xa::StackFloor() = 0;
  if (frame_bytes == 0) {
    r3 = body(XAudioCaller(ctx), ctx.r1.u32);
  } else {
    guest_call::InFrame(ctx, frame_bytes, uint32_t(lr),
                        [&](uint32_t frame) { r3 = body(XAudioCaller(ctx), frame); });
  }
  xa::StackFloor() = floor;
  ctx.lr = lr;
  ctx.r3.u64 = r3;
}

}  // namespace

ITC_REGS_STEP(XAudioCodecSize) {
  ctx.r3.u64 = xa::CodecSize(ctx.r3.u32, ctx.r4.u32);
}

ITC_REGS_STEP(XAudioMatrixSize) {
  ctx.r3.u64 = xa::MatrixSize(ctx.r3.u32, ctx.r4.u32);
}

ITC_REGS_STEP(XAudioReverbSize) {
  ctx.r3.u64 = xa::ReverbSize(ctx.r4.u32);
}

ITC_REGS_STEP(XAudioMeterSize) {
  ctx.r3.u64 = xa::MeterSize(ctx.r3.u32, ctx.r4.u32);
}

ITC_REGS_STEP(XAudioCodecGetInfo) {
  ctx.r3.u64 = xa::CodecGetInfo(ctx.r4.u32);
}

ITC_REGS_STEP(XAudioMatrixGetInfo) {
  ctx.r3.u64 = xa::MatrixGetInfo(ctx.r4.u32);
}

ITC_REGS_STEP(XAudioMeterGetInfo) {
  ctx.r3.u64 = xa::MeterGetInfo(ctx.r4.u32);
}

ITC_REGS_STEP(XAudioCodecGetState) {
  ctx.r3.u64 = xa::CodecGetState(ctx.r3.u32, ctx.r4.u32);
}

ITC_REGS_STEP(XAudioMatrixSetOverwrite) {
  ctx.r3.u64 = xa::MatrixSetOverwrite(ctx.r3.u32, ctx.r4.u32);
}

ITC_REGS_STEP(XAudioReverbSetStereo) {
  xa::ReverbSetStereo(ctx.r3.u32, ctx.r4.u32);
}

ITC_REGS_STEP(XAudioObjectRelease) {
  const uint32_t object = ctx.r3.u32;
  Framed(ctx, 96, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::ObjectRelease(object, frame, call);
  });
}

ITC_REGS_STEP(XAudioCodecCreate) {
  ctx.fpscr.disableFlushMode();
  const uint32_t descriptor = ctx.r3.u32, allocator = ctx.r4.u32, out = ctx.r5.u32;
  Framed(ctx, 0, [&](const xa::GuestCall& call, uint32_t sp) {
    return xa::CodecCreate(descriptor, allocator, out, sp, call);
  });
}

ITC_REGS_STEP(XAudioCodecBaseInit) {
  ctx.fpscr.disableFlushMode();
  const uint32_t codec_base = ctx.r3.u32, format = ctx.r4.u32, count = ctx.r5.u32,
                 allocator = ctx.r7.u32;
  Framed(ctx, 112, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::CodecBaseInit(codec_base, format, count, allocator, frame, call);
  });
}

ITC_REGS_STEP(XAudioCodecDestruct) {
  ctx.r3.u64 = xa::CodecDestruct(ctx.r3.u32);
}

ITC_REGS_STEP(XAudioPcmCodecInnerDestroy) {
  ITC_NATIVE_RUNNING("sub_8246CE68 PcmCodec inner destructor");
  ctx.r3.u64 = xa::PcmCodecDestroy(ctx.r3.u64 - 4);
}

ITC_REGS_STEP(XAudioXmaCodecInnerDestroy) {
  ITC_NATIVE_RUNNING("sub_8246A918 XmaCodec inner destructor");
  const uint64_t object = ctx.r3.u64 - 4;
  Framed(ctx, 96, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::XmaCodecDestroy(object, frame, call);
  });
}

ITC_REGS_STEP(XAudioMatrixInnerDestroy) {
  ITC_NATIVE_RUNNING("sub_82465BD8 XAudioMatrix inner destructor");
  ctx.r3.u64 = ctx.r3.u64 - 4;
  xa::MatrixDestruct(ctx.r3.u32);
}

ITC_REGS_STEP(XAudioMatrixCreate) {
  const uint32_t descriptor = ctx.r3.u32, allocator = ctx.r4.u32, out = ctx.r5.u32;
  Framed(ctx, 128, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::MatrixCreate(descriptor, allocator, out, frame, call);
  });
}

ITC_REGS_STEP(XAudioMeterCreate) {
  const uint32_t descriptor = ctx.r3.u32, allocator = ctx.r4.u32, out = ctx.r5.u32;
  Framed(ctx, 128, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::MeterCreate(descriptor, allocator, out, frame, call);
  });
}

ITC_REGS_STEP(XAudioMeterInit) {
  const uint32_t meter = ctx.r3.u32, descriptor = ctx.r4.u32, allocator = ctx.r5.u32;
  Framed(ctx, 128, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::MeterInit(meter, descriptor, allocator, frame, call);
  });
}

ITC_REGS_STEP(XAudioPacketListNext) {
  ctx.r3.u64 = xa::PacketListNext(ctx.r3.u64, ctx.r4.u64, ctx.r5.u32);
}

ITC_REGS_STEP(XAudioPacketListClear) {
  ctx.r3.u64 = xa::PacketListClear(ctx.r3.u32);
}

ITC_REGS_STEP(XAudioPacketListsAlloc) {
  const uint64_t lists = ctx.r3.u64;
  const uint32_t count = ctx.r4.u32, allocator = ctx.r5.u32;
  Framed(ctx, 112, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::PacketListsAlloc(lists, count, allocator, frame, call);
  });
}

ITC_REGS_STEP(XAudioPcmCodecConstruct) {
  ctx.fpscr.disableFlushMode();
  const uint64_t object = ctx.r3.u64;
  const uint32_t descriptor = ctx.r4.u32, allocator = ctx.r5.u32;
  Framed(ctx, 144, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::PcmCodecConstruct(object, descriptor, allocator, frame, call);
  });
}

ITC_REGS_STEP(XAudioXmaCodecConstruct) {
  ctx.fpscr.disableFlushMode();
  const uint64_t object = ctx.r3.u64;
  const uint32_t descriptor = ctx.r4.u32, allocator = ctx.r5.u32;
  Framed(ctx, 160, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::XmaCodecConstruct(object, descriptor, allocator, frame, call);
  });
}

// --- The packet queue and the codecs' slots ---

namespace {

// The thread's r13 (the spin lock's owner), all these steps read of it:
// XAudioThreadOf's other two words (its +256 and +268) aren't loaded.
uint32_t Thread(lifted::Regs& ctx) { return ctx.r13.u32; }

// A body whose plain C++ refuses where the original traps: run with the
// original's registers when `refuses`, else framed.
template <typename Body>
void FramedOr(lifted::Regs& ctx, uint32_t frame_bytes, bool refuses,
              lifted::RegsFunction* original, Body body) {
  if (refuses) {
    lifted::Sdk(ctx, original);
    return;
  }
  Framed(ctx, frame_bytes, [&](const xa::GuestCall& call, uint32_t frame) {
    return body(call, frame).value_or(0);
  });
}

bool NoBlockSize(uint32_t codec_base) {
  return schema::CodecBase(codec_base).block_size() == 0;
}

}  // namespace

ITC_REGS_STEP(XAudioCodecSetFlags) {
  const uint32_t codec_base = ctx.r3.u32, mask = ctx.r4.u32, bits = ctx.r5.u32;
  const uint32_t thread = Thread(ctx);
  Framed(ctx, 144, [&](const xa::GuestCall& call, uint32_t) {
    return xa::CodecSetFlags(codec_base, mask, bits, thread, call);
  });
}

ITC_REGS_STEP(XAudioCodecRetirePacket) {
  const uint32_t codec_base = ctx.r3.u32;
  const uint64_t entry = ctx.r4.u64;
  const uint32_t thread = Thread(ctx);
  Framed(ctx, 128, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::CodecRetirePacket(codec_base, entry, thread, frame, call);
  });
}

ITC_REGS_STEP(XAudioCodecCompletePacket) {
  const uint32_t codec_base = ctx.r3.u32;
  const uint64_t entry = ctx.r4.u64, result = ctx.r5.u64;
  const uint32_t thread = Thread(ctx);
  Framed(ctx, 128, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::CodecCompletePacket(codec_base, entry, result, thread, frame, call);
  });
}

ITC_REGS_STEP(XAudioCodecFlushPackets) {
  const uint32_t codec_base = ctx.r3.u32;
  Framed(ctx, 96, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::CodecFlushPackets(codec_base, frame, call);
  });
}

ITC_REGS_STEP(XAudioCodecFlush) {
  ITC_NATIVE_RUNNING("sub_8246CEC8 the codecs' flush");
  // A tail call: FlushPackets' frame below the caller's.
  const uint32_t codec_base = ctx.r3.u32 + 16;
  ctx.r3.u64 = ctx.r3.u64 + 16;
  Framed(ctx, 96, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::CodecFlushPackets(codec_base, frame, call);
  });
}

ITC_REGS_STEP(XAudioCodecBaseSetFormat) {
  const uint32_t codec_base = ctx.r3.u32, format = ctx.r4.u32, extra = ctx.r5.u32;
  Framed(ctx, 112, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::CodecBaseSetFormat(codec_base, format, extra, frame, call);
  });
}

ITC_REGS_STEP(XAudioPcmCodecSetFormat) {
  const uint32_t codec = ctx.r3.u32, format = ctx.r4.u32, extra = ctx.r5.u32;
  Framed(ctx, 96, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::PcmCodecSetFormat(codec, format, extra, frame, call);
  });
}

ITC_REGS_STEP(XAudioPcmCodecStart) {
  const uint32_t codec = ctx.r3.u32;
  const uint32_t thread = Thread(ctx);
  Framed(ctx, 128, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::PcmCodecStart(codec, thread, frame, call);
  });
}

ITC_REGS_STEP(XAudioPcmCodecStop) {
  const uint32_t codec = ctx.r3.u32, flags = ctx.r4.u32;
  const uint32_t thread = Thread(ctx);
  Framed(ctx, 128, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::PcmCodecStop(codec, flags, thread, frame, call);
  });
}

ITC_REGS_STEP(XAudioCodecEndOfStream) {
  const uint32_t codec = ctx.r3.u32;
  const uint32_t thread = Thread(ctx);
  Framed(ctx, 128, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::CodecEndOfStream(codec, thread, frame, call);
  });
}

ITC_REGS_STEP(XAudioPcmCodecSetVolume) {
  ctx.fpscr.disableFlushMode();
  const uint32_t codec = ctx.r3.u32;
  const double volume = ctx.f1.f64;
  const uint32_t thread = Thread(ctx);
  Framed(ctx, 128, [&](const xa::GuestCall& call, uint32_t) {
    return xa::PcmCodecSetVolume(codec, volume, thread, call);
  });
}

ITC_REGS_STEP(XAudioPcmCodecSetPitch) {
  ctx.fpscr.disableFlushMode();
  const uint32_t codec = ctx.r3.u32;
  const double octaves = ctx.f1.f64;
  const uint32_t thread = Thread(ctx);
  Framed(ctx, 144, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::PcmCodecSetPitch(codec, octaves, thread, frame, call);
  });
}

ITC_REGS_STEP(XAudioPcmCodecSetFrequencyRatio) {
  ctx.fpscr.disableFlushMode();
  const uint32_t codec = ctx.r3.u32;
  const double ratio = ctx.f1.f64;
  const uint32_t thread = Thread(ctx);
  Framed(ctx, 144, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::PcmCodecSetFrequencyRatio(codec, ratio, thread, frame, call);
  });
}

ITC_REGS_STEP(XAudioPcmCodecBaseSetFrequencyRatio) {
  ITC_NATIVE_RUNNING("sub_8246D320 PcmCodec base's SetFrequencyRatio");
  ctx.r3.u64 = ctx.r3.u64 - 16;
  XAudioPcmCodecSetFrequencyRatio(ctx);
}

ITC_REGS_STEP(XAudioXmaCodecSetVolume) {
  ctx.fpscr.disableFlushMode();
  const uint32_t codec = ctx.r3.u32;
  const double volume = ctx.f1.f64;
  const uint32_t thread = Thread(ctx);
  Framed(ctx, 128, [&](const xa::GuestCall& call, uint32_t) {
    return xa::XmaCodecSetVolume(codec, volume, thread, call);
  });
}

ITC_REGS_STEP(XAudioXmaCodecSetPitch) {
  ctx.fpscr.disableFlushMode();
  const uint32_t codec = ctx.r3.u32;
  const double octaves = ctx.f1.f64;
  const uint32_t thread = Thread(ctx);
  Framed(ctx, 144, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::XmaCodecSetPitch(codec, octaves, thread, frame, call);
  });
}

ITC_REGS_STEP(XAudioCodecOnSubmit) {
  const uint32_t codec_base = ctx.r3.u32, entry = ctx.r4.u32, flags = ctx.r5.u32;
  const uint32_t thread = Thread(ctx);
  Framed(ctx, 128, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::CodecOnSubmit(codec_base, entry, flags, thread, frame, call);
  });
}

ITC_REGS_STEP(XAudioCodecSubmitPacket) {
  const uint32_t codec_base = ctx.r3.u32, packet = ctx.r4.u32, flags = ctx.r5.u32;
  const uint32_t thread = Thread(ctx);
  FramedOr(ctx, 144, NoBlockSize(codec_base), lifted::original::c82469EF8,
           [&](const xa::GuestCall& call, uint32_t frame) {
             return xa::CodecSubmitPacket(codec_base, packet, flags, thread, frame, call);
           });
}

ITC_REGS_STEP(XAudioCodecSubmitRegion) {
  const uint32_t codec_base = ctx.r3.u32, region = ctx.r4.u32, flags = ctx.r5.u32;
  const uint32_t thread = Thread(ctx);
  FramedOr(ctx, 144, NoBlockSize(codec_base), lifted::original::c8246A1C0,
           [&](const xa::GuestCall& call, uint32_t frame) {
             return xa::CodecSubmitRegion(codec_base, region, flags, thread, frame, call);
           });
}

ITC_REGS_STEP(XAudioPcmCodecSubmitPacket) {
  if (NoBlockSize(ctx.r3.u32 + 16)) {
    lifted::original::c8246CEB8(ctx);
    return;
  }
  ITC_NATIVE_RUNNING("sub_8246CEB8 PcmCodec's SubmitPacket");
  // A tail call: SubmitPacket's frame below the caller's.
  ctx.r3.u64 = ctx.r3.u64 + 16;
  XAudioCodecSubmitPacket(ctx);
}

ITC_REGS_STEP(XAudioXmaCodecSubmitRegion) {
  const uint32_t codec = ctx.r3.u32, region = ctx.r4.u32, flags = ctx.r5.u32;
  const uint32_t thread = Thread(ctx);
  const bool refuses =
      schema::XmaCodec(codec).submit_mode() != 1 && NoBlockSize(codec + 16);
  FramedOr(ctx, 128, refuses, lifted::original::c8246A860,
           [&](const xa::GuestCall& call, uint32_t frame) {
             return xa::XmaCodecSubmitRegion(codec, region, flags, thread, frame, call);
           });
}

// --- The output matrix and the volume meter ---

ITC_REGS_STEP(XAudioMatrixInit) {
  const uint32_t matrix = ctx.r3.u32, descriptor = ctx.r4.u32, allocator = ctx.r5.u32;
  Framed(ctx, 112, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::MatrixInit(matrix, descriptor, allocator, frame, call);
  });
}

ITC_REGS_STEP(XAudioMatrixSetMatrix) {
  ctx.fpscr.disableFlushMode();
  const uint32_t matrix = ctx.r3.u32, levels = ctx.r4.u32;
  const uint32_t thread = Thread(ctx);
  Framed(ctx, 128, [&](const xa::GuestCall& call, uint32_t) {
    return xa::MatrixSetMatrix(matrix, levels, thread, call);
  });
}

ITC_REGS_STEP(XAudioMatrixSetLevels) {
  ctx.fpscr.disableFlushMode();
  const uint32_t matrix = ctx.r3.u32, levels = ctx.r4.u32, now = ctx.r5.u32;
  const uint32_t thread = Thread(ctx);
  Framed(ctx, 144, [&](const xa::GuestCall& call, uint32_t) {
    return xa::MatrixSetLevels(matrix, levels, now, thread, call);
  });
}

ITC_REGS_STEP(XAudioMatrixMix) {
  ctx.fpscr.disableFlushMode();
  const uint32_t matrix = ctx.r3.u32, source = ctx.r4.u32, target = ctx.r5.u32;
  const uint32_t thread = Thread(ctx);
  Framed(ctx, 288, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::MatrixMix(matrix, source, target, thread, frame, call);
  });
}

ITC_REGS_STEP(XAudioMatrixMixRamp) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = xa::MatrixMixRamp(ctx.r3.u64, ctx.r4.u64, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32);
}

ITC_REGS_STEP(XAudioMeterProcess) {
  ctx.fpscr.disableFlushMode();
  const uint32_t meter = ctx.r3.u32, buffer = ctx.r4.u32;
  Framed(ctx, 112, [&](const xa::GuestCall&, uint32_t frame) {
    return xa::MeterProcess(meter, buffer, frame);
  });
}

// --- The render driver's set-up and the reverb's small parts ---

ITC_REGS_STEP(XAudioRenderDriverSetUp) {
  uint32_t r4 = 0;
  const uint32_t function = xa::RenderDriverSetUpThunk(ctx.r3.u32, ctx.r4.u32, &r4);
  ctx.r4.u64 = r4;
  // (r11 = the function, the tail call's target: a leftover for recompiled
  // callers, none now)
  lifted::CallFromContext(ctx, function);
}

ITC_REGS_STEP(XAudioReverbInnerDestroy) {
  ITC_NATIVE_RUNNING("sub_82465410 the reverb's inner destructor");
  ctx.r3.u64 = ctx.r3.u64 - 4;
  xa::ReverbDestruct(ctx.r3.u32);
}

ITC_REGS_STEP(XAudioReverbDestruct) { xa::ReverbDestruct(ctx.r3.u32); }

ITC_REGS_STEP(XAudioReverbDefaults) { xa::ReverbDefaults(ctx.r3.u32); }

ITC_REGS_STEP(XAudioLargestPrimeBelow) {
  ctx.r3.u64 = xa::LargestPrimeBelow(ctx.r3.u32);
}

ITC_REGS_STEP(XAudioFilterCoefficient) {
  ctx.fpscr.disableFlushMode();
  xa::FilterCoefficient(ctx.r3.u32);
}

ITC_REGS_STEP(XAudioReverbSetParameters) {
  ctx.fpscr.disableFlushMode();
  const uint32_t reverb = ctx.r3.u32, kind = ctx.r4.u32, data = ctx.r6.u32;
  const uint32_t thread = Thread(ctx);
  Framed(ctx, 240, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::ReverbSetParameters(reverb, kind, data, thread, frame, call);
  });
}

ITC_REGS_STEP(XAudioI3dl2ToNative) {
  ctx.fpscr.disableFlushMode();
  ctx.f1.f64 = xa::I3dl2ToNative(ctx.r4.u32, ctx.r5.u32, ctx.r1.u32 - 128);
}

ITC_REGS_STEP(XAudioPcmCodecProcess) {
  ctx.fpscr.disableFlushMode();
  const uint32_t codec = ctx.r3.u32;
  const uint64_t iface = ctx.r5.u64;
  const uint32_t thread = Thread(ctx);
  Framed(ctx, 192, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::PcmCodecProcess(codec, iface, thread, frame, call);
  });
}

ITC_REGS_STEP(XAudioResamplerProcess) {
  const uint32_t state = ctx.r3.u32;
  Framed(ctx, 128, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::ResamplerProcess(state, frame, call);
  });
}

ITC_REGS_STEP(XAudioReverbLowPass) {
  xa::ReverbLowPass(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32);
}

#define ITC_XAUDIO_DELAY_STEP(name, function)                                      \
  ITC_REGS_STEP(name) {                                      \
    xa::function(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32);            \
  }
ITC_XAUDIO_DELAY_STEP(XAudioReverbDelay512, ReverbDelay512)
ITC_XAUDIO_DELAY_STEP(XAudioReverbDelay2048, ReverbDelay2048)
ITC_XAUDIO_DELAY_STEP(XAudioReverbDelay1024, ReverbDelay1024)
#undef ITC_XAUDIO_DELAY_STEP

ITC_REGS_STEP(XAudioReverbAllPass128) {
  xa::ReverbAllPass128(ctx.r3.u32, ctx.r4.u32);
}
ITC_REGS_STEP(XAudioReverbAllPass256) {
  xa::ReverbAllPass256(ctx.r3.u32, ctx.r4.u32);
}
ITC_REGS_STEP(XAudioReverbAllPass512) {
  xa::ReverbAllPass512(ctx.r3.u32, ctx.r4.u32);
}
ITC_REGS_STEP(XAudioReverbAllPass512To) {
  xa::ReverbAllPass512To(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
}
ITC_REGS_STEP(XAudioReverbCrossfadeDelay) {
  ctx.r3.u64 = xa::ReverbCrossfadeDelay(ctx.r3.u64, ctx.r4.u32, ctx.r5.u32, ctx.r1.u32);
}
ITC_REGS_STEP(XAudioReverbCrossfadeDelay256) {
  xa::ReverbCrossfadeDelay256(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r1.u32);
}
// The frame below r1 (the original's 17,888 bytes) is written as the
// original leaves it; r3 as it does.
ITC_REGS_STEP(XAudioReverbCoreProcess) {
  ctx.r3.u64 = xa::ReverbCoreProcess(ctx.r3.u64, ctx.r4.u32, ctx.r5.u32, ctx.r1.u32);
}

// In the original's frame (432 bytes; memcpy's original, where its plain
// C++ refuses, runs below it); r3 as the original leaves it.
ITC_REGS_STEP(XAudioReverbCoreApply) {
  ctx.fpscr.disableFlushMode();
  const uint32_t core = ctx.r3.u32, params = ctx.r4.u32;
  Framed(ctx, 432, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::ReverbCoreApply(core, params, frame, call);
  });
}

ITC_REGS_STEP(XAudioReverbCoreInit) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = xa::ReverbCoreInit(ctx.r3.u32);
}

// In the original's frames (112, 128 and 128 bytes), with their back chains.
ITC_REGS_STEP(XAudioI3dl2ParamsConstruct) {
  ctx.fpscr.disableFlushMode();
  const uint32_t object = ctx.r3.u32, flag = ctx.r4.u32;
  Framed(ctx, 112, [&](const xa::GuestCall&, uint32_t frame) {
    return xa::I3dl2ParamsConstruct(object, flag, frame);
  });
}

ITC_REGS_STEP(XAudioReverbConstruct) {
  ctx.fpscr.disableFlushMode();
  const uint64_t reverb = ctx.r3.u64;
  const uint32_t descriptor = ctx.r4.u32;
  Framed(ctx, 128, [&](const xa::GuestCall&, uint32_t frame) {
    xa::ReverbConstruct(uint32_t(reverb), descriptor, frame);
    return reverb;
  });
}

ITC_REGS_STEP(XAudioReverbCreate) {
  ctx.fpscr.disableFlushMode();
  const uint32_t descriptor = ctx.r3.u32, allocator = ctx.r4.u32, out = ctx.r5.u32;
  Framed(ctx, 128, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::ReverbCreate(descriptor, allocator, out, frame, call);
  });
}

// In the original's frames (192, 144 and 192 bytes), with their back chains.
ITC_REGS_STEP(XAudioI3dl2SetParameter) {
  ctx.fpscr.disableFlushMode();
  const uint32_t object = ctx.r3.u32, index = ctx.r4.u32, value = ctx.r5.u32;
  Framed(ctx, 192, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::I3dl2SetParameter(object, index, value, frame, call);
  });
}

ITC_REGS_STEP(XAudioReverbRun) {
  ctx.fpscr.disableFlushMode();
  const uint64_t core = ctx.r3.u64;
  const uint32_t inputs = ctx.r4.u32, outputs = ctx.r5.u32;
  const uint32_t thread = Thread(ctx);
  Framed(ctx, 144, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::ReverbRun(core, inputs, outputs, thread, frame, call);
  });
}

ITC_REGS_STEP(XAudioReverbProcess) {
  ctx.fpscr.disableFlushMode();
  const uint32_t reverb = ctx.r3.u32, input = ctx.r4.u32, output = ctx.r5.u32;
  const uint32_t thread = Thread(ctx);
  Framed(ctx, 192, [&](const xa::GuestCall& call, uint32_t frame) {
    return xa::ReverbProcess(reverb, input, output, thread, frame, call);
  });
}

#define ITC_XAUDIO_KERNEL_STEP(name, function)                     \
  ITC_REGS_STEP(name) {                      \
    ctx.r3.u64 = xa::function(ctx.r3.u32, ctx.r1.u32);       \
  }
ITC_XAUDIO_KERNEL_STEP(XAudioResampleMono, ResampleMono)
ITC_XAUDIO_KERNEL_STEP(XAudioResampleStereo, ResampleStereo)
ITC_XAUDIO_KERNEL_STEP(XAudioResampleMonoScalar, ResampleMonoScalar)
ITC_XAUDIO_KERNEL_STEP(XAudioResampleStereoScalar, ResampleStereoScalar)
ITC_XAUDIO_KERNEL_STEP(XAudioCopyStereo, CopyStereo)
ITC_XAUDIO_KERNEL_STEP(XAudioCopyStereoScalar, CopyStereoScalar)
#undef ITC_XAUDIO_KERNEL_STEP

#define ITC_XAUDIO_FILL_STEP(name, groups)                       \
  ITC_REGS_STEP(name) {                    \
    xa::FillDelayLine(ctx.r3.u32, groups);                 \
    /* (r11 = 0: a leftover for recompiled callers, none now) */ \
  }
ITC_XAUDIO_FILL_STEP(XAudioFillDelayLine2048, 2048)
ITC_XAUDIO_FILL_STEP(XAudioFillDelayLine64, 64)
ITC_XAUDIO_FILL_STEP(XAudioFillDelayLine16, 16)
ITC_XAUDIO_FILL_STEP(XAudioFillDelayLine256, 256)
ITC_XAUDIO_FILL_STEP(XAudioFillDelayLine32, 32)
ITC_XAUDIO_FILL_STEP(XAudioFillDelayLine128, 128)
ITC_XAUDIO_FILL_STEP(XAudioFillDelayLine512, 512)
#undef ITC_XAUDIO_FILL_STEP

}  // namespace hooks

#define ITC_XAUDIO_OBJECTS_ADAPTER(address, step) \
  ITC_NATIVE_ENTRY(address, ITC_FLAG(native_xaudio_objects)) { \
    hooks::step(ctx);                       \
  }

// The reverb's functions only native callers reach (ReverbCore::Process
// sub_82463B90 from Reverb::Run, which Reverb::Process reaches; Reverb::Run
// sub_82465258, I3dl2::SetParameter sub_824696F0, ReverbCore::Apply
// sub_82467A18, ReverbCore::Init sub_82468848, I3dl2::ToNative sub_82469418,
// Reverb::Reverb sub_82465608, I3dl2Params sub_82469848, ReverbCore::Defaults
// sub_82467538, ReverbCore::SetStereo sub_824679F8, FilterCoefficient
// sub_824675B8, LargestPrimeBelow sub_8246DFE8 and the delay lines' fills
// sub_82467720 to sub_82467990) have no adapters: their register steps
// above are the harness's, and the flag switches their callers.
ITC_XAUDIO_OBJECTS_ADAPTER(82466B78, XAudioCodecSize)
ITC_XAUDIO_OBJECTS_ADAPTER(82466840, XAudioMatrixSize)
ITC_XAUDIO_OBJECTS_ADAPTER(82463B78, XAudioReverbSize)
ITC_XAUDIO_OBJECTS_ADAPTER(825A60E0, XAudioMeterSize)
ITC_XAUDIO_OBJECTS_ADAPTER(82466E80, XAudioCodecGetInfo)
ITC_XAUDIO_OBJECTS_ADAPTER(82465BE0, XAudioMatrixGetInfo)
ITC_XAUDIO_OBJECTS_ADAPTER(825A5778, XAudioMeterGetInfo)
ITC_XAUDIO_OBJECTS_ADAPTER(8246A920, XAudioCodecGetState)
ITC_XAUDIO_OBJECTS_ADAPTER(82465C08, XAudioMatrixSetOverwrite)
ITC_XAUDIO_OBJECTS_ADAPTER(8246CE70, XAudioObjectRelease)
ITC_XAUDIO_OBJECTS_ADAPTER(82466BA0, XAudioCodecCreate)
ITC_XAUDIO_OBJECTS_ADAPTER(82466EE8, XAudioCodecDestruct)
ITC_XAUDIO_OBJECTS_ADAPTER(8246CE68, XAudioPcmCodecInnerDestroy)
ITC_XAUDIO_OBJECTS_ADAPTER(8246A918, XAudioXmaCodecInnerDestroy)
ITC_XAUDIO_OBJECTS_ADAPTER(82465BD8, XAudioMatrixInnerDestroy)
ITC_XAUDIO_OBJECTS_ADAPTER(82466888, XAudioMatrixCreate)
ITC_XAUDIO_OBJECTS_ADAPTER(825A6460, XAudioMeterCreate)
ITC_XAUDIO_OBJECTS_ADAPTER(825A6138, XAudioMeterInit)
ITC_XAUDIO_OBJECTS_ADAPTER(82467078, XAudioCodecSetFlags)
ITC_XAUDIO_OBJECTS_ADAPTER(824674D8, XAudioCodecCompletePacket)
ITC_XAUDIO_OBJECTS_ADAPTER(824699E0, XAudioCodecFlushPackets)
ITC_XAUDIO_OBJECTS_ADAPTER(8246CEC8, XAudioCodecFlush)
ITC_XAUDIO_OBJECTS_ADAPTER(8246CFA8, XAudioPcmCodecSetFormat)
ITC_XAUDIO_OBJECTS_ADAPTER(8246D410, XAudioPcmCodecStart)
ITC_XAUDIO_OBJECTS_ADAPTER(8246D500, XAudioPcmCodecStop)
ITC_XAUDIO_OBJECTS_ADAPTER(8246D630, XAudioCodecEndOfStream)
ITC_XAUDIO_OBJECTS_ADAPTER(8246D008, XAudioPcmCodecSetVolume)
ITC_XAUDIO_OBJECTS_ADAPTER(8246D0C8, XAudioPcmCodecSetPitch)
ITC_XAUDIO_OBJECTS_ADAPTER(8246D320, XAudioPcmCodecBaseSetFrequencyRatio)
ITC_XAUDIO_OBJECTS_ADAPTER(8246AB48, XAudioXmaCodecSetVolume)
ITC_XAUDIO_OBJECTS_ADAPTER(8246AC40, XAudioXmaCodecSetPitch)
ITC_XAUDIO_OBJECTS_ADAPTER(8246CEB8, XAudioPcmCodecSubmitPacket)
ITC_XAUDIO_OBJECTS_ADAPTER(8246A860, XAudioXmaCodecSubmitRegion)
ITC_XAUDIO_OBJECTS_ADAPTER(82465C30, XAudioMatrixInit)
ITC_XAUDIO_OBJECTS_ADAPTER(82465E50, XAudioMatrixSetMatrix)
ITC_XAUDIO_OBJECTS_ADAPTER(82466188, XAudioMatrixSetLevels)
ITC_XAUDIO_OBJECTS_ADAPTER(82466440, XAudioMatrixMix)
ITC_XAUDIO_OBJECTS_ADAPTER(825A6210, XAudioMeterProcess)
ITC_XAUDIO_OBJECTS_ADAPTER(824657C8, XAudioRenderDriverSetUp)
ITC_XAUDIO_OBJECTS_ADAPTER(82465410, XAudioReverbInnerDestroy)
ITC_XAUDIO_OBJECTS_ADAPTER(8246F140, XAudioResamplerProcess)
ITC_XAUDIO_OBJECTS_ADAPTER(8247E188, XAudioResampleMono)
ITC_XAUDIO_OBJECTS_ADAPTER(8247E260, XAudioResampleStereo)
ITC_XAUDIO_OBJECTS_ADAPTER(8247F558, XAudioCopyStereo)
ITC_XAUDIO_OBJECTS_ADAPTER(82462148, XAudioReverbSetParameters)
ITC_XAUDIO_OBJECTS_ADAPTER(8246D860, XAudioPcmCodecProcess)
ITC_XAUDIO_OBJECTS_ADAPTER(82465710, XAudioReverbCreate)
ITC_XAUDIO_OBJECTS_ADAPTER(82465428, XAudioReverbProcess)

// --- The small slots ported in the host-order plan's wave C (xaudio/objects.h;
// their lifted copies retired; none seen in play). Entries always on: no
// lifted copy is left to fall back to. ---

namespace {

// A callee's registers as the lifted bodies passed them: their own f2 to f13
// (0) and r31 given.
void LiftedCallFloats(lifted::Regs& regs, uint32_t r31) {
  lifted::Temp* const f = &regs.f2;
  for (int i = 0; i < 12; i++) {
    f[i].f64 = 0.0;
  }
  regs.caller_r31 = r31;
}

// The lifted bodies' frame: mflr's r12 (0 there) at sp - 8, the back chain
// at sp - bytes; the new stack pointer.
uint64_t LiftedFrame(const lifted::Regs& ctx, uint32_t bytes) {
  const uint32_t sp = ctx.r1.u32;
  guest::StoreU32(sp - 8, 0);
  const uint32_t frame = sp - bytes;
  guest::StoreU32(frame, sp);
  return (ctx.r1.u64 & 0xFFFFFFFF00000000ull) | frame;
}

}  // namespace

// sub_824658B8 AudioRenderDriver::Size (20).
ITC_NATIVE_ENTRY_ALWAYS(824658B8) { ctx.r3.u64 = xaudio::FactorySize(ctx.r4.u32, 20); }
// sub_825A5828: class 5's size (332).
ITC_NATIVE_ENTRY_ALWAYS(825A5828) { ctx.r3.u64 = xaudio::FactorySize(ctx.r4.u32, 332); }
// sub_825A2360: class 6's size (2,092).
ITC_NATIVE_ENTRY_ALWAYS(825A2360) { ctx.r3.u64 = xaudio::FactorySize(ctx.r4.u32, 2092); }
// sub_82465418: the owner (+12) to [r4].
ITC_NATIVE_ENTRY_ALWAYS(82465418) { ctx.r3.u64 = xaudio::ObjectOwnerOut(ctx.r3.u32, ctx.r4.u32); }
// sub_82465868: r3 to [r4] (r3 left).
ITC_NATIVE_ENTRY_ALWAYS(82465868) { xaudio::ObjectSelfOut(ctx.r3.u32, ctx.r4.u32); }
// sub_8245F218 XAudioSubmixVoice::GetState.
ITC_NATIVE_ENTRY_ALWAYS(8245F218) { ctx.r3.u64 = xaudio::SubmixGetState(ctx.r3.u32, ctx.r4.u32); }
// sub_8245E308 XAudioVoice::GetCallbackContext.
ITC_NATIVE_ENTRY_ALWAYS(8245E308) {
  ctx.r3.u64 = xaudio::VoiceGetCallbackContext(ctx.r3.u32, ctx.r4.u32);
}
// sub_82461490 XAudioVoice::GetEffectEnabled.
ITC_NATIVE_ENTRY_ALWAYS(82461490) {
  ctx.r3.u64 = xaudio::VoiceGetEffectEnabled(ctx.r3.u32, ctx.r4.u64, ctx.r5.u32);
}
// sub_824614C8 XAudioVoice::SetEffectEnabled.
ITC_NATIVE_ENTRY_ALWAYS(824614C8) {
  ctx.r3.u64 = xaudio::VoiceSetEffectEnabled(ctx.r3.u32, ctx.r4.u64, ctx.r5.u64);
}
// sub_824601F8 XAudioAllocator::Reserve (r3 left).
ITC_NATIVE_ENTRY_ALWAYS(824601F8) { xaudio::AllocatorReserve(ctx.r3.u32, ctx.r4.u64); }

// sub_8246CEC0: the PCM codec's slot +36, CodecBase::SubmitRegion on +16 (a
// tail call: the caller's lr).
ITC_NATIVE_ENTRY_ALWAYS(8246CEC0) {
  ctx.r3.u64 = ctx.r3.u64 + 16;
  LiftedCallFloats(ctx, 0);
  lifted::CallFromContext(ctx, 0x8246A1C0);
}
// sub_82460368 and sub_82460398: the allocator's thunks (this - 4) to
// sub_82460410 and sub_82460470 (tail calls).
ITC_NATIVE_ENTRY_ALWAYS(82460368) {
  ctx.r3.u64 = ctx.r3.u64 - 4;
  lifted::CallFromContext(ctx, 0x82460410);
}
ITC_NATIVE_ENTRY_ALWAYS(82460398) {
  ctx.r3.u64 = ctx.r3.u64 - 4;
  lifted::CallFromContext(ctx, 0x82460470);
}

// sub_824613A0 XAudioVoice::GetEffectParameters: r4 the index; the effect
// object's slot +12 with r4 to r6 the caller's r5 to r7, in a 96-byte frame;
// E_INVALIDARG past the count.
ITC_NATIVE_ENTRY_ALWAYS(824613A0) {
  const uint64_t frame = LiftedFrame(ctx, 96);
  uint32_t entries = 0;
  const auto effect = xaudio::VoiceEffectObject(ctx.r3.u32, ctx.r4.u64, &entries);
  if (!effect) {
    ctx.r3.u64 = 0xFFFFFFFF80070057ull;  // lis/ori: sign-extended
    return;
  }
  lifted::Regs call = ctx;
  call.r1.u64 = frame;
  call.r3.u64 = *effect;
  call.r4.u64 = ctx.r5.u64;
  call.r5.u64 = ctx.r6.u64;
  call.r6.u64 = ctx.r7.u64;
  call.r10.u64 = entries;
  call.lr = 0x82461408;
  LiftedCallFloats(call, 0);
  const uint32_t slot = guest::LoadU32(lifted::VtableWord(*effect) + 12);
  lifted::CallFromContext(call, slot);
  ctx.r3.u64 = call.r3.u64;
  ctx.f1.f64 = call.f1.f64;
}

// sub_82460210 XAudioAllocator::Commit: r4 the attributes. With a capacity
// (+16), +12 = the attributes and +24 = XAudio::Alloc's block of it
// (E_OUTOFMEMORY when 0); in a 96-byte frame (r31, 0 in the lifted body,
// saved at sp - 16).
ITC_NATIVE_ENTRY_ALWAYS(82460210) {
  const uint32_t sp = ctx.r1.u32;
  const uint32_t allocator = ctx.r3.u32;
  const uint64_t attributes = ctx.r4.u64;
  guest::StoreU32(sp - 8, 0);
  guest::StoreU64(sp - 16, 0);
  const uint32_t frame = sp - 96;
  guest::StoreU32(frame, sp);
  const uint32_t capacity =
      guest::LoadU32(schema::XAudioBumpAllocator(allocator).capacity_address());
  if (capacity == 0) {
    ctx.r3.u64 = 0;
    return;
  }
  guest::StoreU32(allocator + 12, uint32_t(attributes));
  lifted::Regs call = ctx;
  call.r1.u64 = (ctx.r1.u64 & 0xFFFFFFFF00000000ull) | frame;
  call.r3.u64 = 0xFFFFFFFF82954F20ull;  // lis/addi: sign-extended
  call.r4.u64 = capacity;
  call.r5.u64 = attributes;
  call.lr = 0x8246025C;
  LiftedCallFloats(call, uint32_t(ctx.r3.u64));
  lifted::CallFromContext(call, 0x8245EF80);
  const uint32_t block = call.r3.u32;
  guest::StoreU32(allocator + 24, block);
  ctx.f1.f64 = call.f1.f64;
  ctx.r3.u64 = block != 0 ? 0 : 0xFFFFFFFF8007000Eull;
}
