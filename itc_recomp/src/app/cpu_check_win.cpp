// The CPU check of the Windows build, before anything compiled for its
// baseline runs: itc.exe is built for x86-64-v2 (SSSE3, SSE4.1, SSE4.2,
// POPCNT), so on an older CPU (AMD's K10: Athlon II, Phenom II) any of its
// code may stop on an illegal instruction. There it starts itc-compat.exe
// from its own folder (built for x86-64 with SSE3, POPCNT, CX16 and
// LAHF/SAHF; docs/windows.md, "Older CPUs") with the same command line and
// exits with its exit code, or says what's missing. itc-compat.exe checks
// its own baseline the same way.
//
// It runs from .CRT$XCB, before the C++ initializers (.CRT$XCU) and so
// before main; this file is compiled for plain x86-64 (CMakeLists.txt) and
// calls only Windows.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <intrin.h>

namespace {

struct Missing {
  const wchar_t* names[8] = {};
  int count = 0;
  void Check(bool has, const wchar_t* name) {
    if (!has && count < 8) {
      names[count++] = name;
    }
  }
};

Missing FindMissing() {
  int info[4] = {};
  __cpuid(info, 0);
  const int max_leaf = info[0];
  int ecx = 0, edx = 0;
  if (max_leaf >= 1) {
    __cpuid(info, 1);
    ecx = info[2];
    edx = info[3];
  }
  __cpuid(info, int(0x80000000));
  int ext_ecx = 0;
  if (unsigned(info[0]) >= 0x80000001u) {
    __cpuid(info, int(0x80000001));
    ext_ecx = info[2];
  }
  Missing m;
  m.Check(edx & (1 << 26), L"SSE2");
  m.Check(ecx & (1 << 0), L"SSE3");
  m.Check(ecx & (1 << 13), L"CMPXCHG16B");
  m.Check(ecx & (1 << 23), L"POPCNT");
  m.Check(ext_ecx & (1 << 0), L"LAHF/SAHF");
#if defined(ITC_CPU_CHECK_PRETEND_OLD)
  // A local test build's (-DITC_CPU_CHECK_PRETEND_OLD=1): a K10 seen, to
  // test the start of itc-compat.exe on a newer CPU.
  ecx &= ~((1 << 9) | (1 << 19) | (1 << 20));
#endif
#if !defined(ITC_COMPAT_CPU)
  m.Check(ecx & (1 << 9), L"SSSE3");
  m.Check(ecx & (1 << 19), L"SSE4.1");
  m.Check(ecx & (1 << 20), L"SSE4.2");
#endif
  return m;
}

// The folder of this executable, with a trailing backslash; empty if not
// found.
DWORD OwnFolder(wchar_t* path, DWORD size) {
  DWORD length = GetModuleFileNameW(nullptr, path, size);
  if (length == 0 || length >= size) {
    return 0;
  }
  while (length > 0 && path[length - 1] != L'\\' && path[length - 1] != L'/') {
    length--;
  }
  path[length] = 0;
  return length;
}

void CheckCpu() {
  const Missing missing = FindMissing();
  if (missing.count == 0) {
    return;
  }
  wchar_t list[160] = {};
  for (int i = 0; i < missing.count; i++) {
    if (i > 0) {
      lstrcatW(list, L", ");
    }
    lstrcatW(list, missing.names[i]);
  }
#if !defined(ITC_COMPAT_CPU)
  // Only the newer instructions missing: itc-compat.exe, if it's there.
  bool older_only = true;
  for (int i = 0; i < missing.count; i++) {
    const wchar_t* n = missing.names[i];
    older_only = older_only && (lstrcmpW(n, L"SSSE3") == 0 || lstrcmpW(n, L"SSE4.1") == 0 ||
                                lstrcmpW(n, L"SSE4.2") == 0);
  }
  if (older_only) {
    wchar_t exe[MAX_PATH + 32] = {};
    const DWORD folder = OwnFolder(exe, MAX_PATH);
    if (folder != 0) {
      lstrcatW(exe, L"itc-compat.exe");
      if (GetFileAttributesW(exe) != INVALID_FILE_ATTRIBUTES) {
        STARTUPINFOW startup = {};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION process = {};
        // The same command line (its first word, this executable's path, is
        // skipped by the flags' parser).
        wchar_t* command_line = GetCommandLineW();
        static wchar_t copy[32768];
        lstrcpynW(copy, command_line, 32768);
        if (CreateProcessW(exe, copy, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup,
                           &process)) {
          CloseHandle(process.hThread);
          WaitForSingleObject(process.hProcess, INFINITE);
          DWORD code = 1;
          GetExitCodeProcess(process.hProcess, &code);
          ExitProcess(code);
        }
      }
    }
    wchar_t text[512];
    wsprintfW(text,
              L"This CPU lacks %s, which itc.exe is built for.\n\n"
              L"Run itc-compat.exe, from the same release, instead.",
              list);
    MessageBoxW(nullptr, text, L"Import Tuner Challenge", MB_OK | MB_ICONERROR);
    ExitProcess(1);
  }
#endif
  wchar_t text[512];
  wsprintfW(text, L"This CPU lacks %s, which the game needs.", list);
  MessageBoxW(nullptr, text, L"Import Tuner Challenge", MB_OK | MB_ICONERROR);
  ExitProcess(1);
}

}  // namespace

#pragma section(".CRT$XCB", read)
extern "C" __declspec(allocate(".CRT$XCB")) __attribute__((used)) void (*const itc_cpu_check)() =
    CheckCpu;
