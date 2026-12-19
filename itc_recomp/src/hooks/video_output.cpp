// The video output's device lock natively: adapters in front of
// src/graphics/video_output.h (docs/functions/video-output.md). Each leaves
// r3 as the original does (the return value, or r3 as it came for
// ReleaseThreadOwnership), except UnlockDevice, which has none and leaves r3
// as it came where the original leaves Semaphore::Signal's leftover (its
// callers don't read it). The flag is read by each adapter: the constructor and the
// lock and unlock switch together (a lock made by one side is used only by
// it), so it's meant to be set at launch, not changed while the game runs.

#include "guest.h"
#include "hooks/native_entry.h"
#include "lifted/originals.h"

#include "base/flags.h"
#include "base/log.h"
#include "graphics/resolve.h"
#include "graphics/video_output.h"
#include "native/renderer.h"

ITC_FLAG_BOOL(native_video_output, true, "ITC",
              "Run the video output's device lock (docs/functions/video-output.md: "
              "VideoOutput::VideoOutput sub_8258DB18, VideoOutput::LockDevice sub_8258D8C8, "
              "VideoOutput::UnlockDevice sub_8258D908, over a host std::binary_semaphore in "
              "place of the game's semaphore at +224; Device::AcquireThreadOwnership "
              "sub_8229D9D0, Device::ReleaseThreadOwnership sub_8229DA10, the current "
              "thread's id sub_825B9A60) natively instead of through the translated code (the "
              "same results, the semaphore's bytes aside; checked by "
              "--run_harnesses=video_output). Set at launch: the constructor and the lock "
              "switch together.");

namespace vo = graphics::video_output;

#define ITC_VIDEO_OUTPUT(address, ...)       \
  ITC_NATIVE_ENTRY(address, ITC_FLAG(native_video_output)) { \
    __VA_ARGS__;                             \
  }

ITC_VIDEO_OUTPUT(825B9A60, ctx.r3.u64 = vo::CurrentThreadId())
ITC_VIDEO_OUTPUT(8229D9D0, ctx.r3.u64 = vo::AcquireThreadOwnership(ctx.r3.u32))
ITC_VIDEO_OUTPUT(8229DA10, vo::ReleaseThreadOwnership(ctx.r3.u32))
ITC_VIDEO_OUTPUT(8258DB18, ctx.r3.u64 = vo::Construct(ctx.r3.u32))
ITC_VIDEO_OUTPUT(8258D8C8, ctx.r3.u64 = vo::LockDevice(ctx.r3.u32))
ITC_VIDEO_OUTPUT(8258D908, vo::UnlockDevice(ctx.r3.u32, ctx.r4.u32))

ITC_FLAG_BOOL(native_front_buffer_resolve, true, "ITC",
              "Run the frame's end resolve (VideoOutput::ResolveFrontBuffer sub_8258D998) "
              "natively inside its wrap instead of through the lifted code (the same writes; "
              "the device's Resolve a guest call)");

ITC_FLAG_BOOL(native_resolve, true, "ITC",
              "Run the graphics library's Device::Resolve (sub_822AFA58) natively inside its "
              "wrap (src/graphics/resolve.h): the copy and clear registers in the register "
              "shadow, the dirty masks, the flags, the texture's fences and the fence list kept, "
              "its GPU packets dropped; checked by frame dumps");

namespace {

// Guest calls through `ctx`: r1, lr and the registers given set (f1 when
// given), r1 put back and the flush mode turned off again after each.
vo::GuestCall Call(lifted::Regs& ctx) {
  return [&ctx](uint32_t function, uint32_t sp, uint32_t return_address,
                std::initializer_list<uint64_t> args, std::optional<double> f1) {
    const uint64_t stack = ctx.r1.u64;
    ctx.r1.u64 = sp;
    // r3 to r10, in order in the view.
    lifted::Temp* reg = &ctx.r3;
    for (uint64_t value : args) {
      (reg++)->u64 = value;
    }
    if (f1) {
      ctx.f1.f64 = *f1;
    }
    ctx.lr = return_address;
    lifted::CallFromContext(ctx, function);
    ctx.r1.u64 = stack;
    ctx.fpscr.disableFlushMode();
    return ctx.r3.u64;
  };
}

}  // namespace

// The frame's end (see "The end of a frame" in docs/archived_docs/gpu-functions.md):
// sub_8258D998(video output) resolves render target 0 into one of two front
// buffer textures (video output + 4 * (68 + *(+268))) with the library's
// Resolve; the native renderer shows that target.
ITC_NATIVE_ENTRY_ALWAYS(8258D998) {
  uint32_t video_output = ctx.r3.u32;
  uint32_t front_buffer =
      guest::LoadU32(video_output + 4 * (68 + guest::LoadU32(video_output + 268)));
  native::Renderer_FrontBufferResolve(guest::LoadU32(video_output + 140), front_buffer);
  if (!ITC_FLAG(native_front_buffer_resolve)) {
    lifted::original::c8258D998(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = vo::ResolveFrontBuffer(video_output, ctx.r1.u32, Call(ctx));
}

// The library's Resolve (r3 device, r4 flags, r5 source rect, r6
// destination texture, r7 destination point, r8 level, r9 slice, r10 clear
// color as 4 floats, f1 clear Z): the front buffer's (above). The renderer's
// resolves are its own (render::Resolve), not this one.
ITC_NATIVE_ENTRY_ALWAYS(822AFA58) {
  if (!ITC_FLAG(native_resolve)) {
    lifted::original::c822AFA58(ctx);
    return;
  }
  lifted::Enter(ctx, [](const lifted::Args& a) -> lifted::Result {
    graphics::resolve::Resolve(uint32_t(a.r1), a.r13, uint32_t(a.r[0]), uint32_t(a.r[1]),
                               uint32_t(a.r[2]), uint32_t(a.r[3]), uint32_t(a.r[4]),
                               uint32_t(a.r[5]), uint32_t(a.r[6]), uint32_t(a.r[7]), a.f[0]);
    return {a.r[0], a.f[0]};  // r3 not kept (no caller reads it)
  });
}
