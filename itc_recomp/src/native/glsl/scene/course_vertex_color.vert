// The course's vertex-colored materials (docs/archived_docs/shader-rework.md, step 3:
// the kind "vertex_color", the game's shader pairs 2000-2006): no normal, no
// lights. Places the vertex by the pass's view-projection (the course's
// world is the identity) and hands the pixel stage its texture
// coordinates, its color times the material's and its layers.
//
// Written by hand over draws/course.h's contract (the 88-byte vertex, the
// blocks' slots); not a port of the game's shader.
//
// Defines:
//   TWO_TEXTURES  the material has a second texture (tx1), read at UV1
#version 450

// --- blocks (draws/course.h; set 1, std140 arrays of vec4) ---
// Block 0: the pass.
const int kPassViewProjection = 0;  // 4 slots, the game's rows
const int kPassSlots = COURSE_PASS_SLOTS;
layout(set = 1, binding = 0, std140) uniform CoursePass { vec4 pass_slots[kPassSlots]; };
// Block 3: the material.
const int kMaterialColor = 0;  // MatColorVS
const int kMaterialSlots = COURSE_MATERIAL_SLOTS;
const int kMaterialTexOffsets = COURSE_MATERIAL_TEX_OFFSETS;  // a lone material's offsets
const int kMaterialAlone = COURSE_MATERIAL_ALONE;  // x: drawn alone
layout(set = 1, binding = 3, std140) uniform CourseMaterial {
  vec4 material_slots[kMaterialSlots];
};

// --- the vertex (draws/course.h's locations) ---
layout(location = 0) in vec4 in_position;  // w 1
layout(location = 3) in vec4 in_color;
layout(location = 4) in vec2 in_uv0;
#ifdef TWO_TEXTURES
layout(location = 5) in vec2 in_uv1;
#endif
layout(location = 7) in uvec2 in_layers;    // x stage 0's layer, y stage 1's
layout(location = 8) in vec4 in_offsets01;  // xy added to UV0, zw to UV1

// --- to the pixel stage ---
layout(location = 0) out vec4 out_color;
layout(location = 1) out vec4 out_uv;  // xy UV0, zw UV1
layout(location = 2) flat out uvec2 out_layers;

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
  // Vulkan's y points down (the HLSL is compiled with the y flip undoing it).
  gl_Position = vec4(clip.x, -clip.y, clip.z, clip.w);

  out_color = in_color * material_slots[kMaterialColor];
  // A material drawn alone: its own textures (layer 0) and offsets (its
  // vertices' words aren't its own).
  bool alone = material_slots[kMaterialAlone].x != 0.0;
  vec4 offsets = alone ? material_slots[kMaterialTexOffsets] : in_offsets01;
  out_uv.xy = in_uv0 + offsets.xy;
#ifdef TWO_TEXTURES
  out_uv.zw = in_uv1 + offsets.zw;
#else
  out_uv.zw = vec2(0.0);
#endif
  out_layers = alone ? uvec2(0u) : in_layers;
}
