#include "key_names.h"

#include <SDL3/SDL_keyboard.h>

#include <iterator>

// SDL's own table from Linux key codes to its scancodes (the shim in
// sdl_shim/ stands in for the SDL_internal.h it includes).
#include "events/scancodes_linux.h"

namespace launcher {
namespace {

SDL_Scancode Scancode(uint32_t native_scan_code) {
  if (native_scan_code < 8) {
    return SDL_SCANCODE_UNKNOWN;
  }
  const uint32_t code = native_scan_code - 8;
  if (code >= std::size(linux_scancode_table)) {
    return SDL_SCANCODE_UNKNOWN;
  }
  return linux_scancode_table[code];
}

}  // namespace

std::string KeyName(uint32_t native_scan_code) {
  const SDL_Scancode code = Scancode(native_scan_code);
  if (code == SDL_SCANCODE_UNKNOWN) {
    return {};
  }
  const char* name = SDL_GetScancodeName(code);
  return name ? name : "";
}

bool IsModifier(uint32_t native_scan_code) {
  switch (Scancode(native_scan_code)) {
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
