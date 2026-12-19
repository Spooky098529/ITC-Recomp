// The HUD's and UI movies' pixels (docs/shader-rework-step4-hud.md): the
// vertex color, times a texture or one of its channels.
//
// Written by hand over draws/ui/ui.h's contract; not a port of the game's
// shaders.
//
// Defines:
//   TEXTURED      the texture times the vertex color
//   FONT_CHANNEL  0-3: the font's: the vertex color, its alpha times that
//                 channel of the texture (the font's four pages, one a
//                 channel)
//   SHARP_BILINEAR, BICUBIC  with TEXTURED, --ui_sprite_filter's: each
//                 texel flat, its edges blended over one screen pixel where
//                 magnified; or Catmull-Rom from nine bilinear fetches (as
//                 post/rect.frag; neither: the sampler as given)
#version 450

#if defined(TEXTURED) || defined(FONT_CHANNEL)
layout(set = 3, binding = 0) uniform texture2DArray tx0;
layout(set = 3, binding = 1) uniform sampler tx0_sampler;

// The game's fetches read 1.5/1024 of a texel right and down of the
// coordinates (its rounding offset).
vec4 Fetch(vec2 uv, vec2 size) {
  return texture(sampler2DArray(tx0, tx0_sampler), vec3(uv + 0.0014648438 / size, 0.0));
}

vec4 Sample(vec2 uv) {
  vec2 size = vec2(textureSize(sampler2DArray(tx0, tx0_sampler), 0).xy);
#if defined(SHARP_BILINEAR)
  vec2 p = uv * size;
  vec2 seam = floor(p + 0.5);
  // Texels a screen pixel; 1 or more (not magnified) leaves the coordinate.
  vec2 w = clamp(fwidth(p), vec2(1e-5), vec2(1.0));
  p = seam + clamp((p - seam) / w, -0.5, 0.5);
  return Fetch(p / size, size);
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
      sum += Fetch(vec2(xs[x].x, ys[y].x), size) * (xs[x].y * ys[y].y);
    }
  }
  // Catmull-Rom overshoots at sharp edges: kept within 0-1.
  return clamp(sum, 0.0, 1.0);
#else
  return Fetch(uv, size);
#endif
}
#endif

layout(location = 0) in vec4 in_color;
layout(location = 1) in vec2 in_uv;

layout(location = 0) out vec4 out_color;

void main() {
#if defined(FONT_CHANNEL)
  out_color = vec4(in_color.rgb, Sample(in_uv)[FONT_CHANNEL] * in_color.a);
#elif defined(TEXTURED)
  out_color = Sample(in_uv) * in_color;
#else
  out_color = in_color;
#endif
}
