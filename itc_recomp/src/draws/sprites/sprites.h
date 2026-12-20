// The sprites through our renderer (docs/archived_docs/shader-rework.md, steps 4 and 5;
// docs/archived_docs/shader-rework-step4-sprites.md): the light glows' billboards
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
#include <utility>

#include "draws/draws.h"

namespace draws::sprites {

// --- Block 0: the transform (a draw's; shared by draws with the same) ---
namespace pass {
constexpr uint32_t kTransform = 0;  // 4 slots: matWVP (VS c0-c3), rows as the game's
constexpr uint32_t kSlots = 4;
}  // namespace pass

// --- Block 1: the billboards' camera (kProgramBillboard's; shared by draws
// with the same): what Billboards::BuildVertices read of the camera pass and
// the globals, worked out once a camera pass and frame ---
namespace billboard {
constexpr uint32_t kRight = 0;    // xyz: the view's column 0 (the quad's right)
constexpr uint32_t kUp = 1;       // xyz: the view's column 1 (its up)
constexpr uint32_t kForward = 2;  // xyz: the view's column 2 times the forward scale
constexpr uint32_t kEye = 3;      // xyz: the eye (+400); w: the size scale
constexpr uint32_t kLook = 4;     // x, z: the look direction flattened and normalized;
                                  // y: the draw distance squared (capped)
constexpr uint32_t kSlots = 5;
}  // namespace billboard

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

// --- The billboards' instance: a light as the light file holds it (host
// order since its parse: course_scenery::LightFileToHostOrder), 48 bytes, one
// per instance; kProgramBillboard's quad corners come from the vertex index
// (0-5, two triangles) ---
namespace instance {
constexpr uint32_t kStride = 48;
constexpr uint32_t kPosition = 0;  // R32G32B32A32Float (x, y, z read), location 0
constexpr uint32_t kColor = 16;    // R32G32B32A32Float: r, g, b, a as 0-255, location 1
constexpr uint32_t kSize = 32;     // R32G32Float: width, height, location 2
}  // namespace instance
static_assert(instance::kStride == 2 * vertex::kStride);  // in the frame's vertices

// The programs (Draw::variant): the primitive drawer's pixel shaders 2 (the
// texture times the vertex color) and 0 (the vertex color alone).
constexpr uint32_t kProgramTextured = 0;
constexpr uint32_t kProgramColor = 1;
// The light billboards, instanced: a light an instance, its camera-facing
// quad and culling in the vertex shader (billboard.vert), the texture times
// the color as kProgramTextured.
constexpr uint32_t kProgramBillboard = 2;
// The light trails (trail.vert): as kProgramTextured, but the vertex's color
// word is two 16-bit values read as R16G16Unorm, the gray (low half) and the
// alpha (high half), so the faint particles of a trail emitted every frame
// keep their alpha (TrailColor).
constexpr uint32_t kProgramTrail = 3;
// kProgramTrail's color word: a gray and an alpha, each 0-1.
inline uint32_t TrailColor(float gray, float alpha) {
  auto unorm16 = [](float v) {
    return uint32_t(v <= 0.0f ? 0.0f : v >= 1.0f ? 65535.0f : v * 65535.0f + 0.5f);
  };
  return unorm16(gray) | (unorm16(alpha) << 16);
}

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
// The number of the frame being recorded (bumped at HandOver): the blocks
// BillboardBlocks gives stay this frame's while it's the same.
uint64_t FrameNumber();
// Game thread: the light billboards' blocks for a camera pass, the transform
// (block 0: 16 host floats, rows as the game's) and the camera values (block
// 1: 4 x billboard::kSlots floats); good for every AddBillboards of this
// frame (FrameNumber()), so worked out once a camera pass.
struct BillboardPassBlocks {
  uint32_t transform = 0;
  uint32_t camera = 0;
};
BillboardPassBlocks BillboardBlocks(const float transform[16], const float camera[20]);
// Game thread: the light billboards as one instanced draw (kProgramBillboard;
// sprite.program and sprite.transform are ignored): `count` lights
// (instance::kStride bytes each) with the pass's blocks (`blocks`, from
// BillboardBlocks this frame), in a list of its own; the list's number.
// Lights a light file queued (QueueLightFile) with the same count are drawn
// from its mesh; others are copied into the frame's vertices.
uint32_t AddBillboards(const Sprite& sprite, const BillboardPassBlocks& blocks,
                       const uint8_t* lights, uint32_t count);

// The light files' lights kept on the GPU, so the billboards copy nothing
// a frame: the lights never change after their file's parse (static level
// data; the flashing is the groups' animated textures). Keyed by the
// lights' host pointer (what AddBillboards is given).
struct LightFileGroup {
  const uint8_t* lights = nullptr;  // in the file, host order
  uint32_t count = 0;
};
// Any thread, right after a light file is made host order
// (course_scenery::LightFileToHostOrder): its groups' lights copied now and
// made one mesh at the next flush (game thread), which first drops every
// file whose bytes overlap `spans` (the file's entries, host [begin, end)):
// memory a light file was parsed into again (an area's lights reloaded into
// its pool object) never draws the old file's lights.
void QueueLightFile(std::span<const std::pair<const uint8_t*, const uint8_t*>> spans,
                    std::span<const LightFileGroup> groups);
// Any thread: every light file's mesh dropped at the next flush (the
// scenery's pools freed: Scenery::UnloadPools, the course's teardown).
void ReleaseLightFiles();

// A chunk of ours (draws/draws.h) holding only `list`, to hand to the
// draw order (draws::DrawOrder::Add).
uint32_t RecordMarker(uint32_t list);

// At the frame's hand-over (draws::HandOver, main thread), before the
// packet goes: the frame's vertices made a frame mesh and given to its
// draws.
void HandOver();

}  // namespace draws::sprites
