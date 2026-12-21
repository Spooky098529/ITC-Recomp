// Shader model 3 HLSL (vs_3_0/ps_3_0) for a Direct3D 9.0c backend: started as
// a copy of src/native/generated_scene_test_vert_hlsl.h (the D3D11 set, which it is kept apart
// from) and hand-edited until it compiles as shader model 3. Nothing generates
// this file; check it with tools/check_sm3_shaders.py. Conventions:
// docs/d3d9-shaders.md.
#pragma once

namespace native::d3d9 {

inline constexpr char k_sm3_scene_test_vert[] = R"hlsl(// D3D9: the backend's viewport fix (docs/d3d9-shaders.md, "Position fix"): xy
// scales and zw offsets (times w) the clip position.
float4 dx9_position_fix : register(c255);
float4 frame_offset : register(c0);


static float4 gl_Position;
static float4 position;

struct SPIRV_Cross_Input
{
    float4 position : TEXCOORD0;
};

struct SPIRV_Cross_Output
{
    float4 gl_Position : POSITION;
};

void vert_main()
{
    gl_Position = float4(position.xy + frame_offset.xy, 0.0f, 1.0f);
    gl_Position.y = -gl_Position.y;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    position = stage_input.position;
    vert_main();
    gl_Position.xy = gl_Position.xy * dx9_position_fix.xy + dx9_position_fix.zw * gl_Position.w;
    SPIRV_Cross_Output stage_output;
    stage_output.gl_Position = gl_Position;
    return stage_output;
}
)hlsl";

}  // namespace native::d3d9
