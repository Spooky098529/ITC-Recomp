// The course's lit, normal-mapped surfaces (docs/archived_docs/shader-rework.md, step 3:
// the kind "lit_projected_bump", shader pairs 2014-2020): the pixel stage.
//
// A color texture (tx0), an optional second one over it (tx1), a normal map
// (btx0) along the vertex's tangent frame, lit by the course's four point
// lights (diffuse and a highlight). When the pass sets UseProjTex, the
// light-space textures apply too: light 0's shadow map, each light's mask,
// and two projectors (one darkens, one adds light).
//
// Defines (one compile per shader pair):
//   TWO_UVS        tx1 at the second coordinates, the normal map a game
//                  texture (pairs 2015-2020); without it the normal map is
//                  stage 1's layer class (pair 2014)
//   DETAIL_ADD     tx1 added over tx0 by its alpha
//   DETAIL_BLEND   tx1 blended over tx0 by its alpha
//   VERTEX_COLOR   the vertex color and the diffuse light shade the surface;
//                  without it only the highlight is lit
//   SHADE_BASE, SHADE_DETAIL, SHADE_RESULT  what the shade multiplies: tx0,
//                  tx1, the result
//
// Pairs: 2014 VERTEX_COLOR SHADE_RESULT; 2015 TWO_UVS DETAIL_ADD
// VERTEX_COLOR SHADE_BASE; 2016 TWO_UVS DETAIL_BLEND VERTEX_COLOR
// SHADE_RESULT; 2017 TWO_UVS DETAIL_BLEND VERTEX_COLOR SHADE_DETAIL
// SHADE_RESULT; 2018 TWO_UVS DETAIL_ADD; 2019 TWO_UVS DETAIL_BLEND
// VERTEX_COLOR SHADE_DETAIL; 2020 TWO_UVS DETAIL_BLEND.
#version 450

// --- blocks (draws/course.h; set 1, bindings 0, 2 and 3) ---------------------
const int kPassSlots = COURSE_PASS_SLOTS;     // pass::kSlots
const int kLightsSlots = COURSE_LIGHTS_SLOTS;   // lights::kSlots
const int kMaterialSlots = COURSE_MATERIAL_SLOTS;  // material::kSlots

layout(set = 1, binding = 0, std140) uniform CoursePass { vec4 pass_slots[kPassSlots]; };
layout(set = 1, binding = 2, std140) uniform CourseLights { vec4 light_slots[kLightsSlots]; };
layout(set = 1, binding = 3, std140) uniform CourseMaterial {
  vec4 material_slots[kMaterialSlots];
};

// pass
const int kEye = 8;          // pass::kEye
const int kFlags = 10;       // pass::kFlags: x UseProjTex
const int kColorScale = COURSE_PASS_COLOR_SCALE;  // pass::kColorScale: x
// lights (the pixel constants from slot 0, each light's at + i)
const int kLightPosition = 3;      // PntLightPos
const int kLightFalloff = 11;      // PntLightAtten: 1 / (x d^2 + y d + z)
const int kSpotDirection = 19;     // SpotLightDir
const int kSpotCone = 27;          // SpotLightCone
const int kLightColor = 42;        // PntLightColor: w over 0.5 when on
const int kLightHighlight = 50;    // PntLightSpecularColor
const int kProjectionPosition = 86;  // lights::kProjectionPos, 2 slots
const int kShadowMapSize = 88;       // lights::kShadowMapSize: x the width in texels
// material
const int kMatSpecularColor = 4;  // material::kMatSpecularColor
const int kModTexAlpha = 5;       // material::kModTexAlpha: x tx0's scale, y tx1's
const int kAlphaTest = 7;         // material::kAlphaTest: x gpu::CompareOp, y the reference

// --- textures (set 3: the views, then a sampler for each) -----------------------
#ifdef TWO_UVS
// tx0 stage 0, tx1 stage 1 (layer classes), btx0 stage 2 (a game texture),
// plshd00 stage 8, prjtx0 9, prjtx1 10, plmask00 11.
layout(set = 3, binding = 0) uniform texture2DArray tx0;
layout(set = 3, binding = 1) uniform texture2DArray tx1;
layout(set = 3, binding = 2) uniform texture2DArray btx0;
layout(set = 3, binding = 3) uniform texture2DArray plshd00;
layout(set = 3, binding = 4) uniform texture2DArray prjtx0;
layout(set = 3, binding = 5) uniform texture2DArray prjtx1;
layout(set = 3, binding = 6) uniform texture2DArray plmask00;
layout(set = 3, binding = 7) uniform sampler tx0_sampler;
layout(set = 3, binding = 8) uniform sampler tx1_sampler;
layout(set = 3, binding = 9) uniform sampler btx0_sampler;
layout(set = 3, binding = 10) uniform sampler plshd00_sampler;
layout(set = 3, binding = 11) uniform sampler prjtx0_sampler;
layout(set = 3, binding = 12) uniform sampler prjtx1_sampler;
layout(set = 3, binding = 13) uniform sampler plmask00_sampler;
#else
// tx0 stage 0, btx0 stage 1 (layer classes), plshd00 stage 8, prjtx0 9,
// prjtx1 10, plmask00 11.
layout(set = 3, binding = 0) uniform texture2DArray tx0;
layout(set = 3, binding = 1) uniform texture2DArray btx0;
layout(set = 3, binding = 2) uniform texture2DArray plshd00;
layout(set = 3, binding = 3) uniform texture2DArray prjtx0;
layout(set = 3, binding = 4) uniform texture2DArray prjtx1;
layout(set = 3, binding = 5) uniform texture2DArray plmask00;
layout(set = 3, binding = 6) uniform sampler tx0_sampler;
layout(set = 3, binding = 7) uniform sampler btx0_sampler;
layout(set = 3, binding = 8) uniform sampler plshd00_sampler;
layout(set = 3, binding = 9) uniform sampler prjtx0_sampler;
layout(set = 3, binding = 10) uniform sampler prjtx1_sampler;
layout(set = 3, binding = 11) uniform sampler plmask00_sampler;
#endif

// --- from the vertex stage --------------------------------------------------------
layout(location = 0) in vec3 v_world;
layout(location = 1) in vec3 v_normal;
layout(location = 2) in vec4 v_tangent;
layout(location = 3) in vec4 v_uv;
layout(location = 4) in vec4 v_color;
layout(location = 5) flat in uvec2 v_layers;
layout(location = 6) in vec4 v_shadow;
layout(location = 7) in vec4 v_projection0;
layout(location = 8) in vec4 v_projection1;
layout(location = 9) in vec4 v_masks[4];

layout(location = 0) out vec4 out_color;

// 0 times anything is 0, even infinity (a light's falloff or a highlight's
// power can be infinite; the console multiplies this way).
float product(float a, float b) { return (a == 0.0 || b == 0.0) ? 0.0 : a * b; }
vec3 product(vec3 color, float factor) {
  return vec3(product(color.r, factor), product(color.g, factor), product(color.b, factor));
}

// Light-space coordinates: inside the light's frustum when x and y are
// within -1 to 1 and the depth within 0 to 1 after dividing by w. The
// textures' y points down.
bool light_space(vec4 coords, out vec2 uv, out float depth) {
  vec3 p = coords.xyz / coords.w;
  uv = vec2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5);
  depth = p.z;
  return abs(p.x) < 1.0 && abs(p.y) < 1.0 && depth > 0.0 && depth < 1.0;
}

// The shadow map's 16 taps around the point (in texels): the share whose
// stored depth is nearer the light than the point; 1 outside the map.
const vec2 kShadowTaps[16] = vec2[](
    vec2(0.460800, -2.403328), vec2(-0.708608, -0.888832), vec2(1.925120, -1.630208),
    vec2(0.791552, -2.091008), vec2(-0.936960, -0.435200), vec2(-1.236992, -1.226752),
    vec2(1.760256, -0.771072), vec2(-0.051200, 0.107520), vec2(-1.241088, 1.167360),
    vec2(-1.899520, -0.004096), vec2(0.662528, 0.181248), vec2(0.700416, 0.279552),
    vec2(0.431104, 0.830464), vec2(-1.482752, 2.145280), vec2(2.423808, 0.549888),
    vec2(0.555008, 1.526784));

float shadow_light(vec4 coords) {
  vec2 uv;
  float depth;
  bool inside = light_space(coords, uv, depth);
  vec2 texel = vec2(1.0 / light_slots[kShadowMapSize].x);
  float behind = 0.0;
  for (int k = 0; k < 16; k++) {
    // A render target: one level.
    float stored = textureLod(sampler2DArray(plshd00, plshd00_sampler),
                              vec3(uv + kShadowTaps[k] * texel, 0.0), 0.0).x;
    behind += stored < depth ? 1.0 : 0.0;
  }
  return inside ? behind / 16.0 : 1.0;
}

// A light's mask: what of the light it lets through, 0 outside its frustum.
// (Sampled at every pixel, so its level is defined.)
float light_mask(vec4 coords) {
  vec2 uv;
  float depth;
  bool inside = light_space(coords, uv, depth);
  float mask = texture(sampler2DArray(plmask00, plmask00_sampler), vec3(uv, 0.0)).x;
  return inside ? mask : 0.0;
}

// How much a projector reaches the point (0 where it doesn't) and where
// on its image: by how much the surface faces it (the interpolated normal,
// not the mapped one), fading over 3 units above or below its height.
float projector_reach(vec4 coords, vec4 projector, out vec2 uv) {
  float facing = dot(v_normal, projector.xyz);
  float fade = 1.0 - clamp(abs(projector.w - v_world.y) / 3.0, 0.0, 1.0);
  vec2 t = coords.xy / coords.w * 0.5 + 0.5;
  uv = vec2(t.x, 1.0 - t.y);
  bool reaches = coords.z / coords.w < 1.0 && coords.z > 0.0 && facing > 0.0 && fade > 0.0 &&
                 all(greaterThan(t, vec2(0.0))) && all(lessThan(t, vec2(1.0)));
  return reaches ? facing * fade : 0.0;
}

bool alpha_test_passes(float alpha) {
  uint function = uint(material_slots[kAlphaTest].x) & 7u;  // gpu::CompareOp
  float reference = material_slots[kAlphaTest].y;
  return ((function & 1u) != 0u && alpha < reference) ||
         ((function & 2u) != 0u && alpha == reference) ||
         ((function & 4u) != 0u && alpha > reference);
}

void main() {
  vec2 uv0 = v_uv.xy;
  float layer0 = float(v_layers.x);

  // The normal from the map: its xyz (0-1 for -1 to 1) along the tangent,
  // the bitangent and the normal; its alpha scales the normal, so it dims
  // the light the point takes.
#ifdef TWO_UVS
  vec4 bump = texture(sampler2DArray(btx0, btx0_sampler), vec3(uv0, 0.0));
#else
  vec4 bump = texture(sampler2DArray(btx0, btx0_sampler), vec3(uv0, float(v_layers.y)));
#endif
  vec3 b = bump.xyz * 2.0 - 1.0;
  vec3 bitangent = cross(v_tangent.xyz, v_normal) * v_tangent.w;
  vec3 normal = normalize(b.x * v_tangent.xyz + b.y * bitangent + b.z * v_normal) * bump.a;

  vec3 to_eye = normalize(pass_slots[kEye].xyz - v_world);
  vec3 reflection = 2.0 * dot(to_eye, normal) * normal - to_eye;

  // What of each light the shadow map and the masks let through.
  bool projected = pass_slots[kFlags].x != 0.0;
  float through[4] = float[](1.0, 1.0, 1.0, 1.0);
  if (projected) {
    through[0] = shadow_light(v_shadow);
    for (int i = 0; i < 4; i++) through[i] *= light_mask(v_masks[i]);
  }

  // The point lights: on when their color's w is over 0.5; each with a
  // falloff and a spot cone (full inside the cosine x, (cosine - y) * z
  // outside, none at 0 or below).
  vec3 diffuse = vec3(0.0), highlight = vec3(0.0);
  vec3 specular_color = material_slots[kMatSpecularColor].rgb;
  for (int i = 0; i < 4; i++) {
    vec4 light_color = light_slots[kLightColor + i];
    if (light_color.w <= 0.5) continue;
    vec3 to_light = light_slots[kLightPosition + i].xyz - v_world;
    float distance2 = dot(to_light, to_light);
    vec3 direction = to_light * inversesqrt(distance2);
    vec3 falloff = light_slots[kLightFalloff + i].xyz;
    float attenuation = 1.0 / (falloff.x * distance2 + falloff.y * sqrt(distance2) + falloff.z);
    vec4 cone = light_slots[kSpotCone + i];
    float cosine = dot(direction, light_slots[kSpotDirection + i].xyz);
    float spot = cosine > cone.x ? 1.0 : (cosine - cone.y) * cone.z;
    if (spot <= 0.0) continue;
    float strength = product(product(spot, attenuation), through[i]);
    diffuse += product(product(light_color.rgb, max(dot(normal, direction), 0.0)), strength);
    float power = exp2(30.0 * log2(max(dot(reflection, direction), 1e-5)));
    highlight += product(product(light_slots[kLightHighlight + i].rgb * specular_color, power),
                         strength);
  }

  // The surface.
#ifdef VERTEX_COLOR
  vec3 shade = v_color.rgb + diffuse;
#else
  vec3 shade = vec3(1.0);
#endif
  vec2 tex_scale = material_slots[kModTexAlpha].xy;
  vec4 base = texture(sampler2DArray(tx0, tx0_sampler), vec3(uv0, layer0));
  vec3 color = base.rgb * tex_scale.x;
#ifdef SHADE_BASE
  color *= shade;
#endif
#ifdef TWO_UVS
  vec4 detail = texture(sampler2DArray(tx1, tx1_sampler), vec3(v_uv.zw, float(v_layers.y)));
  vec3 detail_color = detail.rgb * tex_scale.y;
#ifdef SHADE_DETAIL
  detail_color *= shade;
#endif
#if defined(DETAIL_ADD)
  color += detail_color * detail.a;
#elif defined(DETAIL_BLEND)
  color = mix(color, detail_color, detail.a);
#endif
  float alpha = clamp(base.a + detail.a, 0.0, 1.0);
#else
  float alpha = clamp(base.a, 0.0, 1.0);
#endif
#ifdef SHADE_RESULT
  color *= shade;
#endif
  color += highlight;

  // The projectors: the first darkens by the sum of its channels, the
  // second adds three times its color. Read only when projected; their
  // images are render targets of one level, read at level 0, what an
  // implicit level gives them.
  if (projected) {
    vec2 uv_dark, uv_light;
    float dark = projector_reach(v_projection0, light_slots[kProjectionPosition], uv_dark);
    float light = projector_reach(v_projection1, light_slots[kProjectionPosition + 1], uv_light);
    vec4 dark_texel = textureLod(sampler2DArray(prjtx0, prjtx0_sampler), vec3(uv_dark, 0.0), 0.0);
    vec4 light_texel =
        textureLod(sampler2DArray(prjtx1, prjtx1_sampler), vec3(uv_light, 0.0), 0.0);
    if (dark != 0.0) color -= dot(dark_texel, vec4(1.0)) * dark;
    vec3 added = light != 0.0 ? light_texel.rgb * light * 3.0 : vec3(0.0);
    color = max(color + added, 0.0);
  }

  if (!alpha_test_passes(alpha)) discard;
  out_color = vec4(color, alpha) * pass_slots[kColorScale].x;
}
