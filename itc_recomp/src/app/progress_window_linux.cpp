// The progress window (progress_window.h) on Linux: progress_window_qt.cpp's,
// from itcprogress.so next to the executable.

#include <dlfcn.h>

#include <clocale>
#include <string>

#include "app/progress_window.h"
#include "base/log.h"

namespace app {

int ShowProgressWindow(const ProgressWindow& window, const std::filesystem::path& exe_dir) {
  // Never unloaded: Qt doesn't support it.
  void* library = dlopen((exe_dir / "itcprogress.so").c_str(), RTLD_NOW | RTLD_LOCAL);
  auto* show = library ? reinterpret_cast<int (*)(const ProgressWindow*)>(
                             dlsym(library, "ItcShowProgressWindow"))
                       : nullptr;
  if (!show) {
    const char* why = dlerror();
    ITC_LOG_WARN("progress window: not shown: {}", why ? why : "no ItcShowProgressWindow");
    return -1;
  }
  // Qt sets the locale from the environment; the game's numbers are read and
  // written in ours.
  const char* now = std::setlocale(LC_ALL, nullptr);
  const std::string locale = now ? now : "C";
  const int result = show(&window);
  std::setlocale(LC_ALL, locale.c_str());
  return result;
}

}  // namespace app
