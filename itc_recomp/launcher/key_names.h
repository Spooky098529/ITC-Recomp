// Key names for itcconfig's bindings (docs/launcher.md): the key pressed, by
// its physical place on the keyboard, named as SDL names it, which is what
// the game reads back (SDL_GetScancodeFromName in src/input/keyboard.cpp
// and src/app/hotkeys.cpp).

#pragma once

#include <cstdint>
#include <string>

namespace launcher {

// The name of the key with this native scan code (a Qt key event's
// nativeScanCode(): on Linux, X11 and Wayland alike, the kernel's key code
// + 8); empty for keys SDL has no name for.
std::string KeyName(uint32_t native_scan_code);

// Whether it's Ctrl, Alt or Shift (left or right).
bool IsModifier(uint32_t native_scan_code);

}  // namespace launcher
