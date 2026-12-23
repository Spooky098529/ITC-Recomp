// The cars' paint reflecting what's on the screen (docs/vulkan-enhanced.md, "Car reflections"): the
// reflected ray followed through the last frame's picture, by how far each of its pixels is.

layout(set = 0, binding = 4) uniform sampler2D mirror_picture;
layout(set = 0, binding = 5) uniform sampler2D mirror_distances;  // meters ahead, 0 for nothing

const float kMirrorReach = 200.0;
const int kMirrorSteps = 64;

// Whether a place, from that picture's eye, is on the car `own` as it was there.
bool mirror_own(int own, vec3 place) {
  if (own < 0) return false;
  vec3 off = place + mirror_eye.xyz - mirror_cars[3 * own + 1].xyz;
  vec3 ahead = mirror_cars[3 * own + 2].xyz;
  float along = dot(off, ahead);
  vec3 across = off - along * ahead;
  return abs(along) < mirror_cars[3 * own + 1].w + 0.15 &&
         length(across.xz) < mirror_cars[3 * own + 2].w + 0.15 && off.y < mirror_cars[3 * own].w + 0.15;
}

vec2 mirror_uv(vec4 clip) { return vec2(clip.x, -clip.y) / clip.w * 0.5 + 0.5; }

// What's seen along `ray` (its length 1), and how much of it to take: 0 where the picture hasn't got it.
vec4 mirror_color(vec3 position, vec3 ray) {
  // The car itself is left out: what's in its box, where it was in that picture.
  int own = -1;
  float nearest = 5.0 * 5.0;
  for (int i = 0; i < 16 && mirror_cars[3 * i].w > 0.0; i++) {
    vec3 off = position - mirror_cars[3 * i].xyz;
    if (dot(off, off) < nearest) nearest = dot(off, off), own = i;
  }
  vec3 from = position - mirror_eye.xyz;
  vec4 a = mirror_to_clip * vec4(from, 1.0), d = mirror_to_clip * vec4(ray, 0.0);
  // As far as it stays on the screen and ahead of the eye.
  float end = kMirrorReach;
  if (a.w < 0.3) return vec4(0.0);
  if (d.w < 0.0) end = min(end, (0.3 - a.w) / d.w);
  for (int i = 0; i < 4; i++) {
    float side = (i & 1) == 0 ? 1.0 : -1.0;
    float at = a.w + side * a[i >> 1], change = d.w + side * d[i >> 1];
    if (at <= 0.0) return vec4(0.0);
    if (change < 0.0) end = min(end, -at / change);
  }
  vec4 b = a + d * end;
  float w1 = max(b.w, 0.01), w0 = a.w;
  float before = 0.0, hit = -1.0;
  for (int i = 1; i <= kMirrorSteps; i++) {
    // Even steps on the screen.
    float s = float(i) / float(kMirrorSteps);
    float t = end * s * w0 / (s * w0 + (1.0 - s) * w1);
    vec4 at = a + d * t;
    float there = textureLod(mirror_distances, mirror_uv(at), 0.0).r;
    float behind = at.w - there;
    bool inside = there > 0.0 && behind > 0.0 && behind < 0.4 + 0.01 * there + abs(d.w) * (t - before);
    // (What's seen there is on the line from the eye through the ray's place.)
    if (inside && mirror_own(own, (from + ray * t) * (there / at.w))) inside = false;
    if (inside) {
      float low = before, high = t;
      for (int k = 0; k < 6; k++) {
        float middle = 0.5 * (low + high);
        vec4 m = a + d * middle;
        float seen = textureLod(mirror_distances, mirror_uv(m), 0.0).r;
        if (seen > 0.0 && m.w > seen) high = middle; else low = middle;
      }
      // (Between two steps it can have gone behind something's edge, not onto it.)
      vec4 m = a + d * high;
      float seen = textureLod(mirror_distances, mirror_uv(m), 0.0).r;
      if (seen > 0.0 && abs(m.w - seen) < 0.3 + 0.02 * seen &&
          !mirror_own(own, (from + ray * high) * (seen / m.w))) {
        hit = high;
        break;
      }
    }
    before = t;
  }
  vec2 uv;
  float share = 1.0;
  if (hit >= 0.0) {
    uv = mirror_uv(a + d * hit);
  } else {
    // Nothing near: the sky and what's far, where the ray goes in the end.
    if (d.w <= 0.0 || any(greaterThan(abs(d.xy), vec2(d.w)))) return vec4(0.0);
    uv = mirror_uv(d);
    float there = textureLod(mirror_distances, uv, 0.0).r;
    if (there > 0.0) share = smoothstep(0.4 * kMirrorReach, 0.8 * kMirrorReach, there);
  }
  // (Less of what's behind the eye's way: soon out of the picture.)
  share *= smoothstep(-0.95, -0.5, d.w);
  vec2 edge = min(uv, 1.0 - uv);
  share *= smoothstep(0.0, 0.1, min(edge.x, edge.y));
  return vec4(clamp(textureLod(mirror_picture, uv, 0.0).rgb, 0.0, 1.0), share);
}
