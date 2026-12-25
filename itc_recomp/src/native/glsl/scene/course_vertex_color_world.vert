// The course's vertex-colored surfaces with a world position and normal
// (docs/archived_docs/shader-rework.md, step 3: the kind "vertex_color_world", the game's
// shader pairs 2021-2027 and 2035-2048's point lights). Written by hand for our draws: the
// 88-byte vertex of draws/course.h as typed inputs, the pass and material
// blocks by name. The pixel side is course_vertex_color_world.frag.
//
// The course's world is the identity, so the position and the normal are
// already in world space; the pass's view-projection takes the position to
// clip space. Matrices are kept as the game wrote them: four rows for row
// vectors (v * M), so mat4(row0, row1, row2, row3) * v is the same
// transform.
#version 450

// --- Blocks (draws/course.h; set 1, the same bindings in both stages) ---
// Block 0: the pass. Slots (draws::course::pass): 0-3 the view-projection,
// 4-7 the view, 8 the eye, 9 the range, 10 the flags, 11 the color scale.
layout(set = 1, binding = 0, std140) uniform CoursePass {
  vec4 slots[COURSE_PASS_SLOTS];
} pass_block;
// Block 3: the material. Slots (draws::course::material): 0 MatColorVS,
// 1 BaseColor, 2 MatParam, 3 MatAmbientDiffuse, 4 MatSpecularColor,
// 5 ModTexAlpha, 6 (PS c76), 7 the alpha test, 8 a lone material's
// offsets, 9 whether it's alone.
layout(set = 1, binding = 3, std140) uniform CourseMaterial {
  vec4 slots[COURSE_MATERIAL_SLOTS];
} material_block;

const int kPassViewProjection = 0;
const int kMaterialColor = 0;
const int kMaterialTexOffsets = COURSE_MATERIAL_TEX_OFFSETS;
const int kMaterialAlone = COURSE_MATERIAL_ALONE;

// --- The vertex (draws::course::vertex: offsets in the 88-byte stride) ---
layout(location = 0) in vec4 in_position;  // @0, w 1
layout(location = 1) in vec4 in_normal;    // @16, half floats
layout(location = 3) in vec4 in_color;     // @32, r g b a bytes as 0-1
layout(location = 4) in vec2 in_uv0;       // @36
#ifdef TWO_TEXTURES
layout(location = 5) in vec2 in_uv1;       // @40
#endif
layout(location = 7) in uvec2 in_layers;   // @48: the layers of textures 0 and 1
layout(location = 8) in vec4 in_offsets;   // @56: texture 0's offset in xy, 1's in zw

// --- To the pixel stage (course_vertex_color_world.frag reads the same) ---
layout(location = 0) out vec3 out_world_position;
layout(location = 1) out vec3 out_normal;  // not normalized: the pixel stage does
layout(location = 2) out vec4 out_uvs;     // xy texture 0's, zw texture 1's
layout(location = 3) out vec4 out_color;
layout(location = 4) flat out uvec2 out_layers;

// The vertex's place in the world or, with CAMERA_RELATIVE (native/generated_camera_relative.h),
// measured from the main camera: its place is in two parts, as one float is too coarse far from
// the map's middle.
#ifdef CAMERA_RELATIVE
#define PLACE ((in_position.xyz - pass_block.slots[10].yzw) - pass_block.slots[11].yzw)
#else
#define PLACE in_position.xyz
#endif

void main() {
  mat4 view_projection = mat4(pass_block.slots[kPassViewProjection + 0],
                              pass_block.slots[kPassViewProjection + 1],
                              pass_block.slots[kPassViewProjection + 2],
                              pass_block.slots[kPassViewProjection + 3]);
#ifdef CAMERA_RELATIVE
  vec4 clip = view_projection * vec4(PLACE, 1.0);
#else
  vec4 clip = view_projection * in_position;
#endif
  // D3D's clip space has y up; Vulkan's down. The HLSL build flips it back
  // (spirv-cross --flip-vert-y).
  gl_Position = vec4(clip.x, -clip.y, clip.z, clip.w);

  out_world_position = PLACE;
  out_normal = in_normal.xyz;
  // A material drawn alone: its own textures (layer 0) and offsets (its
  // vertices' words aren't its own).
  bool alone = material_block.slots[kMaterialAlone].x != 0.0;
  vec4 offsets = alone ? material_block.slots[kMaterialTexOffsets] : in_offsets;
#ifdef TWO_TEXTURES
  out_uvs = vec4(in_uv0 + offsets.xy, in_uv1 + offsets.zw);
#else
  out_uvs = vec4(in_uv0 + offsets.xy, 0.0, 0.0);
#endif
  out_color = in_color * material_block.slots[kMaterialColor];
  out_layers = alone ? uvec2(0u) : in_layers;
}
