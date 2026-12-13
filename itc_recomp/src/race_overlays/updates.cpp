// The car overlays' per-tick updates and two effects' recordings as hand
// ports of their lifted originals (race_overlays/updates.h). Each body is
// the lifted code's, statement for statement: the same registers, the same
// calls with the same arguments (every argument register, its return
// address and r31), the same float modes and operations, and the same
// loads and stores in the same order. What changes is how memory is
// reached: the stack frame is translated once (guest::PlainRange) and its
// words read and written there in the guest's order; the car overlays and
// their view (host objects since E5 step 4) are read and written through
// their host structs (a field in host order, a bytes field in the guest's)
// instead of the raw host-object path (memory::RawHandleLoad); everything
// else goes through guest.h as before. One exception to the loads' order: a
// quad's color, read four times in a row by the original with nothing able
// to change it between, is read once where that's sure (Memory::CopyColorFour).
// Calls to hand ports run what their entries run, in place (direct::), and
// the children's updates called by address go straight to the known
// classes' (direct::CallSlot), without building each call's Args.

#include "race_overlays/updates.h"

#include "guest.h"
#include "base/flags.h"
#include "base/fmadds.h"
#include "base/log.h"
#include "debug/frame_state_diff.h"
#include "lifted/entries.h"
#include "lifted/functions.h"
#include "lifted/names.h"
#include "lifted/originals.h"
#include "lifted/sdk.h"
#include "matrix_math/matrix_math.h"
#include "memory/host_copy.h"
#include "race_overlays/race_overlays.h"
#include "schema/camera_modes.h"
#include "schema/car_physics.h"
#include "schema/race_overlays.h"
#include "schema/scene_models.h"
#include "sprites/sprites.h"
#include "sprites/world_sprites.h"
#include "vehicle_accessors/vectors.h"
#include "vehicle_accessors/vehicle_accessors.h"

#include <simde/x86/sse4.1.h>

#include <bit>
#include <climits>
#include <cmath>
#include <cstring>

// A call by address or an entry's call passes every argument register, its
// return address and r31 (the per-object recorder's pairing key reads it),
// as the lifted code does.
#define LIFTED_ARGS(lr, r31) \
  lifted::Args { r1, r13, {r3, r4, r5, r6, r7, r8, r9, r10}, \
                 {f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12, f13}, {}, uint32_t(lr), \
                 uint32_t(r31) }

// Vec4::Transform's entry reads it (src/debug/frame_state_diff.cpp).
ITC_FLAG_DECLARE(bool, native_matrix_math);

namespace race_overlays::updates {

namespace {

// lvx's and stvx's byte swap: the lifted code's pshufb by VectorMaskL's
// first row (the 16 bytes reversed; every shuffle here takes that row). With
// SSSE3, that pshufb with the row as a constant; without it (the Windows
// build for older CPUs) the same permutation from SSE2's shuffles (the words
// reversed, then each word's halves and each half's bytes exchanged), as
// vector_helpers::ReverseBytesSse2, without first comparing the mask to
// learn its row.
[[gnu::always_inline]] inline simde__m128i ReverseBytes16(simde__m128i v) {
#if defined(__SSSE3__)
  return simde_mm_shuffle_epi8(
      v, simde_mm_set_epi8(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15));
#else
  v = simde_mm_shuffle_epi32(v, SIMDE_MM_SHUFFLE(0, 1, 2, 3));
  v = simde_mm_shufflelo_epi16(v, SIMDE_MM_SHUFFLE(2, 3, 0, 1));
  v = simde_mm_shufflehi_epi16(v, SIMDE_MM_SHUFFLE(2, 3, 0, 1));
  return simde_mm_or_si128(simde_mm_slli_epi16(v, 8), simde_mm_srli_epi16(v, 8));
#endif
}

// Which 4-byte words of a host type's struct are fields in host order (its
// layout's); the others are bytes fields, kept in the guest's order. Every
// field of the types read here is a 4-byte word at a 4-byte offset, so a
// 4-byte access at a 4-byte offset is either one field or none.
template <uint32_t Size>
struct HostWords {
  bool host[Size / 4] = {};
  bool words_only = true;
};
template <uint32_t Size>
constexpr HostWords<Size> HostWordsOf(const memory::Layout& layout) {
  HostWords<Size> t;
  for (uint32_t i = 0; i < layout.count; i++) {
    const memory::LayoutField& f = layout.fields[i];
    if (f.width != 4 || f.offset % 4 != 0 || f.offset + 4 > Size) {
      t.words_only = false;
    } else {
      t.host[f.offset / 4] = true;
    }
  }
  return t;
}
constexpr auto kOverlaysWords =
    HostWordsOf<schema::CarOverlays::kSize>(schema::kCarOverlaysLayout);
static_assert(kOverlaysWords.words_only);
constexpr auto kViewWords = HostWordsOf<schema::OverlayView::kSize>(schema::kOverlayViewLayout);
static_assert(kViewWords.words_only);
// Every word of a view is a host-order field (Memory::ViewWord reads them
// without asking).
static_assert(kViewWords.host[0] && kViewWords.host[1] && kViewWords.host[2] &&
              kViewWords.host[3]);

// A host object whose words are read by address: `base` its handle (0 for
// none). The handle is looked up at each access (memory::HandleOwn, inline),
// so a call that frees or moves it between accesses changes nothing.
struct HostObject {
  uint32_t base = 0;
  uint32_t size = 0;
  const memory::Layout* layout = nullptr;
  const bool* host = nullptr;

  // The host bytes of the 4-byte word at `address` when it lies in the
  // object and the handle is the object's own (a view's direct()), with
  // `*host_order` whether that word is a host-order field; else nullptr.
  uint8_t* Word(uint32_t address, bool* host_order) const {
    const uint32_t offset = address - base;
    if (offset >= size || (offset & 3) != 0) {
      return nullptr;
    }
    auto* object = static_cast<uint8_t*>(memory::HandleOwn(base, layout));
    if (object == nullptr) {
      return nullptr;
    }
    *host_order = host[offset / 4];
    return object + offset;
  }
};

// The lifted code's loads and stores: the stack frame's through its host
// bytes (found once: the calling thread's stack doesn't move while it runs),
// the car overlays' and the view's words through their host structs, the
// rest through guest.h. Each gives what guest.h's would.
struct Memory {
  uint8_t* stack;
  uint32_t stack_at;
  uint32_t stack_size;
  HostObject overlays;
  HostObject view;
  // The view's host struct, resolved once by SetView (nullptr when the view
  // isn't on its own handle: 0, or not a host view). Views are made and
  // freed only by RaceOverlays::Bind (CarOverlays::NewView and FreeView,
  // sub_82126660 and sub_82126570), never during an update, so its handle
  // entry can't change between SetView and the update's accesses: each
  // gives what view.Word's lookup at the access would.
  uint8_t* view_words = nullptr;

  Memory(uint64_t r1, uint32_t frame)
      : stack_at(uint32_t(r1) - frame), stack_size(frame) {
    stack = guest::PlainRange(stack_at, frame);
  }
  void SetOverlays(uint32_t at) {
    overlays = {at, schema::CarOverlays::kSize, &schema::kCarOverlaysLayout,
                kOverlaysWords.host};
  }
  void SetView(uint32_t at) {
    view = {at, schema::OverlayView::kSize, &schema::kOverlayViewLayout, kViewWords.host};
    view_words = static_cast<uint8_t*>(memory::HandleOwn(at, &schema::kOverlayViewLayout));
  }
  // The host bytes of the view's word at `address` (aligned, inside it,
  // the view resolved), host order; else nullptr (then the slow path's
  // checks, as before). A handle is neither the frame's, the heap's, the
  // image's nor the car overlays' (their own handle's span), so taking the
  // view's word ahead of those checks gives what they would.
  [[gnu::always_inline]] uint8_t* ViewWord(uint32_t address) const {
    const uint32_t offset = address - view.base;
    if (view_words != nullptr && offset < schema::OverlayView::kSize && (offset & 3) == 0) {
      return view_words + offset;
    }
    return nullptr;
  }

  [[gnu::always_inline]] uint8_t* Stack(uint32_t address, uint32_t width) const {
    const uint32_t offset = address - stack_at;
    if (stack != nullptr && offset < stack_size && stack_size - offset >= width) [[likely]] {
      return stack + offset;
    }
    return nullptr;
  }
  // Each object's range checked inline first: most accesses that aren't the
  // stack's are neither object's (the image's constants, the heap's
  // effects), and went through an out-of-line call to find that out. Word
  // gives nullptr outside its object, so skipping it there changes nothing.
  [[gnu::always_inline]] uint8_t* HostWord(uint32_t address, bool* host_order) const {
    if (address - overlays.base < overlays.size) {
      if (uint8_t* p = overlays.Word(address, host_order)) {
        return p;
      }
    }
    if (address - view.base < view.size) {
      return view.Word(address, host_order);
    }
    return nullptr;
  }

  // A quad's color: the 16 bytes at `from` stored four times from `to` (the
  // lifted code's 16 word loads and stores, `from`'s four words in turn
  // into each 16 bytes); returns the last word loaded, as the register
  // holds it after. When `to`'s 64 bytes are in the frame and `from`'s 16
  // are plain host bytes apart from them, the stores can't change what's
  // loaded, so `from` is read once and copied as it is (a load swapped and
  // stored swapped back is the same bytes); else word by word as before.
  uint32_t CopyColorFour(uint32_t from, uint32_t to) const {
    uint8_t* out = Stack(to, 64);
    const uint8_t* in = out != nullptr ? guest::PlainRange(from, 16) : nullptr;
    if (in != nullptr && (in + 16 <= out || out + 64 <= in)) [[likely]] {
      uint8_t color[16];
      std::memcpy(color, in, 16);
      for (uint32_t corner = 0; corner < 4; corner++) {
        std::memcpy(out + 16 * corner, color, 16);
      }
      uint32_t last;
      std::memcpy(&last, color + 12, 4);
      return __builtin_bswap32(last);
    }
    uint32_t word = 0;
    for (uint32_t corner = 0; corner < 4; corner++) {
      for (uint32_t k = 0; k < 4; k++) {
        word = LoadU32(from + 4 * k);
        StoreU32(to + 16 * corner + 4 * k, word);
      }
    }
    return word;
  }

  // Each access's frame path inline (most are the frame's), the rest out of
  // line: as calls, the frame's words had each paid for one.
  [[gnu::always_inline]] uint8_t LoadU8(uint32_t address) const {
    if (const uint8_t* p = Stack(address, 1)) {
      return *p;
    }
    return guest::LoadU8(address);
  }
  [[gnu::always_inline]] void StoreU8(uint32_t address, uint8_t value) const {
    if (uint8_t* p = Stack(address, 1)) {
      *p = value;
      return;
    }
    guest::StoreU8(address, value);
  }
  [[gnu::always_inline]] uint16_t LoadU16(uint32_t address) const {
    if (const uint8_t* p = Stack(address, 2)) {
      uint16_t v;
      std::memcpy(&v, p, 2);
      return __builtin_bswap16(v);
    }
    return guest::LoadU16(address);
  }
  [[gnu::always_inline]] void StoreU16(uint32_t address, uint16_t value) const {
    if (uint8_t* p = Stack(address, 2)) {
      const uint16_t v = __builtin_bswap16(value);
      std::memcpy(p, &v, 2);
      return;
    }
    guest::StoreU16(address, value);
  }
  [[gnu::always_inline]] uint32_t LoadU32(uint32_t address) const {
    if (const uint8_t* p = Stack(address, 4)) [[likely]] {
      uint32_t v;
      std::memcpy(&v, p, 4);
      return __builtin_bswap32(v);
    }
    // A heap word (the effects' pools, the most common load outside the
    // frame) inline, as guest::LoadU32 reads it: a heap address is neither
    // physical memory nor a handle, and can't be in either host object
    // (handles, 0x60000000 and up; HostWord gives nullptr for it).
    const uint32_t heap = address - memory::kHeapStart;
    if (heap < memory::kHeapBytes) [[likely]] {
      return __builtin_bswap32(
          *reinterpret_cast<const volatile uint32_t*>(memory::g_heap + heap));
    }
    if (const uint8_t* p = ViewWord(address)) {
      uint32_t v;
      std::memcpy(&v, p, 4);
      return v;
    }
    return LoadU32Other(address);
  }
  [[gnu::noinline]] uint32_t LoadU32Other(uint32_t address) const {
    // The image's words (its constants) before the host objects' checks,
    // which can't match them (the same argument as the heap's above), as
    // guest::LoadU32 reads them.
    const uint32_t image = address - memory::kImageStart;
    if (image < memory::kImageBytes) {
      return __builtin_bswap32(
          *reinterpret_cast<const volatile uint32_t*>(memory::g_image + image));
    }
    bool host_order;
    if (const uint8_t* p = HostWord(address, &host_order)) {
      uint32_t v;
      std::memcpy(&v, p, 4);
      return host_order ? v : __builtin_bswap32(v);
    }
    // The lone host-order words read by address from other host objects:
    // the viewports' (the current view's entries, the split) and the
    // vehicle's collision object's first contact (+240, inside the host
    // collision object block). One lookup gives what RawHandleLoad's overlay
    // would for such a word; anything else through guest.h as before.
    if (memory::IsHandle(address)) {
      uint32_t v;
      if (memory::LoadLoneWord(address, schema::kViewportsLayout,
                               &schema::kCollisionObjectBlockLayout, &v)) {
        return v;
      }
    }
    return guest::LoadU32(address);
  }
  [[gnu::always_inline]] void StoreU32(uint32_t address, uint32_t value) const {
    if (uint8_t* p = Stack(address, 4)) [[likely]] {
      guest::StoreU32At(p, value);
      return;
    }
    if (uint8_t* p = ViewWord(address)) {
      std::memcpy(p, &value, 4);
      return;
    }
    StoreU32Other(address, value);
  }
  [[gnu::noinline]] void StoreU32Other(uint32_t address, uint32_t value) const {
    bool host_order;
    if (uint8_t* p = HostWord(address, &host_order)) {
      const uint32_t v = host_order ? value : __builtin_bswap32(value);
      std::memcpy(p, &v, 4);
      return;
    }
    guest::StoreU32(address, value);
  }
  [[gnu::always_inline]] uint64_t LoadU64(uint32_t address) const {
    if (const uint8_t* p = Stack(address, 8)) [[likely]] {
      uint64_t v;
      std::memcpy(&v, p, 8);
      return __builtin_bswap64(v);
    }
    return LoadU64Other(address);
  }
  [[gnu::noinline]] static uint64_t LoadU64Other(uint32_t address) {
    return guest::LoadU64(address);
  }
  [[gnu::always_inline]] void StoreU64(uint32_t address, uint64_t value) const {
    if (uint8_t* p = Stack(address, 8)) [[likely]] {
      const uint64_t v = __builtin_bswap64(value);
      std::memcpy(p, &v, 8);
      return;
    }
    StoreU64Other(address, value);
  }
  [[gnu::noinline]] static void StoreU64Other(uint32_t address, uint64_t value) {
    guest::StoreU64(address, value);
  }
  // A vector access's 16 bytes (its address already rounded down to 16).
  [[gnu::always_inline]] uint8_t* Pointer(uint32_t address) const {
    if (uint8_t* p = Stack(address, 16)) [[likely]] {
      return p;
    }
    return PointerOther(address);
  }
  [[gnu::noinline]] static uint8_t* PointerOther(uint32_t address) {
    return guest::Pointer(address);
  }
};

// The hand ports this file calls, run as their entries run them
// (src/hooks/race_overlays.cpp, vehicle_accessors.cpp and sprites.cpp;
// Vec4::Transform's in src/debug/frame_state_diff.cpp): the same plain C++
// with the same arguments, the float mode set where the entry sets it, r3
// and f1 left as the entry leaves them (else as they were), and the same
// fallback to the original where a port declines, with the call's
// registers (`args`, built only then). Saves building each call's Args and
// the entry's register view (~100 calls a car a tick). The entries' flags
// aren't read by the dispatch table (lifted::RegisterEntry), and those
// these files call by name never were; an entry that reads its own flag
// (Vec4::Transform's --native_matrix_math) is followed here too.
namespace direct {

using lifted::ScalarFloatMode;

// CarOverlays::View (sub_82126550): r3 = the overlays, r4 = a slot.
[[gnu::always_inline]] inline void View(uint64_t& r3, uint64_t r4) {
  r3 = uint32_t(race_overlays::View(uint32_t(r3), uint32_t(r4)));
}
// CarOverlays::ViewportEntry (sub_821264A8): r4 = an index.
[[gnu::always_inline]] inline void ViewportEntry(uint64_t& r3, uint64_t r4) {
  r3 = uint32_t(race_overlays::ViewportEntry(uint32_t(r4)));
}
// OverlayView::SpeedKmh (sub_821268C0): r3 = a view; f1 the speed. The
// entry also leaves the view's vehicle in r3 (the original's tail call
// leaves it there), but every call here sets r3 again before reading it, so
// that load (a host object's field) is left out and r3 kept.
[[gnu::always_inline]] inline void SpeedKmh(uint64_t r3, double& f1) {
  ScalarFloatMode();
  f1 = double(race_overlays::SpeedKmh(uint32_t(r3)));
}
// OverlayView::RacerFlags (sub_82127178), RacerId (sub_82126AE0, sign
// extended), VehicleWord340 (sub_82126AB0): r3 = a view.
[[gnu::always_inline]] inline void RacerFlags(uint64_t& r3) {
  r3 = uint32_t(race_overlays::RacerFlags(uint32_t(r3)));
}
[[gnu::always_inline]] inline void RacerId(uint64_t& r3) {
  r3 = uint64_t(int64_t(race_overlays::RacerId(uint32_t(r3))));
}
[[gnu::always_inline]] inline void VehicleWord340(uint64_t& r3) {
  r3 = uint32_t(race_overlays::VehicleWord340(uint32_t(r3)));
}
// RaceOverlays::RaceMode (sub_82126D18).
[[gnu::always_inline]] inline void RaceMode(uint64_t& r3) {
  r3 = uint32_t(race_overlays::RaceMode());
}
// OverlayView::BodyPosition and BodyMatrixCopy (sub_82126F80,
// sub_82126FF0): r3 = out, r4 = the view; return out.
[[gnu::always_inline]] inline void BodyPosition(uint64_t& r3, uint64_t r4) {
  r3 = uint32_t(race_overlays::BodyPosition(uint32_t(r3), uint32_t(r4)));
}
[[gnu::always_inline]] inline void BodyMatrixCopy(uint64_t& r3, uint64_t r4) {
  r3 = uint32_t(race_overlays::BodyMatrixCopy(uint32_t(r3), uint32_t(r4)));
}
// OverlayView::ModelPoint (sub_82126ED0): r3 = out, r4 = the view, r5 = a
// point index; returns out, f1 as the original leaves it, the scalar float
// mode after.
[[gnu::always_inline]] inline void ModelPoint(uint64_t r1, uint64_t r13, uint64_t& r3,
                                              uint64_t r4, uint64_t r5, double& f1) {
  double f = f1;
  const uint32_t out =
      race_overlays::ModelPoint(uint32_t(r1), r13, uint32_t(r3), uint32_t(r4), r5, &f);
  ScalarFloatMode();
  r3 = out;
  f1 = f;
}
// OverlayView::ModelMatrix (sub_821270E8): r3 = out, r4 = the view; the
// original where the port declines.
template <class MakeArgs>
[[gnu::always_inline]] inline void ModelMatrix(uint64_t& r3, uint64_t r4, double& f1,
                                               MakeArgs&& args) {
  ScalarFloatMode();
  if (!race_overlays::ModelMatrix(uint32_t(r3), uint32_t(r4))) {
    const lifted::Result o = lifted::original::e821270E8(args());
    r3 = o.r3;
    f1 = o.f1;
  }
}
// ModelSprite::PlaceHidden (sub_82121560): r3 = the sprite, r4 = a position.
[[gnu::always_inline]] inline void ModelSpritePlaceHidden(uint64_t r3, uint64_t r4) {
  ScalarFloatMode();
  race_overlays::ModelSpritePlaceHidden(uint32_t(r3), uint32_t(r4));
}
// ModelSprite::Entry (sub_8211F300): r4 = a kind, r5 = an index.
[[gnu::always_inline]] inline void ModelSpriteEntry(uint64_t& r3, uint64_t r4, uint64_t r5) {
  r3 = uint32_t(race_overlays::ModelSpriteEntry(uint32_t(r4), uint32_t(r5)));
}
// CarOverlays::ModelSpriteKind (sub_82123188): r4 = a racer id.
[[gnu::always_inline]] inline void ModelSpriteKind(uint64_t& r3, uint64_t r4) {
  r3 = uint32_t(race_overlays::ModelSpriteKind(int32_t(uint32_t(r4))));
}
// Sparks::SetPosition (sub_8212DF90): r3 = the sparks, r4 = a position.
[[gnu::always_inline]] inline void SparksSetPosition(uint64_t r3, uint64_t r4) {
  ScalarFloatMode();
  race_overlays::SparksSetPosition(uint32_t(r3), uint32_t(r4));
}
// Sparks::UpdateStreak (sub_8212E660): r3 = the sparks, f1 = speed, r4 and
// r5 = a position by value, r6 = streaking, r8 = a mode; r3 and f1 the last
// rand() and RandomRange results.
[[gnu::always_inline]] inline void SparksUpdateStreak(uint64_t& r3, uint64_t r4, uint64_t r5,
                                                      uint64_t r6, uint64_t r8, double& f1) {
  ScalarFloatMode();
  const uint32_t position[4] = {uint32_t(r4 >> 32), uint32_t(r4), uint32_t(r5 >> 32),
                                uint32_t(r5)};
  uint32_t drawn = uint32_t(r3);
  double value = f1;
  race_overlays::SparksUpdateStreak(uint32_t(r3), f1, position, uint32_t(r6), uint32_t(r8),
                                    &drawn, &value);
  r3 = drawn;
  f1 = value;
}
// Sparks::Emit (sub_8212D818): r3 = the sparks, r4 = a position, r6 and r7 =
// a vector by value, f2 = strength; returns 1 or 0, f1 as the original
// leaves it; the original where the port declines.
template <class MakeArgs>
[[gnu::always_inline]] inline void SparksEmit(uint64_t& r3, uint64_t r4, uint64_t r6,
                                              uint64_t r7, double& f1, double f2,
                                              MakeArgs&& args) {
  ScalarFloatMode();
  const uint32_t vector[4] = {uint32_t(r6 >> 32), uint32_t(r6), uint32_t(r7 >> 32),
                              uint32_t(r7)};
  uint32_t result = 0;
  double last = f1;
  if (!race_overlays::SparksEmit(uint32_t(r3), uint32_t(r4), f2, vector, &result, &last)) {
    const lifted::Result o = lifted::original::e8212D818(args());
    r3 = o.r3;
    f1 = o.f1;
    return;
  }
  r3 = result;
  f1 = last;
}
// The racers' save flags and stages (sub_82126BB0, sub_82126CB0,
// sub_82126B50): r4 = a racer id.
[[gnu::always_inline]] inline void SaveFlag199FA(uint64_t& r3, uint64_t r4) {
  r3 = uint32_t(race_overlays::SaveFlag199FA(uint32_t(r4)));
}
[[gnu::always_inline]] inline void SaveFlag199F8Or199FC(uint64_t& r3, uint64_t r4) {
  r3 = uint32_t(race_overlays::SaveFlag199F8Or199FC(uint32_t(r4)));
}
[[gnu::always_inline]] inline void RacerInCurrentStage(uint64_t& r3, uint64_t r4) {
  r3 = uint32_t(race_overlays::RacerInCurrentStage(uint32_t(r4)));
}
// CarOverlays::MarkerKind (sub_82122EA8): r3 = the overlays, r4 = a racer
// id, r5 = a fallback.
[[gnu::always_inline]] inline void MarkerKind(uint64_t& r3, uint64_t r4, uint64_t r5) {
  r3 = uint32_t(race_overlays::MarkerKind(uint32_t(r3), int32_t(uint32_t(r4)), uint32_t(r5)));
}
// Marker::SetCameraPosition (sub_8212CE18): r3 = the marker, r4 = a
// position.
[[gnu::always_inline]] inline void MarkerSetCameraPosition(uint64_t r3, uint64_t r4) {
  ScalarFloatMode();
  race_overlays::MarkerSetCameraPosition(uint32_t(r3), uint32_t(r4));
}
// Marker::Set (sub_8212CCE0): r3 = the marker, r4 = a position, f1 = a
// distance, r6 = a view mode, r7 = a kind; returns 1.
[[gnu::always_inline]] inline void MarkerSet(uint64_t& r3, uint64_t r4, double f1, uint64_t r6,
                                             uint64_t r7) {
  ScalarFloatMode();
  r3 = race_overlays::MarkerSet(uint32_t(r3), uint32_t(r4), f1, uint32_t(r6), uint32_t(r7));
}
// The effects' updates (sub_82124EE0, sub_82125B60, sub_821251C0,
// sub_821252D0, sub_82125798): r3 = the overlays; their points in the
// originals' own stack frames below r1; the original where a port declines.
template <class MakeArgs>
[[gnu::always_inline]] inline void UpdateTrails(uint64_t r1, uint64_t& r3, double& f1,
                                                MakeArgs&& args) {
  ScalarFloatMode();
  if (!race_overlays::UpdateTrails(uint32_t(r3), uint32_t(r1) - 336 + 112)) {
    const lifted::Result o = lifted::original::e82124EE0(args());
    r3 = o.r3;
    f1 = o.f1;
  }
}
template <class MakeArgs>
[[gnu::always_inline]] inline void UpdateSmoke(uint64_t r1, uint64_t& r3, double& f1,
                                               MakeArgs&& args) {
  ScalarFloatMode();
  if (!race_overlays::UpdateSmoke(uint32_t(r3), uint32_t(r1) - 400)) {
    const lifted::Result o = lifted::original::e82125B60(args());
    r3 = o.r3;
    f1 = o.f1;
  }
}
[[gnu::always_inline]] inline void UpdateLightSprites(uint64_t r1, uint64_t r3) {
  ScalarFloatMode();
  race_overlays::UpdateLightSprites(uint32_t(r3), uint32_t(r1) - 256);
}
template <class MakeArgs>
[[gnu::always_inline]] inline void UpdateParticlesB(uint64_t r1, uint64_t& r3, double& f1,
                                                    MakeArgs&& args) {
  ScalarFloatMode();
  if (!race_overlays::UpdateParticlesB(uint32_t(r3), uint32_t(r1) - 256)) {
    const lifted::Result o = lifted::original::e821252D0(args());
    r3 = o.r3;
    f1 = o.f1;
  }
}
[[gnu::always_inline]] inline void UpdateParticlesC(uint64_t r1, uint64_t r3) {
  ScalarFloatMode();
  race_overlays::UpdateParticlesC(uint32_t(r3), uint32_t(r1) - 240);
}
// Contact::Object, Position and Strength (sub_820B8CC0, sub_820B8D00,
// sub_820B8D08): r3 = a contact.
[[gnu::always_inline]] inline void ContactObject(uint64_t& r3) {
  r3 = uint32_t(vehicle_accessors::ContactObject(uint32_t(r3)));
}
[[gnu::always_inline]] inline void ContactPosition(uint64_t& r3) {
  r3 = uint32_t(vehicle_accessors::ContactPosition(uint32_t(r3)));
}
[[gnu::always_inline]] inline void ContactStrength(uint64_t r3, double& f1) {
  ScalarFloatMode();
  f1 = double(vehicle_accessors::ContactStrength(uint32_t(r3)));
}
// DebugSwitchOff (sub_825C8388).
[[gnu::always_inline]] inline void DebugSwitchOff(uint64_t& r3) {
  r3 = uint32_t(vehicle_accessors::DebugSwitchOff());
}
// ScenePools::FindModel (sub_820C5D70): r3 = the scene's pools, r4 = a
// kind, r5 = an index.
[[gnu::always_inline]] inline void ScenePoolsFindModel(uint64_t& r3, uint64_t r4, uint64_t r5) {
  r3 = uint32_t(vehicle_accessors::ScenePoolsFindModel(uint32_t(r3), uint32_t(r4), uint32_t(r5)));
}
// Vec4::Copy (sub_822940E0): r3 = out, r4 = a vector.
[[gnu::always_inline]] inline void Vec4Copy(uint64_t r3, uint64_t r4) {
  ScalarFloatMode();
  vector_library::Vec4Copy(uint32_t(r3), uint32_t(r4));
}
// Vec4::Equal (sub_82123300): r3, r4 = two vectors; 1 when equal, else 0.
[[gnu::always_inline]] inline void Vec4Equal(uint64_t& r3, uint64_t r4) {
  ScalarFloatMode();
  float a[4], b[4];
  for (int i = 0; i < 4; i++) {
    a[i] = guest::LoadFloat(uint32_t(r3) + 4 * i);
    b[i] = guest::LoadFloat(uint32_t(r4) + 4 * i);
  }
  r3 = sprites::Equal4(a, b) ? 1 : 0;
}
// Vec4::Transform (sub_820AB560): r3 = out, r4 = a matrix, r5 = a vector;
// inside its diagnostics' wrap (--debug_hide, the frame state diff), the
// vector float mode after the native work, or the original without
// --native_matrix_math.
template <class MakeArgs>
[[gnu::always_inline]] inline void Vec4Transform(uint64_t& r3, uint64_t r4, uint64_t r5,
                                                 double& f1, MakeArgs&& args) {
  if (debug::IsHidden(0x820AB560)) {
    return;
  }
  debug::FrameStateDiff_Before();
  if (ITC_FLAG(native_matrix_math)) {
    matrix_math::Vec4Transform(uint32_t(r3), uint32_t(r4), uint32_t(r5));
    lifted::VectorFloatMode();
  } else {
    const lifted::Result o = lifted::original::e820AB560(args());
    r3 = o.r3;
    f1 = o.f1;
  }
  debug::FrameStateDiff_After("draw step part", 0x820AB560);
}
// SpriteList::Reset (sub_821298C0): r3 = a sprite list (500 sprites).
[[gnu::always_inline]] inline void SpriteListReset(uint64_t r3) {
  ScalarFloatMode();
  sprites::ResetSprites(uint32_t(r3), sprites::kListCorners);
}
// Overlay::LayerFor (sub_82126630): r4 = a camera pass index.
[[gnu::always_inline]] inline void LayerFor(uint64_t& r3, uint64_t r4) {
  r3 = sprites::LayerFor(uint32_t(r4));
}

// A call by address to a child's slot 3 or 4 (its reset or update) or the
// car overlays' slot 3 (CarOverlays::Reset): the entries the dispatch
// table holds at the children's known update addresses and at
// CarOverlays::Reset run as above, the lifted LightSprite::Update and
// ModelSprite::Update (the table's thunks for them pass these registers)
// called by name, and any other address through the table as before.
template <class MakeArgs>
[[gnu::always_inline]] inline void CallSlot(uint32_t target, uint64_t r1, uint64_t r13,
                                            uint64_t& r3, uint64_t r4, uint64_t r5,
                                            uint64_t r6, uint64_t r7, double& f1,
                                            MakeArgs&& args) {
  switch (target) {
    case 0x821292E8:  // Trail::Update
      ScalarFloatMode();
      if (!race_overlays::TrailUpdate(uint32_t(r3))) {
        const lifted::Result o = lifted::original::e821292E8(args());
        r3 = o.r3;
        f1 = o.f1;
      }
      return;
    case 0x8212AA78: {  // Smoke::Update
      ScalarFloatMode();
      uint32_t out = uint32_t(r3);
      if (!race_overlays::SmokeUpdate(uint32_t(r3), &out)) {
        const lifted::Result o = lifted::original::e8212AA78(args());
        r3 = o.r3;
        f1 = o.f1;
        return;
      }
      r3 = out;
      return;
    }
    case 0x8212B748:  // ParticlesB::Update
      ScalarFloatMode();
      if (!race_overlays::ParticlesBUpdate(uint32_t(r3))) {
        const lifted::Result o = lifted::original::e8212B748(args());
        r3 = o.r3;
        f1 = o.f1;
      }
      return;
    case 0x8212C2F0: {  // ParticlesC::Update
      ScalarFloatMode();
      uint32_t out = uint32_t(r3);
      if (!race_overlays::ParticlesCUpdate(uint32_t(r3), &out)) {
        const lifted::Result o = lifted::original::e8212C2F0(args());
        r3 = o.r3;
        f1 = o.f1;
        return;
      }
      r3 = out;
      return;
    }
    case 0x8212DDC8:  // Sparks::Update
      ScalarFloatMode();
      if (!race_overlays::SparksUpdate(uint32_t(r3))) {
        const lifted::Result o = lifted::original::e8212DDC8(args());
        r3 = o.r3;
        f1 = o.f1;
      }
      return;
    case 0x8212CBE0:  // Marker::Update
      ScalarFloatMode();
      race_overlays::MarkerUpdate(uint32_t(r3));
      return;
    case 0x8211E8C0: {  // LightSprite::Update (lifted)
      const lifted::Result o = lifted::f8211E8C0(r1, r13, r3, r4, r5, r6, r7, f1);
      r3 = o.r3;
      f1 = o.f1;
      return;
    }
    case 0x82121CC0: {  // ModelSprite::Update (lifted)
      const lifted::Result o = lifted::f82121CC0(r1, r13, r3, f1);
      r3 = o.r3;
      f1 = o.f1;
      return;
    }
    case 0x82123880: {  // CarOverlays::Reset
      double f = 0.0;
      const uint64_t out = race_overlays::CarOverlaysReset(uint32_t(r1), r13, uint32_t(r3), &f);
      ScalarFloatMode();
      r3 = out;
      f1 = f;
      return;
    }
    default: {
      const lifted::Result o = lifted::Call(target, args());
      r3 = o.r3;
      f1 = o.f1;
      return;
    }
  }
}

}  // namespace direct

}  // namespace


// sub_82123E48: the lifted original's body (the car overlays in r26).
lifted::Result UpdateModelSprites(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r6, uint64_t r7, uint64_t r8, double f1) {
  ITC_NATIVE_RUNNING("sub_82123E48 CarOverlays::UpdateModelSprites");
  uint64_t r4 = 0, r5 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r25 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f0 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0, f19 = 0.0, f20 = 0.0, f21 = 0.0, f22 = 0.0, f23 = 0.0, f24 = 0.0, f25 = 0.0, f26 = 0.0, f27 = 0.0, f28 = 0.0, f29 = 0.0, f30 = 0.0, f31 = 0.0;
  lifted::Vec v0{}, v3{}, v4{}, v5{}, v6{}, v7{}, v8{}, v9{}, v10{}, v11{}, v12{}, v13{};
  lifted::Cr cr0, cr6;
  uint8_t ca = 0, so = 0;
  lifted::Temp temp{};
  uint32_t ea{};
  // The frame (544 bytes below the caller's stack pointer) translated once.
  Memory m(r1, 544);
  m.SetOverlays(uint32_t(r3));
  r12 = 0;
  r12 = uint64_t(int64_t(int64_t(r1) + -64));
  ea = -544 + uint32_t(r1);
  m.StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  r26 = r3;
  r4 = m.LoadU32(uint32_t(r26) + 128);
  direct::View(r3, r4);
  r9 = uint64_t(int64_t(-2113929216));
  r31 = r3;
  r11 = uint64_t(int64_t(8));
  r10 = uint64_t(int64_t(int64_t(r1) + 156));
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r9) + 2608);
  f31 = double(temp.f32);
loc_82123E7C:
  lifted::ScalarFloatMode();
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r10) + 0, temp.u32);
  ca = uint32_t(r11) > 0;
  r11 = uint64_t(int64_t(int64_t(r11) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  r10 = uint64_t(int64_t(int64_t(r10) + 16));
  if (!cr0.lt) goto loc_82123E7C;
  r3 = r31;
  direct::DebugSwitchOff(r3);
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  if (!cr0.eq) goto loc_82124620;
  r9 = uint64_t(int64_t(-2113929216));
  r11 = uint64_t(int64_t(int64_t(r1) + 152));
  r10 = uint64_t(int64_t(9));
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r9) + 2612);
  f19 = double(temp.f32);
loc_82123EAC:
  lifted::ScalarFloatMode();
  temp.f32 = float(f19);
  m.StoreU32(uint32_t(r11) + -8, temp.u32);
  ca = uint32_t(r10) > 0;
  r10 = uint64_t(int64_t(int64_t(r10) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r10), 0, so);
  temp.f32 = float(f19);
  m.StoreU32(uint32_t(r11) + -4, temp.u32);
  temp.f32 = float(f19);
  m.StoreU32(uint32_t(r11) + 0, temp.u32);
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r11) + 4, temp.u32);
  r11 = uint64_t(int64_t(int64_t(r11) + 16));
  if (!cr0.eq) goto loc_82123EAC;
  r5 = uint64_t(int64_t(2));
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 80));
  direct::ModelPoint(r1, r13, r3, r4, r5, f1);
  r30 = r3;
  r5 = uint64_t(int64_t(6));
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 112));
  direct::ModelPoint(r1, r13, r3, r4, r5, f1);
  r11 = r3;
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r30) + 0);
  f0 = double(temp.f32);
  r5 = uint64_t(int64_t(2));
  temp.u32 = m.LoadU32(uint32_t(r30) + 4);
  f13 = double(temp.f32);
  r4 = r31;
  temp.u32 = m.LoadU32(uint32_t(r30) + 8);
  f12 = double(temp.f32);
  r3 = uint64_t(int64_t(int64_t(r1) + 80));
  temp.u32 = m.LoadU32(uint32_t(r11) + 0);
  f11 = double(temp.f32);
  f25 = double(float(f11 - f0));
  temp.u32 = m.LoadU32(uint32_t(r11) + 4);
  f10 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r11) + 8);
  f0 = double(temp.f32);
  f24 = double(float(f10 - f13));
  f23 = double(float(f0 - f12));
  direct::ModelPoint(r1, r13, r3, r4, r5, f1);
  r30 = r3;
  r5 = uint64_t(int64_t(0));
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 112));
  direct::ModelPoint(r1, r13, r3, r4, r5, f1);
  r11 = r3;
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r30) + 0);
  f0 = double(temp.f32);
  r5 = uint64_t(int64_t(2));
  temp.u32 = m.LoadU32(uint32_t(r30) + 4);
  f13 = double(temp.f32);
  r4 = r31;
  temp.u32 = m.LoadU32(uint32_t(r30) + 8);
  f12 = double(temp.f32);
  r3 = uint64_t(int64_t(int64_t(r1) + 80));
  temp.u32 = m.LoadU32(uint32_t(r11) + 0);
  f11 = double(temp.f32);
  f28 = double(float(f11 - f0));
  temp.u32 = m.LoadU32(uint32_t(r11) + 4);
  f10 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r11) + 8);
  f0 = double(temp.f32);
  f27 = double(float(f10 - f13));
  f26 = double(float(f0 - f12));
  direct::ModelPoint(r1, r13, r3, r4, r5, f1);
  r30 = r3;
  r5 = uint64_t(int64_t(3));
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 112));
  direct::ModelPoint(r1, r13, r3, r4, r5, f1);
  r11 = r3;
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r30) + 0);
  f0 = double(temp.f32);
  r4 = r31;
  temp.u32 = m.LoadU32(uint32_t(r30) + 4);
  f13 = double(temp.f32);
  r3 = uint64_t(int64_t(int64_t(r1) + 304));
  temp.u32 = m.LoadU32(uint32_t(r30) + 8);
  f12 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r11) + 0);
  f11 = double(temp.f32);
  f22 = double(float(f11 - f0));
  temp.u32 = m.LoadU32(uint32_t(r11) + 4);
  f10 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r11) + 8);
  f0 = double(temp.f32);
  f21 = double(float(f10 - f13));
  f20 = double(float(f0 - f12));
  direct::BodyMatrixCopy(r3, r4);
  r5 = uint64_t(int64_t(6));
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 112));
  direct::ModelPoint(r1, r13, r3, r4, r5, f1);
  r11 = r3;
  r10 = uint64_t(int64_t(-2113929216));
  lifted::ScalarFloatMode();
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 92, temp.u32);
  r5 = uint64_t(int64_t(int64_t(r1) + 80));
  r4 = uint64_t(int64_t(int64_t(r1) + 304));
  r3 = uint64_t(int64_t(int64_t(r1) + 144));
  temp.u32 = m.LoadU32(uint32_t(r11) + 0);
  f0 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r10) + 11340);
  f30 = double(temp.f32);
  f0 = double(float(f0 + f30));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 80, temp.u32);
  temp.u32 = m.LoadU32(uint32_t(r11) + 4);
  f0 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r11) + 8);
  f13 = double(temp.f32);
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 84, temp.u32);
  f0 = double(float(f13 + f30));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 88, temp.u32);
  direct::Vec4Transform(r3, r4, r5, f1, [&] { return LIFTED_ARGS(0x82124008, r31); });
  r11 = uint64_t(int64_t(-2113929216));
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r11) + 7140);
  f29 = double(temp.f32);
  r5 = uint64_t(int64_t(2));
  r4 = r31;
  f25 = double(float(f25 * f29));
  r3 = uint64_t(int64_t(int64_t(r1) + 112));
  f24 = double(float(f24 * f29));
  f23 = double(float(f23 * f29));
  direct::ModelPoint(r1, r13, r3, r4, r5, f1);
  r11 = r3;
  r5 = uint64_t(int64_t(int64_t(r1) + 80));
  lifted::ScalarFloatMode();
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 92, temp.u32);
  r4 = uint64_t(int64_t(int64_t(r1) + 304));
  r3 = uint64_t(int64_t(int64_t(r1) + 160));
  temp.u32 = m.LoadU32(uint32_t(r11) + 0);
  f13 = double(temp.f32);
  f13 = double(float(f13 + f30));
  temp.u32 = m.LoadU32(uint32_t(r11) + 4);
  f0 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r11) + 8);
  f12 = double(temp.f32);
  f0 = double(float(f0 + f24));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 84, temp.u32);
  f0 = double(float(f12 + f23));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 88, temp.u32);
  f13 = double(float(f13 + f25));
  temp.f32 = float(f13);
  m.StoreU32(uint32_t(r1) + 80, temp.u32);
  direct::Vec4Transform(r3, r4, r5, f1, [&] { return LIFTED_ARGS(0x8212406C, r31); });
  r5 = uint64_t(int64_t(2));
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 112));
  direct::ModelPoint(r1, r13, r3, r4, r5, f1);
  r11 = r3;
  r5 = uint64_t(int64_t(int64_t(r1) + 80));
  lifted::ScalarFloatMode();
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 92, temp.u32);
  r4 = uint64_t(int64_t(int64_t(r1) + 304));
  r3 = uint64_t(int64_t(int64_t(r1) + 176));
  temp.u32 = m.LoadU32(uint32_t(r11) + 0);
  f0 = double(temp.f32);
  f0 = double(float(f0 + f30));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 80, temp.u32);
  temp.u32 = m.LoadU32(uint32_t(r11) + 4);
  f0 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r11) + 8);
  f13 = double(temp.f32);
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 84, temp.u32);
  f0 = double(float(f13 - f30));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 88, temp.u32);
  direct::Vec4Transform(r3, r4, r5, f1, [&] { return LIFTED_ARGS(0x821240B4, r31); });
  r5 = uint64_t(int64_t(7));
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 112));
  direct::ModelPoint(r1, r13, r3, r4, r5, f1);
  r11 = r3;
  r5 = uint64_t(int64_t(int64_t(r1) + 80));
  lifted::ScalarFloatMode();
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 92, temp.u32);
  r4 = uint64_t(int64_t(int64_t(r1) + 304));
  r3 = uint64_t(int64_t(int64_t(r1) + 240));
  temp.u32 = m.LoadU32(uint32_t(r11) + 0);
  f0 = double(temp.f32);
  f0 = double(float(f0 - f30));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 80, temp.u32);
  temp.u32 = m.LoadU32(uint32_t(r11) + 4);
  f0 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r11) + 8);
  f13 = double(temp.f32);
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 84, temp.u32);
  f0 = double(float(f13 + f30));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 88, temp.u32);
  direct::Vec4Transform(r3, r4, r5, f1, [&] { return LIFTED_ARGS(0x821240FC, r31); });
  r5 = uint64_t(int64_t(3));
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 112));
  direct::ModelPoint(r1, r13, r3, r4, r5, f1);
  r11 = r3;
  r5 = uint64_t(int64_t(int64_t(r1) + 80));
  lifted::ScalarFloatMode();
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 92, temp.u32);
  r4 = uint64_t(int64_t(int64_t(r1) + 304));
  r3 = uint64_t(int64_t(int64_t(r1) + 256));
  temp.u32 = m.LoadU32(uint32_t(r11) + 0);
  f13 = double(temp.f32);
  f13 = double(float(f13 - f30));
  temp.u32 = m.LoadU32(uint32_t(r11) + 4);
  f0 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r11) + 8);
  f12 = double(temp.f32);
  f0 = double(float(f0 + f24));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 84, temp.u32);
  f0 = double(float(f12 + f23));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 88, temp.u32);
  f13 = double(float(f13 + f25));
  temp.f32 = float(f13);
  m.StoreU32(uint32_t(r1) + 80, temp.u32);
  direct::Vec4Transform(r3, r4, r5, f1, [&] { return LIFTED_ARGS(0x8212414C, r31); });
  r5 = uint64_t(int64_t(3));
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 112));
  direct::ModelPoint(r1, r13, r3, r4, r5, f1);
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r3) + 0);
  f0 = double(temp.f32);
  f0 = double(float(f0 - f30));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 80, temp.u32);
  temp.u32 = m.LoadU32(uint32_t(r3) + 4);
  f0 = double(temp.f32);
  r5 = uint64_t(int64_t(int64_t(r1) + 80));
  temp.u32 = m.LoadU32(uint32_t(r3) + 8);
  f13 = double(temp.f32);
  r4 = uint64_t(int64_t(int64_t(r1) + 304));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 84, temp.u32);
  r3 = uint64_t(int64_t(int64_t(r1) + 272));
  f0 = double(float(f13 - f30));
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 92, temp.u32);
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 88, temp.u32);
  direct::Vec4Transform(r3, r4, r5, f1, [&] { return LIFTED_ARGS(0x82124190, r31); });
  r5 = uint64_t(int64_t(6));
  lifted::ScalarFloatMode();
  f22 = double(float(f22 * f29));
  r4 = r31;
  f21 = double(float(f21 * f29));
  r3 = uint64_t(int64_t(int64_t(r1) + 112));
  f29 = double(float(f20 * f29));
  direct::ModelPoint(r1, r13, r3, r4, r5, f1);
  r11 = r3;
  r5 = uint64_t(int64_t(int64_t(r1) + 80));
  lifted::ScalarFloatMode();
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 92, temp.u32);
  r4 = uint64_t(int64_t(int64_t(r1) + 304));
  r3 = uint64_t(int64_t(int64_t(r1) + 192));
  temp.u32 = m.LoadU32(uint32_t(r11) + 8);
  f13 = double(temp.f32);
  f13 = double(float(f13 + f30));
  temp.u32 = m.LoadU32(uint32_t(r11) + 0);
  f0 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r11) + 4);
  f12 = double(temp.f32);
  f0 = double(float(f0 + f22));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 80, temp.u32);
  f0 = double(float(f12 + f21));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 84, temp.u32);
  f0 = double(float(f13 + f29));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 88, temp.u32);
  direct::Vec4Transform(r3, r4, r5, f1, [&] { return LIFTED_ARGS(0x821241EC, r31); });
  r5 = uint64_t(int64_t(2));
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 112));
  direct::ModelPoint(r1, r13, r3, r4, r5, f1);
  r11 = r3;
  r5 = uint64_t(int64_t(int64_t(r1) + 80));
  lifted::ScalarFloatMode();
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 92, temp.u32);
  r4 = uint64_t(int64_t(int64_t(r1) + 304));
  r3 = uint64_t(int64_t(int64_t(r1) + 208));
  temp.u32 = m.LoadU32(uint32_t(r11) + 0);
  f0 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r11) + 4);
  f13 = double(temp.f32);
  f0 = double(float(f0 + f25));
  temp.u32 = m.LoadU32(uint32_t(r11) + 8);
  f12 = double(temp.f32);
  f13 = double(float(f13 + f24));
  f12 = double(float(f12 + f23));
  f0 = double(float(f0 + f22));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 80, temp.u32);
  f0 = double(float(f13 + f21));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 84, temp.u32);
  f0 = double(float(f12 + f29));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 88, temp.u32);
  direct::Vec4Transform(r3, r4, r5, f1, [&] { return LIFTED_ARGS(0x82124244, r31); });
  r5 = uint64_t(int64_t(2));
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 112));
  direct::ModelPoint(r1, r13, r3, r4, r5, f1);
  r11 = r3;
  r5 = uint64_t(int64_t(int64_t(r1) + 80));
  lifted::ScalarFloatMode();
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 92, temp.u32);
  r4 = uint64_t(int64_t(int64_t(r1) + 304));
  r3 = uint64_t(int64_t(int64_t(r1) + 224));
  temp.u32 = m.LoadU32(uint32_t(r11) + 8);
  f13 = double(temp.f32);
  f13 = double(float(f13 - f30));
  temp.u32 = m.LoadU32(uint32_t(r11) + 0);
  f0 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r11) + 4);
  f12 = double(temp.f32);
  f0 = double(float(f0 + f22));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 80, temp.u32);
  f0 = double(float(f12 + f21));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 84, temp.u32);
  f0 = double(float(f13 + f29));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 88, temp.u32);
  direct::Vec4Transform(r3, r4, r5, f1, [&] { return LIFTED_ARGS(0x82124294, r31); });
  r9 = uint64_t(int64_t(int64_t(r1) + 160));
  lifted::ScalarFloatMode();
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 140, temp.u32);
  r11 = uint64_t(int64_t(-2113929216));
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 108, temp.u32);
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 300, temp.u32);
  r10 = uint64_t(int64_t(int64_t(r1) + 112));
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 124, temp.u32);
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 92, temp.u32);
  ea = (uint32_t(r9)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v12.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r9 = uint64_t(int64_t(int64_t(r1) + 256));
  temp.u32 = m.LoadU32(uint32_t(r11) + 10768);
  f12 = double(temp.f32);
  r11 = uint64_t(int64_t(int64_t(r1) + 144));
  f0 = double(float(f28 * f12));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 128, temp.u32);
  f13 = double(float(f27 * f12));
  temp.f32 = float(f13);
  m.StoreU32(uint32_t(r1) + 132, temp.u32);
  f12 = double(float(f26 * f12));
  temp.f32 = float(f12);
  m.StoreU32(uint32_t(r1) + 136, temp.u32);
  ea = (uint32_t(r9)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v11.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r9 = uint64_t(int64_t(int64_t(r1) + 176));
  ea = (uint32_t(r11)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v0.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r11 = uint64_t(int64_t(int64_t(r1) + 128));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 96, temp.u32);
  temp.f32 = float(f13);
  m.StoreU32(uint32_t(r1) + 100, temp.u32);
  temp.f32 = float(f12);
  m.StoreU32(uint32_t(r1) + 104, temp.u32);
  ea = (uint32_t(r9)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v10.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r9 = uint64_t(int64_t(int64_t(r1) + 240));
  ea = (uint32_t(r11)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v13.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r11 = uint64_t(int64_t(-2113929216));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 128, temp.u32);
  lifted::VectorFloatMode();
  simde_mm_store_ps(v0.f32, simde_mm_add_ps(simde_mm_load_ps(v0.f32), simde_mm_load_ps(v13.f32)));
  lifted::ScalarFloatMode();
  temp.f32 = float(f13);
  m.StoreU32(uint32_t(r1) + 132, temp.u32);
  simde_mm_store_si128((simde__m128i*)v13.u32, simde_mm_set1_epi32(int(0x1)));
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 140, temp.u32);
  ea = (uint32_t(r9)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v9.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r9 = uint64_t(int64_t(int64_t(r1) + 272));
  temp.f32 = float(f12);
  m.StoreU32(uint32_t(r1) + 136, temp.u32);
  temp.u32 = m.LoadU32(uint32_t(r11) + 10772);
  f9 = double(temp.f32);
  r11 = uint64_t(int64_t(int64_t(r1) + 128));
  f11 = double(float(f28 * f9));
  f10 = double(float(f27 * f9));
  ea = (uint32_t(r9)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v8.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r9 = uint64_t(int64_t(int64_t(r1) + 192));
  f9 = double(float(f26 * f9));
  ea = (uint32_t(r9)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v7.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r9 = uint64_t(int64_t(int64_t(r1) + 208));
  ea = (uint32_t(r9)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v6.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r9 = uint64_t(int64_t(int64_t(r1) + 224));
  ea = (uint32_t(r9)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v5.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r9 = uint64_t(int64_t(int64_t(r1) + 128));
  ea = (uint32_t(r9)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v4.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r9 = uint64_t(int64_t(int64_t(r1) + 96));
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 140, temp.u32);
  ea = (uint32_t(r9)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v3.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r9 = uint64_t(int64_t(int64_t(r1) + 144));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 96, temp.u32);
  lifted::VectorFloatMode();
  simde_mm_store_ps(v9.f32, simde_mm_add_ps(simde_mm_load_ps(v9.f32), simde_mm_load_ps(v3.f32)));
  lifted::ScalarFloatMode();
  temp.f32 = float(f13);
  m.StoreU32(uint32_t(r1) + 100, temp.u32);
  temp.f32 = float(f12);
  m.StoreU32(uint32_t(r1) + 104, temp.u32);
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 108, temp.u32);
  ea = (uint32_t(r9)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v0.u8)));
  r9 = uint64_t(int64_t(int64_t(r1) + 96));
  lifted::VectorFloatMode();
  simde_mm_store_ps(v0.f32, simde_mm_add_ps(simde_mm_load_ps(v10.f32), simde_mm_load_ps(v4.f32)));
  ea = (uint32_t(r9)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v10.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r9 = uint64_t(int64_t(-2113929216));
  lifted::ScalarFloatMode();
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 108, temp.u32);
  lifted::VectorFloatMode();
  simde_mm_store_ps(v10.f32, simde_mm_add_ps(simde_mm_load_ps(v8.f32), simde_mm_load_ps(v10.f32)));
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r9) + 10812);
  f0 = double(temp.f32);
  f13 = double(float(f28 * f0));
  temp.f32 = float(f13);
  m.StoreU32(uint32_t(r1) + 96, temp.u32);
  f13 = double(float(f27 * f0));
  temp.f32 = float(f13);
  m.StoreU32(uint32_t(r1) + 100, temp.u32);
  f0 = double(float(f26 * f0));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 104, temp.u32);
  r9 = uint64_t(int64_t(int64_t(r1) + 96));
  ea = (uint32_t(r9)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v8.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r9 = uint64_t(int64_t(int64_t(r1) + 176));
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 108, temp.u32);
  lifted::VectorFloatMode();
  simde_mm_store_ps(v8.f32, simde_mm_add_ps(simde_mm_load_ps(v6.f32), simde_mm_load_ps(v8.f32)));
  ea = (uint32_t(r9)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v0.u8)));
  r9 = uint64_t(int64_t(int64_t(r1) + 240));
  ea = (uint32_t(r9)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v9.u8)));
  r9 = uint64_t(int64_t(int64_t(r1) + 272));
  lifted::ScalarFloatMode();
  temp.f32 = float(f11);
  m.StoreU32(uint32_t(r1) + 288, temp.u32);
  temp.f32 = float(f10);
  m.StoreU32(uint32_t(r1) + 292, temp.u32);
  temp.f32 = float(f9);
  m.StoreU32(uint32_t(r1) + 296, temp.u32);
  temp.f32 = float(f11);
  m.StoreU32(uint32_t(r1) + 112, temp.u32);
  ea = (uint32_t(r9)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v10.u8)));
  r9 = uint64_t(int64_t(int64_t(r1) + 208));
  temp.f32 = float(f10);
  m.StoreU32(uint32_t(r1) + 116, temp.u32);
  temp.f32 = float(f9);
  m.StoreU32(uint32_t(r1) + 120, temp.u32);
  temp.f32 = float(f11);
  m.StoreU32(uint32_t(r1) + 80, temp.u32);
  temp.f32 = float(f10);
  m.StoreU32(uint32_t(r1) + 84, temp.u32);
  ea = (uint32_t(r9)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v8.u8)));
  r9 = uint64_t(int64_t(int64_t(r1) + 288));
  temp.f32 = float(f9);
  m.StoreU32(uint32_t(r1) + 88, temp.u32);
  temp.f32 = float(f11);
  m.StoreU32(uint32_t(r1) + 96, temp.u32);
  temp.f32 = float(f10);
  m.StoreU32(uint32_t(r1) + 100, temp.u32);
  temp.f32 = float(f9);
  m.StoreU32(uint32_t(r1) + 104, temp.u32);
  ea = (uint32_t(r9)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v0.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r9 = uint64_t(int64_t(int64_t(r1) + 112));
  lifted::VectorFloatMode();
  simde_mm_store_ps(v0.f32, simde_mm_add_ps(simde_mm_load_ps(v12.f32), simde_mm_load_ps(v0.f32)));
  ea = (uint32_t(r9)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v10.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r9 = uint64_t(int64_t(int64_t(r1) + 80));
  simde_mm_store_ps(v11.f32, simde_mm_add_ps(simde_mm_load_ps(v11.f32), simde_mm_load_ps(v10.f32)));
  ea = (uint32_t(r9)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v12.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r9 = uint64_t(int64_t(int64_t(r1) + 96));
  simde_mm_store_ps(v12.f32, simde_mm_add_ps(simde_mm_load_ps(v7.f32), simde_mm_load_ps(v12.f32)));
  ea = (uint32_t(r9)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v10.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r9 = uint64_t(int64_t(int64_t(r1) + 160));
  simde_mm_store_ps(v10.f32, simde_mm_add_ps(simde_mm_load_ps(v5.f32), simde_mm_load_ps(v10.f32)));
  ea = (uint32_t(r9)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v0.u8)));
  r9 = uint64_t(int64_t(int64_t(r1) + 256));
  ea = (uint32_t(r9)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v11.u8)));
  r8 = uint64_t(int64_t(int64_t(r1) + 192));
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r1) + 160);
  f13 = double(temp.f32);
  lifted::VectorFloatMode();
  simde_mm_store_ps(v11.f32, simde_mm_mul_ps(simde_mm_cvtepi32_ps(simde_mm_load_si128((simde__m128i*)v13.u32)), simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x3F000000)))));
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r1) + 256);
  f0 = double(temp.f32);
  f0 = double(float(f13 - f0));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 128, temp.u32);
  temp.u32 = m.LoadU32(uint32_t(r1) + 164);
  f13 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r1) + 260);
  f0 = double(temp.f32);
  f0 = double(float(f13 - f0));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 132, temp.u32);
  temp.u32 = m.LoadU32(uint32_t(r1) + 264);
  f0 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r1) + 168);
  f13 = double(temp.f32);
  f0 = double(float(f13 - f0));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 136, temp.u32);
  r9 = m.LoadU64(uint32_t(r11) + 0);
  ea = (uint32_t(r8)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v12.u8)));
  r11 = m.LoadU64(uint32_t(r11) + 8);
  r8 = uint64_t(int64_t(int64_t(r1) + 224));
  simde_mm_store_si128((simde__m128i*)v12.u32, simde_mm_set1_epi32(int(0x0)));
  m.StoreU64(uint32_t(r10) + 0, r9);
  m.StoreU64(uint32_t(r10) + 8, r11);
  r11 = uint64_t(int64_t(int64_t(r1) + 128));
  ea = (uint32_t(r8)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v10.u8)));
  ea = (uint32_t(r11)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v0.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r11 = uint64_t(int64_t(int64_t(r1) + 80));
  lifted::VectorFloatMode();
  simde_mm_store_ps(v0.f32, simde_mm_dp_ps(simde_mm_load_ps(v0.f32), simde_mm_load_ps(v0.f32), 0xEF));
  simde_mm_store_ps(v13.f32, simde_mm_div_ps(simde_mm_set1_ps(1), simde_mm_sqrt_ps(simde_mm_load_ps(v0.f32))));
  simde_mm_store_ps(v10.f32, simde_mm_mul_ps(simde_mm_load_ps(v0.f32), simde_mm_load_ps(v11.f32)));
  simde_mm_store_ps(v12.f32, simde_mm_cmpeq_ps(simde_mm_load_ps(v0.f32), simde_mm_load_ps(v12.f32)));
  simde_mm_store_ps(v9.f32, simde_mm_mul_ps(simde_mm_load_ps(v13.f32), simde_mm_load_ps(v13.f32)));
  simde_mm_store_ps(v11.f32, simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(simde_mm_load_ps(v10.f32), simde_mm_load_ps(v9.f32)), simde_mm_load_ps(v11.f32)), simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000)))));
  simde_mm_store_ps(v13.f32, simde_mm_add_ps(simde_mm_mul_ps(simde_mm_load_ps(v13.f32), simde_mm_load_ps(v11.f32)), simde_mm_load_ps(v13.f32)));
  simde_mm_store_ps(v13.f32, simde_mm_mul_ps(simde_mm_load_ps(v0.f32), simde_mm_load_ps(v13.f32)));
  simde_mm_store_si128((simde__m128i*)v12.u8, simde_mm_or_si128(simde_mm_andnot_si128(simde_mm_load_si128((simde__m128i*)v12.u8), simde_mm_load_si128((simde__m128i*)v13.u8)), simde_mm_and_si128(simde_mm_load_si128((simde__m128i*)v12.u8), simde_mm_load_si128((simde__m128i*)v0.u8))));
  ea = (uint32_t(r11)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v12.u8)));
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r1) + 80);
  f0 = double(temp.f32);
  cr6 = lifted::CompareFloat(f0, f19);
  if (!cr6.eq) goto loc_8212451C;
  r11 = uint64_t(int64_t(int64_t(r1) + 80));
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 80, temp.u32);
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 84, temp.u32);
  r10 = uint64_t(int64_t(int64_t(r1) + 112));
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 88, temp.u32);
  temp.f32 = float(f19);
  m.StoreU32(uint32_t(r1) + 92, temp.u32);
  r9 = m.LoadU64(uint32_t(r11) + 0);
  r11 = m.LoadU64(uint32_t(r11) + 8);
  m.StoreU64(uint32_t(r10) + 0, r9);
  m.StoreU64(uint32_t(r10) + 8, r11);
loc_8212451C:
  r29 = uint64_t(int64_t(0));
  r27 = uint64_t(int64_t(int64_t(r1) + 144));
  r25 = uint64_t(int64_t(int64_t(r26) + 396));
loc_82124528:
  r28 = m.LoadU32(uint32_t(r25) + 0);
  cr0 = lifted::Compare<uint32_t>(uint32_t(r28), 0, so);
  if (cr0.eq) goto loc_8212460C;
  r3 = r26;
  r4 = m.LoadU32(uint32_t(r26) + 836);
  direct::ModelSpriteKind(r3, r4);
  r30 = r3;
  r3 = r31;
  direct::RacerFlags(r3);
  r11 = __builtin_rotateleft64(uint32_t(r3) | (r3 << 32), 0) & 0x2;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  r11 = m.LoadU32(uint32_t(r26) + 820);
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  if (cr0.eq) goto loc_82124584;
  if (!cr6.eq) goto loc_8212456C;
  r11 = m.LoadU32(uint32_t(r26) + 828);
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  if (cr6.eq) goto loc_82124594;
loc_8212456C:
  r3 = r31;
  r4 = m.LoadU32(uint32_t(r26) + 836);
  direct::RacerInCurrentStage(r3, r4);
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  if (!cr0.eq) goto loc_82124598;
  goto loc_82124594;
loc_82124584:
  if (!cr6.eq) goto loc_82124598;
  r11 = m.LoadU32(uint32_t(r26) + 828);
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  if (!cr6.eq) goto loc_82124598;
loc_82124594:
  r30 = uint64_t(int64_t(0));
loc_82124598:
  r11 = m.LoadU32(uint32_t(r26) + 128);
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  if (cr6.lt) goto loc_821245B8;
  r3 = r31;
  direct::RacerFlags(r3);
  r11 = uint32_t(r3) & 0x1;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  if (cr0.eq) goto loc_821245B8;
  r30 = uint64_t(int64_t(0));
loc_821245B8:
  r5 = r29;
  r4 = r30;
  r3 = r28;
  direct::ModelSpriteEntry(r3, r4, r5);
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  if (cr0.eq) goto loc_82124600;
  r3 = r31;
  r3 = lifted::f82127188(r1, r13, r3);
  r10 = r3;
  r8 = r29;
  r9 = m.LoadU32(uint32_t(r26) + 836);
  r7 = r30;
  r5 = m.LoadU64(uint32_t(r1) + 112);
  r4 = r27;
  r6 = m.LoadU64(uint32_t(r1) + 120);
  r3 = r28;
  r3 = lifted::f82121760(r1, r13, r3, r4, r5, r6, r7, r8, r9, r10);
  goto loc_8212460C;
loc_82124600:
  r4 = r27;
  r3 = r28;
  direct::ModelSpritePlaceHidden(r3, r4);
loc_8212460C:
  r29 = uint64_t(int64_t(int64_t(r29) + 1));
  r25 = uint64_t(int64_t(int64_t(r25) + 4));
  r27 = uint64_t(int64_t(int64_t(r27) + 16));
  cr6 = lifted::Compare<uint32_t>(uint32_t(r29), 9, so);
  if (cr6.lt) goto loc_82124528;
loc_82124620:
  r1 = uint64_t(int64_t(int64_t(r1) + 544));
  r12 = uint64_t(int64_t(int64_t(r1) + -64));
  return {r3, f1};
}

namespace {

// sub_82123A80 CarOverlays::UpdateMarker: the lifted original's body (the
// car overlays in r31, its view in slot +128 in r30, the view in slot 0 in
// r25, the marker (+376) in r26), with its calls to hand ports made
// directly. Its only caller in play is UpdateEffects, once a car a tick.
lifted::Result UpdateMarker(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, double f1) {
  ITC_NATIVE_RUNNING("sub_82123A80 CarOverlays::UpdateMarker");
  uint64_t r4 = 0, r5 = 0, r10 = 0, r11 = 0, r12 = 0, r25 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f0 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0, f28 = 0.0, f29 = 0.0, f30 = 0.0, f31 = 0.0;
  lifted::Vec v0{}, v9{}, v10{}, v11{}, v12{}, v13{};
  lifted::Cr cr0, cr6;
  uint8_t so = 0;
  lifted::Temp temp{};
  uint32_t ea{};
  // The frame (256 bytes below the caller's stack pointer) translated once.
  Memory m(r1, 256);
  m.SetOverlays(uint32_t(r3));
  r12 = 0;
  r12 = uint64_t(int64_t(int64_t(r1) + -64));
  ea = -256 + uint32_t(r1);
  m.StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  r31 = r3;
  r4 = m.LoadU32(uint32_t(r31) + 128);
  direct::View(r3, r4);
  r30 = r3;
  m.SetView(uint32_t(r30));
  r4 = uint64_t(int64_t(0));
  r3 = r31;
  direct::View(r3, r4);
  r11 = uint64_t(int64_t(-2113929216));
  r27 = uint64_t(int64_t(0));
  r25 = r3;
  r3 = r30;
  r28 = r27;
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r11) + 2608);
  f31 = double(temp.f32);
  r11 = uint64_t(int64_t(-2113929216));
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 124, temp.u32);
  m.StoreU32(uint32_t(r31) + 816, uint32_t(r27));
  temp.u32 = m.LoadU32(uint32_t(r11) + 2612);
  f28 = double(temp.f32);
  direct::DebugSwitchOff(r3);
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  if (!cr0.eq) goto loc_82123E38;
  r11 = m.LoadU32(uint32_t(r31) + 784);
  lifted::ScalarFloatMode();
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 108, temp.u32);
  r26 = m.LoadU32(uint32_t(r31) + 376);
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  if (!cr6.eq) goto loc_82123BEC;
  r4 = r30;
  r3 = uint64_t(int64_t(int64_t(r1) + 128));
  direct::BodyPosition(r3, r4);
  r11 = uint64_t(int64_t(-2106851328));
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r3) + 0);
  f13 = double(temp.f32);
  r29 = uint64_t(int64_t(int64_t(r11) + -21504));
  temp.u32 = m.LoadU32(uint32_t(r3) + 4);
  f12 = double(temp.f32);
  r11 = uint64_t(int64_t(464));
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 92, temp.u32);
  temp.u32 = m.LoadU32(uint32_t(r29) + 400);
  f0 = double(temp.f32);
  f0 = double(float(f13 - f0));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 80, temp.u32);
  temp.u32 = m.LoadU32(uint32_t(r29) + 404);
  f0 = double(temp.f32);
  f0 = double(float(f12 - f0));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 84, temp.u32);
  temp.u32 = m.LoadU32(uint32_t(r3) + 8);
  f13 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r29) + 408);
  f0 = double(temp.f32);
  f0 = double(float(f13 - f0));
  ea = (uint32_t(r11) + uint32_t(r29)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v0.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 88, temp.u32);
  r11 = uint64_t(int64_t(int64_t(r1) + 80));
  ea = (uint32_t(r11)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v13.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r11 = uint64_t(int64_t(int64_t(r1) + 80));
  lifted::VectorFloatMode();
  simde_mm_store_ps(v0.f32, simde_mm_dp_ps(simde_mm_load_ps(v13.f32), simde_mm_load_ps(v0.f32), 0xEF));
  ea = (uint32_t(r11)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v0.u8)));
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r1) + 80);
  f0 = double(temp.f32);
  cr6 = lifted::CompareFloat(f0, f28);
  if (!cr6.lt) goto loc_82123BEC;
  r4 = r30;
  r3 = uint64_t(int64_t(int64_t(r1) + 128));
  direct::BodyPosition(r3, r4);
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r3) + 0);
  f13 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r29) + 400);
  f0 = double(temp.f32);
  simde_mm_store_si128((simde__m128i*)v13.u32, simde_mm_set1_epi32(int(0x1)));
  f0 = double(float(f13 - f0));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 80, temp.u32);
  temp.u32 = m.LoadU32(uint32_t(r3) + 4);
  f12 = double(temp.f32);
  simde_mm_store_si128((simde__m128i*)v12.u32, simde_mm_set1_epi32(int(0x0)));
  temp.u32 = m.LoadU32(uint32_t(r29) + 404);
  f0 = double(temp.f32);
  f0 = double(float(f12 - f0));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 84, temp.u32);
  temp.u32 = m.LoadU32(uint32_t(r3) + 8);
  f13 = double(temp.f32);
  lifted::VectorFloatMode();
  simde_mm_store_ps(v11.f32, simde_mm_mul_ps(simde_mm_cvtepi32_ps(simde_mm_load_si128((simde__m128i*)v13.u32)), simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x3F000000)))));
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r29) + 408);
  f0 = double(temp.f32);
  f0 = double(float(f13 - f0));
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 92, temp.u32);
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 88, temp.u32);
  r11 = uint64_t(int64_t(int64_t(r1) + 80));
  ea = (uint32_t(r11)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v0.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r11 = uint64_t(int64_t(int64_t(r1) + 80));
  lifted::VectorFloatMode();
  simde_mm_store_ps(v0.f32, simde_mm_dp_ps(simde_mm_load_ps(v0.f32), simde_mm_load_ps(v0.f32), 0xEF));
  simde_mm_store_ps(v13.f32, simde_mm_div_ps(simde_mm_set1_ps(1), simde_mm_sqrt_ps(simde_mm_load_ps(v0.f32))));
  simde_mm_store_ps(v10.f32, simde_mm_mul_ps(simde_mm_load_ps(v0.f32), simde_mm_load_ps(v11.f32)));
  simde_mm_store_ps(v12.f32, simde_mm_cmpeq_ps(simde_mm_load_ps(v0.f32), simde_mm_load_ps(v12.f32)));
  simde_mm_store_ps(v9.f32, simde_mm_mul_ps(simde_mm_load_ps(v13.f32), simde_mm_load_ps(v13.f32)));
  simde_mm_store_ps(v11.f32, simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(simde_mm_load_ps(v10.f32), simde_mm_load_ps(v9.f32)), simde_mm_load_ps(v11.f32)), simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000)))));
  simde_mm_store_ps(v13.f32, simde_mm_add_ps(simde_mm_mul_ps(simde_mm_load_ps(v13.f32), simde_mm_load_ps(v11.f32)), simde_mm_load_ps(v13.f32)));
  simde_mm_store_ps(v13.f32, simde_mm_mul_ps(simde_mm_load_ps(v0.f32), simde_mm_load_ps(v13.f32)));
  simde_mm_store_si128((simde__m128i*)v12.u8, simde_mm_or_si128(simde_mm_andnot_si128(simde_mm_load_si128((simde__m128i*)v12.u8), simde_mm_load_si128((simde__m128i*)v13.u8)), simde_mm_and_si128(simde_mm_load_si128((simde__m128i*)v12.u8), simde_mm_load_si128((simde__m128i*)v0.u8))));
  ea = (uint32_t(r11)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v12.u8)));
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r1) + 80);
  f28 = double(temp.f32);
loc_82123BEC:
  r5 = uint64_t(int64_t(2));
  r4 = r30;
  r3 = uint64_t(int64_t(int64_t(r1) + 128));
  direct::ModelPoint(r1, r13, r3, r4, r5, f1);
  r29 = r3;
  r5 = uint64_t(int64_t(0));
  r4 = r30;
  r3 = uint64_t(int64_t(int64_t(r1) + 80));
  direct::ModelPoint(r1, r13, r3, r4, r5, f1);
  r11 = r3;
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r29) + 0);
  f0 = double(temp.f32);
  r4 = r30;
  temp.u32 = m.LoadU32(uint32_t(r29) + 4);
  f13 = double(temp.f32);
  r3 = uint64_t(int64_t(int64_t(r1) + 144));
  temp.u32 = m.LoadU32(uint32_t(r29) + 8);
  f12 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r11) + 0);
  f11 = double(temp.f32);
  f31 = double(float(f11 - f0));
  temp.u32 = m.LoadU32(uint32_t(r11) + 4);
  f10 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r11) + 8);
  f0 = double(temp.f32);
  f30 = double(float(f10 - f13));
  f29 = double(float(f0 - f12));
  direct::BodyPosition(r3, r4);
  r11 = r3;
  r10 = uint64_t(int64_t(int64_t(r1) + 96));
  r9 = uint64_t(int64_t(int64_t(r1) + 112));
  r3 = r30;
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r11) + 4);
  f13 = double(temp.f32);
  f13 = double(float(f13 + f30));
  temp.u32 = m.LoadU32(uint32_t(r11) + 0);
  f0 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r11) + 8);
  f12 = double(temp.f32);
  r11 = uint64_t(int64_t(-2113929216));
  f0 = double(float(f0 + f31));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 96, temp.u32);
  f12 = double(float(f12 + f29));
  temp.f32 = float(f12);
  m.StoreU32(uint32_t(r1) + 104, temp.u32);
  temp.u32 = m.LoadU32(uint32_t(r11) + 10768);
  f0 = double(temp.f32);
  f0 = double(float(f13 + f0));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 100, temp.u32);
  r11 = m.LoadU64(uint32_t(r10) + 0);
  r10 = m.LoadU64(uint32_t(r10) + 8);
  m.StoreU64(uint32_t(r9) + 0, r11);
  m.StoreU64(uint32_t(r9) + 8, r10);
  direct::RacerFlags(r3);
  r11 = __builtin_rotateleft64(uint32_t(r3) | (r3 << 32), 0) & 0x2;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  if (cr0.eq) goto loc_82123CD4;
  r3 = r30;
  r4 = m.LoadU32(uint32_t(r31) + 836);
  direct::SaveFlag199FA(r3, r4);
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  if (cr0.eq) goto loc_82123CBC;
  r28 = uint64_t(int64_t(2));
  goto loc_82123CD4;
loc_82123CBC:
  r3 = r30;
  r4 = m.LoadU32(uint32_t(r31) + 836);
  direct::SaveFlag199F8Or199FC(r3, r4);
  r11 = uint32_t(r3) == 0 ? 32 : __builtin_clz(uint32_t(r3));
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 27) & 0x1;
  r28 = r11 ^ 1;
loc_82123CD4:
  r5 = r28;
  r4 = m.LoadU32(uint32_t(r31) + 836);
  r3 = r31;
  direct::MarkerKind(r3, r4, r5);
  r11 = m.LoadU32(uint32_t(r31) + 820);
  r28 = r3;
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  if (cr6.eq) goto loc_82123D28;
  r3 = r30;
  r4 = m.LoadU32(uint32_t(r31) + 836);
  direct::RacerInCurrentStage(r3, r4);
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  if (!cr0.eq) goto loc_82123D24;
  r3 = r30;
  direct::RacerFlags(r3);
  r11 = __builtin_rotateleft64(uint32_t(r3) | (r3 << 32), 0) & 0x2;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  if (cr0.eq) goto loc_82123D28;
  r11 = m.LoadU32(uint32_t(r31) + 836);
  cr6 = lifted::Compare<int32_t>(int32_t(r11), -1, so);
  if (!cr6.eq) goto loc_82123D28;
loc_82123D24:
  r28 = uint64_t(int64_t(3));
loc_82123D28:
  r3 = r30;
  direct::RacerFlags(r3);
  r29 = uint64_t(int64_t(1));
  r11 = __builtin_rotateleft64(uint32_t(r3) | (r3 << 32), 0) & 0x2;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  if (cr0.eq) goto loc_82123D40;
  m.StoreU32(uint32_t(r31) + 816, uint32_t(r29));
loc_82123D40:
  r11 = uint64_t(int64_t(-2106851328));
  r11 = m.LoadU32(uint32_t(r11) + 11496);
  r11 = m.LoadU32(uint32_t(r11) + 8);
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  if (cr6.eq) goto loc_82123D84;
  r3 = r30;
  direct::RacerFlags(r3);
  r11 = uint32_t(r3) & 0x1;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  if (!cr0.eq) goto loc_82123D7C;
  r3 = r30;
  direct::RacerFlags(r3);
  r11 = __builtin_rotateleft64(uint32_t(r3) | (r3 << 32), 0) & 0x80;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  if (!cr0.eq) goto loc_82123D7C;
  m.StoreU32(uint32_t(r31) + 816, uint32_t(r27));
  goto loc_82123D84;
loc_82123D7C:
  r28 = uint64_t(int64_t(3));
  m.StoreU32(uint32_t(r31) + 816, uint32_t(r29));
loc_82123D84:
  r3 = r30;
  direct::RaceMode(r3);
  cr6 = lifted::Compare<int32_t>(int32_t(r3), 8, so);
  if (!cr6.eq) goto loc_82123DB4;
  r3 = r30;
  direct::RacerFlags(r3);
  r11 = __builtin_rotateleft64(uint32_t(r3) | (r3 << 32), 0) & 0x400;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  if (cr0.eq) goto loc_82123DB0;
  r28 = uint64_t(int64_t(3));
  m.StoreU32(uint32_t(r31) + 816, uint32_t(r29));
  goto loc_82123DB4;
loc_82123DB0:
  m.StoreU32(uint32_t(r31) + 816, uint32_t(r27));
loc_82123DB4:
  r11 = m.LoadU32(uint32_t(r31) + 828);
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  if (!cr6.eq) goto loc_82123DCC;
  r11 = m.LoadU32(uint32_t(r31) + 824);
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  if (cr6.eq) goto loc_82123DD0;
loc_82123DCC:
  m.StoreU32(uint32_t(r31) + 816, uint32_t(r27));
loc_82123DD0:
  r5 = uint64_t(int64_t(2));
  r4 = r30;
  r3 = uint64_t(int64_t(int64_t(r1) + 144));
  direct::ModelPoint(r1, r13, r3, r4, r5, f1);
  r29 = r3;
  r5 = uint64_t(int64_t(6));
  r4 = r30;
  r3 = uint64_t(int64_t(int64_t(r1) + 128));
  direct::ModelPoint(r1, r13, r3, r4, r5, f1);
  r4 = r29;
  direct::Vec4Equal(r3, r4);
  r11 = uint32_t(r3) & 0xFF;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  if (cr0.eq) goto loc_82123E08;
  m.StoreU32(uint32_t(r31) + 816, uint32_t(r27));
loc_82123E08:
  r4 = r25;
  r3 = uint64_t(int64_t(int64_t(r1) + 144));
  direct::BodyPosition(r3, r4);
  r4 = r3;
  r3 = r26;
  direct::MarkerSetCameraPosition(r3, r4);
  r7 = r28;
  r4 = uint64_t(int64_t(int64_t(r1) + 112));
  r6 = m.LoadU32(uint32_t(r31) + 784);
  r3 = r26;
  lifted::ScalarFloatMode();
  f1 = f28;
  direct::MarkerSet(r3, r4, f1, r6, r7);
loc_82123E38:
  r1 = uint64_t(int64_t(int64_t(r1) + 256));
  r12 = uint64_t(int64_t(int64_t(r1) + -64));
  return {r3, f1};
}

// The car overlays' vtable word for their slot calls: from the host struct
// when the handle is its own (the lone host-order word VtableWord's owner
// load gives), else through VtableWord as before.
uint32_t OverlaysVtable(uint32_t overlays) {
  if (const schema::CarOverlaysData* d = schema::CarOverlays(overlays).direct()) [[likely]] {
    return d->vtable;
  }
  return lifted::VtableWord(overlays);
}

// sub_821253F0 CarOverlays::FindModel: the lifted original's body (the car
// overlays in r27, its view in slot +128 in r26), with its calls to hand
// ports made directly and its last call (the overlays' slot 3, their
// reset) through direct::CallSlot. Run by Update when the model matrix
// differs from the body's or the racer or vehicle changed.
lifted::Result FindModel(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r6, uint64_t r7, uint64_t r8) {
  ITC_NATIVE_RUNNING("sub_821253F0 CarOverlays::FindModel");
  uint64_t r4 = 0, r5 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0, ctr = 0;
  double f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // The candidate model's world matrix (its +4304, a bytes field in the
  // guest's order): on the model's own handle, its bytes read from the host
  // struct (what each byte load gives there); else byte by byte as before.
  const schema::SceneModelData* model = nullptr;
  uint32_t model_matrix = 0;
  // The frame (416 bytes below the caller's stack pointer) translated once.
  Memory m(r1, 416);
  m.SetOverlays(uint32_t(r3));
  r12 = 0;
  ea = -416 + uint32_t(r1);
  m.StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  r27 = r3;
  r4 = m.LoadU32(uint32_t(r27) + 128);
  direct::View(r3, r4);
  r26 = r3;
  m.SetView(uint32_t(r26));
  r29 = uint64_t(int64_t(0));
  r10 = uint64_t(int64_t(int64_t(r1) + 80));
  r9 = uint64_t(int64_t(0));
  r11 = uint64_t(int64_t(50));
  ctr = r11;
loc_82125420:
  m.StoreU32(uint32_t(r10) + 0, uint32_t(r9));
  r10 = uint64_t(int64_t(int64_t(r10) + 4));
  --ctr;
  if (uint32_t(ctr) != 0) goto loc_82125420;
  r31 = uint64_t(int64_t(-2106851328));
  r5 = uint64_t(int64_t(0));
  r4 = uint64_t(int64_t(2));
  r30 = uint64_t(int64_t(0));
  r3 = m.LoadU32(uint32_t(r31) + 11844);
  direct::ScenePoolsFindModel(r3, r4, r5);
  cr0 = lifted::Compare<uint32_t>(uint32_t(r3), 0, so);
  if (cr0.eq) goto loc_8212548C;
  r28 = uint64_t(int64_t(int64_t(r1) + 80));
loc_82125450:
  r5 = r30;
  r3 = m.LoadU32(uint32_t(r31) + 11844);
  r4 = uint64_t(int64_t(2));
  direct::ScenePoolsFindModel(r3, r4, r5);
  r11 = m.LoadU32(uint32_t(r31) + 11844);
  r30 = uint64_t(int64_t(int64_t(r30) + 1));
  m.StoreU32(uint32_t(r28) + 0, uint32_t(r3));
  r4 = uint64_t(int64_t(2));
  r3 = r11;
  r5 = r30;
  r29 = uint64_t(int64_t(int64_t(r29) + 1));
  r28 = uint64_t(int64_t(int64_t(r28) + 4));
  direct::ScenePoolsFindModel(r3, r4, r5);
  cr0 = lifted::Compare<uint32_t>(uint32_t(r3), 0, so);
  if (!cr0.eq) goto loc_82125450;
loc_8212548C:
  r5 = uint64_t(int64_t(0));
  r3 = m.LoadU32(uint32_t(r31) + 11844);
  r4 = uint64_t(int64_t(1));
  r30 = uint64_t(int64_t(0));
  direct::ScenePoolsFindModel(r3, r4, r5);
  cr0 = lifted::Compare<uint32_t>(uint32_t(r3), 0, so);
  if (cr0.eq) goto loc_821254F0;
  r11 = __builtin_rotateleft64(uint32_t(r29) | (r29 << 32), 2) & 0xFFFFFFFC;
  r10 = uint64_t(int64_t(int64_t(r1) + 80));
  r28 = r11 + r10;
loc_821254B4:
  r5 = r30;
  r3 = m.LoadU32(uint32_t(r31) + 11844);
  r4 = uint64_t(int64_t(1));
  direct::ScenePoolsFindModel(r3, r4, r5);
  r11 = m.LoadU32(uint32_t(r31) + 11844);
  r30 = uint64_t(int64_t(int64_t(r30) + 1));
  m.StoreU32(uint32_t(r28) + 0, uint32_t(r3));
  r4 = uint64_t(int64_t(1));
  r3 = r11;
  r5 = r30;
  r29 = uint64_t(int64_t(int64_t(r29) + 1));
  r28 = uint64_t(int64_t(int64_t(r28) + 4));
  direct::ScenePoolsFindModel(r3, r4, r5);
  cr0 = lifted::Compare<uint32_t>(uint32_t(r3), 0, so);
  if (!cr0.eq) goto loc_821254B4;
loc_821254F0:
  r5 = uint64_t(int64_t(0));
  r3 = m.LoadU32(uint32_t(r31) + 11844);
  r4 = uint64_t(int64_t(3));
  r30 = uint64_t(int64_t(0));
  direct::ScenePoolsFindModel(r3, r4, r5);
  cr0 = lifted::Compare<uint32_t>(uint32_t(r3), 0, so);
  if (cr0.eq) goto loc_82125550;
  r11 = __builtin_rotateleft64(uint32_t(r29) | (r29 << 32), 2) & 0xFFFFFFFC;
  r10 = uint64_t(int64_t(int64_t(r1) + 80));
  r29 = r11 + r10;
loc_82125518:
  r5 = r30;
  r3 = m.LoadU32(uint32_t(r31) + 11844);
  r4 = uint64_t(int64_t(3));
  direct::ScenePoolsFindModel(r3, r4, r5);
  r11 = m.LoadU32(uint32_t(r31) + 11844);
  r30 = uint64_t(int64_t(int64_t(r30) + 1));
  m.StoreU32(uint32_t(r29) + 0, uint32_t(r3));
  r4 = uint64_t(int64_t(3));
  r3 = r11;
  r5 = r30;
  r29 = uint64_t(int64_t(int64_t(r29) + 4));
  direct::ScenePoolsFindModel(r3, r4, r5);
  cr0 = lifted::Compare<uint32_t>(uint32_t(r3), 0, so);
  if (!cr0.eq) goto loc_82125518;
loc_82125550:
  r11 = m.LoadU32(uint32_t(r1) + 80);
  r29 = uint64_t(int64_t(0));
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 0, so);
  if (cr6.eq) goto loc_821255CC;
  r30 = uint64_t(int64_t(int64_t(r1) + 80));
loc_82125564:
  r4 = r26;
  r3 = uint64_t(int64_t(int64_t(r1) + 288));
  direct::BodyMatrixCopy(r3, r4);
  r10 = m.LoadU32(uint32_t(r30) + 0);
  model = schema::SceneModel(uint32_t(r10)).direct();
  model_matrix = uint32_t(r10) + 4304;
  r11 = r3;
  r10 = uint64_t(int64_t(int64_t(r10) + 4304));
  r9 = uint64_t(int64_t(int64_t(r11) + 64));
loc_82125580:
  r8 = m.LoadU8(uint32_t(r11) + 0);
  r7 = model != nullptr ? model->matrix[uint32_t(r10) - model_matrix]
                        : m.LoadU8(uint32_t(r10) + 0);
  r8 = r8 - r7;
  cr0 = lifted::Compare<int32_t>(int32_t(r8), 0, so);
  if (!cr0.eq) goto loc_821255A0;
  r11 = uint64_t(int64_t(int64_t(r11) + 1));
  r10 = uint64_t(int64_t(int64_t(r10) + 1));
  cr6 = lifted::Compare<int32_t>(int32_t(r11), int32_t(r9), so);
  if (!cr6.eq) goto loc_82125580;
loc_821255A0:
  r11 = uint64_t(int64_t(int64_t(r8) + 0));
  r10 = uint64_t(int64_t(int64_t(r1) + 80));
  r11 = uint32_t(r11) == 0 ? 32 : __builtin_clz(uint32_t(r11));
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 27) & 0x1;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  if (!cr0.eq) goto loc_821255E4;
  r29 = uint64_t(int64_t(int64_t(r29) + 1));
  r11 = __builtin_rotateleft64(uint32_t(r29) | (r29 << 32), 2) & 0xFFFFFFFC;
  r30 = r11 + r10;
  r11 = m.LoadU32(uint32_t(r30) + 0);
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 0, so);
  if (!cr6.eq) goto loc_82125564;
loc_821255CC:
  r5 = uint64_t(int64_t(0));
  r3 = m.LoadU32(uint32_t(r31) + 11844);
  r4 = uint64_t(int64_t(2));
  direct::ScenePoolsFindModel(r3, r4, r5);
  r11 = r3;
  goto loc_821255EC;
loc_821255E4:
  r11 = __builtin_rotateleft64(uint32_t(r29) | (r29 << 32), 2) & 0xFFFFFFFC;
  r11 = m.LoadU32(uint32_t(r11) + uint32_t(r10));
loc_821255EC:
  m.StoreU32(uint32_t(r26) + 8, uint32_t(r11));
  r3 = r27;
  r11 = OverlaysVtable(uint32_t(r27));
  r11 = m.LoadU32(uint32_t(r11) + 12);
  ctr = r11;
  direct::CallSlot(uint32_t(ctr), r1, r13, r3, r4, r5, r6, r7, f1, [&] { return LIFTED_ARGS(0x82125604, r31); });
  r1 = uint64_t(int64_t(int64_t(r1) + 416));
  return {r3, f1};
}

// sub_82126158 CarOverlays::UpdateEffects: the lifted original's body, its
// only caller being Update (both of its call sites). The lifted original
// calls the lifted UpdateSparks, UpdateModelSprites and UpdateMarker by
// name, never through the dispatch table, so Update calls this copy to
// reach the ports above; the five effects' updates are their entries run
// in place (direct::). Its three frame words go through guest.h as the
// original's do.
lifted::Result UpdateEffects(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, double f1) {
  ITC_NATIVE_RUNNING("sub_82126158 CarOverlays::UpdateEffects");
  uint64_t r4 = 0, r5 = 0, r10 = 0, r12 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  uint32_t ea{};
  r12 = 0;
  guest::StoreU32(uint32_t(r1) + -8, uint32_t(r12));
  guest::StoreU64(uint32_t(r1) + -16, r31);
  ea = -96 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  r31 = r3;
  direct::UpdateTrails(r1, r3, f1, [&] { return LIFTED_ARGS(0x82126170, r31); });
  r3 = r31;
  direct::UpdateSmoke(r1, r3, f1, [&] { return LIFTED_ARGS(0x82126178, r31); });
  r3 = r31;
  direct::UpdateLightSprites(r1, r3);
  r3 = r31;
  direct::UpdateParticlesB(r1, r3, f1, [&] { return LIFTED_ARGS(0x82126188, r31); });
  r3 = r31;
  { const lifted::Result o = UpdateSparks(r1, r13, r3, r6, r7, r8, r9); r3 = o.r3; f1 = o.f1; }
  r3 = r31;
  { const lifted::Result o = UpdateModelSprites(r1, r13, r3, r6, r7, r8, f1); r3 = o.r3; f1 = o.f1; }
  r3 = r31;
  { const lifted::Result o = UpdateMarker(r1, r13, r3, r6, r7, r8, r9, f1); r3 = o.r3; f1 = o.f1; }
  r3 = r31;
  direct::UpdateParticlesC(r1, r3);
  r1 = uint64_t(int64_t(int64_t(r1) + 96));
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  r31 = guest::LoadU64(uint32_t(r1) + -16);
  return {r3, f1};
}

}  // namespace

// sub_82126220: the lifted original's body (the car overlays in r31, the
// view in r30).
lifted::Result Update(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8, double f1) {
  ITC_NATIVE_RUNNING("sub_82126220 CarOverlays::Update");
  uint64_t r4 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0, ctr = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t ca = 0, so = 0;
  uint32_t ea{};
  // The frame (272 bytes below the caller's stack pointer) translated once.
  Memory m(r1, 272);
  m.SetOverlays(uint32_t(r3));
  r12 = 0;
  ea = -272 + uint32_t(r1);
  m.StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  r31 = r3;
  r28 = uint64_t(int64_t(0));
  r4 = m.LoadU32(uint32_t(r31) + 128);
  m.StoreU32(uint32_t(r1) + 80, uint32_t(r28));
  direct::View(r3, r4);
  r30 = r3;
  m.SetView(uint32_t(r30));
  r4 = m.LoadU32(uint32_t(r31) + 116);
  r3 = r31;
  direct::ViewportEntry(r3, r4);
  r11 = m.LoadU32(uint32_t(r3) + 0);
  r10 = m.LoadU32(uint32_t(r30) + 4);
  r9 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 2) & 0xFFFFFFFC;
  r11 = uint64_t(int64_t(-2106851328));
  cr6 = lifted::Compare<uint32_t>(uint32_t(r10), 0, so);
  r11 = m.LoadU32(uint32_t(r11) + 11496);
  r27 = m.LoadU32(uint32_t(r9) + uint32_t(r11));
  if (!cr6.eq) goto loc_82126294;
  r11 = m.LoadU32(uint32_t(r31) + 832);
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 0, so);
  if (cr6.eq) goto loc_82126294;
  r11 = OverlaysVtable(uint32_t(r31));
  r3 = r31;
  m.StoreU32(uint32_t(r31) + 832, uint32_t(r28));
  r11 = m.LoadU32(uint32_t(r11) + 12);
  ctr = r11;
  direct::CallSlot(uint32_t(ctr), r1, r13, r3, r4, r5, r6, r7, f1, [&] { return LIFTED_ARGS(0x82126294, r31); });
loc_82126294:
  r11 = m.LoadU32(uint32_t(r30) + 4);
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 0, so);
  if (cr6.eq) goto loc_82126490;
  r11 = m.LoadU32(uint32_t(r30) + 8);
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 0, so);
  if (cr6.eq) goto loc_82126490;
  r4 = r30;
  r3 = uint64_t(int64_t(int64_t(r1) + 96));
  direct::BodyMatrixCopy(r3, r4);
  r29 = r3;
  r4 = r30;
  r3 = uint64_t(int64_t(int64_t(r1) + 160));
  direct::ModelMatrix(r3, r4, f1, [&] { return LIFTED_ARGS(0x821262C8, r31); });
  r11 = r3;
  r10 = r29;
  r9 = uint64_t(int64_t(int64_t(r11) + 64));
loc_821262D4:
  r8 = m.LoadU8(uint32_t(r11) + 0);
  r7 = m.LoadU8(uint32_t(r10) + 0);
  r8 = r8 - r7;
  cr0 = lifted::Compare<int32_t>(int32_t(r8), 0, so);
  if (!cr0.eq) goto loc_821262F4;
  r11 = uint64_t(int64_t(int64_t(r11) + 1));
  r10 = uint64_t(int64_t(int64_t(r10) + 1));
  cr6 = lifted::Compare<int32_t>(int32_t(r11), int32_t(r9), so);
  if (!cr6.eq) goto loc_821262D4;
loc_821262F4:
  r11 = r8 - r28;
  r11 = uint32_t(r11) == 0 ? 32 : __builtin_clz(uint32_t(r11));
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 27) & 0x1;
  r11 = r11 ^ 1;
  cr0 = lifted::Compare<uint32_t>(uint32_t(r11), 0, so);
  if (!cr0.eq) goto loc_82126334;
  r3 = r30;
  direct::RacerId(r3);
  r11 = m.LoadU32(uint32_t(r31) + 836);
  cr6 = lifted::Compare<int32_t>(int32_t(r3), int32_t(r11), so);
  if (!cr6.eq) goto loc_82126334;
  r11 = m.LoadU32(uint32_t(r30) + 4);
  r10 = m.LoadU32(uint32_t(r31) + 832);
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), uint32_t(r10), so);
  r11 = r28;
  if (cr6.eq) goto loc_82126338;
loc_82126334:
  r11 = uint64_t(int64_t(1));
loc_82126338:
  r11 = uint32_t(r11) & 0xFF;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  if (cr0.eq) goto loc_82126350;
  r3 = r31;
  { const lifted::Result o = FindModel(r1, r13, r3, r6, r7, r8); r3 = o.r3; f1 = o.f1; }
  r11 = m.LoadU32(uint32_t(r30) + 4);
  m.StoreU32(uint32_t(r31) + 832, uint32_t(r11));
loc_82126350:
  r3 = r30;
  direct::RacerId(r3);
  m.StoreU32(uint32_t(r31) + 836, uint32_t(r3));
  r10 = m.LoadU32(uint32_t(r27) + 1860);
  r11 = m.LoadU32(uint32_t(r31) + 136);
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  m.StoreU32(uint32_t(r31) + 784, uint32_t(r10));
  if (cr0.eq) goto loc_82126384;
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 3, so);
  if (!cr6.eq) goto loc_8212638C;
  r3 = r31;
  { const lifted::Result o = UpdateEffects(r1, r13, r3, r6, r7, r8, r9, f1); r3 = o.r3; f1 = o.f1; }
  goto loc_8212638C;
loc_82126384:
  r3 = r31;
  { const lifted::Result o = UpdateEffects(r1, r13, r3, r6, r7, r8, r9, f1); r3 = o.r3; f1 = o.f1; }
loc_8212638C:
  r30 = uint64_t(int64_t(int64_t(r31) + 164));
  r29 = uint64_t(int64_t(4));
loc_82126394:
  r3 = m.LoadU32(uint32_t(r30) + -16);
  r11 = lifted::VtableWord(uint32_t(r3));
  r11 = m.LoadU32(uint32_t(r11) + 16);
  ctr = r11;
  direct::CallSlot(uint32_t(ctr), r1, r13, r3, r4, r5, r6, r7, f1, [&] { return LIFTED_ARGS(0x821263A8, r31); });
  r3 = m.LoadU32(uint32_t(r30) + 0);
  r11 = lifted::VtableWord(uint32_t(r3));
  r11 = m.LoadU32(uint32_t(r11) + 16);
  ctr = r11;
  direct::CallSlot(uint32_t(ctr), r1, r13, r3, r4, r5, r6, r7, f1, [&] { return LIFTED_ARGS(0x821263BC, r31); });
  ca = uint32_t(r29) > 0;
  r29 = uint64_t(int64_t(int64_t(r29) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r29), 0, so);
  r30 = uint64_t(int64_t(int64_t(r30) + 4));
  if (!cr0.eq) goto loc_82126394;
  r30 = uint64_t(int64_t(int64_t(r31) + 360));
  r29 = uint64_t(int64_t(4));
loc_821263D0:
  r3 = m.LoadU32(uint32_t(r30) + -160);
  r11 = lifted::VtableWord(uint32_t(r3));
  r11 = m.LoadU32(uint32_t(r11) + 16);
  ctr = r11;
  direct::CallSlot(uint32_t(ctr), r1, r13, r3, r4, r5, r6, r7, f1, [&] { return LIFTED_ARGS(0x821263E4, r31); });
  r3 = m.LoadU32(uint32_t(r30) + 0);
  r11 = lifted::VtableWord(uint32_t(r3));
  r11 = m.LoadU32(uint32_t(r11) + 16);
  ctr = r11;
  direct::CallSlot(uint32_t(ctr), r1, r13, r3, r4, r5, r6, r7, f1, [&] { return LIFTED_ARGS(0x821263F8, r31); });
  ca = uint32_t(r29) > 0;
  r29 = uint64_t(int64_t(int64_t(r29) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r29), 0, so);
  r30 = uint64_t(int64_t(int64_t(r30) + 4));
  if (!cr0.eq) goto loc_821263D0;
  r29 = uint64_t(int64_t(int64_t(r31) + 328));
  r30 = uint64_t(int64_t(8));
loc_8212640C:
  r3 = m.LoadU32(uint32_t(r29) + 0);
  r11 = lifted::VtableWord(uint32_t(r3));
  r11 = m.LoadU32(uint32_t(r11) + 16);
  ctr = r11;
  direct::CallSlot(uint32_t(ctr), r1, r13, r3, r4, r5, r6, r7, f1, [&] { return LIFTED_ARGS(0x82126420, r31); });
  ca = uint32_t(r30) > 0;
  r30 = uint64_t(int64_t(int64_t(r30) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r30), 0, so);
  r29 = uint64_t(int64_t(int64_t(r29) + 4));
  if (!cr0.eq) goto loc_8212640C;
  r29 = uint64_t(int64_t(int64_t(r31) + 396));
  r30 = uint64_t(int64_t(9));
loc_82126434:
  r3 = m.LoadU32(uint32_t(r29) + 0);
  r11 = lifted::VtableWord(uint32_t(r3));
  r11 = m.LoadU32(uint32_t(r11) + 16);
  ctr = r11;
  direct::CallSlot(uint32_t(ctr), r1, r13, r3, r4, r5, r6, r7, f1, [&] { return LIFTED_ARGS(0x82126448, r31); });
  ca = uint32_t(r30) > 0;
  r30 = uint64_t(int64_t(int64_t(r30) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r30), 0, so);
  r29 = uint64_t(int64_t(int64_t(r29) + 4));
  if (!cr0.eq) goto loc_82126434;
  r3 = m.LoadU32(uint32_t(r31) + 376);
  r11 = lifted::VtableWord(uint32_t(r3));
  r11 = m.LoadU32(uint32_t(r11) + 16);
  ctr = r11;
  direct::CallSlot(uint32_t(ctr), r1, r13, r3, r4, r5, r6, r7, f1, [&] { return LIFTED_ARGS(0x82126468, r31); });
  r30 = uint64_t(int64_t(int64_t(r31) + 380));
  r31 = uint64_t(int64_t(4));
loc_82126470:
  r3 = m.LoadU32(uint32_t(r30) + 0);
  r11 = lifted::VtableWord(uint32_t(r3));
  r11 = m.LoadU32(uint32_t(r11) + 16);
  ctr = r11;
  direct::CallSlot(uint32_t(ctr), r1, r13, r3, r4, r5, r6, r7, f1, [&] { return LIFTED_ARGS(0x82126484, r31); });
  ca = uint32_t(r31) > 0;
  r31 = uint64_t(int64_t(int64_t(r31) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r31), 0, so);
  r30 = uint64_t(int64_t(int64_t(r30) + 4));
  if (!cr0.eq) goto loc_82126470;
loc_82126490:
  r1 = uint64_t(int64_t(int64_t(r1) + 272));
  return {r3, f1};
}

// sub_82124728: the lifted original's body (the car overlays in r29, the
// view in r31).
lifted::Result UpdateSparks(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9) {
  ITC_NATIVE_RUNNING("sub_82124728 CarOverlays::UpdateSparks");
  uint64_t r0 = 0, r4 = 0, r5 = 0, r10 = 0, r11 = 0, r12 = 0, r20 = 0, r21 = 0, r22 = 0, r23 = 0, r24 = 0, r25 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f0 = 0.0, f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0, f22 = 0.0, f23 = 0.0, f24 = 0.0, f25 = 0.0, f26 = 0.0, f27 = 0.0, f28 = 0.0, f29 = 0.0, f30 = 0.0, f31 = 0.0;
  lifted::Vec v0{}, v7{}, v8{}, v9{}, v10{}, v11{}, v12{}, v13{}, v126{}, v127{};
  lifted::Cr cr0, cr6;
  uint8_t ca = 0, so = 0;
  lifted::Temp temp{};
  uint32_t ea{};
  // The frame (1184 bytes below the caller's stack pointer) translated once.
  Memory m(r1, 1184);
  m.SetOverlays(uint32_t(r3));
  r12 = 0;
  r12 = uint64_t(int64_t(int64_t(r1) + -104));
  r12 = uint64_t(int64_t(-224));
  ea = (uint32_t(r1) + uint32_t(r12)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v126.u8)));
  r12 = uint64_t(int64_t(-208));
  ea = (uint32_t(r1) + uint32_t(r12)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v127.u8)));
  ea = -1184 + uint32_t(r1);
  m.StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  r29 = r3;
  r4 = m.LoadU32(uint32_t(r29) + 128);
  direct::View(r3, r4);
  r31 = r3;
  direct::SpeedKmh(r3, f1);
  r3 = r29;
  r4 = m.LoadU32(uint32_t(r29) + 116);
  direct::ViewportEntry(r3, r4);
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 272));
  direct::BodyPosition(r3, r4);
  r11 = uint64_t(int64_t(-2113929216));
  r5 = uint64_t(int64_t(0));
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 128));
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r11) + 2608);
  f29 = double(temp.f32);
  temp.f32 = float(f29);
  m.StoreU32(uint32_t(r1) + 252, temp.u32);
  temp.f32 = float(f29);
  m.StoreU32(uint32_t(r1) + 204, temp.u32);
  temp.f32 = float(f29);
  m.StoreU32(uint32_t(r1) + 300, temp.u32);
  temp.f32 = float(f29);
  m.StoreU32(uint32_t(r1) + 364, temp.u32);
  temp.f32 = float(f29);
  m.StoreU32(uint32_t(r1) + 220, temp.u32);
  temp.f32 = float(f29);
  m.StoreU32(uint32_t(r1) + 316, temp.u32);
  temp.f32 = float(f29);
  m.StoreU32(uint32_t(r1) + 348, temp.u32);
  temp.f32 = float(f29);
  m.StoreU32(uint32_t(r1) + 332, temp.u32);
  direct::ModelPoint(r1, r13, r3, r4, r5, f1);
  r30 = r3;
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 576));
  direct::BodyMatrixCopy(r3, r4);
  r4 = r3;
  r5 = r30;
  r3 = uint64_t(int64_t(int64_t(r1) + 240));
  direct::Vec4Transform(r3, r4, r5, f1, [&] { return LIFTED_ARGS(0x821247D0, r31); });
  r5 = uint64_t(int64_t(1));
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 128));
  direct::ModelPoint(r1, r13, r3, r4, r5, f1);
  r30 = r3;
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 448));
  direct::BodyMatrixCopy(r3, r4);
  r4 = r3;
  r5 = r30;
  r3 = uint64_t(int64_t(int64_t(r1) + 192));
  direct::Vec4Transform(r3, r4, r5, f1, [&] { return LIFTED_ARGS(0x82124800, r31); });
  r5 = uint64_t(int64_t(2));
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 128));
  direct::ModelPoint(r1, r13, r3, r4, r5, f1);
  r30 = r3;
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 832));
  direct::BodyMatrixCopy(r3, r4);
  r4 = r3;
  r5 = r30;
  r3 = uint64_t(int64_t(int64_t(r1) + 288));
  direct::Vec4Transform(r3, r4, r5, f1, [&] { return LIFTED_ARGS(0x82124830, r31); });
  r5 = uint64_t(int64_t(3));
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 128));
  direct::ModelPoint(r1, r13, r3, r4, r5, f1);
  r30 = r3;
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 704));
  direct::BodyMatrixCopy(r3, r4);
  r4 = r3;
  r5 = r30;
  r3 = uint64_t(int64_t(int64_t(r1) + 352));
  direct::Vec4Transform(r3, r4, r5, f1, [&] { return LIFTED_ARGS(0x82124860, r31); });
  r5 = uint64_t(int64_t(4));
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 128));
  direct::ModelPoint(r1, r13, r3, r4, r5, f1);
  r30 = r3;
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 512));
  direct::BodyMatrixCopy(r3, r4);
  r4 = r3;
  r5 = r30;
  r3 = uint64_t(int64_t(int64_t(r1) + 208));
  direct::Vec4Transform(r3, r4, r5, f1, [&] { return LIFTED_ARGS(0x82124890, r31); });
  r5 = uint64_t(int64_t(5));
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 128));
  direct::ModelPoint(r1, r13, r3, r4, r5, f1);
  r30 = r3;
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 640));
  direct::BodyMatrixCopy(r3, r4);
  r4 = r3;
  r5 = r30;
  r3 = uint64_t(int64_t(int64_t(r1) + 304));
  direct::Vec4Transform(r3, r4, r5, f1, [&] { return LIFTED_ARGS(0x821248C0, r31); });
  r5 = uint64_t(int64_t(6));
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 128));
  direct::ModelPoint(r1, r13, r3, r4, r5, f1);
  r30 = r3;
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 768));
  direct::BodyMatrixCopy(r3, r4);
  r4 = r3;
  r5 = r30;
  r3 = uint64_t(int64_t(int64_t(r1) + 336));
  direct::Vec4Transform(r3, r4, r5, f1, [&] { return LIFTED_ARGS(0x821248F0, r31); });
  r5 = uint64_t(int64_t(7));
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 128));
  direct::ModelPoint(r1, r13, r3, r4, r5, f1);
  r30 = r3;
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 896));
  direct::BodyMatrixCopy(r3, r4);
  r4 = r3;
  r5 = r30;
  r3 = uint64_t(int64_t(int64_t(r1) + 320));
  direct::Vec4Transform(r3, r4, r5, f1, [&] { return LIFTED_ARGS(0x82124920, r31); });
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r1) + 240);
  f0 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r1) + 192);
  f13 = double(temp.f32);
  r11 = uint64_t(int64_t(1));
  f13 = double(float(f0 - f13));
  temp.f32 = float(f13);
  m.StoreU32(uint32_t(r1) + 112, temp.u32);
  temp.u32 = m.LoadU32(uint32_t(r1) + 244);
  f13 = double(temp.f32);
  r3 = r31;
  temp.u32 = m.LoadU32(uint32_t(r1) + 196);
  f12 = double(temp.f32);
  f12 = double(float(f13 - f12));
  temp.f32 = float(f12);
  m.StoreU32(uint32_t(r1) + 116, temp.u32);
  temp.u32 = m.LoadU32(uint32_t(r1) + 248);
  f12 = double(temp.f32);
  m.StoreU32(uint32_t(r29) + 812, uint32_t(r11));
  temp.u32 = m.LoadU32(uint32_t(r1) + 200);
  f11 = double(temp.f32);
  f11 = double(float(f12 - f11));
  temp.f32 = float(f11);
  m.StoreU32(uint32_t(r1) + 120, temp.u32);
  temp.u32 = m.LoadU32(uint32_t(r1) + 208);
  f11 = double(temp.f32);
  f0 = double(float(f0 - f11));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 96, temp.u32);
  temp.u32 = m.LoadU32(uint32_t(r1) + 212);
  f0 = double(temp.f32);
  f0 = double(float(f13 - f0));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 100, temp.u32);
  temp.u32 = m.LoadU32(uint32_t(r1) + 216);
  f0 = double(temp.f32);
  f0 = double(float(f12 - f0));
  temp.f32 = float(f29);
  m.StoreU32(uint32_t(r1) + 124, temp.u32);
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 104, temp.u32);
  temp.f32 = float(f29);
  m.StoreU32(uint32_t(r1) + 108, temp.u32);
  direct::DebugSwitchOff(r3);
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  if (!cr0.eq) goto loc_82124EBC;
  r3 = r31;
  direct::VehicleWord340(r3);
  r21 = uint64_t(int64_t(0));
  r20 = uint64_t(int64_t(0));
  cr0 = lifted::Compare<uint32_t>(uint32_t(r3), 0, so);
  if (cr0.eq) goto loc_821249BC;
  r21 = m.LoadU32(uint32_t(r3) + 240);
  cr0 = lifted::Compare<uint32_t>(uint32_t(r21), 0, so);
  if (cr0.eq) goto loc_821249BC;
  r20 = m.LoadU32(uint32_t(r21) + 68);
loc_821249BC:
  r11 = uint64_t(int64_t(-2113929216));
  r4 = uint64_t(int64_t(-2113929216));
  r5 = uint64_t(int64_t(-2113929216));
  r6 = uint64_t(int64_t(-2113929216));
  r7 = uint64_t(int64_t(-2113929216));
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r11) + 2612);
  f31 = double(temp.f32);
  r11 = uint64_t(int64_t(int64_t(r1) + 112));
  r8 = uint64_t(int64_t(-2113863680));
  temp.u32 = m.LoadU32(uint32_t(r4) + 8152);
  f26 = double(temp.f32);
  r9 = uint64_t(int64_t(-2113929216));
  temp.u32 = m.LoadU32(uint32_t(r5) + 8692);
  f27 = double(temp.f32);
  r10 = uint64_t(int64_t(-2113929216));
  temp.u32 = m.LoadU32(uint32_t(r6) + 11460);
  f28 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r7) + 8140);
  f23 = double(temp.f32);
  r24 = uint64_t(int64_t(0));
  ea = (uint32_t(r11)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v127.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r11 = uint64_t(int64_t(int64_t(r1) + 96));
  temp.u32 = m.LoadU32(uint32_t(r8) + -31424);
  f25 = double(temp.f32);
  r22 = uint64_t(int64_t(int64_t(r29) + 328));
  temp.u32 = m.LoadU32(uint32_t(r9) + 7140);
  f22 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r10) + 8120);
  f24 = double(temp.f32);
  ea = (uint32_t(r11)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v126.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
loc_82124A14:
  r25 = m.LoadU32(uint32_t(r22) + 0);
  lifted::ScalarFloatMode();
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 268, temp.u32);
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 144, temp.u32);
  r23 = uint64_t(int64_t(0));
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 148, temp.u32);
  r26 = uint64_t(int64_t(0));
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 152, temp.u32);
  cr6 = lifted::Compare<uint32_t>(uint32_t(r24), 4, so);
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 156, temp.u32);
  r27 = r21;
  if (cr6.lt) goto loc_82124A44;
  r27 = r20;
loc_82124A44:
  cr6 = lifted::Compare<uint32_t>(uint32_t(r27), 0, so);
  if (cr6.eq) goto loc_82124E58;
  r3 = r27;
  direct::ContactPosition(r3);
  r4 = r3;
  r3 = uint64_t(int64_t(int64_t(r1) + 256));
  direct::Vec4Copy(r3, r4);
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r1) + 256);
  f11 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r1) + 260);
  f10 = double(temp.f32);
  simde_mm_store_si128((simde__m128i*)v0.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v127.u32), 0x78));
  temp.u32 = m.LoadU32(uint32_t(r1) + 264);
  f9 = double(temp.f32);
  simde_mm_store_si128((simde__m128i*)v13.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v126.u32), 0x78));
  temp.u32 = m.LoadU32(uint32_t(r1) + 272);
  f0 = double(temp.f32);
  r11 = uint64_t(int64_t(int64_t(r1) + 128));
  temp.u32 = m.LoadU32(uint32_t(r1) + 276);
  f13 = double(temp.f32);
  f0 = double(float(f11 - f0));
  temp.u32 = m.LoadU32(uint32_t(r1) + 280);
  f12 = double(temp.f32);
  f13 = double(float(f10 - f13));
  f12 = double(float(f9 - f12));
  temp.f32 = float(f29);
  m.StoreU32(uint32_t(r1) + 108, temp.u32);
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 96, temp.u32);
  simde_mm_store_si128((simde__m128i*)v12.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v127.u32), 0x9C));
  temp.f32 = float(f13);
  m.StoreU32(uint32_t(r1) + 100, temp.u32);
  r10 = uint64_t(int64_t(int64_t(r1) + 144));
  temp.f32 = float(f12);
  m.StoreU32(uint32_t(r1) + 104, temp.u32);
  r8 = uint64_t(int64_t(int64_t(r1) + 96));
  temp.f32 = float(f29);
  m.StoreU32(uint32_t(r1) + 124, temp.u32);
  simde_mm_store_si128((simde__m128i*)v11.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v126.u32), 0x9C));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 112, temp.u32);
  r9 = uint32_t(r24) & 0x3;
  temp.f32 = float(f13);
  m.StoreU32(uint32_t(r1) + 116, temp.u32);
  temp.f32 = float(f12);
  m.StoreU32(uint32_t(r1) + 120, temp.u32);
  cr6 = lifted::Compare<uint32_t>(uint32_t(r9), 1, so);
  ea = (uint32_t(r8)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v10.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r8 = uint64_t(int64_t(int64_t(r1) + 112));
  simde_mm_store_si128((simde__m128i*)v8.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v10.u32), 0x9C));
  temp.f32 = float(f11);
  m.StoreU32(uint32_t(r1) + 128, temp.u32);
  simde_mm_store_si128((simde__m128i*)v10.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v10.u32), 0x78));
  temp.u32 = m.LoadU32(uint32_t(r1) + 268);
  f11 = double(temp.f32);
  temp.f32 = float(f10);
  m.StoreU32(uint32_t(r1) + 132, temp.u32);
  temp.f32 = float(f9);
  m.StoreU32(uint32_t(r1) + 136, temp.u32);
  ea = (uint32_t(r8)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v9.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  lifted::VectorFloatMode();
  simde_mm_store_ps(v0.f32, simde_mm_mul_ps(simde_mm_load_ps(v8.f32), simde_mm_load_ps(v0.f32)));
  simde_mm_store_si128((simde__m128i*)v7.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v9.u32), 0x9C));
  lifted::ScalarFloatMode();
  temp.f32 = float(f11);
  m.StoreU32(uint32_t(r1) + 140, temp.u32);
  r8 = m.LoadU64(uint32_t(r11) + 0);
  simde_mm_store_si128((simde__m128i*)v9.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v9.u32), 0x78));
  r11 = m.LoadU64(uint32_t(r11) + 8);
  lifted::VectorFloatMode();
  simde_mm_store_ps(v13.f32, simde_mm_mul_ps(simde_mm_load_ps(v7.f32), simde_mm_load_ps(v13.f32)));
  m.StoreU64(uint32_t(r10) + 0, r8);
  m.StoreU64(uint32_t(r10) + 8, r11);
  r11 = uint64_t(int64_t(int64_t(r1) + 176));
  simde_mm_store_ps(v0.f32, simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(simde_mm_load_ps(v10.f32), simde_mm_load_ps(v12.f32)), simde_mm_load_ps(v0.f32)), simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000)))));
  simde_mm_store_ps(v13.f32, simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(simde_mm_load_ps(v9.f32), simde_mm_load_ps(v11.f32)), simde_mm_load_ps(v13.f32)), simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000)))));
  ea = (uint32_t(r11)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v0.u8)));
  r11 = uint64_t(int64_t(int64_t(r1) + 224));
  ea = (uint32_t(r11)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v13.u8)));
  if (cr6.lt) goto loc_82124B78;
  if (cr6.eq) goto loc_82124B68;
  cr6 = lifted::Compare<uint32_t>(uint32_t(r9), 3, so);
  if (cr6.lt) goto loc_82124B58;
  if (!cr6.eq) goto loc_82124E58;
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r1) + 180);
  f0 = double(temp.f32);
  cr6 = lifted::CompareFloat(f0, f31);
  if (!cr6.gt) goto loc_82124E58;
loc_82124B48:
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r1) + 228);
  f0 = double(temp.f32);
  cr6 = lifted::CompareFloat(f0, f31);
  if (!cr6.lt) goto loc_82124E58;
  goto loc_82124B90;
loc_82124B58:
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r1) + 180);
  f0 = double(temp.f32);
  cr6 = lifted::CompareFloat(f0, f31);
  if (!cr6.gt) goto loc_82124E58;
  goto loc_82124B84;
loc_82124B68:
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r1) + 180);
  f0 = double(temp.f32);
  cr6 = lifted::CompareFloat(f0, f31);
  if (!cr6.lt) goto loc_82124E58;
  goto loc_82124B48;
loc_82124B78:
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r1) + 180);
  f0 = double(temp.f32);
  cr6 = lifted::CompareFloat(f0, f31);
  if (!cr6.lt) goto loc_82124E58;
loc_82124B84:
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r1) + 228);
  f0 = double(temp.f32);
  cr6 = lifted::CompareFloat(f0, f31);
  if (!cr6.gt) goto loc_82124E58;
loc_82124B90:
  r3 = r27;
  direct::ContactStrength(r3, f1);
  lifted::ScalarFloatMode();
  cr6 = lifted::CompareFloat(f1, f24);
  if (!cr6.gt) goto loc_82124E58;
  r3 = r27;
  r23 = uint64_t(int64_t(1));
  r28 = uint64_t(int64_t(1));
  direct::ContactObject(r3);
  cr0 = lifted::Compare<uint32_t>(uint32_t(r3), 0, so);
  if (cr0.eq) goto loc_82124CC0;
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r1) + 144);
  f0 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r1) + 208);
  f13 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r1) + 240);
  f12 = double(temp.f32);
  f13 = double(float(f0 - f13));
  f12 = double(float(f0 - f12));
  f13 = double(float(f13 * f12));
  cr6 = lifted::CompareFloat(f13, f31);
  temp.u32 = m.LoadU32(uint32_t(r1) + 152);
  f13 = double(temp.f32);
  if (cr6.gt) goto loc_82124C00;
  temp.u32 = m.LoadU32(uint32_t(r1) + 216);
  f12 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r1) + 248);
  f11 = double(temp.f32);
  f12 = double(float(f13 - f12));
  f11 = double(float(f13 - f11));
  f12 = double(float(f12 * f11));
  cr6 = lifted::CompareFloat(f12, f31);
  if (cr6.gt) goto loc_82124C00;
  r26 = uint64_t(int64_t(1));
  r28 = uint64_t(int64_t(0));
loc_82124C00:
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r1) + 336);
  f12 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r1) + 288);
  f11 = double(temp.f32);
  f12 = double(float(f0 - f12));
  f11 = double(float(f0 - f11));
  f12 = double(float(f12 * f11));
  cr6 = lifted::CompareFloat(f12, f31);
  if (cr6.gt) goto loc_82124C40;
  temp.u32 = m.LoadU32(uint32_t(r1) + 344);
  f12 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r1) + 296);
  f11 = double(temp.f32);
  f12 = double(float(f13 - f12));
  f11 = double(float(f13 - f11));
  f12 = double(float(f12 * f11));
  cr6 = lifted::CompareFloat(f12, f31);
  if (cr6.gt) goto loc_82124C40;
  r26 = uint64_t(int64_t(1));
  r28 = uint64_t(int64_t(0));
loc_82124C40:
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r1) + 304);
  f12 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r1) + 192);
  f11 = double(temp.f32);
  f12 = double(float(f0 - f12));
  f11 = double(float(f0 - f11));
  f12 = double(float(f12 * f11));
  cr6 = lifted::CompareFloat(f12, f31);
  if (cr6.gt) goto loc_82124C80;
  temp.u32 = m.LoadU32(uint32_t(r1) + 312);
  f12 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r1) + 200);
  f11 = double(temp.f32);
  f12 = double(float(f13 - f12));
  f11 = double(float(f13 - f11));
  f12 = double(float(f12 * f11));
  cr6 = lifted::CompareFloat(f12, f31);
  if (cr6.gt) goto loc_82124C80;
  r26 = uint64_t(int64_t(1));
  r28 = uint64_t(int64_t(0));
loc_82124C80:
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r1) + 320);
  f12 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r1) + 352);
  f11 = double(temp.f32);
  f12 = double(float(f0 - f12));
  f0 = double(float(f0 - f11));
  f0 = double(float(f12 * f0));
  cr6 = lifted::CompareFloat(f0, f31);
  if (cr6.gt) goto loc_82124CC0;
  temp.u32 = m.LoadU32(uint32_t(r1) + 328);
  f0 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r1) + 360);
  f12 = double(temp.f32);
  f0 = double(float(f13 - f0));
  f13 = double(float(f13 - f12));
  f0 = double(float(f0 * f13));
  cr6 = lifted::CompareFloat(f0, f31);
  if (cr6.gt) goto loc_82124CC0;
  r26 = uint64_t(int64_t(1));
  r28 = uint64_t(int64_t(0));
loc_82124CC0:
  r5 = uint64_t(int64_t(4));
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 432));
  direct::ModelPoint(r1, r13, r3, r4, r5, f1);
  r30 = r3;
  r5 = uint64_t(int64_t(6));
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 416));
  direct::ModelPoint(r1, r13, r3, r4, r5, f1);
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r1) + 148);
  f12 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r1) + 276);
  f13 = double(temp.f32);
  r11 = uint64_t(int64_t(1));
  f13 = double(float(f12 - f13));
  temp.u32 = m.LoadU32(uint32_t(r30) + 4);
  f0 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r3) + 4);
  f12 = double(temp.f32);
  f0 = double(float(f0 - f12));
  f0 = double(float(f0 * f22));
  cr6 = lifted::CompareFloat(f0, f13);
  if (cr6.lt) goto loc_82124D10;
  r11 = uint64_t(int64_t(0));
loc_82124D10:
  r11 = uint32_t(r11) & 0xFF;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  if (cr0.eq) goto loc_82124D20;
  r23 = uint64_t(int64_t(0));
  r28 = uint64_t(int64_t(0));
loc_82124D20:
  r3 = r27;
  direct::ContactStrength(r3, f1);
  lifted::ScalarFloatMode();
  f0 = double(float(f1 * f25));
  r11 = uint64_t(int64_t(int64_t(r1) + 80));
  f0 = std::bit_cast<double>(uint64_t(int64_t(std::isnan(f0) ? int64_t(0x80000000U) : (f0 >= double(INT_MAX)) ? INT_MAX : simde_mm_cvttsd_si32(simde_mm_load_sd(&f0)))));
  m.StoreU32(uint32_t(r11), uint32_t(std::bit_cast<uint64_t>(f0)));
  r11 = m.LoadU32(uint32_t(r1) + 80);
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 10, so);
  if (!cr6.gt) goto loc_82124D50;
  r30 = uint64_t(int64_t(10));
  m.StoreU32(uint32_t(r1) + 160, uint32_t(r30));
  goto loc_82124D6C;
loc_82124D50:
  r3 = r27;
  direct::ContactStrength(r3, f1);
  lifted::ScalarFloatMode();
  f0 = double(float(f1 * f25));
  r11 = uint64_t(int64_t(int64_t(r1) + 160));
  f0 = std::bit_cast<double>(uint64_t(int64_t(std::isnan(f0) ? int64_t(0x80000000U) : (f0 >= double(INT_MAX)) ? INT_MAX : simde_mm_cvttsd_si32(simde_mm_load_sd(&f0)))));
  m.StoreU32(uint32_t(r11), uint32_t(std::bit_cast<uint64_t>(f0)));
  r30 = m.LoadU32(uint32_t(r1) + 160);
loc_82124D6C:
  cr6 = lifted::Compare<int32_t>(int32_t(r28), 0, so);
  if (cr6.eq) goto loc_82124DB4;
  cr6 = lifted::Compare<uint32_t>(uint32_t(r30), 0, so);
  if (cr6.eq) goto loc_82124DB4;
loc_82124D7C:
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 384));
  direct::BodyPosition(r3, r4);
  r28 = r3;
  r3 = r31;
  direct::SpeedKmh(r3, f1);
  r4 = uint64_t(int64_t(int64_t(r1) + 144));
  r3 = r25;
  r6 = m.LoadU64(uint32_t(r28) + 0);
  r7 = m.LoadU64(uint32_t(r28) + 8);
  lifted::ScalarFloatMode();
  f2 = f31;
  direct::SparksEmit(r3, r4, r6, r7, f1, f2, [&] { return LIFTED_ARGS(0x82124DAC, r31); });
  ca = uint32_t(r30) > 0;
  r30 = uint64_t(int64_t(int64_t(r30) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r30), 0, so);
  if (!cr0.eq) goto loc_82124D7C;
loc_82124DB4:
  r3 = r27;
  direct::ContactStrength(r3, f1);
  lifted::ScalarFloatMode();
  cr6 = lifted::CompareFloat(f1, f23);
  if (!cr6.gt) goto loc_82124E58;
  r3 = r27;
  direct::ContactObject(r3);
  cr0 = lifted::Compare<uint32_t>(uint32_t(r3), 0, so);
  if (cr0.eq) goto loc_82124E58;
  r3 = r27;
  direct::ContactStrength(r3, f1);
  lifted::ScalarFloatMode();
  f0 = ((base::Fmadds(f1, f28, f27)));
  cr6 = lifted::CompareFloat(f0, f26);
  if (!cr6.gt) goto loc_82124DF0;
  f0 = f26;
  goto loc_82124DFC;
loc_82124DF0:
  r3 = r27;
  direct::ContactStrength(r3, f1);
  lifted::ScalarFloatMode();
  f0 = ((base::Fmadds(f1, f28, f27)));
loc_82124DFC:
  r11 = uint64_t(int64_t(int64_t(r1) + 164));
  lifted::ScalarFloatMode();
  f0 = std::bit_cast<double>(uint64_t(int64_t(std::isnan(f0) ? int64_t(0x80000000U) : (f0 >= double(INT_MAX)) ? INT_MAX : simde_mm_cvttsd_si32(simde_mm_load_sd(&f0)))));
  m.StoreU32(uint32_t(r11), uint32_t(std::bit_cast<uint64_t>(f0)));
  r30 = m.LoadU32(uint32_t(r1) + 164);
  cr6 = lifted::Compare<int32_t>(int32_t(r30), 0, so);
  if (!cr6.gt) goto loc_82124E58;
loc_82124E14:
  r3 = r27;
  direct::ContactStrength(r3, f1);
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 400));
  lifted::ScalarFloatMode();
  f30 = f1;
  direct::BodyPosition(r3, r4);
  r28 = r3;
  r3 = r31;
  direct::SpeedKmh(r3, f1);
  r4 = uint64_t(int64_t(int64_t(r1) + 144));
  r3 = r25;
  r6 = m.LoadU64(uint32_t(r28) + 0);
  r7 = m.LoadU64(uint32_t(r28) + 8);
  lifted::ScalarFloatMode();
  f2 = f30;
  direct::SparksEmit(r3, r4, r6, r7, f1, f2, [&] { return LIFTED_ARGS(0x82124E50, r31); });
  ca = uint32_t(r30) > 0;
  r30 = uint64_t(int64_t(int64_t(r30) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r30), 0, so);
  if (!cr0.eq) goto loc_82124E14;
loc_82124E58:
  r3 = r31;
  direct::SpeedKmh(r3, f1);
  r8 = r26;
  r6 = r23;
  r4 = m.LoadU64(uint32_t(r1) + 144);
  r3 = r25;
  r5 = m.LoadU64(uint32_t(r1) + 152);
  direct::SparksUpdateStreak(r3, r4, r5, r6, r8, f1);
  r4 = r31;
  r3 = uint64_t(int64_t(int64_t(r1) + 368));
  direct::BodyPosition(r3, r4);
  r4 = r3;
  r3 = r25;
  direct::SparksSetPosition(r3, r4);
  r24 = uint64_t(int64_t(int64_t(r24) + 1));
  r22 = uint64_t(int64_t(int64_t(r22) + 4));
  cr6 = lifted::Compare<uint32_t>(uint32_t(r24), 8, so);
  if (cr6.lt) goto loc_82124A14;
  r11 = m.LoadU32(uint32_t(r29) + 784);
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  if (cr6.eq) goto loc_82124EB4;
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 2, so);
  if (!cr6.eq) goto loc_82124EBC;
loc_82124EB4:
  r11 = uint64_t(int64_t(0));
  m.StoreU32(uint32_t(r29) + 812, uint32_t(r11));
loc_82124EBC:
  r1 = uint64_t(int64_t(int64_t(r1) + 1184));
  r0 = uint64_t(int64_t(-224));
  ea = (uint32_t(r1) + uint32_t(r0)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v126.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r0 = uint64_t(int64_t(-208));
  ea = (uint32_t(r1) + uint32_t(r0)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v127.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r12 = uint64_t(int64_t(int64_t(r1) + -104));
  return {r3, f1};
}

// sub_8212ACF0: the lifted original's body (the smoke in r30, the pass in
// r27).
lifted::Result SmokeRecord(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r7, uint64_t r8, double f1) {
  ITC_NATIVE_RUNNING("sub_8212ACF0 Smoke::Record");
  uint64_t r5 = 0, r6 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f0 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0, f27 = 0.0, f28 = 0.0, f29 = 0.0, f30 = 0.0, f31 = 0.0;
  lifted::Vec v0{}, v6{}, v7{}, v8{}, v9{}, v10{}, v11{}, v12{}, v13{};
  lifted::Cr cr0, cr6;
  uint8_t so = 0;
  lifted::Temp temp{};
  uint32_t ea{};
  // The frame (68400 bytes below the caller's stack pointer) translated once.
  Memory m(r1, 68400);
  r12 = 0;
  r12 = uint64_t(int64_t(int64_t(r1) + -48));
  r12 = uint64_t(int64_t(-131072));
  r12 = r12 | 62672;
  ea = uint32_t(r1) + uint32_t(r12);
  m.StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  r30 = r3;
  r27 = r4;
  r11 = uint64_t(int64_t(-2106851328));
  r9 = uint64_t(int64_t(static_cast<int64_t>(r27 * static_cast<uint64_t>(592))));
  r10 = m.LoadU32(uint32_t(r30) + 32528);
  r10 = uint64_t(int64_t(static_cast<int64_t>(r10 * static_cast<uint64_t>(720))));
  r11 = uint64_t(int64_t(int64_t(r11) + -21504));
  r10 = r10 + r30;
  r3 = uint64_t(int64_t(int64_t(r1) + 208));
  r31 = uint64_t(int64_t(int64_t(r10) + 128));
  r28 = r9 + r11;
  r29 = uint64_t(int64_t(0));
  direct::SpriteListReset(r3);
  r11 = m.LoadU32(uint32_t(r30) + 108);
  r6 = uint64_t(int64_t(0));
  r11 = m.LoadU32(uint32_t(r11) + 0);
  r12 = uint64_t(int64_t(65536));
  r12 = r12 | 2756;
  m.StoreU32(uint32_t(r1) + uint32_t(r12), uint32_t(r11));
  r11 = uint64_t(int64_t(1));
  m.StoreU32(uint32_t(r1) + 276, uint32_t(r11));
  r11 = uint64_t(int64_t(0));
  r12 = uint64_t(int64_t(65536));
  r12 = r12 | 2752;
  m.StoreU32(uint32_t(r1) + uint32_t(r12), uint32_t(r11));
  r11 = m.LoadU32(uint32_t(r30) + 32536);
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  if (!cr6.gt) goto loc_8212B174;
  r8 = uint64_t(int64_t(-2113929216));
  r9 = uint64_t(int64_t(-2113929216));
  r10 = uint64_t(int64_t(-2113929216));
  r11 = uint64_t(int64_t(-2113929216));
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r8) + 7140);
  f2 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r9) + 2608);
  f0 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r10) + 2612);
  f1 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r11) + 11540);
  f28 = double(temp.f32);
loc_8212ADA0:
  r11 = m.LoadU32(uint32_t(r31) + 96);
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  if (cr6.eq) goto loc_8212B140;
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r31) + 124);
  f13 = double(temp.f32);
  r11 = m.LoadU32(uint32_t(r30) + 32624);
  temp.u32 = m.LoadU32(uint32_t(r31) + 116);
  f11 = double(temp.f32);
  f13 = ((base::Fmadds(f11, f13, f13)));
  temp.u32 = m.LoadU32(uint32_t(r31) + 100);
  f12 = double(temp.f32);
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 2, so);
  f13 = double(float(f13 * f28));
  if (!cr6.eq) goto loc_8212ADE0;
  cr6 = lifted::Compare<int32_t>(int32_t(r27), 3, so);
  if (cr6.eq) goto loc_8212ADE0;
  cr6 = lifted::CompareFloat(f13, f12);
  if (!cr6.lt) goto loc_8212ADE0;
  f12 = f13;
loc_8212ADE0:
  r11 = uint64_t(int64_t(int64_t(r28) + 464));
  simde_mm_store_si128((simde__m128i*)v9.u32, simde_mm_set1_epi32(int(0x1)));
  simde_mm_store_si128((simde__m128i*)v8.u32, simde_mm_set1_epi32(int(0x0)));
  r10 = uint64_t(int64_t(int64_t(r1) + 144));
  lifted::VectorFloatMode();
  simde_mm_store_ps(v10.f32, simde_mm_mul_ps(simde_mm_cvtepi32_ps(simde_mm_load_si128((simde__m128i*)v9.u32)), simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x3F000000)))));
  ea = (uint32_t(r11)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v0.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  simde_mm_store_ps(v13.f32, simde_mm_dp_ps(simde_mm_load_ps(v0.f32), simde_mm_load_ps(v0.f32), 0xEF));
  simde_mm_store_ps(v12.f32, simde_mm_div_ps(simde_mm_set1_ps(1), simde_mm_sqrt_ps(simde_mm_load_ps(v13.f32))));
  simde_mm_store_ps(v7.f32, simde_mm_mul_ps(simde_mm_load_ps(v13.f32), simde_mm_load_ps(v10.f32)));
  simde_mm_store_ps(v11.f32, simde_mm_cmpeq_ps(simde_mm_load_ps(v13.f32), simde_mm_load_ps(v8.f32)));
  simde_mm_store_ps(v6.f32, simde_mm_mul_ps(simde_mm_load_ps(v12.f32), simde_mm_load_ps(v12.f32)));
  simde_mm_store_ps(v10.f32, simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(simde_mm_load_ps(v7.f32), simde_mm_load_ps(v6.f32)), simde_mm_load_ps(v10.f32)), simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000)))));
  simde_mm_store_ps(v12.f32, simde_mm_add_ps(simde_mm_mul_ps(simde_mm_load_ps(v12.f32), simde_mm_load_ps(v10.f32)), simde_mm_load_ps(v12.f32)));
  simde_mm_store_ps(v12.f32, simde_mm_mul_ps(simde_mm_load_ps(v13.f32), simde_mm_load_ps(v12.f32)));
  simde_mm_store_si128((simde__m128i*)v11.u8, simde_mm_or_si128(simde_mm_andnot_si128(simde_mm_load_si128((simde__m128i*)v11.u8), simde_mm_load_si128((simde__m128i*)v12.u8)), simde_mm_and_si128(simde_mm_load_si128((simde__m128i*)v11.u8), simde_mm_load_si128((simde__m128i*)v13.u8))));
  ea = (uint32_t(r10)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v11.u8)));
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r1) + 144);
  f13 = double(temp.f32);
  cr6 = lifted::CompareFloat(f13, f1);
  if (cr6.eq) goto loc_8212AF38;
  temp.f32 = float(f1);
  m.StoreU32(uint32_t(r1) + 112, temp.u32);
  lifted::VectorFloatMode();
  simde_mm_store_ps(v10.f32, simde_mm_mul_ps(simde_mm_cvtepi32_ps(simde_mm_load_si128((simde__m128i*)v9.u32)), simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x3F000000)))));
  lifted::ScalarFloatMode();
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 116, temp.u32);
  r9 = uint64_t(int64_t(int64_t(r1) + 160));
  temp.f32 = float(f1);
  m.StoreU32(uint32_t(r1) + 120, temp.u32);
  temp.f32 = float(f1);
  m.StoreU32(uint32_t(r1) + 124, temp.u32);
  r10 = uint64_t(int64_t(int64_t(r1) + 112));
  temp.f32 = float(f1);
  m.StoreU32(uint32_t(r1) + 92, temp.u32);
  temp.f32 = float(f1);
  m.StoreU32(uint32_t(r1) + 108, temp.u32);
  ea = (uint32_t(r10)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v13.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r10 = uint64_t(int64_t(int64_t(r1) + 192));
  simde_mm_store_si128((simde__m128i*)v12.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v13.u32), 0x78));
  simde_mm_store_si128((simde__m128i*)v11.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v13.u32), 0x9C));
  simde_mm_store_si128((simde__m128i*)v13.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v0.u32), 0x9C));
  simde_mm_store_si128((simde__m128i*)v0.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v0.u32), 0x78));
  lifted::VectorFloatMode();
  simde_mm_store_ps(v13.f32, simde_mm_mul_ps(simde_mm_load_ps(v13.f32), simde_mm_load_ps(v12.f32)));
  simde_mm_store_ps(v13.f32, simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(simde_mm_load_ps(v0.f32), simde_mm_load_ps(v11.f32)), simde_mm_load_ps(v13.f32)), simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000)))));
  simde_mm_store_ps(v0.f32, simde_mm_dp_ps(simde_mm_load_ps(v13.f32), simde_mm_load_ps(v13.f32), 0xEF));
  ea = (uint32_t(r31)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v13.u8)));
  simde_mm_store_ps(v12.f32, simde_mm_div_ps(simde_mm_set1_ps(1), simde_mm_sqrt_ps(simde_mm_load_ps(v0.f32))));
  simde_mm_store_ps(v7.f32, simde_mm_mul_ps(simde_mm_load_ps(v0.f32), simde_mm_load_ps(v10.f32)));
  simde_mm_store_ps(v11.f32, simde_mm_cmpeq_ps(simde_mm_load_ps(v0.f32), simde_mm_load_ps(v8.f32)));
  simde_mm_store_ps(v6.f32, simde_mm_mul_ps(simde_mm_load_ps(v12.f32), simde_mm_load_ps(v12.f32)));
  simde_mm_store_ps(v10.f32, simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(simde_mm_load_ps(v7.f32), simde_mm_load_ps(v6.f32)), simde_mm_load_ps(v10.f32)), simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000)))));
  simde_mm_store_ps(v12.f32, simde_mm_add_ps(simde_mm_mul_ps(simde_mm_load_ps(v12.f32), simde_mm_load_ps(v10.f32)), simde_mm_load_ps(v12.f32)));
  simde_mm_store_ps(v10.f32, simde_mm_mul_ps(simde_mm_cvtepi32_ps(simde_mm_load_si128((simde__m128i*)v9.u32)), simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x3F000000)))));
  simde_mm_store_ps(v12.f32, simde_mm_mul_ps(simde_mm_load_ps(v0.f32), simde_mm_load_ps(v12.f32)));
  simde_mm_store_si128((simde__m128i*)v11.u8, simde_mm_or_si128(simde_mm_andnot_si128(simde_mm_load_si128((simde__m128i*)v11.u8), simde_mm_load_si128((simde__m128i*)v12.u8)), simde_mm_and_si128(simde_mm_load_si128((simde__m128i*)v11.u8), simde_mm_load_si128((simde__m128i*)v0.u8))));
  ea = (uint32_t(r10)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v11.u8)));
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r1) + 192);
  f13 = double(temp.f32);
  f13 = double(float(f12 / f13));
  temp.f32 = float(f13);
  m.StoreU32(uint32_t(r1) + 80, temp.u32);
  temp.f32 = float(f13);
  m.StoreU32(uint32_t(r1) + 84, temp.u32);
  temp.f32 = float(f13);
  m.StoreU32(uint32_t(r1) + 88, temp.u32);
  r10 = uint64_t(int64_t(int64_t(r1) + 80));
  ea = (uint32_t(r10)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v0.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r10 = uint64_t(int64_t(int64_t(r31) + 16));
  lifted::VectorFloatMode();
  simde_mm_store_ps(v0.f32, simde_mm_mul_ps(simde_mm_load_ps(v13.f32), simde_mm_load_ps(v0.f32)));
  ea = (uint32_t(r31)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v0.u8)));
  simde_mm_store_si128((simde__m128i*)v12.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v0.u32), 0x9C));
  ea = (uint32_t(r11)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v13.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  simde_mm_store_si128((simde__m128i*)v11.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v0.u32), 0x78));
  simde_mm_store_si128((simde__m128i*)v0.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v13.u32), 0x78));
  simde_mm_store_si128((simde__m128i*)v13.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v13.u32), 0x9C));
  simde_mm_store_ps(v0.f32, simde_mm_mul_ps(simde_mm_load_ps(v12.f32), simde_mm_load_ps(v0.f32)));
  simde_mm_store_ps(v0.f32, simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(simde_mm_load_ps(v11.f32), simde_mm_load_ps(v13.f32)), simde_mm_load_ps(v0.f32)), simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000)))));
  ea = (uint32_t(r10)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v0.u8)));
  ea = (uint32_t(r10)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v12.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  simde_mm_store_ps(v0.f32, simde_mm_dp_ps(simde_mm_load_ps(v12.f32), simde_mm_load_ps(v12.f32), 0xEF));
  simde_mm_store_ps(v13.f32, simde_mm_div_ps(simde_mm_set1_ps(1), simde_mm_sqrt_ps(simde_mm_load_ps(v0.f32))));
  simde_mm_store_ps(v11.f32, simde_mm_cmpeq_ps(simde_mm_load_ps(v0.f32), simde_mm_load_ps(v8.f32)));
  simde_mm_store_ps(v9.f32, simde_mm_mul_ps(simde_mm_load_ps(v0.f32), simde_mm_load_ps(v10.f32)));
  simde_mm_store_ps(v8.f32, simde_mm_mul_ps(simde_mm_load_ps(v13.f32), simde_mm_load_ps(v13.f32)));
  simde_mm_store_ps(v10.f32, simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(simde_mm_load_ps(v9.f32), simde_mm_load_ps(v8.f32)), simde_mm_load_ps(v10.f32)), simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000)))));
  simde_mm_store_ps(v13.f32, simde_mm_add_ps(simde_mm_mul_ps(simde_mm_load_ps(v13.f32), simde_mm_load_ps(v10.f32)), simde_mm_load_ps(v13.f32)));
  simde_mm_store_ps(v13.f32, simde_mm_mul_ps(simde_mm_load_ps(v0.f32), simde_mm_load_ps(v13.f32)));
  simde_mm_store_si128((simde__m128i*)v11.u8, simde_mm_or_si128(simde_mm_andnot_si128(simde_mm_load_si128((simde__m128i*)v11.u8), simde_mm_load_si128((simde__m128i*)v13.u8)), simde_mm_and_si128(simde_mm_load_si128((simde__m128i*)v11.u8), simde_mm_load_si128((simde__m128i*)v0.u8))));
  ea = (uint32_t(r9)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v11.u8)));
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r1) + 160);
  f13 = double(temp.f32);
  f13 = double(float(f12 / f13));
  temp.f32 = float(f13);
  m.StoreU32(uint32_t(r1) + 96, temp.u32);
  temp.f32 = float(f13);
  m.StoreU32(uint32_t(r1) + 100, temp.u32);
  temp.f32 = float(f13);
  m.StoreU32(uint32_t(r1) + 104, temp.u32);
  r9 = uint64_t(int64_t(int64_t(r1) + 96));
  ea = (uint32_t(r9)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v0.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  lifted::VectorFloatMode();
  simde_mm_store_ps(v0.f32, simde_mm_mul_ps(simde_mm_load_ps(v12.f32), simde_mm_load_ps(v0.f32)));
  ea = (uint32_t(r10)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v0.u8)));
loc_8212AF38:
  r10 = m.LoadU32(uint32_t(r31) + 128);
  r7 = uint64_t(int64_t(0));
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 0, so);
  if (!cr6.gt) goto loc_8212B138;
  ea = (uint32_t(r11)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v0.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r10 = uint64_t(int64_t(int64_t(r1) + 296));
  r11 = __builtin_rotateleft64(uint32_t(r29) | (r29 << 32), 6) & 0xFFFFFFC0;
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r28) + 400);
  f31 = double(temp.f32);
  r9 = __builtin_rotateleft64(uint32_t(r29) | (r29 << 32), 2) & 0xFFFFFFFC;
  temp.u32 = m.LoadU32(uint32_t(r28) + 404);
  f30 = double(temp.f32);
  r12 = uint64_t(int64_t(65536));
  r12 = r12 | 752;
  r8 = r1 + r12;
  temp.u32 = m.LoadU32(uint32_t(r28) + 408);
  f29 = double(temp.f32);
  r11 = r11 + r10;
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r1) + 140, temp.u32);
  r9 = r9 + r8;
  r10 = uint64_t(int64_t(int64_t(r31) + 248));
loc_8212AF80:
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r10) + -8);
  f7 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r10) + -4);
  f6 = double(temp.f32);
  f13 = double(float(f7 - f31));
  temp.f32 = float(f13);
  m.StoreU32(uint32_t(r1) + 128, temp.u32);
  f13 = double(float(f6 - f30));
  temp.u32 = m.LoadU32(uint32_t(r10) + 0);
  f5 = double(temp.f32);
  temp.f32 = float(f13);
  m.StoreU32(uint32_t(r1) + 132, temp.u32);
  f13 = double(float(f5 - f29));
  temp.f32 = float(f13);
  m.StoreU32(uint32_t(r1) + 136, temp.u32);
  r8 = uint64_t(int64_t(int64_t(r1) + 128));
  ea = (uint32_t(r8)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v13.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r8 = uint64_t(int64_t(int64_t(r1) + 176));
  lifted::VectorFloatMode();
  simde_mm_store_ps(v13.f32, simde_mm_dp_ps(simde_mm_load_ps(v13.f32), simde_mm_load_ps(v0.f32), 0xEF));
  ea = (uint32_t(r8)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v13.u8)));
  r8 = uint64_t(int64_t(1));
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r1) + 176);
  f13 = double(temp.f32);
  cr6 = lifted::CompareFloat(f13, f1);
  if (cr6.lt) goto loc_8212AFCC;
  r8 = uint64_t(int64_t(0));
loc_8212AFCC:
  r8 = uint32_t(r8) & 0xFF;
  cr0 = lifted::Compare<int32_t>(int32_t(r8), 0, so);
  if (!cr0.eq) goto loc_8212B124;
  r8 = m.LoadU32(uint32_t(r10) + 32);
  cr6 = lifted::Compare<int32_t>(int32_t(r8), 0, so);
  if (cr6.eq) goto loc_8212B124;
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r31) + 0);
  f13 = double(temp.f32);
  r29 = uint64_t(int64_t(int64_t(r29) + 1));
  temp.u32 = m.LoadU32(uint32_t(r31) + 4);
  f12 = double(temp.f32);
  f13 = double(float(f13 * f2));
  temp.u32 = m.LoadU32(uint32_t(r31) + 8);
  f11 = double(temp.f32);
  f12 = double(float(f12 * f2));
  f11 = double(float(f11 * f2));
  temp.u32 = m.LoadU32(uint32_t(r31) + 16);
  f4 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r31) + 20);
  f3 = double(temp.f32);
  cr6 = lifted::Compare<uint32_t>(uint32_t(r29), 499, so);
  temp.u32 = m.LoadU32(uint32_t(r31) + 24);
  f27 = double(temp.f32);
  f10 = double(float(f7 - f13));
  f9 = double(float(f6 - f12));
  f8 = double(float(f5 - f11));
  f13 = double(float(f13 + f7));
  temp.u32 = m.LoadU32(uint32_t(r31) + 16);
  f7 = double(temp.f32);
  f12 = double(float(f12 + f6));
  temp.u32 = m.LoadU32(uint32_t(r31) + 20);
  f6 = double(temp.f32);
  f11 = double(float(f11 + f5));
  temp.u32 = m.LoadU32(uint32_t(r31) + 24);
  f5 = double(temp.f32);
  temp.f32 = float(f10);
  m.StoreU32(uint32_t(r11) + -8, temp.u32);
  temp.f32 = float(f9);
  m.StoreU32(uint32_t(r11) + -4, temp.u32);
  temp.f32 = float(f8);
  m.StoreU32(uint32_t(r11) + 0, temp.u32);
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r11) + 4, temp.u32);
  temp.f32 = float(f13);
  m.StoreU32(uint32_t(r11) + 8, temp.u32);
  f7 = double(float(f7 + f10));
  temp.f32 = float(f12);
  m.StoreU32(uint32_t(r11) + 12, temp.u32);
  f6 = double(float(f6 + f9));
  temp.f32 = float(f11);
  m.StoreU32(uint32_t(r11) + 16, temp.u32);
  f5 = double(float(f5 + f8));
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r11) + 20, temp.u32);
  f4 = double(float(f13 + f4));
  temp.f32 = float(f7);
  m.StoreU32(uint32_t(r11) + 24, temp.u32);
  f3 = double(float(f3 + f12));
  temp.f32 = float(f6);
  m.StoreU32(uint32_t(r11) + 28, temp.u32);
  f10 = double(float(f27 + f11));
  temp.f32 = float(f5);
  m.StoreU32(uint32_t(r11) + 32, temp.u32);
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r11) + 36, temp.u32);
  temp.f32 = float(f4);
  m.StoreU32(uint32_t(r11) + 40, temp.u32);
  temp.f32 = float(f3);
  m.StoreU32(uint32_t(r11) + 44, temp.u32);
  temp.f32 = float(f10);
  m.StoreU32(uint32_t(r11) + 48, temp.u32);
  temp.f32 = float(f0);
  m.StoreU32(uint32_t(r11) + 52, temp.u32);
  // The color (+80) for the quad's four corners, read once when it can be.
  r8 = m.CopyColorFour(uint32_t(r31) + 80, uint32_t(r11) + 31992);
  r11 = uint64_t(int64_t(int64_t(r11) + 64));
  r8 = m.LoadU32(uint32_t(r10) + 28);
  m.StoreU32(uint32_t(r9) + -2000, uint32_t(r8));
  r8 = m.LoadU32(uint32_t(r10) + 24);
  m.StoreU32(uint32_t(r9) + 0, uint32_t(r8));
  r9 = uint64_t(int64_t(int64_t(r9) + 4));
  if (cr6.gt) goto loc_8212B174;
loc_8212B124:
  r8 = m.LoadU32(uint32_t(r31) + 128);
  r7 = uint64_t(int64_t(int64_t(r7) + 1));
  r10 = uint64_t(int64_t(int64_t(r10) + 48));
  cr6 = lifted::Compare<int32_t>(int32_t(r7), int32_t(r8), so);
  if (cr6.lt) goto loc_8212AF80;
loc_8212B138:
  cr6 = lifted::Compare<uint32_t>(uint32_t(r29), 499, so);
  if (cr6.gt) goto loc_8212B174;
loc_8212B140:
  r11 = m.LoadU32(uint32_t(r30) + 104);
  r11 = uint64_t(int64_t(static_cast<int64_t>(r11 * static_cast<uint64_t>(720))));
  r11 = r11 + r30;
  r11 = uint64_t(int64_t(int64_t(r11) + -592));
  cr6 = lifted::Compare<uint32_t>(uint32_t(r31), uint32_t(r11), so);
  if (!cr6.eq) goto loc_8212B160;
  r31 = uint64_t(int64_t(int64_t(r30) + 128));
  goto loc_8212B164;
loc_8212B160:
  r31 = uint64_t(int64_t(int64_t(r31) + 720));
loc_8212B164:
  r11 = m.LoadU32(uint32_t(r30) + 32536);
  r6 = uint64_t(int64_t(int64_t(r6) + 1));
  cr6 = lifted::Compare<int32_t>(int32_t(r6), int32_t(r11), so);
  if (cr6.lt) goto loc_8212ADA0;
loc_8212B174:
  r4 = r27;
  r12 = uint64_t(int64_t(65536));
  r12 = r12 | 2752;
  m.StoreU32(uint32_t(r1) + uint32_t(r12), uint32_t(r29));
  r3 = r30;
  direct::LayerFor(r3, r4);
  r5 = r3;
  r4 = r28;
  r3 = uint64_t(int64_t(int64_t(r1) + 208));
  { const lifted::Result o = sprites::DrawSpriteList(r1, r13, r3, r4, r5, r6, r7, r8, r9, f1); r3 = o.r3; f1 = o.f1; }
  r1 = m.LoadU32(uint32_t(r1) + 0);
  r12 = uint64_t(int64_t(int64_t(r1) + -48));
  return {r3, f1};
}

// sub_8212C6D0: the lifted original's body (the effect in r30, the pass
// in r28).
lifted::Result ParticlesCRecord(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r7, uint64_t r8, double f1) {
  ITC_NATIVE_RUNNING("sub_8212C6D0 ParticlesC::Record");
  uint64_t r5 = 0, r6 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f0 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0, f28 = 0.0, f29 = 0.0, f30 = 0.0, f31 = 0.0;
  lifted::Vec v0{}, v6{}, v7{}, v8{}, v9{}, v10{}, v11{}, v12{}, v13{};
  lifted::Cr cr6;
  uint8_t so = 0;
  lifted::Temp temp{};
  uint32_t ea{};
  // The frame (68368 bytes below the caller's stack pointer) translated once.
  Memory m(r1, 68368);
  r12 = 0;
  r12 = uint64_t(int64_t(int64_t(r1) + -56));
  r12 = uint64_t(int64_t(-131072));
  r12 = r12 | 62704;
  ea = uint32_t(r1) + uint32_t(r12);
  m.StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  r30 = r3;
  r28 = r4;
  r11 = uint64_t(int64_t(-2106851328));
  r9 = uint64_t(int64_t(static_cast<int64_t>(r28 * static_cast<uint64_t>(592))));
  r10 = m.LoadU32(uint32_t(r30) + 2688);
  r10 = __builtin_rotateleft64(uint32_t(r10) | (r10 << 32), 7) & 0xFFFFFF80;
  r11 = uint64_t(int64_t(int64_t(r11) + -21504));
  r27 = uint64_t(int64_t(0));
  r10 = r10 + r30;
  r3 = uint64_t(int64_t(int64_t(r1) + 176));
  r26 = r9 + r11;
  r31 = uint64_t(int64_t(int64_t(r10) + 112));
  r29 = r27;
  direct::SpriteListReset(r3);
  r11 = m.LoadU32(uint32_t(r30) + 104);
  r6 = r27;
  r11 = m.LoadU32(uint32_t(r11) + 0);
  r12 = uint64_t(int64_t(65536));
  r12 = r12 | 2720;
  m.StoreU32(uint32_t(r1) + uint32_t(r12), uint32_t(r27));
  r12 = uint64_t(int64_t(65536));
  r12 = r12 | 2724;
  m.StoreU32(uint32_t(r1) + uint32_t(r12), uint32_t(r11));
  r11 = uint64_t(int64_t(2));
  m.StoreU32(uint32_t(r1) + 244, uint32_t(r11));
  r11 = m.LoadU32(uint32_t(r30) + 2696);
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  if (!cr6.gt) goto loc_8212CAC0;
  r8 = uint64_t(int64_t(-2113929216));
  r9 = uint64_t(int64_t(-2113929216));
  r10 = uint64_t(int64_t(-2113929216));
  r12 = uint64_t(int64_t(65536));
  r12 = r12 | 720;
  r7 = r1 + r12;
  r11 = uint64_t(int64_t(int64_t(r1) + 264));
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r8) + 7140);
  f0 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r9) + 2608);
  f13 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r10) + 2612);
  f31 = double(temp.f32);
loc_8212C788:
  r10 = m.LoadU32(uint32_t(r31) + 96);
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 0, so);
  if (cr6.eq) goto loc_8212CA8C;
  r9 = uint64_t(int64_t(int64_t(r26) + 464));
  simde_mm_store_si128((simde__m128i*)v9.u32, simde_mm_set1_epi32(int(0x1)));
  simde_mm_store_si128((simde__m128i*)v8.u32, simde_mm_set1_epi32(int(0x0)));
  r10 = uint64_t(int64_t(int64_t(r1) + 128));
  lifted::VectorFloatMode();
  simde_mm_store_ps(v10.f32, simde_mm_mul_ps(simde_mm_cvtepi32_ps(simde_mm_load_si128((simde__m128i*)v9.u32)), simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x3F000000)))));
  ea = (uint32_t(r9)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v0.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  simde_mm_store_ps(v13.f32, simde_mm_dp_ps(simde_mm_load_ps(v0.f32), simde_mm_load_ps(v0.f32), 0xEF));
  simde_mm_store_ps(v12.f32, simde_mm_div_ps(simde_mm_set1_ps(1), simde_mm_sqrt_ps(simde_mm_load_ps(v13.f32))));
  simde_mm_store_ps(v7.f32, simde_mm_mul_ps(simde_mm_load_ps(v13.f32), simde_mm_load_ps(v10.f32)));
  simde_mm_store_ps(v11.f32, simde_mm_cmpeq_ps(simde_mm_load_ps(v13.f32), simde_mm_load_ps(v8.f32)));
  simde_mm_store_ps(v6.f32, simde_mm_mul_ps(simde_mm_load_ps(v12.f32), simde_mm_load_ps(v12.f32)));
  simde_mm_store_ps(v10.f32, simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(simde_mm_load_ps(v7.f32), simde_mm_load_ps(v6.f32)), simde_mm_load_ps(v10.f32)), simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000)))));
  simde_mm_store_ps(v12.f32, simde_mm_add_ps(simde_mm_mul_ps(simde_mm_load_ps(v12.f32), simde_mm_load_ps(v10.f32)), simde_mm_load_ps(v12.f32)));
  simde_mm_store_ps(v12.f32, simde_mm_mul_ps(simde_mm_load_ps(v13.f32), simde_mm_load_ps(v12.f32)));
  simde_mm_store_si128((simde__m128i*)v11.u8, simde_mm_or_si128(simde_mm_andnot_si128(simde_mm_load_si128((simde__m128i*)v11.u8), simde_mm_load_si128((simde__m128i*)v12.u8)), simde_mm_and_si128(simde_mm_load_si128((simde__m128i*)v11.u8), simde_mm_load_si128((simde__m128i*)v13.u8))));
  ea = (uint32_t(r10)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v11.u8)));
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r1) + 128);
  f12 = double(temp.f32);
  cr6 = lifted::CompareFloat(f12, f31);
  if (cr6.eq) goto loc_8212C8F4;
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 96, temp.u32);
  lifted::VectorFloatMode();
  simde_mm_store_ps(v10.f32, simde_mm_mul_ps(simde_mm_cvtepi32_ps(simde_mm_load_si128((simde__m128i*)v9.u32)), simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x3F000000)))));
  lifted::ScalarFloatMode();
  temp.f32 = float(f13);
  m.StoreU32(uint32_t(r1) + 100, temp.u32);
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 104, temp.u32);
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 108, temp.u32);
  r10 = uint64_t(int64_t(int64_t(r1) + 96));
  temp.u32 = m.LoadU32(uint32_t(r31) + 100);
  f12 = double(temp.f32);
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 92, temp.u32);
  temp.f32 = float(f31);
  m.StoreU32(uint32_t(r1) + 124, temp.u32);
  ea = (uint32_t(r10)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v13.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r10 = uint64_t(int64_t(int64_t(r1) + 160));
  simde_mm_store_si128((simde__m128i*)v12.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v13.u32), 0x78));
  simde_mm_store_si128((simde__m128i*)v11.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v13.u32), 0x9C));
  simde_mm_store_si128((simde__m128i*)v13.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v0.u32), 0x9C));
  simde_mm_store_si128((simde__m128i*)v0.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v0.u32), 0x78));
  lifted::VectorFloatMode();
  simde_mm_store_ps(v13.f32, simde_mm_mul_ps(simde_mm_load_ps(v13.f32), simde_mm_load_ps(v12.f32)));
  simde_mm_store_ps(v13.f32, simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(simde_mm_load_ps(v0.f32), simde_mm_load_ps(v11.f32)), simde_mm_load_ps(v13.f32)), simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000)))));
  simde_mm_store_ps(v0.f32, simde_mm_dp_ps(simde_mm_load_ps(v13.f32), simde_mm_load_ps(v13.f32), 0xEF));
  ea = (uint32_t(r31)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v13.u8)));
  simde_mm_store_ps(v12.f32, simde_mm_div_ps(simde_mm_set1_ps(1), simde_mm_sqrt_ps(simde_mm_load_ps(v0.f32))));
  simde_mm_store_ps(v7.f32, simde_mm_mul_ps(simde_mm_load_ps(v0.f32), simde_mm_load_ps(v10.f32)));
  simde_mm_store_ps(v11.f32, simde_mm_cmpeq_ps(simde_mm_load_ps(v0.f32), simde_mm_load_ps(v8.f32)));
  simde_mm_store_ps(v6.f32, simde_mm_mul_ps(simde_mm_load_ps(v12.f32), simde_mm_load_ps(v12.f32)));
  simde_mm_store_ps(v10.f32, simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(simde_mm_load_ps(v7.f32), simde_mm_load_ps(v6.f32)), simde_mm_load_ps(v10.f32)), simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000)))));
  simde_mm_store_ps(v12.f32, simde_mm_add_ps(simde_mm_mul_ps(simde_mm_load_ps(v12.f32), simde_mm_load_ps(v10.f32)), simde_mm_load_ps(v12.f32)));
  simde_mm_store_ps(v10.f32, simde_mm_mul_ps(simde_mm_cvtepi32_ps(simde_mm_load_si128((simde__m128i*)v9.u32)), simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x3F000000)))));
  simde_mm_store_ps(v12.f32, simde_mm_mul_ps(simde_mm_load_ps(v0.f32), simde_mm_load_ps(v12.f32)));
  simde_mm_store_si128((simde__m128i*)v11.u8, simde_mm_or_si128(simde_mm_andnot_si128(simde_mm_load_si128((simde__m128i*)v11.u8), simde_mm_load_si128((simde__m128i*)v12.u8)), simde_mm_and_si128(simde_mm_load_si128((simde__m128i*)v11.u8), simde_mm_load_si128((simde__m128i*)v0.u8))));
  ea = (uint32_t(r10)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v11.u8)));
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r1) + 160);
  f11 = double(temp.f32);
  f12 = double(float(f12 / f11));
  temp.f32 = float(f12);
  m.StoreU32(uint32_t(r1) + 80, temp.u32);
  temp.f32 = float(f12);
  m.StoreU32(uint32_t(r1) + 84, temp.u32);
  temp.f32 = float(f12);
  m.StoreU32(uint32_t(r1) + 88, temp.u32);
  r10 = uint64_t(int64_t(int64_t(r1) + 80));
  ea = (uint32_t(r10)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v0.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  r10 = uint64_t(int64_t(int64_t(r31) + 16));
  lifted::VectorFloatMode();
  simde_mm_store_ps(v0.f32, simde_mm_mul_ps(simde_mm_load_ps(v13.f32), simde_mm_load_ps(v0.f32)));
  ea = (uint32_t(r31)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v0.u8)));
  simde_mm_store_si128((simde__m128i*)v12.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v0.u32), 0x9C));
  ea = (uint32_t(r9)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v13.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  simde_mm_store_si128((simde__m128i*)v11.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v0.u32), 0x78));
  simde_mm_store_si128((simde__m128i*)v0.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v13.u32), 0x78));
  r9 = uint64_t(int64_t(int64_t(r1) + 144));
  simde_mm_store_si128((simde__m128i*)v13.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v13.u32), 0x9C));
  simde_mm_store_ps(v0.f32, simde_mm_mul_ps(simde_mm_load_ps(v12.f32), simde_mm_load_ps(v0.f32)));
  simde_mm_store_ps(v0.f32, simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(simde_mm_load_ps(v11.f32), simde_mm_load_ps(v13.f32)), simde_mm_load_ps(v0.f32)), simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000)))));
  ea = (uint32_t(r10)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v0.u8)));
  ea = (uint32_t(r10)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v12.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  simde_mm_store_ps(v0.f32, simde_mm_dp_ps(simde_mm_load_ps(v12.f32), simde_mm_load_ps(v12.f32), 0xEF));
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r31) + 100);
  f12 = double(temp.f32);
  lifted::VectorFloatMode();
  simde_mm_store_ps(v13.f32, simde_mm_div_ps(simde_mm_set1_ps(1), simde_mm_sqrt_ps(simde_mm_load_ps(v0.f32))));
  simde_mm_store_ps(v11.f32, simde_mm_cmpeq_ps(simde_mm_load_ps(v0.f32), simde_mm_load_ps(v8.f32)));
  simde_mm_store_ps(v9.f32, simde_mm_mul_ps(simde_mm_load_ps(v0.f32), simde_mm_load_ps(v10.f32)));
  simde_mm_store_ps(v8.f32, simde_mm_mul_ps(simde_mm_load_ps(v13.f32), simde_mm_load_ps(v13.f32)));
  simde_mm_store_ps(v10.f32, simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(simde_mm_load_ps(v9.f32), simde_mm_load_ps(v8.f32)), simde_mm_load_ps(v10.f32)), simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000)))));
  simde_mm_store_ps(v13.f32, simde_mm_add_ps(simde_mm_mul_ps(simde_mm_load_ps(v13.f32), simde_mm_load_ps(v10.f32)), simde_mm_load_ps(v13.f32)));
  simde_mm_store_ps(v13.f32, simde_mm_mul_ps(simde_mm_load_ps(v0.f32), simde_mm_load_ps(v13.f32)));
  simde_mm_store_si128((simde__m128i*)v11.u8, simde_mm_or_si128(simde_mm_andnot_si128(simde_mm_load_si128((simde__m128i*)v11.u8), simde_mm_load_si128((simde__m128i*)v13.u8)), simde_mm_and_si128(simde_mm_load_si128((simde__m128i*)v11.u8), simde_mm_load_si128((simde__m128i*)v0.u8))));
  ea = (uint32_t(r9)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v11.u8)));
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r1) + 144);
  f11 = double(temp.f32);
  f12 = double(float(f12 / f11));
  temp.f32 = float(f12);
  m.StoreU32(uint32_t(r1) + 112, temp.u32);
  temp.f32 = float(f12);
  m.StoreU32(uint32_t(r1) + 116, temp.u32);
  temp.f32 = float(f12);
  m.StoreU32(uint32_t(r1) + 120, temp.u32);
  r9 = uint64_t(int64_t(int64_t(r1) + 112));
  ea = (uint32_t(r9)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v0.u8, ReverseBytes16(simde_mm_load_si128((simde__m128i*)m.Pointer(ea))));
  lifted::VectorFloatMode();
  simde_mm_store_ps(v0.f32, simde_mm_mul_ps(simde_mm_load_ps(v12.f32), simde_mm_load_ps(v0.f32)));
  ea = (uint32_t(r10)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)m.Pointer(ea), ReverseBytes16(simde_mm_load_si128((simde__m128i*)v0.u8)));
loc_8212C8F4:
  lifted::ScalarFloatMode();
  temp.u32 = m.LoadU32(uint32_t(r31) + 0);
  f12 = double(temp.f32);
  r29 = uint64_t(int64_t(int64_t(r29) + 1));
  temp.u32 = m.LoadU32(uint32_t(r31) + 4);
  f11 = double(temp.f32);
  f12 = double(float(f12 * f0));
  f11 = double(float(f11 * f0));
  temp.u32 = m.LoadU32(uint32_t(r31) + 8);
  f10 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r31) + 16);
  f9 = double(temp.f32);
  f10 = double(float(f10 * f0));
  temp.u32 = m.LoadU32(uint32_t(r31) + 48);
  f8 = double(temp.f32);
  f9 = double(float(f9 * f0));
  temp.u32 = m.LoadU32(uint32_t(r31) + 52);
  f7 = double(temp.f32);
  r10 = uint64_t(int64_t(4));
  temp.u32 = m.LoadU32(uint32_t(r31) + 20);
  f5 = double(temp.f32);
  cr6 = lifted::Compare<uint32_t>(uint32_t(r29), 499, so);
  f5 = double(float(f5 * f0));
  temp.u32 = m.LoadU32(uint32_t(r31) + 48);
  f3 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r31) + 56);
  f6 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r31) + 24);
  f4 = double(temp.f32);
  temp.u32 = m.LoadU32(uint32_t(r31) + 16);
  f30 = double(temp.f32);
  f4 = double(float(f4 * f0));
  f8 = double(float(f8 - f12));
  temp.u32 = m.LoadU32(uint32_t(r31) + 52);
  f2 = double(temp.f32);
  f7 = double(float(f7 - f11));
  temp.u32 = m.LoadU32(uint32_t(r31) + 20);
  f29 = double(temp.f32);
  f3 = double(float(f3 + f12));
  temp.u32 = m.LoadU32(uint32_t(r31) + 56);
  f12 = double(temp.f32);
  f1 = double(float(f12 + f10));
  temp.u32 = m.LoadU32(uint32_t(r31) + 24);
  f28 = double(temp.f32);
  f6 = double(float(f6 - f10));
  temp.f32 = float(f13);
  m.StoreU32(uint32_t(r11) + 4, temp.u32);
  f2 = double(float(f2 + f11));
  f12 = double(float(f8 - f9));
  temp.f32 = float(f12);
  m.StoreU32(uint32_t(r11) + -8, temp.u32);
  f9 = double(float(f30 * f0));
  f11 = double(float(f7 - f5));
  temp.f32 = float(f11);
  m.StoreU32(uint32_t(r11) + -4, temp.u32);
  f8 = double(float(f29 * f0));
  f7 = double(float(f28 * f0));
  f5 = f30;
  f10 = double(float(f6 - f4));
  temp.f32 = float(f10);
  m.StoreU32(uint32_t(r11) + 0, temp.u32);
  f4 = f28;
  temp.f32 = float(f13);
  m.StoreU32(uint32_t(r11) + 20, temp.u32);
  f6 = f29;
  f9 = double(float(f3 - f9));
  temp.f32 = float(f9);
  m.StoreU32(uint32_t(r11) + 8, temp.u32);
  f3 = f28;
  f8 = double(float(f2 - f8));
  temp.f32 = float(f8);
  m.StoreU32(uint32_t(r11) + 12, temp.u32);
  f7 = double(float(f1 - f7));
  temp.f32 = float(f7);
  m.StoreU32(uint32_t(r11) + 16, temp.u32);
  f12 = double(float(f12 + f5));
  temp.f32 = float(f12);
  m.StoreU32(uint32_t(r11) + 24, temp.u32);
  temp.f32 = float(f13);
  m.StoreU32(uint32_t(r11) + 36, temp.u32);
  f12 = double(float(f4 + f10));
  temp.f32 = float(f12);
  m.StoreU32(uint32_t(r11) + 32, temp.u32);
  f11 = double(float(f6 + f11));
  temp.f32 = float(f11);
  m.StoreU32(uint32_t(r11) + 28, temp.u32);
  temp.f32 = float(f13);
  m.StoreU32(uint32_t(r11) + 52, temp.u32);
  f10 = double(float(f30 + f9));
  temp.f32 = float(f10);
  m.StoreU32(uint32_t(r11) + 40, temp.u32);
  f9 = double(float(f29 + f8));
  temp.f32 = float(f9);
  m.StoreU32(uint32_t(r11) + 44, temp.u32);
  f8 = double(float(f3 + f7));
  temp.f32 = float(f8);
  m.StoreU32(uint32_t(r11) + 48, temp.u32);
  // The color (+80) for the quad's four corners, read once when it can be.
  r9 = m.CopyColorFour(uint32_t(r31) + 80, uint32_t(r11) + 31992);
  r11 = uint64_t(int64_t(int64_t(r11) + 64));
  m.StoreU32(uint32_t(r7) + -2000, uint32_t(r10));
  m.StoreU32(uint32_t(r7) + 0, uint32_t(r27));
  r7 = uint64_t(int64_t(int64_t(r7) + 4));
  if (cr6.gt) goto loc_8212CAC0;
loc_8212CA8C:
  r10 = m.LoadU32(uint32_t(r30) + 2700);
  r10 = __builtin_rotateleft64(uint32_t(r10) | (r10 << 32), 7) & 0xFFFFFF80;
  r10 = r10 + r30;
  r10 = uint64_t(int64_t(int64_t(r10) + -16));
  cr6 = lifted::Compare<uint32_t>(uint32_t(r31), uint32_t(r10), so);
  if (!cr6.eq) goto loc_8212CAAC;
  r31 = uint64_t(int64_t(int64_t(r30) + 112));
  goto loc_8212CAB0;
loc_8212CAAC:
  r31 = uint64_t(int64_t(int64_t(r31) + 128));
loc_8212CAB0:
  r10 = m.LoadU32(uint32_t(r30) + 2696);
  r6 = uint64_t(int64_t(int64_t(r6) + 1));
  cr6 = lifted::Compare<int32_t>(int32_t(r6), int32_t(r10), so);
  if (cr6.lt) goto loc_8212C788;
loc_8212CAC0:
  r4 = r28;
  r12 = uint64_t(int64_t(65536));
  r12 = r12 | 2720;
  m.StoreU32(uint32_t(r1) + uint32_t(r12), uint32_t(r29));
  r3 = r30;
  direct::LayerFor(r3, r4);
  r5 = r3;
  r4 = r26;
  r3 = uint64_t(int64_t(int64_t(r1) + 176));
  { const lifted::Result o = sprites::DrawSpriteList(r1, r13, r3, r4, r5, r6, r7, r8, r9, f1); r3 = o.r3; f1 = o.f1; }
  r1 = m.LoadU32(uint32_t(r1) + 0);
  r12 = uint64_t(int64_t(int64_t(r1) + -56));
  return {r3, f1};
}

}  // namespace race_overlays::updates

