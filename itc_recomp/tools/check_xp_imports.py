#!/usr/bin/env python3
"""Checks that executables of the 32-bit build (win-x86-cross-release, for
Windows XP; docs/windows.md) can load on Windows XP SP3: that each

- is 32-bit with a subsystem version of 5.01 or lower (XP refuses higher),
- imports only DLLs XP has (ALLOWED_DLLS), and
- imports none of the functions Windows Vista and later added that our
  code, the C and C++ runtimes, SDL3 or FFmpeg are known to use
  (NEWER_FUNCTIONS); src/base/xp_imports_win.cpp stands in for those.

The function list can't be complete (there's no XP export list here): a
new import from a newer Windows that isn't in it gets past this check, and
XP then refuses to start the program, naming the function. Add it here and
to xp_imports_win.cpp.

  itc_recomp/tools/check_xp_imports.py <exe>...

Needs llvm-readobj on PATH. Exits 1 if any check fails.
"""

import re
import subprocess
import sys

# DLLs on every XP SP3 install that the build may import.
ALLOWED_DLLS = {
    "advapi32.dll", "comctl32.dll", "d3d9.dll", "gdi32.dll", "hid.dll", "imm32.dll",
    "kernel32.dll", "ole32.dll", "oleaut32.dll", "setupapi.dll", "shell32.dll", "user32.dll",
    "version.dll", "winmm.dll", "ws2_32.dll", "psapi.dll", "dbghelp.dll",
}

# Vista and later functions in DLLs XP has.
NEWER_FUNCTIONS = {
    # kernel32: locks and waits
    "InitializeSRWLock", "AcquireSRWLockExclusive", "AcquireSRWLockShared",
    "ReleaseSRWLockExclusive", "ReleaseSRWLockShared", "TryAcquireSRWLockExclusive",
    "TryAcquireSRWLockShared", "InitializeConditionVariable", "SleepConditionVariableSRW",
    "SleepConditionVariableCS", "WakeConditionVariable", "WakeAllConditionVariable",
    "InitOnceInitialize", "InitOnceBeginInitialize", "InitOnceComplete",
    "InitOnceExecuteOnce", "InitializeCriticalSectionEx", "WaitOnAddress",
    "WakeByAddressSingle", "WakeByAddressAll", "CreateEventExA", "CreateEventExW",
    "CreateMutexExA", "CreateMutexExW", "CreateSemaphoreExA", "CreateSemaphoreExW",
    "CreateWaitableTimerExA", "CreateWaitableTimerExW", "SetWaitableTimerEx",
    # kernel32: time, threads, processors
    "GetTickCount64", "GetSystemTimePreciseAsFileTime", "QueryUnbiasedInterruptTime",
    "SetThreadStackGuarantee", "GetThreadId", "GetProcessIdOfThread", "SetThreadDescription",
    "GetThreadDescription", "QueryThreadCycleTime", "QueryProcessCycleTime",
    "GetCurrentProcessorNumber", "GetCurrentProcessorNumberEx", "GetActiveProcessorCount",
    "GetMaximumProcessorCount", "GetLogicalProcessorInformationEx",
    "SetThreadGroupAffinity", "GetThreadGroupAffinity", "FlsAlloc", "FlsFree", "FlsGetValue",
    "FlsSetValue", "CreateThreadpoolWork", "SubmitThreadpoolWork", "CreateThreadpoolTimer",
    "QueryFullProcessImageNameA", "QueryFullProcessImageNameW",
    # kernel32: files
    "GetFileInformationByHandleEx", "SetFileInformationByHandle", "CancelIoEx",
    "CancelSynchronousIo", "GetFinalPathNameByHandleA", "GetFinalPathNameByHandleW",
    "CreateSymbolicLinkA", "CreateSymbolicLinkW", "CopyFile2", "CreateFile2",
    "GetOverlappedResultEx", "SetFileCompletionNotificationModes",
    # kernel32: locales
    "CompareStringEx", "LCMapStringEx", "GetLocaleInfoEx", "GetUserDefaultLocaleName",
    "GetSystemDefaultLocaleName", "LocaleNameToLCID", "LCIDToLocaleName",
    "EnumSystemLocalesEx", "IsValidLocaleName", "GetDateFormatEx", "GetTimeFormatEx",
    "GetNumberFormatEx", "GetCurrencyFormatEx", "ResolveLocaleName", "FindNLSStringEx",
    "GetCalendarInfoEx", "GetUserPreferredUILanguages",
    # kernel32: memory and errors
    "VirtualAllocExNuma", "GetErrorMode", "RaiseFailFastException",
    "AddDllDirectory", "SetDefaultDllDirectories", "RemoveDllDirectory",
    "K32QueryWorkingSetEx", "K32GetProcessMemoryInfo", "K32EnumProcessModules",
    # user32
    "SetProcessDPIAware", "SetProcessDpiAwarenessContext", "GetDpiForWindow",
    "GetDpiForSystem", "IsProcessDPIAware", "ChangeWindowMessageFilter",
    "ChangeWindowMessageFilterEx", "RegisterTouchWindow", "GetPointerInfo",
    "RegisterPowerSettingNotification", "AddClipboardFormatListener",
    "RemoveClipboardFormatListener", "SetDisplayConfig", "QueryDisplayConfig",
    "GetDisplayConfigBufferSizes", "DisplayConfigGetDeviceInfo", "CalculatePopupWindowPosition",
    # advapi32
    "RegGetValueA", "RegGetValueW", "RegLoadMUIStringW", "RegDeleteTreeW", "RegSetKeyValueW",
    # shell32
    "SHGetKnownFolderPath", "SHCreateItemFromParsingName",
}


def readobj(args):
    return subprocess.run(["llvm-readobj"] + args, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, text=True, check=True).stdout


def check(path):
    problems = []
    headers = readobj(["--file-headers", path])
    if not re.search(r"Machine: IMAGE_FILE_MACHINE_I386", headers):
        problems.append("not a 32-bit x86 executable")
    major = re.search(r"MajorSubsystemVersion: (\d+)", headers)
    minor = re.search(r"MinorSubsystemVersion: (\d+)", headers)
    if not major or not minor or (int(major.group(1)), int(minor.group(1))) > (5, 1):
        problems.append("subsystem version %s.%s (XP needs 5.01 or lower)" %
                        (major.group(1) if major else "?", minor.group(1) if minor else "?"))
    dll = None
    for line in readobj(["--coff-imports", path]).splitlines():
        line = line.strip()
        if line.startswith("Name: "):
            dll = line[len("Name: "):]
            if dll.lower() not in ALLOWED_DLLS:
                problems.append("imports %s" % dll)
        elif line.startswith("Symbol: "):
            symbol = line[len("Symbol: "):].split()[0]
            if symbol in NEWER_FUNCTIONS:
                problems.append("imports %s from %s (Vista or later)" % (symbol, dll))
    for problem in problems:
        print("%s: %s" % (path, problem))
    if not problems:
        print("%s: loads on XP (by its imports)" % path)
    return not problems


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    results = [check(path) for path in sys.argv[1:]]
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
