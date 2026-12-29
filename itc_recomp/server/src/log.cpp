#include "src/log.h"

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <ctime>

namespace server {
namespace {
std::atomic<LogLevel> most{LogLevel::kNone};
}

void SetLogLevel(LogLevel level) { most = level; }

void Log(LogLevel level, const char* format, ...) {
  if (level > most.load(std::memory_order_relaxed)) {
    return;
  }
  char text[512];
  va_list arguments;
  va_start(arguments, format);
  std::vsnprintf(text, sizeof text, format, arguments);
  va_end(arguments);

  const std::time_t now = std::time(nullptr);
  std::tm utc{};
  gmtime_r(&now, &utc);
  char when[32];
  std::strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", &utc);
  // One call a line: the names' thread logs too.
  std::printf("%s %s%s\n", when, level == LogLevel::kError ? "error: " : "", text);
  std::fflush(stdout);
}

}  // namespace server
