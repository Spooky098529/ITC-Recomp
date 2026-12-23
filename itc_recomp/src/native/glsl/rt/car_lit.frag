#version 460
#extension GL_GOOGLE_include_directive : require
// The cars' lit materials with rays (docs/ray-tracing.md): vulkan-rt's own copy
// of ../scene/cars/lit.frag, used in the main view in place of theirs. What
// differs: the street lamps light the surface, each with a ray for its shadow
// (gather_lamps), as do the neons (gather_neon) and the other cars' lights (gather_car_lights), and the programs that read the sphere map (ENV_SPHERE) have
// their reflection traced (reflection_color). lit.frag, its header and the
// other backends don't use this; a fix there has to be made here too.
//
// CAR_PROGRAM: the pixel shader's number (draws/cars/car.h's variant), its
// features below as glsl/scene/systems/cars.py gives them. Compiled by hand into
// native/generated_rt_car_lit_frag.h, again after a change to scene.glsl: 3 to 33,
// and 19, 20, 30, 31 and 32 again with -DOPAQUE (for draws with no alpha test:
// hidden pixels are rejected before their rays):
//   glslc -O --target-env=vulkan1.3 -DCAR_PROGRAM=19 -mfmt=c car_lit.frag -o -

#define RAY_CAP
#include "scene.glsl"

#ifdef OPAQUE
layout(early_fragment_tests) in;
#endif

layout(push_constant) uniform RayConstants {
  uint ray_mask;       // what the reflections' rays see: all but the car itself; from
                       // bit 8 the car's number (scene.glsl's car_light_owner);
                       // bit 31: a wing mirror's glass
  float ray_distance;  // how far they go, 0 for none
  uint lamps_first;    // the car's street lamps in `lights`, two slots each:
  uint lamp_count;     // the position, then the color (its brightness in it)
};

// --- the contract (draws/cars/car.h) ---
#define CARS_SCENE_VIEW 0
#define CARS_SCENE_EYE 4
#define CARS_SCENE_SHADOW_MAP_SIZE 67
#define CARS_SCENE_FLAGS 68
#define CARS_SCENE_SLOTS 69
#define CARS_MATERIAL_BASE_COLOR 1
#define CARS_MATERIAL_MAT_PARAM 2
#define CARS_MATERIAL_MAT_AMBIENT_DIFFUSE 3
#define CARS_MATERIAL_MAT_SPECULAR_COLOR 4
#define CARS_MATERIAL_MOD_TEX_ALPHA 5
#define CARS_MATERIAL_ALPHA_TEST 6
#define CARS_MATERIAL_SLOTS 9

// --- the programs ---
#if CAR_PROGRAM == 3  // ps_9C3EB0925F0E75E8
#define NORMALIZE_NORMAL
#define TX0_UV uv0
#define ALPHA_SATURATE
#define HAS_DLightDir
#define HAS_PntLightPos
#define HAS_ModTexAlpha
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 1
#define TEXTURE0_TYPE texture2DArray
#define tx0_VIEW t0
#define tx0_SAMPLER s0
#define tx0_LAYER v_layers.x
#elif CAR_PROGRAM == 4  // ps_BDEC67D7B4DF91A1
#define NORMALIZE_NORMAL
#define TX0_UV uv0
#define ALPHA_SATURATE
#define HAS_DLightDir
#define HAS_PntLightPos
#define HAS_ModTexAlpha
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 1
#define TEXTURE0_TYPE texture2DArray
#define tx0_VIEW t0
#define tx0_SAMPLER s0
#define tx0_LAYER v_layers.x
#elif CAR_PROGRAM == 5  // ps_ADC9112A32A92816
#define NORMALIZE_NORMAL
#define ALPHA_SATURATE
#define HAS_DLightDir
#define HAS_PntLightPos
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 0
#elif CAR_PROGRAM == 6  // ps_9545946DCF6DAA68
#define NORMALIZE_NORMAL
#define TX1_UV uv1
#define ALPHA_SATURATE
#define HAS_DLightDir
#define HAS_PntLightPos
#define HAS_ModTexAlpha
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 1
#define TEXTURE0_TYPE texture2DArray
#define tx1_VIEW t0
#define tx1_SAMPLER s0
#define tx1_LAYER v_layers.y
#elif CAR_PROGRAM == 7  // ps_4D4E75047AD3113C
#define HAS_DLightDir
#define HAS_PntLightPos
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 0
#elif CAR_PROGRAM == 8  // ps_081DC50B5AC61E86
#define TX0_UV uv0
#define HAS_DLightDir
#define HAS_PntLightPos
#define HAS_ModTexAlpha
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 1
#define TEXTURE0_TYPE texture2DArray
#define tx0_VIEW t0
#define tx0_SAMPLER s0
#define tx0_LAYER v_layers.x
#elif CAR_PROGRAM == 9  // ps_D44A670FAC1645E2
#define SPECULAR
#define SPECULAR_FLOOR 0.0
#define HAS_DLightDir
#define HAS_PntLightPos
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 0
#elif CAR_PROGRAM == 10  // ps_E879BF6541C75A18
#define TX0_UV uv0
#define SPECULAR
#define SPECULAR_FLOOR 0.0
#define HAS_DLightDir
#define HAS_PntLightPos
#define HAS_ModTexAlpha
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 1
#define TEXTURE0_TYPE texture2DArray
#define tx0_VIEW t0
#define tx0_SAMPLER s0
#define tx0_LAYER v_layers.x
#elif CAR_PROGRAM == 11  // ps_503D67F05D6DAA03
#define NORMALIZE_NORMAL
#define SPECULAR
#define PROJTEX_CLAMP
#define ALPHA_SATURATE
#define HAS_DLightDir
#define HAS_PntLightPos
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 0
#elif CAR_PROGRAM == 12  // ps_72DE42674BE25160
#define NORMALIZE_NORMAL
#define TX0_UV uv0
#define SPECULAR
#define PROJTEX_CLAMP
#define ALPHA_SATURATE
#define HAS_DLightDir
#define HAS_PntLightPos
#define HAS_ModTexAlpha
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 1
#define TEXTURE0_TYPE texture2DArray
#define tx0_VIEW t0
#define tx0_SAMPLER s0
#define tx0_LAYER v_layers.x
#elif CAR_PROGRAM == 13  // ps_7D284F3081040B09
#define NORMALIZE_NORMAL
#define TX0_UV uv0
#define SPECULAR
#define PROJTEX_CLAMP
#define ALPHA_SATURATE
#define HAS_DLightDir
#define HAS_PntLightPos
#define HAS_ModTexAlpha
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 1
#define TEXTURE0_TYPE texture2DArray
#define tx0_VIEW t0
#define tx0_SAMPLER s0
#define tx0_LAYER v_layers.x
#elif CAR_PROGRAM == 14  // ps_BD9BB201950E597D
#define NORMALIZE_NORMAL
#define TX1_UV uv1
#define SPECULAR
#define PROJTEX_CLAMP
#define ALPHA_SATURATE
#define HAS_DLightDir
#define HAS_PntLightPos
#define HAS_ModTexAlpha
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 1
#define TEXTURE0_TYPE texture2DArray
#define tx1_VIEW t0
#define tx1_SAMPLER s0
#define tx1_LAYER v_layers.y
#elif CAR_PROGRAM == 15  // ps_703BAF8642EAEBBC
#define NORMALIZE_NORMAL
#define TX2_UV uv2
#define SPECULAR
#define PROJTEX_CLAMP
#define ALPHA_SATURATE
#define HAS_DLightDir
#define HAS_PntLightPos
#define HAS_ModTexAlpha
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 1
#define TEXTURE0_TYPE texture2DArray
#define tx2_VIEW t0
#define tx2_SAMPLER s0
#define tx2_LAYER 0
#elif CAR_PROGRAM == 16  // ps_0E1E9AD0349FAC43
#define NORMALIZE_NORMAL
#define TX0_UV uv0
#define TX1_UV uv1
#define SPECULAR
#define PROJTEX_CLAMP
#define ALPHA_SATURATE
#define HAS_DLightDir
#define HAS_PntLightPos
#define HAS_ModTexAlpha
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 2
#define TEXTURE0_TYPE texture2DArray
#define TEXTURE1_TYPE texture2DArray
#define tx0_VIEW t0
#define tx0_SAMPLER s0
#define tx0_LAYER v_layers.x
#define tx1_VIEW t1
#define tx1_SAMPLER s1
#define tx1_LAYER v_layers.y
#elif CAR_PROGRAM == 17  // ps_9631C4722114ACD5
#define NORMALIZE_NORMAL
#define TX0_UV uv0
#define SPTX0_UV uv1
#define SPECULAR
#define PROJTEX_CLAMP
#define ALPHA_SATURATE
#define HAS_DLightDir
#define HAS_PntLightPos
#define HAS_ModTexAlpha
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 2
#define TEXTURE0_TYPE texture2DArray
#define TEXTURE1_TYPE texture2DArray
#define tx0_VIEW t0
#define tx0_SAMPLER s0
#define tx0_LAYER v_layers.x
#define sptx0_VIEW t1
#define sptx0_SAMPLER s1
#define sptx0_LAYER v_layers.y
#elif CAR_PROGRAM == 18  // ps_B4CDFEA09B540BC3
#define BTX0_UV uv1
#define SPECULAR
#define PROJTEX_CLAMP
#define ALPHA_SATURATE
#define HAS_DLightDir
#define HAS_PntLightPos
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 1
#define TEXTURE0_TYPE texture2DArray
#define btx0_VIEW t0
#define btx0_SAMPLER s0
#define btx0_LAYER v_layers.x
#elif CAR_PROGRAM == 19  // ps_B2B10AE1E0E9FE13
#define NORMALIZE_NORMAL
#define SPECULAR
#define ENV_SPHERE
#define PROJTEX_CLAMP
#define ALPHA_SATURATE
#define HAS_DLightDir
#define HAS_PntLightPos
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 1
#define TEXTURE0_TYPE texture2DArray
#define spheretx0_VIEW t0
#define spheretx0_SAMPLER s0
#define spheretx0_LAYER 0
#elif CAR_PROGRAM == 20  // ps_76DEE068496E05C1
#define NORMALIZE_NORMAL
#define TX0_UV uv0
#define SPECULAR
#define ENV_SPHERE
#define PROJTEX_CLAMP
#define ALPHA_SATURATE
#define HAS_DLightDir
#define HAS_PntLightPos
#define HAS_ModTexAlpha
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 2
#define TEXTURE0_TYPE texture2DArray
#define TEXTURE1_TYPE texture2DArray
#define tx0_VIEW t0
#define tx0_SAMPLER s0
#define tx0_LAYER v_layers.x
#define spheretx0_VIEW t1
#define spheretx0_SAMPLER s1
#define spheretx0_LAYER 0
#elif CAR_PROGRAM == 21  // ps_919CB09ADFA6FA77
#define NORMALIZE_NORMAL
#define SPECULAR
#define ENV_CUBE
#define PROJTEX_CLAMP
#define ALPHA_SATURATE
#define HAS_DLightDir
#define HAS_PntLightPos
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 1
#define TEXTURE0_TYPE textureCube
#define cubetx0_VIEW t0
#define cubetx0_SAMPLER s0
#define cubetx0_LAYER 0
#elif CAR_PROGRAM == 22  // ps_7ECFFC514C780F01
#define NORMALIZE_NORMAL
#define TX0_UV uv0
#define SPECULAR
#define ENV_CUBE
#define PROJTEX_CLAMP
#define ALPHA_SATURATE
#define HAS_DLightDir
#define HAS_PntLightPos
#define HAS_ModTexAlpha
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 2
#define TEXTURE0_TYPE texture2DArray
#define TEXTURE1_TYPE textureCube
#define tx0_VIEW t0
#define tx0_SAMPLER s0
#define tx0_LAYER v_layers.x
#define cubetx0_VIEW t1
#define cubetx0_SAMPLER s1
#define cubetx0_LAYER 0
#elif CAR_PROGRAM == 23  // ps_B69BADFDF194591C
#define NORMALIZE_NORMAL
#define TX2_UV uv2
#define SPECULAR
#define ENV_CUBE
#define PROJTEX_CLAMP
#define ALPHA_SATURATE
#define HAS_DLightDir
#define HAS_PntLightPos
#define HAS_ModTexAlpha
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 2
#define TEXTURE0_TYPE texture2DArray
#define TEXTURE1_TYPE textureCube
#define tx2_VIEW t0
#define tx2_SAMPLER s0
#define tx2_LAYER 0
#define cubetx0_VIEW t1
#define cubetx0_SAMPLER s1
#define cubetx0_LAYER 0
#elif CAR_PROGRAM == 24  // ps_27A79CBF2701BC34
#define NORMALIZE_NORMAL
#define TX0_UV uv0
#define TX1_UV uv1
#define SPECULAR
#define ENV_CUBE
#define PROJTEX_CLAMP
#define ALPHA_SATURATE
#define HAS_DLightDir
#define HAS_PntLightPos
#define HAS_ModTexAlpha
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 3
#define TEXTURE0_TYPE texture2DArray
#define TEXTURE1_TYPE texture2DArray
#define TEXTURE2_TYPE textureCube
#define tx0_VIEW t0
#define tx0_SAMPLER s0
#define tx0_LAYER v_layers.x
#define tx1_VIEW t1
#define tx1_SAMPLER s1
#define tx1_LAYER v_layers.y
#define cubetx0_VIEW t2
#define cubetx0_SAMPLER s2
#define cubetx0_LAYER 0
#elif CAR_PROGRAM == 25  // ps_B69B96EA03E33591
#define NORMALIZE_NORMAL
#define TX0_UV uv0
#define BASE_COLOR
#define SPECULAR
#define ENV_CUBE
#define PROJTEX_CLAMP
#define ALPHA_SATURATE
#define HAS_DLightDir
#define HAS_PntLightPos
#define HAS_ModTexAlpha
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 2
#define TEXTURE0_TYPE texture2DArray
#define TEXTURE1_TYPE textureCube
#define tx0_VIEW t0
#define tx0_SAMPLER s0
#define tx0_LAYER v_layers.x
#define cubetx0_VIEW t1
#define cubetx0_SAMPLER s1
#define cubetx0_LAYER 0
#elif CAR_PROGRAM == 26  // ps_31BAD415DAE7A479
#define NORMALIZE_NORMAL
#define SPTX0_UV uv0
#define SPECULAR
#define ENV_CUBE
#define PROJTEX_CLAMP
#define ALPHA_SATURATE
#define HAS_DLightDir
#define HAS_PntLightPos
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 2
#define TEXTURE0_TYPE texture2DArray
#define TEXTURE1_TYPE textureCube
#define sptx0_VIEW t0
#define sptx0_SAMPLER s0
#define sptx0_LAYER v_layers.x
#define cubetx0_VIEW t1
#define cubetx0_SAMPLER s1
#define cubetx0_LAYER 0
#elif CAR_PROGRAM == 27  // ps_799FD00553C9E4AA
#define NORMALIZE_NORMAL
#define TX0_UV uv0
#define SPTX0_UV uv1
#define SPECULAR
#define ENV_CUBE
#define PROJTEX_CLAMP
#define ALPHA_SATURATE
#define HAS_DLightDir
#define HAS_PntLightPos
#define HAS_ModTexAlpha
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 3
#define TEXTURE0_TYPE texture2DArray
#define TEXTURE1_TYPE texture2DArray
#define TEXTURE2_TYPE textureCube
#define tx0_VIEW t0
#define tx0_SAMPLER s0
#define tx0_LAYER v_layers.x
#define sptx0_VIEW t1
#define sptx0_SAMPLER s1
#define sptx0_LAYER v_layers.y
#define cubetx0_VIEW t2
#define cubetx0_SAMPLER s2
#define cubetx0_LAYER 0
#elif CAR_PROGRAM == 28  // ps_6E9AB15C8DAAAB83
#define SHADOW
#define NORMALIZE_NORMAL
#define TX0_UV uv0
#define SPECULAR
#define PROJTEX_CLAMP
#define ALPHA_SATURATE
#define HAS_DLightDir
#define HAS_PntLightPos
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 2
#define TEXTURE0_TYPE texture2DArray
#define TEXTURE1_TYPE texture2DArray
#define tx0_VIEW t0
#define tx0_SAMPLER s0
#define tx0_LAYER v_layers.x
#define dlshd00_VIEW t1
#define dlshd00_SAMPLER s1
#define dlshd00_LAYER 0
#elif CAR_PROGRAM == 29  // ps_AFAAAD8C18FA5956
#define NORMALIZE_NORMAL
#define TX0_UV uv0
#define SPECULAR
#define BACKLIT_HIGHLIGHT
#define ENV_CUBE
#define ALPHA_SATURATE
#define PROJTEX_CLAMP
#define HAS_DLightDir
#define HAS_PntLightPos
#define HAS_ModTexAlpha
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 2
#define TEXTURE0_TYPE texture2DArray
#define TEXTURE1_TYPE textureCube
#define tx0_VIEW t0
#define tx0_SAMPLER s0
#define tx0_LAYER v_layers.x
#define cubetx0_VIEW t1
#define cubetx0_SAMPLER s1
#define cubetx0_LAYER 0
#elif CAR_PROGRAM == 30  // ps_A3888CA6DC7CAAAA
#define SHADOW
#define NORMALIZE_NORMAL
#define TX0_UV uv0
#define BASE_COLOR
#define BASE_ALPHA
#define SPECULAR
#define BACKLIT_HIGHLIGHT
#define REFLECTION_MASK uv0
#define FRESNEL
#define ENV_SPHERE
#define SPHERE_NORMALIZE
#define PROJTEX_CLAMP
#define HAS_DLightDir
#define HAS_PntLightPos
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 3
#define TEXTURE0_TYPE texture2DArray
#define TEXTURE1_TYPE texture2DArray
#define TEXTURE2_TYPE texture2DArray
#define tx0_VIEW t0
#define tx0_SAMPLER s0
#define tx0_LAYER v_layers.x
#define refmasktx0_VIEW t0
#define refmasktx0_SAMPLER s0
#define refmasktx0_LAYER v_layers.x
#define spheretx0_VIEW t1
#define spheretx0_SAMPLER s1
#define spheretx0_LAYER 0
#define dlshd00_VIEW t2
#define dlshd00_SAMPLER s2
#define dlshd00_LAYER 0
#elif CAR_PROGRAM == 31  // ps_375EE1E85E22C6A3
#define SHADOW
#define NORMALIZE_NORMAL
#define TX0_UV uv0
#define BASE_COLOR
#define BASE_COLOR_OVER
#define BASE_ALPHA
#define SPECULAR
#define BACKLIT_HIGHLIGHT
#define SPECULAR_ALPHA
#define FRESNEL
#define ENV_SPHERE
#define SPHERE_NORMALIZE
#define PROJTEX_CLAMP
#define HAS_DLightDir
#define HAS_PntLightPos
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 3
#define TEXTURE0_TYPE texture2DArray
#define TEXTURE1_TYPE texture2DArray
#define TEXTURE2_TYPE texture2DArray
#define tx0_VIEW t0
#define tx0_SAMPLER s0
#define tx0_LAYER v_layers.x
#define spheretx0_VIEW t1
#define spheretx0_SAMPLER s1
#define spheretx0_LAYER 0
#define dlshd00_VIEW t2
#define dlshd00_SAMPLER s2
#define dlshd00_LAYER 0
#elif CAR_PROGRAM == 32  // ps_0B0CB89AB60BE5C7
#define SHADOW
#define NORMALIZE_NORMAL
#define TX0_UV uv0
#define SPECULAR
#define BACKLIT_HIGHLIGHT
#define SPECULAR_ALPHA
#define FRESNEL
#define ENV_SPHERE
#define SPHERE_NORMALIZE
#define PROJTEX_CLAMP
#define HAS_DLightDir
#define HAS_PntLightPos
#define DIRECTIONAL_COUNT 3
#define POINT_COUNT 4
#define TEXTURE_COUNT 3
#define TEXTURE0_TYPE texture2DArray
#define TEXTURE1_TYPE texture2DArray
#define TEXTURE2_TYPE texture2DArray
#define tx0_VIEW t0
#define tx0_SAMPLER s0
#define tx0_LAYER v_layers.x
#define spheretx0_VIEW t1
#define spheretx0_SAMPLER s1
#define spheretx0_LAYER 0
#define dlshd00_VIEW t2
#define dlshd00_SAMPLER s2
#define dlshd00_LAYER 0
#elif CAR_PROGRAM == 33  // ps_0E7B2A6B2E322308
#define NORMALIZE_NORMAL
#define TX0_UV uv0
#define TX1_UV uv1
#define TX1_OVER
#define SPECULAR
#define SPECULAR_FLOOR 0.0
#define TWO_SIDED
#define REFLECTION_MASK uv1
#define FRESNEL
#define ENV_SPHERE
#define SPHERE_NORMALIZE
#define PROJTEX_CLAMP
#define HAS_PntLightPos
#define POINT_COUNT 2
#define TEXTURE_COUNT 3
#define TEXTURE0_TYPE texture2DArray
#define TEXTURE1_TYPE texture2DArray
#define TEXTURE2_TYPE texture2DArray
#define tx0_VIEW t0
#define tx0_SAMPLER s0
#define tx0_LAYER v_layers.x
#define tx1_VIEW t1
#define tx1_SAMPLER s1
#define tx1_LAYER v_layers.y
#define refmasktx0_VIEW t1
#define refmasktx0_SAMPLER s1
#define refmasktx0_LAYER v_layers.y
#define spheretx0_VIEW t2
#define spheretx0_SAMPLER s2
#define spheretx0_LAYER 0
#else
#error "no such program"
#endif


// --- blocks (set 1; draws/cars/car.h) -------------------------------------------
layout(set = 1, binding = 0, std140) uniform CarScene { vec4 car_scene[CARS_SCENE_SLOTS]; };
layout(set = 1, binding = 3, std140) uniform CarMaterial { vec4 car_material[CARS_MATERIAL_SLOTS]; };

#define matView(i) car_scene[CARS_SCENE_VIEW + (i)]
#define EyePos car_scene[CARS_SCENE_EYE]
#define DLightDir(i) car_scene[5 + (i)]
#define PntLightPos(i) car_scene[8 + (i)]
#define PntLightAtten(i) car_scene[16 + (i)]
#define SpotLightDir(i) car_scene[24 + (i)]
#define SpotLightCone(i) car_scene[32 + (i)]
#define AmbientColor car_scene[40]
#define DLightColor(i) car_scene[41 + (i)]
#define DLightSpecularColor(i) car_scene[44 + (i)]
#define PntLightColor(i) car_scene[47 + (i)]
#define PntLightSpecularColor(i) car_scene[55 + (i)]
#define shadowMapSize car_scene[CARS_SCENE_SHADOW_MAP_SIZE]
#define UseProjTex (car_scene[CARS_SCENE_FLAGS].x != 0.0)
#define BaseColor car_material[CARS_MATERIAL_BASE_COLOR]
#define MatParam car_material[CARS_MATERIAL_MAT_PARAM]
#define MatAmbientDiffuse car_material[CARS_MATERIAL_MAT_AMBIENT_DIFFUSE]
#define MatSpecularColor car_material[CARS_MATERIAL_MAT_SPECULAR_COLOR]
#ifdef HAS_ModTexAlpha
#define TEXTURE_ALPHA_SCALE car_material[CARS_MATERIAL_MOD_TEX_ALPHA]
#else
#define TEXTURE_ALPHA_SCALE vec4(1.0)
#endif

// --- textures (set 3) -------------------------------------------------------------
#if TEXTURE_COUNT > 0
layout(set = 3, binding = 0) uniform TEXTURE0_TYPE t0;
#endif
#if TEXTURE_COUNT > 1
layout(set = 3, binding = 1) uniform TEXTURE1_TYPE t1;
#endif
#if TEXTURE_COUNT > 2
layout(set = 3, binding = 2) uniform TEXTURE2_TYPE t2;
#endif
#if TEXTURE_COUNT > 3
layout(set = 3, binding = 3) uniform TEXTURE3_TYPE t3;
#endif
#if TEXTURE_COUNT > 4
layout(set = 3, binding = 4) uniform TEXTURE4_TYPE t4;
#endif
#if TEXTURE_COUNT > 5
#error "at most 5 textures"
#endif
#if TEXTURE_COUNT > 0
layout(set = 3, binding = TEXTURE_COUNT + 0) uniform sampler s0;
#endif
#if TEXTURE_COUNT > 1
layout(set = 3, binding = TEXTURE_COUNT + 1) uniform sampler s1;
#endif
#if TEXTURE_COUNT > 2
layout(set = 3, binding = TEXTURE_COUNT + 2) uniform sampler s2;
#endif
#if TEXTURE_COUNT > 3
layout(set = 3, binding = TEXTURE_COUNT + 3) uniform sampler s3;
#endif
#if TEXTURE_COUNT > 4
layout(set = 3, binding = TEXTURE_COUNT + 4) uniform sampler s4;
#endif

#define sample_2d(name, uv) \
  texture(sampler2DArray(name##_VIEW, name##_SAMPLER), vec3((uv), float(name##_LAYER)))
#define sample_2d_level0(name, uv) \
  textureLod(sampler2DArray(name##_VIEW, name##_SAMPLER), vec3((uv), float(name##_LAYER)), 0.0)
#define sample_cube(name, direction) \
  texture(samplerCube(name##_VIEW, name##_SAMPLER), (direction))

// --- from the vertex stage (cars/part.vert) --------------------------------------
layout(location = 0) in vec3 v_world;
layout(location = 1) in vec3 v_normal;
layout(location = 2) in vec4 v_tangent;
layout(location = 3) in vec4 v_color;
layout(location = 4) in vec4 v_uv01;
layout(location = 5) in vec2 v_uv2;
layout(location = 6) in vec4 v_shadow;
layout(location = 7) flat in uvec2 v_layers;

#define uv0 v_uv01.xy
#define uv1 v_uv01.zw
#define uv2 v_uv2

layout(location = 0) out vec4 out_color;

// --- the game's lighting model -----------------------------------------------------
#ifndef SPECULAR_FLOOR
#define SPECULAR_FLOOR 1e-5
#endif
// pow(cosine, shininess), the cosine kept off 0 by the floor; log2(0) held
// at the most negative float, so a shininess of 0 still gives 1.
float specular_power(float cosine, float shininess) {
  float log_cosine = max(log2(max(cosine, SPECULAR_FLOOR)), -3.40282347e38);
  return exp2(shininess * log_cosine);
}

// Products where 0 times anything is 0, even infinity (a light's falloff or
// a highlight's power can be infinite; the console multiplies this way).
float times(float a, float b) { return (a == 0.0 || b == 0.0) ? 0.0 : a * b; }
vec3 scale_color(vec3 color, float factor) {
  if (factor == 0.0) return vec3(0.0);
  return mix(color * factor, vec3(0.0), equal(color, vec3(0.0)));
}
vec3 times(vec3 a, vec3 b) { return vec3(times(a.x, b.x), times(a.y, b.y), times(a.z, b.z)); }

// A light-space position as texture coordinates (y down) and depth, and
// whether it's inside the light's frustum.
bool in_light_frustum(vec4 coords, out vec2 uv, out float depth) {
  vec3 p = coords.xyz * (1.0 / coords.w);
  uv = vec2(p.x * 0.5 + 0.5, 1.0 - (p.y * 0.5 + 0.5));
  depth = p.z;
  return abs(p.x) < 1.0 && abs(p.y) < 1.0 && p.z < 1.0 && p.z > 0.0;
}

#ifdef SHADOW
// The shadow map's 16 taps, in texels around the point.
const vec2 kShadowTaps[16] = vec2[](
    vec2(0.460800, -2.403328), vec2(-0.708608, -0.888832), vec2(1.925120, -1.630208),
    vec2(0.791552, -2.091008), vec2(-0.936960, -0.435200), vec2(-1.236992, -1.226752),
    vec2(1.760256, -0.771072), vec2(-0.051200, 0.107520), vec2(-1.241088, 1.167360),
    vec2(-1.899520, -0.004096), vec2(0.662528, 0.181248), vec2(0.700416, 0.279552),
    vec2(0.431104, 0.830464), vec2(-1.482752, 2.145280), vec2(2.423808, 0.549888),
    vec2(0.555008, 1.526784));

// The share of taps whose stored depth is less than the point's: 1 outside
// the map. Read at level 0 (the map has one level, and its sampler the same
// filter both ways), so it can sit in UseProjTex's branch.
float shadow_taps(vec4 coords) {
  vec2 uv;
  float depth;
  bool inside = in_light_frustum(coords, uv, depth);
  float texel = 1.0 / shadowMapSize.x;
  float count = 0.0;
  for (int k = 0; k < 16; k++) {
    float stored = sample_2d_level0(dlshd00, uv + kShadowTaps[k] * texel).x;
    if (stored < depth) count += 1.0;
  }
  return inside ? count / 16.0 : 1.0;
}
#endif

// The surface at this pixel.
vec3 surface_normal() {
#ifdef BTX0_UV
  vec3 bump = sample_2d(btx0, BTX0_UV).xyz * 2.0 - 1.0;
  vec3 bitangent = cross(v_tangent.xyz, v_normal) * v_tangent.w;
  return normalize(bump.x * v_tangent.xyz + bump.y * bitangent + bump.z * v_normal);
#elif defined(NORMALIZE_NORMAL)
  return normalize(v_normal);
#else
  return v_normal;
#endif
}

// The surface's color (rgb) and opacity (a) before lighting.
vec4 surface_color() {
#if defined(TX0_UV) && defined(TX1_UV) && defined(TX1_OVER)
  vec4 base = sample_2d(tx0, TX0_UV), detail = sample_2d(tx1, TX1_UV);
  float base_alpha = max(base.a, v_color.a);
  float alpha = base_alpha + detail.a - base_alpha * detail.a;
  vec3 color = detail.rgb * detail.a + base.rgb * base_alpha * (1.0 - detail.a);
  return vec4(alpha > 0.001 ? color / alpha : vec3(0.0), alpha);
#elif defined(TX0_UV) && defined(TX1_UV)
  vec4 base = sample_2d(tx0, TX0_UV), detail = sample_2d(tx1, TX1_UV);
  float base_alpha = base.a * TEXTURE_ALPHA_SCALE.x, detail_alpha = detail.a * TEXTURE_ALPHA_SCALE.y;
  return vec4(mix(base.rgb, detail.rgb, detail_alpha),
              1.0 - (1.0 - base_alpha) * (1.0 - detail_alpha));
#elif defined(TX0_UV) && defined(BASE_COLOR)
  vec4 texel = sample_2d(tx0, TX0_UV);
  float alpha = texel.a * TEXTURE_ALPHA_SCALE.x;
#if defined(BASE_ALPHA) && defined(BASE_COLOR_OVER)
  return vec4(mix(texel.rgb, BaseColor.rgb, alpha), BaseColor.a);
#elif defined(BASE_ALPHA)
  return vec4(mix(BaseColor.rgb, texel.rgb, alpha), BaseColor.a);
#else
  return vec4(mix(BaseColor.rgb, texel.rgb, alpha), 1.0 - (1.0 - BaseColor.a) * (1.0 - alpha));
#endif
#elif defined(TX0_UV)
  vec4 texel = sample_2d(tx0, TX0_UV);
  return vec4(texel.rgb, texel.a * TEXTURE_ALPHA_SCALE.x);
#elif defined(TX1_UV)
  vec4 texel = sample_2d(tx1, TX1_UV);
  return vec4(texel.rgb, texel.a * TEXTURE_ALPHA_SCALE.y);
#elif defined(TX2_UV)
  vec4 texel = sample_2d(tx2, TX2_UV);
  return vec4(texel.rgb, texel.a * TEXTURE_ALPHA_SCALE.z);
#else
  return vec4(1.0);
#endif
}

#ifdef SPECULAR
float highlight_facing(vec3 normal, vec3 direction) {
#ifdef BACKLIT_HIGHLIGHT
  return 1.0 - min(dot(normal, direction), 0.0);
#else
  return 1.0;
#endif
}

float highlight_cosine(vec3 reflection, vec3 direction) {
#ifdef TWO_SIDED
  return abs(dot(reflection, direction));
#else
  return dot(reflection, direction);
#endif
}

float fresnel(vec3 normal, vec3 to_eye) {
#ifdef FRESNEL
  float facing = 1.0 - max(dot(to_eye, normal), 0.0);
  float square = facing * facing;
  return square * square * facing * 0.8 + 0.2;  // facing^5
#else
  return 1.0;
#endif
}

float reflection_mask() {
#ifdef REFLECTION_MASK
  return sample_2d(refmasktx0, REFLECTION_MASK).a;
#else
  return 0.0;
#endif
}

vec3 specular_color() {
#ifdef SPTX0_UV
  vec3 color = MatSpecularColor.rgb * sample_2d(sptx0, SPTX0_UV).rgb;
#else
  vec3 color = MatSpecularColor.rgb;
#endif
#ifdef REFLECTION_MASK
  color = mix(color, vec3(0.1), reflection_mask());
#endif
#ifdef SPECULAR_ALPHA
  color *= sample_2d(tx0, TX0_UV).a;
#endif
  return color;
}
#endif

float light_facing(float cosine) {
#ifdef TWO_SIDED
  return abs(cosine);
#else
  return max(cosine, 0.0);
#endif
}

struct Light {
  vec3 diffuse;
  vec3 specular;
};

Light gather_light(vec3 position, vec3 normal, vec3 reflection, float shadow, float view_factor) {
  Light light = Light(vec3(0.0), vec3(0.0));
#ifdef SPECULAR
  vec3 material_specular = specular_color() * view_factor;
#endif
#ifdef HAS_DLightDir
  for (int i = 0; i < DIRECTIONAL_COUNT && !cars_ambient(); i++) {
    vec3 direction = DLightDir(i).xyz;  // toward the light
    float reach = i == 0 ? shadow : 1.0;
    vec3 diffuse = DLightColor(i).rgb * MatAmbientDiffuse.w * light_facing(dot(normal, direction));
    light.diffuse += scale_color(diffuse, reach);
#ifdef SPECULAR
    vec3 highlight = scale_color(DLightSpecularColor(i).rgb * material_specular,
                                 specular_power(highlight_cosine(reflection, direction), MatParam.x));
    highlight = scale_color(highlight, highlight_facing(normal, direction));
    light.specular += scale_color(highlight, reach);
#endif
  }
#endif
#ifdef HAS_PntLightPos
  for (int i = 0; i < POINT_COUNT; i++) {
    vec3 to_light = PntLightPos(i).xyz - position;
    float distance2 = dot(to_light, to_light);
    vec3 direction = to_light * inversesqrt(distance2);
    // 1 / (a d^2 + b d + c)
    vec3 falloff = PntLightAtten(i).xyz;
    float attenuation = 1.0 / (falloff.x * distance2 + falloff.y * sqrt(distance2) + falloff.z);
    // Full inside the cone's cosine x, fading by (cosine - y) z outside.
    vec4 cone = SpotLightCone(i);
    float cosine = dot(direction, SpotLightDir(i).xyz);
    float spot = cosine > cone.x ? 1.0 : (cosine - cone.y) * cone.z;
    if (spot > 0.0) {
      float strength = spot * attenuation;
      vec3 diffuse = scale_color(PntLightColor(i).rgb * MatAmbientDiffuse.w,
                                 light_facing(dot(normal, direction)));
      light.diffuse += scale_color(diffuse, strength);
#ifdef SPECULAR
      vec3 highlight = scale_color(PntLightSpecularColor(i).rgb * material_specular,
                                   specular_power(highlight_cosine(reflection, direction), MatParam.x));
      highlight = scale_color(highlight, highlight_facing(normal, direction));
      light.specular += scale_color(highlight, strength);
#endif
    }
  }
#endif
  return light;
}

// The street lamps near the car (native/rt_scene.cpp's AddLamps): each shines
// downward, less with the distance squared, on what its ray isn't kept from.
const float kLampHighlight = 2.5;       // the game's own ratio (its unused lamp colors)
Light gather_lamps(vec3 position, vec3 normal, vec3 reflection, float view_factor, float width) {
  Light light = Light(vec3(0.0), vec3(0.0));
  if (gl_HelperInvocation) return light;
#ifdef SPECULAR
  vec3 material_specular = specular_color() * view_factor * kLampHighlight;
#endif
  cap_rays(lights[9].y);
  float least = lamp_least(lamps_first, 0u, uvec2(0u, lamp_count), position, normal, vec3(0.0));
  LampShare share = LampShare(vec3(0.0), 0.0, 0.0);
  vec3 rest_highlight = vec3(0.0);
  for (uint i = 0u; i < lamp_count; i++) {
    vec3 to_lamp = lights[lamps_first + 2u * i].xyz - position;
    float distance = length(to_lamp);
    vec3 direction = to_lamp / distance;
    vec3 color = lights[lamps_first + 2u * i + 1u].rgb * lamp_strength(to_lamp);
    vec3 diffuse = color * MatAmbientDiffuse.w * light_facing(dot(normal, direction));
    vec3 highlight = vec3(0.0);
#ifdef SPECULAR
    highlight = color * material_specular *
                specular_power(highlight_cosine(reflection, direction), MatParam.x) *
                smoothstep(0.0, 0.1, light_facing(dot(normal, direction)));
#endif
    // Too weak to be seen: no ray.
    vec3 most = max(diffuse, highlight);
    if (max(most.r, max(most.g, most.b)) < 1.0 / 255.0) continue;
    vec3 there = color * max(dot(normal, direction), 0.0);
    if (least > 0.0 && max(there.r, max(there.g, there.b)) < least) {
      share.rest += diffuse;
      rest_highlight += highlight;
      continue;
    }
    // (From a little off the surface, so it doesn't shade itself.)
    bool seen = lit_by(position + normal * 0.02, direction, 0.08, distance - kLampShort, width, 0xFFu);
    lamp_checked(there, seen ? 1.0 : 0.0, share);
    if (!seen) continue;
    light.diffuse += diffuse;
    light.specular += highlight;
  }
  light.diffuse += lamps_unchecked(share);
  light.specular += rest_highlight * (share.seen / max(share.checked, 1e-6));
  return light;
}

// The light from all around: the sky's and the city's in a race, or the game's.
vec3 around_color(vec3 position, vec3 normal) {
  if (!cars_ambient()) return AmbientColor.rgb;
  if (gl_HelperInvocation || dot(normal, normal) < 1e-4) return vec3(0.0);
  vec3 to_eye = EyePos.xyz - position;
  normal = normalize(normal);
#ifdef TWO_SIDED
  if (dot(normal, to_eye) < 0.0) normal = -normal;
#endif
  return ambient_here(gl_FragCoord.xy, position + normal * 0.03, normal, smoothstep(60.0, 120.0, length(to_eye)), int(lights[6].y));
}

// The neon tubes near the surface, this car's and the others'.
Light gather_neon(vec3 position, vec3 normal, vec3 reflection, float view_factor) {
  Light light = Light(vec3(0.0), vec3(0.0));
  if (gl_HelperInvocation) return light;
#ifdef SPECULAR
  vec3 material_specular = specular_color() * view_factor * kLampHighlight;
#endif
  uint first = uint(lights[0].x), count = uint(lights[0].y);
  for (uint i = 0u; i < count; i++) {
    uint tube = first + 3u * i;
    if (!near_neon(tube, position)) continue;
    float even = neon_even(tube, position + normal * 0.01, normal);
    for (int k = 0; k < neon_parts(tube); k++) {
      NeonPart part = neon_part(tube, k, position + normal * 0.01, normal, 0xFFu, true);
      part.color *= even;
      light.diffuse += part.color * MatAmbientDiffuse.w * max(dot(normal, part.direction), 0.0);
#ifdef SPECULAR
      light.specular += part.color * material_specular *
                        specular_power(highlight_cosine(reflection, part.direction), MatParam.x) *
                        smoothstep(0.0, 0.1, dot(normal, part.direction));
#endif
    }
  }
  return light;
}

// The signs and billboards in front of the surface.
Light gather_signs(vec3 position, vec3 normal, vec3 reflection, float view_factor, float width) {
  Light light = Light(vec3(0.0), vec3(0.0));
  if (gl_HelperInvocation || lights[3].y == 0.0) return light;
  cap_rays(lights[9].y);
#ifdef SPECULAR
  vec3 material_specular = specular_color() * view_factor;
#endif
  uint first = uint(lights[3].x), grid = uint(lights[3].z);
  uvec2 list = in_grid(grid, position);
  for (uint n = list.x; n < list.y; n++) {
    uint sign = first + 7u * of_grid(grid, n);
    int parts = sign_parts(sign, position, normal);
    for (int k = 0; k < parts; k++) {
      SignPart part = sign_part(sign, k, parts, position + normal * 0.02, normal, 0xFFu, width);
      light.diffuse += part.color * MatAmbientDiffuse.w * max(dot(normal, part.direction), 0.0);
#ifdef SPECULAR
      light.specular += part.color * material_specular *
                        specular_power(highlight_cosine(reflection, part.direction), MatParam.x) *
                        smoothstep(0.0, 0.1, dot(normal, part.direction));
#endif
    }
  }
  return light;
}

// The other cars' headlights, tail and brake lights (its own are drawn as lit).
const float kGlass = 0.85;  // how much a mirror gives back
const float kHeadOnCars = 0.625;       // the game's: 4 on the course, 2.5 on cars,
const float kCarLightHighlight = 2.0;  // 5 for the highlights
Light gather_car_lights(vec3 position, vec3 normal, vec3 reflection, float view_factor, float width) {
  Light light = Light(vec3(0.0), vec3(0.0));
  if (gl_HelperInvocation) return light;
#ifdef SPECULAR
  vec3 material_specular = specular_color() * view_factor * kCarLightHighlight;
#endif
  for (uint i = 0u; i < car_lights(); i++) {
    uint owner = car_light_owner(i);
    if (owner != 0u && owner == ((ray_mask >> 8) & 0xFFFFu)) continue;
    CarLight l = car_light(i, position);
    vec3 color = l.color * (l.head ? kHeadOnCars : 1.0);
    vec3 diffuse = color * MatAmbientDiffuse.w * light_facing(dot(normal, l.direction));
    vec3 highlight = vec3(0.0);
#ifdef SPECULAR
    highlight = color * material_specular *
                specular_power(highlight_cosine(reflection, l.direction), MatParam.x) *
                smoothstep(0.0, 0.1, light_facing(dot(normal, l.direction)));
#endif
    vec3 most = max(diffuse, highlight);
    if (max(most.r, max(most.g, most.b)) < 1.0 / 255.0) continue;
    if (!lit_by(position + normal * 0.02, l.direction, 0.08, l.distance - kCarLightShort, width, 0xFFu)) continue;
    light.diffuse += diffuse;
    light.specular += highlight;
  }
  return light;
}

#ifdef ENV_SPHERE
// A sphere map: the reflection in view space, onto the map's disc.
vec3 sphere_reflection(vec3 reflection) {
  vec3 view = reflection.x * matView(0).xyz + reflection.y * matView(1).xyz +
              reflection.z * matView(2).xyz;
#ifdef SPHERE_NORMALIZE
  view = normalize(view);
#endif
  vec3 r = vec3(-view.xy, 1.0 - view.z);
  vec2 uv = r.xy / (2.0 * length(r)) + 0.5;
  return sample_2d(spheretx0, uv).rgb;
}
#endif

// What the surface reflects: what a ray along the reflection hits, as bright
// as the game's picture of the surroundings can be (0 to 1); past the rays'
// reach, or with nothing hit (the sky, the glows), that picture. `width` and
// `spread`: how wide the pixel is on the surface, and how fast its reflection
// widens.
#ifdef ENV_SPHERE
vec3 reflection_color(vec3 position, vec3 reflection, float strength, float width, float spread) {
  vec3 picture = sphere_reflection(reflection);
  // Too weak to be seen, or a pixel shaded only for its neighbors' derivatives.
  if (strength < 1.0 / 255.0 || ray_distance <= 0.0 || gl_HelperInvocation) return picture;
  Hit hit = trace(position, normalize(reflection), 0.02, ray_distance, ray_mask & 0xFFu, width, spread);
  if (!hit.there) return picture;
  cap_rays(lights[9].y);
  // The lights of ours the hit's own shading hasn't got: the neon, and on
  // another car the lamps (this car's nearest: it's near enough).
  vec3 at = position + normalize(reflection) * hit.distance + hit.normal * 0.02;
  vec3 light = neon_light(at, hit.normal, 0xFEu, true) + car_lights_on(at, hit.normal, width);
  if (!hit.car && course_traced()) light += lamps_on(at, hit.normal, 1);
  light += signs_on(at, hit.normal, width);
  for (uint i = 0u; hit.car && i < lamp_count; i++) {
    vec3 to_lamp = lights[lamps_first + 2u * i].xyz - at;
    float strength = lamp_strength(to_lamp) * max(dot(hit.normal, normalize(to_lamp)), 0.0);
    vec3 color = lights[lamps_first + 2u * i + 1u].rgb * strength;
    if (max(color.r, max(color.g, color.b)) < 0.01) continue;
    if (ray_cap > 0 && int(i) >= ray_cap) {  // (nearest first: the rest unshadowed)
      light += color;
      continue;
    }
    if (lit_by(at, normalize(to_lamp), 0.08, length(to_lamp) - kLampShort, width, 0xFFu)) light += color;
  }
  hit.color += hit.surface * light;
  return mix(clamp(hit.color, 0.0, 1.0), picture,
             smoothstep(0.75 * ray_distance, ray_distance, hit.distance));
}
#endif

#if CAR_PROGRAM == 12 || CAR_PROGRAM == 21
// A wing mirror's glass: what a ray along the true reflection hits; past the rays'
// reach or with nothing hit (the sky, the lamps' glows) the rear-view camera's
// picture, looked up the same way the ray goes.
vec3 mirror_color(vec3 position, vec3 reflection, float width, float spread) {
  if (gl_HelperInvocation) return vec3(0.0);
  vec3 direction = normalize(reflection);
  cap_rays(0.0);
  Hit hit = trace(position, direction, 0.02, max(ray_distance, 1.0), ray_mask & 0xFFu, width, spread);
  float far = hit.there ? smoothstep(0.75 * ray_distance, ray_distance, hit.distance) : 1.0;
  vec3 color = vec3(0.0);
  if (far < 1.0) {
    vec3 at = position + direction * hit.distance + hit.normal * 0.02;
    vec3 light = neon_light(at, hit.normal, 0xFEu, true) + car_lights_on(at, hit.normal, width);
  if (!hit.car && course_traced()) light += lamps_on(at, hit.normal, 1);
  light += signs_on(at, hit.normal, width);
    for (uint i = 0u; hit.car && i < lamp_count; i++) {
      vec3 to_lamp = lights[lamps_first + 2u * i].xyz - at;
      vec3 lamp = lights[lamps_first + 2u * i + 1u].rgb * lamp_strength(to_lamp) *
                  max(dot(hit.normal, normalize(to_lamp)), 0.0);
      if (max(lamp.r, max(lamp.g, lamp.b)) < 0.01) continue;
      if (lit_by(at, normalize(to_lamp), 0.08, length(to_lamp) - kLampShort, width, 0xFFu)) light += lamp;
    }
    color = hit.color + hit.surface * light;
  }
  uint camera = uint(lights[1].x);
  if (far > 0.0 && camera != 0u) {
    vec4 p = mat4(lights[camera], lights[camera + 1u], lights[camera + 2u], lights[camera + 3u]) *
             vec4(position + direction * 1000.0, 1.0);
    if (p.w > 0.0) {
      vec2 uv = clamp(vec2(p.x / p.w * 0.5 + 0.5, 0.5 - p.y / p.w * 0.5), 0.002, 0.998);
      color = mix(color, textureLod(images[nonuniformEXT(uint(lights[1].y))], vec3(uv, 0.0), 0.0).rgb, far);
    }
  }
  return color;
}
#endif

bool alpha_test(float alpha) {
  uint function = uint(car_material[CARS_MATERIAL_ALPHA_TEST].x) & 7u;
  float reference = car_material[CARS_MATERIAL_ALPHA_TEST].y;
  // gpu::CompareOp: bit 0 less, bit 1 equal, bit 2 greater (7 always, 0 never).
  return (alpha < reference && (function & 1u) != 0u) ||
         (alpha == reference && (function & 2u) != 0u) ||
         (alpha > reference && (function & 4u) != 0u);
}

void main() {
  vec3 position = v_world;
  vec3 normal = surface_normal();
  vec3 reflection = vec3(0.0);
  float view_factor = 1.0;
#if defined(SPECULAR) || defined(ENV_CUBE) || defined(ENV_SPHERE)
  vec3 to_eye = normalize(EyePos.xyz - position);
  reflection = 2.0 * dot(to_eye, normal) * normal - to_eye;
#ifdef SPECULAR
  view_factor = fresnel(normal, to_eye);
#endif
#endif
  float ray_width = max(length(dFdx(position)), length(dFdy(position)));
  float ray_spread = min(max(length(dFdx(reflection)), length(dFdy(reflection))), 0.5);
  float shadow = 1.0;
#ifdef SHADOW
  if (UseProjTex) shadow = shadow_taps(v_shadow);
#endif
  Light light = gather_light(position, normal, reflection, shadow, view_factor);
  Light lamps = gather_lamps(position, normal, reflection, view_factor, ray_width);
  Light neon = gather_neon(position, normal, reflection, view_factor);
  Light beams = gather_car_lights(position, normal, reflection, view_factor, ray_width);
  Light signs = gather_signs(position, normal, reflection, view_factor, ray_width);
  light.diffuse += lamps.diffuse + neon.diffuse + beams.diffuse + signs.diffuse;
  light.specular += lamps.specular + neon.specular + beams.specular + signs.specular;

  vec4 surface = surface_color();

  vec3 lighting = around_color(position, normal) + MatAmbientDiffuse.rgb + light.diffuse;
  vec4 color;
  color.rgb = times(times(surface.rgb, v_color.rgb), lighting) + light.specular;
#ifdef TX1_OVER
  color.a = surface.a;  // the vertex alpha is in it
#else
  color.a = surface.a * v_color.a;
#endif
#ifdef ALPHA_SATURATE
  color.a = clamp(color.a, 0.0, 1.0);
#endif
#ifdef ENV_CUBE
  color.rgb += sample_cube(cubetx0, reflection).rgb * MatParam.y;
#endif
#ifdef ENV_SPHERE
  float strength = MatParam.y;
#ifdef REFLECTION_MASK
  strength = mix(strength, 0.7, reflection_mask());
#endif
#ifdef SPECULAR_ALPHA
  strength *= sample_2d(tx0, TX0_UV).a;
#endif
  strength *= view_factor;
  color.rgb += reflection_color(position, reflection, strength, ray_width, ray_spread) * strength;
#endif
#ifdef PROJTEX_CLAMP
  if (UseProjTex) color.rgb = max(color.rgb, 0.0);
#endif

#if CAR_PROGRAM == 12
  if ((ray_mask >> 31) != 0u) {
    vec3 eye = normalize(EyePos.xyz - position);
    vec3 way = 2.0 * dot(eye, normal) * normal - eye;
    color.rgb = kGlass * mirror_color(position, way, ray_width, min(max(length(dFdx(way)), length(dFdy(way))), 0.5));
  }
#elif CAR_PROGRAM == 21
  if (ray_distance > 0.0) {
    color.rgb += kGlass * min(MatParam.y, 1.0) * mirror_color(position, reflection, ray_width, ray_spread);
  }
#endif
#ifndef OPAQUE
  if (!alpha_test(color.a)) discard;
#endif
  out_color = color;
}
