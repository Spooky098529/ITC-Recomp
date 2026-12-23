#version 460
#extension GL_GOOGLE_include_directive : require
// The light the air in a headlight's beam sends to the eye, up to what's seen in the pixel
// (docs/vulkan-enhanced.md, "Headlights").
#define HEAD_SET 0
#define HEAD_BINDING 4
#include "headlights.glsl"
#define HEADLIGHTS
#include "lamp_beams.glsl"

#ifdef MULTISAMPLED
layout(set = 0, binding = 0) uniform sampler2DMS view_depth;
#else
layout(set = 0, binding = 0) uniform sampler2D view_depth;
#endif
layout(location = 0) flat in uint lamp;
layout(location = 0) out vec4 color;

const int kSamples = 24;
const float kSide = 0.75, kTop = 0.22, kBottom = 0.98;  // where head_picture's light ends

float Noise(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }

// Where a line is on the side of a plane with a + b * t over 0.
void Cut(float a, float b, inout float first, inout float last) {
  if (abs(b) < 1e-6) {
    if (a < 0.0) last = -1.0;
  } else if (b > 0.0) {
    first = max(first, -a / b);
  } else {
    last = min(last, -a / b);
  }
}

void main() {
  Headlight h = heads[lamp];  // (its place from the eye)
  vec2 at = (gl_FragCoord.xy - size_shift.zw) / size_shift.xy * 2.0 - 1.0;
  vec3 line = right.xyz * at.x - up.xyz * at.y + ahead.xyz;
  float scale = length(line);
  line /= scale;
  float depth = texelFetch(view_depth, ivec2(gl_FragCoord.xy), 0).r;
  bool behind = light.z > 0.0 ? depth <= 0.0 : depth >= 1.0;
  float first = 0.0, last = behind ? 1e5 : scale / (depth * right.w + up.w);

  vec3 from = -h.place.xyz;
  vec3 a = vec3(dot(from, h.right.xyz), dot(from, h.top.xyz), dot(from, h.ahead.xyz)),
       b = vec3(dot(line, h.right.xyz), dot(line, h.top.xyz), dot(line, h.ahead.xyz));
  Cut(a.z - 0.1, b.z, first, last);
  Cut(h.wide.w - a.z, -b.z, first, last);
  a.xy *= h.wide.xy;
  b.xy *= h.wide.xy;
  Cut(kSide * a.z - a.x, kSide * b.z - b.x, first, last);
  Cut(kSide * a.z + a.x, kSide * b.z + b.x, first, last);
  Cut(kTop * a.z - a.y, kTop * b.z - b.y, first, last);
  Cut(kBottom * a.z + a.y, kBottom * b.z + b.y, first, last);
  if (last <= first) discard;

  float noise = fract(Noise(gl_FragCoord.xy) + light.y), sum = 0.0;
  for (int i = 0; i < kSamples; i++) {
    // (More of them where the line comes in: the picture's nearest.)
    float t = (float(i) + noise) / float(kSamples), along = mix(first, last, t);
    vec3 place = from + line * along;
    float away = dot(place, h.ahead.xyz);
    sum += head_strength(h, place) * smoothstep(0.1, 1.0, away) *
           head_reaches(h, place, vec3(0.0), 1);
  }
  // Brighter for an eye the light comes toward.
  float toward = max(-dot(line, h.ahead.xyz), 0.0);
  color = vec4(h.color.rgb * light.w * (1.0 + 3.0 * toward * toward * toward) * sum / float(kSamples) * (last - first), 0.0);
}
