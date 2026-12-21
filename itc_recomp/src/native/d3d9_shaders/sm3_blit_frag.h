// Shader model 3 HLSL (vs_3_0/ps_3_0) for a Direct3D 9.0c backend: started as
// a copy of src/native/generated_blit_frag_hlsl.h (the D3D11 set, which it is kept apart
// from) and hand-edited until it compiles as shader model 3. Nothing generates
// this file; check it with tools/check_sm3_shaders.py. Conventions:
// src/native/d3d9_shaders/README.md.
#pragma once

namespace native::d3d9 {

inline constexpr char k_sm3_blit_frag[] = R"hlsl(cbuffer Constants
{
    float4 constants_dest : packoffset(c0);
    float4 constants_source : packoffset(c1);
};

Texture2D<float4> source : register(t0);
SamplerState _source_sampler : register(s0);

static float4 gl_FragCoord;
static float4 color;

struct SPIRV_Cross_Input
{
    float4 gl_FragCoord : SV_Position;
};

struct SPIRV_Cross_Output
{
    float4 color : SV_Target0;
};

void frag_main()
{
    float2 at = (gl_FragCoord.xy - constants_dest.xy) / constants_dest.zw;
    color = source.SampleLevel(_source_sampler, constants_source.xy + (at * constants_source.zw), 0.0f);
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    gl_FragCoord = stage_input.gl_FragCoord;
    gl_FragCoord.w = 1.0 / gl_FragCoord.w;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.color = color;
    return stage_output;
}
)hlsl";

}  // namespace native::d3d9
