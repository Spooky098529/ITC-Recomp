// The keyboard as player 1, with input_type = "keyboard" (in place of slot
// 1's gamepad, which isn't read then). Two sets of bindings from itc.toml,
// named for the game's actions:
//
// - [keyboard_menu]: in every menu, the pause menu included. Each action
//   presses the pad control the menus read for it (confirm is A, back is
//   B, ...), given to the game as player 1's pad (xinput.cpp).
// - [keyboard_race]: while racing. The race's actions, as the game's
//   controller options name them (Accel, Brake, Shift Up, Nitro, ...), read
//   by PlayerControl::ReadPad in place of the pad's controls, whichever
//   buttons the player's control map gives them.

#pragma once

#include <cstdint>

namespace input {

// The pad controls the menu keys press, in XInput's terms.
struct KeyboardPad {
  uint16_t buttons;  // XINPUT_GAMEPAD_* bits
  uint8_t left_trigger;
  uint8_t right_trigger;
  int16_t thumb_lx;
  int16_t thumb_ly;  // positive up
  int16_t thumb_rx;
  int16_t thumb_ry;
};

// The race's actions: the control map's words (save data +0x1F888, 120
// bytes a player) the controller options page edits, named by its labels
// (strings 348-359), and pause (word 14). Which word is which action:
// docs/archived_docs/keyboard.md (the page's slot order, corrected by a drive and the
// code reading them).
enum class RaceAction {
  kSteerLeft,   // Handle, word 0
  kSteerRight,  // Handle, word 0
  kAccel,       // word 1
  kBrake,       // word 2
  kBackView,    // word 8
  kViewChange,  // word 5
  kShiftUp,     // word 6
  kShiftDown,   // word 7
  kHandBrake,   // word 3
  kPassing,     // word 9
  kHorn,        // word 10
  kSwingLeft,   // Swing, word 12
  kSwingRight,  // Swing, word 12
  kNitro,       // word 13
  kPause,       // word 14
  kCount,
};

struct RaceKeys {
  bool held[int(RaceAction::kCount)];
  bool pressed[int(RaceAction::kCount)];  // held now, not at the last read

  bool Held(RaceAction a) const { return held[int(a)]; }
  bool Pressed(RaceAction a) const { return pressed[int(a)]; }
};

// UI thread, once SDL's video subsystem has started and the log is open:
// reads the bindings and starts watching key events.
void Keyboard_Start();

// Whether the keyboard is player 1 (--input_type=keyboard; "gamepad" by
// default).
bool Keyboard_Enabled();

// The game's main thread (the input update's): the pad controls the menu
// keys hold now. False when the keyboard is off.
bool Keyboard_Read(KeyboardPad* pad);

// The game's main thread (PlayerControl::ReadPad's, once a tick): the race
// actions' keys; pressed counts from the last call. False when the keyboard
// is off.
bool Keyboard_ReadRace(RaceKeys* keys);

// The race actions' keys held now, for a read between the game's ticks
// (delta time's camera stick, docs/archived_docs/delta-time.md, "Delta time fixes"):
// Keyboard_ReadRace's held without its pressed (all false) and without
// touching the counts its pressed come from. False when the keyboard is off.
bool Keyboard_PeekRace(RaceKeys* keys);

}  // namespace input
