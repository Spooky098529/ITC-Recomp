// The course's vertex-colored surfaces with a world position and normal
// (docs/archived_docs/shader-rework.md, step 3: the kind "vertex_color_world"). See
// course_vertex_color_world.vert.
//
// A base texture (texture 0) and, with TWO_TEXTURES, a detail (texture 1)
// over it, each scaled by its ModTexAlpha component and shaded by the
// vertex color (the group's layer arrays, or a lone material's own
// textures at layer 0). On top, one of:
//   ENV_CUBE      a reflection from a cube map, by MatParam.y, where the
//                 detail doesn't cover it (pairs 2021-2026)
//   POINT_LIGHTS  the course's four point lights, diffuse only, added to
//                 the shade (pairs 2036 and 2043)
// The material's switches, as defines (one SPIR-V per variant):
//   DETAIL_ADD or DETAIL_BLEND   the detail added over the base by its
//                                coverage, or blended over it
//   SHADE_BASE, SHADE_DETAIL, SHADE_RESULT   what the shade multiplies:
//                                the base, the detail, the result (any set)
//   VERTEX_ALPHA                 the vertex alpha scales the detail's
//                                coverage (the alpha with the base alone)
//   TWO_TEXTURES                 the detail is there
// The pairs: 2021 DETAIL_ADD VERTEX_ALPHA SHADE_BASE ENV_CUBE;
// 2022 DETAIL_BLEND VERTEX_ALPHA SHADE_RESULT ENV_CUBE;
// 2023 DETAIL_BLEND VERTEX_ALPHA SHADE_DETAIL SHADE_RESULT ENV_CUBE;
// 2024 DETAIL_ADD VERTEX_ALPHA ENV_CUBE;
// 2025 DETAIL_BLEND VERTEX_ALPHA SHADE_DETAIL ENV_CUBE;
// 2026 DETAIL_BLEND VERTEX_ALPHA ENV_CUBE;
// 2027 VERTEX_ALPHA SHADE_RESULT ENV_CUBE (one texture);
// 2035 and 2042 SHADE_RESULT POINT_LIGHTS (one texture);
// 2036 and 2043 DETAIL_ADD SHADE_BASE POINT_LIGHTS;
// 2037 and 2044 DETAIL_BLEND SHADE_RESULT POINT_LIGHTS;
// 2038 and 2045 DETAIL_BLEND SHADE_DETAIL SHADE_RESULT POINT_LIGHTS;
// 2040 and 2047 DETAIL_BLEND SHADE_DETAIL POINT_LIGHTS.
#version 450

#if defined(TWO_TEXTURES) && defined(DETAIL_ADD) == defined(DETAIL_BLEND)
#error "define one of DETAIL_ADD and DETAIL_BLEND"
#endif
#if defined(ENV_CUBE) && defined(POINT_LIGHTS)
#error "ENV_CUBE and POINT_LIGHTS are separate programs"
#endif

// --- Blocks (draws/course.h; set 1) ---
// Block 0: the pass. 8 the eye (xyz), 10 the flags (x: the projection
// textures are on, 1 or 0), 11 the color scale (x).
layout(set = 1, binding = 0, std140) uniform CoursePass {
  vec4 slots[COURSE_PASS_SLOTS];
} pass_block;
// Block 2: the lights. The game's pixel constants c5-c62 at slot c - 5.
layout(set = 1, binding = 2, std140) uniform CourseLights {
  vec4 slots[COURSE_LIGHTS_SLOTS];
} lights_block;
// Block 3: the material. 2 MatParam (y: the reflection's strength),
// 5 ModTexAlpha (x the base's scale, y the detail's), 7 the alpha test
// (x the compare function, gpu::CompareOp, 7 always passing; y the
// reference, 0-1).
layout(set = 1, binding = 3, std140) uniform CourseMaterial {
  vec4 slots[COURSE_MATERIAL_SLOTS];
} material_block;

const int kPassEye = 8;
const int kPassFlags = 10;
const int kPassColorScale = COURSE_PASS_COLOR_SCALE;
const int kMaterialParam = 2;
const int kMaterialTextureScale = 5;
const int kMaterialAlphaTest = 7;
// The four point lights' slots (the light i at + i).
const int kLightPosition = 3;      // c8: xyz
const int kLightFalloff = 11;      // c16: 1 / (x*d^2 + y*d + z)
const int kLightSpotDirection = 19;  // c24: xyz, toward where it points
const int kLightSpotCone = 27;     // c32: full inside the cosine x, (cosine - y) * z outside
const int kLightColor = 42;        // c47: rgb, w over 0.5 when the light is on

// --- Textures (set 3: the views, then a sampler for each) ---
#ifdef TWO_TEXTURES
layout(set = 3, binding = 0) uniform texture2DArray base_texture;    // stage 0
layout(set = 3, binding = 1) uniform texture2DArray detail_texture;  // stage 1
#ifdef ENV_CUBE
layout(set = 3, binding = 2) uniform textureCube environment_texture;  // stage 6
layout(set = 3, binding = 3) uniform sampler base_sampler;
layout(set = 3, binding = 4) uniform sampler detail_sampler;
layout(set = 3, binding = 5) uniform sampler environment_sampler;
#else
layout(set = 3, binding = 2) uniform sampler base_sampler;
layout(set = 3, binding = 3) uniform sampler detail_sampler;
#endif
#else
layout(set = 3, binding = 0) uniform texture2DArray base_texture;    // stage 0
#ifdef ENV_CUBE
layout(set = 3, binding = 1) uniform textureCube environment_texture;  // stage 6
layout(set = 3, binding = 2) uniform sampler base_sampler;
layout(set = 3, binding = 3) uniform sampler environment_sampler;
#else
layout(set = 3, binding = 1) uniform sampler base_sampler;
#endif
#endif

// --- From the vertex stage ---
layout(location = 0) in vec3 world_position;
layout(location = 1) in vec3 world_normal;
layout(location = 2) in vec4 uvs;  // xy the base's, zw the detail's
layout(location = 3) in vec4 vertex_color;
layout(location = 4) flat in uvec2 layers;

layout(location = 0) out vec4 out_color;

// A direction of length 1; a zero one stays 0.
vec3 unit(vec3 v) {
  float length_squared = dot(v, v);
  return length_squared > 0.0 ? v * inversesqrt(length_squared) : vec3(0.0);
}

// A color times a factor where 0 times anything is 0, even an infinite
// factor (a light's falloff at its own position).
vec3 scaled(vec3 color, float factor) {
  if (factor == 0.0) return vec3(0.0);
  return mix(color * factor, vec3(0.0), equal(color, vec3(0.0)));
}

#ifdef POINT_LIGHTS
// The diffuse light the four point lights give the point.
vec3 point_lights(vec3 position, vec3 normal) {
  vec3 light = vec3(0.0);
  for (int i = 0; i < 4; i++) {
    vec4 color = lights_block.slots[kLightColor + i];
    if (color.w <= 0.5) continue;
    vec3 to_light = lights_block.slots[kLightPosition + i].xyz - position;
    float distance2 = dot(to_light, to_light);
    vec3 direction = to_light * inversesqrt(distance2);
    vec3 falloff = lights_block.slots[kLightFalloff + i].xyz;
    float attenuation =
        1.0 / (falloff.x * distance2 + falloff.y * sqrt(distance2) + falloff.z);
    vec4 cone = lights_block.slots[kLightSpotCone + i];
    float cosine = dot(direction, lights_block.slots[kLightSpotDirection + i].xyz);
    float spot = cosine > cone.x ? 1.0 : (cosine - cone.y) * cone.z;
    if (spot <= 0.0) continue;
    vec3 diffuse = scaled(color.rgb, max(dot(normal, direction), 0.0));
    light += scaled(diffuse, spot * attenuation);
  }
  return light;
}
#endif

bool alpha_test_passes(float alpha) {
  vec4 test = material_block.slots[kMaterialAlphaTest];
  uint function = uint(test.x) & 7u;
  float reference = test.y;
  if (function == 7u) return true;
  // gpu::CompareOp's bits: 1 less, 2 equal, 4 greater.
  return (alpha < reference && (function & 1u) != 0u) ||
         (alpha == reference && (function & 2u) != 0u) ||
         (alpha > reference && (function & 4u) != 0u);
}

void main() {
  vec3 normal = unit(world_normal);
  vec3 shade = vertex_color.rgb;
#ifdef POINT_LIGHTS
  shade += point_lights(world_position, normal);
#endif

  // The surface: the base, the detail over it.
  vec2 texture_scale = material_block.slots[kMaterialTextureScale].xy;
  vec4 base = texture(sampler2DArray(base_texture, base_sampler), vec3(uvs.xy, float(layers.x)));
  vec3 color = base.rgb * texture_scale.x;
#ifdef SHADE_BASE
  color *= shade;
#endif
#ifdef TWO_TEXTURES
  vec4 detail =
      texture(sampler2DArray(detail_texture, detail_sampler), vec3(uvs.zw, float(layers.y)));
  vec3 detail_color = detail.rgb * texture_scale.y;
#ifdef SHADE_DETAIL
  detail_color *= shade;
#endif
#ifdef VERTEX_ALPHA
  float coverage = detail.a * vertex_color.a;
#else
  float coverage = detail.a;
#endif
#ifdef DETAIL_ADD
  color += detail_color * coverage;
#else
  color = mix(color, detail_color, coverage);
#endif
  // The alpha is the two textures' alphas, unscaled by the vertex's.
  float alpha = clamp(base.a + detail.a, 0.0, 1.0);
#else
  // The base alone: nothing covers the reflection; the vertex alpha scales
  // the alpha.
  vec4 detail = vec4(0.0);
#ifdef VERTEX_ALPHA
  float alpha = clamp(base.a * vertex_color.a, 0.0, 1.0);
#else
  float alpha = clamp(base.a, 0.0, 1.0);
#endif
#endif
#ifdef SHADE_RESULT
  color *= shade;
#endif

#ifdef ENV_CUBE
  // The reflection of the eye's direction about the normal, where the
  // detail leaves the surface uncovered.
  vec3 to_eye = normalize(pass_block.slots[kPassEye].xyz - world_position);
  vec3 reflection = 2.0 * dot(to_eye, normal) * normal - to_eye;
  vec3 environment = texture(samplerCube(environment_texture, environment_sampler), reflection).rgb;
  color += environment * material_block.slots[kMaterialParam].y * (1.0 - detail.a);
#endif

  // With the projection textures on, the pass draws no negative colors.
  if (pass_block.slots[kPassFlags].x != 0.0) color = max(color, vec3(0.0));

  if (!alpha_test_passes(alpha)) discard;
  out_color = vec4(color, alpha) * pass_block.slots[kPassColorScale].x;
}
