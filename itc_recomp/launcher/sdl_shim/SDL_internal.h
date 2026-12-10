// Stands in for SDL's own SDL_internal.h, so key_names.cpp can include SDL's
// table of Linux key codes (src/events/scancodes_linux.h), which needs only
// SDL_Scancode from it.
#pragma once
#include <SDL3/SDL_scancode.h>
