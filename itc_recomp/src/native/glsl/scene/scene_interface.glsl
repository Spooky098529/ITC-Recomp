// What every scene version of a game shader shares (docs/shader-rework.md,
// step 3; compile_scene.py): our named uniform blocks in place of the 360's
// constant array, and the helpers the hand-written shaders call
// (materials/common.glsl and the files it serves), over plain textures.
//
// The header compile_scene.py writes in front defines XE_VERTEX or XE_PIXEL,
// the blocks' sizes (SCENE_*_SLOTS, from draws/course.h), then includes this,
// then maps each of the shader's D3D names to a slot of these blocks.

// --- blocks (draws/course.h: set 1, the same bindings in both stages) ------------
// Block 0: the pass (its camera, its flags).
layout(set = 1, binding = 0, std140) uniform ScenePass { vec4 scene_pass[SCENE_PASS_SLOTS]; };
// Block 2: the lights and the projections.
layout(set = 1, binding = 2, std140) uniform SceneLights { vec4 scene_lights[SCENE_LIGHTS_SLOTS]; };
// Block 3: the material.
layout(set = 1, binding = 3, std140) uniform SceneMaterial {
  vec4 scene_material[SCENE_MATERIAL_SLOTS];
};

// The course's world matrix (matWorldVS): the identity.
const vec4 kSceneIdentity[4] = vec4[](vec4(1.0, 0.0, 0.0, 0.0), vec4(0.0, 1.0, 0.0, 0.0),
                                      vec4(0.0, 0.0, 1.0, 0.0), vec4(0.0, 0.0, 0.0, 1.0));

// The light loops' ranges (common.glsl's light_range): none. The loop
// counts are each game shader's own literals, not the pass's; the course's
// shaders don't loop over lights (lit.frag's code reads them only to
// compile). A program that loops would take its counts as constants.
uint xe_loop_count(uint n) { return 0u; }
int xe_loop_start(uint n) { return 0; }
int xe_loop_step(uint n) { return 1; }

// The cube instruction, from the operand's x, z and w (written as the HLSL
// compiler does, src.zzxy): the face's t and s coordinates (from -major to
// +major), twice the major axis, and the face. As xe_interface.glsl's.
vec4 xe_cube(vec4 src) {
  vec3 d = vec3(src.z, src.w, src.x);  // x, y, z of the direction
  vec3 m = abs(d);
  precise vec4 r;
  if (m.z >= m.x && m.z >= m.y) {
    r = vec4(-d.y, d.z < 0.0 ? -d.x : d.x, 2.0 * d.z, d.z < 0.0 ? 5.0 : 4.0);
  } else if (m.y >= m.x) {
    r = vec4(d.y < 0.0 ? -d.z : d.z, d.x, 2.0 * d.y, d.y < 0.0 ? 3.0 : 2.0);
  } else {
    r = vec4(-d.y, d.x < 0.0 ? d.z : -d.z, 2.0 * d.x, d.x < 0.0 ? 1.0 : 0.0);
  }
  return r;
}

// --- textures ------------------------------------------------------------------
// A texture is a view (2D textures a 2D array: a layer class's array, or a
// game texture's layer 0; cube maps a cube) and a sampler, named by the
// game's sampler stage only to pick the layer: stages 0 and 1 are read at
// the vertex's layers (interpolator XE_LAYERS_REG, x stage 0's, y stage
// 1's), every other at layer 0. The game's textures are read as they are;
// the projection passes' images (stages 8-11: plshd00, prjtx0, prjtx1,
// plmask00) take the replay's reader scale when the lights block carries
// them (xe_texture_result in xe_interface.glsl: above 0 times it and
// clamped to 0-1, below 0 times its negation, 0 as they are).
vec4 scene_texture_result(vec4 texel, uint stage) {
#ifdef SCENE_LIGHTS_READER_SCALES
  if (stage >= 8u && stage <= 11u) {
    float reader_scale = scene_lights[SCENE_LIGHTS_READER_SCALES][stage - 8u];
    if (reader_scale > 0.0) {
      texel = clamp(texel * reader_scale, 0.0, 1.0);
    } else if (reader_scale < 0.0) {
      texel = texel * -reader_scale;
    }
  }
#endif
  return texel;
}
#if defined(XE_PIXEL) && defined(XE_LAYERS_REG)
layout(location = XE_LAYERS_REG) in vec4 xe_layers;
float xe_layer(uint stage) {
  return stage == 0u ? xe_layers.x : (stage == 1u ? xe_layers.y : 0.0);
}
#else
float xe_layer(uint stage) { return 0.0; }
#endif

// As xe_interface.glsl's: offset is the instruction's texel offset plus the
// rounding offset (1.5/1024 of a texel), bias the LOD bias, the level from
// the coarse screen-space gradients.
vec4 xe_tfetch2d(texture2DArray view, sampler s, uint stage, vec2 uv, vec2 offset, float bias,
                 bool computed_lod) {
  precise vec2 c = uv + offset / vec2(textureSize(sampler2DArray(view, s), 0).xy);
#ifdef XE_PIXEL
  if (computed_lod) {
    precise float gradient_scale = exp2(bias);
    precise vec2 dx = dFdxCoarse(c) * gradient_scale, dy = dFdyCoarse(c) * gradient_scale;
    return scene_texture_result(
        textureGrad(sampler2DArray(view, s), vec3(c, xe_layer(stage)), dx, dy), stage);
  }
#endif
  return scene_texture_result(textureLod(sampler2DArray(view, s), vec3(c, xe_layer(stage)), bias),
                              stage);
}
// A cube fetch takes what the cube instruction makes: s and t in 1 to 2,
// and the face (offset: s and t's as for 2D, then the face's).
vec4 xe_tfetchcube(textureCube view, sampler s, uint stage, vec3 stf, vec3 offset, float bias,
                   bool computed_lod) {
  precise vec2 st = stf.xy + offset.xy / vec2(textureSize(samplerCube(view, s), 0));
  st = st * 2.0 + -3.0;
  precise float face_value = stf.z + offset.z;
  uint face = uint(clamp(face_value, 0.0, 5.0));
  bool negative = (face & 1u) != 0u;
  float face_sign = negative ? -1.0 : 1.0;
  vec3 direction;
  if ((face >> 1u) == 0u) {
    direction = vec3(face_sign, -st.y, negative ? st.x : -st.x);
  } else if ((face >> 1u) == 1u) {
    direction = vec3(st.x, face_sign, negative ? -st.y : st.y);
  } else {
    direction = vec3(negative ? -st.x : st.x, -st.y, face_sign);
  }
#ifdef XE_PIXEL
  if (computed_lod) {
    precise float gradient_scale = exp2(bias);
    precise vec3 dx = dFdxCoarse(direction) * gradient_scale;
    precise vec3 dy = dFdyCoarse(direction) * gradient_scale;
    return textureGrad(samplerCube(view, s), direction, dx, dy);
  }
#endif
  return textureLod(samplerCube(view, s), direction, bias);
}

#ifdef XE_PIXEL
// --- the pixel's output --------------------------------------------------------
// The alpha test, on the color's alpha: when the material block carries it
// (x the compare function as the 360's, 7 always; y the reference), else
// always passing.
bool xe_alpha_test_passes(float alpha) {
#ifdef SCENE_MATERIAL_ALPHA_TEST
  uint function = uint(scene_material[SCENE_MATERIAL_ALPHA_TEST].x) & 7u;
  float reference = scene_material[SCENE_MATERIAL_ALPHA_TEST].y;
  if (function == 7u) return true;
  if (function == 5u) return !(alpha == reference);
  return (alpha < reference && (function & 1u) != 0u) ||
         (alpha == reference && (function & 2u) != 0u) ||
         (alpha > reference && (function & 4u) != 0u);
#else
  return true;
#endif
}
// A color as the shader wrote it, to the target: times the target's
// exponent bias (as a factor) when the pass block carries it, else as it is.
vec4 xe_color_output(vec4 color, int target) {
#ifdef SCENE_PASS_COLOR_SCALE
  precise vec4 c = color * scene_pass[SCENE_PASS_COLOR_SCALE].x;
  return c;
#else
  return color;
#endif
}
#endif
