// Shader model 3 HLSL (vs_3_0/ps_3_0) for a Direct3D 9.0c backend: started as
// a copy of src/native/generated_blit_frag_hlsl.h (the D3D11 set, which it is kept apart
// from) and hand-edited until it compiles as shader model 3. Nothing generates
// this file; check it with tools/check_sm3_shaders.py. Conventions:
// docs/d3d9-shaders.md.
#pragma once

namespace native::d3d9 {

inline constexpr char k_sm3_blit_frag[] = R"hlsl(float4 constants_dest : register(c0);
float4 constants_source : register(c1);

sampler2D source : register(s0);

// VPOS is the pixel's corner in D3D9; SV_Position was its center.
float4 main(float2 vpos : VPOS) : COLOR0
{
    float2 at = ((vpos + 0.5f) - constants_dest.xy) / constants_dest.zw;
    return tex2Dlod(source, float4(constants_source.xy + (at * constants_source.zw), 0.0f, 0.0f));
}
)hlsl";

}  // namespace native::d3d9
