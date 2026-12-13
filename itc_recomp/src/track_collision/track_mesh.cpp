// The track's collision mesh and route: their lifetime and the mesh's
// lookups (docs/functions/collision-world.md): see track_collision.h.

#include "track_collision/track_collision.h"

#include "guest.h"

#include "base/log.h"
#include "car_physics/car_physics.h"
#include "car_physics/float_ops.h"
#include "collision/collision.h"
#include "memory/c_runtime_heap.h"
#include "memory/heap.h"
#include "schema/collision_world.h"
#include "schema/race_states.h"
#include "schema/track_route.h"
#include "track_route/file_words.h"

#include <memory>
#include <mutex>
#include <vector>

namespace track_collision {

namespace plain {
std::atomic<const HostMesh*> g_host_mesh{nullptr};
}  // namespace plain

using namespace car_physics::ops;

namespace {

using G = schema::CollisionWorldGlobals;
using Mesh = schema::TrackMesh;
using Scratch = schema::TrackMeshScratch;

// VirtualAlloc(0, size, MEM_COMMIT | MEM_NOZERO, PAGE_READWRITE) as the
// adapter in src/hooks/heap.cpp answers it.
uint32_t AllocPages(uint32_t size) {
  return memory::AllocPages(size, 4096);
}

// The copy replaced or dropped last, kept until the next change: a reader
// on another thread holds a copy only for one access, so the one before it
// is deleted then. Published under the lock.
std::mutex g_host_mesh_lock;
const plain::HostMesh* g_host_mesh_retired = nullptr;

void PublishHostMesh(const plain::HostMesh* copy) {
  const std::lock_guard lock(g_host_mesh_lock);
  const plain::HostMesh* old = plain::g_host_mesh.exchange(copy, std::memory_order_acq_rel);
  delete g_host_mesh_retired;
  g_host_mesh_retired = old;
}

// The copy of the mesh file made in host order (track_collision.h,
// plain::HostMesh): the file's bytes copied, then each field a native
// reader reads swapped in place, once (a field whose bytes another record
// already claimed is left as that one swapped it). The record counts and
// indices are read from the file itself (the 360's order); a record or
// field past the file's end is left out.
class HostMeshBuilder {
 public:
  HostMeshBuilder(uint32_t base, const uint8_t* file, uint8_t* copy, uint32_t size)
      : base_(base), file_(file), copy_(copy), size_(size), claimed_(size, 0) {}

  void Build() {
    const uint32_t count = Word(base_ + 0);
    Swap(base_ + 0, 4);
    Swap(base_ + 4, 4);
    const uint32_t table = Word(base_ + 4);
    for (uint32_t i = 0; i < count && In(table + 4 * i, 4); i++) {
      Swap(table + 4 * i, 4);
      Section(Word(table + 4 * i));
    }
  }

 private:
  bool In(uint32_t address, uint32_t n) const {
    const uint32_t offset = address - base_;
    return offset < size_ && size_ - offset >= n;
  }
  // The file's (360-order) values.
  uint32_t Word(uint32_t address) const {
    return In(address, 4) ? plain::U32At(file_ + (address - base_)) : 0;
  }
  uint32_t Half(uint32_t address) const {
    return In(address, 2) ? plain::U16At(file_ + (address - base_)) : 0;
  }
  // The field of `width` bytes (2 or 4) at `address` swapped in the copy,
  // unless out of the file or claimed.
  void Swap(uint32_t address, uint32_t width) {
    if (!In(address, width)) {
      return;
    }
    const uint32_t offset = address - base_;
    for (uint32_t k = 0; k < width; k++) {
      if (claimed_[offset + k]) {
        return;
      }
    }
    for (uint32_t k = 0; k < width; k++) {
      claimed_[offset + k] = 1;
    }
    uint8_t* p = copy_ + offset;
    if (width == 4) {
      const uint32_t v = plain::U32At(p);
      std::memcpy(p, &v, 4);
    } else {
      const uint16_t v = plain::U16At(p);
      std::memcpy(p, &v, 2);
    }
  }
  // A vertex (x, y, z) and, for a triangle's, its color.
  void Vertex(uint32_t vertices, uint32_t colors, uint32_t index, bool color) {
    const uint32_t v = vertices + 12 * index;
    Swap(v + 0, 4);
    Swap(v + 4, 4);
    Swap(v + 8, 4);
    if (color) {
      Swap(colors + 2 * index, 2);
    }
  }
  void Section(uint32_t s) {
    if (!In(s, plain::MeshSection::kSize)) {
      return;
    }
    // The header: the slice count, the outline's offset, the six links'
    // halfwords; the bounds and the five offsets.
    for (uint32_t o = 0; o < 40; o += 2) {
      Swap(s + o, 2);
    }
    for (uint32_t o = 40; o < 84; o += 4) {
      Swap(s + o, 4);
    }
    const int32_t slice_count = int16_t(Half(s + 0));
    const uint32_t outline = Half(s + 2) + s;
    const uint32_t vertices = Word(s + 64) + s;
    const uint32_t colors = Word(s + 68) + s;
    const uint32_t slices = Word(s + 72) + s;
    const uint32_t triangles = Word(s + 76) + s;
    const uint32_t walls = Word(s + 80) + s;
    for (int32_t j = 0; j < slice_count; j++) {
      const uint32_t slice = slices + 28 * uint32_t(j);
      if (!In(slice, plain::MeshSlice::kSize)) {
        break;
      }
      // The triangle count and first, the wall count and first, the
      // corners, the kind; the height.
      for (uint32_t o : {0u, 2u, 4u, 6u, 12u, 14u, 16u, 18u, 24u}) {
        Swap(slice + o, 2);
      }
      Swap(slice + 20, 4);
      // The triangles (halfwords +0 to +6 the vertices, +10 the flags; the
      // byte +9 the surface kind) and their vertices and colors.
      const uint32_t first_triangle = Half(slice + 2);
      const uint32_t triangle_count = Half(slice + 0);
      for (uint32_t t = 0; t < triangle_count; t++) {
        const uint32_t triangle = triangles + 12 * (first_triangle + t);
        if (!In(triangle, 12)) {
          break;
        }
        for (uint32_t o : {0u, 2u, 4u, 6u, 10u}) {
          Swap(triangle + o, 2);
        }
        for (uint32_t k = 0; k < 4; k++) {
          const uint32_t index = Half(triangle + 2 * k);
          if (k == 3 && index == 0xFFFF) {
            break;
          }
          Vertex(vertices, colors, index, true);
        }
      }
      // The walls (halfwords +0 and +2 the vertices, +4 the kind) and their
      // vertices.
      const uint32_t first_wall = Half(slice + 6);
      const uint32_t wall_count = Half(slice + 4);
      for (uint32_t w = 0; w < wall_count; w++) {
        const uint32_t wall = walls + 8 * (first_wall + w);
        if (!In(wall, 6)) {
          break;
        }
        Swap(wall + 0, 2);
        Swap(wall + 2, 2);
        Swap(wall + 4, 2);
        Vertex(vertices, colors, Half(wall + 0), false);
        Vertex(vertices, colors, Half(wall + 2), false);
      }
      // The outline's corners (x, z): 3 when +18 is 0xFFFF, else 4.
      const uint32_t corners = Half(slice + 18) == 0xFFFF ? 3 : 4;
      for (uint32_t k = 0; k < corners; k++) {
        const uint32_t point = Half(slice + 12 + 2 * k) * 8 + outline;
        Swap(point + 0, 4);
        Swap(point + 4, 4);
      }
    }
  }

  uint32_t base_;
  const uint8_t* file_;
  uint8_t* copy_;
  uint32_t size_;
  std::vector<uint8_t> claimed_;
};

// The host copy dropped: the mesh's readers read the blob through guest.h.
void ForgetHostMesh() {
  PublishHostMesh(nullptr);
}

// The host copy of the file at `file` (the blob from there to its end),
// after OnLoaded's relocation, in place of any copy before. Not a blob: no
// copy.
void MakeHostMesh(uint32_t file) {
  uint32_t left = 0;
  const uint8_t* bytes = memory::BlobPointer(file, &left);
  plain::HostMesh* copy = nullptr;
  if (bytes != nullptr && left >= 8) {
    copy = new plain::HostMesh;
    copy->base = file;
    copy->size = left;
    copy->bytes = std::make_unique<uint8_t[]>(left);
    std::memcpy(copy->bytes.get(), bytes, left);
    HostMeshBuilder(file, bytes, copy->bytes.get(), left).Build();
  }
  PublishHostMesh(copy);
}

}  // namespace

void TrackMeshForgetHostCopy() {
  ForgetHostMesh();
}

uint32_t TrackMeshInitScratch(uint32_t scratch) {
  ITC_NATIVE_RUNNING("sub_820F6898 TrackMesh::InitScratch");
  const Scratch s(scratch);
  s.set_zero(0);
  const uint32_t block = AllocPages(8192);
  s.set_block(block);
  return block;
}

uint32_t TrackMeshPrepare(uint32_t mesh) {
  ITC_NATIVE_RUNNING("sub_820F68E8 TrackMesh::Prepare");
  ForgetHostMesh();
  const Mesh m(mesh);
  m.set_state(1);
  m.set_file(0);
  const uint32_t scratch = AllocPages(8);
  m.set_scratch(scratch);
  return TrackMeshInitScratch(scratch);
}

bool TrackMeshFreeable(uint32_t mesh) {
  const Mesh m(mesh);
  const uint32_t scratch = m.scratch().address;
  const uint32_t file = m.file().address;
  return !((scratch != 0 && (!memory::IsPages(scratch) ||
                             !memory::IsPages(Scratch(scratch).block()))) ||
           (file != 0 && !memory::IsPages(file)));
}

bool TrackMeshFree(uint32_t mesh, uint32_t* r3) {
  ITC_NATIVE_RUNNING("sub_820F6940 TrackMesh::Free");
  if (!TrackMeshFreeable(mesh)) {
    return false;
  }
  ForgetHostMesh();
  const Mesh m(mesh);
  const uint32_t scratch = m.scratch().address;
  if (scratch != 0) {
    memory::FreePages(Scratch(scratch).block());
    memory::FreePages(m.scratch().address);
    m.set_scratch(0);
  }
  const uint32_t loaded = m.file().address;
  *r3 = loaded;
  if (loaded != 0) {
    *r3 = memory::FreePages(loaded) ? 1 : 0;
    m.set_file(0);
  }
  return true;
}

void TrackMeshOnLoaded(uint32_t mesh) {
  ITC_NATIVE_RUNNING("sub_820F69B0 TrackMesh::OnLoaded");
  const Mesh m(mesh);
  const schema::TrackMeshFile f = m.file();
  const uint32_t file = f.address;
  const uint32_t count = f.section_count();
  f.set_sections(f.sections() + file);
  // The count read again after each entry (unsigned).
  if (count != 0) {
    uint32_t i = 0;
    do {
      const uint32_t entry = f.sections() + 4 * i;
      guest::StoreU32(entry, guest::LoadU32(entry) + file);
      i++;
    } while (i < f.section_count());
  }
  // The file in host order for the native readers (track_collision.h).
  MakeHostMesh(file);
  m.set_state(2);
}

uint32_t TrackMeshSliceKind(uint32_t mesh, uint32_t position) {
  ITC_NATIVE_RUNNING("sub_820F6A08 TrackMesh::SliceKind");
  // The mesh file's words from its host copy.
  const uint32_t file = Mesh(mesh).file().address;
  const schema::TrackPosition p(position);
  const int32_t section_index = int16_t(p.section());
  const int32_t slice = int16_t(p.slice());
  const uint32_t section =
      plain::MeshU32(uint32_t(section_index) * 4 + plain::MeshU32(file + 4));
  return plain::MeshSlice(uint32_t(slice) * 28 + plain::MeshSection(section).slices() + section)
      .kind();
}

void TrackRoutePrepare(uint32_t route) {
  ITC_NATIVE_RUNNING("sub_820F8600 TrackRoute::Prepare");
  track_route::FileCopyDrop();  // the file's host-order copy goes with it
  const schema::TrackRoute r(route);
  r.set_state(1);
  r.set_file(0);
}

bool TrackRouteFreeable(uint32_t route) {
  return memory::IsPages(schema::TrackRoute(route).file().address);
}

bool TrackRouteFree(uint32_t route, uint32_t* r3) {
  ITC_NATIVE_RUNNING("sub_820F8618 TrackRoute::Free");
  if (!TrackRouteFreeable(route)) {
    return false;
  }
  track_route::FileCopyDrop();  // the file's host-order copy goes with it
  const schema::TrackRoute r(route);
  r.set_state(0);
  *r3 = memory::FreePages(r.file().address) ? 1 : 0;
  r.set_file(0);
  return true;
}

void TrackRouteOnLoaded(uint32_t route) {
  ITC_NATIVE_RUNNING("sub_820F9050 TrackRoute::OnLoaded");
  const schema::TrackRoute r(route);
  const uint32_t file = r.file().address;
  const schema::TrackRouteFile f(file);
  // Offsets made pointers: the tables at +12 (count +0) and +16 (count
  // +4), each count read again after each entry (unsigned), and the 12
  // words at +20.
  auto relocate = [&](uint32_t table, uint32_t count_at) {
    const uint32_t count = guest::LoadU32(count_at);
    guest::StoreU32(table, guest::LoadU32(table) + file);
    if (count == 0) {
      return;
    }
    uint32_t i = 0;
    do {
      const uint32_t entry = guest::LoadU32(table) + 4 * i;
      guest::StoreU32(entry, guest::LoadU32(entry) + file);
      i++;
    } while (i < guest::LoadU32(count_at));
  };
  relocate(f.sections_address(), f.section_count_address());
  relocate(f.corners_address(), f.count_4_address());
  // The route bit tables' word (+20): a pointer to 12 words.
  const uint32_t bit_tables = f.route_bit_tables_address();
  guest::StoreU32(bit_tables, guest::LoadU32(bit_tables) + file);
  for (uint32_t k = 0; k < 48; k += 4) {
    const uint32_t entry = guest::LoadU32(bit_tables) + k;
    guest::StoreU32(entry, guest::LoadU32(entry) + file);
  }
  // For each of the race's route bits (the race data's +24) set, the
  // listed entries' +148 raised or +152 lowered to its values.
  const uint32_t bits = G::race_data().drawn_entries_address();
  for (uint32_t k = 0; k < 12; k++) {
    if ((guest::LoadU32(bits + (k >> 5) * 4) & (1u << (k & 31))) == 0) {
      continue;
    }
    const uint32_t list = guest::LoadU32(guest::LoadU32(bit_tables) + 4 * k);
    if (guest::LoadU16(list + 0) == 0) {
      continue;
    }
    uint32_t item = list + 8;
    for (int32_t i = 0; i < int32_t(guest::LoadU16(list + 0)); i++, item += 8) {
      const int32_t index = int16_t(guest::LoadU16(item - 4));
      const int32_t entry_index = int16_t(guest::LoadU16(item - 2));
      if (index < 0 || entry_index < 0) {
        continue;
      }
      const uint32_t raise = guest::LoadU16(list + 2);
      const double value = Lfs(item + 0);
      const schema::TrackRouteSlice entry(guest::LoadU32(uint32_t(index) * 4 + f.sections()) +
                    uint32_t(entry_index) * 84 + 124);
      if (raise == 0) {
        if (value > Lfs(entry.raised_address())) {
          Stfs(entry.raised_address(), value);
        }
      } else if (value < Lfs(entry.lowered_address())) {
        Stfs(entry.lowered_address(), value);
      }
    }
  }
  // The route's +4: the sum of the first halfwords of the +12 entries.
  r.set_slice_total(0);
  const schema::TrackRouteFile file2 = r.file();
  for (int32_t i = 0; i < int32_t(r.file().section_count()); i++) {
    const schema::TrackRouteSection section(guest::LoadU32(((uint32_t(i) << 2) & 0x3FFFC) + file2.sections()));
    r.set_slice_total(uint32_t(int32_t(int16_t(section.slice_count()))) + r.slice_total());
  }
  // The file is written no more: its host-order copy for the native readers
  // (track_route/file_words.h), published before the state says loaded.
  track_route::FileCopyMake(r.file().address);
  r.set_state(2);
}

bool TrackCollisionUnload() {
  ITC_NATIVE_RUNNING("sub_820FEFB0 TrackCollision::Unload");
  const uint32_t object = G::collision_object().address;
  // Everything it frees checked first (a block that isn't the layer's: the
  // original, whose frees take their error paths).
  if (!car_physics::CollisionWorldDestroyable() || !TrackMeshFreeable(kMesh) ||
      !TrackRouteFreeable(kRoute) || !collision::Deletable(object)) {
    return false;
  }
  car_physics::CollisionWorldDestroy();
  uint32_t r3 = 0;
  TrackMeshFree(kMesh, &r3);
  TrackRouteFree(kRoute, &r3);
  memory::crt::OperatorDelete(G::collision_object().address);
  return true;
}

}  // namespace track_collision
