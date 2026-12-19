// The graphics library's reference count on its objects (shaders and other
// resources; the count is at +4): AddRef sub_822A6738 and Release
// sub_822A67B0. Both are a lwarx/stwcx loop, which the recompiler wraps in
// the process-wide global lock (mfmsr/mtmsrd become REX_ENTER/LEAVE_GLOBAL_
// LOCK, and the mfmsr locks it once more), taken twice per call: ~6% of the
// render thread, mostly SetVertexShader's AddRef and Release. The stwcx is
// already a compare-and-swap on the guest word, and no code changes the
// count under the global lock by a plain store (see "The shader reference
// count" in docs/archived_docs/native-renderer.md), so the same loop without the lock is
// still atomic with every other thread's.
//
// The behavior is otherwise the library's: AddRef returns the new count
// and, at 1, also AddRefs the object at +24 for type 4 objects with +0 bit
// 0x40000000; Release returns the new count, and at 0 releases +24 the same
// way, calls sub_822A6210 on the object (its destroy) and returns 0.
//
// SetVertexShader (sub_822A8808) AddRefs the new shader and Releases the
// one bound (device +12436), also when they're the same object. Then the
// pair changes nothing (the device's own reference keeps the count above 0
// throughout), so both are skipped; the rest of the call runs as before.
// How many calls bind the same shader is logged every 5 s. SetVertexShader
// is native since the B7 loop (src/graphics/device_shaders.cpp, which skips
// the pair itself); its adapter (src/hooks/device_shaders.cpp) marks the
// shader here only for the recompiled fallback.
//
// --refcount_global_lock=true runs the library's own functions instead
// (for the recompiled callers; native callers, src/graphics/, call
// refcount::AddRef, lock-free, either way).

#include "native/refcount.h"
#include "lifted/names.h"
#include "lifted/entries.h"
#include "lifted/originals.h"
#include "hooks/native_entry.h"

#include "guest.h"

#include "base/flags.h"
#include "base/log.h"

#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>
#include <unordered_set>
#include "lifted/sdk.h"

ITC_FLAG_BOOL(refcount_global_lock, false, "ITC",
              "Let the graphics library's AddRef and Release take the recompiler's "
              "global lock as before (they're lock-free otherwise)");

ITC_FLAG_BOOL(log_shader_ref_threads, false, "ITC",
              "Diagnostics: count AddRef and Release on vertex shaders the binding thread "
              "(SetVertexShader's, the render thread) has bound, made by other threads, "
              "logged with SetVertexShader's counts");

namespace {

constexpr uint32_t kCount = 4;

// --log_shader_ref_threads: the shaders the binding thread has bound, and
// the other threads' calls on them.
struct OtherThreads {
  std::mutex mutex;
  std::unordered_set<uint32_t> bound;
  std::atomic<std::thread::id> binder{};
  std::atomic<uint64_t> add_refs{0}, releases{0}, to_zero{0}, binder_to_zero{0};
};
OtherThreads& Others() {
  static OtherThreads others;
  return others;
}
thread_local std::unordered_set<uint32_t> t_bound_seen;

void NoteBound(uint32_t shader) {
  OtherThreads& o = Others();
  o.binder.store(std::this_thread::get_id(), std::memory_order_relaxed);
  if (shader && t_bound_seen.insert(shader).second) {
    std::lock_guard lock(o.mutex);
    o.bound.insert(shader);
  }
}

// A call on `object` from a thread other than the binder, on a shader it
// has bound: counted. `count` the count left (releases).
void NoteOther(uint32_t object, bool release, uint32_t count) {
  OtherThreads& o = Others();
  if (std::this_thread::get_id() == o.binder.load(std::memory_order_relaxed)) {
    if (release && count == 0) {
      o.binder_to_zero.fetch_add(1, std::memory_order_relaxed);
    }
    return;
  }
  {
    std::lock_guard lock(o.mutex);
    if (!o.bound.contains(object)) {
      return;
    }
  }
  (release ? o.releases : o.add_refs).fetch_add(1, std::memory_order_relaxed);
  if (release && count == 0) {
    o.to_zero.fetch_add(1, std::memory_order_relaxed);
  }
}
constexpr uint32_t kChild = 24;

// The object whose AddRef and Release SetVertexShader makes no-ops.
thread_local uint32_t g_unchanged_shader = 0;

// Counted per thread without atomics: a locked instruction costs a few
// hundred cycles on the render thread (it waits for the thread's stores).
thread_local uint64_t g_set_calls = 0, g_set_same = 0;
thread_local std::chrono::steady_clock::time_point g_last_log;

// Adds `delta` to the big-endian count at `address`; returns the new count.
uint32_t AddToCount(uint32_t address, int32_t delta) {
  uint32_t* word = reinterpret_cast<uint32_t*>(guest::Pointer(address));
  uint32_t old_raw = __atomic_load_n(word, __ATOMIC_RELAXED);
  uint32_t value;
  do {
    value = __builtin_bswap32(old_raw) + delta;
  } while (!__atomic_compare_exchange_n(word, &old_raw, __builtin_bswap32(value), false,
                                        __ATOMIC_SEQ_CST, __ATOMIC_RELAXED));
  return value;
}

// Type 4 with +0 bit 0x40000000: the object holds a reference on +24.
bool HoldsChild(uint32_t object) {
  uint32_t common = guest::LoadU32(object);
  return (common & 0xF) == 4 && (common & 0x40000000);
}

}  // namespace

namespace refcount {

uint32_t AddRef(uint32_t object) {
  ITC_NATIVE_RUNNING("sub_822A6738 Resource::AddRef");
  if (object == g_unchanged_shader) {
    return guest::LoadU32(object + kCount);  // unused by the caller
  }
  uint32_t count = AddToCount(object + kCount, 1);
  if (ITC_FLAG(log_shader_ref_threads)) [[unlikely]] {
    NoteOther(object, false, count);
  }
  if (count == 1 && HoldsChild(object)) {
    AddRef(guest::LoadU32(object + kChild));
  }
  return count;
}

std::optional<uint32_t> TryRelease(uint32_t object) {
  if (ITC_FLAG(refcount_global_lock)) {
    return std::nullopt;
  }
  if (object == g_unchanged_shader) {
    return guest::LoadU32(object + kCount);  // as the entry: unused by the caller
  }
  // AddToCount's compare-and-swap, refused where it would reach 0.
  uint32_t* word = reinterpret_cast<uint32_t*>(guest::Pointer(object + kCount));
  uint32_t old_raw = __atomic_load_n(word, __ATOMIC_RELAXED);
  uint32_t value;
  do {
    value = __builtin_bswap32(old_raw) - 1;
    if (value == 0) {
      return std::nullopt;
    }
  } while (!__atomic_compare_exchange_n(word, &old_raw, __builtin_bswap32(value), false,
                                        __ATOMIC_SEQ_CST, __ATOMIC_RELAXED));
  if (ITC_FLAG(log_shader_ref_threads)) [[unlikely]] {
    NoteOther(object, true, value);
  }
  return value;
}

void SetUnchangedShader(uint32_t object) { g_unchanged_shader = object; }

void NoteSetVertexShader(bool same, uint32_t shader) {
  if (ITC_FLAG(log_shader_ref_threads)) [[unlikely]] {
    NoteBound(shader);
  }
  g_set_calls++;
  g_set_same += same;
  if (g_set_calls % 65536 == 0) {
    auto now = std::chrono::steady_clock::now();
    if (now - g_last_log >= std::chrono::seconds(5)) {
      g_last_log = now;
      ITC_LOG_INFO("refcount: SetVertexShader: {} calls on this thread, {} binding the shader "
                   "already bound (AddRef and Release skipped)",
                   g_set_calls, g_set_same);
      if (ITC_FLAG(log_shader_ref_threads)) {
        OtherThreads& o = Others();
        size_t bound;
        uint64_t counts = 0;
        {
          std::lock_guard lock(o.mutex);
          bound = o.bound.size();
          for (const uint32_t shader : o.bound) {
            counts += guest::LoadU32(shader + kCount);
          }
        }
        ITC_LOG_INFO("refcount: of {} vertex shaders bound (their counts summed {}), other "
                     "threads' AddRefs {}, Releases {} ({} to 0); the binding thread's "
                     "Releases to 0 {}",
                     bound, counts, o.add_refs.load(), o.releases.load(), o.to_zero.load(),
                     o.binder_to_zero.load());
      }
    }
  }
}

}  // namespace refcount

ITC_NATIVE_ENTRY_ALWAYS(822A6738) {
  
  if (ITC_FLAG(refcount_global_lock)) {
    lifted::original::c822A6738(ctx);
    return;
  }
  ctx.r3.u64 = refcount::AddRef(ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(822A67B0) {
  
  if (ITC_FLAG(refcount_global_lock)) {
    lifted::original::c822A67B0(ctx);
    return;
  }
  uint32_t object = ctx.r3.u32;
  if (object == g_unchanged_shader) {
    ctx.r3.u64 = guest::LoadU32(object + kCount);  // unused by the caller
    return;
  }
  uint32_t count = AddToCount(object + kCount, -1);
  if (ITC_FLAG(log_shader_ref_threads)) [[unlikely]] {
    NoteOther(object, true, count);
  }
  if (count != 0) {
    ctx.r3.u64 = count;
    return;
  }
  if (HoldsChild(object)) {
    ctx.r3.u64 = guest::LoadU32(object + kChild);
    ctx.lr = 0x822A6810;
    lifted::Enter(ctx, game::Resource::Release);
  }
  ctx.r3.u64 = object;
  ctx.lr = 0x822A6818;
  lifted::Enter(ctx, game::Resource::Destroy);
  ctx.r3.u64 = 0;
}
