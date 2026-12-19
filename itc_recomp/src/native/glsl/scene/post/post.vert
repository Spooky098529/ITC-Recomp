// The post effects' and screen rectangles' vertex shader
// (docs/archived_docs/shader-rework.md, step 4; draws/post/post.h): a corner of a
// rectangle in the target's pixels, drawn with the viewport transform off
// (render state 304 at the marker: Passes::DrawSceneList's viewport then
// spans 8192 pixels from the target's corner, moved by the half pixel the
// game's HalfPixelOffset gives), its color and texture coordinates passed
// on.
//
// Written by hand over draws/post/post.h's contract; not a port of the
// game's shaders. Defines:
//   PIXEL_CENTER  the position moved by half a pixel (-0.5 in x and y): the
//                 primitive drawer's vertex shader 1 (the screen rectangles)
#version 450

// --- the vertex (draws/post/post.h's locations) ---
layout(location = 0) in vec4 in_position;  // x, y in pixels; z; w
layout(location = 1) in vec4 in_color;
layout(location = 2) in vec2 in_uv;

// --- to the pixel stage ---
layout(location = 0) out vec4 out_uv;  // xy
layout(location = 1) out vec4 out_color;

// The pixels of the viewport Passes::DrawSceneList sets with the viewport
// transform off, from clip space's -1 to 1.
const float kOffViewportPixels = 8192.0;

void main() {
  vec4 position = in_position;
#ifdef PIXEL_CENTER
  position = vec4(position.xy - 0.5, position.z, 1.0);
#endif
  // Pixels (y down, as Vulkan's clip space) to the viewport's clip space:
  // the viewport starts kOffViewportPixels / 2 left of and above the target.
  gl_Position = vec4(position.xy * (2.0 / kOffViewportPixels), position.zw);
  out_uv = vec4(in_uv, 0.0, 0.0);
  out_color = in_color;
}
