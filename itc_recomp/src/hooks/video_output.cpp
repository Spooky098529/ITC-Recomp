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

ITC_FLAG_BOOL(native_resolve, true, "ITC",
              "Run the graphics library's Device::Resolve (sub_822AFA58) natively inside its "
              "wrap (src/graphics/resolve.h): the copy and clear registers in the register "
              "shadow, the dirty masks, the flags, the texture's fences and the fence list kept, "
              "its GPU packets dropped; checked by frame dumps");

// The frame's end (the frame driver's listener 3, sub_82091BC0):
// sub_8258D998(video output) resolved render target 0 into one of the two
// front buffer textures (video output + 4 * (68 + *(+268))) with the
// library's Resolve; the renderer takes that texture as the frame to show.
ITC_NATIVE_ENTRY_ALWAYS(8258D998) {
  const uint32_t video_output = ctx.r3.u32;
  const uint32_t front_buffer =
      guest::LoadU32(video_output + 4 * (68 + guest::LoadU32(video_output + 268)));
  native::Renderer_FrontBufferResolve(guest::LoadU32(video_output + 140), front_buffer);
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
