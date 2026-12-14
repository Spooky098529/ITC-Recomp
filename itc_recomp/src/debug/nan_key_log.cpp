#include "debug/nan_key_log.h"

#include <atomic>
#include <cstdint>
#include <string>

#include "base/log.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>
#include <execinfo.h>
#endif

namespace debug {

namespace {

std::atomic<uint64_t> g_count{0};
constexpr uint64_t kLogged = 8;

uintptr_t ExecutableBase() {
#if defined(_WIN32)
  return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
#else
  Dl_info info{};
  if (dladdr(reinterpret_cast<void*>(&ExecutableBase), &info) && info.dli_fbase) {
    return reinterpret_cast<uintptr_t>(info.dli_fbase);
  }
  return 0;
#endif
}

}  // namespace

void NanKeyAdded(uint32_t list, uint32_t chunk, uint32_t bucket, uint32_t key_bits) {
  const uint64_t n = g_count.fetch_add(1, std::memory_order_relaxed) + 1;
  if (n > kLogged) {
    if ((n & (n - 1)) == 0) {  // 16, 32, 64...
      ITC_LOG_WARN("render queue: {} NaN sort keys added so far", n);
    }
    return;
  }
  void* frames[32];
#if defined(_WIN32)
  const int count = RtlCaptureStackBackTrace(1, 32, frames, nullptr);
#else
  const int count = backtrace(frames, 32);
#endif
  const uintptr_t base = ExecutableBase();
  std::string stack;
  for (int i = 0; i < count; i++) {
    const uintptr_t a = reinterpret_cast<uintptr_t>(frames[i]);
    stack += std::format(" {:X}", a >= base && base ? a - base : a);
  }
  ITC_LOG_WARN("render queue: NaN sort key {:08X} added (list {:08X}, chunk {:08X}, bucket "
                  "{}); the replay will loop for good on it. Our stack (offsets from the "
                  "executable's base {:X}):{}",
                  key_bits, list, chunk, bucket, base, stack);
}

}  // namespace debug
