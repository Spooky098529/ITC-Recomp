// The server's log, on standard output: a line each, with the time. Players'
// IP addresses only at kDebug.
//
// A thread of its own writes it: a busy disk, or a pipe nobody reads, must
// never hold up the packets. When too much waits, lines are left out, and the
// log says how many.

#pragma once

#include <chrono>

namespace server {

enum class LogLevel { kNone = -1, kError = 0, kInfo = 1, kDebug = 2 };

void SetLogLevel(LogLevel level);  // kNone until set: the tests stay quiet
__attribute__((format(printf, 2, 3)))
void Log(LogLevel level, const char* format, ...);
// Waits until all so far is written, this long at most: false when it isn't.
// Happens by itself when the program returns, exits or is terminated.
bool FlushLog(std::chrono::milliseconds most = std::chrono::seconds(5));

}  // namespace server
