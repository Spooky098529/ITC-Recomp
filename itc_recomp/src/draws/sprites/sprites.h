// The sprites through our renderer (docs/shader-rework.md, steps 4 and 5;
// docs/shader-rework-step4-sprites.md): the light glows' billboards
// (LightGroups::Draw, Billboards::Record), the race overlays (light trails,
// smoke, particles, sparks, light sprites, the marker above opponents:
// SpriteList::Record, Sprite::Record), the marker's screen rectangle
// (ScreenRect::Record), the minimap's markers (Triangle::RecordFlat) and the
// power graph's lines (Line::RecordFlat): everything the game drew through
// the primitive drawer for this system.
//
// The game's recorders build their vertices on the CPU as before and hand
// them here instead of recording 360 commands: the vertices go into the
// frame's one vertex buffer (draws::FrameMesh, made at the hand-over), the
// transform (the pass's view-projection times the object's matrix, or the
// screen's pixels to clip space) into a block kept on the GPU (updated only
// when it changes), and a chunk holding only the draw's list's marker goes to
// the render queue at the chunk's layer and key. Their programs are
// native/glsl/scene/sprites/sprite.* (compile_scene.py sprites), described
// by native/scene/sprites.cpp.

#pragma once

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

// The programs (Draw::variant): the primitive drawer's pixel shaders 2 (the
// texture times the vertex color) and 0 (the vertex color alone).
constexpr uint32_t kProgramTextured = 0;
constexpr uint32_t kProgramColor = 1;

// A sprite draw: its vertices (`topology`'s, in the game's winding), the
// transform (16 host floats, rows as the game's), its program, texture
// (stage 0; none for kProgramColor) and fixed-function state, its alpha
// test.
struct Sprite {
  const float* transform = nullptr;
  uint32_t program = kProgramTextured;
  uint8_t topology = 3;  // gpu::Topology (3: triangle list)
  Texture texture;
  RenderState state;
  uint32_t alpha_func = 7;  // gpu::CompareOp (7 always)
  float alpha_ref = 0.0f;
};

// The game's 1280x720 screen's pixels to clip space, as the primitive
// drawer's vertex shader 1 (the viewport transform off) puts them: a pixel's
// center on the position minus half a pixel, z kept (rows as the game's,
// for Sprite::transform; sprite.vert's y flip included).
void ScreenTransform(float out[16]);
// Game thread: the draw added to this frame's packet in a list of its own;
// the list's number (for RecordMarker).
uint32_t Add(const Sprite& sprite, std::span<const Vertex> vertices);

// A chunk on command list `command_list` holding only `list`'s marker (the
// 0x44 command, draws::kMarkerCommand), laid out as the render queue runs a
// chunk handed to it (kind 5: the commands inline after the header, up to
// command 36); its header for RenderQueue::Add, none with no room. The
// ordering's bridge until the queue goes (docs/shader-rework.md, step 5).
std::optional<uint32_t> RecordMarker(uint32_t command_list, uint32_t list);

// At the frame's hand-over (draws::HandOver, main thread), before the
// packet goes: the frame's vertices made a frame mesh and given to its
// draws.
void HandOver();

}  // namespace draws::sprites
