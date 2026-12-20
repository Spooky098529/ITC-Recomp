// The car parts' lit materials (docs/archived_docs/shader-rework.md, step 4: the cars),
// pixel stage: ambient, diffuse and specular light from the directional and
// point lights, a color texture or two, and an optional environment map.
// Written for our draws: the scene (block 0: the view, the eye, the lights,
// the shadow map's values) and the material (block 3) by their
// draws/cars/car.h slots, the textures by binding. One compile for each of
// the game's car pixel shaders (systems/cars.py), its features as defines
// (the same as native/glsl/materials/variants.txt gives it):
//
//   TX0_UV, TX1_UV, TX2_UV  color textures tx0-tx2 and their coordinates
//       (uv0, uv1, uv2); with tx0 and tx1, tx1 is blended over tx0 by its
//       alpha
//   TX1_OVER          tx1 laid over tx0 as one layer over another (tx0's
//                     alpha at least the vertex alpha; the color divided by
//                     the layers' alpha, 0 under 0.001)
//   BASE_COLOR        tx0 over BaseColor by tx0's alpha (BASE_COLOR_OVER:
//                     the base color over tx0; BASE_ALPHA: the alpha is
//                     BaseColor's)
//   BTX0_UV           normal map btx0 along the tangent
//   NORMALIZE_NORMAL  the interpolated normal normalized
//   SPECULAR          highlights (SPTX0_UV: a specular map times
//                     MatSpecularColor; SPECULAR_FLOOR the smallest cosine;
//                     TWO_SIDED lit from both sides; BACKLIT_HIGHLIGHT each
//                     highlight times 1 - min(N.L, 0); REFLECTION_MASK
//                     refmasktx0's alpha moves the specular color toward 0.1
//                     and the reflection toward 0.7; FRESNEL the highlights
//                     and reflection times 0.2 + 0.8 (1 - N.V)^5;
//                     SPECULAR_ALPHA tx0's alpha scales them)
//   ENV_CUBE, ENV_SPHERE  a reflection from cubetx0 or spheretx0 by
//                     MatParam.y (SPHERE_NORMALIZE: the view direction
//                     normalized)
//   PROJTEX_CLAMP     no negative colors when UseProjTex is set
//   ALPHA_SATURATE    the alpha clamped to 0-1
//   SHADOW            directional light 0 through dlshd00 when UseProjTex is set
//   HAS_<constant>    the game shader has that constant (DLightDir,
//                     PntLightPos, ModTexAlpha): a kind of light it lacks
//                     isn't there
//   DIRECTIONAL_COUNT, POINT_COUNT  how many of each light it loops over
//
// Textures: TEXTURE_COUNT bindings t0, t1, ... (views; TEXTUREn_TYPE their
// type) and their samplers s0, s1, ...; each name the shader samples is
// <name>_VIEW, <name>_SAMPLER and <name>_LAYER (the vertex's layer for
// stages 0 and 1, the layer class arrays; else 0).
#version 450

// --- blocks (set 1; draws/cars/car.h) -------------------------------------------
layout(set = 1, binding = 0, std140) uniform CarScene { vec4 car_scene[CARS_SCENE_SLOTS]; };
layout(set = 1, binding = 3, std140) uniform CarMaterial { vec4 car_material[CARS_MATERIAL_SLOTS]; };

#define matView(i) car_scene[CARS_SCENE_VIEW + (i)]
#define EyePos car_scene[CARS_SCENE_EYE]
#define DLightDir(i) car_scene[5 + (i)]
#define PntLightPos(i) car_scene[8 + (i)]
#define PntLightAtten(i) car_scene[16 + (i)]
#define SpotLightDir(i) car_scene[24 + (i)]
#define SpotLightCone(i) car_scene[32 + (i)]
#define AmbientColor car_scene[40]
#define DLightColor(i) car_scene[41 + (i)]
#define DLightSpecularColor(i) car_scene[44 + (i)]
#define PntLightColor(i) car_scene[47 + (i)]
#define PntLightSpecularColor(i) car_scene[55 + (i)]
#define shadowMapSize car_scene[CARS_SCENE_SHADOW_MAP_SIZE]
#define UseProjTex (car_scene[CARS_SCENE_FLAGS].x != 0.0)
#define BaseColor car_material[CARS_MATERIAL_BASE_COLOR]
#define MatParam car_material[CARS_MATERIAL_MAT_PARAM]
#define MatAmbientDiffuse car_material[CARS_MATERIAL_MAT_AMBIENT_DIFFUSE]
#define MatSpecularColor car_material[CARS_MATERIAL_MAT_SPECULAR_COLOR]
#ifdef HAS_ModTexAlpha
#define TEXTURE_ALPHA_SCALE car_material[CARS_MATERIAL_MOD_TEX_ALPHA]
#else
#define TEXTURE_ALPHA_SCALE vec4(1.0)
#endif

// --- textures (set 3) -------------------------------------------------------------
#if TEXTURE_COUNT > 0
layout(set = 3, binding = 0) uniform TEXTURE0_TYPE t0;
#endif
#if TEXTURE_COUNT > 1
layout(set = 3, binding = 1) uniform TEXTURE1_TYPE t1;
#endif
#if TEXTURE_COUNT > 2
layout(set = 3, binding = 2) uniform TEXTURE2_TYPE t2;
#endif
#if TEXTURE_COUNT > 3
layout(set = 3, binding = 3) uniform TEXTURE3_TYPE t3;
#endif
#if TEXTURE_COUNT > 4
layout(set = 3, binding = 4) uniform TEXTURE4_TYPE t4;
#endif
#if TEXTURE_COUNT > 5
#error "at most 5 textures"
#endif
#if TEXTURE_COUNT > 0
layout(set = 3, binding = TEXTURE_COUNT + 0) uniform sampler s0;
#endif
#if TEXTURE_COUNT > 1
layout(set = 3, binding = TEXTURE_COUNT + 1) uniform sampler s1;
#endif
#if TEXTURE_COUNT > 2
layout(set = 3, binding = TEXTURE_COUNT + 2) uniform sampler s2;
#endif
#if TEXTURE_COUNT > 3
layout(set = 3, binding = TEXTURE_COUNT + 3) uniform sampler s3;
#endif
#if TEXTURE_COUNT > 4
layout(set = 3, binding = TEXTURE_COUNT + 4) uniform sampler s4;
#endif

#define sample_2d(name, uv) \
  texture(sampler2DArray(name##_VIEW, name##_SAMPLER), vec3((uv), float(name##_LAYER)))
#define sample_2d_level0(name, uv) \
  textureLod(sampler2DArray(name##_VIEW, name##_SAMPLER), vec3((uv), float(name##_LAYER)), 0.0)
#define sample_cube(name, direction) \
  texture(samplerCube(name##_VIEW, name##_SAMPLER), (direction))

// --- from the vertex stage (cars/part.vert) --------------------------------------
layout(location = 0) in vec3 v_world;
layout(location = 1) in vec3 v_normal;
layout(location = 2) in vec4 v_tangent;
layout(location = 3) in vec4 v_color;
layout(location = 4) in vec4 v_uv01;
layout(location = 5) in vec2 v_uv2;
layout(location = 6) in vec4 v_shadow;
layout(location = 7) flat in uvec2 v_layers;

#define uv0 v_uv01.xy
#define uv1 v_uv01.zw
#define uv2 v_uv2

layout(location = 0) out vec4 out_color;

// --- the game's lighting model -----------------------------------------------------
#ifndef SPECULAR_FLOOR
#define SPECULAR_FLOOR 1e-5
#endif
// pow(cosine, shininess), the cosine kept off 0 by the floor; log2(0) held
// at the most negative float, so a shininess of 0 still gives 1.
float specular_power(float cosine, float shininess) {
  float log_cosine = max(log2(max(cosine, SPECULAR_FLOOR)), -3.40282347e38);
  return exp2(shininess * log_cosine);
}

// Products where 0 times anything is 0, even infinity (a light's falloff or
// a highlight's power can be infinite; the console multiplies this way).
float times(float a, float b) { return (a == 0.0 || b == 0.0) ? 0.0 : a * b; }
vec3 scale_color(vec3 color, float factor) {
  if (factor == 0.0) return vec3(0.0);
  return mix(color * factor, vec3(0.0), equal(color, vec3(0.0)));
}
vec3 times(vec3 a, vec3 b) { return vec3(times(a.x, b.x), times(a.y, b.y), times(a.z, b.z)); }

// A light-space position as texture coordinates (y down) and depth, and
// whether it's inside the light's frustum.
bool in_light_frustum(vec4 coords, out vec2 uv, out float depth) {
  vec3 p = coords.xyz * (1.0 / coords.w);
  uv = vec2(p.x * 0.5 + 0.5, 1.0 - (p.y * 0.5 + 0.5));
  depth = p.z;
  return abs(p.x) < 1.0 && abs(p.y) < 1.0 && p.z < 1.0 && p.z > 0.0;
}

#ifdef SHADOW
// The shadow map's 16 taps, in texels around the point.
const vec2 kShadowTaps[16] = vec2[](
    vec2(0.460800, -2.403328), vec2(-0.708608, -0.888832), vec2(1.925120, -1.630208),
    vec2(0.791552, -2.091008), vec2(-0.936960, -0.435200), vec2(-1.236992, -1.226752),
    vec2(1.760256, -0.771072), vec2(-0.051200, 0.107520), vec2(-1.241088, 1.167360),
    vec2(-1.899520, -0.004096), vec2(0.662528, 0.181248), vec2(0.700416, 0.279552),
    vec2(0.431104, 0.830464), vec2(-1.482752, 2.145280), vec2(2.423808, 0.549888),
    vec2(0.555008, 1.526784));

// The share of taps whose stored depth is less than the point's: 1 outside
// the map. Read at level 0 (the map has one level, and its sampler the same
// filter both ways), so it can sit in UseProjTex's branch.
float shadow_taps(vec4 coords) {
  vec2 uv;
  float depth;
  bool inside = in_light_frustum(coords, uv, depth);
  float texel = 1.0 / shadowMapSize.x;
  float count = 0.0;
  for (int k = 0; k < 16; k++) {
    float stored = sample_2d_level0(dlshd00, uv + kShadowTaps[k] * texel).x;
    if (stored < depth) count += 1.0;
  }
  return inside ? count / 16.0 : 1.0;
}
#endif

// The surface at this pixel.
vec3 surface_normal() {
#ifdef BTX0_UV
  vec3 bump = sample_2d(btx0, BTX0_UV).xyz * 2.0 - 1.0;
  vec3 bitangent = cross(v_tangent.xyz, v_normal) * v_tangent.w;
  return normalize(bump.x * v_tangent.xyz + bump.y * bitangent + bump.z * v_normal);
#elif defined(NORMALIZE_NORMAL)
  return normalize(v_normal);
#else
  return v_normal;
#endif
}

// The surface's color (rgb) and opacity (a) before lighting.
vec4 surface_color() {
#if defined(TX0_UV) && defined(TX1_UV) && defined(TX1_OVER)
  vec4 base = sample_2d(tx0, TX0_UV), detail = sample_2d(tx1, TX1_UV);
  float base_alpha = max(base.a, v_color.a);
  float alpha = base_alpha + detail.a - base_alpha * detail.a;
  vec3 color = detail.rgb * detail.a + base.rgb * base_alpha * (1.0 - detail.a);
  return vec4(alpha > 0.001 ? color / alpha : vec3(0.0), alpha);
#elif defined(TX0_UV) && defined(TX1_UV)
  vec4 base = sample_2d(tx0, TX0_UV), detail = sample_2d(tx1, TX1_UV);
  float base_alpha = base.a * TEXTURE_ALPHA_SCALE.x, detail_alpha = detail.a * TEXTURE_ALPHA_SCALE.y;
  return vec4(mix(base.rgb, detail.rgb, detail_alpha),
              1.0 - (1.0 - base_alpha) * (1.0 - detail_alpha));
#elif defined(TX0_UV) && defined(BASE_COLOR)
  vec4 texel = sample_2d(tx0, TX0_UV);
  float alpha = texel.a * TEXTURE_ALPHA_SCALE.x;
#if defined(BASE_ALPHA) && defined(BASE_COLOR_OVER)
  return vec4(mix(texel.rgb, BaseColor.rgb, alpha), BaseColor.a);
#elif defined(BASE_ALPHA)
  return vec4(mix(BaseColor.rgb, texel.rgb, alpha), BaseColor.a);
#else
  return vec4(mix(BaseColor.rgb, texel.rgb, alpha), 1.0 - (1.0 - BaseColor.a) * (1.0 - alpha));
#endif
#elif defined(TX0_UV)
  vec4 texel = sample_2d(tx0, TX0_UV);
  return vec4(texel.rgb, texel.a * TEXTURE_ALPHA_SCALE.x);
#elif defined(TX1_UV)
  vec4 texel = sample_2d(tx1, TX1_UV);
  return vec4(texel.rgb, texel.a * TEXTURE_ALPHA_SCALE.y);
#elif defined(TX2_UV)
  vec4 texel = sample_2d(tx2, TX2_UV);
  return vec4(texel.rgb, texel.a * TEXTURE_ALPHA_SCALE.z);
#else
  return vec4(1.0);
#endif
}

#ifdef SPECULAR
float highlight_facing(vec3 normal, vec3 direction) {
#ifdef BACKLIT_HIGHLIGHT
  return 1.0 - min(dot(normal, direction), 0.0);
#else
  return 1.0;
#endif
}

float highlight_cosine(vec3 reflection, vec3 direction) {
#ifdef TWO_SIDED
  return abs(dot(reflection, direction));
#else
  return dot(reflection, direction);
#endif
}

float fresnel(vec3 normal, vec3 to_eye) {
#ifdef FRESNEL
  float facing = 1.0 - max(dot(to_eye, normal), 0.0);
  float square = facing * facing;
  return square * square * facing * 0.8 + 0.2;  // facing^5
#else
  return 1.0;
#endif
}

float reflection_mask() {
#ifdef REFLECTION_MASK
  return sample_2d(refmasktx0, REFLECTION_MASK).a;
#else
  return 0.0;
#endif
}

vec3 specular_color() {
#ifdef SPTX0_UV
  vec3 color = MatSpecularColor.rgb * sample_2d(sptx0, SPTX0_UV).rgb;
#else
  vec3 color = MatSpecularColor.rgb;
#endif
#ifdef REFLECTION_MASK
  color = mix(color, vec3(0.1), reflection_mask());
#endif
#ifdef SPECULAR_ALPHA
  color *= sample_2d(tx0, TX0_UV).a;
#endif
  return color;
}
#endif

float light_facing(float cosine) {
#ifdef TWO_SIDED
  return abs(cosine);
#else
  return max(cosine, 0.0);
#endif
}

struct Light {
  vec3 diffuse;
  vec3 specular;
};

Light gather_light(vec3 position, vec3 normal, vec3 reflection, float shadow, float view_factor) {
  Light light = Light(vec3(0.0), vec3(0.0));
#ifdef SPECULAR
  vec3 material_specular = specular_color() * view_factor;
#endif
#ifdef HAS_DLightDir
  for (int i = 0; i < DIRECTIONAL_COUNT; i++) {
    vec3 direction = DLightDir(i).xyz;  // toward the light
    float reach = i == 0 ? shadow : 1.0;
    vec3 diffuse = DLightColor(i).rgb * MatAmbientDiffuse.w * light_facing(dot(normal, direction));
    light.diffuse += scale_color(diffuse, reach);
#ifdef SPECULAR
    vec3 highlight = scale_color(DLightSpecularColor(i).rgb * material_specular,
                                 specular_power(highlight_cosine(reflection, direction), MatParam.x));
    highlight = scale_color(highlight, highlight_facing(normal, direction));
    light.specular += scale_color(highlight, reach);
#endif
  }
#endif
#ifdef HAS_PntLightPos
  for (int i = 0; i < POINT_COUNT; i++) {
    vec3 to_light = PntLightPos(i).xyz - position;
    float distance2 = dot(to_light, to_light);
    vec3 direction = to_light * inversesqrt(distance2);
    // 1 / (a d^2 + b d + c)
    vec3 falloff = PntLightAtten(i).xyz;
    float attenuation = 1.0 / (falloff.x * distance2 + falloff.y * sqrt(distance2) + falloff.z);
    // Full inside the cone's cosine x, fading by (cosine - y) z outside.
    vec4 cone = SpotLightCone(i);
    float cosine = dot(direction, SpotLightDir(i).xyz);
    float spot = cosine > cone.x ? 1.0 : (cosine - cone.y) * cone.z;
    if (spot > 0.0) {
      float strength = spot * attenuation;
      vec3 diffuse = scale_color(PntLightColor(i).rgb * MatAmbientDiffuse.w,
                                 light_facing(dot(normal, direction)));
      light.diffuse += scale_color(diffuse, strength);
#ifdef SPECULAR
      vec3 highlight = scale_color(PntLightSpecularColor(i).rgb * material_specular,
                                   specular_power(highlight_cosine(reflection, direction), MatParam.x));
      highlight = scale_color(highlight, highlight_facing(normal, direction));
      light.specular += scale_color(highlight, strength);
#endif
    }
  }
#endif
  return light;
}

#ifdef ENV_SPHERE
// A sphere map: the reflection in view space, onto the map's disc.
vec3 sphere_reflection(vec3 reflection) {
  vec3 view = reflection.x * matView(0).xyz + reflection.y * matView(1).xyz +
              reflection.z * matView(2).xyz;
#ifdef SPHERE_NORMALIZE
  view = normalize(view);
#endif
  vec3 r = vec3(-view.xy, 1.0 - view.z);
  vec2 uv = r.xy / (2.0 * length(r)) + 0.5;
  return sample_2d(spheretx0, uv).rgb;
}
#endif

bool alpha_test(float alpha) {
  uint function = uint(car_material[CARS_MATERIAL_ALPHA_TEST].x) & 7u;
  float reference = car_material[CARS_MATERIAL_ALPHA_TEST].y;
  // gpu::CompareOp: bit 0 less, bit 1 equal, bit 2 greater (7 always, 0 never).
  return (alpha < reference && (function & 1u) != 0u) ||
         (alpha == reference && (function & 2u) != 0u) ||
         (alpha > reference && (function & 4u) != 0u);
}

void main() {
  vec3 position = v_world;
  vec3 normal = surface_normal();
  vec3 reflection = vec3(0.0);
  float view_factor = 1.0;
#if defined(SPECULAR) || defined(ENV_CUBE) || defined(ENV_SPHERE)
  vec3 to_eye = normalize(EyePos.xyz - position);
  reflection = 2.0 * dot(to_eye, normal) * normal - to_eye;
#ifdef SPECULAR
  view_factor = fresnel(normal, to_eye);
#endif
#endif
  float shadow = 1.0;
#ifdef SHADOW
  if (UseProjTex) shadow = shadow_taps(v_shadow);
#endif
  Light light = gather_light(position, normal, reflection, shadow, view_factor);

  vec4 surface = surface_color();

  vec3 lighting = AmbientColor.rgb + MatAmbientDiffuse.rgb + light.diffuse;
  vec4 color;
  color.rgb = times(times(surface.rgb, v_color.rgb), lighting) + light.specular;
#ifdef TX1_OVER
  color.a = surface.a;  // the vertex alpha is in it
#else
  color.a = surface.a * v_color.a;
#endif
#ifdef ALPHA_SATURATE
  color.a = clamp(color.a, 0.0, 1.0);
#endif
#ifdef ENV_CUBE
  color.rgb += sample_cube(cubetx0, reflection).rgb * MatParam.y;
#endif
#ifdef ENV_SPHERE
  float strength = MatParam.y;
#ifdef REFLECTION_MASK
  strength = mix(strength, 0.7, reflection_mask());
#endif
#ifdef SPECULAR_ALPHA
  strength *= sample_2d(tx0, TX0_UV).a;
#endif
  color.rgb += sphere_reflection(reflection) * strength * view_factor;
#endif
#ifdef PROJTEX_CLAMP
  if (UseProjTex) color.rgb = max(color.rgb, 0.0);
#endif

  if (!alpha_test(color.a)) discard;
  out_color = color;
}
