// The velocity pass (the motion blur's; docs/archived_docs/shader-rework.md, step 5): the
// screen motion of the pixel between the previous view-projection and now,
// (now - before) x 0.25 + 0.5 in x and y (0.5 still), 0, 1. Written by hand;
// not a port of the game's shader.
#version 450

layout(location = 0) in vec4 in_now;
layout(location = 1) in vec4 in_before;

layout(location = 0) out vec4 out_color;

void main() {
  vec2 now = in_now.xy * (1.0 / in_now.w);
  vec2 before = in_before.xy * (1.0 / in_before.w);
  out_color = vec4((now - before) * 0.25 + 0.5, 0.0, 1.0);
}
