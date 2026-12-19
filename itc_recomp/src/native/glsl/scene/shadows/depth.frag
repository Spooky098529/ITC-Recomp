// The shadow passes' depth draws (docs/archived_docs/shader-rework-step4-shadows.md):
// out the object's layer weight (the ground shadows' passes keep one
// channel of it, by the draw's write mask; the depth passes have no color
// target), its alpha against the material's reference ("greater or equal",
// as the passes' state sets the alpha test).
#version 450

// --- blocks (draws/shadows/contract.h; set 1, std140 arrays of vec4) ---
// Block 1: the object.
const int kObjectWeight = SHADOWS_OBJECT_WEIGHT;
const int kObjectSlots = SHADOWS_OBJECT_SLOTS;
layout(set = 1, binding = 1, std140) uniform ShadowObject { vec4 object_slots[kObjectSlots]; };
// Block 3: the material (its alpha test's reference).
const int kMaterialAlphaRef = SHADOWS_MATERIAL_ALPHA_REF;
const int kMaterialSlots = SHADOWS_MATERIAL_SLOTS;
layout(set = 1, binding = 3, std140) uniform ShadowMaterial {
  vec4 material_slots[kMaterialSlots];
};

layout(location = 0) out vec4 out_color;

void main() {
  vec4 weight = object_slots[kObjectWeight];
  if (!(weight.a >= material_slots[kMaterialAlphaRef].x)) {
    discard;
  }
  out_color = weight;
}
