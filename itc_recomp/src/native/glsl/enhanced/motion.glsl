// How far a pixel of the 3D view moved since the last frame, for the upscaler
// (docs/vulkan-enhanced.md): from the view's depth and both cameras, as glsl/rt/motion.comp
// has it. What a moving part adds is passed in (part_motion.frag), where rays find it there.

#ifdef MULTISAMPLED
layout(set = 0, binding = 0) uniform sampler2DMS view_depth;  // (the motion blur's, with MSAA)
#else
layout(set = 0, binding = 0) uniform sampler2D view_depth;
#endif

// UpscaleScene's, the cameras without their shifts.
layout(set = 0, binding = 3, std140) uniform Numbers {
  mat4 to_last;        // this frame's clip space to the last one's
  mat4 last_from_world;
  mat4 to_world;
  vec4 eye;            // w: 1 where what's behind everything is a still picture
  vec4 last_eye;       // w: whether there was a last frame
  vec4 size_shift;     // the view's size and this frame's shift, in pixels
  vec4 turned;         // x: whether far is 0 in the depth and near 1
};

float DepthAt(ivec2 pixel) { return texelFetch(view_depth, pixel, 0).r; }

bool Behind(float depth) { return turned.x > 0.0 ? depth <= 0.0 : depth >= 1.0; }

// (The game's clip space has y up.)
vec4 ClipAt(ivec2 pixel, float depth) {
  vec2 at = (vec2(pixel) + 0.5 - size_shift.zw) / size_shift.xy * 2.0 - 1.0;
  return vec4(at.x, -at.y, depth, 1.0);
}

// Then minus now, in pixels. `change`: how far what's seen itself moved in the world, then minus
// now, added to the camera's move so that what's still gets none of the world's rounding.
vec2 Moved(ivec2 pixel, float depth, vec3 change) {
  if (last_eye.w <= 0.0) return vec2(0.0);
  vec4 clip_now = ClipAt(pixel, depth);
  float w = (to_world * clip_now).w;
  vec4 clip = to_last * clip_now + w * (last_from_world * vec4(change, 0.0));
  if (clip.w <= 0.0) return 2.0 * size_shift.xy;  // behind the camera then: nothing of it to keep
  vec2 here = vec2(pixel) + 0.5 - size_shift.zw;
  return vec2(clip.x / clip.w * 0.5 + 0.5, 0.5 - clip.y / clip.w * 0.5) * size_shift.xy - here;
}
