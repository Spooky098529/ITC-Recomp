// The Windows build's crash logger (src/base/crash_log_win.cpp): a crash's
// code, place and stack written to the log (or logs\crash.log with logging
// off) before the process ends.

#pragma once

#include <filesystem>

namespace base {

#ifdef _WIN32
// Called once, after the log file is open.
void InstallCrashLog(const std::filesystem::path& exe_dir);
// At the start of each of our threads: Microsoft's runtime keeps the
// terminate handler per thread.
void InstallThreadCrashHooks();
#else
inline void InstallCrashLog(const std::filesystem::path&) {}
inline void InstallThreadCrashHooks() {}
#endif

}  // namespace base
