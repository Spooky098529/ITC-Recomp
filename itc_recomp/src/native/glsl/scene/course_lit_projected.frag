// The course's lit materials (docs/archived_docs/shader-rework.md, step 3: the kind
// "lit_projected", pairs 2007-2013), pixel stage. A surface of one or two
// textures, lit by the course's four point lights (diffuse and a
// highlight), and, when the pass sets UseProjTex, by the light-space
// textures: light 0's shadow map, a mask for each light, and two projectors
// (one darkens, one adds light).
//
// Defines (one compile per material variant):
//   HAS_TX1                   a second texture (tx1) over the first
//   DETAIL_ADD, DETAIL_BLEND  how tx1 goes over tx0 (one of them with HAS_TX1)
//   SHADE_BASE, SHADE_DETAIL, SHADE_RESULT
//                             what the shade (vertex color plus diffuse
//                             light) multiplies: tx0, tx1, the result
//   HAS_COLOR                 the vertex color and the diffuse light shade
//                             the surface; without it the surface is
//                             unshaded and only the highlight is added
//
// Textures (set 3; views first, then a sampler each, in the same order):
//   tx0       stage 0, the group's layer class array, at the vertex's layer x
//   tx1       stage 1, the second class array, at layer y (HAS_TX1 only)
//   plshd00   stage 8, the headlight projector's depth (layer 0)
//   prjtx0    stage 9, the darkening projector's image (layer 0)
//   prjtx1    stage 10, the lighting projector's image (layer 0)
//   plmask00  stage 11, the lights' mask (layer 0)
#version 450

// --- blocks (set 1; draws/course.h) ---------------------------------------------
layout(set = 1, binding = 0, std140) uniform ScenePass { vec4 scene_pass[COURSE_PASS_SLOTS]; };
layout(set = 1, binding = 2, std140) uniform SceneLights { vec4 scene_lights[COURSE_LIGHTS_SLOTS]; };
layout(set = 1, binding = 3, std140) uniform SceneMaterial { vec4 scene_material[COURSE_MATERIAL_SLOTS]; };

const int kPassEye = 8;         // pass::kEye
const int kPassFlags = 10;      // pass::kFlags: x UseProjTex
const int kPassColorScale = COURSE_PASS_COLOR_SCALE; // pass::kColorScale: x
// lights::kPixelFirst + (c - 5) for each array of four lights.
const int kLightPosition = 3;        // PntLightPos (c8)
const int kLightAttenuation = 11;    // PntLightAtten (c16): 1 / (x*d^2 + y*d + z)
const int kLightSpotDirection = 19;  // SpotLightDir (c24)
const int kLightSpotCone = 27;       // SpotLightCone (c32)
const int kLightColor = 42;          // PntLightColor (c47): w > 0.5 when on
const int kLightSpecular = 50;       // PntLightSpecularColor (c55)
const int kProjectionPos = 86;       // lights::kProjectionPos: 2 slots
const int kShadowMapSize = 88;       // lights::kShadowMapSize: x
const int kMaterialSpecular = 4;     // material::kMatSpecularColor
const int kMaterialTexAlpha = 5;     // material::kModTexAlpha: x tx0's scale, y tx1's
const int kMaterialAlphaTest = 7;    // material::kAlphaTest: x the function, y the reference

// --- textures --------------------------------------------------------------------
#ifdef HAS_TX1
layout(set = 3, binding = 0) uniform texture2DArray tx0;
layout(set = 3, binding = 1) uniform texture2DArray tx1;
layout(set = 3, binding = 2) uniform texture2DArray plshd00;
layout(set = 3, binding = 3) uniform texture2DArray prjtx0;
layout(set = 3, binding = 4) uniform texture2DArray prjtx1;
layout(set = 3, binding = 5) uniform texture2DArray plmask00;
layout(set = 3, binding = 6) uniform sampler tx0_sampler;
layout(set = 3, binding = 7) uniform sampler tx1_sampler;
layout(set = 3, binding = 8) uniform sampler plshd00_sampler;
layout(set = 3, binding = 9) uniform sampler prjtx0_sampler;
layout(set = 3, binding = 10) uniform sampler prjtx1_sampler;
layout(set = 3, binding = 11) uniform sampler plmask00_sampler;
#else
layout(set = 3, binding = 0) uniform texture2DArray tx0;
layout(set = 3, binding = 1) uniform texture2DArray plshd00;
layout(set = 3, binding = 2) uniform texture2DArray prjtx0;
layout(set = 3, binding = 3) uniform texture2DArray prjtx1;
layout(set = 3, binding = 4) uniform texture2DArray plmask00;
layout(set = 3, binding = 5) uniform sampler tx0_sampler;
layout(set = 3, binding = 6) uniform sampler plshd00_sampler;
layout(set = 3, binding = 7) uniform sampler prjtx0_sampler;
layout(set = 3, binding = 8) uniform sampler prjtx1_sampler;
layout(set = 3, binding = 9) uniform sampler plmask00_sampler;
#endif

// --- from the vertex stage (course_lit_projected.vert) ---------------------------
layout(location = 0) in vec3 v_world;
layout(location = 1) in vec3 v_normal;
layout(location = 2) in vec4 v_uv;
layout(location = 3) in vec4 v_color;
layout(location = 4) in vec4 v_shadow;
layout(location = 5) in vec4 v_projector0;
layout(location = 6) in vec4 v_projector1;
layout(location = 7) in vec4 v_mask[4];
layout(location = 11) flat in uvec2 v_layers;

layout(location = 0) out vec4 out_color;

// --- helpers ---------------------------------------------------------------------
// A factor on a color where 0 times anything is 0 (a light's falloff can be
// infinite at its position; plain multiplication would give NaN there).
vec3 scaled(vec3 color, float factor) {
  if (factor == 0.0) return vec3(0.0);
  return mix(color * factor, vec3(0.0), equal(color, vec3(0.0)));
}
float product(float a, float b) { return (a == 0.0 || b == 0.0) ? 0.0 : a * b; }

// A light-space position as texture coordinates (y down) and depth, and
// whether it is inside the light's frustum.
bool light_space(vec4 position, out vec2 uv, out float depth) {
  vec3 p = position.xyz / position.w;
  uv = vec2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5);
  depth = p.z;
  return abs(p.x) < 1.0 && abs(p.y) < 1.0 && depth > 0.0 && depth < 1.0;
}

// The shadow map's 16 taps, in texels around the point.
const vec2 kShadowTaps[16] = vec2[](
    vec2(0.460800, -2.403328), vec2(-0.708608, -0.888832), vec2(1.925120, -1.630208),
    vec2(0.791552, -2.091008), vec2(-0.936960, -0.435200), vec2(-1.236992, -1.226752),
    vec2(1.760256, -0.771072), vec2(-0.051200, 0.107520), vec2(-1.241088, 1.167360),
    vec2(-1.899520, -0.004096), vec2(0.662528, 0.181248), vec2(0.700416, 0.279552),
    vec2(0.431104, 0.830464), vec2(-1.482752, 2.145280), vec2(2.423808, 0.549888),
    vec2(0.555008, 1.526784));

// How much of light 0 the shadow map lets through: the share of taps whose
// stored depth isn't in front of the point; 1 outside the map.
float shadow(vec4 position) {
  vec2 uv;
  float depth;
  bool inside = light_space(position, uv, depth);
  vec2 texel = vec2(1.0 / scene_lights[kShadowMapSize].x);
  float lit = 0.0;
  for (int k = 0; k < 16; k++) {
    // A render target: one level.
    float stored = textureLod(sampler2DArray(plshd00, plshd00_sampler),
                              vec3(uv + kShadowTaps[k] * texel, 0.0), 0.0).x;
    if (stored < depth) lit += 1.0;
  }
  return inside ? lit / 16.0 : 1.0;
}

// A light's mask at the point: 0 outside its frustum.
float mask(vec4 position) {
  vec2 uv;
  float depth;
  bool inside = light_space(position, uv, depth);
  float m = texture(sampler2DArray(plmask00, plmask00_sampler), vec3(uv, 0.0)).x;
  return inside ? m : 0.0;
}

// How much a projector reaches the point (0 where it doesn't): how much the
// surface faces it (the interpolated normal, not normalized) times its
// height fade (out over 3 units from ProjectionPos.w); uv its texture
// coordinates.
float projector(vec4 position, vec4 projection, out vec2 uv) {
  float facing = dot(v_normal, projection.xyz);
  float fade = 1.0 - clamp(abs(projection.w - v_world.y) / 3.0, 0.0, 1.0);
  vec2 t = position.xy / position.w * 0.5 + 0.5;
  uv = vec2(t.x, 1.0 - t.y);
  bool reaches = position.z / position.w < 1.0 && position.z > 0.0 && facing > 0.0 &&
                 fade > 0.0 && all(greaterThan(t, vec2(0.0))) && all(lessThan(t, vec2(1.0)));
  return reaches ? facing * fade : 0.0;
}

bool alpha_test(float alpha) {
  uint function = uint(scene_material[kMaterialAlphaTest].x) & 7u;
  float reference = scene_material[kMaterialAlphaTest].y;
  // gpu::CompareOp: bit 0 less, bit 1 equal, bit 2 greater (7 always, 0 never).
  return (alpha < reference && (function & 1u) != 0u) ||
         (alpha == reference && (function & 2u) != 0u) ||
         (alpha > reference && (function & 4u) != 0u);
}

void main() {
  vec3 n = normalize(v_normal);
  vec3 to_eye = normalize(scene_pass[kPassEye].xyz - v_world);
  vec3 reflected = 2.0 * dot(to_eye, n) * n - to_eye;
  bool projected = scene_pass[kPassFlags].x != 0.0;

  // The light-space textures count only when projected, so they're read
  // only then (UseProjTex is the pass's: the branch is the same for the
  // whole draw). The shadow map and the projectors' images are render
  // targets of one level, read at level 0, what an implicit level gives
  // them. The mask is a game texture that may have mips: it keeps its
  // implicit level, defined in a branch every pixel of the draw takes alike.
  float light_shadow = 1.0;
  float light_masks[4] = float[](1.0, 1.0, 1.0, 1.0);
  float darken = 0.0, lighten = 0.0;
  vec4 darken_texel = vec4(0.0), lighten_texel = vec4(0.0);
  if (projected) {
    light_shadow = shadow(v_shadow);
    light_masks = float[](mask(v_mask[0]), mask(v_mask[1]), mask(v_mask[2]), mask(v_mask[3]));
    vec2 darken_uv, lighten_uv;
    darken = projector(v_projector0, scene_lights[kProjectionPos], darken_uv);
    lighten = projector(v_projector1, scene_lights[kProjectionPos + 1], lighten_uv);
    darken_texel = textureLod(sampler2DArray(prjtx0, prjtx0_sampler), vec3(darken_uv, 0.0), 0.0);
    lighten_texel =
        textureLod(sampler2DArray(prjtx1, prjtx1_sampler), vec3(lighten_uv, 0.0), 0.0);
  }

  // The four point lights.
  vec3 diffuse = vec3(0.0), specular = vec3(0.0);
  vec3 material_specular = scene_material[kMaterialSpecular].rgb;
  for (int i = 0; i < 4; i++) {
    vec4 light_color = scene_lights[kLightColor + i];
    if (light_color.w <= 0.5) continue;
    vec3 to_light = scene_lights[kLightPosition + i].xyz - v_world;
    float distance2 = dot(to_light, to_light);
    vec3 direction = to_light * inversesqrt(distance2);
    vec3 falloff = scene_lights[kLightAttenuation + i].xyz;
    float attenuation = 1.0 / (falloff.x * distance2 + falloff.y * sqrt(distance2) + falloff.z);
    vec4 cone = scene_lights[kLightSpotCone + i];
    float cosine = dot(direction, scene_lights[kLightSpotDirection + i].xyz);
    float spot = cosine > cone.x ? 1.0 : (cosine - cone.y) * cone.z;
    if (spot <= 0.0) continue;
    float through = 1.0;
    if (projected) through = (i == 0 ? light_shadow : 1.0) * light_masks[i];
    float strength = product(spot * attenuation, through);
    diffuse += scaled(scaled(light_color.rgb, max(dot(n, direction), 0.0)), strength);
    // The highlight: cosine^30, the cosine kept off 0.
    float highlight = exp2(30.0 * log2(max(dot(reflected, direction), 1e-5)));
    specular += scaled(scaled(scene_lights[kLightSpecular + i].rgb * material_specular,
                              highlight),
                       strength);
  }

  // The surface.
#ifdef HAS_COLOR
  vec3 shade = v_color.rgb + diffuse;
#else
  vec3 shade = vec3(1.0);
#endif
  vec2 tex_alpha = scene_material[kMaterialTexAlpha].xy;
  vec4 base = texture(sampler2DArray(tx0, tx0_sampler), vec3(v_uv.xy, float(v_layers.x)));
  vec3 color = base.rgb * tex_alpha.x;
#ifdef SHADE_BASE
  color *= shade;
#endif
#ifdef HAS_TX1
  vec4 detail = texture(sampler2DArray(tx1, tx1_sampler), vec3(v_uv.zw, float(v_layers.y)));
  vec3 detail_color = detail.rgb * tex_alpha.y;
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
  color += specular;

  // The projectors: the first darkens by the sum of its channels, the
  // second adds its color three times over.
  if (projected) {
    if (darken != 0.0) color -= dot(darken_texel, vec4(1.0)) * darken;
    vec3 added = lighten != 0.0 ? lighten_texel.rgb * lighten * 3.0 : vec3(0.0);
    color = max(color + added, 0.0);
  }

  if (!alpha_test(alpha)) discard;
  out_color = vec4(color, alpha) * scene_pass[kPassColorScale].x;
}
