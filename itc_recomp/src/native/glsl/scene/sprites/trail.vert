// The light trails (draws/sprites/sprites.h's kProgramTrail): as sprite.vert,
// but the vertex's color word is two 16-bit values, the gray and the alpha,
// so the faint particles of a trail emitted every frame under delta time
// keep their alpha (a byte rounds most of them to 0 or 1: they flickered).
// Added by hand (generated_scene_sprites.h's k_scene_trail_vs_0, its HLSL
// written to match); compile_scene.py doesn't list it.
#version 450

// --- blocks (draws/sprites/sprites.h; set 1, std140 arrays of vec4) ---
// Block 0: the transform.
const int kTransform = SPRITES_PASS_TRANSFORM;  // 4 slots, the game's rows
layout(set = 1, binding = 0, std140) uniform SpritePass {
  vec4 pass_slots[SPRITES_PASS_SLOTS];
};

// --- the vertex (draws/sprites/sprites.h's locations) ---
layout(location = 0) in uvec3 in_position;  // three floats' bits (no 3-float format)
layout(location = 1) in vec2 in_color;  // R16G16Unorm: the gray, the alpha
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
  out_color = vec4(in_color.xxx, in_color.y);
  out_uv = in_uv;
}
