// The glow's star lines merged (the game's pair 18): tx0-tx3 added, scaled
// by kParam0.y and the vertex color, the brightest channel held to
// kParam1.x. Alpha 1.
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

layout(set = 3, binding = 0) uniform texture2DArray tx0;
layout(set = 3, binding = 1) uniform texture2DArray tx1;
layout(set = 3, binding = 2) uniform texture2DArray tx2;
layout(set = 3, binding = 3) uniform texture2DArray tx3;
layout(set = 3, binding = 4) uniform sampler tx0_sampler;
layout(set = 3, binding = 5) uniform sampler tx1_sampler;
layout(set = 3, binding = 6) uniform sampler tx2_sampler;
layout(set = 3, binding = 7) uniform sampler tx3_sampler;

layout(location = 0) in vec4 in_uv;
layout(location = 1) in vec4 in_color;

layout(location = 0) out vec4 out_color;

// Scales a color down so its brightest channel is at most limit.
vec3 hold_brightest(vec3 color, float limit) {
  float brightest = max(max(color.r, color.g), color.b);
  return brightest > limit ? color * (limit / brightest) : color;
}

void main() {
  vec2 uv = in_uv.xy;
  vec2 r0 = kTexelRounding / vec2(textureSize(sampler2DArray(tx0, tx0_sampler), 0).xy);
  vec2 r1 = kTexelRounding / vec2(textureSize(sampler2DArray(tx1, tx1_sampler), 0).xy);
  vec2 r2 = kTexelRounding / vec2(textureSize(sampler2DArray(tx2, tx2_sampler), 0).xy);
  vec2 r3 = kTexelRounding / vec2(textureSize(sampler2DArray(tx3, tx3_sampler), 0).xy);
  vec3 glow = reader_scaled(texture(sampler2DArray(tx0, tx0_sampler), vec3(uv + r0, 0.0)), 0).rgb +
              reader_scaled(texture(sampler2DArray(tx1, tx1_sampler), vec3(uv + r1, 0.0)), 1).rgb +
              reader_scaled(texture(sampler2DArray(tx2, tx2_sampler), vec3(uv + r2, 0.0)), 2).rgb +
              reader_scaled(texture(sampler2DArray(tx3, tx3_sampler), vec3(uv + r3, 0.0)), 3).rgb;
  vec3 color = hold_brightest(glow * slots[kParam0].y * in_color.rgb, slots[kParam1].x);
  out_color = vec4(color, 1.0);
}
