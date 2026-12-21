// Shader model 3 HLSL (vs_3_0/ps_3_0) for a Direct3D 9.0c backend: started as
// a copy of src/native/generated_gamma_comp_hlsl.h (the D3D11 set, which it is kept apart
// from) and hand-edited until it compiles as shader model 3. Nothing generates
// this file; check it with tools/check_sm3_shaders.py. Conventions:
// src/native/d3d9_shaders/README.md.
#pragma once

namespace native::d3d9 {

inline constexpr char k_sm3_gamma_comp[] = R"hlsl(ByteAddressBuffer table : register(t1);
cbuffer Constants
{
    int2 constants_extent : packoffset(c0);
};

RWTexture2D<float4> frame : register(u0);

static uint3 gl_GlobalInvocationID;
struct SPIRV_Cross_Input
{
    uint3 gl_GlobalInvocationID : SV_DispatchThreadID;
};

float Channel(float value)
{
    float position = clamp(value, 0.0f, 1.0f) * 255.0f;
    int low = int(position);
    int high = min((low + 1), 255);
    float a = float(table.Load(low * 4 + 0));
    float b = float(table.Load(high * 4 + 0));
    return lerp(a, b, position - float(low)) / 1023.0f;
}

void comp_main()
{
    int2 position = int2(gl_GlobalInvocationID.xy);
    if (any(bool2(position.x >= constants_extent.x, position.y >= constants_extent.y)))
    {
        return;
    }
    float4 color = frame[position];
    float param = color.x;
    float param_1 = color.y;
    float param_2 = color.z;
    frame[position] = float4(Channel(param), Channel(param_1), Channel(param_2), color.w);
}

[numthreads(8, 8, 1)]
void main(SPIRV_Cross_Input stage_input)
{
    gl_GlobalInvocationID = stage_input.gl_GlobalInvocationID;
    comp_main();
}
)hlsl";

}  // namespace native::d3d9
