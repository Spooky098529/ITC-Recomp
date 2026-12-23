#version 460
// A car's part drawn again for its own move (part_motion.frag).
layout(push_constant) uniform Push {
  mat4 to_clip;    // its space to this frame's clip space
  vec4 change[3];  // its place in the last frame minus its place now: rows
  uint show;
};
layout(location = 0) in vec3 in_position;
layout(location = 0) out vec3 v_change;

void main() {
  vec4 p = vec4(in_position, 1.0);
  v_change = vec3(dot(change[0], p), dot(change[1], p), dot(change[2], p));
  vec4 clip = to_clip * p;
  gl_Position = vec4(clip.x, -clip.y, clip.zw);
}
