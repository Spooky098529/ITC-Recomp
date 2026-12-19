// The HUD's and UI movies' vertices (docs/archived_docs/shader-rework-step4-hud.md):
// positions already in the screen's pixels (the game's 1280x720 frame:
// the screen block's), built on the CPU every frame.
//
// Written by hand over draws/ui/ui.h's contract (the 24-byte vertex); not a
// port of the game's shaders. The game's own put a pixel's center on the
// position minus half a pixel, then left it in pixels (the viewport
// transform off), and the GPU's half pixel moved it back; here the pass's
// viewport (Passes: the game's, without the half pixel, so its edge never
// passes the first column or row when scaled) does the rest, so the
// position is mapped to the screen's -1 to 1 (block 0's z, 0, as both half
// pixels cancel).
//
// Defines:
//   FLAT_Z  the font's: z is 0 (its vertices' z isn't read)
#version 450

// --- blocks (draws/ui/ui.h; set 1, std140 arrays of vec4) ---
// Block 0: the screen: xy 2 / its size in pixels, z the pixels' offset
// (0: draws/ui/ui.cpp).
const int kScreenScaleOffset = 0;
layout(set = 1, binding = 0, std140) uniform UiScreen { vec4 screen_slots[1]; };

layout(location = 0) in vec4 in_position;  // xyz (w: not part of it)
layout(location = 1) in vec4 in_color;     // the D3DCOLOR's bytes: B, G, R, A
layout(location = 2) in vec2 in_uv;

layout(location = 0) out vec4 out_color;
layout(location = 1) out vec2 out_uv;

void main() {
  vec4 screen = screen_slots[kScreenScaleOffset];
  vec2 pixel = in_position.xy - screen.z;
  // y points down in both the screen and Vulkan's clip space (the HLSL is
  // compiled with the y flip undoing it).
  vec2 ndc = pixel * screen.xy - 1.0;
#ifdef FLAT_Z
  float z = 0.0;
#else
  float z = in_position.z;
#endif
  gl_Position = vec4(ndc, z, 1.0);
  out_color = in_color.zyxw;
  out_uv = in_uv;
}
