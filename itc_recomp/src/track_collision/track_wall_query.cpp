// The wall query: the walls of the cells near a box, which ones the race
// skips, and the box's corners and edges moving through them
// (docs/functions/collision-world.md): see track_collision.h.

#include "track_collision/track_collision.h"

#include "car_physics/float_ops.h"

#include "base/log.h"
#include "memory/host_copy.h"
#include "collision/collision.h"
#include "schema/collision.h"
#include "schema/collision_world.h"
#include "schema/race_states.h"
#include "schema/vehicle_accessors.h"
#include "vehicle_accessors/vectors.h"
#include "vehicle_accessors/vehicle_accessors.h"

#include "base/float_mode.h"
#include <simde/x86/sse4.1.h>

#include <array>
#include <bit>
#include <cstring>

namespace track_collision {

using namespace car_physics::ops;
namespace vl = vector_library;
namespace co = collision;
namespace va = vehicle_accessors;

namespace {

using Fpscr = ::base::FloatMode;
using G = schema::CollisionWorldGlobals;
using Query = schema::WallQuery;

constexpr uint32_t kWallHit = 0x01000000;      // the hit's surface bits
constexpr uint32_t kWallLimit = 128;           // the walls kept in the tested list

// The shape record's template and copies are boxes (the wall query's
// functions are native only then).
bool Boxes(uint32_t record) {
  uint32_t previous = 0, current = 0;
  return co::CollisionShapePrevious(record, &previous) &&
         co::CollisionShapeCurrent(record, &current) && co::IsBox(previous) &&
         co::IsBox(current);
}

// The vector `v` crossed with the one at `up` as the vector unit does it
// (vpermwi 0x9C and 0x78, vmulfp128, vnmsubfp), flush-to-zero on; the 16
// bytes at `up` rounded down to 16. Its w is v.w * up.w - v.w * up.w's, as
// the original's.
HostVec4 CrossVector(const HostVec4& v, uint32_t up) {
  // The game's up vector translated once.
  const plain::View in(up & ~0xFu, 16);
  const simde__m128i u =
      simde_mm_set_epi32(int(in.U32(0)), int(in.U32(4)), int(in.U32(8)), int(in.U32(12)));
  const simde__m128i d = simde_mm_set_epi32(
      int(std::bit_cast<uint32_t>(v.x)), int(std::bit_cast<uint32_t>(v.y)),
      int(std::bit_cast<uint32_t>(v.z)), int(std::bit_cast<uint32_t>(v.w)));
  simde__m128 u78 = simde_mm_castsi128_ps(simde_mm_shuffle_epi32(u, 0x78));
  simde__m128 u9c = simde_mm_castsi128_ps(simde_mm_shuffle_epi32(u, 0x9C));
  simde__m128 d9c = simde_mm_castsi128_ps(simde_mm_shuffle_epi32(d, 0x9C));
  simde__m128 d78 = simde_mm_castsi128_ps(simde_mm_shuffle_epi32(d, 0x78));
  simde__m128 result;
  if ((flush::FreeLanes(simde_mm_castsi128_ps(u)) & flush::FreeLanes(simde_mm_castsi128_ps(d))) ==
      0xF) [[likely]] {
    // Every lane free of the flush modes' effects (track_collision.h,
    // flush::): the same steps with the mode as it is.
    const simde__m128 product = simde_mm_mul_ps(d9c, u78);
    result = simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(d78, u9c), product),
                             simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000))));
  } else {
    const uint32_t csr = Fpscr::getcsr();
    Fpscr::setcsr(csr | uint32_t(Fpscr::FlushMask));
    vl::PinInMode(u78, u9c, d9c, d78);
    const simde__m128 product = simde_mm_mul_ps(d9c, u78);
    result = simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(d78, u9c), product),
                             simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000))));
    vl::PinInMode(result);
    Fpscr::setcsr(csr);
  }
  alignas(16) uint32_t lanes[4];
  simde_mm_store_si128(reinterpret_cast<simde__m128i*>(lanes), simde_mm_castps_si128(result));
  return {std::bit_cast<float>(lanes[3]), std::bit_cast<float>(lanes[2]),
          std::bit_cast<float>(lanes[1]), std::bit_cast<float>(lanes[0])};
}

// A vector's four words in a register as vl::Dot's lanes have them: x in
// lane 3, y 2, z 1, w 0. The words come in as separate 4-byte values, and
// the empty asm keeps the compiler from folding their loads into one 16-byte
// load: the words are often stored a moment before as single words (the
// query's frame), and a wide load over narrow stores waits for them to
// retire (no store forwarding), which was most of the dot products' time
// when they read a vl::Vector just written to the stack.
simde__m128 LanesOf(uint32_t x, uint32_t y, uint32_t z, uint32_t w) {
  __asm__("" : "+r"(x), "+r"(y), "+r"(z), "+r"(w));
  const simde__m128i zw = simde_mm_unpacklo_epi32(simde_mm_cvtsi32_si128(int(w)),
                                                  simde_mm_cvtsi32_si128(int(z)));
  const simde__m128i yx = simde_mm_unpacklo_epi32(simde_mm_cvtsi32_si128(int(y)),
                                                  simde_mm_cvtsi32_si128(int(x)));
  return simde_mm_castsi128_ps(simde_mm_unpacklo_epi64(zw, yx));
}
simde__m128 LanesOf(const vl::Vector& v) {
  return simde_mm_set_ps(v.x, v.y, v.z, v.w);
}
simde__m128 LanesOf(const HostVec4& v) {
  return LanesOf(std::bit_cast<uint32_t>(v.x), std::bit_cast<uint32_t>(v.y),
                 std::bit_cast<uint32_t>(v.z), std::bit_cast<uint32_t>(v.w));
}
vl::Vector VectorOf(simde__m128 lanes) {
  alignas(16) float f[4];
  simde_mm_store_ps(f, lanes);
  return {f[3], f[2], f[1], f[0]};
}

// The 16 bytes at `a` rounded down to 16, as the vector unit loads them, as
// lanes: through one translation when plain (the query's frame on the
// stack, the box's corners), else vl::LoadVector as before (a typed host
// object's handle among them, noted there).
simde__m128 Lanes(uint32_t a) {
  const uint32_t at = a & ~0xFu;
  if (const uint8_t* p = plain::Bytes(at, 16)) {
    return LanesOf(plain::U32At(p + 0), plain::U32At(p + 4), plain::U32At(p + 8),
                   plain::U32At(p + 12));
  }
  return LanesOf(vl::LoadVector(at));
}

// vl::Dot (dpps 0xEF with flush-to-zero on): when x, y and z of both are
// free of the flush modes' effects (track_collision.h, flush::), the same
// dpps without switching the mode; else vl::Dot as before (on the same
// floats, the lanes put back in a vl::Vector).
float FlushDot(simde__m128 va, simde__m128 vb) {
  if ((flush::FreeLanes(va) & flush::FreeLanes(vb) & 0xE) == 0xE) [[likely]] {
    return simde_mm_cvtss_f32(simde_mm_dp_ps(va, vb, 0xEF));
  }
  return vl::Dot(VectorOf(va), VectorOf(vb));
}

// vmsum3fp128 of `a` and `b` (lanes as LanesOf's), flush-to-zero on, as
// lfs reads it back. The original stores it to all four words of a frame
// slot: of those slots only three are read again, and those read the
// value itself here.
double Dot(simde__m128 a, simde__m128 b) {
  return double(FlushDot(a, b));
}

// The vector unit's normalize (NormalizeVector's steps, track_ground.cpp)
// on a host vector.
HostVec4 Normalize(const HostVec4& from) {
  simde__m128 v = LanesOf(from);
  simde__m128i result;
  if (flush::FreeLanes(v) == 0xF) [[likely]] {
    // Every lane free of the flush modes' effects (track_collision.h,
    // flush::): the same steps with the mode as it is.
    const simde__m128 half = simde_mm_mul_ps(simde_mm_cvtepi32_ps(simde_mm_set1_epi32(1)),
                                             simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x3F000000))));
    const simde__m128 squared = simde_mm_dp_ps(v, v, 0xEF);
    simde__m128 estimate = simde_mm_div_ps(simde_mm_set1_ps(1), simde_mm_sqrt_ps(squared));
    const simde__m128 half_squared = simde_mm_mul_ps(squared, half);
    const simde__m128 zero =
        simde_mm_cmpeq_ps(squared, simde_mm_castsi128_ps(simde_mm_set1_epi32(0)));
    const simde__m128 estimate2 = simde_mm_mul_ps(estimate, estimate);
    const simde__m128 step = simde_mm_xor_ps(
        simde_mm_sub_ps(simde_mm_mul_ps(half_squared, estimate2), half),
        simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000))));
    estimate = simde_mm_add_ps(simde_mm_mul_ps(estimate, step), estimate);
    const simde__m128 scaled = simde_mm_mul_ps(v, estimate);
    result = simde_mm_or_si128(
        simde_mm_andnot_si128(simde_mm_castps_si128(zero), simde_mm_castps_si128(scaled)),
        simde_mm_and_si128(simde_mm_castps_si128(zero), simde_mm_castps_si128(squared)));
  } else {
    const uint32_t csr = Fpscr::getcsr();
    Fpscr::setcsr(csr | uint32_t(Fpscr::FlushMask));
    vl::PinInMode(v);
    simde__m128 half = simde_mm_mul_ps(simde_mm_cvtepi32_ps(simde_mm_set1_epi32(1)),
                                       simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x3F000000))));
    vl::PinInMode(half);
    const simde__m128 squared = simde_mm_dp_ps(v, v, 0xEF);
    simde__m128 estimate = simde_mm_div_ps(simde_mm_set1_ps(1), simde_mm_sqrt_ps(squared));
    const simde__m128 half_squared = simde_mm_mul_ps(squared, half);
    const simde__m128 zero = simde_mm_cmpeq_ps(squared, simde_mm_castsi128_ps(simde_mm_set1_epi32(0)));
    const simde__m128 estimate2 = simde_mm_mul_ps(estimate, estimate);
    const simde__m128 step = simde_mm_xor_ps(
        simde_mm_sub_ps(simde_mm_mul_ps(half_squared, estimate2), half),
        simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000))));
    estimate = simde_mm_add_ps(simde_mm_mul_ps(estimate, step), estimate);
    const simde__m128 scaled = simde_mm_mul_ps(v, estimate);
    result =
        simde_mm_or_si128(simde_mm_andnot_si128(simde_mm_castps_si128(zero), simde_mm_castps_si128(scaled)),
                          simde_mm_and_si128(simde_mm_castps_si128(zero), simde_mm_castps_si128(squared)));
    vl::PinInMode(result);
    Fpscr::setcsr(csr);
  }
  alignas(16) uint32_t lanes[4];
  simde_mm_store_si128(reinterpret_cast<simde__m128i*>(lanes), result);
  return {std::bit_cast<float>(lanes[3]), std::bit_cast<float>(lanes[2]),
          std::bit_cast<float>(lanes[1]), std::bit_cast<float>(lanes[0])};
}

// Vec3::Direction (vl::Vec3Direction's steps, sub_82294200) on host
// vectors: out = (a - b) normalized, w 1.0 (the word at the vector
// library's one); the length. `out` is neither `a` nor `b`.
double Direction(HostVec4* out, const HostVec4& a, const HostVec4& b) {
  ITC_NATIVE_RUNNING("sub_82294200 Vec3::Direction");
  const double bx = double(b.x);
  const double ax = double(a.x);
  const double x = Fsubs(ax, bx);
  const double ay = double(a.y);
  const double by = double(b.y);
  const double y = Fsubs(ay, by);
  const double bz = double(b.z);
  const double az = double(a.z);
  const double z = Fsubs(az, bz);
  const uint32_t one_word = schema::VehicleAccessorsGlobals::one_bits();
  out->w = std::bit_cast<float>(one_word);
  const double squared = Fmadds(z, z, Fmadds(x, x, Fmuls(y, y)));
  // fsqrts as vectors.cpp's Fsqrts.
  const double length = double(float(vl::SqrtExact(squared)));
  const double inverse = Fdivs(double(std::bit_cast<float>(one_word)), length);
  out->x = float(Fmuls(inverse, x));
  out->y = float(Fmuls(inverse, y));
  out->z = float(Fmuls(inverse, z));
  return double(float(length));
}

// The 16 bytes at `address` (a box's corner) as a host vector, as the
// original's ld/std pairs copy them: one translation.
HostVec4 VecAt(uint32_t address) {
  const plain::View source(address, 16);
  return {std::bit_cast<float>(source.U32(0)), std::bit_cast<float>(source.U32(4)),
          std::bit_cast<float>(source.U32(8)), std::bit_cast<float>(source.U32(12))};
}

// A host box's words: 1 where the box's layout names a word-wide field (kept
// in host order), 0 where it names nothing (the guest's bytes, kept as they
// are: corners 1 to 7, which the schema leaves unnamed), 2 where it names
// narrower or wider fields (read through the layout's overlay).
using BoxData = schema::BoxShapeData;
constexpr uint32_t kBoxWords = uint32_t(sizeof(BoxData) / 4);
const std::array<uint8_t, kBoxWords>& BoxWordKinds() {
  static const std::array<uint8_t, kBoxWords> kinds = [] {
    std::array<uint8_t, kBoxWords> k{};
    const memory::Layout& layout = schema::kBoxShapeLayout;
    for (uint32_t i = 0; i < layout.count; i++) {
      const memory::LayoutField& field = layout.fields[i];
      if (field.width == 4 && field.offset % 4 == 0) {
        if (k[field.offset / 4] == 0) {
          k[field.offset / 4] = 1;
        }
        continue;
      }
      for (uint32_t w = field.offset / 4; w * 4 < field.offset + field.width && w < kBoxWords;
           w++) {
        k[w] = 2;
      }
    }
    return k;
  }();
  return kinds;
}

// A box shape's corners and faces: read through its host struct when the box
// is a host object (looked up once), else at their addresses as before. The
// words come out as guest::LoadU32 would give them.
class BoxReader {
 public:
  explicit BoxReader(uint32_t box)
      : box_(box), host_(schema::BoxShape(box).direct()), kinds_(BoxWordKinds().data()) {}

  // The word at `address`.
  uint32_t Word(uint32_t address) const {
    if (host_ && Inside(address, 4)) {
      return HostWord(address - box_);
    }
    return guest::LoadU32(address);
  }
  // lfs of the word at `address`.
  double Single(uint32_t address) const {
    return double(std::bit_cast<float>(Word(address)));
  }
  // The 16 bytes at `address` rounded down to 16 as lanes (as Lanes).
  simde__m128 Lanes(uint32_t address) const {
    const uint32_t at = address & ~0xFu;
    if (host_ && Inside(at, 16)) {
      const uint32_t offset = at - box_;
      return LanesOf(HostWord(offset + 0), HostWord(offset + 4), HostWord(offset + 8),
                     HostWord(offset + 12));
    }
    return track_collision::Lanes(at);
  }

 private:
  bool Inside(uint32_t address, uint32_t size) const {
    const uint32_t offset = address - box_;
    return offset <= sizeof(BoxData) - size && offset % 4 == 0;
  }
  uint32_t HostWord(uint32_t offset) const {
    const uint8_t* object = reinterpret_cast<const uint8_t*>(host_);
    switch (kinds_[offset / 4]) {
      case 1: {
        uint32_t v;
        std::memcpy(&v, object + offset, 4);
        return v;
      }
      case 0: {
        uint32_t v;
        std::memcpy(&v, object + offset, 4);
        return __builtin_bswap32(v);
      }
      default:
        return uint32_t(memory::LoadOverlay(object, schema::kBoxShapeLayout, offset, 4));
    }
  }

  uint32_t box_;
  const BoxData* host_;
  const uint8_t* kinds_;  // BoxWordKinds(), looked up once
};

// The stage list's flags with 0x20 or 0x40: 0, else 1.
uint32_t StageFlagsSkip(const schema::RaceData& race) {
  const uint32_t flags = race.flags();
  return (flags & 0x20) != 0 || (flags & 0x40) != 0 ? 0 : 1;
}

// IgnoresWall's kinds 16 to 22 and 30 to 41: the race data's +4 less this.
int32_t KindOffset(uint32_t kind) {
  switch (kind) {
    case 16: return 0;
    case 17: return 1;
    case 18: return 2;
    case 19: return 3;
    case 20: return 4;
    case 21: return 5;
    case 22: return 6;
    case 30: return 11;
    case 31: return 12;
    case 32: return 13;
    case 33: return 14;
    case 34: return 15;
    case 35: return 16;
    case 36: return 17;
    case 37: return 18;
    case 38: return 21;
    case 39: return 22;
    case 40: return 19;
    case 41: return 20;
    default: return -1;
  }
}

// The face EdgesAcrossWall pushes along for an edge (its switches: edges
// 1, 3, 9 and 10 aren't tested).
uint32_t EdgeFace(uint32_t edge) {
  switch (edge) {
    case 0:
    case 5:
      return 2;
    case 2:
    case 6:
      return 0;
    case 4:
    case 7:
      return 3;
    default:
      return 5;  // 8 and 11
  }
}

// Whether the wall's ends (the query's +16, +32) lie inside the box's side
// faces (all but 1 and 4): `a` and `b` cleared for an end outside one
// (distance below normal . end). False when both are cleared, as soon as
// they are.
bool EndsInsideSides(uint32_t current, const BoxReader& box, const HostWallQuery& wq, bool* a,
                     bool* b) {
  for (uint32_t j = 0; j < co::BoxFaceCount(); j++) {
    if (j == 1 || j == 4) {
      continue;
    }
    const uint32_t face = co::BoxFace(current, j);
    if (*a) {
      const double distance = box.Single(face + 0);
      if (distance < Dot(box.Lanes(face + 16), LanesOf(wq.wall_a))) {
        *a = false;
      }
    }
    if (*b) {
      const double distance = box.Single(face + 0);
      if (distance < Dot(box.Lanes(face + 16), LanesOf(wq.wall_b))) {
        *b = false;
      }
    }
    if (!*a && !*b) {
      return false;
    }
  }
  return true;
}

// A box corner's x and z (as the points Segments::Intersect2D reads).
float CornerX(const BoxReader& box, uint32_t corner) {
  return std::bit_cast<float>(box.Word(corner + 0));
}
float CornerZ(const BoxReader& box, uint32_t corner) {
  return std::bit_cast<float>(box.Word(corner + 8));
}

}  // namespace

uint32_t WallQueryModeSkips(uint32_t word) {
  return WallQueryModeSkipsValue(guest::LoadU32(word));
}

uint32_t WallQueryModeSkipsValue(uint32_t value) {
  ITC_NATIVE_RUNNING("sub_820FC870 WallQuery::ModeSkips");
  if (value == 2) {
    return 1;
  }
  const schema::RaceData race = G::race_data();
  const int32_t mode = int32_t(race.race_mode());
  if (mode < 3) {
    return 1;
  }
  if (mode <= 4) {
    return StageFlagsSkip(race);
  }
  if (mode == 5) {
    const int32_t state = int32_t(G::race_progress().stage_type());
    return state == 1 || state == 3 ? StageFlagsSkip(race) : 1;
  }
  if (mode <= 6) {
    return 1;
  }
  if (mode <= 8) {
    return StageFlagsSkip(race);
  }
  return 1;
}

// The original's own frame word (+80, the halfword at `a` for ModeSkips)
// isn't written.
uint32_t WallQueryIgnoresWall(uint32_t kind, uint32_t a, uint32_t b,
                              uint32_t frame) {
  (void)frame;
  return WallQueryIgnoresWallValues(guest::LoadU16(kind), guest::LoadU16(a), guest::LoadU16(b));
}

uint32_t WallQueryIgnoresWallValues(uint32_t kind, uint32_t a, uint32_t b) {
  ITC_NATIVE_RUNNING("sub_820FD6D8 WallQuery::IgnoresWall");
  const uint32_t k = kind;
  if (k - 2 > 59) {
    return 1;
  }
  switch (k) {
    case 2:
      return a == 2 ? 1 : 0;
    case 3: {
      if (a != 0) {
        return 0;
      }
      const schema::RaceData race = G::race_data();
      if (int32_t(race.race_mode()) != 2) {
        return 0;
      }
      const uint32_t flags = race.flags();
      if ((flags & 0x20) != 0 || (flags & 0x40) != 0) {
        return 0;
      }
      return b == 0 ? 1 : 0;
    }
    case 8:
    case 9:
    case 10: {
      if (a == 2) {
        return 1;
      }
      const schema::RaceData race = G::race_data();
      if (int32_t(race.race_mode()) != 2) {
        return 1;
      }
      const uint32_t w = race.branch_flags();
      if (k == 8) {
        return (w & 0x10) != 0 ? 1 : 0;
      }
      if (k == 9) {
        return (w & 0x4) != 0 && (w & 0x8) != 0 ? 1 : 0;
      }
      return (w & 0x20) != 0 ? 1 : 0;
    }
    case 23: {
      if (WallQueryModeSkipsValue(a) != 0) {
        return 1;
      }
      const int32_t v = int32_t(G::race_data().route_course());
      if (v < 4) {
        return 1;
      }
      if (v <= 5) {
        return 0;
      }
      return v == 7 ? 0 : 1;
    }
    default:
      break;
  }
  if (const int32_t offset = KindOffset(k); offset >= 0) {
    if (WallQueryModeSkipsValue(a) != 0) {
      return 1;
    }
    const uint32_t v = G::race_data().route_course();
    return v - uint32_t(offset) != 0 ? 1 : 0;
  }
  if (k >= 50) {
    // The race's route bits (the race data's +24): the wall kept when its
    // bit is set.
    const uint32_t bit = k - 50;
    const uint32_t word =
        guest::LoadU32(G::race_data().drawn_entries_address() + (bit >> 5) * 4);
    return (word & (1u << (bit & 31))) != 0 ? 0 : 1;
  }
  return 1;
}

// The original's frame (304 bytes): +80 the corner pushed onto the wall
// (`point`), +96 the corner's move (`motion`); its dot products' slots
// aren't read again.
bool WallQueryCornersThroughWall(HostWallQuery& wq, uint32_t* hit) {
  ITC_NATIVE_RUNNING("sub_820FC3C8 WallQuery::CornersThroughWall");
  const uint32_t record = wq.record;
  uint32_t previous = 0, current = 0;
  if (!co::CollisionShapePrevious(record, &previous) ||
      !co::CollisionShapeCurrent(record, &current) || !co::IsBox(previous) ||
      !co::IsBox(current)) {
    return false;
  }
  const HostVec4& normal = wq.normal;
  const BoxReader was(previous), now(current);
  const double one = Lfs(kOne);
  HostVec4 point{}, motion{};
  *hit = 0;
  point.w = float(one);
  const uint32_t count = co::BoxCornerCount();
  if (count == 0) {
    return true;
  }
  motion.w = float(one);
  const double reach = double(G::corner_reach());
  const double margin = double(G::corner_margin());
  const double zero = Lfs(kZero);
  for (uint32_t i = 0; i < co::BoxCornerCount(); i++) {
    const uint32_t index = i < 8 ? guest::LoadU8(G::corner_order_address() + i) : (i & 0xFF);
    const uint32_t from = co::BoxCorner(previous, index);
    const uint32_t to = co::BoxCorner(current, index);
    const double cx = now.Single(to + 0), cy = now.Single(to + 4), cz = now.Single(to + 8);
    const double dx = Fsubs(cx, was.Single(from + 0));
    const double dy = Fsubs(cy, was.Single(from + 4));
    motion.y = float(dy);
    const double dz = Fsubs(cz, was.Single(from + 8));
    motion.x = float(dx);
    motion.z = float(dz);
    // Not moving in x and z.
    if (dx == zero && dz == zero) {
      continue;
    }
    // Moving into the wall: normal . motion below 0.
    const double into = Dot(LanesOf(normal), LanesOf(motion));
    if (!(into < zero)) {
      continue;
    }
    // Ending behind the wall.
    const double distance = double(wq.normal_distance);
    const double depth = Fsubs(Fsubs(Dot(LanesOf(normal), now.Lanes(to)), distance), margin);
    if (!(depth < zero)) {
      continue;
    }
    // Starting in front of it.
    const double before = Fmadds(into, reach, distance);
    const double start = Dot(LanesOf(normal), was.Lanes(from));
    if (before > start) {
      continue;
    }
    // The corner pushed back onto the wall, between the wall's ends.
    const double push = Fneg(depth);
    const double nx = double(normal.x), ny = double(normal.y), nz = double(normal.z);
    point.w = float(one);
    const double lo = double(wq.span_a), hi = double(wq.span_b);
    point.x = float(Fadds(cx, Fmuls(nx, push)));
    point.y = float(Fadds(cy, Fmuls(ny, push)));
    point.z = float(Fadds(cz, Fmuls(nz, push)));
    const double along = Dot(LanesOf(point), LanesOf(wq.direction));
    if (lo < hi) {
      if (lo > along || !(hi >= along)) {
        continue;
      }
    } else if (lo < along || hi > along) {
      continue;
    }
    wq.hit_point = point;
    wq.hit_normal = normal;
    wq.hit_push = wq.hit_normal;
    const uint32_t tested = wq.walls_tested;
    wq.hit_depth = float(push);
    wq.hit_depth_again = float(push);
    wq.hit_wall = tested;
    WallQueryAddHit(wq, kWallHit);
    *hit = 1;
  }
  return true;
}

// The original's frame (944 bytes) as host vectors named by their offsets
// (+80 to +208); its pointer slots for Segments::Intersect2D (+224 to +300)
// are the points passed, and its dot products' slots are the values (the
// three read again: +400, +544 and +624).
bool WallQueryEdgesAcrossWall(HostWallQuery& wq, uint32_t* hit) {
  ITC_NATIVE_RUNNING("sub_820FC900 WallQuery::EdgesAcrossWall");
  const uint32_t record = wq.record;
  uint32_t previous = 0, current = 0;
  if (!co::CollisionShapePrevious(record, &previous) ||
      !co::CollisionShapeCurrent(record, &current) || !co::IsBox(previous) ||
      !co::IsBox(current)) {
    return false;
  }
  const HostVec4& end_a = wq.wall_a;
  const HostVec4& end_b = wq.wall_b;
  const HostVec4& direction = wq.direction;
  const HostVec4& normal = wq.normal;
  const BoxReader was(previous), now(current);
  HostVec4 f80{}, f96{}, f112{}, f128{}, f144{}, f160{}, f176{}, f192{}, f208{};
  const double one = Lfs(kOne);
  f176.w = float(one);
  f160.w = float(one);
  f192.w = float(one);
  f208.w = float(one);
  const double zero = Lfs(kZero);
  // The lengths of the ends' pushes (f18, f15), kept from edge to edge.
  double length_a = zero, length_b = zero;
  f144.w = float(one);
  f80.w = float(one);
  *hit = 0;
  if (co::BoxEdgeCount() == 0) {
    return true;
  }
  const double half = double(G::half());
  const double outward = double(G::outward());
  const double slope_floor = double(G::slope_floor());
  for (uint32_t e = 0; e < co::BoxEdgeCount(); e++) {
    if (e == 1 || e == 3 || e == 9 || e == 10) {
      continue;
    }
    const uint32_t s = co::BoxEdgeStart(e), t = co::BoxEdgeEnd(e);
    const uint32_t from_s = co::BoxCorner(previous, s), from_t = co::BoxCorner(previous, t);
    const uint32_t to_s = co::BoxCorner(current, s), to_t = co::BoxCorner(current, t);
    // The four places against the wall's plane.
    const double was_s = Dot(LanesOf(normal), was.Lanes(from_s));
    const double was_t = Dot(LanesOf(normal), was.Lanes(from_t));
    const double now_s = Dot(LanesOf(normal), now.Lanes(to_s));
    const double distance = double(wq.normal_distance);
    const double now_t = Dot(LanesOf(normal), now.Lanes(to_t));
    if (distance < was_s && distance < was_t && distance < now_s) {
      continue;
    }
    double move_s = Fsubs(now_s, was_s);
    double move_t = Fsubs(now_t, was_t);
    if (move_s > zero && move_t > zero) {
      continue;
    }
    // The ends' moves in x and z.
    const double move_sx = Fsubs(now.Single(to_s + 0), was.Single(from_s + 0));
    const double move_sz = Fsubs(now.Single(to_s + 8), was.Single(from_s + 8));
    const double move_tx = Fsubs(now.Single(to_t + 0), was.Single(from_t + 0));
    const double move_tz = Fsubs(now.Single(to_t + 8), was.Single(from_t + 8));
    const float sx = CornerX(now, to_s), sz = CornerZ(now, to_s);
    const float tx = CornerX(now, to_t), tz = CornerZ(now, to_t);
    // What's recorded: the point (a box corner, or f144) and the push
    // direction (the normal, or f80), and the depth.
    uint32_t point_corner = 0;
    const HostVec4* point = nullptr;
    const HostVec4* push = nullptr;
    double depth = zero;
    if (SegmentsIntersect2D(sx, sz, tx, tz, end_a.x, end_a.z, end_b.x, end_b.z, &f144.x,
                            &f144.z) != 0) {
      // The edge across the wall in x and z: an end gone through it.
      const double distance2 = double(wq.normal_distance);
      const double depth_s = Fsubs(distance2, now_s);
      const double depth_t = Fsubs(distance2, now_t);
      if (move_s > slope_floor && move_s < zero) {
        move_s = slope_floor;
      }
      if (move_t > slope_floor && move_t < zero) {
        move_t = slope_floor;
      }
      float low = wq.span_a, high = wq.span_b;
      if (double(low) > double(high)) {
        low = wq.span_b;
        high = wq.span_a;
      }
      const double along_s = Dot(LanesOf(direction), now.Lanes(to_s));  // +624
      const double along_t = Dot(LanesOf(direction), now.Lanes(to_t));  // +400
      bool through_s = false, through_t = false;
      if (depth_s > zero && !(Fadds(distance2, move_s) > was_s)) {
        through_s = !(double(low) > along_s) && !(along_s > double(high));
      }
      if (depth_t > zero && !(Fadds(distance2, move_t) > was_t)) {
        through_t = !(double(low) > along_t) && !(along_t > double(high));
      }
      if (through_s && !(through_t && depth_s < depth_t)) {
        point_corner = to_s;
        depth = depth_s;
        push = &normal;
      } else if (through_t) {
        point_corner = to_t;
        depth = depth_t;
        push = &normal;
      } else {
        // Neither: the wall's ends pushed out of the box's face for the
        // edge, along its normal.
        const uint32_t face_normal = co::BoxFace(current, EdgeFace(e)) + 16;
        if (!(Dot(LanesOf(normal), now.Lanes(face_normal)) < zero)) {
          continue;
        }
        bool use_a = true, use_b = true;
        if (co::BoxFaceCount() != 0 && !EndsInsideSides(current, now, wq, &use_a, &use_b)) {
          continue;
        }
        if (!use_a && !use_b) {
          continue;
        }
        const double ox = Fmuls(now.Single(face_normal + 0), outward);
        const double oy = Fmuls(now.Single(face_normal + 4), outward);
        const double oz = Fmuls(now.Single(face_normal + 8), outward);
        if (use_a) {
          f176.x = float(Fadds(double(end_a.x), ox));
          f176.z = float(Fadds(double(end_a.z), oz));
          f176.w = float(one);
          f176.y = float(Fadds(oy, double(end_a.y)));
          use_a = SegmentsIntersect2D(sx, sz, tx, tz, end_a.x, end_a.z, f176.x, f176.z, &f176.x,
                                      &f176.z) != 0;
          f176.y = end_a.y;
        }
        if (use_b) {
          f160.x = float(Fadds(double(end_b.x), ox));
          f160.z = float(Fadds(double(end_b.z), oz));
          f160.w = float(one);
          f160.y = float(Fadds(oy, double(end_b.y)));
          use_b = SegmentsIntersect2D(sx, sz, tx, tz, end_b.x, end_b.z, f160.x, f160.z, &f160.x,
                                      &f160.z) != 0;
          f160.y = end_b.y;
        }
        if (!use_a && !use_b) {
          continue;
        }
        // Each end's push: from where the edge crosses the face's line to
        // the end, kept when it isn't back along the face or against the
        // wall's normal.
        if (use_a) {
          length_a = Direction(&f192, end_a, f176);
          f192.w = float(one);
          if (!(length_a > zero)) {
            use_a = false;
          }
          if (Dot(LanesOf(f192), now.Lanes(face_normal)) > zero &&
              Dot(LanesOf(f192), LanesOf(normal)) < zero) {
            use_a = false;
          }
        }
        if (use_b) {
          length_b = Direction(&f208, end_b, f160);
          f208.w = float(one);
          if (!(length_b > zero)) {
            use_b = false;
          }
          if (Dot(LanesOf(f208), now.Lanes(face_normal)) > zero &&
              Dot(LanesOf(f208), LanesOf(normal)) < zero) {
            use_b = false;
          }
        }
        if (use_a && use_b && length_a == length_b) {
          // Both alike: the mean of the two.
          f80.x = float(Fadds(double(f208.x), double(f192.x)));
          f80.y = float(Fadds(double(f208.y), double(f192.y)));
          f80.z = float(Fadds(double(f208.z), double(f192.z)));
          f80.w = float(one);
          const double mx = Fadds(double(f160.x), double(f176.x));
          const double my = Fadds(double(f160.y), double(f176.y));
          const double mz = Fadds(double(f160.z), double(f176.z));
          f144.w = float(one);
          f144.x = float(Fmuls(mx, half));
          f144.y = float(Fmuls(my, half));
          f144.z = float(Fmuls(mz, half));
          depth = length_a;
          f80 = Normalize(f80);
          f80.w = float(one);
        } else if (use_a && !(use_b && !(length_a > length_b))) {
          depth = length_a;
          f144 = f176;
          f80 = f192;
        } else if (use_b) {
          depth = length_b;
          f144 = f160;
          f80 = f208;
        } else {
          continue;
        }
        point = &f144;
        push = &f80;
      }
    } else {
      // The edge beside the wall: the wall's ends inside the box's side
      // faces, pushed out along the edge's move.
      bool use_a = true, use_b = true;
      if (co::BoxFaceCount() != 0 &&
          (!EndsInsideSides(current, now, wq, &use_a, &use_b) || !use_a || !use_b)) {
        continue;
      }
      f128.w = float(one);
      f112.w = float(one);
      f96.w = float(one);
      const uint32_t face_normal = co::BoxFace(current, EdgeFace(e)) + 16;
      if (!(Dot(LanesOf(normal), now.Lanes(face_normal)) < zero)) {
        continue;
      }
      f80.x = float(Fadds(move_tx, move_sx));
      f80.z = float(Fadds(move_tz, move_sz));
      f80.y = float(zero);
      f80.w = float(one);
      if (Dot(LanesOf(f80), LanesOf(f80)) == zero) {
        continue;
      }
      f80 = Normalize(f80);
      f80.w = float(one);
      if (!(Dot(LanesOf(f80), LanesOf(normal)) > zero)) {
        f80 = normal;
      }
      const double px = Fmuls(double(f80.x), outward);
      const double py = Fmuls(double(f80.y), outward);
      const double pz = Fmuls(double(f80.z), outward);
      // End A pushed back (+128), end B (+112), each tested against the
      // box's edge in x and z.
      const double ax = double(end_a.x);
      f112.x = float(px);
      f112.y = float(py);
      f112.z = float(pz);
      f112.w = float(one);
      f128.w = float(one);
      f128.x = float(Fsubs(ax, px));
      f128.y = float(Fsubs(double(end_a.y), py));
      f128.z = float(Fsubs(double(end_a.z), pz));
      const uint32_t crossed_a = SegmentsIntersect2D(sx, sz, tx, tz, end_a.x, end_a.z, f128.x,
                                                     f128.z, &f128.x, &f128.z);
      f128.y = end_a.y;
      f112.x = float(Fsubs(double(end_b.x), double(f112.x)));
      f112.y = float(Fsubs(double(end_b.y), double(f112.y)));
      f112.w = float(one);
      f112.z = float(Fsubs(double(end_b.z), double(f112.z)));
      const uint32_t crossed_b = SegmentsIntersect2D(sx, sz, tx, tz, end_b.x, end_b.z, f112.x,
                                                     f112.z, &f112.x, &f112.z);
      const double by = double(end_b.y);
      f112.y = float(by);
      if (crossed_a == 0) {
        if (crossed_b == 0) {
          continue;
        }
        f96.y = float(Fsubs(double(end_b.y), by));
        f96.x = float(Fsubs(double(end_b.x), double(f112.x)));
        f96.z = float(Fsubs(double(end_b.z), double(f112.z)));
        f96.w = float(one);
        depth = Dot(LanesOf(f96), LanesOf(f80));
        f144 = f112;
      } else {
        f96.w = float(one);
        f96.x = float(Fsubs(double(end_a.x), double(f128.x)));
        f96.y = float(Fsubs(double(end_a.y), double(f128.y)));
        f96.z = float(Fsubs(double(end_a.z), double(f128.z)));
        if (crossed_b == 0) {
          depth = Dot(LanesOf(f96), LanesOf(f80));
          f144 = f128;
        } else {
          // Both: the deeper.
          const simde__m128 to_a = LanesOf(f96);
          f96.y = float(Fsubs(double(end_b.y), by));
          const float dot_a = FlushDot(to_a, LanesOf(f80));
          f96.x = float(Fsubs(double(end_b.x), double(f112.x)));
          f96.z = float(Fsubs(double(end_b.z), double(f112.z)));
          f96.w = float(one);
          const double dot_b = Dot(LanesOf(f96), LanesOf(f80));
          const double a = double(dot_a);  // +544
          if (a < dot_b) {
            f144 = f112;
            depth = dot_b;
          } else {
            f144 = f128;
            depth = a;
          }
        }
      }
      point = &f144;
      push = &f80;
    }
    if (!(depth > zero)) {
      continue;
    }
    // The hit: the point at the edge's mean height.
    wq.hit_point = point ? *point : VecAt(point_corner);
    wq.hit_point.y = float(Fmuls(Fadds(now.Single(to_t + 4), now.Single(to_s + 4)), half));
    wq.hit_normal = normal;
    wq.hit_push = *push;
    const uint32_t tested = wq.walls_tested;
    wq.hit_depth = float(depth);
    wq.hit_depth_again = float(depth);
    wq.hit_wall = tested;
    WallQueryAddHit(wq, kWallHit);
    *hit = 1;
  }
  return true;
}

// The original's frame (256 bytes): +84 to +88 the section and the wall's
// vertices, +80 and +82 the box's halfwords for IgnoresWall, and its caller's
// +36 the cell, all as values here; its dot products' slots aren't read
// again.
bool WallQueryTestCell(HostWallQuery& wq, uint32_t mesh, uint32_t cell) {
  ITC_NATIVE_RUNNING("sub_820FDC18 WallQuery::TestCell");
  if (!Boxes(wq.record)) {
    return false;
  }
  const uint32_t table = schema::TrackMesh(mesh).file().sections();
  const uint32_t section_number = uint16_t(cell >> 16);
  const int32_t slice = int16_t(uint16_t(cell));
  const uint32_t section =
      guest::LoadU32(uint32_t(int32_t(int16_t(section_number))) * 4 + table);
  // The mesh's block (the section, its slice, walls and vertices) translated
  // once.
  const plain::Region block(section);
  const plain::View sec(block, section, schema::TrackMeshSection::kSize);
  const plain::View slice_at(block, uint32_t(slice) * 28 + sec.U32(72) + section, 8);
  const uint32_t vertices = sec.U32(64) + section;
  const uint32_t first = slice_at.U16(6);
  uint32_t walls = slice_at.U16(4);
  uint32_t wall = (first << 3) + sec.U32(80) + section;
  if (walls == 0) {
    return true;
  }
  const double minus_one = double(G::minus_one());
  const double one = Lfs(kOne);
  const double zero = Lfs(kZero);
  for (; walls != 0; walls--, wall += 8) {
    const plain::View w(block, wall, 6);
    const uint32_t tested = wq.walls_tested;
    const uint32_t listed = tested > kWallLimit ? kWallLimit : tested;
    const uint32_t a = w.U16(0), b = w.U16(2);
    // A wall with a kind the race skips.
    if (w.U16(4) != 0) {
      const uint32_t shape = schema::WallQueryShapeRecord(wq.record).template_shape();
      const uint16_t half_114 = uint16_t(va::ObjectHalf114(shape));
      const uint16_t half_112 = uint16_t(va::ObjectHalf112(shape));
      if (WallQueryIgnoresWallValues(w.U16(4), half_112, half_114) != 0) {
        continue;
      }
    }
    // One already tested (another cell's), else listed.
    bool seen = false;
    for (uint32_t i = 0; i < listed && int32_t(listed) > 0; i++) {
      if (wq.walls[3 * i] == section_number && wq.walls[3 * i + 1] == a &&
          wq.walls[3 * i + 2] == b) {
        seen = true;
        break;
      }
    }
    if (seen) {
      continue;
    }
    if (wq.walls_tested < kWallLimit) {
      uint16_t* entry = &wq.walls[3 * wq.walls_tested];
      entry[0] = uint16_t(section_number);
      entry[1] = uint16_t(a);
      entry[2] = uint16_t(b);
      wq.walls_tested = wq.walls_tested + 1;
    }
    // The wall: its ends, direction, normal and spans (the wall's vertex
    // read again for each word as the original does).
    {
      auto end = [&](uint32_t vertex, uint32_t i) {
        const plain::View from(block, w.U16(vertex) * 12 + vertices, 12);
        return float(double(from.F(i)));
      };
      wq.wall_a.x = end(0, 0);
      wq.wall_a.y = end(0, 4);
      wq.wall_a.z = end(0, 8);
      wq.wall_b.x = end(2, 0);
      wq.wall_b.y = end(2, 4);
      wq.wall_b.z = end(2, 8);
    }
    if (Direction(&wq.direction, wq.wall_a, wq.wall_b) == zero) {
      continue;
    }
    wq.direction.w = float(one);
    wq.negated.x = float(Fmuls(double(wq.direction.x), minus_one));
    wq.negated.y = float(Fmuls(double(wq.direction.y), minus_one));
    wq.negated.z = float(Fmuls(double(wq.direction.z), minus_one));
    wq.normal = CrossVector(wq.direction, G::up_too_address());
    wq.normal.w = float(one);
    wq.span_a = float(Dot(LanesOf(wq.direction), LanesOf(wq.wall_a)));
    wq.span_b = float(Dot(LanesOf(wq.direction), LanesOf(wq.wall_b)));
    wq.normal_distance = float(Dot(LanesOf(wq.normal), LanesOf(wq.wall_b)));
    uint32_t hit = 0;
    WallQueryCornersThroughWall(wq, &hit);
    if (hit == 0) {
      WallQueryEdgesAcrossWall(wq, &hit);
    }
  }
  return true;
}

bool TrackCollisionQueryWalls(HostWallQuery& wq, uint32_t mesh) {
  ITC_NATIVE_RUNNING("sub_820FDF38 TrackCollision::QueryWalls");
  if (!Boxes(wq.record)) {
    return false;
  }
  wq.walls_tested = 0;
  uint32_t count = 0;
  WallQueryGatherCells(wq, mesh, &count);
  for (int32_t i = 0; i < int32_t(wq.cell_count); i++) {
    WallQueryTestCell(wq, mesh, wq.cells[i]);
  }
  return true;
}

bool TrackCollisionWallHits(uint32_t hits, uint32_t record, uint32_t frame,
                            uint32_t* count) {
  ITC_NATIVE_RUNNING("sub_820FF1B0 TrackCollision::WallHits");
  (void)frame;
  if (!Boxes(record)) {
    return false;
  }
  // The original's query on its frame (+80): the words it sets first, its
  // vectors' w (+108, +124 0.0; +140, +156, +172, +1500, +1516, +1532 1.0).
  HostWallQuery wq{};
  const double zero = Lfs(kZero);
  wq.wall_a.w = float(zero);
  wq.wall_b.w = float(zero);
  const double one = Lfs(kOne);
  wq.hit_point.w = float(one);
  wq.hit_normal.w = float(one);
  wq.hit_push.w = float(one);
  wq.direction.w = float(one);
  wq.negated.w = float(one);
  wq.normal.w = float(one);
  co::CollisionShapeUpdateBounds(record);
  wq.hits = hits;
  wq.record = record;
  const double two = double(G::two());
  Stfs(hits + 64, two);
  wq.time = float(two);
  wq.hit_count = 0;
  TrackCollisionQueryWalls(wq, kMesh);
  *count = wq.hit_count;
  return true;
}

// --- On a guest query (the direct entries the lifted originals call on
// their fallback paths): the query copied into a HostWallQuery and back,
// after the same checks. The originals' own frame slots aren't written. ---

bool WallQueryCornersThroughWall(uint32_t query, uint32_t frame, uint32_t* hit) {
  (void)frame;
  if (!Boxes(Query(query).record().address)) {
    return false;
  }
  HostWallQuery wq;
  LoadWallQuery(query, &wq);
  const bool done = WallQueryCornersThroughWall(wq, hit);
  StoreWallQuery(wq, query);
  return done;
}

bool WallQueryEdgesAcrossWall(uint32_t query, uint32_t frame, uint32_t* hit) {
  (void)frame;
  if (!Boxes(Query(query).record().address)) {
    return false;
  }
  HostWallQuery wq;
  LoadWallQuery(query, &wq);
  const bool done = WallQueryEdgesAcrossWall(wq, hit);
  StoreWallQuery(wq, query);
  return done;
}

// The cell is still kept at `frame` + 292 (its caller's frame) as the
// original does.
bool WallQueryTestCell(uint32_t query, uint32_t mesh, uint32_t cell,
                       uint32_t frame) {
  if (!Boxes(Query(query).record().address)) {
    return false;
  }
  guest::StoreU32(frame + 292, cell);
  HostWallQuery wq;
  LoadWallQuery(query, &wq);
  const bool done = WallQueryTestCell(wq, mesh, cell);
  StoreWallQuery(wq, query);
  return done;
}

bool TrackCollisionQueryWalls(uint32_t query, uint32_t mesh, uint32_t frame) {
  (void)frame;
  if (!Boxes(Query(query).record().address)) {
    return false;
  }
  HostWallQuery wq;
  LoadWallQuery(query, &wq);
  const bool done = TrackCollisionQueryWalls(wq, mesh);
  StoreWallQuery(wq, query);
  return done;
}

}  // namespace track_collision
