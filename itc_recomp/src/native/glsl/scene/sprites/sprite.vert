// The world-space sprites (docs/archived_docs/shader-rework-step4-sprites.md): the light
// glows' billboards and the race overlays (light trails, smoke, particles,
// sparks, light sprites, the marker above opponents). Their quads are built
// facing the camera on the CPU (game thread), so this only places each
// vertex by the draw's transform (the pass's view-projection times the
// object's matrix) and hands on its color and texture coordinates.
//
// Written by hand over draws/sprites/sprites.h's contract (the 24-byte
// vertex, the blocks' slots); not a port of the game's shader.
#version 450

// --- blocks (draws/sprites/sprites.h; set 1, std140 arrays of vec4) ---
// Block 0: the transform.
const int kTransform = SPRITES_PASS_TRANSFORM;  // 4 slots, the game's rows
layout(set = 1, binding = 0, std140) uniform SpritePass {
  vec4 pass_slots[SPRITES_PASS_SLOTS];
};

// --- the vertex (draws/sprites/sprites.h's locations) ---
layout(location = 0) in uvec3 in_position;  // three floats' bits (no 3-float format)
layout(location = 1) in vec4 in_color;  // a D3DCOLOR's bytes: b, g, r, a
layout(location = 2) in vec2 in_uv;

// --- to the pixel stage ---
layout(location = 0) out vec4 out_color;
layout(location = 1) out vec2 out_uv;

void main() {
  // The game's matrices are rows applied to a row vector (v * M); built as
  // columns, mat4 * v gives the same.
  mat4 transform = mat4(pass_slots[kTransform], pass_slots[kTransform + 1],
                        pass_slots[kTransform + 2], pass_slots[kTransform + 3]);
  vec4 clip = transform * vec4(uintBitsToFloat(in_position), 1.0);
  // Vulkan's y points down (the HLSL is compiled with the y flip undoing it).
  gl_Position = vec4(clip.x, -clip.y, clip.z, clip.w);
  out_color = in_color.zyxw;
  out_uv = in_uv;
}
