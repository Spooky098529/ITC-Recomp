// The collision world's owner and the track's collision natively: adapters
// in front of src/track_collision/ (docs/functions/collision-world.md). Each
// passes the original's stack frame (its r1 after the stwu) where the plain
// C++ keeps temporaries there, and leaves r3 (and f1 where the original
// leaves a value there) as the original does.

#include "guest.h"
#include "hooks/native_entry.h"
#include "lifted/originals.h"

#include "base/flags.h"
#include "hooks/car_physics.h"
#include "hooks/heap.h"
#include "track_collision/track_collision.h"

ITC_FLAG_BOOL(native_collision_world, true, "ITC",
              "Run the collision world's owner and the track's collision "
              "(docs/functions/collision-world.md: sub_8228F090, Race::RacerCount sub_821705F8, "
              "Racers::CarsCollide sub_820FEFF8, TrackCollision::ResetWorld sub_820FEAF8, "
              "TrackCollision::Tick sub_820FF050; the "
              "mesh's and the route's lifetime, sub_820F68E8 with sub_820F6898, sub_820F6940, "
              "sub_820F8600, sub_820F8618, TrackCollision::Unload sub_820FEFB0 with the collision "
              "world's teardown, sub_820B86B8, sub_820B9110, sub_820B7B40 (those allocating or "
              "freeing only while --native_heap routes the game's VirtualAlloc to the allocation layer), sub_820F69B0; the "
              "mesh's lookups, sub_820F6A08; the ground, sub_820F7AA0 with sub_820F72F8, "
              "sub_820F7468, sub_820F7590, sub_820F7818, sub_820F6E18, and "
              "TrackCollision::Ground sub_820FE8F8, GroundCallback sub_820FEAB0 and GroundHits "
              "sub_820FEBD0, for boxes; the track position's cell, sub_820F8090 with sub_820F6A38, "
              "sub_820F6BE8, sub_820F71B0, sub_820F7EE8, sub_820F7E30, sub_820F7D70, "
              "sub_820F6C88; the track position, TrackPosition::Update sub_820F8470 and Init "
              "sub_820F8578 (with the course's route's Follow and Point, native whatever "
              "--native_track_route says); the wall query's parts, sub_820FC188 with sub_820FC110, sub_820FC2E0, "
              "sub_820FC658; the wall query, sub_820FD6D8 with sub_820FC870, sub_820FC3C8, "
              "sub_820FC900, sub_820FDC18, sub_820FDF38, sub_820FF1B0; the "
              "route, sub_820F9050) natively "
              "instead of through the translated code (the same words, bit for bit; checked by "
              "--run_harnesses=collision_world). Those reached only from native callers have no "
              "adapters, and the flag switches their callers: sub_820F6898, sub_820F72F8, "
              "sub_820F7468, sub_820F7590, sub_820F7818, sub_820F6E18, sub_820F6A38, sub_820F6BE8, "
              "sub_820F71B0, sub_820F7EE8, sub_820F7E30, sub_820F7D70, sub_820F6C88, sub_820FC110, "
              "sub_820FE8F8, sub_820FC870, sub_820FC2E0, sub_820FC658, sub_820FC188, sub_820FD6D8, "
              "sub_820FC3C8, sub_820FC900, sub_820FDC18, sub_820FDF38, "
              "sub_820B86B8, sub_820B9110, sub_820B7B40, sub_820F6A08, sub_820F7AA0, "
              "sub_820F8090");

// Defines an adapter: `body` uses `ctx` and `base`.
#define ITC_COLLISION_WORLD(address, body)   \
  ITC_NATIVE_ENTRY(address, ITC_FLAG(native_collision_world)) { \
    ctx.fpscr.disableFlushMode();            \
    body;                                    \
  }
// The same for one allocating or freeing pages: the original unless
// --native_heap routes VirtualAlloc to the allocation layer (the mesh
// file's host copy dropped first: the original drops or frees the file
// without the native code).
#define ITC_COLLISION_WORLD_PAGES(address, body)                              \
  ITC_NATIVE_ENTRY_ALWAYS(address) {                                        \
    \
    if (!ITC_FLAG(native_collision_world) || !hooks::NativeHeapActive()) {     \
      TrackMeshForgetHostCopy();                                              \
      lifted::original::c##address(ctx);                           \
      return;                                                                 \
    }                                                                         \
    body;                                                                     \
  }

using namespace track_collision;

// --- The world's owner ---

ITC_COLLISION_WORLD(8228F090, ctx.r3.u64 = TimesThreePlus(ctx.r3.u32, ctx.r4.u32))
ITC_COLLISION_WORLD(821705F8, ctx.r3.u64 = RaceRacerCount())
ITC_COLLISION_WORLD(820FEFF8, ctx.r3.u64 = RacersCarsCollide(ctx.r3.u32))
ITC_COLLISION_WORLD(820FEAF8, ctx.r3.u64 = TrackCollisionResetWorld())
// No arguments; r3 not kept (no caller reads it). The update's guest calls
// as its adapter's.
ITC_COLLISION_WORLD(820FF050, TrackCollisionTick(ctx.r1.u32 - 144,
                                                 hooks::CollisionWorldUpdateCalls(ctx)))

// --- The mesh's and the route's lifetime ---

// TrackMesh::InitScratch (sub_820F6898) has no adapter: its only caller,
// TrackMesh::Prepare, is native.
ITC_COLLISION_WORLD_PAGES(820F68E8, ctx.r3.u64 = TrackMeshPrepare(ctx.r3.u32))
// A block that isn't the layer's: the original.
ITC_COLLISION_WORLD_PAGES(820F6940, uint32_t r3 = 0;
                          if (!TrackMeshFree(ctx.r3.u32, &r3)) {
                            TrackMeshForgetHostCopy();
                            lifted::original::c820F6940(ctx);
                            return;
                          } ctx.r3.u64 = r3)
ITC_COLLISION_WORLD(820F8600, TrackRoutePrepare(ctx.r3.u32))
ITC_COLLISION_WORLD_PAGES(820F8618, uint32_t r3 = 0;
                          if (!TrackRouteFree(ctx.r3.u32, &r3)) {
                            lifted::original::c820F8618(ctx);
                            return;
                          } ctx.r3.u64 = r3)
// No arguments; r3 isn't kept (its caller doesn't read it). A block to free
// that isn't the layer's: the original.
ITC_COLLISION_WORLD_PAGES(820FEFB0, if (!TrackCollisionUnload()) {
  TrackMeshForgetHostCopy();
  lifted::original::c820FEFB0(ctx);
  return;
})
// Archive::Load's callback: r6 = the mesh.
ITC_COLLISION_WORLD(820F69B0, TrackMeshOnLoaded(ctx.r6.u32))

// --- The mesh's lookups ---

// TrackMesh::SliceKind (sub_820F6A08) has no adapter: its only caller,
// TrackPosition::Update, is native.

// --- The ground ---

// TrackMesh::TriangleInSlice, TriangleNormal, QuadHeight, FindTriangle and
// ColorAt (sub_820F72F8, sub_820F7468, sub_820F7590, sub_820F7818,
// sub_820F6E18), and GroundHeight (sub_820F7AA0) have no adapters: their
// callers in play are native (GroundHeight's: TrackPosition::Update and
// TrackCollision::Ground).
// TrackCollision::Ground (sub_820FE8F8) has no adapter: its callers in
// play, GroundCallback and GroundHits, are native.
// The collision world's +8 (CollisionWorld::Callback).
ITC_COLLISION_WORLD(820FEAB0,
                    ctx.r3.u64 = TrackCollisionGroundCallback(ctx.r3.u32, ctx.r4.u32,
                                                              ctx.r5.u32, ctx.r1.u32 - 96))
// The collision world's second query: r3 = the hit records, r4 = the shape
// (r5 not read). A shape that isn't a box: the original.
ITC_NATIVE_ENTRY_ALWAYS(820FEBD0) {
  
  uint32_t count = 0;
  if (ITC_FLAG(native_collision_world)) {
    ctx.fpscr.disableFlushMode();
  }
  if (!ITC_FLAG(native_collision_world) ||
      !TrackCollisionGroundHits(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32 - 384, &count)) {
    lifted::original::c820FEBD0(ctx);
    return;
  }
  ctx.r3.u64 = count;
}

// --- The track position's cell ---

// TrackMesh::SliceContains, FindSlice and TrackPosition::CrossSection
// (sub_820F6A38, sub_820F6BE8, sub_820F71B0) and FindCell (sub_820F8090,
// from TrackPosition::Update) have no adapters: their callers are native.
// The full searches (never seen in play; their callers are native) have
// entries in place of their lifted copies:
// sub_820F7D70 (TrackMesh::SectionOutcode): r3 = the mesh, r4 = the point,
// r5 = the section's index; r3 = the outcode.
ITC_COLLISION_WORLD(820F7D70,
                    ctx.r3.u64 = TrackMeshSectionOutcode(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32))
// sub_820F6C88 (TrackMesh::NearestSlice): r3 = the section, r4 = the point,
// r5 = the best squared distance (a float, in and out); r3 = the slice or
// -1, sign-extended as the original's.
// The float stored back only where NearestSlice changed it (the original's
// stores).
ITC_COLLISION_WORLD(820F6C88, const uint32_t before = guest::LoadU32(ctx.r5.u32);
                    float best = std::bit_cast<float>(before);
                    const uint32_t slice = TrackMeshNearestSlice(ctx.r3.u32, ctx.r4.u32, &best);
                    if (std::bit_cast<uint32_t>(best) != before) {
                      guest::StoreU32(ctx.r5.u32, std::bit_cast<uint32_t>(best));
                    } ctx.r3.u64 = uint64_t(int64_t(int32_t(slice))))
// sub_820F7EE8 (TrackPosition::SearchLinked) and sub_820F7E30
// (TrackPosition::SearchAll): r3 = the track position, r4 = the point, r5 =
// the mesh; r3 = 1 when found, else 0.
ITC_COLLISION_WORLD(820F7EE8,
                    ctx.r3.u64 = TrackPositionSearchLinked(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32))
ITC_COLLISION_WORLD(820F7E30,
                    ctx.r3.u64 = TrackPositionSearchAll(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32))

// r3 = the track position; the originals' frames (144 and 128 bytes down).
// r3 left as it came (no caller reads it). They call the course's route's
// Follow and Point (src/track_route/) natively whatever --native_track_route
// says.
ITC_COLLISION_WORLD(820F8470, TrackPositionUpdate(ctx.r3.u32, ctx.r1.u32 - 144))
ITC_COLLISION_WORLD(820F8578, TrackPositionInit(ctx.r3.u32, ctx.r1.u32 - 128))

// --- The route ---

// Archive::Load's callback: r6 = the route; r3 comes back as 12 (the
// original's count of route bits).
ITC_COLLISION_WORLD(820F9050, TrackRouteOnLoaded(ctx.r6.u32); ctx.r3.u64 = 12)

// --- The wall query ---

// WallQuery::GatherCells, AddCell, AddHit, ModeSkips, IgnoresWall,
// CornersThroughWall, EdgesAcrossWall, TestCell and
// TrackCollision::QueryWalls (sub_820FC188, sub_820FC110, sub_820FC2E0,
// sub_820FC870, sub_820FD6D8, sub_820FC3C8, sub_820FC900, sub_820FDC18,
// sub_820FDF38) and Segments::Intersect2D (sub_820FC658) have no adapters:
// their callers are native.
// The collision world's first query ([0x826C2D78]): r3 = the hit records,
// r4 = the shape record (r5 not read); the query and its temporaries are
// host locals (its frame isn't written). A shape that isn't a box: the
// original.
ITC_NATIVE_ENTRY_ALWAYS(820FF1B0) {
  
  uint32_t count = 0;
  if (ITC_FLAG(native_collision_world)) {
    ctx.fpscr.disableFlushMode();
  }
  if (!ITC_FLAG(native_collision_world) ||
      !TrackCollisionWallHits(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32 - 1584, &count)) {
    lifted::original::c820FF1B0(ctx);
    return;
  }
  ctx.r3.u64 = count;
}
