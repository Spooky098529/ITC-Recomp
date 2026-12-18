// The motion blur's composite (the game's pair 33): the velocity (tx1,
// stored as 0.5 + motion / 4 in x and y) scaled by kPostBlur.x and held
// within +-kPostBlur.y, three taps of the scene (tx0) along it at a third
// (weight 0.6), two thirds (0.3) and all of it (0.1); times kPostBlur.w,
// with alpha kPostBlur.z. Where the motion is too small (squared length up
// to kPostBlur2.x), 0.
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

const int kPostBlur = POST_SLOTS_POST_BLUR;
const int kPostBlur2 = POST_SLOTS_POST_BLUR2;

layout(set = 3, binding = 0) uniform texture2DArray tx0;
layout(set = 3, binding = 1) uniform texture2DArray tx1;
layout(set = 3, binding = 2) uniform sampler tx0_sampler;
layout(set = 3, binding = 3) uniform sampler tx1_sampler;

layout(location = 0) in vec4 in_uv;

layout(location = 0) out vec4 out_color;

void main() {
  vec4 blur = slots[kPostBlur];
  vec2 uv = in_uv.xy;
  vec2 r0 = kTexelRounding / vec2(textureSize(sampler2DArray(tx0, tx0_sampler), 0).xy);
  vec2 r1 = kTexelRounding / vec2(textureSize(sampler2DArray(tx1, tx1_sampler), 0).xy);
  vec2 stored = reader_scaled(texture(sampler2DArray(tx1, tx1_sampler), vec3(uv + r1, 0.0)), 1).xy;
  vec2 motion = vec2(stored.x * 2.0 - 1.0, 1.0 - stored.y * 2.0);
  const float kWeights[3] = float[](0.6, 0.3, 0.1);
  // Sampled at every pixel, so the texture level is defined, and used
  // where there's motion. Each tap's offset is held within +-kPostBlur.y.
  vec3 sum = vec3(0.0);
  for (int third = 0; third < 3; third++) {
    float along = (float(third) + 1.0) / 3.0;
    vec2 offset = clamp(motion * along * blur.x, -blur.y, blur.y);
    sum += reader_scaled(texture(sampler2DArray(tx0, tx0_sampler), vec3(uv + offset + r0, 0.0)),
                         0).rgb * kWeights[third];
  }
  bool moving = dot(motion, motion) > slots[kPostBlur2].x;
  out_color = moving ? vec4(sum * blur.w, blur.z) : vec4(0.0);
}
