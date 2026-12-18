// Post through our renderer (docs/shader-rework.md, step 4;
// docs/shader-rework-step4-post.md): the post effects' full-screen draws
// (the glow's bright pass, history, star, merge, blurs and add; the motion
// blur's composite; the color filter, which is the attract replay's sepia
// or grayscale; the target filter) and the scene target's screen rectangles
// (the race's upscale of its 1024x576 view, the menus' tiled frame, the
// shrink of mode 0), drawn by our own programs from the game thread.
//
// The recorders (post_effects/record.cpp, scene_target/scene_target.cpp,
// and sub_821356B0's in hooks/command_list_lifted.cpp) keep what isn't a draw in their chunks (the targets bound, resolves,
// clears, render and sampler states the replay's later draws inherit) and
// put a 0x44 marker where each run of draws into one target was: their
// shader pairs, textures, constants and inline quads are no longer
// recorded. Each draw's program, state, textures and constants are chosen
// here; nothing of them is read from the replay at the marker but the bound
// target and its viewport (render state 304 off, set by the chunks: the
// quads' positions are the target's pixels).
//
// This system's slot: its game thread code in draws/post/, its shaders in
// native/glsl/scene/post/ (listed by native/glsl/scene/systems/post.py,
// compiled by compile_scene.py into native/generated_scene_post*.h), its
// programs described on the render thread by native/scene/post.cpp. Its
// draws name draws::Program::kPost and their Kind in Draw::variant.
//
// Our draws are the only path (docs/shader-rework.md, step 5): nothing of
// these draws is recorded into the 360 command list but their markers.

#pragma once

#include <cstdint>

#include "draws/draws.h"

namespace draws::post {

// At the frame's hand-over (draws::HandOver, main thread), before the
// packet goes: nothing to finish (each draw's block is updated as it's
// recorded).
void HandOver();

// --- The contract with the shaders (native/glsl/scene/post/) ---

// The programs: Draw::variant. systems/post.py lists the same numbers.
enum Kind : uint32_t {
  kNone = 0,
  kBrightPass = 1,     // pair 10: the glow's bright pass (4x4 taps, maximum)
  kTexturedColor = 2,  // pair 7: tx0 times the vertex color, its alpha (the glow's history)
  kWeightedBlur = 3,   // pair 17: the star's 8 weighted taps
  kGlowCombine = 4,    // pair 18: the star's four lines added
  kGaussian5V = 5,     // pairs 22 and 28: 5 taps along y
  kGaussian5H = 6,     // pairs 23 and 29: 5 taps along x
  kGaussian9V = 7,     // pair 24: 9 taps along y
  kGaussian9H = 8,     // pair 25: 9 taps along x
  kGlowAdd = 9,        // pair 21: the glow added over the view
  kMotionBlur = 10,    // pair 33: the motion blur's composite
  kFinalColor = 11,    // pair 31: the color filter
  kRect = 12,          // the primitive drawer's VS 1 and PS 2: a textured screen rectangle
  kRectSharp = 13,     // the same, --ui_sprite_filter=sharp_bilinear
  kRectBicubic = 14,   // the same, --ui_sprite_filter=bicubic
  kKindCount,
};

// The vertex: 40 bytes, host order (a rectangle's corners as the game's
// PostEffect::AddQuad writes them, the fourth made from the other three).
namespace vertex {
constexpr uint32_t kStride = 40;
constexpr uint32_t kPosition = 0;  // location 0: float4, the target's pixels (x, y), z, w
constexpr uint32_t kColor = 16;    // location 1: float4
constexpr uint32_t kUv = 32;       // location 2: float2
}  // namespace vertex

// Block 1: a draw's constants (vec4 slots; what the game's pixel shader read
// from its constant array, by name).
namespace slots {
constexpr uint32_t kTexelSize = 0;   // PS_CONSTANT_TEX_SIZE (c32): 1/width, 1/height
constexpr uint32_t kParam0 = 1;      // PS_CONSTANT_PARAM_0 (c33)
constexpr uint32_t kParam1 = 2;      // PS_CONSTANT_PARAM_1 (c34)
constexpr uint32_t kGamma = 3;       // PS_CONSTANT_PARAM_GAMMA (c37)
constexpr uint32_t kCalibrate = 4;   // PS_CONSTANT_PARAM_CARIBRATE (c38)
constexpr uint32_t kHsvScale = 5;    // PS_CONSTANT_PARAM_HSV_SCALE (c39)
constexpr uint32_t kFlags = 6;       // x: b0 (USE_GAMMA), y: b1 (USE_HSV_SCALE), as 0 or 1
constexpr uint32_t kPostBlur = 7;    // PS_CONSTANT_PARAM_POSTBLUR (c40)
constexpr uint32_t kPostBlur2 = 8;   // PS_CONSTANT_PARAM_POSTBLUR2 (c41)
constexpr uint32_t kOffsets = 9;     // 8 slots: g_avSampleOffsets (c0-c7)
constexpr uint32_t kWeights = 17;    // 8 slots: g_avSampleWeights (c16-c23)
constexpr uint32_t kSlots = 25;
}  // namespace slots

// The draws' block bindings: 1 the draw's constants (slots above); 2 each
// pixel texture's reader scale (filled by the render thread: how our
// texture cache keeps a resolved image, native/scene/post.cpp).
constexpr uint32_t kDrawBlock = 1;
constexpr uint32_t kTextureScalesBlock = 2;

// --- The recorders' side (game thread) ---

// A draw's constants, slots::kSlots vec4s.
struct Constants {
  float slots[slots::kSlots][4] = {};
};

// A screen draw: a rectangle (the three corners of the game's rectangle
// list, 40 bytes each as `vertex` lays them out) with its program, state,
// textures (sampler stage i: textures[i]) and constants.
struct Quad {
  Kind kind = kNone;
  const uint8_t* corners = nullptr;  // 3 x 40 bytes, host order
  RenderState state;
  uint32_t texture_count = 0;
  Texture textures[5] = {};
  const Constants* constants = nullptr;  // null: none
};

// A screen draw of vertices as `vertex` lays them out (the screen objects'
// fan and rings): `vertex_count` of them from `vertices`, drawn as
// `topology` (gpu::Topology), with its program, state, textures and
// constants as a Quad's.
struct Vertices {
  Kind kind = kNone;
  const uint8_t* vertices = nullptr;  // vertex_count x 40 bytes, host order
  uint32_t vertex_count = 0;
  uint8_t topology = 3;  // gpu::Topology (3: triangle list)
  RenderState state;
  uint32_t texture_count = 0;
  Texture textures[5] = {};
  const Constants* constants = nullptr;  // null: none
};

// A list for this frame's packet, its draws in one target (one marker).
uint32_t OpenList();
// `quad` added to `list`. `site` names where it's recorded (an effect's
// address and the draw's place in its chunk): its constants' block is kept
// for it and updated only when they change.
void Add(uint32_t list, uint64_t site, const Quad& quad);
// The same for `vertices`.
void AddVertices(uint32_t list, uint64_t site, const Vertices& vertices);
// The 0x44 marker for `list` into the open chunk of `command_list` (two
// slots).
void RecordMarker(uint32_t command_list, uint32_t list);
// The draw state from the game's: render state 60 (AlphaBlendEnable) and the
// blend control word (command 3's: 360 factor numbers).
RenderState StateFrom(bool blend_enable, uint32_t blend_control);
// The screen rectangle's kind for --ui_sprite_filter (as the primitive
// drawer's pixel shader takes it).
Kind RectKind();
// A game texture (a texture header's address) with sampler states as the
// game gives them (D3D's numbers): filters, mip filter, address U and V.
Texture GameTexture(uint32_t header, uint32_t min_filter, uint32_t mag_filter,
                    uint32_t mip_filter, uint32_t address_u = 2, uint32_t address_v = 2);

}  // namespace draws::post
