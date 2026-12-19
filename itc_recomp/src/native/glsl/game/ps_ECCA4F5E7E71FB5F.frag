#version 450
// Pixel shader ECCA4F5E7E71FB5F, first found in 00000010.xpu
// Written by tools/shader_port from the game's microcode; docs/archived_docs/shaders.md explains it.
#extension GL_GOOGLE_include_directive : require
#define XE_PIXEL
#define XE_FLOAT_CONSTANTS 1
#include "xe_interface.glsl"

const vec4 lit255 = vec4(0.25, 0.5, 0.0, 0.0);

// The interpolators the vertex shader writes (a bit each), and the register
// the generated parameter goes in (-1: none).
layout(constant_id = 0) const uint XE_INTERPOLATOR_MASK = 0xFFFFu;
layout(constant_id = 1) const int XE_PARAM_GEN_REGISTER = -1;
layout(location = 0) in vec4 xe_in_interpolator_0;
layout(location = 1) in vec4 xe_in_interpolator_1;
layout(location = 2) in vec4 xe_in_interpolator_2;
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
  precise vec4 r2 = xe_input(2, xe_in_interpolator_2);
  bool p = false;
  do {
    r2.x = 1.0 / r1.w;
    { precise vec2 v = xe_mul(r2.xx, r1.xy); precise float s = 1.0 / r0.w; r1.xy = v; r1.z = s; }
    r0.xy = xe_mul(r1.zz, r0.yx) + -r1.yx;
    { precise vec2 e = xe_mul(r0.yx, lit255.xx) + lit255.yy; xe_color0.xy = e; }
    xe_color0.z = 0.0;
    xe_color0.w = 1.0;
    break;  // the end
  } while (false);
}

void main() {
  xe_shader();
  if (!xe_alpha_test_passes(xe_color0.a)) discard;
  xe_out_color_0 = xe_color_output(xe_color0, 0);
}
