// The ground under a point: the mesh's triangles, their planes and colors,
// and the ground queries (docs/functions/collision-world.md): see
// track_collision.h.

#include "track_collision/track_collision.h"

#include "car_physics/float_ops.h"

#include "base/log.h"
#include "collision/collision.h"
#include "schema/car_physics.h"
#include "schema/collision_world.h"
#include "vehicle_accessors/vectors.h"
#include "vehicle_accessors/vehicle_accessors.h"

#include "base/float_mode.h"
#include <simde/x86/sse4.1.h>

namespace track_collision {

using namespace car_physics::ops;
namespace vl = vector_library;
namespace co = collision;
namespace va = vehicle_accessors;

namespace {

using Fpscr = ::base::FloatMode;

using G = schema::CollisionWorldGlobals;
using Point = schema::TrackQueryPoint;
using Section = plain::MeshSection;  // the mesh's records read in place
using Triangle = schema::TrackMeshTriangle;
using Result = schema::TrackGroundResult;

// Section `index` of the mesh's file (the table at [[mesh + 4] + 4]).
// The file's words from its host copy.
uint32_t SectionOf(uint32_t mesh, uint32_t index) {
  return plain::MeshU32(index * 4 + plain::MeshSectionTable(mesh));
}

}  // namespace

namespace {

// The vector unit's normalize's steps on the lanes (x in lane 3, w in lane
// 0), flush-to-zero on: see NormalizeVector in track_collision.h.
simde__m128i NormalizeLanes(simde__m128 v) {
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
  return result;
}

simde__m128 LanesOfHost(const vl::Vector& from) {
  return simde_mm_castsi128_ps(simde_mm_set_epi32(
      int(std::bit_cast<uint32_t>(from.x)), int(std::bit_cast<uint32_t>(from.y)),
      int(std::bit_cast<uint32_t>(from.z)), int(std::bit_cast<uint32_t>(from.w))));
}

// The result's lanes stored to the 16 bytes at `to` rounded down to 16.
void StoreLanes(simde__m128i result, uint32_t to) {
  alignas(16) uint32_t lanes[4];
  simde_mm_store_si128(reinterpret_cast<simde__m128i*>(lanes), result);
  const plain::View out(to & ~0xFu, 16);
  out.SetU32(0, lanes[3]);
  out.SetU32(4, lanes[2]);
  out.SetU32(8, lanes[1]);
  out.SetU32(12, lanes[0]);
}

}  // namespace

// See track_collision.h (shared with the wall query).
void NormalizeVector(uint32_t from, uint32_t to) {
  // Both vectors translated once (the stack's temporaries, the positions'
  // normals): their words as guest.h's loads and stores give them.
  const plain::View source(from & ~0xFu, 16);
  const simde__m128 v = simde_mm_castsi128_ps(
      simde_mm_set_epi32(int(source.U32(0)), int(source.U32(4)),
                         int(source.U32(8)), int(source.U32(12))));
  StoreLanes(NormalizeLanes(v), to);
}

vl::Vector NormalizeVector(const vl::Vector& from) {
  alignas(16) uint32_t lanes[4];
  simde_mm_store_si128(reinterpret_cast<simde__m128i*>(lanes), NormalizeLanes(LanesOfHost(from)));
  return {std::bit_cast<float>(lanes[3]), std::bit_cast<float>(lanes[2]),
          std::bit_cast<float>(lanes[1]), std::bit_cast<float>(lanes[0])};
}

void NormalizeVector(const vl::Vector& from, uint32_t to) {
  StoreLanes(NormalizeLanes(LanesOfHost(from)), to);
}

namespace {

// An RGB555 color's channels as the original takes them: (c >> 7) & 0xF8,
// (c >> 2) & 0xF8, (c << 3) & 0xF8, each as a float.
double Red(uint32_t c) {
  return double(float(double(int64_t((c >> 7) & 0xF8))));
}
double Green(uint32_t c) {
  return double(float(double(int64_t((c >> 2) & 0xF8))));
}
double Blue(uint32_t c) {
  return double(float(double(int64_t((c << 3) & 0xF8))));
}

}  // namespace

uint32_t TrackMeshTriangleInSlice(uint32_t section, uint32_t slice, const VecRef& point,
                                  uint32_t skip_kinds) {
  ITC_NATIVE_RUNNING("sub_820F72F8 TrackMesh::TriangleInSlice");
  // The section, slice, triangles and vertices read from the mesh's host
  // copy (plain::MeshView: guest.h's loads for anything outside it).
  // Nothing is written here.
  const plain::MeshView sec(section, Section::kSize);
  const plain::MeshView slice_at(sec.U32(72) + slice * 28 + section, 4);
  const uint32_t vertices = sec.U32(64) + section;
  const uint32_t first = slice_at.U16(2);
  const int32_t count = int32_t(slice_at.U16(0));
  uint32_t triangle = first * 12 + sec.U32(76) + section;
  if (count <= 0) {
    return uint32_t(-1);
  }
  const double epsilon = double(G::inside_epsilon());
  // The point's x and z read once: nothing is written here, so each
  // triangle's reads would give the same values.
  const double px = double(point.F(0));
  const double pz = double(point.F(8));
  for (int32_t i = 0; i < count; i++, triangle += 12) {
    const plain::MeshView t(triangle, Triangle::kSize);
    if (int32_t(skip_kinds) == 1) {
      int32_t kind = t.U8(9);
      if (kind >= 9) {
        if (kind == 20) {
          continue;
        }
        kind = 0;
      }
      if (kind == 4 || kind == 20) {
        continue;
      }
    }
    const plain::MeshView a(t.U16(0) * 12 + vertices, 12);
    const plain::MeshView b(t.U16(2) * 12 + vertices, 12);
    const double f7 = Fsubs(double(a.F(0)), px);
    const double f8 = Fsubs(double(b.F(8)), pz);
    const double f6 = Fsubs(double(a.F(8)), pz);
    const double f9 = Fsubs(double(b.F(0)), px);
    if (Fmsubs(f9, f6, Fmuls(f8, f7)) > epsilon) {
      continue;
    }
    const plain::MeshView c(t.U16(4) * 12 + vertices, 12);
    const double f11 = Fsubs(double(c.F(8)), pz);
    const double f12 = Fsubs(double(c.F(0)), px);
    if (Fmsubs(f12, f8, Fmuls(f11, f9)) > epsilon) {
      continue;
    }
    double last;
    const uint32_t vertex_3 = t.U16(6);
    if (vertex_3 == 0xFFFF) {
      last = Fmsubs(f11, f7, Fmuls(f12, f6));
    } else {
      const plain::MeshView d(vertex_3 * 12 + vertices, 12);
      const double f10 = Fsubs(double(d.F(8)), pz);
      const double f0 = Fsubs(double(d.F(0)), px);
      if (Fmsubs(f0, f11, Fmuls(f10, f12)) > epsilon) {
        continue;
      }
      last = Fmsubs(f10, f7, Fmuls(f0, f6));
    }
    if (!(last > epsilon)) {
      return first + uint32_t(i);
    }
  }
  return uint32_t(-1);
}

void TrackMeshTriangleNormal(vl::Vector& out, uint32_t section, uint32_t triangle,
                             uint32_t a, uint32_t b, uint32_t c) {
  ITC_NATIVE_RUNNING("sub_820F7468 TrackMesh::TriangleNormal");
  const double one = Lfs(kOne);
  // The triangle and its vertices from the mesh's host copy; the output a
  // host vector (the original's out slots are 16-byte aligned stack slots:
  // its normalize reads and writes them as they are).
  const plain::MeshView tri(triangle, 8);
  const uint32_t vertices = plain::MeshView(section, Section::kSize).U32(64) + section;
  // The original's names: A the vertex `b`, B `a`, C `c`.
  const plain::MeshView va(tri.U16(2 * b) * 12 + vertices, 12);
  const plain::MeshView vb(tri.U16(2 * a) * 12 + vertices, 12);
  const plain::MeshView vc(tri.U16(2 * c) * 12 + vertices, 12);
  {
    const double ay = double(va.F(4)), az = double(va.F(8));
    const double t = Fsubs(ay, double(vb.F(4)));
    const double u = Fsubs(double(vc.F(8)), az);
    const double cy = Fsubs(double(vc.F(4)), ay);
    const double d = Fsubs(az, double(vb.F(8)));
    out.x = float(Fmsubs(cy, d, Fmuls(t, u)));
  }
  {
    const double ax = double(va.F(0)), az = double(va.F(8));
    const double t = Fsubs(double(vc.F(0)), ax);
    const double u = Fsubs(az, double(vb.F(8)));
    const double cz = Fsubs(double(vc.F(8)), az);
    const double d = Fsubs(ax, double(vb.F(0)));
    out.y = float(Fmsubs(cz, d, Fmuls(t, u)));
  }
  {
    const double ay = double(va.F(4)), ax = double(va.F(0));
    const double t = Fsubs(double(vc.F(4)), ay);
    const double u = Fsubs(ax, double(vb.F(0)));
    const double cx = Fsubs(double(vc.F(0)), ax);
    const double d = Fsubs(ay, double(vb.F(4)));
    out.z = float(Fmsubs(cx, d, Fmuls(t, u)));
  }
  out.w = float(one);
  out = NormalizeVector(out);
  out.w = float(one);
}

// The original's frame (208 bytes): +80 and +96 the two halves' normals
// (their w +92 and +108 set to 1.0 first), +112/+116, +128/+132, +144/+148
// and +160/+164 the vertices' x and z offsets from the point; all host
// locals here (the offsets single floats, as their stfs/lfs give them).
double TrackMeshQuadHeight(vl::Vector& out, uint32_t section, uint32_t quad,
                           const VecRef& point) {
  ITC_NATIVE_RUNNING("sub_820F7590 TrackMesh::QuadHeight");
  const double pz = double(point.F(8));
  const double px = double(point.F(0));
  const double one = Lfs(kOne);
  vl::Vector n1{}, n2{};
  n1.w = float(one);
  n2.w = float(one);
  const plain::MeshView q(quad, 8);
  const uint32_t vertices = plain::MeshView(section, Section::kSize).U32(64) + section;
  const plain::MeshView v0(q.U16(0) * 12 + vertices, 12);
  const plain::MeshView v2(q.U16(4) * 12 + vertices, 12);
  const plain::MeshView v1(q.U16(2) * 12 + vertices, 12);
  const plain::MeshView v3(q.U16(6) * 12 + vertices, 12);
  const double d0z = Fsubs(double(v0.F(8)), pz);
  const double d0x = Fsubs(double(v0.F(0)), px);
  const double d2z = Fsubs(double(v2.F(8)), pz);
  const double d2x = Fsubs(double(v2.F(0)), px);
  const double side = Fmsubs(d2x, d0z, Fmuls(d2z, d0x));
  const double d1x = Fsubs(double(v1.F(0)), px);
  const double d3x = Fsubs(double(v3.F(0)), px);
  const double d3z = Fsubs(double(v3.F(8)), pz);
  const double d1z = Fsubs(double(v1.F(8)), pz);
  const double zero = Lfs(kZero);
  // The half the point is on: vertices 0, 1, 2 or 0, 2, 3.
  if (side > zero) {
    TrackMeshTriangleNormal(n1, section, quad, 0, 1, 2);
  } else {
    TrackMeshTriangleNormal(n1, section, quad, 0, 2, 3);
  }
  const double t = Fmuls(double(n1.x), d0x);
  const double u = Fmuls(d3z, d1x);
  const double first_height =
      Fadds(Fdivs(Fmadds(double(n1.z), d0z, t), double(n1.y)), double(v0.F(4)));
  const double other_side = Fmsubs(d3x, d1z, u);
  double other_y, other_x, other_z;
  if (other_side > zero) {
    TrackMeshTriangleNormal(n2, section, quad, 1, 2, 3);
    other_y = double(v1.F(4));
    other_x = d1x;
    other_z = d1z;
  } else {
    TrackMeshTriangleNormal(n2, section, quad, 0, 1, 3);
    other_y = double(v0.F(4));
    other_x = d0x;
    other_z = d0z;
  }
  const double n2x = double(n2.x);
  const double sum_x = Fadds(n2x, double(n1.x));
  const double n2y = double(n2.y);
  const double sum_y = Fadds(n2y, double(n1.y));
  const double n2z = double(n2.z);
  const double t2 = Fmuls(other_x, n2x);
  const double sum_z = Fadds(n2z, double(n1.z));
  const double half = double(G::half());
  out.x = float(Fmuls(sum_x, half));
  out.y = float(Fmuls(sum_y, half));
  const double plane = Fmadds(other_z, n2z, t2);
  out.z = float(Fmuls(sum_z, half));
  const double second_height = Fadds(Fdivs(plane, n2y), other_y);
  const double result = Fmuls(Fadds(second_height, first_height), half);
  out = NormalizeVector(out);
  return result;
}

uint32_t TrackMeshFindTriangle(uint32_t mesh, uint32_t* section_out, uint32_t* triangle_out,
                               const VecRef& point, const Pos& pos) {
  ITC_NATIVE_RUNNING("sub_820F7818 TrackMesh::FindTriangle");
  // The section found so far (the caller's host local).
  auto found_section = [section_out] { return Section(*section_out); };
  uint32_t slice_found = pos.slice();
  const uint32_t section_index = uint32_t(int32_t(int16_t(pos.section())));
  if (int32_t(section_index) == -1 || int32_t(int16_t(pos.slice())) == -1) {
    return uint32_t(-1);
  }
  *section_out = SectionOf(mesh, section_index);
  const uint32_t slice = uint32_t(int32_t(int16_t(pos.slice())));
  uint32_t found = TrackMeshTriangleInSlice(found_section().address, slice, point, 0);
  auto done = [&](uint32_t triangle) {
    const Section section = found_section();
    *triangle_out = triangle * 12 + section.triangles() + section.address;
    return slice_found;
  };
  if (int32_t(found) != -1) {
    return done(found);
  }
  // The slices offset from it in its section.
  for (uint32_t i = 0; i < 4; i++) {
    const uint32_t offsets = G::slice_offsets_address() + 4 * i;
    const uint32_t s =
        uint32_t(int32_t(int16_t(guest::LoadU32(offsets) + slice)));
    if (int32_t(s) < 0 || int32_t(s) >= int32_t(int16_t(found_section().slice_count()))) {
      continue;
    }
    const uint32_t section = SectionOf(mesh, uint32_t(int32_t(int16_t(pos.section()))));
    found = TrackMeshTriangleInSlice(section, s, point, 0);
    if (int32_t(found) != -1) {
      slice_found = s;
      *section_out = section;
      return done(found);
    }
  }
  // The cells the section's links lead to from this slice.
  {
    const uint32_t links = found_section().links_address();
    for (uint32_t i = 0; i < 6; i++) {
      const plain::MeshLink link(links + 6 * i);
      const int32_t from = int32_t(int16_t(link.from_slice()));
      if (from == -1 || from != int32_t(int16_t(pos.slice()))) {
        continue;
      }
      const uint32_t target_index = uint32_t(int32_t(int16_t(link.section())));
      const uint32_t target_slice = link.slice();
      const uint32_t section = SectionOf(mesh, target_index);
      found = TrackMeshTriangleInSlice(section, uint32_t(int32_t(int16_t(target_slice))),
                                       point, 0);
      if (int32_t(found) != -1) {
        slice_found = target_slice;
        *section_out = section;
        return done(found);
      }
    }
  }
  // The links leaving from within 2 slices of it: their cell and the
  // slices offset from it.
  for (uint32_t offset = 0; offset < 36; offset += 6) {
    const plain::MeshLink link(found_section().links_address() + offset);
    const int32_t from = int32_t(int16_t(link.from_slice()));
    if (from == -1) {
      continue;
    }
    const int32_t here = int32_t(int16_t(pos.slice()));
    if (from < here - 2 || from > here + 2) {
      continue;
    }
    const int32_t target_index = int32_t(int16_t(link.section()));
    if (target_index < 0) {
      continue;
    }
    const uint32_t target_slice =
        plain::MeshLink(found_section().links_address() + offset).slice();
    const uint32_t section = SectionOf(mesh, uint32_t(target_index));
    if (from != here) {
      found = TrackMeshTriangleInSlice(section, uint32_t(int32_t(int16_t(target_slice))),
                                       point, 0);
      if (int32_t(found) != -1) {
        slice_found = target_slice;
        *section_out = section;
        return done(found);
      }
    }
    const uint32_t around = uint32_t(int32_t(int16_t(target_slice)));
    for (uint32_t i = 0; i < 4; i++) {
      const uint32_t offsets = G::slice_offsets_address() + 4 * i;
      const uint32_t s = uint32_t(int32_t(int16_t(guest::LoadU32(offsets) + around)));
      if (int32_t(s) < 0 || int32_t(s) >= int32_t(int16_t(Section(section).slice_count()))) {
        continue;
      }
      found = TrackMeshTriangleInSlice(section, s, point, 0);
      if (int32_t(found) != -1) {
        slice_found = s;
        *section_out = section;
        return done(found);
      }
    }
  }
  return uint32_t(-1);
}

void TrackMeshColorAt(const VecRef& out, const VecRef& point, uint32_t triangle,
                      uint32_t vertices, uint32_t colors) {
  ITC_NATIVE_RUNNING("sub_820F6E18 TrackMesh::ColorAt");
  // The three vertices A, B, C (the original's order) and their colors,
  // from the mesh's host copy.
  uint32_t a, b, c;
  bool first_half = true;
  const plain::MeshView tri(triangle, 8);
  if (tri.U16(6) != 0xFFFF) {
    const plain::MeshView v2(tri.U16(4) * 12 + vertices, 12);
    const double pz = double(point.F(8));
    const plain::MeshView v0(tri.U16(0) * 12 + vertices, 12);
    const double px = double(point.F(0));
    const double v2z = double(v2.F(8)), v2x = double(v2.F(0));
    const double dz = Fsubs(pz, v2z);
    const double dx = Fsubs(px, v2x);
    const double ez = Fsubs(double(v0.F(8)), v2z);
    const double ex = Fsubs(double(v0.F(0)), v2x);
    const double side = Fmsubs(ex, dz, Fmuls(ez, dx));
    first_half = !(side < Lfs(kZero));
  }
  if (first_half) {
    a = tri.U16(0);
    b = tri.U16(2);
    c = tri.U16(4);
  } else {
    a = tri.U16(4);
    b = tri.U16(6);
    c = tri.U16(0);
  }
  const uint32_t ca = plain::MeshU16(colors + 2 * a);
  const uint32_t cb = plain::MeshU16(colors + 2 * b);
  const uint32_t cc = plain::MeshU16(colors + 2 * c);
  const plain::MeshView va(a * 12 + vertices, 12), vb(b * 12 + vertices, 12),
      vc(c * 12 + vertices, 12);
  const double ax = double(va.F(0)), az = double(va.F(8));
  const double bx = double(vb.F(0)), bz = double(vb.F(8));
  const double cx = double(vc.F(0)), cz = double(vc.F(8));
  const double pz = double(point.F(8));
  const double px = double(point.F(0));
  const double ra = Red(ca), ga = Green(ca), ba = Blue(ca);
  const double rb = Red(cb), gb = Green(cb), bb = Blue(cb);
  const double rc = Red(cc), gc = Green(cc), bc = Blue(cc);
  const double dr_ab = Fsubs(ra, rb);
  const double acx = Fsubs(ax, cx);
  const double acz = Fsubs(az, cz);
  const double abx = Fsubs(ax, bx);
  const double pcz = Fsubs(pz, cz);
  const double abz = Fsubs(az, bz);
  const double pcx = Fsubs(px, cx);
  const double dr_ac = Fsubs(ra, rc);
  const double numerator = double(G::minus_one());
  const double db_ac = Fsubs(ba, bc);
  const double dg_ac = Fsubs(ga, gc);
  const double dg_ab = Fsubs(ga, gb);
  const double db_ab = Fsubs(ba, bb);
  const double t = Fmuls(acz, abx);
  const double u = Fmuls(abx, pcz);
  const double area = Fmsubs(abz, acx, t);
  const double w = Fmuls(acx, pcz);
  const double scale = Fdivs(numerator, area);
  const double s = Fmuls(Fmsubs(acz, pcx, w), scale);
  const double r = Fmuls(Fmsubs(abz, pcx, u), scale);
  const double red = Fsubs(Fsubs(Fmuls(dr_ab, s), Fmuls(dr_ac, r)), rc);
  const double green = Fsubs(Fsubs(Fmuls(dg_ab, s), Fmuls(dg_ac, r)), gc);
  const double blue = Fsubs(Fsubs(Fmuls(db_ab, s), Fmuls(db_ac, r)), bc);
  const double k = double(G::color_scale());
  out.SetF(0, float(Fmuls(red, k)));
  out.SetF(4, float(Fmuls(green, k)));
  out.SetF(8, float(Fmuls(blue, k)));
}

// The original's frame (240 bytes): +80 and +84 FindTriangle's outs (the
// section and the triangle, 0 first), +96 the normal (its w +108 1.0 first);
// host locals here.
uint32_t TrackMeshGroundHeight(uint32_t mesh, const VecRef& point, const Pos& position,
                               const VecRef& color, const VecRef& normal) {
  ITC_NATIVE_RUNNING("sub_820F7AA0 TrackMesh::GroundHeight");
  const double one = Lfs(kOne);
  vl::Vector n{};
  n.w = float(one);
  uint32_t found_section = 0, found_triangle = 0;
  bool other_found = true;
  const double zero = Lfs(kZero);
  // The outputs translated once; the original's stores in their order.
  if (!color.none()) {
    color.SetF(0, float(zero));
    color.SetF(4, float(zero));
    color.SetF(8, float(zero));
    color.SetF(12, float(one));
  }
  if (!normal.none()) {
    normal.SetF(0, float(zero));
    normal.SetF(8, float(zero));
    normal.SetF(12, float(one));
    normal.SetF(4, float(zero));
    normal.SetF(4, float(one));
  }
  const uint32_t slice = uint32_t(int32_t(int16_t(
      TrackMeshFindTriangle(mesh, &found_section, &found_triangle, point, position))));
  if (int32_t(slice) == -1) {
    return uint32_t(-1);
  }
  uint32_t triangle = found_triangle;
  const uint32_t section = found_section;
  const plain::MeshView sec(section, Section::kSize);
  const uint32_t vertex_offset = sec.U32(64);
  uint32_t v0 = plain::MeshView(triangle, Triangle::kSize).U16(0) * 12 + vertex_offset + section;
  uint32_t kind = plain::MeshView(triangle, Triangle::kSize).U8(9);
  if (int32_t(kind) >= 9) {
    kind = kind == 20 ? 4 : 0;
  }
  if (kind == 4 || kind == 20) {
    // Another triangle without those kinds in the slice or those offset
    // from it.
    uint32_t other = TrackMeshTriangleInSlice(section, slice, point, 1);
    for (uint32_t i = 0; int32_t(other) == -1 && i < 4; i++) {
      const uint32_t s = slice + guest::LoadU32(G::slice_offsets_address() + 4 * i);
      if (int32_t(s) < 0 || int32_t(s) >= int32_t(int16_t(sec.U16(0)))) {
        continue;
      }
      other = TrackMeshTriangleInSlice(section, s, point, 1);
    }
    if (int32_t(other) != -1) {
      triangle = other * 12 + sec.U32(76) + section;
      v0 = plain::MeshView(triangle, Triangle::kSize).U16(0) * 12 + vertex_offset + section;
    } else {
      other_found = false;
    }
  }
  double height;
  const plain::MeshView tri(triangle, Triangle::kSize);
  if (tri.U16(6) != 0xFFFF && (tri.U16(10) & 0x1) != 0) {
    height = TrackMeshQuadHeight(n, section, triangle, point);
  } else {
    TrackMeshTriangleNormal(n, section, triangle, 0, 1, 2);
    const plain::MeshView vertex(v0, 12);
    const double inverse = Fdivs(one, double(n.y));
    const double dx = Fsubs(double(vertex.F(0)), double(point.F(0)));
    const double nx = double(n.x);
    const double dz = Fsubs(double(vertex.F(8)), double(point.F(8)));
    const double nz = double(n.z);
    const double y = double(vertex.F(4));
    const double sx = Fmuls(inverse, nx);
    const double sz = Fmuls(inverse, nz);
    height = Fadds(Fmadds(dz, sz, Fmuls(sx, dx)), y);
  }
  height = Fadds(height, double(G::height_offset()));
  if (!other_found) {
    height = Fsubs(height, double(G::no_other_lowering()));
  }
  const double off = Fabs(Fsubs(double(point.F(4)), height));
  if (!(off < double(G::catch_distance()))) {
    return uint32_t(-2);
  }
  point.SetF(4, float(height));
  if (!color.none()) {
    TrackMeshColorAt(color, point, triangle, sec.U32(64) + section, sec.U32(68) + section);
  }
  if (!normal.none()) {
    n.w = float(one);
    if (normal.floats) {
      // A track position's normal in its host struct (16-byte aligned, as
      // the 360's +48 is: the store's rounding down changes nothing).
      const vl::Vector v = NormalizeVector(n);
      normal.floats[0] = v.x;
      normal.floats[1] = v.y;
      normal.floats[2] = v.z;
      normal.floats[3] = v.w;
    } else {
      NormalizeVector(n, normal.address);
    }
  }
  return kind;
}

uint32_t TrackMeshGroundHeight(uint32_t mesh, uint32_t point, uint32_t position,
                               uint32_t color, uint32_t normal, uint32_t /*frame*/) {
  // The outputs translated once when asked for (16 bytes each), as the
  // stores above did.
  VecRef no_color, no_normal;
  return TrackMeshGroundHeight(mesh, VecRef::Guest(point, 12), Pos(position),
                               color != 0 ? VecRef::Guest(color, 16) : no_color,
                               normal != 0 ? VecRef::Guest(normal, 16) : no_normal);
}

namespace {

// Ground's result where its caller keeps it: at a guest address (the
// collision world's callers through the entries) or a host local.
struct GuestResult {
  Result r;
  void SetPosition(uint32_t v) const { r.set_position(v); }
  void SetSurface(uint32_t v) const { r.set_surface(v); }
  uint32_t Surface() const { return r.surface(); }
  void SetDepth(float v) const { r.set_depth(v); }
  void SetDepthBits(uint32_t bits) const { vl::StoreWord(r.depth_address(), bits); }
  // Word `i` (0 to 2) of the normal.
  void SetNormalBits(uint32_t i, uint32_t bits) const {
    vl::StoreWord(r.normal_x_address() + 4 * i, bits);
  }
  void NormalFromUp() const { vl::Vec4Copy(r.normal_x_address(), G::up_address()); }
  void NormalCopyFromUp() const { vl::Vec4Copy(r.normal_copy_x_address(), G::up_address()); }
  void NormalCopyFromNormal() const {
    vl::Vec4Copy(r.normal_copy_x_address(), r.normal_x_address());
  }
};
struct HostResult {
  HostGroundResult& r;
  void SetPosition(uint32_t v) const { r.position = v; }
  void SetSurface(uint32_t v) const { r.surface = v; }
  uint32_t Surface() const { return r.surface; }
  void SetDepth(float v) const { r.depth = v; }
  void SetDepthBits(uint32_t bits) const { r.depth = std::bit_cast<float>(bits); }
  void SetNormalBits(uint32_t i, uint32_t bits) const {
    const float v = std::bit_cast<float>(bits);
    if (i == 0) {
      r.normal.x = v;
    } else if (i == 1) {
      r.normal.y = v;
    } else {
      r.normal.z = v;
    }
  }
  void NormalFromUp() const {
    vl::RunningVec4Copy();
    r.normal = vl::LoadVector(G::up_address());
  }
  void NormalCopyFromUp() const {
    vl::RunningVec4Copy();
    r.normal_copy = vl::LoadVector(G::up_address());
  }
  void NormalCopyFromNormal() const {
    vl::RunningVec4Copy();
    r.normal_copy = r.normal;
  }
};

// The original's frame (144 bytes): +80 the point copied, 0.5 higher (a
// host local here).
template <class R>
uint32_t Ground(const R& res, uint32_t point, const Pos& pos) {
  ITC_NATIVE_RUNNING("sub_820FE8F8 TrackCollision::Ground");
  const Point pt(point);
  if (pos.address == 0) {
    res.SetPosition(0);
    res.NormalFromUp();
    res.NormalCopyFromUp();
    res.SetDepthBits(vl::LoadWord(pt.y_address()));
    res.SetSurface(0x04000000);
    return 1;
  }
  // The point copied, 0.5 higher.
  vl::Vector copy{std::bit_cast<float>(guest::LoadU32(point + 0)),
                  std::bit_cast<float>(guest::LoadU32(point + 4)),
                  std::bit_cast<float>(guest::LoadU32(point + 8)),
                  std::bit_cast<float>(guest::LoadU32(point + 12))};
  const bool same_x = double(pos.point_x()) == double(pt.x());
  copy.y = float(Fadds(double(copy.y), double(G::half())));
  uint32_t kind;
  if (same_x && double(pos.point_z()) == double(pt.z())) {
    copy.y = std::bit_cast<float>(pos.PointBits(1));
    kind = uint32_t(int32_t(int16_t(pos.surface_kind())));
  } else {
    VecRef no_color;
    kind = TrackMeshGroundHeight(kMesh, VecRef::Host(copy), pos, no_color, pos.Normal());
    pos.SetPointBits(0, std::bit_cast<uint32_t>(copy.x));
    pos.SetPointBits(1, std::bit_cast<uint32_t>(copy.y));
    pos.SetPointBits(2, std::bit_cast<uint32_t>(copy.z));
  }
  if (int32_t(kind) > -1) {
    pos.set_surface_kind(uint16_t(kind));
    res.SetPosition(pos.address);
    res.SetNormalBits(0, pos.NormalBits(0));
    res.SetNormalBits(1, pos.NormalBits(1));
    res.SetNormalBits(2, pos.NormalBits(2));
    res.NormalCopyFromNormal();
    res.SetSurface(kind);
    double height = double(copy.y);
    if (int32_t(kind) == 4 || int32_t(kind) == 20) {
      height = Fadds(height, double(G::height_offset()));
    }
    res.SetDepth(float(Fsubs(double(pt.y()), height)));
  } else {
    res.SetPosition(pos.address);
    res.NormalFromUp();
    res.NormalCopyFromUp();
    res.SetDepthBits(vl::LoadWord(kZero));
    res.SetSurface(0x04000000);
    pos.SetPointBits(0, vl::LoadWord(pt.x_address()));
    pos.SetPointBits(1, vl::LoadWord(pt.y_address()));
    pos.SetPointBits(2, vl::LoadWord(pt.z_address()));
  }
  return 1;
}

}  // namespace

uint32_t TrackCollisionGround(HostGroundResult& result, uint32_t point, const Pos& position) {
  return Ground(HostResult{result}, point, position);
}

uint32_t TrackCollisionGround(uint32_t result, uint32_t point, uint32_t position,
                              uint32_t /*frame*/) {
  return Ground(GuestResult{Result(result)}, point, Pos(position));
}

uint32_t TrackCollisionGroundCallback(HostGroundResult& result, uint32_t point,
                                      const Pos& position) {
  ITC_NATIVE_RUNNING("sub_820FEAB0 TrackCollision::GroundCallback");
  Ground(HostResult{result}, point, position);
  result.surface = result.surface & 0x80FFFFFF;
  return 1;
}

uint32_t TrackCollisionGroundCallback(uint32_t result, uint32_t point,
                                      uint32_t position, uint32_t /*frame*/) {
  ITC_NATIVE_RUNNING("sub_820FEAB0 TrackCollision::GroundCallback");
  const GuestResult res{Result(result)};
  Ground(res, point, Pos(position));
  res.SetSurface(res.Surface() & 0x80FFFFFF);
  return 1;
}

// The original's frame (384 bytes): +80 to +92 the corners' order (0, 2,
// 1, 3), +224 Ground's result (its normal's w +252 and its copy's +268 0.0
// first); host locals here.
bool TrackCollisionGroundHits(uint32_t hits, uint32_t box, uint32_t /*frame*/,
                              uint32_t* count) {
  if (!co::IsBox(box)) {
    return false;
  }
  ITC_NATIVE_RUNNING("sub_820FEBD0 TrackCollision::GroundHits");
  const int32_t room = int32_t(va::CollisionWorldWord60());
  *count = 0;
  const schema::CollisionHit hit(hits);
  const double zero = Lfs(kZero);
  Stfs(hit.depth_address(), zero);
  // The lower corners in the order 0, 2, 1, 3; the lowest against its
  // track position's last height (the cache word of its place in that
  // order).
  static constexpr uint32_t kOrder[4] = {0, 2, 1, 3};
  uint32_t lowest = 0;
  double below;
  {
    const uint32_t corner = co::BoxLowerCorner(box, 0);
    const uint32_t position = co::BoxCacheWord(box, 0);
    below = Fsubs(double(Point(corner).y()), double(Pos(position).point_y()));
  }
  for (uint32_t k = 1; k < 4; k++) {
    const uint32_t corner = co::BoxLowerCorner(box, kOrder[k]);
    const uint32_t position = co::BoxCacheWord(box, k);
    const double d =
        Fsubs(double(Point(corner).y()), double(Pos(position).point_y()));
    if (below > d) {
      below = d;
      lowest = k;
    }
  }
  HostGroundResult ground;
  ground.normal.w = float(zero);
  ground.normal_copy.w = float(zero);
  const uint32_t corner = co::BoxLowerCorner(box, kOrder[lowest]);
  co::BoxCacheWord(box, lowest);
  if (!(below < zero)) {
    return true;
  }
  const uint32_t position = co::BoxCacheWord(box, lowest);
  TrackCollisionGround(ground, corner, position);
  const double depth = Fneg(double(ground.depth));
  if (!(depth > zero)) {
    return true;
  }
  hit.set_key(0);
  vl::RunningVec4Copy();
  vl::StoreVector(hit.normal_address(), ground.normal);
  vl::RunningVec4Copy();
  vl::StoreVector(hit.push_address(), ground.normal_copy);
  Stfs(hit.depth_address(), Fsubs(double(G::small_epsilon()), double(ground.depth)));
  vl::Vec4Copy(hit.point_address(), corner);
  hit.set_surface_bits(ground.surface);
  if (room > 0) {
    *count = 1;
  }
  return true;
}

}  // namespace track_collision
