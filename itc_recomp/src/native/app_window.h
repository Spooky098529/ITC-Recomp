// The app's window: our renderer's (see "One window" in
// docs/archived_docs/native-renderer.md). Since our own start-up (src/app/main.cpp,
// 2026-11-15) the SDK makes no window: its events (a close) go to our
// main-thread loop. Its key presses go to the PC hotkeys (src/app/hotkeys.h)
// and, with input_type = "keyboard", the keyboard's controls
// (src/input/keyboard.h).

#pragma once

#include <SDL3/SDL.h>

namespace native {

// Main thread, when our renderer has created its window: its title, and the
// hotkeys started.
void AppWindow_AdoptOurWindow(SDL_Window* window);

}  // namespace native
