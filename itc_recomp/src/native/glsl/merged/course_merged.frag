// The course's sections drawn in one draw (--scenery_batches,
// scenery_lists/batches.h; native/merged_draws.h): every solid material of a
// section at once, its own features picked at run time from the material
// table instead of course.frag's and course_projected.frag's defines (the
// same steps, in the same order), its textures from the course's texture
// arrays.
//
// Compiled once for each vertex shader layout the course uses (the
// interpolators the run's vertex shader writes, as model.vert's *_REG
// defines; compile_game.py's MERGED list):
//   POSITION_REG, NORMAL_REG, TANGENT_REG, UV0_REG, UV1_REG, COLOR_REG
//   COURSE_LIGHTS_REG  light 0's shadow map coordinates, the two
//                      projectors', then the four lights' masks'
// The vertex shader is drawn with TexOffsetVS 0 and MatColorVS 1 (the game
// records them so): each material's offsets and color are applied here.
//
// Which material a pixel is: its primitive (gl_PrimitiveID, plus the run's
// first primitive in the draw constants' last texture scale) in the
// primitive table, a material number a primitive.
#include "common.glsl"

layout(constant_id = 901) const int SBX_FAMILY = 3;

#ifdef POSITION_REG
layout(location = POSITION_REG) in vec4 v_position;
#endif
#ifdef NORMAL_REG
layout(location = NORMAL_REG) in vec4 v_normal;
#endif
#ifdef TANGENT_REG
layout(location = TANGENT_REG) in vec4 v_tangent;
#endif
#ifdef UV0_REG
layout(location = UV0_REG) in vec4 v_uv0;
#endif
#ifdef UV1_REG
layout(location = UV1_REG) in vec4 v_uv1;
#endif
#ifdef COURSE_LIGHTS_REG
layout(location = COURSE_LIGHTS_REG) in vec4 v_shadow;
layout(location = COURSE_LIGHTS_REG + 1) in vec4 v_projector0;
layout(location = COURSE_LIGHTS_REG + 2) in vec4 v_projector1;
layout(location = COURSE_LIGHTS_REG + 3) in vec4 v_mask[4];
#endif
#ifdef COLOR_REG
layout(location = COLOR_REG) in vec4 v_color;
#endif

layout(location = 0) out vec4 out_color;

// The pixel shader's registers, all 256 (XE_FLOAT_CONSTANTS): the course
// shaders' global constants at their registers.
#define EyePos xe_fc[4]
#define PntLightPos(i) xe_fc[8 + (i)]
#define PntLightAtten(i) xe_fc[16 + (i)]
#define SpotLightDir(i) xe_fc[24 + (i)]
#define SpotLightCone(i) xe_fc[32 + (i)]
#define PntLightColor(i) xe_fc[47 + (i)]
#define PntLightSpecularColor(i) xe_fc[55 + (i)]
#define ProjectionPos(i) xe_fc[68 + (i)]
#define shadowMapSize xe_fc[77]
#define UseProjTex xe_bool(128u)

// The textures (merged_draws.cpp binds them in this order): the arrays,
// the global ones at their stages, the tables; then the samplers.
const uint kArrays = 12u;
layout(set = 3, binding = 0) uniform texture2DArray arr0;
layout(set = 3, binding = 1) uniform texture2DArray arr1;
layout(set = 3, binding = 2) uniform texture2DArray arr2;
layout(set = 3, binding = 3) uniform texture2DArray arr3;
layout(set = 3, binding = 4) uniform texture2DArray arr4;
layout(set = 3, binding = 5) uniform texture2DArray arr5;
layout(set = 3, binding = 6) uniform texture2DArray arr6;
layout(set = 3, binding = 7) uniform texture2DArray arr7;
layout(set = 3, binding = 8) uniform texture2DArray arr8;
layout(set = 3, binding = 9) uniform texture2DArray arr9;
layout(set = 3, binding = 10) uniform texture2DArray arr10;
layout(set = 3, binding = 11) uniform texture2DArray arr11;
layout(set = 3, binding = 12) uniform textureCube cubetx0_view;
layout(set = 3, binding = 13) uniform texture2DArray plshd00_view;
layout(set = 3, binding = 14) uniform texture2DArray prjtx0_view;
layout(set = 3, binding = 15) uniform texture2DArray prjtx1_view;
layout(set = 3, binding = 16) uniform texture2DArray plmask00_view;
layout(set = 3, binding = 17) uniform texture2DArray material_table;
layout(set = 3, binding = 18) uniform texture2DArray primitive_table;
layout(set = 3, binding = 19) uniform sampler s_wrap;        // wrap in u and v
layout(set = 3, binding = 20) uniform sampler s_wrap_clamp;  // wrap in u, clamp in v
layout(set = 3, binding = 21) uniform sampler s_clamp;       // clamp in both
layout(set = 3, binding = 22) uniform sampler cubetx0_sampler;
layout(set = 3, binding = 23) uniform sampler plshd00_sampler;
layout(set = 3, binding = 24) uniform sampler prjtx0_sampler;
layout(set = 3, binding = 25) uniform sampler prjtx1_sampler;
layout(set = 3, binding = 26) uniform sampler plmask00_sampler;
layout(set = 3, binding = 27) uniform sampler s_point;
#define cubetx0 cubetx0_view, cubetx0_sampler, 6u
#define plshd00 plshd00_view, plshd00_sampler, 8u
#define prjtx0 prjtx0_view, prjtx0_sampler, 9u
#define prjtx1 prjtx1_view, prjtx1_sampler, 10u
#define plmask00 plmask00_view, plmask00_sampler, 11u

// A material's features (merged_draws.cpp, kMergedFeature*).
const uint kProjected = 1u << 0;     // course_projected.frag
const uint kPointLights = 1u << 1;   // course.frag's POINT_LIGHTS
const uint kEnvCube = 1u << 2;       // course.frag's ENV_CUBE
const uint kColor = 1u << 3;         // COLOR_REG: the vertex color
const uint kTx1 = 1u << 4;           // TX1_UV
const uint kDetailAdd = 1u << 5;
const uint kDetailBlend = 1u << 6;
const uint kVertexAlpha = 1u << 7;
const uint kShadeBase = 1u << 8;
const uint kShadeDetail = 1u << 9;
const uint kShadeResult = 1u << 10;
const uint kBtx0 = 1u << 11;         // a normal map
const uint kAlphaTest = 1u << 12;    // alpha over the reference passes
const uint kCullBack = 1u << 13;     // drawn front faces only
const uint kCullFront = 1u << 14;    // drawn back faces only

struct Material {
  vec4 mod_tex_alpha;  // ModTexAlpha (xy)
  vec4 mat_param;      // MatParam (xy)
  vec3 specular;       // MatSpecularColor
  uint features;
  vec4 offsets;        // TexOffsetVS: uv0's (xy), uv1's (zw)
  vec4 color;          // MatColorVS
  uvec4 textures;      // tx0, tx1, btx0: the array (bits 0-7), the sampler (8-15)
  vec4 layers;         // their layers; w the alpha test's reference
};

// The table: 6 texels a material, in the pixel shader's registers from
// c80 when the draw's materials fit there (xe_draw[10].z negative), else in
// a row of the frame table's layer xe_draw[10].z (merged_draws.cpp,
// kRowRegister, PutMaterialTable).
const int kRowRegister = 80;
Material material_at(uint m) {
  int x = int(6u * m);
  int layer = int(xe_draw[10].z);  // the frame table's layer (merged_draws.cpp)
  vec4 t0, t1, t2, t3, t4, t5;
  if (layer < 0) {
    t0 = xe_fc[kRowRegister + x];
    t1 = xe_fc[kRowRegister + x + 1];
    t2 = xe_fc[kRowRegister + x + 2];
    t3 = xe_fc[kRowRegister + x + 3];
    t4 = xe_fc[kRowRegister + x + 4];
    t5 = xe_fc[kRowRegister + x + 5];
  } else {
    t0 = texelFetch(sampler2DArray(material_table, s_point), ivec3(x, 0, layer), 0);
    t1 = texelFetch(sampler2DArray(material_table, s_point), ivec3(x + 1, 0, layer), 0);
    t2 = texelFetch(sampler2DArray(material_table, s_point), ivec3(x + 2, 0, layer), 0);
    t3 = texelFetch(sampler2DArray(material_table, s_point), ivec3(x + 3, 0, layer), 0);
    t4 = texelFetch(sampler2DArray(material_table, s_point), ivec3(x + 4, 0, layer), 0);
    t5 = texelFetch(sampler2DArray(material_table, s_point), ivec3(x + 5, 0, layer), 0);
  }
  Material r;
  r.mod_tex_alpha = vec4(t0.xy, 0.0, 0.0);
  r.mat_param = vec4(t0.zw, 0.0, 0.0);
  r.specular = t1.xyz;
  r.features = uint(t1.w);  // whole numbers (merged_draws.cpp)
  r.offsets = t2;
  r.color = t3;
  r.textures = uvec4(t4);
  r.layers = t5;
  return r;
}

uint material_of_primitive() {
  uint p = uint(gl_PrimitiveID) + uint(xe_draw[10].w);
  return uint(texelFetch(sampler2DArray(primitive_table, s_point),
                         ivec3(int(p & 4095u), int(p >> 12u), 0), 0).x);
}

// A texture of the arrays: one sample with the level from the hardware's
// own gradients (a pixel's material, and so its case, is its triangle's:
// alike over each 2x2 quad). Not xe_tfetch2d's texel rounding (a 0.0015
// texel shift) nor explicit gradients: on old GPUs (Fermi) a sample with
// gradients and a size query cost several plain samples.
bool debug_level0 = false;  // --merged_debug_view 7: the textures' level 0 only
int debug_fetch = -1;       // --merged_checkpoint 7, 10: this level's texel, no sampler
int debug_lod = -1;         // --merged_checkpoint 9: this level through s_wrap
bool debug_wrap = false;    // --merged_checkpoint 8: s_wrap whatever the material's sampler
bool debug_grad = false;    // --merged_checkpoint 11: s_wrap with debug_dx, debug_dy
bool debug_slot1 = false;   // --merged_checkpoint 12: s_wrap_clamp for every material
bool debug_grad_own = false;  // --merged_checkpoint 13: the material's sampler with debug_dx, debug_dy
vec2 debug_dx, debug_dy;
#define ARRAY_CASE(n)                                                         \
  case n: {                                                                   \
    vec3 c = vec3(uv, layer);                                                 \
    if (debug_fetch >= 0) {                                                   \
      ivec2 size = textureSize(sampler2DArray(arr##n, s_wrap), debug_fetch).xy; \
      return texelFetch(sampler2DArray(arr##n, s_wrap),                        \
                        ivec3(ivec2(fract(uv) * vec2(size)), int(layer + 0.5)), debug_fetch); \
    }                                                                         \
    if (debug_lod >= 0) return textureLod(sampler2DArray(arr##n, s_wrap), c, float(debug_lod)); \
    if (debug_level0) return textureLod(sampler2DArray(arr##n, s_wrap), c, 0.0); \
    if (debug_wrap) return texture(sampler2DArray(arr##n, s_wrap), c);       \
    if (debug_grad) return textureGrad(sampler2DArray(arr##n, s_wrap), c, debug_dx, debug_dy); \
    if (debug_slot1) return texture(sampler2DArray(arr##n, s_wrap_clamp), c); \
    if (debug_grad_own) {                                                     \
      if (samp == 1u) return textureGrad(sampler2DArray(arr##n, s_wrap_clamp), c, debug_dx, debug_dy); \
      if (samp == 2u) return textureGrad(sampler2DArray(arr##n, s_clamp), c, debug_dx, debug_dy); \
      return textureGrad(sampler2DArray(arr##n, s_wrap), c, debug_dx, debug_dy); \
    }                                                                         \
    if (samp == 1u) return texture(sampler2DArray(arr##n, s_wrap_clamp), c);  \
    if (samp == 2u) return texture(sampler2DArray(arr##n, s_clamp), c);       \
    return texture(sampler2DArray(arr##n, s_wrap), c);                        \
  }
vec4 sample_array(uint which, float layer, vec2 uv) {
  uint samp = (which >> 8u) & 0xFFu;
  switch (which & 0xFFu) {
    ARRAY_CASE(0)
    ARRAY_CASE(1)
    ARRAY_CASE(2)
    ARRAY_CASE(3)
    ARRAY_CASE(4)
    ARRAY_CASE(5)
    ARRAY_CASE(6)
    ARRAY_CASE(7)
    ARRAY_CASE(8)
    ARRAY_CASE(9)
    ARRAY_CASE(10)
    ARRAY_CASE(11)
  }
  return vec4(0.0);
}

struct Surface {
  vec4 color;
  float detail_alpha;
};

// course_surface.glsl with the material's features.
Surface course_surface(Material mat, vec4 base, vec4 detail, vec3 shade, float vertex_alpha) {
  uint f = mat.features;
  vec3 color = base.rgb * mat.mod_tex_alpha.x;
  if ((f & kShadeBase) != 0u) color *= shade;
  float alpha_scale = (f & kVertexAlpha) != 0u ? vertex_alpha : 1.0;
  float alpha;
  if ((f & kTx1) != 0u) {
    vec3 detail_color = detail.rgb * mat.mod_tex_alpha.y;
    if ((f & kShadeDetail) != 0u) detail_color *= shade;
    float coverage = detail.a * alpha_scale;
    if ((f & kDetailAdd) != 0u) {
      color += detail_color * coverage;
    } else if ((f & kDetailBlend) != 0u) {
      color = mix(color, detail_color, coverage);
    }
    alpha = clamp(base.a + detail.a, 0.0, 1.0);
  } else {
    detail = vec4(0.0);
    alpha = clamp(base.a * alpha_scale, 0.0, 1.0);
  }
  if ((f & kShadeResult) != 0u) color *= shade;
  return Surface(vec4(color, alpha), detail.a);
}

#if defined(POSITION_REG) && defined(NORMAL_REG)
#include "course_lights.glsl"

vec3 point_light(vec3 position, vec3 normal) {
  vec3 light = vec3(0.0);
  for (int i = 0; i < kCourseLights; i++) {
    if (!course_light_on(i)) continue;
    LightReach reach = course_light_reach(i, position);
    if (reach.reaches) {
      vec3 diffuse = scale_color(PntLightColor(i).rgb, max(dot(normal, reach.direction), 0.0));
      light += scale_color(diffuse, reach.strength);
    }
  }
  return light;
}
#endif

#ifdef COURSE_LIGHTS_REG
const float kShininess = 30.0;

float light_mask(int i) {
  vec2 uv;
  float depth;
  bool inside = in_light_frustum(v_mask[i], uv, depth);
  float mask = sample_2d(plmask00, uv).x;
  return inside ? mask : 0.0;
}

struct Light {
  vec3 diffuse;
  vec3 specular;
};

Light gather_light(vec3 position, vec3 normal, vec3 reflection, float shadowing[kCourseLights],
                   vec3 specular_color) {
  Light light = Light(vec3(0.0), vec3(0.0));
  for (int i = 0; i < kCourseLights; i++) {
    if (!course_light_on(i)) continue;
    LightReach reach = course_light_reach(i, position);
    if (!reach.reaches) continue;
    float strength = times(reach.strength, shadowing[i]);
    vec3 diffuse = scale_color(PntLightColor(i).rgb, max(dot(normal, reach.direction), 0.0));
    light.diffuse += scale_color(diffuse, strength);
    vec3 highlight = scale_color(PntLightSpecularColor(i).rgb * specular_color,
                                 specular_power(dot(reflection, reach.direction), kShininess));
    light.specular += scale_color(highlight, strength);
  }
  return light;
}

float projector_reach(vec4 coords, vec4 projection, out vec2 uv) {
  float facing = dot(v_normal.xyz, projection.xyz);
  float fade = 1.0 - clamp(abs(projection.w - v_position.y) / 3.0, 0.0, 1.0);
  float inverse_w = 1.0 / coords.w;
  vec2 p = coords.xy * 0.5 * inverse_w + 0.5;
  uv = vec2(p.x, 1.0 - p.y);
  bool inside = coords.z * inverse_w < 1.0 && coords.z > 0.0 && facing > 0.0 && fade > 0.0 &&
                all(greaterThan(p, vec2(0.0))) && all(lessThan(p, vec2(1.0)));
  return inside ? facing * fade : 0.0;
}
#endif

// 0 when no material of the draw alpha tests and the pipeline culls for
// them all (merged_draws.cpp, MergedDraws::Pixel): no discard left, so the
// GPU tests and writes depth before shading.
layout(constant_id = 13) const uint MERGED_DISCARD = 1u;
// --merged_checkpoint (shader_ports.cpp), a debugging aid built into the
// shader (not switched by the draw constants, as --merged_debug_view is): the
// draw returns a raw color (no exponent bias) at one point of main.
//   1 at its start: r 1, g xe_draw[10].y / 16, b (xe_draw[10].z + 1) / 64
//   2 after the material lookup: the material, gl_PrimitiveID's low and high
//     bytes, each / 255
//   3 after the base texture's sample: its color
//   4 before the alpha test: the color
//   5 after the alpha test: the color
//   6 the base texture at level 0 (its sampler, textureLod)
//   7 the base texture's level 0 texel (texelFetch, no sampler)
//   8 the base texture sampled with s_wrap (the level the hardware picks)
//   9 the base texture at level 2 (s_wrap, textureLod)
//   10 the base texture's level 2 texel (texelFetch, no sampler)
//   11 the base texture with s_wrap and uv's derivatives taken at main's start
//      (outside sample_array's switch), given explicitly (textureGrad)
//   12 the base texture with s_wrap_clamp (the run's sampler 1) for every material
//   13 the base texture with the material's sampler, uv's derivatives taken at
//      main's start and given explicitly (textureGrad)
layout(constant_id = 14) const uint MERGED_CHECKPOINT = 0u;

void main() {
  if (MERGED_CHECKPOINT == 1u) {
    out_color = vec4(1.0, xe_draw[10].y / 16.0, (xe_draw[10].z + 1.0) / 64.0, 1.0);
    return;
  }
  const uint material = material_of_primitive();
  Material mat = material_at(material);
  if (MERGED_CHECKPOINT == 2u) {
    out_color = vec4(float(material) / 255.0, float(uint(gl_PrimitiveID) & 0xFFu) / 255.0,
                     float((uint(gl_PrimitiveID) >> 8u) & 0xFFu) / 255.0, 1.0);
    return;
  }
  uint f = mat.features;
  // --merged_debug_view 9: view 8 with no discards (the cull's and the alpha
  // test's), to see whether a material's pixels are discarded.
  const bool discards = MERGED_DISCARD != 0u && int(xe_draw[10].y) != 9;
  // The faces the material's cull mode leaves out (the pipeline draws both).
  if (discards && (f & kCullBack) != 0u && !gl_FrontFacing) discard;
  if (discards && (f & kCullFront) != 0u && gl_FrontFacing) discard;

#ifdef UV0_REG
  vec2 uv0 = v_uv0.xy + mat.offsets.xy;
#else
  vec2 uv0 = vec2(0.0);
#endif
  if (MERGED_CHECKPOINT == 11u || MERGED_CHECKPOINT == 13u) {
    debug_dx = dFdx(uv0);
    debug_dy = dFdy(uv0);
  }
#ifdef UV1_REG
  vec2 uv1 = v_uv1.xy + mat.offsets.zw;
#else
  vec2 uv1 = vec2(0.0);
#endif
#ifdef COLOR_REG
  vec4 vertex_color = (f & kColor) != 0u ? v_color * mat.color : vec4(1.0);
#else
  vec4 vertex_color = vec4(1.0);
#endif

  // The textures sampled with the hardware's gradients (sample_array).
  debug_level0 = int(xe_draw[10].y) == 7;
  vec4 base = sample_array(mat.textures.x, mat.layers.x, uv0);
  if (MERGED_CHECKPOINT == 3u) {
    out_color = vec4(base.rgb, 1.0);
    return;
  }
  if (MERGED_CHECKPOINT >= 6u && MERGED_CHECKPOINT <= 13u) {
    debug_level0 = MERGED_CHECKPOINT == 6u;
    debug_fetch = MERGED_CHECKPOINT == 7u ? 0 : MERGED_CHECKPOINT == 10u ? 2 : -1;
    debug_lod = MERGED_CHECKPOINT == 9u ? 2 : -1;
    debug_wrap = MERGED_CHECKPOINT == 8u;
    debug_grad = MERGED_CHECKPOINT == 11u;
    debug_slot1 = MERGED_CHECKPOINT == 12u;
    debug_grad_own = MERGED_CHECKPOINT == 13u;
    out_color = vec4(sample_array(mat.textures.x, mat.layers.x, uv0).rgb, 1.0);
    return;
  }
  vec4 detail = (f & kTx1) != 0u ? sample_array(mat.textures.y, mat.layers.y, uv1)
                                 : vec4(0.0);
  vec4 color;
  // --merged_debug_view (merged_draws.cpp): a part of the color shown in its
  // place, 1 the base texture, 2 the vertex color, 3 the diffuse light, 4 the
  // specular light, 5 the projected light (r, g) and shade (b), 6 the base
  // texture's array / 16, layer / 64 and sampler / 4, 7 its level 0, 8 the
  // material number / 255 (r) and gl_PrimitiveID's low and high bytes / 255
  // (g, b), 9 view 8 with no discards.
  const int debug_view = int(xe_draw[10].y);
  vec4 debug_color = debug_view == 1 || debug_view == 7 ? vec4(base.rgb, 1.0)
                     : debug_view == 8 || debug_view == 9 ? vec4(float(material) / 255.0,
                                              float(uint(gl_PrimitiveID) & 0xFFu) / 255.0,
                                              float((uint(gl_PrimitiveID) >> 8u) & 0xFFu) / 255.0,
                                              1.0)
                     : debug_view == 6 ? vec4(float(mat.textures.x & 0xFFu) / 16.0,
                                              mat.layers.x / 64.0,
                                              float((mat.textures.x >> 8u) & 0xFFu) / 4.0, 1.0)
                     : debug_view == 2 ? vec4(vertex_color.rgb, 1.0) : vec4(0.0, 0.0, 0.0, 1.0);
#if defined(POSITION_REG) && defined(NORMAL_REG)
  vec3 env_normal = normalize(v_normal.xyz);
  vec3 env_to_eye = normalize(EyePos.xyz - v_position.xyz);
  vec4 env = sample_cube(cubetx0, 2.0 * dot(env_to_eye, env_normal) * env_normal - env_to_eye);
#endif

#ifdef COURSE_LIGHTS_REG
  // The light-space textures, sampled at every pixel (course_projected.frag).
  float shadow = shadow_test(plshd00, v_shadow, shadowMapSize.x);
  float masks[kCourseLights];
  for (int i = 0; i < kCourseLights; i++) masks[i] = light_mask(i);
  vec2 shade_uv, light_uv;
  float shade_reach = projector_reach(v_projector0, ProjectionPos(0), shade_uv);
  float lit = projector_reach(v_projector1, ProjectionPos(1), light_uv);
  vec4 shade_texel = sample_2d(prjtx0, shade_uv), light_texel = sample_2d(prjtx1, light_uv);
  if ((f & kProjected) != 0u) {
    vec3 position = v_position.xyz;
    vec3 normal;
    if ((f & kBtx0) != 0u) {
      vec4 bump_texel = sample_array(mat.textures.z, mat.layers.z, uv0);
      vec3 bump = bump_texel.xyz * 2.0 - 1.0;
#ifdef TANGENT_REG
      vec3 bitangent = cross(v_tangent.xyz, v_normal.xyz) * v_tangent.w;
      normal = normalize(bump.x * v_tangent.xyz + bump.y * bitangent + bump.z * v_normal.xyz) *
               bump_texel.a;
#else
      normal = normalize(v_normal.xyz);
#endif
    } else {
      normal = normalize(v_normal.xyz);
    }
    vec3 to_eye = normalize(EyePos.xyz - position);
    vec3 reflection = 2.0 * dot(to_eye, normal) * normal - to_eye;
    bool projected = UseProjTex;
    float shadowing[kCourseLights] = float[](1.0, 1.0, 1.0, 1.0);
    if (projected) {
      shadowing[0] = shadow;
      for (int i = 0; i < kCourseLights; i++) shadowing[i] *= masks[i];
    }
    Light light = gather_light(position, normal, reflection, shadowing, mat.specular);
    Surface surface = (f & kColor) != 0u
                          ? course_surface(mat, base, detail, vertex_color.rgb + light.diffuse,
                                           vertex_color.a)
                          : course_surface(mat, base, detail, vec3(1.0), 1.0);
    color = surface.color;
    color.rgb += light.specular;
    if (debug_view == 3) debug_color.rgb = light.diffuse;
    if (debug_view == 4) debug_color.rgb = light.specular;
    if (debug_view == 5) {
      debug_color.rgb = vec3(lit != 0.0 ? light_texel.rg * lit : vec2(0.0),
                             shade_reach != 0.0 ? dot(shade_texel, vec4(1.0)) * shade_reach : 0.0);
    }
    if (projected) {
      if (shade_reach != 0.0) color.rgb -= dot(shade_texel, vec4(1.0)) * shade_reach;
      vec3 added = lit != 0.0 ? light_texel.rgb * lit * 3.0 : vec3(0.0);
      color.rgb = max(color.rgb + added, 0.0);
    }
  } else
#endif
  {
    vec3 shade = vertex_color.rgb;
#if defined(POSITION_REG) && defined(NORMAL_REG)
    if ((f & kPointLights) != 0u) shade += point_light(v_position.xyz, normalize(v_normal.xyz));
#endif
    Surface surface = course_surface(mat, base, detail, shade, vertex_color.a);
    color = surface.color;
#if defined(POSITION_REG) && defined(NORMAL_REG)
    if ((f & kEnvCube) != 0u) {
      color.rgb += env.rgb * mat.mat_param.y * (1.0 - surface.detail_alpha);
    }
#endif
    if (UseProjTex) color.rgb = max(color.rgb, 0.0);
  }

  if (MERGED_CHECKPOINT == 4u) {
    out_color = vec4(color.rgb, 1.0);
    return;
  }
  if (discards && (f & kAlphaTest) != 0u && !(color.a > mat.layers.w)) discard;
  if (MERGED_CHECKPOINT == 5u) {
    out_color = vec4(color.rgb, 1.0);
    return;
  }
  if (debug_view != 0) color = debug_color;
  out_color = xe_color_output(color, 0);
}
