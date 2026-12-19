// The car parts (docs/archived_docs/shader-rework.md, step 4: the cars), vertex stage.
// Written for our draws: the vertex of draws/cars/car.h as typed
// inputs, the run's parts' matrices (block 1) picked by the vertex's part,
// the material (block 3) and the scene (block 0) by their car.h slots. One
// shader for every car part: it passes on everything the car pixel shaders
// read (cars/lit.frag, cars/unlit.frag), what a vertex lacks reading zero.
//
// Matrices in the blocks are four vec4 rows applied to a row vector
// (out.j = sum over i of v.i * row_i.j); mat4(row0, row1, row2, row3) * v
// is that product in GLSL, and mat3 of the rows' xyz the same without the
// translation.
//
// Defines:
//   NORMALIZE_NORMAL  the normal scaled to length 1 here (the game's vertex
//                     shaders vs_04, vs_05, vs_09)
#version 450

// --- blocks (set 1; draws/cars/car.h) -------------------------------------------
layout(set = 1, binding = 0, std140) uniform CarScene { vec4 car_scene[CARS_SCENE_SLOTS]; };
layout(set = 1, binding = 1, std140) uniform CarObject { vec4 car_object[CARS_OBJECT_SLOTS]; };
layout(set = 1, binding = 3, std140) uniform CarMaterial { vec4 car_material[CARS_MATERIAL_SLOTS]; };

// --- the vertex (draws/cars/car.h, vertex::) -------------------------------------
layout(location = 0) in vec4 in_position;  // w 1
layout(location = 1) in vec4 in_normal;
layout(location = 2) in vec4 in_tangent;   // w the bitangent's sign
layout(location = 3) in vec4 in_color;
layout(location = 4) in vec4 in_uv0;
layout(location = 5) in vec4 in_uv1;
layout(location = 6) in vec4 in_uv2;
layout(location = 7) in uvec2 in_layers;    // stage 0's and stage 1's layers
layout(location = 8) in vec4 in_offsets01;  // the material's uv offsets: xy uv0's, zw uv1's
layout(location = 9) in vec4 in_offsets23;  // xy uv2's
layout(location = 10) in uint in_part;      // the part's number in its segment

// --- to the pixel stage (cars/lit.frag, cars/unlit.frag) --------------------------
layout(location = 0) out vec3 v_world;
layout(location = 1) out vec3 v_normal;
layout(location = 2) out vec4 v_tangent;
layout(location = 3) out vec4 v_color;
layout(location = 4) out vec4 v_uv01;   // xy uv0, zw uv1
layout(location = 5) out vec2 v_uv2;
layout(location = 6) out vec4 v_shadow;  // directional light 0's shadow map space
layout(location = 7) flat out uvec2 v_layers;

mat4 object_matrix(int first) {
  return mat4(car_object[first], car_object[first + 1], car_object[first + 2],
              car_object[first + 3]);
}

vec3 normalized(vec3 v) {
  // The game's normalize: a zero vector stays zero.
  float d = dot(v, v);
  return d > 0.0 ? v * inversesqrt(d) : vec3(0.0);
}

void main() {
  int part = int(min(in_part, uint(CARS_OBJECT_PARTS - 1)));
  int first = part * CARS_OBJECT_PART_SLOTS;
  mat4 wvp = object_matrix(first + CARS_OBJECT_WVP);
  mat4 world_matrix = object_matrix(first + CARS_OBJECT_WORLD);
  vec4 position = vec4(in_position.xyz, 1.0);
  vec4 clip = wvp * position;
  // D3D's clip space has y up; Vulkan's y goes down (the HLSL build flips it
  // back).
  gl_Position = vec4(clip.x, -clip.y, clip.z, clip.w);

  vec4 world = world_matrix * position;
  v_world = world.xyz;
  mat3 rotation = mat3(world_matrix[0].xyz, world_matrix[1].xyz, world_matrix[2].xyz);
  vec3 normal = rotation * in_normal.xyz;
#ifdef NORMALIZE_NORMAL
  normal = normalized(normal);
#endif
  v_normal = normal;
  v_tangent = vec4(normalized(rotation * in_tangent.xyz), in_tangent.w);
  v_color = in_color * car_material[CARS_MATERIAL_MAT_COLOR_VS];
  vec4 offsets01 = in_offsets01 + car_material[CARS_MATERIAL_OFFSETS01];
  vec2 offsets23 = in_offsets23.xy + car_material[CARS_MATERIAL_OFFSETS23].xy;
  v_uv01 = vec4(in_uv0.xy + offsets01.xy, in_uv1.xy + offsets01.zw);
  v_uv2 = in_uv2.xy + offsets23;
  mat4 shadow = mat4(car_scene[CARS_SCENE_SHADOW_MATRIX], car_scene[CARS_SCENE_SHADOW_MATRIX + 1],
                     car_scene[CARS_SCENE_SHADOW_MATRIX + 2],
                     car_scene[CARS_SCENE_SHADOW_MATRIX + 3]);
  v_shadow = shadow * world;
  v_layers = in_layers;
}
