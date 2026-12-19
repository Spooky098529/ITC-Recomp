#version 450
// Pixel shader 7436AD1E3A817843, first found in E734B171BD4C407C.xpu
// Written by tools/shader_port from the game's microcode; docs/archived_docs/shaders.md explains it.
#extension GL_GOOGLE_include_directive : require
#define XE_PIXEL
#define XE_FLOAT_CONSTANTS 1
#include "xe_interface.glsl"

#define fogColor xe_fc[0]  // c76
const vec4 lit255 = vec4(1.0, 0.0, 0.0, 0.0);

// The interpolators the vertex shader writes (a bit each), and the register
// the generated parameter goes in (-1: none).
layout(constant_id = 0) const uint XE_INTERPOLATOR_MASK = 0xFFFFu;
layout(constant_id = 1) const int XE_PARAM_GEN_REGISTER = -1;
layout(location = 0) in vec4 xe_in_interpolator_0;
layout(location = 1) in vec4 xe_in_interpolator_1;
layout(location = 0) out vec4 xe_out_color_0;

vec4 xe_color0 = vec4(0.0);
bool xe_killed = false;

vec4 xe_input(int n, vec4 interpolator) {
  if (n == XE_PARAM_GEN_REGISTER) return xe_param_gen();
  return ((XE_INTERPOLATOR_MASK >> uint(n)) & 1u) != 0u ? interpolator : vec4(0.0);
}

void xe_shader() {
  precise vec4 r0 = xe_input(0, xe_in_interpolator_0);
  precise vec4 r1 = xe_input(1, xe_in_interpolator_1);
  bool p = false;
  do {
    r0.yzw = r1.xyz + -fogColor.xyz;
    r0.x = xe_max(r0.x, fogColor.w);
    { precise float e = clamp(r1.w, 0.0, 1.0); xe_color0.w = e; }
    r1.x = xe_min(r0.x, lit255.x);
    { precise vec3 e = xe_mul(r0.yzw, r1.xxx) + fogColor.xyz; xe_color0.xyz = e; }
    break;  // the end
  } while (false);
}

void main() {
  xe_shader();
  if (!xe_alpha_test_passes(xe_color0.a)) discard;
  xe_out_color_0 = xe_color_output(xe_color0, 0);
}
