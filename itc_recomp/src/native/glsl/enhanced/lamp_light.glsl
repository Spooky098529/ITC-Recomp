// The street lamps as lights (docs/vulkan-enhanced.md, "Lamp light"), what the course's and the
// cars' shaders share: this frame's lamps near the camera (native/lamp_light.cpp packs them) and
// the light everywhere else.

#define HEAD_SET 0
#define HEAD_BINDING 3
#include "headlights.glsl"

struct Lamp {
  vec4 place;  // in the world; w: 1 for a tunnel's
  vec4 color;  // with its brightness; w: its shadow maps (lamp_shadows.glsl)
};
const int kMostLamps = 8192;
layout(set = 0, binding = 0, std430) readonly buffer Lamps {
  vec4 corner;       // the grid's corner (x, z), a square's size, how many a side
  vec4 sky, city;    // the light from above and from below; sky.w: what's kept of the vertices'; city.w: how bright the lamps are
  vec4 more;         // x: 1 where the lamps throw no shadows, so the game's own under the cars stay; y: how many
                     // headlights and tail lights, z: 1 with them on, in place of the game's
  // The last frame's picture, for the cars' paint (car_mirror.glsl).
  vec4 mirror_eye;       // its eye, in the world; w: 0 without one, 2 to show what's found in it alone
  mat4 mirror_to_clip;   // from that eye
  vec4 mirror_cars[48];  // for each car: its middle now (w: its height from there, 0 for no car), its
                         // middle then (w: half its length), the way it pointed (w: half its width)
  Headlight heads[112];
  uvec2 squares[64 * 64];  // which part of `list` has the lamps that reach a square: from, to
  Lamp lamps[kMostLamps];
  uint list[];
};

#define SHADOW_SET 0
#define SHADOW_BINDING 1
#include "lamp_shadows.glsl"
// What reaches a surface, a little off it by how upright it is: a map's texels are coarse on walls.
float reaches(Lamp lamp, vec3 to_lamp, vec3 normal) {
  if (lamp.color.w == 0.0) return 1.0;
  float upright = sqrt(max(1.0 - normal.y * normal.y, 0.0));
  return lamp_reaches(lamp.color.w, normal * (0.03 + 0.03 * upright * to_lamp.y) - to_lamp, 0.35, 4);
}

// (lamp_light.cpp's kReach and kTunnelReach, squared.)
const float kReach2 = 100.0 * 100.0, kTunnelReach2 = 40.0 * 40.0;
const float kNear2 = 4.0 * 4.0;    // no brighter than from about here
const float kTunnelBounce = 0.15;  // what a tunnel's walls and road throw back, by eye

uvec2 lamps_near(vec3 position) {
  ivec2 at = ivec2(floor((position.xz - corner.xy) / corner.z));
  int side = int(corner.w);
  if (any(lessThan(at, ivec2(0))) || any(greaterThanEqual(at, ivec2(side)))) return uvec2(0u);
  return squares[at.y * side + at.x];
}

// How strongly a lamp lights what's `to_lamp` from it, but for the surface's angle: downward only,
// less with the distance squared.
float lamp_strength(vec3 to_lamp, float distance2, float reach2) {
  float left = clamp(1.0 - distance2 / reach2, 0.0, 1.0);
  return city.w * left * left / (distance2 + kNear2) * smoothstep(0.2, 0.4, to_lamp.y * inversesqrt(distance2));
}

vec3 fill_light(vec3 normal) { return mix(city.rgb, sky.rgb, smoothstep(-0.2, 0.6, normal.y)); }

// The lamps' light on a surface.
vec3 lamps_on(vec3 position, vec3 normal) {
  vec3 light = vec3(0.0);
  uvec2 near = lamps_near(position);
  for (uint n = near.x; n < near.y; n++) {
    Lamp lamp = lamps[list[n]];
    vec3 to_lamp = lamp.place.xyz - position;
    float distance2 = max(dot(to_lamp, to_lamp), 1e-4);
    bool tunnel = lamp.place.w > 0.0;
    float reach2 = tunnel ? kTunnelReach2 : kReach2;
    if (distance2 >= reach2) continue;
    float facing = dot(normal, to_lamp) * inversesqrt(distance2);
    float strength = lamp_strength(to_lamp, distance2, reach2) * max(facing, 0.0);
    if (strength * max(lamp.color.r, lamp.color.g) > 0.002) strength *= reaches(lamp, to_lamp, normal);
    if (tunnel) {
      float left = 1.0 - distance2 / kTunnelReach2;
      strength += city.w * kTunnelBounce * left * left / (distance2 + kNear2) * smoothstep(-0.5, 0.0, facing);
    }
    light += lamp.color.rgb * strength;
  }
  return light;
}
