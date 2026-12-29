# Input

Player input reaches the game through our own C++ from SDL 3 up to the
game's input processors: gamepads are read with SDL (`src/input/gamepads.*`),
turned into the XInput answers the game expects (`src/input/xinput.*`), and
read once a game tick by our native `Input::Update`, which fills the game's
physical pads, logical pads and input processors (`src/hooks/input_update.cpp`
over `src/input/`). Above them, the game's action mappers (one per player,
turning pads into the 30 actions the menus and the car read) are native too
(`src/action_mappers/`). The keyboard can stand in for player 1's gamepad
(`input_type = "keyboard"`, with bindings in `itc.toml`), and a few PC
hotkeys (fullscreen, quit) work whatever the input type. Nothing here goes
through the old SDK.

## Where it lives

| Path | What |
| --- | --- |
| `itc_recomp/src/input/gamepads.*` | SDL gamepads in four slots |
| `itc_recomp/src/input/xinput.*` | XInput's `GetState` and capabilities answered from the gamepads or the keyboard |
| `itc_recomp/src/input/physical_pad.*` | The game's physical pad read (`sub_82591C18`) as plain C++: connection flags, 40 values, rumble |
| `itc_recomp/src/input/logical_pad.*` | The logical pad build (`sub_82591918`): bound devices' values summed and clamped |
| `itc_recomp/src/input/input_processor.*` | The input processors' update (`sub_82592188`): dead zones, stick lengths and directions, button masks, hold counters |
| `itc_recomp/src/input/input_manager.*` | The input manager's set-up and accessors (its pads, processors, listener lists) |
| `itc_recomp/src/input/keyboard.*` | The keyboard as player 1 |
| `itc_recomp/src/input/pad_ticks.*` | The pad recorded and replayed by tick (testing) |
| `itc_recomp/src/hooks/input_update.cpp` | `Input::Update` (`sub_820990F0`): reads the pads, builds the logical pads, updates the processors and listeners |
| `itc_recomp/src/hooks/input.cpp` | The action mappers' update (`sub_8210B018`), once a tick |
| `itc_recomp/src/action_mappers/` | The action mappers as plain C++ |
| `itc_recomp/src/racer_controllers/racer_controllers.cpp` | `PlayerControl::ReadPad`: the race reads the player's controls (and the keyboard's race keys) |
| `itc_recomp/src/app/hotkeys.*` | PC hotkeys |
| `itc_recomp/src/hooks/title_screen.cpp`, `itc_recomp/src/title_screen/` | The boot and the title screen (`--skip_intro`, `--attract_after_s`, the main menu) |

The game's functions are in `docs/functions/input.md`,
`docs/functions/action-mappers.md`, `docs/functions/title-screen.md` and
`docs/functions/boot-mode.md`; the input manager's fields in
`docs/known-data.md`.

## How it works

### Gamepads

SDL's gamepad API, started on the host main thread (the one that owns the
window and pumps SDL's events) by `input::Gamepads_Start` in
`src/app/main.cpp`. A pad takes the lowest free of four slots when it
connects and keeps it until it's unplugged (unplugging pad 1 doesn't make
pad 2 player 1); a fifth pad isn't used. An SDL event watch updates the
slots under a mutex; pads are opened and closed on the main thread outside
the watch, so SDL's joystick lock and ours are never taken in opposite
orders. SDL's own polling is off (`SDL_HINT_AUTO_UPDATE_JOYSTICKS`, which
woke the main thread every 1 ms while a pad was open): each read calls
`SDL_UpdateGamepads()` on the reading thread first (safe from any thread),
outside our mutex, so the state is fresh and connects and disconnects are
seen.

`xinput.cpp` maps SDL's state as XInput's: buttons by `SDL_GamepadButton`
(the Elite paddles as Y, B, X, A; the guide, misc and touchpad buttons left
out), triggers as `value >> 7`, stick y inverted (XInput's y is positive
up). A packet number per slot goes up on each read whose state changed.
Rumble goes to `SDL_RumbleGamepad`, held until the next call as XInput's is.
User index 0xFF ("any user") is user 0.

### Once a tick

The game logic runs at 30 ticks a second; with frame rates above 30 there
are render-only passes between ticks. Both input updates are skipped on
those passes:

- `Input::Update` (`sub_820990F0`, entry in
  `src/frame_pacing/game_messages.cpp`, body in `src/hooks/input_update.cpp`)
  returns early on render-only passes, so pad state changes once a tick. On
  logic passes it reads the four physical pads (`input::PhysicalPad_Read`
  through `XInput_GetState`), builds the five logical pads (four players and
  an "any pad" logical pad 4), and updates each processor and each listener
  list's first object (`input::InputProcessor_Update`; an object of any
  other class has its own function called).
- The action mappers' update (`sub_8210B018`, `src/hooks/input.cpp`) is
  skipped on render-only passes while `--input_mappers_by_tick` is on (the
  default). Without it the mappers' repeat objects would count frames, and
  menus (the pause menu especially) would repeat a held direction far too
  fast at high frame rates. Every reader of the mappers runs on logic passes,
  so they see what the last logic pass set.

The action mappers run natively (`action_mappers::UpdateAll`) when every
mapper's repeat and curve objects are the classes seen in play; otherwise the
lifted original runs (`lifted::original::c8210B018`).

With `--delta_time` the race reads the camera stick between ticks too:
`XInput_PeekGamepad` and `PhysicalPad_Analogs` (gamepad) and
`Keyboard_PeekRace` (keyboard) give the sticks without disturbing the tick's
pressed/released counts (`docs/delta-time.md`).

A related frame-rate workaround: `--per_tick_ui_movie_tracks` (on) keeps UI
movie animation tracks that add to a value from being applied on
render-only passes (they made the pause sub-menus' arrow run off). It lives
with the other `per_tick_*` flags in
`src/frame_pacing/per_frame_logic.cpp`.

### The keyboard as player 1

With `input_type = "keyboard"` (default `"gamepad"`), player 1 is the
keyboard alone: slot 1's gamepad isn't read, the keyboard is always
connected, and rumble succeeds and does nothing. Other slots' gamepads are
still read for players 2-4. The keys are bound to the game's actions, not to
controller buttons, in two tables of `itc.toml` (every binding is also a
flag: `--keyboard_race.nitro="Left Shift"`):

- `[keyboard_menu]`: each action presses the pad control the menus read for
  it, given to the game as player 1's pad through `XInput_GetState`. These
  keys work in every menu, the pause menu included, and in races (the race's
  end screens read the pad).
- `[keyboard_race]`: the race's actions, as the game's controller options
  name them. `PlayerControl::ReadPad` still reads each control the player's
  control map gives (save data +0x1F888, one word per action), then takes the
  value from the keys: analog actions at full (32,767), steering and Swing as
  a stick's x (left negative), buttons held or pressed (pressed = held now
  and not at the last read, once a tick). So the keys follow the action
  whatever buttons the player's options give it.

Values are SDL scancode names (`SDL_GetScancodeFromName`: "Return",
"Space", "Left Shift", "Keypad 8"), several separated by commas, `""` for
none. Unknown names are warned about in the log
(`keyboard: keyboard_race.<action>: no key named ...`). Key repeats are
ignored, and every key is let go of when the window loses focus. Both
directions of a stick held at once center it.

Menu actions (`[keyboard_menu]`, defaults from `keyboard.cpp`, the same as the
shipped `itc.toml`):

| Action | Default | Pad control |
| --- | --- | --- |
| `up`, `down`, `left`, `right` | Up/W, Down/S, Left/A, Right/D | D-pad |
| `confirm` | Return, Space | A |
| `back` | Escape, Backspace | B |
| `option_1` | X | X (a screen's extra action) |
| `option_2` | Y | Y |
| `previous_page` | Q | LB (previous category, page or team) |
| `next_page` | E | RB |
| `jump_first` | Home, Z | LT (jump to the first, or zoom in) |
| `jump_last` | End, C | RT (jump to the last, or zoom out) |
| `pause` | Tab | Start |
| `move_up`, `move_down`, `move_left`, `move_right` | I, K, J, L | Left stick |

Race actions (`[keyboard_race]`), with the control map word each reads:

| Action | Default | Word | Effect |
| --- | --- | --- | --- |
| `steer_left`, `steer_right` | A/Left, D/Right | 0 (Handle) | Steering |
| `accel` | W, Up | 1 | Throttle |
| `brake` | S, Down | 2 | Brake (reverse when stopped) |
| `hand_brake` | Space | 3 | Hand brake (analog) |
| `view_change` | V | 5 | Change camera (pressed) |
| `shift_up` | E | 6 | Pressed |
| `shift_down` | Q | 7 | Pressed |
| `back_view` | B | 8 | Look back (held) |
| `passing` | F | 9 | Flash the headlights (held) |
| `horn` | H | 10 | Held |
| `swing_left`, `swing_right` | Z, X | 12 (Swing) | Turn the camera aside (analog) |
| `nitro` | Left Shift | 13 | Pressed |
| `pause` | Escape, P | 14 | The pause |

Words 4 and 11 aren't on the controller options page and have no key. The
mapping of words to actions came from the options page's slot order, the
code that reads each word, and a drive (hand brake is word 3, as
`Vehicle::ApplyInput` reads it); back view as word 8 is by elimination.

### PC hotkeys

`[hotkeys]` in `itc.toml` (flags `hotkeys.<name>`), started with our window
(`native/app_window.cpp` calls `app::Hotkeys_Start`), working with either
input type:

| Hotkey | Default | Does |
| --- | --- | --- |
| `quit` | Ctrl+Q | Ends the program as closing the window does (`app::RequestQuit`) |
| `mod_options` | F2 | Opens and closes the mods' options over the game (`src/mods/overlay.h`), used with the mouse. Only with a mod loaded; otherwise the key is the game's. Not in the Windows compat and 32-bit builds |
| `rt_panel` | F1 | Opens and closes the ray tracing settings over the game, or the upscaling's and ambient occlusion's with `renderer = "vulkan-enhanced"`. Only with those two renderers; otherwise the key is the game's. Not in the Windows compat and 32-bit builds |

A binding is an SDL key name with any of `Ctrl+`, `Alt+`, `Shift+` in front
(case-insensitive; `Control+` works too); it matches only with exactly those
modifiers held, either side's key, so Ctrl+Q isn't Q. Actions are
queued on the main thread's loop. With the keyboard as player 1, a hotkey's
key press isn't also given to the game (`Hotkeys_Match` in `keyboard.cpp`'s
event watch).

## The boot and the title screen

From launch with no input: the Ubisoft logo movie (`UBI_LOGO.wmv`, through
our FFmpeg, `docs/movies.md`), the Genki logo, the title logo animating in,
then the title screen ("press start"). The title screen's update
(`sub_822221A0`, plain C++ in `src/title_screen/press_start.cpp`) checks the
controllers for Start and otherwise counts idle ticks; at 600 (20 s) it sets
up an attract race (AI cars, no input). After the race the game goes back to
the title screen, and the next attract race follows after the same wait.

Options for automated runs (`src/hooks/title_screen.cpp`):

| Flag | Default | Does |
| --- | --- | --- |
| `--skip_intro` | false | The boot movie reports finished as soon as the render thread has started it |
| `--attract_race` | false | Starts in an attract race: the boot movie skipped, the title screen never opened, the race set up by the game's own `TitleScreen::SetUpAttractRace` (`src/hooks/start_place.cpp`). The random seed is `--attract_seed`'s, else the clock's |
| `--attract_after_s=<n>` | 0 (the game's 20 s) | The title screen's idle wait becomes n seconds (after a tick that counted, the counter jumps to 599) |
| `--attract_seed=<n>` | -1 (leave it) | The game's random seed set to n just before the attract race is set up and again when any race starts, so the attract race comes out the same every run |
| `--log_boot_modes` | false | Logs the front end's state objects as they change, and each tick and message handler the first time it runs |

`--attract_race` is in the race's mode about half a second after launch;
`itc_recomp/tools/attract_race.sh` uses it (with
`--replay_filters=false`). `--skip_intro` has sometimes stalled the boot
(no `boot: first front buffer resolve (sub_8258D998)`
line in the log); restart it.
`--skip_intro --attract_after_s=1` still goes through the Genki logo and the
title screen, about 11 s, for testing those.

The main menu has six rows: the original's split screen item is left out and
its Xbox Live item reads "Multiplayer", our own text (`ScreenSetUp`,
`src/title_screen/screen_handlers.cpp`; rows and items are mapped in
`src/title_screen/internal.h`). Multiplayer does nothing unless `--multiplayer_menu_items=true` (default false,
`src/hooks/title_screen_native.cpp`, applied in `src/title_screen/pages.cpp`):
selecting it is answered as an input the menu ignores (no sound; the cursor,
page and mode stay; the item isn't grayed out). This port has no
multiplayer yet; with the flag on, the original's Xbox Live mode opens,
unsupported.

## Testing and debugging

- `--log_gamepads`: our gamepad reading's button changes, by slot. Slot
  assignments (`gamepads: "<name>" in slot <n> ...`, unplugs) and XInput
  connects are logged at info level always.
- `--log_keyboard`: the keys pressed and released, and the race actions
  they press.
- `--log_menu_presses`: `Menu::Pressed` (`sub_821864C8`) when what it sees
  changes, by menu and action.
- `--log_input`, `--log_input_reads`, `--log_input_writes`: the input
  manager's objects once a race and the handlers run by pass type; calls to
  the processors' button tests by caller; and which handlers write to the
  manager and its listeners, each once a second
  (`src/frame_pacing/game_messages.cpp`).
- `--log_pause_menu`: menu list updates and the action mappers' updates
  while a direction fires, by pass type, and the mappers' updates and reads
  by caller once a second (`src/debug/pause_menu_log.cpp`).
- `--input_mappers_by_tick=false` brings back the per-frame mapper update
  (only to show the fast repeat).
- The pad replay plays a recorded gamepad into the game through a virtual
  pad (`itc_recomp/tools/pad_record.py`, `pad_play.py`, `scripted_run.sh`,
  recordings in `itc_recomp/pad_recordings/`), for runs past the title
  screen without a player; `--pad_ticks_record` and `--pad_ticks_play`
  record and answer the game's pad reads by tick instead. See
  `docs/testing.md`.

## Known limits

- The keyboard's steering and Swing directions, and a full drive through
  every menu with the keyboard, weren't checked systematically when it was
  written.
- Seen once with the keyboard: pressing Home and End (LT, RT) quickly in the
  garage left the screen ignoring keys while the game ran on; not reproduced
  since (the power graph screen opens and closes on LT and back as it
  should). Whether a gamepad could do the same isn't known.
- Players 2-4 have gamepads only; the keyboard is always player 1.
- No mouse input (the game doesn't use it; `capture_mouse` only hides and
  confines the cursor, `docs/settings.md`).

History: how input moved off the SDK, and the pause menu's repeat
investigation with the input manager's layout, are in
`docs/archived_docs/pause-menu-fix.md` and
`docs/archived_docs/rexglue-removal.md` (B1, A5); the keyboard, hotkeys and
title screen as first written in `docs/archived_docs/keyboard.md`,
`docs/archived_docs/hotkeys.md`, `docs/archived_docs/title-screen.md` and
`docs/archived_docs/pad-replay.md`.
