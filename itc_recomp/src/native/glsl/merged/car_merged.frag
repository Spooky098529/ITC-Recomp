// A car's parts drawn a vertex shader at a time (--merged_car_parts,
// car_draw/part_batches.h; native/merged_draws.h): each part material's
// own pixel shader picked at run time from the material table, as
// materials/lit.frag and materials/unlit.frag do with their defines (the
// same steps, in the same order), its textures from the texture arrays.
//
// Compiled once for each vertex shader layout (the interpolators the run's
// vertex shader writes, as model.vert's *_REG defines; compile_game.py's
// MERGED list):
//   POSITION_REG, NORMAL_REG, UV0_REG, UV1_REG, SHADOW_REG, COLOR_REG
// The vertex shader is drawn with TexOffsetVS 0 and MatColorVS 1 (passes.cpp
// sets them so for a merged draw): each material's offsets and color are
// applied here.
//
// Which material a pixel is: its primitive (gl_PrimitiveID, plus the run's
// first primitive in the draw constants' last texture scale) in the
// primitive table, a material number a primitive. The material is the same
// across a pixel quad (a quad is one primitive's), so the branches on it
// keep the coordinates' gradients.
#include "common.glsl"

layout(constant_id = 901) const int SBX_FAMILY = 1;

#ifdef POSITION_REG
layout(location = POSITION_REG) in vec4 v_position;
#endif
#ifdef NORMAL_REG
layout(location = NORMAL_REG) in vec4 v_normal;
#endif
#ifdef TANGENT_REG
layout(location = TANGENT_REG) in vec4 v_tangent_unused;
#endif
#ifdef UV0_REG
layout(location = UV0_REG) in vec4 v_uv0;
#endif
#ifdef UV1_REG
layout(location = UV1_REG) in vec4 v_uv1;
#endif
#ifdef SHADOW_REG
layout(location = SHADOW_REG) in vec4 v_shadow;
#endif
#ifdef COLOR_REG
layout(location = COLOR_REG) in vec4 v_color;
#endif

layout(location = 0) out vec4 out_color;

// The pixel shader's registers, all 256 (XE_FLOAT_CONSTANTS): the part
// shaders' constants at their registers (glsl/game/shaders.json).
#define matView(i) xe_fc[0 + (i)]
#define EyePos xe_fc[4]
#define DLightDir(i) xe_fc[5 + (i)]
#define PntLightPos(i) xe_fc[8 + (i)]
#define PntLightAtten(i) xe_fc[16 + (i)]
#define SpotLightDir(i) xe_fc[24 + (i)]
#define SpotLightCone(i) xe_fc[32 + (i)]
#define AmbientColor xe_fc[40]
#define DLightColor(i) xe_fc[41 + (i)]
#define DLightSpecularColor(i) xe_fc[44 + (i)]
#define PntLightColor(i) xe_fc[47 + (i)]
#define PntLightSpecularColor(i) xe_fc[55 + (i)]
#define shadowMapSize xe_fc[77]
#define UseProjTex xe_bool(128u)

// The textures (merged_draws.cpp binds them in this order, as for the
// course's shader): the arrays, the sphere map (stage 6: every material's
// the same, the car's reflection), the shadow map (stage 7) and three
// unused, the tables; then the samplers.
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
layout(set = 3, binding = 12) uniform texture2DArray spheretx0_view;
layout(set = 3, binding = 13) uniform texture2DArray dlshd00_view;
layout(set = 3, binding = 17) uniform texture2DArray material_table;
layout(set = 3, binding = 18) uniform texture2DArray primitive_table;
layout(set = 3, binding = 19) uniform sampler s_wrap;        // wrap in u and v
layout(set = 3, binding = 20) uniform sampler s_wrap_clamp;  // wrap in u, clamp in v
layout(set = 3, binding = 21) uniform sampler s_clamp;       // clamp in both
layout(set = 3, binding = 22) uniform sampler spheretx0_sampler;
layout(set = 3, binding = 23) uniform sampler dlshd00_sampler;
layout(set = 3, binding = 27) uniform sampler s_point;
#define spheretx0 spheretx0_view, spheretx0_sampler, 6u
#define dlshd00 dlshd00_view, dlshd00_sampler, 7u

// A material's features (compile_game.py's CAR_FEATURES, from the
// variants' defines; merged_draws.cpp's for the states).
const uint kUnlit = 1u << 0;              // unlit.frag
const uint kNormalizeNormal = 1u << 1;
const uint kTx0 = 1u << 2;                // TX0_UV (uv0)
const uint kTx1 = 1u << 3;                // TX1_UV (uv1)
const uint kTx1Over = 1u << 4;
const uint kBaseColor = 1u << 5;
const uint kBaseAlpha = 1u << 6;
const uint kBaseColorOver = 1u << 7;
const uint kSpecular = 1u << 8;
const uint kSpecularFloor0 = 1u << 9;     // SPECULAR_FLOOR=0.0
const uint kTwoSided = 1u << 10;
const uint kBacklitHighlight = 1u << 11;
const uint kReflectionMask = 1u << 12;
const uint kReflectionMaskUv1 = 1u << 13; // REFLECTION_MASK=uv1 (tx1's), else uv0 (tx0's)
const uint kFresnel = 1u << 14;
const uint kSpecularAlpha = 1u << 15;
const uint kSphereNormalize = 1u << 16;
const uint kEnvSphere = 1u << 17;
const uint kProjtexClamp = 1u << 18;
const uint kAlphaSaturate = 1u << 19;
const uint kFixedLights = 1u << 20;
const uint kPointCount2 = 1u << 21;       // POINT_COUNT=2
const uint kShadow = 1u << 22;            // SHADOW_REG
const uint kDirectional = 1u << 23;       // the shader has the directional lights
const uint kPoints = 1u << 24;            // ... and the point lights
const uint kModTexAlpha = 1u << 25;       // ... and ModTexAlpha
const uint kAlphaTest = 1u << 26;         // alpha over the reference passes
const uint kCullBack = 1u << 27;          // drawn front faces only
const uint kCullFront = 1u << 28;         // drawn back faces only

struct Material {
  vec4 base_color;          // BaseColor (c63)
  vec4 mat_param;           // MatParam (c64)
  vec4 ambient_diffuse;     // MatAmbientDiffuse (c65)
  vec3 specular;            // MatSpecularColor (c66)
  uint features;
  vec4 mod_tex_alpha;       // ModTexAlpha (c67)
  vec4 offsets;             // TexOffsetVS: uv0's (xy), uv1's (zw)
  vec4 color;               // MatColorVS
  uvec4 textures;           // tx0, tx1: the array (bits 0-7), the sampler (8-15)
  vec4 layers;              // their layers; w the alpha test's reference
};

const int kTexelsPerMaterial = 9;

Material material_at(uint m) {
  int x = kTexelsPerMaterial * int(m);
  int layer = int(xe_draw[10].z);  // the frame table's layer (merged_draws.cpp)
  vec4 t[9];
  if (layer < 0) {  // in the registers from c80 (course_merged.frag's material_at)
    for (int i = 0; i < 9; i++) {
      t[i] = xe_fc[80 + x + i];
    }
  } else {
    for (int i = 0; i < 9; i++) {
      t[i] = texelFetch(sampler2DArray(material_table, s_point), ivec3(x + i, 0, layer), 0);
    }
  }
  Material r;
  r.base_color = t[0];
  r.mat_param = t[1];
  r.ambient_diffuse = t[2];
  r.specular = t[3].xyz;
  // Whole numbers (merged_draws.cpp): the features' bits from 16 at t[7].w.
  r.features = uint(t[3].w) | uint(t[7].w) << 16u;
  r.mod_tex_alpha = t[4];
  r.offsets = t[5];
  r.color = t[6];
  r.textures = uvec4(t[7].xyz, 0.0);
  r.layers = t[8];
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
// One case for each array and sampler (the run's three: the material's
// sampler number), each a single sample: the sampler picked by an if inside
// an array's case read the wrong texture on the GTX 550 Ti's D3D11 driver
// (docs/scenery-batches.md); a sampler number past 2 is sampler 0, as before.
#define ARRAY_CASE(n, k, s)                                                   \
  case 3 * n + k: {                                                           \
    vec3 c = vec3(uv, layer);                                                 \
    return texture(sampler2DArray(arr##n, s), c);                             \
  }
#define ARRAY_CASES(n) ARRAY_CASE(n, 0, s_wrap) ARRAY_CASE(n, 1, s_wrap_clamp) \
  ARRAY_CASE(n, 2, s_clamp)
vec4 sample_array(uint which, float layer, vec2 uv) {
  uint samp = (which >> 8u) & 0xFFu;
  samp = samp > 2u ? 0u : samp;
  switch (int(3u * (which & 0xFFu) + samp)) {
    ARRAY_CASES(0)
    ARRAY_CASES(1)
    ARRAY_CASES(2)
    ARRAY_CASES(3)
    ARRAY_CASES(4)
    ARRAY_CASES(5)
    ARRAY_CASES(6)
    ARRAY_CASES(7)
    ARRAY_CASES(8)
    ARRAY_CASES(9)
    ARRAY_CASES(10)
    ARRAY_CASES(11)
  }
  return vec4(0.0);
}

bool has(uint features, uint bit) { return (features & bit) != 0u; }

// lit.frag's steps, each define a feature bit.
struct Light {
  vec3 diffuse;
  vec3 specular;
};

float specular_power_at(float cosine, float shininess, bool floor0) {
  float log_cosine = max(log2(max(cosine, floor0 ? 0.0 : 1e-5)), -3.40282347e38);
  return exp2(shininess * log_cosine);
}

float light_facing(uint f, float cosine) {
  return has(f, kTwoSided) ? abs(cosine) : max(cosine, 0.0);
}

float highlight_facing(uint f, vec3 normal, vec3 direction) {
  return has(f, kBacklitHighlight) ? 1.0 - min(dot(normal, direction), 0.0) : 1.0;
}

float highlight_cosine(uint f, vec3 reflection, vec3 direction) {
  return has(f, kTwoSided) ? abs(dot(reflection, direction)) : dot(reflection, direction);
}

#if defined(POSITION_REG) && defined(NORMAL_REG)
Light gather_light(Material mat, vec3 position, vec3 normal, vec3 reflection, float shadow,
                   vec3 material_specular) {
  uint f = mat.features;
  Light light = Light(vec3(0.0), vec3(0.0));
  bool specular = has(f, kSpecular);
  bool floor0 = has(f, kSpecularFloor0);
  LightRange directional, points;
  if (has(f, kFixedLights)) {
    directional = LightRange(3, 0, 1);
    points = LightRange(has(f, kPointCount2) ? 2 : 4, 0, 1);
  } else {
    directional = light_range(31u);
    points = light_range(30u);
  }
  if (has(f, kDirectional)) {
    for (int n = 0, i = directional.first; n < directional.count; n++, i += directional.step) {
      vec3 direction = DLightDir(i).xyz;  // toward the light
      float reach = i == 0 ? shadow : 1.0;
      vec3 diffuse = DLightColor(i).rgb * mat.ambient_diffuse.w *
                     light_facing(f, dot(normal, direction));
      light.diffuse += scale_color(diffuse, reach);
      if (specular) {
        vec3 highlight = scale_color(DLightSpecularColor(i).rgb * material_specular,
                                     specular_power_at(highlight_cosine(f, reflection, direction),
                                                       mat.mat_param.x, floor0));
        highlight = scale_color(highlight, highlight_facing(f, normal, direction));
        light.specular += scale_color(highlight, reach);
      }
    }
  }
  if (has(f, kPoints)) {
    for (int n = 0, i = points.first; n < points.count; n++, i += points.step) {
      vec3 to_light = PntLightPos(i).xyz - position;
      float distance2 = dot(to_light, to_light);
      vec3 direction = to_light * inversesqrt(distance2);
      vec3 falloff = PntLightAtten(i).xyz;
      float attenuation = 1.0 / (falloff.x * distance2 + falloff.y * sqrt(distance2) + falloff.z);
      vec4 cone = SpotLightCone(i);
      float cosine = dot(direction, SpotLightDir(i).xyz);
      float spot = cosine > cone.x ? 1.0 : (cosine - cone.y) * cone.z;
      if (spot > 0.0) {
        float strength = spot * attenuation;
        vec3 diffuse = scale_color(PntLightColor(i).rgb * mat.ambient_diffuse.w,
                                   light_facing(f, dot(normal, direction)));
        light.diffuse += scale_color(diffuse, strength);
        if (specular) {
          vec3 highlight = scale_color(PntLightSpecularColor(i).rgb * material_specular,
                                       specular_power_at(highlight_cosine(f, reflection, direction),
                                                         mat.mat_param.x, floor0));
          highlight = scale_color(highlight, highlight_facing(f, normal, direction));
          light.specular += scale_color(highlight, strength);
        }
      }
    }
  }
  return light;
}

// A sphere map: the reflection in view space, onto the map's disc.
vec3 sphere_reflection(Material mat, vec3 reflection) {
  vec3 view = reflection.x * matView(0).xyz + reflection.y * matView(1).xyz +
              reflection.z * matView(2).xyz;
  if (has(mat.features, kSphereNormalize)) view = normalize(view);
  vec3 r = vec3(-view.xy, 1.0 - view.z);
  vec2 uv = r.xy / (2.0 * length(r)) + 0.5;
  return sample_2d(spheretx0, uv).rgb;
}
#endif

// 0 when no material of the draw alpha tests and the pipeline culls for
// them all (merged_draws.cpp, MergedDraws::Pixel): no discard left, so the
// GPU tests and writes depth before shading.
layout(constant_id = 13) const uint MERGED_DISCARD = 1u;

void main() {
  Material mat = material_at(material_of_primitive());
  uint f = mat.features;
  // The faces the material's cull mode leaves out (the pipeline draws both).
  if (MERGED_DISCARD != 0u && has(f, kCullBack) && !gl_FrontFacing) discard;
  if (MERGED_DISCARD != 0u && has(f, kCullFront) && gl_FrontFacing) discard;

#ifdef UV0_REG
  vec2 uv0 = v_uv0.xy + mat.offsets.xy;
#else
  vec2 uv0 = vec2(0.0);
#endif
#ifdef UV1_REG
  vec2 uv1 = v_uv1.xy + mat.offsets.zw;
#else
  vec2 uv1 = vec2(0.0);
#endif
#ifdef COLOR_REG
  vec4 vertex_color = v_color * mat.color;
#else
  vec4 vertex_color = vec4(1.0);
#endif
  vec4 tex0 = has(f, kTx0) ? sample_array(mat.textures.x, mat.layers.x, uv0) : vec4(0.0);
  vec4 tex1 = has(f, kTx1) ? sample_array(mat.textures.y, mat.layers.y, uv1) : vec4(0.0);
  vec4 scale = has(f, kModTexAlpha) ? mat.mod_tex_alpha : vec4(1.0);

  vec4 color;
  if (has(f, kUnlit)) {
    // unlit.frag.
    color = vertex_color;
    if (has(f, kTx0)) {
      color.rgb *= tex0.rgb;
      color.a *= tex0.a * mat.mod_tex_alpha.x;
    }
    color.a = clamp(color.a, 0.0, 1.0);
  } else {
#if defined(POSITION_REG) && defined(NORMAL_REG)
    vec3 position = v_position.xyz;
    vec3 normal = has(f, kNormalizeNormal) ? normalize(v_normal.xyz) : v_normal.xyz;
    vec3 reflection = vec3(0.0);
    float view_factor = 1.0;
    // The reflection mask: tx0's or tx1's alpha at its coordinates.
    float mask = has(f, kReflectionMask) ? (has(f, kReflectionMaskUv1) ? tex1.a : tex0.a) : 0.0;
    if (has(f, kSpecular)) {
      vec3 to_eye = normalize(EyePos.xyz - position);
      reflection = 2.0 * dot(to_eye, normal) * normal - to_eye;
      if (has(f, kFresnel)) {
        float facing = 1.0 - max(dot(to_eye, normal), 0.0);
        float square = facing * facing;
        view_factor = square * square * facing * 0.8 + 0.2;  // facing^5
      }
    }
    float shadow = 1.0;
#ifdef SHADOW_REG
    // Sampled at every pixel (its taps' levels), used where the material has it.
    float shadow_taps_value = shadow_test(dlshd00, v_shadow, shadowMapSize.x);
    if (has(f, kShadow) && UseProjTex) shadow = shadow_taps_value;
#endif
    vec3 material_specular = vec3(0.0);
    if (has(f, kSpecular)) {
      vec3 sc = mat.specular;
      if (has(f, kReflectionMask)) sc = mix(sc, vec3(0.1), mask);
      if (has(f, kSpecularAlpha)) sc *= tex0.a;
      material_specular = sc * view_factor;
    }
    Light light = gather_light(mat, position, normal, reflection, shadow, material_specular);

    // The surface's color and opacity before lighting.
    vec4 surface;
    if (has(f, kTx0) && has(f, kTx1) && has(f, kTx1Over)) {
      float base_alpha = max(tex0.a, vertex_color.a);
      float alpha = base_alpha + tex1.a - base_alpha * tex1.a;
      vec3 c = tex1.rgb * tex1.a + tex0.rgb * base_alpha * (1.0 - tex1.a);
      surface = vec4(alpha > 0.001 ? c / alpha : vec3(0.0), alpha);
    } else if (has(f, kTx0) && has(f, kTx1)) {
      float base_alpha = tex0.a * scale.x, detail_alpha = tex1.a * scale.y;
      surface = vec4(mix(tex0.rgb, tex1.rgb, detail_alpha),
                     1.0 - (1.0 - base_alpha) * (1.0 - detail_alpha));
    } else if (has(f, kTx0) && has(f, kBaseColor)) {
      float alpha = tex0.a * scale.x;
      if (has(f, kBaseAlpha) && has(f, kBaseColorOver)) {
        surface = vec4(mix(tex0.rgb, mat.base_color.rgb, alpha), mat.base_color.a);
      } else if (has(f, kBaseAlpha)) {
        surface = vec4(mix(mat.base_color.rgb, tex0.rgb, alpha), mat.base_color.a);
      } else {
        surface = vec4(mix(mat.base_color.rgb, tex0.rgb, alpha),
                       1.0 - (1.0 - mat.base_color.a) * (1.0 - alpha));
      }
    } else if (has(f, kTx0)) {
      surface = vec4(tex0.rgb, tex0.a * scale.x);
    } else if (has(f, kTx1)) {
      surface = vec4(tex1.rgb, tex1.a * scale.y);
    } else {
      surface = vec4(1.0);
    }

    vec3 lighting = AmbientColor.rgb + mat.ambient_diffuse.rgb + light.diffuse;
    color.rgb = times(times(surface.rgb, vertex_color.rgb), lighting) + light.specular;
    color.a = has(f, kTx1Over) ? surface.a : surface.a * vertex_color.a;
    if (has(f, kAlphaSaturate)) color.a = clamp(color.a, 0.0, 1.0);
    if (has(f, kEnvSphere)) {
      float strength = mat.mat_param.y;
      if (has(f, kReflectionMask)) strength = mix(strength, 0.7, mask);
      if (has(f, kSpecularAlpha)) strength *= tex0.a;
      color.rgb += sphere_reflection(mat, reflection) * strength * view_factor;
    }
    if (has(f, kProjtexClamp) && UseProjTex) color.rgb = max(color.rgb, 0.0);
#else
    color = vec4(1.0);
#endif
  }

  if (MERGED_DISCARD != 0u && has(f, kAlphaTest) && !(color.a > mat.layers.w)) discard;
  out_color = xe_color_output(color, 0);
}
