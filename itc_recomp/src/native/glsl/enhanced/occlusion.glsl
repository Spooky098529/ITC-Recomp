// What the ambient occlusion's passes share (docs/vulkan-enhanced.md, "Ambient occlusion").

layout(push_constant) uniform Push {
  // A pixel's place from the eye is (x * across + y * up + ahead) * its distance ahead, x and y
  // -1 to 1 (y up); the distance is 1 / (the depth * right.w + up.w).
  vec4 right, up;
  vec4 ahead;       // w: how far things shade each other, in meters
  vec4 size_shift;  // the view's size and this frame's shift, in pixels
  float strength;   // 1: as worked out
  float turn;       // 0 to 1, another each frame with an upscaler
  uint turned;      // far is 0 in the depth and near 1
};

vec3 PlaceAt(ivec2 pixel, float distance_ahead) {
  vec2 at = (vec2(pixel) + 0.5 - size_shift.zw) / size_shift.xy * 2.0 - 1.0;
  return (right.xyz * at.x - up.xyz * at.y + ahead.xyz) * distance_ahead;
}
