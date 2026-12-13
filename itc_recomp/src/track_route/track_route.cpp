// The course's route (docs/functions/track-route.md): see track_route.h.

#include "track_route/track_route.h"
#include "track_route/file_words.h"
#include "track_route/refs.h"

#include "car_physics/float_ops.h"
#include "strings_and_font/steps.h"
#include "track_collision/track_collision.h"
#include "vehicle_accessors/vectors.h"

#include "base/log.h"
#include "memory/handles.h"
#include "schema/track_route.h"

#include <bit>
#include <cmath>
#include <cstring>
#include <mutex>

namespace track_route {

using namespace car_physics::ops;
namespace steps = strings_and_font::steps;
namespace plain = track_collision::plain;

namespace {

using G = schema::TrackRouteGlobals;
// The route file's objects (its header, the sections with their links, the
// slices) and the route positions are resolved references (refs.h): each
// public function resolves the file and its positions once, and the
// functions here take them.
using Branch = schema::TrackRouteBranch;
using Vec = schema::TrackRoutePoint;
using Word = schema::TrackRouteWord;
using MaskList = schema::TrackRouteMaskList;
using Half = schema::TrackRouteHalfword;
using Flt = schema::TrackRouteFloat;
using Path = schema::TrackRoutePath;

// guest.h's loads, a blob's (the stack's, the callers' positions and words)
// read in place (plain::: the blob table inline; the same values). The
// route file's bytes go through refs.h's references.
uint32_t Load(uint32_t address) {
  return plain::LoadU32(address);
}
uint32_t LoadU16(uint32_t address) {
  return plain::LoadU16(address);
}

// The section of a position (its number's low 16 bits in the file's table).
SectionRef SectionOf(const RouteFile& file, const RoutePos& position) {
  return file.section(position.section());
}
// The lanes' count byte of the section's first slice (the section's +180).
uint32_t FirstSliceLanes(const SectionRef& section) {
  return section.slice(0).lanes();
}

// A position moved over the section's link `link` (StepForward's and
// StepAlongPath's ends, and the lane steps'): the section from the link, the
// slice less the slices' count (`slices()`, read when the original reads its
// word), in the original's order.
template <typename Slices>
uint32_t TakeForward(const RoutePos& position, const SectionRef& section, uint32_t link,
                     Slices slices) {
  const uint32_t to = section.link_section(link);
  const uint32_t slice = position.slice();
  position.set_section(uint16_t(to));
  position.set_slice(uint16_t(slice - slices()));
  return 1;
}
// The word at `address`, read when called.
auto WordAt(uint32_t address) {
  return [address] { return Load(address); };
}

// StepForward with the slices' count from `slices()`.
template <typename Slices>
uint32_t StepForwardWith(const RouteFile& file, const RoutePos& position, Slices slices) {
  ITC_NATIVE_RUNNING("sub_820F8B48 TrackRoute::StepForward");
  const SectionRef section = SectionOf(file, position);
  for (int32_t i = 2; i >= 0; i--) {
    const uint32_t to = section.link_section(uint32_t(i));
    if (to == 0xFFFF) {
      continue;
    }
    if (i > 0) {
      const uint32_t kind = file.section(to).kind4();
      if (kind == 2 || kind == 4) {
        continue;
      }
    }
    return TakeForward(position, section, uint32_t(i), slices);
  }
  return 0;
}

// BranchesMatching, each match handed to `found(section, link index)`.
template <typename Found>
uint32_t BranchesMatchingWith(const RouteFile& file, const SectionRef& section, uint32_t mask,
                              Found found) {
  ITC_NATIVE_RUNNING("sub_820F8BD0 TrackRoute::BranchesMatching");
  uint32_t count = 0;
  for (uint32_t i = 0; i <= 2; i++) {
    const uint32_t to = section.link_section(i);
    if (to == 0xFFFF) {
      continue;
    }
    const SectionRef s = file.section(to);
    const uint32_t kind = s.kind4();
    if (kind == 2 || kind == 4) {
      continue;
    }
    const uint32_t branch = s.branch();
    const uint32_t bits = Word(mask).value();
    const uint32_t bit = (branch & 0x20) != 0 ? 0 : (1u << (branch & 0x1F));
    if ((bit & bits) == 0) {
      continue;
    }
    found(to, i);
    count++;
  }
  return count;
}

// The first match of BranchesMatching (its count, the first's section and
// link index), as the callers read it from their frames.
struct FirstBranch {
  uint32_t count = 0;
  uint32_t section = 0;
  uint32_t link = 0;
};
FirstBranch FirstBranchMatching(const RouteFile& file, const SectionRef& section, uint32_t mask) {
  FirstBranch first;
  bool any = false;
  first.count = BranchesMatchingWith(file, section, mask, [&](uint32_t to, uint32_t i) {
    if (!any) {
      any = true;
      first.section = to;
      first.link = i;
    }
  });
  return first;
}

// TrackRoute::LinkLane (sub_820F8CE8, its callers' links as values): the
// signed byte at the position's section's +76 + 8 x link + lane (the
// halfword at `lane_address`); -1 when the link is -1.
int32_t LinkLaneWith(const RouteFile& file, const RoutePos& position, int32_t link,
                     uint32_t lane_address) {
  ITC_NATIVE_RUNNING("sub_820F8CE8 TrackRoute::LinkLane");
  const SectionRef section = SectionOf(file, position);
  if (section.link_section_any(uint32_t(link)) == 0xFFFF) {
    return -1;
  }
  const int32_t lane = int16_t(Half(lane_address).value());
  return int8_t(section.link_lane(uint32_t(link), uint32_t(lane)));
}

// A link's slice difference (LinkDistance): `from` less the slice of link
// `index` of `section`, plus 1 for a forward link, less 1 for a back one.
int32_t LinkSlices(int32_t from, const SectionRef& section, int32_t index) {
  int32_t d = int32_t(uint32_t(from) - uint32_t(int16_t(section.link_slice(uint32_t(index)))));
  if (index < 3) {
    d++;
  } else if (index < 6) {
    d--;
  }
  return d;
}

// StepForwardMasked with the slices' count from `slices()`.
template <typename Slices>
uint32_t StepForwardMaskedWith(const RouteFile& file, const RoutePos& position, Slices slices,
                               uint32_t masks) {
  ITC_NATIVE_RUNNING("sub_820F93A0 TrackRoute::StepForwardMasked");
  const SectionRef section = SectionOf(file, position);
  if (MaskList(masks).first() != 0) {
    uint32_t mask = masks;
    for (uint32_t m = 0;;) {
      const FirstBranch first = FirstBranchMatching(file, section, mask);
      if (int32_t(first.count) > 0) {
        const uint32_t slice = position.slice();
        position.set_section(uint16_t(first.section));
        position.set_slice(uint16_t(slice - slices()));
        return 1;
      }
      m++;
      mask = masks + 4 * m;
      if (MaskList(mask).first() == 0) {
        break;
      }
    }
  }
  return StepForwardWith(file, position, slices);
}

// The lane steps' end: the position over the link (`link` its index) to
// the section `to`, the lane carried over the link (LinkLane, from the new
// section's lane bytes as the original reads them), kept below the new
// section's lanes; none: the last lane for link 0, else 0.
template <typename Slices>
uint32_t TakeLane(const RouteFile& file, const RoutePos& position, uint32_t lane_address,
                  uint32_t to, int32_t link, Slices slices) {
  const uint32_t slice = position.slice();
  position.set_section(uint16_t(to));
  position.set_slice(uint16_t(slice - slices()));
  const int32_t carried = LinkLaneWith(file, position, link, lane_address);
  Half(lane_address).set_value(uint16_t(carried));
  const int32_t lanes = int32_t(FirstSliceLanes(SectionOf(file, position)) & 0xF);
  const int32_t lane = int16_t(carried);
  if (lane < 0) {
    Half(lane_address).set_value(uint16_t(link == 0 ? lanes - 1 : 0));
  } else if (!(lane < lanes)) {
    Half(lane_address).set_value(uint16_t(lanes - 1));
  }
  return 1;
}

// StepForwardLane with the slices' count from `slices()`.
template <typename Slices>
uint32_t StepForwardLaneWith(const RouteFile& file, const RoutePos& position,
                             uint32_t lane_address, Slices slices) {
  ITC_NATIVE_RUNNING("sub_820F9448 TrackRoute::StepForwardLane");
  const SectionRef section = SectionOf(file, position);
  // The forward links whose lanes, added up in link order, hold the lane
  // (every linked section's lanes added; kinds 1, 3 and 4 not taken).
  int32_t lanes = 0;
  for (uint32_t i = 0; i < 3; i++) {
    const uint32_t to = section.link_section(i);
    if (int16_t(to) < 0) {
      continue;
    }
    const SectionRef s = file.section(to);
    lanes += int32_t(FirstSliceLanes(s) & 0xF);
    const int32_t kind = int32_t(s.kind4());
    if (kind == 1 || (kind > 2 && kind <= 4)) {
      continue;
    }
    if (int16_t(Half(lane_address).value()) < lanes) {
      return TakeLane(file, position, lane_address, section.link_section(i), int32_t(i), slices);
    }
  }
  // Else links 2, 1, 0 to a section not of kinds 1, 3 or 4, onto its last
  // lane (0 when it has none).
  for (int32_t i = 2; i >= 0; i--) {
    const uint32_t to = section.link_section(uint32_t(i));
    if (int16_t(to) < 0) {
      continue;
    }
    const uint32_t kind = file.section(to).kind4();
    if (kind == 1 || kind - 3 <= 1) {
      continue;
    }
    const uint32_t next = section.link_section(uint32_t(i));
    TakeForward(position, section, uint32_t(i), slices);
    const int32_t last = int16_t(int32_t(FirstSliceLanes(file.section(next)) & 0xF) - 1);
    Half(lane_address).set_value(uint16_t(last));
    if (last < 0) {
      Half(lane_address).set_value(0);
    }
    return 1;
  }
  return 0;
}

// StepAlongPath with the slices' count from `slices()`.
template <typename Slices>
uint32_t StepAlongPathWith(const RouteFile& file, const RoutePos& position, Slices slices,
                           uint32_t path) {
  ITC_NATIVE_RUNNING("sub_820F8C58 TrackRoute::StepAlongPath");
  const SectionRef section = SectionOf(file, position);
  while (Path(path).first() < 0x8000) {
    for (uint32_t i = 0; i <= 2; i++) {
      const int32_t to = int16_t(section.link_section(i));
      if (to != -1 && to == int16_t(Path(path).first())) {
        return TakeForward(position, section, i, slices);
      }
    }
    path += 2;
  }
  return 0;
}

// Whether the position is on the route: its section within the file's
// count, its slice within the section's.
bool OnRoute(const RouteFile& file, const RoutePos& position) {
  const uint32_t number = position.section();
  const int32_t section = int16_t(number);
  if (section < 0) {
    return false;
  }
  if (!(int32_t(file.section_count()) > section)) {
    return false;
  }
  const int32_t slice = int16_t(position.slice());
  if (slice < 0) {
    return false;
  }
  return int16_t(file.section(number).slice_count()) > slice;
}

// Normalize and NormalizePath around their forward step: on the route, 1;
// a section off the route, (0, 0) and 0; else NormalizeBack then `forward()`,
// 1 when both did; else 0, the position (0, 0) unless it's on the route.
template <typename Forward>
uint32_t NormalizeWith(const RouteFile& file, const RoutePos& position, Forward forward) {
  if (OnRoute(file, position)) {
    return 1;
  }
  const int32_t section = int16_t(position.section());
  if (section >= 0 && section < int32_t(file.section_count())) {
    if (NormalizeBack(file, position) != 0 && forward() != 0) {
      return 1;
    }
    if (OnRoute(file, position)) {
      return 0;
    }
  }
  position.set_packed(0);
  return 0;
}

// StepForwardLaneMasked with the slices' count from `slices()`.
template <typename Slices>
uint32_t StepForwardLaneMaskedWith(const RouteFile& file, const RoutePos& position,
                                   uint32_t lane, Slices slices, uint32_t masks) {
  ITC_NATIVE_RUNNING("sub_820F9600 TrackRoute::StepForwardLaneMasked");
  const SectionRef section = SectionOf(file, position);
  if (MaskList(masks).first() == 0) {
    return 0;
  }
  uint32_t mask = masks;
  for (uint32_t m = 0;;) {
    const FirstBranch first = FirstBranchMatching(file, section, mask);
    if (int32_t(first.count) > 0) {
      // The matching link's lanes, added up over the links before it: the
      // first match taken when the lane is within them or it's the only one.
      int32_t lanes = 0;
      for (int32_t i = 0; i < 3; i++) {
        const uint32_t to = section.link_section(uint32_t(i));
        if (int16_t(to) < 0) {
          continue;
        }
        lanes += int32_t(FirstSliceLanes(file.section(to)) & 0xF);
        if (i != int32_t(int16_t(first.link))) {
          continue;
        }
        if (int16_t(Half(lane).value()) < lanes || !(int32_t(first.count) > 1)) {
          return TakeLane(file, position, lane, first.section, i, slices);
        }
      }
    }
    m++;
    mask = masks + 4 * m;
    if (MaskList(mask).first() == 0) {
      return 0;
    }
  }
}

// The lane normalizers' forward loop: while the slice is past the
// section's end, `step(count)` (a lane step with the section's slices'
// count); 1 once in a section, else `otherwise()`.
template <typename Step, typename Otherwise>
uint32_t ForwardByLane(const RouteFile& file, const RoutePos& position, Step step,
                       Otherwise otherwise) {
  for (;;) {
    const SectionRef section = SectionOf(file, position);
    const int32_t slice = int16_t(position.slice());
    const int32_t slices = int16_t(section.slice_count());
    if (slice < slices) {
      return 1;
    }
    if (step([slices] { return uint32_t(slices); }) == 0) {
      return otherwise();
    }
  }
}

// The lane normalizers' backward end: NormalizeBack, 1 when it did; else
// 0, the position (0, 0) unless it's on the route.
uint32_t BackOrClear(const RouteFile& file, const RoutePos& position) {
  if (NormalizeBack(file, position) != 0) {
    return 1;
  }
  if (!OnRoute(file, position)) {
    position.set_packed(0);
  }
  return 0;
}

// The point's offset across the road from the record's center (along its
// side direction): Locate's and LocateShoulder's (their steps the same).
// `half` = the width times 0.5.
struct Across {
  double offset;
  double half;
};
Across AcrossRoad(const PointRef& pt, const SliceRef& record) {
  const double dx = Fsubs(double(pt.x()), double(record.center_x()));
  const double dz = Fsubs(double(pt.z()), double(record.center_z()));
  const double side_x = double(record.side_x());
  const double half = Fmuls(double(record.width()), double(G::half()));
  const double side_z = double(record.side_z());
  return {Fmadds(dz, side_z, Fmuls(dx, side_x)), half};
}

}  // namespace

// --- Lookups ---

void LanePoint(const RouteFile& file, uint32_t out, const RoutePos& position, int32_t lane) {
  ITC_NATIVE_RUNNING("sub_820F8668 TrackRoute::LanePoint");
  const SliceRef record = SectionOf(file, position).slice(int16_t(position.slice()));
  const int32_t lanes = int32_t(record.lanes() & 0xF);
  if (!(lane < lanes)) {
    lane = lanes - 1;
  }
  const double width = double(record.width());
  const double side_x = double(record.side_x());
  const double center_x = double(record.center_x());
  const double half = double(G::half());
  const double one = Lfs(kOne);
  const double n = steps::ToSingle(lanes);
  const double l = steps::ToSingle(lane);
  const double offset = Fmuls(Fdivs(Fnmsubs(Fsubs(n, one), half, l), n), width);
  Vec(out).set_x(float(Fmadds(side_x, offset, center_x)));
  Vec(out).set_y(float(double(record.center_y())));
  const double side_z = double(record.side_z());
  const double center_z = double(record.center_z());
  const double z = Fmadds(side_z, offset, center_z);
  Vec(out).set_w(float(one));
  Vec(out).set_z(float(z));
}

void LanePoint(uint32_t route, uint32_t out, uint32_t position, int32_t lane) {
  LanePoint(RouteFile::OfRoute(route), out, RoutePos::At(position), lane);
}

uint32_t LaneAt(const RouteFile& file, const PointRef& pt, const RoutePos& position) {
  ITC_NATIVE_RUNNING("sub_820F8920 TrackRoute::LaneAt");
  const SliceRef record = SectionOf(file, position).slice(int16_t(position.slice()));
  const int32_t lanes = int32_t(record.lanes() & 0xF);
  if (lanes <= 1) {
    return 0;
  }
  const double across_x = Fsubs(double(pt.x()), double(record.center_x()));
  const double across_z = Fsubs(double(pt.z()), double(record.center_z()));
  const double along = Fmadds(across_z, double(record.side_z()),
                              Fmuls(across_x, double(record.side_x())));
  const double t = Fadds(Fdivs(along, double(record.width())), double(G::half()));
  if (!(t > Lfs(kZero))) {
    return 0;
  }
  if (!(t < Lfs(kOne))) {
    return uint32_t(lanes - 1);
  }
  return uint32_t(steps::Fctiwz(Fmuls(steps::ToSingle(lanes), t)));
}

uint32_t LaneAt(uint32_t route, uint32_t point, uint32_t position) {
  return LaneAt(RouteFile::OfRoute(route), PointRef::At(point), RoutePos::At(position));
}

int32_t Link(const RouteFile& file, uint32_t section, uint32_t link) {
  ITC_NATIVE_RUNNING("sub_820F89F0 TrackRoute::Link");
  const uint32_t number = section & 0xFFFF;
  const uint32_t index = link & 0xFFFF;
  const uint32_t fallback = index >= 3 ? 3 : 0;
  const SectionRef s = file.section(number);
  int32_t result = int32_t(number);
  const int32_t first = int16_t(s.link_section_any(index));
  if (first != -1) {
    result = first;
  } else {
    const int32_t second = int16_t(s.link_section(fallback));
    if (second != -1) {
      result = second;
    }
  }
  return int16_t(result);
}

int32_t Link(uint32_t route, uint32_t section, uint32_t link) {
  return Link(RouteFile::OfRoute(route), section, link);
}

int32_t SpecialSection(const RouteFile& file, const RoutePos& position) {
  ITC_NATIVE_RUNNING("sub_820F8D38 TrackRoute::SpecialSection");
  const uint32_t number = position.section();
  int32_t index;
  switch (int16_t(number)) {
    case 293:
      index = 0;
      break;
    case 230:
      index = 1;
      break;
    case 156:
      index = 2;
      break;
    case 20:
      index = 3;
      break;
    case 39:
      index = 4;
      break;
    case 77:
      index = 5;
      break;
    default:
      return -1;
  }
  const SectionRef section = file.section(number);
  if (section.kind4() != 4) {
    return -1;
  }
  const SliceRef record = section.slice(int16_t(position.slice()));
  return record.kind() == 4 ? index : -1;
}

int32_t SpecialSection(uint32_t route, uint32_t position) {
  return SpecialSection(RouteFile::OfRoute(route), RoutePos::At(position));
}

uint32_t SliceTest(const RouteFile& file, const RoutePos& position) {
  ITC_NATIVE_RUNNING("sub_820F8DE8 TrackRoute::SliceTest");
  const SectionRef section = SectionOf(file, position);
  const int32_t kind = int32_t(section.kind4());
  if (kind <= 0) {
    return 0;
  }
  const SliceRef record = section.slice(int16_t(position.slice()));
  if (kind <= 2) {
    return record.mesh_section() == section.slice(0).mesh_section() ? 1 : 0;
  }
  if (kind == 3) {
    return record.kind() == 3 ? 0 : 1;
  }
  if (kind == 4) {
    return record.kind() == 4 ? 1 : 0;
  }
  return 0;
}

uint32_t SliceTest(uint32_t route, uint32_t position) {
  return SliceTest(RouteFile::OfRoute(route), RoutePos::At(position));
}

uint32_t IsMainRoad(const RouteFile& file, const RoutePos& position) {
  ITC_NATIVE_RUNNING("sub_820F8E98 TrackRoute::IsMainRoad");
  const SectionRef section = SectionOf(file, position);
  if (section.kind4() - 1 <= 3) {
    return 0;
  }
  const int32_t branch = int32_t(section.branch());
  if (branch < 7) {
    return 1;
  }
  if (branch <= 8 || branch == 29) {
    return 0;
  }
  return 1;
}

uint32_t SectionOutcode(const RouteFile& file, const PointRef& pt, uint32_t section) {
  ITC_NATIVE_RUNNING("sub_820F8EF0 TrackRoute::SectionOutcode");
  const SectionRef s = file.section(section);
  const double margin = double(G::bounds_margin());
  uint32_t code = 0;
  const double x = double(pt.x());
  if (x < Fsubs(double(s.min_x()), margin)) {
    code = 1;
  } else if (x > Fadds(double(s.max_x()), margin)) {
    code = 2;
  }
  const double y = double(pt.y());
  if (y < Fsubs(double(s.min_y()), margin)) {
    code |= 4;
  } else if (y > Fadds(double(s.max_y()), margin)) {
    code |= 8;
  }
  const double z = double(pt.z());
  if (z < Fsubs(double(s.min_z()), margin)) {
    code |= 16;
  } else if (z > Fadds(double(s.max_z()), margin)) {
    code |= 32;
  }
  return code;
}

uint32_t SectionOutcode(uint32_t route, uint32_t point, uint32_t section) {
  return SectionOutcode(RouteFile::OfRoute(route), PointRef::At(point), section);
}

// --- Steps between sections ---

uint32_t StepForward(const RouteFile& file, const RoutePos& position, uint32_t count) {
  return StepForwardWith(file, position, WordAt(count));
}

uint32_t BranchesMatching(const RouteFile& file, uint32_t out, const SectionRef& section,
                          uint32_t mask) {
  return BranchesMatchingWith(file, section, mask, [&](uint32_t to, uint32_t i) {
    Branch(out).set_section(uint16_t(to));
    Branch(out).set_link(uint16_t(i));
    out += 4;
  });
}

uint32_t StepAlongPath(const RouteFile& file, const RoutePos& position, uint32_t count,
                       uint32_t path) {
  return StepAlongPathWith(file, position, WordAt(count), path);
}

uint32_t StepForwardMasked(const RouteFile& file, const RoutePos& position, uint32_t count,
                           uint32_t masks) {
  return StepForwardMaskedWith(file, position, WordAt(count), masks);
}

uint32_t NormalizeForward(const RouteFile& file, const RoutePos& position, uint32_t masks) {
  ITC_NATIVE_RUNNING("sub_820F9EA8 TrackRoute::NormalizeForward");
  for (;;) {
    const SectionRef section = SectionOf(file, position);
    const int32_t slice = int16_t(position.slice());
    const int32_t slices = int16_t(section.slice_count());
    if (slice < slices) {
      return 1;
    }
    const auto count = [slices] { return uint32_t(slices); };
    const uint32_t stepped = masks == 0
                                 ? StepForwardWith(file, position, count)
                                 : StepForwardMaskedWith(file, position, count, masks);
    if (stepped == 0) {
      if (position.section() < 0x8000) {
        position.set_slice(uint16_t(slices - 1));
      } else {
        position.set_packed(0);
      }
      return 0;
    }
  }
}

uint32_t StepForwardLane(const RouteFile& file, const RoutePos& position, uint32_t lane,
                         uint32_t count) {
  return StepForwardLaneWith(file, position, lane, WordAt(count));
}

uint32_t StepForwardLaneMasked(const RouteFile& file, const RoutePos& position, uint32_t lane,
                               uint32_t count, uint32_t masks) {
  return StepForwardLaneMaskedWith(file, position, lane, WordAt(count), masks);
}

uint32_t StepBack(const RouteFile& file, const RoutePos& position) {
  ITC_NATIVE_RUNNING("sub_820F8A58 TrackRoute::StepBack");
  const SectionRef section = SectionOf(file, position);
  for (int32_t i = 5; i >= 3; i--) {
    const uint32_t to = section.link_section(uint32_t(i));
    if (to == 0xFFFF) {
      continue;
    }
    if (i > 3) {
      const SectionRef s = file.section(to);
      const uint32_t kind = s.kind4();
      if (kind == 1 || kind == 3) {
        continue;
      }
      const uint32_t branch = s.branch();
      if (branch == 7 || branch == 13 || branch == 29) {
        continue;
      }
      uint32_t back = 0;
      for (uint32_t j = 0; j < 3; j++) {
        if (s.link_section(3 + j) != 0xFFFF) {
          back++;
        }
      }
      if (back == 0) {
        continue;
      }
    }
    position.set_section(uint16_t(section.link_section(uint32_t(i))));
    const SectionRef s = file.section(section.link_section(uint32_t(i)));
    const uint32_t slice = position.slice();
    position.set_slice(uint16_t(s.slice_count() + slice));
    return 1;
  }
  return 0;
}

uint32_t NormalizeBack(const RouteFile& file, const RoutePos& position) {
  ITC_NATIVE_RUNNING("sub_820F9320 TrackRoute::NormalizeBack");
  while (position.slice() >= 0x8000) {
    if (StepBack(file, position) == 0) {
      if (position.section() < 0x8000) {
        position.set_slice(0);
      } else {
        position.set_packed(0);
      }
      return 0;
    }
  }
  return 1;
}

uint32_t Normalize(const RouteFile& file, const RoutePos& position, uint32_t masks) {
  ITC_NATIVE_RUNNING("sub_820F9FE8 TrackRoute::Normalize");
  return NormalizeWith(file, position,
                       [&] { return NormalizeForward(file, position, masks); });
}

uint32_t Normalize(uint32_t route, uint32_t position, uint32_t masks) {
  return Normalize(RouteFile::OfRoute(route), RoutePos::At(position), masks);
}

uint32_t NormalizeForwardPath(const RouteFile& file, const RoutePos& position, uint32_t path,
                              uint32_t masks) {
  ITC_NATIVE_RUNNING("sub_820F9F58 TrackRoute::NormalizeForwardPath");
  if (path != 0) {
    for (;;) {
      const SectionRef section = SectionOf(file, position);
      const int32_t slice = int16_t(position.slice());
      const int32_t slices = int16_t(section.slice_count());
      if (slice < slices) {
        return 1;
      }
      const auto count = [slices] { return uint32_t(slices); };
      if (StepAlongPathWith(file, position, count, path) == 0 &&
          StepForwardWith(file, position, count) == 0) {
        break;
      }
    }
  }
  return NormalizeForward(file, position, masks);
}

uint32_t NormalizePath(const RouteFile& file, const RoutePos& position, uint32_t path,
                       uint32_t masks) {
  ITC_NATIVE_RUNNING("sub_820FA0F8 TrackRoute::NormalizePath");
  return NormalizeWith(file, position, [&] {
    return NormalizeForwardPath(file, position, path, masks);
  });
}

uint32_t NormalizePath(uint32_t route, uint32_t position, uint32_t path,
                       uint32_t masks) {
  return NormalizePath(RouteFile::OfRoute(route), RoutePos::At(position), path, masks);
}

uint32_t NormalizeLane(const RouteFile& file, const RoutePos& position, uint32_t lane) {
  ITC_NATIVE_RUNNING("sub_820FA210 TrackRoute::NormalizeLane");
  if (OnRoute(file, position)) {
    return 1;
  }
  if (position.slice() >= 0x8000) {
    return BackOrClear(file, position);
  }
  return ForwardByLane(file, position,
      [&](auto slices) { return StepForwardLaneWith(file, position, lane, slices); },
      [&] { return Normalize(file, position, 0); });
}

uint32_t NormalizeLane(uint32_t route, uint32_t position, uint32_t lane) {
  return NormalizeLane(RouteFile::OfRoute(route), RoutePos::At(position), lane);
}

uint32_t NormalizeLaneMasked(const RouteFile& file, const RoutePos& position, uint32_t lane,
                             uint32_t masks) {
  ITC_NATIVE_RUNNING("sub_820FA350 TrackRoute::NormalizeLaneMasked");
  if (OnRoute(file, position)) {
    return 1;
  }
  const int32_t section = int16_t(position.section());
  if (section < 0 || !(section < int32_t(file.section_count()))) {
    position.set_packed(0);
    return 0;
  }
  if (position.slice() >= 0x8000) {
    return BackOrClear(file, position);
  }
  return ForwardByLane(file, position,
      [&](auto slices) {
        return StepForwardLaneMaskedWith(file, position, lane, slices, masks);
      },
      [&] { return NormalizeLane(file, position, lane); });
}

uint32_t NormalizeLaneMasked(uint32_t route, uint32_t position, uint32_t lane,
                             uint32_t masks) {
  return NormalizeLaneMasked(RouteFile::OfRoute(route), RoutePos::At(position), lane, masks);
}

uint32_t Point(const RouteFile& file, uint32_t out, const RoutePos& position, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820FA860 TrackRoute::Point");
  const RoutePos copy = RoutePos::At(frame + 80);
  copy.set_packed(position.packed());
  const uint32_t valid = Normalize(file, copy, 0);
  const uint32_t section = copy.section();
  if (valid != 0) {
    const double one = Lfs(kOne);
    const int32_t slice = int16_t(copy.slice());
    const SliceRef record = file.section(section).slice(slice);
    Vec(out).set_x(float(double(record.center_x())));
    Vec(out).set_y(float(double(record.center_y())));
    Vec(out).set_z(float(double(record.center_z())));
    Vec(out).set_w(float(one));
  }
  return section;
}

uint32_t AlongSlice(const RouteFile& file, const PointRef& pt, const RoutePos& position,
                    const SliceRef& record, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820FAE78 TrackRoute::AlongSlice");
  const double across_x = Fsubs(double(pt.x()), double(record.center_x()));
  const double forward_x = double(record.forward_x());
  const double z = double(pt.z());
  const double forward_z = double(record.forward_z());
  const double along_x = Fmuls(across_x, forward_x);
  const double across_z = Fsubs(z, double(record.center_z()));
  const double length = double(file.slice_length());
  const double along = Fmadds(across_z, forward_z, along_x);
  if (!(along < Fneg(length)) && !(along > length)) {
    return 0;
  }
  // The next slice, normalized.
  const RoutePos copy = RoutePos::At(frame + 80);
  const uint32_t section = position.section();
  const uint32_t slice = position.slice();
  copy.set_section(uint16_t(section));
  copy.set_slice(uint16_t(slice + 1));
  if (along < Lfs(kZero)) {
    return 2;
  }
  if (Normalize(file, copy, 0) == 0) {
    return 1;
  }
  const SliceRef next = file.section(copy.section()).slice(int16_t(copy.slice()));
  if (next.address != 0) {
    return 1;
  }
  // A null record (never: what follows reads address 8 and 0, as the
  // original does).
  const double dz = Fsubs(Lfs(8), double(record.center_z()));
  const double squared = Fmuls(along, along);
  const double dx = Fsubs(Lfs(0), double(record.center_x()));
  const double distance = Fmadds(dx, dx, Fmuls(dz, dz));
  return squared < distance ? 0 : 1;
}

uint32_t Locate(const RouteFile& file, const PointRef& pt, const RoutePos& position,
                const SliceRef& record, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820FAF88 TrackRoute::Locate");
  const uint32_t along = AlongSlice(file, pt, position, record, frame - 128);
  if (along != 0) {
    return along;
  }
  const Across a = AcrossRoad(pt, record);
  if (a.offset < Fsubs(Fneg(double(record.left_margin())), a.half)) {
    return 5;
  }
  if (a.offset > Fadds(double(record.right_margin()), a.half)) {
    return 6;
  }
  return 0;
}

uint32_t LocateShoulder(const RouteFile& file, const PointRef& pt, const RoutePos& position,
                        const SliceRef& record, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820FB030 TrackRoute::LocateShoulder");
  const uint32_t along = AlongSlice(file, pt, position, record, frame - 128);
  if (along != 0) {
    return along;
  }
  const Across a = AcrossRoad(pt, record);
  if (a.offset < Fsubs(Fneg(double(record.left_margin())), a.half)) {
    return 5;
  }
  if (a.offset > Fadds(double(record.right_margin()), a.half)) {
    return 6;
  }
  const double shoulder = Fadds(a.half, double(G::half()));
  if (a.offset < Fneg(shoulder)) {
    return 3;
  }
  if (a.offset > shoulder) {
    return 4;
  }
  return 0;
}

uint32_t LocateAt(const RouteFile& file, const PointRef& pt, const RoutePos& position,
                  uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820FB888 TrackRoute::LocateAt");
  const SliceRef record = SectionOf(file, position).slice(int16_t(position.slice()));
  return LocateShoulder(file, pt, position, record, frame);
}

uint32_t LocateAt(uint32_t route, uint32_t point, uint32_t position,
                  uint32_t frame) {
  return LocateAt(RouteFile::OfRoute(route), PointRef::At(point), RoutePos::At(position), frame);
}

uint32_t ToMainRoad(const RouteFile& file, const RoutePos& position, uint32_t flag,
                    uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820FA728 TrackRoute::ToMainRoad");
  const RoutePos copy = RoutePos::At(frame + 80);
  // Forward: up to 10 sections (the slice put past each section's end, then
  // normalized with the default branch mask), counting the slices moved.
  copy.set_packed(position.packed());
  int32_t moved = 0;
  bool found = false;
  for (int32_t tries = 10;;) {
    if (IsMainRoad(file, copy) != 0) {
      found = true;
      break;
    }
    if (--tries < 0) {
      break;
    }
    const int32_t slice = int16_t(copy.slice());
    const uint32_t slices = file.section(copy.section()).slice_count();
    copy.set_slice(uint16_t(slices));
    moved += int32_t(int16_t(slices)) - slice;
    if (Normalize(file, copy, G::default_branch_mask_address()) == 0) {
      break;
    }
  }
  if (!found) {
    // Back: up to 10 sections (the slice put before each section's start).
    copy.set_packed(position.packed());
    moved = 0;
    for (int32_t tries = 10;;) {
      if (IsMainRoad(file, copy) != 0) {
        break;
      }
      if (--tries < 0) {
        return 0;
      }
      moved = moved - int16_t(copy.slice()) - 1;
      copy.set_slice(0xFFFF);
      if (Normalize(file, copy, G::default_branch_mask_address()) == 0) {
        return 0;
      }
    }
  }
  if (int32_t(flag) != 0) {
    copy.set_slice(uint16_t(uint32_t(copy.slice()) - uint32_t(moved)));
  }
  const uint32_t result = Normalize(file, copy, G::default_branch_mask_address());
  position.set_packed(copy.packed());
  return result;
}

uint32_t ToMainRoad(uint32_t route, uint32_t position, uint32_t flag,
                    uint32_t frame) {
  return ToMainRoad(RouteFile::OfRoute(route), RoutePos::At(position), flag, frame);
}

uint32_t NoteShoulder(const RouteFile& file, const PointRef& pt, const RoutePos& position,
                      const RoutePos& best, uint32_t distance, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820FB100 TrackRoute::NoteShoulder");
  const SliceRef record = SectionOf(file, position).slice(int16_t(position.slice()));
  const uint32_t where = LocateShoulder(file, pt, position, record, frame - 112);
  if (where < 3 || where > 4) {
    return where;
  }
  const double dy = Fsubs(double(pt.y()), double(record.center_y()));
  const double dx = Fsubs(double(pt.x()), double(record.center_x()));
  const double dz = Fsubs(double(pt.z()), double(record.center_z()));
  const double nearest = double(Flt(distance).value());
  const double squared = Fmadds(dz, dz, Fmadds(dx, dx, Fmuls(dy, dy)));
  if (squared < nearest) {
    best.set_section(uint16_t(position.section()));
    best.set_slice(uint16_t(position.slice()));
    Flt(distance).set_value(float(squared));
  }
  return where;
}

uint32_t TakeBranch(const RouteFile& file, const RoutePos& position, uint32_t which) {
  ITC_NATIVE_RUNNING("sub_820FA4A8 TrackRoute::TakeBranch");
  if (OnRoute(file, position)) {
    return 1;
  }
  const int32_t slice = int16_t(position.slice());
  const SectionRef section = SectionOf(file, position);
  int32_t counted = 0;
  // Whether this is the n-th link (the word at `which`), else counted.
  const auto nth = [&] {
    if (!(counted < int32_t(Word(which).value()))) {
      return true;
    }
    counted++;
    return false;
  };
  if (slice >= 0) {
    // Past the end: forward links 2, 1, 0 (2 and 1 not to kinds 2 or 4),
    // then 2 and 1 to kinds 2 and 4; the slice less the section's count.
    const auto take = [&](uint32_t link) {
      position.set_section(uint16_t(section.link_section(link)));
      position.set_slice(uint16_t(uint32_t(slice) - section.slice_count()));
      return Normalize(file, position, 0);
    };
    for (int32_t i = 2; i >= 0; i--) {
      const uint32_t to = section.link_section(uint32_t(i));
      if (to == 0xFFFF) {
        continue;
      }
      if (i > 0) {
        const uint32_t kind = file.section(to).kind4();
        if (kind == 2 || kind == 4) {
          continue;
        }
      }
      if (nth()) {
        return take(uint32_t(i));
      }
    }
    for (int32_t i = 2; i >= 1; i--) {
      const uint32_t to = section.link_section(uint32_t(i));
      if (to == 0xFFFF) {
        continue;
      }
      const uint32_t kind = file.section(to).kind4();
      if (kind != 2 && kind != 4) {
        continue;
      }
      if (nth()) {
        return take(uint32_t(i));
      }
    }
    return 0;
  }
  // Before the start: back links 5, 4, 3 (5 and 4 to sections not of kinds 1
  // or 3 with a back link of their own), then 5 and 4 to kinds 1 and 3; the
  // slice plus the new section's count.
  const auto take = [&](uint32_t link) {
    position.set_section(uint16_t(section.link_section(link)));
    const SectionRef to = file.section(section.link_section(link));
    position.set_slice(uint16_t(to.slice_count() + uint32_t(slice)));
    return Normalize(file, position, 0);
  };
  for (int32_t i = 5; i >= 3; i--) {
    const uint32_t to = section.link_section(uint32_t(i));
    if (to == 0xFFFF) {
      continue;
    }
    if (i > 3) {
      const SectionRef s = file.section(to);
      const uint32_t kind = s.kind4();
      if (kind == 1 || kind == 3) {
        continue;
      }
      uint32_t back = 0;
      for (uint32_t j = 0; j < 3; j++) {
        if (s.link_section(3 + j) != 0xFFFF) {
          back++;
        }
      }
      if (back == 0) {
        continue;
      }
    }
    if (nth()) {
      return take(uint32_t(i));
    }
  }
  for (int32_t i = 5; i >= 4; i--) {
    const uint32_t to = section.link_section(uint32_t(i));
    if (to == 0xFFFF) {
      continue;
    }
    const uint32_t kind = file.section(to).kind4();
    if (kind != 1 && kind != 3) {
      continue;
    }
    if (nth()) {
      return take(uint32_t(i));
    }
  }
  return 0;
}

void FullSearch(const RouteFile& file, uint32_t out, const PointRef& pt, uint32_t section,
                uint32_t before, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820FB2B0 TrackRoute::FullSearch");
  const RoutePos position = RoutePos::At(frame + 80);
  const uint32_t best = frame + 84;
  const uint32_t score = frame + 88;
  double nearest = double(G::farthest());
  Stfs(score, nearest);
  guest::StoreU16(best + 2, 0);
  guest::StoreU16(best + 0, 0xFFFF);
  const double reach = double(G::reach_squared());
  const int32_t given = int16_t(section);
  // Every slice of the section `s` (its number at `position`), the nearest
  // on it kept (OnSlice's score).
  const auto slices = [&](const SectionRef& s) {
    position.set_slice(0);
    if (!(int16_t(s.slice_count()) > 0)) {
      return;
    }
    int32_t slice = 0;
    do {
      if (OnSlice(file, pt, position, score, frame - 128) == 1) {
        const double value = Lfs(score);
        if (value < nearest) {
          nearest = value;
          guest::StoreU32(best, position.packed());
        }
      }
      slice = int16_t(slice + 1);
      position.set_slice(uint16_t(slice));
    } while (slice < int16_t(s.slice_count()));
  };
  // The sections the links of `s` lead to, within their bounds. `follow`:
  // the original's register for `s` taking each such section (its next
  // links read from there).
  const auto links = [&](SectionRef s, bool follow) {
    for (uint32_t i = 0; i < 12; i++) {
      const uint32_t to = s.link_section(i);
      position.set_section(uint16_t(to));
      if (int16_t(to) == -1 || SectionOutcode(file, pt, to) != 0) {
        continue;
      }
      const SectionRef next = file.section(to);
      if (follow) {
        s = next;
      }
      slices(next);
    }
  };
  const auto found = [&] { return nearest < reach && LoadU16(best) != 0xFFFF; };
  // The given section's links.
  bool done = false;
  if (given != -1) {
    links(file.section(section), false);
    done = found();
  }
  // The section before and its links.
  const int32_t previous = int16_t(before);
  if (!done && previous != -1 && previous != given) {
    position.set_section(uint16_t(before));
    const SectionRef s = file.section(before);
    if (SectionOutcode(file, pt, before) == 0) {
      slices(s);
    }
    links(s, true);
    done = found();
  }
  if (!done) {
    // Every section of kind 0x30 and up (the whole byte) within its bounds.
    position.set_section(0);
    for (int32_t i = 0; i < int32_t(file.section_count());) {
      const SectionRef s = file.section(uint32_t(i));
      if (!(s.kind() < 48) && SectionOutcode(file, pt, uint32_t(i)) == 0) {
        slices(s);
      }
      i = int16_t(i + 1);
      position.set_section(uint16_t(i));
    }
    if (LoadU16(best) == 0xFFFF) {
      // None: the out position if whole, else the section before with
      // out's slice, else (0, 0).
      if (LoadU16(out + 0) != 0xFFFF && LoadU16(out + 2) != 0xFFFF) {
        guest::StoreU32(best, Load(out));
      } else if (previous != -1 && LoadU16(out + 2) != 0xFFFF) {
        guest::StoreU16(best + 0, uint16_t(before));
        guest::StoreU16(best + 2, uint16_t(LoadU16(out + 2)));
      } else {
        guest::StoreU16(best + 0, 0);
        guest::StoreU16(best + 2, 0);
      }
    }
  }
  guest::StoreU32(out, Load(best));
}

void FullSearch(uint32_t route, uint32_t out, uint32_t point, uint32_t section,
                uint32_t before, uint32_t frame) {
  FullSearch(RouteFile::OfRoute(route), out, PointRef::At(point), section, before, frame);
}

void Follow(const RouteFile& file, const RoutePos& position, const PointRef& pt,
            const RoutePos& before, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820FB680 TrackRoute::Follow");
  const uint32_t copy_address = frame + 80;
  const RoutePos copy = RoutePos::At(copy_address);
  const RoutePos best = RoutePos::At(frame + 84);
  const uint32_t distance = frame + 88;
  const uint32_t which = frame + 92;
  copy.set_packed(position.packed());
  uint32_t section = copy.section();
  Stfs(distance, double(G::no_distance()));
  best.set_section(0xFFFF);
  best.set_slice(0xFFFF);
  int32_t moved = 0;
  uint32_t branch = 0;
  if (int16_t(section) >= 0) {
    uint32_t slice = copy.slice();
    if (int16_t(slice) >= 0) {
      for (int32_t steps_left = 5;;) {
        const uint32_t where = NoteShoulder(file, pt, copy, best, distance, frame - 128);
        if (where == 0) {
          position.set_packed(copy.packed());
          return;
        }
        if (where == 1 || where == 2) {
          // Past or before the slice: the next or previous one.
          const int32_t step = where == 1 ? 1 : -1;
          copy.set_slice(uint16_t(slice + uint32_t(step)));
          moved += step;
          Normalize(file, copy, 0);
        } else if (where >= 7) {
          steps_left = 0;
        } else {
          const uint32_t first = position.section();
          if (int16_t(section) == int16_t(first)) {
            // Beside the road in the first section: the section beside it
            // (link 6 on the left, 8 on the right).
            const SectionRef s = file.section(section);
            const uint32_t link = (where == 3 || where == 5) ? 6 : 8;
            const uint32_t to = s.link_section(link);
            if (to == 0xFFFF) {
              steps_left = 0;
            } else {
              copy.set_section(uint16_t(to));
              Normalize(file, copy, 0);
            }
          } else {
            // Beside the road in another section: the first section's
            // next branch, from its slice plus the slices moved.
            const uint32_t from = position.slice();
            branch++;
            copy.set_section(uint16_t(first));
            guest::StoreU32(which, branch);
            copy.set_slice(uint16_t(from + uint32_t(moved)));
            if (TakeBranch(file, copy, which) == 0) {
              steps_left = 0;
            }
          }
        }
        if (--steps_left < 0) {
          break;
        }
        slice = copy.slice();
        section = copy.section();
      }
    }
  }
  // No slice found: the shoulder kept, else the full search, taken when its
  // slice's center is within 10 m in height.
  if (int16_t(best.section()) >= 0 && int16_t(best.slice()) >= 0) {
    position.set_packed(best.packed());
    return;
  }
  const uint32_t word = position.packed();
  const uint32_t previous = before.section();
  const uint32_t current = position.section();
  copy.set_packed(word);
  FullSearch(file, copy_address, pt, current, previous, frame - 192);
  const uint32_t found = copy.section();
  if (int16_t(found) < 0) {
    return;
  }
  const int32_t slice = int16_t(copy.slice());
  if (slice < 0) {
    return;
  }
  const SliceRef record = file.section(found).slice(slice);
  if (record.address == 0) {
    return;
  }
  const double dy = Fsubs(double(record.center_y()), double(pt.y()));
  if (!(Fmuls(dy, dy) < double(G::height_reach()))) {
    return;
  }
  position.set_packed(copy.packed());
}

uint32_t OnSlice(const RouteFile& file, const PointRef& pt, const RoutePos& position,
                 uint32_t score, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820FB1B8 TrackRoute::OnSlice");
  const uint32_t number = position.section();
  if (SectionOutcode(file, pt, number) != 0) {
    return 0;
  }
  const int32_t slice = int16_t(position.slice());
  const SectionRef section = file.section(number);
  const SliceRef record = section.slice(slice);
  if (Locate(file, pt, position, record, frame - 112) != 0) {
    return 0;
  }
  if (score == 0) {
    return 1;
  }
  const double dy = Fsubs(double(pt.y()), double(record.center_y()));
  double value = Fmuls(dy, dy);
  if (value < double(G::nine())) {
    value = Lfs(kZero);
  }
  if (section.kind4() - 1 <= 3) {
    value = Fadds(value, double(G::ten()));
  }
  const double dz = Fsubs(double(pt.z()), double(record.center_z()));
  const double dx = Fsubs(double(pt.x()), double(record.center_x()));
  Flt(score).set_value(float(Fadds(Fmadds(dx, dx, Fmuls(dz, dz)), value)));
  return 1;
}

uint32_t OnSlice(uint32_t route, uint32_t point, uint32_t position, uint32_t score,
                 uint32_t frame) {
  return OnSlice(RouteFile::OfRoute(route), PointRef::At(point), RoutePos::At(position), score,
                 frame);
}

// --- The linear index ---

namespace {

// The route file's section counts for ToIndex and FromIndex: each section's
// table entry and slice count read through the resolved file (refs.h), as
// the file's table and sections read them.
// Section `number`'s slice count (its halfword +0), sign-extended.
int32_t SlicesOf(const RouteFile& file, uint32_t number) {
  return int16_t(file.section(number).slice_count());
}
// The table's first `n` entries (sections 0 to n - 1, n at most 0x10000 so
// no number wraps) in the copy, for the loops over them, or nullptr
// (SlicesOf then: the same words).
const uint32_t* Entries(const RouteFile& file, uint32_t n) {
  if (n == 0 || n > 0x10000) {
    return nullptr;
  }
  return FileObjectIn(file.copy, file.sections(), n * 4);
}
// SlicesOf(file, i) with the table's entries at `entries`: the same words.
int32_t SlicesAt(const RouteFile& file, const uint32_t* entries, uint32_t i) {
  return int16_t(file.section_at(entries[i]).slice_count());
}

}  // namespace

uint32_t ToIndex(uint32_t packed) {
  ITC_NATIVE_RUNNING("sub_820AB408 TrackRoute::ToIndex");
  const RouteFile file = RouteFile::OfRoute(kRoute);
  const int32_t section = int16_t(packed >> 16);
  int32_t last;
  if (section < 0) {
    last = 0;
  } else {
    last = int32_t(file.section_count()) - 1;
    if (!(section > last)) {
      last = section;
    }
  }
  uint32_t index = uint32_t(int32_t(int16_t(packed)));
  if (!(section < int32_t(file.section_count()))) {
    index += uint32_t(SlicesOf(file, uint32_t(last)));
  }
  if (last > 0) {
    if (const uint32_t* entries = Entries(file, uint32_t(last))) [[likely]] {
      for (int32_t i = 0; i < last; i++) {
        index += uint32_t(SlicesAt(file, entries, uint32_t(i)));
      }
    } else {
      for (int32_t i = 0; i < last; i++) {
        index += uint32_t(SlicesOf(file, uint32_t(i)));
      }
    }
  }
  return index;
}

uint32_t FromIndex(uint32_t index) {
  ITC_NATIVE_RUNNING("sub_820AB498 TrackRoute::FromIndex");
  const RouteFile file = RouteFile::OfRoute(kRoute);
  const int32_t sections = int32_t(file.section_count());
  int32_t i = 0;
  bool inside = false;
  if (sections > 0) {
    const uint32_t* entries = Entries(file, uint32_t(sections));
    do {
      const int32_t slices = entries ? SlicesAt(file, entries, uint32_t(i))
                                     : SlicesOf(file, uint32_t(i));
      if (int32_t(index) < slices) {
        break;
      }
      i++;
      index -= uint32_t(slices);
    } while (i < sections);
    inside = i < sections;
  }
  if (!inside) {
    index += uint32_t(SlicesOf(file, uint32_t(sections - 1)));
  }
  int32_t section;
  if (i < 0) {
    section = 0;
  } else {
    section = sections - 1;
    if (!(i > section)) {
      section = i;
    }
  }
  section = int16_t(section);
  int32_t slice;
  if (int32_t(index) < 0) {
    slice = 0;
  } else {
    const int32_t last = SlicesOf(file, uint32_t(section)) - 1;
    slice = int32_t(index) > last ? last : int32_t(index);
  }
  return (uint32_t(uint16_t(section)) << 16) | uint16_t(slice);
}

void ClampPosition(uint32_t out, uint32_t packed) {
  ITC_NATIVE_RUNNING("sub_820F8420 TrackRoute::ClampPosition");
  const uint32_t clamped = FromIndex(ToIndex(packed));
  const plain::View o(out, 4);
  o.SetU16(0, uint16_t(clamped >> 16));
  o.SetU16(2, uint16_t(clamped));
}

// --- Distances ---

// The distance search reads the route file through resolved references
// (refs.h): the file, each section and its links found once, the positions
// once (a link of b's section read as the next level's b).
bool LinkDistance(const RouteFile& file, const RoutePos& a, const RoutePos& b, float& distance,
                  int32_t depth) {
  ITC_NATIVE_RUNNING("sub_820F8720 TrackRoute::LinkDistance");
  const SectionRef from = file.section(b.section());
  const int32_t target = int16_t(a.section());
  for (uint32_t i = 0; i < 12; i++) {
    if (int16_t(from.link_section(i)) != target) {
      continue;
    }
    // b's section links straight to a's: the slices over the link back.
    const SectionRef to = file.section(from.link_section(i));
    const int32_t back = int16_t(b.section());
    const int32_t slices = int32_t(uint32_t(int16_t(from.link_slice(i))) -
                                   uint32_t(int16_t(a.slice())));
    for (int32_t m = 0; m < 12; m++) {
      if (int16_t(to.link_section(uint32_t(m))) == back) {
        const int32_t d = LinkSlices(slices, to, m);
        distance = float(Fmadds(double(file.slice_length()), steps::ToSingle(d), double(distance)));
        return true;
      }
    }
    return false;
  }
  if (depth - 1 < 0) {
    return false;
  }
  for (uint32_t j = 0; j < 12; j++) {
    const uint32_t via = from.link_section(j);
    if (int16_t(via) == -1 || int16_t(b.section()) == int16_t(via)) {
      continue;
    }
    const int32_t back = int16_t(b.section());
    const double so_far = double(distance);
    const int32_t slices = int16_t(from.link_slice(j));
    const SectionRef next = file.section(via);
    for (int32_t k = 0; k < 12; k++) {
      if (int16_t(next.link_section(uint32_t(k))) != back) {
        continue;
      }
      const int32_t d = LinkSlices(slices, from, k);
      float further = float(Fmadds(double(file.slice_length()), steps::ToSingle(d), so_far));
      if (LinkDistance(file, a, from.link(j), further, depth - 1)) {
        distance = float(double(further));
        return true;
      }
      break;
    }
  }
  return false;
}

double Distance(const RouteFile& file, const RoutePos& a, const RoutePos& b, bool* linked) {
  ITC_NATIVE_RUNNING("sub_820F9278 TrackRoute::Distance");
  if (a.section() == b.section()) {
    const int32_t from = int16_t(a.slice());
    const int32_t to = int16_t(b.slice());
    return Fmuls(steps::ToSingle(int32_t(uint32_t(to) - uint32_t(from))), double(file.slice_length()));
  }
  const int32_t to = int16_t(b.slice());
  float distance = float(Fmuls(steps::ToSingle(to), double(file.slice_length())));
  const bool found = LinkDistance(file, a, b, distance, 2);
  if (linked != nullptr) {
    *linked = found;
  }
  return found ? double(distance) : double(G::no_distance());
}

double Distance(uint32_t route, uint32_t a, uint32_t b, bool* linked) {
  return Distance(RouteFile::OfRoute(route), RoutePos::At(a), RoutePos::At(b), linked);
}

// --- Distances along a path ---

namespace {

// fsqrts: the double's square root rounded to single.
double Fsqrts(double a) {
  return double(float(std::sqrt(a)));
}

// PathDistance's length of a difference: the vector at `from` (as lvx
// reads it, 16-aligned) dotted with itself (vmsum3fp128, flush-to-zero on),
// stored in all four words at `to` (as stvx, 16-aligned), its first word's
// square root.
double LengthThrough(uint32_t from, uint32_t to) {
  const vector_library::Vector v = vector_library::LoadVector(from & ~0xFu);
  const uint32_t dot = std::bit_cast<uint32_t>(vector_library::Dot(v, v));
  for (uint32_t i = 0; i < 16; i += 4) {
    guest::StoreU32((to & ~0xFu) + i, dot);
  }
  return Fsqrts(Lfs(to));
}

// PathDistance's difference of the point at `frame` + 112 (P) and a slice's
// center (the record at `record`), into `frame` + 96; with `keep`, the center into
// `frame` + 128 (Q) first, as the original stores it.
void Difference(uint32_t frame, const SliceRef& record, bool keep) {
  for (uint32_t i = 0; i < 12; i += 4) {
    const double p = Lfs(frame + 112 + i);
    const double c = double(record.F(i));
    if (keep) {
      Stfs(frame + 128 + i, c);
    }
    Stfs(frame + 96 + i, Fsubs(p, c));
  }
}

}  // namespace

double PathDistance(uint32_t route, uint32_t a, uint32_t b, uint32_t path,
                    int32_t length, uint32_t frame) {
  return PathDistance(RouteFile::OfRoute(route), a, b, path, length, frame);
}

double PathDistance(const RouteFile& file, uint32_t a, uint32_t b, uint32_t path,
                    int32_t length, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820FA9D0 TrackRoute::PathDistance");
  const RoutePos at = RoutePos::At(frame + 80);    // the position stepped
  const RoutePos from = RoutePos::At(frame + 84);  // the last part's start
  double sum = Lfs(kZero);
  const double one = Lfs(kOne);
  Stfs(frame + 140, one);
  Stfs(frame + 108, one);
  const int32_t to_section = int16_t(b >> 16);
  // The path's last entry that is b's section (its index; 0 when none).
  int32_t last = 0;
  for (int32_t i = int16_t(length - 1); i >= 0; i = int16_t(i - 1)) {
    if (to_section == int16_t(Path(path + 2 * uint32_t(i)).first())) {
      last = i;
      break;
    }
  }
  // One slice along: the slice of `position` moved by `step`,
  // normalized; the distance from P to its center added (`dot_at` the
  // original's temporary), and P = the center. Returns the slice; `section`
  // its section, `offset` the slice times 84.
  const auto step = [&](const RoutePos& position, int32_t slice, int32_t delta, uint32_t dot_at,
                        uint32_t& section, uint32_t& offset) {
    slice += delta;
    position.set_slice(uint16_t(slice));
    Normalize(file, position, 0);
    section = position.section();
    const SectionRef s = file.section(section);
    slice = int16_t(position.slice());
    offset = uint32_t(slice) * 84;
    Difference(frame, SliceRef(file.copy, s.slices_address() + offset), true);
    // P = Q (its 16 bytes, read before the dot's store as the original).
    uint8_t center[16];
    std::memcpy(center, guest::Pointer(frame + 128), 16);
    const double length_of = LengthThrough(frame + 96, dot_at);
    std::memcpy(guest::Pointer(frame + 112), center, 16);
    sum = Fadds(length_of, sum);
    return slice;
  };
  at.set_packed(a);
  if (length > 1) {
    int32_t slice = int16_t(a);
    uint32_t section = at.section();
    uint32_t offset = uint32_t(slice) * 84;
    for (int32_t k = 1; k < length; k++) {
      const uint32_t next = Path(path + 2 * uint32_t(k)).first();
      const SectionRef current = file.section(section);
      const SectionRef following = file.section(next);
      // P: the slice's center.
      const SliceRef center(file.copy, current.slices_address() + offset);
      for (uint32_t i = 0; i < 12; i += 4) {
        Stfs(frame + 112 + i, double(center.F(i)));
      }
      bool linked = false;
      // The next section's link back to this one: its slice here, stepped
      // to a slice at a time.
      for (uint32_t j = 0; j < 12; j++) {
        if (int16_t(following.link_section(j)) != int16_t(section)) {
          continue;
        }
        const int32_t target = int16_t(following.link_slice(j));
        if (slice < target) {
          Stfs(frame + 140, one);
          do {
            slice = step(at, slice, 1, frame + 144, section, offset);
          } while (slice < target);
        } else if (slice > target) {
          Stfs(frame + 140, one);
          do {
            slice = step(at, slice, -1, frame + 160, section, offset);
          } while (slice > target);
        }
        linked = true;
        break;
      }
      if (linked) {
        // This section's link to the next: over it, the distance from P to
        // the slice it leads to (P not moved).
        for (uint32_t m = 0; m < 12; m++) {
          if (int16_t(current.link_section(m)) != int16_t(next)) {
            continue;
          }
          section = next;
          Stfs(frame + 140, one);
          at.set_section(uint16_t(section));
          const uint32_t there = current.link_slice(m);
          at.set_slice(uint16_t(there));
          slice = int16_t(there);
          offset = uint32_t(slice) * 84;
          Difference(frame, SliceRef(file.copy, file.section(next).slices_address() + offset),
                     false);
          sum = Fadds(LengthThrough(frame + 96, frame + 176), sum);
          break;
        }
      }
      if (int16_t(section) == to_section && k == last) {
        break;
      }
    }
  }
  // The last part, from the lesser slice to the greater, in the start's
  // section.
  uint32_t end = b;
  if (int16_t(b) < int16_t(at.slice())) {
    from.set_packed(b);
    end = at.packed();
  } else {
    from.set_packed(at.packed());
  }
  uint32_t section = from.section();
  int32_t slice = int16_t(from.slice());
  const int32_t target = int16_t(end);
  uint32_t offset = uint32_t(slice) * 84;
  const SliceRef start(file.copy, file.section(section).slices_address() + offset);
  for (uint32_t i = 0; i < 12; i += 4) {
    Stfs(frame + 112 + i, double(start.F(i)));
  }
  if (slice == target) {
    return sum;
  }
  Stfs(frame + 140, one);
  do {
    slice = step(from, slice, 1, frame + 176, section, offset);
  } while (slice != target);
  return sum;
}

// --- Points of a slice ---

bool SlicePoint(uint32_t out, uint32_t which, uint32_t section, uint32_t slice) {
  ITC_NATIVE_RUNNING("sub_820F9768 TrackRoute::SlicePoint");
  if (which >= 5 && which <= 16) {
    return false;
  }
  const RouteFile file = RouteFile::OfRoute(kRoute);
  const SectionRef s = file.section(section);
  const uint32_t slices = s.slices_address();
  const SliceRef record(file.copy, slices + slice * SliceRef::kSize);
  const double cx = double(record.center_x());
  const double cy = double(record.center_y());
  const double cz = double(record.center_z());
  const uint32_t count = uint32_t(int16_t(s.slice_count()));
  // The two point tables after the records (probably the road's edges):
  // x, y, z at +0, +4, +8.
  const FileObject first(file.copy, slices + count * 84 + slice * 12, 12);
  const FileObject second(file.copy, slices + count * 96 + slice * 12, 12);
  const double ax = double(first.F(0));
  const double ay = double(first.F(4));
  const double az = double(first.F(8));
  const double bx = double(second.F(0));
  const double by = double(second.F(4));
  const double bz = double(second.F(8));
  switch (which) {
    case 0:
    case 3:
      Vec(out).set_x(float(cx));
      Vec(out).set_y(float(cy));
      Vec(out).set_z(float(cz));
      break;
    case 1:
      Vec(out).set_x(float(ax));
      Vec(out).set_y(float(ay));
      Vec(out).set_z(float(az));
      break;
    case 2:
      Vec(out).set_x(float(bx));
      Vec(out).set_y(float(by));
      Vec(out).set_z(float(bz));
      break;
    case 4: {
      const double half = double(G::half());
      const double x = Fadds(cx, cx), y = Fadds(cy, cy), z = Fadds(cz, cz);
      Vec(out).set_x(float(Fmuls(x, half)));
      const double hy = Fmuls(y, half), hz = Fmuls(z, half);
      Vec(out).set_y(float(hy));
      Vec(out).set_z(float(hz));
      break;
    }
    default:  // above 16: nothing
      break;
  }
  return true;
}

// --- The route file's host-order copy (file_words.h) ---

std::atomic<const FileCopy*> g_file_copy{nullptr};

namespace {

// The copy replaced or dropped last, kept until the next change: a reader
// on another thread holds a copy only for one access, so the one before it
// is deleted then. Make and Drop under the lock.
std::mutex g_file_copy_lock;
const FileCopy* g_file_copy_retired = nullptr;

void FileCopyPublish(const FileCopy* copy) {
  const std::lock_guard lock(g_file_copy_lock);
  const FileCopy* old = g_file_copy.exchange(copy, std::memory_order_acq_rel);
  delete g_file_copy_retired;
  g_file_copy_retired = old;
}

}  // namespace

void FileCopyMake(uint32_t file) {
  uint32_t left = 0;
  const uint8_t* bytes = memory::BlobPointer(file, &left);
  FileCopy* copy = nullptr;
  if (bytes != nullptr && left >= 4) {
    copy = new FileCopy;
    copy->base = file;
    copy->size = left & ~3u;
    copy->words = std::make_unique<uint32_t[]>(copy->size / 4);
    for (uint32_t i = 0; i < copy->size / 4; i++) {
      uint32_t word;
      std::memcpy(&word, bytes + 4 * i, sizeof word);
      copy->words[i] = __builtin_bswap32(word);
    }
  }
  FileCopyPublish(copy);
}

void FileCopyDrop() {
  FileCopyPublish(nullptr);
}

void NotInCopy(uint32_t address) {
  const FileCopy* copy = g_file_copy.load(std::memory_order_acquire);
  ITC_LOG_ERROR("track_route: a read of the route file at {:08X} with no copy holding it ({}): stopping",
                address, copy == nullptr ? "no copy" : "outside the copy");
  std::abort();
}

}  // namespace track_route
