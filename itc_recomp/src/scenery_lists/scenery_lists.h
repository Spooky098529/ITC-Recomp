// The course set's lists of models and the model draws as plain C++ (B7 in
// docs/rexglue-removal.md; the functions are in
// docs/functions/scenery-lists.md, the fields and globals in
// docs/known-data.md): the lists' release, the race's picks of their
// entries (the race data's flags, the course's layout and the race mode),
// the scenery model's draw state, the animation sets' current frames and the
// texture provider's slots 2 and 4. The data is guest data shared with the
// recompiled code, so these work on guest memory, with the originals' loads
// and stores in their order. Adapters: src/hooks/scenery_lists.cpp.

#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <optional>
#include <vector>

#include "guest.h"

#include "models/model_load.h"

namespace scenery_batches {
struct Shape;
struct DepthShape;
}

namespace scenery_lists {

// The race data (its +4 the course, +20 flags, +24 the +2124 list's
// entries' flags, +0x59620 the stage list, +0x59AE4 flags, +0xA3AF0 and
// +0xA3AF4 the race mode).
constexpr uint32_t kRaceData = 0x826C5B2C;
constexpr uint32_t kStages = 0x59620;
constexpr uint32_t kRaceFlags = 0x59AE4;
constexpr uint32_t kRaceKind = 0xA3AF0;
constexpr uint32_t kRaceMode = 0xA3AF4;

// --- The lists ---

// The guest calls ModelList::Release makes: Model::Release (sub_82594970)
// and the model's vtable slot 0 with r4 = 1, each returning what it leaves
// in r3.
struct ReleaseCalls {
  uint32_t (*release)(void* user, uint32_t model) = nullptr;
  uint32_t (*destroy)(void* user, uint32_t model) = nullptr;
  void* user = nullptr;
};

// ModelList::Release (sub_82147FB8): for each of the list's +0 models in
// list order (the List64 at +4: the node walk from its head +260, the data
// slot +268 + 4 x slot), Model::Release, then, when not null, its vtable
// slot 0. The count is read again after each model. Returns the r3 the
// original leaves: `list` when there are no models, else the last call's.
uint32_t ModelListRelease(uint32_t list, const ReleaseCalls& calls);

// The guest calls ModelList::Load makes where a callee's plain C++ declines
// (the originals, by the original's return addresses): operator new (r3 =
// the size; returns the block), Model::Model (r3 = the model) and
// Model::Load (r3 = the model, r4 = the entry, r5 = 0); `model_load` the
// guest calls Model::Load's own plain C++ makes.
struct LoadCalls {
  uint32_t (*allocate)(void* user, uint32_t size) = nullptr;
  void (*construct)(void* user, uint32_t model) = nullptr;
  void (*load)(void* user, uint32_t model, uint32_t entry) = nullptr;
  models::LoadCalls model_load;
  void* user = nullptr;
};

// The scenery models' vtable (slot 0 sub_820F1208, slot 1 sub_82106540).
constexpr uint32_t kSceneryModelVtable = 0x82006764;
constexpr uint32_t kSceneryModelBytes = 448;

// ModelList::Load (sub_82148428): the count = the container's first word
// (little-endian); the List64 at +4 made empty again inline (as
// ModelList::Init); for each i below the count (signed), a 448-byte scenery
// model (operator new, Model::Model, the vtable; a null block skips both),
// its word at `frame` + 80 (the original's frame, as it leaves it), loaded
// from the container's entry i (DataFile::GetEntry(container, i, 0),
// Model::Load(model, entry, 0)) and inserted at the list's end
// (List64::Insert at the count +264); then +0 = the count. Returns the r3
// the original leaves (the list's +4 after a model, else the list). Only
// over the allocation layer with the memory blocks' host lock (the
// adapter's condition, as Model::Load's).
uint32_t ModelListLoad(uint32_t list, uint32_t container, uint32_t frame,
                       const LoadCalls& calls);

// ModelList::LoadPoints (sub_82148528): ModelList::Load (its frame 160
// bytes below `frame`, the back chain written), then +528 to +604 = the 20
// point groups 0x82617750 + 256 x i, +608 to +616 = 0, +620 = 20. Returns
// the r3 the original leaves (0x82617F50, the eighth group).
uint32_t ModelListLoadPoints(uint32_t list, uint32_t container, uint32_t frame,
                             const LoadCalls& calls);

// SceneryModel::ResetDrawState (sub_82146AA8, probably): +436 = 0, +432 = 1,
// +440 = 0.
void ResetDrawState(uint32_t model);

// AnimationSet::CurrentFrame (sub_82146B80): the current frame's 8-byte
// entry of animation `index` in `set`, or 0 when the current frame isn't
// below the frame count (signed). The entry's words (+0, the texture id at
// +4) are host order: read them with AnimationWord.
uint32_t AnimationCurrentFrame(uint32_t set, uint32_t index);

// A word of a texture animation set (the course set's +1060, AnimationSet
// and its Animations and frame entries): the file's data made host order
// once where CourseSet::Parse stores it
// (course_scenery::AnimationSetToHostOrder; wave C of
// docs/hot-path-host-order.md), read and written in host order.
inline uint32_t AnimationWord(uint32_t address) {
  uint32_t v;
  std::memcpy(&v, guest::Pointer(address), 4);
  return v;
}
inline void SetAnimationWord(uint32_t address, uint32_t value) {
  std::memcpy(guest::Pointer(address), &value, 4);
}

// --- The race's picks ---

// ModelList::IsBEntryOn (sub_82147850, probably): 1 when the race data's
// +24 flag for `entry` is set, else 0.
uint32_t IsBEntryOn(int32_t entry);

// Race::CourseLayout (sub_8228F408, with the part the recompiler split off,
// sub_8228F484): -1 without race data, else by the race mode, the course,
// the flags and the current stage's type (Stages::Type).
int32_t CourseLayout();

// ModelList::IsCEntryOn (sub_82147958, probably, with the switch case the
// recompiler split off, sub_82147A20): by the race kind and mode, the
// current stage's type and the course's layout.
uint32_t IsCEntryOn(uint32_t entry);

// PointList::IsEntryOn (sub_82147B18, probably): by the race data's flags,
// kind, mode and course.
uint32_t PointListIsEntryOn(int32_t entry);

// PassDescription::SetBillboardPass (sub_82148650, probably), with its tail
// call sub_8209BD40 merged: +0 = `pass`, +4 = `word28`.
void SetBillboardPass(uint32_t description, uint32_t pass, uint32_t word28);

// VertexDeclarations::ForDepth (sub_82589970, probably): [0x8296B8D0] for
// stream type 11, else [0x8296B8CC].
uint32_t DepthVertexDeclaration(int32_t stream_type);

// --- The texture provider (vtable 0x8206CCB4) ---

// TextureProvider::ClearAll (sub_82594328, slot 2): every slot from the
// vector's first (+8) up to its end (+12, read again after each store) = 0.
void TextureProviderClearAll(uint32_t provider);

// TextureProvider::Set (sub_82594718, slot 4): the slot = `value` when the
// vector has storage and the slot is below its capacity and its size (the
// only path seen in play). False, with nothing written, otherwise: the
// original's reserve, debug prints and resize (never ran) run there.
bool TextureProviderSet(uint32_t provider, uint32_t slot, uint32_t value);

// --- The model draws (model_draws.cpp, built with strict floats) ---
//
// The recorders work on the command list at [0x8296B918]: each opens a
// chunk (or finds the list's open), takes its slots and closes the chunk at
// the end. They return nullopt, with nothing done, where the original's
// command list calls would print a message (a chunk open on another list,
// or no room for their slots): the original runs there.

constexpr uint32_t kRecordList = 0x8296B918;
// The render queue the draws hand their entries to (its vtable slot 4).
constexpr uint32_t kRenderQueue = 0x8296B91C;

// Model::IsShapeVisible (sub_825951E0): `world` x `view_projection` into
// `product` (64 bytes of guest memory: the original's frame, r1 - 96, where
// the interpolation notes it), then the shape's eight bounding box corners
// (+96 of shape `shape`, 544 bytes each from the model's +40) transformed
// and divided by w, counted against the near plane and the floats at
// 0x82002B90 and 0x8206CDC4 as the translation's vector and scalar steps;
// 0 when all eight are past one plane, else 1.
uint32_t IsShapeVisible(uint32_t model, uint32_t view_projection, uint32_t world,
                        uint32_t shape, uint32_t product);

// Recorder::RecordObject (sub_825953D0): the header (7, 9, 0x00010009),
// c0-c3 = world x view-projection (Matrix::Multiply, noted for
// interpolation with the original's return address), c4-c7 the world
// matrix (Matrix::Copy, noted), c8 the 16 bytes at 0x8265ECE0, command 36,
// the chunk closed. Returns the header slot. The interpolation's hooks
// around it (BlendState_BeforeRecordObject and After, the caller's
// context) are its adapter's.
std::optional<uint32_t> RecordObject(uint32_t view_projection, uint32_t world);

// Recorder::RecordSceneLights (sub_82595490, probably): the header (7, 63,
// 0x0101003F), c0-c3 the view at 0x8265ECA0 (Matrix::Copy, noted), c4 the
// 16 bytes at 0x8265ECE0, c5-c39 SceneLightsRecordDirections, c40-c62
// SceneLightsRecordProjectors, command 36, the chunk closed. Returns the
// header slot.
std::optional<uint32_t> RecordSceneLights();

// SceneLights::RecordDirections (sub_8258B980, probably): at `out`, 3
// vectors from 0x8296B950 normalized (the translation's estimate and Newton
// step; a zero length gives its zero dot product), 8 from 0x8296B9E0 and 8
// from 0x8296BA60 copied, 8 from 0x8296BBE0 normalized, 8 from 0x8296BC60
// copied.
void SceneLightsRecordDirections(uint32_t out);
// SceneLights::RecordProjectors (sub_82589B58, probably): at `out`, the
// x, y, z at 0x8265ED00 with w 1.0, 12 floats from 0x8296B980, 12 from
// 0x8296B9B0, 32 from 0x8296BAE0 and 32 from 0x8296BB60 (lfs and stfs).
void SceneLightsRecordProjectors(uint32_t out);

// Model::RecordShapeDepth (sub_825960D0, probably): the depth-only record
// of shape `shape`'s `group` materials: command 10, the depth vertex
// declaration (VertexDeclarations::ForDepth of the shape's +260), the
// stream (11; the shape's +320, or with +428 = 1 its +412; stride +264),
// pixel c43 from 0x8265ED10, the index buffer (22) when +428 is 1 and
// [+408]'s +20 isn't 0, then each material (render states 100 and 56,
// command 12 with &+352, the draw 18 from +348 and +340), skipping those
// whose +404 doesn't share `mask` (when not 0) and those with +388 set
// unless `with_flagged`'s low byte is; command 36, the chunk closed.
// Returns the chunk's first slot, or 0 (nothing recorded) when the group
// has no materials (the count +8 or +12 of the shape's +396 block).
std::optional<uint32_t> RecordShapeDepth(uint32_t model, uint32_t shape,
                                         int32_t group, uint32_t mask, uint32_t with_flagged);

// What Model::DrawShapeDepth leaves for its adapter: r3 as the original
// leaves it when nothing goes to the render queue, else the queue entry,
// its sort key and depth (the queue's vtable slot 4 is a guest call).
struct DepthDraw {
  uint32_t r3 = 0;
  bool submit = false;
  uint32_t entry = 0;
  uint32_t key = 0;
  double depth = 0;
};

// Model::DrawShapeDepth (sub_82596D48, probably): nothing when the model's
// +28 is 0 or the shape isn't visible (IsShapeVisible, its product at
// `frame` - 96); then Recorder::RecordObject (with the interpolation's hooks
// and `context`, the caller's return address and registers its wrapper
// would keep), a 2-slot entry (+2 = 3, +4 the constants, +18 = 4, +20 =
// RecordShapeDepth(group, mask, with_flagged)) in a chunk of its own, for
// the render queue with the key [0x8296B8FC] and minus the constants'
// +72, when the group (`group`'s low byte: 0 or 1) has materials. nullopt,
// with nothing done, where a recorder would decline (a chunk open on
// another list, or no room for all the slots). `joined`
// (--scenery_batches, scenery_lists/batches.h): the shape's depth groups,
// each recorded as one draw. In a shadow pass (draws::shadows::IsShadowKey)
// nothing of the object or shape is recorded: our draws
// (draws/shadows/shadows.h), a 1-slot entry (+2 = 4, +4 our list's marker)
// queued in their place, the depth our product's.
std::optional<DepthDraw> DrawShapeDepth(uint32_t model, uint32_t view_projection,
                                        uint32_t world, uint32_t shape, uint32_t group,
                                        uint32_t mask, uint32_t with_flagged, uint32_t frame,
                                        const std::array<uint32_t, 9>& context,
                                        const scenery_batches::DepthShape* joined = nullptr);

// --- The scenery model's shapes (model_draws.cpp) ---

// The guest calls the draws make: `call` runs `function` with r3 up to r10 =
// `args` from a frame at `frame` (r1) with the return address `lr`, and
// returns r3; `submit` hands an entry to the render queue
// ([0x8296B91C]'s vtable slot 4: r4 = the entry, r5 = the key, f1 = the
// depth) the same way; both return r3 and leave flush-to-zero off.
struct DrawCalls {
  uint32_t (*call)(void* user, uint32_t function, const uint32_t* args, int count,
                   uint32_t frame, uint32_t lr) = nullptr;
  uint32_t (*submit)(void* user, uint32_t entry, uint32_t key, double depth, uint32_t frame,
                     uint32_t lr) = nullptr;
  void* user = nullptr;
};

// The game's empty function (sub_82106540: blr), the scenery models' per-draw
// hook (their vtable's slot 1): `call` runs no game code for it (the
// registers left as the call would leave them, hooks/scenery_lists.cpp), so
// the recorders needn't store their cursor back around it.
constexpr uint32_t kEmptyFunction = 0x82106540;

// SceneryModel::RecordShape's frame (its caller's r1 less this).
constexpr uint32_t kRecordShapeFrame = 304;

// SceneryModel::RecordShape (sub_82146BD0): the shape's group `group`
// materials recorded (docs/functions/scenery-lists.md has the commands),
// the model's vtable slot 1 (with &the blend index at `frame` + 80) and the
// texture provider's slots 5 and 6 guest calls from `frame`, the
// originals' stack temporaries (+80, +96 to +127) written there as the
// original does. Returns 0 when the group has no materials, else the
// chunk's first slot. nullopt, with nothing done, where the original must
// run: a vertex declaration the plain C++ leaves to it, a material
// animation (+396 not -1, never seen in play), more than 4 textures on a
// material, a chunk open on another list, or no room for its slots.
std::optional<uint32_t> SceneryRecordShape(const DrawCalls& calls, uint32_t frame,
                                           uint32_t model, uint32_t shape, int32_t group,
                                           uint32_t set_shaders, uint32_t c76, uint32_t range,
                                           uint32_t pair_offset);

// SceneryModel::DrawShape's frame.
constexpr uint32_t kSceneryDrawShapeFrame = 208;

// SceneryModel::DrawShape (sub_82147D88): nothing when the model's +28 is
// 0 or the shape isn't visible (IsShapeVisible, its product at `frame` -
// 96); then a chunk with two 3-slot entries, RecordObject (inside the
// interpolation's hooks, with the context its wrapper keeps: the return
// address 0x82147E10 and r24-r31 = `caller_r24`, the world matrix,
// 0x82960000, the shape, the view-projection, the second and first entries
// and the model) and RecordSceneLights, each group with materials recorded
// (SceneryRecordShape with the shaders) and handed to the render queue
// (keys [0x8296B90C] with minus the constants' +72 and [0x8296B900] with
// it), and with `depth_too` a 2-slot entry for group 0's RecordShapeDepth
// (key [0x8296B908]). Returns r3 as the original leaves it when nothing
// went to the queue (the model for +28 = 0, 0 when not visible); nullopt,
// with nothing done, where a recorder would decline.
struct SceneryDraw {
  bool queued = false;  // r3 is the last queue call's (also in `r3`)
  uint32_t r3 = 0;
};
std::optional<SceneryDraw> SceneryDrawShape(const DrawCalls& calls,
                                            uint32_t frame, uint32_t model,
                                            uint32_t view_projection, uint32_t world,
                                            uint32_t shape, uint32_t depth_too, uint32_t c76,
                                            uint32_t range, uint32_t pair_offset,
                                            uint32_t caller_r24,
                                            const scenery_batches::Shape* joined = nullptr,
                                            const scenery_batches::DepthShape* depth_joined =
                                                nullptr);
// `joined` (--scenery_batches, scenery_lists/batches.h): the shape's group 0
// materials in its segments are recorded with markers, each segment then
// drawn at once; the others as before.
// Whether the scenery model's per-draw hook is the empty function (the
// batches need it).
bool SceneryHasEmptyDrawHook(uint32_t model);

// --- The generic model's shapes (model_draws.cpp) ---

// Model::RecordShape's frame.
constexpr uint32_t kModelRecordShapeFrame = 304;

// Model::RecordShape (sub_82595550, docs/functions/models.md): as
// SceneryRecordShape without the course's texture animations, the shared
// pair's offset and the samplers' states 12/16/20/36 around the materials:
// the arguments saved in the caller's frame (`frame` + 332 to + 364), the
// header slot at `frame` + 92, the put-back constants' addresses at + 84 and
// + 88; per material its shaders (with `set_shaders`), vertex c9-c13, the
// model's vtable slot 1 (&the blend index at `frame` + 80), pixel c63-c67
// (c64 the material's +80 with w the float at +92, c65 its +16 with w the
// float at +88), render state 3 from the table at 0x8265EEB4, 96 and 100
// for group 0, 56, the textures (the provider's slot 5) with sampler states
// 0 and 4, the environment textures (slots 6 and 5, when neither id is
// -1), vertex c86 from `range` (through `frame` + 112) and pixel c76 (`c76`'s
// words), the draw, the constants put back. Returns 0 when the group has no
// materials, else the chunk's first slot. nullopt, with nothing done, where
// the original must run: a vertex declaration the plain C++ leaves to it,
// a material animation (+396 not -1), more than 4 textures on a material,
// a chunk open on another list, or no room for its slots.
std::optional<uint32_t> ModelRecordShape(const DrawCalls& calls, uint32_t frame,
                                         uint32_t model, uint32_t shape, int32_t group,
                                         uint32_t set_shaders, uint32_t c76, uint32_t range);

// Model::DrawShape's frame.
constexpr uint32_t kModelDrawShapeFrame = 208;

// Model::DrawShape (sub_82596B18): as SceneryDrawShape with ModelRecordShape
// for the groups, the interpolation's context of its own (the return address
// 0x82596BA0 and r24-r31 = `caller_r24`, the world matrix, the shape, the
// view-projection, 0x82970000, the second and first entries, the model) and
// its queue calls' return addresses. r3 as the original leaves it: the
// model for +28 = 0, 0 when not visible, else the last queue call's, or
// the lights' header when no group has materials, or the command list after
// the depth entry's chunk when group 0 has none. nullopt, with nothing done,
// where a recorder would decline.
std::optional<SceneryDraw> ModelDrawShape(const DrawCalls& calls, uint32_t frame,
                                          uint32_t model, uint32_t view_projection,
                                          uint32_t world, uint32_t shape, uint32_t depth_too,
                                          uint32_t c76, uint32_t range, uint32_t caller_r24);

// Model::RecordMaterials' frame.
constexpr uint32_t kModelRecordMaterialsFrame = 288;

// Model::RecordMaterials (sub_820CECA0, docs/functions/models.md): the car
// parts' Model::RecordShape: the arguments saved in the caller's frame
// (`frame` + 316, + 324, + 332), the header slot at `frame` + 84 and the
// blend table (0x826018A4) at + 80; the shape's declaration, streams and
// indices, then per material its shaders (with `set_shaders`: the model's
// pair, the shared pair 1005 when the model's +440 is set, 1000's for 1004),
// render state 3, vertex c9-c13, pixel c63-c67, render state 96 for group
// 0, 48 (by [0x826C5104]), 100 and 56 (2 and 6 swapped when [0x826C5100]
// is set), the textures (the model's +444, +452, +456, +460 or the
// provider's slot 5, by the shared pair or the category, or
// CameraPasses::RenderTarget(0) for category 5) with their sampler states
// 0 and 4, sampler 6 ([0x8296B8F0] or the provider's slot 6) with its
// states 16, 20 and 36, and the draw. The provider's slots and
// RenderTarget are guest calls from `frame`; the stack temporaries (+80 to
// +111) are written there as the original does. Returns 0 when the group
// has no materials, else the chunk's first slot. nullopt, with nothing
// done, where the original must run: a vertex declaration the plain C++
// leaves to it, more than 4 textures on a material, a chunk open on
// another list, or no room for its slots.
// `picks` (one a material of the group, or null for all as above):
// --merged_car_parts' (car_draw.h, PartBatch): a material left out, or
// recorded with a marker (scenery_batches::kCarMaterialMarkerType, its
// number and last triangle + 1) in place of its draw.
// textures: where the material's stage 0-2 textures as recorded are
// written (merged objects' cars, PartBatch's capture), or null.
struct MaterialPick {
  bool skip = false;
  int32_t marker = -1;
  uint32_t end = 0;
  uint32_t* textures = nullptr;
  // Sampler 6's texture as recorded (0 when the material doesn't set it):
  // our car draws' (draws/cars/).
  uint32_t* environment = nullptr;
};
std::optional<uint32_t> ModelRecordMaterials(const DrawCalls& calls,
                                             uint32_t frame, uint32_t model, uint32_t shape,
                                             int32_t group, uint32_t set_shaders,
                                             const MaterialPick* picks = nullptr);

// For native draws over these recorders (Model::Draw, src/car_draw/), to
// check every slot before anything is done: the slots ModelRecordMaterials
// takes (0 for a group without materials; nullopt where it declines), the
// slots RecordShapeDepth takes (0 when it records nothing), and the command
// list's checks before a recorder (its chunk open or none open on any list,
// and room for `slots`).
std::optional<uint32_t> ModelRecordMaterialsSlotCount(uint32_t model,
                                                      uint32_t shape, int32_t group,
                                                      uint32_t set_shaders,
                                                      const MaterialPick* picks = nullptr);

// --merged_car_parts (car_draw.h, PartBatch): what Model::RecordMaterials
// would record for a part's material (its shader objects, render state 3's
// blend from the car blend table, 96 and 100, whether its texture is
// CameraPasses::RenderTarget's, its indices) and shape (its declaration,
// streams and group), read without recording; and a joined draw's chunk:
// the shape's declaration, `buffers` as its streams, `index_buffer` and one
// triangle list draw of `primitives` from index `start` (below 65536).
struct PartMaterial {
  uint32_t vertex_shader = 0, pixel_shader = 0, blend = 0;
  uint32_t render_state_96 = 0, render_state_100 = 0;
  bool render_target = false;
  uint32_t textures = 0;
  uint32_t index_buffer = 0, primitive_type = 0, draw_count = 0;
};
std::optional<PartMaterial> PartMaterialInfo(uint32_t model, uint32_t record);
struct PartShape {
  bool skinned = false;
  uint32_t types[3] = {};
  uint32_t declaration = 0;
  uint32_t streams = 0;  // 2 or 3
  uint32_t buffers[3] = {};
  // A skinned shape's streams as its draws bind them: stream 0's, then the
  // morph's or skin's output (the shape's +412 and +420 headers).
  uint32_t skinned_buffers[3] = {};
  uint32_t strides[3] = {};
  uint32_t first = 0;  // the group's first record
  int32_t count = 0;
};
std::optional<PartShape> PartShapeInfo(uint32_t model, uint32_t shape, int32_t group);
std::optional<uint32_t> RecordJoinedDraw(const PartShape& shape, const uint32_t buffers[3],
                                         uint32_t index_buffer, uint32_t start,
                                         uint32_t primitives);
// Merged objects' cars: a part material's group key (what the recorder
// sets from it but its stage 0 and 1 textures' layers and its c9-c12
// offsets) with `textures` its stage 0-2 textures as recorded; its offsets
// (vertex c9-c12 x and y) and layers. A texture of stages 0 and 1 is
// acquired (native::TextureLayers_Acquire) when it has a class; else it's
// in the key. nullopt for a material that can't join a group.
struct PartGroupKey {
  std::vector<uint32_t> key;
  std::array<uint32_t, 8> offsets{};
  uint32_t classes[2] = {}, layers[2] = {};
  bool sets_sampler6 = false;  // else it draws with the one an earlier material set
  std::vector<uint32_t> acquired;
};
std::optional<PartGroupKey> PartMaterialGroupKey(uint32_t model, uint32_t record,
                                                 const uint32_t textures[3]);
// Our car draws (draws/cars/): what
// ModelRecordMaterials sets from a part material's record, as it records
// them: vertex c13, pixel c63-c67 (float bits, host order), render states
// 48 (ZWriteEnable), 96 (AlphaTestEnable), 100 (AlphaRef) and 56 (the cull
// mode, swapped as the recorder swaps it), its textures' sampler states 0
// and 4 (AddressU, AddressV; stages 0-3), and whether it sets sampler 6.
struct PartMaterialState {
  uint32_t c13[4] = {};
  uint32_t pixel[20] = {};  // c63-c67
  uint32_t z_write = 1, alpha_test = 0, alpha_ref = 0, cull = 0;
  uint32_t record_cull = 0;  // the record's cull mode, not swapped (the depth pre-pass's)
  uint32_t address_u[4] = {}, address_v[4] = {};
  bool sets_sampler6 = false;
};
PartMaterialState PartMaterialStateOf(uint32_t model, uint32_t record);
// Its offsets and textures' third floats now (offsets, thirds: 4 each).
void PartMaterialOffsets(uint32_t model, uint32_t record, uint32_t* offsets, uint32_t* thirds);
// A joined draw's chunk with a merged objects' group marker before it
// (classes, a car's: the part versions): RecordJoinedDraw's.
std::optional<uint32_t> RecordJoinedGroupDraw(const PartShape& shape, const uint32_t buffers[3],
                                              uint32_t index_buffer, uint32_t start,
                                              uint32_t primitives, const uint32_t classes[2]);
// A chunk holding a car part's marker (scenery_batches::kCarPartMarkerType)
// for part `number` of its segment.
std::optional<uint32_t> RecordPartMarker(uint32_t number);
// A chunk holding only our draws' list's marker (draws::kMarkerCommand,
// draws/draws.h; `our_list` draws::OpenList's number), to hand to the render
// queue where a moved system's chunk went (step 4's systems,
// docs/shader-rework.md, "Step 4's groundwork"); none with no room.
std::optional<uint32_t> RecordSceneListMarker(uint32_t our_list);
// Our car draws (draws/cars/, docs/shader-rework.md step 5), nothing
// recorded: RecordObject's c0-c8 (the product, the world, the eye: 36
// floats) and RecordSceneLights' c0-c62 (252 floats) as their slots would
// hold them; and what ModelRecordMaterials would set for each material of a
// group: its PartMaterialInfo, its stage 0-3 textures (the texture
// provider's slots and CameraPasses::RenderTarget as guest calls from
// `frame`) and sampler 6's. nullopt for a group with a material it can't
// describe (more than 4 textures, a shared pair that sets none).
void ObjectValues(uint32_t view_projection, uint32_t world, float out[36]);
void SceneLightsValues(float out[252]);
struct PartMaterialDraw {
  uint32_t record = 0;
  PartMaterial info;
  uint32_t texture_count = 0;
  uint32_t textures[4] = {};
  bool sets_sampler6 = false;
  uint32_t environment = 0;
};
std::optional<std::vector<PartMaterialDraw>> PartMaterialDraws(const DrawCalls& calls,
                                                               uint32_t frame, uint32_t model,
                                                               uint32_t shape, int32_t group);
uint32_t RecordShapeDepthSlotCount(uint32_t model, uint32_t shape, int32_t group,
                                   uint32_t mask, uint32_t with_flagged);
bool CommandListHasRoom(uint32_t list, uint32_t slots);

// PointList::Draw's frame.
constexpr uint32_t kPointListDrawFrame = 464;

// PointList::Draw (sub_82148058): the camera pass's view-projection (+144)
// copied to `frame` + 240 (memcpy); the list's first model (its draw state
// reset, +48 = the list's +612, +436 = its +608) drawn at entry `entry`'s
// points of groups +616 to 2, the second model at group 3's: each point
// with y at least the float at 0x82006808 gets an identity turned about y
// by w x the float at 0x82002948 and by the float at 0x82002A50
// (Matrix::RotateY), moved to the point (Matrix::MultiplyTranslation),
// and the model's shape 0 drawn (SceneryDrawShape, the range from
// 0x82002814 and 0x82006804). Its stack temporaries (+80 to +255) are
// written in `frame` as the original's, which its callees read.
// `caller_r24` is its caller's r24 (the draws' context while the first
// groups are skipped). Returns the r3 the original leaves; nullopt, with
// nothing done, where the memcpy can't be made natively or a draw would
// decline (then the original runs).
std::optional<uint32_t> PointListDraw(const DrawCalls& calls, uint32_t frame,
                                      uint32_t list, uint32_t entry, uint32_t pass,
                                      uint32_t caller_r24, uint32_t r3);

}  // namespace scenery_lists
