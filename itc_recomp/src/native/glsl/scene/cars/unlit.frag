// The car parts' unlit materials (docs/archived_docs/shader-rework.md, step 4: the cars),
// pixel stage: the vertex color, times a color texture if there is one.
// Written for our draws: the material (block 3, draws/cars/car.h) by its
// slots, the textures by binding (as cars/lit.frag's).
//
//   TX0_UV            color texture tx0 and its coordinates (uv0)
//   HAS_ModTexAlpha   the game shader scales tx0's alpha by ModTexAlpha.x
#version 450

layout(set = 1, binding = 3, std140) uniform CarMaterial { vec4 car_material[CARS_MATERIAL_SLOTS]; };

#if TEXTURE_COUNT > 0
layout(set = 3, binding = 0) uniform TEXTURE0_TYPE t0;
layout(set = 3, binding = TEXTURE_COUNT + 0) uniform sampler s0;
#endif
#if TEXTURE_COUNT > 1
#error "at most 1 texture"
#endif

#define sample_2d(name, uv) \
  texture(sampler2DArray(name##_VIEW, name##_SAMPLER), vec3((uv), float(name##_LAYER)))

layout(location = 3) in vec4 v_color;
layout(location = 4) in vec4 v_uv01;
layout(location = 7) flat in uvec2 v_layers;

#define uv0 v_uv01.xy

layout(location = 0) out vec4 out_color;

bool alpha_test(float alpha) {
  uint function = uint(car_material[CARS_MATERIAL_ALPHA_TEST].x) & 7u;
  float reference = car_material[CARS_MATERIAL_ALPHA_TEST].y;
  return (alpha < reference && (function & 1u) != 0u) ||
         (alpha == reference && (function & 2u) != 0u) ||
         (alpha > reference && (function & 4u) != 0u);
}

void main() {
  vec4 color = v_color;
#ifdef TX0_UV
  vec4 texel = sample_2d(tx0, TX0_UV);
  color.rgb *= texel.rgb;
#ifdef HAS_ModTexAlpha
  color.a *= texel.a * car_material[CARS_MATERIAL_MOD_TEX_ALPHA].x;
#else
  color.a *= texel.a;
#endif
#endif
  color.a = clamp(color.a, 0.0, 1.0);

  if (!alpha_test(color.a)) discard;
  out_color = color;
}
