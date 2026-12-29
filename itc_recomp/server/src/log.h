// The server's log, on standard output: a line each, with the time. Players'
// IP addresses only at kDebug.

#pragma once

namespace server {

enum class LogLevel { kNone = -1, kError = 0, kInfo = 1, kDebug = 2 };

void SetLogLevel(LogLevel level);  // kNone until set: the tests stay quiet
__attribute__((format(printf, 2, 3)))
void Log(LogLevel level, const char* format, ...);

}  // namespace server
