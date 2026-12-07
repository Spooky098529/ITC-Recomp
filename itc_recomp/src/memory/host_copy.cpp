#include "memory/host_copy.h"

#include "base/flags.h"
#include "base/log.h"
#include "guest.h"
#include "memory/handles.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <chrono>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace memory {
namespace {

// The handle's object, the offset of `address` into it, and its layout;
// a range past the object's end stops the program (a copy over the end of
// a host object would write past its allocation).
struct Span {
  uint8_t* bytes;  // at `address`
  uint32_t offset;
  const Layout* layout;
  const char* type;
  uint32_t element;  // the layout repeats every `element` bytes (an array)
};

Span SpanOf(uint32_t address, uint32_t size) {
  HandleInfo info;
  if (!DescribeHandle(address, &info)) {
    ITC_LOG_ERROR("host copy: {:08X} is in the handles' range but no live object's", address);
    std::abort();
  }
  if (uint64_t(info.offset) + size > info.size) {
    ITC_LOG_ERROR("host copy: {} bytes at +{} of a {} ({} bytes): past its end", size,
                  info.offset, info.type, info.size);
    std::abort();
  }
  return {static_cast<uint8_t*>(info.object) + info.offset, info.offset, info.layout, info.type,
          info.element};
}

// The first field of `layout` (sorted by offset, at most 8 bytes wide) that
// may reach `offset` or past it: the search's start, so big layouts (a
// track's zones, 18,555 fields) aren't scanned from the start.
uint32_t FirstFrom(const Layout& layout, uint32_t offset) {
  const uint32_t from = offset >= 8 ? offset - 8 : 0;
  const LayoutField* f = std::lower_bound(
      layout.fields, layout.fields + layout.count, from,
      [](const LayoutField& a, uint32_t o) { return a.offset < o; });
  return uint32_t(f - layout.fields);
}

void Swap(uint8_t* p, uint32_t width) {
  for (uint32_t i = 0; i < width / 2; i++) {
    std::swap(p[i], p[width - 1 - i]);
  }
}

// Swaps, in `bytes` (a copy of the host object's range from `offset`, `size`
// bytes), each scalar field of `layout` the range covers: guest order to
// host order or back (the same operation).
void SwapFieldsOne(uint8_t* bytes, const Layout* layout, uint32_t offset, uint32_t size,
                   const char* type) {
  if (!layout) {
    return;
  }
  const uint64_t end = uint64_t(offset) + size;
  for (uint32_t i = FirstFrom(*layout, offset); i < layout->count; i++) {
    const LayoutField& f = layout->fields[i];
    if (f.offset >= end) {
      break;
    }
    if (f.offset + f.width <= offset) {
      continue;
    }
    if (f.offset < offset || f.offset + f.width > end) {
      static bool logged = false;
      if (!logged) {
        logged = true;
        ITC_LOG_ERROR("host copy: a copy of +{} ({} bytes) cuts a {}'s field at +{} ({} bytes): "
                      "its bytes come out in the other order",
                      offset, size, type, f.offset, f.width);
      }
      continue;
    }
    Swap(bytes + (f.offset - offset), f.width);
  }
}

// The same over an array's elements (`element` bytes each, one layout
// repeated): each element's part of the range swapped with its offsets.
void SwapFields(uint8_t* bytes, const Layout* layout, uint32_t offset, uint32_t size,
                const char* type, uint32_t element) {
  if (!layout || !element) {
    return;
  }
  uint32_t done = 0;
  while (done < size) {
    const uint32_t at = offset + done;
    const uint32_t inside = at % element;
    const uint32_t n = std::min(size - done, element - inside);
    SwapFieldsOne(bytes + done, layout, inside, n, type);
    done += n;
  }
}

// The window an overlay touches, widened to the whole members it cuts.
void OverlayWindow(const Layout& layout, uint32_t offset, uint32_t width, uint32_t* lo,
                   uint32_t* hi) {
  *lo = offset;
  *hi = offset + width;
  for (uint32_t i = FirstFrom(layout, offset); i < layout.count; i++) {
    const LayoutField& f = layout.fields[i];
    if (f.offset >= *hi) {
      break;
    }
    if (*lo < f.offset + f.width) {
      *lo = std::min(*lo, f.offset);
      *hi = std::max(*hi, f.offset + f.width);
    }
  }
}

// The field an access is exactly (its offset and width, no neighbor
// overlapping it), or none. Its bytes in the host's order are its value, so
// reading or writing it is a host load or store of that width, without the
// overlay's copy and swaps (twice for a store): a fifth of an Athlon II's
// main thread (itc-compat, 2026-11-29), first only there, in every build
// since.
// Per layout, built once: each byte's class. 0: in no scalar field (bytes
// kept in the guest's order: a bytes field, padding); 1 to 8: the first byte
// of a field of that width no other field overlaps (its value in the host's
// order); kInside: a later byte of such a field; kMixed: a byte of
// overlapping fields or of one wider than 8. A binary search over a big
// type's layout on every access cost as much as the overlay it saved
// (SceneModel's matrix, read float by float).
constexpr uint8_t kInside = 0x80, kMixed = 0xFF;
struct ExactTable {
  const Layout* layout = nullptr;  // whose table it is (TableFor's slots)
  std::vector<uint8_t> classes;
  // A byte's class (0 past the last field).
  uint8_t At(uint32_t offset) const {
    return offset < classes.size() ? classes[offset] : 0;
  }
  // Whether [offset, offset + width) is all guest-order bytes.
  bool Plain(uint32_t offset, uint32_t width) const {
    for (uint32_t i = 0; i < width; i++) {
      if (At(offset + i) != 0) {
        return false;
      }
    }
    return true;
  }
};
const ExactTable& BuildExactTable(const Layout& layout) {
  static std::mutex mutex;
  static std::unordered_map<const Layout*, std::unique_ptr<ExactTable>> tables;
  std::lock_guard lock(mutex);
  std::unique_ptr<ExactTable>& table = tables[&layout];
  if (!table) {
    table = std::make_unique<ExactTable>();
    table->layout = &layout;
    uint32_t end = 0;
    for (uint32_t i = 0; i < layout.count; i++) {
      end = std::max(end, layout.fields[i].offset + layout.fields[i].width);
    }
    std::vector<uint8_t> covers(end, 0);  // how many fields cover each byte
    for (uint32_t i = 0; i < layout.count; i++) {
      const LayoutField& f = layout.fields[i];
      for (uint32_t b = 0; b < f.width; b++) {
        covers[f.offset + b] = uint8_t(std::min(covers[f.offset + b] + 1, 2));
      }
    }
    table->classes.assign(end, 0);
    for (uint32_t i = 0; i < layout.count; i++) {
      const LayoutField& f = layout.fields[i];
      bool alone = f.width <= 8;
      for (uint32_t b = 0; b < f.width && alone; b++) {
        alone = covers[f.offset + b] == 1;
      }
      for (uint32_t b = 0; b < f.width; b++) {
        table->classes[f.offset + b] = !alone ? kMixed : b == 0 ? uint8_t(f.width) : kInside;
      }
    }
  }
  return *table;
}
const ExactTable& TableFor(const Layout& layout) {
  // A few hundred layouts, remembered without the lock in a table shared by
  // the threads (by the layout's address; a slot keeps its last layout's
  // table, which names its layout). A thread_local cache cost several
  // dependent loads a call on Windows (itc-compat.exe, 2026-11-30).
  constexpr uint32_t kSlots = 4096;
  static std::atomic<const ExactTable*> slots[kSlots];
  const uintptr_t key = reinterpret_cast<uintptr_t>(&layout);
  std::atomic<const ExactTable*>& slot = slots[(key >> 3 ^ key >> 15) & (kSlots - 1)];
  const ExactTable* t = slot.load(std::memory_order_acquire);
  if (!t || t->layout != &layout) [[unlikely]] {
    t = &BuildExactTable(layout);
    slot.store(t, std::memory_order_release);
  }
  return *t;
}
bool ExactField(const Layout& layout, uint32_t offset, uint32_t width) {
  return TableFor(layout).At(offset) == width;
}

// A field's bytes as they lie (the host's order, little-endian) or in the
// guest's (big-endian), `width` bytes at `p`. The widths accesses use (1, 2,
// 4, 8) as constant-size loads and stores: a copy of a runtime width went out
// of line to libc's memcpy on every overlay access (~1% of the main thread,
// 2026-12-06); other widths as before.
inline uint64_t LoadHostOrder(const uint8_t* p, uint32_t width) {
  switch (width) {
    case 1:
      return *p;
    case 2: {
      uint16_t v;
      std::memcpy(&v, p, 2);
      return v;
    }
    case 4: {
      uint32_t v;
      std::memcpy(&v, p, 4);
      return v;
    }
    case 8: {
      uint64_t v;
      std::memcpy(&v, p, 8);
      return v;
    }
    default: {
      uint64_t v = 0;
      std::memcpy(&v, p, width);
      return v;
    }
  }
}
inline uint64_t LoadGuestOrder(const uint8_t* p, uint32_t width) {
  switch (width) {
    case 1:
      return *p;
    case 2: {
      uint16_t v;
      std::memcpy(&v, p, 2);
      return __builtin_bswap16(v);
    }
    case 4: {
      uint32_t v;
      std::memcpy(&v, p, 4);
      return __builtin_bswap32(v);
    }
    case 8: {
      uint64_t v;
      std::memcpy(&v, p, 8);
      return __builtin_bswap64(v);
    }
    default: {
      uint64_t v = 0;
      for (uint32_t i = 0; i < width; i++) {
        v = v << 8 | p[i];
      }
      return v;
    }
  }
}
inline void StoreHostOrder(uint8_t* p, uint32_t width, uint64_t value) {
  switch (width) {
    case 1:
      *p = uint8_t(value);
      return;
    case 2: {
      const uint16_t v = uint16_t(value);
      std::memcpy(p, &v, 2);
      return;
    }
    case 4: {
      const uint32_t v = uint32_t(value);
      std::memcpy(p, &v, 4);
      return;
    }
    case 8:
      std::memcpy(p, &value, 8);
      return;
    default:
      std::memcpy(p, &value, width);
      return;
  }
}
inline void StoreGuestOrder(uint8_t* p, uint32_t width, uint64_t value) {
  switch (width) {
    case 1:
      *p = uint8_t(value);
      return;
    case 2: {
      const uint16_t v = __builtin_bswap16(uint16_t(value));
      std::memcpy(p, &v, 2);
      return;
    }
    case 4: {
      const uint32_t v = __builtin_bswap32(uint32_t(value));
      std::memcpy(p, &v, 4);
      return;
    }
    case 8: {
      const uint64_t v = __builtin_bswap64(value);
      std::memcpy(p, &v, 8);
      return;
    }
    default:
      for (uint32_t i = 0; i < width; i++) {
        p[width - 1 - i] = uint8_t(value >> (8 * i));
      }
      return;
  }
}

}  // namespace

// Where the guest's byte at `p` is in a host object: a byte in no field is
// itself (the guest's order); a byte of a field no other field overlaps (8
// bytes or narrower) is its field's mirror (the field in the host's order:
// Swap's reversal, as SwapFieldsOne makes the guest's bytes); false for a
// byte of overlapping fields (the overlay's own way).
inline bool GuestByteAt(const ExactTable& t, uint32_t p, uint32_t* at) {
  uint8_t c = t.At(p);
  if (c == 0) {
    *at = p;
    return true;
  }
  uint32_t start = p;
  while (c == kInside) {
    c = t.At(--start);
  }
  if (c == kMixed) {
    return false;
  }
  *at = start + (c - 1) - (p - start);
  return true;
}

// The guest's bytes of [offset, offset + width) as positions in the host
// object, when every byte is in no field or in a field alone: the overlay's
// window copied, swapped and read (or written and swapped back) without the
// copy (2026-12-07: all of an attract race's overlay accesses, ~7% of the
// loads through here, are of this kind: part of a field, or across fields).
inline bool GuestBytes(const ExactTable& t, uint32_t offset, uint32_t width, uint32_t* at) {
  for (uint32_t i = 0; i < width; i++) {
    if (!GuestByteAt(t, offset + i, &at[i])) {
      return false;
    }
  }
  return true;
}

uint64_t LoadOverlay(const uint8_t* object, const Layout& layout, uint32_t offset, uint32_t width) {
  if (width <= 8) {
    const ExactTable& t = TableFor(layout);
    if (t.At(offset) == width) {
      return LoadHostOrder(object + offset, width);
    }
    if (t.Plain(offset, width)) {  // the guest's order: big-endian
      return LoadGuestOrder(object + offset, width);
    }
    uint32_t at[8];
    if (GuestBytes(t, offset, width, at)) {
      uint64_t v = 0;
      for (uint32_t i = 0; i < width; i++) {
        v = v << 8 | object[at[i]];
      }
      return v;
    }
  }
  uint32_t lo, hi;
  OverlayWindow(layout, offset, width, &lo, &hi);
  uint8_t scratch[64];
  if (hi - lo > sizeof(scratch)) {
    std::abort();
  }
  std::memcpy(scratch, object + lo, hi - lo);
  SwapFieldsOne(scratch, &layout, lo, hi - lo, "overlay");
  uint64_t v = 0;
  for (uint32_t i = 0; i < width; i++) {
    v = v << 8 | scratch[offset - lo + i];
  }
  return v;
}

void StoreOverlay(uint8_t* object, const Layout& layout, uint32_t offset, uint32_t width,
                  uint64_t value) {
  if (width <= 8) {
    const ExactTable& t = TableFor(layout);
    if (t.At(offset) == width) {
      StoreHostOrder(object + offset, width, value);
      return;
    }
    if (t.Plain(offset, width)) {
      StoreGuestOrder(object + offset, width, value);
      return;
    }
    uint32_t at[8];
    if (GuestBytes(t, offset, width, at)) {
      for (uint32_t i = 0; i < width; i++) {
        object[at[i]] = uint8_t(value >> (8 * (width - 1 - i)));
      }
      return;
    }
  }
  uint32_t lo, hi;
  OverlayWindow(layout, offset, width, &lo, &hi);
  uint8_t scratch[64];
  if (hi - lo > sizeof(scratch)) {
    std::abort();
  }
  std::memcpy(scratch, object + lo, hi - lo);
  SwapFieldsOne(scratch, &layout, lo, hi - lo, "overlay");
  for (uint32_t i = 0; i < width; i++) {
    scratch[offset - lo + width - 1 - i] = uint8_t(value >> (8 * i));
  }
  SwapFieldsOne(scratch, &layout, lo, hi - lo, "overlay");
  std::memcpy(object + lo, scratch, hi - lo);
}

namespace {
// Raw accesses logged once per (type, offset): a lock-free table of the
// sites seen (a hash of both, never 0), checked without a lock on every
// access; full after kRawSites sites, then nothing more is logged.
constexpr uint32_t kRawSites = 4096;
constexpr uint32_t kRawSlots = 16384;
std::atomic<uint64_t> g_raw_seen[kRawSlots];
std::atomic<uint32_t> g_raw_count{0};

void NoteRaw(const HandleInfo& info, uint32_t width) {
  if (g_raw_count.load(std::memory_order_relaxed) >= kRawSites) {
    return;
  }
  uint64_t key = (reinterpret_cast<uintptr_t>(info.type) * 0x9E3779B97F4A7C15ull) ^
                 (uint64_t(info.offset) * 0xC2B2AE3D27D4EB4Full);
  key |= 1;
  for (uint32_t i = 0; i < kRawSlots; i++) {
    std::atomic<uint64_t>& slot = g_raw_seen[(key + i) % kRawSlots];
    uint64_t seen = slot.load(std::memory_order_relaxed);
    if (seen == key) {
      return;
    }
    if (seen == 0) {
      if (!slot.compare_exchange_strong(seen, key) && seen == key) {
        return;  // another thread logged it
      } else if (seen != 0 && seen != key) {
        continue;  // taken by another site meanwhile
      }
      g_raw_count.fetch_add(1, std::memory_order_relaxed);
      ITC_LOG_WARN("handles: a raw {}-byte access at +{} of a {} (code in guest shape)", width,
                   info.offset, info.type);
      return;
    }
  }
}

// --log_raw_accesses: each raw site's accesses counted (type, offset, width,
// and the calling code: the return address of RawHandleLoad or Store, inside
// the function whose inlined guest:: load or store made the access), the
// busiest logged every 10 s with the calling code as an offset from the
// executable's base, for the link map (the main thread's raw accesses were a
// fifth of an Athlon II's, 2026-11-29: which code makes them).
ITC_FLAG_BOOL(log_raw_accesses, false, "ITC",
              "Count raw accesses to host objects by type and offset, and log the busiest "
              "every 10 s (a diagnostic)");

uintptr_t ModuleBase() {
#if defined(_WIN32)
  return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
#else
  Dl_info dl{};
  dladdr(reinterpret_cast<const void*>(&ModuleBase), &dl);
  return reinterpret_cast<uintptr_t>(dl.dli_fbase);
#endif
}

void CountRaw(const HandleInfo& info, uint32_t width, bool store, uintptr_t caller) {
  struct Site {
    const char* type;
    uint32_t offset, width;
    bool store;
    uintptr_t caller;
    bool operator==(const Site&) const = default;
  };
  struct SiteHash {
    size_t operator()(const Site& s) const {
      return std::hash<const void*>()(s.type) ^ (size_t(s.offset) << 8) ^ s.width ^ (s.store << 7) ^
             std::hash<uintptr_t>()(s.caller);
    }
  };
  static std::mutex mutex;
  static std::unordered_map<Site, uint64_t, SiteHash> counts;
  static auto last = std::chrono::steady_clock::now();
  std::lock_guard lock(mutex);
  counts[{info.type ? info.type : "?", info.offset, width, store, caller}]++;
  const auto now = std::chrono::steady_clock::now();
  if (now - last < std::chrono::seconds(10)) {
    return;
  }
  last = now;
  std::vector<std::pair<uint64_t, Site>> sorted;
  uint64_t total = 0;
  for (const auto& [site, n] : counts) {
    sorted.push_back({n, site});
    total += n;
  }
  std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
  static const uintptr_t base = ModuleBase();
  std::string line;
  for (size_t i = 0; i < sorted.size() && i < 15; i++) {
    const Site& s = sorted[i].second;
    line += std::format(" | {} {} +{} ({} bytes) from +{:X}: {}", s.store ? "store" : "load",
                        s.type, s.offset, s.width, s.caller - base, sorted[i].first);
  }
  ITC_LOG_INFO("raw accesses in 10 s: {} at {} sites (calling code from the base {:X}){}", total,
               counts.size(), base, line);
  // The same summed by calling code (one function's loop over many fields);
  // a helper's callers (width 0, ITC_NOTE_HOST_HELPER) on their own.
  std::unordered_map<uintptr_t, uint64_t> by_caller, by_helper_caller;
  for (const auto& [site, n] : counts) {
    (site.width ? by_caller : by_helper_caller)[site.caller] += n;
  }
  std::vector<std::pair<uint64_t, uintptr_t>> callers;
  for (const auto& [caller, n] : by_caller) {
    callers.push_back({n, caller});
  }
  std::sort(callers.begin(), callers.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
  line.clear();
  for (size_t i = 0; i < callers.size() && i < 40; i++) {
    line += std::format(" | +{:X}: {}", callers[i].second - base, callers[i].first);
  }
  ITC_LOG_INFO("raw accesses in 10 s by calling code: {} callers{}", callers.size(), line);
  callers.clear();
  for (const auto& [caller, n] : by_helper_caller) {
    callers.push_back({n, caller});
  }
  std::sort(callers.begin(), callers.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
  line.clear();
  for (size_t i = 0; i < callers.size() && i < 60; i++) {
    line += std::format(" | +{:X}: {}", callers[i].second - base, callers[i].first);
  }
  ITC_LOG_INFO("helper calls on host objects in 10 s by calling code: {} callers{}", callers.size(),
               line);
  counts.clear();
}

// The element (an array's, or the object) holding the access, with
// info->offset made the offset into it.
uint8_t* RawObject(uint32_t address, uint32_t width, HandleInfo* info, bool note = true,
                   bool store = false, uintptr_t caller = 0) {
  if (!DescribeHandle(address, info) || uint64_t(info->offset) + width > info->size) {
    ITC_LOG_ERROR("handles: a raw {}-byte access at {:08X}, no live object there", width, address);
    std::abort();
  }
  if (note) {
    NoteRaw(*info, width);
    if (ITC_FLAG(log_raw_accesses)) [[unlikely]] {
      CountRaw(*info, width, store, caller);
    }
  }
  // Inside the first element (one object's, nearly every access) without
  // the division.
  const uint32_t inside = info->offset < info->element ? info->offset : info->offset % info->element;
  uint8_t* element = static_cast<uint8_t*>(info->object) + (info->offset - inside);
  info->offset = inside;
  return element;
}

const Layout kNoLayout = {nullptr, 0};
}  // namespace

bool RawAccessLogging() {
  return ITC_FLAG(log_raw_accesses);
}

void NoteHelperCaller(uint32_t address, bool store, uintptr_t caller) {
  // Blobs (stacks among them) are read in place, without the overlay: only
  // typed host objects count.
  HandleInfo info;
  if (!BlobPointer(address) && DescribeHandle(address, &info) && !IsBlobLayout(info.layout)) {
    CountRaw(info, 0, store, caller);
  }
}

uint64_t RawHandleLoad(uint32_t address, uint32_t width) {
  // A blob: its bytes in the guest's order, read as guest memory would be.
  // Through the inline blob table (the bytes there when the whole access is
  // inside one blob, as BlobPointer's left >= width): guest.h's loads have
  // just asked it the same (HandleBytes), so the line is in the cache and
  // this is no second out-of-line lookup.
  if (const uint8_t* p = BlobBytes(address, width)) [[unlikely]] {
    uint64_t v = 0;
    for (uint32_t i = 0; i < width; i++) {
      v = v << 8 | p[i];
    }
    return v;
  }
  HandleInfo info;
  const uint8_t* object =
      RawObject(address, width, &info, true, false, reinterpret_cast<uintptr_t>(__builtin_return_address(0)));
  return LoadOverlay(object, info.layout ? *info.layout : kNoLayout, info.offset, width);
}

void RawHandleStore(uint32_t address, uint32_t width, uint64_t value) {
  if (uint8_t* p = BlobBytes(address, width)) [[unlikely]] {
    for (uint32_t i = 0; i < width; i++) {
      p[width - 1 - i] = uint8_t(value >> (8 * i));
    }
    return;
  }
  HandleInfo info;
  uint8_t* object =
      RawObject(address, width, &info, true, true, reinterpret_cast<uintptr_t>(__builtin_return_address(0)));
  StoreOverlay(object, info.layout ? *info.layout : kNoLayout, info.offset, width, value);
}

bool LoadLoneWord(uint32_t address, const Layout& layout, const Layout* other, uint32_t* out) {
  HandleInfo info;
  if (!IsHandle(address) || !DescribeHandle(address, &info) ||
      (info.layout != &layout && (!other || info.layout != other)) ||
      uint64_t(info.offset) + 4 > info.size) {
    return false;
  }
  if (TableFor(*info.layout).At(info.offset % info.element) != 4) {
    return false;
  }
  std::memcpy(out, static_cast<const uint8_t*>(info.object) + info.offset, 4);
  return true;
}

uint64_t OwnerLoad(uint32_t address, uint32_t width) {
  HandleInfo info;
  const uint8_t* object = RawObject(address, width, &info, false);
  return LoadOverlay(object, info.layout ? *info.layout : kNoLayout, info.offset, width);
}

void OwnerStore(uint32_t address, uint32_t width, uint64_t value) {
  HandleInfo info;
  uint8_t* object = RawObject(address, width, &info, false);
  StoreOverlay(object, info.layout ? *info.layout : kNoLayout, info.offset, width, value);
}

namespace {
// A word range's object (or array element) and the range's offset in it, or
// nullptr when the range leaves it; the access noted and counted once.
uint8_t* RangeObject(uint32_t address, uint32_t size, HandleInfo* info, bool store,
                     uintptr_t caller) {
  if (!DescribeHandle(address, info) || uint64_t(info->offset) + size > info->size) {
    return nullptr;
  }
  // Inside the first element (one object's, nearly every access) without
  // the division.
  const uint32_t inside = info->offset < info->element ? info->offset : info->offset % info->element;
  if (inside + size > info->element) {
    return nullptr;  // across two array elements: word by word
  }
  NoteRaw(*info, 4);
  if (ITC_FLAG(log_raw_accesses)) [[unlikely]] {
    CountRaw(*info, size, store, caller);
  }
  uint8_t* element = static_cast<uint8_t*>(info->object) + (info->offset - inside);
  info->offset = inside;
  return element;
}
constexpr uint32_t kRangeScratch = 256;
// Whether each of `count` words from `offset` is a whole 4-byte field alone
// (in the host's order) or four guest-order bytes: then read or written
// directly, without the overlay's window, copy and swaps.
bool WordsDirect(const ExactTable& t, uint32_t offset, uint32_t count) {
  for (uint32_t i = 0; i < count; i++) {
    const uint32_t b = offset + 4 * i;
    if (t.At(b) != 4 && !t.Plain(b, 4)) {
      return false;
    }
  }
  return true;
}
}  // namespace

bool LoadHandleWords(uint32_t address, uint32_t count, uint32_t* out) {
  const uint32_t size = 4 * count;
  // A blob holding the whole range, through the inline blob table. A range
  // running past a blob's end is refused below as before (RangeObject: past
  // the object's end); only an empty range at a blob's very end needs
  // BlobPointer (accepted, as it was).
  const uint8_t* p = BlobBytes(address, size);
  if (!p && size == 0) [[unlikely]] {
    p = BlobPointer(address);
  }
  if (p) {
    for (uint32_t i = 0; i < count; i++) {
      uint32_t v;
      std::memcpy(&v, p + 4 * i, 4);
      out[i] = __builtin_bswap32(v);
    }
    return true;
  }
  HandleInfo info;
  const uint8_t* object =
      RangeObject(address, size, &info, false, reinterpret_cast<uintptr_t>(__builtin_return_address(0)));
  if (!object) {
    return false;
  }
  const Layout& layout = info.layout ? *info.layout : kNoLayout;
  {
    // Each word a whole 4-byte field alone (the host's order) or four
    // guest-order bytes (WordsDirect), checked and read in one pass with the
    // layout's table found once. A word that's neither leaves the words read
    // so far in `out` and goes to the overlay below, which writes every word
    // again (or returns false, and guest::LoadWords reads them one by one).
    const ExactTable& t = TableFor(layout);
    const uint8_t* q = object + info.offset;
    uint32_t i = 0;
    for (; i < count; i++) {
      const uint32_t b = info.offset + 4 * i;
      const uint8_t c = t.At(b);
      uint32_t v;
      std::memcpy(&v, q + 4 * i, 4);
      if (c == 4) {
        out[i] = v;
      } else if (c == 0 && t.Plain(b + 1, 3)) {
        out[i] = __builtin_bswap32(v);
      } else {
        break;
      }
    }
    if (i == count) {
      return true;
    }
  }
  uint32_t lo, hi;
  OverlayWindow(layout, info.offset, size, &lo, &hi);
  uint8_t scratch[kRangeScratch];
  if (hi - lo > sizeof(scratch)) {
    return false;
  }
  std::memcpy(scratch, object + lo, hi - lo);
  SwapFieldsOne(scratch, &layout, lo, hi - lo, "overlay");
  for (uint32_t i = 0; i < count; i++) {
    uint32_t v;
    std::memcpy(&v, scratch + (info.offset - lo) + 4 * i, 4);
    out[i] = __builtin_bswap32(v);
  }
  return true;
}

bool StoreHandleWords(uint32_t address, uint32_t count, const uint32_t* words) {
  const uint32_t size = 4 * count;
  // As LoadHandleWords: the blob table inline, BlobPointer only for an empty
  // range at a blob's end.
  uint8_t* p = BlobBytes(address, size);
  if (!p && size == 0) [[unlikely]] {
    p = BlobPointer(address);
  }
  if (p) {
    for (uint32_t i = 0; i < count; i++) {
      const uint32_t v = __builtin_bswap32(words[i]);
      std::memcpy(p + 4 * i, &v, 4);
    }
    return true;
  }
  HandleInfo info;
  uint8_t* object =
      RangeObject(address, size, &info, true, reinterpret_cast<uintptr_t>(__builtin_return_address(0)));
  if (!object) {
    return false;
  }
  const Layout& layout = info.layout ? *info.layout : kNoLayout;
  // The layout's table found once (it was twice). Checked whole before any
  // word is written: a store that falls back writes nothing here.
  const ExactTable& t = TableFor(layout);
  if (WordsDirect(t, info.offset, count)) {
    uint8_t* p = object + info.offset;
    for (uint32_t i = 0; i < count; i++) {
      const uint32_t v =
          t.At(info.offset + 4 * i) == 4 ? words[i] : __builtin_bswap32(words[i]);
      std::memcpy(p + 4 * i, &v, 4);
    }
    return true;
  }
  uint32_t lo, hi;
  OverlayWindow(layout, info.offset, size, &lo, &hi);
  uint8_t scratch[kRangeScratch];
  if (hi - lo > sizeof(scratch)) {
    return false;
  }
  std::memcpy(scratch, object + lo, hi - lo);
  SwapFieldsOne(scratch, &layout, lo, hi - lo, "overlay");
  for (uint32_t i = 0; i < count; i++) {
    const uint32_t v = __builtin_bswap32(words[i]);
    std::memcpy(scratch + (info.offset - lo) + 4 * i, &v, 4);
  }
  SwapFieldsOne(scratch, &layout, lo, hi - lo, "overlay");
  std::memcpy(object + lo, scratch, hi - lo);
  return true;
}

namespace {

// Whether SwapFields over `size` bytes of this span would leave them as they
// are and log nothing: no layout, or a range inside one element with no byte
// of a scalar field in it (a bytes field such as SceneModel's matrices, or
// padding). Eight of the table's classes tested at a time, rather than the
// layout's search and walk.
bool SwapsNothing(const Span& span, uint32_t size) {
  if (!span.layout || !span.element) {
    return true;
  }
  const uint32_t inside = span.offset % span.element;
  if (uint64_t(inside) + size > span.element) {
    return false;
  }
  const std::vector<uint8_t>& classes = TableFor(*span.layout).classes;
  if (inside >= classes.size()) {
    return true;  // past the last field
  }
  const uint8_t* c = classes.data() + inside;
  const size_t n = std::min<size_t>(size, classes.size() - inside);
  uint64_t any = 0;
  size_t i = 0;
  for (; i + 8 <= n; i += 8) {
    uint64_t w;
    std::memcpy(&w, c + i, 8);
    any |= w;
  }
  for (; i < n; i++) {
    any |= c[i];
  }
  return any == 0;
}

}  // namespace

bool CopyWithHandles(uint32_t destination, uint32_t source, uint32_t size) {
  const bool to_host = IsHandle(destination), from_host = IsHandle(source);
  if (!to_host && !from_host) {
    return false;
  }
  if (size == 0) {
    return true;
  }
  // Blobs (every thread's stack among them, files' data) have no fields and
  // keep the guest's order: a copy touching only blobs and plain memory is the
  // bytes as they are, which is what the paths below come to for them (their
  // layout has no fields to swap), without the handles' lookup, the span's
  // checks and the swaps' walk. A range not inside one blob (past its end, or
  // a typed host object's) goes below as before.
  uint8_t* const to_blob = to_host ? BlobBytes(destination, size) : nullptr;
  const uint8_t* const from_blob = from_host ? BlobBytes(source, size) : nullptr;
  if ((to_blob || !to_host) && (from_blob || !from_host)) {
    if (to_blob && from_blob) {
      std::memmove(to_blob, from_blob, size);
    } else if (to_blob) {
      guest::ForEachHostPart(source, size, [&](uint8_t* host, uint32_t at, uint32_t n) {
        std::memmove(to_blob + at, host, n);
      });
    } else {
      guest::ForEachHostPart(destination, size, [&](uint8_t* host, uint32_t at, uint32_t n) {
        std::memmove(host, from_blob + at, n);
      });
    }
    return true;
  }
  if (to_host && from_host) {
    const Span to = SpanOf(destination, size), from = SpanOf(source, size);
    // The same layout at the same place in it: the bytes are ordered alike.
    if (to.layout == from.layout && to.offset % to.element == from.offset % from.element &&
        to.element == from.element) {
      std::memmove(to.bytes, from.bytes, size);
      return true;
    }
    // Else through the guest's order: the source's fields swapped by its
    // layout, then the destination's by its own (a record kept as bytes in
    // one owner and as members in another). Copied first and swapped in the
    // destination: the swaps touch only the copied bytes, so this is the
    // copy to a scratch buffer, its two swaps and the copy back, overlapping
    // ranges in one object included, without the buffer's allocation.
    std::memmove(to.bytes, from.bytes, size);
    if (!SwapsNothing(from, size)) {
      SwapFields(to.bytes, from.layout, from.offset, size, from.type, from.element);
    }
    if (!SwapsNothing(to, size)) {
      SwapFields(to.bytes, to.layout, to.offset, size, to.type, to.element);
    }
    return true;
  }
  if (to_host) {
    const Span to = SpanOf(destination, size);
    guest::ForEachHostPart(source, size, [&](uint8_t* host, uint32_t at, uint32_t n) {
      std::memmove(to.bytes + at, host, n);
    });
    if (!SwapsNothing(to, size)) {
      SwapFields(to.bytes, to.layout, to.offset, size, to.type, to.element);
    }
    return true;
  }
  const Span from = SpanOf(source, size);
  guest::ForEachHostPart(destination, size, [&](uint8_t* host, uint32_t at, uint32_t n) {
    std::memmove(host, from.bytes + at, n);
  });
  // Swapped in place in guest memory, field by field (a field split across
  // the 0xE0000000 views' change isn't handled: no host object copies there).
  if (!SwapsNothing(from, size)) {
    SwapFields(guest::Pointer(destination), from.layout, from.offset, size, from.type,
               from.element);
  }
  return true;
}

bool FillWithHandles(uint32_t destination, uint8_t value, uint32_t size) {
  if (!IsHandle(destination)) {
    return false;
  }
  if (size) {
    std::memset(SpanOf(destination, size).bytes, value, size);
  }
  return true;
}

}  // namespace memory
