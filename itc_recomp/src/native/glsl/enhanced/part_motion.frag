#version 460
#extension GL_GOOGLE_include_directive : require
// A moving part's motion over the camera's (motion.comp), where the part is what's seen: where its
// distance is the view's depth's.
#include "motion.glsl"

layout(push_constant) uniform Push {
  mat4 to_clip;
  vec4 change[3];
  uint show;
};
layout(location = 0) in vec3 v_change;
layout(location = 0) out vec2 motion;

void main() {
  ivec2 pixel = ivec2(gl_FragCoord.xy);
  float depth = DepthAt(pixel);
  if (Behind(depth)) discard;
  float seen = 1.0 / (to_world * ClipAt(pixel, depth)).w, own = 1.0 / gl_FragCoord.w;
  if (abs(seen - own) > 0.01 + 0.002 * own) discard;
  vec2 moved = Moved(pixel, depth, v_change);
  motion = show != 0u ? abs(moved) / 32.0 : moved;
}
