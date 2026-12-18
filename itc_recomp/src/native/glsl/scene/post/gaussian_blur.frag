// One direction of a separable Gaussian blur (the game's pairs 22-25, 28
// and 29): TAPS taps of tx0 one texel (kTexelSize) apart, times the vertex
// color (the alpha isn't).
//
// Written by hand over draws/post/post.h's contract; not a port of the
// game's shader. Defines:
//   TAPS        5 or 9
//   HORIZONTAL  along x; otherwise along y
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

layout(set = 3, binding = 0) uniform texture2DArray tx0;
layout(set = 3, binding = 1) uniform sampler tx0_sampler;

layout(location = 0) in vec4 in_uv;
layout(location = 1) in vec4 in_color;

layout(location = 0) out vec4 out_color;

// The weights from the middle tap out.
#if TAPS == 5
const float kWeights[3] = float[](0.50262, 0.144201, 0.054489);
#elif TAPS == 9
const float kWeights[5] = float[](0.148946, 0.141682, 0.121947, 0.094972, 0.066926);
#endif

vec4 tap(vec2 uv, vec2 rounding) {
  return reader_scaled(texture(sampler2DArray(tx0, tx0_sampler), vec3(uv + rounding, 0.0)), 0);
}

void main() {
#ifdef HORIZONTAL
  vec2 step = vec2(slots[kTexelSize].x, 0.0);
#else
  vec2 step = vec2(0.0, slots[kTexelSize].y);
#endif
  vec2 rounding = kTexelRounding / vec2(textureSize(sampler2DArray(tx0, tx0_sampler), 0).xy);
  vec2 uv = in_uv.xy;
  vec4 sum = tap(uv, rounding) * kWeights[0];
  for (int k = 1; k < kWeights.length(); k++) {
    sum += (tap(uv + step * float(k), rounding) + tap(uv - step * float(k), rounding)) *
           kWeights[k];
  }
  out_color = vec4(sum.rgb * in_color.rgb, sum.a);
}
