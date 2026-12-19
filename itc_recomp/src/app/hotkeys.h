// PC hotkeys (docs/archived_docs/hotkeys.md): keys for what the PC version adds around
// the game (fullscreen, quitting), bound in itc.toml's [hotkeys] and working
// whatever input_type is. A binding is a key with any of Ctrl, Alt and Shift
// ("Alt+Return"); the modifiers held must be exactly the binding's.

#pragma once

#include <SDL3/SDL.h>

namespace app {

// Main thread, once our window exists: reads the bindings and starts
// watching key presses.
void Hotkeys_Start(SDL_Window* window);

// Whether this key press is a hotkey's (the keyboard's controls leave it
// out). Any thread SDL calls event watches on.
bool Hotkeys_Match(const SDL_KeyboardEvent& key);

}  // namespace app
