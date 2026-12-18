// The glow added over the view (the game's pair 21): tx0 (the game's
// sampler stage 0) times the vertex color, exposed when kParam0.w (its
// exposure) is over 0 (scaled so its brightest channel m becomes
// 1 - exp(-m * exposure)), added to tx2 (stage 2). Alpha 1.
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

// Bindings 0 and 1: the game's stages 0 and 2 (native/scene/post.cpp).
layout(set = 3, binding = 0) uniform texture2DArray tx0;
layout(set = 3, binding = 1) uniform texture2DArray tx2;
layout(set = 3, binding = 2) uniform sampler tx0_sampler;
layout(set = 3, binding = 3) uniform sampler tx2_sampler;

layout(location = 0) in vec4 in_uv;
layout(location = 1) in vec4 in_color;

layout(location = 0) out vec4 out_color;

void main() {
  vec2 uv = in_uv.xy;
  vec2 r0 = kTexelRounding / vec2(textureSize(sampler2DArray(tx0, tx0_sampler), 0).xy);
  vec2 r2 = kTexelRounding / vec2(textureSize(sampler2DArray(tx2, tx2_sampler), 0).xy);
  vec3 glow = reader_scaled(texture(sampler2DArray(tx0, tx0_sampler), vec3(uv + r0, 0.0)), 0).rgb *
              in_color.rgb;
  float exposure = slots[kParam0].w;
  if (exposure > 1e-9) {
    float brightest = max(max(glow.r, glow.g), glow.b);
    glow *= (1.0 - exp(-brightest * exposure)) / brightest;
  }
  vec3 scene = reader_scaled(texture(sampler2DArray(tx2, tx2_sampler), vec3(uv + r2, 0.0)), 1).rgb;
  out_color = vec4(scene + glow, 1.0);
}
