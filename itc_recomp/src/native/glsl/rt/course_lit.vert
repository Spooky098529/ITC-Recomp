#version 460
// The course's vertices for course_lit.frag (docs/ray-tracing.md): one for every
// kind, as glsl/scene/course_*.vert place and scale them. Only the vulkan-rt
// backend's. Compiled by hand into native/generated_rt_course_lit.h.

layout(set = 1, binding = 0, std140) uniform CoursePass { vec4 pass_slots[12]; };
layout(set = 1, binding = 3, std140) uniform CourseMaterial { vec4 material_slots[10]; };

layout(location = 0) in vec4 in_position;
layout(location = 1) in vec4 in_normal;
layout(location = 2) in vec4 in_tangent;
layout(location = 3) in vec4 in_color;
layout(location = 4) in vec2 in_uv0;
layout(location = 5) in vec2 in_uv1;
layout(location = 7) in uvec2 in_layers;
layout(location = 8) in vec4 in_offsets01;

// (--rt_depth_first draws the same depth without a pixel shader first.)
invariant gl_Position;
layout(location = 0) out vec3 v_world;
layout(location = 1) out vec3 v_normal;
layout(location = 2) out vec4 v_tangent;
layout(location = 3) out vec4 v_uv;
layout(location = 4) out vec4 v_color;
layout(location = 5) flat out uvec2 v_layers;

// The vertex's place in the world or, with CAMERA_RELATIVE (native/generated_camera_relative.h),
// measured from the main camera: its place is in two parts, as one float is too coarse far from
// the map's middle.
#ifdef CAMERA_RELATIVE
#define PLACE ((in_position.xyz - pass_slots[10].yzw) - pass_slots[11].yzw)
#else
#define PLACE in_position.xyz
#endif

vec3 unit(vec3 v) {
  float length_squared = dot(v, v);
  return length_squared > 0.0 ? v * inversesqrt(length_squared) : vec3(0.0);
}

void main() {
  mat4 view_projection = mat4(pass_slots[0], pass_slots[1], pass_slots[2], pass_slots[3]);
  vec4 clip = view_projection * vec4(PLACE, 1.0);
  gl_Position = vec4(clip.x, -clip.y, clip.z, clip.w);
  v_world = PLACE;
  v_normal = unit(in_normal.xyz);
  v_tangent = vec4(unit(in_tangent.xyz), in_tangent.w);
  bool alone = material_slots[9].x != 0.0;
  vec4 offsets = alone ? material_slots[8] : in_offsets01;
  v_uv = vec4(in_uv0, in_uv1) + offsets;
  v_color = in_color * material_slots[0];
  v_layers = alone ? uvec2(0u) : in_layers;
}
