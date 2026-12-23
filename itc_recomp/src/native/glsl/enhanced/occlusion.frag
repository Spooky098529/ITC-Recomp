#version 460
// occlusion_blur.comp's result: the view's color multiplied by it, or shown alone (--ao_debug).
// Compiled by hand into native/generated_enhanced_occlusion.h.

layout(set = 0, binding = 0) uniform sampler2D open_in;
layout(location = 0) out vec4 color;

void main() { color = vec4(vec3(texelFetch(open_in, ivec2(gl_FragCoord.xy), 0).r), 1.0); }
