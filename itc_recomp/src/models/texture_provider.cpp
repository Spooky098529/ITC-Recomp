// The texture provider and its vector's helpers (see texture_provider.h),
// store for store as the recompiled functions.

#include "models/texture_provider.h"

#include "models/model.h"
#include "models/object_words.h"
#include "models/xpr.h"

#include "base/flags.h"
#include "base/log.h"
#include "c_runtime/strings.h"
#include "guest.h"
#include "memory/c_runtime_heap.h"
#include "memory/heap.h"
#include "schema/models.h"

#include <cstdlib>
#include <cstring>
#include <unordered_map>

ITC_FLAG_DECLARE(bool, native_models);

namespace models {

namespace {

using V = schema::TexturePointerVector;
using Slot = schema::TextureSlot;
using ProviderView = schema::TextureProvider;

// The elements from `from` to `to`, as the originals count them (srawi).
uint32_t Count(uint32_t from, uint32_t to) { return uint32_t(int32_t(to - from) >> 2); }

// Whether operator delete frees `block` natively: 0, or a block the layer
// gave (else free's error path, the original's).
bool Deletable(uint32_t block) { return block == 0 || memory::IsHeapBlock(block); }

// A callee whose checks the caller made: aborts when it refuses anyway.
void Require(bool done, const char* what) {
  if (!done) {
    ITC_LOG_ERROR("TextureProvider: {} refused after its checks", what);
    std::abort();
  }
}

void Delete(uint32_t block) { Require(memory::crt::OperatorDelete(block), "operator delete"); }

// How an insert of `count` before `where` goes, decided from the vector's
// words before anything changes.
struct InsertPlan {
  bool grow;          // new storage (else room in the old)
  uint32_t capacity;  // the new storage's, when growing
};

std::optional<InsertPlan> PlanInsert(uint32_t first, uint32_t last,
                                     uint32_t end, uint32_t where, uint32_t count) {
  const uint32_t capacity = first == 0 ? 0 : Count(first, end);
  const uint32_t size = first == 0 ? 0 : Count(first, last);
  if (kVectorMaxSize - size < count) {
    return std::nullopt;  // _Xlen
  }
  if (capacity < size + count) {
    const uint32_t half = capacity >> 1;
    uint32_t grown = 0;
    if (!(kVectorMaxSize - half < capacity)) {
      grown = half + capacity;
    }
    if (grown < size + count) {
      grown = size + count;
    }
    if (!CanAllocatePointers(grown) || !Deletable(first)) {
      return std::nullopt;
    }
    return InsertPlan{true, grown};
  }
  if (!(Count(where, last) < count)) {
    return std::nullopt;  // copy_backward's path (sub_82590D18), never seen in play
  }
  return InsertPlan{false, 0};
}

// The insert as planned (count not 0). nullopt only when room in the old
// storage and the tail's memmove_s is left to the original (nothing changed).
std::optional<R3> RunInsert(uint32_t vector, uint32_t where, uint32_t count,
                            uint32_t value, const InsertPlan& plan) {
  const uint32_t bytes = count << 2;
  if (plan.grow) {
    const auto made = PointersAllocate(plan.capacity);
    Require(made.has_value(), "TextureProvider::Allocate");
    const uint32_t storage = *made;
    const uint32_t first = V(vector).first().address;
    const uint32_t front = Count(first, where);
    const uint32_t front_bytes = front << 2;
    const uint32_t at = storage + front_bytes;
    if (front != 0) {
      Require(c_runtime::MemmoveS(storage, front_bytes, first, front_bytes).has_value(),
              "memmove_s");
    }
    for (uint32_t i = 0; i < count; i++) {
      Slot(at + Slot::kSize * i).set_texture(value);
    }
    const uint32_t tail = Count(where, V(vector).last().address);
    if (tail != 0) {
      const uint32_t tail_bytes = tail << 2;
      Require(c_runtime::MemmoveS(at + bytes, tail_bytes, where, tail_bytes).has_value(),
              "memmove_s");
    }
    const uint32_t old = V(vector).first().address;
    const uint32_t size = (old == 0 ? 0 : Count(old, V(vector).last().address)) + count;
    if (old != 0) {
      Delete(old);
    }
    V(vector).set_first(storage);
    V(vector).set_end(storage + (plan.capacity << 2));
    V(vector).set_last(storage + (size << 2));
    return R3{false, old};
  }
  const uint32_t last = V(vector).last().address;
  const uint32_t tail = Count(where, last);
  if (tail != 0) {
    const uint32_t tail_bytes = tail << 2;
    if (!c_runtime::MemmoveS(where + bytes, tail_bytes, where, tail_bytes)) {
      return std::nullopt;
    }
  }
  const uint32_t moved = V(vector).last().address;
  const uint32_t more = count - Count(where, moved);
  for (uint32_t i = 0; i < more; i++) {
    Slot(moved + Slot::kSize * i).set_texture(value);
  }
  const uint32_t new_last = V(vector).last().address + bytes;
  const uint32_t old_last = new_last - bytes;
  V(vector).set_last(new_last);
  for (uint32_t p = where; p != old_last; p += 4) {
    Slot(p).set_texture(value);
  }
  return tail != 0 ? R3{false, 0} : R3{true, 0};
}

}  // namespace

bool CanAllocatePointers(uint32_t count) {
  if (count != 0 && 0xFFFFFFFFu / count < 4) {
    return false;  // the bad_alloc path
  }
  return (count << 2) <= 0xFFFFF000u && memory::crt::GetProcessHeap() != 0;
}

std::optional<uint32_t> PointersAllocate(uint32_t count) {
  ITC_NATIVE_RUNNING("sub_825942B8 TextureProvider::Allocate");
  if (!CanAllocatePointers(count)) {
    return std::nullopt;
  }
  // The original's operator new: a block of our heap (in the guest's byte
  // order, read and moved by address); operator delete frees it. A blob from
  // E5 step 5 until 2026-11-29: the slots are read every frame, and guest.h
  // reaches the heap inline but a blob through the handles' table.
  return memory::crt::OperatorNew(count << 2);
}

uint32_t PointersUninitializedCopy(uint32_t first, uint32_t last,
                                   uint32_t destination) {
  ITC_NATIVE_RUNNING("sub_82594380 TextureProvider::UninitializedCopy");
  while (first != last) {
    if (destination != 0) {
      Slot(destination).set_texture(Slot(first).texture());
    }
    first += 4;
    destination += 4;
  }
  return destination;
}

std::optional<R3> PointersReserve(uint32_t vector, uint32_t count) {
  ITC_NATIVE_RUNNING("sub_82594570 TextureProvider::Reserve");
  if (count > kVectorMaxSize) {
    return std::nullopt;  // _Xlen
  }
  const uint32_t first = V(vector).first().address;
  const uint32_t capacity = first == 0 ? 0 : Count(first, V(vector).end());
  if (capacity >= count) {
    return R3{true, 0};
  }
  if (!CanAllocatePointers(count) || !Deletable(first)) {
    return std::nullopt;
  }
  const auto made = PointersAllocate(count);
  Require(made.has_value(), "TextureProvider::Allocate");
  const uint32_t storage = *made;
  PointersUninitializedCopy(V(vector).first().address,
                            V(vector).last().address, storage);
  const uint32_t old = V(vector).first().address;
  uint32_t size = 0;
  if (old != 0) {
    size = Count(old, V(vector).last().address);
    Delete(old);
  }
  V(vector).set_first(storage);
  V(vector).set_end(storage + (count << 2));
  V(vector).set_last(storage + (size << 2));
  return R3{false, old};
}

std::optional<R3> PointersInsertN(uint32_t vector, uint32_t where,
                                  uint32_t count, uint32_t value) {
  ITC_NATIVE_RUNNING("sub_82590EF0 TextureProvider::InsertN");
  if (count == 0) {
    return R3{true, 0};
  }
  const auto plan = PlanInsert(V(vector).first().address,
                               V(vector).last().address,
                               V(vector).end(), where, count);
  if (!plan) {
    return std::nullopt;
  }
  return RunInsert(vector, where, count, value, *plan);
}

std::optional<R3> PointersAssign(uint32_t vector, uint32_t count,
                                 uint32_t value) {
  ITC_NATIVE_RUNNING("sub_825947D0 TextureProvider::Assign");
  const uint32_t first = V(vector).first().address;
  // After the clear, the insert is before the first element of none.
  if (count != 0 && !PlanInsert(first, first, V(vector).end(), first,
                                count)) {
    return std::nullopt;
  }
  if (first != V(vector).last().address) {
    // erase(begin, end): no elements after the end to move (memmove_s with
    // 0 bytes, not called).
    V(vector).set_last(first);
  }
  const auto r3 = PointersInsertN(vector, V(vector).first().address, count, value);
  Require(r3.has_value(), "TextureProvider::InsertN");
  return r3;
}

uint32_t PointersClear(uint32_t vector) {
  ITC_NATIVE_RUNNING("sub_82590D68 TextureProvider::Clear");
  const uint32_t first = V(vector).first().address;
  if (first != V(vector).last().address) {
    V(vector).set_last(first);
  }
  return first;
}

std::optional<uint32_t> TextureProviderConstruct(uint32_t provider,
                                                 int32_t count) {
  ITC_NATIVE_RUNNING("sub_82594850 TextureProvider::TextureProvider");
  const uint32_t slots = count == -1 ? kTextureProviderSlots : uint32_t(count);
  if (slots > kVectorMaxSize || (slots != 0 && !CanAllocatePointers(slots))) {
    return std::nullopt;
  }
  const uint32_t vector = ProviderView(provider).vector_address();
  ProviderView(provider).set_vtable(kTextureProviderVtable);
  V(vector).set_first(0);
  V(vector).set_last(0);
  V(vector).set_end(0);
  Require(PointersReserve(vector, slots).has_value(), "TextureProvider::Reserve");
  Require(PointersAssign(vector, slots, 0).has_value(), "TextureProvider::Assign");
  return provider;
}

std::optional<uint32_t> TextureProviderDestruct(uint32_t provider) {
  ITC_NATIVE_RUNNING("sub_825943E0 TextureProvider::~TextureProvider");
  const uint32_t vector = ProviderView(provider).vector_address();
  if (!Deletable(V(vector).first().address)) {
    return std::nullopt;
  }
  ProviderView(provider).set_vtable(kTextureProviderVtable);
  PointersClear(vector);
  const uint32_t storage = V(vector).first().address;
  if (storage != 0) {
    Delete(storage);
  }
  V(vector).set_first(0);
  V(vector).set_last(0);
  V(vector).set_end(0);
  return storage;
}

std::optional<uint32_t> PointersAt(uint32_t vector, uint32_t index) {
  ITC_NATIVE_RUNNING("sub_82594648 TextureProvider::At");
  const uint32_t first = V(vector).first().address;
  if (first == 0 || !(Count(first, V(vector).last().address) > index)) {
    return std::nullopt;  // _Xran (sub_825944B0)
  }
  return first + (index << 2);
}

namespace {

// TextureProviderGet on the provider's words already found (its callers'
// vtable check read them first).
uint32_t GetFromWords(const ObjectWords& words, uint32_t slot) {
  ITC_NATIVE_RUNNING("sub_825946B8 TextureProvider::Get");
  const uint32_t first = words.U32(8);
  if (first == 0 || !(slot < Count(first, words.U32(12)))) {
    return 0;
  }
  // PointersAt's checks, on the same words: where reading them again
  // changes nothing (Pure), the words read above pass them as they are.
  ITC_NATIVE_RUNNING("sub_82594648 TextureProvider::At");
  if (words.Pure()) [[likely]] {
    return Slot(first + (slot << 2)).texture();
  }
  const uint32_t at_first = words.U32(8);
  Require(at_first != 0 && Count(at_first, words.U32(12)) > slot, "TextureProvider::At");
  return Slot(at_first + (slot << 2)).texture();
}

}  // namespace

uint32_t TextureProviderGet(uint32_t provider, uint32_t slot) {
  if (const Provider* p = ProviderAt(provider)) [[likely]] {
    return p->Get(slot);
  }
  // Per draw, on a provider embedded in a host owner: its words found once
  // (object_words.h); nothing is stored between the reads.
  return GetFromWords(ObjectWords(provider, ProviderView::kSize), slot);
}

namespace {

// The provider's slot 3 with `slot`, as slots 5 to 10 call it (from their
// frame, the return address `lr`): the slot's texture, and `direct` set
// when TextureProviderGet answered on `words` (nothing stored since they
// were found).
uint64_t SlotGet(const ObjectWords& words, uint32_t provider, uint32_t slot, uint32_t frame,
                 uint32_t lr, ProviderCallRef call, bool* direct) {
  // The vtable word read through the provider's memory found once, and
  // the same words kept for TextureProvider::Get.
  const uint32_t target = schema::TextureProviderVtable(words.U32(0)).get();
  if (target == kTextureProviderGet) {
    *direct = true;
    return GetFromWords(words, slot);
  }
  *direct = false;
  return call(target, frame, lr, provider, slot);
}

// A model's own XPR (+56) sits 24 bytes before its texture provider (+80),
// which holds it in slot 0 (Model::Load): the same owner's element.
constexpr int32_t kXprBeforeProvider = int32_t(kModelXpr) - int32_t(kModelTextures);

}  // namespace

uint64_t TextureProviderXprTexture(uint32_t provider, uint32_t slot,
                                   uint32_t index, uint32_t sp, ProviderCallRef call) {
  ITC_NATIVE_RUNNING("sub_825941D0 TextureProvider::GetXprTexture");
  // Slot 3 the game's (ProviderAt's check): the copy's answer, no guest call.
  if (const Provider* p = ProviderAt(provider)) [[likely]] {
    return p->GetXprTexture(slot, index);
  }
  const uint32_t frame = sp - 96;
  const ObjectWords words(provider, ProviderView::kSize);
  bool direct = false;
  const uint64_t xpr = SlotGet(words, provider, slot, frame, 0x825941F4, call, &direct);
  if (uint32_t(xpr) == 0) {
    return 0;
  }
  // The model's XPR beside its provider, with nothing stored since the
  // provider's words were found: read through the owner found then.
  if (direct && uint32_t(xpr) == provider + uint32_t(kXprBeforeProvider)) {
    return XprGetTexture(words.Near(kXprBeforeProvider, schema::XPR::kSize), index);
  }
  return XprGetTexture(uint32_t(xpr), index);
}

uint64_t TextureProviderFindXprTexture(uint32_t provider, uint32_t slot,
                                       uint32_t name, uint32_t sp, ProviderCallRef call) {
  ITC_NATIVE_RUNNING("sub_82594230 TextureProvider::FindXprTexture");
  if (const Provider* p = ProviderAt(provider)) {
    return p->FindXprTexture(slot, name);
  }
  const uint32_t frame = sp - 96;
  bool direct = false;
  const uint64_t xpr = SlotGet(ObjectWords(provider, ProviderView::kSize), provider, slot, frame,
                               0x82594254, call, &direct);
  if (uint32_t(xpr) == 0) {
    return 0;
  }
  // XPR::FindTexture (a direct call in the original).
  return XprFindTexture(uint32_t(xpr), name);
}

std::optional<uint32_t> CallGet(uint32_t provider, uint32_t slot) {
  if (!ITC_FLAG(native_models)) {
    return std::nullopt;
  }
  if (const Provider* p = ProviderAt(provider)) [[likely]] {
    return p->Get(slot);
  }
  const ObjectWords words(provider, ProviderView::kSize);
  if (schema::TextureProviderVtable(words.U32(0)).get() != kTextureProviderGet) {
    return std::nullopt;
  }
  return GetFromWords(words, slot);
}

std::optional<uint64_t> CallXprTexture(uint32_t function, uint32_t provider,
                                       uint32_t slot, uint32_t index, uint32_t sp,
                                       ProviderCallRef call) {
  if (!ITC_FLAG(native_models) || function != kTextureProviderXprTexture) {
    return std::nullopt;
  }
  return TextureProviderXprTexture(provider, slot, index, sp, call);
}

// --- The provider's copy (texture_provider.h) ---

namespace {

// The most slots a copy keeps (the game's providers have 64); a vector the
// words give more (or a negative size) is left to the words' path.
constexpr uint32_t kMaxCopySlots = 1u << 16;

// A word as the guest's order stores it, read with a plain load on the host.
constexpr uint32_t Stored(uint32_t value) { return __builtin_bswap32(value); }

uint32_t RawAt(const uint8_t* p) {
  uint32_t raw;
  std::memcpy(&raw, p, 4);
  return raw;
}

// Whether the game's vtable 0x8206CCB4 (the image's data) holds the game's
// functions in slots 3 and 5 to 10: compared as stored, with no swap.
bool GameVtable() {
  static const uint8_t* const vtable =
      guest::PlainRange(kTextureProviderVtable, schema::TextureProviderVtable::kSize);
  if (!vtable) [[unlikely]] {
    return false;
  }
  return RawAt(vtable + 12) == Stored(kTextureProviderGet) &&
         RawAt(vtable + 20) == Stored(kTextureProviderXprTexture) &&
         RawAt(vtable + 24) == Stored(kTextureProviderXprTexture) &&
         RawAt(vtable + 28) == Stored(kTextureProviderXprTexture) &&
         RawAt(vtable + 32) == Stored(kTextureProviderFindXprTexture) &&
         RawAt(vtable + 36) == Stored(kTextureProviderFindXprTexture) &&
         RawAt(vtable + 40) == Stored(kTextureProviderFindXprTexture);
}

// The calling thread's copies by provider address, with the last one asked
// for in front. Past kMaxCopies the copies are set aside whole (kept one
// generation, so a pointer handed out stays good a while) and made again as
// asked for: a copy is only a cache of the words it checks.
constexpr size_t kMaxCopies = 4096;

struct Copies {
  uint32_t last_address = 0;
  Provider* last = nullptr;
  std::unordered_map<uint32_t, std::unique_ptr<Provider>> current;
  std::unordered_map<uint32_t, std::unique_ptr<Provider>> retired;
};

thread_local Copies t_copies;

[[gnu::noinline]] Provider* FindCopy(Copies& c, uint32_t address) {
  auto it = c.current.find(address);
  if (it == c.current.end()) {
    if (c.current.size() >= kMaxCopies) {
      c.retired.swap(c.current);
      c.current.clear();
    }
    it = c.current.emplace(address, std::make_unique<Provider>()).first;
  }
  c.last_address = address;
  c.last = it->second.get();
  return c.last;
}

[[gnu::always_inline]] inline Provider* CopyFor(uint32_t address) {
  Copies& c = t_copies;
  if (c.last && c.last_address == address) [[likely]] {
    return c.last;
  }
  return FindCopy(c, address);
}

}  // namespace

void Provider::Take(provider_detail::SlotEntry& e, uint32_t raw) {
  ITC_NATIVE_RUNNING("sub_825946B8 TextureProvider::Get (the provider's copy)");
  e.raw = raw;
  e.word = __builtin_bswap32(raw);
  e.xpr = e.word != 0 ? XprTableFor(e.word) : nullptr;
  e.known = true;
}

bool Provider::Sync(uint32_t first, uint32_t last) {
  synced_ = false;
  first_ = first;
  last_ = last;
  count_ = 0;
  storage_ = nullptr;
  if (first != 0) {
    const uint32_t count = Count(first, last);
    if (count > kMaxCopySlots) {
      return false;
    }
    if (count != 0) {
      storage_ = guest::PlainRange(first, count << 2);
      if (!storage_) {
        return false;
      }
    }
    count_ = count;
  }
  slots_.assign(count_, provider_detail::SlotEntry{});
  synced_ = true;
  return true;
}

uint64_t Provider::FindXprTexture(uint32_t slot, uint32_t name) const {
  const uint32_t xpr = Get(slot);
  if (xpr == 0) {
    return 0;
  }
  return XprFindTexture(xpr, name);
}

Provider* ProviderAt(uint32_t provider) {
  if (!ITC_FLAG(native_models)) {
    return nullptr;
  }
  // The provider's words found once (a plain block or a host owner's), read
  // with nothing stored between.
  const ObjectWords words(provider, ProviderView::kSize);
  if (!words.Pure()) [[unlikely]] {
    return nullptr;
  }
  if (words.U32(0) != kTextureProviderVtable || !GameVtable()) [[unlikely]] {
    return nullptr;
  }
  const uint32_t first = words.U32(8);
  const uint32_t last = words.U32(12);
  Provider* p = CopyFor(provider);
  if (!p->synced_ || p->first_ != first || p->last_ != last) [[unlikely]] {
    if (!p->Sync(first, last)) {
      return nullptr;
    }
  }
  return p;
}

}  // namespace models
