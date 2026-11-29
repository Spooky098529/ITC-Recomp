#include "memory/handles.h"

#include "base/log.h"
#include "memory/host_copy.h"
#include "guest.h"

#include <algorithm>
#include <atomic>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <format>
#include <map>
#include <vector>


namespace memory {
namespace {

constexpr uint32_t kGranules = (kHandlesEnd - kHandlesStart) / kHandleGranule;

// A granule's entry: the object whose handle span covers it.
struct Entry {
  void* object = nullptr;
  uint32_t start = 0;  // the object's handle
  uint32_t size = 0;
  const char* type = nullptr;
  const Layout* layout = nullptr;
  uint32_t element = 0;  // an array's element size; 0 for one object
};

Entry* g_entries = nullptr;            // kGranules, allocated once
const Layout kBlobLayout = {nullptr, 0};
std::mutex g_mutex;
uint32_t g_next = 0;                   // the first granule never handed out
// Freed spans below g_next, by first granule (first granule -> count),
// never two adjacent: a new handle takes the first one big enough (the rest
// stays free), and a freed span merges with its free neighbors (with
// g_next when it ends there). Exact-size reuse alone ran the range out
// (2026-11-28): the streamed files' many sizes left it nearly all free in
// thousands of spans.
std::map<uint32_t, uint32_t> g_free;

uint32_t Granule(uint32_t handle) { return (handle - kHandlesStart) / kHandleGranule; }

// What holds the range (logged when it's full, g_mutex held): the live
// objects by type (count, granules), and the freed spans waiting for an
// allocation of exactly their size.
void LogUseLocked(bool full) {
  struct Use {
    uint64_t count = 0, granules = 0;
  };
  std::vector<std::pair<const char*, Use>> uses;
  uint64_t live = 0;
  for (uint32_t g = 0; g < g_next; g++) {
    const Entry& e = g_entries[g];
    if (!e.object || e.start != kHandlesStart + g * kHandleGranule) {
      continue;
    }
    const uint64_t n = std::max<uint32_t>(1, (e.size + kHandleGranule - 1) / kHandleGranule);
    live += n;
    const char* type = e.type ? e.type : "?";
    auto it = std::find_if(uses.begin(), uses.end(), [&](const auto& u) {
      return u.first == type || std::strcmp(u.first, type) == 0;
    });
    if (it == uses.end()) {
      uses.push_back({type, {}});
      it = uses.end() - 1;
    }
    it->second.count++;
    it->second.granules += n;
  }
  uint64_t freed = 0, largest = 0;
  for (const auto& [first, count] : g_free) {
    freed += count;
    largest = std::max<uint64_t>(largest, count);
  }
  const auto line = std::format("handles: {} granules handed out, {} live, {} in {} freed spans "
                                "(largest {})",
                                g_next, live, freed, g_free.size(), largest);
  if (full) {
    ITC_LOG_ERROR("{}", line);
  } else {
    ITC_LOG_INFO("{}", line);
  }
  std::sort(uses.begin(), uses.end(),
            [](const auto& a, const auto& b) { return a.second.granules > b.second.granules; });
  for (size_t i = 0; i < uses.size() && i < 20; i++) {
    const auto line = std::format("handles:   {}: {} live, {} granules", uses[i].first,
                                  uses[i].second.count, uses[i].second.granules);
    if (full) {
      ITC_LOG_ERROR("{}", line);
    } else {
      ITC_LOG_INFO("{}", line);
    }
  }
}

}  // namespace

bool SetUpHandles() {
  g_entries = new Entry[kGranules]();
  g_blob_spans = new BlobSpan[kGranules]();
  ITC_LOG_INFO("handles: {:#x} to {:#x}", kHandlesStart, kHandlesEnd);
  return true;
}

uint32_t MakeHandle(void* object, uint32_t size, const char* type, const Layout* layout,
                    uint32_t element) {
  const uint32_t count = std::max<uint32_t>(1, (size + kHandleGranule - 1) / kHandleGranule);
  std::lock_guard lock(g_mutex);
  uint32_t first = UINT32_MAX;
  for (auto it = g_free.begin(); it != g_free.end(); ++it) {
    if (it->second >= count) {
      first = it->first;
      const uint32_t left = it->second - count;
      g_free.erase(it);
      if (left != 0) {
        g_free.emplace(first + count, left);
      }
      break;
    }
  }
  if (first == UINT32_MAX) {
    if (g_next + count > kGranules) {
      ITC_LOG_ERROR("handles: the range is full ({} for a {})", size, type);
      LogUseLocked(true);
      std::abort();
    }
    first = g_next;
    g_next += count;
    // Each eighth of the range newly handed out (again when the end moved
    // back and came past it again): it grows only when no freed span is big
    // enough.
    if (g_next * 8 / kGranules != first * 8 / kGranules) {
      ITC_LOG_INFO("handles: {}/8 of the range handed out", g_next * 8 / kGranules);
      LogUseLocked(false);
    }
  }
  const uint32_t handle = kHandlesStart + first * kHandleGranule;
  for (uint32_t i = 0; i < count; i++) {
    g_entries[first + i] = {object, handle, size, type, layout, element};
    g_blob_spans[first + i] =
        layout == &kBlobLayout ? BlobSpan{static_cast<uint8_t*>(object), handle, size} : BlobSpan{};
  }
  return handle;
}

void ReleaseHandle(uint32_t handle) {
  if (handle == 0) {
    return;
  }
  std::lock_guard lock(g_mutex);
  if (!IsHandle(handle) || g_entries[Granule(handle)].start != handle) {
    ITC_LOG_ERROR("handles: release of {:08X}, not a live handle", handle);
    return;
  }
  const Entry e = g_entries[Granule(handle)];
  const uint32_t first = Granule(handle);
  const uint32_t count = std::max<uint32_t>(1, (e.size + kHandleGranule - 1) / kHandleGranule);
  for (uint32_t i = 0; i < count; i++) {
    g_entries[first + i] = {};
    g_blob_spans[first + i] = {};
  }
  uint32_t start = first, size = count;
  // Merge with the free span before it and the one after it.
  auto next = g_free.lower_bound(start);
  if (next != g_free.begin()) {
    auto before = std::prev(next);
    if (before->first + before->second == start) {
      start = before->first;
      size += before->second;
      g_free.erase(before);
    }
  }
  if (next != g_free.end() && next->first == first + count) {
    size += next->second;
    g_free.erase(next);
  }
  if (start + size == g_next) {
    g_next = start;  // the end of what's handed out moves back
  } else {
    g_free.emplace(start, size);
  }
}

bool FreeHandle(uint32_t handle) {
  void* object = nullptr;
  {
    std::lock_guard lock(g_mutex);
    if (!IsHandle(handle) || !g_entries || !g_entries[Granule(handle)].object ||
        g_entries[Granule(handle)].start != handle) {
      ITC_LOG_ERROR("handles: a free of {:08X}, not a live handle's start", handle);
      return false;
    }
    object = g_entries[Granule(handle)].object;
  }
  ReleaseHandle(handle);
  // The schema's host structs are plain data made with `new T()`.
  ::operator delete(object);
  return true;
}

bool DescribeHandle(uint32_t value, HandleInfo* info) {
  if (!IsHandle(value) || !g_entries) {
    return false;
  }
  const Entry& e = g_entries[Granule(value)];
  if (!e.object || value - e.start >= std::max<uint32_t>(e.size, 1)) {
    return false;
  }
  *info = {e.object, value - e.start, e.size, e.type, e.layout,
           e.element ? e.element : std::max<uint32_t>(e.size, 1)};
  return true;
}

bool IsBlobLayout(const Layout* layout) { return layout == &kBlobLayout; }

uint32_t NewBlob(uint32_t size, const char* type) {
  // Whole 4 KB pages, as VirtualAlloc gives them: the game reads past what it
  // asked for in places (a menu's flags read by index past its count), which
  // the page's slack covered on the 360. A handle's span is pages anyway.
  const uint32_t rounded = std::max<uint32_t>(1, (size + kHandleGranule - 1) / kHandleGranule) *
                           kHandleGranule;
  void* bytes = ::operator new(rounded);
  std::memset(bytes, 0, rounded);
  return MakeHandle(bytes, rounded, type, &kBlobLayout);
}

uint8_t* BlobPointer(uint32_t value, uint32_t* left) {
  if (!IsHandle(value) || !g_entries) {
    return nullptr;
  }
  const Entry& e = g_entries[Granule(value)];
  const uint32_t offset = value - e.start;
  if (!e.object || e.layout != &kBlobLayout || offset > e.size) {
    return nullptr;
  }
  if (left) {
    *left = e.size - offset;
  }
  return static_cast<uint8_t*>(e.object) + offset;
}

void* HandleOwn(uint32_t value, const Layout* layout) {
  if (!IsHandle(value) || !g_entries) {
    return nullptr;
  }
  const Entry& e = g_entries[Granule(value)];
  const uint32_t offset = value - e.start;
  if (!e.object || e.layout != layout || offset >= std::max<uint32_t>(e.size, 1)) {
    return nullptr;
  }
  if (offset % (e.element ? e.element : std::max<uint32_t>(e.size, 1)) != 0) {
    return nullptr;
  }
  return static_cast<uint8_t*>(e.object) + offset;
}

void* HandleObject(uint32_t handle) {
  if (handle == 0) {
    return nullptr;
  }
  if (IsHandle(handle) && g_entries) {
    // A value inside the object's span names the member there: host
    // structs keep the guest offsets (tools/schema_gen.py), so an embedded
    // object's or an interface's address is the owner's handle + offset.
    const Entry& e = g_entries[Granule(handle)];
    if (e.object && handle - e.start < std::max<uint32_t>(e.size, 1)) {
      return static_cast<uint8_t*>(e.object) + (handle - e.start);
    }
  }
  static std::atomic<bool> logged{false};
  if (!logged.exchange(true)) {
    ITC_LOG_ERROR("handles: {:08X} isn't a live handle (a guest address where a host object "
                  "was expected?)",
                  handle);
  }
  return nullptr;
}

}  // namespace memory
