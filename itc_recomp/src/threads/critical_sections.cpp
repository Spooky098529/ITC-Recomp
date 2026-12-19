// The kernel's critical sections, for the game (E1, step 2:
// docs/archived_docs/rexglue-removal.md, "E1: the plan").
//
// A critical section is the game's 28-byte RTL_CRITICAL_SECTION in guest
// memory: a dispatcher header (+0), the lock count (+0x10, -1 when free),
// the recursion count (+0x14) and the owning thread (+0x18, the owner's
// kernel thread object, [r13 + 256]; 0 when free). Ours is a host lock per
// critical section, found by its guest address, and the struct's fields
// are kept as the SDK keeps them (the depth readable, the user's call of
// 2026-10-29), but for the lock count, written big-endian (the SDK wrote it
// in host order; nothing in the game reads it). The SDK made contended
// waits on the struct as a kernel event; ours wait on the host lock.

#include "imports/native_imports.h"
#include "threads/threads.h"

#include "base/log.h"
#include "guest.h"

#include <atomic>
#include <condition_variable>
#include <iterator>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <unordered_map>

namespace threads {

namespace {

constexpr uint32_t kLockCount = 0x10;
constexpr uint32_t kRecursionCount = 0x14;
constexpr uint32_t kOwningThread = 0x18;
constexpr uint32_t kPcrCurrentThread = 256;

struct HostSection {
  std::mutex mutex;
  std::condition_variable released;
  uint32_t owner = 0;  // the owner's kernel thread object; 0 when free
  int32_t depth = 0;
  int32_t lock_count = -1;  // as the guest field: -1 + depth + waiters
};

struct Sections {
  std::shared_mutex mutex;
  std::unordered_map<uint32_t, std::unique_ptr<HostSection>> by_address;
};

Sections& All() {
  static Sections sections;
  return sections;
}

// Bumped (under the table's lock, before the old section is freed) whenever
// RtlInitializeCriticalSection replaces a host section: a thread's cached
// section is used only while this is unchanged since it was found.
std::atomic<uint64_t> g_replaced{0};

// Each thread's last few sections by address (XAudio's API lock is taken
// on every API call, by the main and audio threads): found without the
// table's lock or a hash lookup. Sections are freed only when replaced, and
// a replacement bumps g_replaced, so a cached pointer whose generation
// still matches is the one the table holds.
struct CachedSection {
  uint32_t address = 0;
  uint64_t generation = 0;
  HostSection* section = nullptr;
};
constexpr uint32_t kCacheSlots = 8;
thread_local CachedSection t_cached[kCacheSlots];

// The host lock for the critical section at `address`, made on first use
// (sections the game set up without RtlInitializeCriticalSection too).
HostSection& FindInTable(uint32_t address) {
  Sections& all = All();
  {
    std::shared_lock lock(all.mutex);
    if (const auto it = all.by_address.find(address); it != all.by_address.end()) {
      return *it->second;
    }
  }
  std::unique_lock lock(all.mutex);
  auto& slot = all.by_address[address];
  if (!slot) {
    slot = std::make_unique<HostSection>();
  }
  return *slot;
}

HostSection& Find(uint32_t address) {
  // The generation read before the table: a section replaced after it only
  // makes the next lookup miss.
  const uint64_t generation = g_replaced.load(std::memory_order_acquire);
  CachedSection& cached = t_cached[(address >> 2) % kCacheSlots];
  if (cached.section != nullptr && cached.address == address &&
      cached.generation == generation) [[likely]] {
    return *cached.section;
  }
  HostSection& section = FindInTable(address);
  cached = {address, generation, &section};
  return section;
}

uint32_t CurrentThread(uint32_t pcr) {
  // The thread object kept per host thread with the r13 it was read from: a
  // PCR's +256 is written once, when its thread is made (threads.cpp's Make),
  // before the thread runs, and nothing writes it after (the game's code
  // never stores there), so the word read once is the word read each time.
  // 0 isn't kept (read again, and logged, each time).
  thread_local uint32_t t_pcr = 0;
  thread_local uint32_t t_thread = 0;
  if (pcr == t_pcr && t_thread != 0) [[likely]] {
    return t_thread;
  }
  const uint32_t thread = guest::LoadU32(pcr + kPcrCurrentThread);
  if (thread != 0) {
    t_pcr = pcr;
    t_thread = thread;
  }
  if (thread == 0) {
    // 0 would read as free: the PCR's address stands in (logged once).
    static bool logged = false;
    if (!logged) {
      logged = true;
      ITC_LOG_ERROR("threads: a critical section entered on a thread without a thread object "
                    "(r13 {:08X})",
                    pcr);
    }
    return pcr;
  }
  return thread;
}

// The guest fields from the host state (under the section's mutex).
void Publish(uint32_t address, const HostSection& section) {
  // The three words in one translation where the struct is plain memory
  // (the same bytes as the stores below).
  if (uint8_t* p = guest::PlainRange(address + kLockCount, 12)) [[likely]] {
    guest::StoreU32At(p, uint32_t(section.lock_count));
    guest::StoreU32At(p + (kRecursionCount - kLockCount), uint32_t(section.depth));
    guest::StoreU32At(p + (kOwningThread - kLockCount), section.owner);
    return;
  }
  guest::StoreU32(address + kLockCount, uint32_t(section.lock_count));
  guest::StoreU32(address + kRecursionCount, uint32_t(section.depth));
  guest::StoreU32(address + kOwningThread, section.owner);
}

// RtlInitializeCriticalSection(cs): the struct as the SDK sets it up (an
// auto-reset event's header, no spin count), and a fresh host lock.
lifted::Result InitializeCriticalSection(const lifted::Args& args) {
  ITC_NATIVE_RUNNING("import RtlInitializeCriticalSection");
  const uint32_t address = uint32_t(args.r[0]);
  guest::StoreU8(address + 0, 1);  // type: EventSynchronizationObject
  guest::StoreU8(address + 1, 0);  // absolute: the spin count / 256
  guest::StoreU32(address + 4, 0);  // signal state
  {
    Sections& all = All();
    std::unique_lock lock(all.mutex);
    auto made = std::make_unique<HostSection>();
    g_replaced.fetch_add(1, std::memory_order_acq_rel);
    all.by_address[address] = std::move(made);
  }
  HostSection& section = Find(address);
  std::lock_guard lock(section.mutex);
  Publish(address, section);
  return {0, 0.0};
}

}  // namespace

// RtlEnterCriticalSection(cs) on r13 `pcr`'s thread.
void EnterCriticalSectionAt(uint32_t address, uint32_t pcr) {
  ITC_NATIVE_RUNNING("import RtlEnterCriticalSection");
  const uint32_t self = CurrentThread(pcr);
  HostSection& section = Find(address);
  std::unique_lock lock(section.mutex);
  section.lock_count++;
  if (section.owner != self) {
    section.released.wait(lock, [&] { return section.owner == 0; });
    section.owner = self;
  }
  section.depth++;
  Publish(address, section);
}

// RtlLeaveCriticalSection(cs).
void LeaveCriticalSectionAt(uint32_t address) {
  ITC_NATIVE_RUNNING("import RtlLeaveCriticalSection");
  HostSection& section = Find(address);
  bool wake = false;
  {
    std::lock_guard lock(section.mutex);
    if (section.depth <= 0) {
      ITC_LOG_ERROR("threads: critical section {:08X} left while not entered", address);
      return;
    }
    section.lock_count--;
    if (--section.depth == 0) {
      section.owner = 0;
      wake = section.lock_count != -1;
    }
    Publish(address, section);
  }
  if (wake) {
    section.released.notify_one();
  }
}

namespace {

lifted::Result EnterCriticalSection(const lifted::Args& args) {
  EnterCriticalSectionAt(uint32_t(args.r[0]), uint32_t(args.r13));
  return {0, 0.0};
}

// RtlTryEnterCriticalSection(cs): 1 when entered, else 0.
lifted::Result TryEnterCriticalSection(const lifted::Args& args) {
  ITC_NATIVE_RUNNING("import RtlTryEnterCriticalSection");
  const uint32_t address = uint32_t(args.r[0]);
  const uint32_t self = CurrentThread(uint32_t(args.r13));
  HostSection& section = Find(address);
  std::lock_guard lock(section.mutex);
  if (section.owner != 0 && section.owner != self) {
    return {0, 0.0};
  }
  section.owner = self;
  section.lock_count++;
  section.depth++;
  Publish(address, section);
  return {1, 0.0};
}

lifted::Result LeaveCriticalSection(const lifted::Args& args) {
  LeaveCriticalSectionAt(uint32_t(args.r[0]));
  return {0, 0.0};
}

const imports::NativeImportEntry kEntries[] = {
    {__imp__RtlInitializeCriticalSection, InitializeCriticalSection},
    {__imp__RtlEnterCriticalSection, EnterCriticalSection},
    {__imp__RtlTryEnterCriticalSection, TryEnterCriticalSection},
    {__imp__RtlLeaveCriticalSection, LeaveCriticalSection},
};

const bool kRegistered = imports::RegisterNativeImports(kEntries, std::size(kEntries), Enabled);

}  // namespace

}  // namespace threads
