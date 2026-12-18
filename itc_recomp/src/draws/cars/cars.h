// Cars through our renderer (docs/shader-rework.md, steps 4 and 5; "Step 4's
// groundwork"; docs/shader-rework-step4-cars.md).
//
// Step 5: every Model::Draw (car_draw/car_draw.cpp) whose groups' materials
// all have a program of ours draws them from lists of ours, nothing
// recorded (PartReady, RecordPartGroup below: the part's shape as a mesh of
// ours, a draw a material, the blended ones too; RecordPartDepth: the depth
// pre-pass). The merged runs below are what's left of step 4: drawn only
// where a Model::Draw falls back to its recording.
//
// Step 4: the merged car parts (car_draw/part_batches.cpp, PartBatch:
// a car's opaque group 0 materials joined in segments, a segment a vertex
// shader, drawn a run of parts at a time). Each segment of a car's plan gets
// a mesh of ours (draws/cars/car.h's vertex layout) when the plan is
// finished; each run is drawn from a list of ours, its marker (0x44) in
// place of the run's lights, part markers (0x42), state chunks and joined
// draws: a draw a group, its program (the game pixel shader the group's
// material sets, written again over our blocks), state, textures and blocks
// (the run's scene and parts, the group's material) chosen here on the game
// thread. Nothing of it is read from the replay.
//
// This system's slot: its game thread code lives in draws/cars/ (any .cpp
// there is built: CMakeLists.txt's glob), its shaders in
// native/glsl/scene/cars/ (listed by native/glsl/scene/systems/cars.py,
// compiled by compile_scene.py into native/generated_scene_cars*.h), its
// programs described on the render thread by native/scene/cars.cpp. Its
// draws name draws::Program::kCars and their program in Draw::variant.
//
// Our draws are the only path (step 4's --scene_cars_draws is gone). Game
// thread only.

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "scenery_lists/scenery_lists.h"

namespace draws::cars {

// At the frame's hand-over (draws::HandOver, main thread), before the
// packet goes: the runs' scene blocks given what the queue's chunks leave at
// their keys, and their shadow map textures.
void HandOver();

// --- Programs (native/scene/cars.cpp, from the generated header) ---
struct ProgramInfo {
  uint32_t variant = 0;  // Draw::variant
  uint32_t texture_count = 0;
  uint16_t cube = 0;           // bit i: binding i is a cube
  uint8_t stages[5] = {};      // binding i's game sampler stage
};
// The program standing for the game pixel shader whose microcode hash is
// `pixel_shader`, with or without the vertex shader's normalize; none when
// it isn't one of the car shaders written again.
std::optional<ProgramInfo> ProgramFor(uint64_t pixel_shader, bool normalize_normal);

// --- Meshes ---
// A segment's joined streams as part_batches.cpp's Finish copies them: each
// stream's bytes (stream 0's vertices each followed by the 11 words
// part_batches writes: the part's number, the two layers as floats, the
// eight offset words), its stride with them and its fetch endian mode.
constexpr uint32_t kNoWords = 0xFFFFFFFFu;
struct SegmentStreams {
  uint32_t declaration = 0;  // the shape's vertex declaration (a guest object)
  uint32_t stream_count = 0;
  const uint8_t* bytes[3] = {};
  uint32_t strides[3] = {};
  uint32_t endians[3] = {};
  uint32_t words_at = 0;     // the words' offset in a stream 0 vertex (kNoWords: none)
  uint32_t vertex_count = 0;
};
// The segment as a mesh of ours (its vertices in car.h's layout, `indices`
// its groups' indices one after another); 0 when its declaration has an
// element the layout doesn't take (its runs stay with the replay).
uint32_t MakeSegmentMesh(const SegmentStreams& streams, std::span<const uint32_t> indices);
// A mesh MakeSegmentMesh made, no longer drawn (its plan freed).
void DestroySegmentMesh(uint32_t mesh);

// --- Runs ---
// A group's draw in a run: its triangles in its segment's mesh, the shaders
// its material sets (microcode hashes), its first material in the run
// (model, record; its state chunk's) and what that material's recording set
// (stages 0-2's textures, sampler 6's: 0 when not set), its layer classes
// (stages 0 and 1; 0 a plain texture).
struct GroupDraw {
  uint32_t mesh = 0, first_index = 0, index_count = 0;
  uint64_t vertex_shader = 0, pixel_shader = 0;
  uint32_t model = 0, record = 0;
  uint32_t textures[3] = {};
  uint32_t environment = 0;
  uint32_t classes[2] = {};
};
// A run: its queue key, its lights (Recorder::RecordSceneLights' chunk) and
// each of its parts' constants (Recorder::RecordObject's chunk, by the
// part's number in its segment; 0: not in the run), and its groups.
struct RunDraw {
  uint32_t key = 0;
  uint32_t lights = 0;
  uint32_t part_constants[16] = {};
  std::vector<GroupDraw> groups;
};
// The list whose marker stands in for the run, or none (a group's program
// isn't one of ours, no mesh: the replay draws it as before).
std::optional<uint32_t> RecordRun(const RunDraw& run);

// --- A part drawn whole (docs/shader-rework.md, step 5) ---
// Model::Draw's groups drawn from lists of ours with nothing recorded: the
// part's shape as a mesh of ours (made once, kept while its streams and
// materials stay the same), each material a draw (its program, its blend,
// cull, Z write and alpha test, its textures, its offsets), the part's
// matrices and the scene's lights given as values (scenery_lists'
// ObjectValues and SceneLightsValues).
struct PartGroup {
  int32_t group = 0;
  uint32_t key = 0;
  std::vector<scenery_lists::PartMaterialDraw> materials;
};
// Whether every material of `groups` can be drawn ours (a program each, the
// shape's mesh made or kept; a skinned shape's made again for this draw from
// its morph's output, a frame mesh); nothing is recorded either way.
bool PartReady(uint32_t model, uint32_t shape, const PartGroup* groups, uint32_t count);
// A group of a part PartReady took: the list whose marker stands in for its
// entry. `object` ObjectValues' 36 floats, `lights` SceneLightsValues' 252.
uint32_t RecordPartGroup(uint32_t model, uint32_t shape, const PartGroup& group,
                         const float* object, const float* lights);
// The depth pre-pass of a part PartReady took (Model::Draw's `depth_too`,
// RecordShapeDepth's at `group.key`, the queue's depth key): group 0's
// materials without the alpha test, depth only (our vertex shader, so its
// depths are the color draws' to the last bit, which they test with
// greater-or-equal). `group` is group 0's.
uint32_t RecordPartDepth(uint32_t model, uint32_t shape, const PartGroup& group,
                         const float* object, const float* lights);

// --- What the queue's chunks leave at a key (as draws/course_frame.h) ---
// What CarScene::Draw's projection chunks set (car_scene_draw/scene_draw.cpp;
// their values handed over, the chunks no longer recorded): vertex `reg` x4
// = `matrix` (16 host-order floats), pixel `pixel_reg` = `pixel` (4 floats;
// none when null), the texture at `sampler` with Min/MagFilter `filter`. The
// cars read c14-c17 (matDLVPVS), c77 (shadowMapSize) and sampler 7 (dlshd00).
void OnProjectionChunk(uint32_t key, uint32_t reg, const float* matrix, uint32_t pixel_reg,
                       const float* pixel, uint32_t sampler, uint32_t filter, uint32_t texture);
// UseProjTex (pixel b0) set to `on` by a chunk at `key` (cameras.cpp).
void OnUseProjTex(uint32_t key, bool on);

}  // namespace draws::cars
