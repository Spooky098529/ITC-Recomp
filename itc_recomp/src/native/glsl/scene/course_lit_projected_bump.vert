// The course's lit, normal-mapped surfaces (docs/archived_docs/shader-rework.md, step 3:
// the kind "lit_projected_bump", shader pairs 2014-2020): the vertex stage.
// Written for our draws: the 88-byte vertex of draws/course.h as typed
// inputs, the pass and lights blocks by name.
//
// Defines:
//   TWO_UVS  a second set of texture coordinates (pairs 2015-2020); without
//            it the surface has one (pair 2014)
//
// Matrices in the blocks are four vec4 slots, rows as the game keeps them;
// a point p goes through one as p * M, which in GLSL is mat4(r0, r1, r2, r3)
// * p. The course's world is the identity, so the vertex's position and
// directions are already in world space.
#version 450

// --- blocks (draws/course.h; set 1, bindings 0 and 2) -----------------------
const int kPassSlots = COURSE_PASS_SLOTS;    // pass::kSlots
const int kLightsSlots = COURSE_LIGHTS_SLOTS;  // lights::kSlots
const int kMaterialSlots = COURSE_MATERIAL_SLOTS;  // material::kSlots
const int kMaterialTexOffsets = COURSE_MATERIAL_TEX_OFFSETS;  // a lone material's offsets
const int kMaterialAlone = COURSE_MATERIAL_ALONE;  // x: drawn alone

layout(set = 1, binding = 0, std140) uniform CoursePass { vec4 pass_slots[kPassSlots]; };
layout(set = 1, binding = 2, std140) uniform CourseLights { vec4 light_slots[kLightsSlots]; };
layout(set = 1, binding = 3, std140) uniform CourseMaterial {
  vec4 material_slots[kMaterialSlots];
};

const int kViewProjection = 0;     // pass::kViewProjection, 4 slots
const int kTextureProjection = 58;  // lights::kTextureProjection, 2 matrices
const int kProjector = 66;          // lights::kProjector
const int kProjectorMasks = 70;     // lights::kProjectorMasks, 4 matrices
const int kMatColorVS = 0;          // material::kMatColorVS

// --- the vertex (draws/course.h, vertex) ------------------------------------
layout(location = 0) in vec4 in_position;  // w 1
layout(location = 1) in vec4 in_normal;
layout(location = 2) in vec4 in_tangent;  // w: the bitangent's sign
layout(location = 3) in vec4 in_color;
layout(location = 4) in vec2 in_uv0;
#ifdef TWO_UVS
layout(location = 5) in vec2 in_uv1;
#endif
layout(location = 7) in uvec2 in_layers;    // stages 0 and 1's layers
layout(location = 8) in vec4 in_offsets01;  // the material's offsets: uv0 xy, uv1 zw

// --- to the pixel stage -------------------------------------------------------
layout(location = 0) out vec3 v_world;
layout(location = 1) out vec3 v_normal;
layout(location = 2) out vec4 v_tangent;  // xyz length 1, w the bitangent's sign
layout(location = 3) out vec4 v_uv;       // xy the first set, zw the second
layout(location = 4) out vec4 v_color;
layout(location = 5) flat out uvec2 v_layers;
layout(location = 6) out vec4 v_shadow;       // light 0's shadow map
layout(location = 7) out vec4 v_projection0;  // the darkening projector
layout(location = 8) out vec4 v_projection1;  // the lighting projector
layout(location = 9) out vec4 v_masks[4];     // each light's mask (9-12)

mat4 block_matrix(int at, bool lights) {
  if (lights) {
    return mat4(light_slots[at], light_slots[at + 1], light_slots[at + 2], light_slots[at + 3]);
  }
  return mat4(pass_slots[at], pass_slots[at + 1], pass_slots[at + 2], pass_slots[at + 3]);
}

// Length 1; a zero vector stays zero.
vec3 unit(vec3 v) {
  float length_squared = dot(v, v);
  return length_squared > 0.0 ? v * inversesqrt(length_squared) : vec3(0.0);
}

// The vertex's place in the world or, with CAMERA_RELATIVE (native/generated_camera_relative.h),
// measured from the main camera: its place is in two parts, as one float is too coarse far from
// the map's middle.
#ifdef CAMERA_RELATIVE
#define PLACE ((in_position.xyz - pass_slots[10].yzw) - pass_slots[11].yzw)
#else
#define PLACE in_position.xyz
#endif

void main() {
  vec4 world = vec4(PLACE, 1.0);
  vec4 clip = block_matrix(kViewProjection, false) * world;
  // Vulkan's y points down; the HLSL flips it back.
  gl_Position = vec4(clip.x, -clip.y, clip.z, clip.w);

  v_world = world.xyz;
  v_normal = unit(in_normal.xyz);
  v_tangent = vec4(unit(in_tangent.xyz), in_tangent.w);
  // A material drawn alone: its own textures (layer 0) and offsets (its
  // vertices' words aren't its own).
  bool alone = material_slots[kMaterialAlone].x != 0.0;
  vec4 offsets = alone ? material_slots[kMaterialTexOffsets] : in_offsets01;
  v_uv.xy = in_uv0 + offsets.xy;
#ifdef TWO_UVS
  v_uv.zw = in_uv1 + offsets.zw;
#else
  v_uv.zw = vec2(0.0);
#endif
  v_color = in_color * material_slots[kMatColorVS];
  v_layers = alone ? uvec2(0u) : in_layers;

  v_shadow = block_matrix(kProjector, true) * world;
  v_projection0 = block_matrix(kTextureProjection, true) * world;
  v_projection1 = block_matrix(kTextureProjection + 4, true) * world;
  for (int i = 0; i < 4; i++) v_masks[i] = block_matrix(kProjectorMasks + 4 * i, true) * world;
}
