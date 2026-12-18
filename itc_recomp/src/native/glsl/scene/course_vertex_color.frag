// See course_vertex_color.vert. The surface: tx0 at UV0 scaled by
// ModTexAlpha.x, an optional tx1 at UV1 (scaled by ModTexAlpha.y) added or
// blended over it by its coverage, shaded by the vertex color.
//
// Written by hand over draws/course.h's contract; not a port of the game's
// shader. Defines (each a material's own, fixed for a merged group):
//   TWO_TEXTURES  tx1 is there (binding 1; the samplers follow the views)
//   DETAIL_ADD    tx1 is added over tx0 by its coverage (with TWO_TEXTURES)
//   DETAIL_BLEND  tx1 is blended over tx0 by its coverage (with TWO_TEXTURES)
//   VERTEX_ALPHA  the vertex alpha scales tx1's coverage, or with tx0 alone
//                 the alpha
//   SHADE_BASE    the vertex color multiplies tx0's color
//   SHADE_DETAIL  the vertex color multiplies tx1's color
//   SHADE_RESULT  the vertex color multiplies the result
#version 450

// --- blocks (draws/course.h; set 1, std140 arrays of vec4) ---
// Block 0: the pass.
const int kPassFlags = 10;       // x: the projection textures are on (0 or 1)
const int kPassColorScale = COURSE_PASS_COLOR_SCALE;  // x: the target's factor on the color
const int kPassSlots = COURSE_PASS_SLOTS;
layout(set = 1, binding = 0, std140) uniform CoursePass { vec4 pass_slots[kPassSlots]; };
// Block 3: the material.
const int kMaterialModTexAlpha = 5;  // x tx0's factor, y tx1's
const int kMaterialAlphaTest = 7;    // x the compare function (gpu::CompareOp), y the reference
const int kMaterialSlots = COURSE_MATERIAL_SLOTS;
layout(set = 1, binding = 3, std140) uniform CourseMaterial {
  vec4 material_slots[kMaterialSlots];
};

// --- textures (set 3: the views, then a sampler each in the same order) ---
// Both are layer class arrays, read at the vertex's layers.
#ifdef TWO_TEXTURES
layout(set = 3, binding = 0) uniform texture2DArray tx0;
layout(set = 3, binding = 1) uniform texture2DArray tx1;
layout(set = 3, binding = 2) uniform sampler tx0_sampler;
layout(set = 3, binding = 3) uniform sampler tx1_sampler;
#else
layout(set = 3, binding = 0) uniform texture2DArray tx0;
layout(set = 3, binding = 1) uniform sampler tx0_sampler;
#endif

layout(location = 0) in vec4 in_color;
layout(location = 1) in vec4 in_uv;  // xy UV0, zw UV1
layout(location = 2) flat in uvec2 in_layers;

layout(location = 0) out vec4 out_color;

// Whether alpha passes the material's test (function 7: always; the bits
// 1 less, 2 equal, 4 greater; 5 not equal).
bool AlphaTestPasses(float alpha) {
  uint function = uint(material_slots[kMaterialAlphaTest].x) & 7u;
  float reference = material_slots[kMaterialAlphaTest].y;
  if (function == 7u) return true;
  if (function == 5u) return alpha != reference;
  return (alpha < reference && (function & 1u) != 0u) ||
         (alpha == reference && (function & 2u) != 0u) ||
         (alpha > reference && (function & 4u) != 0u);
}

void main() {
  vec3 shade = in_color.rgb;
  vec2 factors = material_slots[kMaterialModTexAlpha].xy;
#ifdef VERTEX_ALPHA
  float alpha_scale = in_color.a;
#else
  float alpha_scale = 1.0;
#endif

  vec4 base = texture(sampler2DArray(tx0, tx0_sampler), vec3(in_uv.xy, float(in_layers.x)));
  vec3 color = base.rgb * factors.x;
#ifdef SHADE_BASE
  color *= shade;
#endif

#ifdef TWO_TEXTURES
  vec4 detail = texture(sampler2DArray(tx1, tx1_sampler), vec3(in_uv.zw, float(in_layers.y)));
  vec3 detail_color = detail.rgb * factors.y;
#ifdef SHADE_DETAIL
  detail_color *= shade;
#endif
  float coverage = detail.a * alpha_scale;
#if defined(DETAIL_ADD)
  color += detail_color * coverage;
#elif defined(DETAIL_BLEND)
  color = mix(color, detail_color, coverage);
#endif
  // The alpha is both textures' (the vertex alpha only weighs the detail).
  float alpha = clamp(base.a + detail.a, 0.0, 1.0);
#else
  float alpha = clamp(base.a * alpha_scale, 0.0, 1.0);
#endif

#ifdef SHADE_RESULT
  color *= shade;
#endif
  if (pass_slots[kPassFlags].x != 0.0) color = max(color, vec3(0.0));

  if (!AlphaTestPasses(alpha)) discard;
  out_color = vec4(color, alpha) * pass_slots[kPassColorScale].x;
}
