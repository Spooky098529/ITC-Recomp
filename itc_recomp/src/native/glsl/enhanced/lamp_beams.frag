#version 460
#extension GL_GOOGLE_include_directive : require
// The light the air in a lamp's beam sends to the eye, up to what's seen in the pixel: samples
// spread evenly over the angle the lamp sees the line of sight under (Kulla and Fajardo, 2012),
// so they're where the light is.
#include "lamp_beams.glsl"
#define SHADOW_SET 0
#define SHADOW_BINDING 2
#include "lamp_shadows.glsl"

#ifdef MULTISAMPLED
layout(set = 0, binding = 0) uniform sampler2DMS view_depth;
#else
layout(set = 0, binding = 0) uniform sampler2D view_depth;
#endif
layout(location = 0) flat in uint lamp;
layout(location = 1) flat in vec3 outward;
layout(location = 0) out vec4 color;

const int kSamples = 8;
const float kHaze = 1.0 / 200.0;  // how much of the light a meter of air takes
const float kBulb = 0.25;         // no line passes nearer to a lamp's middle, in meters

float Noise(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }

void main() {
  vec2 at = (gl_FragCoord.xy - size_shift.zw) / size_shift.xy * 2.0 - 1.0;
  vec3 line = right.xyz * at.x - up.xyz * at.y + ahead.xyz;
  float scale = length(line);
  line /= scale;
  if (dot(line, outward) <= 0.0) discard;  // once a pixel: where the line leaves the cone
  float depth = texelFetch(view_depth, ivec2(gl_FragCoord.xy), 0).r;
  bool behind = light.z > 0.0 ? depth <= 0.0 : depth >= 1.0;
  float seen = behind ? 1e5 : scale / (depth * right.w + up.w);

  // Where the line is in the beam: under the lamp and over its base, then inside the cone.
  vec3 from = -lamps[lamp].place.xyz;  // the eye from the lamp
  float down = abs(line.y) < 1e-5 ? 1e-5 : line.y;
  float first = -from.y / down, last = (-shape.x - from.y) / down;
  if (first > last) { float t = first; first = last; last = t; }
  float wide = shape.y * shape.y;
  float a = line.x * line.x + line.z * line.z - wide * down * down;
  float b = from.x * line.x + from.z * line.z - wide * from.y * down;
  float c = from.x * from.x + from.z * from.z - wide * from.y * from.y;
  float root = b * b - a * c;
  if (a > 0.0) {
    if (root <= 0.0) discard;
    root = sqrt(root);
    first = max(first, (-b - root) / a), last = min(last, (-b + root) / a);
  } else if (root > 0.0) {
    root = sqrt(root);  // (steeper than the cone: in at one place, out through the base or the lamp)
    if (down < 0.0) first = max(first, max((-b - root) / a, (-b + root) / a));
    else last = min(last, min((-b - root) / a, (-b + root) / a));
  }
  first = max(first, 0.0), last = min(last, seen);
  if (last <= first) discard;

  float middle = -dot(from, line);
  float off = max(length(from + line * middle), kBulb);
  float start = atan((first - middle) / off), end = atan((last - middle) / off);
  float noise = fract(Noise(gl_FragCoord.xy) + light.y), sum = 0.0;
  for (int i = 0; i < kSamples; i++) {
    float along = middle + off * tan(mix(start, end, (float(i) + noise) / float(kSamples)));
    vec3 place = from + line * along;
    float below = -place.y;
    float part = smoothstep(shape.z, shape.w, below / max(length(place), 1e-3));
    sum += part * part * (1.0 - smoothstep(0.6 * shape.x, shape.x, below)) * exp(-kHaze * along) *
           lamp_reaches(lamps[lamp].color.w, place, 0.0, 1);
  }
  float lit = light.x * lamps[lamp].place.w * sum / float(kSamples) * (end - start) / off;
  color = vec4(lamps[lamp].color.rgb * lit, 0.0);
}
