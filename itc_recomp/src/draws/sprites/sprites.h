// The world-space sprites through our renderer (docs/shader-rework.md, step
// 4; docs/shader-rework-step4-sprites.md): the light glows' billboards
// (LightGroups::Draw, Billboards::Record) and the race overlays (light
// trails, smoke, particles, sparks, light sprites, the marker above
// opponents: SpriteList::Record, Sprite::Record).
//
// The game's recorders build each sprite's camera-facing quads on the CPU
// as before; with our draws on they hand them here instead of recording 360
// commands: the vertices go into the frame's one vertex buffer
// (draws::FrameMesh, made at the hand-over), the transform (the pass's
// view-projection times the object's matrix) into a block kept on the GPU
// (updated only when it changes), and a chunk holding only the draw's
// list's marker goes to the render queue at the chunk's layer and key.
// Their program is native/glsl/scene/sprites/sprite.* (compile_scene.py
// sprites), described by native/scene/sprites.cpp.
//
// Behind --scene_sprites_draws (off: the replay draws them as before).

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>

#include "draws/draws.h"

namespace draws::sprites {

// --- Block 0: the transform (a draw's; shared by draws with the same) ---
namespace pass {
constexpr uint32_t kTransform = 0;  // 4 slots: matWVP (VS c0-c3), rows as the game's
constexpr uint32_t kSlots = 4;
}  // namespace pass

// --- Block 3: the material (shared by draws with the same) ---
namespace material {
// The alpha test: x the function (gpu::CompareOp; 7 always: none), y the
// reference (0-1).
constexpr uint32_t kAlphaTest = 0;
constexpr uint32_t kSlots = 1;
}  // namespace material

// --- The vertex (host order; the game's drawer vertex, 24 bytes) ---
namespace vertex {
constexpr uint32_t kStride = 24;
// offset, format (gpu::Format), shader location
constexpr uint32_t kPosition = 0;  // R32G32B32Uint (the floats' bits), location 0
constexpr uint32_t kColor = 12;    // R8G8B8A8Unorm: a D3DCOLOR (ARGB) word, location 1
constexpr uint32_t kUv = 16;       // R32G32Float, location 2
}  // namespace vertex
struct Vertex {
  float x, y, z;
  uint32_t color;  // D3DCOLOR: a << 24 | r << 16 | g << 8 | b
  float u, v;
};
static_assert(sizeof(Vertex) == vertex::kStride);

// The program (Draw::variant): the only one so far.
constexpr uint32_t kProgramTextured = 0;

// --scene_sprites_draws.
bool Enabled();

// A sprite draw: its vertices (a triangle list, in the game's winding), the
// transform (16 host floats, rows as the game's), its texture (stage 0) and
// fixed-function state, its alpha test.
struct Sprite {
  const float* transform = nullptr;
  Texture texture;
  RenderState state;
  uint32_t alpha_func = 7;  // gpu::CompareOp (7 always)
  float alpha_ref = 0.0f;
};
// Game thread: the draw added to this frame's packet in a list of its own;
// the list's number (for RecordMarker).
uint32_t Add(const Sprite& sprite, std::span<const Vertex> vertices);

// A chunk on command list `command_list` holding `list`'s marker (the 0x44
// command, draws::kMarkerCommand), laid out as the render queue runs a chunk
// handed to it (kind 5: the commands inline after the header, up to command
// 36); its header for RenderQueue::Add, none with no room.
//
// `before` and `after` (slots of four words, in the command list's layout:
// a command 1 or 2 and its items) go before and after the marker: the
// render and sampler states the game's chunk set, which the chunks after it
// in the queue (systems still replayed) find in effect. Only those: no
// shaders, constants, textures or vertices. A bridge while the queue stays
// (docs/shader-rework-step4-sprites.md, "The states left to the replay").
using Slot = std::array<uint32_t, 4>;
std::optional<uint32_t> RecordMarker(uint32_t command_list, uint32_t list,
                                     std::span<const Slot> before = {},
                                     std::span<const Slot> after = {});

// At the frame's hand-over (draws::HandOver, main thread), before the
// packet goes: the frame's vertices made a frame mesh and given to its
// draws.
void HandOver();

}  // namespace draws::sprites
