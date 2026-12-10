# The settings window (itcconfig)

On `launcher` (2026-12-10). `itcconfig` is a separate program next to `itc`
(Linux only for now; Qt 6 Widgets, `itc_recomp/launcher/`). All it does is
edit `itc.toml` in its own folder for the player, in three tabs:

- **Video**: resolution (the default 1280x720 window, common 16:9 sizes or
  custom `width`/`height`), `fullscreen`, `vsync`, `max_fps` (0 unlimited),
  `interpolate_draw_state`, `force_even_frame_pace`, `msaa`, `xbox_gamma`,
  `motion_blur`, `car_reflections`, `hud_mirror` (and `renderer`, in a
  Windows build).
- **Input**: `input_type` (gamepad or keyboard).
- **Keybinding**: `[keyboard_menu]`, `[keyboard_race]` and `[hotkeys]`. Each
  action shows two keys; clicking one opens a prompt that waits for a key
  and binds the key pressed (Clear and Cancel are mouse only, so Escape and
  Tab can be bound). Labels are kept short; the longer explanations are
  hover tooltips. Hotkeys take Ctrl, Alt and Shift held with the key
  ("Alt+Return"). Keys past the second that the file lists are kept.

At the bottom, **Save config and launch** writes the file with
`first_time_launch = false` and starts `itc`. Closing the window saves
nothing and starts nothing.

## The first launch

`first_time_launch` (a flag, off by default; the shipped `itc.toml` sets it
`true`): while it's on, `itc` replaces itself with `itcconfig` right after
reading `itc.toml` (`RunLauncher` in `src/app/main.cpp`, `execv`), passing its
own arguments after `--`; `itcconfig` passes them back to `itc` with
`--first_time_launch=false` last, so a `--first_time_launch=true` given on
the command line doesn't bring the window back. Without an executable
`itcconfig` next to `itc`, the game starts as usual. Not on Windows yet
(the flag is read and ignored there). Test runs and the build folder's own
`itc.toml` don't set it.

## Editing itc.toml

`launcher/config_file.*` edits the file line by line: a value is replaced
in place, keeping the line's comment (at its column when there's room); a
setting the file lacks is added after its table's last setting (a
top-level one before the first table), or in a new table at the end. It
reads the same TOML subset as `src/base/flags.cpp`'s `LoadConfig`. The file
is written beside itself and renamed over it.

## Key names

Bindings are SDL scancode names, which the game reads back with
`SDL_GetScancodeFromName`. The prompt takes the physical key: Qt's
`nativeScanCode()` (on Linux, X11 and Wayland, the kernel's key code + 8)
through SDL's own Linux table (`thirdparty/SDL/src/events/scancodes_linux.h`,
included with a shim for its internal header) to `SDL_GetScancodeName`. So
the names are exactly SDL's ("Left Shift", "Keypad 8"), whatever the
keyboard layout. Keys SDL has no name for, and keys whose names hold a
comma (the list separator), are refused in the prompt.

## Building and shipping

CMake builds `itcconfig` when it finds Qt 6 Widgets (any Qt 6; CI's Ubuntu
22.04 has 6.2), else skips it with a status line. It links the system's Qt
dynamically: players need Qt 6 installed to run it (the game itself
doesn't). Not yet in CI's zips: that needs `qt6-base-dev` in the build
container and the packaging step's library check told about Qt.
