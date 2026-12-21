// Shader model 3 HLSL (vs_3_0/ps_3_0) for a Direct3D 9.0c backend: started as
// a copy of src/native/generated_scene_sprites_hlsl.h (the D3D11 set, which it is kept apart
// from) and hand-edited until it compiles as shader model 3. Nothing generates
// this file; check it with tools/check_sm3_shaders.py. Conventions:
// docs/d3d9-shaders.md.
#pragma once

namespace native::d3d9::scene_sprites {

#if defined(_WIN32)
inline constexpr char k_sm3_scene_sprite_ps_0[] = R"hlsl(float4 _21_material_slots[1] : register(c9);

sampler2D tx : register(s0);

static float2 in_uv;
static float4 in_color;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float4 in_color : TEXCOORD0;
    float2 in_uv : TEXCOORD1;
};

struct SPIRV_Cross_Output
{
    float4 out_color : COLOR0;
};

bool AlphaTestPasses(float alpha)
{
    int function = int(fmod(floor(_21_material_slots[0].x), 8.0f));
    float reference = _21_material_slots[0].y;
    if (function == 7)
    {
        return true;
    }
    if (function == 5)
    {
        return alpha != reference;
    }
    bool _51 = alpha < reference;
    bool _57;
    if (_51)
    {
        _57 = (fmod(float(function), 2.0f) >= 1.0f);
    }
    else
    {
        _57 = _51;
    }
    bool _71;
    if (!_57)
    {
        bool _63 = alpha == reference;
        bool _70;
        if (_63)
        {
            _70 = (fmod(floor(float(function) * 0.5f), 2.0f) >= 1.0f);
        }
        else
        {
            _70 = _63;
        }
        _71 = _70;
    }
    else
    {
        _71 = _57;
    }
    bool _85;
    if (!_71)
    {
        bool _77 = alpha > reference;
        bool _84;
        if (_77)
        {
            _84 = (function >= 4);
        }
        else
        {
            _84 = _77;
        }
        _85 = _84;
    }
    else
    {
        _85 = _71;
    }
    return _85;
}

void frag_main()
{
    float4 color = tex2D(tx, in_uv) * in_color;
    float param = color.w;
    if (!AlphaTestPasses(param))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_uv = stage_input.in_uv;
    in_color = stage_input.in_color;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_sprite_ps_1[] = R"hlsl(float4 _21_material_slots[1] : register(c9);


static float4 in_color;
static float4 out_color;
static float2 in_uv;

struct SPIRV_Cross_Input
{
    float4 in_color : TEXCOORD0;
    float2 in_uv : TEXCOORD1;
};

struct SPIRV_Cross_Output
{
    float4 out_color : COLOR0;
};

bool AlphaTestPasses(float alpha)
{
    int function = int(fmod(floor(_21_material_slots[0].x), 8.0f));
    float reference = _21_material_slots[0].y;
    if (function == 7)
    {
        return true;
    }
    if (function == 5)
    {
        return alpha != reference;
    }
    bool _51 = alpha < reference;
    bool _57;
    if (_51)
    {
        _57 = (fmod(float(function), 2.0f) >= 1.0f);
    }
    else
    {
        _57 = _51;
    }
    bool _71;
    if (!_57)
    {
        bool _63 = alpha == reference;
        bool _70;
        if (_63)
        {
            _70 = (fmod(floor(float(function) * 0.5f), 2.0f) >= 1.0f);
        }
        else
        {
            _70 = _63;
        }
        _71 = _70;
    }
    else
    {
        _71 = _57;
    }
    bool _85;
    if (!_71)
    {
        bool _77 = alpha > reference;
        bool _84;
        if (_77)
        {
            _84 = (function >= 4);
        }
        else
        {
            _84 = _77;
        }
        _85 = _84;
    }
    else
    {
        _85 = _71;
    }
    return _85;
}

void frag_main()
{
    float4 color = in_color;
    float param = color.w;
    if (!AlphaTestPasses(param))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_color = stage_input.in_color;
    in_uv = stage_input.in_uv;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_sprite_vs_0[] = R"hlsl(// D3D9: the backend's viewport fix (docs/d3d9-shaders.md, "Position fix"): xy
// scales and zw offsets (times w) the clip position.
float4 dx9_position_fix : register(c255);
float4 _16_pass_slots[4] : register(c0);


static float4 gl_Position;
static int3 in_position;
static float4 out_color;
static float4 in_color;
static float2 out_uv;
static float2 in_uv;

struct SPIRV_Cross_Input
{
    int3 in_position : TEXCOORD0;
    float4 in_color : TEXCOORD1;
    float2 in_uv : TEXCOORD2;
};

struct SPIRV_Cross_Output
{
    float4 out_color : TEXCOORD0;
    float2 out_uv : TEXCOORD1;
    float4 gl_Position : POSITION;
};

void vert_main()
{
    float4x4 transform = float4x4(float4(_16_pass_slots[0]), float4(_16_pass_slots[1]), float4(_16_pass_slots[2]), float4(_16_pass_slots[3]));
    float4 clip = mul(float4(asfloat(in_position), 1.0f), transform);
    gl_Position = float4(clip.x, -clip.y, clip.z, clip.w);
    out_color = in_color.zyxw;
    out_uv = in_uv;
    gl_Position.y = -gl_Position.y;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_position = stage_input.in_position;
    in_color = stage_input.in_color;
    in_uv = stage_input.in_uv;
    vert_main();
    gl_Position.xy = gl_Position.xy * dx9_position_fix.xy + dx9_position_fix.zw * gl_Position.w;
    SPIRV_Cross_Output stage_output;
    stage_output.gl_Position = gl_Position;
    stage_output.out_color = out_color;
    stage_output.out_uv = out_uv;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_billboard_vs_0[] = R"hlsl(// D3D9: the backend's viewport fix (docs/d3d9-shaders.md, "Position fix"): xy
// scales and zw offsets (times w) the clip position.
float4 dx9_position_fix : register(c255);
// The light billboards, instanced (billboard.vert): written by hand to
// match it, not through SPIRV-Cross. vs_3_0 has no vertex id: the corner's
// index (0-5) comes from a per-vertex stream (TEXCOORD3, stream 0), the light
// from the per-instance stream (stream 1, SetStreamSourceFreq).
float4 pass_slots[4] : register(c0);

float4 billboard_slots[5] : register(c4);

struct Input
{
    float4 in_position : TEXCOORD0;
    float4 in_color : TEXCOORD1;
    float2 in_size : TEXCOORD2;
    float vertex_id : TEXCOORD3;
};

struct Output
{
    float4 out_color : TEXCOORD0;
    float2 out_uv : TEXCOORD1;
    float4 position : POSITION;
};

Output main(Input input)
{
    Output output;
    int index = int(input.vertex_id);
    int corner = index < 3 ? index : (index == 3 ? 0 : index - 2);
    float right_sign = (corner == 0 || corner == 3) ? 1.0f : -1.0f;
    float up_sign = corner < 2 ? 1.0f : -1.0f;

    float3 position = input.in_position.xyz;
    float3 eye = billboard_slots[3].xyz;
    float3 offset = eye - position;
    float2 to_light = float2(-offset.x, -offset.z);
    float length_squared = dot(to_light, to_light);
    float2 to_light_unit = length_squared == 0.0f ? float2(0.0f, 0.0f)
                                                  : to_light * rsqrt(length_squared);
    float facing = dot(billboard_slots[4].xz, to_light_unit);
    bool sized = input.in_size.x > 0.0f || input.in_size.y > 0.0f;
    bool beyond = billboard_slots[4].y < dot(offset, offset);
    if (!sized || beyond || facing < 0.0f)
    {
        output.out_color = float4(0.0f, 0.0f, 0.0f, 0.0f);
        output.out_uv = float2(0.0f, 0.0f);
        output.position = float4(2.0f, 2.0f, 2.0f, 1.0f);
        return output;
    }

    float size_scale = billboard_slots[3].w;
    float3 right = billboard_slots[0].xyz * (input.in_size.x * size_scale);
    float3 up = billboard_slots[1].xyz * (input.in_size.y * size_scale);
    float3 corner_position = (position + right_sign * right) + up_sign * up +
                             billboard_slots[2].xyz;

    float4x4 transform = float4x4(pass_slots[0], pass_slots[1], pass_slots[2], pass_slots[3]);
    output.position = mul(float4(corner_position, 1.0f), transform);
    output.position.xy = output.position.xy * dx9_position_fix.xy +
                         dx9_position_fix.zw * output.position.w;

    // Each channel's whole part, its low 8 bits (the D3D11 version packed
    // them into one word and unpacked them again).
    output.out_color = fmod(floor(input.in_color), 256.0f) / 255.0f;
    output.out_uv = float2((corner == 0 || corner == 3) ? 1.0f : 0.0f, corner < 2 ? 1.0f : 0.0f);
    return output;
}
)hlsl";

// By kPrograms' vertex_hlsl and pixel_hlsl.
inline constexpr const char* kHlsl[] = {
    k_sm3_scene_sprite_ps_0,
    k_sm3_scene_sprite_ps_1,
    k_sm3_scene_sprite_vs_0,
    k_sm3_scene_billboard_vs_0,  // added by hand
};
#endif

}  // namespace native::d3d9::scene_sprites
