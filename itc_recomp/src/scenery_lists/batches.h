// The course's sections drawn in one draw each (--scenery_batches): a
// course model is one shape (a stretch of road with its buildings) drawn
// once a material, ~40 draws a section (Scenery::DrawArea,
// SceneryModel::DrawShape; docs/functions/scenery-lists.md). At the
// model's load, while its index data is still in memory, the shape's solid
// (group 0) materials drawn with the course's shared shader pairs get one
// index buffer of their own (their triangles one material after another,
// strips made lists, 32-bit), in a block freed with the model's. The shape
// is then drawn as SceneryDrawShape records each material as before but
// with a marker in place of its draw, then one draw of that buffer, which
// the renderer draws with the materials' states it took; the shape's other
// materials as before. The buffer is in segments, a vertex shader each
// (the renderer draws one vertex shader a draw).
//
// Merged objects (docs/scenery-batches.md): the main passes' (+0 pairs')
// segments read a copy of the shape's streams, a vertex for each material
// using it, stream 0's with kLayerWords after each vertex (its material's
// textures' layers, then its TexOffsetVS: vertex c9-c12's x and y). At the
// shape's first draw, each segment's materials are put in groups (Groups:
// the same state but their stage 0 and 1 textures of one class each, and
// their texture coordinates' offsets) and their words written; a group is
// then one draw of the game's own shaders' layer versions
// (native/texture_layers.h).

#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "draws/course_meshes.h"
#include "models/model_load.h"

namespace scenery_batches {

// Whether the cars' plans are made (merged objects' cars, car_draw.h,
// PartBatch; docs/scenery-batches.md).
constexpr bool kRendererMerges = true;

// The marker the recorder puts before a group's draw (Groups), after its
// first material's state: a command 7 of stage 1 and this type, one slot
// holding the group's stage 0 and 1 classes (native/texture_layers.h; 0
// none). The renderer draws the next draw with the shaders' layer versions
// and the classes' arrays for stages 0 and 1.
constexpr uint32_t kMaterialMarkerType = 0x40;
// The words after each vertex of a segment's stream 0 copy: the layers of
// stages 0 and 1, then vertex c9-c12's x and y (floats).
constexpr uint32_t kLayerWords = 10;
// A car part's (car_draw.h, PartBatch: --merged_car_parts).
constexpr uint32_t kCarMaterialMarkerType = 0x41;
// A car part's marker: its matrices (vertex c0-c7 now) are part `number`'s
// of the merged draw that follows.
constexpr uint32_t kCarPartMarkerType = 0x42;
constexpr uint32_t kMaxSegmentMaterials = 255;
// The shader pairs' offsets the passes draw with (Scenery::DrawArea: 0 for
// pass types 0-2, 28 for the others but the shadows'), a plan each: their
// vertex shaders differ, so their segments do.
constexpr std::array<uint32_t, 2> kPairOffsets = {0, 28};

// A run of the shape's joined materials drawn with the same vertex shader:
// one draw.
// A segment's groups, made at its first draw (main thread): materials with
// the same state but their textures' layers and texture coordinates'
// offsets, one draw each (their indices one after another in a block of
// their own); the others drawn alone.
struct Group {
  std::vector<uint32_t> members;  // materials' numbers in the segment
  uint32_t index_buffer = 0;      // its header
  uint32_t primitives = 0;
  uint32_t classes[2] = {};       // stages 0 and 1's (0: none)
  // Its indices in the shape's mesh (draws/course_meshes.h; GroupMesh),
  // when written there.
  uint32_t mesh_first = 0;
  bool in_mesh = false;
  // Its material block (draws/course_draws.h; 0: none yet) and the bytes
  // last sent to it, written as it's drawn.
  mutable uint32_t material_block = 0;
  mutable bool material_sent = false;
  mutable float material_bytes[40] = {};  // draws::course::material::kSlots vec4s
};
struct Groups {
  ~Groups();  // its blocks freed (FreeLater) and its textures released
  bool made = false;
  std::vector<Group> groups;
  std::vector<int32_t> group_of;  // by material: its group, else -1
  // By material: its c9-c12 x and y (the words its vertices hold) and the
  // floats its group was made with (the textures' third floats, pixel c67).
  std::vector<std::array<uint32_t, 8>> offsets;
  std::vector<std::array<uint32_t, 4>> thirds;
  std::vector<std::array<uint32_t, 2>> layers;  // by material: stages 0 and 1's
  std::vector<uint32_t> textures;  // acquired (TextureLayers_Acquire)
  uint32_t data = 0, headers = 0;
};
struct Segment {
  uint32_t index_buffer = 0;      // its header (32 bytes)
  uint32_t primitives = 0;        // its triangles
  std::vector<uint32_t> records;  // its materials' records, in the buffer's order
  std::vector<uint32_t> ends;     // each one's last triangle + 1
  // Merged objects (main passes only): its triangles (in the copy's
  // vertices) and each material's vertices there (first, count).
  std::vector<uint32_t> indices;
  std::vector<uint32_t> vertex_first, vertex_count;
  // Its region of the shape's mesh's indices (as many as `indices`), where
  // its groups' indices are written one after another (FinishGroups).
  uint32_t mesh_first = 0;
  std::shared_ptr<Groups> groups;  // written by the recorder only
};
// A plan's vertex copies held by the GPU alone (Freeze): from then on no
// layer words are written, so a segment can only lose its groups (a moved
// offset, a group made after) and draw its materials alone. Main thread.
struct CopiesState {
  bool frozen = false;
  uint32_t draws = 0;  // the model's passes drawn with the plan (AfterDraw)
};
// A shape's copy (merged objects): every material's vertices, a range each
// (stream 0's with kLayerWords after each vertex, zero until its group
// writes them), and each material's triangles in it as a list. Every draw
// of the shape (the passes' colors, the groups, the depth passes) reads the
// copy, so its own buffers never go to the GPU (HandOver).
struct MaterialCopy {
  uint32_t index_buffer = 0;  // its header (32-bit list); 0 when no triangles
  uint32_t primitives = 0;
  uint32_t vertex_first = 0, vertex_count = 0;
  uint32_t mesh_first = 0;  // its triangles in the shape's mesh's indices
};
struct ShapeCopy {
  uint32_t streams = 0;  // 0: the shape isn't copied
  uint32_t stream[3] = {}, stride[3] = {};
  uint32_t copy0 = 0, endian0 = 0;  // stream 0's data and byte order
  uint32_t records = 0;             // its material block's first record
  std::vector<MaterialCopy> materials;  // by material in the block
  // The words written per material (WriteLayerWords; shared by the passes'
  // groups: logged when one writes others than another wrote).
  std::shared_ptr<std::vector<std::array<uint32_t, kLayerWords + 1>>> written;
  // Our mesh of the copy (draws/course_meshes.h; null: none): its vertices
  // the copy's in its order, its indices each material's triangles (their
  // mesh_first), then each segment's region (pass by pass, the segments'
  // mesh_first).
  std::shared_ptr<draws::course_meshes::ShapeMesh> mesh;
  const MaterialCopy* Of(uint32_t record) const {
    const uint32_t j = (record - records) / 512;
    return record >= records && j < materials.size() ? &materials[j] : nullptr;
  }
};
struct Shape {
  std::shared_ptr<CopiesState> copies;  // the plan's
  std::vector<Segment> segments;
  std::vector<uint8_t> joined;  // by group 0 material: in a segment
  const ShapeCopy* copy = nullptr;  // the plan's (its shape_copies)
};

// The depth passes' (Model::DrawShapeDepth: the shadows' and the bloom
// targets' depth) joined materials: one draw a group of a shape's group 0
// materials with the same render states 100 and 56 (+112, +344), the only
// state the depth recorder sets a material (no textures or shaders). The
// states are read from the group's records when it's recorded (56 can be
// flipped while the game runs); a group whose records then differ is drawn
// a material at a time.
struct DepthGroup {
  uint32_t index_buffer = 0;      // its header (32 bytes)
  uint32_t primitives = 0;        // its triangles
  std::vector<uint32_t> records;  // its materials' records
};
struct DepthShape {
  const ShapeCopy* copy = nullptr;  // the plan's
  std::vector<DepthGroup> groups;
  std::vector<uint8_t> joined;  // by group 0 material: in a group
};
// The depth recorder's material picks: its mask (the record's +404 shared
// with it when not 0) and whether it takes the records with +388 set
// (with_flagged). The bloom targets' depth {0, true}, the shadows'
// {1, true}, the main pass's depth (SceneryDrawShape's depth_too)
// {0, false}.
struct DepthKind {
  uint32_t mask;
  bool flagged;
};
constexpr std::array<DepthKind, 3> kDepthKinds = {{{0, true}, {1, true}, {0, false}}};

struct Plan {
  // By kPairOffsets' index, then shape index (no segments: none).
  std::array<std::vector<Shape>, kPairOffsets.size()> shapes;
  // By kDepthKinds' index, then shape index (no groups: none).
  std::array<std::vector<DepthShape>, kDepthKinds.size()> depth;
  std::vector<ShapeCopy> shape_copies;  // by shape index
  std::vector<uint32_t> copied_objects;  // the copied shapes' own buffers (sorted)
  uint32_t data = 0;          // the joined indices (AllocPhysicalEx's)
  uint32_t vertex_copies = 0;  // the shapes' streams' copies (AllocPhysicalEx's)
  uint32_t vertex_copy_bytes = 0;
  std::vector<models::ModelBuffer> copy_buffers;  // the copies' headers
  std::shared_ptr<CopiesState> copies = std::make_shared<CopiesState>();
  uint32_t headers = 0;       // their headers (AllocVirtual's)
  uint32_t vertex_data = 0;   // the model's +20, +40 and +412 when the plan was made
  uint32_t shapes_address = 0;
  uint32_t shape_count = 0;
};

// A material record's triangles (their vertices' numbers, three a
// triangle), its strip made a list with each triangle's facing kept and the
// degenerate ones left out; false for an index buffer it doesn't read.
bool ReadTriangles(const uint8_t* record, std::vector<uint32_t>& out);

// After Model::Load (the course's area models), before
// VertexArena_GpuOnlyModel (the index data is read here; given back after).
void Build(uint32_t model);
// The copy of the shape at `shape_address`, or null (none: drawn from its
// own buffers); the plan holding it kept by the returned pointer.
std::shared_ptr<const Plan> CopyOf(uint32_t shape_address, const ShapeCopy** copy);
// After Build: the model's buffers handed to the GPU alone
// (VertexArena_GpuOnlyModel), but the copied shapes' (their copies hold
// what they draw); their system memory given back with the rest.
void HandOver(uint32_t model);
// The depth shapes for the recorder's `mask` and `with_flagged`, or null
// (a pick with none).
const std::vector<DepthShape>* DepthShapes(const Plan& plan, uint32_t mask,
                                           uint32_t with_flagged);
// Merged objects: material n of the segment's vertices given its words
// (its layers and offsets in `groups`), written into the copy in its byte
// order (the renderer copies them in again, as a memcpy's write).
void WriteLayerWords(const Shape& shape, const Segment& segment, const Groups& groups,
                     uint32_t n);
// The groups' draws once their members are picked (group_of, groups'
// members and classes; layers and offsets): their indices in a block of
// their own and their members' words written; false (nothing joined) if
// there's no memory.
bool FinishGroups(const Shape& shape, const Segment& segment, Groups& groups);
// After a pass drew the model with the plan: its vertex copies handed to
// the GPU alone (VertexArena_GpuOnlyBlock, their system memory given back)
// once every segment's groups are made, or after kFreezeDraws passes.
constexpr uint32_t kFreezeDraws = 1800;
void AfterDraw(const Plan& plan);
// Our meshes (draws/course_meshes.h), main thread: a group's one draw, or
// a material's triangles alone (`record` its record), in the shape copy's
// mesh; none when the mesh isn't made or the group's indices weren't
// written there.
std::optional<draws::course_meshes::Range> GroupMesh(const Shape& shape, const Group& group);
std::optional<draws::course_meshes::Range> MaterialMesh(const ShapeCopy& copy, uint32_t record);
// A shape no plan copied (a model not loaded as the course's: the front
// end's, ...): a copy of ours from its own buffers, made at its first draw
// (its streams converted and every material's triangles read then; main
// thread) and kept while its streams and material block stay the same, for
// our draws (draws/course_draws.h, MaterialMesh). Its `streams`, `records`,
// `materials` (primitives, mesh_first) and `mesh` only. Null when it can't
// be read (skinned: its positions written per draw; a format or index
// buffer the readers don't take).
const ShapeCopy* OwnCopyOf(uint32_t model, uint32_t shape);
// The groups dropped (their blocks freed), to be made again.
void ResetGroups(Groups& groups);
// The model's plan, or null (none). Main thread.
std::shared_ptr<const Plan> Find(uint32_t model);
// Before Model::Load on a course model: a plan still kept for it (the
// model loaded again without Model::Release) dropped.
void BeforeLoad(uint32_t model);
// Model::Release: the plan's blocks freed (Memory::FreeLater) and the plan
// dropped; ReleaseNodes is the pending frees it adds.
void Release(uint32_t model);
uint32_t ReleaseNodes(uint32_t model);

}  // namespace scenery_batches
