#include "key_names.h"

#include <SDL3/SDL_keyboard.h>

#include <iterator>

// SDL's own tables from the system's key codes to its scancodes (the shim
// in sdl_shim/ stands in for the SDL_internal.h they include).
#ifdef _WIN32
#include "events/scancodes_windows.h"
#else
#include "events/scancodes_linux.h"
#endif

namespace launcher {
namespace {

SDL_Scancode Scancode(uint32_t native_code) {
#ifdef _WIN32
  // As SDL indexes its table (WindowsScanCodeToSDLScanCode): the scan code's
  // low 7 bits, 0x80 for an extended key; Pause comes as 0x45 unextended
  // (NumLock's is extended), its index 0xC6.
  uint32_t scan = native_code & 0x7F;
  const bool extended = (native_code & 0x100) != 0;
  uint32_t index = scan | (extended ? 0x80 : 0);
  if (!extended && scan == 0x45) {
    index = 0xC6;
  }
  if (scan == 0 || index >= std::size(windows_scancode_table)) {
    return SDL_SCANCODE_UNKNOWN;
  }
  return windows_scancode_table[index];
#else
  if (native_code < 8) {
    return SDL_SCANCODE_UNKNOWN;
  }
  const uint32_t code = native_code - 8;
  if (code >= std::size(linux_scancode_table)) {
    return SDL_SCANCODE_UNKNOWN;
  }
  return linux_scancode_table[code];
#endif
}

}  // namespace

std::string KeyName(uint32_t native_code) {
  const SDL_Scancode code = Scancode(native_code);
  if (code == SDL_SCANCODE_UNKNOWN) {
    return {};
  }
  const char* name = SDL_GetScancodeName(code);
  return name ? name : "";
}

bool IsModifier(uint32_t native_code) {
  switch (Scancode(native_code)) {
    case SDL_SCANCODE_LCTRL:
    case SDL_SCANCODE_RCTRL:
    case SDL_SCANCODE_LALT:
    case SDL_SCANCODE_RALT:
    case SDL_SCANCODE_LSHIFT:
    case SDL_SCANCODE_RSHIFT:
      return true;
    default:
      return false;
  }
}

}  // namespace launcher
