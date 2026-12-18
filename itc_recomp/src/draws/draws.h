// The game drawing through our renderer (docs/shader-rework.md, "Step 2's
// design"): what a moved system's draw code submits in place of 360 render
// commands, and its hand-off to the render thread.
//
// The game thread (the game's draw code) writes into the frame's packet:
// - block updates: a block (a uniform buffer kept on the GPU, by its number)
//   given new contents, only when its owner changed them; the first update
//   makes it;
// - meshes: vertex and index data made once (by number, uploaded once);
// - draw lists: a list's draws (a program, render state, mesh range, the
//   four blocks), drawn where its marker is in the 360 command list (the
//   bridge while other systems still replay).
// The packet goes to the render thread with the frame's command list
// (HandOver beside Renderer_OnListHandedOver; Take at the replay's start).

#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "draws/course.h"

namespace draws {

// The program families: our hand-written shader pairs (native/scene_draws.cpp).
// A draw names its family here and its program within the family in
// Draw::variant (Draw::course for the course). Step 4's systems
// (docs/shader-rework.md, "Step 4's groundwork") each own one family: its
// game thread code in draws/<system>/, its shaders in
// native/glsl/scene/<system>/ (listed by native/glsl/scene/systems/<system>.py),
// its programs described by native/scene/<system>.cpp.
enum class Program : uint8_t {
  kTest,  // --scene_test_draw: a colored quad (glsl/scene/test.*)
  // The course's hand-written shaders (glsl/scene/course_*), the kind and
  // variant in Draw::course (draws/course.h).
  kCourse,
  kCars,     // draws/cars/: the car parts, wheels, interior, lamps
  kShadows,  // draws/shadows/: the depth, shadow and projection passes
  kSprites,  // draws/sprites/: billboards, race overlays, particles
  kUi,       // draws/ui/: the HUD, UI movies, the font, the minimap's markers
  kPost,     // draws/post/: the post effects and the full-screen passes
  kCount,
};

// A draw's fixed-function state.
struct RenderState {
  uint8_t cull = 0;             // gpu::CullMode
  uint8_t front_clockwise = 1;  // front faces wind clockwise
  uint8_t z_enable = 0, z_write = 0;
  uint8_t z_func = 7;           // gpu::CompareOp (7 always)
  // 0 opaque; 1 blended with the factors below (gpu::BlendFactor, BlendOp;
  // One, Zero, Add for both halves is opaque).
  uint8_t blend = 0;
  uint8_t src_color = 1, dst_color = 0, color_op = 0;
  uint8_t src_alpha = 1, dst_alpha = 0, alpha_op = 0;
  uint8_t write_mask = 0xF;     // the color target's channels
  // A depth bias of the draw's own (else the pass's, as the replay has it
  // at the marker): the game's render states 208 (DepthBias) and 204
  // (SlopeScaleDepthBias, times 16: render::RenderStates' units).
  uint8_t own_depth_bias = 0;
  float depth_bias_constant = 0.0f, depth_bias_slope = 0.0f;
  bool operator==(const RenderState&) const = default;
};

// Which passes a list draws in: its marker is skipped in others.
enum class Target : uint8_t { kAny, kMainView };

// A texture a draw samples, in its program's binding order (the pixel
// stage's set; scene_draws resolves them on the render thread).
enum class TextureKind : uint8_t {
  kNone,
  kLayerClass,   // value: a texture class's array (native/texture_layers.h)
  kGameTexture,  // value: a game texture object's address (a resolve
                 // destination too: the projector and shadow maps)
};
struct Texture {
  TextureKind kind = TextureKind::kNone;
  uint32_t value = 0;
  // The sampler as the game sets it: D3D sampler states (filters,
  // addressing; the texture_layers/replay's own decoding applies).
  uint32_t min_filter = 0, mag_filter = 0, mip_filter = 0;
  uint32_t address_u = 0, address_v = 0, address_w = 0;
  // MaxAnisotropy (the game's table's index; used when a filter is
  // anisotropic, 4) and MipMapLodBias (float bits, in levels).
  uint32_t max_anisotropy = 0;
  uint32_t lod_bias = 0;
};
constexpr uint32_t kMaxTextures = 12;

// A rectangle of the pass's target in the game's pixels (its guest size,
// scaled as the viewport is); width 0: the whole target.
struct Scissor {
  uint16_t x = 0, y = 0, width = 0, height = 0;
  bool operator==(const Scissor&) const = default;
};

struct Draw {
  Program program;
  // Program::kCourse's kind and variant (draws/course.h).
  course::Program course;
  // The other families' program within the family, as the system packs it
  // (its kind and switches; native/scene/<system>.cpp's Describe reads it).
  uint32_t variant = 0;
  RenderState state;
  uint32_t mesh;  // MakeMesh's or FrameMesh's number
  // Indexed (index_count > 0): first_index, index_count, base_vertex.
  // Not indexed (index_count 0): vertex_count vertices from base_vertex.
  uint32_t first_index = 0, index_count = 0;
  int32_t base_vertex = 0;
  uint32_t vertex_count = 0;
  uint8_t topology = 3;  // gpu::Topology (3: triangle list)
  Scissor scissor;
  uint32_t blocks[4] = {};  // block numbers (0: none)
  // The depth bias the draw sets, as the game's render states take it
  // (DepthBias, 208; SlopeScaleDepthBias, 204); not set: the pass's at the
  // marker.
  struct DepthBias {
    bool set = false;
    float constant = 0.0f, slope = 0.0f;
  } depth_bias;
  Texture textures[kMaxTextures] = {};
};

struct List {
  Target target = Target::kAny;
  std::vector<Draw> draws;
};

struct BlockUpdate {
  uint32_t block;
  uint32_t size, bytes_at;  // in Packet::bytes
  bool changes;             // a block that's updated again (else set once)
};

struct MeshData {
  uint32_t mesh;
  uint32_t vertex_stride;
  uint32_t vertices_at, vertex_bytes;  // in Packet::bytes
  uint32_t indices_at, index_bytes;    // 32-bit indices
};

// A made mesh's vertex or index bytes from `offset` on given new contents
// (applied after the packet's meshes are made, in order).
struct MeshUpdate {
  uint32_t mesh;
  bool indices;
  uint32_t offset;           // in the mesh's vertex or index buffer, bytes
  uint32_t bytes_at, size;   // in Packet::bytes
};

struct Packet {
  // Numbered as opened (game thread): a marker carries its packet's number,
  // so the render thread can tell a list drawn from another frame's packet.
  uint32_t serial = 0;
  std::vector<uint8_t> bytes;
  std::vector<BlockUpdate> updates;
  std::vector<MeshData> meshes;
  std::vector<MeshUpdate> mesh_updates;
  std::vector<uint32_t> destroyed_meshes;  // applied last
  // Meshes for this packet's draws only (FrameMesh): CPU-built vertices.
  std::vector<MeshData> frame_meshes;
  std::vector<List> lists;
  void Clear() {
    bytes.clear();
    updates.clear();
    meshes.clear();
    frame_meshes.clear();
    mesh_updates.clear();
    destroyed_meshes.clear();
    lists.clear();
  }
};

// Game thread.
uint32_t NewBlock();  // a number for a block (made by its first update)
void UpdateBlock(uint32_t block, const void* data, uint32_t size, bool changes = true);
uint32_t MakeMesh(std::span<const uint8_t> vertices, uint32_t stride,
                  std::span<const uint32_t> indices);
// Part of a mesh's vertices (indices false) or indices given new bytes from
// `byte_offset` on; the range must lie inside what MakeMesh gave it.
void UpdateMesh(uint32_t mesh, bool indices, uint32_t byte_offset,
                std::span<const uint8_t> bytes);
// A mesh no longer drawn: its buffers freed once the frames in flight are
// done with them.
void DestroyMesh(uint32_t mesh);
// A mesh for this frame's draws only (vertices the CPU builds every frame:
// sprites, UI quads, glyphs, full-screen quads), gone with the packet.
// Without indices, draw it with Draw::vertex_count.
uint32_t FrameMesh(std::span<const uint8_t> vertices, uint32_t stride,
                   std::span<const uint32_t> indices = {});
// This frame's packet's number, the marker's second word.
uint32_t PacketSerial();
// A list in this frame's packet, its number for the marker.
uint32_t OpenList(Target target);
void Add(uint32_t list, const Draw& draw);
// A draw already added to this frame's packet, to finish values known only
// at the hand-over (the course's projection textures); null when not there.
Draw* AddedDraw(uint32_t list, uint32_t index);
// The marker's command 7 item: stage 1, type 0x44 (render/state.cpp), one
// vec4: the list's number, PacketSerial(), 0, 0. kMarkerCommand is the
// command's word (as a writer's Command(7, 1, word) takes it). A chunk
// holding only a marker, to hand to the render queue at a bucket and key:
// scenery_lists::RecordSceneListMarker (scenery_lists/scenery_lists.h).
constexpr uint32_t kMarkerType = 0x44;
constexpr uint32_t kMarkerCommand = 0x01000001u | kMarkerType << 16;
// With the frame's command list (main thread).
void HandOver();

// Render thread: the next frame's packet (null: none handed over), valid
// until the next Take.
const Packet* Take();

}  // namespace draws
