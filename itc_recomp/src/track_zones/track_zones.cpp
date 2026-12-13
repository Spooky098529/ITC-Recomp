// The track zones (track_zones.h; docs/functions/track-zones.md).

#include "track_zones/track_zones.h"

#include "guest.h"

#include "base/log.h"
#include "c_runtime/strings.h"
#include "hooks/heap.h"
#include "memory/c_runtime_heap.h"
#include "memory/handles.h"
#include "memory/heap.h"
#include "schema/camera_modes.h"
#include "schema/collision_world.h"
#include "schema/minimap.h"
#include "schema/race_states.h"
#include "schema/race_world.h"
#include "schema/track_route.h"
#include "schema/vehicle_accessors.h"
#include "schema/track_zones.h"
#include "track_collision/track_collision.h"
#include "track_route/file_words.h"
#include "vehicle_accessors/vehicle_accessors.h"

#include <cstddef>
#include <cstring>
#include <format>
#include <iterator>

#include <array>
#include <atomic>
#include <deque>
#include <mutex>
#include <string>
#include <utility>

namespace track_zones {

namespace {

using schema::TrackZonesGlobals;
namespace plain = track_collision::plain;

// guest::LoadU32's word, a blob's (the route file's) read in place
// (track_collision::plain: the blob table inline; the same values).
uint32_t Load32(uint32_t address) {
  return plain::LoadU32(address);
}

void Store32(uint32_t address, uint32_t value) {
  guest::StoreU32(address, value);
}

// A list's halfword or word at `offset` from its start (its nodes, its data
// words: bytes fields, kept in guest order in a host object too), through
// its view: load_at and store_at on a host or dual view (the owner may be
// host memory, E5 step 4), guest memory on a guest view (the camera modes'
// List16s).
template <typename L>
uint32_t ListLoad(const L& view, uint32_t offset, uint32_t width) {
  if constexpr (requires { view.load_at(offset, width); }) {
    return uint32_t(view.load_at(offset, width));
  } else {
    return width == 2 ? guest::LoadU16(view.address + offset)
                      : guest::LoadU32(view.address + offset);
  }
}

template <typename L>
void ListStore(const L& view, uint32_t offset, uint32_t width, uint32_t value) {
  if constexpr (requires { view.store_at(offset, width, uint64_t(value)); }) {
    view.store_at(offset, width, width == 2 ? uint16_t(value) : value);
  } else if (width == 2) {
    guest::StoreU16(view.address + offset, uint16_t(value));
  } else {
    guest::StoreU32(view.address + offset, value);
  }
}

// A field's offset in its list (the view's <field>_address() less the
// list's address).
template <typename L>
uint32_t HeadOffset(const L& view) {
  return view.head_address() - view.address;
}

template <typename L>
uint32_t WordsOffset(const L& view) {
  return view.words_address() - view.address;
}

// A node's offset from its index (a signed halfword), as the originals
// make its address: the index times 4 (32 bits) plus the list.
uint32_t NodeOffset(int32_t index) {
  return uint32_t(index) * 4;
}

// The node `steps` steps from the head: the head's node, then its next
// `steps` times (32 bits, as the originals count). Its offset in the list.
template <typename L>
uint32_t NodeAt(const L& view, uint32_t steps) {
  uint32_t node = NodeOffset(int16_t(view.head()));
  for (uint32_t n = steps; n != 0; n--) {
    node = NodeOffset(int16_t(ListLoad(view, node, 2)));
  }
  return node;
}

// The node at `node`'s data slot (a signed halfword at +2).
template <typename L>
int32_t Slot(const L& view, uint32_t node) {
  return int16_t(ListLoad(view, node + 2, 2));
}

// Link for an N-slot list (its view L: free head at +4N, head +4N + 4,
// count +4N + 8).
template <typename L>
void ListLink(const L& view, int16_t position) {
  // The node to link after: the head's halfword for 0, else the node
  // position - 1 steps from the head (the count as the original's 32 bits).
  uint32_t after;
  if (position == 0) {
    after = HeadOffset(view);
  } else {
    int32_t index = int16_t(view.head());
    uint32_t n = uint32_t(int32_t(position));
    for (;;) {
      after = NodeOffset(index);
      if (--n == 0) {
        break;
      }
      index = int16_t(ListLoad(view, after, 2));
    }
  }
  const uint32_t free_node = NodeOffset(int16_t(view.free()));
  const uint16_t free_index = view.free();
  view.set_free(uint16_t(ListLoad(view, free_node, 2)));
  ListStore(view, free_node, 2, free_index);
  ListStore(view, free_node, 2, ListLoad(view, after, 2));
  ListStore(view, after, 2, free_index);
  view.set_count(uint16_t(view.count() + 1));
}

// Insert for an N-slot list of words (its view L: data at +4N + 12), after
// `link`.
template <typename L>
void Insert(uint32_t list, uint32_t word, uint32_t position,
            void (*link)(uint32_t, int16_t)) {
  const L view(list);
  link(list, int16_t(position));
  const uint32_t node = NodeAt(view, position);
  ListStore(view, uint32_t(Slot(view, node)) * 4 + WordsOffset(view), 4, word);
}

// The route's section `section` (its record, from the sections table; the
// route file's words from its host-order copy, track_route/file_words.h).
schema::TrackRouteSection Section(uint32_t section) {
  return schema::TrackRouteSection(track_route::FileU32(
      track_route::FileU32(TrackZonesGlobals::route().sections_address()) + 4 * (section & 0xFFFF)));
}

// A section's link `i` (twelve TrackRouteLinks at its +28: 0 to 2 forward,
// 6 to 9 the sections beside it).
// Its halfwords from the route file's host-order copy (file_words.h;
// schema's offsets and values).
struct RouteLink : schema::TrackRouteLink {
  explicit RouteLink(uint32_t a) : schema::TrackRouteLink(a) {}
  uint16_t section() const { return track_route::FileU16(address + 0); }
  uint16_t slice() const { return track_route::FileU16(address + 2); }
};
RouteLink Link(const schema::TrackRouteSection& section, uint32_t i) {
  return RouteLink(section.links_address() + schema::TrackRouteLink::kSize * i);
}

// The zones' owner (schema::TrackZones, host memory) holds its 70 zones
// at +1036, each with its 16 route ranges at +80, and its layout lists each
// range's fields at the range's offsets (RouteRange's own layout's fields,
// in the host's order; the lists' nodes and words in the guest's order), as
// checked here. So a range there reads as a RouteRange of its own would:
// what its views get by address (memory::OwnerLoad, a handle lookup and the
// layout's table per field) is read in place.
constexpr uint32_t kOwnerZones = 1036;
constexpr uint32_t kZoneRanges = 80;
constexpr uint32_t kZoneRangeCount = 16;
constexpr uint32_t kOwnerZoneCount =
    uint32_t((sizeof(schema::TrackZonesData) - kOwnerZones) / schema::TrackZone::kSize);
static_assert(kOwnerZones + kOwnerZoneCount * schema::TrackZone::kSize ==
              sizeof(schema::TrackZonesData));
static_assert(kZoneRanges + kZoneRangeCount * schema::RouteRange::kSize <= schema::TrackZone::kSize);

constexpr bool OwnerRangesFlattened() {
  // RouteRange's fields' widths by offset (0 where none starts).
  std::array<uint8_t, schema::RouteRange::kSize> widths{};
  for (const memory::LayoutField& g : schema::kRouteRangeFields) {
    widths[g.offset] = uint8_t(g.width);
  }
  uint32_t in_ranges = 0;
  bool first = true;
  uint32_t last = 0;
  for (const memory::LayoutField& f : schema::kTrackZonesFields) {
    if (!first && f.offset <= last) {
      return false;  // not in order (the count below then proves nothing)
    }
    first = false;
    last = f.offset;
    if (f.offset < kOwnerZones) {
      if (f.offset + f.width > kOwnerZones) {
        return false;
      }
      continue;
    }
    const uint32_t z = (f.offset - kOwnerZones) % schema::TrackZone::kSize;
    if (z + f.width > schema::TrackZone::kSize) {
      return false;
    }
    const uint32_t ranges_end = kZoneRanges + kZoneRangeCount * schema::RouteRange::kSize;
    if (z + f.width <= kZoneRanges || z >= ranges_end) {
      continue;  // a zone's own field
    }
    if (z < kZoneRanges || z + f.width > ranges_end) {
      return false;
    }
    if (widths[(z - kZoneRanges) % schema::RouteRange::kSize] != f.width) {
      return false;
    }
    in_ranges++;
  }
  // Every range's every field, each once (the offsets strictly increase).
  return in_ranges == kOwnerZoneCount * kZoneRangeCount *
                          uint32_t(std::size(schema::kRouteRangeFields));
}
static_assert(OwnerRangesFlattened());

// The bytes of the range in the zones' owner that `value` lies in (its
// start), with `value`'s offset into it in *within; nullptr where `value`
// isn't in one of the owner's ranges.
const uint8_t* OwnerRange(uint32_t value, uint32_t* within) {
  memory::HandleInfo info;
  if (!memory::DescribeHandle(value, &info) || info.layout != &schema::kTrackZonesLayout ||
      info.element != info.size || info.size != sizeof(schema::TrackZonesData)) {
    return nullptr;
  }
  if (info.offset < kOwnerZones) {
    return nullptr;
  }
  const uint32_t z = (info.offset - kOwnerZones) % schema::TrackZone::kSize;
  if (z < kZoneRanges || z - kZoneRanges >= kZoneRangeCount * schema::RouteRange::kSize) {
    return nullptr;
  }
  *within = (z - kZoneRanges) % schema::RouteRange::kSize;
  return static_cast<const uint8_t*>(info.object) + (info.offset - *within);
}

// Whether `layout` (null: none) names no field over [offset, offset + size):
// bytes there kept in the guest's order, which memory::LoadOverlay reads
// big-endian, one by one (its plain case). The answer for a layout and a
// range never changes (layouts are fixed tables), so it's worked out once
// and remembered, by the layout's address, without a lock in a table shared
// by the threads (a slot keeps its last key's entry, which names its key).
bool NoFieldOver(const memory::Layout* layout, uint32_t offset, uint32_t size) {
  if (layout == nullptr) {
    return true;
  }
  struct Entry {
    const memory::Layout* layout;
    uint32_t offset, size;
    bool free;
  };
  constexpr uint32_t kSlots = 256;
  static std::atomic<const Entry*> slots[kSlots];
  const uint32_t hash =
      (uint32_t(reinterpret_cast<uintptr_t>(layout) >> 4) ^ offset ^ size << 20) * 0x9E3779B1u;
  std::atomic<const Entry*>& slot = slots[hash >> 24];
  const Entry* e = slot.load(std::memory_order_acquire);
  if (!e || e->layout != layout || e->offset != offset || e->size != size) [[unlikely]] {
    static std::mutex mutex;
    static std::deque<Entry> entries;  // never shrinks: the slots point into it
    std::lock_guard lock(mutex);
    e = nullptr;
    for (const Entry& known : entries) {
      if (known.layout == layout && known.offset == offset && known.size == size) {
        e = &known;
        break;
      }
    }
    if (!e) {
      bool free = true;
      for (uint32_t i = 0; i < layout->count && free; i++) {
        const memory::LayoutField& f = layout->fields[i];
        free = uint64_t(f.offset) + f.width <= offset || f.offset >= uint64_t(offset) + size;
      }
      e = &entries.emplace_back(Entry{layout, offset, size, free});
    }
    slot.store(e, std::memory_order_release);
  }
  return e->free;
}

// The host bytes of [value, value + size) when `value` is a handle into a
// host object (one element of it) whose layout names no field over them:
// bytes kept in the guest's order inside an owner of another type (the
// camera director's TV camera holds its route ranges as a bytes field, in
// the race mode). There a view of the embedded type reads every field
// through memory::OwnerLoad, a handle lookup and LoadOverlay's plain case
// per field: the same bytes, big-endian, as reading them here in place.
// nullptr otherwise (where the views read as before).
const uint8_t* GuestOrderBytes(uint32_t value, uint32_t size) {
  memory::HandleInfo info;
  if (!memory::DescribeHandle(value, &info) || uint64_t(info.offset) + size > info.size) {
    return nullptr;
  }
  // OwnerLoad's element and offset in it (RawObject's).
  const uint32_t inside = info.offset < info.element ? info.offset : info.offset % info.element;
  if (uint64_t(inside) + size > info.element || !NoFieldOver(info.layout, inside, size)) {
    return nullptr;
  }
  return static_cast<const uint8_t*>(info.object) + info.offset;
}

// A range's bytes laid out as RouteRangeData (its fields in the host's
// order): its own host object's, or its place in the zones' owner; nullptr
// otherwise (guest memory, another owner), where its view reads as before.
const uint8_t* RangeBytes(uint32_t range) {
  if (!memory::IsHandle(range)) {
    return nullptr;
  }
  if (const auto* d = schema::RouteRange(range).direct()) {
    return reinterpret_cast<const uint8_t*>(d);
  }
  uint32_t within = 0;
  const uint8_t* p = OwnerRange(range, &within);
  return p && within == 0 ? p : nullptr;
}

// A range's fields, read in place where RangeBytes finds them (the values
// its view gives), or where GuestOrderBytes does (the guest's order,
// swapped as the view's OwnerLoad gives them), else through the view. Only
// reads: the writes stay the view's (to the same bytes). The bytes are found
// once; nothing these functions call frees or moves the owner.
struct RangeFields {
  schema::RouteRange view;
  const uint8_t* p;
  bool swap = false;  // p's fields in the guest's order
  explicit RangeFields(uint32_t range) : view(range), p(RangeBytes(range)) {
    if (!p) {
      p = GuestOrderBytes(range, schema::RouteRange::kSize);
      swap = p != nullptr;
    }
  }
  uint32_t U32(uint32_t o) const {
    uint32_t v;
    std::memcpy(&v, p + o, 4);
    return swap ? __builtin_bswap32(v) : v;
  }
  uint16_t U16(uint32_t o) const {
    uint16_t v;
    std::memcpy(&v, p + o, 2);
    return swap ? __builtin_bswap16(v) : v;
  }
  uint32_t state() const { return p ? U32(offsetof(schema::RouteRangeData, state)) : view.state(); }
  uint16_t start_section() const {
    return p ? U16(offsetof(schema::RouteRangeData, start_section)) : view.start_section();
  }
  uint16_t start_slice() const {
    return p ? U16(offsetof(schema::RouteRangeData, start_slice)) : view.start_slice();
  }
  uint16_t end_section() const {
    return p ? U16(offsetof(schema::RouteRangeData, end_section)) : view.end_section();
  }
  uint16_t end_slice() const {
    return p ? U16(offsetof(schema::RouteRangeData, end_slice)) : view.end_slice();
  }
  uint32_t check_beside() const {
    return p ? U32(offsetof(schema::RouteRangeData, check_beside)) : view.check_beside();
  }
};

// A 64-slot list's bytes (524: nodes +0, halfwords +256 to +264, words
// +268), when reachable directly: on the host (its own List64, or a
// RouteRange's take and leave lists at +12 and +536, laid out the same, the
// halfwords in the host's order as the owners' layouts have them, a range
// in the zones' owner among them), in plain memory, or in a host owner's
// bytes no field of its layout covers (both all in the guest's order). Else
// p is null.
struct List64Bytes {
  const uint8_t* p = nullptr;
  bool host = false;  // the halfwords +256 to +264 in the host's order
};
List64Bytes List64At(uint32_t list) {
  if (memory::IsHandle(list)) {
    if (const auto* d = schema::List64(list).direct()) {
      return {reinterpret_cast<const uint8_t*>(d), true};
    }
    memory::HandleInfo info;
    if (memory::DescribeHandle(list, &info) && info.layout == &schema::kRouteRangeLayout) {
      const uint32_t inside = info.offset % info.element;
      if ((inside == 12 || inside == 536) && inside + schema::List64::kSize <= info.element &&
          uint64_t(info.offset) + schema::List64::kSize <= info.size) {
        return {static_cast<const uint8_t*>(info.object) + info.offset, true};
      }
      return {};
    }
    // A range's list in the zones' owner (laid out as in a RouteRange).
    uint32_t within = 0;
    if (const uint8_t* range = OwnerRange(list, &within);
        range && (within == 12 || within == 536)) {
      return {range + within, true};
    }
  }
  if (const uint8_t* p = track_collision::plain::Bytes(list, schema::List64::kSize)) {
    return {p, false};
  }
  // A list in guest-order bytes inside a host owner of another type (the TV
  // camera's ranges', in the race mode): read in place as plain memory would
  // be, instead of an OwnerLoad per node and word.
  return {GuestOrderBytes(list, schema::List64::kSize), false};
}

// Whether `value` is in a 64-slot list of words (a range's list at `list`):
// its nodes walked from the head for each slot in turn, as the originals
// walk them, the count a signed halfword compared as 32 bits.
bool InList64(uint32_t list, int32_t value) {
  const schema::List64 view(list);
  if (const List64Bytes bytes = List64At(list); bytes.p) {
    // The list's bytes reached directly (its nodes and words in the guest's
    // order; its count and head as the owner keeps them). Nothing is
    // written while it's searched, so slot i's node is the next of slot
    // i - 1's: the walk from the head the originals repeat for each slot
    // reads the same halfwords, so it's kept as it goes. Offsets outside
    // the nodes or the words (a broken list) are read through the view as
    // before.
    const uint8_t* p = bytes.p;
    auto field = [&](uint32_t offset) {
      if (bytes.host) {
        uint16_t v;
        std::memcpy(&v, p + offset, 2);
        return v;
      }
      return track_collision::plain::U16At(p + offset);
    };
    auto node_half = [&](uint32_t offset) -> uint32_t {
      if (offset <= 254) {
        return track_collision::plain::U16At(p + offset);
      }
      return ListLoad(view, offset, 2);
    };
    const uint32_t count = uint32_t(int32_t(int16_t(field(264))));
    uint32_t node = NodeOffset(int16_t(field(260)));
    for (uint32_t i = 0; i < count; i++) {
      if (i != 0) {
        node = NodeOffset(int16_t(node_half(node)));
      }
      const uint32_t word = uint32_t(int32_t(int16_t(node_half(node + 2)))) * 4 + 268;
      const uint32_t loaded = word - 268 <= 252 ? track_collision::plain::U32At(p + word)
                                                : ListLoad(view, word, 4);
      if (value == int32_t(loaded)) {
        return true;
      }
    }
    return false;
  }
  const uint32_t count = uint32_t(int32_t(int16_t(view.count())));
  for (uint32_t i = 0; i < count; i++) {
    const uint32_t node = NodeAt(view, i);
    if (value == int32_t(ListLoad(view, uint32_t(Slot(view, node)) * 4 + WordsOffset(view), 4))) {
      return true;
    }
  }
  return false;
}

// A list's reset (Init's and Zone::Reset's): node i's data slot i and next
// i + 1, the free head and count 0, the last node's next, the head and the
// two halfwords beside them -1, in the originals' order.
template <uint32_t N, typename L>
void Reset(const L& view) {
  for (uint32_t i = 0; i < N; i++) {
    ListStore(view, 4 * i + 2, 2, i);
    ListStore(view, 4 * i, 2, i + 1);
  }
}

}  // namespace

// --- The fixed-size lists ---

void List16Link(uint32_t list, int16_t position) {
  ITC_NATIVE_RUNNING("sub_821531C0 List16::Link");
  ListLink(schema::List16(list), position);
}

void List64Link(uint32_t list, int16_t position) {
  ITC_NATIVE_RUNNING("sub_820FE2C8 List64::Link");
  ListLink(schema::List64(list), position);
}

void List128Link(uint32_t list, int16_t position) {
  ITC_NATIVE_RUNNING("sub_8228B5A0 List128::Link");
  ListLink(schema::List128(list), position);
}

void List64Insert(uint32_t list, uint32_t word, uint32_t position) {
  ITC_NATIVE_RUNNING("sub_820FE330 List64::Insert");
  Insert<schema::List64>(list, word, position, List64Link);
}

void List128Insert(uint32_t list, uint32_t word, uint32_t position) {
  ITC_NATIVE_RUNNING("sub_8228BC18 List128::Insert");
  Insert<schema::List128>(list, word, position, List128Link);
}

// --- The route ranges ---

void RangeInit(uint32_t range, Position start, Position end) {
  ITC_NATIVE_RUNNING("sub_820FE058 RouteRange::Init");
  const schema::RouteRange r(range);
  r.set_start_section(start.section);
  r.set_start_slice(start.slice);
  r.set_end_section(end.section);
  r.set_end_slice(end.slice);
  // The sections to take (+12; node 63's next at its +252).
  const schema::List64 take(r.take_nodes_address());
  Reset<64>(take);
  r.set_take_free(0);
  r.set_take_count(0);
  ListStore(take, 252, 2, 0xFFFF);
  r.set_take_head(0xFFFF);
  r.set_take_262(0xFFFF);
  r.set_take_258(0xFFFF);
  // The sections to leave out (+536).
  const schema::List64 leave(r.leave_nodes_address());
  Reset<64>(leave);
  ListStore(leave, 252, 2, 0xFFFF);
  r.set_leave_head(0xFFFF);
  r.set_leave_262(0xFFFF);
  r.set_leave_free(0);
  r.set_leave_258(0xFFFF);
  r.set_leave_count(0);
  r.set_state(1);
  r.set_check_beside(1);
}

void RangeAddBranch(uint32_t range, uint32_t section) {
  ITC_NATIVE_RUNNING("sub_820FE8C8 RouteRange::AddBranch");
  const schema::RouteRange r(range);
  List64Insert(r.take_nodes_address(), section,
               uint32_t(int32_t(int16_t(r.take_count()))));
}

uint32_t RangeToNeighbor(Position* out, uint16_t section, Position position) {
  ITC_NATIVE_RUNNING("sub_820FDF98 RouteRange::ToNeighbor");
  const schema::TrackRouteSection from = Section(position.section);
  const schema::TrackRouteSection to = Section(section);
  const int32_t from_count = int16_t(from.slice_count());
  const int32_t to_count = int16_t(to.slice_count());
  int32_t slice = int16_t(position.slice);
  bool shared = false;
  for (uint32_t i = 0; i < 2; i++) {
    const int32_t a = int16_t(Link(from, i).section());
    for (uint32_t j = 0; j < 2; j++) {
      const int32_t b = int16_t(Link(to, j).section());
      if (a != -1 && b != -1 && a == b) {
        shared = true;
      }
    }
  }
  uint32_t result = 1;
  if (shared && from_count != to_count) {
    slice = slice - from_count + to_count;
    if (slice < 0) {
      result = 0;
    }
  }
  out->section = section;
  out->slice = uint16_t(slice);
  return result;
}

uint32_t RangeWithinEnds(uint32_t range, Position position) {
  ITC_NATIVE_RUNNING("sub_820FE120 RouteRange::WithinEnds");
  const RangeFields r(range);
  const Position start = {r.start_section(), r.start_slice()};
  const Position end = {r.end_section(), r.end_slice()};
  const int32_t on = int16_t(position.section);
  const int32_t slice = int16_t(position.slice);
  bool after_start = true, before_end = true;
  if (int16_t(start.section) == on && int16_t(start.slice) > slice) {
    after_start = false;
  }
  if (int16_t(end.section) == on && int16_t(end.slice) < slice) {
    before_end = false;
  }
  if (int32_t(r.check_beside()) != 0) {
    const schema::TrackRouteSection start_record = Section(start.section);
    const schema::TrackRouteSection end_record = Section(end.section);
    for (uint32_t k = 0; k < 4; k++) {
      // The ends mapped onto the sections beside them (links 6 to 9), -1
      // slices until mapped.
      Position a = {Link(start_record, 6 + k).section(), 0xFFFF};
      Position b = {Link(end_record, 6 + k).section(), 0xFFFF};
      if (int16_t(a.section) != -1 && RangeToNeighbor(&a, a.section, start) != 0) {
        if (int16_t(a.section) == on && int16_t(a.slice) > slice) {
          after_start = false;
        }
        // As the original has it: the end's beside section and any slice
        // above -1.
        if (int16_t(b.section) == on && slice > -1) {
          before_end = false;
        }
      }
      if (int16_t(b.section) != -1 && RangeToNeighbor(&b, b.section, end) != 0) {
        if (int16_t(a.section) == on && int16_t(a.slice) > slice) {
          after_start = false;
        }
        if (int16_t(b.section) == on && int16_t(b.slice) < slice) {
          before_end = false;
        }
      }
    }
  }
  return after_start && before_end ? 1 : 0;
}

uint32_t RangeOnPath(uint32_t range, Position position) {
  ITC_NATIVE_RUNNING("sub_820FE398 RouteRange::OnPath");
  const RangeFields r(range);
  if (int32_t(r.state()) == 0) {
    return 0;
  }
  uint32_t counted = uint32_t(int32_t(int16_t(position.slice)));
  uint32_t result = 1;
  TrackZonesGlobals::set_slice_count(counted);
  int32_t at = int16_t(r.start_section());
  const int32_t on = int16_t(position.section);
  const int32_t end = int16_t(r.end_section());
  if (on == at) {
    return RangeWithinEnds(range, position) != 0 ? 2 : 1;
  }
  if (end == at) {
    return 1;
  }
  const schema::TrackRouteFile route = TrackZonesGlobals::route();
  for (;;) {
    if (result == 2) {
      return result;
    }
    // The section's record (the route file's blob) translated once: its
    // slice count and forward links read through it, where they were read.
    const plain::View record(Load32(Load32(route.sections_address()) + 4 * (uint32_t(at) & 0xFFFF)),
                             schema::TrackRouteSection::kSize);
    auto link_section = [&](uint32_t i) {
      return record.U16(28 + schema::TrackRouteLink::kSize * i);
    };
    int32_t links = 0;
    const int32_t was = at;
    if (on == at && RangeWithinEnds(range, position) != 0) {
      result = 2;
    }
    counted += uint32_t(int32_t(int16_t(record.U16(0))));
    TrackZonesGlobals::set_slice_count(counted);
    // The forward links 0 to 2: one on the position's section ends the count
    // there (and the position is on the path when within the ends).
    for (uint32_t i = 0; i < 3; i++) {
      const int32_t next = int16_t(link_section(i));
      if (on == next) {
        if (RangeWithinEnds(range, position) != 0) {
          result = 2;
        }
        break;
      }
      if (next != -1) {
        links++;
      }
    }
    if (result == 2) {
      return result;
    }
    if (links == 1) {
      // The one forward link.
      uint32_t i = 0;
      while (i < 3 && link_section(i) == 0xFFFF) {
        i++;
      }
      if (i == 3) {
        return result;
      }
      at = int16_t(link_section(i));
    } else if (links > 1) {
      // A fork: the first link whose section is in the list of sections to
      // take (the loop ends on the link after it, or on a link back to the
      // section itself, as the original's test has it).
      int32_t previous = -1;
      for (uint32_t i = 0; i < 3; i++) {
        if (at == previous) {
          break;
        }
        previous = int16_t(link_section(i));
        if (InList64(r.view.take_nodes_address(), previous)) {
          at = previous;
        }
      }
    } else {
      return result;
    }
    if (was == at || end == at) {
      return result;
    }
  }
}

uint32_t RangeTest(uint32_t range, Position position) {
  ITC_NATIVE_RUNNING("sub_820FE6F8 RouteRange::Test");
  const RangeFields r(range);
  if (int32_t(r.state()) == 0) {
    return 0;
  }
  if (InList64(r.view.leave_nodes_address(), int16_t(position.section))) {
    return 1;
  }
  const uint32_t result = RangeOnPath(range, position);
  if (int32_t(r.check_beside()) == 0 || result == 2) {
    return result;
  }
  const schema::TrackRouteSection record = Section(position.section);
  for (uint32_t k = 6; k <= 9; k++) {
    const int32_t beside = int16_t(Link(record, k).section());
    if (beside == -1) {
      continue;
    }
    Position mapped;
    if (RangeToNeighbor(&mapped, uint16_t(beside), position) == 0) {
      continue;
    }
    if (RangeOnPath(range, mapped) == 2) {
      return 2;
    }
  }
  return result;
}

uint32_t RangeUpdate(uint32_t range, Position position) {
  ITC_NATIVE_RUNNING("sub_820FE878 RouteRange::Update");
  const RangeFields r(range);
  if (position.section < 0x8000) {
    r.view.set_state(RangeTest(range, position));
  }
  return r.state() == 2 ? 1 : 0;
}

// --- The zones ---

void ZoneReset(uint32_t zone, uint32_t index, uint32_t vehicle) {
  ITC_NATIVE_RUNNING("sub_8228B540 Zone::Reset");
  const schema::TrackZone z(zone);
  // The range list (+4; node 15's next at its +60).
  const schema::TrackZoneRangeList list(z.range_nodes_address());
  Reset<16>(list);
  z.set_range_free(0);
  z.set_range_count(0);
  ListStore(list, 60, 2, 0xFFFF);
  z.set_range_head(0xFFFF);
  z.set_range_list_70(0xFFFF);
  z.set_range_list_66(0xFFFF);
  z.set_index(index);
  z.set_inside(0);
  z.set_vehicle(vehicle);
}

uint32_t ZoneIsInside(uint32_t zone) {
  ITC_NATIVE_RUNNING("sub_8228B4F8 Zone::IsInside");
  return schema::TrackZone(zone).inside();
}

int32_t ZoneUpdate(uint32_t zone) {
  ITC_NATIVE_RUNNING("sub_8228BC80 Zone::Update");
  // The original copies the track position's 96 bytes to its stack
  // (memcpy) and reads the section and slice there.
  const schema::TrackZone z(zone);
  const schema::TrackPosition track(vehicle_accessors::VehicleIdentity(z.vehicle()));
  const Position position = {track.route_section(), track.route_slice()};
  z.set_inside(0);
  const schema::TrackZoneRangeList list(z.range_nodes_address());
  int32_t last = -1;
  for (uint32_t i = 0; i < uint32_t(int32_t(int16_t(z.range_count()))); i++) {
    const uint32_t node = NodeAt(list, i);
    const uint32_t range = uint32_t(Slot(list, node)) * schema::RouteRange::kSize + z.ranges_address();
    last = int32_t(RangeUpdate(range, position));
    if (last != 0) {
      z.set_inside(1);
      break;
    }
  }
  return last;
}

bool ZoneRangesInsert(uint32_t list, uint32_t range, uint32_t position,
                      uint32_t* copy_to) {
  ITC_NATIVE_RUNNING("sub_8228BBA8 ZoneRanges::Insert");
  const schema::TrackZoneRangeList ranges(list);
  // List16::Link (sub_821531C0) over the zone's list, through its own view
  // (host memory, E5 step 4).
  ITC_NATIVE_RUNNING("sub_821531C0 List16::Link");
  ListLink(ranges, int16_t(position));
  const uint32_t node = NodeAt(ranges, position);
  const uint32_t to = uint32_t(Slot(ranges, node)) * schema::RouteRange::kSize + ranges.ranges_address();
  *copy_to = to;
  return to < 0xA0000000u && c_runtime::Memcpy(to, range, schema::RouteRange::kSize);
}


// --- The zones' owner ---

uint32_t RacersVehicle(uint32_t index) {
  ITC_NATIVE_RUNNING("sub_820C9718 Racers::Vehicle");
  // The racer's entry (the manager's +2308 list, a pointer each).
  const schema::MinimapRacerEntry racer(Load32(TrackZonesGlobals::racers_manager().racers_address() + 4 * index));
  if (racer.address == 0 || (racer.flags() & 0x40) == 0) {
    return 0;
  }
  return vehicle_accessors::VehicleGet(racer.vehicle_index());
}

void OwnerConstruct(uint32_t owner) {
  ITC_NATIVE_RUNNING("sub_8228B608 TrackZones::TrackZones");
  const schema::TrackZones o(owner);
  for (uint32_t i = 0; i < kZones; i++) {
    o.zone(i).set_vtable(TrackZonesGlobals::zone_vtables_address() + 12 * i);
  }
}

namespace {

// The zone `steps` along the owner's list (its data slot's word).
uint32_t ListedZone(uint32_t owner, uint32_t steps) {
  const schema::List128 list(owner);
  const uint32_t node = NodeAt(list, steps);
  return ListLoad(list, uint32_t(Slot(list, node)) * 4 + WordsOffset(list), 4);
}

// The zone's vtable slot at `offset`.
uint32_t ZoneSlot(uint32_t zone, uint32_t offset) {
  return Load32(schema::TrackZone(zone).vtable() + offset);
}

}  // namespace

bool OwnerCreate(uint32_t stack, const OwnerCalls& calls,
                 const SetupCalls& setup_calls, uint64_t* r3) {
  ITC_NATIVE_RUNNING("sub_8228E788 TrackZones::Create");
  if (!hooks::NativeHeapActive()) {
    return false;
  }
  const uint32_t word = TrackZonesGlobals::race_data().added_count();
  // Host memory (E5 step 4): the original's operator new (sub_825A6880).
  const uint32_t owner = schema::TrackZones::New().address;
  if (owner != 0) {
    OwnerConstruct(owner);
  }
  TrackZonesGlobals::set_track_zones(owner);
  // The player: 1 in mode 6 with the word 2, the current stage's word +0
  // not 1 (Stages::Copy's copy of it, read in place) and 0x826C7824 0.
  const schema::RaceData race = TrackZonesGlobals::race_data();
  uint32_t player = 0;
  if (int32_t(race.kind()) == 6 && int32_t(word) == 2) {
    const schema::Stages stages(race.stages_address());
    const schema::RaceStage stage(stages.address + schema::RaceStage::kSize * stages.current());
    if (int32_t(stage.type()) != 1 && int32_t(TrackZonesGlobals::human_flag()) == 0) {
      player = 1;
    }
  }
  const uint32_t vehicle = RacersVehicle(player);
  // The list reset.
  // The list reset (node 127's next at +508).
  const schema::TrackZones o(owner);
  const schema::List128 list(owner);
  Reset<128>(list);
  o.set_free(0);
  o.set_count(0);
  ListStore(list, 508, 2, 0xFFFF);
  o.set_list_518(0xFFFF);
  o.set_list_514(0xFFFF);
  o.set_head(0xFFFF);
  for (uint32_t i = 0; i < kZones; i++) {
    const uint32_t position = i == 0 ? 0 : uint32_t(int32_t(int16_t(o.count())));
    List128Insert(owner, o.zone(i).address, position);
  }
  // Each zone's set-up, from the original's frame (240 bytes; the index
  // and vehicle at +96 for a set-up that isn't native).
  const uint32_t frame = stack - 240;
  for (uint32_t i = 0; i < kZones; i++) {
    const uint32_t zone = ListedZone(owner, i);
    const uint32_t function = ZoneSlot(zone, 0);
    uint32_t number = kZones;
    for (uint32_t n = 0; n < kZones; n++) {
      if (SetupAddress(n) == function) {
        number = n;
        break;
      }
    }
    if (number < kZones) {
      *r3 = ZoneSetup(number, zone, i, vehicle, frame, setup_calls);
    } else {
      Store32(frame + 96, i);
      Store32(frame + 100, vehicle);
      *r3 = calls.call(calls.user, function, zone, frame + 96, true, frame, 0x8228F078);
    }
  }
  return true;
}

bool OwnerDestroy(uint32_t* r3) {
  ITC_NATIVE_RUNNING("sub_8228B500 TrackZones::Destroy");
  if (!hooks::NativeHeapActive()) {
    return false;
  }
  const uint32_t owner = TrackZonesGlobals::track_zones().address;
  if (owner != 0 && !memory::IsHeapBlock(owner)) {
    return false;
  }
  if (owner != 0) {
    // The original's operator delete (sub_825A70E8): Delete for the host
    // object (E5 step 4); a guest block isn't expected (the lifted
    // original's operator new is a host_alloc too).
    if (memory::IsHandle(owner)) {
      schema::TrackZones(owner).Delete();
    } else {
      memory::crt::OperatorDelete(owner);
    }
    TrackZonesGlobals::set_track_zones(uint32_t(0));
  }
  *r3 = owner;
  return true;
}

uint64_t OwnerUpdate(uint32_t owner, uint32_t stack, const OwnerCalls& calls) {
  ITC_NATIVE_RUNNING("sub_8228BD30 TrackZones::Update");
  const uint32_t frame = stack - 112;
  uint64_t r3 = owner;
  const schema::TrackZones o(owner);
  for (uint32_t i = 0; i < uint32_t(int32_t(int16_t(o.count()))); i++) {
    const uint32_t zone = ListedZone(owner, i);
    const uint32_t function = ZoneSlot(zone, 4);
    if (function == 0x8228BC80) {
      // Zone::Update's r3: its last range's result, or with no ranges
      // where its memcpy left it (its frame + 80).
      const int32_t last = ZoneUpdate(zone);
      r3 = last < 0 ? uint64_t(frame - 208 + 80) : uint64_t(last);
    } else {
      r3 = calls.call(calls.user, function, zone, 0, false, frame, 0x8228BDA4);
    }
  }
  return r3;
}

uint64_t OwnerIsInside(uint32_t owner, uint32_t i, uint32_t stack, uint32_t lr,
                       const OwnerCalls& calls) {
  ITC_NATIVE_RUNNING("sub_8228BDD0 TrackZones::IsInside");
  const uint32_t zone = ListedZone(owner, i);
  const uint32_t function = ZoneSlot(zone, 8);
  if (function == 0x8228B4F8) {
    return ZoneIsInside(zone);
  }
  return calls.call(calls.user, function, zone, 0, false, stack, lr);
}

// --- The zones' set-ups ---

namespace {

struct SetupRange {
  Position start, end;
  int32_t branch;  // the section added to take at forks, or -1
};

struct Setup {
  uint32_t address;
  uint32_t frame_bytes;
  uint32_t first, count;  // its ranges in kSetupRanges
};

// The 70 zones' set-ups (slot 0 of each zone's vtable, 0x82011AF0 + 12 x i),
// read from generated/: each one's frame size, then its ranges (start,
// end, the section added to take at forks or -1), in the order made.
const SetupRange kSetupRanges[] = {
    {{248, 0}, {248, 43}, -1},
    {{186, 113}, {183, 25}, -1},
    {{287, 4}, {288, 23}, -1},
    {{288, 24}, {289, 24}, -1},
    {{224, 112}, {178, 31}, -1},
    {{119, 43}, {125, 21}, -1},
    {{115, 52}, {116, 23}, -1},
    {{95, 10}, {97, 17}, -1},
    {{139, 10}, {139, 51}, -1},
    {{109, 40}, {91, 41}, -1},
    {{6, 12}, {6, 53}, -1},
    {{9, 69}, {9, 108}, -1},
    {{2, 17}, {2, 25}, -1},
    {{270, 52}, {272, 21}, -1},
    {{206, 1}, {207, 17}, -1},
    {{25, 9}, {26, 15}, -1},
    {{265, 5}, {265, 45}, -1},
    {{199, 1}, {200, 25}, -1},
    {{260, 40}, {261, 23}, -1},
    {{203, 127}, {171, 17}, -1},
    {{46, 17}, {47, 17}, -1},
    {{252, 94}, {253, 17}, -1},
    {{194, 22}, {174, 17}, -1},
    {{76, 89}, {83, 19}, -1},
    {{30, 683}, {29, 19}, -1},
    {{56, 210}, {57, 25}, -1},
    {{276, 81}, {277, 23}, -1},
    {{219, 77}, {220, 19}, -1},
    {{140, 19}, {142, 9}, -1},
    {{14, 99}, {16, 0}, -1},
    {{33, 5}, {35, 13}, -1},
    {{72, 104}, {73, 11}, -1},
    {{246, 39}, {246, 87}, -1},
    {{181, 88}, {182, 14}, -1},
    {{246, 88}, {247, 26}, -1},
    {{181, 25}, {181, 87}, -1},
    {{248, 0}, {249, 68}, -1},
    {{186, 113}, {185, 25}, -1},
    {{249, 69}, {250, 53}, -1},
    {{251, 14}, {251, 93}, -1},
    {{186, 40}, {186, 80}, -1},
    {{252, 94}, {256, 15}, -1},
    {{252, 94}, {242, 25}, 239},
    {{194, 22}, {191, 20}, 188},
    {{194, 22}, {177, 25}, 174},
    {{76, 89}, {82, 28}, 79},
    {{76, 89}, {257, 0}, 83},
    {{258, 1}, {258, 155}, -1},
    {{193, 55}, {194, 21}, -1},
    {{260, 40}, {263, 17}, 261},
    {{260, 40}, {237, 15}, 235},
    {{203, 127}, {197, 25}, 195},
    {{203, 127}, {173, 14}, 171},
    {{46, 17}, {49, 26}, 47},
    {{46, 17}, {52, 15}, 50},
    {{264, 45}, {264, 120}, -1},
    {{202, 5}, {203, 77}, -1},
    {{265, 5}, {267, 17}, -1},
    {{199, 1}, {202, 6}, -1},
    {{269, 74}, {269, 236}, -1},
    {{204, 119}, {205, 21}, -1},
    {{270, 52}, {274, 31}, -1},
    {{270, 52}, {234, 9}, 232},
    {{206, 1}, {209, 20}, 207},
    {{206, 1}, {1, 2}, 168},
    {{25, 9}, {24, 22}, 22},
    {{25, 9}, {28, 30}, 26},
    {{276, 81}, {277, 23}, -1},
    {{210, 0}, {210, 131}, -1},
    {{278, 80}, {279, 21}, -1},
    {{215, 5}, {217, 18}, -1},
    {{223, 41}, {212, 3}, -1},
    {{280, 15}, {280, 55}, -1},
    {{281, 15}, {281, 55}, -1},
    {{221, 51}, {223, 40}, -1},
    {{222, 51}, {223, 40}, -1},
    {{282, 0}, {285, 11}, -1},
    {{283, 0}, {285, 11}, -1},
    {{219, 77}, {221, 50}, -1},
    {{219, 77}, {222, 50}, -1},
    {{286, 0}, {286, 50}, -1},
    {{219, 24}, {219, 55}, -1},
    {{287, 4}, {290, 7}, 288},
    {{287, 4}, {245, 9}, 243},
    {{225, 17}, {227, 13}, -1},
    {{178, 17}, {180, 9}, -1},
    {{119, 43}, {124, 14}, 122},
    {{119, 43}, {127, 28}, 125},
    {{290, 8}, {291, 14}, -1},
    {{224, 112}, {94, 25}, 243},
    {{291, 15}, {291, 80}, -1},
    {{224, 75}, {224, 110}, -1},
    {{115, 52}, {119, 3}, 113},
    {{95, 10}, {103, 17}, 96},
    {{95, 10}, {103, 17}, 97},
    {{115, 20}, {115, 51}, -1},
    {{0, 0}, {0, 0}, -1},
    {{113, 37}, {114, 97}, -1},
    {{105, 145}, {106, 36}, -1},
    {{112, 232}, {113, 36}, -1},
    {{107, 10}, {107, 78}, -1},
    {{107, 288}, {107, 348}, -1},
    {{111, 112}, {111, 257}, -1},
    {{139, 10}, {146, 12}, 142},
    {{109, 40}, {93, 13}, 91},
    {{151, 1}, {152, 45}, -1},
    {{161, 55}, {161, 149}, -1},
    {{6, 12}, {8, 69}, -1},
    {{9, 69}, {11, 16}, -1},
    {{5, 20}, {5, 90}, -1},
    {{12, 80}, {13, 70}, -1},
    {{17, 27}, {19, 13}, -1},
    {{30, 205}, {30, 292}, -1},
    {{45, 374}, {45, 504}, -1},
    {{30, 683}, {34, 20}, 31},
    {{38, 0}, {44, 35}, -1},
    {{55, 258}, {55, 476}, -1},
    {{75, 271}, {75, 379}, -1},
    {{56, 75}, {56, 181}, -1},
    {{72, 104}, {74, 20}, 73},
    {{56, 210}, {58, 35}, 57},
    {{67, 56}, {72, 10}, 69},
    {{67, 56}, {72, 10}, 70},
};

const Setup kSetups[kZones] = {
    {0x8228BE20, 1184, 0, 1},
    {0x8228BE88, 1184, 1, 1},
    {0x8228BEF0, 1184, 2, 1},
    {0x8228BF58, 1184, 3, 1},
    {0x8228BFC0, 1184, 4, 1},
    {0x8228C028, 1184, 5, 1},
    {0x8228C090, 1184, 6, 1},
    {0x8228C0F8, 1184, 7, 1},
    {0x8228C160, 1184, 8, 1},
    {0x8228C1C8, 1184, 9, 1},
    {0x8228C230, 1184, 10, 1},
    {0x8228C298, 1184, 11, 1},
    {0x8228C300, 1184, 12, 1},
    {0x8228C368, 1184, 13, 1},
    {0x8228C3D0, 1184, 14, 1},
    {0x8228C438, 1184, 15, 1},
    {0x8228C4A0, 1184, 16, 1},
    {0x8228C508, 1184, 17, 1},
    {0x8228C570, 1184, 18, 1},
    {0x8228C5D8, 1184, 19, 1},
    {0x8228C640, 1184, 20, 1},
    {0x8228C6A8, 1184, 21, 1},
    {0x8228C710, 1184, 22, 1},
    {0x8228C778, 1184, 23, 1},
    {0x8228C7E0, 1184, 24, 1},
    {0x8228C848, 1184, 25, 1},
    {0x8228C8B0, 1184, 26, 1},
    {0x8228C918, 1184, 27, 1},
    {0x8228C980, 1184, 28, 1},
    {0x8228C9E8, 1184, 29, 1},
    {0x8228CA50, 1184, 30, 1},
    {0x8228CAB8, 1184, 31, 1},
    {0x8228CB20, 1184, 32, 2},
    {0x8228CBC8, 1184, 34, 2},
    {0x8228CC70, 1184, 36, 2},
    {0x8228CD18, 1184, 38, 1},
    {0x8228CD80, 1184, 39, 2},
    {0x8228CE20, 1200, 41, 6},
    {0x8228CFC8, 1184, 47, 2},
    {0x8228D070, 1216, 49, 6},
    {0x8228D220, 1184, 55, 2},
    {0x8228D2C8, 1184, 57, 2},
    {0x8228D370, 1184, 59, 2},
    {0x8228D418, 1200, 61, 6},
    {0x8228D5C0, 1184, 67, 2},
    {0x8228D668, 1184, 69, 2},
    {0x8228D710, 1184, 71, 1},
    {0x8228D778, 1200, 72, 4},
    {0x8228D870, 1200, 76, 4},
    {0x8228D968, 1184, 80, 2},
    {0x8228DA08, 1200, 82, 6},
    {0x8228DBA8, 1184, 88, 2},
    {0x8228DC60, 1184, 90, 2},
    {0x8228DD00, 1216, 92, 3},
    {0x8228DDE8, 1184, 95, 1},
    {0x8228DE50, 1184, 96, 1},
    {0x8228DEB0, 1184, 97, 2},
    {0x8228DF58, 1184, 99, 2},
    {0x8228E000, 1184, 101, 1},
    {0x8228E068, 1184, 102, 1},
    {0x8228E0D0, 1184, 103, 2},
    {0x8228E190, 1184, 105, 2},
    {0x8228E238, 1184, 107, 2},
    {0x8228E2E8, 1184, 109, 2},
    {0x8228E390, 1184, 111, 1},
    {0x8228E3F8, 1184, 112, 2},
    {0x8228E498, 1184, 114, 2},
    {0x8228E550, 1184, 116, 2},
    {0x8228E5F0, 1184, 118, 2},
    {0x8228E6A0, 1216, 120, 3},
};

// The range a set-up builds on its stack (the original's r1 + 96).
constexpr uint32_t kSetupRange = 96;

std::string SetupName(uint32_t number) {
  return std::format("sub_{:08X} Zone{}::Setup", kSetups[number].address, number);
}

uint32_t RunSetup(uint32_t number, uint32_t zone, uint32_t index,
                  uint32_t vehicle, uint32_t stack, const SetupCalls& calls) {
  const Setup& setup = kSetups[number];
  const uint32_t frame = stack - setup.frame_bytes;
  const uint32_t range = frame + kSetupRange;
  ZoneReset(zone, index, vehicle);
  uint32_t r3 = 0;
  for (uint32_t i = 0; i < setup.count; i++) {
    const SetupRange& made = kSetupRanges[setup.first + i];
    RangeInit(range, made.start, made.end);
    if (made.branch >= 0) {
      RangeAddBranch(range, uint32_t(made.branch));
    }
    const schema::TrackZone z(zone);
    if (!ZoneRangesInsert(z.range_nodes_address(), range,
                          uint32_t(int32_t(int16_t(z.range_count()))), &r3)) {
      calls.copy(calls.user, r3, range, frame);
    }
  }
  return r3;
}

// One function a set-up, each with its own print.
template <uint32_t N>
uint32_t SetupOf(uint32_t zone, uint32_t index, uint32_t vehicle, uint32_t stack,
                 const SetupCalls& calls) {
  ITC_NATIVE_RUNNING(SetupName(N));
  return RunSetup(N, zone, index, vehicle, stack, calls);
}

using SetupFunction = uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t,
                                   const SetupCalls&);

template <size_t... N>
constexpr std::array<SetupFunction, kZones> SetupFunctions(std::index_sequence<N...>) {
  return {SetupOf<uint32_t(N)>...};
}

constexpr std::array<SetupFunction, kZones> kSetupFunctions =
    SetupFunctions(std::make_index_sequence<kZones>());

}  // namespace

uint32_t SetupAddress(uint32_t number) {
  return kSetups[number].address;
}

uint32_t SetupFrameBytes(uint32_t number) {
  return kSetups[number].frame_bytes;
}

uint32_t ZoneSetup(uint32_t number, uint32_t zone, uint32_t index,
                   uint32_t vehicle, uint32_t stack, const SetupCalls& calls) {
  return kSetupFunctions[number](zone, index, vehicle, stack, calls);
}

}  // namespace track_zones
