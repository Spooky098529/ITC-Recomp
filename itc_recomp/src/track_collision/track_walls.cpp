// The wall query's parts: the cells near a box, the hit records and the
// segments' crossing (docs/functions/collision-world.md): see
// track_collision.h.

#include "track_collision/track_collision.h"

#include "car_physics/float_ops.h"

#include "base/log.h"
#include "collision/collision.h"
#include "schema/car_physics.h"
#include "schema/collision_world.h"
#include "vehicle_accessors/vehicle_accessors.h"

namespace track_collision {

using namespace car_physics::ops;
namespace co = collision;
namespace va = vehicle_accessors;

namespace {

using G = schema::CollisionWorldGlobals;
using Query = schema::WallQuery;
using Point = schema::TrackQueryPoint;

uint32_t S16(uint32_t address) {
  return uint32_t(int32_t(int16_t(guest::LoadU16(address))));
}

}  // namespace

uint32_t WallQueryAddCell(uint32_t query, uint32_t cell, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820FC110 WallQuery::AddCell");
  const Query q(query);
  guest::StoreU32(frame + 28, cell);
  const int32_t count = int32_t(q.cell_count());
  if (count > 0) {
    const int32_t section = int32_t(S16(frame + 28));
    uint32_t at = q.cells_address();
    for (int32_t i = 0; i < int32_t(q.cell_count()); i++, at += 4) {
      if (int32_t(S16(at + 0)) == section &&
          int32_t(S16(at + 2)) == int32_t(S16(frame + 30))) {
        return 0;
      }
    }
  }
  guest::StoreU32(q.cells_address() + uint32_t(count) * 4, cell);
  q.set_cell_count(q.cell_count() + 1);
  return 1;
}

// On a guest query (the lifted originals' fallback paths): copied into a
// host query and back. The original's frame words aren't written.
bool WallQueryGatherCells(uint32_t query, uint32_t mesh, uint32_t frame,
                          uint32_t* count) {
  (void)frame;
  uint32_t box = 0;
  if (!co::CollisionShapeCurrent(Query(query).record().address, &box) || !co::IsBox(box)) {
    return false;
  }
  HostWallQuery q;
  LoadWallQuery(query, &q);
  const bool done = WallQueryGatherCells(q, mesh, count);
  StoreWallQuery(q, query);
  return done;
}

uint32_t WallQueryAddHit(uint32_t query, uint32_t surface) {
  ITC_NATIVE_RUNNING("sub_820FC2E0 WallQuery::AddHit");
  const Query q(query);
  const uint32_t room = va::CollisionWorldWord60();
  const uint32_t count = q.hit_count();
  const uint32_t index = int32_t(room) > int32_t(count) ? count : room - 1;
  const schema::CollisionHit record(index * 80 + q.hits().address);
  if (int32_t(room) > int32_t(count)) {
    q.set_hit_count(count + 1);
  }
  record.set_key(q.hit_wall());
  CopyWord(q.time_address(), record.time_address());
  const double scale = double(G::hit_depth_scale());
  Stfs(record.depth_address(), Fmuls(double(q.hit_depth()), scale));
  const double depth2 = double(q.hit_depth_again());
  record.set_surface_bits(surface);
  Stfs(record.depth_2_address(), Fmuls(depth2, scale));
  for (uint32_t i = 0; i < 12; i += 4) {
    CopyWord(q.hit_point_x_address() + i, record.point_address() + i);
  }
  for (uint32_t i = 0; i < 12; i += 4) {
    CopyWord(q.hit_normal_x_address() + i, record.normal_address() + i);
  }
  for (uint32_t i = 0; i < 12; i += 4) {
    CopyWord(q.hit_push_x_address() + i, record.push_address() + i);
  }
  return room;
}

void LoadWallQuery(uint32_t address, HostWallQuery* q) {
  const plain::View v(address, Query::kSize);
  auto vec = [&](uint32_t o, HostVec4* to) {
    to->x = v.F(o + 0);
    to->y = v.F(o + 4);
    to->z = v.F(o + 8);
    to->w = v.F(o + 12);
  };
  q->hit_count = v.U32(0);
  q->time = v.F(4);
  q->hits = v.U32(8);
  q->record = v.U32(12);
  vec(16, &q->wall_a);
  vec(32, &q->wall_b);
  vec(48, &q->hit_point);
  vec(64, &q->hit_normal);
  vec(80, &q->hit_push);
  q->hit_depth = v.F(96);
  q->hit_depth_again = v.F(100);
  q->hit_wall = v.U32(104);
  q->cell_count = v.U32(108);
  for (uint32_t i = 0; i < 128; i++) {
    q->cells[i] = v.U32(112 + 4 * i);
  }
  q->walls_tested = v.U32(624);
  for (uint32_t i = 0; i < 384; i++) {
    q->walls[i] = v.U16(628 + 2 * i);
  }
  vec(1408, &q->direction);
  vec(1424, &q->negated);
  vec(1440, &q->normal);
  q->span_a = v.F(1456);
  q->span_b = v.F(1460);
  q->normal_distance = v.F(1464);
}

void StoreWallQuery(const HostWallQuery& q, uint32_t address) {
  const plain::View v(address, Query::kSize);
  auto vec = [&](uint32_t o, const HostVec4& from) {
    v.SetF(o + 0, from.x);
    v.SetF(o + 4, from.y);
    v.SetF(o + 8, from.z);
    v.SetF(o + 12, from.w);
  };
  v.SetU32(0, q.hit_count);
  v.SetF(4, q.time);
  v.SetU32(8, q.hits);
  v.SetU32(12, q.record);
  vec(16, q.wall_a);
  vec(32, q.wall_b);
  vec(48, q.hit_point);
  vec(64, q.hit_normal);
  vec(80, q.hit_push);
  v.SetF(96, q.hit_depth);
  v.SetF(100, q.hit_depth_again);
  v.SetU32(104, q.hit_wall);
  v.SetU32(108, q.cell_count);
  for (uint32_t i = 0; i < 128; i++) {
    v.SetU32(112 + 4 * i, q.cells[i]);
  }
  v.SetU32(624, q.walls_tested);
  for (uint32_t i = 0; i < 384; i++) {
    v.SetU16(628 + 2 * i, q.walls[i]);
  }
  vec(1408, q.direction);
  vec(1424, q.negated);
  vec(1440, q.normal);
  v.SetF(1456, q.span_a);
  v.SetF(1460, q.span_b);
  v.SetF(1464, q.normal_distance);
}

// The original keeps the cell at its caller's frame + 28 and compares its
// halfwords, sign-extended (+28 the section, +30 the slice), with each
// listed cell's. The list never holds more than 36 (GatherCells adds at
// most 9 a corner, for 4 corners), within its room for 128.
uint32_t WallQueryAddCell(HostWallQuery& q, uint32_t cell) {
  ITC_NATIVE_RUNNING("sub_820FC110 WallQuery::AddCell");
  const int32_t count = int32_t(q.cell_count);
  if (count > 0) {
    const int32_t section = int16_t(uint16_t(cell >> 16));
    const int32_t slice = int16_t(uint16_t(cell));
    for (int32_t i = 0; i < int32_t(q.cell_count); i++) {
      const uint32_t listed = q.cells[i];
      if (int32_t(int16_t(uint16_t(listed >> 16))) == section &&
          int32_t(int16_t(uint16_t(listed))) == slice) {
        return 0;
      }
    }
  }
  q.cells[count] = cell;
  q.cell_count = q.cell_count + 1;
  return 1;
}

// The original's frame words +80 and +84 (the cell with its slice one
// after and one before) and +88 (a link's cell) as values.
bool WallQueryGatherCells(HostWallQuery& q, uint32_t mesh, uint32_t* count) {
  ITC_NATIVE_RUNNING("sub_820FC188 WallQuery::GatherCells");
  uint32_t box = 0;
  if (!co::CollisionShapeCurrent(q.record, &box) || !co::IsBox(box)) {
    return false;
  }
  // Half the corner count (srawi, addze): the lower corners.
  const uint32_t corners = uint32_t(int32_t(co::BoxCornerCount()) / 2);
  q.cell_count = 0;
  for (uint32_t i = 0; i < corners; i++) {
    const schema::TrackPosition position(co::BoxCacheWord(box, i));
    if (WallQueryAddCell(q, position.cell()) == 0) {
      continue;
    }
    // The slices before and after it, and the cells the section's links
    // lead to from it or them.
    const uint32_t cell = position.cell();
    // The mesh's records from its host copy (track_collision.h).
    const uint32_t table = plain::MeshSectionTable(mesh);
    const plain::MeshSection section(plain::MeshU32(uint32_t(int32_t(int16_t(position.section()))) * 4 + table));
    const int32_t after = int16_t(uint16_t(cell) + 1);
    const int32_t before = int16_t(uint16_t(cell) - 1);
    const uint32_t high = cell & 0xFFFF0000u;
    if (after < int32_t(int16_t(section.slice_count()))) {
      WallQueryAddCell(q, high | uint16_t(after));
    }
    if (before >= 0) {
      WallQueryAddCell(q, high | uint16_t(before));
    }
    for (uint32_t k = 0; k < 6; k++) {
      const plain::MeshLink link(section.links_address() + 6 * k);
      const int32_t from = int32_t(int16_t(link.from_slice()));
      if (from == -1) {
        continue;
      }
      if (from == int32_t(int16_t(position.slice())) || from == after || from == before) {
        const uint32_t to_section = link.section();
        const uint32_t to_slice = link.slice();
        WallQueryAddCell(q, (uint32_t(uint16_t(to_section)) << 16) | uint16_t(to_slice));
      }
    }
  }
  *count = q.cell_count;
  return true;
}

uint32_t WallQueryAddHit(HostWallQuery& q, uint32_t surface) {
  ITC_NATIVE_RUNNING("sub_820FC2E0 WallQuery::AddHit");
  const uint32_t room = va::CollisionWorldWord60();
  const uint32_t count = q.hit_count;
  const uint32_t index = int32_t(room) > int32_t(count) ? count : room - 1;
  const schema::CollisionHit record(index * 80 + q.hits);
  if (int32_t(room) > int32_t(count)) {
    q.hit_count = count + 1;
  }
  record.set_key(q.hit_wall);
  vector_library::StoreWord(record.time_address(), std::bit_cast<uint32_t>(q.time));
  const double scale = double(G::hit_depth_scale());
  Stfs(record.depth_address(), Fmuls(double(q.hit_depth), scale));
  const double depth2 = double(q.hit_depth_again);
  record.set_surface_bits(surface);
  Stfs(record.depth_2_address(), Fmuls(depth2, scale));
  auto copy = [](const HostVec4& from, uint32_t to) {
    vector_library::StoreWord(to + 0, std::bit_cast<uint32_t>(from.x));
    vector_library::StoreWord(to + 4, std::bit_cast<uint32_t>(from.y));
    vector_library::StoreWord(to + 8, std::bit_cast<uint32_t>(from.z));
  };
  copy(q.hit_point, record.point_address());
  copy(q.hit_normal, record.normal_address());
  copy(q.hit_push, record.push_address());
  return room;
}

uint32_t SegmentsIntersect2D(uint32_t points, uint32_t out) {
  const schema::TrackSegments segments(points);
  const Point a = segments.a(), b = segments.b();
  const Point c = segments.c(), d = segments.d();
  float ox = 0, oz = 0;
  if (SegmentsIntersect2D(a.x(), a.z(), b.x(), b.z(), c.x(), c.z(), d.x(), d.z(), &ox, &oz) ==
      0) {
    return 0;
  }
  const Point o(out);
  o.set_x(ox);
  o.set_z(oz);
  return 1;
}

uint32_t SegmentsIntersect2D(float pax, float paz, float pbx, float pbz, float pcx, float pcz,
                             float pdx, float pdz, float* ox, float* oz) {
  ITC_NATIVE_RUNNING("sub_820FC658 Segments::Intersect2D");
  // The bounds in x, then in z: a-b wholly on one side of c-d.
  auto apart = [&](bool z) {
    const double pa = double(z ? paz : pax), pb = double(z ? pbz : pbx),
                 pc = double(z ? pcz : pcx), pd = double(z ? pdz : pdx);
    if (pa < pb) {
      if (pa > pc && pa > pd) {
        return true;
      }
      return pb < pc && pb < pd;
    }
    if (pa < pc && pa < pd) {
      return true;
    }
    return pb > pc && pb > pd;
  };
  if (apart(false) || apart(true)) {
    return 0;
  }
  double ax = double(pax), bx = double(pbx), cx = double(pcx);
  double az = double(paz), bz = double(pbz), cz = double(pcz);
  double dx = double(pdx), dz = double(pdz);
  // The sides: c and d on one side of a-b, a and b on one side of c-d.
  {
    const double abz = Fsubs(az, bz);
    const double acx = Fsubs(ax, cx);
    const double adx = Fsubs(ax, dx);
    const double abx = Fsubs(ax, bx);
    const double caz = Fsubs(cz, az);
    const double daz = Fsubs(dz, az);
    const double t = Fmuls(acx, abz);
    const double u = Fmuls(adx, abz);
    const double side_c = Fmadds(caz, abx, t);
    const double side_d = Fmadds(daz, abx, u);
    if (Fmuls(side_d, side_c) > Lfs(kZero)) {
      return 0;
    }
  }
  const double zero = Lfs(kZero);
  {
    const double cdz = Fsubs(cz, dz);
    const double cdx = Fsubs(cx, dx);
    const double t = Fmuls(Fsubs(cx, bx), cdz);
    const double u = Fmuls(Fsubs(cx, ax), cdz);
    const double side_b = Fmadds(Fsubs(bz, cz), cdx, t);
    const double side_a = Fmadds(Fsubs(az, cz), cdx, u);
    if (Fmuls(side_b, side_a) > zero) {
      return 0;
    }
  }
  // Worked out around the four points' mean.
  const double quarter = double(G::quarter());
  const double mx = Fmuls(Fadds(Fadds(Fadds(dx, cx), bx), ax), quarter);
  const double mz = Fmuls(Fadds(Fadds(Fadds(dz, cz), bz), az), quarter);
  ax = Fsubs(ax, mx);
  bz = Fsubs(bz, mz);
  bx = Fsubs(bx, mx);
  cx = Fsubs(cx, mx);
  dx = Fsubs(dx, mx);
  az = Fsubs(az, mz);
  dz = Fsubs(dz, mz);
  cz = Fsubs(cz, mz);
  const double t = Fmuls(bz, ax);
  const double abx = Fsubs(ax, bx);
  const double cdx = Fsubs(cx, dx);
  const double baz = Fsubs(bz, az);
  const double u = Fmuls(dz, cx);
  const double dcz = Fsubs(dz, cz);
  const double cross_ab = Fmsubs(bx, az, t);
  const double cross_cd = Fmsubs(dx, cz, u);
  const double denominator = Fmsubs(cdx, baz, Fmuls(dcz, abx));
  if (denominator == zero) {
    return 0;
  }
  const double v = Fmuls(cdx, cross_ab);
  const double inverse = Fdivs(Lfs(kOne), denominator);
  const double w = Fmuls(cross_cd, baz);
  const double nx = Fmsubs(cross_cd, abx, v);
  const double nz = Fmsubs(dcz, cross_ab, w);
  *ox = float(Fmadds(nx, inverse, mx));
  *oz = float(Fmadds(nz, inverse, mz));
  return 1;
}

}  // namespace track_collision
