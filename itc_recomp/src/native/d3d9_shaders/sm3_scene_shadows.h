// Shader model 3 HLSL (vs_3_0/ps_3_0) for a Direct3D 9.0c backend: started as
// a copy of src/native/generated_scene_shadows_hlsl.h (the D3D11 set, which it is kept apart
// from) and hand-edited until it compiles as shader model 3. Nothing generates
// this file; check it with tools/check_sm3_shaders.py. Conventions:
// docs/d3d9-shaders.md.
#pragma once

namespace native::d3d9::scene_shadows {

#if defined(_WIN32)
inline constexpr char k_sm3_scene_shadows_depth_ps_0[] = R"hlsl(float4 _15_object_slots[5] : register(c0);

float4 _30_material_slots[1] : register(c9);


static float4 out_color;

struct SPIRV_Cross_Output
{
    float4 out_color : COLOR0;
};

void frag_main()
{
    float4 weight = _15_object_slots[4];
    if (!(weight.w >= _30_material_slots[0].x))
    {
        discard;
    }
    out_color = weight;
}

SPIRV_Cross_Output main()
{
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_shadows_depth_vs_0[] = R"hlsl(// D3D9: the backend's viewport fix (docs/d3d9-shaders.md, "Position fix"): xy
// scales and zw offsets (times w) the clip position.
float4 dx9_position_fix : register(c255);
float4 _16_object_slots[5] : register(c0);


static float4 gl_Position;
static float4 in_position;

struct SPIRV_Cross_Input
{
    float4 in_position : TEXCOORD0;
};

struct SPIRV_Cross_Output
{
    float4 gl_Position : POSITION;
};

void vert_main()
{
    float4x4 world_view_projection = float4x4(float4(_16_object_slots[0]), float4(_16_object_slots[1]), float4(_16_object_slots[2]), float4(_16_object_slots[3]));
    float4 clip = mul(float4(in_position.xyz, 1.0f), world_view_projection);
    gl_Position = float4(clip.x, -clip.y, clip.z, clip.w);
    gl_Position.y = -gl_Position.y;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_position = stage_input.in_position;
    vert_main();
    gl_Position.xy = gl_Position.xy * dx9_position_fix.xy + dx9_position_fix.zw * gl_Position.w;
    SPIRV_Cross_Output stage_output;
    stage_output.gl_Position = gl_Position;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_shadows_velocity_ps_0[] = R"hlsl(static float4 in_now;
static float4 in_before;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float4 in_now : TEXCOORD0;
    float4 in_before : TEXCOORD1;
};

struct SPIRV_Cross_Output
{
    float4 out_color : COLOR0;
};

void frag_main()
{
    float2 now = in_now.xy * (1.0f / in_now.w);
    float2 before = in_before.xy * (1.0f / in_before.w);
    out_color = float4(((now - before) * 0.25f) + 0.5f.xx, 0.0f, 1.0f);
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_now = stage_input.in_now;
    in_before = stage_input.in_before;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_shadows_velocity_vs_0[] = R"hlsl(// D3D9: the backend's viewport fix (docs/d3d9-shaders.md, "Position fix"): xy
// scales and zw offsets (times w) the clip position.
float4 dx9_position_fix : register(c255);
float4 _16_object_slots[5] : register(c0);

float4 _59_velocity_slots[4] : register(c5);


static float4 gl_Position;
static float4 in_position;
static float4 out_now;
static float4 out_before;

struct SPIRV_Cross_Input
{
    float4 in_position : TEXCOORD0;
};

struct SPIRV_Cross_Output
{
    float4 out_now : TEXCOORD0;
    float4 out_before : TEXCOORD1;
    float4 gl_Position : POSITION;
};

void vert_main()
{
    float4x4 world_view_projection = float4x4(float4(_16_object_slots[0]), float4(_16_object_slots[1]), float4(_16_object_slots[2]), float4(_16_object_slots[3]));
    float4x4 old_view_projection = float4x4(float4(_59_velocity_slots[0]), float4(_59_velocity_slots[1]), float4(_59_velocity_slots[2]), float4(_59_velocity_slots[3]));
    float4 position = float4(in_position.xyz, 1.0f);
    float4 clip = mul(position, world_view_projection);
    out_now = clip;
    out_before = mul(position, old_view_projection);
    gl_Position = float4(clip.x, -clip.y, clip.z, clip.w);
    gl_Position.y = -gl_Position.y;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_position = stage_input.in_position;
    vert_main();
    gl_Position.xy = gl_Position.xy * dx9_position_fix.xy + dx9_position_fix.zw * gl_Position.w;
    SPIRV_Cross_Output stage_output;
    stage_output.gl_Position = gl_Position;
    stage_output.out_now = out_now;
    stage_output.out_before = out_before;
    return stage_output;
}
)hlsl";

// By kPrograms' vertex_hlsl and pixel_hlsl.
inline constexpr const char* kHlsl[] = {
    k_sm3_scene_shadows_depth_ps_0,
    k_sm3_scene_shadows_depth_vs_0,
    k_sm3_scene_shadows_velocity_ps_0,
    k_sm3_scene_shadows_velocity_vs_0,
};
#endif

}  // namespace native::d3d9::scene_shadows
