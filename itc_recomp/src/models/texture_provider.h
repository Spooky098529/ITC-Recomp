// The model's texture provider (20 bytes: +0 the vtable 0x8206CCB4, +4 a
// std::vector of texture pointers; docs/functions/models.md,
// "TextureProvider::") and the vector's helpers as plain C++ over the guest
// layout. The vector (16 bytes, at the provider's +4): +0 the allocator
// (empty), +4 the first element, +8 the end of the elements, +12 the end of
// the storage; offsets below are the vector's. Counts are the originals'
// (byte differences shifted right as signed words: srawi).
//
// Storage comes from operator new and goes back with operator delete (the C
// runtime heap's plain C++, memory/c_runtime_heap.h), so the functions that
// allocate or free run natively only while --native_heap routes the game's
// heap to the allocation layer (the adapters' condition). The paths that
// never ran in play stay on the recompiled code: a function that would take
// one (_Xlen's length_error, std::bad_alloc and the new handler, free's
// error path for a block the layer didn't give, InsertN's copy_backward for
// a tail at least the count long, a memmove_s the C runtime's plain C++
// leaves to the original) returns nullopt with nothing changed, and its
// adapter runs the game's own function from the start. Adapters:
// src/hooks/models.cpp.

#pragma once

#include "models/xpr.h"

#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <optional>
#include <type_traits>
#include <vector>

namespace models {

constexpr uint32_t kTextureProviderVtable = 0x8206CCB4;
constexpr uint32_t kTextureProviderVector = 4;
constexpr uint32_t kTextureProviderSlots = 64;  // a count of -1
constexpr uint32_t kVectorFirst = 4;
constexpr uint32_t kVectorLast = 8;
constexpr uint32_t kVectorEnd = 12;
constexpr uint32_t kVectorMaxSize = 0x3FFFFFFF;

// What a function leaves in r3: `kept` when the original leaves the r3 it
// was given (the whole register), else `value`.
struct R3 {
  bool kept;
  uint32_t value;
};

// Whether TextureProvider::Allocate gives `count` pointers natively: no
// bad_alloc path (0xFFFFFFFF / count below 4), a size malloc takes, a
// process heap.
bool CanAllocatePointers(uint32_t count);

// sub_825942B8 TextureProvider::Allocate (std::allocator<T*>::allocate):
// operator new(4 x count). nullopt where the original must run.
std::optional<uint32_t> PointersAllocate(uint32_t count);

// sub_82594380 TextureProvider::UninitializedCopy: the words from `first` up
// to `last` copied to `destination` on (a null destination slot skipped);
// returns the destination's end.
uint32_t PointersUninitializedCopy(uint32_t first, uint32_t last,
                                   uint32_t destination);

// sub_82594570 TextureProvider::Reserve (std::vector<T*>::reserve).
std::optional<R3> PointersReserve(uint32_t vector, uint32_t count);

// sub_82590EF0 TextureProvider::InsertN (std::vector<T*>::_Insert_n):
// `count` copies of `value` inserted before `where`.
std::optional<R3> PointersInsertN(uint32_t vector, uint32_t where,
                                  uint32_t count, uint32_t value);

// sub_825947D0 TextureProvider::Assign (std::vector<T*>::assign): emptied,
// then `count` copies of `value`.
std::optional<R3> PointersAssign(uint32_t vector, uint32_t count,
                                 uint32_t value);

// sub_82590D68 TextureProvider::Clear (std::vector<T*>::clear): the end of
// the elements put back to the first; returns the first (r3).
uint32_t PointersClear(uint32_t vector);

// sub_82594850 TextureProvider::TextureProvider: the vtable, the vector
// emptied, then reserved and assigned `count` nulls (-1: 64). Returns the
// provider; nullopt where the original must run.
std::optional<uint32_t> TextureProviderConstruct(uint32_t provider,
                                                 int32_t count);

// sub_825943E0 TextureProvider::~TextureProvider: the vtable, the vector
// cleared, its storage freed, its three words = 0. Returns r3 (the storage);
// nullopt where the original must run.
std::optional<uint32_t> TextureProviderDestruct(uint32_t provider);

// --- The getters (the vtable's slots 3 and 5 to 10) ---

constexpr uint32_t kTextureProviderGet = 0x825946B8;  // slot 3, at vtable + 12

// sub_82594648 TextureProvider::At (std::vector<T*>::at): the address of
// element `index` (+4 + 4 x index); nullopt for _Xran's path (no storage, or
// the index not below the size: it throws, never seen in play), where the
// caller runs the original.
std::optional<uint32_t> PointersAt(uint32_t vector, uint32_t index);

// sub_825946B8 TextureProvider::Get (slot 3): 0 when the vector has no
// storage or `slot` isn't below its size, else the element (through At).
uint32_t TextureProviderGet(uint32_t provider, uint32_t slot);

// A guest call of `function` (r3, r4) from the frame at `frame` with the
// return address `lr`; its r3.
using ProviderCall = std::function<uint64_t(uint32_t function, uint32_t frame, uint32_t lr,
                                            uint64_t r3, uint64_t r4)>;

// The same call as the functions below take it: a reference to any callable
// of that shape (a ProviderCall, a lambda), not a copy, so a native caller
// passes its lambda without building a std::function per recording or
// texture. The callable must outlive the call it's passed to (a temporary
// lives to the end of its full expression, as ProviderGuestCall's).
class ProviderCallRef {
 public:
  template <typename F, typename = std::enable_if_t<
                            !std::is_same_v<std::remove_cvref_t<F>, ProviderCallRef>>>
  ProviderCallRef(F&& f)  // NOLINT: converts as `const ProviderCall&` did
      : object_(const_cast<void*>(static_cast<const void*>(std::addressof(f)))),
        invoke_(&Invoke<std::remove_reference_t<F>>) {}
  uint64_t operator()(uint32_t function, uint32_t frame, uint32_t lr, uint64_t r3,
                      uint64_t r4) const {
    return invoke_(object_, function, frame, lr, r3, r4);
  }

 private:
  template <typename F>
  static uint64_t Invoke(void* object, uint32_t function, uint32_t frame, uint32_t lr,
                         uint64_t r3, uint64_t r4) {
    return (*static_cast<F*>(object))(function, frame, lr, r3, r4);
  }
  void* object_;
  uint64_t (*invoke_)(void*, uint32_t, uint32_t, uint32_t, uint64_t, uint64_t);
};

// sub_825941D0 TextureProvider::GetXprTexture (slots 5 to 7): the provider's
// slot 3 with `slot` (TextureProviderGet when it's the game's, else through
// `call`); 0 gives 0, else XPR::GetTexture(it, `index`) (models::XprGetTexture;
// its diagnostics' wrap left out: a leaf; a model's own XPR, beside its
// provider, read through the owner the provider's words found). `sp` is the
// caller's r1 (the original's frame is 96 bytes below it).
uint64_t TextureProviderXprTexture(uint32_t provider, uint32_t slot,
                                   uint32_t index, uint32_t sp, ProviderCallRef call);

// sub_82594230 TextureProvider::FindXprTexture (slots 8 to 10, never seen in
// play): the same with XPR::FindTexture(it, `name`) (models::XprFindTexture,
// called directly as the original's bl).
uint64_t TextureProviderFindXprTexture(uint32_t provider, uint32_t slot,
                                       uint32_t name, uint32_t sp, ProviderCallRef call);

// Native callers of the provider's slot 3 and slots 5 to 7, calling the
// plain C++ above directly instead of through a guest call of the slot:
// TextureProviderGet when --native_models is on and `provider`'s vtable slot
// 3 holds it (as its adapter does), else nullopt (the caller makes its guest
// call).
std::optional<uint32_t> CallGet(uint32_t provider, uint32_t slot);
// TextureProviderXprTexture when `function` (the slot's target) is
// sub_825941D0 and --native_models is on (as its adapter does, `sp` the r1
// the guest call would have had, `call` its inner guest calls), else nullopt.
constexpr uint32_t kTextureProviderXprTexture = 0x825941D0;  // slots 5 to 7
constexpr uint32_t kTextureProviderFindXprTexture = 0x82594230;  // slots 8 to 10
std::optional<uint64_t> CallXprTexture(uint32_t function, uint32_t provider,
                                       uint32_t slot, uint32_t index, uint32_t sp,
                                       ProviderCallRef call);

// --- The provider's getters with plain loads ---
//
// A texture provider as its getters read it, kept on the host per thread:
// its vector's first and last words, the slots' storage found once, and per
// slot the word last seen there (as stored, the guest's order), the same in
// host order and the XPR table kept for that address (xpr.h). Nothing has to
// keep it up to date: ProviderAt compares the provider's words with the
// copy's and takes them again when they differ, and each slot read compares
// the storage's word with the one kept (a plain load, no byte swap) and
// takes it again (one swap, one table lookup) when it changed. So every
// writer of the slots (Set, ClearAll, the vector's helpers, the originals)
// is followed without being told, and the answers are always the ones the
// game's getters give on the words as they are now.
//
// Use: `models::Provider* p = models::ProviderAt(provider)` once for a
// shape or a draw; null where the caller keeps its existing path. Else
// p->GetXprTexture(slot, index) stands for a call of the provider's vtable
// slot 5, 6 or 7, p->Get(slot) for slot 3 and p->FindXprTexture(slot,
// name) for 8 to 10 (ProviderAt checked that they hold the game's
// functions), with no guest call: no flushes are made for one, as when the
// plain C++ answered before. The pointer stays good until the provider's
// vector words change (anything that stores to them, the guest calls among
// it: ask ProviderAt again after one) and for at least the next 4,096
// providers the thread asks for.

namespace provider_detail {

// A slot as last seen.
struct SlotEntry {
  uint32_t raw = 0;               // the storage's word as stored (guest order)
  uint32_t word = 0;              // the same in host order
  const XprTable* xpr = nullptr;  // the table kept for `word` (null for 0)
  bool known = false;             // whether `raw` was taken yet
};

}  // namespace provider_detail

class Provider {
 public:
  // TextureProvider::Get (slot 3): 0 when the vector has no storage or
  // `slot` isn't below its size, else the slot's word.
  [[gnu::always_inline]] uint32_t Get(uint32_t slot) const {
    if (first_ == 0 || !(slot < count_)) {
      return 0;
    }
    return Entry(slot).word;
  }

  // TextureProvider::GetXprTexture (slots 5 to 7): Get(slot); 0 gives 0,
  // else XPR::GetTexture(it, `index`), from the XPR's table while it holds
  // answers, else from its words (models::XprGetTexture).
  [[gnu::always_inline]] uint64_t GetXprTexture(uint32_t slot, uint32_t index) const {
    if (first_ == 0 || !(slot < count_)) {
      return 0;
    }
    const provider_detail::SlotEntry& e = Entry(slot);
    if (e.word == 0) {
      return 0;
    }
    if (e.xpr) [[likely]] {
      if (const XprEntries* entries = e.xpr->Entries()) [[likely]] {
        return entries->Texture(index);
      }
    }
    return XprGetTexture(e.word, index);
  }

  // TextureProvider::FindXprTexture (slots 8 to 10): Get(slot); 0 gives 0,
  // else XPR::FindTexture(it, `name`) (models::XprFindTexture).
  uint64_t FindXprTexture(uint32_t slot, uint32_t name) const;

 private:
  friend Provider* ProviderAt(uint32_t provider);

  // The slot's entry, taken again when its word changed.
  [[gnu::always_inline]] const provider_detail::SlotEntry& Entry(uint32_t slot) const {
    provider_detail::SlotEntry& e = slots_[slot];
    uint32_t raw;
    std::memcpy(&raw, storage_ + (slot << 2), 4);
    if (!e.known || raw != e.raw) [[unlikely]] {
      Take(e, raw);
    }
    return e;
  }
  static void Take(provider_detail::SlotEntry& e, uint32_t raw);
  // The vector's words taken: false where the copy can't answer (a size
  // past what it keeps, no plain storage for it).
  bool Sync(uint32_t first, uint32_t last);

  bool synced_ = false;
  uint32_t first_ = 0;
  uint32_t last_ = 0;
  uint32_t count_ = 0;                  // as the originals count it (srawi)
  const uint8_t* storage_ = nullptr;    // the slots' bytes (first's)
  mutable std::vector<provider_detail::SlotEntry> slots_;
};

// The calling thread's copy of the texture provider at `provider`, its
// words checked: null where it can't stand for the game's getters
// (--native_models off, the provider's words not plain or a host owner's,
// its vtable not 0x8206CCB4 or that vtable's slots 3 and 5 to 10 not the
// game's functions, a vector whose size the copy can't keep); the caller then
// keeps its existing path.
Provider* ProviderAt(uint32_t provider);

}  // namespace models
