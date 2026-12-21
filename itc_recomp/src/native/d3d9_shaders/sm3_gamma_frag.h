// Shader model 3 HLSL (vs_3_0/ps_3_0) for a Direct3D 9.0c backend: started as
// a copy of src/native/generated_gamma_comp_hlsl.h (the D3D11 set, which it is kept apart
// from) and hand-edited until it compiles as shader model 3. Nothing generates
// this file; check it with tools/check_sm3_shaders.py. Conventions:
// docs/d3d9-shaders.md.
#pragma once

namespace native::d3d9 {

inline constexpr char k_sm3_gamma_frag[] = R"hlsl(// The Xbox gamma curve over the finished frame. D3D11 runs it as a compute
// shader in place; SM3 has none, so this is a full-screen pass from the frame
// into another target. The table is a 256x1 R32F texture of the ramp's
// values (0-1023), point-sampled.
//   c0: the frame's size in pixels (xy)
float4 constants_extent : register(c0);

sampler2D frame : register(s0);
sampler2D table : register(s1);

float Entry(float index)
{
    return tex2Dlod(table, float4((index + 0.5f) / 256.0f, 0.5f, 0.0f, 0.0f)).x;
}

float Channel(float value)
{
    float position = saturate(value) * 255.0f;
    float low = floor(position);
    float high = min(low + 1.0f, 255.0f);
    return lerp(Entry(low), Entry(high), position - low) / 1023.0f;
}

float4 main(float2 vpos : VPOS) : COLOR0
{
    float4 color = tex2Dlod(frame, float4((vpos + 0.5f) / constants_extent.xy, 0.0f, 0.0f));
    return float4(Channel(color.x), Channel(color.y), Channel(color.z), color.w);
}
)hlsl";

}  // namespace native::d3d9
