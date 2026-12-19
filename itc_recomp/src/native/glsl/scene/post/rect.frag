// A screen rectangle (the primitive drawer's pixel shader 2: the race's
// view copied over the screen one to one, the original's upscale of its
// 1024x576 view; the menus' frame): tx0 times the vertex color.
//
// Written by hand over draws/post/post.h's contract; not a port of the
// game's shader. Defines (--ui_sprite_filter, as the drawer's shader takes
// it):
//   SHARP_BILINEAR  each texel flat, its edges blended over one screen pixel
//                   where the texture is magnified
//   BICUBIC         Catmull-Rom, from nine bilinear fetches
// (neither: the sampler as given).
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

vec4 fetch(vec2 uv, vec2 size) {
  return reader_scaled(texture(sampler2DArray(tx0, tx0_sampler),
                               vec3(uv + kTexelRounding / size, 0.0)), 0);
}

vec4 sample_rect(vec2 uv) {
  vec2 size = vec2(textureSize(sampler2DArray(tx0, tx0_sampler), 0).xy);
#if defined(SHARP_BILINEAR)
  vec2 p = uv * size;
  vec2 seam = floor(p + 0.5);
  // Texels a screen pixel; 1 or more (not magnified) leaves the coordinate.
  vec2 w = clamp(fwidth(p), vec2(1e-5), vec2(1.0));
  p = seam + clamp((p - seam) / w, -0.5, 0.5);
  return fetch(p / size, size);
#elif defined(BICUBIC)
  vec2 p = uv * size;
  vec2 p1 = floor(p - 0.5) + 0.5;
  vec2 f = p - p1;
  // The four taps' weights along each axis.
  vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
  vec2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
  vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
  vec2 w3 = f * f * (-0.5 + 0.5 * f);
  // The middle two taps as one bilinear fetch between them.
  vec2 w12 = w1 + w2;
  vec2 at0 = (p1 - 1.0) / size, at3 = (p1 + 2.0) / size, at12 = (p1 + w2 / w12) / size;
  vec2 xs[3] = vec2[3](vec2(at0.x, w0.x), vec2(at12.x, w12.x), vec2(at3.x, w3.x));
  vec2 ys[3] = vec2[3](vec2(at0.y, w0.y), vec2(at12.y, w12.y), vec2(at3.y, w3.y));
  vec4 sum = vec4(0.0);
  for (int y = 0; y < 3; y++) {
    for (int x = 0; x < 3; x++) {
      sum += fetch(vec2(xs[x].x, ys[y].x), size) * (xs[x].y * ys[y].y);
    }
  }
  // Catmull-Rom overshoots at sharp edges (the frame copies' colors may be
  // above 1: only the alpha capped there).
  sum = max(sum, vec4(0.0));
  sum.a = min(sum.a, 1.0);
  return sum;
#else
  return fetch(uv, size);
#endif
}

void main() {
  out_color = sample_rect(in_uv.xy) * in_color;
}
