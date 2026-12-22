// A small window with a progress bar, shown while the asset cache is made
// (docs/asset-cache.md): plain Win32 on Windows; on Linux Qt 6, in a library
// of its own next to the executable (itcprogress.so), loaded only for this so
// the game itself doesn't need Qt.

#pragma once

#include <filesystem>

namespace app {

struct ProgressWindow {
  const char* title;
  const char* text;
  // Parts done of 1000; below 0, finished: the window closes. Asked for about
  // 20 times a second.
  int (*progress)(void* user);
  void* user;
};

// Shows the window until `progress` says it's finished (1) or the player
// skips or closes it (0); -1 when it can't be shown. On the main thread,
// after SDL's video is up (it sets the process's dpi awareness).
int ShowProgressWindow(const ProgressWindow& window, const std::filesystem::path& exe_dir);

}  // namespace app
