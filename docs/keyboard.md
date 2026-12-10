# Keyboard

On `keyboard` (2026-12-10). `input_type` in `itc.toml` picks player 1's
controls, one or the other (the user's call): `"gamepad"` (the default) or
`"keyboard"`. With `"keyboard"`, slot 1's gamepad isn't read, and player 1
is the keyboard (`src/input/keyboard.*`), always connected; rumble is a
no-op that succeeds.

The keys are bound to the game's actions, not to controller buttons (the
user's call), in two tables of `itc.toml`. Each action is a flag named
`keyboard_menu.<action>` or `keyboard_race.<action>` (so
`--keyboard_race.nitro="Left Shift"` works on the command line too); values
are SDL key names (`SDL_GetScancodeFromName`), several separated by commas;
unknown names are warned about in the log. The defaults are in
`keyboard.cpp` and the shipped `itc.toml`. `--log_keyboard` logs the keys
and the race actions pressed.

## Menus: `[keyboard_menu]`

The menus read the pad through the action mappers, so menu actions press
pad controls, given to the game as player 1's pad by our XInput answers
(`src/input/xinput.cpp`): `up`, `down`, `left`, `right` (the d-pad),
`confirm` (A), `back` (B). The other buttons do different things on
different screens (the help texts: LB and RB jump categories, teams or 100
ranks; LT and RT jump to the first and last, or zoom the paint shop's
camera; Y searches again or jumps to your rank), so they get general names
from their most common use (the user's pick): `option_1` (X), `option_2`
(Y), `previous_page` (LB), `next_page` (RB), `jump_first` (LT),
`jump_last` (RT), `pause` (START), `move_*` (the left stick). Menu keys
press the pad in races too (the race's end screens read it), where the
race's actions don't come from the pad (below).

## Races: `[keyboard_race]`

The race reads the player's actions in `PlayerControl::ReadPad`
(`racer_controllers.cpp`; `RacerControl::DriveByAiWithPad` after the
finish) through the player's control map (save data +0x1F888, 15 words, a
control code each), which the controller options page edits. That page's
labels (string table ids 348-359) name the actions, and `Settings::Read`
(`options-screen.md`) fills its slots from the map's words 0, 1, 2, 5, 6,
7, 8, 9, 10, 3, 12, 13. Taking the labels in that order was wrong for two:
the user's drive (2026-12-10) found word 3 is the hand brake (as
`Vehicle::ApplyInput` reads +10), so Hand Brake and Back View swap. The
others agree with the code where it's known (shift flags, the nitrous
toggle 0x10000, the horn's 0x20000 in the car sounds):

| Label | Word | ReadPad's use | Key action |
| --- | --- | --- | --- |
| Handle | 0 (+0) | steering +8 | `steer_left`, `steer_right` |
| Accel | 1 (+4) | throttle +4 | `accel` |
| Brake | 2 (+8) | brake +6 (reverse when stopped) | `brake` |
| View Change | 5 (+20) | pressed: flags 0x40 | `view_change` |
| Shift Up | 6 (+24) | pressed: 0x1 | `shift_up` |
| Shift Down | 7 (+28) | pressed: 0x2 | `shift_down` |
| Back View | 8 (+32) | held: 0x80 | `back_view` |
| Passing | 9 (+36) | held: 0x100 | `passing` |
| Horn | 10 (+40) | held: 0x20000 | `horn` |
| Hand Brake | 3 (+12) | analog: +10 (and 0x8000) | `hand_brake` |
| Swing | 12 (+48) | analog: +12 | `swing_left`, `swing_right` |
| Nitro | 13 (+52) | pressed: 0x10000 | `nitro` |
| (pause) | 14 (+56) | pressed: the pause | `pause` |

Word 4 (+16, held: 0x200) and word 11 aren't on the page and have no key.
Word 8 as Back View (flag 0x80) is by elimination; the drive's Space
(then bound to it) showed nothing.

With the keyboard, `ReadPad` still reads each control (for its answer,
which picks flags), then takes the value from the keys: analog actions at
full (32,767), steering and Swing as a stick's x (left negative), buttons
held or pressed (pressed: held now and not at the last read, once a tick).
So the keys follow the action whatever buttons the player's options give
it.

Not checked yet: the user's drive through the menus, the pause menu and a
race (attract races don't reach `ReadPad`); the steering's and Swing's
direction.

## Seen once: the garage stuck after LT and RT

In the user's second drive (2026-12-10), pressing Home and End (LT and RT)
quickly in the garage left the screen ignoring every key, though the game
ran on at 30 fps and the keys reached it (`--log_keyboard`). LT there
opens the power graph screen (`PowerGraphScreen::Open`, its pages 0 and 1;
never seen in play before that drive, lifted code), and LT or back closes
it again: page 0 waits for actions 158 (back) or 163 (LT) with its data's
+96 at 0. In the stuck run it opened and reached page 1 (its close)
within a second, drew nothing, and nothing new ran after it. The user
couldn't make it happen again; the retry (`--log_menu_presses`, added
for it) showed the screen opening on LT (the graph drawn, the user saw it) and
closing on LT and on back as it should. Not known: whether a gamepad can do the same (the game's own
behavior) or the keyboard's instant trigger presses and releases matter.
