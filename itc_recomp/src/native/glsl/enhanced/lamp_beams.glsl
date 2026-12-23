// The street lamps' beams (docs/vulkan-enhanced.md): what their two stages share.
// Compiled by hand into native/generated_enhanced_lamp_beams.h, which says how.

struct Lamp {
  vec4 place;  // from the eye, in meters; w: how much of it shows (less far away)
  vec4 color;  // w: its shadow maps (lamp_shadows.glsl)
};
layout(set = 0, binding = 1, std140) uniform Numbers {
  mat4 to_clip;     // from a place from the eye (the game's clip space, y up)
  // As occlusion.glsl's: a pixel's place from the eye is (x * across + y * up + ahead) * its
  // distance ahead, 1 / (the depth * right.w + up.w).
  vec4 right, up, ahead;
  vec4 size_shift;  // the view's size and this frame's shift, in pixels
  vec4 shape;       // a beam's length, and its edge's tangent and cosine and its full part's cosine
  vec4 light;       // x: how strong, y: 0 to 1, another each frame with an upscaler, z: far is 0, w: the headlights' beams
  Lamp lamps[256];
#ifdef HEADLIGHTS
  Headlight heads[16];
#endif
};
