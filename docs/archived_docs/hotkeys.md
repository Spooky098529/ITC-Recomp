# PC hotkeys

On `hotkeys` (2026-12-10). Keys for what the PC version adds around the
game, bound in `itc.toml`'s `[hotkeys]` (flags `hotkeys.<name>`, so
`--hotkeys.quit="Ctrl+Q"` on the command line), working whatever
`input_type` is (`src/app/hotkeys.*`, started with our window in
`native/app_window.cpp`).

| Hotkey | Default | Does |
| --- | --- | --- |
| `toggle_fullscreen` | F11, Alt+Return | The window to fullscreen (as `--fullscreen`: borderless, or in a display mode with `--exclusive_fullscreen`) and back (`SDL_SetWindowFullscreen`) |
| `quit` | Ctrl+Q | Ends the program as closing the window does (`app::RequestQuit`) |

A binding is an SDL key name with any of `Ctrl+`, `Alt+`, `Shift+` in
front; it matches only with exactly those modifiers held (either side's
key), so Alt+Return isn't Return. Several are separated by commas;
unknown keys are warned about in the log. The watch queues the action on
the main thread's loop.

With `input_type = "keyboard"` (`keyboard.md`), a hotkey's key press isn't
also given to the keyboard's controls (`Hotkeys_Match` in
`keyboard.cpp`'s event watch): Alt+Return doesn't also confirm.

Fullscreen toggled while running: the swapchain is made again for the new
size (as any resize), but the drawing scale stays what it was at start
(`unlocked-res.md`, "Still open"): a game started in the 1280x720 window
shows its 1280x720 frame scaled to the screen in fullscreen.

Others to add later, when wanted: none decided yet.
