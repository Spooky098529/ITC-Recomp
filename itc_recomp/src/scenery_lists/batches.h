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
// the renderer draws with the materials' states it took and the course's
// combined pixel shader (native/merged_draws.h); the shape's other
// materials as before. The buffer is in segments, a vertex shader each
// (the renderer draws one vertex shader a draw). The joined draws read a
// copy of the shape's stream 0 with a word after each vertex: its material's
// number in its segment, pass 0's (the +0 shader pairs') in bits 0-7 and
// pass 1's in bits 8-15, as a float (a vertex two of a segment's materials
// share is copied once for each); the course's merged vertex shaders pass it
// to the pixel shader, which takes its material from it.

#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace scenery_batches {

// The marker the recorder puts where a joined material's draw was: a
// command 7 of stage 1 and this type, `first` the material's number in its
// segment, one slot holding its last triangle + 1 there and the shift of
// the segment's byte in the material word (Shape::word_shift). The renderer
// (native/merged_draws.h) takes the material's state at it; the segment's
// draw (commands 12 and 18 on its own index buffer) follows its last one.
constexpr uint32_t kMaterialMarkerType = 0x40;
// A car part's (car_draw.h, PartBatch: --merged_car_parts).
constexpr uint32_t kCarMaterialMarkerType = 0x41;
// A car part's marker: its matrices (vertex c0-c7 now) are part `number`'s
// of the merged draw that follows (native/merged_draws.h, TakePart).
constexpr uint32_t kCarPartMarkerType = 0x42;
constexpr uint32_t kMaxSegmentMaterials = 255;
// The shader pairs' offsets the passes draw with (Scenery::DrawArea: 0 for
// pass types 0-2, 28 for the others but the shadows'), a plan each: their
// vertex shaders differ, so their segments do.
constexpr std::array<uint32_t, 2> kPairOffsets = {0, 28};

// A run of the shape's joined materials drawn with the same vertex shader:
// one draw.
struct Segment {
  uint32_t index_buffer = 0;      // its header (32 bytes)
  uint32_t primitives = 0;        // its triangles
  std::vector<uint32_t> records;  // its materials' records, in the buffer's order
  std::vector<uint32_t> ends;     // each one's last triangle + 1
};
struct Shape {
  std::vector<Segment> segments;
  std::vector<uint8_t> joined;  // by group 0 material: in a segment
  // The segments' streams: the shape's copied in their vertices' order
  // (their headers and strides; stream 0's with the material word, its
  // stride the shape's + 4), and the word's byte for this pass (0, 8).
  uint32_t streams = 0;
  uint32_t stream[3] = {}, stride[3] = {};
  uint32_t word_shift = 0;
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
  uint32_t data = 0;          // the joined indices (AllocPhysicalEx's)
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
// The depth shapes for the recorder's `mask` and `with_flagged`, or null
// (a pick with none).
const std::vector<DepthShape>* DepthShapes(const Plan& plan, uint32_t mask,
                                           uint32_t with_flagged);
// The model's plan, or null (none, or --scenery_batches=false). Main thread.
std::shared_ptr<const Plan> Find(uint32_t model);
// Before Model::Load on a course model: a plan still kept for it (the
// model loaded again without Model::Release) dropped.
void BeforeLoad(uint32_t model);
// Model::Release: the plan's blocks freed (Memory::FreeLater) and the plan
// dropped; ReleaseNodes is the pending frees it adds.
void Release(uint32_t model);
uint32_t ReleaseNodes(uint32_t model);

}  // namespace scenery_batches
