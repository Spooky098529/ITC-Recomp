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
#version 450

#if defined(TEXTURED) || defined(FONT_CHANNEL)
layout(set = 3, binding = 0) uniform texture2DArray tx0;
layout(set = 3, binding = 1) uniform sampler tx0_sampler;

// The game's fetches read 1.5/1024 of a texel right and down of the
// coordinates (its rounding offset).
vec4 Sample(vec2 uv) {
  vec2 size = vec2(textureSize(sampler2DArray(tx0, tx0_sampler), 0).xy);
  return texture(sampler2DArray(tx0, tx0_sampler), vec3(uv + 0.0014648438 / size, 0.0));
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
