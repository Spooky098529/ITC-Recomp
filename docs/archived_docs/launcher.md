# The settings window (itcconfig)

On `launcher` (2026-12-10). `itcconfig` is a separate program next to `itc`
(`itc_recomp/launcher/`): on Linux in Qt 6 Widgets (`main_qt.cpp`), on
Windows in plain Win32 (`main_win32.cpp`, `itcconfig.exe`, Windows 7 and
later). The two share the `itc.toml` editor, the key names and the lists of
settings, labels and default keys (`settings.h`). All it does is edit
`itc.toml` in its own folder for the player, in four tabs:

- **Video**: resolution (the default 1280x720 window, common 16:9 sizes or
  custom `width`/`height`), `fullscreen`, `exclusive_fullscreen`,
  `capture_mouse`, `vsync`, `hdr`, "Unlock FPS"
  (`delta_time`, off by default; the frame rate cap `max_fps`, 0 unlimited,
  greyed out until it's ticked, since without it races run at 30 Hz),
  `msaa`, `texture_filtering`, `xbox_gamma`,
  `motion_blur`, `car_reflections`, `hud_mirror`, `filter_ui_sprites` (no
  effect since the shader rework's step 5, `docs/archived_docs/unlocked-res.md`) and
  `ui_sprite_filter` (and `renderer`, on Windows).
- **Input**: `input_type` (gamepad or keyboard).
- **Keybinding**: `[keyboard_menu]`, `[keyboard_race]` and `[hotkeys]`. Each
  action shows two keys; clicking one opens a prompt that waits for a key
  and binds the key pressed (Clear and Cancel are mouse only, so Escape and
  Tab can be bound). Labels are kept short, with no tooltips. Hotkeys take Ctrl, Alt and Shift held with the key
  ("Alt+Return"). Keys past the second that the file lists are kept.
- **Game options**: the "Game tweaks" group, changes to the game's own
  behavior: `smooth_chase_camera`, `apply_saved_volumes`, `lift_pod_needles`,
  `still_parked_rims` and `replay_filters` (the attract mode's and replays'
  random color filters, on by default; off leaves the picture unfiltered).

At the bottom, **Save config and launch** writes the file with
`first_time_launch = false` and starts `itc`. Closing the window saves
nothing and starts nothing.

## The first launch

`first_time_launch` (a flag, off by default; the shipped `itc.toml` sets it
`true`): while it's on, `itc` starts `itcconfig` right after reading
`itc.toml` (`src/app/launcher_start.cpp`), passing its own arguments after
`--`: on Linux in its own place (`execv`), on Windows beside it
(`CreateProcessW`, then `itc.exe` exits); `itcconfig` passes them back to `itc` with
`--first_time_launch=false` last, so a `--first_time_launch=true` given on
the command line doesn't bring the window back. Without `itcconfig` next to
`itc`, the game starts as usual. Test runs and the build folder's own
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
`SDL_GetScancodeFromName`. The prompt takes the physical key through SDL's own
tables (`thirdparty/SDL/src/events/scancodes_*.h`, included with a shim for
their internal header) to `SDL_GetScancodeName`: on Linux, Qt's
`nativeScanCode()` (X11 and Wayland alike: the kernel's key code + 8); on
Windows, the `WM_KEYDOWN`'s scan code and extended bit, indexed as SDL's
`WindowsScanCodeToSDLScanCode` does (Pause's unextended 0x45 to 0xC6). So
the names are exactly SDL's ("Left Shift", "Keypad 8"), whatever the
keyboard layout. Keys SDL has no name for, and keys whose names hold a
comma (the list separator), are refused in the prompt.

## The Win32 window

The same tabs and labels as the Qt one. Differences: the key bindings are in
two columns (the menus; the race and the hotkeys); a page whose controls
don't fit gets a vertical scroll bar (the mouse wheel too; the Keybinding
tab's at 96 dpi); the frame rate cap reads "0: unlimited" beside its box. The key
prompt is a window with its own message loop that takes every key message
before it's dispatched (Escape, Tab, Alt and F10 included; their key-ups and
characters swallowed, so Alt opens no menu). A manifest
(`launcher/itcconfig.manifest`, embedded as written by `launcher/itcconfig.rc`,
the linker's own manifest off with `/MANIFEST:NO`) gives the
themed controls (common controls 6), dpi awareness (sizes scaled by the
screen's dpi) and Windows 7 to 11 as supported. Until 2026-12-11 (v0.9.2
and before) it was merged into the linker's default manifest, and CI's
lld-link rewrote the merged `trustInfo` with namespace prefixes
(`ms_asmv1:level`): Windows refused to start `itcconfig.exe` (SideBySide
event 62, "The required attribute level is missing from element
requestedExecutionLevel", line 6), though Wine and a local lld were fine.
`.github/workflows/manifest-check.yml` (run by hand) starts both programs
on a Windows runner and prints their embedded manifests, mt.exe's
validation and the SideBySide events. Windows 7: every function
it imports beyond `itc.exe`'s is from Windows 95 or 2000 (2026-12-10, by
`llvm-objdump -p`), all from system DLLs; the C runtime is linked in. Not
run on a real Windows 7.

## Building and shipping

On Windows `itcconfig.exe` is always built (one file, 2.7 MB; nothing else
to ship), for each zip's CPU baseline: the compat zip carries the compat
build's (docs/archived_docs/windows.md, "Older CPUs"). The x86-64-v2 one stops on an
illegal instruction on CPUs without SSSE3 and SSE4 (a K10 CPU under
Windows 7, 2026-12-11), with no check of its own. On Linux CMake builds `itcconfig` when it finds Qt 6 Widgets (any Qt 6; CI's Ubuntu
22.04 has 6.2), else skips it with a status line. It links the system's Qt
dynamically: players need Qt 6 installed to run it (the game itself
doesn't). Not yet in CI's zips: that needs `qt6-base-dev` in the build
container and the packaging step's library check told about Qt.
