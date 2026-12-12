// The game's unlit material: the vertex color, times a color texture if
// there is one.
//
// variants.txt picks the features for each of the game's shaders:
//   COLOR_REG, UV0_REG  the interpolators: the vertex color and the
//                       texture coordinates
//   TX0_UV              color texture tx0 and its coordinates
//   ROUND_DEPTH         a debugging aid (--debug_round_depth): the depth
//                       rounded to the 360's 24-bit depth formats
#include "common.glsl"

// The shader's family for the renderer (passes.cpp, ShaderFamily: 1 the
// models' lit material, 2 their unlit one, 3 the course's), read from the
// SPIR-V; nothing reads it here.
layout(constant_id = 901) const int SBX_FAMILY = 2;

layout(location = COLOR_REG) in vec4 v_color;
#ifdef UV0_REG
layout(location = UV0_REG) in vec4 uv0;
#endif

layout(location = 0) out vec4 out_color;

#ifdef ROUND_DEPTH
// A debugging aid (--debug_round_depth, shader_ports.cpp): 0 the depth as
// drawn, 1 rounded to unorm24 (D24S8), 2 to float24 (D24FS8: 4-bit
// exponent biased by 15, 20-bit mantissa, rounded to nearest even). Our
// depth buffer is 32-bit float; this asks whether the 360's coarser depth
// made near ties that its GEQUAL test then gave to the later draw.
layout(constant_id = 12) const int ROUND_DEPTH_MODE = 0;

float RoundedDepth(float z) {
  z = clamp(z, 0.0, 1.0);
  if (ROUND_DEPTH_MODE == 1) {
    return roundEven(z * 16777215.0) / 16777215.0;
  }
  if (ROUND_DEPTH_MODE == 2) {
    if (z < exp2(-14.0)) {
      return roundEven(z * exp2(34.0)) * exp2(-34.0);  // float24's denormals
    }
    uint bits = floatBitsToUint(z);
    bits = (bits + 3u + ((bits >> 3) & 1u)) & ~7u;  // 23 mantissa bits to 20
    return uintBitsToFloat(bits);
  }
  return z;
}
#endif

void main() {
#ifdef ROUND_DEPTH
  gl_FragDepth = RoundedDepth(gl_FragCoord.z);
#endif
  vec4 color = v_color;
#ifdef TX0_UV
  vec4 texel = sample_2d(tx0, TX0_UV.xy);
  color.rgb *= texel.rgb;
  color.a *= texel.a * ModTexAlpha.x;
#endif
  color.a = clamp(color.a, 0.0, 1.0);

  if (!xe_alpha_test_passes(color.a)) discard;
  out_color = xe_color_output(color, 0);
}
