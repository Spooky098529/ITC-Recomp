#version 460
#extension GL_GOOGLE_include_directive : require
// The course lit by the street lamps and the signs (docs/ray-tracing.md), each with rays for its
// shadow, in place of the light in its vertices' color (of which `baked` is
// kept). One for every kind of course material but the minimap's: the surface is
// glsl/scene/course_*.frag's. The cars' lights and the neon light it here too, and what's
// level (the road) reflects. Only the vulkan-rt backend's. Compiled by hand
// into native/generated_rt_course_lit.h, again after a change to scene.glsl, once
// for each set of textures (set 3: the views, then a sampler each):
//   VIEWS  how many; the first texture at 0, the second at 1 with TWO
//   BUMP   the normal map's place
//   ENV    the environment cube's place
//   OPAQUE no alpha test: hidden pixels are rejected before their rays

#include "scene.glsl"

#ifdef OPAQUE
layout(early_fragment_tests) in;
#endif

layout(push_constant) uniform CourseConstants {
  uint variant;      // draws/course.h's
  uint cars_first;   // the cars' places in `lights`, two slots each
  uint cars;
  float baked;       // how much of the vertex color's light is kept
};

layout(set = 1, binding = 0, std140) uniform CoursePass { vec4 pass_slots[12]; };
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

layout(location = 0) in vec3 v_world;
layout(location = 1) in vec3 v_normal;
layout(location = 2) in vec4 v_tangent;
layout(location = 3) in vec4 v_uv;
layout(location = 4) in vec4 v_color;
layout(location = 5) flat in uvec2 v_layers;
layout(location = 0) out vec4 out_color;

const float kGlassReach = 20000.0;  // the buildings' glass's reflections
// The glass isn't quite even: its reflection is spread this much, and it gives back this share of
// what the game's material says (by eye).
const float kGlassRough = 0.03, kGlassShare = 0.75;
const int kGlassRays = 8;
const float kNearCar = 14.0;  // soft shadows this near one

// The road's reflections: the lamps and the cars' lights, which no ray can hit, by that;
// the rest (signs, buildings, cars, the sky) by rays spread as its roughness spreads them.
// `checked`: the shadow rays the light on it had, from this same `position`.
vec3 road_reflection(vec3 position, vec3 normal, vec3 to_eye, float eye_distance, Checked checked) {
  vec3 light = vec3(0.0);
  uint first = uint(lights[1].z), grid = uint(lights[2].w);
  uvec2 list = in_grid(grid, position);
  float least = lamp_least(first, grid, list, position, normal, to_eye);
  LampShare share = LampShare(vec3(0.0), 0.0, 0.0);
  for (uint n = list.x; n < list.y; n++) {
    uint i = of_grid(grid, n);
    vec3 to_lamp = lights[first + 2u * i].xyz - position;
    float distance2 = dot(to_lamp, to_lamp);
    if (distance2 >= (lights[first + 2u * i].w > 0.0 ? kTunnelReach2 : kLampReach2)) continue;
    float away = sqrt(distance2);
    vec3 color = lights[first + 2u * i + 1u].rgb * lamp_strength(to_lamp) * road_lobe(normal, to_eye, to_lamp / away);
    if (max(color.r, max(color.g, color.b)) < 0.003) continue;
    if (not_checked(color, least, share)) continue;
    bool seen;
    if (!lamp_known(checked, n - list.x, seen)) seen = lit_by(position, to_lamp / away, 0.0, away - kLampShort, 0.0, 0xFFu);
    if (seen) light += color;
    lamp_checked(color, seen ? 1.0 : 0.0, share);
  }
  light += lamps_unchecked(share);
  for (uint i = 0u; i < car_lights(); i++) {
    CarLight l = car_light(i, position);
    vec3 color = l.color * road_lobe(normal, to_eye, l.direction);
    if (max(color.r, max(color.g, color.b)) < 0.003) continue;
    bool seen;
    if (!car_light_known(checked, i, seen)) seen = lit_by(position, l.direction, 0.02, l.distance - kCarLightShort, 0.0, 0xFFu);
    if (seen) light += color;
  }
  float strength = (0.02 + 0.35 * pow(1.0 - max(dot(normal, to_eye), 0.0), 5.0)) *
                   (1.0 - smoothstep(0.6 * kRoadFar, kRoadFar, eye_distance));
  if (strength < 1.0 / 255.0) return light;
  vec3 seen = vec3(0.0), facing;
  if (lights[7].x > 0.0 && lights[7].z > 0.0 && denoised(gl_FragCoord.xy, position, normal, 2, seen, facing)) {
    return light + seen * strength;
  }
  vec3 on_hits = vec3(0.0);
  float hits = 0.0;
  int rays = int(lights[6].z);
  for (int k = 0; k < rays; k++) {
    // From none out; the light on what the first hits stands for the others'.
    vec3 ray;
    if (!road_ray(normal, to_eye, vec2(float(k) / float(rays), float(k) * 0.38196601), ray)) continue;
    hits += 1.0;
    Hit hit = trace(position, ray, 0.02, kSeenFar, 0xFFu, 0.0, 0.5 * kRoadRough);
    if (!hit.there) continue;
    if (k == 0 && max(hit.surface.r, max(hit.surface.g, hit.surface.b)) > 0.0) {
      on_hits = light_on_seen(position + ray * hit.distance + hit.normal * 0.02, hit.normal);
    }
    seen += clamp(hit.color + hit.surface * on_hits, 0.0, 1.0);
  }
  return light + seen / max(hits, 1.0) * strength;
}

void main() {
  vec3 to_eye = normalize(pass_slots[8].xyz - v_world);
  vec3 face = normalize(cross(dFdx(v_world), dFdy(v_world)));
  if (dot(face, to_eye) < 0.0) face = -face;

  Surface s;
  float scale = (variant & kVertexAlpha) != 0u ? v_color.a : 1.0;
  vec4 base = texture(sampler2DArray(tx0, tx0_sampler), vec3(v_uv.xy, float(v_layers.x)));
  s.color = base.rgb * material_slots[5].x;
#ifdef TWO
  vec4 detail = texture(sampler2DArray(tx1, tx1_sampler), vec3(v_uv.zw, float(v_layers.y)));
  s.detail = vec4(detail.rgb * material_slots[5].y, detail.a * scale);
  s.alpha = clamp(base.a + detail.a, 0.0, 1.0);
#else
  s.detail = vec4(0.0);
  s.alpha = clamp(base.a * scale, 0.0, 1.0);
#endif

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
  if (dot(normal, face) < 0.0) normal = -normal;

#ifndef OPAQUE
  uint function = uint(material_slots[7].x) & 7u;
  float reference = material_slots[7].y;
  if (!(function == 7u || (s.alpha < reference && (function & 1u) != 0u) ||
        (s.alpha == reference && (function & 2u) != 0u) ||
        (s.alpha > reference && (function & 4u) != 0u))) discard;
#endif

  Checked checked = kNoneChecked;
  vec3 shade = vec3(1.0);  // (a material that reads no vertex color takes no light)
  // (Nor does a sign, as far as it shows its picture as bright as it is: --rt_sign_glow.)
  float shining = shines(v_color.rgb) ? lights[3].w : 0.0;
  if ((variant & kColor) != 0u && shining < 1.0) {
    bool near = false;
    for (uint i = 0u; i < cars; i++) {
      near = near || distance(lights[cars_first + 2u * i].xyz, v_world) < kNearCar;
    }
    shade = v_color.rgb * baked;
    if (!gl_HelperInvocation) shade += lamps_on(v_world + face * 0.02, normal, near ? int(lights[4].w) : 1, checked) +
                                       signs_on(v_world + face * 0.02, normal, 0.0) +
                                       ambient_here(gl_FragCoord.xy, v_world + face * 0.02, dot(normal, normal) > 0.01 ? normalize(normal) : face,
                                                  smoothstep(100.0, 200.0, distance(pass_slots[8].xyz, v_world)),
                                                  int(lights[6].x)) +
                                       car_lights_on(v_world + face * 0.02, normal, 0.0, checked);
    if (near && !gl_HelperInvocation) shade += neon_light(v_world + face * 0.01, face, 0xFEu, true);
    shade = mix(shade, vec3(1.0), shining);
  }
  vec3 color = course_color(variant, s, shade);
#ifndef ENV
  // (What's level and lit: the road, mostly.)
  float level = smoothstep(0.85, 0.95, face.y) * lights[4].y;
  if (level > 0.0 && (variant & kColor) != 0u && !gl_HelperInvocation) {
    vec3 up = normalize(mix(face, dot(normal, normal) > 0.01 ? normalize(normal) : face, 0.3));
    // The stones that are brighter than what's around them catch it, the gaps don't.
    const vec3 kWeights = vec3(0.299, 0.587, 0.114);
    float around = dot(textureLod(sampler2DArray(tx0, tx0_sampler), vec3(v_uv.xy, float(v_layers.x)), 5.0).rgb, kWeights);
    float stone = clamp(dot(base.rgb, kWeights) / max(around, 0.01), 0.0, 2.0);
    color += road_reflection(v_world + face * 0.02, up, to_eye, distance(pass_slots[8].xyz, v_world), checked) * level *
             stone * stone;
  }
#endif
#ifdef ENV
  vec3 reflection = 2.0 * dot(to_eye, normal) * normal - to_eye;
  // What's really there, the sky too, in place of the game's picture of a street.
  float strength = material_slots[2].y * (1.0 - s.detail.a) * kGlassShare;
  if (strength > 1.0 / 255.0 && !gl_HelperInvocation) {
    float width = length(dFdx(v_world)) + length(dFdy(v_world));
    float spread = min(max(length(dFdx(reflection)), length(dFdy(reflection))), 0.5);
    vec3 from = v_world + face * 0.02;
    vec3 facing = normalize(normal), side = normalize(cross(facing, vec3(0.0, 1.0, 0.01)));
    // (Each pixel's rays turned by its own angle, the same every frame.)
    float turned = 6.2831853 * fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715))));
    vec3 seen = vec3(0.0), on_hits = vec3(0.0);
    bool lit = false;
    for (int k = 0; k < kGlassRays; k++) {
      float u = 0.8 * (float(k) + 0.5) / float(kGlassRays), turn = float(k) * 2.39996323 + turned;
      vec3 tilted = normalize(facing + kGlassRough * sqrt(u / (1.0 - u)) *
                                           (cos(turn) * side + sin(turn) * cross(facing, side)));
      vec3 ray = reflect(-to_eye, tilted);
      Hit hit = trace(from, ray, 0.02, kGlassReach, 0xFFu, width, spread + kGlassRough);
      if (!lit && max(hit.surface.r, max(hit.surface.g, hit.surface.b)) > 0.0) {
        // (The light on the first stands for the others'.)
        lit = true;
        vec3 at = from + ray * hit.distance + hit.normal * 0.02;
        on_hits = lamps_on(at, hit.normal, 1) + signs_on(at, hit.normal, 0.0);
        if (hit.distance < 60.0) on_hits += car_lights_on(at, hit.normal, 0.0);
      }
      seen += (hit.color + hit.surface * on_hits) / float(kGlassRays);
    }
    color += seen * strength;
  }
#endif
  out_color = vec4(max(color, vec3(0.0)), s.alpha) * pass_slots[11].x;
}
