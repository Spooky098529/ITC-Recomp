// See sprite.vert. The sprite's texture times its vertex color, with the
// material's alpha test (the billboards' alpha-tested groups).
//
// Defines:
//   VERTEX_COLOR_ONLY  no texture: the vertex color alone (the primitive
//                      drawer's pixel shader 0: the minimap's markers, the
//                      power graph's lines)
//
// Written by hand over draws/sprites/sprites.h's contract; not a port of the
// game's shader.
#version 450

// --- blocks (draws/sprites/sprites.h; set 1, std140 arrays of vec4) ---
// Block 3: the material.
const int kAlphaTest = SPRITES_MATERIAL_ALPHA_TEST;  // x the function (gpu::CompareOp), y the reference
layout(set = 1, binding = 3, std140) uniform SpriteMaterial {
  vec4 material_slots[SPRITES_MATERIAL_SLOTS];
};

#ifndef VERTEX_COLOR_ONLY
// --- the texture (set 3: the view, then its sampler) ---
layout(set = 3, binding = 0) uniform texture2DArray tx;
layout(set = 3, binding = 1) uniform sampler tx_sampler;
#endif

layout(location = 0) in vec4 in_color;
layout(location = 1) in vec2 in_uv;

layout(location = 0) out vec4 out_color;

// Whether alpha passes the material's test (function 7: always; the bits
// 1 less, 2 equal, 4 greater; 5 not equal).
bool AlphaTestPasses(float alpha) {
  uint function = uint(material_slots[kAlphaTest].x) & 7u;
  float reference = material_slots[kAlphaTest].y;
  if (function == 7u) return true;
  if (function == 5u) return alpha != reference;
  return (alpha < reference && (function & 1u) != 0u) ||
         (alpha == reference && (function & 2u) != 0u) ||
         (alpha > reference && (function & 4u) != 0u);
}

void main() {
#ifdef VERTEX_COLOR_ONLY
  vec4 color = in_color;
#else
  vec4 color = texture(sampler2DArray(tx, tx_sampler), vec3(in_uv, 0.0)) * in_color;
#endif
  if (!AlphaTestPasses(color.a)) discard;
  out_color = color;
}
