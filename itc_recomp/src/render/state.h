// The renderer's own state between our draws (docs/archived_docs/pc-renderer.md, "The
// seam: the handlers call our renderer"; docs/archived_docs/shader-rework.md): what the
// frame's pass lists set (native/scene/frame.cpp, the game's render states,
// targets, viewport, scissor and sampler stages, where its render commands
// once set them), as the renderer's own values (src/gpu/types.h). Our lists'
// passes take their targets, viewport and depth bias from it, and their
// game textures the stages' fetch words. Render thread only.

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

// Command 2's sampler states (by the game's sampler state numbers, the byte
// offsets into the device's sampler setter table: 0 AddressU, 16 MagFilter,
// ...) into each sampler stage's descriptor words, as the game's sampler
// setters build them; the defaults applied as Device::SetDefaultState
// applies them.
void SetSamplerState(uint32_t stage, uint32_t state, uint32_t value);
// The fetch words texture object `texture` would give stage `stage` now
// (the texture's own fields merged with the stage's sampler fields, as the
// game's SetTexture merges them): our draws' game textures and the merged
// objects' texture arrays (native/texture_layers.h) load them by these.
void TextureFetchWords(uint32_t stage, uint32_t texture, uint32_t out[6]);

// A sampler, as the renderer's (the device's own clamps applied when the
// sampler is made: the most anisotropy, mirror clamp to edge's support).
// The level range is the texture's, from its view.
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
  // A world texture (the course's, the cars') the game samples linearly with
  // linear mips: --texture_filtering applies when it has mips.
  bool world = false;
  bool operator==(const SamplerState&) const = default;
};

// The frame's draws (DrawOrder::Draw, draws/draw_order.h): the chunks handed
// to the draw order this frame, in its order (DrawOrder::Sort: by bucket,
// key, then the order they were added in), each chunk's lists drawn in turn
// (draws/draws.h).
void DrawQueue();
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

const RenderStates& States();

// The GPU's blend factor and op numbers (the blend control's fields, and
// D3D's on the 360) as the renderer's.
gpu::BlendFactor BlendFactor(uint32_t factor);
gpu::BlendOp BlendOp(uint32_t op);

}  // namespace render
