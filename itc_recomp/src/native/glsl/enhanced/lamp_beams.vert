#version 460
#extension GL_GOOGLE_include_directive : require
// A lamp's beam as a cone standing on its base, straight down: 16 sides and the base.
#include "lamp_beams.glsl"

layout(location = 0) flat out uint lamp;
layout(location = 1) flat out vec3 outward;

const int kSides = 16;

vec3 Ring(int i) {
  // (Around the round one, not inside it.)
  float angle = 6.2831853 * float(i % kSides) / float(kSides), wide = shape.y / cos(3.1415927 / float(kSides));
  return vec3(cos(angle) * wide, -1.0, sin(angle) * wide) * shape.x;
}

void main() {
  int triangle = gl_VertexIndex / 3, corner = gl_VertexIndex % 3;
  vec3 a, b, c;
  if (triangle < kSides) {
    a = vec3(0.0), b = Ring(triangle), c = Ring(triangle + 1);
    vec2 middle = b.xz + c.xz;
    outward = normalize(vec3(normalize(middle) / shape.y, 1.0).xzy);
  } else {
    a = Ring(0), b = Ring(triangle - kSides + 1), c = Ring(triangle - kSides + 2);
    outward = vec3(0.0, -1.0, 0.0);
  }
  lamp = gl_InstanceIndex;
  vec4 clip = to_clip * vec4(lamps[lamp].place.xyz + (corner == 0 ? a : corner == 1 ? b : c), 1.0);
  gl_Position = vec4(clip.x, -clip.y, clip.zw);
}
