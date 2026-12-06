// Finds game state that advances on render-only passes (--find_per_frame_state).
//
// A render-only pass should leave game state alone; anything that counts
// frames there runs too fast at high frame rates (the race start countdown
// did). Every two seconds, guest memory is compared before and after a
// render-only pass, and words that step like a timer (a float by +-1/30 or
// +-1/60, an integer by +-1) are logged and watched. On later render-only
// passes, each watched word is checked around every main loop tick handler
// and every game message, to name the code that advances it.

#pragma once

#include <atomic>
#include <cstdint>

namespace debug {

namespace detail {
// Whether FrameStateDiff_Before and After have work: --find_per_frame_state
// on and the pass render-only, as each pass's start (FrameStateDiff_OnPassStart)
// leaves it. Checked inline, so the wraps (~48 call sites, every handler and
// message) pay a load when it's off.
extern bool g_frame_state_diff_on;
void FrameStateDiffBefore();
void FrameStateDiffAfter(const char* kind, uint32_t id);
// --debug_hide is empty (read once, at the first IsHidden): nothing hidden,
// answered inline without copying and walking the flag's string.
extern std::atomic<int8_t> g_nothing_hidden;  // -1 not read yet, 0 or 1
bool IsHiddenSlow(uint32_t function);
}  // namespace detail

// Main thread, as a main loop pass is about to start (after the frame wait).
void FrameStateDiff_OnPassStart(bool render_only);

// Main thread, around a tick handler (by its target) or a delivered message
// (by its id), on render-only passes.
inline void FrameStateDiff_Before() {
  if (detail::g_frame_state_diff_on) {
    detail::FrameStateDiffBefore();
  }
}
inline void FrameStateDiff_After(const char* kind, uint32_t id) {
  if (detail::g_frame_state_diff_on) {
    detail::FrameStateDiffAfter(kind, id);
  }
}

// Watches a guest word from now on, logging every change with its values.
void FrameStateDiff_Watch(uint32_t address);

// Testing (--debug_hide): whether a wrapped draw function is never to run.
inline bool IsHidden(uint32_t function) {
  if (detail::g_nothing_hidden.load(std::memory_order_relaxed) == 1) {
    return false;
  }
  return detail::IsHiddenSlow(function);
}

// Vec4::Transform's work (matrix_math::Vec4Transform: out = v * m) inside
// the same checks its override (sub_820AB560) puts around it: nothing when
// --debug_hide names it, else the work between FrameStateDiff_Before and
// After. Native callers of Vec4::Transform call this instead of the plain
// C++ alone.
void Vec4Transform(uint32_t out, uint32_t m, uint32_t v);

// --watch_lights (with --find_per_frame_state): watches the first two
// lights' words of a light list Billboards::Record (sub_8209CC38) draws, the
// first 64 lists seen. Called by its wrap and by its native callers.
void WatchLights(uint32_t list);

}  // namespace debug
