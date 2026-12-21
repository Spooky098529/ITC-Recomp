// Shader model 3 HLSL (vs_3_0/ps_3_0) for a Direct3D 9.0c backend: started as
// a copy of src/native/generated_resolve_ms_frag_hlsl.h (the D3D11 set, which it is kept apart
// from) and hand-edited until it compiles as shader model 3. Nothing generates
// this file; check it with tools/check_sm3_shaders.py. Conventions:
// src/native/d3d9_shaders/README.md.
#pragma once

namespace native::d3d9 {

inline constexpr char k_sm3_resolve_ms_frag[] = R"hlsl(cbuffer Constants
{
    int2 constants_offset : packoffset(c0);
    int constants_samples : packoffset(c0.z);
    float constants_scale : packoffset(c0.w);
    int constants_swap_red_blue : packoffset(c1);
    int constants_clamp_unit : packoffset(c1.y);
};

Texture2DMS<float4> source : register(t0);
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
    int2 position = int2(gl_FragCoord.xy) + constants_offset;
    float4 sum = 0.0f.xxxx;
    for (int i = 0; i < constants_samples; i++)
    {
        sum += source.Load(position, i);
    }
    color = (sum / float(constants_samples).xxxx) * constants_scale;
    if (constants_swap_red_blue != 0)
    {
        color = color.zyxw;
    }
    if (constants_clamp_unit != 0)
    {
        color = clamp(color, 0.0f.xxxx, 1.0f.xxxx);
    }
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
