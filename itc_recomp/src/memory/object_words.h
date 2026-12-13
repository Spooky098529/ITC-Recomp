// A small guest-shaped object's 4-byte fields read with its memory found
// once: the texture provider and the XPR are embedded in host owners (the
// scene's assets, a car model), so each field read through guest::LoadU32
// went the slow way (memory::RawHandleLoad: the handle's table, then the
// owner's layout) per field, several times a draw.
// (Moved here from models/object_words.h, 2026-12-06, for other areas' use.)
#pragma once

#include "guest.h"
#include "memory/handles.h"
#include "memory/host_copy.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <vector>

namespace memory {

namespace object_words_detail {

// How each word of a window of an owner's layout reads, as LoadOverlay's
// table classes its bytes: a lone 4-byte field (the host's order), bytes no
// field covers (the guest's order), or anything else (the overlay itself).
enum : uint8_t { kOverlay = 0, kHostWord = 1, kGuestWord = 2 };
constexpr uint32_t kMaxWords = 16;

struct Modes {
  const memory::Layout* layout = nullptr;
  uint32_t inside = 0;
  uint32_t size = 0;
  uint8_t mode[kMaxWords] = {};
};

// The window [inside, inside + size) of `layout` classed word by word
// (LoadOverlay's table did it per read, behind a lookup and a call).
inline void ClassWords(const memory::Layout& layout, uint32_t inside, uint32_t size,
                       uint8_t* mode) {
  const uint32_t end = inside + size;
  uint8_t covers[kMaxWords * 4] = {};  // fields covering each byte, at most 2
  // As FirstFrom: fields are sorted by offset and at most 8 bytes wide.
  const uint32_t from = inside >= 8 ? inside - 8 : 0;
  const memory::LayoutField* first = std::lower_bound(
      layout.fields, layout.fields + layout.count, from,
      [](const memory::LayoutField& a, uint32_t o) { return a.offset < o; });
  const memory::LayoutField* last = layout.fields + layout.count;
  for (const memory::LayoutField* f = first; f != last && f->offset < end; f++) {
    const uint64_t fs = f->offset, fe = fs + f->width;
    for (uint64_t b = std::max<uint64_t>(fs, inside); b < std::min<uint64_t>(fe, end); b++) {
      covers[b - inside] = uint8_t(std::min(covers[b - inside] + 1, 2));
    }
  }
  for (uint32_t k = 0; k < size / 4; k++) {
    const uint8_t* c = covers + 4 * k;
    mode[k] = c[0] == 0 && c[1] == 0 && c[2] == 0 && c[3] == 0 ? kGuestWord : kOverlay;
  }
  for (const memory::LayoutField* f = first; f != last && f->offset < end; f++) {
    if (f->width != 4 || f->offset < inside || (f->offset - inside) % 4 != 0 ||
        f->offset + 4 > end) {
      continue;
    }
    const uint8_t* c = covers + (f->offset - inside);
    if (c[0] == 1 && c[1] == 1 && c[2] == 1 && c[3] == 1) {
      mode[(f->offset - inside) / 4] = kHostWord;  // alone: At(offset) == 4
    }
  }
}

// A window's classes, made once and kept for the process (never changed or
// freed once made: a handful of owners' layouts hold the providers and XPRs
// drawn), under a lock.
[[gnu::noinline]] inline const Modes* MakeModes(const memory::Layout* layout, uint32_t inside,
                                                uint32_t size) {
  static std::mutex mutex;
  static std::vector<std::unique_ptr<Modes>> made;
  std::lock_guard lock(mutex);
  for (const std::unique_ptr<Modes>& m : made) {
    if (m->layout == layout && m->inside == inside && m->size == size) {
      return m.get();
    }
  }
  auto m = std::make_unique<Modes>();
  m->layout = layout;
  m->inside = inside;
  m->size = size;
  ClassWords(*layout, inside, size, m->mode);
  made.push_back(std::move(m));
  return made.back().get();
}

// The classes for a window (the same for every thread: they come from the
// layout alone), found through a table the threads share by the window
// (as memory's TableFor: a thread_local cache cost several dependent loads
// a call on Windows); nullptr when the window is too big to class.
inline const uint8_t* ModesFor(const memory::Layout* layout, uint32_t inside, uint32_t size) {
  if (size > kMaxWords * 4 || size % 4 != 0) {
    return nullptr;
  }
  // 1,024 slots, the key mixed: with 64 and a plain xor, the windows read in
  // a tick (the state machines', the delegates', the providers') shared
  // slots and kept evicting each other into MakeModes' lock and search
  // (2026-12-07, ~0.1% of the main thread).
  constexpr uint32_t kSlots = 1024;
  static std::atomic<const Modes*> slots[kSlots];
  const uint64_t key = (uint64_t(reinterpret_cast<uintptr_t>(layout)) ^
                        (uint64_t(inside) << 32) ^ (uint64_t(size) << 52)) *
                       0x9E3779B97F4A7C15ull;
  std::atomic<const Modes*>& slot = slots[key >> 54];
  const Modes* m = slot.load(std::memory_order_acquire);
  if (!m || m->layout != layout || m->inside != inside || m->size != size) [[unlikely]] {
    m = MakeModes(layout, inside, size);
    slot.store(m, std::memory_order_release);
  }
  return m->mode;
}

}  // namespace object_words_detail

class ObjectWords {
 public:
  // `size`: the bytes of the object read through U32. A plain block (the
  // commonest) is found inline; a host owner out of line (Resolve).
  [[gnu::always_inline]] ObjectWords(uint32_t address, uint32_t size) : address_(address) {
    if (memory::IsHandle(address)) {
      // A blob, or a typed host object's handle, without PlainRange's
      // out-of-line search, which gives none for one (stacks are heap
      // pages, never handles), as owner_fields::Fields does. Out of line,
      // so this constructor stays inline in its callers.
      OpenHandle(size);
      return;
    }
    if (uint8_t* p = guest::PlainRange(address, size)) [[likely]] {
      plain_ = p;  // guest memory, a blob or a stack: the guest's order
      return;
    }
    Resolve(size);
  }

  // The field at `offset`, as guest::LoadU32(address + offset) gives it.
  // Inline (it was a call per field, ~1% of the main thread): the plain
  // and classed words read here, the rest out of line.
  [[gnu::always_inline]] uint32_t U32(uint32_t offset) const {
    if (plain_) [[likely]] {
      uint32_t v;
      std::memcpy(&v, plain_ + offset, 4);
      return __builtin_bswap32(v);
    }
    if (owner_ && offset % 4 == 0 && uint64_t(offset) + 4 <= classed_) {
      const uint8_t mode = modes_[offset / 4];
      if (mode != object_words_detail::kOverlay) {
        uint32_t v;
        std::memcpy(&v, owner_ + inside_ + offset, 4);
        return mode == object_words_detail::kHostWord ? v : __builtin_bswap32(v);
      }
    }
    return Other(offset);
  }

  // The words of the object at `address` whose bytes the caller already
  // found as plain bytes in the guest's order (`bytes`, as the constructor
  // would find them): read as ObjectWords(address, size) reads them there.
  static ObjectWords FromPlain(uint32_t address, const uint8_t* bytes) {
    ObjectWords words(address);
    words.plain_ = bytes;
    return words;
  }

  // Whether reading a field again gives the same value with nothing done
  // (plain bytes or the owner's, no guest::LoadU32 with its raw-access
  // count): a caller may then keep a word it already read.
  bool Pure() const { return plain_ != nullptr || owner_ != nullptr; }

  // The window of `size` bytes `delta` bytes from this one, as
  // ObjectWords(address + delta, size) reads it: inside the same host
  // owner's element, without finding the owner again (a model's XPR beside
  // its texture provider); anything else found afresh.
  ObjectWords Near(int32_t delta, uint32_t size) const {
    const uint32_t address = address_ + uint32_t(delta);
    if (owner_ && modes_) {
      const int64_t inside = int64_t(inside_) + delta;
      if (inside >= 0 && uint64_t(inside) + size <= element_) {
        if (const uint8_t* modes =
                object_words_detail::ModesFor(layout_, uint32_t(inside), size)) {
          ObjectWords words(address);
          words.owner_ = owner_;
          words.layout_ = layout_;
          words.inside_ = uint32_t(inside);
          words.element_ = element_;
          words.modes_ = modes;
          words.classed_ = size;
          return words;
        }
      }
    }
    return ObjectWords(address, size);
  }

 private:
  explicit ObjectWords(uint32_t address) : address_(address) {}

  [[gnu::noinline]] void OpenHandle(uint32_t size) {
    if (uint8_t* p = memory::BlobBytes(address_, size)) {
      plain_ = p;
      return;
    }
    Resolve(size);
  }

  void Resolve(uint32_t size) {
    memory::HandleInfo info;
    if (!memory::IsHandle(address_) || !memory::DescribeHandle(address_, &info) || !info.layout ||
        uint64_t(info.offset) + size > info.size) {
      return;  // the old path (and its errors)
    }
    // As RawHandleLoad finds the owner: the array element holding it.
    const uint32_t inside = info.offset % info.element;
    if (uint64_t(inside) + size > info.element) {
      return;
    }
    owner_ = static_cast<const uint8_t*>(info.object) + (info.offset - inside);
    layout_ = info.layout;
    inside_ = inside;
    element_ = info.element;
    // Kept by pointer: the classes are never changed or freed once made.
    if (const uint8_t* modes = object_words_detail::ModesFor(layout_, inside, size)) {
      modes_ = modes;
      classed_ = size;
    }
  }

  // An overlaid word of a host owner (LoadOverlay), or the old path.
  [[gnu::noinline]] uint32_t Other(uint32_t offset) const {
    if (owner_) {
      return uint32_t(memory::LoadOverlay(owner_, *layout_, inside_ + offset, 4));
    }
    return guest::LoadU32(address_ + offset);
  }

  uint32_t address_;
  const uint8_t* plain_ = nullptr;
  const uint8_t* owner_ = nullptr;
  const memory::Layout* layout_ = nullptr;
  uint32_t inside_ = 0;
  uint32_t element_ = 0;  // the owner element's bytes (from owner_)
  uint32_t classed_ = 0;  // the bytes `modes_` classes (0: none)
  const uint8_t* modes_ = nullptr;  // the classes of `classed_` bytes
};

}  // namespace memory
