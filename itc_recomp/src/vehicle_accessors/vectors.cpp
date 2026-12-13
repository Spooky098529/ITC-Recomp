#include "vehicle_accessors/vectors.h"
#include "base/fmadds.h"

#include "guest.h"

#include "base/log.h"
#include "memory/host_copy.h"
#include "schema/vehicle_accessors.h"

#include "base/float_mode.h"
#include <simde/x86/sse4.1.h>

#include <algorithm>
#include <bit>
#include <cmath>

namespace vector_library {

namespace {

// The typed host object holding [address, address + size) in one element:
// its bytes there (`inside` the element's offset of address), or nullptr.
uint8_t* HostElement(uint32_t address, uint32_t size, uint32_t* inside,
                     const memory::Layout** layout) {
  // A blob's range past its end isn't one (as before: word by word).
  if (memory::BlobBytes(address, 1)) {
    return nullptr;
  }
  memory::HandleInfo info;
  if (!memory::DescribeHandle(address, &info) || !info.layout ||
      uint64_t(info.offset) + size > info.size) {
    return nullptr;
  }
  const uint32_t in = info.offset < info.element ? info.offset : info.offset % info.element;
  if (uint64_t(in) + size > info.element) {
    return nullptr;  // across two array elements
  }
  *inside = in;
  *layout = info.layout;
  return static_cast<uint8_t*>(info.object) + info.offset;
}

// The layout's fields overlapping [inside, inside + size): the first, and
// how many. The fields are sorted by offset and at most 8 bytes wide (the
// schema's scalars; models/object_words.h's ClassWords relies on it too), so
// none starting before inside - 8 reaches inside.
const memory::LayoutField* Overlapping(const memory::Layout& layout, uint32_t inside,
                                       uint32_t size, uint32_t* count) {
  const uint32_t end = inside + size;
  const uint32_t from = inside >= 8 ? inside - 8 : 0;
  const memory::LayoutField* f = std::lower_bound(
      layout.fields, layout.fields + layout.count, from,
      [](const memory::LayoutField& a, uint32_t o) { return a.offset < o; });
  const memory::LayoutField* last = layout.fields + layout.count;
  const memory::LayoutField* first = nullptr;
  uint32_t n = 0;
  for (; f != last && f->offset < end; f++) {
    if (f->offset + f->width > inside) {
      if (!first) {
        first = f;
      }
      n++;
    }
  }
  *count = n;
  return first;
}

}  // namespace

namespace {

// HostObjectBytes' answer for a range of a layout's element: by the fields
// alone (the layouts are constants, schema's), so it's kept per (layout,
// offset, size) instead of searching the fields on every call (a binary
// search over up to ~1,100 fields, most of HostObjectBytes' time on the
// compat build). Per thread: no locks, nothing shared.
enum class RangeKind : uint8_t { kGuestOrder, kHostOrder, kNone };
struct RangeKindEntry {
  const memory::Layout* layout = nullptr;
  uint32_t inside = 0;
  uint32_t size = 0;
  RangeKind kind = RangeKind::kNone;
};
// 1,024 entries (24 KB a thread): with 64, neighboring fields of one
// layout (inside 4 apart) collided and were searched again (2026-12-06).
constexpr uint32_t kRangeKindBits = 10;
constexpr uint32_t kRangeKindEntries = 1u << kRangeKindBits;
thread_local RangeKindEntry t_range_kinds[kRangeKindEntries];

// The entry's slot: the layout's address, the offset and the size mixed by
// one multiply (Fibonacci hashing), its top bits taken.
inline uint32_t RangeKindSlot(const memory::Layout* layout, uint32_t inside, uint32_t size) {
  const uint64_t key = uint64_t(reinterpret_cast<uintptr_t>(layout)) ^
                       (uint64_t(inside) << 40) ^ (uint64_t(size) << 26);
  return uint32_t((key * 0x9E3779B97F4A7C15ull) >> (64 - kRangeKindBits));
}

RangeKind RangeKindOf(const memory::Layout& layout, uint32_t inside, uint32_t size) {
  uint32_t count = 0;
  const memory::LayoutField* f = Overlapping(layout, inside, size, &count);
  if (count == 0) {
    return RangeKind::kGuestOrder;  // no field: the guest's order
  }
  // Every word a lone 4-byte field: the fields overlapping the range are
  // exactly one per word, each at its word (sorted, so in order).
  if (size % 4 != 0 || count != size / 4) {
    return RangeKind::kNone;
  }
  for (uint32_t k = 0; k < count; k++, f++) {
    if (f->offset != inside + 4 * k || f->width != 4) {
      return RangeKind::kNone;
    }
  }
  return RangeKind::kHostOrder;
}

}  // namespace

uint8_t* HostObjectBytes(uint32_t address, uint32_t size, bool* host_order) {
  uint32_t inside = 0;
  const memory::Layout* layout = nullptr;
  uint8_t* p = HostElement(address, size, &inside, &layout);
  if (!p) {
    return nullptr;
  }
  RangeKindEntry& e = t_range_kinds[RangeKindSlot(layout, inside, size)];
  if (e.layout != layout || e.inside != inside || e.size != size) [[unlikely]] {
    e = {layout, inside, size, RangeKindOf(*layout, inside, size)};
  }
  if (e.kind == RangeKind::kNone) {
    return nullptr;
  }
  *host_order = e.kind == RangeKind::kHostOrder;
  return p;
}

// A word of a typed host object (HostWord before 2026-12-06, the fields
// searched on every call): HostObjectBytes over 4 bytes gives the same
// answer (no field: the guest's order; one 4-byte field at the word: the
// host's; else nullptr), from its kept answers.
uint32_t LoadHandleWord(uint32_t address) {
  bool host_order = false;
  if (const uint8_t* p = HostObjectBytes(address, 4, &host_order)) {
    uint32_t v;
    std::memcpy(&v, p, 4);
    return host_order ? v : __builtin_bswap32(v);
  }
  return guest::LoadU32(address);
}

void StoreHandleWord(uint32_t address, uint32_t value) {
  bool host_order = false;
  if (uint8_t* p = HostObjectBytes(address, 4, &host_order)) {
    if (host_order) {
      std::memcpy(p, &value, 4);
    } else {
      guest::StoreU32At(p, value);
    }
    return;
  }
  guest::StoreU32(address, value);
}

namespace {

using Fpscr = ::base::FloatMode;

// The image's .rdata 1.0 (0x82000A30) and 0.0 (0x82000A34) as constants with
// the same bits (the host-order plan's last pass): .rdata, which nothing
// writes, so no load from the image.
struct G {
  static constexpr uint32_t one_bits() { return 0x3F800000u; }
  static constexpr uint32_t zero_bits() { return 0x00000000u; }
  static constexpr float one() { return std::bit_cast<float>(one_bits()); }
  static constexpr float zero() { return std::bit_cast<float>(zero_bits()); }
};

// The views' names (schema::VectorLibVector's and VectorLibMatrix's) over
// GuestWords (V, M: each vector or matrix found once) or HostWords (HV, HM:
// a host Vector or Mat4). The steps below are templates over them, shared
// by the address versions and the host ones.
#define ITC_VL_WORD(name, at)                                          \
  float name() const { return F(at); }                                 \
  void set_##name(float v) const { SetF(at, v); }                      \
  uint32_t name##_bits() const { return U(at); }                       \
  void set_##name##_bits(uint32_t v) const { SetU(at, v); }
#define ITC_VL_VECTOR_WORDS \
  ITC_VL_WORD(x, 0)         \
  ITC_VL_WORD(y, 4)         \
  ITC_VL_WORD(z, 8)         \
  ITC_VL_WORD(w, 12)
#define ITC_VL_MATRIX_WORDS \
  ITC_VL_WORD(m00, 0)       \
  ITC_VL_WORD(m01, 4)       \
  ITC_VL_WORD(m02, 8)       \
  ITC_VL_WORD(m10, 16)      \
  ITC_VL_WORD(m11, 20)      \
  ITC_VL_WORD(m12, 24)      \
  ITC_VL_WORD(m20, 32)      \
  ITC_VL_WORD(m21, 36)      \
  ITC_VL_WORD(m22, 40)      \
  ITC_VL_WORD(m30, 48)      \
  ITC_VL_WORD(m31, 52)      \
  ITC_VL_WORD(m32, 56)      \
  ITC_VL_WORD(m33, 60)
struct V : GuestWords {
  [[gnu::always_inline]] explicit V(uint32_t address) : GuestWords(address, 16) {}
  ITC_VL_VECTOR_WORDS
};
struct M : GuestWords {
  [[gnu::always_inline]] explicit M(uint32_t address) : GuestWords(address, 64) {}
  ITC_VL_MATRIX_WORDS
};
struct HV : HostWords {
  explicit HV(const Vector& v) : HostWords(&v) {}
  ITC_VL_VECTOR_WORDS
};
struct HM : HostWords {
  explicit HM(const Mat4& m) : HostWords(&m) {}
  ITC_VL_MATRIX_WORDS
};
#undef ITC_VL_MATRIX_WORDS
#undef ITC_VL_VECTOR_WORDS
#undef ITC_VL_WORD

// The "native running" lines of the functions with a host overload: one
// function each (one static), called by both versions, so each line is
// logged once, by whichever runs first.
#define ITC_VL_RUNNING(fn, name) \
  void fn() { ITC_NATIVE_RUNNING(name); }
ITC_VL_RUNNING(RunMatrixSetTranslation, "sub_82293818 Matrix::SetTranslation")
ITC_VL_RUNNING(RunMatrixRotate, "sub_82293880 Matrix::Rotate")
ITC_VL_RUNNING(RunMatrixTransformPoint, "sub_822938F0 Matrix::TransformPoint")
ITC_VL_RUNNING(RunVec3Add, "sub_82294028 Vec3::Add")
ITC_VL_RUNNING(RunVec4ScaleTo, "sub_822940A8 Vec4::ScaleTo")
ITC_VL_RUNNING(RunVec3CrossW1, "sub_82294108 Vec3::CrossW1")
ITC_VL_RUNNING(RunVec3Normalize, "sub_822941B0 Vec3::Normalize")
ITC_VL_RUNNING(RunVec3Direction, "sub_82294200 Vec3::Direction")
ITC_VL_RUNNING(RunVec3NormalizeSelf, "sub_82294298 Vec3::NormalizeSelf")
ITC_VL_RUNNING(RunVec3Sum, "sub_822942A0 Vec3::Sum")
ITC_VL_RUNNING(RunVec3AddTo, "sub_82294320 Vec3::AddTo")
ITC_VL_RUNNING(RunVec4ScaleBy, "sub_82294340 Vec4::ScaleBy")
ITC_VL_RUNNING(RunVec4DivideBy, "sub_82294348 Vec4::DivideBy")
ITC_VL_RUNNING(RunVec3SubCopy, "sub_82294360 Vec3::SubCopy")
ITC_VL_RUNNING(RunVec3AddCopy, "sub_822943C8 Vec3::AddCopy")
ITC_VL_RUNNING(RunVec4Scaled, "sub_82294430 Vec4::Scaled")
ITC_VL_RUNNING(RunVec4ScaledFrom, "sub_82294470 Vec4::ScaledFrom")
ITC_VL_RUNNING(RunVec3ScaledCopy, "sub_822944B0 Vec3::ScaledCopy")
ITC_VL_RUNNING(RunVec3Cross, "sub_82294518 Vec3::Cross")
ITC_VL_RUNNING(RunVec3Lerp, "sub_82294568 Vec3::Lerp")
#undef ITC_VL_RUNNING

// lfs then stfs of one word copies its bits (the translated code's float to
// double and back folds away, signaling NaNs included): the *_bits fields.

double Fmuls(double a, double b) {
  return double(float(a * b));
}
double Fadds(double a, double b) {
  return double(float(a + b));
}
double Fsubs(double a, double b) {
  return double(float(a - b));
}
double Fdivs(double a, double b) {
  return double(float(a / b));
}
double Fmadds(double a, double b, double c) {
  return double(float(base::Fma(a, b, c)));
}
double Fmsubs(double a, double b, double c) {
  return double(float(base::Fma(a, b, -c)));
}
double Fsqrts(double a) {
  return double(float(SqrtExact(a)));
}

// Whether two 16-byte vectors at `a` and `b` are the same or apart (no
// word of one inside the other): reading one whole before writing the
// other then gives what the original's interleaved loads and stores give.
bool SameOrApart(uint32_t a, uint32_t b) {
  return a == b || (a - b >= 16 && b - a >= 16);
}

// The same for two vectors' bytes found in one piece each (GuestWords'
// bytes()): by where they are on the host, so two guest addresses of the
// same bytes (the physical memory's windows) count as the same place.
bool SameOrApartBytes(const uint8_t* a, const uint8_t* b) {
  const uintptr_t x = reinterpret_cast<uintptr_t>(a), y = reinterpret_cast<uintptr_t>(b);
  return x == y || (x - y >= 16 && y - x >= 16);
}

// Matrix::SetTranslation's steps.
template <typename MV, typename VV>
void SetTranslationSteps(const MV& m, const VV& v) {
  const uint32_t x = v.x_bits();
  const uint32_t y = v.y_bits();
  const uint32_t z = v.z_bits();
  const uint32_t one = G::one_bits();
  m.set_m30_bits(x);
  m.set_m31_bits(y);
  m.set_m32_bits(z);
  m.set_m33_bits(one);
}

// Vec3::Add's and Vec3::Sub's steps (the same loads and stores; `subtract`
// picks fsubs); `b(i)` loads b's component i (x, y, z), at the original's
// point.
template <typename VO, typename VA, typename LoadB>
void AddOrSubSteps(const VO& vo, const VA& va, LoadB b, bool subtract) {
  auto op = [subtract](double x, double y) { return subtract ? Fsubs(x, y) : Fadds(x, y); };
  {
    const double bx = b(0);
    const double ax = double(va.x());
    vo.set_x(float(op(ax, bx)));
  }
  {
    const double by = b(1);
    const double ay = double(va.y());
    vo.set_y(float(op(ay, by)));
  }
  const double az = double(va.z());
  const double bz = b(2);
  const uint32_t one = G::one_bits();
  const double z = op(az, bz);
  vo.set_w_bits(one);
  vo.set_z(float(z));
}

// `b(i)` for AddOrSubSteps from a view of b: its component i read at the
// step's point.
template <typename VB>
auto ComponentsOf(const VB& vb) {
  return [vb](uint32_t i) { return double(i == 0 ? vb.x() : i == 1 ? vb.y() : vb.z()); };
}

void AddOrSub(uint32_t out, uint32_t a, uint32_t b, bool subtract) {
  const V vb(b);
  const V va(a);
  const V vo(out);
  // All three in one piece each, out the same as or apart from each input:
  // a's and b's x, y, z read before out's stores read what they would read
  // between them (no store reaches a word read later). The library's 1.0 is
  // still read after x's and y's stores, where the steps read it.
  if (vo.plain() && va.plain() && vb.plain() && SameOrApartBytes(vo.bytes(), va.bytes()) &&
      SameOrApartBytes(vo.bytes(), vb.bytes())) [[likely]] {
    auto op = [subtract](double x, double y) { return subtract ? Fsubs(x, y) : Fadds(x, y); };
    const float ax = va.x(), ay = va.y(), az = va.z();
    const float bx = vb.x(), by = vb.y(), bz = vb.z();
    vo.set_x(float(op(double(ax), double(bx))));
    vo.set_y(float(op(double(ay), double(by))));
    const uint32_t one = G::one_bits();
    const double z = op(double(az), double(bz));
    vo.set_w_bits(one);
    vo.set_z(float(z));
    return;
  }
  AddOrSubSteps(vo, va, ComponentsOf(vb), subtract);
}

// The x, y, z of a - b or a + b with all loads first (the copies through a
// temporary), stored with w 1.0.
template <typename VO, typename VA, typename VB>
void AddOrSubCopySteps(const VO& vo, const VA& va, const VB& vb, bool subtract) {
  auto op = [subtract](double x, double y) { return subtract ? Fsubs(x, y) : Fadds(x, y); };
  const double bx = double(vb.x());
  const double ax = double(va.x());
  const double x = op(ax, bx);
  const double by = double(vb.y());
  const double ay = double(va.y());
  const double y = op(ay, by);
  const double az = double(va.z());
  const double bz = double(vb.z());
  const double z = op(az, bz);
  vo.set_x(float(x));
  vo.set_y(float(y));
  vo.set_z(float(z));
  vo.set_w_bits(G::one_bits());
}

void AddOrSubCopy(uint32_t out, uint32_t a, uint32_t b, bool subtract) {
  const V va(a);
  const V vb(b);
  const V vo(out);
  AddOrSubCopySteps(vo, va, vb, subtract);
}

// Matrix::Rotate's and Matrix::TransformPoint's steps (`translate` adds the
// fourth row).
// Locals are named by the matrix's fields (m<row><column>, rows of 16 bytes).
template <typename VO, typename MV, typename VV>
void TransformSteps(const VO& vo, const MV& mat, const VV& vv, bool translate) {
  const double vz = double(vv.z());
  const double m20 = double(mat.m20());
  const double vy = double(vv.y());
  const double m11 = double(mat.m11());
  const double m12 = double(mat.m12());
  vo.set_w_bits(G::zero_bits());
  const double t11 = Fmuls(m20, vz);
  const double t10 = Fmuls(m11, vy);
  const double m10 = double(mat.m10());
  const double t9 = Fmuls(m12, vy);
  const double vx = double(vv.x());
  const double m01 = double(mat.m01());
  const double m02 = double(mat.m02());
  const double m00 = double(mat.m00());
  const double m21 = double(mat.m21());
  const double m22 = double(mat.m22());
  double m30 = 0, m31 = 0, m32 = 0;
  if (translate) {
    m30 = double(mat.m30());
    m31 = double(mat.m31());
    m32 = double(mat.m32());
  }
  const double x0 = Fmadds(m10, vy, t11);
  const double y0 = Fmadds(m01, vx, t10);
  const double z0 = Fmadds(m02, vx, t9);
  const double x = Fmadds(vx, m00, x0);
  const double y = Fmadds(m21, vz, y0);
  const double z = Fmadds(m22, vz, z0);
  if (translate) {
    vo.set_x(float(Fadds(x, m30)));
    vo.set_y(float(Fadds(y, m31)));
    vo.set_z(float(Fadds(z, m32)));
  } else {
    vo.set_x(float(x));
    vo.set_y(float(y));
    vo.set_z(float(z));
  }
}

void Transform(uint32_t out, uint32_t m, uint32_t v, bool translate) {
  const M mat(m);
  const V vv(v);
  const V vo(out);
  TransformSteps(vo, mat, vv, translate);
}

// Vec4::ScaleTo's steps: each word read, then out's written, in turn.
template <typename VO, typename VV>
void ScaleToSteps(const VO& vo, const VV& vv, double s) {
  vo.set_x(float(Fmuls(double(vv.x()), s)));
  vo.set_y(float(Fmuls(double(vv.y()), s)));
  vo.set_z(float(Fmuls(double(vv.z()), s)));
  vo.set_w(float(Fmuls(double(vv.w()), s)));
}

// Vec4::Copy's steps: the words in order (x, y, z, w), each read before
// it's written.
template <typename VO, typename VV>
void CopySteps(const VO& vo, const VV& vv) {
  for (uint32_t i = 0; i < 16; i += 4) {
    vo.SetU(i, vv.U(i));
  }
}

// Vec3::CrossW1's steps.
template <typename VO, typename VA, typename VB>
void CrossW1Steps(const VO& vo, const VA& va, const VB& vb) {
  {
    const double by = double(vb.y());
    const double az = double(va.z());
    const double t = Fmuls(az, by);
    const double bz = double(vb.z());
    const double ay = double(va.y());
    vo.set_x(float(Fmsubs(bz, ay, t)));
  }
  {
    const double ax = double(va.x());
    const double bz = double(vb.z());
    const double t = Fmuls(bz, ax);
    const double bx = double(vb.x());
    const double az = double(va.z());
    vo.set_y(float(Fmsubs(az, bx, t)));
  }
  const double ay = double(va.y());
  const double bx = double(vb.x());
  const double t = Fmuls(bx, ay);
  const double by = double(vb.y());
  const double ax = double(va.x());
  vo.set_w_bits(G::one_bits());
  vo.set_z(float(Fmsubs(ax, by, t)));
}

// Vec3::Dot's work on two vectors as the translated code holds them (word 0
// in the top lane): dpps with flush-to-zero on.
inline float DotLanes(simde__m128 va, simde__m128 vb) {
  const uint32_t csr = Fpscr::getcsr();
  Fpscr::setcsr(csr | uint32_t(Fpscr::FlushMask));
  // The barriers keep dpps between the two control word writes (the
  // compiler doesn't know they change it: ThinLTO had moved the dot product
  // after the second, so tiny vectors' denormal products weren't flushed).
  PinInMode(va, vb);
  simde__m128 dot = simde_mm_dp_ps(va, vb, 0xEF);
  PinInMode(dot);
  Fpscr::setcsr(csr);
  return simde_mm_cvtss_f32(dot);
}

// A host Vector as the translated code holds it (word 0 in the top lane).
inline simde__m128 LanesOf(const Vector& v) {
  return simde_mm_set_ps(v.x, v.y, v.z, v.w);
}

// Vec3::Normalize's steps; the length.
template <typename VO, typename VV>
float NormalizeSteps(const VO& vo, const VV& vv) {
  const double y = double(vv.y());
  const double y2 = Fmuls(y, y);
  const double x = double(vv.x());
  const double z = double(vv.z());
  const uint32_t one_word = G::one_bits();
  const double one = double(std::bit_cast<float>(one_word));
  const double squared = Fmadds(z, z, Fmadds(x, x, y2));
  const double length = Fsqrts(squared);
  const double inverse = Fdivs(one, length);
  vo.set_x(float(Fmuls(inverse, x)));
  vo.set_y(float(Fmuls(inverse, double(vv.y()))));
  const double scaled_z = Fmuls(inverse, double(vv.z()));
  vo.set_w_bits(one_word);
  vo.set_z(float(scaled_z));
  return float(length);
}

// Vec3::Direction's steps; the length.
template <typename VO, typename VA, typename VB>
float DirectionSteps(const VO& vo, const VA& va, const VB& vb) {
  const double bx = double(vb.x());
  const double ax = double(va.x());
  vo.set_x(float(Fsubs(ax, bx)));
  const double ay = double(va.y());
  const double by = double(vb.y());
  const double y = Fsubs(ay, by);
  vo.set_y(float(y));
  const double bz = double(vb.z());
  const double az = double(va.z());
  const double z = Fsubs(az, bz);
  const double x = double(vo.x());
  const uint32_t one_word = G::one_bits();
  vo.set_w_bits(one_word);
  vo.set_z(float(z));
  const double squared = Fmadds(z, z, Fmadds(x, x, Fmuls(y, y)));
  const double length = Fsqrts(squared);
  const double inverse = Fdivs(double(std::bit_cast<float>(one_word)), length);
  vo.set_x(float(Fmuls(inverse, x)));
  vo.set_y(float(Fmuls(inverse, y)));
  vo.set_z(float(Fmuls(inverse, z)));
  return float(length);
}

// sub_822944B0's steps: v x s through a temporary, w 1.0.
template <typename VO, typename VV>
void ScaledCopySteps(const VO& vo, const VV& vv, double s) {
  const double x = Fmuls(double(vv.x()), s);
  const double y = Fmuls(double(vv.y()), s);
  const double z = Fmuls(double(vv.z()), s);
  vo.set_x(float(x));
  vo.set_y(float(y));
  vo.set_z(float(z));
  vo.set_w_bits(G::one_bits());
}

// Vec3::Cross's steps.
template <typename VO, typename VA, typename VB>
void CrossSteps(const VO& vo, const VA& va, const VB& vb) {
  const double az = double(va.z());
  const double by = double(vb.y());
  const double bz = double(vb.z());
  const double t7 = Fmuls(by, az);
  const double ax = double(va.x());
  const double ay = double(va.y());
  const double t6 = Fmuls(ax, bz);
  const double bx = double(vb.x());
  const double t5 = Fmuls(bx, ay);
  const uint32_t zero = G::zero_bits();
  vo.set_x(float(Fmsubs(bz, ay, t7)));
  vo.set_y(float(Fmsubs(bx, az, t6)));
  vo.set_z(float(Fmsubs(ax, by, t5)));
  vo.set_w_bits(zero);
}

// Vec3::Lerp's steps.
template <typename VO, typename VA, typename VB>
void LerpSteps(const VO& vo, const VA& va, const VB& vb, double t) {
  // (a - b) x t, in a temporary (the original's two on its stack).
  const double bx = double(vb.x());
  const double ax = double(va.x());
  const double dx = Fmuls(Fsubs(ax, bx), t);
  const double by = double(vb.y());
  const double ay = double(va.y());
  const double dy = Fmuls(Fsubs(ay, by), t);
  const double az = double(va.z());
  const double bz = double(vb.z());
  const double dz = Fmuls(Fsubs(az, bz), t);
  // Then out = a - that (Vec3::Sub's steps, a read again after each store).
  vo.set_w_bits(G::zero_bits());
  vo.set_x(float(Fsubs(double(va.x()), dx)));
  vo.set_y(float(Fsubs(double(va.y()), dy)));
  const double z = Fsubs(double(va.z()), dz);
  vo.set_w_bits(G::one_bits());
  vo.set_z(float(z));
}

// A guest vector as the translated code holds it (word 0 in the top lane).
// A vector in a host object (the wheels' axes, the bodies' vectors) read
// with one lookup (guest::LoadWords): the same four words.
simde__m128 VectorAt(uint32_t address) {
  // Its memory found once (ObjectBytes): the same four words.
  bool host = false;
  if (const uint8_t* p = ObjectBytes(address, 16, &host)) [[likely]] {
    return simde_mm_castsi128_ps(simde_mm_set_epi32(
        int32_t(ReadWordAt(p, host)), int32_t(ReadWordAt(p + 4, host)),
        int32_t(ReadWordAt(p + 8, host)), int32_t(ReadWordAt(p + 12, host))));
  }
  if (memory::IsHandle(address)) [[unlikely]] {
    uint32_t w[4];
    guest::LoadWords(address, 4, w);
    return simde_mm_castsi128_ps(simde_mm_set_epi32(int32_t(w[0]), int32_t(w[1]),
                                                    int32_t(w[2]), int32_t(w[3])));
  }
  const schema::VectorLibVector v(address);
  return simde_mm_castsi128_ps(simde_mm_set_epi32(int32_t(v.x_bits()), int32_t(v.y_bits()),
                                                  int32_t(v.z_bits()), int32_t(v.w_bits())));
}

}  // namespace

float Sqrtf(double x) {
  ITC_NATIVE_RUNNING("sub_82293590 sqrtf");
  return float(Fsqrts(x));
}

void MatrixSetTranslation(uint32_t matrix, uint32_t vector) {
  RunMatrixSetTranslation();
  const V v(vector);
  const M m(matrix);
  SetTranslationSteps(m, v);
}

void MatrixRotate(uint32_t out, uint32_t matrix, uint32_t vector) {
  RunMatrixRotate();
  Transform(out, matrix, vector, false);
}

void MatrixTransformPoint(uint32_t out, uint32_t matrix, uint32_t vector) {
  RunMatrixTransformPoint();
  Transform(out, matrix, vector, true);
}

void Vec3Add(uint32_t out, uint32_t a, uint32_t b) {
  RunVec3Add();
  AddOrSub(out, a, b, false);
}

void Vec3Sub(uint32_t out, uint32_t a, uint32_t b) {
  RunningVec3Sub();
  AddOrSub(out, a, b, true);
}

void Vec4ScaleTo(uint32_t out, uint32_t v, double s) {
  RunVec4ScaleTo();
  const V vv(v);
  const V vo(out);
  // Both in one piece and out the same as or apart from v: v's four words
  // read before out's stores read what they would read between them.
  if (vo.plain() && vv.plain() && SameOrApartBytes(vo.bytes(), vv.bytes())) [[likely]] {
    const float x = vv.x(), y = vv.y(), z = vv.z(), w = vv.w();
    vo.set_x(float(Fmuls(double(x), s)));
    vo.set_y(float(Fmuls(double(y), s)));
    vo.set_z(float(Fmuls(double(z), s)));
    vo.set_w(float(Fmuls(double(w), s)));
    return;
  }
  ScaleToSteps(vo, vv, s);
}

void Vec4Copy(uint32_t out, uint32_t v) {
  RunningVec4Copy();
  // A vector in a host object read (or written) with one lookup
  // (guest::LoadWords, StoreWords): the same bits, when the two vectors are
  // the same or don't overlap (word by word otherwise, as the original).
  // Both found once (ObjectBytes): the words copied in place in the
  // original's order (x, y, z, w; each read before it's written), which
  // gives its result for overlapping vectors too.
  {
    bool from_host = false, to_host = false;
    const uint8_t* from = ObjectBytes(v, 16, &from_host);
    uint8_t* to = from ? ObjectBytes(out, 16, &to_host) : nullptr;
    if (to) [[likely]] {
      for (uint32_t i = 0; i < 16; i += 4) {
        WriteWordAt(to + i, ReadWordAt(from + i, from_host), to_host);
      }
      return;
    }
  }
  if ((memory::IsHandle(v) || memory::IsHandle(out)) && SameOrApart(out, v)) [[unlikely]] {
    uint32_t w[4];
    guest::LoadWords(v, 4, w);
    guest::StoreWords(out, 4, w);
    return;
  }
  const schema::VectorLibVector vv(v);
  const schema::VectorLibVector vo(out);
  vo.set_x_bits(vv.x_bits());
  vo.set_y_bits(vv.y_bits());
  vo.set_z_bits(vv.z_bits());
  vo.set_w_bits(vv.w_bits());
}

void Vec3CrossW1(uint32_t out, uint32_t a, uint32_t b) {
  RunVec3CrossW1();
  const V va(a);
  const V vb(b);
  const V vo(out);
  CrossW1Steps(vo, va, vb);
}

float Vec3Dot(uint32_t a, uint32_t b) {
  RunningVec3Dot();
  const simde__m128 va = VectorAt(a);
  // Vec3::Length's Dot(v, v): the same vector read once.
  const simde__m128 vb = b == a ? va : VectorAt(b);
  return DotLanes(va, vb);
}

float Vec3Normalize(uint32_t out, uint32_t v) {
  RunVec3Normalize();
  const V vv(v);
  const V vo(out);
  return NormalizeSteps(vo, vv);
}

float Vec3Direction(uint32_t out, uint32_t a, uint32_t b) {
  RunVec3Direction();
  const V va(a);
  const V vb(b);
  const V vo(out);
  return DirectionSteps(vo, va, vb);
}

float Vec3Length(uint32_t v) {
  RunningVec3Length();
  return Sqrtf(double(Vec3Dot(v, v)));
}

float Vec3NormalizeSelf(uint32_t v) {
  RunVec3NormalizeSelf();
  return Vec3Normalize(v, v);
}

void Vec3Sum(uint32_t out, uint32_t a, uint32_t b) {
  RunVec3Sum();
  V(out).set_w_bits(G::zero_bits());
  Vec3Add(out, a, b);
}

void Vec3Difference(uint32_t out, uint32_t a, uint32_t b) {
  RunningVec3Difference();
  V(out).set_w_bits(G::zero_bits());
  Vec3Sub(out, a, b);
}

void Vec3AddTo(uint32_t v, uint32_t b) {
  RunVec3AddTo();
  Vec3Add(v, v, b);
}

void Vec4ScaleBy(uint32_t v, double s) {
  RunVec4ScaleBy();
  Vec4ScaleTo(v, v, s);
}

float Vec4DivideBy(uint32_t v, double s) {
  RunVec4DivideBy();
  const double inverse = Fdivs(double(G::one()), s);
  Vec4ScaleTo(v, v, inverse);
  return float(inverse);
}

void Vec3SubCopy(uint32_t out, uint32_t a, uint32_t b) {
  RunVec3SubCopy();
  AddOrSubCopy(out, a, b, true);
}

void Vec3AddCopy(uint32_t out, uint32_t a, uint32_t b) {
  RunVec3AddCopy();
  AddOrSubCopy(out, a, b, false);
}

void Vec4Scaled(uint32_t out, uint32_t v, double s) {
  RunVec4Scaled();
  V(out).set_w_bits(G::zero_bits());
  Vec4ScaleTo(out, v, s);
}

void Vec4ScaledFrom(uint32_t out, uint32_t v, double s) {
  RunVec4ScaledFrom();
  V(out).set_w_bits(G::zero_bits());
  Vec4ScaleTo(out, v, s);
}

void Vec3ScaledCopy(uint32_t out, uint32_t v, double s) {
  RunVec3ScaledCopy();
  const V vv(v);
  const V vo(out);
  ScaledCopySteps(vo, vv, s);
}

void Vec3Cross(uint32_t out, uint32_t a, uint32_t b) {
  RunVec3Cross();
  const V va(a);
  const V vb(b);
  const V vo(out);
  CrossSteps(vo, va, vb);
}

void Vec3Lerp(uint32_t out, uint32_t a, uint32_t b, double t) {
  RunVec3Lerp();
  const V va(a);
  const V vb(b);
  const V vo(out);
  LerpSteps(vo, va, vb, t);
}

float Vec3DotOf(uint32_t a, uint32_t b) {
  RunningVec3DotOf();
  return Vec3Dot(a, b);
}

// --- Host-order overloads: the same steps on HostWords ---

void MatrixSetTranslation(Mat4& matrix, const Vector& vector) {
  RunMatrixSetTranslation();
  SetTranslationSteps(HM(matrix), HV(vector));
}

void MatrixRotate(Vector& out, const Mat4& matrix, const Vector& vector) {
  RunMatrixRotate();
  TransformSteps(HV(out), HM(matrix), HV(vector), false);
}

void MatrixTransformPoint(Vector& out, const Mat4& matrix, const Vector& vector) {
  RunMatrixTransformPoint();
  TransformSteps(HV(out), HM(matrix), HV(vector), true);
}

void Vec3Add(Vector& out, const Vector& a, const Vector& b) {
  RunVec3Add();
  AddOrSubSteps(HV(out), HV(a), ComponentsOf(HV(b)), false);
}

void Vec3Sub(Vector& out, const Vector& a, const Vector& b) {
  RunningVec3Sub();
  AddOrSubSteps(HV(out), HV(a), ComponentsOf(HV(b)), true);
}

void Vec4ScaleTo(Vector& out, const Vector& v, double s) {
  RunVec4ScaleTo();
  ScaleToSteps(HV(out), HV(v), s);
}

void Vec4Copy(Vector& out, const Vector& v) {
  RunningVec4Copy();
  CopySteps(HV(out), HV(v));
}

void Vec3CrossW1(Vector& out, const Vector& a, const Vector& b) {
  RunVec3CrossW1();
  CrossW1Steps(HV(out), HV(a), HV(b));
}

float Vec3Dot(const Vector& a, const Vector& b) {
  RunningVec3Dot();
  return DotLanes(LanesOf(a), LanesOf(b));
}

float Vec3Normalize(Vector& out, const Vector& v) {
  RunVec3Normalize();
  return NormalizeSteps(HV(out), HV(v));
}

float Vec3Direction(Vector& out, const Vector& a, const Vector& b) {
  RunVec3Direction();
  return DirectionSteps(HV(out), HV(a), HV(b));
}

float Vec3Length(const Vector& v) {
  RunningVec3Length();
  return Sqrtf(double(Vec3Dot(v, v)));
}

float Vec3NormalizeSelf(Vector& v) {
  RunVec3NormalizeSelf();
  return Vec3Normalize(v, v);
}

void Vec3Sum(Vector& out, const Vector& a, const Vector& b) {
  RunVec3Sum();
  HV(out).set_w_bits(G::zero_bits());
  Vec3Add(out, a, b);
}

void Vec3Difference(Vector& out, const Vector& a, const Vector& b) {
  RunningVec3Difference();
  HV(out).set_w_bits(G::zero_bits());
  Vec3Sub(out, a, b);
}

void Vec3AddTo(Vector& v, const Vector& b) {
  RunVec3AddTo();
  Vec3Add(v, v, b);
}

void Vec4ScaleBy(Vector& v, double s) {
  RunVec4ScaleBy();
  Vec4ScaleTo(v, v, s);
}

float Vec4DivideBy(Vector& v, double s) {
  RunVec4DivideBy();
  const double inverse = Fdivs(double(G::one()), s);
  Vec4ScaleTo(v, v, inverse);
  return float(inverse);
}

void Vec3SubCopy(Vector& out, const Vector& a, const Vector& b) {
  RunVec3SubCopy();
  AddOrSubCopySteps(HV(out), HV(a), HV(b), true);
}

void Vec3AddCopy(Vector& out, const Vector& a, const Vector& b) {
  RunVec3AddCopy();
  AddOrSubCopySteps(HV(out), HV(a), HV(b), false);
}

void Vec4Scaled(Vector& out, const Vector& v, double s) {
  RunVec4Scaled();
  HV(out).set_w_bits(G::zero_bits());
  Vec4ScaleTo(out, v, s);
}

void Vec4ScaledFrom(Vector& out, const Vector& v, double s) {
  RunVec4ScaledFrom();
  HV(out).set_w_bits(G::zero_bits());
  Vec4ScaleTo(out, v, s);
}

void Vec3ScaledCopy(Vector& out, const Vector& v, double s) {
  RunVec3ScaledCopy();
  ScaledCopySteps(HV(out), HV(v), s);
}

void Vec3Cross(Vector& out, const Vector& a, const Vector& b) {
  RunVec3Cross();
  CrossSteps(HV(out), HV(a), HV(b));
}

void Vec3Lerp(Vector& out, const Vector& a, const Vector& b, double t) {
  RunVec3Lerp();
  LerpSteps(HV(out), HV(a), HV(b), t);
}

float Vec3DotOf(const Vector& a, const Vector& b) {
  RunningVec3DotOf();
  return Vec3Dot(a, b);
}

Vector LoadVector(uint32_t address) {
  ITC_NOTE_HOST_HELPER(address, false);
  bool host = false;
  if (const uint8_t* p = ObjectBytes(address, 16, &host)) [[likely]] {
    return {std::bit_cast<float>(ReadWordAt(p, host)), std::bit_cast<float>(ReadWordAt(p + 4, host)),
            std::bit_cast<float>(ReadWordAt(p + 8, host)), std::bit_cast<float>(ReadWordAt(p + 12, host))};
  }
  // A vector in a host object read with one lookup (guest::LoadWords).
  if (memory::IsHandle(address)) [[unlikely]] {
    uint32_t w[4];
    guest::LoadWords(address, 4, w);
    return {std::bit_cast<float>(w[0]), std::bit_cast<float>(w[1]), std::bit_cast<float>(w[2]),
            std::bit_cast<float>(w[3])};
  }
  const schema::VectorLibVector v(address);
  return {std::bit_cast<float>(v.x_bits()), std::bit_cast<float>(v.y_bits()),
          std::bit_cast<float>(v.z_bits()), std::bit_cast<float>(v.w_bits())};
}

void StoreVector(uint32_t address, const Vector& v) {
  ITC_NOTE_HOST_HELPER(address, true);
  bool host = false;
  if (uint8_t* p = ObjectBytes(address, 16, &host)) [[likely]] {
    WriteWordAt(p, std::bit_cast<uint32_t>(v.x), host);
    WriteWordAt(p + 4, std::bit_cast<uint32_t>(v.y), host);
    WriteWordAt(p + 8, std::bit_cast<uint32_t>(v.z), host);
    WriteWordAt(p + 12, std::bit_cast<uint32_t>(v.w), host);
    return;
  }
  if (memory::IsHandle(address)) [[unlikely]] {
    const uint32_t w[4] = {std::bit_cast<uint32_t>(v.x), std::bit_cast<uint32_t>(v.y),
                           std::bit_cast<uint32_t>(v.z), std::bit_cast<uint32_t>(v.w)};
    guest::StoreWords(address, 4, w);
    return;
  }
  const schema::VectorLibVector to(address);
  to.set_x_bits(std::bit_cast<uint32_t>(v.x));
  to.set_y_bits(std::bit_cast<uint32_t>(v.y));
  to.set_z_bits(std::bit_cast<uint32_t>(v.z));
  to.set_w_bits(std::bit_cast<uint32_t>(v.w));
}

Vector Sub(const Vector& a, const Vector& b) {
  return {float(Fsubs(a.x, b.x)), float(Fsubs(a.y, b.y)), float(Fsubs(a.z, b.z)), 1.0f};
}

Vector Add(const Vector& a, const Vector& b) {
  return {float(Fadds(a.x, b.x)), float(Fadds(a.y, b.y)), float(Fadds(a.z, b.z)), 1.0f};
}

Vector Cross(const Vector& a, const Vector& b) {
  const double t7 = Fmuls(b.y, a.z);
  const double t6 = Fmuls(a.x, b.z);
  const double t5 = Fmuls(b.x, a.y);
  return {float(Fmsubs(b.z, a.y, t7)), float(Fmsubs(b.x, a.z, t6)),
          float(Fmsubs(a.x, b.y, t5)), 0.0f};
}

Vector Scale(const Vector& v, double s) {
  return {float(Fmuls(v.x, s)), float(Fmuls(v.y, s)), float(Fmuls(v.z, s)),
          float(Fmuls(v.w, s))};
}

void DotsThenSquares(const Vector& point, const Vector& a0, const Vector& a1,
                     const Vector& square, float y, float w, float dots[2],
                     float squares[2]) {
  auto lanes = [](const Vector& v) {
    return simde_mm_set_ps(v.x, v.y, v.z, v.w);
  };
  simde__m128 p = lanes(point);
  simde__m128 x0 = lanes(a0);
  simde__m128 x1 = lanes(a1);
  simde__m128 s = lanes(square);
  const uint32_t csr = Fpscr::getcsr();
  Fpscr::setcsr(csr | uint32_t(Fpscr::FlushMask));
  // As Vec3Dot: the barriers keep every dpps between the two writes.
  PinInMode(p, x0, x1, s);
  simde__m128 d0 = simde_mm_dp_ps(p, x0, 0xEF);
  simde__m128 d1 = simde_mm_dp_ps(p, x1, 0xEF);
  PinInMode(d0, d1);
  const float f0 = simde_mm_cvtss_f32(d0);
  const float f1 = simde_mm_cvtss_f32(d1);
  // Moves only (no arithmetic), whatever the control word.
  simde__m128 g = simde_mm_set_ps(f0, y, f1, w);
  PinInMode(g);
  simde__m128 ss = simde_mm_dp_ps(s, s, 0xEF);
  simde__m128 gg = simde_mm_dp_ps(g, g, 0xEF);
  PinInMode(ss, gg);
  Fpscr::setcsr(csr);
  dots[0] = f0;
  dots[1] = f1;
  squares[0] = simde_mm_cvtss_f32(ss);
  squares[1] = simde_mm_cvtss_f32(gg);
}

float Dot(const Vector& a, const Vector& b) {
  return DotLanes(LanesOf(a), LanesOf(b));
}

void Dots(const Vector* a, const Vector* b, float* out, uint32_t n) {
  auto lanes = [](const Vector& v) {
    return simde_mm_set_ps(v.x, v.y, v.z, v.w);
  };
  simde__m128 va[9], vb[9], dot[9];
  for (uint32_t i = 0; i < n; i++) {
    va[i] = lanes(a[i]);
    vb[i] = lanes(b[i]);
  }
  const uint32_t csr = Fpscr::getcsr();
  Fpscr::setcsr(csr | uint32_t(Fpscr::FlushMask));
  // As Vec3Dot: the barriers keep every dpps between the two writes.
  for (uint32_t i = 0; i < n; i++) {
    PinInMode(va[i], vb[i]);
    dot[i] = simde_mm_dp_ps(va[i], vb[i], 0xEF);
    PinInMode(dot[i]);
  }
  Fpscr::setcsr(csr);
  for (uint32_t i = 0; i < n; i++) {
    out[i] = simde_mm_cvtss_f32(dot[i]);
  }
}

void AddValue(uint32_t out, uint32_t a, const Vector& b, bool subtract) {
  // Both found in one piece (ObjectBytes): the steps in place.
  const V va(a);
  const V vo(out);
  const float parts[3] = {b.x, b.y, b.z};
  if (va.plain() && vo.plain()) [[likely]] {
    AddOrSubSteps(vo, va, [&parts](uint32_t i) { return double(parts[i]); }, subtract);
    return;
  }
  // a (or out) in a host object: a's x, y, z read and out's four words
  // written with one lookup each (guest::LoadWords, StoreWords), the same
  // arithmetic, when out and a are the same or don't overlap (a's words
  // then read the same before or after out's stores).
  if ((memory::IsHandle(a) || memory::IsHandle(out)) && SameOrApart(out, a)) [[unlikely]] {
    auto op = [subtract](double x, double y) { return subtract ? Fsubs(x, y) : Fadds(x, y); };
    uint32_t w[3];
    guest::LoadWords(a, 3, w);
    const double x = op(double(std::bit_cast<float>(w[0])), double(b.x));
    const double y = op(double(std::bit_cast<float>(w[1])), double(b.y));
    const double z = op(double(std::bit_cast<float>(w[2])), double(b.z));
    const uint32_t words[4] = {std::bit_cast<uint32_t>(float(x)), std::bit_cast<uint32_t>(float(y)),
                               std::bit_cast<uint32_t>(float(z)), G::one_bits()};
    guest::StoreWords(out, 4, words);
    return;
  }
  AddOrSubSteps(vo, va, [&parts](uint32_t i) { return double(parts[i]); }, subtract);
}

}  // namespace vector_library
