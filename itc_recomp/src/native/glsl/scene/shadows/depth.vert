// The shadow passes' depth draws (docs/archived_docs/shader-rework-step4-shadows.md):
// a shape's position placed by its object's world x the pass's
// view-projection. Written by hand over draws/shadows/contract.h (the
// 16-byte vertex, the object block's slots); not a port of the game's
// shader.
#version 450

// --- blocks (draws/shadows/contract.h; set 1, std140 arrays of vec4) ---
// Block 1: the object.
const int kObjectWorldViewProjection = SHADOWS_OBJECT_WORLD_VIEW_PROJECTION;  // 4 slots, rows
const int kObjectSlots = SHADOWS_OBJECT_SLOTS;
layout(set = 1, binding = 1, std140) uniform ShadowObject { vec4 object_slots[kObjectSlots]; };

// --- the vertex ---
layout(location = 0) in vec4 in_position;  // w 1

void main() {
  // The game's matrices are rows applied to a row vector (v * M); built as
  // columns, mat4 * v gives the same.
  mat4 world_view_projection =
      mat4(object_slots[kObjectWorldViewProjection], object_slots[kObjectWorldViewProjection + 1],
           object_slots[kObjectWorldViewProjection + 2],
           object_slots[kObjectWorldViewProjection + 3]);
  vec4 clip = world_view_projection * vec4(in_position.xyz, 1.0);
  // Vulkan's y points down (the HLSL is compiled with the y flip undoing it).
  gl_Position = vec4(clip.x, -clip.y, clip.z, clip.w);
}
