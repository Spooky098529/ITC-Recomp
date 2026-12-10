# Keyboard

On `keyboard` (2026-12-10). `input_type` in `itc.toml` picks player 1's
controls, one or the other (the user's call): `"gamepad"` (the default) or
`"keyboard"`. With `"keyboard"`, our XInput answers
(`src/input/xinput.cpp`) give player 1 the keyboard alone
(`src/input/keyboard.*`), always connected, and don't read slot 1's
gamepad; a stick is at full deflection where a key holds it, and rumble is
a no-op that succeeds.

Keys press controller controls (`a`, `b`, `x`, `y`, `start`, `back`, the
shoulders, triggers, stick presses, d-pad and the eight stick directions),
by two sets of bindings in `itc.toml`:

- `[keyboard_menu]`: in every menu, the pause menu included.
- `[keyboard_race]`: while racing.

Each is a flag named `keyboard_menu.<control>` or `keyboard_race.<control>`
(so `--keyboard_race.a="Space"` works on the command line too); values are
SDL key names (`SDL_GetScancodeFromName`), several separated by commas;
unknown names are warned about in the log. The defaults are in
`keyboard.cpp` and the shipped `itc.toml`. `--log_keyboard` logs the keys and each change of set.

Racing means the race's draw step ran on the last logic pass and the pause
screen's Draw handler didn't (`GameMessages_InRace`,
`GameMessages_Paused`). Screens drawn over a race that aren't the pause
menu (the race's end, results) may count as racing; the race set binds
`a` to Return too, so they can be confirmed either way. A key held when
the set changes presses nothing until it's let go (Escape, start in a
race, would otherwise be the pause menu's back at once).

Not checked yet: the user's drive through the menus, pause menu and a race.
