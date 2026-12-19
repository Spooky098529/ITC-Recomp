// Diagnostics (--log_slow_frames, with --log_level=info): in races, every
// frame much slower than the frames around it (over 1.5 times the median of
// the last 64 and at least 4 ms over it), logged with what happened since
// the frame before it: on the render thread, the frame's own draw time, its
// present, textures loaded, shader objects and pipelines made (Direct3D 11's
// HLSL compiles apart); on the main thread, how late the tick's list came and
// the logic's work for it; on any thread, the game's file reads. Every 10 s,
// how many slow frames there were and how many had each kind of work, to
// tell streaming from other causes (docs/archived_docs/known-issues.md, "Microstutter
// while driving").

#pragma once

#include <cstdint>

namespace native {
struct FrameCosts;
}

namespace debug {

// Whether --log_slow_frames is set.
bool SlowFrames_On();

// Any thread: one of the game's file reads (src/game_data/).
void SlowFrames_AddFileRead(uint64_t bytes, int64_t ns);

// Main thread: a tick's logic work, from its release to the wait for the
// next, and the part of it spent waiting for the render thread.
void SlowFrames_AddTickWork(int64_t ns, int64_t wait_for_render_ns);

// Render thread: a tick's list arrived, this far past its slot (the last
// list's start plus a tick; negative when early).
void SlowFrames_ListArrived(int64_t late_ns);

// Render thread: a frame's drawing starts.
void SlowFrames_FrameStart();

// Render thread: a frame was presented. `costs` is the tick frame's work
// (null for an in-between frame drawn from the kept frame); `present_ns`
// the present call's own time (negative when not measured).
void SlowFrames_OnPresent(const native::FrameCosts* costs, int64_t present_ns);

}  // namespace debug
