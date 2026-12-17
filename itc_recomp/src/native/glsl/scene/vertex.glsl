// What a scene version of a hand-written vertex shader shares
// (docs/shader-rework.md, step 3; compile_scene.py): the same role as
// vertex/vertex.glsl for the game's shaders, with typed vertex inputs in
// place of the 360's vertex fetches. compile_scene.py compiles
// vertex/model.vert beside this file, so its #include "vertex.glsl" is this
// one.
//
// The header compile_scene.py writes names each attribute the variant reads
// (POSITION, NORMAL, ... as in_position, in_normal, ...: typed inputs at
// draws::course::vertex's locations), and LAYERS, LAYERS_1 and LAYERS_2 as
// the vertex's layers and texture offsets, so model.vert's LAYERS path reads
// them as the layer versions read their three extra fetches.

// The attribute the variant reads as `name` (a typed input; `used`, the
// components the shader reads, was for the 360's fetches).
#define fetch_attribute(name, used) (name)

// A D3D matrix constant (four float4 rows, for row vectors: v * M) as a
// GLSL matrix, so that matrix * v is the same transform. at: the first row,
// for constants that hold several matrices.
#define MATRIX(name) MATRIX_AT(name, 0)
#define MATRIX_AT(name, at) mat4(name(at), name((at) + 1), name((at) + 2), name((at) + 3))
// Its rotation and scale only, for directions.
#define MATRIX3(name) mat3(name(0).xyz, name(1).xyz, name(2).xyz)

// A direction scaled to length 1; a zero direction stays 0 (the console's
// 0 times infinity).
vec3 normalized(vec3 v) {
  float length_squared = dot(v, v);
  return length_squared == 0.0 ? vec3(0.0) : v * inversesqrt(abs(length_squared));
}

vec4 out_position;
vec4 out_interpolators[16];

void vertex_shader(float vertex_index);

// The interpolators, at the locations the pixel shader of the pair reads
// (the variants' *_REG defines; the layers in XE_LAYERS_REG's).
layout(location = 0) out vec4 xe_out_interpolator_0;
layout(location = 1) out vec4 xe_out_interpolator_1;
layout(location = 2) out vec4 xe_out_interpolator_2;
layout(location = 3) out vec4 xe_out_interpolator_3;
layout(location = 4) out vec4 xe_out_interpolator_4;
layout(location = 5) out vec4 xe_out_interpolator_5;
layout(location = 6) out vec4 xe_out_interpolator_6;
layout(location = 7) out vec4 xe_out_interpolator_7;
layout(location = 8) out vec4 xe_out_interpolator_8;
layout(location = 9) out vec4 xe_out_interpolator_9;
layout(location = 10) out vec4 xe_out_interpolator_10;
layout(location = 11) out vec4 xe_out_interpolator_11;
layout(location = 12) out vec4 xe_out_interpolator_12;
layout(location = 13) out vec4 xe_out_interpolator_13;
layout(location = 14) out vec4 xe_out_interpolator_14;
layout(location = 15) out vec4 xe_out_interpolator_15;

// The position as the game's shaders write it (D3D's clip space, y up) to
// Vulkan's: y flipped, as the replay's viewport scale does (its -1), plus,
// when the pass block carries it, the replay's offset (the 360's half-pixel
// rule, in clip units). The HLSL flips y back for D3D (compile.sh's
// --flip-vert-y).
vec4 scene_host_position(vec4 guest) {
  precise vec4 p = vec4(guest.x, -guest.y, guest.z, guest.w);
#ifdef SCENE_PASS_NDC_OFFSET
  p.xy += scene_pass[SCENE_PASS_NDC_OFFSET].xy * guest.w;
#endif
  return p;
}

void main() {
  out_position = vec4(0.0);
  for (int i = 0; i < 16; i++) out_interpolators[i] = vec4(0.0);
  vertex_shader(0.0);  // model.vert doesn't read the index
  gl_Position = scene_host_position(out_position);
  xe_out_interpolator_0 = out_interpolators[0];
  xe_out_interpolator_1 = out_interpolators[1];
  xe_out_interpolator_2 = out_interpolators[2];
  xe_out_interpolator_3 = out_interpolators[3];
  xe_out_interpolator_4 = out_interpolators[4];
  xe_out_interpolator_5 = out_interpolators[5];
  xe_out_interpolator_6 = out_interpolators[6];
  xe_out_interpolator_7 = out_interpolators[7];
  xe_out_interpolator_8 = out_interpolators[8];
  xe_out_interpolator_9 = out_interpolators[9];
  xe_out_interpolator_10 = out_interpolators[10];
  xe_out_interpolator_11 = out_interpolators[11];
  xe_out_interpolator_12 = out_interpolators[12];
  xe_out_interpolator_13 = out_interpolators[13];
  xe_out_interpolator_14 = out_interpolators[14];
  xe_out_interpolator_15 = out_interpolators[15];
}
