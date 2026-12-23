// What the street lamps don't reach (docs/vulkan-enhanced.md, "Lamp shadows"): the maps
// lamp_shadows.vert draws, read. SHADOW_SET and SHADOW_BINDING: where they are.

const float kWide = 4.7;     // a map's half-width a meter under the lamp: 78 degrees to each side
const float kNearest = 1.0;  // nothing nearer to the lamp throws a shadow (its own housing)

layout(set = SHADOW_SET, binding = SHADOW_BINDING) uniform sampler2DArrayShadow course_maps;
layout(set = SHADOW_SET, binding = SHADOW_BINDING + 1) uniform sampler2DArrayShadow car_maps;

// How much of a lamp reaches a place `below` it (from the lamp, meters): `maps` its layers plus 1,
// the cars' times 256, 0 for none. `sheet`: what's this near over the place throws no shadow from
// the course (the road's markings are sheets up to 25 cm over it). `taps` 1 or 4.
float lamp_reaches(float maps, vec3 below, float sheet, int taps) {
  int both = int(maps), course = both & 255, cars = both >> 8;
  float down = -below.y;
  if (both == 0 || down < kNearest) return 1.0;
  vec2 at = below.xz / (down * kWide) * 0.5 + 0.5;
  if (any(lessThan(at, vec2(0.0))) || any(greaterThan(at, vec2(1.0)))) return 1.0;
  const vec2 kTaps[4] = vec2[](vec2(-0.35, -0.9), vec2(0.9, -0.35), vec2(0.35, 0.9), vec2(-0.9, 0.35));
  float lit = 1.0;
  if (course > 0) {
    float depth = kNearest / max(down - sheet, 0.1), sum = 0.0;
    for (int i = 0; i < taps; i++) {
      vec2 to = taps == 1 ? at : at + kTaps[i] / vec2(textureSize(course_maps, 0).xy);
      sum += textureGrad(course_maps, vec4(to, float(course - 1), depth), vec2(0.0), vec2(0.0));
    }
    lit = sum / float(taps);
  }
  if (cars > 0 && lit > 0.0) {
    float depth = kNearest / max(down - 0.12, 0.1), sum = 0.0;
    for (int i = 0; i < taps; i++) {
      vec2 to = taps == 1 ? at : at + 1.5 * kTaps[i] / vec2(textureSize(car_maps, 0).xy);
      sum += textureGrad(car_maps, vec4(to, float(cars - 1), depth), vec2(0.0), vec2(0.0));
    }
    lit *= sum / float(taps);
  }
  return lit;
}
