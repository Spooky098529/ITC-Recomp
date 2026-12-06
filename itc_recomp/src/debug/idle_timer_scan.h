// Finds the title screen's idle timer (--find_idle_timer): logs guest words
// that step steadily like a timer in menus, and their values when a race
// (the attract race) starts.

#pragma once

#include <cstdint>

namespace debug {

// Main thread, as a main loop pass is about to start (after the frame wait).
void IdleTimerScan_OnPassStart(bool render_only, bool in_race);

// Main thread, around a tick handler (by its target) or a delivered message
// handler (by its target), on logic passes: logs the handler changing a
// steady timer.
namespace detail {
// Whether IdleTimerScan_Before and After have work, as each pass's start
// leaves it (Before: --find_idle_timer on a logic pass; After: that or
// --log_boot_modes; After's is on until the first pass starts). Checked
// inline, so every handler and message pays a load when they're off.
extern bool g_idle_timer_before;
extern bool g_idle_timer_after;
void IdleTimerScanBefore();
void IdleTimerScanAfter(const char* kind, uint32_t id);
}  // namespace detail

inline void IdleTimerScan_Before() {
  if (detail::g_idle_timer_before) {
    detail::IdleTimerScanBefore();
  }
}
inline void IdleTimerScan_After(const char* kind, uint32_t id) {
  if (detail::g_idle_timer_after) {
    detail::IdleTimerScanAfter(kind, id);
  }
}

}  // namespace debug
