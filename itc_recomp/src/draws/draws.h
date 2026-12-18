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

// The programs: our hand-written shader pairs (native/scene_draws.cpp).
enum class Program : uint8_t {
  kTest,  // --scene_test_draw: a colored quad (glsl/scene/test.*)
  // The course's hand-written shaders (glsl/scene/course_*), the kind and
  // variant in Draw::course (draws/course.h).
  kCourse,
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

struct Draw {
  Program program;
  // Program::kCourse's kind and variant (draws/course.h).
  course::Program course;
  RenderState state;
  uint32_t mesh;  // MakeMesh's number
  uint32_t first_index = 0, index_count = 0;
  int32_t base_vertex = 0;
  uint32_t blocks[4] = {};  // block numbers (0: none)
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
  std::vector<List> lists;
  void Clear() {
    bytes.clear();
    updates.clear();
    meshes.clear();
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
// This frame's packet's number, the marker's second word.
uint32_t PacketSerial();
// A list in this frame's packet, its number for the marker.
uint32_t OpenList(Target target);
void Add(uint32_t list, const Draw& draw);
// A draw already added to this frame's packet, to finish values known only
// at the hand-over (the course's projection textures); null when not there.
Draw* AddedDraw(uint32_t list, uint32_t index);
// The marker's command 7 item: stage 1, type 0x44 (render/state.cpp), one
// vec4 whose x is the list's number.
constexpr uint32_t kMarkerType = 0x44;
// With the frame's command list (main thread).
void HandOver();

// Render thread: the next frame's packet (null: none handed over), valid
// until the next Take.
const Packet* Take();

}  // namespace draws
