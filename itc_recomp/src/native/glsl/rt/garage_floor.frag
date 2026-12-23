#version 460
#extension GL_GOOGLE_include_directive : require
// The garage's floor (docs/ray-tracing.md, step 19; native/rt_garage.cpp): the game has none, only
// the car drawn again upside down. Drawn over the backdrop before the car: a polished level
// surface with the car reflected in it, a little blurred, and the garage's lamps on it with the
// car's shadow. The target is multiplied by the alpha (what the car keeps from the backdrop's own
// floor) and the color added; its depth is written, for the upscaler. Only the vulkan-rt
// backend's. Compiled by hand into native/generated_rt_garage_floor_frag.h, again after a change
// to scene.glsl:
//   glslc -O --target-env=vulkan1.3 -mfmt=c garage_floor.frag -o -

#include "scene.glsl"

layout(push_constant) uniform View {
  mat4 to_world;  // clip space to the world
  vec4 eye;
  vec4 area;      // the frame's x, y, width, height in the target
  ivec4 first;    // x: the floor's numbers' first slot in `lights`
};
layout(location = 0) out vec4 out_color;

// RtScene::AddGarageFloor's: 0 to 3 the world to clip space, 4 the floor's height, how far it
// reaches from its middle, how much it reflects straight on and its color, 5 the middle's x and z
// and how rough it is.
vec4 number(uint i) { return lights[uint(first.x) + i]; }

const uint kCarsMask = 0xFEu;  // rt_scene.cpp's instance masks
const int kReflectionRays = 16, kAroundRays = 16, kLampRays = 8;
// What the floor gives back of the neon under the car: more than of the lamps, or it'd hardly show.
const float kNeonColor = 0.15;
const float kAroundReach = 2.0, kSeen = 12.0;

void main() {
  vec2 at = (gl_FragCoord.xy - area.xy) / area.zw * 2.0 - 1.0;
  // The game's clip space has y up.
  vec4 point = to_world * vec4(at.x, -at.y, 0.0, 1.0);
  vec3 direction = normalize(point.xyz / point.w - eye.xyz);
  float spread = length(dFdy(direction));
  vec4 floor_ = number(4u), more = number(5u);
  float distance = direction.y < -1e-4 ? (floor_.x - eye.y) / direction.y : -1.0;
  vec3 position = eye.xyz + direction * distance;
  float shown = 1.0 - smoothstep(0.35 * floor_.y, floor_.y, length(position.xz - more.xy));
  if (distance <= 0.0 || shown <= 0.0) discard;
  vec4 clip = mat4(number(0u), number(1u), number(2u), number(3u)) * vec4(position, 1.0);
  gl_FragDepth = clamp(clip.z / clip.w, 0.0, 1.0);

  const vec3 up = vec3(0.0, 1.0, 0.0);
  // (Each pixel's rays turned by its own angle, the same every frame.)
  float turned = 6.2831853 * fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715))));

  // The car in it, blurred the more the farther it is from the floor.
  vec3 seen = vec3(0.0);
  float covered = 0.0;
  for (int i = 0; i < kReflectionRays; i++) {
    float u = 0.8 * (float(i) + 0.5) / float(kReflectionRays), turn = float(i) * 2.39996323 + turned;
    float tilt = more.z * sqrt(u / (1.0 - u));
    vec3 ray = reflect(direction, normalize(vec3(tilt * cos(turn), 1.0, tilt * sin(turn))));
    if (ray.y <= 0.001) continue;
    Hit hit = trace(position, ray, 0.0, kSeen, kCarsMask, spread * distance, spread + more.z * 0.5);
    if (!hit.there) continue;
    vec3 there = position + ray * hit.distance + hit.normal * 0.02;
    vec3 color = hit.color;
    if (max(hit.surface.r, max(hit.surface.g, hit.surface.b)) > 0.0) {
      color += hit.surface * (lamps_on(there, hit.normal, 1) + neon_light(there, hit.normal, kCarsMask, false));
    }
    seen += clamp(color, 0.0, 1.0);
    covered += 1.0;
  }
  float away = 1.0 + direction.y, away2 = away * away;  // (1 seen along the floor)
  float reflects = mix(floor_.z, 1.0, away2 * away2 * away);
  seen *= reflects / float(kReflectionRays);
  covered *= reflects / float(kReflectionRays);

  // The lamps on it, and what the car keeps out of the light from all around.
  float open = 0.0;
  for (int i = 0; i < kAroundRays; i++) {
    float r2 = (float(i) + 0.5) / float(kAroundRays), turn = float(i) * 2.39996323 + turned;
    vec3 ray = vec3(sqrt(r2) * cos(turn), sqrt(1.0 - r2), sqrt(r2) * sin(turn));
    if (lit_by(position, ray, 0.0, kAroundReach, 0.0, kCarsMask)) open += 1.0 / float(kAroundRays);
  }
  vec3 light = lamps_on(position + up * 0.002, up, kLampRays) + ambient_flat(up) * open;
  vec3 neon = kNeonColor * neon_light(position + up * 0.002, up, kCarsMask, true);
  out_color = vec4((seen + (floor_.w * light + neon) * (1.0 - covered)) * shown, mix(1.0, open * (1.0 - covered), shown));
}
