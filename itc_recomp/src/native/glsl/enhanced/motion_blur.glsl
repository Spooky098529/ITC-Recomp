// The per-object motion blur's passes (docs/vulkan-enhanced.md): what they share.
// All compiled by hand into native/generated_enhanced_motion_blur.h.

layout(push_constant) uniform Push {
  ivec2 size;      // the frame's, in pixels
  ivec2 view;      // the 3D view's, the motion's
  vec2 shift;      // how far the view was moved this frame for the upscaler, in its pixels
  float open;      // half the time the shutter is open, in frames
  float most;      // the longest blur to each side, in the frame's pixels
  int tile;        // a tile's side in the view's pixels: no blur is longer
  uint show;       // --motion_blur_debug
};

// A motion of motion.comp's (the view's pixels a frame) as the blur to each side.
vec2 Reach(vec2 moved) {
  vec2 reach = moved * vec2(size) / vec2(view) * open;
  float far = length(reach);
  return far > most ? reach * (most / far) : reach;
}
