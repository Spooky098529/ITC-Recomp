// TryAcquireSRWLockExclusive for Windows Vista.
//
// Microsoft's C++ library (MSVC 14.44, linked in with /MT) imports
// TryAcquireSRWLockExclusive in its std::mutex and std::shared_mutex code,
// and that function is Windows 7's: with the import, Windows Vista refuses to
// start the executable. Defining the import's pointer here
// (__imp_TryAcquireSRWLockExclusive, what a dllimport call reads) satisfies
// the library from our own object, so kernel32.lib's import is never linked.
//
// The first call looks the real function up in kernel32 and uses it from
// then on (Windows 7 and later). Without it (Vista), it does what Windows'
// own does: an SRW lock is one pointer-sized word whose bit 0 is "held", and
// an exclusive try-acquire is an atomic set of that bit, succeeding when it
// was clear. Vista's SRW locks have the same layout.
//
// No windows.h here: it declares the function dllimport, which clashes with
// defining its import pointer.

#include <intrin.h>

extern "C" {

typedef void* HMODULE;
__declspec(dllimport) HMODULE __stdcall GetModuleHandleW(const wchar_t* name);
__declspec(dllimport) void* __stdcall GetProcAddress(HMODULE module, const char* name);

using TryAcquireSrwFn = unsigned char(__stdcall*)(void* lock);

static unsigned char __stdcall TryAcquireSrwFallback(void* lock) {
  return _interlockedbittestandset64(static_cast<long long*>(lock), 0) ? 0 : 1;
}

static unsigned char __stdcall TryAcquireSrwFirstCall(void* lock);

// Read by the library's calls (the x64 name has no decoration). Constant
// initialized, so it's valid before any static constructor runs.
TryAcquireSrwFn __imp_TryAcquireSRWLockExclusive = TryAcquireSrwFirstCall;

static unsigned char __stdcall TryAcquireSrwFirstCall(void* lock) {
  TryAcquireSrwFn fn = TryAcquireSrwFallback;
  if (HMODULE kernel = GetModuleHandleW(L"kernel32.dll")) {
    if (void* real = GetProcAddress(kernel, "TryAcquireSRWLockExclusive")) {
      fn = reinterpret_cast<TryAcquireSrwFn>(real);
    }
  }
  // Every thread that gets here stores the same value: a race is harmless.
  __atomic_store_n(&__imp_TryAcquireSRWLockExclusive, fn, __ATOMIC_RELEASE);
  return fn(lock);
}

}  // extern "C"
