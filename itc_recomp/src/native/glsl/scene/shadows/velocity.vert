// The velocity pass (the motion blur's; docs/archived_docs/shader-rework.md, step 5):
// a shape's position placed by its object's world x the pass's
// view-projection, and also by the previous view-projection the motion blur
// keeps (applied to the shape's own position, as the game's shader does),
// both handed to the pixel stage unflipped. Written by hand over
// draws/shadows/contract.h (the 16-byte vertex, the object block, the
// velocity block); not a port of the game's shader.
#version 450

// --- blocks (draws/shadows/contract.h; set 1, std140 arrays of vec4) ---
// Block 1: the object.
const int kObjectWorldViewProjection = SHADOWS_OBJECT_WORLD_VIEW_PROJECTION;  // 4 slots, rows
const int kObjectSlots = SHADOWS_OBJECT_SLOTS;
layout(set = 1, binding = 1, std140) uniform ShadowObject { vec4 object_slots[kObjectSlots]; };
// Block 2: the previous view-projection.
const int kOldViewProjection = SHADOWS_VELOCITY_OLD_VIEW_PROJECTION;  // 4 slots, rows
const int kVelocitySlots = SHADOWS_VELOCITY_SLOTS;
layout(set = 1, binding = 2, std140) uniform Velocity { vec4 velocity_slots[kVelocitySlots]; };

// --- the vertex ---
layout(location = 0) in vec4 in_position;  // w 1

// --- to the pixel stage ---
layout(location = 0) out vec4 out_now;     // the position now, in clip space
layout(location = 1) out vec4 out_before;  // and by the previous view-projection

void main() {
  // The game's matrices are rows applied to a row vector (v * M); built as
  // columns, mat4 * v gives the same.
  mat4 world_view_projection =
      mat4(object_slots[kObjectWorldViewProjection], object_slots[kObjectWorldViewProjection + 1],
           object_slots[kObjectWorldViewProjection + 2],
           object_slots[kObjectWorldViewProjection + 3]);
  mat4 old_view_projection =
      mat4(velocity_slots[kOldViewProjection], velocity_slots[kOldViewProjection + 1],
           velocity_slots[kOldViewProjection + 2], velocity_slots[kOldViewProjection + 3]);
  vec4 position = vec4(in_position.xyz, 1.0);
  vec4 clip = world_view_projection * position;
  out_now = clip;
  out_before = old_view_projection * position;
  // Vulkan's y points down (the HLSL is compiled with the y flip undoing it).
  gl_Position = vec4(clip.x, -clip.y, clip.z, clip.w);
}
