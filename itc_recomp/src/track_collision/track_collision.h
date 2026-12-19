// The collision world's owner and the track's collision as plain C++ (B7 in
// docs/archived_docs/rexglue-removal.md; the functions are in
// docs/functions/collision-world.md): the track's collision mesh (at
// 0x826C5B1C) and route (0x826C5B10), the track positions, the ground and
// wall queries the collision world calls, and the world's reset and tick.
// The mesh, the positions and the world are guest data shared with the
// recompiled code, so these work on guest memory, with the originals' loads
// and stores in their order and their arithmetic step for step
// (src/car_physics/float_ops.h), so the results are the translated code's
// bit for bit. Temporaries the originals keep on their stack go at the same
// offsets of `frame` (the original's r1 after its stwu, guest memory).
// Flush-to-zero off on entry (the adapters' job); the collision shapes',
// the car physics' and the vector library's plain C++ is called directly.
// Built with -ffp-model=strict and -ffp-contract=off (CMakeLists.txt).
// Adapters: src/hooks/collision_world.cpp.

#pragma once

#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>

#include "car_physics/car_physics.h"
#include "car_physics/vehicle_host.h"
#include "guest.h"
#include "memory/handles.h"
#include "schema/collision_world.h"
#include "vehicle_accessors/vectors.h"

#include <simde/x86/sse2.h>

namespace track_collision {

// --- Typed access to plain memory (shared with track_route and
// track_zones). The mesh's and the route's files are blobs, the queries'
// temporaries the calling thread's stack (a blob too): each guest::Load*
// and Store* finds the block an address is in before its byte swap, so the
// hot loops translate an object (or the whole block holding the mesh) once
// and read its fields through the host pointer, one swap a scalar. The
// bytes are the same ones guest.h reaches; where a range isn't plain (a
// typed host object's handle, or a range leaving its block), the guest.h
// loads and stores run as before. ---
namespace plain {

// The host bytes of [address, address + size) when they lie in one plain
// block (a blob, the heap, the image, the physical memory, the calling
// thread's stack), else nullptr. Blobs first, through the inline table
// (the stacks are blobs too), before guest::PlainRange's out-of-line part.
// A typed host object's range that only its bytes fields cover is in the
// guest's order too: plain. (The vehicles' track positions, +5232 and +5328,
// were such a range from wave C until the track position follow-up made
// them host order: their readers take Pos below.)
inline uint8_t* Bytes(uint32_t address, uint32_t size) {
  if (memory::IsHandle(address)) {
    if (uint8_t* p = memory::BlobBytes(address, size)) {
      return p;
    }
    bool host_order = false;
    uint8_t* p = vector_library::HostObjectBytes(address, size, &host_order);
    return p && !host_order ? p : nullptr;
  }
  return guest::PlainRange(address, size);
}

inline uint32_t U32At(const uint8_t* p) {
  uint32_t v;
  std::memcpy(&v, p, 4);
  return __builtin_bswap32(v);
}
inline uint16_t U16At(const uint8_t* p) {
  uint16_t v;
  std::memcpy(&v, p, 2);
  return __builtin_bswap16(v);
}
inline float FloatAt(const uint8_t* p) {
  return std::bit_cast<float>(U32At(p));
}
inline void StoreU32At(uint8_t* p, uint32_t value) {
  const uint32_t v = __builtin_bswap32(value);
  std::memcpy(p, &v, 4);
}
inline void StoreU16At(uint8_t* p, uint16_t value) {
  const uint16_t v = __builtin_bswap16(value);
  std::memcpy(p, &v, 2);
}

// The host bytes of `width` bytes at a blob's address (the mesh's and the
// route's files), through the blob table read inline, or nullptr (not a
// blob, or past its end). memory::BlobBytes' check, written here so it is
// inlined at these hot reads (guest.h's HandleBytes is left out of line on
// purpose, as inlining it into every load grew the code; 2026-12-06).
[[gnu::always_inline]] inline const uint8_t* BlobAt(uint32_t address, uint32_t width) {
  if (memory::IsHandle(address) && memory::g_blob_spans) {
    const memory::BlobSpan& b =
        memory::g_blob_spans[(address - memory::kHandlesStart) / memory::kHandleGranule];
    const uint32_t offset = address - b.start;
    if (b.bytes && offset < b.size && b.size - offset >= width) [[likely]] {
      return b.bytes + offset;
    }
  }
  return nullptr;
}
// A word, halfword or float as guest::LoadU32, LoadU16 and LoadFloat give
// it: a blob's read in place (BlobAt; the bytes guest.h's handle path reads
// through HandleBytes), anything else through guest.h.
[[gnu::always_inline]] inline uint32_t LoadU32(uint32_t address) {
  if (const uint8_t* p = BlobAt(address, 4)) [[likely]] {
    return U32At(p);
  }
  return guest::LoadU32(address);
}
[[gnu::always_inline]] inline uint16_t LoadU16(uint32_t address) {
  if (const uint8_t* p = BlobAt(address, 2)) [[likely]] {
    return U16At(p);
  }
  return guest::LoadU16(address);
}
[[gnu::always_inline]] inline uint8_t LoadU8(uint32_t address) {
  if (const uint8_t* p = BlobAt(address, 1)) [[likely]] {
    return *p;
  }
  return guest::LoadU8(address);
}
[[gnu::always_inline]] inline float LoadFloat(uint32_t address) {
  return std::bit_cast<float>(LoadU32(address));
}

// --- The mesh file in host order (the host-order plan's wave B). The file
// stays a blob in the 360's byte order (the wall query's lifted fallbacks,
// GatherCells' and TestCell's originals, read it so); TrackMesh::OnLoaded
// makes a copy of it in host memory with every field the native readers
// read (the section table, the sections, their slices, the triangles and
// walls the slices list, the vertices, colors and outline points those
// reference) in host order, each field once, at the same offsets. The
// readers below reach the mesh's addresses in the copy with a subtraction
// and a compare, no swap; an address outside it (no copy: before OnLoaded,
// after TrackMesh::Free) is read from the blob through guest.h as before.
// The mesh isn't written after OnLoaded. ---
struct HostMesh {
  uint32_t base = 0;  // the file's address
  uint32_t size = 0;
  std::unique_ptr<uint8_t[]> bytes;
};
// The copy of the loaded file, or nullptr. Made on the thread running
// OnLoaded (Archive::Load's callback; release), read on the main thread; a
// copy replaced or dropped is deleted only at the change after
// (src/track_collision/track_mesh.cpp), as the route file's copy is.
extern std::atomic<const HostMesh*> g_host_mesh;

// The copy's bytes of [address, address + n), or nullptr.
[[gnu::always_inline]] inline const uint8_t* MeshBytes(uint32_t address, uint32_t n) {
  const HostMesh* mesh = g_host_mesh.load(std::memory_order_acquire);
  if (mesh == nullptr) {
    return nullptr;
  }
  const uint32_t offset = address - mesh->base;
  if (offset < mesh->size && mesh->size - offset >= n) [[likely]] {
    return mesh->bytes.get() + offset;
  }
  return nullptr;
}
[[gnu::always_inline]] inline uint32_t MeshU32(uint32_t address) {
  if (const uint8_t* p = MeshBytes(address, 4)) [[likely]] {
    uint32_t v;
    std::memcpy(&v, p, 4);
    return v;
  }
  return guest::LoadU32(address);
}
[[gnu::always_inline]] inline uint16_t MeshU16(uint32_t address) {
  if (const uint8_t* p = MeshBytes(address, 2)) [[likely]] {
    uint16_t v;
    std::memcpy(&v, p, 2);
    return v;
  }
  return guest::LoadU16(address);
}
[[gnu::always_inline]] inline float MeshFloat(uint32_t address) {
  return std::bit_cast<float>(MeshU32(address));
}
// A record of the mesh (a section, slice, triangle, wall, vertex or outline
// point) found in the copy once, its fields read in host order (guest.h's
// loads where it isn't in the copy).
struct MeshView {
  uint32_t address;
  const uint8_t* p;

  MeshView(uint32_t a, uint32_t size) : address(a), p(MeshBytes(a, size)) {}

  uint32_t U32(uint32_t o) const {
    if (p) {
      uint32_t v;
      std::memcpy(&v, p + o, 4);
      return v;
    }
    return guest::LoadU32(address + o);
  }
  uint16_t U16(uint32_t o) const {
    if (p) {
      uint16_t v;
      std::memcpy(&v, p + o, 2);
      return v;
    }
    return guest::LoadU16(address + o);
  }
  uint8_t U8(uint32_t o) const { return p ? p[o] : guest::LoadU8(address + o); }
  float F(uint32_t o) const { return std::bit_cast<float>(U32(o)); }
};

// The mesh file's records as the hot reads take them: schema's
// TrackMeshSection, TrackMeshLink, TrackMeshSlice and TrackOutlinePoint
// getters (the same offsets and values) through the host copy. Reads only.
struct MeshSection {
  static constexpr uint32_t kSize = 84;
  uint32_t address;
  explicit MeshSection(uint32_t a) : address(a) {}
  uint16_t slice_count() const { return MeshU16(address + 0); }
  uint16_t outline() const { return MeshU16(address + 2); }
  uint32_t links_address() const { return address + 4; }
  float half_height() const { return MeshFloat(address + 40); }
  float center_y() const { return MeshFloat(address + 44); }
  float min_x() const { return MeshFloat(address + 48); }
  float min_z() const { return MeshFloat(address + 52); }
  float max_x() const { return MeshFloat(address + 56); }
  float max_z() const { return MeshFloat(address + 60); }
  uint32_t vertices() const { return MeshU32(address + 64); }
  uint32_t colors() const { return MeshU32(address + 68); }
  uint32_t slices() const { return MeshU32(address + 72); }
  uint32_t triangles() const { return MeshU32(address + 76); }
  uint32_t walls() const { return MeshU32(address + 80); }
};
struct MeshLink {
  static constexpr uint32_t kSize = 6;
  uint32_t address;
  explicit MeshLink(uint32_t a) : address(a) {}
  uint16_t from_slice() const { return MeshU16(address + 0); }
  uint16_t section() const { return MeshU16(address + 2); }
  uint16_t slice() const { return MeshU16(address + 4); }
};
struct MeshSlice {
  static constexpr uint32_t kSize = 28;
  uint32_t address;
  explicit MeshSlice(uint32_t a) : address(a) {}
  uint16_t triangle_count() const { return MeshU16(address + 0); }
  uint16_t first_triangle() const { return MeshU16(address + 2); }
  uint32_t corners_address() const { return address + 12; }
  uint16_t corner_3() const { return MeshU16(address + 18); }
  float height() const { return MeshFloat(address + 20); }
  uint16_t kind() const { return MeshU16(address + 24); }
};
struct MeshOutlinePoint {
  static constexpr uint32_t kSize = 8;
  uint32_t address;
  explicit MeshOutlinePoint(uint32_t a) : address(a) {}
  float x() const { return MeshFloat(address + 0); }
  float z() const { return MeshFloat(address + 4); }
};
// The mesh's section table ([[mesh + 4] + 4]): the mesh (the image's word
// at 0x826C5B1C on) through guest.h, its file's word through the copy.
inline uint32_t MeshSectionTable(uint32_t mesh) {
  return MeshU32(guest::LoadU32(mesh + 4) + 4);
}

// The whole plain block holding an address (a blob, the heap or the image;
// nothing for other memory): addresses anywhere in it are then translated
// with a subtraction and a compare (At), the mesh's sections, slices,
// triangles and vertices all in its file's blob.
struct Region {
  uint32_t base = 0;
  uint8_t* bytes = nullptr;
  uint32_t size = 0;

  explicit Region(uint32_t address) {
    if (memory::IsHandle(address)) {
      if (memory::g_blob_spans) {
        const memory::BlobSpan& b =
            memory::g_blob_spans[(address - memory::kHandlesStart) / memory::kHandleGranule];
        if (b.bytes && address - b.start < b.size) {
          base = b.start;
          bytes = b.bytes;
          size = b.size;
        }
      }
    } else if (address - memory::kHeapStart < memory::kHeapBytes) {
      base = memory::kHeapStart;
      bytes = memory::g_heap;
      size = memory::kHeapBytes;
    } else if (address - memory::kImageStart < memory::kImageBytes) {
      base = memory::kImageStart;
      bytes = memory::g_image;
      size = memory::kImageBytes;
    }
  }
  // The host bytes of [address, address + n) when inside the block, else
  // nullptr.
  uint8_t* At(uint32_t address, uint32_t n) const {
    const uint32_t offset = address - base;
    if (bytes && offset < size && size - offset >= n) {
      return bytes + offset;
    }
    return nullptr;
  }
};

// An object's fields: through its host bytes when plain (one translation),
// else through guest.h's loads and stores at their addresses, as before.
struct View {
  uint32_t address;
  uint8_t* p;

  View(uint32_t a, uint32_t size) : address(a), p(Bytes(a, size)) {}
  View(const Region& region, uint32_t a, uint32_t size) : address(a), p(region.At(a, size)) {}

  uint32_t U32(uint32_t o) const { return p ? U32At(p + o) : guest::LoadU32(address + o); }
  uint16_t U16(uint32_t o) const { return p ? U16At(p + o) : guest::LoadU16(address + o); }
  uint8_t U8(uint32_t o) const { return p ? p[o] : guest::LoadU8(address + o); }
  float F(uint32_t o) const { return p ? FloatAt(p + o) : guest::LoadFloat(address + o); }
  void SetU32(uint32_t o, uint32_t v) const {
    if (p) {
      StoreU32At(p + o, v);
    } else {
      guest::StoreU32(address + o, v);
    }
  }
  void SetU16(uint32_t o, uint16_t v) const {
    if (p) {
      StoreU16At(p + o, v);
    } else {
      guest::StoreU16(address + o, v);
    }
  }
  void SetF(uint32_t o, float v) const { SetU32(o, std::bit_cast<uint32_t>(v)); }
};

}  // namespace plain

// --- The vector unit's flush-to-zero steps without switching the mode ---
// The originals' dot product, cross product and normalize run with
// flush-to-zero and denormals-are-zero on (two MXCSR writes and a read a
// call, each write microcoded and slow on older CPUs). Those modes change a
// result only where an input, or a product or sum along the way, is a
// denormal (or rounds to the smallest normal). When every input is zero or
// of a magnitude in [2^-50, 2^50), none is: the products are zero or at
// least 2^-100 and at most 2^100, every nonzero product and sum is a
// multiple of 2^-123 (so at least that), the normalize's square root,
// reciprocal and Newton step stay within about 2^-102 and 2^100, and nothing
// overflows. The same instructions then give the same bits with the mode as
// it is (whatever its flush bits; the rounding mode is the caller's either
// way, as the originals keep it). Only the exception flags (sticky, masked)
// may differ, which nothing reads; the switch's restore cleared those.
namespace flush {

// The lanes (bit i for lane i, as movemask) that are zero or of a magnitude
// in [2^-50, 2^50): not denormal, infinite or NaN.
inline int FreeLanes(simde__m128 v) {
  const simde__m128i magnitude =
      simde_mm_and_si128(simde_mm_castps_si128(v), simde_mm_set1_epi32(0x7FFFFFFF));
  const simde__m128i zero = simde_mm_cmpeq_epi32(magnitude, simde_mm_setzero_si128());
  // 0x26800000 is 2^-50, 0x58800000 2^50.
  const simde__m128i above = simde_mm_cmpgt_epi32(magnitude, simde_mm_set1_epi32(0x267FFFFF));
  const simde__m128i below = simde_mm_cmplt_epi32(magnitude, simde_mm_set1_epi32(0x58800000));
  return simde_mm_movemask_ps(
      simde_mm_castsi128_ps(simde_mm_or_si128(zero, simde_mm_and_si128(above, below))));
}

}  // namespace flush

// The mesh and the route.
constexpr uint32_t kMesh = 0x826C5B1C;
constexpr uint32_t kRoute = 0x826C5B10;

// --- The world's owner (src/track_collision/track_world.cpp) ---

// sub_8228F090: a * 3 + b (the course's index from the race data's +32
// and +4, among others).
uint32_t TimesThreePlus(uint32_t a, uint32_t b);
// Race::RacerCount (sub_821705F8): the word +2364 of [0x826D82F4].
uint32_t RaceRacerCount();
// Racers::CarsCollide (sub_820FEFF8): 0 when the car count (`records` +
// 0x595E0) is 1, or a record's flags (+3888, 3,936 bytes apart) have bit
// 0x8; else 1.
uint32_t RacersCarsCollide(uint32_t records);
// TrackCollision::ResetWorld (sub_820FEAF8): CollisionWorld::Reset, then
// the surface settings for 0x02000000, 0x01000000 and 0x04000000 as
// CollisionWorld::Setup sets them. Returns the original's r3 (Reset's).
uint32_t TrackCollisionResetWorld();
// TrackCollision::Tick (sub_820FF050): with the mesh and the route loaded
// (their +8 = 2), CollisionWorld::Update (the car physics' plain C++, its
// frame 176 bytes below `frame`, r3 Racers::CarsCollide's answer) with the
// float at 0x8260327C, or 0.0 when the cars don't collide with each other;
// then each racer's vehicle: +6152 = 0, bit 0x1 for a contact with another
// object, else bit 0x2 and +6236 = its strength; +6240 counts the ticks off
// the ground (+348 0), and on landing after 10 or more, bit 0x4 and +6232 =
// the count. `frame`: the original's 144 bytes; `guest` the update's guest
// calls (its adapter's).
void TrackCollisionTick(uint32_t frame, const car_physics::CollisionGuestCall& guest);
// TrackCollisionTick split for delta time (docs/archived_docs/delta-time.md, step 2;
// --delta_time only): TrackCollisionWorldStep is its world update with `dt`
// (0.0 when the cars don't collide), after each simulation step;
// TrackCollisionFlags its racers' contact flags and off-ground counter, once
// a tick, from the contacts of the world updates since the last call (kept
// by TrackCollisionWorldStep: a kind the last update lacks is put back into
// the world's contacts, and the tick's strengths are summed;
// docs/archived_docs/delta-time.md, "The physics audit"). Both return early as it does
// while the mesh or the route isn't loaded. TrackCollisionClearTickContacts
// drops what's kept and the pairs' owed solve time (a mode change).
void TrackCollisionWorldStep(double dt, uint32_t frame,
                             const car_physics::CollisionGuestCall& guest);
void TrackCollisionFlags();
void TrackCollisionClearTickContacts();

// --- The mesh's and the route's lifetime (src/track_collision/track_mesh.cpp).
// The pages come from the allocation layer (src/memory/heap.h), so the
// adapters call the allocating and freeing ones only while --native_heap
// routes the game's VirtualAlloc to it (hooks::NativeHeapActive). ---

// TrackMesh::InitScratch (sub_820F6898): +0 = 0, +4 = an 8 KB block. Returns
// the original's r3 (the block).
uint32_t TrackMeshInitScratch(uint32_t scratch);
// TrackMesh::Prepare (sub_820F68E8): +8 = 1, +4 = 0, +0 = an 8-byte block
// set up by InitScratch. Returns the original's r3 (InitScratch's).
uint32_t TrackMeshPrepare(uint32_t mesh);
// TrackMesh::Free (sub_820F6940): the block +0's 8 KB block and the block
// freed, +0 = 0; the file +4 freed, +4 = 0. False, with nothing done, where
// a block to free isn't the allocation layer's (0 among them: the
// original's VirtualFree runs). `r3`: what the original leaves there.
bool TrackMeshFree(uint32_t mesh, uint32_t* r3);
// TrackMesh::OnLoaded (sub_820F69B0, Archive::Load's callback): the file's
// section table (+4) and its entries made pointers, +8 = 2; then the file's
// host copy made (plain::HostMesh).
void TrackMeshOnLoaded(uint32_t mesh);
// The mesh file's host copy dropped (the readers read the blob): for the
// adapters' fallbacks to the lifted Prepare, Free and Unload, which drop the
// file without the native code.
void TrackMeshForgetHostCopy();
// TrackMesh::SliceKind (sub_820F6A08): below, with the track position's
// type.
// --- The ground (src/track_collision/track_ground.cpp). A section (the
// mesh file's section table, [[mesh + 4] + 4]): its halfword +0 the slice
// count, six 6-byte links from +4 (+0 the slice they leave from, +2 the
// section and +4 the slice they lead to; -1 for none), +64, +68, +72, +76
// the offsets of its vertices (12 bytes: x, y, z), their colors (a
// halfword each), its slices (28 bytes: +0 the triangle count, +2 the
// first) and its triangles (12 bytes: halfwords +0 to +6 the vertices, +6
// 0xFFFF for a triangle, else a quad; byte +9 the surface kind; halfword
// +10 flags, bit 0 a quad's own height). A track position: halfwords +0
// and +2 the section and slice. ---

// A vehicle's track position's point, color or normal (+16, +32 or +48 of
// the vehicle's +5232 + 96k, k 0 to 4: its own and its wheels'): its first
// host-order f32 member, else nullptr. The track positions are host order
// inside the vehicles since the host-order plan's track position follow-up.
// The byte at `address` inside a vehicle's track positions: its host bytes,
// with `in` its offset in its track position; else nullptr.
inline uint8_t* InVehicleTrackPositions(uint32_t address, uint32_t* in) {
  memory::HandleInfo info;
  if (!memory::DescribeHandle(address, &info) || info.layout != &schema::kVehicleLayout) {
    return nullptr;
  }
  const uint32_t at = info.offset % uint32_t(sizeof(schema::VehicleData));
  constexpr uint32_t kFirst = 5232, kEnd = 5232 + 5 * schema::TrackPosition::kSize;
  if (at < kFirst || at >= kEnd) {
    return nullptr;
  }
  *in = (at - kFirst) % schema::TrackPosition::kSize;
  return static_cast<uint8_t*>(info.object) + info.offset;
}
inline float* TrackPositionVectorIn(uint32_t address) {
  uint32_t in = 0;
  uint8_t* const p = InVehicleTrackPositions(address, &in);
  return p && (in == 16 || in == 32 || in == 48) ? reinterpret_cast<float*>(p) : nullptr;
}
// A vehicle's track position's host struct when `address` is one's start,
// else nullptr.
inline schema::TrackPositionData* TrackPositionIn(uint32_t address) {
  uint32_t in = 0;
  uint8_t* const p = InVehicleTrackPositions(address, &in);
  return p && in == 0 ? reinterpret_cast<schema::TrackPositionData*>(p) : nullptr;
}

// The ground functions' points and outputs: a host vector (the queries'
// temporaries, host locals since the host-order plan's wave B, where the
// originals keep them on their stacks) or the 16 bytes at a guest address (a
// track position's point, color and normal, a box's corner: translated once
// as plain::View does, guest.h's loads and stores where not plain).
struct VecRef {
  vector_library::Vector* host = nullptr;
  // Four host-order f32 members in a row (x, y, z, w: a vehicle's track
  // position's point, color or normal), read and written in place.
  float* floats = nullptr;
  uint32_t address = 0;
  uint8_t* p = nullptr;

  static VecRef Host(vector_library::Vector& v) {
    VecRef r;
    r.host = &v;
    return r;
  }
  // `x` the first of the four members; `a` their guest address (for the
  // callers that still hand it on).
  static VecRef Floats(float& x, uint32_t a) {
    VecRef r;
    r.floats = &x;
    r.address = a;
    return r;
  }
  // No vector (an output not asked for: the address forms' 0).
  bool none() const { return host == nullptr && floats == nullptr && address == 0; }
  // `size`: the bytes read or written (12 for a point, 16 with its w).
  // A vehicle's track position's vector is read in its host struct
  // (TrackPositionVectorIn).
  static VecRef Guest(uint32_t a, uint32_t size) {
    VecRef r;
    r.address = a;
    r.floats = TrackPositionVectorIn(a);
    if (r.floats == nullptr) {
      r.p = plain::Bytes(a, size);
    }
    return r;
  }
  uint32_t U32(uint32_t o) const {
    if (host) {
      return std::bit_cast<uint32_t>(Lane(o));
    }
    if (floats) {
      return std::bit_cast<uint32_t>(floats[o / 4]);
    }
    return p ? plain::U32At(p + o) : guest::LoadU32(address + o);
  }
  float F(uint32_t o) const {
    return host ? Lane(o) : floats ? floats[o / 4] : std::bit_cast<float>(U32(o));
  }
  void SetU32(uint32_t o, uint32_t v) const {
    if (host) {
      LaneRef(o) = std::bit_cast<float>(v);
    } else if (floats) {
      floats[o / 4] = std::bit_cast<float>(v);
    } else if (p) {
      plain::StoreU32At(p + o, v);
    } else {
      guest::StoreU32(address + o, v);
    }
  }
  void SetF(uint32_t o, float v) const { SetU32(o, std::bit_cast<uint32_t>(v)); }

 private:
  float Lane(uint32_t o) const { return o == 0 ? host->x : o == 4 ? host->y : o == 8 ? host->z : host->w; }
  float& LaneRef(uint32_t o) const {
    return o == 0 ? host->x : o == 4 ? host->y : o == 8 ? host->z : host->w;
  }
};

// A track position (schema::TrackPosition, 96 bytes). The ones the game
// updates every tick are a vehicle's (+5232, +5328 + 96i), host order since
// the host-order plan's track position follow-up: their struct found once
// (TrackPositionIn) and read and written through its members, the
// same values the view's loads and stores give. Any other (a stack copy, a
// replay record) goes through the view at its guest address as before.
struct Pos {
  schema::TrackPositionData* h;
  uint32_t address;

  explicit Pos(uint32_t a) : h(TrackPositionIn(a)), address(a) {}
  Pos(schema::TrackPositionData* p, uint32_t a) : h(p), address(a) {}

  schema::TrackPosition view() const { return schema::TrackPosition(address); }
  uint16_t section() const { return h ? h->section : view().section(); }
  void set_section(uint16_t v) const {
    if (h) {
      h->section = v;
    } else {
      view().set_section(v);
    }
  }
  uint16_t slice() const { return h ? h->slice : view().slice(); }
  void set_slice(uint16_t v) const {
    if (h) {
      h->slice = v;
    } else {
      view().set_slice(v);
    }
  }
  // The section and slice as one word (+0, the 360's big-endian word).
  uint32_t cell() const {
    return h ? (uint32_t(h->section) << 16) | h->slice : view().cell();
  }
  uint16_t route_section() const { return h ? h->route_section : view().route_section(); }
  uint16_t route_slice() const { return h ? h->route_slice : view().route_slice(); }
  // The route position's word (+4: the section's halfword high, the slice's
  // low, as the 360's big-endian word).
  uint32_t route_position() const {
    return h ? (uint32_t(h->route_section) << 16) | h->route_slice : view().route_position();
  }
  uint16_t surface_kind() const { return h ? h->surface_kind : view().surface_kind(); }
  void set_surface_kind(uint16_t v) const {
    if (h) {
      h->surface_kind = v;
    } else {
      view().set_surface_kind(v);
    }
  }
  uint16_t flags() const { return h ? h->flags : view().flags(); }
  void set_flags(uint16_t v) const {
    if (h) {
      h->flags = v;
    } else {
      view().set_flags(v);
    }
  }
  // The point's, color's and normal's words (+16, +32, +48; `i` 0 to 3 for
  // x to w): their bits, as LoadWord and StoreWord give them.
  uint32_t PointBits(uint32_t i) const {
    return h ? std::bit_cast<uint32_t>((&h->point_x)[i]) : guest::LoadU32(address + 16 + 4 * i);
  }
  void SetPointBits(uint32_t i, uint32_t bits) const {
    if (h) {
      (&h->point_x)[i] = std::bit_cast<float>(bits);
    } else {
      guest::StoreU32(address + 16 + 4 * i, bits);
    }
  }
  uint32_t NormalBits(uint32_t i) const {
    return h ? std::bit_cast<uint32_t>((&h->normal_x)[i]) : guest::LoadU32(address + 48 + 4 * i);
  }
  float point_x() const { return h ? h->point_x : view().point_x(); }
  float point_y() const { return h ? h->point_y : view().point_y(); }
  float point_z() const { return h ? h->point_z : view().point_z(); }
  // The point, color and normal as the ground functions take them (`size`
  // the bytes a guest one is translated for).
  VecRef Point(uint32_t size = 12) const {
    return h ? VecRef::Floats(h->point_x, address + 16) : VecRef::Guest(address + 16, size);
  }
  VecRef Color() const {
    return h ? VecRef::Floats(h->color_x, address + 32) : VecRef::Guest(address + 32, 16);
  }
  VecRef Normal() const {
    return h ? VecRef::Floats(h->normal_x, address + 48) : VecRef::Guest(address + 48, 16);
  }
};

// A vehicle's own track position (+5232) and wheel `i`'s (+5328 + 96i) in
// its host struct (no lookup).
inline schema::TrackPositionData* OwnTrackPosition(schema::VehicleData* h) {
  return reinterpret_cast<schema::TrackPositionData*>(h->own_track_position);
}
inline schema::TrackPositionData* WheelTrackPosition(schema::VehicleData* h, uint32_t i) {
  return reinterpret_cast<schema::TrackPositionData*>(h->wheel_track_positions +
                                                      schema::TrackPosition::kSize * i);
}

static_assert(offsetof(schema::TrackPositionData, point_x) == 16 &&
              offsetof(schema::TrackPositionData, color_x) == 32 &&
              offsetof(schema::TrackPositionData, normal_x) == 48 &&
              offsetof(schema::TrackPositionData, flags) == 82);

// TrackMesh::SliceKind (sub_820F6A08): the halfword +24 of the track
// position's slice.
uint32_t TrackMeshSliceKind(uint32_t mesh, const Pos& position);

// TrackCollision::Ground's result in host order (schema::TrackGroundResult's
// fields at the same offsets): for the hand ports that keep it as a host
// local (GroundHits, Vehicle::ProbeGround), where the originals keep it on
// their stacks. Ground writes the depth, the normal's x, y, z (its w too
// where it copies the up vector), the normal's copy, the surface and the
// position; the normal's w otherwise stays as the caller set it.
struct HostGroundResult {
  float depth = 0.0f;                         // +0
  uint32_t unused_4[3] = {};                  // +4 to +15, not written
  vector_library::Vector normal = {};         // +16
  vector_library::Vector normal_copy = {};    // +32
  uint32_t surface = 0;                       // +48
  uint32_t position = 0;                      // +52, the track position
};

// TrackMesh::TriangleInSlice (sub_820F72F8): the first triangle of the
// slice the point is inside in x and z (skipping kinds 4 and 20 when
// `skip_kinds` is 1), its index; else -1.
uint32_t TrackMeshTriangleInSlice(uint32_t section, uint32_t slice, const VecRef& point,
                                  uint32_t skip_kinds);
// TrackMesh::TriangleNormal (sub_820F7468): out = the plane's normal of the
// triangle's vertices a, b, c (which of its four), w 1.0, normalized by the
// vector unit, then w 1.0 again. `out` a host vector (the original's out
// slots are 16-byte aligned stack slots, so its normalize reads them as
// they are).
void TrackMeshTriangleNormal(vector_library::Vector& out, uint32_t section, uint32_t triangle,
                             uint32_t a, uint32_t b, uint32_t c);
// TrackMesh::QuadHeight (sub_820F7590): out = the mean of the quad's two
// halves' normals, normalized with its w (the caller's 1.0); returns
// the mean of their heights at the point's x and z (f1). The original's
// 208-byte frame's temporaries are host locals.
double TrackMeshQuadHeight(vector_library::Vector& out, uint32_t section, uint32_t quad,
                           const VecRef& point);
// TrackMesh::FindTriangle (sub_820F7818): the slice of the triangle under
// the point, near the track position's cell (the section and triangle
// written to `section_out` and `triangle_out`, the caller's host locals);
// else -1 (the halfword's sign as the original leaves it: a slice from a
// position or a link zero-extended, one from an offset sign-extended).
uint32_t TrackMeshFindTriangle(uint32_t mesh, uint32_t* section_out, uint32_t* triangle_out,
                               const VecRef& point, const Pos& position);
// TrackMesh::ColorAt (sub_820F6E18): the three vertices' colors (RGB555
// halfwords) interpolated at the point into out's x, y, z (a quad's half
// the point is on).
void TrackMeshColorAt(const VecRef& out, const VecRef& point, uint32_t triangle,
                      uint32_t vertices, uint32_t colors);
// TrackMesh::GroundHeight (sub_820F7AA0): the point's y set to the ground's
// height under it when within the catch distance; its surface kind, -1
// (no triangle) or -2 (too far). `color` and `normal` 0 or outputs. The
// original's 240-byte frame's temporaries (FindTriangle's outs, the normal)
// are host locals: the address form's `frame` isn't written. `color` and
// `normal` none() where not asked for.
uint32_t TrackMeshGroundHeight(uint32_t mesh, const VecRef& point, const Pos& position,
                               const VecRef& color, const VecRef& normal);
uint32_t TrackMeshGroundHeight(uint32_t mesh, uint32_t point, uint32_t position,
                               uint32_t color, uint32_t normal, uint32_t frame);
// TrackCollision::Ground (sub_820FE8F8): the ground result (+0 the depth,
// +16 and +32 the normal, +48 the surface bits, +52 the track position)
// for the point. Returns 1. Its point copy (the original's frame + 80) is
// a host local: the address form's `frame` isn't written.
uint32_t TrackCollisionGround(HostGroundResult& result, uint32_t point, const Pos& position);
inline uint32_t TrackCollisionGround(HostGroundResult& result, uint32_t point,
                                     uint32_t position) {
  return TrackCollisionGround(result, point, Pos(position));
}
uint32_t TrackCollisionGround(uint32_t result, uint32_t point, uint32_t position,
                              uint32_t frame);
// TrackCollision::GroundHits (sub_820FEBD0, the world's second query):
// for a box, of its four lower corners (in the order 0, 2, 1, 3) the one
// lowest against its track position's last height (the box's cache word
// of its place); when below it, the ground under it (Ground), and when
// below that, one hit record: +0 the corner, +16 and +32 the ground's
// normal, +48 [0x8200222C] minus the ground's depth, +56 the surface kind,
// +60 = 0; `count` 1 when the world has room for hits (its +60 above 0),
// else 0. +48 = 0.0 first. False, with nothing done, for a shape that
// isn't a box (the point lists and other shapes never ran in play).
// The original's 384-byte frame's temporaries (the corner order, Ground's
// result) are host locals: `frame` isn't written.
bool TrackCollisionGroundHits(uint32_t hits, uint32_t box, uint32_t frame,
                              uint32_t* count);
// TrackCollision::GroundCallback (sub_820FEAB0): Ground, then +48 &=
// 0x80FFFFFF. Returns 1. The host form for the hand ports keeping the
// result as a host local (Vehicle::ProbeGround); the address form (`frame`
// not written) for the collision world's callers through the entry.
uint32_t TrackCollisionGroundCallback(HostGroundResult& result, uint32_t point,
                                      const Pos& position);
inline uint32_t TrackCollisionGroundCallback(HostGroundResult& result, uint32_t point,
                                             uint32_t position) {
  return TrackCollisionGroundCallback(result, point, Pos(position));
}
uint32_t TrackCollisionGroundCallback(uint32_t result, uint32_t point,
                                      uint32_t position, uint32_t frame);

// --- The track position's cell (src/track_collision/track_cell.cpp): a
// slice's outline (halfwords +12 to +18 its corners in the section's
// outline, 8-byte x, z points at the section's halfword +2; +18 0xFFFF for
// three), its height +20; a section's bounds (+40 to +60). ---

// TrackMesh::SliceContains (sub_820F6A38): 1 when the point's y is within
// [0x82001BDC] of the slice's height, the point near the outline's center
// and inside it in x and z; else 0.
// The point (`point`) is a VecRef: a vehicle's track position's point read
// in its host struct (Pos::Point), else translated once from its address.
uint32_t TrackMeshSliceContains(uint32_t slice, uint32_t outline, const VecRef& point);
inline uint32_t TrackMeshSliceContains(uint32_t slice, uint32_t outline, uint32_t point) {
  return TrackMeshSliceContains(slice, outline, VecRef::Guest(point, 12));
}
// TrackMesh::FindSlice (sub_820F6BE8): the first slice of the section
// containing the point, among all (`slice` -1) or those within 4 of
// `slice`; else -1.
uint32_t TrackMeshFindSlice(uint32_t section, uint32_t slice, const VecRef& point);
inline uint32_t TrackMeshFindSlice(uint32_t section, uint32_t slice, uint32_t point) {
  return TrackMeshFindSlice(section, slice, VecRef::Guest(point, 12));
}
// TrackPosition::CrossSection (sub_820F71B0): the position's slice looked
// for near it in its section, then in the sections its links lead to, then
// from the section's last or first slice; the position's section and
// slice set (the slice 0 when out of range). Returns 1 when one was found.
uint32_t TrackPositionCrossSection(const Pos& position, uint32_t mesh, const VecRef& point);
// TrackPosition::FindCell (sub_820F8090): the position's cell moved to the
// slice containing the point (FindCell's row in collision-world.md);
// returns 0, or -1, -2, -3 when the full searches didn't find it either.
// The full searches (sub_820F7EE8, sub_820F7E30, with sub_820F7D70 and
// sub_820F6C88; never seen in play) are ported with it. The original's
// 240-byte frame's result word is a host local.
uint32_t TrackPositionFindCell(uint32_t mesh, const Pos& position, const VecRef& point);
// TrackPosition::Update (sub_820F8470): the track position's cell (FindCell
// on the game's mesh), its point 0.5 higher and the ground under it
// (GroundHeight, the color into +32, the normal into +48; the y put back
// when none), +82 = 1 for surface kinds 4 and 20, plus 2, 4 or 8 for the
// slice's kind 30, 31 or 32, then its route position (+4) followed
// (track_route::Follow, with the route position as it was before, kept in
// the frame's +80). `frame`: the original's 144 bytes. The original's r3
// (Follow's) isn't kept: no caller reads it.
void TrackPositionUpdate(const Pos& position, uint32_t frame);
inline void TrackPositionUpdate(uint32_t position, uint32_t frame) {
  TrackPositionUpdate(Pos(position), frame);
}
// TrackPosition::Init (sub_820F8578): the point (+16) from the route
// position (+4) (track_route::Point), the cell (+0, +2) from the route
// slice's record's word +32, +80 and +82 = 0, then Update. `frame`: the
// original's 128 bytes (its stack copy of the cell's word not written).
void TrackPositionInit(uint32_t position, uint32_t frame);
// sub_820F7D70 (the name ours: TrackMesh::SectionOutcode): bits 1, 2 for
// the point's x below or above the section's bounds (+48, +56, with the
// margin [0x82001FD8]), 4, 8 for y (+44 - +40, +40 + +44), 16, 32 for z
// (+52, +60); 0 inside.
uint32_t TrackMeshSectionOutcode(uint32_t mesh, const VecRef& point, uint32_t section);
inline uint32_t TrackMeshSectionOutcode(uint32_t mesh, uint32_t point, uint32_t section) {
  return TrackMeshSectionOutcode(mesh, VecRef::Guest(point, 12), section);
}
// sub_820F6C88 (TrackMesh::NearestSlice): the section's slice containing
// the point (*best = 0.0), else the one whose center is nearest within
// [0x8200681C] and nearer than *best (*best its squared distance); -1.
// `best`: the caller's host local (its entry's, the guest float at r5).
uint32_t TrackMeshNearestSlice(uint32_t section, const VecRef& point, float* best);
inline uint32_t TrackMeshNearestSlice(uint32_t section, uint32_t point, float* best) {
  return TrackMeshNearestSlice(section, VecRef::Guest(point, 12), best);
}
// sub_820F7EE8 (TrackPosition::SearchLinked): the sections the position's
// section links to, then every other section, whose bounds hold the point:
// the first slice containing it. The halfwords at 0x826C5B04 list the
// linked sections tried (-1 after the last). Returns 1 when found.
uint32_t TrackPositionSearchLinked(const Pos& position, const VecRef& point, uint32_t mesh);
inline uint32_t TrackPositionSearchLinked(uint32_t position, uint32_t point, uint32_t mesh) {
  return TrackPositionSearchLinked(Pos(position), VecRef::Guest(point, 12), mesh);
}
// sub_820F7E30 (TrackPosition::SearchAll): every section whose bounds hold
// the point: its nearest slice (NearestSlice), until one contains it.
// Returns 1 when any was found. The best distance (the original's frame
// + 80) is a host local.
uint32_t TrackPositionSearchAll(const Pos& position, const VecRef& point, uint32_t mesh);
inline uint32_t TrackPositionSearchAll(uint32_t position, uint32_t point, uint32_t mesh) {
  return TrackPositionSearchAll(Pos(position), VecRef::Guest(point, 12), mesh);
}

// --- The wall query's parts (src/track_collision/track_walls.cpp). A wall
// query (TrackCollision::WallHits' frame + 80): +0 the hit count, +4 2.0,
// +8 the world's hit records, +12 the shape record, +48 to +104 the hit
// being made, +108 the cell count and +112 the cells (two halfwords each:
// section, slice). ---

// WallQuery::AddCell (sub_820FC110): 0 when the cell is in the list, else
// added (no limit) and 1. The cell is stored at `frame` + 28 (the caller's
// frame, as the original does).
uint32_t WallQueryAddCell(uint32_t query, uint32_t cell, uint32_t frame);
// WallQuery::GatherCells (sub_820FC188): the cells of the current box's
// four lower corners' track positions, and with each one added, the
// slices before and after it and the cells the section's links lead to
// from those. False, with nothing done, where the shape record's template
// or its current copy isn't a box. `frame`: the original's 192 bytes.
bool WallQueryGatherCells(uint32_t query, uint32_t mesh, uint32_t frame,
                          uint32_t* count);
// WallQuery::AddHit (sub_820FC2E0): the next of the world's hit records
// (the last one again when the world's +60 are used) set from the query's
// hit, +56 = the surface bits. Returns the original's r3 (the world's +60).
uint32_t WallQueryAddHit(uint32_t query, uint32_t surface);
// Segments::Intersect2D (sub_820FC658): 0 when the segments a-b and c-d
// (`points`: four pointers) don't cross in x and z, else 1 with out's x and
// z the crossing.
uint32_t SegmentsIntersect2D(uint32_t points, uint32_t out);

// --- The wall query (src/track_collision/track_wall_query.cpp). The query's
// wall, set by TestCell: +16 and +32 its two ends, +624 the walls tested
// (+628 the list, 6 bytes each: section, the two vertices), +1408 its
// direction, +1424 the direction negated, +1440 its horizontal normal,
// +1456 and +1460 the ends along the direction, +1464 the normal's
// distance. The shape record's template, previous and current copies must
// be boxes: the functions taking the query return false for any other,
// with nothing done. ---

// WallQuery::ModeSkips (sub_820FC870, the name ours): 1 when the word at
// `word` is 2, or by the race mode (the race data's +0xA3AF4) unless the
// stage list's flags (+0x59620 + 1220) have 0x20 or 0x40; else 0.
uint32_t WallQueryModeSkips(uint32_t word);
// WallQuery::IgnoresWall (sub_820FD6D8): nonzero when the wall's kind (the
// halfword at `kind`) is skipped for the box's halfwords at `a` (+112) and
// `b` (+114) and the race's settings. `frame`: the original's 96 bytes.
uint32_t WallQueryIgnoresWall(uint32_t kind, uint32_t a, uint32_t b,
                              uint32_t frame);
// WallQuery::CornersThroughWall (sub_820FC3C8): each corner of the box
// moving through the wall between its previous and current place, within
// the wall's ends, recorded (AddHit). `hit` 1 when one was. `frame`: the
// original's 304 bytes.
bool WallQueryCornersThroughWall(uint32_t query, uint32_t frame, uint32_t* hit);
// WallQuery::EdgesAcrossWall (sub_820FC900): the box's edges (all but 1,
// 3, 9 and 10) against the wall: an edge across it in x and z with an end
// gone through it, or the wall's end pushed out of the face for the edge;
// an edge beside it with both of the wall's ends inside the box, pushed
// out along the edge's move. The deepest of each edge recorded (AddHit).
// `hit` 1 when one was. `frame`: the original's 944 bytes.
bool WallQueryEdgesAcrossWall(uint32_t query, uint32_t frame, uint32_t* hit);
// WallQuery::TestCell (sub_820FDC18): each of the cell's walls not skipped
// (IgnoresWall) or already tested (the list +628, at most 128 kept) set as
// the query's wall (its ends from the section's vertices, its direction,
// normal and spans) and tested: CornersThroughWall, else EdgesAcrossWall.
// The cell (two halfwords: section, slice) is kept at `frame` + 292 (the
// caller's frame) as the original does. `frame`: the original's 256 bytes.
bool WallQueryTestCell(uint32_t query, uint32_t mesh, uint32_t cell,
                       uint32_t frame);
// TrackCollision::QueryWalls (sub_820FDF38): +624 = 0, the cells near the
// box (GatherCells), then TestCell on each. `frame`: the original's 128
// bytes.
bool TrackCollisionQueryWalls(uint32_t query, uint32_t mesh, uint32_t frame);
// TrackCollision::WallHits (sub_820FF1B0, the collision world's first
// query): the shape record's bounds (UpdateBounds), a wall query (+0 the
// count 0, +4 2.0, +8 `hits`, +12 the record; the first record's +64 =
// 2.0), QueryWalls on the mesh; `count` the hits. The query and every
// temporary are host locals (HostWallQuery below): `frame` (the original's
// 1,584 bytes) isn't written.
bool TrackCollisionWallHits(uint32_t hits, uint32_t record, uint32_t frame,
                            uint32_t* count);

// --- The wall query in host order (WallHits' path; the host-order plan's
// wave A1). The original keeps the query on WallHits' frame (+80) and its
// temporaries on its callees' frames; WallHits' native path keeps them as
// host locals instead, read and written without byte swaps or address
// translation. The functions above taking a query's address (the direct
// entries the lifted originals call on their fallback paths) copy the
// guest's query into a HostWallQuery, run these, and copy it back. ---

// A vector (x, y, z, w) in host order: the vector library's host form, so
// its host overloads take it.
using HostVec4 = vector_library::Vector;

// The wall query (schema::WallQuery's fields in the same order; the
// comments give the guest's offsets).
struct HostWallQuery {
  uint32_t hit_count;      // +0
  float time;              // +4
  uint32_t hits;           // +8, the world's hit records (CollisionHit)
  uint32_t record;         // +12, the shape record
  HostVec4 wall_a;         // +16
  HostVec4 wall_b;         // +32
  HostVec4 hit_point;      // +48
  HostVec4 hit_normal;     // +64
  HostVec4 hit_push;       // +80
  float hit_depth;         // +96
  float hit_depth_again;   // +100
  uint32_t hit_wall;       // +104
  uint32_t cell_count;     // +108
  uint32_t cells[128];     // +112, each (section << 16) | slice
  uint32_t walls_tested;   // +624
  uint16_t walls[384];     // +628, 3 halfwords each: section, vertices
  HostVec4 direction;      // +1408
  HostVec4 negated;        // +1424
  HostVec4 normal;         // +1440
  float span_a;            // +1456
  float span_b;            // +1460
  float normal_distance;   // +1464
};
// The guest query at `address` (schema::WallQuery, 1,468 bytes) into `q`,
// and back.
void LoadWallQuery(uint32_t address, HostWallQuery* q);
void StoreWallQuery(const HostWallQuery& q, uint32_t address);

// The same functions over a HostWallQuery (no frames).
uint32_t WallQueryAddCell(HostWallQuery& q, uint32_t cell);
bool WallQueryGatherCells(HostWallQuery& q, uint32_t mesh, uint32_t* count);
uint32_t WallQueryAddHit(HostWallQuery& q, uint32_t surface);
bool WallQueryCornersThroughWall(HostWallQuery& q, uint32_t* hit);
bool WallQueryEdgesAcrossWall(HostWallQuery& q, uint32_t* hit);
bool WallQueryTestCell(HostWallQuery& q, uint32_t mesh, uint32_t cell);
bool TrackCollisionQueryWalls(HostWallQuery& q, uint32_t mesh);
// Segments::Intersect2D on the four points' x and z: 0, or 1 with *ox and
// *oz the crossing (written only then).
uint32_t SegmentsIntersect2D(float ax, float az, float bx, float bz, float cx, float cz,
                             float dx, float dz, float* ox, float* oz);
// WallQuery::ModeSkips on the word's value, IgnoresWall on the halfwords'
// values (the wall's kind, the box's +112 and +114).
uint32_t WallQueryModeSkipsValue(uint32_t value);
uint32_t WallQueryIgnoresWallValues(uint32_t kind, uint32_t a, uint32_t b);

// The vector unit's normalize as the translated code does it, flush-to-zero
// on: the 16 bytes at `from` rounded down to 16 (x, y, z, w), the squared
// length of x, y, z (vmsum3fp128: dpps 0xEF), its reciprocal square root as
// 1/sqrt and one Newton step (vrsqrtefp, vnmsubfp, vmaddfp), all four lanes
// times it; the squared length itself (0) where it's 0. Stored to the 16
// bytes at `to` rounded down (src/track_collision/track_ground.cpp).
void NormalizeVector(uint32_t from, uint32_t to);
// The same steps on a host vector (x, y, z, w), the result returned; and
// stored to the 16 bytes at `to` rounded down.
vector_library::Vector NormalizeVector(const vector_library::Vector& from);
void NormalizeVector(const vector_library::Vector& from, uint32_t to);

// TrackRoute::OnLoaded (sub_820F9050, Archive::Load's callback): the
// route file's offsets made pointers, the race's route bits applied to its
// entries' +148 and +152, +4 the sum of the +12 entries' first halfwords,
// +8 = 2.
void TrackRouteOnLoaded(uint32_t route);

// TrackRoute::Prepare (sub_820F8600): +8 = 1, +0 = 0.
void TrackRoutePrepare(uint32_t route);
// TrackRoute::Free (sub_820F8618): +8 = 0, the file +0 freed, +0 = 0.
// False, with nothing done, where the file isn't the allocation layer's (0
// among them). `r3`: what the original leaves there.
bool TrackRouteFree(uint32_t route, uint32_t* r3);
// Whether TrackMesh::Free and TrackRoute::Free run natively (their blocks
// the layer's pages, or, for the mesh, 0).
bool TrackMeshFreeable(uint32_t mesh);
bool TrackRouteFreeable(uint32_t route);
// TrackCollision::Unload (sub_820FEFB0): CollisionWorld::Destroy (the car
// physics' plain C++), the mesh and the route freed, the object at
// 0x826C5B28 deleted (the pointer kept). False, with nothing done, where a
// block to free isn't the allocation layer's (or there's no world). Only
// while --native_heap routes the game's heap and VirtualAlloc to the layer.
bool TrackCollisionUnload();

}  // namespace track_collision
