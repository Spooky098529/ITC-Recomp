// The glow's star streak pass (the game's pair 17): 8 taps of tx0 at the
// offsets (slots kOffsets on) with per-channel weights (kWeights on), times
// the vertex color; the alpha is the vertex alpha.
//
// Written by hand over draws/post/post.h's contract; not a port of the
// game's shader.
#version 450

// --- blocks (draws/post/post.h; set 1, std140 arrays of vec4) ---
// Block 1: the draw's constants (post::slots).
const int kTexelSize = POST_SLOTS_TEXEL_SIZE;
const int kParam0 = POST_SLOTS_PARAM0;
const int kParam1 = POST_SLOTS_PARAM1;
layout(set = 1, binding = 1, std140) uniform PostDraw { vec4 slots[POST_SLOTS_SLOTS]; };
// Block 2: each texture's reader scale, a float a binding (the render
// thread's: 0 as stored; above 0 times it and clamped to 0-1; below 0
// times its negation; how our texture cache keeps a resolved image).
layout(set = 1, binding = 2, std140) uniform PostTextureScales { vec4 texture_scales[3]; };

// Every fetch the game's shaders make is offset by 1.5/1024 of a texel (the
// console's rounding).
const float kTexelRounding = 0.0014648438;

vec4 reader_scaled(vec4 texel, int binding) {
  float scale = texture_scales[binding >> 2][binding & 3];
  if (scale > 0.0) return clamp(texel * scale, 0.0, 1.0);
  if (scale < 0.0) return texel * -scale;
  return texel;
}

const int kOffsets = POST_SLOTS_OFFSETS;
const int kWeights = POST_SLOTS_WEIGHTS;

layout(set = 3, binding = 0) uniform texture2DArray tx0;
layout(set = 3, binding = 1) uniform sampler tx0_sampler;

layout(location = 0) in vec4 in_uv;
layout(location = 1) in vec4 in_color;

layout(location = 0) out vec4 out_color;

void main() {
  vec2 size = vec2(textureSize(sampler2DArray(tx0, tx0_sampler), 0).xy);
  vec3 sum = vec3(0.0);
  for (int k = 0; k < 8; k++) {
    vec2 at = in_uv.xy + slots[kOffsets + k].xy + kTexelRounding / size;
    sum += reader_scaled(texture(sampler2DArray(tx0, tx0_sampler), vec3(at, 0.0)), 0).rgb *
           slots[kWeights + k].rgb;
  }
  out_color = vec4(sum * in_color.rgb, in_color.a);
}
