// The renderer's own draw state (docs/pc-renderer.md, "The seam: the
// handlers call our renderer"): what the render command replay's handlers
// set, as the renderer's own values (src/gpu/types.h), mapped once where the game's Direct3D call is
// handled. The draw builds its pipeline and dynamic state from it instead of
// reading the graphics device's register shadow.
//
// This first part holds the render states (command 1, by the game's render
// state numbers: a byte offset into the device's setter table, the table
// at 0x826388F8 for their setters and defaults) and the blend controls
// (command 3). Render thread only.

#pragma once

#include <cstdint>

#include "gpu/types.h"

namespace render {

struct BlendState {
  bool enable = false;
  gpu::BlendFactor src_color = gpu::BlendFactor::kOne, dst_color = gpu::BlendFactor::kZero;
  gpu::BlendOp color_op = gpu::BlendOp::kAdd;
  gpu::BlendFactor src_alpha = gpu::BlendFactor::kOne, dst_alpha = gpu::BlendFactor::kZero;
  gpu::BlendOp alpha_op = gpu::BlendOp::kAdd;
  // The fields as the game gave them (the blend control's layout), for
  // diagnostics.
  uint32_t fields = 0x00010001;
  bool operator==(const BlendState&) const = default;
};

struct RenderStates {
  // Depth.
  bool z_enable = true, z_write = true;
  gpu::CompareOp z_func = gpu::CompareOp::kLessOrEqual;
  // Depth bias: the slope in the GPU's 1/16 pixel units (D3D's slope scale
  // times 16) and the constant, both faces; on when either isn't 0.
  float depth_bias_slope = 0.0f, depth_bias_constant = 0.0f;
  // Rasterization.
  gpu::CullMode cull = gpu::CullMode::kBack;
  bool front_clockwise = true;
  bool primitive_restart = false;
  // The viewport transform applied (D3D's ViewportEnable; off: positions
  // are already in pixels and nothing is clipped).
  bool viewport_enable = true;
  // Pixel centers at half pixels (D3D's HalfPixelOffset).
  bool half_pixel_offset = false;
  bool scissor_enable = false;
  // The scissor rectangle (left, top, right, bottom; guest pixels).
  int32_t scissor[4] = {};
  // Color: each target's blend and write mask (RGBA bits), the blend
  // constants.
  BlendState blend[4];
  uint32_t color_write[4] = {0xF, 0xF, 0xF, 0xF};
  float blend_constants[4] = {1.0f, 1.0f, 1.0f, 1.0f};
  // The alpha test: its compare (always when off) and reference (0-1).
  gpu::CompareOp alpha_func = gpu::CompareOp::kAlways;
  bool alpha_test = false;
  float alpha_ref = 0.0f;
};

// The viewport, as D3D's (pixels; Z range 0-1), as set: the renderer
// clamps it to the target it draws into.
struct Viewport {
  uint32_t x = 0, y = 0, width = 0, height = 0;
  float min_z = 0.0f, max_z = 1.0f;
};

// What's drawn into: the game's surface objects (render targets 0-3, the
// depth surface; 0 none) and the viewport.
struct Targets {
  uint32_t color[4] = {};
  uint32_t depth = 0;
  Viewport viewport;
};

// Commands 23, 24, 29, 34 and 35: a render target or the depth surface
// bound. Binding render target 0 (or the depth surface without one) makes
// the viewport and scissor the whole surface, as SetRenderTarget's
// SetSurfaceInfo does.
void SetRenderTarget(uint32_t index, uint32_t surface);
void SetDepthTarget(uint32_t surface);
// Commands 30 and 35: the viewport (pixels, Z range).
void SetViewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height, float min_z,
                 float max_z);
// Commands 32 and 33: predicated tiling begun (the tiles' extent together:
// the renderer draws the tiled target whole) and ended.
// clear: the tiles' clear color and Z; flags and destination: EndTiling's
// resolve of the tiled target.
void BeginTiling(uint32_t width, uint32_t height, float clear);
void EndTiling(uint32_t flags, uint32_t destination, float clear);
// The renderer's side of the tiling (src/native/renderer.cpp).
void TilingBegun(uint32_t width, uint32_t height, float clear);
void TilingEnded(uint32_t flags, uint32_t destination, float clear);
// Commands 34 and 35: the bound targets and viewport saved, and put back.
void SaveTargets();
void RestoreTargets();
const Targets& BoundTargets();

// What a draw reads its shaders and vertices from: the game's shader,
// declaration and buffer objects, and each stream's vertex fetch constant
// (fetch constant 95 - stream: the data's GPU address with its type in the
// low bits, then its size) and stride in words.
struct Bindings {
  uint32_t vertex_shader = 0, pixel_shader = 0, declaration = 0, index_buffer = 0;
  // The declaration's elements hashed (the shader lookups' key: what the
  // vertex fetches are made from).
  uint64_t declaration_hash = 0;
  uint32_t stream_fetch[16][2] = {};
  uint8_t strides[16] = {};
  // Each stream's buffer object (the vertex buffer header): the renderer
  // binds a buffer it holds by its object (docs/pc-renderer.md, step 2b).
  uint32_t stream_buffer[16] = {};
};

// Commands 8, 9, 10 and the drawer's shaders (13, 14) and declaration (15,
// 16): the bound shaders and vertex declaration.
void SetVertexShader(uint32_t shader);

// Moves whenever a stage's texture descriptor or a stream's fetch words
// change (SetTexture, SetSamplerState, SetVertexBuffer, the stages' set-up;
// not on sets that leave them as they were): the renderer copies them again
// only then (Passes' ReadState).
inline uint64_t g_fetch_generation = 0;
inline uint64_t FetchGeneration() { return g_fetch_generation; }
void SetPixelShader(uint32_t shader);
void SetVertexLayout(uint32_t declaration);
// Command 11: a stream's vertex buffer (none keeps its fetch constant, as
// the game's SetStreamSource does), offset and stride in bytes.
void SetVertexBuffer(uint32_t stream, uint32_t buffer, uint32_t offset, uint32_t stride);
// Command 12.
void SetIndexBuffer(uint32_t buffer);
const Bindings& BoundResources();
// The shader program's controls from the bound shaders' program control
// blocks (the vertex shader's +592 plus its +612, the pixel shader's +56
// plus its +76; words 0 and 1), as the game's shader load combines them:
// SQ_PROGRAM_CNTL and SQ_CONTEXT_MISC.
void ShaderControls(uint32_t& program_control, uint32_t& context_misc);

// Commands 4 and 2: a sampler stage's texture (the game's texture object; 0
// keeps the stage's descriptor as it was) and its sampler states (by the
// game's sampler state numbers, the byte offsets into the device's sampler
// setter table: 0 AddressU, 16 MagFilter, ...). Each stage's texture
// descriptor (the six words the shaders and the texture cache read, the
// texture's own fields merged with the stage's sampler fields) as the
// game's SetTexture and sampler setters build it; the defaults applied as
// Device::SetDefaultState applies them.
void SetTexture(uint32_t stage, uint32_t texture);
// The fetch words texture object `texture` would give stage `stage` now
// (SetTexture's, without setting it): the merged objects' texture arrays
// (native/texture_layers.h) load their layers by them.
void TextureFetchWords(uint32_t stage, uint32_t texture, uint32_t out[6]);
void SetSamplerState(uint32_t stage, uint32_t state, uint32_t value);
// Stage `stage`'s descriptor (stages 0-25).
const uint32_t* TextureDescriptor(uint32_t stage);

// A stage's sampler, mapped from the game's sampler states as
// they're set (the device's own clamps applied when the sampler is made:
// the most anisotropy, mirror clamp to edge's support). The level range is
// the texture's, from its view.
struct SamplerState {
  gpu::Filter mag_filter = gpu::Filter::kNearest, min_filter = gpu::Filter::kNearest;
  gpu::MipMode mip_mode = gpu::MipMode::kNearest;
  // The mip filter none: the base level only.
  bool base_level_only = false;
  gpu::AddressMode address[3] = {gpu::AddressMode::kRepeat, gpu::AddressMode::kRepeat,
                                 gpu::AddressMode::kRepeat};
  // 0: off.
  float max_anisotropy = 0.0f;
  float mip_lod_bias = 0.0f;
  gpu::BorderColor border = gpu::BorderColor::kTransparentBlack;
  bool operator==(const SamplerState&) const = default;
};
const SamplerState& StageSampler(uint32_t stage);

// The shaders' constants, as D3D's registers: each stage's 256 float
// registers (vertex 0, pixel 1), 128 bool registers (a bit each) and 16
// integer registers for loops (count, start, step, 0), as the shaders'
// uniform blocks take them (the bools and loops one block: the vertex
// shader's bools, the pixel shader's, then the vertex shader's loops and the
// pixel shader's).
struct BoolLoopConstants {
  uint32_t bools[2][4] = {};
  int32_t loops[2][16][4] = {};
};
struct Constants {
  float floats[2][256][4] = {};
  BoolLoopConstants bool_loop;
};
// Commands 7 (and the single 7): `count` registers from `first` of a
// stage's type (0 loop constants from int4s, 1 floats, 2 bools from
// words), from the guest's `data`: host-order words when `host_order` (the
// command list's payloads, command_list.h), else 360 order (a guest stack
// frame's bools).
void SetConstants(bool vertex, uint32_t type, uint32_t first, uint32_t count, uint32_t data,
                  bool host_order);
// The same from host words (types 0 to 2 only): the frame's pass lists'
// constants (native/scene/frame.cpp).
void SetConstantsFromHost(bool vertex, uint32_t type, uint32_t first, uint32_t count,
                          const uint32_t* words);
const Constants& ShaderConstants();

// The tick replay (docs/tick-replay.md, "How interpolation feeds the kept
// draws"): for each float register of each stage (vertex 0, pixel 1), the
// interpolation source that last filled it on a kept frame (1-based, an
// index into interpolation's kept sources), or 0. Any other write to a
// register (an upload not blended, a shader's literals) clears it. Render
// thread.
void SetConstantSource(uint32_t stage, uint32_t reg, uint32_t source);
void ClearConstantSources(uint32_t stage, uint32_t first, uint32_t count);
void ResetConstantSources();
// Whether any register in [first, first + count) has a source.
bool AnyConstantSource(uint32_t stage, uint32_t first, uint32_t count);
uint32_t ConstantSource(uint32_t stage, uint32_t reg);
inline bool g_constant_sources_used = false;
// A bit a register: a source is set (SetConstantSource keeps it).
inline uint64_t g_constant_source_any[2][4] = {};
// Calls fn(word, mask) for each 64-register word [first, first + count)
// covers (clamped at 256), mask its registers' bits in the word.
template <typename Fn>
inline void ForEachConstantWord(uint32_t first, uint32_t count, Fn&& fn) {
  const uint32_t end = first + count < 256 ? first + count : 256;
  for (uint32_t r = first; r < end;) {
    const uint32_t word = r >> 6, bit = r & 63;
    const uint32_t n = end - r < 64 - bit ? end - r : 64 - bit;
    const uint64_t mask = (n == 64 ? ~uint64_t(0) : ((uint64_t(1) << n) - 1)) << bit;
    fn(word, mask);
    r += n;
  }
}
// Diagnostics (--tick_replay=check): the float registers written since
// ResetWrittenConstants (a frame's replay start), a bit each.
inline uint64_t g_written_constants[2][4] = {};
inline void ResetWrittenConstants() {
  for (auto& stage : g_written_constants) {
    for (uint64_t& word : stage) {
      word = 0;
    }
  }
}
inline void MarkConstantsWritten(uint32_t stage, uint32_t first, uint32_t count) {
  ForEachConstantWord(first, count,
                      [&](uint32_t word, uint64_t mask) { g_written_constants[stage][word] |= mask; });
}
inline bool ConstantWritten(uint32_t stage, uint32_t reg) {
  return reg < 256 && (g_written_constants[stage][reg >> 6] >> (reg & 63)) & 1;
}
// Moves whenever the bool and loop constants may change (SetConstants' loops
// and bools, a literal record's words): the renderer compares the block
// with its last copy only then.
inline uint64_t g_bool_loop_generation = 0;
inline uint64_t BoolLoopGeneration() { return g_bool_loop_generation; }

// The draws, made by the renderer (src/native/renderer.cpp) with the state
// above. DrawIndexed: command 18's item (the primitive type, the base
// vertex << 16 | the start index, the primitive count). DrawUP: vertices
// in the guest's memory, `count` of `stride` bytes (commands 19 and the
// drawer's 15).
void DrawIndexed(uint32_t type, uint32_t base_start, uint32_t primitive_count);
// A merged objects' group's marker (scenery_batches::kMaterialMarkerType:
// command 7 of stage 1, type 0x40): the next draw is its group's, its
// stage 0 and 1 textures the classes' arrays (native/texture_layers.h; 0
// none).
// parts: a car's group (the part versions, the parts' matrices taken at
// CarPartMarker).
void LayerDrawMarker(uint32_t class0, uint32_t class1, bool parts);
// A car part's marker (scenery_batches::kCarPartMarkerType, command 7 of
// stage 1, type 0x42, `number` its place in its run): the vertex c0-c7 now
// set are part `number`'s (0 starts a run).
void CarPartMarker(uint32_t number);
// Our own draws' marker (draws::kMarkerType, command 7 of stage 1, type
// 0x44): list `list` of the frame's packet drawn here (draws/draws.h).
void SceneMarker(uint32_t list, uint32_t serial);
// Render queue `queue`'s replay (RenderQueue::Replay): the chunks handed to
// it this frame, in its order (the packet's places sorted by bucket, key,
// sequence), each chunk's lists drawn in turn (draws/draws.h).
void DrawQueue(uint32_t queue);
void DrawUP(uint32_t type, uint32_t count, uint32_t stride, uint32_t data);
// Command 26's clear (flags: bits 0-3 render targets, 0x10 Z, 0x20
// stencil; color a D3DCOLOR; rects: whether it gives rectangles, the whole
// target cleared anyway) and command 25's resolve (the bound target, or the
// depth surface with flags 0x4, copied to the destination texture object;
// rect and point optional; then the clears the flags ask for).
void Clear(uint32_t flags, uint32_t color, float z, uint32_t stencil, bool rects);
void Resolve(uint32_t flags, const int32_t* rect, uint32_t destination, const int32_t* point,
             bool level_or_slice, const float clear_color[4], float clear_z,
             uint32_t clear_stencil);

// The game's render state `state` (a byte offset: 40 ZEnable, 44 ZFunc, ...)
// set to `value`, as the device's setter for it gives it meaning.
void SetRenderState(uint32_t state, uint32_t value);
// Command 3: a target's blend control as the GPU's register holds it
// (source, op, destination for color at bits 0, 5, 8; for alpha at 16, 21,
// 24).
void SetBlendControl(uint32_t target, uint32_t value);
// Command 31: the scissor rectangle.
void SetScissorRect(int32_t left, int32_t top, int32_t right, int32_t bottom);
// The game's defaults (Device::SetDefaultState's, from the table).
void ResetRenderStates();

const RenderStates& States();

// The GPU's blend factor and op numbers (the blend control's fields, and
// D3D's on the 360) as the renderer's.
gpu::BlendFactor BlendFactor(uint32_t factor);
gpu::BlendOp BlendOp(uint32_t op);

}  // namespace render
