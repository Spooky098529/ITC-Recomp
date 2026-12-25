// The course's lit materials (docs/archived_docs/shader-rework.md, step 3: the kind
// "lit_projected", pairs 2007-2013), vertex stage. Written for our draws:
// the 88-byte vertex of draws/course.h as typed inputs, the pass and the
// lights blocks by their course.h slots.
//
// Matrices in the blocks are four vec4 rows applied to a row vector
// (out.j = sum over i of v.i * row_i.j); mat4(row0, row1, row2, row3) * v
// is that product in GLSL.
//
// Defines:
//   HAS_TX1  the material has a second texture (pairs 2008-2013): uv1 is
//            read and passed on.
#version 450

// --- blocks (set 1; draws/course.h) ---------------------------------------------
layout(set = 1, binding = 0, std140) uniform ScenePass { vec4 scene_pass[COURSE_PASS_SLOTS]; };
layout(set = 1, binding = 2, std140) uniform SceneLights { vec4 scene_lights[COURSE_LIGHTS_SLOTS]; };
layout(set = 1, binding = 3, std140) uniform SceneMaterial { vec4 scene_material[COURSE_MATERIAL_SLOTS]; };

const int kPassViewProjection = 0;       // pass::kViewProjection, 4 rows
const int kLightsTextureProjection = 58; // lights::kTextureProjection, 2 x 4 rows
const int kLightsProjector = 66;         // lights::kProjector, 4 rows
const int kLightsProjectorMasks = 70;    // lights::kProjectorMasks, 4 x 4 rows
const int kMaterialColor = 0;            // material::kMatColorVS
const int kMaterialTexOffsets = COURSE_MATERIAL_TEX_OFFSETS;  // a lone material's offsets
const int kMaterialAlone = COURSE_MATERIAL_ALONE;  // x: drawn alone

// --- the vertex (draws/course.h, vertex::) ---------------------------------------
layout(location = 0) in vec4 in_position;  // w 1
layout(location = 1) in vec4 in_normal;
layout(location = 3) in vec4 in_color;
layout(location = 4) in vec2 in_uv0;
#ifdef HAS_TX1
layout(location = 5) in vec2 in_uv1;
#endif
layout(location = 7) in uvec2 in_layers;    // stage 0's and stage 1's layers
layout(location = 8) in vec4 in_offsets01;  // the material's uv offsets: xy uv0's, zw uv1's

// --- to the pixel stage (course_lit_projected.frag) ------------------------------
layout(location = 0) out vec3 v_world;
layout(location = 1) out vec3 v_normal;      // not normalized
layout(location = 2) out vec4 v_uv;          // xy uv0, zw uv1
layout(location = 3) out vec4 v_color;
layout(location = 4) out vec4 v_shadow;      // light 0's shadow map space
layout(location = 5) out vec4 v_projector0;  // the two projectors' spaces
layout(location = 6) out vec4 v_projector1;
layout(location = 7) out vec4 v_mask[4];     // the four lights' mask spaces (7-10)
layout(location = 11) flat out uvec2 v_layers;

mat4 lights_matrix(int first) {
  return mat4(scene_lights[first], scene_lights[first + 1], scene_lights[first + 2],
              scene_lights[first + 3]);
}

// The vertex's place in the world or, with CAMERA_RELATIVE (native/generated_camera_relative.h),
// measured from the main camera: its place is in two parts, as one float is too coarse far from
// the map's middle.
#ifdef CAMERA_RELATIVE
#define PLACE ((in_position.xyz - scene_pass[10].yzw) - scene_pass[11].yzw)
#else
#define PLACE in_position.xyz
#endif

void main() {
  // The course's world is the identity: the vertex is already in world space.
  vec4 world = vec4(PLACE, 1.0);
  mat4 view_projection =
      mat4(scene_pass[kPassViewProjection], scene_pass[kPassViewProjection + 1],
           scene_pass[kPassViewProjection + 2], scene_pass[kPassViewProjection + 3]);
  vec4 clip = view_projection * world;
  // D3D's clip space has y up; Vulkan's y goes down (the HLSL build flips it
  // back).
  gl_Position = vec4(clip.x, -clip.y, clip.z, clip.w);

  v_world = world.xyz;
  v_normal = in_normal.xyz;
  // A material drawn alone: its own textures (layer 0) and offsets (its
  // vertices' words aren't its own).
  bool alone = scene_material[kMaterialAlone].x != 0.0;
  vec4 offsets = alone ? scene_material[kMaterialTexOffsets] : in_offsets01;
  v_uv.xy = in_uv0 + offsets.xy;
#ifdef HAS_TX1
  v_uv.zw = in_uv1 + offsets.zw;
#else
  v_uv.zw = vec2(0.0);
#endif
  v_color = in_color * scene_material[kMaterialColor];

  v_shadow = lights_matrix(kLightsProjector) * world;
  v_projector0 = lights_matrix(kLightsTextureProjection) * world;
  v_projector1 = lights_matrix(kLightsTextureProjection + 4) * world;
  for (int i = 0; i < 4; i++) v_mask[i] = lights_matrix(kLightsProjectorMasks + 4 * i) * world;
  v_layers = alone ? uvec2(0u) : in_layers;
}
