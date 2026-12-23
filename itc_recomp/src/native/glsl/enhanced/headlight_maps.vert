#version 460
#extension GL_ARB_shader_viewport_layer_array : require
// What's ahead of a headlight, as it sees it (docs/vulkan-enhanced.md, "Headlights"): depth alone,
// near 1 and far 0. Compiled by hand into native/generated_enhanced_headlights.h.

layout(push_constant) uniform Part {
  vec4 rows[3];  // the mesh's place, rows
  vec4 place;    // the lamp's; w: its layer
  vec4 ahead;    // w: the map's half-width a meter ahead
  vec4 right;
  vec4 top;
};
layout(location = 0) in vec3 in_position;
layout(location = 0) out vec3 v_from;

void main() {
  vec4 at = vec4(in_position, 1.0);
  vec3 from = vec3(dot(rows[0], at), dot(rows[1], at), dot(rows[2], at)) - place.xyz;
  // (0.5: headlights.glsl's kHeadNearest.)
  gl_Position = vec4(dot(from, right.xyz) / ahead.w, -dot(from, top.xyz) / ahead.w, 0.5, dot(from, ahead.xyz));
  gl_Layer = int(place.w);
  v_from = from;
}
