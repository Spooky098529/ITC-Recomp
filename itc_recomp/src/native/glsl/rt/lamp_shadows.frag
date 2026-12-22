#version 460
#extension GL_GOOGLE_include_directive : require
// The cars' shadows on the course from the street lamps (docs/ray-tracing.md),
// in place of the game's ground shadows: drawn over the main view once the
// course is in it and before the first car: the target is multiplied by the
// alpha, and the color given back, the cars' own light on the road (headlights,
// neon), which no lamp's shadow darkens. The neon tubes' light is added here too, and the
// cars' own lights' (headlights, tail and brake lights) on all of the course. The course's light
// is in its vertices, the lamps' with it, so this works out what share of it
// the cars take away: each lamp's that a car is in the way of, and of the light
// from all around (the sky, the city) what a car right above keeps out. Only
// the vulkan-rt backend's. Compiled by hand into
// native/generated_rt_lamp_shadows_frag.h, again after a change to scene.glsl:
//   glslc -O --target-env=vulkan1.3 -mfmt=c lamp_shadows.frag -o -

#include "scene.glsl"

layout(push_constant) uniform View {
  mat4 to_world;  // clip space to the world
  vec4 eye;
  vec4 area;      // the frame's x, y, width, height in the target
  ivec4 cars;     // x: the cars' first slot in `lights`, y: how many (two slots
                  // each: the place; its lamps' first slot and count), z: 1
                  // with the lamps' shadows
};
layout(location = 0) out vec4 out_color;

const uint kCourseMask = 1u, kCarsMask = 0xFEu;  // rt_scene.cpp's instance masks
const float kNearCar = 14.0;  // no shadow is this far from its car
// The light that isn't the lamps', beside a lamp's straight below it (1).
const float kAround = 0.35;
const int kAroundRays = 16, kLampRays = 4;
const float kAroundReach = 3.0, kLampRadius = 0.35;

void main() {
  vec2 at = (gl_FragCoord.xy - area.xy) / area.zw * 2.0 - 1.0;
  // The game's clip space has y up.
  vec4 point = to_world * vec4(at.x, -at.y, 0.5, 1.0);
  vec3 direction = normalize(point.xyz / point.w - eye.xyz);
  float spread = length(dFdy(direction));
  out_color = vec4(0.0, 0.0, 0.0, 1.0);
  Hit hit = trace(eye.xyz, direction, 0.01, 400.0, kCourseMask, 0.0, spread);
  if (!hit.there) return;
  vec3 position = eye.xyz + direction * hit.distance;
  vec3 facing = dot(hit.face, direction) > 0.0 ? -hit.face : hit.face;
  vec3 beams = hit.surface * car_lights_on(position + facing * 0.02, hit.normal, 0.0);
  out_color.rgb = beams;

  int nearest = -1;
  float distance2 = kNearCar * kNearCar;
  for (int i = 0; i < cars.y; i++) {
    vec3 from = lights[cars.x + 2 * i].xyz - position;
    if (dot(from, from) < distance2) {
      distance2 = dot(from, from);
      nearest = i;
    }
  }
  if (nearest < 0) return;
  vec3 neon = beams + hit.surface * neon_light(position + facing * 0.01, facing, kCarsMask, true);
  out_color.rgb = neon;
  if (cars.z == 0) return;  // no lamps' shadows
  // (Fades out toward its reach, so nothing ends in a line.)
  float shown = 1.0 - smoothstep(0.7 * kNearCar, kNearCar, sqrt(distance2));
  vec3 normal = facing;
  position += normal * 0.01;
  vec3 side = normalize(abs(normal.y) < 0.9 ? cross(normal, vec3(0.0, 1.0, 0.0))
                                            : cross(normal, vec3(1.0, 0.0, 0.0)));
  vec3 up = cross(normal, side);

  // From all around: rays spread by the cosine, the same for every pixel (no
  // noise; the steps between them are too small to see).
  float open = 0.0;
  for (int i = 0; i < kAroundRays; i++) {
    float r2 = (float(i) + 0.5) / float(kAroundRays), turn = float(i) * 2.39996323;
    vec3 ray = sqrt(r2) * (cos(turn) * side + sin(turn) * up) + sqrt(1.0 - r2) * normal;
    if (lit_by(position, ray, 0.0, kAroundReach, 0.0, kCarsMask)) open += 1.0;
  }
  vec3 all = vec3(kAround), left = vec3(kAround * open / float(kAroundRays));

  // Each lamp's share, of the ones that reach this point past the course.
  vec4 lamps = lights[cars.x + 2 * nearest + 1];
  for (uint i = 0u; i < uint(lamps.y); i++) {
    vec3 lamp = lights[uint(lamps.x) + 2u * i].xyz;
    vec3 to_lamp = lamp - position;
    float strength = lamp_strength(to_lamp);
    vec3 ray = normalize(to_lamp);
    vec3 light = lights[uint(lamps.x) + 2u * i + 1u].rgb * strength * max(dot(normal, ray), 0.0);
    if (max(light.r, max(light.g, light.b)) < 0.004) continue;
    if (!lit_by(position, ray, 0.08, length(to_lamp) - kLampShort, 0.0, kCourseMask)) continue;
    float seen = 0.0;
    for (int k = 0; k < kLampRays; k++) {
      // The lamp is this wide, level.
      float turn = (float(k) + 0.5) * 1.57079633;
      vec3 to_part = to_lamp + kLampRadius * vec3(cos(turn), 0.0, sin(turn));
      float distance = length(to_part);
      if (lit_by(position, to_part / distance, 0.0, distance, 0.0, kCarsMask)) seen += 1.0;
    }
    all += light;
    left += light * seen / float(kLampRays);
  }
  float share = mix(1.0, dot(left, vec3(1.0)) / dot(all, vec3(1.0)), shown);
  out_color = vec4(hit.added * (1.0 - share) + neon, share);
}
