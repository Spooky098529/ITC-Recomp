// The kernel's spin locks and IRQL, for the game (E1, step 2:
// docs/archived_docs/rexglue-removal.md, "E1: the plan").
//
// A spin lock is a word in the game's memory holding its owner (the
// owner's PCR address, r13, big-endian; 0 when free), as the SDK keeps it:
// taken with a host compare-and-swap on that word, so the game's view of
// it doesn't change. IRQL is plugged in: no game code reads the PCR's IRQL
// byte (+0x18; only +256 and +268 are read), and what KeRaiseIrqlToDpcLevel
// answers only goes back to KfLowerIrql, so raising answers 0 and lowering
// does nothing.

#include "imports/native_imports.h"
#include "threads/threads.h"

#include "base/log.h"

#include <atomic>
#if defined(__x86_64__) || defined(_M_X64)
#include <immintrin.h>
#elif defined(__aarch64__)
#include <arm_acle.h>
#endif
#include <bit>
#include <iterator>
#include <thread>

namespace threads {

namespace {

constexpr uint32_t kSpinsBeforeYield = 128;

inline void Pause() {
#if defined(__x86_64__) || defined(_M_X64)
  _mm_pause();
#elif defined(__aarch64__)
  __yield();
#endif
}

std::atomic_ref<uint32_t> LockWord(uint64_t address) {
  return std::atomic_ref<uint32_t>(*reinterpret_cast<uint32_t*>(guest::Pointer(uint32_t(address))));
}

uint32_t Owner(const lifted::Args& args) {
  return std::byteswap(uint32_t(args.r13));
}

// Returns the times the thread yielded before taking it. A taken lock is
// read until free (no locked operation meanwhile), with a pause, for a
// short while before the thread yields: the game holds its spin locks for
// a few list operations (XAudio's voice lock, ~60,000 takes a second, 28%
// of them found taken: 2026-12-06), and a yield is a system call each.
uint32_t AcquireWord(uint32_t lock, uint32_t self) {
  auto word = LockWord(lock);
  for (uint32_t yields = 0;; yields++) {
    for (uint32_t spins = 0; spins < kSpinsBeforeYield; spins++) {
      uint32_t expected = 0;
      if (word.load(std::memory_order_relaxed) == 0 &&
          word.compare_exchange_weak(expected, self, std::memory_order_acquire)) {
        return yields;
      }
      Pause();
    }
    std::this_thread::yield();
  }
}

void Acquire(const lifted::Args& args) { AcquireWord(uint32_t(args.r[0]), Owner(args)); }

void Release(const lifted::Args& args) {
  LockWord(args.r[0]).store(0, std::memory_order_release);
}

// KeRaiseIrqlToDpcLevel(): the old IRQL, plugged in.
lifted::Result RaiseIrqlToDpcLevel(const lifted::Args&) {
  ITC_NATIVE_RUNNING("import KeRaiseIrqlToDpcLevel");
  return {0, 0.0};
}

// KfLowerIrql(old): nothing to do.
lifted::Result LowerIrql(const lifted::Args&) {
  ITC_NATIVE_RUNNING("import KfLowerIrql");
  return {0, 0.0};
}

// KeAcquireSpinLockAtRaisedIrql(lock).
lifted::Result AcquireSpinLockAtRaisedIrql(const lifted::Args& args) {
  ITC_NATIVE_RUNNING("import KeAcquireSpinLockAtRaisedIrql");
  Acquire(args);
  return {0, 0.0};
}

// KeReleaseSpinLockFromRaisedIrql(lock).
lifted::Result ReleaseSpinLockFromRaisedIrql(const lifted::Args& args) {
  ITC_NATIVE_RUNNING("import KeReleaseSpinLockFromRaisedIrql");
  Release(args);
  return {0, 0.0};
}

// KeTryToAcquireSpinLockAtRaisedIrql(lock): 1 when taken, else 0.
lifted::Result TryToAcquireSpinLockAtRaisedIrql(const lifted::Args& args) {
  ITC_NATIVE_RUNNING("import KeTryToAcquireSpinLockAtRaisedIrql");
  uint32_t expected = 0;
  const bool taken = LockWord(args.r[0])
                         .compare_exchange_strong(expected, Owner(args), std::memory_order_acquire);
  return {taken ? 1u : 0u, 0.0};
}

// KfAcquireSpinLock(lock): the old IRQL (plugged in, 0).
lifted::Result AcquireSpinLock(const lifted::Args& args) {
  ITC_NATIVE_RUNNING("import KfAcquireSpinLock");
  Acquire(args);
  return {0, 0.0};
}

// KfReleaseSpinLock(lock, old IRQL).
lifted::Result ReleaseSpinLock(const lifted::Args& args) {
  ITC_NATIVE_RUNNING("import KfReleaseSpinLock");
  Release(args);
  return {0, 0.0};
}

const imports::NativeImportEntry kEntries[] = {
    {__imp__KeRaiseIrqlToDpcLevel, RaiseIrqlToDpcLevel},
    {__imp__KfLowerIrql, LowerIrql},
    {__imp__KeAcquireSpinLockAtRaisedIrql, AcquireSpinLockAtRaisedIrql},
    {__imp__KeReleaseSpinLockFromRaisedIrql, ReleaseSpinLockFromRaisedIrql},
    {__imp__KeTryToAcquireSpinLockAtRaisedIrql, TryToAcquireSpinLockAtRaisedIrql},
    {__imp__KfAcquireSpinLock, AcquireSpinLock},
    {__imp__KfReleaseSpinLock, ReleaseSpinLock},
};

const bool kRegistered = imports::RegisterNativeImports(kEntries, std::size(kEntries), Enabled);

}  // namespace

uint32_t AcquireSpinLock(uint32_t lock, uint32_t pcr) { return AcquireWord(lock, std::byteswap(pcr)); }

void ReleaseSpinLock(uint32_t lock) { LockWord(lock).store(0, std::memory_order_release); }

}  // namespace threads
