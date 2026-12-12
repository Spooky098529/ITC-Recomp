// The game's 2D shaders (compiled at boot from HLSL): a texture (Texture),
// the vertex color, or both multiplied; or the vertex color with one of the
// texture's channels as the alpha (the font).
//   TEXTURE       the texture
//   VERTEX_COLOR  the vertex color
//   ALPHA_CHANNEL the texture channel (x, y, z or w) that, times the vertex
//                 alpha, is the alpha; the color is the vertex color's
#include "common.glsl"

// --ui_sprite_filter: 0 bilinear (the sampler as given), 1 sharp bilinear
// (each texel flat, its edges blended over one screen pixel where the
// texture is magnified), 2 bicubic (Catmull-Rom, from nine bilinear
// fetches). For filtered sprites: with a point sampler the fetches land on
// texels.
layout(constant_id = 12) const int UI_SPRITE_FILTER = 0;

vec4 sprite_sample(texture2DArray view, sampler s, uint stage, vec2 uv) {
  if (UI_SPRITE_FILTER == 0) {
    return xe_tfetch2d(view, s, stage, uv, vec2(kTexelRounding), 0.0, true);
  }
  if (UI_SPRITE_FILTER == 1) {
    vec2 size = vec2(textureSize(sampler2DArray(view, s), 0).xy);
    vec2 p = uv * size;
    vec2 seam = floor(p + 0.5);
    // Texels a screen pixel; 1 or more (not magnified) leaves the coordinate.
    vec2 w = clamp(fwidth(p), vec2(1e-5), vec2(1.0));
    p = seam + clamp((p - seam) / w, -0.5, 0.5);
    return xe_tfetch2d(view, s, stage, p / size, vec2(kTexelRounding), 0.0, true);
  }
  vec2 size = vec2(textureSize(sampler2DArray(view, s), 0).xy);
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
      sum += xe_tfetch2d(view, s, stage, vec2(xs[x].x, ys[y].x), vec2(kTexelRounding), 0.0,
                         true) * (xs[x].y * ys[y].y);
    }
  }
  // Catmull-Rom overshoots at sharp edges (the frame copies' colors may be
  // above 1: only the alpha capped there).
  sum = max(sum, vec4(0.0));
  sum.a = min(sum.a, 1.0);
  return sum;
}

layout(location = 0) in vec4 uv;
#ifdef VERTEX_COLOR
layout(location = 1) in vec4 v_color;
#endif

layout(location = 0) out vec4 out_color;

void main() {
#if defined(ALPHA_CHANNEL)
  float coverage = sprite_sample(Texture, uv.xy).ALPHA_CHANNEL;
  vec4 color = vec4(v_color.rgb, coverage * v_color.a);
#elif defined(TEXTURE) && defined(VERTEX_COLOR)
  vec4 color = sprite_sample(Texture, uv.xy) * v_color;
#elif defined(TEXTURE)
  vec4 color = sprite_sample(Texture, uv.xy);
#else
  vec4 color = v_color;
#endif
  if (!xe_alpha_test_passes(color.a)) discard;
  out_color = xe_color_output(color, 0);
}
