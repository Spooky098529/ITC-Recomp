#version 460
#extension GL_GOOGLE_include_directive : require
// The course lit by its street lamps (docs/vulkan-enhanced.md, "Lamp light") in place of the light
// in its vertices' color. One for every kind of course material but the minimap's; the rest of it,
// the cars' lights on the road, their shadows and the neon too, is as in glsl/scene/course_*.frag.
// Compiled by hand into native/generated_enhanced_lamp_light.h, once a set of textures (set 3: the
// views, then a sampler each):
//   VIEWS  how many; the first texture at 0, the second at 1 with TWO
//   BUMP   the normal map's place
//   ENV    the environment cube's place
//   LIT    the last four are the lights': shadow map, darkening and lighting projector, mask

#include "lamp_light.glsl"

layout(constant_id = 0) const uint kWhat = 0u;  // draws/course.h's variant; bit 31: no alpha test
const bool kTwo = (kWhat & 1u) != 0u, kBlend = (kWhat & 2u) != 0u, kShadeBase = (kWhat & 4u) != 0u,
           kShadeDetail = (kWhat & 8u) != 0u, kShadeResult = (kWhat & 16u) != 0u,
           kVertexAlpha = (kWhat & 32u) != 0u, kColor = (kWhat & 64u) != 0u,
           kPointLights = (kWhat & 256u) != 0u, kNoTest = (kWhat & 0x80000000u) != 0u;

layout(set = 1, binding = 0, std140) uniform CoursePass { vec4 pass_slots[12]; };
layout(set = 1, binding = 2, std140) uniform CourseLights { vec4 light_slots[89]; };
layout(set = 1, binding = 3, std140) uniform CourseMaterial { vec4 material_slots[10]; };

layout(set = 3, binding = 0) uniform texture2DArray tx0;
layout(set = 3, binding = VIEWS) uniform sampler tx0_sampler;
#ifdef TWO
layout(set = 3, binding = 1) uniform texture2DArray tx1;
layout(set = 3, binding = VIEWS + 1) uniform sampler tx1_sampler;
#endif
#ifdef BUMP
layout(set = 3, binding = BUMP) uniform texture2DArray btx0;
layout(set = 3, binding = VIEWS + BUMP) uniform sampler btx0_sampler;
#endif
#ifdef ENV
layout(set = 3, binding = ENV) uniform textureCube environment;
layout(set = 3, binding = VIEWS + ENV) uniform sampler environment_sampler;
#endif
#ifdef LIT
layout(set = 3, binding = VIEWS - 4) uniform texture2DArray shadow_map;
layout(set = 3, binding = VIEWS - 3) uniform texture2DArray darkening;
layout(set = 3, binding = VIEWS - 2) uniform texture2DArray lighting;
layout(set = 3, binding = VIEWS - 1) uniform texture2DArray light_masks;
layout(set = 3, binding = 2 * VIEWS - 4) uniform sampler shadow_map_sampler;
layout(set = 3, binding = 2 * VIEWS - 3) uniform sampler darkening_sampler;
layout(set = 3, binding = 2 * VIEWS - 2) uniform sampler lighting_sampler;
layout(set = 3, binding = 2 * VIEWS - 1) uniform sampler light_masks_sampler;
#endif

layout(location = 0) in vec3 v_world;
layout(location = 1) in vec3 v_normal;
layout(location = 2) in vec4 v_tangent;
layout(location = 3) in vec4 v_uv;
layout(location = 4) in vec4 v_color;
layout(location = 5) flat in uvec2 v_layers;
layout(location = 0) out vec4 out_color;

// 0 times anything is 0, even infinity (a light's falloff at its own place).
float product(float a, float b) { return (a == 0.0 || b == 0.0) ? 0.0 : a * b; }
vec3 product(vec3 c, float f) { return vec3(product(c.r, f), product(c.g, f), product(c.b, f)); }

vec4 seen_from(int first) {
  return mat4(light_slots[first], light_slots[first + 1], light_slots[first + 2], light_slots[first + 3]) *
         vec4(v_world, 1.0);
}

#ifdef LIT
bool light_space(vec4 at, out vec2 uv, out float depth) {
  vec3 p = at.xyz / at.w;
  uv = vec2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5);
  depth = p.z;
  return abs(p.x) < 1.0 && abs(p.y) < 1.0 && depth > 0.0 && depth < 1.0;
}

const vec2 kShadowTaps[16] = vec2[](
    vec2(0.460800, -2.403328), vec2(-0.708608, -0.888832), vec2(1.925120, -1.630208),
    vec2(0.791552, -2.091008), vec2(-0.936960, -0.435200), vec2(-1.236992, -1.226752),
    vec2(1.760256, -0.771072), vec2(-0.051200, 0.107520), vec2(-1.241088, 1.167360),
    vec2(-1.899520, -0.004096), vec2(0.662528, 0.181248), vec2(0.700416, 0.279552),
    vec2(0.431104, 0.830464), vec2(-1.482752, 2.145280), vec2(2.423808, 0.549888),
    vec2(0.555008, 1.526784));

float headlight_shadow() {
  vec2 uv;
  float depth, lit = 0.0;
  if (!light_space(seen_from(66), uv, depth)) return 1.0;
  for (int k = 0; k < 16; k++) {
    float stored = textureLod(sampler2DArray(shadow_map, shadow_map_sampler),
                              vec3(uv + kShadowTaps[k] / light_slots[88].x, 0.0), 0.0).x;
    if (stored < depth) lit += 1.0;
  }
  return lit / 16.0;
}

float light_mask(int i) {
  vec2 uv;
  float depth;
  bool inside = light_space(seen_from(70 + 4 * i), uv, depth);
  float mask = texture(sampler2DArray(light_masks, light_masks_sampler), vec3(uv, 0.0)).x;
  return inside ? mask : 0.0;
}

float projector_reach(vec4 at, vec4 from, out vec2 uv) {
  float facing = dot(v_normal, from.xyz);
  float fade = 1.0 - clamp(abs(from.w - v_world.y) / 3.0, 0.0, 1.0);
  vec2 t = at.xy / at.w * 0.5 + 0.5;
  uv = vec2(t.x, 1.0 - t.y);
  bool reaches = at.z / at.w < 1.0 && at.z > 0.0 && facing > 0.0 && fade > 0.0 &&
                 all(greaterThan(t, vec2(0.0))) && all(lessThan(t, vec2(1.0)));
  return reaches ? facing * fade : 0.0;
}
#endif

void main() {
  vec3 to_eye = normalize(pass_slots[8].xyz - v_world);
  vec3 face = normalize(cross(dFdx(v_world), dFdy(v_world)));
  if (dot(face, to_eye) < 0.0) face = -face;

  // (Some materials' vertices have no normal: the triangle's own.)
  vec3 normal = dot(v_normal, v_normal) > 0.01 ? normalize(v_normal) : face;
#ifdef BUMP
#ifdef TWO
  vec4 bump = texture(sampler2DArray(btx0, btx0_sampler), vec3(v_uv.xy, 0.0));
#else
  vec4 bump = texture(sampler2DArray(btx0, btx0_sampler), vec3(v_uv.xy, float(v_layers.y)));
#endif
  vec3 b = bump.xyz * 2.0 - 1.0;
  vec3 mapped = b.x * v_tangent.xyz + b.y * cross(v_tangent.xyz, v_normal) * v_tangent.w + b.z * v_normal;
  if (dot(mapped, mapped) > 0.01) normal = normalize(mapped) * bump.a;
#endif

  // The cars' lights, as the game has them.
  vec3 diffuse = vec3(0.0), highlight = vec3(0.0);
#ifdef LIT
  bool lit = true, projected = pass_slots[10].x != 0.0;
  vec3 reflected = 2.0 * dot(to_eye, normal) * normal - to_eye;
  float through[4] = float[](1.0, 1.0, 1.0, 1.0);
  if (projected) {
    through[0] = headlight_shadow();
    for (int i = 0; i < 4; i++) through[i] *= light_mask(i);
  }
#else
  bool lit = kPointLights;
#endif
  for (int i = 0; lit && more.z == 0.0 && i < 4; i++) {
    vec4 light_color = light_slots[42 + i];
    if (light_color.w <= 0.5) continue;
    vec3 to_light = light_slots[3 + i].xyz - v_world;
    float distance2 = dot(to_light, to_light);
    vec3 direction = to_light * inversesqrt(distance2);
    vec3 falloff = light_slots[11 + i].xyz;
    float attenuation = 1.0 / (falloff.x * distance2 + falloff.y * sqrt(distance2) + falloff.z);
    vec4 cone = light_slots[27 + i];
    float cosine = dot(direction, light_slots[19 + i].xyz);
    float spot = cosine > cone.x ? 1.0 : (cosine - cone.y) * cone.z;
    if (spot <= 0.0) continue;
    float strength = product(spot, attenuation);
#ifdef LIT
    strength = product(strength, through[i]);
    float power = exp2(30.0 * log2(max(dot(reflected, direction), 1e-5)));
    highlight += product(product(light_slots[50 + i].rgb * material_slots[4].rgb, power), strength);
#endif
    diffuse += product(product(light_color.rgb, max(dot(normal, direction), 0.0)), strength);
  }

  for (int i = 0; i < int(more.y); i++) {
    Headlight h = heads[i];
    vec3 from = v_world - h.place.xyz;
    float strength = head_strength(h, from);
    if (strength < 0.0005) continue;
    vec3 direction = -normalize(from);
    float facing = dot(normal, direction);
    if (facing <= 0.0) continue;
    strength *= head_reaches(h, from, dot(face, direction) < 0.0 ? -face : face, 4);
    diffuse += h.color.rgb * strength * facing;
#ifdef LIT
    highlight += h.color.rgb * material_slots[4].rgb * strength *
                 exp2(30.0 * log2(max(dot(2.0 * dot(to_eye, normal) * normal - to_eye, direction), 1e-5)));
#endif
  }

  vec3 shade = vec3(1.0);  // (a material that reads no vertex color takes no light)
  if (kColor) {
    // (All white: a sign, which shows its picture as bright as it is.)
    if (min(v_color.r, min(v_color.g, v_color.b)) > 0.97) {
      shade = v_color.rgb;
    } else {
      vec3 facing = dot(normal, face) < 0.0 ? -normal : normal;
      shade = v_color.rgb * sky.w + fill_light(facing) + lamps_on(v_world, facing);
    }
    shade += diffuse;
  }

  float scale = kVertexAlpha ? v_color.a : 1.0;
  vec4 base = texture(sampler2DArray(tx0, tx0_sampler), vec3(v_uv.xy, float(v_layers.x)));
  vec3 color = base.rgb * material_slots[5].x;
  if (kShadeBase) color *= shade;
  float covered = 0.0;
#ifdef TWO
  vec4 detail = texture(sampler2DArray(tx1, tx1_sampler), vec3(v_uv.zw, float(v_layers.y)));
  vec3 detail_color = detail.rgb * material_slots[5].y;
  if (kShadeDetail) detail_color *= shade;
  float coverage = detail.a * scale;
  color = kBlend ? mix(color, detail_color, coverage) : color + detail_color * coverage;
  covered = detail.a;
  float alpha = clamp(base.a + detail.a, 0.0, 1.0);
#else
  float alpha = clamp(base.a * scale, 0.0, 1.0);
#endif
  if (kShadeResult) color *= shade;
  color += highlight;
#ifdef ENV
  vec3 reflection = 2.0 * dot(to_eye, normal) * normal - to_eye;
  color += texture(samplerCube(environment, environment_sampler), reflection).rgb * material_slots[2].y *
           (1.0 - covered);
#endif
#ifdef LIT
  if (projected) {
    vec2 uv_dark, uv_light;
    float dark = projector_reach(seen_from(58), light_slots[86], uv_dark);
    float light = projector_reach(seen_from(62), light_slots[87], uv_light);
    vec4 dark_texel = textureLod(sampler2DArray(darkening, darkening_sampler), vec3(uv_dark, 0.0), 0.0);
    vec4 light_texel = textureLod(sampler2DArray(lighting, lighting_sampler), vec3(uv_light, 0.0), 0.0);
    // (The game's own picture of the cars' shadows, where the lamps throw none.)
    if (dark != 0.0) color -= dot(dark_texel, vec4(1.0)) * dark * more.x;
    if (light != 0.0) color += light_texel.rgb * light * 3.0;
  }
#endif
  if (pass_slots[10].x != 0.0) color = max(color, vec3(0.0));

  if (!kNoTest) {
    uint function = uint(material_slots[7].x) & 7u;
    float reference = material_slots[7].y;
    if (!((alpha < reference && (function & 1u) != 0u) || (alpha == reference && (function & 2u) != 0u) ||
          (alpha > reference && (function & 4u) != 0u))) discard;
  }
  out_color = vec4(color, alpha) * pass_slots[11].x;
}
