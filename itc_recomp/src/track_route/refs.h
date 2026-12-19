// The route file's objects and the route positions as resolved references
// (docs/archived_docs/hot-path-host-order.md, "Native code takes pointers"): a 360 address
// is turned once into a host pointer, and the fields are read through it
// with no address arithmetic or lookup per field.
//
// The file's objects (its header, a section with its 12 links, a slice)
// point into the file's host-order copy (file_words.h). The file is loaded
// whole and copied before any native reader runs, so there's no read of the
// blob behind it: a field read of an object the copy doesn't hold stops the
// program, named (NotInCopy). The copy is the one current
// when the file (RouteFile) was resolved; its sections and slices resolve
// against the same copy (a copy replaced or dropped is deleted only at the
// change after, so it stays valid through a call).
//
// A route position (TrackRoutePosition: halfwords +0 the section, +2 the
// slice) is a vehicle's track position's (+4 of its host struct, host
// order), a plain block's (a blob, a stack frame, a record, in the 360's
// byte order), a link of the file read as a position (the copy's word:
// section high, slice low; read only), or else read and written through
// guest.h as schema::TrackRoutePosition does. The same values as the view's.

#pragma once

#include "track_route/file_words.h"

#include "schema/collision_world.h"
#include "schema/track_route.h"
#include "track_collision/track_collision.h"

#include <bit>
#include <cstddef>
#include <cstdint>

namespace track_route {

// The copy's words for the `size` bytes at `address` (a word-aligned
// object wholly in the copy), or nullptr.
[[gnu::always_inline]] inline const uint32_t* FileObjectIn(const FileCopy* copy, uint32_t address,
                                                          uint32_t size) {
  if (copy == nullptr || (address & 3) != 0) {
    return nullptr;
  }
  const uint32_t offset = address - copy->base;
  if (offset >= copy->size || copy->size - offset < size) {
    return nullptr;
  }
  return &copy->words[offset >> 2];
}
// FileU32 against a given copy (the blob through plain:: when it doesn't
// hold the word).
[[gnu::always_inline]] inline uint32_t FileU32In(const FileCopy* copy, uint32_t address) {
  if (const uint32_t* w = FileObjectIn(copy, address, 4)) [[likely]] {
    return *w;
  }
  return track_collision::plain::LoadU32(address);
}

// A read of the route file's object at `address` with no copy holding it
// (track_route.cpp): logs it and stops the program.
[[noreturn, gnu::cold]] void NotInCopy(uint32_t address);

// An object of the route file: its first word in the copy (nullptr when
// the copy doesn't hold it: reading it then stops the program). Offsets are
// the 360 layout's (constants at the call sites).
struct FileObject {
  const FileCopy* copy = nullptr;  // the copy the object was resolved in
  const uint32_t* w = nullptr;     // the object's first word in it, or nullptr
  uint32_t address = 0;            // its 360 address

  FileObject() = default;
  FileObject(const FileCopy* c, uint32_t a, uint32_t size)
      : copy(c), w(FileObjectIn(c, a, size)), address(a) {}

  // The copy's fields. The route file is loaded whole before any native
  // reader runs and copied at OnLoaded's end, so an object of it is always
  // in the copy; a read of one that isn't stops the program, named.
  [[gnu::always_inline]] uint32_t U32(uint32_t o) const {
    if (w == nullptr) [[unlikely]] {
      NotInCopy(address + o);
    }
    return w[o >> 2];
  }
  [[gnu::always_inline]] uint16_t U16(uint32_t o) const {
    const uint32_t word = U32(o & ~3u);
    return uint16_t((o & 2) != 0 ? word : word >> 16);
  }
  [[gnu::always_inline]] uint8_t U8(uint32_t o) const {
    return uint8_t(U32(o & ~3u) >> (24 - 8 * (o & 3)));
  }
  [[gnu::always_inline]] float F(uint32_t o) const { return std::bit_cast<float>(U32(o)); }
};

// A slice's record (84 bytes: TrackRouteSlice).
struct SliceRef : FileObject {
  static constexpr uint32_t kSize = 84;
  SliceRef() = default;
  SliceRef(const FileCopy* c, uint32_t a) : FileObject(c, a, kSize) {}
  float center_x() const { return F(0); }
  float center_y() const { return F(4); }
  float center_z() const { return F(8); }
  float width() const { return F(12); }
  float left_margin() const { return F(16); }
  float right_margin() const { return F(20); }
  float raised() const { return F(24); }
  float lowered() const { return F(28); }
  uint32_t mesh_cell() const { return U32(32); }
  uint16_t mesh_section() const { return U16(32); }
  uint16_t mesh_slice() const { return U16(34); }
  float side_x() const { return F(36); }
  float side_z() const { return F(40); }
  float forward_x() const { return F(44); }
  float forward_z() const { return F(48); }
  uint8_t lanes() const { return U8(56); }
  uint8_t kind() const { return U8(57); }
  uint16_t corner_count() const { return U16(58); }
};

struct RoutePos;

// A section (its 124-byte header: TrackRouteSection), with its 12 links
// (+28: a word each, the section halfword high, the slice low).
struct SectionRef : FileObject {
  static constexpr uint32_t kSize = 124;
  SectionRef() = default;
  SectionRef(const FileCopy* c, uint32_t a) : FileObject(c, a, kSize) {}
  uint16_t slice_count() const { return U16(0); }
  uint8_t kind() const { return U8(2); }
  // The kind's low four bits (the readers' Kind).
  uint32_t kind4() const { return kind() & 0xF; }
  uint8_t branch() const { return U8(3); }
  float min_x() const { return F(4); }
  float min_y() const { return F(8); }
  float min_z() const { return F(12); }
  float max_x() const { return F(16); }
  float max_y() const { return F(20); }
  float max_z() const { return F(24); }
  // Link `i` (0 to 11): its section (-1 none) and its slice there.
  uint16_t link_section(uint32_t i) const { return U16(28 + 4 * i); }
  uint16_t link_slice(uint32_t i) const { return U16(30 + 4 * i); }
  // Link `i` for an index the callers hand on unchecked (any 16-bit
  // value): past the 12, read by address as FileU16 reads it.
  uint16_t link_section_any(uint32_t i) const {
    return i < 12 ? link_section(i) : FileU16(link_address(i));
  }
  uint32_t links_address() const { return address + 28; }
  uint32_t link_address(uint32_t i) const { return address + 28 + 4 * i; }
  // Link `i` read as a route position (read only).
  inline RoutePos link(uint32_t i) const;
  // The link lanes' byte table (+76, 8 a link).
  uint32_t link_lanes_address() const { return address + 76; }
  // The signed lane byte at +76 + 8 x link + lane (read as FileU8 reads
  // it; the table runs past the header, so by address).
  uint8_t link_lane(uint32_t link, uint32_t lane) const {
    return FileU8(address + 76 + link * 8 + lane);
  }
  // The slices' records (+124, 84 bytes each).
  uint32_t slices_address() const { return address + 124; }
  // Slice `i`'s record (the 32-bit wrap of the original's 64-bit sum).
  SliceRef slice(int32_t i) const { return SliceRef(copy, address + 124 + uint32_t(i) * SliceRef::kSize); }
};

// A route's file ([route + 0], TrackRouteFile): +0 the sections' count, +8 a
// slice's length, +12 the sections' table.
struct RouteFile : FileObject {
  static constexpr uint32_t kSize = 16;
  RouteFile() = default;
  // The file at `file`, against the current copy.
  static RouteFile At(uint32_t file) {
    RouteFile r;
    static_cast<FileObject&>(r) = FileObject(g_file_copy.load(std::memory_order_acquire), file, kSize);
    return r;
  }
  // The file of the route at `route` (its word +0, read through the view as
  // Route(route).file() reads it).
  static RouteFile OfRoute(uint32_t route) { return At(schema::TrackRoute(route).file().address); }
  uint32_t section_count() const { return U32(0); }
  float slice_length() const { return F(8); }
  uint32_t sections() const { return U32(12); }
  // The table's section `number` (its low 16 bits): its address, and the
  // section resolved (the table's word read as SectionIn reads it).
  uint32_t section_address(uint32_t number) const {
    const uint32_t a = sections() + (number & 0xFFFF) * 4;
    const uint32_t* entry = FileObjectIn(copy, a, 4);
    if (entry == nullptr) [[unlikely]] {
      NotInCopy(a);
    }
    return *entry;
  }
  SectionRef section(uint32_t number) const { return SectionRef(copy, section_address(number)); }
  // A section by its address (a table word read before).
  SectionRef section_at(uint32_t address) const { return SectionRef(copy, address); }
};

static_assert(offsetof(schema::TrackPositionData, route_section) == 4 &&
              offsetof(schema::TrackPositionData, route_slice) == 6);

// A route position, resolved once (see the top).
struct RoutePos {
  uint16_t* h = nullptr;        // a vehicle's track position's route_section (route_slice after it)
  uint8_t* p = nullptr;         // a plain block's bytes (360 order)
  const uint32_t* w = nullptr;  // a link's word in the file's copy (read only)
  uint32_t address = 0;

  // The position at `a` (never the copy's: writable).
  static RoutePos At(uint32_t a) {
    RoutePos r;
    r.address = a;
    r.p = track_collision::plain::Bytes(a, 4);
    if (r.p == nullptr) {
      uint32_t in = 0;
      uint8_t* const v = track_collision::InVehicleTrackPositions(a, &in);
      if (v != nullptr && in == 4) {
        r.h = reinterpret_cast<uint16_t*>(v);
      }
    }
    return r;
  }
  // A vehicle's track position's route position (no lookup).
  static RoutePos Of(schema::TrackPositionData* t, uint32_t a) {
    RoutePos r;
    r.h = &t->route_section;
    r.address = a;
    return r;
  }
  // A link word of the file's copy read as a position (`a` its address).
  static RoutePos Link(const uint32_t* word, uint32_t a) {
    RoutePos r;
    r.w = word;
    r.address = a;
    return r;
  }

  schema::TrackRoutePosition view() const { return schema::TrackRoutePosition(address); }

  [[gnu::always_inline]] uint16_t section() const {
    if (p) {
      return track_collision::plain::U16At(p);
    }
    if (h) {
      return h[0];
    }
    if (w) {
      return uint16_t(*w >> 16);
    }
    return view().section();
  }
  [[gnu::always_inline]] uint16_t slice() const {
    if (p) {
      return track_collision::plain::U16At(p + 2);
    }
    if (h) {
      return h[1];
    }
    if (w) {
      return uint16_t(*w);
    }
    return view().slice();
  }
  // The section and slice as one word (section in the high halfword), as
  // the view's packed() reads it.
  [[gnu::always_inline]] uint32_t packed() const {
    if (p) {
      return track_collision::plain::U32At(p);
    }
    if (h) {
      return (uint32_t(h[0]) << 16) | h[1];
    }
    if (w) {
      return *w;
    }
    return view().packed();
  }
  // The setters store where the view stores (a link of the file through
  // guest.h, as before: nothing writes those).
  void set_section(uint16_t v) const {
    if (p) {
      track_collision::plain::StoreU16At(p, v);
    } else if (h) {
      h[0] = v;
    } else {
      view().set_section(v);
    }
  }
  void set_slice(uint16_t v) const {
    if (p) {
      track_collision::plain::StoreU16At(p + 2, v);
    } else if (h) {
      h[1] = v;
    } else {
      view().set_slice(v);
    }
  }
  // The word's store (the view's set_packed: the section from the high
  // halfword, the slice from the low).
  void set_packed(uint32_t v) const {
    if (p) {
      track_collision::plain::StoreU32At(p, v);
    } else if (h) {
      h[0] = uint16_t(v >> 16);
      h[1] = uint16_t(v);
    } else {
      view().set_packed(v);
    }
  }
};

inline RoutePos SectionRef::link(uint32_t i) const {
  return w ? RoutePos::Link(w + 7 + i, link_address(i)) : RoutePos::At(link_address(i));
}

// A point the route's functions read (its x, y, z), resolved once
// (track_collision::VecRef: a vehicle's track position's point in its host
// struct, a blob's bytes in place, else guest.h; the same values).
struct PointRef {
  track_collision::VecRef v;
  static PointRef At(uint32_t a) { return PointRef{track_collision::VecRef::Guest(a, 12)}; }
  float x() const { return v.F(0); }
  float y() const { return v.F(4); }
  float z() const { return v.F(8); }
};

// --- The route's functions on resolved references (track_route.cpp), what
// native code calls (resolving once per caller). The uint32_t forms in
// track_route.h, for the ITC entries, resolve their arguments once and call
// these; the functions without one are documented here, the others there.
// Masks, paths, lanes, counts, scores, outputs and frames stay 360
// addresses (their words read and written as before); `record` is a slice
// record of the file (SliceRef), `section` a section number unless typed. ---

void LanePoint(const RouteFile& file, uint32_t out, const RoutePos& position, int32_t lane);
uint32_t LaneAt(const RouteFile& file, const PointRef& point, const RoutePos& position);
int32_t Link(const RouteFile& file, uint32_t section, uint32_t link);
int32_t SpecialSection(const RouteFile& file, const RoutePos& position);
uint32_t SliceTest(const RouteFile& file, const RoutePos& position);
// TrackRoute::IsMainRoad (sub_820F8E98): 1 for a section not of kinds 1 to
// 4 whose branch number isn't 7, 8 or 29.
uint32_t IsMainRoad(const RouteFile& file, const RoutePos& position);
uint32_t SectionOutcode(const RouteFile& file, const PointRef& point, uint32_t section);

// TrackRoute::StepForward (sub_820F8B48): the next section by the forward
// links 2, 1, 0 (2 and 1 not to kinds 2 or 4), the slice less the word at
// `count`. 1 when one was taken.
uint32_t StepForward(const RouteFile& file, const RoutePos& position, uint32_t count);
// TrackRoute::BranchesMatching (sub_820F8BD0): the forward links of the
// section (a pointer) not to kinds 2 or 4 whose branch number's bit is in
// the word at `mask`, written to `out` (section, link index); their count.
uint32_t BranchesMatching(const RouteFile& file, uint32_t out, const SectionRef& section,
                          uint32_t mask);
// TrackRoute::StepAlongPath (sub_820F8C58): the first section of the path
// (halfwords, ending with a negative one) a forward link leads to, the slice
// less the word at `count`. 1 when found.
uint32_t StepAlongPath(const RouteFile& file, const RoutePos& position, uint32_t count,
                       uint32_t path);
// TrackRoute::StepForwardMasked (sub_820F93A0): the first mask (a list of
// words ending with 0) with a matching branch (BranchesMatching) gives the
// next section; none, StepForward. 1 when one was taken.
uint32_t StepForwardMasked(const RouteFile& file, const RoutePos& position, uint32_t count,
                           uint32_t masks);
// TrackRoute::NormalizeForward (sub_820F9EA8): while the slice is past the
// section's last, the next section (StepForwardMasked with masks, else
// StepForward); when none, the last slice (or the position (0, 0) with a
// section above 0x7FFF) and 0. 1 once it's in the section.
uint32_t NormalizeForward(const RouteFile& file, const RoutePos& position, uint32_t masks);
// TrackRoute::StepForwardLane (sub_820F9448): the forward link whose lanes
// hold the halfword lane at `lane` (changed: the lane over the link), else
// links 2, 1, 0 onto the last lane; the slice less the word at `count`. 1
// when a section was taken.
uint32_t StepForwardLane(const RouteFile& file, const RoutePos& position, uint32_t lane,
                         uint32_t count);
// TrackRoute::StepForwardLaneMasked (sub_820F9600): StepForwardLane by the
// branch masks' first matches. 1 when a section was taken.
uint32_t StepForwardLaneMasked(const RouteFile& file, const RoutePos& position, uint32_t lane,
                               uint32_t count, uint32_t masks);
// TrackRoute::StepBack (sub_820F8A58): the previous section by the back
// links 5, 4, 3 (its row), the slice plus its slices' count. 1 when one was
// taken.
uint32_t StepBack(const RouteFile& file, const RoutePos& position);
// TrackRoute::NormalizeBack (sub_820F9320): StepBack while the slice is
// negative; when none, slice 0 (or the position (0, 0) with a negative
// section) and 0. 1 once the slice isn't negative.
uint32_t NormalizeBack(const RouteFile& file, const RoutePos& position);
uint32_t Normalize(const RouteFile& file, const RoutePos& position, uint32_t masks);
// TrackRoute::NormalizeForwardPath (sub_820F9F58): with a path, while past
// the section's end, StepAlongPath, else StepForward; when neither (or with
// no path), NormalizeForward with the masks. 1 once in the section.
uint32_t NormalizeForwardPath(const RouteFile& file, const RoutePos& position, uint32_t path,
                              uint32_t masks);
uint32_t NormalizePath(const RouteFile& file, const RoutePos& position, uint32_t path,
                       uint32_t masks);
uint32_t NormalizeLane(const RouteFile& file, const RoutePos& position, uint32_t lane);
uint32_t NormalizeLaneMasked(const RouteFile& file, const RoutePos& position, uint32_t lane,
                             uint32_t masks);

// TrackRoute::Point (sub_820FA860): a copy of the position (at `frame` +
// 80, the original's frame) normalized; when on the route, out (x, y, z,
// 1.0) = its slice's center. Returns the copy's section.
uint32_t Point(const RouteFile& file, uint32_t out, const RoutePos& position, uint32_t frame);
// TrackRoute::AlongSlice (sub_820FAE78): the point's offset along the road
// from the slice's center (`record`): 0 within a slice's length, 2 before,
// 1 past. The next slice's position (at `frame` + 80) normalized when past.
uint32_t AlongSlice(const RouteFile& file, const PointRef& point, const RoutePos& position,
                    const SliceRef& record, uint32_t frame);
// TrackRoute::Locate (sub_820FAF88): AlongSlice's answer (1 past, 2
// before); within it, 5 beyond the left margin (+16), 6 beyond the right
// (+20), else 0. `frame`: the original's (AlongSlice's below it).
uint32_t Locate(const RouteFile& file, const PointRef& point, const RoutePos& position,
                const SliceRef& record, uint32_t frame);
// TrackRoute::LocateShoulder (sub_820FB030): as Locate, and within the
// margins 3 or 4 beyond half the width plus 0.5 on the left or right.
uint32_t LocateShoulder(const RouteFile& file, const PointRef& point, const RoutePos& position,
                        const SliceRef& record, uint32_t frame);
uint32_t LocateAt(const RouteFile& file, const PointRef& point, const RoutePos& position,
                  uint32_t frame);
uint32_t ToMainRoad(const RouteFile& file, const RoutePos& position, uint32_t flag,
                    uint32_t frame);
// TrackRoute::NoteShoulder (sub_820FB100): LocateShoulder on the position's
// slice; on a shoulder (3 or 4) nearer the slice's center (squared, in 3D)
// than the float at `distance`, the position into `best` and the distance
// into `distance`. Returns LocateShoulder's answer. `frame`: the original's.
uint32_t NoteShoulder(const RouteFile& file, const PointRef& point, const RoutePos& position,
                      const RoutePos& best, uint32_t distance, uint32_t frame);
// TrackRoute::TakeBranch (sub_820FA4A8): 1 when on the route; past the end,
// the n-th (the word at `which`, from 0) forward link (its row), before the
// start the n-th back link, the slice moved by a section's count, then
// Normalize; 0 when there's no n-th.
uint32_t TakeBranch(const RouteFile& file, const RoutePos& position, uint32_t which);
void FullSearch(const RouteFile& file, uint32_t out, const PointRef& point, uint32_t section,
                uint32_t before, uint32_t frame);
// TrackRoute::Follow (sub_820FB680): the route position moved to the slice
// holding the point, up to six steps (its row); else the nearest shoulder
// noted, else FullSearch's answer when within 10 m in height. `before`: the
// route position before (its section for FullSearch). `frame`: the
// original's (its +80 to +95 its copy, best, distance and branch count).
// The original's r3 isn't kept (no caller reads it).
void Follow(const RouteFile& file, const RoutePos& position, const PointRef& point,
            const RoutePos& before, uint32_t frame);
uint32_t OnSlice(const RouteFile& file, const PointRef& point, const RoutePos& position,
                 uint32_t score, uint32_t frame);

// TrackRoute::LinkDistance (sub_820F8720): from b's section over the links
// to a's, `depth` more levels deep; `distance` advanced as the original
// advances its float. True when found (the original writes its float only
// then).
bool LinkDistance(const RouteFile& file, const RoutePos& a, const RoutePos& b, float& distance,
                  int32_t depth);
// TrackRoute::Distance (sub_820F9278) on resolved references.
double Distance(const RouteFile& file, const RoutePos& a, const RoutePos& b,
                bool* linked = nullptr);
// TrackRoute::PathDistance (sub_820FA9D0) on the resolved file (a and b
// packed positions; the path and the frame 360 addresses, as track_route.h's
// form).
double PathDistance(const RouteFile& file, uint32_t a, uint32_t b, uint32_t path,
                    int32_t length, uint32_t frame);

}  // namespace track_route
