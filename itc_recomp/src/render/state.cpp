#include "render/state.h"

#include <algorithm>
#include <bit>
#include <climits>
#include <cstring>

#include "guest.h"
#include "render/sampler_constants.h"
#include "schema/device_state.h"

namespace render {

namespace {

RenderStates g_states;
Targets g_targets;

// A sampler stage: its descriptor words and what the sampler setters keep
// beside them (the device's per-stage bytes), and the texture merged in
// (TextureFetchWords' copy; 0 on the stages themselves).
struct Stage {
  uint32_t words[6] = {};
  uint8_t max_anisotropy = 0, z_filters = 0, max_mip = 0, min_mip = 0;
  uint32_t texture = 0;
};
constexpr uint32_t kStages = 26;
Stage g_stages[kStages];
bool g_stages_set_up = false;

// rlwimi: `word`'s bits in `mask` from `value` rotated left by `shift`.
void Insert(uint32_t& word, uint32_t value, int shift, uint32_t mask) {
  word = (std::rotl(value, shift) & mask) | (word & ~mask);
}
// fctidz as the recompiled code does it.
int64_t ToInt64(double d) {
  if (d != d) {
    return INT64_MIN;
  }
  if (d > double(LLONG_MAX)) {
    return LLONG_MAX;
  }
  return int64_t(d);
}

// The whole surface: the viewport and the scissor rectangle.
void Whole() {
  g_targets.viewport = {0, 0, uint32_t(INT_MAX), uint32_t(INT_MAX), 0.0f, 1.0f};
  g_states.scissor[0] = g_states.scissor[1] = 0;
  g_states.scissor[2] = g_states.scissor[3] = INT_MAX;
}

// The blend as D3D's state builds it (the device's software copy, +11616,
// and its enables): the fields at the blend control's places, kept so
// separate alpha and blending turned on and off give what the device's
// setters gave (the graphics library's device, removed 2026-12-19).
uint32_t g_blend_fields = 0x00010001;  // ONE, ADD, ZERO for color and alpha
bool g_blend_enable = false, g_separate_alpha = false;

// The color half copied into the alpha half (Device's AlphaFromColor, the
// original's bit steps).
uint32_t AlphaFromColor(uint32_t blend) {
  const uint32_t color = blend & 0xFFFF;
  uint32_t alpha = (color & 0x1010) | (std::rotl(color, 4) & 0xFFFFFFF0);
  alpha = std::rotl(alpha, 12) & 0xFFFF0000;
  alpha &= ~0x00100000u;
  alpha &= ~0x10000000u;
  return alpha | color;
}

BlendState Decode(uint32_t control) {
  BlendState b;
  b.fields = control;
  b.src_color = BlendFactor(control & 0x1F);
  b.color_op = BlendOp(control >> 5 & 7);
  b.dst_color = BlendFactor(control >> 8 & 0x1F);
  b.src_alpha = BlendFactor(control >> 16 & 0x1F);
  b.alpha_op = BlendOp(control >> 21 & 7);
  b.dst_alpha = BlendFactor(control >> 24 & 0x1F);
  using F = gpu::BlendFactor;
  b.enable = !(b.src_color == F::kOne && b.dst_color == F::kZero &&
               b.color_op == gpu::BlendOp::kAdd && b.src_alpha == F::kOne &&
               b.dst_alpha == F::kZero && b.alpha_op == gpu::BlendOp::kAdd);
  return b;
}

// All four targets' blends, as the setters store them.
void StoreBlends(uint32_t control) {
  BlendState b = Decode(control);
  for (BlendState& target : g_states.blend) {
    target = b;
  }
}

uint32_t CurrentBlend() {
  if (!g_blend_enable) {
    return 0x00010001;
  }
  return g_separate_alpha ? g_blend_fields : AlphaFromColor(g_blend_fields);
}

void SetField(uint32_t value, int shift, uint32_t mask) {
  g_blend_fields = (g_blend_fields & ~mask) | ((value << shift) & mask);
}

float Float(uint32_t bits) { return std::bit_cast<float>(bits); }

}  // namespace

gpu::BlendFactor BlendFactor(uint32_t factor) {
  using F = gpu::BlendFactor;
  static const F kMap[17] = {
      F::kZero,
      F::kOne,
      F::kZero,
      F::kZero,
      F::kSrcColor,
      F::kOneMinusSrcColor,
      F::kSrcAlpha,
      F::kOneMinusSrcAlpha,
      F::kDstColor,
      F::kOneMinusDstColor,
      F::kDstAlpha,
      F::kOneMinusDstAlpha,
      F::kConstantColor,
      F::kOneMinusConstantColor,
      F::kConstantAlpha,
      F::kOneMinusConstantAlpha,
      F::kSrcAlphaSaturate,
  };
  return factor < 17 ? kMap[factor] : F::kZero;
}

gpu::BlendOp BlendOp(uint32_t op) {
  using O = gpu::BlendOp;
  static const O kMap[5] = {O::kAdd, O::kSubtract, O::kMin, O::kMax, O::kReverseSubtract};
  return op < 5 ? kMap[op] : O::kAdd;
}

const RenderStates& States() { return g_states; }
const Targets& BoundTargets() { return g_targets; }

namespace {

// Word 4's low two bits from word 3's filters and the z filters (the
// original's steps).
uint32_t ZFilterBits(uint32_t word3, uint32_t z) {
  uint32_t bits = (std::rotl(word3, 31) & 0x7FFFF) | (word3 & 0xFFF80000u);
  bits = (std::rotl(word3, 31) & 0x7FF00000u) | (bits & 0x800FFFFFu);
  const uint32_t filters = std::rotl(bits, 13) & 0xFFF;
  const uint32_t m = (z >> 2) - 1;
  return (filters & m) + (z & ~m);
}

void SetFilter(Stage& s, uint32_t value, bool mag) {
  uint32_t& word3 = s.words[3];
  uint32_t& word4 = s.words[4];
  const uint32_t entry = sampler_constants::AnisotropyFilter(s.max_anisotropy);
  const uint32_t anisotropic = value >> 2;
  const uint32_t other = (word4 >> (mag ? 11 : 10)) & 1;
  const uint32_t own = mag ? 0x400 : 0x800;
  word4 = (std::rotl(anisotropic, mag ? 10 : 11) & own) | (word4 & ~own);
  const uint32_t m = (other | anisotropic) - 1;
  const uint32_t bits = (mag ? (std::rotl(entry & ~m, 6) & 0xFFFFFFC0u)
                             : (std::rotl(entry & ~m, 4) & 0xFFFFFFF0u)) |
                        anisotropic | value;
  const int shift = mag ? 19 : 21;
  const uint32_t field = mag ? 0x180000 : 0x600000;
  word3 = (std::rotl(bits, shift) & field) | (word3 & ~field);
  word3 = (std::rotl(bits, shift) & 0xE000000) | (word3 & ~0xE000000u);
  word4 = (word4 & 0xFFFFFFFCu) | (ZFilterBits(word3, s.z_filters) & 3);
}

void SetZFilter(Stage& s, uint32_t value, int shift) {
  const uint32_t z = (s.z_filters & ~(1u << shift)) | (value << shift);
  s.words[4] = (s.words[4] & 0xFFFFFFFCu) | (ZFilterBits(s.words[3], z) & 3);
  s.z_filters = uint8_t(z);
}

void SetMipLevel(Stage& s, uint32_t value, bool max) {
  if (s.texture) {
    const uint32_t own = schema::DeviceTexture(s.texture).mip_levels();
    uint32_t level = max ? (own >> 2) & 0xF : (own >> 6) & 0xF;
    if (max ? !(level > value) : !(level < value)) {
      level = value;
    }
    Insert(s.words[4], level, max ? 2 : 6, max ? 0x3Cu : 0x3C0u);
  }
  (max ? s.max_mip : s.min_mip) = uint8_t(value);
}

void ApplySamplerState(Stage& s, uint32_t state, uint32_t value) {
  namespace sc = sampler_constants;
  switch (state) {
    case 0: Insert(s.words[0], value, 10, 0x1C00); break;   // AddressU
    case 4: Insert(s.words[0], value, 13, 0xE000); break;   // AddressV
    case 8: Insert(s.words[0], value, 16, 0x70000); break;  // AddressW
    case 12:  // BorderColor
      s.words[5] = (s.words[5] & 0xFFFFFFFCu) | (value != 0 ? 1 : 0);
      break;
    case 16: SetFilter(s, value, true); break;   // MagFilter
    case 20: SetFilter(s, value, false); break;  // MinFilter
    case 24: Insert(s.words[3], value, 23, 0x1800000); break;  // MipFilter
    case 28:  // MipMapLodBias: a float, in the GPU's fixed point
      Insert(s.words[4],
             uint32_t(ToInt64(double(std::bit_cast<float>(value) * sc::MipMapLodBiasScale()))),
             12, 0x3FF000);
      break;
    case 32: SetMipLevel(s, value, true); break;  // MaxMipLevel
    case 36:  // MaxAnisotropy
      if ((s.words[4] & 0x800) || (s.words[4] & 0x400)) {
        Insert(s.words[3], sc::AnisotropyFilter(value), 25, 0xE000000);
      }
      s.max_anisotropy = uint8_t(value);
      break;
    case 40: SetZFilter(s, value, 0); break;  // MagFilterZ
    case 44: SetZFilter(s, value, 1); break;  // MinFilterZ
    case 48: SetZFilter(s, value, 2); break;  // SeparateZFilterEnable
    case 52: SetMipLevel(s, value, false); break;  // MinMipLevel
    case 56: Insert(s.words[5], value, 3, 0x18); break;  // TrilinearThreshold
    case 60:  // AnisotropyBias
      Insert(s.words[5],
             uint32_t(ToInt64(double(std::bit_cast<float>(value) * sc::AnisotropyBiasScale()))),
             5, 0x1E0);
      break;
    case 64: Insert(s.words[4], value, 22, 0x7C00000); break;    // HGradientExpBias
    case 68: Insert(s.words[4], value, 27, 0xF8000000u); break;  // VGradientExpBias
    case 72: Insert(s.words[5], value, 2, 0x4); break;           // WhiteBorderColorW
    case 76: Insert(s.words[1], value == 0 ? 1 : 0, 11, 0x800); break;  // PointBorderEnable
    default: break;
  }
}

void ApplyTexture(Stage& s, uint32_t texture) {
  s.texture = texture;
  if (!texture) {
    return;  // the descriptor stays
  }
  // The texture object's fetch words (DeviceTexture's +28 to +48: fetch0,
  // base_address, fetch2, fetch3, mip_levels, mip_address), translated once.
  uint32_t t[6];
  guest::LoadWords(texture + 28, 6, t);
  auto physical = [](uint32_t address) {
    return ((((address >> 20) & 0xFFF) + 512) & 0x1000) + (address & 0x1FFFFFFF);
  };
  const uint32_t mip = t[5];
  const uint32_t mip_address = ((((mip >> 20) & 0xFFF) + 512) & 0x1000) + (mip & 0x1FFFFE00);
  const uint32_t levels = t[4];
  uint32_t* w = s.words;
  w[2] = t[2];
  w[0] = (w[0] & 0x3FFC00) | (t[0] & ~0x3FFC00u);  // the clamps kept
  w[5] = (w[5] & 0x1FF) | (mip_address & ~0x1FFu);
  uint32_t max_level = s.max_mip;
  if (((levels >> 2) & 0xF) > max_level) {
    max_level = (levels >> 2) & 0xF;
  }
  uint32_t word4 = (w[4] & 0xFFFFFC03u) | (levels & 0x3FC);
  w[3] = (w[3] & 0x7FF80000) | (t[3] & ~0x7FF80000u);  // the filters kept
  w[1] = (w[1] & 0x800) | (physical(t[1]) & ~0x800u);
  word4 = (std::rotl(max_level, 2) & 0x3C) | (word4 & ~0x3Cu);
  uint32_t min_level = s.min_mip;
  if (((levels >> 6) & 0xF) < min_level) {
    min_level = (levels >> 6) & 0xF;
  }
  w[4] = (std::rotl(min_level, 6) & 0x3C0) | (word4 & ~0x3C0u);
}

}  // namespace

void SetUpStages() {
  g_stages_set_up = true;
  for (uint32_t stage = 0; stage < kStages; stage++) {
    for (uint32_t state = 0; state < 80; state += 4) {
      ApplySamplerState(g_stages[stage], state,
                        guest::LoadU32(0x82638D78 + 3 * state + 8));
    }
    ApplyTexture(g_stages[stage], 0);
  }
}

void TextureFetchWords(uint32_t stage, uint32_t texture, uint32_t out[6]) {
  if (!g_stages_set_up) {
    SetUpStages();
  }
  Stage s = g_stages[stage < kStages ? stage : 0];
  ApplyTexture(s, texture);
  // The last two words stored as one: the texture cache's key reads them
  // back at once with an 8-byte load, which waited for two 4-byte stores to
  // reach the cache (no store forwarding from two stores to one load).
  std::memcpy(out, s.words, 16);
  const uint64_t tail = uint64_t(s.words[5]) << 32 | s.words[4];
  std::memcpy(out + 4, &tail, 8);
}

void SetSamplerState(uint32_t stage, uint32_t state, uint32_t value) {
  if (!g_stages_set_up) {
    SetUpStages();
  }
  if (stage < kStages) {
    ApplySamplerState(g_stages[stage], state, value);
  }
}

void SetRenderTarget(uint32_t index, uint32_t surface) {
  if (index > 3) {
    return;
  }
  g_targets.color[index] = surface;
  if (index == 0 && (surface || g_targets.depth)) {
    Whole();
  }
}

void SetDepthTarget(uint32_t surface) {
  g_targets.depth = surface;
  if (surface && !g_targets.color[0]) {
    Whole();
  }
}

void BeginTiling(uint32_t width, uint32_t height, float clear) {
  TilingBegun(width, height, clear);
}

void EndTiling(uint32_t flags, uint32_t destination, float clear) {
  TilingEnded(flags, destination, clear);
}

Targets g_saved_targets;

void SaveTargets() { g_saved_targets = g_targets; }

void RestoreTargets() {
  // As the handler puts back each render target, the depth surface, then
  // the viewport (binding target 0 makes them whole first).
  for (uint32_t i = 0; i < 4; i++) {
    SetRenderTarget(i, g_saved_targets.color[i]);
  }
  SetDepthTarget(g_saved_targets.depth);
  g_targets.viewport = g_saved_targets.viewport;
}

void SetViewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height, float min_z,
                 float max_z) {
  g_targets.viewport = {x, y, width, height, min_z, max_z};
}

void SetScissorRect(int32_t left, int32_t top, int32_t right, int32_t bottom) {
  g_states.scissor[0] = left;
  g_states.scissor[1] = top;
  g_states.scissor[2] = right;
  g_states.scissor[3] = bottom;
}

void SetBlendControl(uint32_t target, uint32_t value) {
  if (target < 4) {
    g_states.blend[target] = Decode(value);
  }
}

void SetRenderState(uint32_t state, uint32_t value) {
  RenderStates& s = g_states;
  switch (state) {
    case 40:  // ZEnable
      s.z_enable = value != 0;
      break;
    case 44:  // ZFunc: the GPU's compare numbers, gpu::CompareOp's
      s.z_func = gpu::CompareOp(value & 7);
      break;
    case 48:  // ZWriteEnable
      s.z_write = value != 0;
      break;
    case 56:  // CullMode: bit 0 cull front faces, 1 back faces, 2 front is clockwise
      s.cull = gpu::CullMode(value & 3);
      s.front_clockwise = (value & 4) != 0;
      break;
    case 60:  // AlphaBlendEnable
      g_blend_enable = value != 0;
      StoreBlends(CurrentBlend());
      break;
    case 64:  // SeparateAlphaBlendEnable
      g_separate_alpha = value != 0;
      StoreBlends(CurrentBlend());
      break;
    case 68:  // BlendFactor: a D3DCOLOR (ARGB)
      s.blend_constants[0] = float(value >> 16 & 0xFF) / 255.0f;
      s.blend_constants[1] = float(value >> 8 & 0xFF) / 255.0f;
      s.blend_constants[2] = float(value & 0xFF) / 255.0f;
      s.blend_constants[3] = float(value >> 24 & 0xFF) / 255.0f;
      break;
    case 72:  // SrcBlend
    case 76:  // DestBlend
    case 80:  // BlendOp
      SetField(value, state == 72 ? 0 : state == 76 ? 8 : 5,
               state == 72 ? 0x1F : state == 76 ? 0x1F00 : 0xE0);
      if (g_blend_enable) {
        StoreBlends(CurrentBlend());
      }
      break;
    case 84:  // SrcBlendAlpha
    case 88:  // DestBlendAlpha
    case 92:  // BlendOpAlpha
      SetField(value, state == 84 ? 16 : state == 88 ? 24 : 21,
               state == 84 ? 0x1F0000 : state == 88 ? 0x1F000000 : 0xE00000);
      if (g_blend_enable && g_separate_alpha) {
        StoreBlends(g_blend_fields);
      }
      break;
    case 96:  // AlphaTestEnable
      s.alpha_test = value != 0;
      break;
    case 100:  // AlphaRef: 0-255
      s.alpha_ref = float(double(value)) * (1.0f / 255.0f);
      break;
    case 104:  // AlphaFunc
      s.alpha_func = gpu::CompareOp(value & 7);
      break;
    case 200:  // ScissorTestEnable
      s.scissor_enable = value != 0;
      break;
    case 204:  // SlopeScaleDepthBias: a float, in 1/16 pixel units on the GPU
      s.depth_bias_slope = Float(value) * 16.0f;
      break;
    case 208:  // DepthBias: a float
      s.depth_bias_constant = Float(value);
      break;
    case 212:  // ColorWriteEnable, 1, 2, 3
    case 216:
    case 220:
    case 224:
      s.color_write[(state - 212) / 4] = value & 0xF;
      break;
    case 304:  // ViewportEnable
      s.viewport_enable = value != 0;
      break;
    case 324:  // HalfPixelOffset
      s.half_pixel_offset = value != 0;
      break;
    case 328:  // PrimitiveResetEnable
      s.primitive_restart = value != 0;
      break;
    default:
      // The rest change nothing the renderer draws with: fill mode, stencil
      // (not drawn), clip planes, points, multisample mask, tessellation,
      // texture wraps (the sampler states'), high-precision blend (one
      // target format either way), the guard bands, HiStencil, the present
      // interval.
      break;
  }
}

}  // namespace render
