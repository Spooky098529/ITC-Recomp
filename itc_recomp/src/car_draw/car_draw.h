// The car scene's draw of one scene model as plain C++ (B7 in
// docs/rexglue-removal.md; the functions are in docs/functions/car-draw.md,
// the fields in docs/known-data.md). The data is guest data shared with the
// recompiled code, so these work on guest memory with the originals' loads
// and stores in their order: the scalar float work as the translated code's
// doubles rounded to single (fused where the original fuses), the vector
// work on SSE vectors with flush-to-zero on as the translation turns it on
// (built with -ffp-model=strict, CMakeLists.txt). Each takes `stack`, the
// guest r1 at entry, and keeps the original's frame: its back chain written
// as stwu does (not its saved registers), its temporaries at the original's
// offsets, its callees run from it (so the world matrices and products the
// recorder and the interpolation see sit at the same guest addresses).
// Expect flush-to-zero off at entry (the adapters turn it off). Adapters:
// src/hooks/car_draw.cpp; each function's adapter falls back to its
// original where the plain C++ declines (nullopt, with nothing done).
//
// Part 1 (the shared leaves): Model::Draw, CarPart::Draw, Matrix::Shadow,
// CarLighting::Gather, LightKit::BlinkLevel, BlinkTimers::Advance and
// SceneModel::IsNearPlayerHeight. Native callers call these directly (only
// with the callees' plain C++ native: hooks::CarDrawCalleesNative), and
// where one declines, make the original's guest call from the same frame.

#pragma once

#include "car_draw/noted_matrices.h"
#include "scenery_lists/scenery_lists.h"

#include <array>
#include <bit>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace load_poll {
struct Calls;
}
namespace memory {
struct Layout;  // memory/host_copy.h
}
namespace owner_fields {
struct Classes;  // action_mappers/action_mappers.h
}
namespace second_set {
struct ReleaseCalls;
}

namespace car_draw {

// What the plain C++ can't do itself: the guest calls it makes from the
// original's frame.
struct Calls {
  // The render queue's slot 4 and the draws' guest calls (the scenery
  // lists' DrawCalls, hooks::SceneryListsDrawCalls).
  scenery_lists::DrawCalls draw;
  // memcpy's original (sub_825A7410) from the frame at `sp` with `lr`,
  // where native::Buffers_Memcpy declines.
  std::function<void(uint32_t to, uint32_t from, uint32_t bytes, uint32_t sp, uint32_t lr)>
      memcpy;
  // Any guest function `function` from the frame at `sp` with `lr`, r3 on
  // from `regs` (`count` of them, all 64 bits); its r3 (64 bits). The
  // callees still lifted (the morph's job maker) and the originals where a
  // plain C++ declines.
  std::function<uint64_t(uint32_t function, const uint64_t* regs, int count, uint32_t sp,
                         uint32_t lr)>
      call;
  // As `call`, with the r28, r24 or both the original's callee would
  // find (CarPart::Draw's depth pass and Model::DrawShapeDepth hand r28 to
  // their recorder's context, Model::Draw r24): not carried (the rewiring,
  // stage 3: only the recorder's context's diagnostic words read them), so
  // `call` itself.
  std::function<uint64_t(uint32_t function, const uint64_t* regs, int count, uint32_t sp,
                         uint32_t lr, uint64_t r28)>
      call_r28;
  std::function<uint64_t(uint32_t function, const uint64_t* regs, int count, uint32_t sp,
                         uint32_t lr, uint64_t r24)>
      call_r24;
  std::function<uint64_t(uint32_t function, const uint64_t* regs, int count, uint32_t sp,
                         uint32_t lr, uint64_t r24, uint64_t r28)>
      call_r24_r28;  // PoolMaker2::MakeMorphJob's plain C++ (sub_820AC7F0, the second pool
  // maker's slot 1; morph_jobs::MakeJob) for `maker` and the morph record,
  // from the frame at `sp`: the job (0 when operator new gives 0). nullopt,
  // with nothing done, where it doesn't run natively (--native_morph_jobs
  // off, operator new not native) and the maker's slot is called instead.
  std::function<std::optional<uint32_t>(uint32_t maker, uint32_t morph, uint32_t sp)>
      make_morph_job;
};

// What a function leaves in r3: in the context already (`in_ctx`, the last
// guest call's or render queue call's), or `r3` (all 64 bits).
struct Left {
  bool in_ctx = false;
  uint64_t r3 = 0;
};

// What a draw leaves in r3: the last render queue call's r3 (`queued`; the
// adapter leaves the guest call's registers), or `r3`.
using Draw = scenery_lists::SceneryDraw;

// --- The part draws (car_draw.cpp) ---

// Model::Draw's frame.
constexpr uint32_t kModelDrawFrame = 176;
// Model::DrawShapeDepth's frame (CarPart::Draw's depth pass tail-calls it).
constexpr uint32_t kDrawShapeDepthFrame = 160;

// Model::Draw (sub_820D04E8): r3 = the model, r4 = the view-projection, r5
// = the world matrix, r6 = the shape, r7 = draw the depth entry too.
// Nothing when the model's +28 is 0 (r3 the model) or
// Model::IsShapeVisible answers 0 (its product at the frame's - 96; r3 its
// answer); then on the command list [0x8296B918] a chunk with two 3-slot
// entries, Recorder::RecordObject (inside the interpolation's hooks, with
// the context its wrapper keeps: the return address 0x820D0564 and r24-r31
// = `caller_r24`, the world matrix, the shape, the view-projection,
// 0x82970000, the second and first entries, the model) and
// RecordSceneLights; each group (0, then 1) with materials: its entry's +2
// = 3, +4 the object's header, +18 = 3, +20 the lights' header, +34 = 4,
// +36 = Model::RecordMaterials(model, shape, group, 1) (its frame 288 below
// this one), handed to the render queue with the key [0x8296B90C] (group 0,
// return address 0x820D05EC) or [0x8296B900] (0x820D0654) and the header's
// +72 as the depth; with `depth_too`, a 2-slot chunk (+2 = 3, +4 the
// header, +18 = 4, +20 = Model::RecordShapeDepth(model, shape, 0, 0, 0))
// when group 0 has materials, with [0x8296B908] (0x820D06E4). r3 as the
// original leaves it (0 where the last material count was 0). nullopt, with
// nothing done, where a recorder would decline (a vertex declaration the
// plain C++ leaves to the original, more than 4 textures on a material, a
// chunk open on another list, no room for every slot).
std::optional<Draw> ModelDraw(const Calls& calls, uint32_t stack, uint32_t model,
                              uint32_t view_projection, uint32_t world, uint32_t shape,
                              uint32_t depth_too, uint32_t caller_r24);

// CarPart::Draw (sub_820D06F0): r3 = a point record (+4 the model, +228 the
// shape): nothing when the model is 0 (r3 0); with r7 set,
// Model::DrawShapeDepth(model, r4, r5, shape, 0, 0, 0) (a tail call: its
// frame below `stack`; the recorder's context the return address 0x82596D9C
// and r24-r31 = 0, 0, 0, the shape, `caller_r28`, the model, the world
// matrix, the view-projection; its queue call returns to 0x82596E60); else
// Model::Draw(model, r4, r5, shape, r6) (a tail call, the same `stack` and
// `caller_r24`). nullopt, with nothing done, where the draw declines.
std::optional<Draw> CarPartDraw(const Calls& calls, uint32_t stack, uint32_t part,
                                uint32_t view_projection, uint32_t world, uint32_t r6,
                                uint32_t r7, uint32_t caller_r24, uint32_t caller_r28);

// --merged_car_parts (docs/scenery-batches.md, "Next: the car"): while a
// PartBatch is open on this thread (Car::DrawUpdate's parts, wheels and
// interior), Model::Draw's group 0 entries aren't handed to the render
// queue one by one: the batch keeps them, and at its end hands them as one
// entry (each part's constants, lights and materials items in order), or
// each as before where the command list has no room for it.
//
// And a car's parts drawn a group at a time (part_batches.cpp; merged
// objects, docs/scenery-batches.md, "The cars' plan"): a plan made once a
// car (from the parts a batch drew; again when a part's data or materials
// change) picks its parts' opaque group 0 materials, a segment a vertex
// shader. At the next batch their textures are noted as they're recorded
// (MaterialPick::textures); then the segments' materials are put in groups
// (the same state but their textures' layers and offsets), their vertices
// copied (stream 0 with the part's number, the layers and the offsets
// after each vertex) and each group's triangles put part after part in an
// index buffer, in memory the GPU alone reads. From then on each part
// records a state chunk for each group it's the first of (a marker in
// place of its draw), and the batch hands the queue, after the parts' own
// items, each run (parts drawn one after another in a segment with the
// same view-projection and key): its lights, each part's constants and
// marker (its matrices, kCarPartMarkerType), then for each group a state
// chunk and one draw of its triangles of the run's parts, drawn with the
// layer versions and the part versions of the vertex shaders.
class PartBatch {
 public:
  // `sp` a frame below the caller's for the queue's call; `car` the scene
  // model (its plan's key).
  PartBatch(const Calls& calls, uint32_t sp, uint32_t car);
  ~PartBatch();
  PartBatch(const PartBatch&) = delete;
  PartBatch& operator=(const PartBatch&) = delete;
  // A part's group 0 entry (its three items): kept, true; false with no
  // batch open (hand it over yourself).
  static bool Keep(uint32_t entry, uint32_t key, double depth, uint32_t lr);

  // A part's group 0 materials as Model::Draw records them in a batch: the
  // part's own chunk's picks (the joined left out), and a chunk a vertex
  // shader of the joined ones, with markers.
  struct Join {
    std::vector<scenery_lists::MaterialPick> own;
    // A group's state chunk: its first material in the part recorded with
    // a marker in place of its draw.
    struct Piece {
      uint32_t group = 0;
      std::vector<scenery_lists::MaterialPick> picks;
      // Our car draws (draws/cars/cars.h): the material's record, and what
      // its recording sets (stages 0-2's textures, sampler 6's).
      uint32_t record = 0;
      uint32_t textures[3] = {};
      uint32_t environment = 0;
    };
    struct Segment {
      uint32_t segment = 0, segment_part = 0, materials = 0, triangles = 0;
      bool new_run = false;
      std::vector<Piece> pieces;
    };
    std::vector<Segment> segments;
    uint32_t plan_part = 0;
    uint32_t key = 0, world = 0, view_projection = 0;
    // The two matrices' bytes: a pointer can be a scratch matrix written
    // again for the next part (the mirrors), so runs compare these.
    std::array<uint8_t, 64> world_bytes{}, view_projection_bytes{};
  };
  // Model::Draw's group 0 of `model` and `shape` drawn with `world` and
  // `view_projection` under `key`: noted (for the plan), and the picks when
  // the car's plan joins it, true; false to record it as before (no batch,
  // no plan, the part not in it or changed since).
  static bool Prepare(uint32_t model, uint32_t shape, uint32_t world, uint32_t view_projection,
                      uint32_t key, Join& join);
  // The part's chunks recorded: its constants and lights items, and the
  // pieces' chunks in `join.segments`' and their pieces' order.
  static void Committed(const Join& join, uint32_t constants, uint32_t lights,
                        const std::vector<uint32_t>& chunks);

 private:
  struct Entry {
    uint32_t entry, key, lr;
    double depth;
  };
  struct Noted {
    uint32_t model, shape, world;
  };
  struct Run {
    uint32_t segment, first_part, last_part, materials, triangles;
    uint32_t constants, lights, key, world, view_projection;
    std::array<uint8_t, 64> world_bytes, view_projection_bytes;
    // Each part's: its number in the segment, its constants item (its
    // matrices, taken at its marker) and its groups' state chunks (group,
    // chunk).
    struct Piece {
      uint32_t segment_part, constants;
      std::vector<std::pair<uint32_t, uint32_t>> chunks;
      // Our car draws: each chunk's material (model, record) and what its
      // recording set (Join::Piece's).
      struct Material {
        uint32_t model = 0, record = 0;
        uint32_t textures[3] = {};
        uint32_t environment = 0;
      };
      std::vector<Material> materials;
    };
    std::vector<Piece> pieces;
  };
  void Flush();
  bool DoPrepare(uint32_t model, uint32_t shape, uint32_t world, uint32_t view_projection,
                 uint32_t key, Join& join);
  void DoCommitted(const Join& join, uint32_t constants, uint32_t lights,
                   const std::vector<uint32_t>& chunks);
  const Calls& calls_;
  uint32_t sp_;
  uint32_t car_;
  std::vector<Entry> entries_;
  std::vector<Noted> noted_;
  std::vector<Run> runs_;
  std::vector<int32_t> current_run_;  // by segment
  std::vector<uint8_t> used_;         // by plan part
  uint32_t cursor_ = 0;
  bool unplanned_ = false;  // a part with the plan's world not in it
  PartBatch* previous_ = nullptr;
};

// A guest-shaped record's words read through its host owner (car_draw.cpp):
// a point record (schema::CarPart) kept in a host owner's bytes (SceneParts'
// point block, SceneInterior's, SceneTraffic's) or a part model inside one.
// The owner is looked up once (memory::DescribeHandle) with its layout's
// byte classes (owner_fields::ClassesFor); each word is then read from the
// owner's host bytes: a lone word field in the host's order, byte-swapped
// where no scalar member of the owner's layout covers it (those bytes are
// in guest order), else through the layout (memory::LoadOverlay), as a raw
// load gives it. A record
// in guest memory, in a blob or not inside one host object or array element
// is read by address (guest::LoadU32), as before. Under an OwnerScope
// whose owner holds the record, the owner is the scope's (no lookup).
class OwnedWords {
 public:
  explicit OwnedWords(uint32_t record);
  // The word at `address` (inside the record), as guest::LoadU32 gives it.
  uint32_t Load(uint32_t address) const;

 private:
  uint32_t record_ = 0;
  const uint8_t* element_ = nullptr;  // the owner's (or its array element's) bytes
  const memory::Layout* layout_ = nullptr;  // its layout
  const owner_fields::Classes* classes_ = nullptr;  // its bytes' classes
  uint32_t inside_ = 0;               // the record's offset in the element
  uint32_t size_ = 0;                 // the element's size
};

// A typed host owner (a SceneParts or SceneTraffic found through its view's
// direct()) whose records the draws under it read (car_draw.cpp): while it
// lives, OwnedWords on an address inside the owner takes the owner from
// here, by arithmetic, instead of looking it up (memory::DescribeHandle,
// the element's division, the layout's classes) per record. The words read
// are the same: the owner is the object the lookup would find (a host
// object's handle span names it alone, and `object` is its start). The
// calling thread's; scopes nest. Nothing is set when `object` is null (not
// that type's own handle): OwnedWords looks the owner up as before. Only
// for a draw: the owner isn't freed while it draws.
class OwnerScope {
 public:
  OwnerScope(uint32_t owner, const void* object, uint32_t size, const memory::Layout& layout);
  ~OwnerScope();
  OwnerScope(const OwnerScope&) = delete;
  OwnerScope& operator=(const OwnerScope&) = delete;

  struct Span {
    uint32_t start = 0;  // the owner's handle
    uint32_t size = 0;   // its size
    const uint8_t* object = nullptr;
    const memory::Layout* layout = nullptr;
    const owner_fields::Classes* classes = nullptr;
  };

 private:
  Span span_;
  const Span* previous_ = nullptr;
  bool set_ = false;
};

// --- The lighting (lighting.cpp) ---

// Matrix::Shadow (sub_82597FE0, a leaf): r3 = out (4x4), r4 = the light (a
// 4-vector), r5 = a point on the plane, r6 = the plane's normal (16-byte
// aligned): n = the normal normalized (the vector unit's estimate and one
// Newton step; a zero length leaves its zero dot product), stored at `stack`
// - 16 and read back; d = -(n . p), dot = n . L + d L.w; out = dot I - (n,
// d) (x) L, in the original's order and roundings.
void MatrixShadow(uint32_t out, uint32_t light, uint32_t point, uint32_t normal,
                  uint32_t stack);

// CarLighting::Gather's frame.
constexpr uint32_t kGatherFrame = 864;

// CarLighting::Gather (sub_820C9170): r3 = the out record (`out`, the
// register's 64 bits; +0 to +39 ten words, +48 + 64i ten matrices), r4 =
// the world matrix, r5 = the flag (the cone test, shadows and weights); see
// the row in car-draw.md. Its temporaries in its 864-byte frame as the
// original's (the scene's lighting vectors at +224 to +287, the point at
// +112, the 10 lights' list at +288), r3 and r5 saved in the caller's frame
// (`stack` + 20, + 36). Lights::FindNearest, Vec4::Transform
// (debug::Vec4Transform) and cos as plain C++. Returns r3 as the original leaves it (64 bits).
uint64_t CarLightingGather(const Calls& calls, uint32_t stack, uint64_t out,
                           uint32_t world, uint32_t flag);

// --- The light kit's blink (blink.cpp) ---

// LightKit::BlinkLevel (sub_820DC4B0, a leaf): `counter` (r3, frames), a
// (f1, the on fraction), b (f2, the fade), the rate (f3): the period
// int(rate x [0x82002C38] + [0x82000D44]) (fused, single) at `stack` - 16
// and the counter's remainder by it at `stack` - 8 (64-bit words, as the
// original's conversions leave them; a period of 0 or a counter of INT64_MIN
// over -1 logs the trap's warning, as the translation's trap does, and goes
// on with the original's guarded division), t = the remainder over the
// period; the full level [0x82002A3C], or [0x82002A10] in a race ([scene +
// 4] 1) of mode 2 ([[0x826C5B2C] + 32]). Returns f1: the full level while t
// is below a or NaN compares fail as the original's; 0.0 when b is 0.0;
// else the larger fade, the full level above 1.0, 0.0 below 0.0, else times
// the full level.
double LightKitBlinkLevel(uint64_t counter, double a, double b, double rate,
                          uint32_t stack);

// BlinkTimers::Advance (sub_820DC958, a leaf): r3 = a light kit's point
// block (+0 its record's address): the four 64-bit counters at +8 to +32 up
// by 1, then each group whose mode (record +4, +20, +36) is 2 or above has
// its counter (+16, +24, +32) back to 0 once it reaches (rate x
// [0x820056D0] + [0x820056C8]) x [0x820056D8] (doubles, fused; the rates
// record +16, +32, +48), each counter compared through `stack` - 16 as the
// original. The skip on render-only passes (--per_tick_blink_timers) is the
// caller's: hooks::CarDrawBlinkTimersHeld.
void BlinkTimersAdvance(uint32_t block, uint32_t stack);

// --- The height cull (car_draw.cpp) ---

// SceneModel::IsNearPlayerHeight's frame.
constexpr uint32_t kNearPlayerHeightFrame = 192;

// SceneModel::IsNearPlayerHeight (sub_820DAB58): r3 = the scene's pass
// description (+0 the camera pass index), r4 = the scene model's position:
// 1 without vehicles (Vehicle::Get(0) 0) or for passes 4 and above; else the
// player (0, or for pass 2 1, or in the race kind 6 with the race data's
// + 0x59614 2 [0x826C7824] == 0)'s vehicle (Racers::Vehicle; 1 when none),
// its matrix (+3312) copied into the frame's +96 (memcpy, return address
// 0x820DAC1C), (0, 0, 0, 1) at +80 transformed by it (Vec4::Transform in
// place); 0 when |its y - the position's y| is above [0x82002DF4], else 1.
uint32_t SceneModelIsNearPlayerHeight(const Calls& calls, uint32_t stack,
                                      uint32_t pass, uint32_t position);

// --- The morph (morph.cpp) ---
//
// Part 2: XGSetVertexBufferHeader, WorkMem::AllocVertexBuffer,
// Model::QueueJobRelease and Model::MorphShape.

// XGSetVertexBufferHeader's frame.
constexpr uint32_t kXgVertexBufferHeaderFrame = 128;

// XGSetVertexBufferHeader (sub_8235A688): r3 = the length in bytes, r4 =
// the usage, r5 = the pool (not read), r6 = the offset, r7 = the header:
// the 32 bytes cleared (memset), +0 = 1 (0x00200001 with usage bit 0x4, |
// 0x00400000 with bit 0x200), +4 = 1, +20 = 0xFFFF0000, +24 = offset | 3,
// +28 = (length & 0x03FFFFFC) | (+28's bit 0x08000000, 0 after the clear) |
// 0x10000000 | 2. Its frame's back chain. Returns r3: the header (memset's).
uint32_t XgSetVertexBufferHeader(uint32_t length, uint32_t usage, uint32_t offset,
                                 uint32_t header, uint32_t stack);

// WorkMem::AllocVertexBuffer's frame.
constexpr uint32_t kAllocVertexBufferFrame = 128;

// WorkMem::AllocVertexBuffer (sub_8258A9E8): r3 = where the header's
// address goes, r4 = bytes: from the current buffer i ([0x8296B780]), the
// header 0x82957780 + 32 x (1,280 i + [0x8296B798 + 4i]) set up
// (XGSetVertexBufferHeader(bytes, 0, 1, the bytes used, header), its frame
// below this one) and made absolute (Resource::Relocate with the buffer's
// start [0x8296B7A8 + 4i]), the header count up by 1, the bytes used
// ([0x8296B7A0 + 4i]) up by r4 and rounded up to 128, [r3] = the header.
// Returns r3: the memory, the start plus the bytes used before. nullopt,
// with nothing done, where the original would print a debug message
// (WorkMemFits false; it returns the buffer's start then).
std::optional<uint32_t> WorkMemAllocVertexBuffer(uint32_t header_out,
                                                 uint32_t bytes, uint32_t stack);

// Model::QueueJobRelease's frame.
constexpr uint32_t kQueueJobReleaseFrame = 144;

// Model::QueueJobRelease (sub_82594E88): r3 = the model (not read), r4 = a
// job. The original put command 22 on the command list for the replay
// (which waited for the job, marked it and deleted it after the frame);
// done here instead, nothing recorded: unless the job's slot 2 says it's
// released, its slot 1 (the wait) and slot 3 (the mark), and it's deleted
// (slot 0, r4 = 1) at a release in a later frame. Guest calls from this
// frame. Not reached in play since Model::MorphShape and SkinShape blend in
// place (docs/shader-rework.md, step 5). r3 the job.
std::optional<Left> ModelQueueJobRelease(const Calls& calls, uint32_t job,
                                         uint32_t stack);

// Model::MorphShape's frame.
constexpr uint32_t kMorphShapeFrame = 128;

// Model::MorphShape (sub_82595110): r3 = the model, r4 = a morph record
// (Morph::SetUp's), r5 = the base shape's index (64 bits: the shape at
// [model + 40] + 544 x r5): stream 0's bytes ([[shape + 400] + 12]) from the
// work memory (the header's address to the shape's +412, the memory to
// +416), stream 1's the same (+420, +424) unless 0 (+424 = 0); the record's
// +8 and +12 = +416 and +424. The original, with the pool maker
// [0x8296B914], made a job (the maker's slot 1) blending on a worker thread
// and queued its release (Model::QueueJobRelease: command 22 for the
// replay); here Morph::Blend(record) runs in place either way (its plain
// C++, else its original returning to 0x825951CC: what the original did
// without a maker), so the vertices are there when our car draws read them
// (docs/shader-rework.md, step 5), and [+408] + 20 = 0. +428 = 1. nullopt,
// with nothing done, where an allocation would print its debug message.
std::optional<Left> ModelMorphShape(const Calls& calls, uint32_t model,
                                    uint32_t morph, uint64_t shape_index, uint32_t stack);

// --- The light kit (light_kit.cpp) ---
//
// Part 2: SceneLights::Draw, LightPoints::DrawFront, DrawSides, DrawRear,
// their neons, LEDs and spots (the LEDs and spots never seen in play; ported
// by reading, step 5 of docs/shader-rework.md) and LightKit::ChaseLevel.

// SceneLights::Draw's frame, LightPoints::Draw*'s and the neons'.
constexpr uint32_t kSceneLightsDrawFrame = 976;
constexpr uint32_t kLightPointsDrawFrame = 304;
constexpr uint32_t kNeonDrawFrame = 112;

// The light kit's three groups: the front bumper (kit + 144, the record's
// mode +4, its fractions and rate +8 to +16), the side skirts (+4480, +20,
// +24 to +32) and the rear bumper (+8816, +36, +40 to +48).
enum class LightGroup { kFront, kSides, kRear };

// LightPoints::DrawFrontNeon (sub_820DCC10), DrawSidesNeon (sub_820DD0B0),
// DrawRearNeon (sub_820DD5C0): r3 = the group (+0 the record), r4 = its
// counter, r5 = the block, r6 = the view-projection: the level
// LightKit::BlinkLevel(counter, the record's fractions and rate) (at this
// frame), PartModel::SetAlpha(group +20, +244, level), CarPart::Draw(group
// + 16, r6, the block's +16, 0, 0) (its original where it declines,
// returning after its call). `caller_r24` and `caller_r28` the registers
// CarPart::Draw sees (its callers don't change them).
Left LightPointsDrawNeon(const Calls& calls, LightGroup which, uint32_t stack,
                         uint32_t group, uint64_t counter, uint32_t block,
                         uint32_t view_projection, uint32_t caller_r24, uint32_t caller_r28);

// The LEDs' phase t (LightPoints::DrawFrontLeds' and the like's start): the
// period fctiwz(rate x [0x82002C38] + [0x82000D44], single, fused), the
// counter's remainder in it over it (traps as BlinkLevel's).
double LightKitPhase(uint64_t counter, double rate);

// LightKit::ChaseLevel (sub_820DC5C8, a leaf): r3 = a group's counter, f3
// its rate (f1 and f2, its fractions, not read), r7 = the LED count, r8 =
// an LED's index: t, the counter's phase in the period (rate x [0x820056D0]
// + [0x820056C8], doubles fused, truncated; traps as BlinkLevel's); 0.0
// outside the window index / (count + 5) to (index + 5) / (count + 5); in
// it x = (t - its start) / its width, x [0x820021F4] below [0x82002208],
// else 1 - (x - [0x82002208]) x [0x82002A40] (fused, single); the full
// level ([0x82002A3C], [0x82002A10] in a race of mode 2, as BlinkLevel's)
// above 1.0, 0.0 below 0.0, else x times it. Returns f1.
double LightKitChaseLevel(uint64_t counter, double rate, int32_t count, int32_t index);

// LightPoints::DrawFrontLeds (sub_820DCC70), DrawSidesLeds (sub_820DD110),
// DrawRearLeds (sub_820DD620), in a 160-byte frame below `stack`: r3 = the
// group, r4 = its counter, r5 = the block, r6 = the view-projection: the
// 11 LEDs (records group + 256 + 240k, models +260, shapes +484) each
// PartModel::SetAlpha(level) then CarPart::Draw(record, r6, block + 16, 0,
// 0), by the record's mode: 2 all at 1.0; 3 one pulse level (t, the phase
// as BlinkLevel's, below [0x82001BE4]: t x [0x820021E8], else 1 - (t -
// it) x [0x820021E8]); 4 a chase up (indices 1 to 11) while t is below
// [0x82001BE4], else down (10 to 0); 5 up; 6 down (ChaseLevel with the
// count 11). Never seen in play; ported by reading the lifted code.
Left LightPointsDrawLeds(const Calls& calls, LightGroup which, uint32_t stack, uint32_t group,
                         uint64_t counter, uint32_t block, uint32_t view_projection);

// LightPoints::DrawFrontSpots (sub_820DCF98), DrawSidesSpots (sub_820DD438),
// DrawRearSpots (sub_820DD948), in a 144-byte frame below `stack`: r3 = the
// group, r5 = the block, r6 = the view-projection: the six spots (records
// group + 2896 + 240k, models +2900, shapes +3124) PartModel::SetAlpha 1.0,
// then CarPart::Draw(record, r6, block + 16, 0, 0) by the record's mode: 7
// all six, 8 spots 0, 1, 4, 5, 9 spots 0 and 5; the sides also 10 spots 0
// and 1, 11 spots 0 to 2. Never seen in play; ported by reading.
Left LightPointsDrawSpots(const Calls& calls, LightGroup which, uint32_t stack, uint32_t group,
                          uint32_t block, uint32_t view_projection);

// LightPoints::DrawFront (sub_820DDAE8), DrawSides (sub_820DDB98),
// DrawRear (sub_820DDC48): by the record's mode (unsigned): 0 nothing (r3
// the group); 1 the neon; up to 6 the LEDs (sub_820DCC70, sub_820DD110,
// sub_820DD620); up to 9 (the sides 11) the spots (sub_820DCF98,
// sub_820DD438, sub_820DD948); above, nothing. Each with the
// view-projection copied (memcpy) into this frame (+208 the neon's, +80 the
// LEDs', +144 the spots').
Left LightPointsDraw(const Calls& calls, LightGroup which, uint32_t stack,
                     uint32_t group, uint64_t counter, uint32_t block, uint32_t view_projection,
                     uint32_t caller_r24, uint32_t caller_r28);

// SceneLights::Draw (sub_820DDE58): r3 = the light kit, r4 = the scene
// model's block; see the row in car-draw.md. The local SceneModelBlock at
// the frame's +208 (its w's at +144), nothing more without bit 0x8 of the
// scene's ([0x826C2E44]) pass mask +5132; the block copied in (memcpy); the
// view-projection at +144 (Matrix::Copy, noted for interpolation): camera
// pass 0's in the front end (the kit's scene's +4 0; the copy's +68 the
// float at 0x820029D8, its world the identity first with the block's +724
// set), else the scene's +5084's (address 144 when disabled);
// BlinkTimers::Advance(kit + 96) when the kit's scene's +5048 is 0 and
// `advance_blink` (false on a render-only pass with --per_tick_blink_timers:
// hooks::CarDrawBlinkTimersHeld); [0x826C5104] flipped, the three groups
// drawn (each with a fresh copy of the view-projection at +80) and it
// flipped back.
Left SceneLightsDraw(const Calls& calls, uint32_t stack, uint32_t kit,
                     uint32_t block, bool advance_blink, uint32_t caller_r24,
                     uint32_t caller_r28);

// --- The parts' small draws (parts.cpp) ---
//
// Part 3: the PartsPoints draws of docs/functions/car-draw.md that only
// draw records (CarPart::Draw), with PartModel::SetPair1002Alpha's
// window alphas, the number plates' textures, the bonnet's hinge and the
// mirrors' depth draws. r3 = the group (or the record), r4 = the scene
// model's block (+4 its flag bits, +16 the world, +628 to +640 its
// alphas and angle), r5 = the camera pass (its +144 the view-projection).
// Each keeps the original's frame (its back chain, its temporaries) and
// draws from it; `caller_r24` is r24 at its entry (Model::Draw's recorder
// context; none of them changes it). CarPart::Draw's original runs from
// the same frame (with the same return address) where its plain C++
// declines. Each returns r3 as the original leaves it: the group where it
// draws nothing, else the last draw's.

// CarPart::Draw(part, view_projection, world, 0, depth) from `frame`
// returning to `lr`: its plain C++, else its original from that frame (r24 =
// `r24` and r28 = `r28` during it, all 64 bits, for its Model::Draw's and the
// depth pass's recorder contexts; the plain C++ takes their low words). What
// it leaves in r3. The parts' draws share it.
Left PartsDrawRecord(const Calls& calls, uint32_t frame, uint32_t part,
                     uint32_t view_projection, uint32_t world, uint32_t depth, uint64_t r24,
                     uint64_t r28, uint32_t lr);

// The frames.
constexpr uint32_t kPartsSmallFrame = 112;
constexpr uint32_t kPartsFrame = 128;
constexpr uint32_t kPartsBonnetFrame = 528;
constexpr uint32_t kPartsShadowFrame = 256;

// PartsPoints::DrawFrontBumperLights (sub_820DE1C8, a 128-byte frame):
// records 0, 1 (r6 0) or 2, by the block's bits 0x1, 0x2, 0x4 records 3, 4,
// 5, then SetPair1002Alpha(record 6, the block's +636) and record 6.
Left PartsDrawFrontBumperLights(const Calls& calls, uint32_t stack,
                                uint32_t group, uint32_t block, uint32_t pass, uint32_t r6,
                                uint32_t caller_r24);
// PartsPoints::DrawRearBumperLights (sub_820DE3C0, 128): record 0, by the
// block's bits 0x1, 0x10, 0x2, 0x4 records 1, 2, 3, 4.
Left PartsDrawRearBumperLights(const Calls& calls, uint32_t stack, uint32_t group,
                               uint32_t block, uint32_t pass, uint32_t caller_r24);
// PartsPoints::DrawLeftDoorPanel (sub_820DE6E0, 128) and DrawRightDoorPanel
// (sub_820DE8C8): nothing unless record 0 has a model; record 6 with the
// door's matrix (+6016), then with the block's bit 0x2 (left) or 0x4
// (right) record 7 + the parts record's (+6084) +28, the same matrix.
Left PartsDrawDoorPanel(const Calls& calls, bool right, uint32_t stack,
                        uint32_t group, uint32_t block, uint32_t pass, uint32_t caller_r24);
// PartsPoints::DrawDoorWindows02 (sub_820DE760, 112; records 2 and 3, the
// block's +628) and DrawDoorWindows01 (sub_820DE948; records 4 and 5,
// +632): nothing unless record 0 has a model; SetPair1002Alpha on both,
// then both drawn with the door's matrix.
Left PartsDrawDoorWindows(const Calls& calls, bool first, uint32_t stack,
                          uint32_t group, uint32_t block, uint32_t pass, uint32_t caller_r24);
// PartsPoints::DrawDoorsBody (sub_820DEA88, 112): record 11, then record 12
// + k where k, the parts record's (+5520) +12, is below 11 (signed).
Left PartsDrawDoorsBody(const Calls& calls, uint32_t stack, uint32_t group,
                        uint32_t block, uint32_t pass, uint32_t caller_r24);
// PartsPoints::DrawDoorsWindows (sub_820DEAF0, 128): SetPair1002Alpha on
// records 0 and 1 (the block's +632), records 0, 1, 2, then with bit 0x2
// record 3 + k, with 0x4 record 7 + k (k the parts record's +28).
Left PartsDrawDoorsWindows(const Calls& calls, uint32_t stack, uint32_t group,
                           uint32_t block, uint32_t pass, uint32_t caller_r24);
// PartsPoints::DrawFendersBody (sub_820DED88, 112): records 5 and 6.
Left PartsDrawFendersBody(const Calls& calls, uint32_t stack, uint32_t group,
                          uint32_t block, uint32_t pass, uint32_t caller_r24);
// PartsPoints::DrawFenderLights (sub_820DEDD8, 128): records 0, 1 (r6 0) or
// 2, by bits 0x2 and 0x4 records 3 and 4.
Left PartsDrawFenderLights(const Calls& calls, uint32_t stack, uint32_t group,
                           uint32_t block, uint32_t pass, uint32_t r6, uint32_t caller_r24);
// PartsPoints::DrawCabinWindow02 (sub_820DEF38, 112): with bit 0x8 record
// 0; SetPair1002Alpha(record 3, +628), record 3.
Left PartsDrawCabinWindow02(const Calls& calls, uint32_t stack, uint32_t group,
                            uint32_t block, uint32_t pass, uint32_t caller_r24);
// PartsPoints::DrawCabinWindow01 (sub_820DEFA8, 128):
// SetPair1002Alpha(record 2, +632), record 2, with bit 0x8 record 1.
Left PartsDrawCabinWindow01(const Calls& calls, uint32_t stack, uint32_t group,
                            uint32_t block, uint32_t pass, uint32_t caller_r24);
// PartsPoints::DrawEngine (sub_820DF070, 112): records 0 and 1.
Left PartsDrawEngine(const Calls& calls, uint32_t stack, uint32_t group,
                     uint32_t block, uint32_t pass, uint32_t caller_r24);
// PartsPoints::DrawFrontBumper (sub_820DF308, 112) and DrawRearBumper
// (sub_820DF458): the body (record 7, or 5 at the rear), then the number
// plate's model m (+1924, or +1444) gets its texture (+456: the group's
// +2644, or +1684, with the group's +2640, or +1680, set, m set, the race
// mode not 7 or 8 and [0x82816E3C] 0; else XPR::GetTexture(the scene's
// +4648, 0)) and +432 = 1 around the plate's draw (record 8 + the car
// record's (+2648) +3684, or record 6). The front draws no plate without
// m; the rear still writes m's +456 and +432 (guest words 456 and 432
// with no model), as the original.
Left PartsDrawFrontBumper(const Calls& calls, uint32_t stack, uint32_t group,
                          uint32_t block, uint32_t pass, uint32_t caller_r24);
Left PartsDrawRearBumper(const Calls& calls, uint32_t stack, uint32_t group,
                         uint32_t block, uint32_t pass, uint32_t caller_r24);
// PartsPoints::DrawBonnet (sub_820E0998, 528): nothing unless record 0 has
// a model; in the front end (the scene's +4 0) the world opened about the
// hinge: the block's +640 clamped to [0.0, pi] (at +80), an identity (+96,
// copied to +160) turned by it (Matrix::RotateX), times record 0's
// inverse (+80, copied to +352) on the left, its matrix (+16, copied to
// +416) and the block's world on the right (Matrix::Multiply and Copy,
// noted for interpolation, the 1.0 w's written before each multiply as
// the original); in a race the block's world. Then record 1 with it.
Left PartsDrawBonnet(const Calls& calls, uint32_t stack, uint32_t group,
                     uint32_t block, uint32_t pass, uint32_t caller_r24);
// The doors' and the headlight body's frames.
constexpr uint32_t kPartsDoorFrame = 720;
constexpr uint32_t kPartsHeadlightBodyFrame = 784;

// PartsPoints::DrawLeftDoor (sub_820E0B40, 720) and DrawRightDoor
// (sub_820E0E38, the same code; the block's +676 and +680 for +660 and
// +664, the turn by -theta): nothing unless record 0 has a model (r3 the
// group); theta (+660) and phi (+664) clamped to [0.0, pi]; the door's
// matrix kept at the group's +6016 for the later door draws: with the car
// record's ([group + 6080]) +3688 0, record 0's inverse (+80, memcpy'd to
// +544) x the identity turned by theta about y (+480, Matrix::RotateY) x
// its matrix (+16, to +608), else the identity turned by -phi about x and
// theta about y (+288) about record 1's matrices (+256 to +544, +320 to
// +608); then x the block's world (into +224, copied back). Records 11, 12
// (or 13 with +3688 set) and 14 + k (k the parts record's +12, below 11)
// drawn with it, r28 = the pass. The multiplies and copies noted for
// interpolation with the original's return addresses.
Left PartsDrawDoor(const Calls& calls, bool right, uint32_t stack,
                   uint32_t group, uint32_t block, uint32_t pass, uint32_t caller_r24);
// PartsPoints::DrawHeadlightBody (sub_820E13E0, 784): nothing unless record
// 0 has a model (r3 the group); the pop-up's matrix kept at the group's
// +3120 for DrawHeadlights: the angle, with the block's +688 set its +692
// clamped to [0.0, the group's +3184], else +3184 or 0.0 with the block's
// bits 0x1 or 0x40; record 0's inverse x the identity turned by -angle
// about x x its matrix x the block's world (the identity at +480 or +608
// by the path). Record 12 drawn with it, r28 = the pass.
Left PartsDrawHeadlightBody(const Calls& calls, uint32_t stack, uint32_t group,
                            uint32_t block, uint32_t pass, uint32_t caller_r24);
// PartsPoints::DrawMirror (sub_820E1138, 256; `world` its r6) and
// DrawWithShadow (sub_820E1260; `world` the block's +16): the record
// drawn, then when the pass description's (the scene's +5072) camera pass
// (+16) is enabled and its +60 has bit 0x100, that pass's view-projection
// (memcpy to +144) times the description's +112 on the left (into +80,
// its w's 1.0 first; copied back to +144), the render queue's keys
// [0x8296B8FC] and [0x8296B8F8] saved to its +76 and +80 and set to its
// +56, the record drawn depth-only with it (r28 = the world for its
// recorder's context) and the keys put back.
Left PartsDrawShadowed(const Calls& calls, bool mirror, uint32_t stack,
                       uint32_t record, uint32_t pass, uint32_t world, uint32_t caller_r24);

// --- The head and tail lights (lamps.cpp) ---
//
// Part 4: PartsPoints::DrawTailLights and DrawHeadlights with their
// camera-facing glows: the lamps' records through CarPart::Draw, then, by
// the block's bits, the scene's glow model ([0x826C2E44] + 480) colored
// (PartModel::SetMaterials) and drawn through Model::Draw at each glow node,
// turned to face the camera (Matrix::TransposeRotation of the pass's view,
// Projector::Matrices), with [0x826C5104] flipped around them. The matrices
// built in the original's frame at its offsets (the identities as stvx
// stores them, copied doubleword by doubleword), the multiplies and copies
// matrix_math's noted for interpolation with the original's return
// addresses; the material passes' and the projector's plain C++ (their
// originals from this frame where they decline). The glows' Model::Draw
// sees r24 = 0 (the tail lights) or 0x826C0000 (the headlights), as the
// original's registers hold it there; the lamps' records `caller_r24`.

constexpr uint32_t kPartsTailLightsFrame = 1568;
constexpr uint32_t kPartsHeadlightsFrame = 1552;

// PartsPoints::DrawTailLights (sub_820DF8B0): r3 = the group (pb + 27680),
// r4 = the block, r5 = the camera pass; `caller_r28` r28 at entry (the
// lamps' CarPart::Draw sees it). See the row in car-draw.md.
Left PartsDrawTailLights(const Calls& calls, uint32_t stack, uint32_t group,
                         uint32_t block, uint32_t pass, uint32_t caller_r24,
                         uint32_t caller_r28);
// PartsPoints::DrawHeadlights (sub_820E1690): r3 = the group (pb + 24480),
// r4 = the block, r5 = the camera pass, r6 and r7 the color table's index
// and sub-index (TableVector). Nothing when record 0 has no model (r3 the
// group).
Left PartsDrawHeadlights(const Calls& calls, uint32_t stack, uint32_t group,
                         uint32_t block, uint32_t pass, uint64_t index, uint64_t sub,
                         uint32_t caller_r24);

// --- The shadows (shadows.cpp) ---
//
// Part 5: PartsPoints::DrawShadows, the shadow shapes into the depth
// passes, plain and flattened away from up to three nearby lights.

constexpr uint32_t kPartsShadowsFrame = 1808;

// PartsPoints::DrawShadows (sub_820E1D88): r3 = the shadows group (pb +
// 36096), r4 = the block (r5 and r6 aren't read). The ten w words of the
// record at +1040 set to 1.0; in a race (the scene's +4 1)
// CarLighting::Gather(frame + 1040, the block's world, 1). Nothing more
// unless records 0 and 3 have models (r3 the gather's, or the group); the
// block's world memcpy'd to +80. Then, each under its key (the render
// queue's [0x8296B8FC] and [0x8296B8F8] saved to the pass description's
// +76 and +80, both set to the key, put back), four Model::DrawShapeDepth
// draws (record 0's model, the shapes of records 0 and 3, groups 0 and 1;
// r28 0x82970000 in their recorder's context): with the pass at d +4
// enabled and d +60 bit 0x4, its view-projection (memcpy'd to +976), key d
// +32; with the pass at d +8 enabled (else nothing more), its
// view-projection (to +144): bit 0x10, key d +36; then for lights 0 to 2,
// with the gathered word at +1040 + 4i set and bit 0x20 << i, key d + 40 +
// 4i, the world times the light's shadow matrix (+1088 + 64i) into the
// original's products. Outside a race the gathered words are the stack's,
// read as the original reads them. r3 as the original leaves it.
Left PartsDrawShadows(const Calls& calls, uint32_t stack, uint32_t group,
                      uint32_t block);

// --- The parts' top (parts.cpp) ---
//
// Part 6: SceneParts::Draw and the two lists it picks from, which call every
// draw above in the original's order from their frames (the parts' draws'
// plain C++, CarPart::Draw's for the single records), with r24 and r28 as
// the original's registers hold them at each call (r24 the caller's, then
// the rear bumper's group in the front end from the rear bumper on, the
// cabin's group in the race from the cabin's windows on; r28 the block's
// world).

constexpr uint32_t kPartsFrontEndFrame = 240;
constexpr uint32_t kPartsRaceFrame = 176;

// PartsPoints::DrawFrontEnd (sub_820E2448): r3 = the parts' point block, r4
// = the block; every part with camera pass 0 (0x826BAC00); the mirrors'
// worlds the doors' matrices memcpy'd to the frame's +80. See the row in
// car-draw.md. r3 as the last draw (the headlights') leaves it.
Left PartsDrawFrontEnd(const Calls& calls, uint32_t stack, uint32_t points,
                       uint32_t block, uint32_t caller_r24);
// PartsPoints::DrawRace (sub_820E2760): r3 = the parts' point block, r4 =
// the block; the camera pass the scene's current one ([[0x826C2E44] +
// 5072], 0 when disabled), the shadows first. r3 as the last draw (the rear
// bumper's lights') leaves it.
Left PartsDrawRace(const Calls& calls, uint32_t stack, uint32_t points,
                   uint32_t block, uint32_t caller_r24);
// SceneParts::Draw (sub_820E2EE8, no frame: tail calls): r3 = the parts
// object (`parts`, all 64 bits), r4 = the block: by its scene's ([r3 +
// 37284]) +4, 0 the front end's list, 1 the race's (each with r3 + 176),
// nothing above (r3 as it came).
Left ScenePartsDraw(const Calls& calls, uint32_t stack, uint64_t parts,
                    uint32_t block, uint32_t caller_r24);


// --- The interior (interior.cpp) ---
//
// Part 7: the interior's draws (pool 3 of the second set): the dial and
// meter faces, the digital speedometer, the seats, the roll cage, the
// steering wheel and the body, the front end's and the race's lists and
// SceneInterior::Draw over them with the accessory. Every record through
// CarPart::Draw's plain C++ (its original from the same frame and return
// address where it declines), the aftermarket seats through Model::Draw's,
// PartModel::SetTexture's and Accessory::SetTexture's plain C++; the
// cockpit dials' needles (Dash::PoseTachometer sub_820E42E8 and
// Dash::PoseDials sub_820E45A8, src/hooks/cockpit_dials.cpp) and
// Accessory::Draw (not seen in play) guest calls from the original's frame.
// `caller_r24` and `caller_r28` are r24 and r28 at entry (CarPart::Draw's
// recorder contexts; each function's own changes to them are applied).

constexpr uint32_t kInteriorSmallFrame = 112;
constexpr uint32_t kInteriorMetersFrame = 128;
constexpr uint32_t kInteriorDigitsFrame = 160;
constexpr uint32_t kInteriorSeatsFrame = 592;
constexpr uint32_t kInteriorFrontEndFrame = 128;
constexpr uint32_t kInteriorRaceFrame = 144;

// InteriorDials::DrawFaces (sub_820E3170, 112): the speedometer's face,
// record 4 when the interior record's ([group]) +0 is 0, else 5; the
// tachometer's by its +4: 0, 1, 2 records 6, 7, 8, else none.
Left InteriorDrawDialFaces(const Calls& calls, uint32_t stack, uint32_t group,
                           uint32_t block, uint32_t pass, uint32_t caller_r24,
                           uint32_t caller_r28);
// InteriorPoints::DrawRollCage (sub_820E3548, 112): by the interior
// record's +104, 1 record 0, 2 record 1, else none; then record 2 when its
// +108 is 0, else 3.
Left InteriorDrawRollCage(const Calls& calls, uint32_t stack, uint32_t group,
                          uint32_t block, uint32_t pass, uint32_t caller_r24,
                          uint32_t caller_r28);
// InteriorDials::DrawDigitalSpeed (sub_820E39F8, 160): the block's +696
// truncated (fctiwz, stored at the frame's +80 and read back) to n; record
// 9's model's +48 = the group's +8 (the old kept); PartModel::SetTexture on
// that model with n mod 10, n / 10 mod 10 and n / 100 (records 9, 10 and
// 11's shapes); records 9, 10, 11 drawn (r28 the pass's view-projection);
// the +48 put back.
Left InteriorDrawDigitalSpeed(const Calls& calls, uint32_t stack, uint32_t group,
                              uint32_t block, uint32_t pass, uint32_t caller_r24);
// InteriorDials::DrawReadouts (sub_820E51D0, 112): Dash::PoseTachometer
// (a guest call, returning to 0x820E51F8) when [group + 20] is set, then
// DrawDigitalSpeed when [group + 2180] is. r3 the group (`group64`, all 64
// bits) when neither.
Left InteriorDrawReadouts(const Calls& calls, uint32_t stack, uint64_t group64,
                          uint32_t block, uint32_t pass, uint32_t caller_r24,
                          uint32_t caller_r28);
// InteriorMeters::DrawFaces (sub_820E3AD8, 128): the seven gauge faces by
// the interior record's entries and their models, each model's +48 = the
// group's +5296 + 4i first (gauge 1 in mode 5, the group's +4: no checks,
// +5324); record 21 when any of gauges 4 to 6 was drawn (r28 1 from the
// first of them on, 0 before). r3 the group (`group64`) when nothing is
// drawn.
Left InteriorDrawMeterFaces(const Calls& calls, uint32_t stack, uint64_t group64,
                            uint32_t block, uint32_t pass, uint32_t caller_r24);
// InteriorPoints::DrawSeats (sub_820E3CF0, 592): the two seat worlds (a
// translation to each of [group + 4]'s two float4s, w + 1.0 by vaddfp,
// times the block's world, at +208 and +144 through +272 and +400, noted
// for interpolation); with the interior record's +100 0, records 2 and 3
// with the block's world; else the worlds built again (through +336 and
// +464), PartModel::SetTexture([group + 8], the record's +96, or 0 when
// +100 and +96 are both 3, -1) and every shape of that model drawn through
// Model::Draw at the first seat, then the second.
Left InteriorDrawSeats(const Calls& calls, uint32_t stack, uint32_t group,
                       uint32_t block, uint32_t pass, uint32_t caller_r24, uint32_t caller_r28);

// InteriorPoints::DrawFrontEnd (sub_820E4078, 128): with camera pass 0
// (0x826BAC00) and the block's world (r28 from entry on): the body (the
// point block's record at +0; r6 the block's +12 when the scene's pass mask
// +5132 has bit 0x2, else 0), the dial and meter faces, the steering wheel
// (+8512 + 16 + 240 x the interior record's +92), the seats and the roll
// cage. r3 the roll cage's.
Left InteriorDrawFrontEnd(const Calls& calls, uint32_t stack, uint32_t points,
                          uint32_t block, uint32_t caller_r24);
// InteriorPoints::DrawRace (sub_820E5220, 144): as DrawFrontEnd with the
// scene's current camera pass ([[0x826C2E44] + 5072], 0 when disabled), the
// readouts (DrawReadouts) and Dash::PoseDials (sub_820E45A8, a guest call
// returning to 0x820E52E0) after the faces, and no steering wheel when the
// point block's +11452 is set.
Left InteriorDrawRace(const Calls& calls, uint32_t stack, uint32_t points,
                      uint32_t block, uint32_t caller_r24);
// SceneInterior::Draw (sub_820E53F0, 112): r3 = the interior (`interior`,
// all 64 bits), r4 = the block. With +11616 set, the accessory: the
// accessories' set's (sub_820F0E50) entry +4 + 4 x the record's +152 (not
// 3), its +48 (0 for an entry of 0). By the scene's (+11668) +4: 0 the
// front end's list (+160), then with an accessory Accessory::SetTexture(it,
// +156, -1) when its +1040 isn't +156; 1 the race's; then with an accessory
// Accessory::Draw (a guest call returning to 0x820E54DC) with the scene's
// current camera pass; above 1 nothing (r3 the set with +11616, else as it
// came).
Left SceneInteriorDraw(const Calls& calls, uint32_t stack, uint64_t interior,
                       uint32_t block, uint32_t caller_r24, uint32_t caller_r28);

// --- The cockpit (cockpit.cpp) ---
//
// Part 8: the cockpit view's model (pool 2 of the second set): its point
// block's draws with camera pass 0 (0x826BAC00), CockpitPoints::Draw over
// them, SceneCockpit::DrawBody (the per-object lights, the cockpit's own
// interior through SceneInterior::Draw's plain C++, the point block) and
// SceneCockpit::Draw. Records through CarPart::Draw's plain C++ (its
// original from the same frame and return address where it declines), r24
// the caller's and r28 the block's world (+16) at every draw, as
// CockpitPoints::Draw sets it. Each returns r3 as the original leaves it.

constexpr uint32_t kCockpitSmallFrame = 112;
constexpr uint32_t kCockpitPointsFrame = 128;
constexpr uint32_t kCockpitBodyFrame = 800;

// CockpitPoints::DrawFenders (sub_820DB8C8, 112): r3 = the group (point
// block +0), r4 = the block, r5 = the camera pass: records +240, +480, +0.
Left CockpitDrawFenders(const Calls& calls, uint32_t stack, uint32_t group,
                        uint32_t block, uint32_t pass, uint32_t caller_r24);
// CockpitPoints::DrawCabinWindow (sub_820DB980, 112; the group point block
// +720, its record +240) and DrawDoorWindow (sub_820DBA38, 112; the group
// +1440, its record +0): nothing when the record's model is 0 (r3 0); else
// SetPair1002Alpha(model, shape, the block's +628), the model's +440 = 1
// around the record's draw.
Left CockpitDrawCabinWindow(const Calls& calls, uint32_t stack, uint32_t group,
                            uint32_t block, uint32_t pass, uint32_t caller_r24);
Left CockpitDrawDoorWindow(const Calls& calls, uint32_t stack, uint32_t group,
                           uint32_t block, uint32_t pass, uint32_t caller_r24);
// CockpitPoints::DrawHeadlights (sub_820DBB88, 112; the group +2160):
// record +1200 with the block's bit 0x1, +1440 with 0x40, then +1680.
Left CockpitDrawHeadlights(const Calls& calls, uint32_t stack, uint32_t group,
                           uint32_t block, uint32_t pass, uint32_t caller_r24);
// CockpitPoints::Draw (sub_820DBD38, 128): r3 = the point block (cockpit +
// 192), r4 = the block: +3120, +1200, the fenders, +720, +1680, +1920, the
// headlights, the cabin's window, the door's window.
Left CockpitPointsDraw(const Calls& calls, uint32_t stack, uint32_t points,
                       uint32_t block, uint32_t caller_r24);
// SceneCockpit::DrawBody (sub_820DC350, 800): r3 = the cockpit, r4 = the
// block. In a race (its scene's, [+4316], +4 1) the record at the frame's
// +80 (the ten matrices' w words 1.0) and CarLighting::Gather(it, the
// block's +16, 0); then SceneInterior::Draw([+28], r4) and
// CockpitPoints::Draw(+192, r4).
Left SceneCockpitDrawBody(const Calls& calls, uint32_t stack, uint32_t cockpit,
                          uint32_t block, uint32_t caller_r24, uint32_t caller_r28);
// SceneCockpit::Draw (sub_820DC498, no frame: a tail call): r3 = the
// cockpit (`cockpit`, all 64 bits), r4 = the block: nothing when its scene's
// +4 is 2 or above (unsigned; r3 as it came), else DrawBody.
Left SceneCockpitDraw(const Calls& calls, uint32_t stack, uint64_t cockpit,
                      uint32_t block, uint32_t caller_r24, uint32_t caller_r28);

// --- The traffic body (traffic.cpp, lamps.cpp, shadows.cpp) ---
//
// Part 9: the traffic cars' body (pool 6 of the second set): its point
// block's draws (the body's records, the window, the head and tail lights
// with their glows, near copies of the parts' in lamps.cpp), TrafficPoints::
// Draw over them with the scene's current camera pass, and SceneTraffic::Draw
// (the lights' shadows gathered, the point block, every shape of the six part
// models into the depth passes, as PartsPoints::DrawShadows). Records through
// CarPart::Draw's plain C++ (its original from the same frame and return
// address where it declines). Each returns r3 as the original leaves it.

constexpr uint32_t kTrafficBodyFrame = 144;
constexpr uint32_t kTrafficWindowFrame = 128;
constexpr uint32_t kTrafficPointsFrame = 144;
constexpr uint32_t kTrafficTailLightsFrame = 1568;
constexpr uint32_t kTrafficHeadlightsFrame = 1552;
constexpr uint32_t kSceneTrafficFrame = 1248;

// An identity's four rows stored at `at` as stvx stores them, and `bytes`
// copied from `from` to `to` doubleword by doubleword (ld, std): the
// originals' fresh matrices (lamps.cpp).
void StoreIdentity(uint32_t at);
void CopyDoublewords(uint32_t to, uint32_t from, uint32_t bytes);

// The draw block's matrices read typed (lamps.cpp). The block is a scene
// model's +4288 (schema::SceneModel, a host object since E5), whose block
// bytes outside the scene model's own fields, the world at +16 and the
// wheels' turns and spins at +80 to +592 among them, stay in guest order
// there. `bytes` is the block's host bytes, taken once (one handle lookup),
// or nullptr when the block isn't a host scene model's (then every matrix is
// read by address, as before).
struct BlockMatrices {
  // No block: every matrix by address.
  BlockMatrices() = default;
  explicit BlockMatrices(uint32_t block);
  uint32_t block = 0;
  const uint8_t* bytes = nullptr;
  // The 16 words of the matrix at `address`, as guest::LoadWords gives them:
  // from the block's host bytes when the matrix lies in its guest-order
  // bytes, else by address.
  void Load(uint32_t address, uint32_t out[16]) const;
};
// The block's word at `offset` (4-aligned, below 736), as
// guest::LoadU32(block + offset) gives it: from the host scene model's bytes
// (one handle lookup instead of a raw access through the handle) when the
// block is a host scene model's, else by address (lamps.cpp).
uint32_t BlockWord(uint32_t block, uint32_t offset);
inline float BlockFloat(uint32_t block, uint32_t offset) {
  return std::bit_cast<float>(BlockWord(block, offset));
}
// matrix_math::Multiply(out, a, b) with a and b read through `m`: the same
// reads (b first), the same product (its dot products with flush-to-zero
// on) and the same aligned store. Not noted for frame interpolation (the
// caller notes it, with the same addresses).
void MultiplyMatrices(const BlockMatrices& m, uint32_t out, uint32_t a, uint32_t b);
// matrix_math::Copy(to, from) with `from` read through `m` (an overlapping
// copy goes to matrix_math::Copy); not noted.
void CopyMatrixFrom(const BlockMatrices& m, uint32_t to, uint32_t from);
// noted_matrices.h's notes with the operands' guest-order bytes found
// through `m` (the block's from its host bytes, the rest by address), after
// the work (lamps.cpp).
void NoteMultiply(const BlockMatrices& m, uint32_t out, uint32_t a, uint32_t b, uint32_t lr);
void NoteCopy(const BlockMatrices& m, uint32_t dst, uint32_t src, uint32_t lr);

// TrafficPoints::DrawBody (sub_820E55A0, 144): r3 = the body's records (the
// point block + 16), r4 = the block, r5 = the camera pass: records 0 to 3
// (r28 the pass at their draws); the plates (records 2 and 3) only with a
// model, which gets +456 = the records' +1440 (or +1444) and +432 = 1 around
// the draw, +432 = 0 after.
Left TrafficDrawBody(const Calls& calls, uint32_t stack, uint32_t records,
                     uint32_t block, uint32_t pass, uint32_t caller_r24);
// TrafficPoints::DrawWindow (sub_820E5668, 128): SetPair1002Alpha(record 5's
// model, its shape, the block's +632), then records 4 and 5 (r28 the block's
// world).
Left TrafficDrawWindow(const Calls& calls, uint32_t stack, uint32_t records,
                       uint32_t block, uint32_t pass, uint32_t caller_r24);
// TrafficPoints::DrawTailLights (sub_820E5B08): r3 = the group (the point
// block + 3152), r4 = the block, r5 = the pass: as PartsPoints::
// DrawTailLights with bit 0x1 record 9, 0x8 record 10, the cover (11) with
// no alpha call, the glows with bit 0x1 and not 0x20. `caller_r28` the lamps'.
Left TrafficDrawTailLights(const Calls& calls, uint32_t stack, uint32_t group,
                           uint32_t block, uint32_t pass, uint32_t caller_r24,
                           uint32_t caller_r28);
// TrafficPoints::DrawHeadlights (sub_820E61D8): r3 = the group (the point
// block + 1472), r4 = the block, r5 = the pass: bit 0x1 record 5 (r28
// `caller_r28`), the cover (6, its alpha the block's +636; r28 the block's
// world), the glows with bit 0x1 and not 0x20 in white at nodes 0 to 3 with
// the block's world (Model::Draw's r24 0).
Left TrafficDrawHeadlights(const Calls& calls, uint32_t stack, uint32_t group,
                           uint32_t block, uint32_t pass, uint32_t caller_r24,
                           uint32_t caller_r28);

// TrafficPoints::Draw (sub_820E6820, 144): r3 = the point block (traffic +
// 3728), r4 = the block; with the scene's current camera pass (0 when
// disabled; r28 = the point block + 16): the body, the headlights' body
// (+2432) and the tail lights' (+5072), the window, the headlights, the tail
// lights.
Left TrafficPointsDraw(const Calls& calls, uint32_t stack, uint32_t points,
                       uint32_t block, uint32_t caller_r24);
// SceneTraffic::Draw (sub_820E6A40, 1,248; shadows.cpp): r3 = the traffic
// body, r4 = the block. The record at +464 (the ten matrices' w words 1.0);
// in a race (its scene's, [+9796], +4 1) CarLighting::Gather(it, the block's
// world, 1); TrafficPoints::Draw(+3728); the identity (+80, copied to +144)
// times the block's world in place; then for each of the six part models
// (+9768 + 4i) and each of its shapes (+412), Model::DrawShapeDepth under
// the pass description's keys as PartsPoints::DrawShadows.
Left SceneTrafficDraw(const Calls& calls, uint32_t stack, uint32_t traffic,
                      uint32_t block, uint32_t caller_r24);

// --- The wheels (wheels.cpp) ---
//
// Part 10 on: the wheels (pool 5 of the second set): the tires, rims and
// brakes of both sides, each side's world built in the original's frame at
// its offsets (fresh identities as stvx stores them, copied doubleword by
// doubleword; T the identity with its row 3 = (0, 0, 0, 1) + the group's
// side float4 unless the block's +732 is set; the 1.0 w's of each product
// written before its multiply; matrix_math's multiplies and copies noted for
// interpolation with the original's return addresses), the records through
// CarPart::Draw's plain C++ (its original from the same frame and return
// address where it declines). Each returns r3 as the original leaves it.

constexpr uint32_t kWheelsTireFrame = 2032;
constexpr uint32_t kWheelsTireMorphedFrame = 1648;
constexpr uint32_t kWheelsRimAFrame = 2032;
constexpr uint32_t kWheelsRimAMorphedFrame = 2256;
constexpr uint32_t kWheelsRimBFrame = 2528;
constexpr uint32_t kWheelsBrakesFrame = 2560;
constexpr uint32_t kWheelsBrakesMorphedFrame = 2544;

// WheelPoints::DrawTire (sub_820E8AE8): r3 = a tire group (the point block's
// +32 or +1872), r4 = the camera pass, r5 = the block. Side 1 (T from +1808):
// the front (+300 set) S_0 x R_0 x T x world (the block's +336, +80, +16),
// the rear S_2 x R_2 x T x world (+464, +208) and with the block's +592 a
// second matrix (+288; T's x + float(the wheels record's (+8) +56) x
// [0x82002D0C] x 3.0, fused with x 0.001); record 0 (+368) drawn with it, and
// with +592 again at +288 (the identity for the front). Side 2 the same with
// RotY (the identity turned by [0x82002240] about y) on the left (S_1, R_1 at
// +400, +144; the rear's S_3, R_3 at +528, +272; T from +1824). After each
// side, unless the wheels record's +0 is 2: with the pass at the description's
// ([0x826C2E44] + 5072) +4 enabled and its +60 bit 0x4, its view-projection
// memcpy'd into the frame, the keys [0x8296B8FC] and [0x8296B8F8] saved to its
// +76 and +80 and set to its +32, record 0 drawn depth-only with it (and with
// +592 the second matrix with the camera's), the keys put back. r24 = the
// record and r28 = the block at every draw.
Left WheelsDrawTire(const Calls& calls, uint32_t stack, uint32_t group,
                    uint32_t camera, uint32_t block);
// WheelPoints::DrawTireMorphed (sub_820E9318): as DrawTire with no second
// matrix (+592 not read), the frame's own offsets, and the tire morphed
// first: unless the wheels record's +0 is 3, its weights worked out again
// (sub_820E6F28 and sub_820E7010's plain C++, as WheelPoints::SetUpTire);
// Morph::SetUp([+372], the frame's +1392, [+596], +304, +328, 5) and
// Model::MorphShape (its plain C++, else its original returning to
// 0x820E94E8). r24 = the block's world (+16) at every draw, r28 `caller_r28`
// at side 1's first, then 0xFFFFFFFF82970000.
Left WheelsDrawTireMorphed(const Calls& calls, uint32_t stack, uint32_t group,
                           uint32_t camera, uint32_t block, uint64_t caller_r28);

// WheelPoints::DrawRimA (sub_820E9A28): r3 = a set a rim group (the point
// block's +3712 or +5456), r4 = the camera pass, r5 = the block; the front
// end's rims. The side's world (+176) first the block's world (copied), T
// (+240) from +1712 with its z + the group's +20 (the tire's +356, fadds
// whatever +732 says); front (+12 set) S_0 x R_0 x T x world, rear S_2 x R_2
// x T x world; records 2, 4, 5, 6, 0 (+512, +992, +1232, +1472, +32) drawn
// with it. Side 2: T from +1728, z - +20; Mz (the identity with z scaled by
// [0x82001BE0]) x S_1 x R_1 x T x world into +176 and RotY x S_1 x R_1 x T x
// world (the rear's S_3, R_3) into +1840; PartModel::FlipCulling([+36]),
// records 2, 4, 5, 6 mirrored, FlipCulling again, record 0 turned. r24 is
// `caller_r24` at the first three draws, then group + 1472; r28 the block at
// side 1's draws, the side's R (block + 144 front, + 272 rear) at side 2's.
Left WheelsDrawRimA(const Calls& calls, uint32_t stack, uint32_t group,
                    uint32_t camera, uint32_t block, uint64_t caller_r24);

// WheelPoints::DrawRimAMorphed (sub_820EA148): as DrawRimA at its own frame
// offsets (side 2's turned world at +1872), with two morphs first, each
// Morph::SetUp(model = [+36], the frame's +2000, &target (the frame's
// +304), &weight (the group's +16 at the frame's +368), 1) and
// Model::MorphShape (its plain C++, else its original returning to
// 0x820EA270, 0x820EA2AC): record 0 (+260) toward record 1 (+500) when [+36]
// isn't 0, record 2 (+740) toward record 3 (+980) regardless.
Left WheelsDrawRimAMorphed(const Calls& calls, uint32_t stack, uint32_t group,
                           uint32_t camera, uint32_t block, uint64_t caller_r24);

// WheelPoints::DrawRimB (sub_820EA950): r3 = a set b rim group (the point
// block's +7200 or +8944), r4 = the camera pass, r5 = the block; the race's
// rims. Side 1: T (+224) from +1712 with its z + the group's +20; front (+12
// set) S_0 x R_0 x T x world into +288; rear S_2 x R_2 x T x world and, with
// the block's +592, the second matrix (+352) as DrawTire's (T's x shifted);
// record 6 (+1472) and the look by the block's +596 (front) or +604 (rear)
// (1 record 2 at +512, 2 record 4 at +992, else record 0 at +32) drawn with
// it, and with +592 both again with +352 (the identity for the front). Side
// 2: T from +1728, z - +20; Mz x S_1 x R_1 x T x world into +288 (never
// drawn), RotY x S_1 x R_1 x T x world (the rear's S_3, R_3, and its second
// matrix with RotY) into +96; the same draws by +600 or +608. r24 0 (front)
// or 1 (rear) at every draw; r28 the camera at side 1's first, then with
// +592 the look's record (else the camera), the side's S at side 2's. No
// flips, no morph, no depth pass.
Left WheelsDrawRimB(const Calls& calls, uint32_t stack, uint32_t group,
                    uint32_t camera, uint32_t block);

// WheelPoints::DrawBrakes (sub_820EB388): r3 = a brake group (the point
// block's +10688 or +13632), r4 = the camera pass, r5 = the block; the discs
// and calipers (twelve records at +32 + 240k). Fresh identities at the
// frame's +2144, +2016, +2400, +2272, T (+224) and T' (+288), then Z (+96);
// unless the block's +732 is set, T's row 3 + the group's +2912 and T''s +
// +2928 (one test for both). Z = RotateZ by the wheels record's (+8) +100
// (the rear's +104; front by the group's +12) x [0x82002948] (pi / 180):
// side 1's spinning Z x S_0 x R_0 x T x world into +2144 and still Z x R_0 x
// T x world into +2016 (the rear's S_2, R_2). Z' = RotY (pi) then RotateZ by
// (that word - [0x82002C34], 180.0) x pi / 180: side 2's Z' x S_1 x R_1 x T'
// x world into +2400 and Z' x R_1 x T' x world into +2272 (the rear's S_3,
// R_3). With the wheels record's +8 set (never in play), five morphs on
// record 0's model ([+36]): Morph::SetUp(model, the frame's +288,
// &target (the frame's +224), &weight (the group's +16 at the frame's +160),
// 1) and Model::MorphShape (its plain C++, else its original from this
// frame): records 0 toward 1, 2 toward 3, 8 toward 9, 4 toward 5, 6 toward 7.
// Each side: spinning, record 4 (+992) when the wheels record's +68 is below
// 4, else record 6 (+1472); still, record 0 (+32) when +68 and +84 are 0,
// else record 2 (+512); still, record 8 (+1952) when +68 is 0 and +88 isn't
// 1; PartModel::SetAlpha(record 10's model and shape, the block's float
// +612 + 8 x rear, side 2's +616 + 8 x rear) and record 10 (+2432)
// spinning. r24 `caller_r24` and r28 the block at every draw.
Left WheelsDrawBrakes(const Calls& calls, uint32_t stack, uint32_t group,
                      uint32_t camera, uint32_t block, uint64_t caller_r24);

// WheelPoints::DrawBrakesMorphed (sub_820EBEB8): as DrawBrakes at its own
// frame offsets (fresh identities at +2336, +2016, +2400, +2144, T, T';
// side 1 into +2336 and +2016, side 2 into +2400 and +2144), then the
// group's +2912 to +2943 copied from the 64-byte matrix at [+0] (the front
// its first half, the rear its second). With the wheels record's +8 set
// (always, from its caller): the weight (the wheels record's +108, rear
// +112, + 1 when +68 is 3 to 5, + 2 when it is 6, - 9) x [0x82006634] (1 /
// 9) to the frame's +160 and the group's +16, five morphs as DrawBrakes'
// (records 0, 2, 4, 6, 8 toward the next; returning to 0x820EC810 to
// 0x820EC8E0 where MorphShape declines). Each side's three conditional
// records as DrawBrakes'; no record 10, no SetAlpha. r24 `caller_r24` and
// r28 side 1's R (the block's +80 front, +208 rear) at every draw.
Left WheelsDrawBrakesMorphed(const Calls& calls, uint32_t stack, uint32_t group,
                             uint32_t camera, uint32_t block, uint64_t caller_r24);

// The wheels' top. WheelPoints::Draw (sub_820ECA30): r3 = the wheels' point
// block (the object's +192), r4 = the block. A 128-byte frame; the camera
// pass at the scene's ([0x826C2E44]) +5072 (0 when its +588 is clear); the
// brakes (+10688, +13632); by the scene's +4, 0 set a's rims (+3712, +5456),
// else set b's (+7200, +8944), the tires' +352 and +356 copied into the
// set's rims' +16 and +20 first when the wheels record's ([+12]) +8 is set;
// then the tires (+32, +1872). r24 `caller_r24` at the brakes and set a's
// rims. r3 as the last tire's draw leaves it.
constexpr uint32_t kWheelsPointsFrame = 128;
Left WheelsPointsDraw(const Calls& calls, uint32_t stack, uint32_t points,
                      uint32_t block, uint64_t caller_r24);
// WheelPoints::DrawMorphed (sub_820ECB68): as Draw with the morphed brakes,
// only in the front end (scene +4 0) set a's morphed rims (the copy made
// regardless), the morphed tires (r28 0xFFFFFFFF826C0000 at their entry).
Left WheelsPointsDrawMorphed(const Calls& calls, uint32_t stack, uint32_t points,
                             uint32_t block, uint64_t caller_r24);
// SceneWheels::Draw (sub_820ECE28): r3 = the wheels object (pool 5 of the
// second set), r4 = the block: by the object's +40 (its wheels record's
// +8), 0 WheelPoints::Draw(+192), else DrawMorphed(+192); no frame (tail
// calls). Car::DrawUpdate's native body calls this with its r24.
Left SceneWheelsDraw(const Calls& calls, uint32_t stack, uint32_t wheels,
                     uint32_t block, uint64_t caller_r24);

// --- The root (update.cpp) ---

// Car::DrawUpdate's frame.
constexpr uint32_t kCarDrawUpdateFrame = 304;

// Car::DrawUpdate (sub_820DAC68): r3 = the scene model (`model_r3`, all 64
// bits; its +4288 the block every draw below gets); see the row in
// car-draw.md. The boost (+4992) lowered by 1.0; nothing more when +4296 is
// 0 or +5028 set. In a race ([[+5116] + 4]) the position (0, 0, 0, 1) at the
// frame's +80 through the model's matrix (+4304) and the current camera
// pass's view-projection into +160 (its w at +172 1.0 first; address 144
// read when the pass is disabled), nothing more when that w is below
// [0x82002A24], then SceneModel::IsNearPlayerHeight (0: the pass mask's bits
// 0xF8 cleared). Traffic (+32 3): the body's and wheels' finishers until
// +5036, the set-up and palettes on the call it's set, then
// SceneTraffic::Draw and SceneWheels::Draw (r24 `caller_r24`). Cars: until
// ready (+5036), each finisher whose flag is 0, ready when all are set (the
// cockpit's only in a race), nothing more while not; on the call it's set
// the apply steps once (the load poll's plain C++); the second wheels
// swapped in once finished (ScenePools::ReleaseB on the old ones from this
// frame, returning to 0x820DB01C); the cockpit view's model (+32 2 with
// +4300) only SceneCockpit::Draw once finished; else SceneLights::Draw
// under the scene's key (+5124; the render queue's keys [0x8296B90C] and
// [0x8296B900] saved to the scene's +5136 and +5140 and put back) when the
// scene's +5084 pass is enabled (`advance_blink` false on a render-only
// pass with --per_tick_blink_timers), SceneParts::Draw, the per-object
// light slots 2 to 5 reset through the frame's +96 to +159,
// SceneWheels::Draw and SceneInterior::Draw (r24 0xFFFFFFFF8296BAE0, the
// interior's r28 0xFFFFFFFF8296BA60, as the original's registers hold
// them; the others r28 0xFFFFFFFF826C0000). Every callee inside its
// diagnostics' wrap's checks (--debug_hide, --find_per_frame_state). Returns
// r3 as the original leaves it. Only with every callee's plain C++ native
// (the adapter's check, hooks::CarDrawUpdateCalleesNative).
Left CarDrawUpdate(const Calls& calls, load_poll::Calls& poll,
                   const second_set::ReleaseCalls& release, uint32_t stack, uint64_t model_r3,
                   uint64_t caller_r24, bool advance_blink);

}  // namespace car_draw
