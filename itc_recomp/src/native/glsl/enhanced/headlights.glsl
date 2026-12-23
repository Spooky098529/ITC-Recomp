// The cars' headlights, tail and brake lights as lights (docs/vulkan-enhanced.md, "Headlights"), what the course's, the
// cars' and the beams' shaders share. HEAD_SET and HEAD_BINDING: where their shadow maps are.

struct Headlight {
  vec4 place;  // w: its shadow map plus 1, 0 for none
  vec4 ahead;  // the way it shines; w, and the next two's: the game's falloff's three numbers
  vec4 right;
  vec4 top;
  vec4 color;  // w: its map's half-width a meter ahead
  vec4 wide;   // x (0 for a tail light) and y: from meters off its middle, a meter ahead, to the picture; z: the game's
               // half-width of the picture a meter ahead, without the width and height settings;
               // w: how far it reaches, in meters
  vec4 shape;  // its share of its car's light, the side it's on (-1, 1), the cone's edge and slope
};
const float kHeadNearest = 0.5;  // nothing nearer to the lamp throws a shadow (headlight_maps.vert)

layout(set = HEAD_SET, binding = HEAD_BINDING) uniform sampler2DArrayShadow head_maps;

// The game's picture of a car's beams (plmask00: two bright spots, and a dim light on the road
// before them), one lamp's part of it. `p`: from -1 to 1 across the picture, y up.
float head_picture(Headlight h, vec2 p) {
  vec2 spot = vec2((p.x - 0.17 * h.shape.y) / 0.2, (p.y + 0.04) / 0.17);
  float bright = 1.0 - smoothstep(0.6, 1.5, length(spot));
  float spill = 0.25 * (1.0 - smoothstep(0.3, 0.75, abs(p.x))) * smoothstep(0.2, -0.05, p.y) *
                (1.0 - smoothstep(0.5, 0.98, -p.y));
  return min(2.0 * h.shape.x, 1.0) * bright + h.shape.x * spill;
}

// How bright it is at a place `from` it, in the world's axes, but for the surface's angle.
float head_strength(Headlight h, vec3 from) {
  float ahead = dot(from, h.ahead.xyz);
  if (ahead <= 0.05) return 0.0;
  float distance2 = dot(from, from), far = sqrt(distance2);
  float left = 1.0 - distance2 / (h.wide.w * h.wide.w);
  vec2 p = vec2(dot(from, h.right.xyz), dot(from, h.top.xyz)) * h.wide.xy / ahead;
  // (The cone's cosine as if the light weren't stretched.)
  float cosine = inversesqrt(1.0 + dot(p, p) * h.wide.z * h.wide.z);
  // A tail light: brightest straight back.
  if (h.wide.x == 0.0) return left > 0.0 ? ahead / far * left * left / (distance2 + 0.25) : 0.0;
  float cone = clamp((cosine - h.shape.z) * h.shape.w, 0.0, 1.0);
  if (left <= 0.0 || cone <= 0.0) return 0.0;
  if (any(greaterThan(abs(p), vec2(1.0)))) return 0.0;
  return cone * left * left * head_picture(h, p) / (h.ahead.w * distance2 + h.right.w * far + h.top.w);
}

// How much of it gets there past what's between. `normal`: the surface's, 0 for the air.
float head_reaches(Headlight h, vec3 from, vec3 normal, int taps) {
  if (h.place.w == 0.0) return 1.0;
  float texel = 2.0 * h.color.w / float(textureSize(head_maps, 0).x);  // a meter ahead
  from += normal * (0.03 + 2.5 * texel * max(dot(from, h.ahead.xyz), 0.0));
  float ahead = dot(from, h.ahead.xyz);
  if (ahead <= kHeadNearest) return 1.0;
  vec2 at = vec2(dot(from, h.right.xyz), -dot(from, h.top.xyz)) / (ahead * h.color.w) * 0.5 + 0.5;
  if (any(lessThan(at, vec2(0.0))) || any(greaterThan(at, vec2(1.0)))) return 1.0;
  float depth = kHeadNearest / max(ahead - 0.1, 0.1), sum = 0.0;
  const vec2 kTaps[4] = vec2[](vec2(-0.35, -0.9), vec2(0.9, -0.35), vec2(0.35, 0.9), vec2(-0.9, 0.35));
  for (int i = 0; i < taps; i++) {
    vec2 to = taps == 1 ? at : at + 1.2 * kTaps[i] * texel / (2.0 * h.color.w);
    sum += textureGrad(head_maps, vec4(to, h.place.w - 1.0, depth), vec2(0.0), vec2(0.0));
  }
  return sum / float(taps);
}
