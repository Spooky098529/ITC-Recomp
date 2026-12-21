// Shader model 3 HLSL (vs_3_0/ps_3_0) for a Direct3D 9.0c backend: started as
// a copy of src/native/generated_swizzle_frag_hlsl.h (the D3D11 set, which it is kept apart
// from) and hand-edited until it compiles as shader model 3. Nothing generates
// this file; check it with tools/check_sm3_shaders.py. Conventions:
// src/native/d3d9_shaders/README.md.
#pragma once

namespace native::d3d9 {

inline constexpr char k_sm3_swizzle_frag[] = R"hlsl(cbuffer Constants
{
    int4 constants_select : packoffset(c0);
    int constants_level : packoffset(c1);
    int constants_layer : packoffset(c1.y);
};

Texture2DArray<float4> source : register(t0);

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

float Component(float4 texel, int select)
{
    float _21;
    if (select < 4)
    {
        _21 = texel[select];
    }
    else
    {
        _21 = float(select == 5);
    }
    return _21;
}

void frag_main()
{
    float4 texel = source.Load(int4(int3(int2(gl_FragCoord.xy), constants_layer), constants_level));
    float4 param = texel;
    int param_1 = constants_select.x;
    float4 param_2 = texel;
    int param_3 = constants_select.y;
    float4 param_4 = texel;
    int param_5 = constants_select.z;
    float4 param_6 = texel;
    int param_7 = constants_select.w;
    color = float4(Component(param, param_1), Component(param_2, param_3), Component(param_4, param_5), Component(param_6, param_7));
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
