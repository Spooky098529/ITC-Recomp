#pragma once
// --log_in_between_frames: with --tick_replay=on in a race, how the render
// thread spends each second: the tick's frames and the in-between frames it
// drew (their time), those it skipped and why, its waits for the next tick,
// and the backend's waits (the frame slot's fence, the swapchain's image,
// the submit and the present). Render thread only. Logged once a second.

#include <cstdint>

namespace debug {

bool InBetweenLog_On();

enum class InBetweenWait { kFence, kAcquire, kSubmit, kPresent, kCount };
enum class InBetweenSkip { kAmount, kCost, kCount };

// A tick's frame (Renderer_DrawList) and an in-between frame, start to end.
void InBetweenLog_TickFrame(int64_t ns);
void InBetweenLog_InBetween(int64_t ns, int64_t estimated_cost_ns);
// An in-between frame not drawn before the tick's next list.
void InBetweenLog_Skip(InBetweenSkip why);
// Waiting for the next tick's list.
void InBetweenLog_WaitTick(int64_t ns);
void InBetweenLog_Wait(InBetweenWait what, int64_t ns);
// A frame presented (tick or in-between): the intervals between them.
void InBetweenLog_Shown();

}  // namespace debug
