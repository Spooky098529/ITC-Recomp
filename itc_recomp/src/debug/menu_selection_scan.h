// Finds the pause menu's selection (--find_menu_selection), and the code that
// moves it, by pass type (docs/archived_docs/pause-menu-fix.md).
//
// While paused, guest memory is compared over a render-only pass every
// 300 ms. Words that change by a small integer step while a direction is
// held (listener 0's counters at +0x180 or +0x190 non-zero) and never while
// nothing is held are candidates. Candidates are then checked around every
// tick handler, message handler and screen update on every pass, and each
// change is logged with the code making it and the pass type.

#pragma once

#include <cstdint>

namespace debug {

// Main thread, as a main loop pass is about to start. `listener` is input
// listener 0's guest address (0 when not known yet).
void MenuSelectionScan_OnPassStart(bool render_only, bool paused,
                                   uint32_t listener);


// Main thread, around a tick handler, message handler or screen update.
namespace detail {
// Whether anything is watched (MenuSelectionScan_Active), as each pass's
// start leaves it: the candidates change only there, so Before and After
// have work only when it's set. Checked inline, so every handler, message
// and screen update pays a load when it's off.
extern bool g_menu_selection_scan_on;
void MenuSelectionScanBefore();
void MenuSelectionScanAfter(const char* kind, uint32_t id);
}  // namespace detail

// Whether anything is watched (--find_menu_selection found candidates, or
// --menu_watch is set).
inline bool MenuSelectionScan_Active() { return detail::g_menu_selection_scan_on; }

inline void MenuSelectionScan_Before() {
  if (detail::g_menu_selection_scan_on) {
    detail::MenuSelectionScanBefore();
  }
}
inline void MenuSelectionScan_After(const char* kind, uint32_t id) {
  if (detail::g_menu_selection_scan_on) {
    detail::MenuSelectionScanAfter(kind, id);
  }
}

}  // namespace debug
