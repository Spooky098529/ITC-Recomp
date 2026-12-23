#version 460
#extension GL_GOOGLE_include_directive : require
// The cars' lit materials with the street lamps (docs/vulkan-enhanced.md, "Lamp light"): a copy of
// glsl/scene/cars/lit.frag for the main view in races. What differs: the lamps near light the car
// and shine in its paint, and the light from all around is the course's, in place of the game's
// fixed light from one side. A fix there has to be made here too.
//
// CAR_PROGRAM: the pixel shader's number (draws/cars/car.h's variant), 3 to 33, its features as
// glsl/scene/systems/cars.py gives them. Compiled by hand into native/generated_enhanced_lamp_light.h.

#include "lamp_light.glsl"
#include "car_mirror.glsl"

layout(constant_id = 0) const uint kWhat = 0u;  // bit 31: no alpha test
const bool kNoTest = (kWhat & 0x80000000u) != 0u;
const bool kOwnLight = (kWhat & 0x40000000u) != 0u;  // the game's own light: only the reflections differ
#ifdef CAR_CUBE
// The VR renderer's (native/generated_vr_car_cube.h, the programs with ENV_SPHERE): spheretx0 is what's
// all around, six faces in one picture (vr/vr.h's AroundMatrix), and each eye has its own place.
const bool kBothEyes = (kWhat & 0x20000000u) != 0u;  // the picture's halves are the eyes'
#endif
const float kCarsShare = 2.0;  // the lamps' light on a car for the course's, by eye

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

Light gather_light(vec3 position, vec3 normal, vec3 reflection, float shadow, float view_factor) {
  Light light = Light(vec3(0.0), vec3(0.0));
#ifdef SPECULAR
  vec3 material_specular = specular_color() * view_factor;
#endif
#ifdef HAS_DLightDir
  for (int i = 0; kOwnLight && i < DIRECTIONAL_COUNT; i++) {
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
    if (!kOwnLight && i >= 2 && more.z != 0.0) break;  // (the other cars' headlights: gather_headlights has them)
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

// The street lamps near.
const float kLampHighlight = 2.5;  // the game's own ratio (its unused lamp colors)
Light gather_lamps(vec3 position, vec3 normal, vec3 reflection, float view_factor) {
  Light light = Light(vec3(0.0), vec3(0.0));
#ifdef SPECULAR
  vec3 material_specular = specular_color() * view_factor * kLampHighlight;
#endif
  uvec2 near = lamps_near(position);
  for (uint n = near.x; n < near.y; n++) {
    Lamp lamp = lamps[list[n]];
    vec3 to_lamp = lamp.place.xyz - position;
    float distance2 = max(dot(to_lamp, to_lamp), 1e-4);
    float reach2 = lamp.place.w > 0.0 ? kTunnelReach2 : kReach2;
    if (distance2 >= reach2) continue;
    vec3 direction = to_lamp * inversesqrt(distance2);
    vec3 color = lamp.color.rgb * kCarsShare * lamp_strength(to_lamp, distance2, reach2);
    if (max(color.r, color.g) < 0.002) continue;
    float facing = light_facing(dot(normal, direction));
    color *= reaches(lamp, to_lamp, dot(normal, direction) < 0.0 ? -normal : normal);
    light.diffuse += color * MatAmbientDiffuse.w * facing;
#ifdef SPECULAR
    light.specular += color * material_specular *
                      specular_power(highlight_cosine(reflection, direction), MatParam.x) *
                      smoothstep(0.0, 0.1, facing);
#endif
  }
  return light;
}

// The other cars' headlights. (A car's own are behind their glass: nothing of it is lit so near.)
Light gather_headlights(vec3 position, vec3 normal, vec3 reflection, float view_factor) {
  Light light = Light(vec3(0.0), vec3(0.0));
#ifdef SPECULAR
  vec3 material_specular = specular_color() * view_factor;
#endif
  for (int i = 0; i < int(more.y); i++) {
    Headlight h = heads[i];
    vec3 from = position - h.place.xyz;
    float strength = head_strength(h, from) * smoothstep(0.6, 1.2, dot(from, h.ahead.xyz));
    if (strength < 0.0005) continue;
    vec3 direction = -normalize(from);
    float facing = light_facing(dot(normal, direction));
    if (facing <= 0.0) continue;
    strength *= head_reaches(h, from, dot(normal, direction) < 0.0 ? -normal : normal, 4);
    light.diffuse += h.color.rgb * strength * MatAmbientDiffuse.w * facing;
#ifdef SPECULAR
    light.specular += h.color.rgb * strength * material_specular *
                      specular_power(highlight_cosine(reflection, direction), MatParam.x) *
                      smoothstep(0.0, 0.1, facing);
#endif
  }
  return light;
}

vec3 around_color(vec3 position, vec3 normal) {
  if (dot(normal, normal) < 1e-4) return vec3(0.0);
  normal = normalize(normal);
#ifdef TWO_SIDED
  if (dot(normal, EyePos.xyz - position) < 0.0) normal = -normal;
#endif
  return fill_light(normal);
}

#ifdef CAR_CUBE
vec3 seen_from() {
  if (!kBothEyes) return EyePos.xyz;
  return mirror_cars[gl_FragCoord.x < mirror_cars[0].w ? 0 : 1].xyz;
}
vec3 sphere_reflection(vec3 way) {
  vec3 size = abs(way);
  int axis = size.x >= size.y && size.x >= size.z ? 0 : size.y >= size.z ? 1 : 2;
  float side = way[axis] < 0.0 ? -1.0 : 1.0;
  vec2 at = vec2(side * way[(axis + 1) % 3], -way[(axis + 2) % 3]) / (max(size[axis], 1e-6) * 1.02);
  int face = 2 * axis + (side < 0.0 ? 1 : 0);
  return textureLod(sampler2DArray(spheretx0_VIEW, spheretx0_SAMPLER),
                    vec3((vec2(face % 3, face / 3) + 0.5 + 0.5 * at) / vec2(3.0, 2.0), 0.0), 0.0).rgb;
}
#elif defined(ENV_SPHERE)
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
#ifdef CAR_CUBE
  vec3 to_eye = normalize(seen_from() - position);
#else
  vec3 to_eye = normalize(EyePos.xyz - position);
#endif
  reflection = 2.0 * dot(to_eye, normal) * normal - to_eye;
#ifdef SPECULAR
  view_factor = fresnel(normal, to_eye);
#endif
#endif
  float shadow = 1.0;
#ifdef SHADOW
  if (kOwnLight && UseProjTex) shadow = shadow_taps(v_shadow);
#endif
  Light light = gather_light(position, normal, reflection, shadow, view_factor);
  if (!kOwnLight) {
  Light from_lamps = gather_lamps(position, normal, reflection, view_factor);
  light.diffuse += from_lamps.diffuse;
  light.specular += from_lamps.specular;
  Light from_headlights = gather_headlights(position, normal, reflection, view_factor);
  light.diffuse += from_headlights.diffuse;
  light.specular += from_headlights.specular;
  }

  vec4 surface = surface_color();

  vec3 lighting = (kOwnLight ? AmbientColor.rgb : around_color(position, normal)) + MatAmbientDiffuse.rgb + light.diffuse;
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
  vec3 mirrored = sphere_reflection(reflection);
#ifndef CAR_CUBE
  if (mirror_eye.w > 0.0) {
    vec4 seen = strength * view_factor > 1.0 / 255.0 ? mirror_color(position, normalize(reflection)) : vec4(0.0);
    mirrored = mix(mirrored, seen.rgb, seen.a);
    if (mirror_eye.w > 1.0) mirrored = seen.rgb * seen.a, color.rgb = vec3(0.0), strength = view_factor = 1.0;
  }
#else
  // As much as is wanted (mirror_cars[1].w), and as clear coat does: little seen straight on, more
  // along the surface. (FRESNEL's have that; the game's picture was too dark for the others to need it.)
  strength *= mirror_cars[1].w;
#ifndef FRESNEL
  float along = 1.0 - clamp(abs(dot(normalize(normal), to_eye)), 0.0, 1.0);
  strength *= 0.2 + 0.8 * along * along * along * along * along;
#endif
#endif
  color.rgb += mirrored * strength * view_factor;
#endif
#ifdef PROJTEX_CLAMP
  if (UseProjTex) color.rgb = max(color.rgb, 0.0);
#endif

  if (!kNoTest && !alpha_test(color.a)) discard;
  out_color = color;
}
