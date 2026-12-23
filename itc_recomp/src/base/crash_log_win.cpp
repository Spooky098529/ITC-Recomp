// The Windows build's crash logger: a crash ends the log with what it was,
// instead of a log that just stops (a GTX 550 Ti's run, 2026-11-29). Three
// ways in:
//
// - an unhandled exception (an access violation, an illegal instruction, a
//   crash in a driver): its code, where (module and offset), the thread, an
//   access violation's address, and the faulting thread's stack;
// - abort() (SIGABRT): our deliberate stops log their reason first; this
//   adds the stack that called it;
// - std::terminate (an uncaught C++ exception): the exception's what(), if
//   it's a std::exception, and the stack. Microsoft's runtime keeps the
//   terminate handler per thread: InstallThreadCrashHooks sets it on each of
//   our threads (threads::Run); it missed the game thread's at first (an
//   uncaught exception on Windows 7, 2026-11-29);
// - the C runtime's invalid parameter and pure call failures, which end the
//   process by a fast fail no handler sees.
//
// Each names the version and the build (as the zips do), so the log says which
// executable's map its offsets need.
//
// Offsets are from the module's base, as Event Viewer gives them; the
// Windows link writes a symbol map next to the executable (itc.map or
// itc-compat.map, not shipped: docs/archived_docs/windows.md, "Crash logs") to name them.
// With logging off (the shipped itc.toml) the lines go to logs\crash.log.
// Each handler then lets the crash go on as before, so Windows still
// records it.

#ifdef _WIN32

#include "base/crash_log.h"

#include "base/flags.h"
#include "base/log.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <itc_version.h>

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <exception>
#include <thread>
#include <intrin.h>
#include <stdexcept>
#include <string>

ITC_FLAG_STRING(crash_test, "", "ITC",
                "Windows: crash on purpose at start-up to test the crash log: access, abort, "
                "terminate, or thread (an uncaught exception on another thread)");

namespace base {

namespace {

char g_crash_path[MAX_PATH * 3] = {};
std::atomic<bool> g_logged{false};
std::terminate_handler g_previous_terminate = nullptr;

// Plain buffers and snprintf: the heap may be what broke.
struct Text {
  char data[8192];
  size_t size = 0;
  void Add(const char* format, ...) {
    if (size >= sizeof(data) - 1) {
      return;
    }
    va_list args;
    va_start(args, format);
    const int n = std::vsnprintf(data + size, sizeof(data) - size, format, args);
    va_end(args);
    if (n > 0) {
      size = std::min(sizeof(data) - 1, size + size_t(n));
    }
  }
};

void Stamp(Text& text) {
  SYSTEMTIME now;
  GetLocalTime(&now);
  text.Add("[%04u-%02u-%02u %02u:%02u:%02u.%03u] [error] [itc] [t%lu] ", now.wYear, now.wMonth,
           now.wDay, now.wHour, now.wMinute, now.wSecond, now.wMilliseconds,
           GetCurrentThreadId());
}

// The build's name, as in its zip's.
#if defined(_M_IX86)
constexpr const char* kBuild = "win-x86-xp (32-bit)";
#elif defined(ITC_COMPAT_CPU)
constexpr const char* kBuild = "win-amd64-compat (64-bit)";
#else
constexpr const char* kBuild = "win-amd64 (64-bit)";
#endif

// "crash: itc v0.9.20 win-x86-xp (32-bit)".
void Build(Text& text) {
  Stamp(text);
  text.Add("crash: itc %s %s\n", ITC_VERSION, kBuild);
}

// "itc-compat.exe+0x4bb392e", or the bare address outside any module.
void Where(Text& text, DWORD64 address) {
  HMODULE module = nullptr;
  if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                             GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                         reinterpret_cast<LPCSTR>(address), &module) &&
      module) {
    char path[MAX_PATH] = {};
    GetModuleFileNameA(module, path, MAX_PATH);
    const char* name = path;
    for (const char* p = path; *p; p++) {
      if (*p == '\\' || *p == '/') {
        name = p + 1;
      }
    }
    text.Add("%s+0x%llx", name, (unsigned long long)(address - DWORD64(module)));
  } else {
    text.Add("0x%llx", (unsigned long long)address);
  }
}

#if defined(_M_IX86)
// The 32-bit build's stack: the instruction, then the frame pointer chain,
// as far as it holds (functions built without a frame pointer break it, so
// it's often short).
void Stack(Text& text, CONTEXT context, int skip) {
  DWORD eip = context.Eip, ebp = context.Ebp;
  for (int i = 0, shown = 0; i < 40 && shown < 24 && eip; i++) {
    if (i >= skip) {
      Stamp(text);
      text.Add("crash:   at ");
      Where(text, eip);
      text.Add("\n");
      shown++;
    }
    const DWORD* frame = reinterpret_cast<const DWORD*>(uintptr_t(ebp));
    if (!ebp || (ebp & 3) || IsBadReadPtr(frame, 8) || frame[0] <= ebp) {
      break;
    }
    eip = frame[1];
    ebp = frame[0];
  }
}
#else
// The stack from a context, by the x64 unwind data (frames without it, leaf
// functions, by their return address on the stack).
void Stack(Text& text, CONTEXT context, int skip) {
  for (int i = 0, shown = 0; i < 40 && shown < 24 && context.Rip; i++) {
    if (i >= skip) {
      Stamp(text);
      text.Add("crash:   at ");
      Where(text, context.Rip);
      text.Add("\n");
      shown++;
    }
    DWORD64 image = 0;
    PRUNTIME_FUNCTION function = RtlLookupFunctionEntry(context.Rip, &image, nullptr);
    if (function) {
      void* handler_data = nullptr;
      DWORD64 frame = 0;
      RtlVirtualUnwind(UNW_FLAG_NHANDLER, image, context.Rip, function, &context, &handler_data,
                       &frame, nullptr);
    } else {
      if (IsBadReadPtr(reinterpret_cast<void*>(context.Rsp), 8)) {
        break;
      }
      context.Rip = *reinterpret_cast<DWORD64*>(context.Rsp);
      context.Rsp += 8;
    }
  }
}

#endif

void Write(const Text& text) {
  if (WriteCrashText(text.data, text.size)) {
    return;
  }
  // Logging off: logs\crash.log beside the executable.
  if (g_crash_path[0]) {
    if (std::FILE* f = std::fopen(g_crash_path, "ab")) {
      std::fwrite(text.data, 1, text.size, f);
      std::fclose(f);
    }
  }
}

const char* ExceptionName(DWORD code) {
  switch (code) {
    case EXCEPTION_ACCESS_VIOLATION: return "an access violation";
    case EXCEPTION_ILLEGAL_INSTRUCTION: return "an illegal instruction";
    case EXCEPTION_STACK_OVERFLOW: return "a stack overflow";
    case EXCEPTION_INT_DIVIDE_BY_ZERO: return "an integer division by zero";
    case EXCEPTION_PRIV_INSTRUCTION: return "a privileged instruction";
    case EXCEPTION_IN_PAGE_ERROR: return "a page that couldn't be read in";
    case 0xC0000409: return "a stack buffer overrun or fast fail";
    case 0xC0000374: return "a heap corruption";
    case 0x40000015: return "a fatal application exit (abort)";
    case 0xE06D7363: return "an uncaught C++ exception";
    default: return "an exception";
  }
}

LONG WINAPI OnUnhandled(EXCEPTION_POINTERS* info) {
  if (g_logged.exchange(true)) {
    return EXCEPTION_CONTINUE_SEARCH;
  }
  static Text text;  // not on the stack: it may be what overflowed
  text.size = 0;
  const EXCEPTION_RECORD* record = info->ExceptionRecord;
  Stamp(text);
  text.Add("crash: %s (0x%08lx) at ", ExceptionName(record->ExceptionCode),
           record->ExceptionCode);
  Where(text, DWORD64(record->ExceptionAddress));
  if ((record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION ||
       record->ExceptionCode == EXCEPTION_IN_PAGE_ERROR) &&
      record->NumberParameters >= 2) {
    const ULONG_PTR kind = record->ExceptionInformation[0];
    text.Add(", %s 0x%llx", kind == 0 ? "reading" : kind == 1 ? "writing" : "executing",
             (unsigned long long)record->ExceptionInformation[1]);
  }
  text.Add("\n");
  Build(text);
  if (record->ExceptionCode != EXCEPTION_STACK_OVERFLOW) {
    Stack(text, *info->ContextRecord, 0);
  }
  Write(text);
  return EXCEPTION_CONTINUE_SEARCH;
}

// abort() and the terminate handler: the calling thread's stack.
void LogHere(const char* what, int skip) {
  if (g_logged.exchange(true)) {
    return;
  }
  static Text text;
  text.size = 0;
  Stamp(text);
  text.Add("crash: %s\n", what);
  Build(text);
  CONTEXT context;
  RtlCaptureContext(&context);
  Stack(text, context, skip);
  Write(text);
}

void OnAbort(int) { LogHere("abort() called (the stop's reason, if ours, is logged above)", 1); }

void OnInvalidParameter(const wchar_t*, const wchar_t*, const wchar_t*, unsigned, uintptr_t) {
  LogHere("the C runtime's invalid parameter handler", 1);
}

void OnPureCall() { LogHere("a pure virtual function called", 1); }

void OnTerminate() {
  static char what[512];
  std::snprintf(what, sizeof(what), "std::terminate: an uncaught C++ exception");
  if (std::exception_ptr current = std::current_exception()) {
    try {
      std::rethrow_exception(current);
    } catch (const std::exception& e) {
      std::snprintf(what, sizeof(what), "std::terminate: an uncaught C++ exception: %s",
                    e.what());
    } catch (...) {
    }
  }
  LogHere(what, 1);
  if (g_previous_terminate) {
    g_previous_terminate();
  }
  std::abort();
}

}  // namespace

// The system, for logs from other machines: Windows' version (RtlGetVersion,
// whatever the manifest) and the CPU.
static void LogSystem() {
  using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
  OSVERSIONINFOW version{};
  version.dwOSVersionInfoSize = sizeof(version);
  const auto get = reinterpret_cast<RtlGetVersionFn>(
      reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion")));
  if (get) {
    get(&version);
  }
  int regs[4] = {};
  char brand[49] = {};
  __cpuid(regs, int(0x80000000));
  if (unsigned(regs[0]) >= 0x80000004u) {
    for (int i = 0; i < 3; i++) {
      __cpuid(regs, int(0x80000002 + i));
      std::memcpy(brand + 16 * i, regs, 16);
    }
  }
  const char* name = brand;
  while (*name == ' ') {
    name++;
  }
  SYSTEM_INFO info{};
  GetSystemInfo(&info);
  ITC_LOG_INFO("system: Windows {}.{} build {}; {} ({} logical CPUs)", version.dwMajorVersion,
               version.dwMinorVersion, version.dwBuildNumber, name, info.dwNumberOfProcessors);
}

void InstallCrashLog(const std::filesystem::path& exe_dir) {
  const std::string path = (exe_dir / "logs" / "crash.log").string();
  std::snprintf(g_crash_path, sizeof(g_crash_path), "%s", path.c_str());
  std::error_code error;
  std::filesystem::create_directories(exe_dir / "logs", error);
  SetUnhandledExceptionFilter(OnUnhandled);
  std::signal(SIGABRT, OnAbort);
  _set_invalid_parameter_handler(OnInvalidParameter);
  _set_purecall_handler(OnPureCall);
  g_previous_terminate = std::set_terminate(OnTerminate);
  // Room on an overflowed stack for the filter's own frames.
  ULONG guarantee = 64 * 1024;
  SetThreadStackGuarantee(&guarantee);
  LogSystem();
  const std::string& test = ITC_FLAG(crash_test);
  if (test == "access") {
    ITC_LOG_INFO("crash test: an access violation");
    *static_cast<volatile int*>(nullptr) = 1;
  } else if (test == "abort") {
    ITC_LOG_INFO("crash test: abort()");
    std::abort();
  } else if (test == "terminate") {
    ITC_LOG_INFO("crash test: an uncaught exception");
    throw std::runtime_error("the crash test's exception");
  } else if (test == "thread") {
    ITC_LOG_INFO("crash test: an uncaught exception on another thread");
    std::thread([] {
      InstallThreadCrashHooks();
      throw std::runtime_error("the crash test's exception, on another thread");
    }).join();
  }
}

void InstallThreadCrashHooks() {
  std::set_terminate(OnTerminate);
  // The filter again, in case something (a driver) put its own over it: said
  // once, with where its filter is.
  const LPTOP_LEVEL_EXCEPTION_FILTER previous = SetUnhandledExceptionFilter(OnUnhandled);
  static std::atomic<bool> said{false};
  if (previous && previous != OnUnhandled && !said.exchange(true)) {
    Text text;
    Where(text, DWORD64(previous));
    text.data[text.size] = 0;
    ITC_LOG_WARN("crash log: the unhandled exception filter had been replaced by one at {}; "
                 "ours put back", text.data);
  }
}

}  // namespace base

#endif  // _WIN32
