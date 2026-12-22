// What the vertex shaders of src/native/dx9_ff_shaders/ share (tools/ff_shaders.py
// puts this in front of each). The rules are in docs/dx9-ff-backend.md:
// vs_1_1 and ps_1_1, a draw's constant blocks as arrays named
// b<block>_<first slot>, within c0-c91; c92-c95 are the backend's own.

// The backend's viewport and half pixel (ApplyViewportAndScissor).
float4 position_fix : register(c95);

float4 fixed_position(float4 clip) {
  clip.xy = clip.xy * position_fix.xy + position_fix.zw * clip.w;
  return clip;
}

float4x4 rows(float4 a, float4 b, float4 c, float4 d) { return float4x4(a, b, c, d); }

// The light of spot lights 1-3 on a point (0, the player's headlights, is the
// course's beam: course.hlsl); the cars take all four, from `first` 0.
// A light is full inside its cone's cosine x and fades by (cosine - y) z
// outside; it falls off by 1 / (a d^2 + b d + c).
float3 spot_lights(float3 world, float3 normal, float4 position[4], float4 falloff[4],
                   float4 direction[4], float4 cone[4], float4 color[4],
                   uniform int first) {
  float3 sum = 0;
  for (int i = first; i < 4; i++) {
    float3 to_light = position[i].xyz - world;
    float distance2 = dot(to_light, to_light);
    float inverse = rsqrt(distance2);
    float3 toward = to_light * inverse;
    // (distance2, distance, 1): distance = distance2 / distance.
    float reach = 1 / dot(float3(distance2, distance2 * inverse, 1), falloff[i].xyz);
    float spot = saturate((dot(toward, direction[i].xyz) - cone[i].y) * cone[i].z);
    sum += color[i].rgb * (max(dot(normal, toward), 0) * spot * reach);
  }
  return sum;
}
