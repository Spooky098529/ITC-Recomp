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
using Position = schema::TrackPosition;
using Result = schema::TrackGroundResult;

// Section `index` of the mesh's file (the table at [[mesh + 4] + 4]).
// The file's words read in place (plain::LoadU32: the blob table inline).
uint32_t SectionOf(uint32_t mesh, uint32_t index) {
  return plain::LoadU32(index * 4 + plain::MeshSectionTable(mesh));
}

}  // namespace

// See track_collision.h (shared with the wall query).
void NormalizeVector(uint32_t from, uint32_t to) {
  // Both vectors translated once (the stack's temporaries, the positions'
  // normals): their words as guest.h's loads and stores give them.
  const plain::View source(from & ~0xFu, 16);
  simde__m128 v = simde_mm_castsi128_ps(
      simde_mm_set_epi32(int(source.U32(0)), int(source.U32(4)),
                         int(source.U32(8)), int(source.U32(12))));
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
  const plain::View out(to & ~0xFu, 16);
  out.SetU32(0, lanes[3]);
  out.SetU32(4, lanes[2]);
  out.SetU32(8, lanes[1]);
  out.SetU32(12, lanes[0]);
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

uint32_t TrackMeshTriangleInSlice(uint32_t section, uint32_t slice, uint32_t point,
                                  uint32_t skip_kinds) {
  ITC_NATIVE_RUNNING("sub_820F72F8 TrackMesh::TriangleInSlice");
  // The mesh's block (its file's blob) translated once; the section, slice,
  // triangles and vertices each reached through it (plain::View falls back
  // to guest.h's loads for anything outside it). Nothing is written here.
  const plain::Region mesh(section);
  const plain::View sec(mesh, section, Section::kSize);
  const plain::View slice_at(mesh, sec.U32(72) + slice * 28 + section, 4);
  const uint32_t vertices = sec.U32(64) + section;
  const uint32_t first = slice_at.U16(2);
  const int32_t count = int32_t(slice_at.U16(0));
  uint32_t triangle = first * 12 + sec.U32(76) + section;
  if (count <= 0) {
    return uint32_t(-1);
  }
  const plain::View pt(point, 12);
  const double epsilon = double(G::inside_epsilon());
  // The point's x and z, read once when its bytes are plain: nothing is
  // written here, so each triangle's reads would give the same values
  // (elsewhere, read for each as before).
  const bool point_plain = pt.p != nullptr;
  const double point_x = point_plain ? double(pt.F(0)) : 0.0;
  const double point_z = point_plain ? double(pt.F(8)) : 0.0;
  for (int32_t i = 0; i < count; i++, triangle += 12) {
    const plain::View t(mesh, triangle, Triangle::kSize);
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
    const plain::View a(mesh, t.U16(0) * 12 + vertices, 12);
    const double pz = point_plain ? point_z : double(pt.F(8));
    const plain::View b(mesh, t.U16(2) * 12 + vertices, 12);
    const double px = point_plain ? point_x : double(pt.F(0));
    const double f7 = Fsubs(double(a.F(0)), px);
    const double f8 = Fsubs(double(b.F(8)), pz);
    const double f6 = Fsubs(double(a.F(8)), pz);
    const double f9 = Fsubs(double(b.F(0)), px);
    if (Fmsubs(f9, f6, Fmuls(f8, f7)) > epsilon) {
      continue;
    }
    const plain::View c(mesh, t.U16(4) * 12 + vertices, 12);
    const double pz2 = point_plain ? point_z : double(pt.F(8));
    const double f11 = Fsubs(double(c.F(8)), pz2);
    const double f12 = Fsubs(double(c.F(0)), px);
    if (Fmsubs(f12, f8, Fmuls(f11, f9)) > epsilon) {
      continue;
    }
    double last;
    const uint32_t vertex_3 = t.U16(6);
    if (vertex_3 == 0xFFFF) {
      last = Fmsubs(f11, f7, Fmuls(f12, f6));
    } else {
      const plain::View d(mesh, vertex_3 * 12 + vertices, 12);
      const double f10 = Fsubs(double(d.F(8)), pz2);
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

void TrackMeshTriangleNormal(uint32_t out, uint32_t section, uint32_t triangle,
                             uint32_t a, uint32_t b, uint32_t c) {
  ITC_NATIVE_RUNNING("sub_820F7468 TrackMesh::TriangleNormal");
  const double one = Lfs(kOne);
  // The mesh's block translated once (the triangle and its vertices), and
  // the output's 16 bytes; the original's loads and stores in their order.
  const plain::Region mesh(section);
  const plain::View tri(mesh, triangle, 8);
  const uint32_t vertices = plain::View(mesh, section, Section::kSize).U32(64) + section;
  // The original's names: A the vertex `b`, B `a`, C `c`.
  const plain::View va(mesh, tri.U16(2 * b) * 12 + vertices, 12);
  const plain::View vb(mesh, tri.U16(2 * a) * 12 + vertices, 12);
  const plain::View vc(mesh, tri.U16(2 * c) * 12 + vertices, 12);
  const plain::View o(out, 16);
  {
    const double ay = double(va.F(4)), az = double(va.F(8));
    const double t = Fsubs(ay, double(vb.F(4)));
    const double u = Fsubs(double(vc.F(8)), az);
    const double cy = Fsubs(double(vc.F(4)), ay);
    const double d = Fsubs(az, double(vb.F(8)));
    o.SetF(0, float(Fmsubs(cy, d, Fmuls(t, u))));
  }
  {
    const double ax = double(va.F(0)), az = double(va.F(8));
    const double t = Fsubs(double(vc.F(0)), ax);
    const double u = Fsubs(az, double(vb.F(8)));
    const double cz = Fsubs(double(vc.F(8)), az);
    const double d = Fsubs(ax, double(vb.F(0)));
    o.SetF(4, float(Fmsubs(cz, d, Fmuls(t, u))));
  }
  {
    const double ay = double(va.F(4)), ax = double(va.F(0));
    const double t = Fsubs(double(vc.F(4)), ay);
    const double u = Fsubs(ax, double(vb.F(0)));
    const double cx = Fsubs(double(vc.F(0)), ax);
    const double d = Fsubs(ay, double(vb.F(4)));
    o.SetF(8, float(Fmsubs(cx, d, Fmuls(t, u))));
  }
  o.SetF(12, float(one));
  NormalizeVector(out, out);
  o.SetF(12, float(one));
}

double TrackMeshQuadHeight(uint32_t out, uint32_t section, uint32_t quad,
                           uint32_t point, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820F7590 TrackMesh::QuadHeight");
  const uint32_t f = frame;
  // The point, the quad and its vertices translated once (the mesh's block).
  const plain::View pt(point, 12);
  const double pz = double(pt.F(8));
  const double px = double(pt.F(0));
  const double one = Lfs(kOne);
  Stfs(f + 92, one);
  Stfs(f + 108, one);
  const plain::Region mesh(section);
  const plain::View q(mesh, quad, 8);
  const uint32_t vertices = plain::View(mesh, section, Section::kSize).U32(64) + section;
  const plain::View v0(mesh, q.U16(0) * 12 + vertices, 12);
  const plain::View v2(mesh, q.U16(4) * 12 + vertices, 12);
  const plain::View v1(mesh, q.U16(2) * 12 + vertices, 12);
  const plain::View v3(mesh, q.U16(6) * 12 + vertices, 12);
  const double d0z = Fsubs(double(v0.F(8)), pz);
  const double d0x = Fsubs(double(v0.F(0)), px);
  const double d2z = Fsubs(double(v2.F(8)), pz);
  const double d2x = Fsubs(double(v2.F(0)), px);
  Stfs(f + 148, d2z);
  Stfs(f + 112, d0x);
  Stfs(f + 116, d0z);
  Stfs(f + 144, d2x);
  const double side = Fmsubs(d2x, d0z, Fmuls(d2z, d0x));
  const double d1x = Fsubs(double(v1.F(0)), px);
  const double d3x = Fsubs(double(v3.F(0)), px);
  const double d3z = Fsubs(double(v3.F(8)), pz);
  const double d1z = Fsubs(double(v1.F(8)), pz);
  Stfs(f + 128, d1x);
  Stfs(f + 132, d1z);
  Stfs(f + 160, d3x);
  const double zero = Lfs(kZero);
  Stfs(f + 164, d3z);
  // The half the point is on: vertices 0, 1, 2 or 0, 2, 3.
  if (side > zero) {
    TrackMeshTriangleNormal(f + 80, section, quad, 0, 1, 2);
  } else {
    TrackMeshTriangleNormal(f + 80, section, quad, 0, 2, 3);
  }
  const double t = Fmuls(Lfs(f + 80), d0x);
  const double u = Fmuls(d3z, d1x);
  const double first_height =
      Fadds(Fdivs(Fmadds(Lfs(f + 88), d0z, t), Lfs(f + 84)),
            double(v0.F(4)));
  const double other_side = Fmsubs(d3x, d1z, u);
  double other_y;
  uint32_t other;
  if (other_side > zero) {
    TrackMeshTriangleNormal(f + 96, section, quad, 1, 2, 3);
    other_y = double(v1.F(4));
    other = f + 128;
  } else {
    TrackMeshTriangleNormal(f + 96, section, quad, 0, 1, 3);
    other_y = double(v0.F(4));
    other = f + 112;
  }
  const double n2x = Lfs(f + 96);
  const double sum_x = Fadds(n2x, Lfs(f + 80));
  const double n2y = Lfs(f + 100);
  const double sum_y = Fadds(n2y, Lfs(f + 84));
  const double n2z = Lfs(f + 104);
  const double t2 = Fmuls(Lfs(other + 0), n2x);
  const double other_z = Lfs(other + 4);
  const double sum_z = Fadds(n2z, Lfs(f + 88));
  const double half = double(G::half());
  const plain::View o(out, 12);
  o.SetF(0, float(Fmuls(sum_x, half)));
  o.SetF(4, float(Fmuls(sum_y, half)));
  const double plane = Fmadds(other_z, n2z, t2);
  o.SetF(8, float(Fmuls(sum_z, half)));
  const double second_height = Fadds(Fdivs(plane, n2y), other_y);
  const double result = Fmuls(Fadds(second_height, first_height), half);
  NormalizeVector(out, out);
  return result;
}

uint32_t TrackMeshFindTriangle(uint32_t mesh, uint32_t section_out,
                               uint32_t triangle_out, uint32_t point, uint32_t position) {
  ITC_NATIVE_RUNNING("sub_820F7818 TrackMesh::FindTriangle");
  const Position pos(position);
  const schema::TrackFoundSection out_section(section_out);
  // The section found so far (out_section's word, the caller's frame: a
  // stack blob) read in place.
  auto found_section = [section_out] { return Section(plain::LoadU32(section_out)); };
  uint32_t slice_found = pos.slice();
  const uint32_t section_index = uint32_t(int32_t(int16_t(pos.section())));
  if (int32_t(section_index) == -1 || int32_t(int16_t(pos.slice())) == -1) {
    return uint32_t(-1);
  }
  out_section.set_section(SectionOf(mesh, section_index));
  const uint32_t slice = uint32_t(int32_t(int16_t(pos.slice())));
  uint32_t found = TrackMeshTriangleInSlice(found_section().address, slice, point, 0);
  auto done = [&](uint32_t triangle) {
    const Section section = found_section();
    schema::TrackFoundTriangle(triangle_out)
        .set_triangle(triangle * 12 + section.triangles() + section.address);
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
      out_section.set_section(section);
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
        out_section.set_section(section);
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
        out_section.set_section(section);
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
        out_section.set_section(section);
        return done(found);
      }
    }
  }
  return uint32_t(-1);
}

void TrackMeshColorAt(uint32_t out, uint32_t point, uint32_t triangle,
                      uint32_t vertices, uint32_t colors) {
  ITC_NATIVE_RUNNING("sub_820F6E18 TrackMesh::ColorAt");
  // The three vertices A, B, C (the original's order) and their colors,
  // through the mesh's block translated once.
  const plain::Region mesh(triangle);
  const plain::View pt(point, 12);
  uint32_t a, b, c;
  bool first_half = true;
  const plain::View tri(mesh, triangle, 8);
  if (tri.U16(6) != 0xFFFF) {
    const plain::View v2(mesh, tri.U16(4) * 12 + vertices, 12);
    const double pz = double(pt.F(8));
    const plain::View v0(mesh, tri.U16(0) * 12 + vertices, 12);
    const double px = double(pt.F(0));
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
  const uint32_t ca = plain::View(mesh, colors + 2 * a, 2).U16(0);
  const uint32_t cb = plain::View(mesh, colors + 2 * b, 2).U16(0);
  const uint32_t cc = plain::View(mesh, colors + 2 * c, 2).U16(0);
  const plain::View va(mesh, a * 12 + vertices, 12), vb(mesh, b * 12 + vertices, 12),
      vc(mesh, c * 12 + vertices, 12);
  const double ax = double(va.F(0)), az = double(va.F(8));
  const double bx = double(vb.F(0)), bz = double(vb.F(8));
  const double cx = double(vc.F(0)), cz = double(vc.F(8));
  const double pz = double(pt.F(8));
  const double px = double(pt.F(0));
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
  const plain::View o(out, 12);
  o.SetF(0, float(Fmuls(red, k)));
  o.SetF(4, float(Fmuls(green, k)));
  o.SetF(8, float(Fmuls(blue, k)));
}

uint32_t TrackMeshGroundHeight(uint32_t mesh, uint32_t point, uint32_t position,
                               uint32_t color, uint32_t normal, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820F7AA0 TrackMesh::GroundHeight");
  const uint32_t f = frame;
  const double one = Lfs(kOne);
  Stfs(f + 108, one);
  guest::StoreU32(f + 80, 0);
  guest::StoreU32(f + 84, 0);
  bool other_found = true;
  const double zero = Lfs(kZero);
  // The outputs, the point and the mesh's block translated once; the
  // original's loads and stores in their order through them.
  if (color != 0) {
    const plain::View c(color, 16);
    c.SetF(0, float(zero));
    c.SetF(4, float(zero));
    c.SetF(8, float(zero));
    c.SetF(12, float(one));
  }
  if (normal != 0) {
    const plain::View n(normal, 16);
    n.SetF(0, float(zero));
    n.SetF(8, float(zero));
    n.SetF(12, float(one));
    n.SetF(4, float(zero));
    n.SetF(4, float(one));
  }
  const uint32_t slice =
      uint32_t(int32_t(int16_t(TrackMeshFindTriangle(mesh, f + 80, f + 84, point, position))));
  if (int32_t(slice) == -1) {
    return uint32_t(-1);
  }
  uint32_t triangle = guest::LoadU32(f + 84);
  const uint32_t section = guest::LoadU32(f + 80);
  const plain::Region block(section);
  const plain::View sec(block, section, Section::kSize);
  const uint32_t vertex_offset = sec.U32(64);
  uint32_t v0 = plain::View(block, triangle, Triangle::kSize).U16(0) * 12 + vertex_offset + section;
  uint32_t kind = plain::View(block, triangle, Triangle::kSize).U8(9);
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
      v0 = plain::View(block, triangle, Triangle::kSize).U16(0) * 12 + vertex_offset + section;
    } else {
      other_found = false;
    }
  }
  const plain::View pt(point, 12);
  double height;
  const plain::View tri(block, triangle, Triangle::kSize);
  if (tri.U16(6) != 0xFFFF && (tri.U16(10) & 0x1) != 0) {
    height = TrackMeshQuadHeight(f + 96, section, triangle, point, f - 208);
  } else {
    TrackMeshTriangleNormal(f + 96, section, triangle, 0, 1, 2);
    const plain::View vertex(block, v0, 12);
    const double inverse = Fdivs(one, Lfs(f + 100));
    const double dx = Fsubs(double(vertex.F(0)), double(pt.F(0)));
    const double nx = Lfs(f + 96);
    const double dz = Fsubs(double(vertex.F(8)), double(pt.F(8)));
    const double nz = Lfs(f + 104);
    const double y = double(vertex.F(4));
    const double sx = Fmuls(inverse, nx);
    const double sz = Fmuls(inverse, nz);
    height = Fadds(Fmadds(dz, sz, Fmuls(sx, dx)), y);
  }
  height = Fadds(height, double(G::height_offset()));
  if (!other_found) {
    height = Fsubs(height, double(G::no_other_lowering()));
  }
  const double off = Fabs(Fsubs(double(pt.F(4)), height));
  if (!(off < double(G::catch_distance()))) {
    return uint32_t(-2);
  }
  pt.SetF(4, float(height));
  if (color != 0) {
    TrackMeshColorAt(color, point, triangle, sec.U32(64) + section, sec.U32(68) + section);
  }
  if (normal != 0) {
    Stfs(f + 108, one);
    NormalizeVector(f + 96, normal);
  }
  return kind;
}

uint32_t TrackCollisionGround(uint32_t result, uint32_t point, uint32_t position,
                              uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820FE8F8 TrackCollision::Ground");
  const uint32_t f = frame;
  const Result res(result);
  const Point pt(point);
  const Position pos(position);
  if (position == 0) {
    res.set_position(0);
    vl::Vec4Copy(res.normal_x_address(), G::up_address());
    vl::Vec4Copy(res.normal_copy_x_address(), G::up_address());
    CopyWord(pt.y_address(), res.depth_address());
    res.set_surface(0x04000000);
    return 1;
  }
  // The point copied to the frame, 0.5 higher.
  for (uint32_t i = 0; i < 16; i += 4) {
    guest::StoreU32(f + 80 + i, guest::LoadU32(point + i));
  }
  const bool same_x = double(pos.point_x()) == double(pt.x());
  Stfs(f + 84, Fadds(Lfs(f + 84), double(G::half())));
  uint32_t kind;
  if (same_x && double(pos.point_z()) == double(pt.z())) {
    CopyWord(pos.point_y_address(), f + 84);
    kind = uint32_t(int32_t(int16_t(pos.surface_kind())));
  } else {
    kind = TrackMeshGroundHeight(kMesh, f + 80, position, 0, pos.normal_x_address(), f - 240);
    CopyWord(f + 80, pos.point_x_address());
    CopyWord(f + 84, pos.point_y_address());
    CopyWord(f + 88, pos.point_z_address());
  }
  if (int32_t(kind) > -1) {
    pos.set_surface_kind(uint16_t(kind));
    res.set_position(position);
    CopyWord(pos.normal_x_address(), res.normal_x_address());
    CopyWord(pos.normal_y_address(), res.normal_y_address());
    CopyWord(pos.normal_z_address(), res.normal_z_address());
    vl::Vec4Copy(res.normal_copy_x_address(), res.normal_x_address());
    res.set_surface(kind);
    double height = Lfs(f + 84);
    if (int32_t(kind) == 4 || int32_t(kind) == 20) {
      height = Fadds(height, double(G::height_offset()));
    }
    res.set_depth(float(Fsubs(double(pt.y()), height)));
  } else {
    res.set_position(position);
    vl::Vec4Copy(res.normal_x_address(), G::up_address());
    vl::Vec4Copy(res.normal_copy_x_address(), G::up_address());
    CopyWord(kZero, res.depth_address());
    res.set_surface(0x04000000);
    CopyWord(pt.x_address(), pos.point_x_address());
    CopyWord(pt.y_address(), pos.point_y_address());
    CopyWord(pt.z_address(), pos.point_z_address());
  }
  return 1;
}

uint32_t TrackCollisionGroundCallback(uint32_t result, uint32_t point,
                                      uint32_t position, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820FEAB0 TrackCollision::GroundCallback");
  TrackCollisionGround(result, point, position, frame - 144);
  const Result res(result);
  res.set_surface(res.surface() & 0x80FFFFFF);
  return 1;
}

bool TrackCollisionGroundHits(uint32_t hits, uint32_t box, uint32_t frame,
                              uint32_t* count) {
  if (!co::IsBox(box)) {
    return false;
  }
  ITC_NATIVE_RUNNING("sub_820FEBD0 TrackCollision::GroundHits");
  const uint32_t f = frame;
  const int32_t room = int32_t(va::CollisionWorldWord60());
  *count = 0;
  const schema::CollisionHit hit(hits);
  const double zero = Lfs(kZero);
  Stfs(hit.depth_address(), zero);
  // The lower corners in the order 0, 2, 1, 3; the lowest against its
  // track position's last height (the cache word of its place in that
  // order).
  guest::StoreU32(f + 80, 0);
  guest::StoreU32(f + 84, 2);
  guest::StoreU32(f + 88, 1);
  guest::StoreU32(f + 92, 3);
  uint32_t lowest = 0;
  double below;
  {
    const uint32_t corner = co::BoxLowerCorner(box, 0);
    const uint32_t position = co::BoxCacheWord(box, 0);
    below = Fsubs(double(Point(corner).y()), double(Position(position).point_y()));
  }
  for (uint32_t k = 1; k < 4; k++) {
    const uint32_t corner = co::BoxLowerCorner(box, guest::LoadU32(f + 80 + 4 * k));
    const uint32_t position = co::BoxCacheWord(box, k);
    const double d =
        Fsubs(double(Point(corner).y()), double(Position(position).point_y()));
    if (below > d) {
      below = d;
      lowest = k;
    }
  }
  Stfs(f + 252, zero);
  Stfs(f + 268, zero);
  const uint32_t corner =
      co::BoxLowerCorner(box, guest::LoadU32(lowest * 4 + f + 80));
  co::BoxCacheWord(box, lowest);
  if (!(below < zero)) {
    return true;
  }
  const uint32_t position = co::BoxCacheWord(box, lowest);
  TrackCollisionGround(f + 224, corner, position, f - 144);
  const double depth = Fneg(Lfs(f + 224));
  if (!(depth > zero)) {
    return true;
  }
  hit.set_key(0);
  vl::Vec4Copy(hit.normal_address(), f + 240);
  vl::Vec4Copy(hit.push_address(), f + 256);
  Stfs(hit.depth_address(), Fsubs(double(G::small_epsilon()), Lfs(f + 224)));
  vl::Vec4Copy(hit.point_address(), corner);
  hit.set_surface_bits(guest::LoadU32(f + 272));
  if (room > 0) {
    *count = 1;
  }
  return true;
}

}  // namespace track_collision
