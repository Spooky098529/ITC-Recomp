// See model_pages.h.

#include "model_pages.h"

#include <mutex>
#include <unordered_set>
#include <vector>

#include "base/int_hash.h"
#include "base/log.h"
#include "base/os_memory.h"
#include "memory/heap.h"
#include "models/memory_blocks.h"
#include "schema/models.h"
#include "state.h"

namespace native {

namespace {

// The GPU's address of the CPU's (as the graphics library's Physical).
uint32_t GpuAddress(uint32_t address) {
  return ((((address >> 20) & 0xFFF) + 512) & 0x1000) + (address & 0x1FFFFFFF);
}

// The blocks' events, in order (a block given, or freed), for the render
// thread's next frame start.
struct Event {
  bool freed = false;
  // The data's physical allocation (the CPU's address: the memory block's
  // header page, then the data) and the data's size.
  uint32_t block = 0, data_size = 0;
};
std::mutex g_mutex;
std::vector<Event> g_events;
// The blocks given and not freed since: only their frees are queued.
std::unordered_set<uint32_t, base::IntHash> g_given;
std::once_flag g_listening;
uint64_t g_given_back_bytes = 0;  // render thread

void OnPhysicalFreed(uint32_t address, uint32_t size) {
  std::lock_guard lock(g_mutex);
  if (g_given.erase(address)) {
    g_events.push_back({true, address, size});
  }
}

}  // namespace

void ModelPages_GiveBackModel(uint32_t model) {
  const uint32_t data = schema::Model(model).vertex_data();
  if (!data) {
    return;
  }
  ModelPages_GiveBack(data);
}

void ModelPages_GiveBack(uint32_t data) {
  std::call_once(g_listening, [] { memory::AddPhysicalFreeListener(&OnPhysicalFreed); });
  // The memory block's header page is in front of its data (models'
  // memory_blocks.h).
  const uint32_t block = data - models::kBlockHeaderBytes;
  const uint32_t allocated = memory::PhysicalSize(block);
  if (allocated <= models::kBlockHeaderBytes) {
    return;
  }
  std::lock_guard lock(g_mutex);
  g_given.insert(block);
  g_events.push_back({false, block, allocated - models::kBlockHeaderBytes});
}

void ModelPages_BeginFrame() {
  std::vector<Event> events;
  {
    std::lock_guard lock(g_mutex);
    events.swap(g_events);
  }
  for (const Event& e : events) {
    if (e.freed) {
      continue;
    }
    // The data's whole pages back to the system (not the block's header
    // page).
    const uint32_t data = GpuAddress(e.block + models::kBlockHeaderBytes);
    uint8_t* host = PhysicalHostAddress(data);
    const uintptr_t first = (reinterpret_cast<uintptr_t>(host) + 0xFFF) & ~uintptr_t(0xFFF);
    const uintptr_t end = (reinterpret_cast<uintptr_t>(host) + e.data_size) & ~uintptr_t(0xFFF);
    if (end > first) {
      base::DropPages(reinterpret_cast<void*>(first), end - first);
      const uint64_t before = g_given_back_bytes;
      g_given_back_bytes += end - first;
      if (before / (64u << 20) != g_given_back_bytes / (64u << 20)) {
        ITC_LOG_INFO("native renderer: {:.1f} MB of models' data given back so far",
                     g_given_back_bytes / 1048576.0);
      }
    }
  }
}

}  // namespace native
