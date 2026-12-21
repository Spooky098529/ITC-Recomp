// Shader model 3 HLSL (vs_3_0/ps_3_0) for a Direct3D 9.0c backend: started as
// a copy of src/native/generated_scene_post_hlsl.h (the D3D11 set, which it is kept apart
// from) and hand-edited until it compiles as shader model 3. Nothing generates
// this file; check it with tools/check_sm3_shaders.py. Conventions:
// src/native/d3d9_shaders/README.md.
#pragma once

namespace native::d3d9::scene_post {

#if defined(_WIN32)
inline constexpr char k_sm3_scene_post_bright_pass_ps_0[] = R"hlsl(cbuffer PostTextureScales : register(b2)
{
    float4 _29_texture_scales[3] : packoffset(c0);
};

cbuffer PostDraw : register(b1)
{
    float4 _136_slots[25] : packoffset(c0);
};

Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s1);

static float4 in_uv;
static float4 in_color;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float4 in_uv : TEXCOORD0;
    float4 in_color : TEXCOORD1;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

uint3 spvTextureSize(Texture2DArray<float4> Tex, uint Level, out uint Param)
{
    uint3 ret;
    Tex.GetDimensions(Level, ret.x, ret.y, ret.z, Param);
    return ret;
}

float4 reader_scaled(float4 texel, int binding)
{
    float scale = _29_texture_scales[binding >> 2][binding & 3];
    if (scale > 0.0f)
    {
        return clamp(texel * scale, 0.0f.xxxx, 1.0f.xxxx);
    }
    if (scale < 0.0f)
    {
        return texel * (-scale);
    }
    return texel;
}

float4 tap0(float2 uv)
{
    uint _79_dummy_parameter;
    float2 size = float2(int3(spvTextureSize(tx0, uint(0), _79_dummy_parameter)).xy);
    float4 param = tx0.Sample(tx0_sampler, float3(uv + (0.00146484375f.xx / size), 0.0f));
    int param_1 = 0;
    return reader_scaled(param, param_1);
}

void frag_main()
{
    float3 color = 0.0f.xxx;
    for (int y = 0; y < 4; y++)
    {
        for (int x = 0; x < 4; x++)
        {
            float2 at = in_uv.xy + (float2(float(x), float(y)) * _136_slots[0].xy);
            float2 param = at;
            color = max(color, tap0(param).xyz * in_color.xyz);
        }
    }
    float brightest = max(max(color.x, color.y), color.z);
    color *= (max(brightest - _136_slots[1].x, 0.0f) * 0.100000001490116119384765625f);
    out_color = float4(color, 1.0f);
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
inline constexpr char k_sm3_scene_post_bright_pass_vs_0[] = R"hlsl(static float4 gl_Position;
static float4 in_position;
static float4 out_uv;
static float2 in_uv;
static float4 out_color;
static float4 in_color;

struct SPIRV_Cross_Input
{
    float4 in_position : TEXCOORD0;
    float4 in_color : TEXCOORD1;
    float2 in_uv : TEXCOORD2;
};

struct SPIRV_Cross_Output
{
    float4 out_uv : TEXCOORD0;
    float4 out_color : TEXCOORD1;
    float4 gl_Position : SV_Position;
};

void vert_main()
{
    float4 position = in_position;
    gl_Position = float4(position.xy * 0.000244140625f, position.zw);
    out_uv = float4(in_uv, 0.0f, 0.0f);
    out_color = in_color;
    gl_Position.y = -gl_Position.y;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_position = stage_input.in_position;
    in_uv = stage_input.in_uv;
    in_color = stage_input.in_color;
    vert_main();
    SPIRV_Cross_Output stage_output;
    stage_output.gl_Position = gl_Position;
    stage_output.out_uv = out_uv;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_post_final_color_ps_0[] = R"hlsl(cbuffer PostTextureScales : register(b2)
{
    float4 _37_texture_scales[3] : packoffset(c0);
};

cbuffer PostDraw : register(b1)
{
    float4 _337_slots[25] : packoffset(c0);
};

Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s1);

static float4 in_uv;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float4 in_uv : TEXCOORD0;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

uint3 spvTextureSize(Texture2DArray<float4> Tex, uint Level, out uint Param)
{
    uint3 ret;
    Tex.GetDimensions(Level, ret.x, ret.y, ret.z, Param);
    return ret;
}

float4 reader_scaled(float4 texel, int binding)
{
    float scale = _37_texture_scales[binding >> 2][binding & 3];
    if (scale > 0.0f)
    {
        return clamp(texel * scale, 0.0f.xxxx, 1.0f.xxxx);
    }
    if (scale < 0.0f)
    {
        return texel * (-scale);
    }
    return texel;
}

float3 rgb_to_hsv(float3 color)
{
    float value = max(max(color.x, color.y), color.z);
    float delta = value - min(min(color.x, color.y), color.z);
    if (delta == 0.0f)
    {
        return float3(0.0f, 0.0f, value);
    }
    float3 below = (((value.xxx - color) / 6.0f.xxx) + (delta * 0.5f).xxx) * (1.0f / delta);
    float hue;
    if (color.x == value)
    {
        hue = below.z - below.y;
    }
    else
    {
        if (color.y == value)
        {
            hue = (0.3333333432674407958984375f + below.x) - below.z;
        }
        else
        {
            hue = (0.666666686534881591796875f + below.y) - below.x;
        }
    }
    if (hue < 0.0f)
    {
        hue += 1.0f;
    }
    if (hue > 1.0f)
    {
        hue -= 1.0f;
    }
    return float3(hue, delta * (1.0f / value), value);
}

float3 hsv_to_rgb(float3 hsv)
{
    float hue = frac(hsv.x);
    float saturation = hsv.y;
    float value = hsv.z;
    if (saturation == 0.0f)
    {
        return value.xxx;
    }
    float h = hue * 6.0f;
    float sector = floor(h);
    float f = h - sector;
    float p = value * (1.0f - saturation);
    float q = value * (1.0f - (saturation * f));
    float t = value * (1.0f - (saturation * (1.0f - f)));
    if (sector == 0.0f)
    {
        return float3(value, t, p);
    }
    if (sector == 1.0f)
    {
        return float3(q, value, p);
    }
    if (sector == 2.0f)
    {
        return float3(p, value, t);
    }
    if (sector == 3.0f)
    {
        return float3(p, q, value);
    }
    if (sector == 4.0f)
    {
        return float3(t, p, value);
    }
    return float3(value, p, q);
}

float times(float a, float b)
{
    float _281;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _281 = 0.0f;
    }
    else
    {
        _281 = a * b;
    }
    return _281;
}

void frag_main()
{
    uint _306_dummy_parameter;
    float2 size = float2(int3(spvTextureSize(tx0, uint(0), _306_dummy_parameter)).xy);
    float4 param = tx0.Sample(tx0_sampler, float3(in_uv.xy + (0.00146484375f.xx / size), 0.0f));
    int param_1 = 0;
    float4 color = clamp(reader_scaled(param, param_1), 0.0f.xxxx, 1.0f.xxxx);
    if (_337_slots[6].y != 0.0f)
    {
        float4 scale = _337_slots[5];
        float3 param_2 = color.xyz;
        float3 hsv = rgb_to_hsv(param_2);
        float3 param_3 = float3(hsv.x + scale.x, hsv.y * scale.y, hsv.z * scale.z);
        float3 _371 = hsv_to_rgb(param_3);
        color.x = _371.x;
        color.y = _371.y;
        color.z = _371.z;
    }
    float4 calibration = _337_slots[4];
    color = clamp(color + calibration.x.xxxx, 0.0f.xxxx, 1.0f.xxxx);
    if (_337_slots[6].x != 0.0f)
    {
        float3 log_color = log2(abs(color.xyz));
        float3 gamma = _337_slots[3].xyz;
        float param_4 = log_color.x;
        float param_5 = gamma.x;
        float param_6 = log_color.y;
        float param_7 = gamma.y;
        float param_8 = log_color.z;
        float param_9 = gamma.z;
        float3 power = float3(times(param_4, param_5), times(param_6, param_7), times(param_8, param_9));
        float3 _431 = clamp(exp2(power), 0.0f.xxx, 1.0f.xxx);
        color.x = _431.x;
        color.y = _431.y;
        color.z = _431.z;
    }
    color = clamp(((color - 0.5f.xxxx) * calibration.y) + 0.5f.xxxx, 0.0f.xxxx, 1.0f.xxxx);
    float luminance = dot(color.xyz, float3(0.2989999949932098388671875f, 0.58700001239776611328125f, 0.114000000059604644775390625f));
    float4 _457 = color;
    float3 _464 = lerp(_457.xyz, luminance.xxx, calibration.z.xxx);
    color.x = _464.x;
    color.y = _464.y;
    color.z = _464.z;
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_uv = stage_input.in_uv;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_post_gaussian_blur_ps_0[] = R"hlsl(static const float _159[3] = { 0.5026199817657470703125f, 0.14420099556446075439453125f, 0.05448900163173675537109375f };

cbuffer PostTextureScales : register(b2)
{
    float4 _30_texture_scales[3] : packoffset(c0);
};

cbuffer PostDraw : register(b1)
{
    float4 _95_slots[25] : packoffset(c0);
};

Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s1);

static float4 in_uv;
static float4 out_color;
static float4 in_color;

struct SPIRV_Cross_Input
{
    float4 in_uv : TEXCOORD0;
    float4 in_color : TEXCOORD1;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

uint3 spvTextureSize(Texture2DArray<float4> Tex, uint Level, out uint Param)
{
    uint3 ret;
    Tex.GetDimensions(Level, ret.x, ret.y, ret.z, Param);
    return ret;
}

float4 reader_scaled(float4 texel, int binding)
{
    float scale = _30_texture_scales[binding >> 2][binding & 3];
    if (scale > 0.0f)
    {
        return clamp(texel * scale, 0.0f.xxxx, 1.0f.xxxx);
    }
    if (scale < 0.0f)
    {
        return texel * (-scale);
    }
    return texel;
}

float4 tap(float2 uv, float2 rounding)
{
    float4 param = tx0.Sample(tx0_sampler, float3(uv + rounding, 0.0f));
    int param_1 = 0;
    return reader_scaled(param, param_1);
}

void frag_main()
{
    float2 _step = float2(0.0f, _95_slots[0].y);
    uint _107_dummy_parameter;
    float2 rounding = 0.00146484375f.xx / float2(int3(spvTextureSize(tx0, uint(0), _107_dummy_parameter)).xy);
    float2 uv = in_uv.xy;
    float2 param = uv;
    float2 param_1 = rounding;
    float4 sum = tap(param, param_1) * 0.5026199817657470703125f;
    for (int k = 1; k < 3; k++)
    {
        float2 param_2 = uv + (_step * float(k));
        float2 param_3 = rounding;
        float2 param_4 = uv - (_step * float(k));
        float2 param_5 = rounding;
        sum += ((tap(param_2, param_3) + tap(param_4, param_5)) * _159[k]);
    }
    out_color = float4(sum.xyz * in_color.xyz, sum.w);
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
inline constexpr char k_sm3_scene_post_gaussian_blur_ps_1[] = R"hlsl(static const float _159[3] = { 0.5026199817657470703125f, 0.14420099556446075439453125f, 0.05448900163173675537109375f };

cbuffer PostTextureScales : register(b2)
{
    float4 _30_texture_scales[3] : packoffset(c0);
};

cbuffer PostDraw : register(b1)
{
    float4 _95_slots[25] : packoffset(c0);
};

Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s1);

static float4 in_uv;
static float4 out_color;
static float4 in_color;

struct SPIRV_Cross_Input
{
    float4 in_uv : TEXCOORD0;
    float4 in_color : TEXCOORD1;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

uint3 spvTextureSize(Texture2DArray<float4> Tex, uint Level, out uint Param)
{
    uint3 ret;
    Tex.GetDimensions(Level, ret.x, ret.y, ret.z, Param);
    return ret;
}

float4 reader_scaled(float4 texel, int binding)
{
    float scale = _30_texture_scales[binding >> 2][binding & 3];
    if (scale > 0.0f)
    {
        return clamp(texel * scale, 0.0f.xxxx, 1.0f.xxxx);
    }
    if (scale < 0.0f)
    {
        return texel * (-scale);
    }
    return texel;
}

float4 tap(float2 uv, float2 rounding)
{
    float4 param = tx0.Sample(tx0_sampler, float3(uv + rounding, 0.0f));
    int param_1 = 0;
    return reader_scaled(param, param_1);
}

void frag_main()
{
    float2 _step = float2(_95_slots[0].x, 0.0f);
    uint _107_dummy_parameter;
    float2 rounding = 0.00146484375f.xx / float2(int3(spvTextureSize(tx0, uint(0), _107_dummy_parameter)).xy);
    float2 uv = in_uv.xy;
    float2 param = uv;
    float2 param_1 = rounding;
    float4 sum = tap(param, param_1) * 0.5026199817657470703125f;
    for (int k = 1; k < 3; k++)
    {
        float2 param_2 = uv + (_step * float(k));
        float2 param_3 = rounding;
        float2 param_4 = uv - (_step * float(k));
        float2 param_5 = rounding;
        sum += ((tap(param_2, param_3) + tap(param_4, param_5)) * _159[k]);
    }
    out_color = float4(sum.xyz * in_color.xyz, sum.w);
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
inline constexpr char k_sm3_scene_post_gaussian_blur_ps_2[] = R"hlsl(static const float _163[5] = { 0.14894600212574005126953125f, 0.1416819989681243896484375f, 0.121946997940540313720703125f, 0.09497199952602386474609375f, 0.06692600250244140625f };

cbuffer PostTextureScales : register(b2)
{
    float4 _30_texture_scales[3] : packoffset(c0);
};

cbuffer PostDraw : register(b1)
{
    float4 _95_slots[25] : packoffset(c0);
};

Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s1);

static float4 in_uv;
static float4 out_color;
static float4 in_color;

struct SPIRV_Cross_Input
{
    float4 in_uv : TEXCOORD0;
    float4 in_color : TEXCOORD1;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

uint3 spvTextureSize(Texture2DArray<float4> Tex, uint Level, out uint Param)
{
    uint3 ret;
    Tex.GetDimensions(Level, ret.x, ret.y, ret.z, Param);
    return ret;
}

float4 reader_scaled(float4 texel, int binding)
{
    float scale = _30_texture_scales[binding >> 2][binding & 3];
    if (scale > 0.0f)
    {
        return clamp(texel * scale, 0.0f.xxxx, 1.0f.xxxx);
    }
    if (scale < 0.0f)
    {
        return texel * (-scale);
    }
    return texel;
}

float4 tap(float2 uv, float2 rounding)
{
    float4 param = tx0.Sample(tx0_sampler, float3(uv + rounding, 0.0f));
    int param_1 = 0;
    return reader_scaled(param, param_1);
}

void frag_main()
{
    float2 _step = float2(0.0f, _95_slots[0].y);
    uint _107_dummy_parameter;
    float2 rounding = 0.00146484375f.xx / float2(int3(spvTextureSize(tx0, uint(0), _107_dummy_parameter)).xy);
    float2 uv = in_uv.xy;
    float2 param = uv;
    float2 param_1 = rounding;
    float4 sum = tap(param, param_1) * 0.14894600212574005126953125f;
    for (int k = 1; k < 5; k++)
    {
        float2 param_2 = uv + (_step * float(k));
        float2 param_3 = rounding;
        float2 param_4 = uv - (_step * float(k));
        float2 param_5 = rounding;
        sum += ((tap(param_2, param_3) + tap(param_4, param_5)) * _163[k]);
    }
    out_color = float4(sum.xyz * in_color.xyz, sum.w);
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
inline constexpr char k_sm3_scene_post_gaussian_blur_ps_3[] = R"hlsl(static const float _163[5] = { 0.14894600212574005126953125f, 0.1416819989681243896484375f, 0.121946997940540313720703125f, 0.09497199952602386474609375f, 0.06692600250244140625f };

cbuffer PostTextureScales : register(b2)
{
    float4 _30_texture_scales[3] : packoffset(c0);
};

cbuffer PostDraw : register(b1)
{
    float4 _95_slots[25] : packoffset(c0);
};

Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s1);

static float4 in_uv;
static float4 out_color;
static float4 in_color;

struct SPIRV_Cross_Input
{
    float4 in_uv : TEXCOORD0;
    float4 in_color : TEXCOORD1;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

uint3 spvTextureSize(Texture2DArray<float4> Tex, uint Level, out uint Param)
{
    uint3 ret;
    Tex.GetDimensions(Level, ret.x, ret.y, ret.z, Param);
    return ret;
}

float4 reader_scaled(float4 texel, int binding)
{
    float scale = _30_texture_scales[binding >> 2][binding & 3];
    if (scale > 0.0f)
    {
        return clamp(texel * scale, 0.0f.xxxx, 1.0f.xxxx);
    }
    if (scale < 0.0f)
    {
        return texel * (-scale);
    }
    return texel;
}

float4 tap(float2 uv, float2 rounding)
{
    float4 param = tx0.Sample(tx0_sampler, float3(uv + rounding, 0.0f));
    int param_1 = 0;
    return reader_scaled(param, param_1);
}

void frag_main()
{
    float2 _step = float2(_95_slots[0].x, 0.0f);
    uint _107_dummy_parameter;
    float2 rounding = 0.00146484375f.xx / float2(int3(spvTextureSize(tx0, uint(0), _107_dummy_parameter)).xy);
    float2 uv = in_uv.xy;
    float2 param = uv;
    float2 param_1 = rounding;
    float4 sum = tap(param, param_1) * 0.14894600212574005126953125f;
    for (int k = 1; k < 5; k++)
    {
        float2 param_2 = uv + (_step * float(k));
        float2 param_3 = rounding;
        float2 param_4 = uv - (_step * float(k));
        float2 param_5 = rounding;
        sum += ((tap(param_2, param_3) + tap(param_4, param_5)) * _163[k]);
    }
    out_color = float4(sum.xyz * in_color.xyz, sum.w);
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
inline constexpr char k_sm3_scene_post_glow_add_ps_0[] = R"hlsl(cbuffer PostTextureScales : register(b2)
{
    float4 _23_texture_scales[3] : packoffset(c0);
};

cbuffer PostDraw : register(b1)
{
    float4 _125_slots[25] : packoffset(c0);
};

Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s2);
Texture2DArray<float4> tx2 : register(t1);
SamplerState tx2_sampler : register(s3);

static float4 in_uv;
static float4 in_color;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float4 in_uv : TEXCOORD0;
    float4 in_color : TEXCOORD1;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

uint3 spvTextureSize(Texture2DArray<float4> Tex, uint Level, out uint Param)
{
    uint3 ret;
    Tex.GetDimensions(Level, ret.x, ret.y, ret.z, Param);
    return ret;
}

float4 reader_scaled(float4 texel, int binding)
{
    float scale = _23_texture_scales[binding >> 2][binding & 3];
    if (scale > 0.0f)
    {
        return clamp(texel * scale, 0.0f.xxxx, 1.0f.xxxx);
    }
    if (scale < 0.0f)
    {
        return texel * (-scale);
    }
    return texel;
}

void frag_main()
{
    float2 uv = in_uv.xy;
    uint _81_dummy_parameter;
    float2 r0 = 0.00146484375f.xx / float2(int3(spvTextureSize(tx0, uint(0), _81_dummy_parameter)).xy);
    uint _94_dummy_parameter;
    float2 r2 = 0.00146484375f.xx / float2(int3(spvTextureSize(tx2, uint(0), _94_dummy_parameter)).xy);
    float4 param = tx0.Sample(tx0_sampler, float3(uv + r0, 0.0f));
    int param_1 = 0;
    float3 glow = reader_scaled(param, param_1).xyz * in_color.xyz;
    float exposure = _125_slots[1].w;
    if (exposure > 9.999999717180685365747194737196e-10f)
    {
        float brightest = max(max(glow.x, glow.y), glow.z);
        glow *= ((1.0f - exp((-brightest) * exposure)) / brightest);
    }
    float4 param_2 = tx2.Sample(tx2_sampler, float3(uv + r2, 0.0f));
    int param_3 = 1;
    float3 scene = reader_scaled(param_2, param_3).xyz;
    out_color = float4(scene + glow, 1.0f);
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
inline constexpr char k_sm3_scene_post_glow_combine_ps_0[] = R"hlsl(cbuffer PostTextureScales : register(b2)
{
    float4 _30_texture_scales[3] : packoffset(c0);
};

cbuffer PostDraw : register(b1)
{
    float4 _225_slots[25] : packoffset(c0);
};

Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s4);
Texture2DArray<float4> tx1 : register(t1);
SamplerState tx1_sampler : register(s5);
Texture2DArray<float4> tx2 : register(t2);
SamplerState tx2_sampler : register(s6);
Texture2DArray<float4> tx3 : register(t3);
SamplerState tx3_sampler : register(s7);

static float4 in_uv;
static float4 in_color;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float4 in_uv : TEXCOORD0;
    float4 in_color : TEXCOORD1;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

uint3 spvTextureSize(Texture2DArray<float4> Tex, uint Level, out uint Param)
{
    uint3 ret;
    Tex.GetDimensions(Level, ret.x, ret.y, ret.z, Param);
    return ret;
}

float4 reader_scaled(float4 texel, int binding)
{
    float scale = _30_texture_scales[binding >> 2][binding & 3];
    if (scale > 0.0f)
    {
        return clamp(texel * scale, 0.0f.xxxx, 1.0f.xxxx);
    }
    if (scale < 0.0f)
    {
        return texel * (-scale);
    }
    return texel;
}

float3 hold_brightest(float3 color, float limit)
{
    float brightest = max(max(color.x, color.y), color.z);
    float3 _82;
    if (brightest > limit)
    {
        _82 = color * (limit / brightest);
    }
    else
    {
        _82 = color;
    }
    return _82;
}

void frag_main()
{
    float2 uv = in_uv.xy;
    uint _116_dummy_parameter;
    float2 r0 = 0.00146484375f.xx / float2(int3(spvTextureSize(tx0, uint(0), _116_dummy_parameter)).xy);
    uint _129_dummy_parameter;
    float2 r1 = 0.00146484375f.xx / float2(int3(spvTextureSize(tx1, uint(0), _129_dummy_parameter)).xy);
    uint _141_dummy_parameter;
    float2 r2 = 0.00146484375f.xx / float2(int3(spvTextureSize(tx2, uint(0), _141_dummy_parameter)).xy);
    uint _153_dummy_parameter;
    float2 r3 = 0.00146484375f.xx / float2(int3(spvTextureSize(tx3, uint(0), _153_dummy_parameter)).xy);
    float4 param = tx0.Sample(tx0_sampler, float3(uv + r0, 0.0f));
    int param_1 = 0;
    float4 param_2 = tx1.Sample(tx1_sampler, float3(uv + r1, 0.0f));
    int param_3 = 1;
    float4 param_4 = tx2.Sample(tx2_sampler, float3(uv + r2, 0.0f));
    int param_5 = 2;
    float4 param_6 = tx3.Sample(tx3_sampler, float3(uv + r3, 0.0f));
    int param_7 = 3;
    float3 glow = ((reader_scaled(param, param_1).xyz + reader_scaled(param_2, param_3).xyz) + reader_scaled(param_4, param_5).xyz) + reader_scaled(param_6, param_7).xyz;
    float3 param_8 = (glow * _225_slots[1].y) * in_color.xyz;
    float param_9 = _225_slots[2].x;
    float3 color = hold_brightest(param_8, param_9);
    out_color = float4(color, 1.0f);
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
inline constexpr char k_sm3_scene_post_motion_blur_ps_0[] = R"hlsl(static const float _191[3] = { 0.60000002384185791015625f, 0.300000011920928955078125f, 0.100000001490116119384765625f };

cbuffer PostTextureScales : register(b2)
{
    float4 _23_texture_scales[3] : packoffset(c0);
};

cbuffer PostDraw : register(b1)
{
    float4 _65_slots[25] : packoffset(c0);
};

Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s2);
Texture2DArray<float4> tx1 : register(t1);
SamplerState tx1_sampler : register(s3);

static float4 in_uv;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float4 in_uv : TEXCOORD0;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

uint3 spvTextureSize(Texture2DArray<float4> Tex, uint Level, out uint Param)
{
    uint3 ret;
    Tex.GetDimensions(Level, ret.x, ret.y, ret.z, Param);
    return ret;
}

float4 reader_scaled(float4 texel, int binding)
{
    float scale = _23_texture_scales[binding >> 2][binding & 3];
    if (scale > 0.0f)
    {
        return clamp(texel * scale, 0.0f.xxxx, 1.0f.xxxx);
    }
    if (scale < 0.0f)
    {
        return texel * (-scale);
    }
    return texel;
}

void frag_main()
{
    float4 blur = _65_slots[7];
    float2 uv = in_uv.xy;
    uint _91_dummy_parameter;
    float2 r0 = 0.00146484375f.xx / float2(int3(spvTextureSize(tx0, uint(0), _91_dummy_parameter)).xy);
    uint _104_dummy_parameter;
    float2 r1 = 0.00146484375f.xx / float2(int3(spvTextureSize(tx1, uint(0), _104_dummy_parameter)).xy);
    float4 param = tx1.Sample(tx1_sampler, float3(uv + r1, 0.0f));
    int param_1 = 1;
    float2 stored = reader_scaled(param, param_1).xy;
    float2 motion = float2((stored.x * 2.0f) - 1.0f, 1.0f - (stored.y * 2.0f));
    float3 sum = 0.0f.xxx;
    for (int third = 0; third < 3; third++)
    {
        float along = (float(third) + 1.0f) / 3.0f;
        float2 offset = clamp((motion * along) * blur.x, (-blur.y).xx, blur.y.xx);
        float4 param_2 = tx0.Sample(tx0_sampler, float3((uv + offset) + r0, 0.0f));
        int param_3 = 0;
        sum += (reader_scaled(param_2, param_3).xyz * _191[third]);
    }
    bool moving = dot(motion, motion) > _65_slots[8].x;
    float4 _214;
    if (moving)
    {
        _214 = float4(sum * blur.w, blur.z);
    }
    else
    {
        _214 = 0.0f.xxxx;
    }
    out_color = _214;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_uv = stage_input.in_uv;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_post_rect_ps_0[] = R"hlsl(cbuffer PostTextureScales : register(b2)
{
    float4 _34_texture_scales[3] : packoffset(c0);
};

cbuffer PostDraw : register(b1)
{
    float4 _130_slots[25] : packoffset(c0);
};

Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s1);

static float4 out_color;
static float4 in_uv;
static float4 in_color;

struct SPIRV_Cross_Input
{
    float4 in_uv : TEXCOORD0;
    float4 in_color : TEXCOORD1;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

uint3 spvTextureSize(Texture2DArray<float4> Tex, uint Level, out uint Param)
{
    uint3 ret;
    Tex.GetDimensions(Level, ret.x, ret.y, ret.z, Param);
    return ret;
}

float4 reader_scaled(float4 texel, int binding)
{
    float scale = _34_texture_scales[binding >> 2][binding & 3];
    if (scale > 0.0f)
    {
        return clamp(texel * scale, 0.0f.xxxx, 1.0f.xxxx);
    }
    if (scale < 0.0f)
    {
        return texel * (-scale);
    }
    return texel;
}

float4 fetch(float2 uv, float2 size)
{
    float4 param = tx0.Sample(tx0_sampler, float3(uv + (0.00146484375f.xx / size), 0.0f));
    int param_1 = 0;
    return reader_scaled(param, param_1);
}

float4 sample_rect(float2 uv)
{
    uint _103_dummy_parameter;
    float2 size = float2(int3(spvTextureSize(tx0, uint(0), _103_dummy_parameter)).xy);
    float2 param = uv;
    float2 param_1 = size;
    return fetch(param, param_1);
}

void frag_main()
{
    float2 param = in_uv.xy;
    out_color = sample_rect(param) * in_color;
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
inline constexpr char k_sm3_scene_post_rect_vs_1[] = R"hlsl(static float4 gl_Position;
static float4 in_position;
static float4 out_uv;
static float2 in_uv;
static float4 out_color;
static float4 in_color;

struct SPIRV_Cross_Input
{
    float4 in_position : TEXCOORD0;
    float4 in_color : TEXCOORD1;
    float2 in_uv : TEXCOORD2;
};

struct SPIRV_Cross_Output
{
    float4 out_uv : TEXCOORD0;
    float4 out_color : TEXCOORD1;
    float4 gl_Position : SV_Position;
};

void vert_main()
{
    float4 position = in_position;
    position = float4(position.xy - 0.5f.xx, position.z, 1.0f);
    gl_Position = float4(position.xy * 0.000244140625f, position.zw);
    out_uv = float4(in_uv, 0.0f, 0.0f);
    out_color = in_color;
    gl_Position.y = -gl_Position.y;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_position = stage_input.in_position;
    in_uv = stage_input.in_uv;
    in_color = stage_input.in_color;
    vert_main();
    SPIRV_Cross_Output stage_output;
    stage_output.gl_Position = gl_Position;
    stage_output.out_uv = out_uv;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_post_textured_color_ps_0[] = R"hlsl(cbuffer PostTextureScales : register(b2)
{
    float4 _23_texture_scales[3] : packoffset(c0);
};

cbuffer PostDraw : register(b1)
{
    float4 _120_slots[25] : packoffset(c0);
};

Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s1);

static float4 in_uv;
static float4 out_color;
static float4 in_color;

struct SPIRV_Cross_Input
{
    float4 in_uv : TEXCOORD0;
    float4 in_color : TEXCOORD1;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

uint3 spvTextureSize(Texture2DArray<float4> Tex, uint Level, out uint Param)
{
    uint3 ret;
    Tex.GetDimensions(Level, ret.x, ret.y, ret.z, Param);
    return ret;
}

float4 reader_scaled(float4 texel, int binding)
{
    float scale = _23_texture_scales[binding >> 2][binding & 3];
    if (scale > 0.0f)
    {
        return clamp(texel * scale, 0.0f.xxxx, 1.0f.xxxx);
    }
    if (scale < 0.0f)
    {
        return texel * (-scale);
    }
    return texel;
}

void frag_main()
{
    uint _75_dummy_parameter;
    float2 size = float2(int3(spvTextureSize(tx0, uint(0), _75_dummy_parameter)).xy);
    float4 param = tx0.Sample(tx0_sampler, float3(in_uv.xy + (0.00146484375f.xx / size), 0.0f));
    int param_1 = 0;
    float4 texel = reader_scaled(param, param_1);
    out_color = float4(texel.xyz * in_color.xyz, in_color.w);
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
inline constexpr char k_sm3_scene_post_weighted_blur_ps_0[] = R"hlsl(cbuffer PostTextureScales : register(b2)
{
    float4 _23_texture_scales[3] : packoffset(c0);
};

cbuffer PostDraw : register(b1)
{
    float4 _101_slots[25] : packoffset(c0);
};

Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s1);

static float4 in_uv;
static float4 out_color;
static float4 in_color;

struct SPIRV_Cross_Input
{
    float4 in_uv : TEXCOORD0;
    float4 in_color : TEXCOORD1;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

uint3 spvTextureSize(Texture2DArray<float4> Tex, uint Level, out uint Param)
{
    uint3 ret;
    Tex.GetDimensions(Level, ret.x, ret.y, ret.z, Param);
    return ret;
}

float4 reader_scaled(float4 texel, int binding)
{
    float scale = _23_texture_scales[binding >> 2][binding & 3];
    if (scale > 0.0f)
    {
        return clamp(texel * scale, 0.0f.xxxx, 1.0f.xxxx);
    }
    if (scale < 0.0f)
    {
        return texel * (-scale);
    }
    return texel;
}

void frag_main()
{
    uint _75_dummy_parameter;
    float2 size = float2(int3(spvTextureSize(tx0, uint(0), _75_dummy_parameter)).xy);
    float3 sum = 0.0f.xxx;
    for (int k = 0; k < 8; k++)
    {
        float2 at = (in_uv.xy + _101_slots[9 + k].xy) + (0.00146484375f.xx / size);
        float4 param = tx0.Sample(tx0_sampler, float3(at, 0.0f));
        int param_1 = 0;
        sum += (reader_scaled(param, param_1).xyz * _101_slots[17 + k].xyz);
    }
    out_color = float4(sum * in_color.xyz, in_color.w);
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

// By kPrograms' vertex_hlsl and pixel_hlsl.
inline constexpr const char* kHlsl[] = {
    k_sm3_scene_post_bright_pass_ps_0,
    k_sm3_scene_post_bright_pass_vs_0,
    k_sm3_scene_post_final_color_ps_0,
    k_sm3_scene_post_gaussian_blur_ps_0,
    k_sm3_scene_post_gaussian_blur_ps_1,
    k_sm3_scene_post_gaussian_blur_ps_2,
    k_sm3_scene_post_gaussian_blur_ps_3,
    k_sm3_scene_post_glow_add_ps_0,
    k_sm3_scene_post_glow_combine_ps_0,
    k_sm3_scene_post_motion_blur_ps_0,
    k_sm3_scene_post_rect_ps_0,
    k_sm3_scene_post_rect_vs_1,
    k_sm3_scene_post_textured_color_ps_0,
    k_sm3_scene_post_weighted_blur_ps_0,
};
#endif

}  // namespace native::d3d9::scene_post
