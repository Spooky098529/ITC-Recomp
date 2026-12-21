// The imports Windows XP lacks, for the 32-bit build (ITC_WIN_X86; it takes
// the place of vista_imports_win.cpp there). docs/windows.md, "The 32-bit
// build".
//
// Microsoft's C and C++ runtimes (MSVC 14.44, /MT), SDL3 and FFmpeg import
// functions from Windows Vista and later, and a few DLLs XP doesn't have;
// with any of those imports XP refuses to start the executable. This file
// defines each such import's pointer itself (__imp__Name@N, what a
// dllimport call reads), so the import library's entry is never linked. The
// first call looks the real function up and uses it from then on (Vista and
// later have them all); without it, the pointer goes to the XP version
// here. Every thread that resolves stores the same value, so races are
// harmless.
//
// The XP versions:
// - SRW locks: a word, bit 0 held exclusively, the readers counted in steps
//   of 2 above it; waiting spins, then yields, then sleeps.
// - Condition variables: a list of waiters per variable (each waiting on
//   its thread's own event), kept under one of 64 spin locks picked by the
//   variable's address.
// - InitOnce (synchronous only): 0 not started, 1 running, else done (the
//   context with bit 1 set).
// - The locale-name functions call their LCID ones (the user's locale, the
//   system's or the invariant one).
// - File information by handle: ntdll's Nt{Query,Set}InformationFile,
//   which XP has, for the classes they share.
// - BCrypt's random numbers: advapi32's RtlGenRandom (SystemFunction036).
// - DWM: a failure (XP has none).
//
// Check with `llvm-objdump -p` that the executable imports nothing XP
// lacks after adding Windows calls.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <intrin.h>

#include <cstdint>
#include <cstring>
#include <cwchar>

namespace {

void* Lookup(const wchar_t* module, const char* name, bool load) {
  HMODULE handle = GetModuleHandleW(module);
  if (!handle && load) {
    handle = LoadLibraryW(module);
  }
  return handle ? reinterpret_cast<void*>(GetProcAddress(handle, name)) : nullptr;
}

// Waiting on a word another thread will change: spin briefly, then yield,
// then sleep (Sleep(0) on XP only gives way to threads of the same
// priority).
void Backoff(unsigned& round) {
  if (round < 64) {
    _mm_pause();
  } else if (round < 128) {
    SwitchToThread();
  } else {
    Sleep(1);
  }
  round++;
}

using Word = volatile LONG;

}  // namespace

// One import: its pointer (named by the asm label), the first call's
// resolver and the XP version (defined after the macro, as Name##Xp).
#define ITC_XP_IMPORT(module, load, ret, name, bytes, params, args)                       \
  static ret WINAPI name##Xp params;                                                       \
  static ret WINAPI name##First params;                                                    \
  extern "C" ret(WINAPI* name##Pointer) params __asm__("__imp__" #name "@" #bytes);        \
  ret(WINAPI* name##Pointer) params = name##First;                                         \
  static ret WINAPI name##First params {                                                   \
    using Fn = ret(WINAPI*) params;                                                        \
    Fn fn = reinterpret_cast<Fn>(Lookup(module, #name, load));                             \
    if (!fn) {                                                                             \
      fn = name##Xp;                                                                       \
    }                                                                                      \
    __atomic_store_n(&name##Pointer, fn, __ATOMIC_RELEASE);                                \
    return fn args;                                                                        \
  }

// The function itself (_Name@N), for callers whose headers don't declare
// it dllimport (bcrypt.h): it calls through the pointer.
#define ITC_XP_THUNK(ret, name, bytes, params, args)                    \
  extern "C" ret WINAPI name##Thunk params __asm__("_" #name "@" #bytes); \
  extern "C" ret WINAPI name##Thunk params { return name##Pointer args; }

#define ITC_XP_KERNEL32(ret, name, bytes, params, args) \
  ITC_XP_IMPORT(L"kernel32.dll", false, ret, name, bytes, params, args)

// SRW locks ------------------------------------------------------------------

ITC_XP_KERNEL32(void, InitializeSRWLock, 4, (PSRWLOCK lock), (lock))
ITC_XP_KERNEL32(void, AcquireSRWLockExclusive, 4, (PSRWLOCK lock), (lock))
ITC_XP_KERNEL32(void, ReleaseSRWLockExclusive, 4, (PSRWLOCK lock), (lock))
ITC_XP_KERNEL32(void, AcquireSRWLockShared, 4, (PSRWLOCK lock), (lock))
ITC_XP_KERNEL32(void, ReleaseSRWLockShared, 4, (PSRWLOCK lock), (lock))
// Windows 7's. On Vista the XP version runs on Vista's own locks: bit 0 is
// "held exclusively" there too.
ITC_XP_KERNEL32(BOOLEAN, TryAcquireSRWLockExclusive, 4, (PSRWLOCK lock), (lock))

static void WINAPI InitializeSRWLockXp(PSRWLOCK lock) { lock->Ptr = nullptr; }

static BOOLEAN WINAPI TryAcquireSRWLockExclusiveXp(PSRWLOCK lock) {
  return _interlockedbittestandset(reinterpret_cast<Word*>(&lock->Ptr), 0) ? FALSE : TRUE;
}

static void WINAPI AcquireSRWLockExclusiveXp(PSRWLOCK lock) {
  Word* word = reinterpret_cast<Word*>(&lock->Ptr);
  for (unsigned round = 0;; Backoff(round)) {
    if (*word == 0 && _InterlockedCompareExchange(word, 1, 0) == 0) {
      return;
    }
  }
}

static void WINAPI ReleaseSRWLockExclusiveXp(PSRWLOCK lock) {
  _InterlockedExchange(reinterpret_cast<Word*>(&lock->Ptr), 0);
}

static void WINAPI AcquireSRWLockSharedXp(PSRWLOCK lock) {
  Word* word = reinterpret_cast<Word*>(&lock->Ptr);
  for (unsigned round = 0;; Backoff(round)) {
    const LONG value = *word;
    if (!(value & 1) && _InterlockedCompareExchange(word, value + 2, value) == value) {
      return;
    }
  }
}

static void WINAPI ReleaseSRWLockSharedXp(PSRWLOCK lock) {
  _InterlockedExchangeAdd(reinterpret_cast<Word*>(&lock->Ptr), -2);
}

// Condition variables --------------------------------------------------------

namespace {

struct Waiter {
  HANDLE event;  // the thread's own, auto-reset
  Waiter* next;
  bool woken;
};

Word g_waiter_locks[64];

Word& WaiterLock(const void* variable) {
  return g_waiter_locks[(uintptr_t(variable) >> 4) & 63];
}

void LockWaiters(Word& lock) {
  for (unsigned round = 0;; Backoff(round)) {
    if (lock == 0 && _InterlockedCompareExchange(&lock, 1, 0) == 0) {
      return;
    }
  }
}

void UnlockWaiters(Word& lock) { _InterlockedExchange(&lock, 0); }

HANDLE ThreadEvent() {
  static thread_local HANDLE event = nullptr;
  if (!event) {
    event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
  }
  return event;
}

Waiter*& Head(PCONDITION_VARIABLE variable) {
  return *reinterpret_cast<Waiter**>(&variable->Ptr);
}

// Wakes the first waiter; the caller holds the variable's waiter lock.
bool WakeFirst(PCONDITION_VARIABLE variable) {
  Waiter* waiter = Head(variable);
  if (!waiter) {
    return false;
  }
  Head(variable) = waiter->next;
  waiter->woken = true;
  SetEvent(waiter->event);
  return true;
}

}  // namespace

ITC_XP_KERNEL32(void, InitializeConditionVariable, 4, (PCONDITION_VARIABLE variable), (variable))
ITC_XP_KERNEL32(BOOL, SleepConditionVariableSRW, 16,
                (PCONDITION_VARIABLE variable, PSRWLOCK lock, DWORD ms, ULONG flags),
                (variable, lock, ms, flags))
ITC_XP_KERNEL32(void, WakeConditionVariable, 4, (PCONDITION_VARIABLE variable), (variable))
ITC_XP_KERNEL32(void, WakeAllConditionVariable, 4, (PCONDITION_VARIABLE variable), (variable))

static void WINAPI InitializeConditionVariableXp(PCONDITION_VARIABLE variable) {
  variable->Ptr = nullptr;
}

static BOOL WINAPI SleepConditionVariableSRWXp(PCONDITION_VARIABLE variable, PSRWLOCK lock,
                                               DWORD ms, ULONG flags) {
  const bool shared = flags & CONDITION_VARIABLE_LOCKMODE_SHARED;
  Waiter waiter{ThreadEvent(), nullptr, false};
  if (!waiter.event) {
    SetLastError(ERROR_NOT_ENOUGH_MEMORY);
    return FALSE;
  }
  Word& waiters = WaiterLock(variable);
  LockWaiters(waiters);
  Waiter** tail = &Head(variable);
  while (*tail) {
    tail = &(*tail)->next;
  }
  *tail = &waiter;
  UnlockWaiters(waiters);

  shared ? ReleaseSRWLockSharedPointer(lock) : ReleaseSRWLockExclusivePointer(lock);
  const DWORD waited = WaitForSingleObject(waiter.event, ms);

  bool woken = true;
  if (waited != WAIT_OBJECT_0) {
    LockWaiters(waiters);
    if (waiter.woken) {
      // Woken as the wait ran out: the event is set; take it back.
      WaitForSingleObject(waiter.event, 0);
    } else {
      for (Waiter** link = &Head(variable); *link; link = &(*link)->next) {
        if (*link == &waiter) {
          *link = waiter.next;
          break;
        }
      }
      woken = false;
    }
    UnlockWaiters(waiters);
  }
  shared ? AcquireSRWLockSharedPointer(lock) : AcquireSRWLockExclusivePointer(lock);
  if (!woken) {
    SetLastError(ERROR_TIMEOUT);
    return FALSE;
  }
  return TRUE;
}

static void WINAPI WakeConditionVariableXp(PCONDITION_VARIABLE variable) {
  Word& waiters = WaiterLock(variable);
  LockWaiters(waiters);
  WakeFirst(variable);
  UnlockWaiters(waiters);
}

static void WINAPI WakeAllConditionVariableXp(PCONDITION_VARIABLE variable) {
  Word& waiters = WaiterLock(variable);
  LockWaiters(waiters);
  while (WakeFirst(variable)) {
  }
  UnlockWaiters(waiters);
}

// InitOnce -------------------------------------------------------------------

ITC_XP_KERNEL32(BOOL, InitOnceBeginInitialize, 16,
                (LPINIT_ONCE once, DWORD flags, PBOOL pending, LPVOID* context),
                (once, flags, pending, context))
ITC_XP_KERNEL32(BOOL, InitOnceComplete, 12, (LPINIT_ONCE once, DWORD flags, LPVOID context),
                (once, flags, context))

static BOOL WINAPI InitOnceBeginInitializeXp(LPINIT_ONCE once, DWORD flags, PBOOL pending,
                                             LPVOID* context) {
  if (flags & INIT_ONCE_ASYNC) {
    SetLastError(ERROR_INVALID_PARAMETER);
    return FALSE;
  }
  Word* word = reinterpret_cast<Word*>(&once->Ptr);
  for (unsigned round = 0;; Backoff(round)) {
    const LONG value = *word;
    if (value != 0 && value != 1) {
      *pending = FALSE;
      if (context) {
        *context = reinterpret_cast<void*>(uintptr_t(value) & ~uintptr_t(3));
      }
      return TRUE;
    }
    if (flags & INIT_ONCE_CHECK_ONLY) {
      SetLastError(ERROR_GEN_FAILURE);
      return FALSE;
    }
    if (value == 0 && _InterlockedCompareExchange(word, 1, 0) == 0) {
      *pending = TRUE;
      return TRUE;
    }
  }
}

static BOOL WINAPI InitOnceCompleteXp(LPINIT_ONCE once, DWORD flags, LPVOID context) {
  Word* word = reinterpret_cast<Word*>(&once->Ptr);
  if (flags & INIT_ONCE_INIT_FAILED) {
    _InterlockedExchange(word, 0);
  } else {
    _InterlockedExchange(word, LONG((uintptr_t(context) & ~uintptr_t(3)) | 2));
  }
  return TRUE;
}

// Critical sections, ticks, timers, stack guarantees -------------------------

ITC_XP_KERNEL32(BOOL, InitializeCriticalSectionEx, 12,
                (LPCRITICAL_SECTION section, DWORD spin, DWORD flags), (section, spin, flags))
static BOOL WINAPI InitializeCriticalSectionExXp(LPCRITICAL_SECTION section, DWORD spin, DWORD) {
  return InitializeCriticalSectionAndSpinCount(section, spin);
}

ITC_XP_KERNEL32(ULONGLONG, GetTickCount64, 0, (), ())
static ULONGLONG WINAPI GetTickCount64Xp() {
  // GetTickCount's wraps counted: the last answer kept, the high half
  // raised when the low half goes backwards.
  static volatile LONG64 last = 0;
  for (;;) {
    const LONG64 previous = __atomic_load_n(&last, __ATOMIC_ACQUIRE);
    const DWORD low = GetTickCount();
    LONG64 now = (previous & ~LONG64(0xFFFFFFFF)) | low;
    if (low < DWORD(previous)) {
      now += LONG64(1) << 32;
    }
    if (now == previous || _InterlockedCompareExchange64(&last, now, previous) == previous) {
      return ULONGLONG(now);
    }
  }
}

ITC_XP_KERNEL32(HANDLE, CreateWaitableTimerExW, 16,
                (LPSECURITY_ATTRIBUTES attributes, LPCWSTR name, DWORD flags, DWORD access),
                (attributes, name, flags, access))
static HANDLE WINAPI CreateWaitableTimerExWXp(LPSECURITY_ATTRIBUTES attributes, LPCWSTR name,
                                              DWORD flags, DWORD) {
  if (flags & ~DWORD(CREATE_WAITABLE_TIMER_MANUAL_RESET)) {
    // The high-resolution timer (Windows 10 1803): the frame cap falls back.
    SetLastError(ERROR_INVALID_PARAMETER);
    return nullptr;
  }
  return CreateWaitableTimerW(attributes, (flags & CREATE_WAITABLE_TIMER_MANUAL_RESET) != 0, name);
}

ITC_XP_KERNEL32(BOOL, SetThreadStackGuarantee, 4, (PULONG size), (size))
static BOOL WINAPI SetThreadStackGuaranteeXp(PULONG) {
  SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
  return FALSE;
}

// Locale names ---------------------------------------------------------------

namespace {

// The CRT passes null (the user's locale), LOCALE_NAME_SYSTEM_DEFAULT or ""
// (the invariant locale); any other name is taken as the user's.
LCID LcidOf(LPCWSTR name) {
  if (!name) {
    return LOCALE_USER_DEFAULT;
  }
  if (!name[0]) {
    return LOCALE_INVARIANT;
  }
  if (std::wcscmp(name, LOCALE_NAME_SYSTEM_DEFAULT) == 0) {
    return LOCALE_SYSTEM_DEFAULT;
  }
  return LOCALE_USER_DEFAULT;
}

}  // namespace

ITC_XP_KERNEL32(int, CompareStringEx, 36,
                (LPCWSTR locale, DWORD flags, LPCWCH a, int a_size, LPCWCH b, int b_size,
                 LPNLSVERSIONINFO version, LPVOID reserved, LPARAM handle),
                (locale, flags, a, a_size, b, b_size, version, reserved, handle))
static int WINAPI CompareStringExXp(LPCWSTR locale, DWORD flags, LPCWCH a, int a_size, LPCWCH b,
                                    int b_size, LPNLSVERSIONINFO, LPVOID, LPARAM) {
  return CompareStringW(LcidOf(locale), flags, a, a_size, b, b_size);
}

ITC_XP_KERNEL32(int, LCMapStringEx, 36,
                (LPCWSTR locale, DWORD flags, LPCWSTR source, int source_size, LPWSTR dest,
                 int dest_size, LPNLSVERSIONINFO version, LPVOID reserved, LPARAM handle),
                (locale, flags, source, source_size, dest, dest_size, version, reserved, handle))
static int WINAPI LCMapStringExXp(LPCWSTR locale, DWORD flags, LPCWSTR source, int source_size,
                                  LPWSTR dest, int dest_size, LPNLSVERSIONINFO, LPVOID, LPARAM) {
  return LCMapStringW(LcidOf(locale), flags, source, source_size, dest, dest_size);
}

ITC_XP_KERNEL32(int, GetLocaleInfoEx, 16,
                (LPCWSTR locale, LCTYPE type, LPWSTR data, int size), (locale, type, data, size))
static int WINAPI GetLocaleInfoExXp(LPCWSTR locale, LCTYPE type, LPWSTR data, int size) {
  return GetLocaleInfoW(LcidOf(locale), type, data, size);
}

// File information by handle -------------------------------------------------

namespace {

struct IoStatus {
  union {
    LONG status;
    void* pointer;
  };
  ULONG_PTR information;
};
using NtFileInfoFn = LONG(WINAPI*)(HANDLE file, IoStatus* io, void* data, ULONG size, int kind);

// FILE_INFO_BY_HANDLE_CLASS to ntdll's FILE_INFORMATION_CLASS, for the
// classes XP has (-1: none).
int NtClassOf(FILE_INFO_BY_HANDLE_CLASS kind) {
  switch (kind) {
    case FileBasicInfo: return 4;
    case FileStandardInfo: return 5;
    case FileNameInfo: return 9;
    case FileRenameInfo: return 10;
    case FileDispositionInfo: return 13;
    case FileAllocationInfo: return 19;
    case FileEndOfFileInfo: return 20;
    case FileStreamInfo: return 22;
    case FileCompressionInfo: return 28;
    case FileAttributeTagInfo: return 35;
    default: return -1;
  }
}

BOOL CallNtFileInfo(const char* name, HANDLE file, FILE_INFO_BY_HANDLE_CLASS kind, void* data,
                    DWORD size) {
  const int nt_class = NtClassOf(kind);
  auto fn = reinterpret_cast<NtFileInfoFn>(Lookup(L"ntdll.dll", name, false));
  if (nt_class < 0 || !fn) {
    SetLastError(ERROR_INVALID_PARAMETER);
    return FALSE;
  }
  IoStatus io{};
  const LONG status = fn(file, &io, data, size, nt_class);
  if (status < 0) {
    using ToDosFn = ULONG(WINAPI*)(LONG);
    auto to_dos = reinterpret_cast<ToDosFn>(Lookup(L"ntdll.dll", "RtlNtStatusToDosError", false));
    SetLastError(to_dos ? to_dos(status) : ERROR_GEN_FAILURE);
    return FALSE;
  }
  return TRUE;
}

}  // namespace

ITC_XP_KERNEL32(BOOL, GetFileInformationByHandleEx, 16,
                (HANDLE file, FILE_INFO_BY_HANDLE_CLASS kind, LPVOID data, DWORD size),
                (file, kind, data, size))
static BOOL WINAPI GetFileInformationByHandleExXp(HANDLE file, FILE_INFO_BY_HANDLE_CLASS kind,
                                                  LPVOID data, DWORD size) {
  if (kind == FileRenameInfo || kind == FileDispositionInfo || kind == FileAllocationInfo ||
      kind == FileEndOfFileInfo) {
    SetLastError(ERROR_INVALID_PARAMETER);  // set-only classes
    return FALSE;
  }
  return CallNtFileInfo("NtQueryInformationFile", file, kind, data, size);
}

ITC_XP_KERNEL32(BOOL, SetFileInformationByHandle, 16,
                (HANDLE file, FILE_INFO_BY_HANDLE_CLASS kind, LPVOID data, DWORD size),
                (file, kind, data, size))
static BOOL WINAPI SetFileInformationByHandleXp(HANDLE file, FILE_INFO_BY_HANDLE_CLASS kind,
                                                LPVOID data, DWORD size) {
  if (kind != FileBasicInfo && kind != FileRenameInfo && kind != FileDispositionInfo &&
      kind != FileAllocationInfo && kind != FileEndOfFileInfo) {
    SetLastError(ERROR_INVALID_PARAMETER);  // FileDispositionInfoEx and the rest: callers
    return FALSE;                           // fall back to the plain classes
  }
  return CallNtFileInfo("NtSetInformationFile", file, kind, data, size);
}

// FindFirstFileEx: XP takes neither FindExInfoBasic nor FIND_FIRST_EX_LARGE_FETCH
// (Windows 7), which the C++ library's directory iterator asks for. Always
// wrapped: the call is retried without them.

static HANDLE WINAPI FindFirstFileExWWrap(LPCWSTR name, FINDEX_INFO_LEVELS level, LPVOID data,
                                          FINDEX_SEARCH_OPS search, LPVOID filter, DWORD flags);
extern "C" HANDLE(WINAPI* FindFirstFileExWPointer)(LPCWSTR, FINDEX_INFO_LEVELS, LPVOID,
                                                   FINDEX_SEARCH_OPS, LPVOID, DWORD)
    __asm__("__imp__FindFirstFileExW@24");
HANDLE(WINAPI* FindFirstFileExWPointer)(LPCWSTR, FINDEX_INFO_LEVELS, LPVOID, FINDEX_SEARCH_OPS,
                                        LPVOID, DWORD) = FindFirstFileExWWrap;
static HANDLE WINAPI FindFirstFileExWWrap(LPCWSTR name, FINDEX_INFO_LEVELS level, LPVOID data,
                                          FINDEX_SEARCH_OPS search, LPVOID filter, DWORD flags) {
  using Fn = HANDLE(WINAPI*)(LPCWSTR, FINDEX_INFO_LEVELS, LPVOID, FINDEX_SEARCH_OPS, LPVOID, DWORD);
  static Fn real = reinterpret_cast<Fn>(Lookup(L"kernel32.dll", "FindFirstFileExW", false));
  HANDLE found = real(name, level, data, search, filter, flags);
  if (found == INVALID_HANDLE_VALUE && GetLastError() == ERROR_INVALID_PARAMETER &&
      (level == FindExInfoBasic || (flags & FIND_FIRST_EX_LARGE_FETCH))) {
    found = real(name, FindExInfoStandard, data, search, filter,
                 flags & ~DWORD(FIND_FIRST_EX_LARGE_FETCH));
  }
  return found;
}

static HANDLE WINAPI FindFirstFileExAWrap(LPCSTR name, FINDEX_INFO_LEVELS level, LPVOID data,
                                          FINDEX_SEARCH_OPS search, LPVOID filter, DWORD flags);
extern "C" HANDLE(WINAPI* FindFirstFileExAPointer)(LPCSTR, FINDEX_INFO_LEVELS, LPVOID,
                                                   FINDEX_SEARCH_OPS, LPVOID, DWORD)
    __asm__("__imp__FindFirstFileExA@24");
HANDLE(WINAPI* FindFirstFileExAPointer)(LPCSTR, FINDEX_INFO_LEVELS, LPVOID, FINDEX_SEARCH_OPS,
                                        LPVOID, DWORD) = FindFirstFileExAWrap;
static HANDLE WINAPI FindFirstFileExAWrap(LPCSTR name, FINDEX_INFO_LEVELS level, LPVOID data,
                                          FINDEX_SEARCH_OPS search, LPVOID filter, DWORD flags) {
  using Fn = HANDLE(WINAPI*)(LPCSTR, FINDEX_INFO_LEVELS, LPVOID, FINDEX_SEARCH_OPS, LPVOID, DWORD);
  static Fn real = reinterpret_cast<Fn>(Lookup(L"kernel32.dll", "FindFirstFileExA", false));
  HANDLE found = real(name, level, data, search, filter, flags);
  if (found == INVALID_HANDLE_VALUE && GetLastError() == ERROR_INVALID_PARAMETER &&
      (level == FindExInfoBasic || (flags & FIND_FIRST_EX_LARGE_FETCH))) {
    found = real(name, FindExInfoStandard, data, search, filter,
                 flags & ~DWORD(FIND_FIRST_EX_LARGE_FETCH));
  }
  return found;
}

// DLLs XP doesn't have -------------------------------------------------------

// bcrypt.dll (FFmpeg's random seed): RtlGenRandom, behind any handle.
using BcryptHandle = void*;
ITC_XP_IMPORT(L"bcrypt.dll", true, LONG, BCryptOpenAlgorithmProvider, 16,
              (BcryptHandle * algorithm, LPCWSTR id, LPCWSTR implementation, ULONG flags),
              (algorithm, id, implementation, flags))
ITC_XP_IMPORT(L"bcrypt.dll", true, LONG, BCryptCloseAlgorithmProvider, 8,
              (BcryptHandle algorithm, ULONG flags), (algorithm, flags))
ITC_XP_IMPORT(L"bcrypt.dll", true, LONG, BCryptGenRandom, 16,
              (BcryptHandle algorithm, PUCHAR buffer, ULONG size, ULONG flags),
              (algorithm, buffer, size, flags))
ITC_XP_THUNK(LONG, BCryptOpenAlgorithmProvider, 16,
             (BcryptHandle * algorithm, LPCWSTR id, LPCWSTR implementation, ULONG flags),
             (algorithm, id, implementation, flags))
ITC_XP_THUNK(LONG, BCryptCloseAlgorithmProvider, 8, (BcryptHandle algorithm, ULONG flags),
             (algorithm, flags))
ITC_XP_THUNK(LONG, BCryptGenRandom, 16,
             (BcryptHandle algorithm, PUCHAR buffer, ULONG size, ULONG flags),
             (algorithm, buffer, size, flags))

static LONG WINAPI BCryptOpenAlgorithmProviderXp(BcryptHandle* algorithm, LPCWSTR, LPCWSTR, ULONG) {
  static char provider;
  *algorithm = &provider;
  return 0;
}
static LONG WINAPI BCryptCloseAlgorithmProviderXp(BcryptHandle, ULONG) { return 0; }
static LONG WINAPI BCryptGenRandomXp(BcryptHandle, PUCHAR buffer, ULONG size, ULONG) {
  using GenRandomFn = BOOLEAN(WINAPI*)(PVOID, ULONG);
  auto gen = reinterpret_cast<GenRandomFn>(Lookup(L"advapi32.dll", "SystemFunction036", true));
  return gen && gen(buffer, size) ? 0 : LONG(0xC0000001);  // STATUS_UNSUCCESSFUL
}

// dwmapi.dll (SDL): no desktop composition on XP.
ITC_XP_IMPORT(L"dwmapi.dll", true, HRESULT, DwmGetCompositionTimingInfo, 8,
              (HWND window, void* info), (window, info))
static HRESULT WINAPI DwmGetCompositionTimingInfoXp(HWND, void*) {
  return HRESULT(0x80263001);  // DWM_E_COMPOSITIONDISABLED
}
