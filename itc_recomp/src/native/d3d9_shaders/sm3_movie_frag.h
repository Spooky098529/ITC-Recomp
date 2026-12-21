// Shader model 3 HLSL (vs_3_0/ps_3_0) for a Direct3D 9.0c backend: started as
// a copy of src/native/generated_movie_frag_hlsl.h (the D3D11 set, which it is kept apart
// from) and hand-edited until it compiles as shader model 3. Nothing generates
// this file; check it with tools/check_sm3_shaders.py. Conventions:
// src/native/d3d9_shaders/README.md.
#pragma once

namespace native::d3d9 {

inline constexpr char k_sm3_movie_frag[] = R"hlsl(cbuffer Constants
{
    float2 constants_origin : packoffset(c0);
    float2 constants_size : packoffset(c0.z);
};

Texture2D<float4> y_plane : register(t0);
SamplerState _y_plane_sampler : register(s0);
Texture2D<float4> u_plane : register(t1);
SamplerState _u_plane_sampler : register(s1);
Texture2D<float4> v_plane : register(t2);
SamplerState _v_plane_sampler : register(s2);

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
    float2 uv = (gl_FragCoord.xy - constants_origin) / constants_size;
    float y = 1.16438305377960205078125f * (y_plane.Sample(_y_plane_sampler, uv).x - 0.0625f);
    float u = u_plane.Sample(_u_plane_sampler, uv).x - 0.5f;
    float v = v_plane.Sample(_v_plane_sampler, uv).x - 0.5f;
    color = float4(y + (1.79265201091766357421875f * v), (y - (0.2132380008697509765625f * u)) - (0.533003985881805419921875f * v), y + (2.1124179363250732421875f * u), 1.0f);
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
