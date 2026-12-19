// Key names for itcconfig's bindings (docs/archived_docs/launcher.md): the key pressed, by
// its physical place on the keyboard, named as SDL names it, which is what
// the game reads back (SDL_GetScancodeFromName in src/input/keyboard.cpp
// and src/app/hotkeys.cpp).

#pragma once

#include <cstdint>
#include <string>

namespace launcher {

// A key's native code:
//   Linux: a Qt key event's nativeScanCode() (X11 and Wayland alike: the
//          kernel's key code + 8).
//   Windows: a WM_KEYDOWN's scan code (lParam bits 16-23), with 0x100 added
//          for an extended key (lParam bit 24).
// Its name, empty for keys SDL has no name for.
std::string KeyName(uint32_t native_code);

// Whether it's Ctrl, Alt or Shift (left or right).
bool IsModifier(uint32_t native_code);

}  // namespace launcher
