// The minimap's map (docs/archived_docs/shader-rework.md, step 5: the kind "fog", a
// model's own pair: the game's vs_0F5D4997 with ps_7436AD1E): the vertex
// placed by the pass block's view-projection (world x view-projection for
// these draws), its color times the material's, and how far it is inside
// the range (VS c86: y the far distance, z the scale) for the pixel stage's
// fade to the fog color.
//
// Written by hand over draws/course.h's contract; not a port of the game's
// shader.
#version 450

// --- blocks (draws/course.h; set 1, std140 arrays of vec4) ---
const int kPassViewProjection = 0;  // 4 slots, the game's rows
const int kPassRange = COURSE_PASS_RANGE;  // VS c86: near, far, scale, 0
const int kPassSlots = COURSE_PASS_SLOTS;
layout(set = 1, binding = 0, std140) uniform CoursePass { vec4 pass_slots[kPassSlots]; };
const int kMaterialColor = 0;  // MatColorVS
const int kMaterialSlots = COURSE_MATERIAL_SLOTS;
layout(set = 1, binding = 3, std140) uniform CourseMaterial {
  vec4 material_slots[kMaterialSlots];
};

// --- the vertex (draws/course.h's locations) ---
layout(location = 0) in vec4 in_position;  // w 1
layout(location = 3) in vec4 in_color;

// --- to the pixel stage ---
layout(location = 0) out vec4 out_color;
layout(location = 1) out float out_fade;  // 1 near, 0 at the far distance

// The vertex's place in the world or, with CAMERA_RELATIVE (native/generated_camera_relative.h),
// measured from the main camera: its place is in two parts, as one float is too coarse far from
// the map's middle.
#ifdef CAMERA_RELATIVE
#define PLACE ((in_position.xyz - pass_slots[10].yzw) - pass_slots[11].yzw)
#else
#define PLACE in_position.xyz
#endif

void main() {
  // The game's matrices are rows applied to a row vector (v * M); built as
  // columns, mat4 * v gives the same.
  mat4 view_projection =
      mat4(pass_slots[kPassViewProjection], pass_slots[kPassViewProjection + 1],
           pass_slots[kPassViewProjection + 2], pass_slots[kPassViewProjection + 3]);
  vec4 clip = view_projection * vec4(PLACE, 1.0);
  vec4 range = pass_slots[kPassRange];
  out_fade = (range.y - clip.w) * range.z;
  out_color = in_color * material_slots[kMaterialColor];
  // Vulkan's y points down (the HLSL is compiled with the y flip undoing it).
  gl_Position = vec4(clip.x, -clip.y, clip.z, clip.w);
}
