#version 460
#extension GL_ARB_shader_viewport_layer_array : require
// What's under the street lamps, as each sees it straight down (docs/vulkan-enhanced.md, "Lamp
// shadows"): a mesh drawn once a lamp, each into its own layer. No pixel shader: depth alone, near
// 1 and far 0. Compiled by hand into native/generated_enhanced_lamp_shadows.h.

layout(set = 0, binding = 0, std140) uniform Maps { vec4 lamps[64]; };  // a lamp's place, its layer
layout(push_constant) uniform Part { vec4 rows[3]; };                   // the mesh's place, rows
layout(location = 0) in vec3 in_position;

void main() {
  vec4 at = vec4(in_position, 1.0);
  vec4 lamp = lamps[gl_InstanceIndex];
  vec3 below = vec3(dot(rows[0], at), dot(rows[1], at), dot(rows[2], at)) - lamp.xyz;
  // (lamp_shadows.glsl's kWide and kNearest.)
  gl_Position = vec4(below.xz / 4.7, 1.0, -below.y);
  gl_Layer = int(lamp.w);
}
