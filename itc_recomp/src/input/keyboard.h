// The keyboard as player 1's pad. Keys press pad controls (buttons,
// triggers, stick directions) by two sets of bindings from itc.toml: the
// menu set ([keyboard_menu]) in every menu, the pause menu included, and the
// race set ([keyboard_race]) while racing. Only with input_type = "keyboard",
// and then in place of slot 1's gamepad, which isn't read (xinput.cpp).
//
// A key held when the set changes (Escape pausing the race, say) presses
// nothing until it's let go, so it doesn't also act in the new set.

#pragma once

#include <cstdint>

namespace input {

// The pad controls keys press, in XInput's terms.
struct KeyboardPad {
  uint16_t buttons;  // XINPUT_GAMEPAD_* bits
  uint8_t left_trigger;
  uint8_t right_trigger;
  int16_t thumb_lx;
  int16_t thumb_ly;  // positive up
  int16_t thumb_rx;
  int16_t thumb_ry;
};

// UI thread, once SDL's video subsystem has started and the log is open:
// reads the bindings and starts watching key events.
void Keyboard_Start();

// Whether the keyboard is player 1 (--input_type=keyboard; "gamepad" by
// default).
bool Keyboard_Enabled();

// The game's main thread (the input update's): the controls the keys hold
// now, by the bindings for where the game is (a race or a menu). False when
// the keyboard is off.
bool Keyboard_Read(KeyboardPad* pad);

}  // namespace input
