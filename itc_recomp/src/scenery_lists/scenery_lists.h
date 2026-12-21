// The course set's lists of models and the model draws as plain C++ (B7 in
// docs/archived_docs/rexglue-removal.md; the functions are in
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
// docs/archived_docs/hot-path-host-order.md), read and written in host order.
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
// The draws go into our lists (src/draws/); nothing is recorded into the
// 360 command list (gone, docs/archived_docs/shader-rework.md, step 5).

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
// `frame` - 96); in a shadow pass (draws::shadows::IsShadowKey) our draws
// (draws/shadows/shadows.h), a chunk of ours queued with the depth key
// [0x8296B8FC] and minus our product's depth, when the group (`group`'s low
// byte: 0 or 1) has materials; other keys aren't drawn (logged; none in
// play). `context` is no longer read.
std::optional<DepthDraw> DrawShapeDepth(uint32_t model, uint32_t view_projection,
                                        uint32_t world, uint32_t shape, uint32_t group,
                                        uint32_t mask, uint32_t with_flagged, uint32_t frame,
                                        const std::array<uint32_t, 9>& context);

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

// SceneryModel::DrawShape's frame.
constexpr uint32_t kSceneryDrawShapeFrame = 208;

// SceneryModel::DrawShape (sub_82147D88): nothing when the model's +28 is
// 0 or the shape isn't visible (IsShapeVisible, its product at `frame` -
// 96); then each group with materials drawn by our lists (the course's
// draws, draws/course_draws.h), a chunk of ours handed to the render queue
// (keys [0x8296B90C] with minus the depth and [0x8296B900] with it). No
// depth pre-pass (our color draws write the depth). A shape with a material
// our draws refuse isn't drawn (logged; none in play). Returns r3 as the
// original leaves it when nothing went to the queue (the model for +28 = 0,
// 0 when not visible).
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
                                            const scenery_batches::Shape* joined = nullptr);
// `joined` (--scenery_batches, scenery_lists/batches.h): the shape's group 0
// materials in its segments are recorded with markers, each segment then
// drawn at once; the others as before.
// Whether the scenery model's per-draw hook is the empty function (the
// batches need it).
bool SceneryHasEmptyDrawHook(uint32_t model);

// --- The generic model's shapes (model_draws.cpp) ---

// Model::RecordShape's frame.
constexpr uint32_t kModelRecordShapeFrame = 304;

// Model::DrawShape's frame.
constexpr uint32_t kModelDrawShapeFrame = 208;

// Model::DrawShape (sub_82596B18): as SceneryDrawShape, with its own
// gather (the models' records) and its queue calls' return addresses.
std::optional<SceneryDraw> ModelDrawShape(const DrawCalls& calls, uint32_t frame,
                                          uint32_t model, uint32_t view_projection,
                                          uint32_t world, uint32_t shape, uint32_t depth_too,
                                          uint32_t c76, uint32_t range, uint32_t caller_r24);

// --- The accessories' shapes (model_draws.cpp; accessories.md) ---

// Accessory::DrawShapes' and Accessory::DrawShape's frames.
constexpr uint32_t kAccessoryDrawShapesFrame = 192;
constexpr uint32_t kAccessoryDrawShapeFrame = 208;

// Accessory::DrawShape (sub_820EF790) through our draws (docs/archived_docs/shader-rework.md,
// step 5): the render queue's two group keys raised by the shape's +436 (each
// at most 682), the shape's groups drawn as Model::DrawShape's (the course's
// draws, else the cars' programs; a skinned shape through the cars', from its
// skin's output), a marker entry a group, the keys put back. No header or
// visibility test, as the original. The original took the constants
// Recorder::RecordObject and RecordSceneLights had recorded; this takes what
// they read (the view-projection and the world matrix) and gives the values
// as Model::DrawShape's do. `frame` is its own frame (its caller's r1 less
// kAccessoryDrawShapeFrame).
SceneryDraw AccessoryDrawShape(const DrawCalls& calls, uint32_t frame, uint32_t accessory,
                               uint32_t view_projection, uint32_t world, uint32_t shape);

// Accessory::DrawShapes (sub_820EF9B8): r3 = the accessory, r4 = the
// view-projection, r5 = the world matrix, r6 and r7 a second view-projection
// and its world (or 0), r9 = the depth pass too, r10 = a shape or -1 (all;
// another index draws shape 0 only when it's 0). Each shape through
// AccessoryDrawShape (the second matrices and the depth pass fed only the
// depth entries: no depth pre-pass, as Model::DrawShape's). `stack` is the
// caller's r1. Returns the last shape's draw.
SceneryDraw AccessoryDrawShapes(const DrawCalls& calls, uint32_t stack, uint32_t accessory,
                                uint32_t view_projection, uint32_t world,
                                uint32_t view_projection_2, uint32_t world_2,
                                uint32_t depth_too, int32_t shape);

// Model::RecordMaterials' frame.
constexpr uint32_t kModelRecordMaterialsFrame = 288;

// Our car draws (draws/cars/): what Model::RecordMaterials would set for a
// part's material (its shader objects, render state 3's blend from the car
// blend table, 96 and 100, whether its texture is CameraPasses::
// RenderTarget's, its indices) and shape (its declaration, streams and
// group).
struct PartMaterial {
  uint32_t vertex_shader = 0, pixel_shader = 0, blend = 0;
  uint32_t render_state_96 = 0, render_state_100 = 0;
  bool render_target = false;
  uint32_t textures = 0;
  uint32_t index_buffer = 0, primitive_type = 0, draw_count = 0;
  bool operator==(const PartMaterial&) const = default;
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
// Both groups' at once (out[0] group 0's, out[1] group 1's: the shape read
// once); false where PartShapeInfo gives none.
bool PartShapeInfos(uint32_t model, uint32_t shape, PartShape out[2]);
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
// PartMaterialStateOf and PartMaterialOffsets' offsets together (the
// model's words and the record read once).
void PartMaterialStateAndOffsets(uint32_t model, uint32_t record, PartMaterialState& state,
                                 uint32_t offsets[8]);
// A chunk of ours holding only `our_list` (draws::OpenList's number,
// draws/draws.h), to hand to the render queue.
uint32_t RecordSceneListMarker(uint32_t our_list);
// Our car draws (draws/cars/, docs/archived_docs/shader-rework.md step 5), nothing
// recorded: RecordObject's c0-c8 (the product, the world, the eye: 36
// floats) and RecordSceneLights' c0-c62 (252 floats) as their slots would
// hold them; and what ModelRecordMaterials would set for each material of a
// group: its PartMaterialInfo, its stage 0-3 textures (the texture
// provider's slots and CameraPasses::RenderTarget as guest calls from
// `frame`) and sampler 6's. nullopt for a group with a material it can't
// describe (more than 4 textures, a shared pair that sets none).
void ObjectValues(uint32_t view_projection, uint32_t world, float out[36]);
void SceneLightsValues(float out[252]);
// SceneLightsValues' values, computed again only when the guest bytes they
// come from change (compared with the last call's copy of them): valid
// until the next call; game thread only.
const float* SceneLightsValuesCached();
struct PartMaterialDraw {
  uint32_t record = 0;
  PartMaterial info;
  uint32_t texture_count = 0;
  uint32_t textures[4] = {};
  bool sets_sampler6 = false;
  uint32_t environment = 0;
  // PartMaterialStateAndOffsets' (KeptPartDraws fills them; PartMaterialDraws
  // doesn't).
  PartMaterialState state;
  uint32_t offsets[8] = {};
};
// Into `out` (cleared first, its memory kept); false where it can't
// describe a material (`out` then partly filled).
bool PartMaterialDraws(const DrawCalls& calls, uint32_t frame, uint32_t model, uint32_t shape,
                       int32_t group, std::vector<PartMaterialDraw>& out);
// Both groups' materials with their states and offsets, kept by model and
// shape (docs/draws.md, Kept car draws): what doesn't change while the model
// is loaded read once, the rest patched each call. Null where
// PartMaterialDraws is false. Good until the next call; game thread only.
struct PartDraws {
  uint32_t serial = 0;  // a new number each time made again
  std::vector<PartMaterialDraw> groups[2];
};
const PartDraws* KeptPartDraws(const DrawCalls& calls, uint32_t frame, uint32_t model,
                               uint32_t shape);
// Model::Draw's reads: the model loaded, the shape visible, its draws as
// KeptPartDraws gives them and ObjectValues' `object`, the model's words
// and the matrices' product taken once.
enum class PartSeen { kNotLoaded, kHidden, kRefused, kSeen };
PartSeen VisiblePartDraws(const DrawCalls& calls, uint32_t frame, uint32_t model,
                          uint32_t view_projection, uint32_t world, uint32_t shape,
                          float object[36], const PartDraws** draws);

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
