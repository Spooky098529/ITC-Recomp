// Shader model 3 HLSL (vs_3_0/ps_3_0) for a Direct3D 9.0c backend: started as
// a copy of src/native/generated_scene_cars_hlsl.h (the D3D11 set, which it is kept apart
// from) and hand-edited until it compiles as shader model 3. Nothing generates
// this file; check it with tools/check_sm3_shaders.py. Conventions:
// src/native/d3d9_shaders/README.md.
#pragma once

namespace native::d3d9::scene_cars {

#if defined(_WIN32)
inline constexpr char k_sm3_scene_car_ps_0[] = R"hlsl(cbuffer CarMaterial : register(b3)
{
    float4 _21_car_material[9] : packoffset(c0);
};

Texture2DArray<float4> t0 : register(t0);
SamplerState s0 : register(s1);

static float4 v_color;
static float4 v_uv01;
static uint2 v_layers;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

bool alpha_test(float alpha)
{
    uint function = uint(_21_car_material[6].x) & 7u;
    float reference = _21_car_material[6].y;
    bool _38 = alpha < reference;
    bool _44;
    if (_38)
    {
        _44 = (function & 1u) != 0u;
    }
    else
    {
        _44 = _38;
    }
    bool _58;
    if (!_44)
    {
        bool _50 = alpha == reference;
        bool _57;
        if (_50)
        {
            _57 = (function & 2u) != 0u;
        }
        else
        {
            _57 = _50;
        }
        _58 = _57;
    }
    else
    {
        _58 = _44;
    }
    bool _72;
    if (!_58)
    {
        bool _64 = alpha > reference;
        bool _71;
        if (_64)
        {
            _71 = (function & 4u) != 0u;
        }
        else
        {
            _71 = _64;
        }
        _72 = _71;
    }
    else
    {
        _72 = _58;
    }
    return _72;
}

void frag_main()
{
    float4 color = v_color;
    float4 texel = t0.Sample(s0, float3(v_uv01.xy, float(v_layers.x)));
    float4 _109 = color;
    float3 _111 = _109.xyz * texel.xyz;
    color.x = _111.x;
    color.y = _111.y;
    color.z = _111.z;
    color.w *= (texel.w * _21_car_material[5].x);
    color.w = clamp(color.w, 0.0f, 1.0f);
    float param = color.w;
    if (!alpha_test(param))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_color = stage_input.v_color;
    v_uv01 = stage_input.v_uv01;
    v_layers = stage_input.v_layers;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_1[] = R"hlsl(cbuffer CarMaterial : register(b3)
{
    float4 _21_car_material[9] : packoffset(c0);
};


static float4 v_color;
static float4 out_color;
static float4 v_uv01;
static uint2 v_layers;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

bool alpha_test(float alpha)
{
    uint function = uint(_21_car_material[6].x) & 7u;
    float reference = _21_car_material[6].y;
    bool _38 = alpha < reference;
    bool _44;
    if (_38)
    {
        _44 = (function & 1u) != 0u;
    }
    else
    {
        _44 = _38;
    }
    bool _58;
    if (!_44)
    {
        bool _50 = alpha == reference;
        bool _57;
        if (_50)
        {
            _57 = (function & 2u) != 0u;
        }
        else
        {
            _57 = _50;
        }
        _58 = _57;
    }
    else
    {
        _58 = _44;
    }
    bool _72;
    if (!_58)
    {
        bool _64 = alpha > reference;
        bool _71;
        if (_64)
        {
            _71 = (function & 4u) != 0u;
        }
        else
        {
            _71 = _64;
        }
        _72 = _71;
    }
    else
    {
        _72 = _58;
    }
    return _72;
}

void frag_main()
{
    float4 color = v_color;
    color.w = clamp(color.w, 0.0f, 1.0f);
    float param = color.w;
    if (!alpha_test(param))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_color = stage_input.v_color;
    v_uv01 = stage_input.v_uv01;
    v_layers = stage_input.v_layers;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_10[] = R"hlsl(struct Light
{
    float3 diffuse;
    float3 specular;
};

static const Light _223 = { 0.0f.xxx, 0.0f.xxx };

cbuffer CarMaterial : register(b3)
{
    float4 _184_car_material[9] : packoffset(c0);
};

cbuffer CarScene : register(b0)
{
    float4 _243_car_scene[69] : packoffset(c0);
};

Texture2DArray<float4> t0 : register(t0);
SamplerState s0 : register(s1);

static float3 v_normal;
static float4 v_uv01;
static uint2 v_layers;
static float3 v_world;
static float4 v_color;
static float4 out_color;
static float4 v_tangent;
static float2 v_uv2;
static float4 v_shadow;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    return normalize(v_normal);
}

float fresnel(float3 normal, float3 to_eye)
{
    return 1.0f;
}

float3 specular_color()
{
    float3 color = _184_car_material[4].xyz;
    return color;
}

float light_facing(float cosine)
{
    return max(cosine, 0.0f);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _106 = color * factor;
    bool3 _109 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_109.x ? 0.0f.xxx.x : _106.x, _109.y ? 0.0f.xxx.y : _106.y, _109.z ? 0.0f.xxx.z : _106.z);
}

float highlight_cosine(float3 reflection, float3 direction)
{
    return dot(reflection, direction);
}

float specular_power(float cosine, float shininess)
{
    float log_cosine = max(log2(max(cosine, 9.9999997473787516355514526367188e-06f)), -3.4028234663852885981170418348452e+38f);
    return exp2(shininess * log_cosine);
}

float highlight_facing(float3 normal, float3 direction)
{
    return 1.0f;
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _223;
    float3 material_specular = specular_color() * view_factor;
    for (int i = 0; i < 3; i++)
    {
        float3 direction = _243_car_scene[5 + i].xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param = dot(normal, direction);
        float3 diffuse = (_243_car_scene[41 + i].xyz * _184_car_material[3].w) * light_facing(param);
        float3 param_1 = diffuse;
        float param_2 = reach;
        light.diffuse += scale_color(param_1, param_2);
        float3 param_3 = reflection;
        float3 param_4 = direction;
        float param_5 = highlight_cosine(param_3, param_4);
        float param_6 = _184_car_material[2].x;
        float3 param_7 = _243_car_scene[44 + i].xyz * material_specular;
        float param_8 = specular_power(param_5, param_6);
        float3 highlight = scale_color(param_7, param_8);
        float3 param_9 = normal;
        float3 param_10 = direction;
        float3 param_11 = highlight;
        float param_12 = highlight_facing(param_9, param_10);
        highlight = scale_color(param_11, param_12);
        float3 param_13 = highlight;
        float param_14 = reach;
        light.specular += scale_color(param_13, param_14);
    }
    float _391;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float3 to_light = _243_car_scene[8 + i_1].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = _243_car_scene[16 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _243_car_scene[32 + i_1];
        float cosine = dot(direction_1, _243_car_scene[24 + i_1].xyz);
        if (cosine > cone.x)
        {
            _391 = 1.0f;
        }
        else
        {
            _391 = (cosine - cone.y) * cone.z;
        }
        float spot = _391;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_15 = dot(normal, direction_1);
            float3 param_16 = _243_car_scene[47 + i_1].xyz * _184_car_material[3].w;
            float param_17 = light_facing(param_15);
            float3 diffuse_1 = scale_color(param_16, param_17);
            float3 param_18 = diffuse_1;
            float param_19 = strength;
            light.diffuse += scale_color(param_18, param_19);
            float3 param_20 = reflection;
            float3 param_21 = direction_1;
            float param_22 = highlight_cosine(param_20, param_21);
            float param_23 = _184_car_material[2].x;
            float3 param_24 = _243_car_scene[55 + i_1].xyz * material_specular;
            float param_25 = specular_power(param_22, param_23);
            float3 highlight_1 = scale_color(param_24, param_25);
            float3 param_26 = normal;
            float3 param_27 = direction_1;
            float3 param_28 = highlight_1;
            float param_29 = highlight_facing(param_26, param_27);
            highlight_1 = scale_color(param_28, param_29);
            float3 param_30 = highlight_1;
            float param_31 = strength;
            light.specular += scale_color(param_30, param_31);
        }
    }
    return light;
}

float4 surface_color()
{
    float4 texel = t0.Sample(s0, float3(v_uv01.xy, float(v_layers.x)));
    return float4(texel.xyz, texel.w * _184_car_material[5].x);
}

float times(float a, float b)
{
    float _88;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _88 = 0.0f;
    }
    else
    {
        _88 = a * b;
    }
    return _88;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
}

bool alpha_test(float alpha)
{
    uint function = uint(_184_car_material[6].x) & 7u;
    float reference = _184_car_material[6].y;
    bool _496 = alpha < reference;
    bool _502;
    if (_496)
    {
        _502 = (function & 1u) != 0u;
    }
    else
    {
        _502 = _496;
    }
    bool _515;
    if (!_502)
    {
        bool _508 = alpha == reference;
        bool _514;
        if (_508)
        {
            _514 = (function & 2u) != 0u;
        }
        else
        {
            _514 = _508;
        }
        _515 = _514;
    }
    else
    {
        _515 = _502;
    }
    bool _529;
    if (!_515)
    {
        bool _521 = alpha > reference;
        bool _528;
        if (_521)
        {
            _528 = (function & 4u) != 0u;
        }
        else
        {
            _528 = _521;
        }
        _529 = _528;
    }
    else
    {
        _529 = _515;
    }
    return _529;
}

void frag_main()
{
    float3 position = v_world;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float3 to_eye = normalize(_243_car_scene[4].xyz - position);
    reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 param = normal;
    float3 param_1 = to_eye;
    view_factor = fresnel(param, param_1);
    float shadow = 1.0f;
    float3 param_2 = position;
    float3 param_3 = normal;
    float3 param_4 = reflection;
    float param_5 = shadow;
    float param_6 = view_factor;
    Light light = gather_light(param_2, param_3, param_4, param_5, param_6);
    float4 surface = surface_color();
    float3 lighting = (_243_car_scene[40].xyz + _184_car_material[3].xyz) + light.diffuse;
    float3 param_7 = surface.xyz;
    float3 param_8 = v_color.xyz;
    float3 param_9 = times(param_7, param_8);
    float3 param_10 = lighting;
    float3 _602 = times(param_9, param_10) + light.specular;
    float4 color;
    color.x = _602.x;
    color.y = _602.y;
    color.z = _602.z;
    color.w = surface.w * v_color.w;
    color.w = clamp(color.w, 0.0f, 1.0f);
    if (_243_car_scene[68].x != 0.0f)
    {
        float4 _626 = color;
        float3 _629 = max(_626.xyz, 0.0f.xxx);
        color.x = _629.x;
        color.y = _629.y;
        color.z = _629.z;
    }
    float param_11 = color.w;
    if (!alpha_test(param_11))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_uv01 = stage_input.v_uv01;
    v_layers = stage_input.v_layers;
    v_world = stage_input.v_world;
    v_color = stage_input.v_color;
    v_tangent = stage_input.v_tangent;
    v_uv2 = stage_input.v_uv2;
    v_shadow = stage_input.v_shadow;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_11[] = R"hlsl(struct Light
{
    float3 diffuse;
    float3 specular;
};

static const Light _223 = { 0.0f.xxx, 0.0f.xxx };

cbuffer CarMaterial : register(b3)
{
    float4 _184_car_material[9] : packoffset(c0);
};

cbuffer CarScene : register(b0)
{
    float4 _243_car_scene[69] : packoffset(c0);
};

Texture2DArray<float4> t0 : register(t0);
SamplerState s0 : register(s1);

static float3 v_normal;
static float4 v_uv01;
static uint2 v_layers;
static float3 v_world;
static float4 v_color;
static float4 out_color;
static float4 v_tangent;
static float2 v_uv2;
static float4 v_shadow;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    return normalize(v_normal);
}

float fresnel(float3 normal, float3 to_eye)
{
    return 1.0f;
}

float3 specular_color()
{
    float3 color = _184_car_material[4].xyz;
    return color;
}

float light_facing(float cosine)
{
    return max(cosine, 0.0f);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _106 = color * factor;
    bool3 _109 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_109.x ? 0.0f.xxx.x : _106.x, _109.y ? 0.0f.xxx.y : _106.y, _109.z ? 0.0f.xxx.z : _106.z);
}

float highlight_cosine(float3 reflection, float3 direction)
{
    return dot(reflection, direction);
}

float specular_power(float cosine, float shininess)
{
    float log_cosine = max(log2(max(cosine, 9.9999997473787516355514526367188e-06f)), -3.4028234663852885981170418348452e+38f);
    return exp2(shininess * log_cosine);
}

float highlight_facing(float3 normal, float3 direction)
{
    return 1.0f;
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _223;
    float3 material_specular = specular_color() * view_factor;
    for (int i = 0; i < 3; i++)
    {
        float3 direction = _243_car_scene[5 + i].xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param = dot(normal, direction);
        float3 diffuse = (_243_car_scene[41 + i].xyz * _184_car_material[3].w) * light_facing(param);
        float3 param_1 = diffuse;
        float param_2 = reach;
        light.diffuse += scale_color(param_1, param_2);
        float3 param_3 = reflection;
        float3 param_4 = direction;
        float param_5 = highlight_cosine(param_3, param_4);
        float param_6 = _184_car_material[2].x;
        float3 param_7 = _243_car_scene[44 + i].xyz * material_specular;
        float param_8 = specular_power(param_5, param_6);
        float3 highlight = scale_color(param_7, param_8);
        float3 param_9 = normal;
        float3 param_10 = direction;
        float3 param_11 = highlight;
        float param_12 = highlight_facing(param_9, param_10);
        highlight = scale_color(param_11, param_12);
        float3 param_13 = highlight;
        float param_14 = reach;
        light.specular += scale_color(param_13, param_14);
    }
    float _391;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float3 to_light = _243_car_scene[8 + i_1].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = _243_car_scene[16 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _243_car_scene[32 + i_1];
        float cosine = dot(direction_1, _243_car_scene[24 + i_1].xyz);
        if (cosine > cone.x)
        {
            _391 = 1.0f;
        }
        else
        {
            _391 = (cosine - cone.y) * cone.z;
        }
        float spot = _391;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_15 = dot(normal, direction_1);
            float3 param_16 = _243_car_scene[47 + i_1].xyz * _184_car_material[3].w;
            float param_17 = light_facing(param_15);
            float3 diffuse_1 = scale_color(param_16, param_17);
            float3 param_18 = diffuse_1;
            float param_19 = strength;
            light.diffuse += scale_color(param_18, param_19);
            float3 param_20 = reflection;
            float3 param_21 = direction_1;
            float param_22 = highlight_cosine(param_20, param_21);
            float param_23 = _184_car_material[2].x;
            float3 param_24 = _243_car_scene[55 + i_1].xyz * material_specular;
            float param_25 = specular_power(param_22, param_23);
            float3 highlight_1 = scale_color(param_24, param_25);
            float3 param_26 = normal;
            float3 param_27 = direction_1;
            float3 param_28 = highlight_1;
            float param_29 = highlight_facing(param_26, param_27);
            highlight_1 = scale_color(param_28, param_29);
            float3 param_30 = highlight_1;
            float param_31 = strength;
            light.specular += scale_color(param_30, param_31);
        }
    }
    return light;
}

float4 surface_color()
{
    float4 texel = t0.Sample(s0, float3(v_uv01.zw, float(v_layers.y)));
    return float4(texel.xyz, texel.w * _184_car_material[5].y);
}

float times(float a, float b)
{
    float _88;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _88 = 0.0f;
    }
    else
    {
        _88 = a * b;
    }
    return _88;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
}

bool alpha_test(float alpha)
{
    uint function = uint(_184_car_material[6].x) & 7u;
    float reference = _184_car_material[6].y;
    bool _496 = alpha < reference;
    bool _502;
    if (_496)
    {
        _502 = (function & 1u) != 0u;
    }
    else
    {
        _502 = _496;
    }
    bool _515;
    if (!_502)
    {
        bool _508 = alpha == reference;
        bool _514;
        if (_508)
        {
            _514 = (function & 2u) != 0u;
        }
        else
        {
            _514 = _508;
        }
        _515 = _514;
    }
    else
    {
        _515 = _502;
    }
    bool _529;
    if (!_515)
    {
        bool _521 = alpha > reference;
        bool _528;
        if (_521)
        {
            _528 = (function & 4u) != 0u;
        }
        else
        {
            _528 = _521;
        }
        _529 = _528;
    }
    else
    {
        _529 = _515;
    }
    return _529;
}

void frag_main()
{
    float3 position = v_world;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float3 to_eye = normalize(_243_car_scene[4].xyz - position);
    reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 param = normal;
    float3 param_1 = to_eye;
    view_factor = fresnel(param, param_1);
    float shadow = 1.0f;
    float3 param_2 = position;
    float3 param_3 = normal;
    float3 param_4 = reflection;
    float param_5 = shadow;
    float param_6 = view_factor;
    Light light = gather_light(param_2, param_3, param_4, param_5, param_6);
    float4 surface = surface_color();
    float3 lighting = (_243_car_scene[40].xyz + _184_car_material[3].xyz) + light.diffuse;
    float3 param_7 = surface.xyz;
    float3 param_8 = v_color.xyz;
    float3 param_9 = times(param_7, param_8);
    float3 param_10 = lighting;
    float3 _602 = times(param_9, param_10) + light.specular;
    float4 color;
    color.x = _602.x;
    color.y = _602.y;
    color.z = _602.z;
    color.w = surface.w * v_color.w;
    color.w = clamp(color.w, 0.0f, 1.0f);
    if (_243_car_scene[68].x != 0.0f)
    {
        float4 _626 = color;
        float3 _629 = max(_626.xyz, 0.0f.xxx);
        color.x = _629.x;
        color.y = _629.y;
        color.z = _629.z;
    }
    float param_11 = color.w;
    if (!alpha_test(param_11))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_uv01 = stage_input.v_uv01;
    v_layers = stage_input.v_layers;
    v_world = stage_input.v_world;
    v_color = stage_input.v_color;
    v_tangent = stage_input.v_tangent;
    v_uv2 = stage_input.v_uv2;
    v_shadow = stage_input.v_shadow;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_12[] = R"hlsl(struct Light
{
    float3 diffuse;
    float3 specular;
};

static const Light _215 = { 0.0f.xxx, 0.0f.xxx };

cbuffer CarMaterial : register(b3)
{
    float4 _176_car_material[9] : packoffset(c0);
};

cbuffer CarScene : register(b0)
{
    float4 _235_car_scene[69] : packoffset(c0);
};

Texture2DArray<float4> t0 : register(t0);
SamplerState s0 : register(s1);

static float3 v_normal;
static float2 v_uv2;
static float3 v_world;
static float4 v_color;
static float4 out_color;
static float4 v_tangent;
static float4 v_uv01;
static float4 v_shadow;
static uint2 v_layers;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    return normalize(v_normal);
}

float fresnel(float3 normal, float3 to_eye)
{
    return 1.0f;
}

float3 specular_color()
{
    float3 color = _176_car_material[4].xyz;
    return color;
}

float light_facing(float cosine)
{
    return max(cosine, 0.0f);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _106 = color * factor;
    bool3 _109 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_109.x ? 0.0f.xxx.x : _106.x, _109.y ? 0.0f.xxx.y : _106.y, _109.z ? 0.0f.xxx.z : _106.z);
}

float highlight_cosine(float3 reflection, float3 direction)
{
    return dot(reflection, direction);
}

float specular_power(float cosine, float shininess)
{
    float log_cosine = max(log2(max(cosine, 9.9999997473787516355514526367188e-06f)), -3.4028234663852885981170418348452e+38f);
    return exp2(shininess * log_cosine);
}

float highlight_facing(float3 normal, float3 direction)
{
    return 1.0f;
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _215;
    float3 material_specular = specular_color() * view_factor;
    for (int i = 0; i < 3; i++)
    {
        float3 direction = _235_car_scene[5 + i].xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param = dot(normal, direction);
        float3 diffuse = (_235_car_scene[41 + i].xyz * _176_car_material[3].w) * light_facing(param);
        float3 param_1 = diffuse;
        float param_2 = reach;
        light.diffuse += scale_color(param_1, param_2);
        float3 param_3 = reflection;
        float3 param_4 = direction;
        float param_5 = highlight_cosine(param_3, param_4);
        float param_6 = _176_car_material[2].x;
        float3 param_7 = _235_car_scene[44 + i].xyz * material_specular;
        float param_8 = specular_power(param_5, param_6);
        float3 highlight = scale_color(param_7, param_8);
        float3 param_9 = normal;
        float3 param_10 = direction;
        float3 param_11 = highlight;
        float param_12 = highlight_facing(param_9, param_10);
        highlight = scale_color(param_11, param_12);
        float3 param_13 = highlight;
        float param_14 = reach;
        light.specular += scale_color(param_13, param_14);
    }
    float _383;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float3 to_light = _235_car_scene[8 + i_1].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = _235_car_scene[16 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _235_car_scene[32 + i_1];
        float cosine = dot(direction_1, _235_car_scene[24 + i_1].xyz);
        if (cosine > cone.x)
        {
            _383 = 1.0f;
        }
        else
        {
            _383 = (cosine - cone.y) * cone.z;
        }
        float spot = _383;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_15 = dot(normal, direction_1);
            float3 param_16 = _235_car_scene[47 + i_1].xyz * _176_car_material[3].w;
            float param_17 = light_facing(param_15);
            float3 diffuse_1 = scale_color(param_16, param_17);
            float3 param_18 = diffuse_1;
            float param_19 = strength;
            light.diffuse += scale_color(param_18, param_19);
            float3 param_20 = reflection;
            float3 param_21 = direction_1;
            float param_22 = highlight_cosine(param_20, param_21);
            float param_23 = _176_car_material[2].x;
            float3 param_24 = _235_car_scene[55 + i_1].xyz * material_specular;
            float param_25 = specular_power(param_22, param_23);
            float3 highlight_1 = scale_color(param_24, param_25);
            float3 param_26 = normal;
            float3 param_27 = direction_1;
            float3 param_28 = highlight_1;
            float param_29 = highlight_facing(param_26, param_27);
            highlight_1 = scale_color(param_28, param_29);
            float3 param_30 = highlight_1;
            float param_31 = strength;
            light.specular += scale_color(param_30, param_31);
        }
    }
    return light;
}

float4 surface_color()
{
    float4 texel = t0.Sample(s0, float3(v_uv2, 0.0f));
    return float4(texel.xyz, texel.w * _176_car_material[5].z);
}

float times(float a, float b)
{
    float _88;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _88 = 0.0f;
    }
    else
    {
        _88 = a * b;
    }
    return _88;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
}

bool alpha_test(float alpha)
{
    uint function = uint(_176_car_material[6].x) & 7u;
    float reference = _176_car_material[6].y;
    bool _488 = alpha < reference;
    bool _494;
    if (_488)
    {
        _494 = (function & 1u) != 0u;
    }
    else
    {
        _494 = _488;
    }
    bool _507;
    if (!_494)
    {
        bool _500 = alpha == reference;
        bool _506;
        if (_500)
        {
            _506 = (function & 2u) != 0u;
        }
        else
        {
            _506 = _500;
        }
        _507 = _506;
    }
    else
    {
        _507 = _494;
    }
    bool _521;
    if (!_507)
    {
        bool _513 = alpha > reference;
        bool _520;
        if (_513)
        {
            _520 = (function & 4u) != 0u;
        }
        else
        {
            _520 = _513;
        }
        _521 = _520;
    }
    else
    {
        _521 = _507;
    }
    return _521;
}

void frag_main()
{
    float3 position = v_world;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float3 to_eye = normalize(_235_car_scene[4].xyz - position);
    reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 param = normal;
    float3 param_1 = to_eye;
    view_factor = fresnel(param, param_1);
    float shadow = 1.0f;
    float3 param_2 = position;
    float3 param_3 = normal;
    float3 param_4 = reflection;
    float param_5 = shadow;
    float param_6 = view_factor;
    Light light = gather_light(param_2, param_3, param_4, param_5, param_6);
    float4 surface = surface_color();
    float3 lighting = (_235_car_scene[40].xyz + _176_car_material[3].xyz) + light.diffuse;
    float3 param_7 = surface.xyz;
    float3 param_8 = v_color.xyz;
    float3 param_9 = times(param_7, param_8);
    float3 param_10 = lighting;
    float3 _595 = times(param_9, param_10) + light.specular;
    float4 color;
    color.x = _595.x;
    color.y = _595.y;
    color.z = _595.z;
    color.w = surface.w * v_color.w;
    color.w = clamp(color.w, 0.0f, 1.0f);
    if (_235_car_scene[68].x != 0.0f)
    {
        float4 _619 = color;
        float3 _622 = max(_619.xyz, 0.0f.xxx);
        color.x = _622.x;
        color.y = _622.y;
        color.z = _622.z;
    }
    float param_11 = color.w;
    if (!alpha_test(param_11))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_uv2 = stage_input.v_uv2;
    v_world = stage_input.v_world;
    v_color = stage_input.v_color;
    v_tangent = stage_input.v_tangent;
    v_uv01 = stage_input.v_uv01;
    v_shadow = stage_input.v_shadow;
    v_layers = stage_input.v_layers;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_13[] = R"hlsl(struct Light
{
    float3 diffuse;
    float3 specular;
};

static const Light _256 = { 0.0f.xxx, 0.0f.xxx };

cbuffer CarMaterial : register(b3)
{
    float4 _198_car_material[9] : packoffset(c0);
};

cbuffer CarScene : register(b0)
{
    float4 _276_car_scene[69] : packoffset(c0);
};

Texture2DArray<float4> t0 : register(t0);
SamplerState s0 : register(s2);
Texture2DArray<float4> t1 : register(t1);
SamplerState s1 : register(s3);

static float3 v_normal;
static float4 v_uv01;
static uint2 v_layers;
static float3 v_world;
static float4 v_color;
static float4 out_color;
static float4 v_tangent;
static float2 v_uv2;
static float4 v_shadow;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    return normalize(v_normal);
}

float fresnel(float3 normal, float3 to_eye)
{
    return 1.0f;
}

float3 specular_color()
{
    float3 color = _198_car_material[4].xyz;
    return color;
}

float light_facing(float cosine)
{
    return max(cosine, 0.0f);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _106 = color * factor;
    bool3 _109 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_109.x ? 0.0f.xxx.x : _106.x, _109.y ? 0.0f.xxx.y : _106.y, _109.z ? 0.0f.xxx.z : _106.z);
}

float highlight_cosine(float3 reflection, float3 direction)
{
    return dot(reflection, direction);
}

float specular_power(float cosine, float shininess)
{
    float log_cosine = max(log2(max(cosine, 9.9999997473787516355514526367188e-06f)), -3.4028234663852885981170418348452e+38f);
    return exp2(shininess * log_cosine);
}

float highlight_facing(float3 normal, float3 direction)
{
    return 1.0f;
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _256;
    float3 material_specular = specular_color() * view_factor;
    for (int i = 0; i < 3; i++)
    {
        float3 direction = _276_car_scene[5 + i].xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param = dot(normal, direction);
        float3 diffuse = (_276_car_scene[41 + i].xyz * _198_car_material[3].w) * light_facing(param);
        float3 param_1 = diffuse;
        float param_2 = reach;
        light.diffuse += scale_color(param_1, param_2);
        float3 param_3 = reflection;
        float3 param_4 = direction;
        float param_5 = highlight_cosine(param_3, param_4);
        float param_6 = _198_car_material[2].x;
        float3 param_7 = _276_car_scene[44 + i].xyz * material_specular;
        float param_8 = specular_power(param_5, param_6);
        float3 highlight = scale_color(param_7, param_8);
        float3 param_9 = normal;
        float3 param_10 = direction;
        float3 param_11 = highlight;
        float param_12 = highlight_facing(param_9, param_10);
        highlight = scale_color(param_11, param_12);
        float3 param_13 = highlight;
        float param_14 = reach;
        light.specular += scale_color(param_13, param_14);
    }
    float _424;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float3 to_light = _276_car_scene[8 + i_1].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = _276_car_scene[16 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _276_car_scene[32 + i_1];
        float cosine = dot(direction_1, _276_car_scene[24 + i_1].xyz);
        if (cosine > cone.x)
        {
            _424 = 1.0f;
        }
        else
        {
            _424 = (cosine - cone.y) * cone.z;
        }
        float spot = _424;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_15 = dot(normal, direction_1);
            float3 param_16 = _276_car_scene[47 + i_1].xyz * _198_car_material[3].w;
            float param_17 = light_facing(param_15);
            float3 diffuse_1 = scale_color(param_16, param_17);
            float3 param_18 = diffuse_1;
            float param_19 = strength;
            light.diffuse += scale_color(param_18, param_19);
            float3 param_20 = reflection;
            float3 param_21 = direction_1;
            float param_22 = highlight_cosine(param_20, param_21);
            float param_23 = _198_car_material[2].x;
            float3 param_24 = _276_car_scene[55 + i_1].xyz * material_specular;
            float param_25 = specular_power(param_22, param_23);
            float3 highlight_1 = scale_color(param_24, param_25);
            float3 param_26 = normal;
            float3 param_27 = direction_1;
            float3 param_28 = highlight_1;
            float param_29 = highlight_facing(param_26, param_27);
            highlight_1 = scale_color(param_28, param_29);
            float3 param_30 = highlight_1;
            float param_31 = strength;
            light.specular += scale_color(param_30, param_31);
        }
    }
    return light;
}

float4 surface_color()
{
    float4 base = t0.Sample(s0, float3(v_uv01.xy, float(v_layers.x)));
    float4 detail = t1.Sample(s1, float3(v_uv01.zw, float(v_layers.y)));
    float base_alpha = base.w * _198_car_material[5].x;
    float detail_alpha = detail.w * _198_car_material[5].y;
    return float4(lerp(base.xyz, detail.xyz, detail_alpha.xxx), 1.0f - ((1.0f - base_alpha) * (1.0f - detail_alpha)));
}

float times(float a, float b)
{
    float _88;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _88 = 0.0f;
    }
    else
    {
        _88 = a * b;
    }
    return _88;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
}

bool alpha_test(float alpha)
{
    uint function = uint(_198_car_material[6].x) & 7u;
    float reference = _198_car_material[6].y;
    bool _529 = alpha < reference;
    bool _535;
    if (_529)
    {
        _535 = (function & 1u) != 0u;
    }
    else
    {
        _535 = _529;
    }
    bool _548;
    if (!_535)
    {
        bool _541 = alpha == reference;
        bool _547;
        if (_541)
        {
            _547 = (function & 2u) != 0u;
        }
        else
        {
            _547 = _541;
        }
        _548 = _547;
    }
    else
    {
        _548 = _535;
    }
    bool _562;
    if (!_548)
    {
        bool _554 = alpha > reference;
        bool _561;
        if (_554)
        {
            _561 = (function & 4u) != 0u;
        }
        else
        {
            _561 = _554;
        }
        _562 = _561;
    }
    else
    {
        _562 = _548;
    }
    return _562;
}

void frag_main()
{
    float3 position = v_world;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float3 to_eye = normalize(_276_car_scene[4].xyz - position);
    reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 param = normal;
    float3 param_1 = to_eye;
    view_factor = fresnel(param, param_1);
    float shadow = 1.0f;
    float3 param_2 = position;
    float3 param_3 = normal;
    float3 param_4 = reflection;
    float param_5 = shadow;
    float param_6 = view_factor;
    Light light = gather_light(param_2, param_3, param_4, param_5, param_6);
    float4 surface = surface_color();
    float3 lighting = (_276_car_scene[40].xyz + _198_car_material[3].xyz) + light.diffuse;
    float3 param_7 = surface.xyz;
    float3 param_8 = v_color.xyz;
    float3 param_9 = times(param_7, param_8);
    float3 param_10 = lighting;
    float3 _635 = times(param_9, param_10) + light.specular;
    float4 color;
    color.x = _635.x;
    color.y = _635.y;
    color.z = _635.z;
    color.w = surface.w * v_color.w;
    color.w = clamp(color.w, 0.0f, 1.0f);
    if (_276_car_scene[68].x != 0.0f)
    {
        float4 _659 = color;
        float3 _662 = max(_659.xyz, 0.0f.xxx);
        color.x = _662.x;
        color.y = _662.y;
        color.z = _662.z;
    }
    float param_11 = color.w;
    if (!alpha_test(param_11))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_uv01 = stage_input.v_uv01;
    v_layers = stage_input.v_layers;
    v_world = stage_input.v_world;
    v_color = stage_input.v_color;
    v_tangent = stage_input.v_tangent;
    v_uv2 = stage_input.v_uv2;
    v_shadow = stage_input.v_shadow;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_14[] = R"hlsl(struct Light
{
    float3 diffuse;
    float3 specular;
};

static const Light _239 = { 0.0f.xxx, 0.0f.xxx };

cbuffer CarMaterial : register(b3)
{
    float4 _184_car_material[9] : packoffset(c0);
};

cbuffer CarScene : register(b0)
{
    float4 _259_car_scene[69] : packoffset(c0);
};

Texture2DArray<float4> t0 : register(t0);
SamplerState s0 : register(s2);
Texture2DArray<float4> t1 : register(t1);
SamplerState s1 : register(s3);

static float3 v_normal;
static float4 v_uv01;
static uint2 v_layers;
static float3 v_world;
static float4 v_color;
static float4 out_color;
static float4 v_tangent;
static float2 v_uv2;
static float4 v_shadow;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    return normalize(v_normal);
}

float fresnel(float3 normal, float3 to_eye)
{
    return 1.0f;
}

float3 specular_color()
{
    float3 color = _184_car_material[4].xyz * t1.Sample(s1, float3(v_uv01.zw, float(v_layers.y))).xyz;
    return color;
}

float light_facing(float cosine)
{
    return max(cosine, 0.0f);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _106 = color * factor;
    bool3 _109 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_109.x ? 0.0f.xxx.x : _106.x, _109.y ? 0.0f.xxx.y : _106.y, _109.z ? 0.0f.xxx.z : _106.z);
}

float highlight_cosine(float3 reflection, float3 direction)
{
    return dot(reflection, direction);
}

float specular_power(float cosine, float shininess)
{
    float log_cosine = max(log2(max(cosine, 9.9999997473787516355514526367188e-06f)), -3.4028234663852885981170418348452e+38f);
    return exp2(shininess * log_cosine);
}

float highlight_facing(float3 normal, float3 direction)
{
    return 1.0f;
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _239;
    float3 material_specular = specular_color() * view_factor;
    for (int i = 0; i < 3; i++)
    {
        float3 direction = _259_car_scene[5 + i].xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param = dot(normal, direction);
        float3 diffuse = (_259_car_scene[41 + i].xyz * _184_car_material[3].w) * light_facing(param);
        float3 param_1 = diffuse;
        float param_2 = reach;
        light.diffuse += scale_color(param_1, param_2);
        float3 param_3 = reflection;
        float3 param_4 = direction;
        float param_5 = highlight_cosine(param_3, param_4);
        float param_6 = _184_car_material[2].x;
        float3 param_7 = _259_car_scene[44 + i].xyz * material_specular;
        float param_8 = specular_power(param_5, param_6);
        float3 highlight = scale_color(param_7, param_8);
        float3 param_9 = normal;
        float3 param_10 = direction;
        float3 param_11 = highlight;
        float param_12 = highlight_facing(param_9, param_10);
        highlight = scale_color(param_11, param_12);
        float3 param_13 = highlight;
        float param_14 = reach;
        light.specular += scale_color(param_13, param_14);
    }
    float _407;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float3 to_light = _259_car_scene[8 + i_1].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = _259_car_scene[16 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _259_car_scene[32 + i_1];
        float cosine = dot(direction_1, _259_car_scene[24 + i_1].xyz);
        if (cosine > cone.x)
        {
            _407 = 1.0f;
        }
        else
        {
            _407 = (cosine - cone.y) * cone.z;
        }
        float spot = _407;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_15 = dot(normal, direction_1);
            float3 param_16 = _259_car_scene[47 + i_1].xyz * _184_car_material[3].w;
            float param_17 = light_facing(param_15);
            float3 diffuse_1 = scale_color(param_16, param_17);
            float3 param_18 = diffuse_1;
            float param_19 = strength;
            light.diffuse += scale_color(param_18, param_19);
            float3 param_20 = reflection;
            float3 param_21 = direction_1;
            float param_22 = highlight_cosine(param_20, param_21);
            float param_23 = _184_car_material[2].x;
            float3 param_24 = _259_car_scene[55 + i_1].xyz * material_specular;
            float param_25 = specular_power(param_22, param_23);
            float3 highlight_1 = scale_color(param_24, param_25);
            float3 param_26 = normal;
            float3 param_27 = direction_1;
            float3 param_28 = highlight_1;
            float param_29 = highlight_facing(param_26, param_27);
            highlight_1 = scale_color(param_28, param_29);
            float3 param_30 = highlight_1;
            float param_31 = strength;
            light.specular += scale_color(param_30, param_31);
        }
    }
    return light;
}

float4 surface_color()
{
    float4 texel = t0.Sample(s0, float3(v_uv01.xy, float(v_layers.x)));
    return float4(texel.xyz, texel.w * _184_car_material[5].x);
}

float times(float a, float b)
{
    float _88;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _88 = 0.0f;
    }
    else
    {
        _88 = a * b;
    }
    return _88;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
}

bool alpha_test(float alpha)
{
    uint function = uint(_184_car_material[6].x) & 7u;
    float reference = _184_car_material[6].y;
    bool _512 = alpha < reference;
    bool _518;
    if (_512)
    {
        _518 = (function & 1u) != 0u;
    }
    else
    {
        _518 = _512;
    }
    bool _531;
    if (!_518)
    {
        bool _524 = alpha == reference;
        bool _530;
        if (_524)
        {
            _530 = (function & 2u) != 0u;
        }
        else
        {
            _530 = _524;
        }
        _531 = _530;
    }
    else
    {
        _531 = _518;
    }
    bool _545;
    if (!_531)
    {
        bool _537 = alpha > reference;
        bool _544;
        if (_537)
        {
            _544 = (function & 4u) != 0u;
        }
        else
        {
            _544 = _537;
        }
        _545 = _544;
    }
    else
    {
        _545 = _531;
    }
    return _545;
}

void frag_main()
{
    float3 position = v_world;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float3 to_eye = normalize(_259_car_scene[4].xyz - position);
    reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 param = normal;
    float3 param_1 = to_eye;
    view_factor = fresnel(param, param_1);
    float shadow = 1.0f;
    float3 param_2 = position;
    float3 param_3 = normal;
    float3 param_4 = reflection;
    float param_5 = shadow;
    float param_6 = view_factor;
    Light light = gather_light(param_2, param_3, param_4, param_5, param_6);
    float4 surface = surface_color();
    float3 lighting = (_259_car_scene[40].xyz + _184_car_material[3].xyz) + light.diffuse;
    float3 param_7 = surface.xyz;
    float3 param_8 = v_color.xyz;
    float3 param_9 = times(param_7, param_8);
    float3 param_10 = lighting;
    float3 _618 = times(param_9, param_10) + light.specular;
    float4 color;
    color.x = _618.x;
    color.y = _618.y;
    color.z = _618.z;
    color.w = surface.w * v_color.w;
    color.w = clamp(color.w, 0.0f, 1.0f);
    if (_259_car_scene[68].x != 0.0f)
    {
        float4 _642 = color;
        float3 _645 = max(_642.xyz, 0.0f.xxx);
        color.x = _645.x;
        color.y = _645.y;
        color.z = _645.z;
    }
    float param_11 = color.w;
    if (!alpha_test(param_11))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_uv01 = stage_input.v_uv01;
    v_layers = stage_input.v_layers;
    v_world = stage_input.v_world;
    v_color = stage_input.v_color;
    v_tangent = stage_input.v_tangent;
    v_uv2 = stage_input.v_uv2;
    v_shadow = stage_input.v_shadow;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_15[] = R"hlsl(struct Light
{
    float3 diffuse;
    float3 specular;
};

static const Light _239 = { 0.0f.xxx, 0.0f.xxx };

cbuffer CarMaterial : register(b3)
{
    float4 _222_car_material[9] : packoffset(c0);
};

cbuffer CarScene : register(b0)
{
    float4 _259_car_scene[69] : packoffset(c0);
};

Texture2DArray<float4> t0 : register(t0);
SamplerState s0 : register(s1);

static float4 v_uv01;
static uint2 v_layers;
static float4 v_tangent;
static float3 v_normal;
static float3 v_world;
static float4 v_color;
static float4 out_color;
static float2 v_uv2;
static float4 v_shadow;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    float3 bump = (t0.Sample(s0, float3(v_uv01.zw, float(v_layers.x))).xyz * 2.0f) - 1.0f.xxx;
    float3 bitangent = cross(v_tangent.xyz, v_normal) * v_tangent.w;
    return normalize(((v_tangent.xyz * bump.x) + (bitangent * bump.y)) + (v_normal * bump.z));
}

float fresnel(float3 normal, float3 to_eye)
{
    return 1.0f;
}

float3 specular_color()
{
    float3 color = _222_car_material[4].xyz;
    return color;
}

float light_facing(float cosine)
{
    return max(cosine, 0.0f);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _106 = color * factor;
    bool3 _109 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_109.x ? 0.0f.xxx.x : _106.x, _109.y ? 0.0f.xxx.y : _106.y, _109.z ? 0.0f.xxx.z : _106.z);
}

float highlight_cosine(float3 reflection, float3 direction)
{
    return dot(reflection, direction);
}

float specular_power(float cosine, float shininess)
{
    float log_cosine = max(log2(max(cosine, 9.9999997473787516355514526367188e-06f)), -3.4028234663852885981170418348452e+38f);
    return exp2(shininess * log_cosine);
}

float highlight_facing(float3 normal, float3 direction)
{
    return 1.0f;
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _239;
    float3 material_specular = specular_color() * view_factor;
    for (int i = 0; i < 3; i++)
    {
        float3 direction = _259_car_scene[5 + i].xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param = dot(normal, direction);
        float3 diffuse = (_259_car_scene[41 + i].xyz * _222_car_material[3].w) * light_facing(param);
        float3 param_1 = diffuse;
        float param_2 = reach;
        light.diffuse += scale_color(param_1, param_2);
        float3 param_3 = reflection;
        float3 param_4 = direction;
        float param_5 = highlight_cosine(param_3, param_4);
        float param_6 = _222_car_material[2].x;
        float3 param_7 = _259_car_scene[44 + i].xyz * material_specular;
        float param_8 = specular_power(param_5, param_6);
        float3 highlight = scale_color(param_7, param_8);
        float3 param_9 = normal;
        float3 param_10 = direction;
        float3 param_11 = highlight;
        float param_12 = highlight_facing(param_9, param_10);
        highlight = scale_color(param_11, param_12);
        float3 param_13 = highlight;
        float param_14 = reach;
        light.specular += scale_color(param_13, param_14);
    }
    float _410;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float3 to_light = _259_car_scene[8 + i_1].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = _259_car_scene[16 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _259_car_scene[32 + i_1];
        float cosine = dot(direction_1, _259_car_scene[24 + i_1].xyz);
        if (cosine > cone.x)
        {
            _410 = 1.0f;
        }
        else
        {
            _410 = (cosine - cone.y) * cone.z;
        }
        float spot = _410;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_15 = dot(normal, direction_1);
            float3 param_16 = _259_car_scene[47 + i_1].xyz * _222_car_material[3].w;
            float param_17 = light_facing(param_15);
            float3 diffuse_1 = scale_color(param_16, param_17);
            float3 param_18 = diffuse_1;
            float param_19 = strength;
            light.diffuse += scale_color(param_18, param_19);
            float3 param_20 = reflection;
            float3 param_21 = direction_1;
            float param_22 = highlight_cosine(param_20, param_21);
            float param_23 = _222_car_material[2].x;
            float3 param_24 = _259_car_scene[55 + i_1].xyz * material_specular;
            float param_25 = specular_power(param_22, param_23);
            float3 highlight_1 = scale_color(param_24, param_25);
            float3 param_26 = normal;
            float3 param_27 = direction_1;
            float3 param_28 = highlight_1;
            float param_29 = highlight_facing(param_26, param_27);
            highlight_1 = scale_color(param_28, param_29);
            float3 param_30 = highlight_1;
            float param_31 = strength;
            light.specular += scale_color(param_30, param_31);
        }
    }
    return light;
}

float4 surface_color()
{
    return 1.0f.xxxx;
}

float times(float a, float b)
{
    float _88;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _88 = 0.0f;
    }
    else
    {
        _88 = a * b;
    }
    return _88;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
}

bool alpha_test(float alpha)
{
    uint function = uint(_222_car_material[6].x) & 7u;
    float reference = _222_car_material[6].y;
    bool _515 = alpha < reference;
    bool _521;
    if (_515)
    {
        _521 = (function & 1u) != 0u;
    }
    else
    {
        _521 = _515;
    }
    bool _534;
    if (!_521)
    {
        bool _527 = alpha == reference;
        bool _533;
        if (_527)
        {
            _533 = (function & 2u) != 0u;
        }
        else
        {
            _533 = _527;
        }
        _534 = _533;
    }
    else
    {
        _534 = _521;
    }
    bool _548;
    if (!_534)
    {
        bool _540 = alpha > reference;
        bool _547;
        if (_540)
        {
            _547 = (function & 4u) != 0u;
        }
        else
        {
            _547 = _540;
        }
        _548 = _547;
    }
    else
    {
        _548 = _534;
    }
    return _548;
}

void frag_main()
{
    float3 position = v_world;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float3 to_eye = normalize(_259_car_scene[4].xyz - position);
    reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 param = normal;
    float3 param_1 = to_eye;
    view_factor = fresnel(param, param_1);
    float shadow = 1.0f;
    float3 param_2 = position;
    float3 param_3 = normal;
    float3 param_4 = reflection;
    float param_5 = shadow;
    float param_6 = view_factor;
    Light light = gather_light(param_2, param_3, param_4, param_5, param_6);
    float4 surface = surface_color();
    float3 lighting = (_259_car_scene[40].xyz + _222_car_material[3].xyz) + light.diffuse;
    float3 param_7 = surface.xyz;
    float3 param_8 = v_color.xyz;
    float3 param_9 = times(param_7, param_8);
    float3 param_10 = lighting;
    float3 _620 = times(param_9, param_10) + light.specular;
    float4 color;
    color.x = _620.x;
    color.y = _620.y;
    color.z = _620.z;
    color.w = surface.w * v_color.w;
    color.w = clamp(color.w, 0.0f, 1.0f);
    if (_259_car_scene[68].x != 0.0f)
    {
        float4 _643 = color;
        float3 _646 = max(_643.xyz, 0.0f.xxx);
        color.x = _646.x;
        color.y = _646.y;
        color.z = _646.z;
    }
    float param_11 = color.w;
    if (!alpha_test(param_11))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_uv01 = stage_input.v_uv01;
    v_layers = stage_input.v_layers;
    v_tangent = stage_input.v_tangent;
    v_normal = stage_input.v_normal;
    v_world = stage_input.v_world;
    v_color = stage_input.v_color;
    v_uv2 = stage_input.v_uv2;
    v_shadow = stage_input.v_shadow;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_16[] = R"hlsl(struct Light
{
    float3 diffuse;
    float3 specular;
};

static const Light _186 = { 0.0f.xxx, 0.0f.xxx };

cbuffer CarMaterial : register(b3)
{
    float4 _169_car_material[9] : packoffset(c0);
};

cbuffer CarScene : register(b0)
{
    float4 _206_car_scene[69] : packoffset(c0);
};

Texture2DArray<float4> t0 : register(t0);
SamplerState s0 : register(s1);

static float3 v_normal;
static float3 v_world;
static float4 v_color;
static float4 out_color;
static float4 v_tangent;
static float4 v_uv01;
static float2 v_uv2;
static float4 v_shadow;
static uint2 v_layers;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    return normalize(v_normal);
}

float fresnel(float3 normal, float3 to_eye)
{
    return 1.0f;
}

float3 specular_color()
{
    float3 color = _169_car_material[4].xyz;
    return color;
}

float light_facing(float cosine)
{
    return max(cosine, 0.0f);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _110 = color * factor;
    bool3 _113 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_113.x ? 0.0f.xxx.x : _110.x, _113.y ? 0.0f.xxx.y : _110.y, _113.z ? 0.0f.xxx.z : _110.z);
}

float highlight_cosine(float3 reflection, float3 direction)
{
    return dot(reflection, direction);
}

float specular_power(float cosine, float shininess)
{
    float log_cosine = max(log2(max(cosine, 9.9999997473787516355514526367188e-06f)), -3.4028234663852885981170418348452e+38f);
    return exp2(shininess * log_cosine);
}

float highlight_facing(float3 normal, float3 direction)
{
    return 1.0f;
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _186;
    float3 material_specular = specular_color() * view_factor;
    for (int i = 0; i < 3; i++)
    {
        float3 direction = _206_car_scene[5 + i].xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param = dot(normal, direction);
        float3 diffuse = (_206_car_scene[41 + i].xyz * _169_car_material[3].w) * light_facing(param);
        float3 param_1 = diffuse;
        float param_2 = reach;
        light.diffuse += scale_color(param_1, param_2);
        float3 param_3 = reflection;
        float3 param_4 = direction;
        float param_5 = highlight_cosine(param_3, param_4);
        float param_6 = _169_car_material[2].x;
        float3 param_7 = _206_car_scene[44 + i].xyz * material_specular;
        float param_8 = specular_power(param_5, param_6);
        float3 highlight = scale_color(param_7, param_8);
        float3 param_9 = normal;
        float3 param_10 = direction;
        float3 param_11 = highlight;
        float param_12 = highlight_facing(param_9, param_10);
        highlight = scale_color(param_11, param_12);
        float3 param_13 = highlight;
        float param_14 = reach;
        light.specular += scale_color(param_13, param_14);
    }
    float _358;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float3 to_light = _206_car_scene[8 + i_1].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = _206_car_scene[16 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _206_car_scene[32 + i_1];
        float cosine = dot(direction_1, _206_car_scene[24 + i_1].xyz);
        if (cosine > cone.x)
        {
            _358 = 1.0f;
        }
        else
        {
            _358 = (cosine - cone.y) * cone.z;
        }
        float spot = _358;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_15 = dot(normal, direction_1);
            float3 param_16 = _206_car_scene[47 + i_1].xyz * _169_car_material[3].w;
            float param_17 = light_facing(param_15);
            float3 diffuse_1 = scale_color(param_16, param_17);
            float3 param_18 = diffuse_1;
            float param_19 = strength;
            light.diffuse += scale_color(param_18, param_19);
            float3 param_20 = reflection;
            float3 param_21 = direction_1;
            float param_22 = highlight_cosine(param_20, param_21);
            float param_23 = _169_car_material[2].x;
            float3 param_24 = _206_car_scene[55 + i_1].xyz * material_specular;
            float param_25 = specular_power(param_22, param_23);
            float3 highlight_1 = scale_color(param_24, param_25);
            float3 param_26 = normal;
            float3 param_27 = direction_1;
            float3 param_28 = highlight_1;
            float param_29 = highlight_facing(param_26, param_27);
            highlight_1 = scale_color(param_28, param_29);
            float3 param_30 = highlight_1;
            float param_31 = strength;
            light.specular += scale_color(param_30, param_31);
        }
    }
    return light;
}

float4 surface_color()
{
    return 1.0f.xxxx;
}

float times(float a, float b)
{
    float _92;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _92 = 0.0f;
    }
    else
    {
        _92 = a * b;
    }
    return _92;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
}

float3 sphere_reflection(float3 reflection)
{
    float3 view = ((_206_car_scene[0].xyz * reflection.x) + (_206_car_scene[1].xyz * reflection.y)) + (_206_car_scene[2].xyz * reflection.z);
    float3 r = float3(-view.xy, 1.0f - view.z);
    float2 uv = (r.xy / (2.0f * length(r)).xx) + 0.5f.xx;
    return t0.Sample(s0, float3(uv, 0.0f)).xyz;
}

bool alpha_test(float alpha)
{
    uint function = uint(_169_car_material[6].x) & 7u;
    float reference = _169_car_material[6].y;
    bool _526 = alpha < reference;
    bool _532;
    if (_526)
    {
        _532 = (function & 1u) != 0u;
    }
    else
    {
        _532 = _526;
    }
    bool _545;
    if (!_532)
    {
        bool _538 = alpha == reference;
        bool _544;
        if (_538)
        {
            _544 = (function & 2u) != 0u;
        }
        else
        {
            _544 = _538;
        }
        _545 = _544;
    }
    else
    {
        _545 = _532;
    }
    bool _559;
    if (!_545)
    {
        bool _551 = alpha > reference;
        bool _558;
        if (_551)
        {
            _558 = (function & 4u) != 0u;
        }
        else
        {
            _558 = _551;
        }
        _559 = _558;
    }
    else
    {
        _559 = _545;
    }
    return _559;
}

void frag_main()
{
    float3 position = v_world;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float3 to_eye = normalize(_206_car_scene[4].xyz - position);
    reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 param = normal;
    float3 param_1 = to_eye;
    view_factor = fresnel(param, param_1);
    float shadow = 1.0f;
    float3 param_2 = position;
    float3 param_3 = normal;
    float3 param_4 = reflection;
    float param_5 = shadow;
    float param_6 = view_factor;
    Light light = gather_light(param_2, param_3, param_4, param_5, param_6);
    float4 surface = surface_color();
    float3 lighting = (_206_car_scene[40].xyz + _169_car_material[3].xyz) + light.diffuse;
    float3 param_7 = surface.xyz;
    float3 param_8 = v_color.xyz;
    float3 param_9 = times(param_7, param_8);
    float3 param_10 = lighting;
    float3 _632 = times(param_9, param_10) + light.specular;
    float4 color;
    color.x = _632.x;
    color.y = _632.y;
    color.z = _632.z;
    color.w = surface.w * v_color.w;
    color.w = clamp(color.w, 0.0f, 1.0f);
    float strength = _169_car_material[2].y;
    float3 param_11 = reflection;
    float4 _660 = color;
    float3 _662 = _660.xyz + ((sphere_reflection(param_11) * strength) * view_factor);
    color.x = _662.x;
    color.y = _662.y;
    color.z = _662.z;
    if (_206_car_scene[68].x != 0.0f)
    {
        float4 _675 = color;
        float3 _678 = max(_675.xyz, 0.0f.xxx);
        color.x = _678.x;
        color.y = _678.y;
        color.z = _678.z;
    }
    float param_12 = color.w;
    if (!alpha_test(param_12))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_world = stage_input.v_world;
    v_color = stage_input.v_color;
    v_tangent = stage_input.v_tangent;
    v_uv01 = stage_input.v_uv01;
    v_uv2 = stage_input.v_uv2;
    v_shadow = stage_input.v_shadow;
    v_layers = stage_input.v_layers;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_17[] = R"hlsl(struct Light
{
    float3 diffuse;
    float3 specular;
};

static const Light _227 = { 0.0f.xxx, 0.0f.xxx };

cbuffer CarMaterial : register(b3)
{
    float4 _188_car_material[9] : packoffset(c0);
};

cbuffer CarScene : register(b0)
{
    float4 _247_car_scene[69] : packoffset(c0);
};

Texture2DArray<float4> t0 : register(t0);
SamplerState s0 : register(s2);
Texture2DArray<float4> t1 : register(t1);
SamplerState s1 : register(s3);

static float3 v_normal;
static float4 v_uv01;
static uint2 v_layers;
static float3 v_world;
static float4 v_color;
static float4 out_color;
static float4 v_tangent;
static float2 v_uv2;
static float4 v_shadow;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    return normalize(v_normal);
}

float fresnel(float3 normal, float3 to_eye)
{
    return 1.0f;
}

float3 specular_color()
{
    float3 color = _188_car_material[4].xyz;
    return color;
}

float light_facing(float cosine)
{
    return max(cosine, 0.0f);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _110 = color * factor;
    bool3 _113 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_113.x ? 0.0f.xxx.x : _110.x, _113.y ? 0.0f.xxx.y : _110.y, _113.z ? 0.0f.xxx.z : _110.z);
}

float highlight_cosine(float3 reflection, float3 direction)
{
    return dot(reflection, direction);
}

float specular_power(float cosine, float shininess)
{
    float log_cosine = max(log2(max(cosine, 9.9999997473787516355514526367188e-06f)), -3.4028234663852885981170418348452e+38f);
    return exp2(shininess * log_cosine);
}

float highlight_facing(float3 normal, float3 direction)
{
    return 1.0f;
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _227;
    float3 material_specular = specular_color() * view_factor;
    for (int i = 0; i < 3; i++)
    {
        float3 direction = _247_car_scene[5 + i].xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param = dot(normal, direction);
        float3 diffuse = (_247_car_scene[41 + i].xyz * _188_car_material[3].w) * light_facing(param);
        float3 param_1 = diffuse;
        float param_2 = reach;
        light.diffuse += scale_color(param_1, param_2);
        float3 param_3 = reflection;
        float3 param_4 = direction;
        float param_5 = highlight_cosine(param_3, param_4);
        float param_6 = _188_car_material[2].x;
        float3 param_7 = _247_car_scene[44 + i].xyz * material_specular;
        float param_8 = specular_power(param_5, param_6);
        float3 highlight = scale_color(param_7, param_8);
        float3 param_9 = normal;
        float3 param_10 = direction;
        float3 param_11 = highlight;
        float param_12 = highlight_facing(param_9, param_10);
        highlight = scale_color(param_11, param_12);
        float3 param_13 = highlight;
        float param_14 = reach;
        light.specular += scale_color(param_13, param_14);
    }
    float _395;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float3 to_light = _247_car_scene[8 + i_1].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = _247_car_scene[16 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _247_car_scene[32 + i_1];
        float cosine = dot(direction_1, _247_car_scene[24 + i_1].xyz);
        if (cosine > cone.x)
        {
            _395 = 1.0f;
        }
        else
        {
            _395 = (cosine - cone.y) * cone.z;
        }
        float spot = _395;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_15 = dot(normal, direction_1);
            float3 param_16 = _247_car_scene[47 + i_1].xyz * _188_car_material[3].w;
            float param_17 = light_facing(param_15);
            float3 diffuse_1 = scale_color(param_16, param_17);
            float3 param_18 = diffuse_1;
            float param_19 = strength;
            light.diffuse += scale_color(param_18, param_19);
            float3 param_20 = reflection;
            float3 param_21 = direction_1;
            float param_22 = highlight_cosine(param_20, param_21);
            float param_23 = _188_car_material[2].x;
            float3 param_24 = _247_car_scene[55 + i_1].xyz * material_specular;
            float param_25 = specular_power(param_22, param_23);
            float3 highlight_1 = scale_color(param_24, param_25);
            float3 param_26 = normal;
            float3 param_27 = direction_1;
            float3 param_28 = highlight_1;
            float param_29 = highlight_facing(param_26, param_27);
            highlight_1 = scale_color(param_28, param_29);
            float3 param_30 = highlight_1;
            float param_31 = strength;
            light.specular += scale_color(param_30, param_31);
        }
    }
    return light;
}

float4 surface_color()
{
    float4 texel = t0.Sample(s0, float3(v_uv01.xy, float(v_layers.x)));
    return float4(texel.xyz, texel.w * _188_car_material[5].x);
}

float times(float a, float b)
{
    float _92;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _92 = 0.0f;
    }
    else
    {
        _92 = a * b;
    }
    return _92;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
}

float3 sphere_reflection(float3 reflection)
{
    float3 view = ((_247_car_scene[0].xyz * reflection.x) + (_247_car_scene[1].xyz * reflection.y)) + (_247_car_scene[2].xyz * reflection.z);
    float3 r = float3(-view.xy, 1.0f - view.z);
    float2 uv = (r.xy / (2.0f * length(r)).xx) + 0.5f.xx;
    return t1.Sample(s1, float3(uv, 0.0f)).xyz;
}

bool alpha_test(float alpha)
{
    uint function = uint(_188_car_material[6].x) & 7u;
    float reference = _188_car_material[6].y;
    bool _557 = alpha < reference;
    bool _563;
    if (_557)
    {
        _563 = (function & 1u) != 0u;
    }
    else
    {
        _563 = _557;
    }
    bool _576;
    if (!_563)
    {
        bool _569 = alpha == reference;
        bool _575;
        if (_569)
        {
            _575 = (function & 2u) != 0u;
        }
        else
        {
            _575 = _569;
        }
        _576 = _575;
    }
    else
    {
        _576 = _563;
    }
    bool _590;
    if (!_576)
    {
        bool _582 = alpha > reference;
        bool _589;
        if (_582)
        {
            _589 = (function & 4u) != 0u;
        }
        else
        {
            _589 = _582;
        }
        _590 = _589;
    }
    else
    {
        _590 = _576;
    }
    return _590;
}

void frag_main()
{
    float3 position = v_world;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float3 to_eye = normalize(_247_car_scene[4].xyz - position);
    reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 param = normal;
    float3 param_1 = to_eye;
    view_factor = fresnel(param, param_1);
    float shadow = 1.0f;
    float3 param_2 = position;
    float3 param_3 = normal;
    float3 param_4 = reflection;
    float param_5 = shadow;
    float param_6 = view_factor;
    Light light = gather_light(param_2, param_3, param_4, param_5, param_6);
    float4 surface = surface_color();
    float3 lighting = (_247_car_scene[40].xyz + _188_car_material[3].xyz) + light.diffuse;
    float3 param_7 = surface.xyz;
    float3 param_8 = v_color.xyz;
    float3 param_9 = times(param_7, param_8);
    float3 param_10 = lighting;
    float3 _662 = times(param_9, param_10) + light.specular;
    float4 color;
    color.x = _662.x;
    color.y = _662.y;
    color.z = _662.z;
    color.w = surface.w * v_color.w;
    color.w = clamp(color.w, 0.0f, 1.0f);
    float strength = _188_car_material[2].y;
    float3 param_11 = reflection;
    float4 _690 = color;
    float3 _692 = _690.xyz + ((sphere_reflection(param_11) * strength) * view_factor);
    color.x = _692.x;
    color.y = _692.y;
    color.z = _692.z;
    if (_247_car_scene[68].x != 0.0f)
    {
        float4 _705 = color;
        float3 _708 = max(_705.xyz, 0.0f.xxx);
        color.x = _708.x;
        color.y = _708.y;
        color.z = _708.z;
    }
    float param_12 = color.w;
    if (!alpha_test(param_12))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_uv01 = stage_input.v_uv01;
    v_layers = stage_input.v_layers;
    v_world = stage_input.v_world;
    v_color = stage_input.v_color;
    v_tangent = stage_input.v_tangent;
    v_uv2 = stage_input.v_uv2;
    v_shadow = stage_input.v_shadow;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_18[] = R"hlsl(struct Light
{
    float3 diffuse;
    float3 specular;
};

static const Light _182 = { 0.0f.xxx, 0.0f.xxx };

cbuffer CarMaterial : register(b3)
{
    float4 _165_car_material[9] : packoffset(c0);
};

cbuffer CarScene : register(b0)
{
    float4 _202_car_scene[69] : packoffset(c0);
};

TextureCube<float4> t0 : register(t0);
SamplerState s0 : register(s1);

static float3 v_normal;
static float3 v_world;
static float4 v_color;
static float4 out_color;
static float4 v_tangent;
static float4 v_uv01;
static float2 v_uv2;
static float4 v_shadow;
static uint2 v_layers;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    return normalize(v_normal);
}

float fresnel(float3 normal, float3 to_eye)
{
    return 1.0f;
}

float3 specular_color()
{
    float3 color = _165_car_material[4].xyz;
    return color;
}

float light_facing(float cosine)
{
    return max(cosine, 0.0f);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _106 = color * factor;
    bool3 _109 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_109.x ? 0.0f.xxx.x : _106.x, _109.y ? 0.0f.xxx.y : _106.y, _109.z ? 0.0f.xxx.z : _106.z);
}

float highlight_cosine(float3 reflection, float3 direction)
{
    return dot(reflection, direction);
}

float specular_power(float cosine, float shininess)
{
    float log_cosine = max(log2(max(cosine, 9.9999997473787516355514526367188e-06f)), -3.4028234663852885981170418348452e+38f);
    return exp2(shininess * log_cosine);
}

float highlight_facing(float3 normal, float3 direction)
{
    return 1.0f;
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _182;
    float3 material_specular = specular_color() * view_factor;
    for (int i = 0; i < 3; i++)
    {
        float3 direction = _202_car_scene[5 + i].xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param = dot(normal, direction);
        float3 diffuse = (_202_car_scene[41 + i].xyz * _165_car_material[3].w) * light_facing(param);
        float3 param_1 = diffuse;
        float param_2 = reach;
        light.diffuse += scale_color(param_1, param_2);
        float3 param_3 = reflection;
        float3 param_4 = direction;
        float param_5 = highlight_cosine(param_3, param_4);
        float param_6 = _165_car_material[2].x;
        float3 param_7 = _202_car_scene[44 + i].xyz * material_specular;
        float param_8 = specular_power(param_5, param_6);
        float3 highlight = scale_color(param_7, param_8);
        float3 param_9 = normal;
        float3 param_10 = direction;
        float3 param_11 = highlight;
        float param_12 = highlight_facing(param_9, param_10);
        highlight = scale_color(param_11, param_12);
        float3 param_13 = highlight;
        float param_14 = reach;
        light.specular += scale_color(param_13, param_14);
    }
    float _354;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float3 to_light = _202_car_scene[8 + i_1].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = _202_car_scene[16 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _202_car_scene[32 + i_1];
        float cosine = dot(direction_1, _202_car_scene[24 + i_1].xyz);
        if (cosine > cone.x)
        {
            _354 = 1.0f;
        }
        else
        {
            _354 = (cosine - cone.y) * cone.z;
        }
        float spot = _354;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_15 = dot(normal, direction_1);
            float3 param_16 = _202_car_scene[47 + i_1].xyz * _165_car_material[3].w;
            float param_17 = light_facing(param_15);
            float3 diffuse_1 = scale_color(param_16, param_17);
            float3 param_18 = diffuse_1;
            float param_19 = strength;
            light.diffuse += scale_color(param_18, param_19);
            float3 param_20 = reflection;
            float3 param_21 = direction_1;
            float param_22 = highlight_cosine(param_20, param_21);
            float param_23 = _165_car_material[2].x;
            float3 param_24 = _202_car_scene[55 + i_1].xyz * material_specular;
            float param_25 = specular_power(param_22, param_23);
            float3 highlight_1 = scale_color(param_24, param_25);
            float3 param_26 = normal;
            float3 param_27 = direction_1;
            float3 param_28 = highlight_1;
            float param_29 = highlight_facing(param_26, param_27);
            highlight_1 = scale_color(param_28, param_29);
            float3 param_30 = highlight_1;
            float param_31 = strength;
            light.specular += scale_color(param_30, param_31);
        }
    }
    return light;
}

float4 surface_color()
{
    return 1.0f.xxxx;
}

float times(float a, float b)
{
    float _88;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _88 = 0.0f;
    }
    else
    {
        _88 = a * b;
    }
    return _88;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
}

bool alpha_test(float alpha)
{
    uint function = uint(_165_car_material[6].x) & 7u;
    float reference = _165_car_material[6].y;
    bool _459 = alpha < reference;
    bool _465;
    if (_459)
    {
        _465 = (function & 1u) != 0u;
    }
    else
    {
        _465 = _459;
    }
    bool _478;
    if (!_465)
    {
        bool _471 = alpha == reference;
        bool _477;
        if (_471)
        {
            _477 = (function & 2u) != 0u;
        }
        else
        {
            _477 = _471;
        }
        _478 = _477;
    }
    else
    {
        _478 = _465;
    }
    bool _492;
    if (!_478)
    {
        bool _484 = alpha > reference;
        bool _491;
        if (_484)
        {
            _491 = (function & 4u) != 0u;
        }
        else
        {
            _491 = _484;
        }
        _492 = _491;
    }
    else
    {
        _492 = _478;
    }
    return _492;
}

void frag_main()
{
    float3 position = v_world;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float3 to_eye = normalize(_202_car_scene[4].xyz - position);
    reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 param = normal;
    float3 param_1 = to_eye;
    view_factor = fresnel(param, param_1);
    float shadow = 1.0f;
    float3 param_2 = position;
    float3 param_3 = normal;
    float3 param_4 = reflection;
    float param_5 = shadow;
    float param_6 = view_factor;
    Light light = gather_light(param_2, param_3, param_4, param_5, param_6);
    float4 surface = surface_color();
    float3 lighting = (_202_car_scene[40].xyz + _165_car_material[3].xyz) + light.diffuse;
    float3 param_7 = surface.xyz;
    float3 param_8 = v_color.xyz;
    float3 param_9 = times(param_7, param_8);
    float3 param_10 = lighting;
    float3 _566 = times(param_9, param_10) + light.specular;
    float4 color;
    color.x = _566.x;
    color.y = _566.y;
    color.z = _566.z;
    color.w = surface.w * v_color.w;
    color.w = clamp(color.w, 0.0f, 1.0f);
    float4 _600 = color;
    float3 _602 = _600.xyz + (t0.Sample(s0, reflection).xyz * _165_car_material[2].y);
    color.x = _602.x;
    color.y = _602.y;
    color.z = _602.z;
    if (_202_car_scene[68].x != 0.0f)
    {
        float4 _615 = color;
        float3 _618 = max(_615.xyz, 0.0f.xxx);
        color.x = _618.x;
        color.y = _618.y;
        color.z = _618.z;
    }
    float param_11 = color.w;
    if (!alpha_test(param_11))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_world = stage_input.v_world;
    v_color = stage_input.v_color;
    v_tangent = stage_input.v_tangent;
    v_uv01 = stage_input.v_uv01;
    v_uv2 = stage_input.v_uv2;
    v_shadow = stage_input.v_shadow;
    v_layers = stage_input.v_layers;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_19[] = R"hlsl(struct Light
{
    float3 diffuse;
    float3 specular;
};

static const Light _223 = { 0.0f.xxx, 0.0f.xxx };

cbuffer CarMaterial : register(b3)
{
    float4 _184_car_material[9] : packoffset(c0);
};

cbuffer CarScene : register(b0)
{
    float4 _243_car_scene[69] : packoffset(c0);
};

Texture2DArray<float4> t0 : register(t0);
SamplerState s0 : register(s2);
TextureCube<float4> t1 : register(t1);
SamplerState s1 : register(s3);

static float3 v_normal;
static float4 v_uv01;
static uint2 v_layers;
static float3 v_world;
static float4 v_color;
static float4 out_color;
static float4 v_tangent;
static float2 v_uv2;
static float4 v_shadow;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    return normalize(v_normal);
}

float fresnel(float3 normal, float3 to_eye)
{
    return 1.0f;
}

float3 specular_color()
{
    float3 color = _184_car_material[4].xyz;
    return color;
}

float light_facing(float cosine)
{
    return max(cosine, 0.0f);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _106 = color * factor;
    bool3 _109 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_109.x ? 0.0f.xxx.x : _106.x, _109.y ? 0.0f.xxx.y : _106.y, _109.z ? 0.0f.xxx.z : _106.z);
}

float highlight_cosine(float3 reflection, float3 direction)
{
    return dot(reflection, direction);
}

float specular_power(float cosine, float shininess)
{
    float log_cosine = max(log2(max(cosine, 9.9999997473787516355514526367188e-06f)), -3.4028234663852885981170418348452e+38f);
    return exp2(shininess * log_cosine);
}

float highlight_facing(float3 normal, float3 direction)
{
    return 1.0f;
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _223;
    float3 material_specular = specular_color() * view_factor;
    for (int i = 0; i < 3; i++)
    {
        float3 direction = _243_car_scene[5 + i].xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param = dot(normal, direction);
        float3 diffuse = (_243_car_scene[41 + i].xyz * _184_car_material[3].w) * light_facing(param);
        float3 param_1 = diffuse;
        float param_2 = reach;
        light.diffuse += scale_color(param_1, param_2);
        float3 param_3 = reflection;
        float3 param_4 = direction;
        float param_5 = highlight_cosine(param_3, param_4);
        float param_6 = _184_car_material[2].x;
        float3 param_7 = _243_car_scene[44 + i].xyz * material_specular;
        float param_8 = specular_power(param_5, param_6);
        float3 highlight = scale_color(param_7, param_8);
        float3 param_9 = normal;
        float3 param_10 = direction;
        float3 param_11 = highlight;
        float param_12 = highlight_facing(param_9, param_10);
        highlight = scale_color(param_11, param_12);
        float3 param_13 = highlight;
        float param_14 = reach;
        light.specular += scale_color(param_13, param_14);
    }
    float _391;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float3 to_light = _243_car_scene[8 + i_1].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = _243_car_scene[16 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _243_car_scene[32 + i_1];
        float cosine = dot(direction_1, _243_car_scene[24 + i_1].xyz);
        if (cosine > cone.x)
        {
            _391 = 1.0f;
        }
        else
        {
            _391 = (cosine - cone.y) * cone.z;
        }
        float spot = _391;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_15 = dot(normal, direction_1);
            float3 param_16 = _243_car_scene[47 + i_1].xyz * _184_car_material[3].w;
            float param_17 = light_facing(param_15);
            float3 diffuse_1 = scale_color(param_16, param_17);
            float3 param_18 = diffuse_1;
            float param_19 = strength;
            light.diffuse += scale_color(param_18, param_19);
            float3 param_20 = reflection;
            float3 param_21 = direction_1;
            float param_22 = highlight_cosine(param_20, param_21);
            float param_23 = _184_car_material[2].x;
            float3 param_24 = _243_car_scene[55 + i_1].xyz * material_specular;
            float param_25 = specular_power(param_22, param_23);
            float3 highlight_1 = scale_color(param_24, param_25);
            float3 param_26 = normal;
            float3 param_27 = direction_1;
            float3 param_28 = highlight_1;
            float param_29 = highlight_facing(param_26, param_27);
            highlight_1 = scale_color(param_28, param_29);
            float3 param_30 = highlight_1;
            float param_31 = strength;
            light.specular += scale_color(param_30, param_31);
        }
    }
    return light;
}

float4 surface_color()
{
    float4 texel = t0.Sample(s0, float3(v_uv01.xy, float(v_layers.x)));
    return float4(texel.xyz, texel.w * _184_car_material[5].x);
}

float times(float a, float b)
{
    float _88;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _88 = 0.0f;
    }
    else
    {
        _88 = a * b;
    }
    return _88;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
}

bool alpha_test(float alpha)
{
    uint function = uint(_184_car_material[6].x) & 7u;
    float reference = _184_car_material[6].y;
    bool _496 = alpha < reference;
    bool _502;
    if (_496)
    {
        _502 = (function & 1u) != 0u;
    }
    else
    {
        _502 = _496;
    }
    bool _515;
    if (!_502)
    {
        bool _508 = alpha == reference;
        bool _514;
        if (_508)
        {
            _514 = (function & 2u) != 0u;
        }
        else
        {
            _514 = _508;
        }
        _515 = _514;
    }
    else
    {
        _515 = _502;
    }
    bool _529;
    if (!_515)
    {
        bool _521 = alpha > reference;
        bool _528;
        if (_521)
        {
            _528 = (function & 4u) != 0u;
        }
        else
        {
            _528 = _521;
        }
        _529 = _528;
    }
    else
    {
        _529 = _515;
    }
    return _529;
}

void frag_main()
{
    float3 position = v_world;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float3 to_eye = normalize(_243_car_scene[4].xyz - position);
    reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 param = normal;
    float3 param_1 = to_eye;
    view_factor = fresnel(param, param_1);
    float shadow = 1.0f;
    float3 param_2 = position;
    float3 param_3 = normal;
    float3 param_4 = reflection;
    float param_5 = shadow;
    float param_6 = view_factor;
    Light light = gather_light(param_2, param_3, param_4, param_5, param_6);
    float4 surface = surface_color();
    float3 lighting = (_243_car_scene[40].xyz + _184_car_material[3].xyz) + light.diffuse;
    float3 param_7 = surface.xyz;
    float3 param_8 = v_color.xyz;
    float3 param_9 = times(param_7, param_8);
    float3 param_10 = lighting;
    float3 _602 = times(param_9, param_10) + light.specular;
    float4 color;
    color.x = _602.x;
    color.y = _602.y;
    color.z = _602.z;
    color.w = surface.w * v_color.w;
    color.w = clamp(color.w, 0.0f, 1.0f);
    float4 _634 = color;
    float3 _636 = _634.xyz + (t1.Sample(s1, reflection).xyz * _184_car_material[2].y);
    color.x = _636.x;
    color.y = _636.y;
    color.z = _636.z;
    if (_243_car_scene[68].x != 0.0f)
    {
        float4 _649 = color;
        float3 _652 = max(_649.xyz, 0.0f.xxx);
        color.x = _652.x;
        color.y = _652.y;
        color.z = _652.z;
    }
    float param_11 = color.w;
    if (!alpha_test(param_11))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_uv01 = stage_input.v_uv01;
    v_layers = stage_input.v_layers;
    v_world = stage_input.v_world;
    v_color = stage_input.v_color;
    v_tangent = stage_input.v_tangent;
    v_uv2 = stage_input.v_uv2;
    v_shadow = stage_input.v_shadow;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_2[] = R"hlsl(struct Light
{
    float3 diffuse;
    float3 specular;
};

static const Light _172 = { 0.0f.xxx, 0.0f.xxx };

cbuffer CarMaterial : register(b3)
{
    float4 _152_car_material[9] : packoffset(c0);
};

cbuffer CarScene : register(b0)
{
    float4 _188_car_scene[69] : packoffset(c0);
};

Texture2DArray<float4> t0 : register(t0);
SamplerState s0 : register(s1);

static float3 v_normal;
static float4 v_uv01;
static uint2 v_layers;
static float3 v_world;
static float4 v_color;
static float4 out_color;
static float4 v_tangent;
static float2 v_uv2;
static float4 v_shadow;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    return normalize(v_normal);
}

float light_facing(float cosine)
{
    return max(cosine, 0.0f);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _74 = color * factor;
    bool3 _77 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_77.x ? 0.0f.xxx.x : _74.x, _77.y ? 0.0f.xxx.y : _74.y, _77.z ? 0.0f.xxx.z : _74.z);
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _172;
    for (int i = 0; i < 3; i++)
    {
        float3 direction = _188_car_scene[5 + i].xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param = dot(normal, direction);
        float3 diffuse = (_188_car_scene[41 + i].xyz * _152_car_material[3].w) * light_facing(param);
        float3 param_1 = diffuse;
        float param_2 = reach;
        light.diffuse += scale_color(param_1, param_2);
    }
    float _298;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float3 to_light = _188_car_scene[8 + i_1].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = _188_car_scene[16 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _188_car_scene[32 + i_1];
        float cosine = dot(direction_1, _188_car_scene[24 + i_1].xyz);
        if (cosine > cone.x)
        {
            _298 = 1.0f;
        }
        else
        {
            _298 = (cosine - cone.y) * cone.z;
        }
        float spot = _298;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_3 = dot(normal, direction_1);
            float3 param_4 = _188_car_scene[47 + i_1].xyz * _152_car_material[3].w;
            float param_5 = light_facing(param_3);
            float3 diffuse_1 = scale_color(param_4, param_5);
            float3 param_6 = diffuse_1;
            float param_7 = strength;
            light.diffuse += scale_color(param_6, param_7);
        }
    }
    return light;
}

float4 surface_color()
{
    float4 texel = t0.Sample(s0, float3(v_uv01.xy, float(v_layers.x)));
    return float4(texel.xyz, texel.w * _152_car_material[5].x);
}

float times(float a, float b)
{
    float _56;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _56 = 0.0f;
    }
    else
    {
        _56 = a * b;
    }
    return _56;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
}

bool alpha_test(float alpha)
{
    uint function = uint(_152_car_material[6].x) & 7u;
    float reference = _152_car_material[6].y;
    bool _363 = alpha < reference;
    bool _369;
    if (_363)
    {
        _369 = (function & 1u) != 0u;
    }
    else
    {
        _369 = _363;
    }
    bool _382;
    if (!_369)
    {
        bool _375 = alpha == reference;
        bool _381;
        if (_375)
        {
            _381 = (function & 2u) != 0u;
        }
        else
        {
            _381 = _375;
        }
        _382 = _381;
    }
    else
    {
        _382 = _369;
    }
    bool _396;
    if (!_382)
    {
        bool _388 = alpha > reference;
        bool _395;
        if (_388)
        {
            _395 = (function & 4u) != 0u;
        }
        else
        {
            _395 = _388;
        }
        _396 = _395;
    }
    else
    {
        _396 = _382;
    }
    return _396;
}

void frag_main()
{
    float3 position = v_world;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float shadow = 1.0f;
    float3 param = position;
    float3 param_1 = normal;
    float3 param_2 = reflection;
    float param_3 = shadow;
    float param_4 = view_factor;
    Light light = gather_light(param, param_1, param_2, param_3, param_4);
    float4 surface = surface_color();
    float3 lighting = (_188_car_scene[40].xyz + _152_car_material[3].xyz) + light.diffuse;
    float3 param_5 = surface.xyz;
    float3 param_6 = v_color.xyz;
    float3 param_7 = times(param_5, param_6);
    float3 param_8 = lighting;
    float3 _448 = times(param_7, param_8) + light.specular;
    float4 color;
    color.x = _448.x;
    color.y = _448.y;
    color.z = _448.z;
    color.w = surface.w * v_color.w;
    color.w = clamp(color.w, 0.0f, 1.0f);
    float param_9 = color.w;
    if (!alpha_test(param_9))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_uv01 = stage_input.v_uv01;
    v_layers = stage_input.v_layers;
    v_world = stage_input.v_world;
    v_color = stage_input.v_color;
    v_tangent = stage_input.v_tangent;
    v_uv2 = stage_input.v_uv2;
    v_shadow = stage_input.v_shadow;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_20[] = R"hlsl(struct Light
{
    float3 diffuse;
    float3 specular;
};

static const Light _215 = { 0.0f.xxx, 0.0f.xxx };

cbuffer CarMaterial : register(b3)
{
    float4 _176_car_material[9] : packoffset(c0);
};

cbuffer CarScene : register(b0)
{
    float4 _235_car_scene[69] : packoffset(c0);
};

Texture2DArray<float4> t0 : register(t0);
SamplerState s0 : register(s2);
TextureCube<float4> t1 : register(t1);
SamplerState s1 : register(s3);

static float3 v_normal;
static float2 v_uv2;
static float3 v_world;
static float4 v_color;
static float4 out_color;
static float4 v_tangent;
static float4 v_uv01;
static float4 v_shadow;
static uint2 v_layers;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    return normalize(v_normal);
}

float fresnel(float3 normal, float3 to_eye)
{
    return 1.0f;
}

float3 specular_color()
{
    float3 color = _176_car_material[4].xyz;
    return color;
}

float light_facing(float cosine)
{
    return max(cosine, 0.0f);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _106 = color * factor;
    bool3 _109 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_109.x ? 0.0f.xxx.x : _106.x, _109.y ? 0.0f.xxx.y : _106.y, _109.z ? 0.0f.xxx.z : _106.z);
}

float highlight_cosine(float3 reflection, float3 direction)
{
    return dot(reflection, direction);
}

float specular_power(float cosine, float shininess)
{
    float log_cosine = max(log2(max(cosine, 9.9999997473787516355514526367188e-06f)), -3.4028234663852885981170418348452e+38f);
    return exp2(shininess * log_cosine);
}

float highlight_facing(float3 normal, float3 direction)
{
    return 1.0f;
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _215;
    float3 material_specular = specular_color() * view_factor;
    for (int i = 0; i < 3; i++)
    {
        float3 direction = _235_car_scene[5 + i].xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param = dot(normal, direction);
        float3 diffuse = (_235_car_scene[41 + i].xyz * _176_car_material[3].w) * light_facing(param);
        float3 param_1 = diffuse;
        float param_2 = reach;
        light.diffuse += scale_color(param_1, param_2);
        float3 param_3 = reflection;
        float3 param_4 = direction;
        float param_5 = highlight_cosine(param_3, param_4);
        float param_6 = _176_car_material[2].x;
        float3 param_7 = _235_car_scene[44 + i].xyz * material_specular;
        float param_8 = specular_power(param_5, param_6);
        float3 highlight = scale_color(param_7, param_8);
        float3 param_9 = normal;
        float3 param_10 = direction;
        float3 param_11 = highlight;
        float param_12 = highlight_facing(param_9, param_10);
        highlight = scale_color(param_11, param_12);
        float3 param_13 = highlight;
        float param_14 = reach;
        light.specular += scale_color(param_13, param_14);
    }
    float _383;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float3 to_light = _235_car_scene[8 + i_1].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = _235_car_scene[16 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _235_car_scene[32 + i_1];
        float cosine = dot(direction_1, _235_car_scene[24 + i_1].xyz);
        if (cosine > cone.x)
        {
            _383 = 1.0f;
        }
        else
        {
            _383 = (cosine - cone.y) * cone.z;
        }
        float spot = _383;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_15 = dot(normal, direction_1);
            float3 param_16 = _235_car_scene[47 + i_1].xyz * _176_car_material[3].w;
            float param_17 = light_facing(param_15);
            float3 diffuse_1 = scale_color(param_16, param_17);
            float3 param_18 = diffuse_1;
            float param_19 = strength;
            light.diffuse += scale_color(param_18, param_19);
            float3 param_20 = reflection;
            float3 param_21 = direction_1;
            float param_22 = highlight_cosine(param_20, param_21);
            float param_23 = _176_car_material[2].x;
            float3 param_24 = _235_car_scene[55 + i_1].xyz * material_specular;
            float param_25 = specular_power(param_22, param_23);
            float3 highlight_1 = scale_color(param_24, param_25);
            float3 param_26 = normal;
            float3 param_27 = direction_1;
            float3 param_28 = highlight_1;
            float param_29 = highlight_facing(param_26, param_27);
            highlight_1 = scale_color(param_28, param_29);
            float3 param_30 = highlight_1;
            float param_31 = strength;
            light.specular += scale_color(param_30, param_31);
        }
    }
    return light;
}

float4 surface_color()
{
    float4 texel = t0.Sample(s0, float3(v_uv2, 0.0f));
    return float4(texel.xyz, texel.w * _176_car_material[5].z);
}

float times(float a, float b)
{
    float _88;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _88 = 0.0f;
    }
    else
    {
        _88 = a * b;
    }
    return _88;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
}

bool alpha_test(float alpha)
{
    uint function = uint(_176_car_material[6].x) & 7u;
    float reference = _176_car_material[6].y;
    bool _488 = alpha < reference;
    bool _494;
    if (_488)
    {
        _494 = (function & 1u) != 0u;
    }
    else
    {
        _494 = _488;
    }
    bool _507;
    if (!_494)
    {
        bool _500 = alpha == reference;
        bool _506;
        if (_500)
        {
            _506 = (function & 2u) != 0u;
        }
        else
        {
            _506 = _500;
        }
        _507 = _506;
    }
    else
    {
        _507 = _494;
    }
    bool _521;
    if (!_507)
    {
        bool _513 = alpha > reference;
        bool _520;
        if (_513)
        {
            _520 = (function & 4u) != 0u;
        }
        else
        {
            _520 = _513;
        }
        _521 = _520;
    }
    else
    {
        _521 = _507;
    }
    return _521;
}

void frag_main()
{
    float3 position = v_world;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float3 to_eye = normalize(_235_car_scene[4].xyz - position);
    reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 param = normal;
    float3 param_1 = to_eye;
    view_factor = fresnel(param, param_1);
    float shadow = 1.0f;
    float3 param_2 = position;
    float3 param_3 = normal;
    float3 param_4 = reflection;
    float param_5 = shadow;
    float param_6 = view_factor;
    Light light = gather_light(param_2, param_3, param_4, param_5, param_6);
    float4 surface = surface_color();
    float3 lighting = (_235_car_scene[40].xyz + _176_car_material[3].xyz) + light.diffuse;
    float3 param_7 = surface.xyz;
    float3 param_8 = v_color.xyz;
    float3 param_9 = times(param_7, param_8);
    float3 param_10 = lighting;
    float3 _595 = times(param_9, param_10) + light.specular;
    float4 color;
    color.x = _595.x;
    color.y = _595.y;
    color.z = _595.z;
    color.w = surface.w * v_color.w;
    color.w = clamp(color.w, 0.0f, 1.0f);
    float4 _627 = color;
    float3 _629 = _627.xyz + (t1.Sample(s1, reflection).xyz * _176_car_material[2].y);
    color.x = _629.x;
    color.y = _629.y;
    color.z = _629.z;
    if (_235_car_scene[68].x != 0.0f)
    {
        float4 _642 = color;
        float3 _645 = max(_642.xyz, 0.0f.xxx);
        color.x = _645.x;
        color.y = _645.y;
        color.z = _645.z;
    }
    float param_11 = color.w;
    if (!alpha_test(param_11))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_uv2 = stage_input.v_uv2;
    v_world = stage_input.v_world;
    v_color = stage_input.v_color;
    v_tangent = stage_input.v_tangent;
    v_uv01 = stage_input.v_uv01;
    v_shadow = stage_input.v_shadow;
    v_layers = stage_input.v_layers;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_21[] = R"hlsl(struct Light
{
    float3 diffuse;
    float3 specular;
};

static const Light _256 = { 0.0f.xxx, 0.0f.xxx };

cbuffer CarMaterial : register(b3)
{
    float4 _198_car_material[9] : packoffset(c0);
};

cbuffer CarScene : register(b0)
{
    float4 _276_car_scene[69] : packoffset(c0);
};

Texture2DArray<float4> t0 : register(t0);
SamplerState s0 : register(s3);
Texture2DArray<float4> t1 : register(t1);
SamplerState s1 : register(s4);
TextureCube<float4> t2 : register(t2);
SamplerState s2 : register(s5);

static float3 v_normal;
static float4 v_uv01;
static uint2 v_layers;
static float3 v_world;
static float4 v_color;
static float4 out_color;
static float4 v_tangent;
static float2 v_uv2;
static float4 v_shadow;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    return normalize(v_normal);
}

float fresnel(float3 normal, float3 to_eye)
{
    return 1.0f;
}

float3 specular_color()
{
    float3 color = _198_car_material[4].xyz;
    return color;
}

float light_facing(float cosine)
{
    return max(cosine, 0.0f);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _106 = color * factor;
    bool3 _109 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_109.x ? 0.0f.xxx.x : _106.x, _109.y ? 0.0f.xxx.y : _106.y, _109.z ? 0.0f.xxx.z : _106.z);
}

float highlight_cosine(float3 reflection, float3 direction)
{
    return dot(reflection, direction);
}

float specular_power(float cosine, float shininess)
{
    float log_cosine = max(log2(max(cosine, 9.9999997473787516355514526367188e-06f)), -3.4028234663852885981170418348452e+38f);
    return exp2(shininess * log_cosine);
}

float highlight_facing(float3 normal, float3 direction)
{
    return 1.0f;
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _256;
    float3 material_specular = specular_color() * view_factor;
    for (int i = 0; i < 3; i++)
    {
        float3 direction = _276_car_scene[5 + i].xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param = dot(normal, direction);
        float3 diffuse = (_276_car_scene[41 + i].xyz * _198_car_material[3].w) * light_facing(param);
        float3 param_1 = diffuse;
        float param_2 = reach;
        light.diffuse += scale_color(param_1, param_2);
        float3 param_3 = reflection;
        float3 param_4 = direction;
        float param_5 = highlight_cosine(param_3, param_4);
        float param_6 = _198_car_material[2].x;
        float3 param_7 = _276_car_scene[44 + i].xyz * material_specular;
        float param_8 = specular_power(param_5, param_6);
        float3 highlight = scale_color(param_7, param_8);
        float3 param_9 = normal;
        float3 param_10 = direction;
        float3 param_11 = highlight;
        float param_12 = highlight_facing(param_9, param_10);
        highlight = scale_color(param_11, param_12);
        float3 param_13 = highlight;
        float param_14 = reach;
        light.specular += scale_color(param_13, param_14);
    }
    float _424;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float3 to_light = _276_car_scene[8 + i_1].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = _276_car_scene[16 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _276_car_scene[32 + i_1];
        float cosine = dot(direction_1, _276_car_scene[24 + i_1].xyz);
        if (cosine > cone.x)
        {
            _424 = 1.0f;
        }
        else
        {
            _424 = (cosine - cone.y) * cone.z;
        }
        float spot = _424;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_15 = dot(normal, direction_1);
            float3 param_16 = _276_car_scene[47 + i_1].xyz * _198_car_material[3].w;
            float param_17 = light_facing(param_15);
            float3 diffuse_1 = scale_color(param_16, param_17);
            float3 param_18 = diffuse_1;
            float param_19 = strength;
            light.diffuse += scale_color(param_18, param_19);
            float3 param_20 = reflection;
            float3 param_21 = direction_1;
            float param_22 = highlight_cosine(param_20, param_21);
            float param_23 = _198_car_material[2].x;
            float3 param_24 = _276_car_scene[55 + i_1].xyz * material_specular;
            float param_25 = specular_power(param_22, param_23);
            float3 highlight_1 = scale_color(param_24, param_25);
            float3 param_26 = normal;
            float3 param_27 = direction_1;
            float3 param_28 = highlight_1;
            float param_29 = highlight_facing(param_26, param_27);
            highlight_1 = scale_color(param_28, param_29);
            float3 param_30 = highlight_1;
            float param_31 = strength;
            light.specular += scale_color(param_30, param_31);
        }
    }
    return light;
}

float4 surface_color()
{
    float4 base = t0.Sample(s0, float3(v_uv01.xy, float(v_layers.x)));
    float4 detail = t1.Sample(s1, float3(v_uv01.zw, float(v_layers.y)));
    float base_alpha = base.w * _198_car_material[5].x;
    float detail_alpha = detail.w * _198_car_material[5].y;
    return float4(lerp(base.xyz, detail.xyz, detail_alpha.xxx), 1.0f - ((1.0f - base_alpha) * (1.0f - detail_alpha)));
}

float times(float a, float b)
{
    float _88;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _88 = 0.0f;
    }
    else
    {
        _88 = a * b;
    }
    return _88;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
}

bool alpha_test(float alpha)
{
    uint function = uint(_198_car_material[6].x) & 7u;
    float reference = _198_car_material[6].y;
    bool _529 = alpha < reference;
    bool _535;
    if (_529)
    {
        _535 = (function & 1u) != 0u;
    }
    else
    {
        _535 = _529;
    }
    bool _548;
    if (!_535)
    {
        bool _541 = alpha == reference;
        bool _547;
        if (_541)
        {
            _547 = (function & 2u) != 0u;
        }
        else
        {
            _547 = _541;
        }
        _548 = _547;
    }
    else
    {
        _548 = _535;
    }
    bool _562;
    if (!_548)
    {
        bool _554 = alpha > reference;
        bool _561;
        if (_554)
        {
            _561 = (function & 4u) != 0u;
        }
        else
        {
            _561 = _554;
        }
        _562 = _561;
    }
    else
    {
        _562 = _548;
    }
    return _562;
}

void frag_main()
{
    float3 position = v_world;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float3 to_eye = normalize(_276_car_scene[4].xyz - position);
    reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 param = normal;
    float3 param_1 = to_eye;
    view_factor = fresnel(param, param_1);
    float shadow = 1.0f;
    float3 param_2 = position;
    float3 param_3 = normal;
    float3 param_4 = reflection;
    float param_5 = shadow;
    float param_6 = view_factor;
    Light light = gather_light(param_2, param_3, param_4, param_5, param_6);
    float4 surface = surface_color();
    float3 lighting = (_276_car_scene[40].xyz + _198_car_material[3].xyz) + light.diffuse;
    float3 param_7 = surface.xyz;
    float3 param_8 = v_color.xyz;
    float3 param_9 = times(param_7, param_8);
    float3 param_10 = lighting;
    float3 _635 = times(param_9, param_10) + light.specular;
    float4 color;
    color.x = _635.x;
    color.y = _635.y;
    color.z = _635.z;
    color.w = surface.w * v_color.w;
    color.w = clamp(color.w, 0.0f, 1.0f);
    float4 _667 = color;
    float3 _669 = _667.xyz + (t2.Sample(s2, reflection).xyz * _198_car_material[2].y);
    color.x = _669.x;
    color.y = _669.y;
    color.z = _669.z;
    if (_276_car_scene[68].x != 0.0f)
    {
        float4 _682 = color;
        float3 _685 = max(_682.xyz, 0.0f.xxx);
        color.x = _685.x;
        color.y = _685.y;
        color.z = _685.z;
    }
    float param_11 = color.w;
    if (!alpha_test(param_11))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_uv01 = stage_input.v_uv01;
    v_layers = stage_input.v_layers;
    v_world = stage_input.v_world;
    v_color = stage_input.v_color;
    v_tangent = stage_input.v_tangent;
    v_uv2 = stage_input.v_uv2;
    v_shadow = stage_input.v_shadow;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_22[] = R"hlsl(struct Light
{
    float3 diffuse;
    float3 specular;
};

static const Light _238 = { 0.0f.xxx, 0.0f.xxx };

cbuffer CarMaterial : register(b3)
{
    float4 _183_car_material[9] : packoffset(c0);
};

cbuffer CarScene : register(b0)
{
    float4 _258_car_scene[69] : packoffset(c0);
};

Texture2DArray<float4> t0 : register(t0);
SamplerState s0 : register(s2);
TextureCube<float4> t1 : register(t1);
SamplerState s1 : register(s3);

static float3 v_normal;
static float4 v_uv01;
static uint2 v_layers;
static float3 v_world;
static float4 v_color;
static float4 out_color;
static float4 v_tangent;
static float2 v_uv2;
static float4 v_shadow;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    return normalize(v_normal);
}

float fresnel(float3 normal, float3 to_eye)
{
    return 1.0f;
}

float3 specular_color()
{
    float3 color = _183_car_material[4].xyz;
    return color;
}

float light_facing(float cosine)
{
    return max(cosine, 0.0f);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _106 = color * factor;
    bool3 _109 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_109.x ? 0.0f.xxx.x : _106.x, _109.y ? 0.0f.xxx.y : _106.y, _109.z ? 0.0f.xxx.z : _106.z);
}

float highlight_cosine(float3 reflection, float3 direction)
{
    return dot(reflection, direction);
}

float specular_power(float cosine, float shininess)
{
    float log_cosine = max(log2(max(cosine, 9.9999997473787516355514526367188e-06f)), -3.4028234663852885981170418348452e+38f);
    return exp2(shininess * log_cosine);
}

float highlight_facing(float3 normal, float3 direction)
{
    return 1.0f;
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _238;
    float3 material_specular = specular_color() * view_factor;
    for (int i = 0; i < 3; i++)
    {
        float3 direction = _258_car_scene[5 + i].xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param = dot(normal, direction);
        float3 diffuse = (_258_car_scene[41 + i].xyz * _183_car_material[3].w) * light_facing(param);
        float3 param_1 = diffuse;
        float param_2 = reach;
        light.diffuse += scale_color(param_1, param_2);
        float3 param_3 = reflection;
        float3 param_4 = direction;
        float param_5 = highlight_cosine(param_3, param_4);
        float param_6 = _183_car_material[2].x;
        float3 param_7 = _258_car_scene[44 + i].xyz * material_specular;
        float param_8 = specular_power(param_5, param_6);
        float3 highlight = scale_color(param_7, param_8);
        float3 param_9 = normal;
        float3 param_10 = direction;
        float3 param_11 = highlight;
        float param_12 = highlight_facing(param_9, param_10);
        highlight = scale_color(param_11, param_12);
        float3 param_13 = highlight;
        float param_14 = reach;
        light.specular += scale_color(param_13, param_14);
    }
    float _405;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float3 to_light = _258_car_scene[8 + i_1].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = _258_car_scene[16 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _258_car_scene[32 + i_1];
        float cosine = dot(direction_1, _258_car_scene[24 + i_1].xyz);
        if (cosine > cone.x)
        {
            _405 = 1.0f;
        }
        else
        {
            _405 = (cosine - cone.y) * cone.z;
        }
        float spot = _405;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_15 = dot(normal, direction_1);
            float3 param_16 = _258_car_scene[47 + i_1].xyz * _183_car_material[3].w;
            float param_17 = light_facing(param_15);
            float3 diffuse_1 = scale_color(param_16, param_17);
            float3 param_18 = diffuse_1;
            float param_19 = strength;
            light.diffuse += scale_color(param_18, param_19);
            float3 param_20 = reflection;
            float3 param_21 = direction_1;
            float param_22 = highlight_cosine(param_20, param_21);
            float param_23 = _183_car_material[2].x;
            float3 param_24 = _258_car_scene[55 + i_1].xyz * material_specular;
            float param_25 = specular_power(param_22, param_23);
            float3 highlight_1 = scale_color(param_24, param_25);
            float3 param_26 = normal;
            float3 param_27 = direction_1;
            float3 param_28 = highlight_1;
            float param_29 = highlight_facing(param_26, param_27);
            highlight_1 = scale_color(param_28, param_29);
            float3 param_30 = highlight_1;
            float param_31 = strength;
            light.specular += scale_color(param_30, param_31);
        }
    }
    return light;
}

float4 surface_color()
{
    float4 texel = t0.Sample(s0, float3(v_uv01.xy, float(v_layers.x)));
    float alpha = texel.w * _183_car_material[5].x;
    return float4(lerp(_183_car_material[1].xyz, texel.xyz, alpha.xxx), 1.0f - ((1.0f - _183_car_material[1].w) * (1.0f - alpha)));
}

float times(float a, float b)
{
    float _88;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _88 = 0.0f;
    }
    else
    {
        _88 = a * b;
    }
    return _88;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
}

bool alpha_test(float alpha)
{
    uint function = uint(_183_car_material[6].x) & 7u;
    float reference = _183_car_material[6].y;
    bool _510 = alpha < reference;
    bool _516;
    if (_510)
    {
        _516 = (function & 1u) != 0u;
    }
    else
    {
        _516 = _510;
    }
    bool _529;
    if (!_516)
    {
        bool _522 = alpha == reference;
        bool _528;
        if (_522)
        {
            _528 = (function & 2u) != 0u;
        }
        else
        {
            _528 = _522;
        }
        _529 = _528;
    }
    else
    {
        _529 = _516;
    }
    bool _543;
    if (!_529)
    {
        bool _535 = alpha > reference;
        bool _542;
        if (_535)
        {
            _542 = (function & 4u) != 0u;
        }
        else
        {
            _542 = _535;
        }
        _543 = _542;
    }
    else
    {
        _543 = _529;
    }
    return _543;
}

void frag_main()
{
    float3 position = v_world;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float3 to_eye = normalize(_258_car_scene[4].xyz - position);
    reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 param = normal;
    float3 param_1 = to_eye;
    view_factor = fresnel(param, param_1);
    float shadow = 1.0f;
    float3 param_2 = position;
    float3 param_3 = normal;
    float3 param_4 = reflection;
    float param_5 = shadow;
    float param_6 = view_factor;
    Light light = gather_light(param_2, param_3, param_4, param_5, param_6);
    float4 surface = surface_color();
    float3 lighting = (_258_car_scene[40].xyz + _183_car_material[3].xyz) + light.diffuse;
    float3 param_7 = surface.xyz;
    float3 param_8 = v_color.xyz;
    float3 param_9 = times(param_7, param_8);
    float3 param_10 = lighting;
    float3 _616 = times(param_9, param_10) + light.specular;
    float4 color;
    color.x = _616.x;
    color.y = _616.y;
    color.z = _616.z;
    color.w = surface.w * v_color.w;
    color.w = clamp(color.w, 0.0f, 1.0f);
    float4 _648 = color;
    float3 _650 = _648.xyz + (t1.Sample(s1, reflection).xyz * _183_car_material[2].y);
    color.x = _650.x;
    color.y = _650.y;
    color.z = _650.z;
    if (_258_car_scene[68].x != 0.0f)
    {
        float4 _663 = color;
        float3 _666 = max(_663.xyz, 0.0f.xxx);
        color.x = _666.x;
        color.y = _666.y;
        color.z = _666.z;
    }
    float param_11 = color.w;
    if (!alpha_test(param_11))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_uv01 = stage_input.v_uv01;
    v_layers = stage_input.v_layers;
    v_world = stage_input.v_world;
    v_color = stage_input.v_color;
    v_tangent = stage_input.v_tangent;
    v_uv2 = stage_input.v_uv2;
    v_shadow = stage_input.v_shadow;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_23[] = R"hlsl(struct Light
{
    float3 diffuse;
    float3 specular;
};

static const Light _210 = { 0.0f.xxx, 0.0f.xxx };

cbuffer CarMaterial : register(b3)
{
    float4 _165_car_material[9] : packoffset(c0);
};

cbuffer CarScene : register(b0)
{
    float4 _230_car_scene[69] : packoffset(c0);
};

Texture2DArray<float4> t0 : register(t0);
SamplerState s0 : register(s2);
TextureCube<float4> t1 : register(t1);
SamplerState s1 : register(s3);

static float3 v_normal;
static float4 v_uv01;
static uint2 v_layers;
static float3 v_world;
static float4 v_color;
static float4 out_color;
static float4 v_tangent;
static float2 v_uv2;
static float4 v_shadow;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    return normalize(v_normal);
}

float fresnel(float3 normal, float3 to_eye)
{
    return 1.0f;
}

float3 specular_color()
{
    float3 color = _165_car_material[4].xyz * t0.Sample(s0, float3(v_uv01.xy, float(v_layers.x))).xyz;
    return color;
}

float light_facing(float cosine)
{
    return max(cosine, 0.0f);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _106 = color * factor;
    bool3 _109 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_109.x ? 0.0f.xxx.x : _106.x, _109.y ? 0.0f.xxx.y : _106.y, _109.z ? 0.0f.xxx.z : _106.z);
}

float highlight_cosine(float3 reflection, float3 direction)
{
    return dot(reflection, direction);
}

float specular_power(float cosine, float shininess)
{
    float log_cosine = max(log2(max(cosine, 9.9999997473787516355514526367188e-06f)), -3.4028234663852885981170418348452e+38f);
    return exp2(shininess * log_cosine);
}

float highlight_facing(float3 normal, float3 direction)
{
    return 1.0f;
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _210;
    float3 material_specular = specular_color() * view_factor;
    for (int i = 0; i < 3; i++)
    {
        float3 direction = _230_car_scene[5 + i].xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param = dot(normal, direction);
        float3 diffuse = (_230_car_scene[41 + i].xyz * _165_car_material[3].w) * light_facing(param);
        float3 param_1 = diffuse;
        float param_2 = reach;
        light.diffuse += scale_color(param_1, param_2);
        float3 param_3 = reflection;
        float3 param_4 = direction;
        float param_5 = highlight_cosine(param_3, param_4);
        float param_6 = _165_car_material[2].x;
        float3 param_7 = _230_car_scene[44 + i].xyz * material_specular;
        float param_8 = specular_power(param_5, param_6);
        float3 highlight = scale_color(param_7, param_8);
        float3 param_9 = normal;
        float3 param_10 = direction;
        float3 param_11 = highlight;
        float param_12 = highlight_facing(param_9, param_10);
        highlight = scale_color(param_11, param_12);
        float3 param_13 = highlight;
        float param_14 = reach;
        light.specular += scale_color(param_13, param_14);
    }
    float _382;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float3 to_light = _230_car_scene[8 + i_1].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = _230_car_scene[16 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _230_car_scene[32 + i_1];
        float cosine = dot(direction_1, _230_car_scene[24 + i_1].xyz);
        if (cosine > cone.x)
        {
            _382 = 1.0f;
        }
        else
        {
            _382 = (cosine - cone.y) * cone.z;
        }
        float spot = _382;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_15 = dot(normal, direction_1);
            float3 param_16 = _230_car_scene[47 + i_1].xyz * _165_car_material[3].w;
            float param_17 = light_facing(param_15);
            float3 diffuse_1 = scale_color(param_16, param_17);
            float3 param_18 = diffuse_1;
            float param_19 = strength;
            light.diffuse += scale_color(param_18, param_19);
            float3 param_20 = reflection;
            float3 param_21 = direction_1;
            float param_22 = highlight_cosine(param_20, param_21);
            float param_23 = _165_car_material[2].x;
            float3 param_24 = _230_car_scene[55 + i_1].xyz * material_specular;
            float param_25 = specular_power(param_22, param_23);
            float3 highlight_1 = scale_color(param_24, param_25);
            float3 param_26 = normal;
            float3 param_27 = direction_1;
            float3 param_28 = highlight_1;
            float param_29 = highlight_facing(param_26, param_27);
            highlight_1 = scale_color(param_28, param_29);
            float3 param_30 = highlight_1;
            float param_31 = strength;
            light.specular += scale_color(param_30, param_31);
        }
    }
    return light;
}

float4 surface_color()
{
    return 1.0f.xxxx;
}

float times(float a, float b)
{
    float _88;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _88 = 0.0f;
    }
    else
    {
        _88 = a * b;
    }
    return _88;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
}

bool alpha_test(float alpha)
{
    uint function = uint(_165_car_material[6].x) & 7u;
    float reference = _165_car_material[6].y;
    bool _487 = alpha < reference;
    bool _493;
    if (_487)
    {
        _493 = (function & 1u) != 0u;
    }
    else
    {
        _493 = _487;
    }
    bool _506;
    if (!_493)
    {
        bool _499 = alpha == reference;
        bool _505;
        if (_499)
        {
            _505 = (function & 2u) != 0u;
        }
        else
        {
            _505 = _499;
        }
        _506 = _505;
    }
    else
    {
        _506 = _493;
    }
    bool _520;
    if (!_506)
    {
        bool _512 = alpha > reference;
        bool _519;
        if (_512)
        {
            _519 = (function & 4u) != 0u;
        }
        else
        {
            _519 = _512;
        }
        _520 = _519;
    }
    else
    {
        _520 = _506;
    }
    return _520;
}

void frag_main()
{
    float3 position = v_world;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float3 to_eye = normalize(_230_car_scene[4].xyz - position);
    reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 param = normal;
    float3 param_1 = to_eye;
    view_factor = fresnel(param, param_1);
    float shadow = 1.0f;
    float3 param_2 = position;
    float3 param_3 = normal;
    float3 param_4 = reflection;
    float param_5 = shadow;
    float param_6 = view_factor;
    Light light = gather_light(param_2, param_3, param_4, param_5, param_6);
    float4 surface = surface_color();
    float3 lighting = (_230_car_scene[40].xyz + _165_car_material[3].xyz) + light.diffuse;
    float3 param_7 = surface.xyz;
    float3 param_8 = v_color.xyz;
    float3 param_9 = times(param_7, param_8);
    float3 param_10 = lighting;
    float3 _593 = times(param_9, param_10) + light.specular;
    float4 color;
    color.x = _593.x;
    color.y = _593.y;
    color.z = _593.z;
    color.w = surface.w * v_color.w;
    color.w = clamp(color.w, 0.0f, 1.0f);
    float4 _625 = color;
    float3 _627 = _625.xyz + (t1.Sample(s1, reflection).xyz * _165_car_material[2].y);
    color.x = _627.x;
    color.y = _627.y;
    color.z = _627.z;
    if (_230_car_scene[68].x != 0.0f)
    {
        float4 _640 = color;
        float3 _643 = max(_640.xyz, 0.0f.xxx);
        color.x = _643.x;
        color.y = _643.y;
        color.z = _643.z;
    }
    float param_11 = color.w;
    if (!alpha_test(param_11))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_uv01 = stage_input.v_uv01;
    v_layers = stage_input.v_layers;
    v_world = stage_input.v_world;
    v_color = stage_input.v_color;
    v_tangent = stage_input.v_tangent;
    v_uv2 = stage_input.v_uv2;
    v_shadow = stage_input.v_shadow;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_24[] = R"hlsl(struct Light
{
    float3 diffuse;
    float3 specular;
};

static const Light _239 = { 0.0f.xxx, 0.0f.xxx };

cbuffer CarMaterial : register(b3)
{
    float4 _184_car_material[9] : packoffset(c0);
};

cbuffer CarScene : register(b0)
{
    float4 _259_car_scene[69] : packoffset(c0);
};

Texture2DArray<float4> t0 : register(t0);
SamplerState s0 : register(s3);
Texture2DArray<float4> t1 : register(t1);
SamplerState s1 : register(s4);
TextureCube<float4> t2 : register(t2);
SamplerState s2 : register(s5);

static float3 v_normal;
static float4 v_uv01;
static uint2 v_layers;
static float3 v_world;
static float4 v_color;
static float4 out_color;
static float4 v_tangent;
static float2 v_uv2;
static float4 v_shadow;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    return normalize(v_normal);
}

float fresnel(float3 normal, float3 to_eye)
{
    return 1.0f;
}

float3 specular_color()
{
    float3 color = _184_car_material[4].xyz * t1.Sample(s1, float3(v_uv01.zw, float(v_layers.y))).xyz;
    return color;
}

float light_facing(float cosine)
{
    return max(cosine, 0.0f);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _106 = color * factor;
    bool3 _109 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_109.x ? 0.0f.xxx.x : _106.x, _109.y ? 0.0f.xxx.y : _106.y, _109.z ? 0.0f.xxx.z : _106.z);
}

float highlight_cosine(float3 reflection, float3 direction)
{
    return dot(reflection, direction);
}

float specular_power(float cosine, float shininess)
{
    float log_cosine = max(log2(max(cosine, 9.9999997473787516355514526367188e-06f)), -3.4028234663852885981170418348452e+38f);
    return exp2(shininess * log_cosine);
}

float highlight_facing(float3 normal, float3 direction)
{
    return 1.0f;
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _239;
    float3 material_specular = specular_color() * view_factor;
    for (int i = 0; i < 3; i++)
    {
        float3 direction = _259_car_scene[5 + i].xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param = dot(normal, direction);
        float3 diffuse = (_259_car_scene[41 + i].xyz * _184_car_material[3].w) * light_facing(param);
        float3 param_1 = diffuse;
        float param_2 = reach;
        light.diffuse += scale_color(param_1, param_2);
        float3 param_3 = reflection;
        float3 param_4 = direction;
        float param_5 = highlight_cosine(param_3, param_4);
        float param_6 = _184_car_material[2].x;
        float3 param_7 = _259_car_scene[44 + i].xyz * material_specular;
        float param_8 = specular_power(param_5, param_6);
        float3 highlight = scale_color(param_7, param_8);
        float3 param_9 = normal;
        float3 param_10 = direction;
        float3 param_11 = highlight;
        float param_12 = highlight_facing(param_9, param_10);
        highlight = scale_color(param_11, param_12);
        float3 param_13 = highlight;
        float param_14 = reach;
        light.specular += scale_color(param_13, param_14);
    }
    float _407;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float3 to_light = _259_car_scene[8 + i_1].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = _259_car_scene[16 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _259_car_scene[32 + i_1];
        float cosine = dot(direction_1, _259_car_scene[24 + i_1].xyz);
        if (cosine > cone.x)
        {
            _407 = 1.0f;
        }
        else
        {
            _407 = (cosine - cone.y) * cone.z;
        }
        float spot = _407;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_15 = dot(normal, direction_1);
            float3 param_16 = _259_car_scene[47 + i_1].xyz * _184_car_material[3].w;
            float param_17 = light_facing(param_15);
            float3 diffuse_1 = scale_color(param_16, param_17);
            float3 param_18 = diffuse_1;
            float param_19 = strength;
            light.diffuse += scale_color(param_18, param_19);
            float3 param_20 = reflection;
            float3 param_21 = direction_1;
            float param_22 = highlight_cosine(param_20, param_21);
            float param_23 = _184_car_material[2].x;
            float3 param_24 = _259_car_scene[55 + i_1].xyz * material_specular;
            float param_25 = specular_power(param_22, param_23);
            float3 highlight_1 = scale_color(param_24, param_25);
            float3 param_26 = normal;
            float3 param_27 = direction_1;
            float3 param_28 = highlight_1;
            float param_29 = highlight_facing(param_26, param_27);
            highlight_1 = scale_color(param_28, param_29);
            float3 param_30 = highlight_1;
            float param_31 = strength;
            light.specular += scale_color(param_30, param_31);
        }
    }
    return light;
}

float4 surface_color()
{
    float4 texel = t0.Sample(s0, float3(v_uv01.xy, float(v_layers.x)));
    return float4(texel.xyz, texel.w * _184_car_material[5].x);
}

float times(float a, float b)
{
    float _88;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _88 = 0.0f;
    }
    else
    {
        _88 = a * b;
    }
    return _88;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
}

bool alpha_test(float alpha)
{
    uint function = uint(_184_car_material[6].x) & 7u;
    float reference = _184_car_material[6].y;
    bool _512 = alpha < reference;
    bool _518;
    if (_512)
    {
        _518 = (function & 1u) != 0u;
    }
    else
    {
        _518 = _512;
    }
    bool _531;
    if (!_518)
    {
        bool _524 = alpha == reference;
        bool _530;
        if (_524)
        {
            _530 = (function & 2u) != 0u;
        }
        else
        {
            _530 = _524;
        }
        _531 = _530;
    }
    else
    {
        _531 = _518;
    }
    bool _545;
    if (!_531)
    {
        bool _537 = alpha > reference;
        bool _544;
        if (_537)
        {
            _544 = (function & 4u) != 0u;
        }
        else
        {
            _544 = _537;
        }
        _545 = _544;
    }
    else
    {
        _545 = _531;
    }
    return _545;
}

void frag_main()
{
    float3 position = v_world;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float3 to_eye = normalize(_259_car_scene[4].xyz - position);
    reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 param = normal;
    float3 param_1 = to_eye;
    view_factor = fresnel(param, param_1);
    float shadow = 1.0f;
    float3 param_2 = position;
    float3 param_3 = normal;
    float3 param_4 = reflection;
    float param_5 = shadow;
    float param_6 = view_factor;
    Light light = gather_light(param_2, param_3, param_4, param_5, param_6);
    float4 surface = surface_color();
    float3 lighting = (_259_car_scene[40].xyz + _184_car_material[3].xyz) + light.diffuse;
    float3 param_7 = surface.xyz;
    float3 param_8 = v_color.xyz;
    float3 param_9 = times(param_7, param_8);
    float3 param_10 = lighting;
    float3 _618 = times(param_9, param_10) + light.specular;
    float4 color;
    color.x = _618.x;
    color.y = _618.y;
    color.z = _618.z;
    color.w = surface.w * v_color.w;
    color.w = clamp(color.w, 0.0f, 1.0f);
    float4 _650 = color;
    float3 _652 = _650.xyz + (t2.Sample(s2, reflection).xyz * _184_car_material[2].y);
    color.x = _652.x;
    color.y = _652.y;
    color.z = _652.z;
    if (_259_car_scene[68].x != 0.0f)
    {
        float4 _665 = color;
        float3 _668 = max(_665.xyz, 0.0f.xxx);
        color.x = _668.x;
        color.y = _668.y;
        color.z = _668.z;
    }
    float param_11 = color.w;
    if (!alpha_test(param_11))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_uv01 = stage_input.v_uv01;
    v_layers = stage_input.v_layers;
    v_world = stage_input.v_world;
    v_color = stage_input.v_color;
    v_tangent = stage_input.v_tangent;
    v_uv2 = stage_input.v_uv2;
    v_shadow = stage_input.v_shadow;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_25[] = R"hlsl(struct Light
{
    float3 diffuse;
    float3 specular;
};

static const float2 _298[16] = { float2(0.460799992084503173828125f, -2.40332794189453125f), float2(-0.708607971668243408203125f, -0.88883197307586669921875f), float2(1.92511999607086181640625f, -1.63020801544189453125f), float2(0.791552007198333740234375f, -2.0910079479217529296875f), float2(-0.9369599819183349609375f, -0.4352000057697296142578125f), float2(-1.23699200153350830078125f, -1.2267520427703857421875f), float2(1.7602560520172119140625f, -0.771071970462799072265625f), float2(-0.0511999987065792083740234375f, 0.10751999914646148681640625f), float2(-1.24108803272247314453125f, 1.16735994815826416015625f), float2(-1.89952003955841064453125f, -0.0040959999896585941314697265625f), float2(0.662527978420257568359375f, 0.18124799430370330810546875f), float2(0.700416028499603271484375f, 0.2795520126819610595703125f), float2(0.431104004383087158203125f, 0.83046400547027587890625f), float2(-1.48275196552276611328125f, 2.14527988433837890625f), float2(2.42380809783935546875f, 0.54988801479339599609375f), float2(0.555007994174957275390625f, 1.52678394317626953125f) };
static const Light _400 = { 0.0f.xxx, 0.0f.xxx };

cbuffer CarScene : register(b0)
{
    float4 _217_car_scene[69] : packoffset(c0);
};

cbuffer CarMaterial : register(b3)
{
    float4 _385_car_material[9] : packoffset(c0);
};

Texture2DArray<float4> t1 : register(t1);
SamplerState s1 : register(s3);
Texture2DArray<float4> t0 : register(t0);
SamplerState s0 : register(s2);

static float3 v_normal;
static float4 v_uv01;
static uint2 v_layers;
static float3 v_world;
static float4 v_shadow;
static float4 v_color;
static float4 out_color;
static float4 v_tangent;
static float2 v_uv2;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    return normalize(v_normal);
}

float fresnel(float3 normal, float3 to_eye)
{
    return 1.0f;
}

bool in_light_frustum(float4 coords, out float2 uv, out float depth)
{
    float3 p = coords.xyz * (1.0f / coords.w);
    uv = float2((p.x * 0.5f) + 0.5f, 1.0f - ((p.y * 0.5f) + 0.5f));
    depth = p.z;
    bool _179 = abs(p.x) < 1.0f;
    bool _186;
    if (_179)
    {
        _186 = abs(p.y) < 1.0f;
    }
    else
    {
        _186 = _179;
    }
    bool _192;
    if (_186)
    {
        _192 = p.z < 1.0f;
    }
    else
    {
        _192 = _186;
    }
    bool _198;
    if (_192)
    {
        _198 = p.z > 0.0f;
    }
    else
    {
        _198 = _192;
    }
    return _198;
}

float shadow_taps(float4 coords)
{
    float4 param = coords;
    float2 param_1;
    float param_2;
    bool _209 = in_light_frustum(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _209;
    float texel = 1.0f / _217_car_scene[67].x;
    float count = 0.0f;
    for (int k = 0; k < 16; k++)
    {
        float stored = t1.SampleLevel(s1, float3(uv + (_298[k] * texel), 0.0f), 0.0f).x;
        if (stored < depth)
        {
            count += 1.0f;
        }
    }
    float _323;
    if (inside)
    {
        _323 = count / 16.0f;
    }
    else
    {
        _323 = 1.0f;
    }
    return _323;
}

float3 specular_color()
{
    float3 color = _385_car_material[4].xyz;
    return color;
}

float light_facing(float cosine)
{
    return max(cosine, 0.0f);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _119 = color * factor;
    bool3 _122 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_122.x ? 0.0f.xxx.x : _119.x, _122.y ? 0.0f.xxx.y : _119.y, _122.z ? 0.0f.xxx.z : _119.z);
}

float highlight_cosine(float3 reflection, float3 direction)
{
    return dot(reflection, direction);
}

float specular_power(float cosine, float shininess)
{
    float log_cosine = max(log2(max(cosine, 9.9999997473787516355514526367188e-06f)), -3.4028234663852885981170418348452e+38f);
    return exp2(shininess * log_cosine);
}

float highlight_facing(float3 normal, float3 direction)
{
    return 1.0f;
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _400;
    float3 material_specular = specular_color() * view_factor;
    for (int i = 0; i < 3; i++)
    {
        float3 direction = _217_car_scene[5 + i].xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param = dot(normal, direction);
        float3 diffuse = (_217_car_scene[41 + i].xyz * _385_car_material[3].w) * light_facing(param);
        float3 param_1 = diffuse;
        float param_2 = reach;
        light.diffuse += scale_color(param_1, param_2);
        float3 param_3 = reflection;
        float3 param_4 = direction;
        float param_5 = highlight_cosine(param_3, param_4);
        float param_6 = _385_car_material[2].x;
        float3 param_7 = _217_car_scene[44 + i].xyz * material_specular;
        float param_8 = specular_power(param_5, param_6);
        float3 highlight = scale_color(param_7, param_8);
        float3 param_9 = normal;
        float3 param_10 = direction;
        float3 param_11 = highlight;
        float param_12 = highlight_facing(param_9, param_10);
        highlight = scale_color(param_11, param_12);
        float3 param_13 = highlight;
        float param_14 = reach;
        light.specular += scale_color(param_13, param_14);
    }
    float _561;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float3 to_light = _217_car_scene[8 + i_1].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = _217_car_scene[16 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _217_car_scene[32 + i_1];
        float cosine = dot(direction_1, _217_car_scene[24 + i_1].xyz);
        if (cosine > cone.x)
        {
            _561 = 1.0f;
        }
        else
        {
            _561 = (cosine - cone.y) * cone.z;
        }
        float spot = _561;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_15 = dot(normal, direction_1);
            float3 param_16 = _217_car_scene[47 + i_1].xyz * _385_car_material[3].w;
            float param_17 = light_facing(param_15);
            float3 diffuse_1 = scale_color(param_16, param_17);
            float3 param_18 = diffuse_1;
            float param_19 = strength;
            light.diffuse += scale_color(param_18, param_19);
            float3 param_20 = reflection;
            float3 param_21 = direction_1;
            float param_22 = highlight_cosine(param_20, param_21);
            float param_23 = _385_car_material[2].x;
            float3 param_24 = _217_car_scene[55 + i_1].xyz * material_specular;
            float param_25 = specular_power(param_22, param_23);
            float3 highlight_1 = scale_color(param_24, param_25);
            float3 param_26 = normal;
            float3 param_27 = direction_1;
            float3 param_28 = highlight_1;
            float param_29 = highlight_facing(param_26, param_27);
            highlight_1 = scale_color(param_28, param_29);
            float3 param_30 = highlight_1;
            float param_31 = strength;
            light.specular += scale_color(param_30, param_31);
        }
    }
    return light;
}

float4 surface_color()
{
    float4 texel = t0.Sample(s0, float3(v_uv01.xy, float(v_layers.x)));
    return float4(texel.xyz, texel.w * 1.0f);
}

float times(float a, float b)
{
    float _101;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _101 = 0.0f;
    }
    else
    {
        _101 = a * b;
    }
    return _101;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
}

bool alpha_test(float alpha)
{
    uint function = uint(_385_car_material[6].x) & 7u;
    float reference = _385_car_material[6].y;
    bool _666 = alpha < reference;
    bool _672;
    if (_666)
    {
        _672 = (function & 1u) != 0u;
    }
    else
    {
        _672 = _666;
    }
    bool _685;
    if (!_672)
    {
        bool _678 = alpha == reference;
        bool _684;
        if (_678)
        {
            _684 = (function & 2u) != 0u;
        }
        else
        {
            _684 = _678;
        }
        _685 = _684;
    }
    else
    {
        _685 = _672;
    }
    bool _699;
    if (!_685)
    {
        bool _691 = alpha > reference;
        bool _698;
        if (_691)
        {
            _698 = (function & 4u) != 0u;
        }
        else
        {
            _698 = _691;
        }
        _699 = _698;
    }
    else
    {
        _699 = _685;
    }
    return _699;
}

void frag_main()
{
    float3 position = v_world;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float3 to_eye = normalize(_217_car_scene[4].xyz - position);
    reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 param = normal;
    float3 param_1 = to_eye;
    view_factor = fresnel(param, param_1);
    float shadow = 1.0f;
    if (_217_car_scene[68].x != 0.0f)
    {
        float4 param_2 = v_shadow;
        shadow = shadow_taps(param_2);
    }
    float3 param_3 = position;
    float3 param_4 = normal;
    float3 param_5 = reflection;
    float param_6 = shadow;
    float param_7 = view_factor;
    Light light = gather_light(param_3, param_4, param_5, param_6, param_7);
    float4 surface = surface_color();
    float3 lighting = (_217_car_scene[40].xyz + _385_car_material[3].xyz) + light.diffuse;
    float3 param_8 = surface.xyz;
    float3 param_9 = v_color.xyz;
    float3 param_10 = times(param_8, param_9);
    float3 param_11 = lighting;
    float3 _782 = times(param_10, param_11) + light.specular;
    float4 color;
    color.x = _782.x;
    color.y = _782.y;
    color.z = _782.z;
    color.w = surface.w * v_color.w;
    color.w = clamp(color.w, 0.0f, 1.0f);
    if (_217_car_scene[68].x != 0.0f)
    {
        float4 _805 = color;
        float3 _808 = max(_805.xyz, 0.0f.xxx);
        color.x = _808.x;
        color.y = _808.y;
        color.z = _808.z;
    }
    float param_12 = color.w;
    if (!alpha_test(param_12))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_uv01 = stage_input.v_uv01;
    v_layers = stage_input.v_layers;
    v_world = stage_input.v_world;
    v_shadow = stage_input.v_shadow;
    v_color = stage_input.v_color;
    v_tangent = stage_input.v_tangent;
    v_uv2 = stage_input.v_uv2;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_26[] = R"hlsl(struct Light
{
    float3 diffuse;
    float3 specular;
};

static const Light _228 = { 0.0f.xxx, 0.0f.xxx };

cbuffer CarMaterial : register(b3)
{
    float4 _184_car_material[9] : packoffset(c0);
};

cbuffer CarScene : register(b0)
{
    float4 _248_car_scene[69] : packoffset(c0);
};

Texture2DArray<float4> t0 : register(t0);
SamplerState s0 : register(s2);
TextureCube<float4> t1 : register(t1);
SamplerState s1 : register(s3);

static float3 v_normal;
static float4 v_uv01;
static uint2 v_layers;
static float3 v_world;
static float4 v_color;
static float4 out_color;
static float4 v_tangent;
static float2 v_uv2;
static float4 v_shadow;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    return normalize(v_normal);
}

float fresnel(float3 normal, float3 to_eye)
{
    return 1.0f;
}

float3 specular_color()
{
    float3 color = _184_car_material[4].xyz;
    return color;
}

float light_facing(float cosine)
{
    return max(cosine, 0.0f);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _106 = color * factor;
    bool3 _109 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_109.x ? 0.0f.xxx.x : _106.x, _109.y ? 0.0f.xxx.y : _106.y, _109.z ? 0.0f.xxx.z : _106.z);
}

float highlight_cosine(float3 reflection, float3 direction)
{
    return dot(reflection, direction);
}

float specular_power(float cosine, float shininess)
{
    float log_cosine = max(log2(max(cosine, 9.9999997473787516355514526367188e-06f)), -3.4028234663852885981170418348452e+38f);
    return exp2(shininess * log_cosine);
}

float highlight_facing(float3 normal, float3 direction)
{
    return 1.0f - min(dot(normal, direction), 0.0f);
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _228;
    float3 material_specular = specular_color() * view_factor;
    for (int i = 0; i < 3; i++)
    {
        float3 direction = _248_car_scene[5 + i].xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param = dot(normal, direction);
        float3 diffuse = (_248_car_scene[41 + i].xyz * _184_car_material[3].w) * light_facing(param);
        float3 param_1 = diffuse;
        float param_2 = reach;
        light.diffuse += scale_color(param_1, param_2);
        float3 param_3 = reflection;
        float3 param_4 = direction;
        float param_5 = highlight_cosine(param_3, param_4);
        float param_6 = _184_car_material[2].x;
        float3 param_7 = _248_car_scene[44 + i].xyz * material_specular;
        float param_8 = specular_power(param_5, param_6);
        float3 highlight = scale_color(param_7, param_8);
        float3 param_9 = normal;
        float3 param_10 = direction;
        float3 param_11 = highlight;
        float param_12 = highlight_facing(param_9, param_10);
        highlight = scale_color(param_11, param_12);
        float3 param_13 = highlight;
        float param_14 = reach;
        light.specular += scale_color(param_13, param_14);
    }
    float _396;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float3 to_light = _248_car_scene[8 + i_1].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = _248_car_scene[16 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _248_car_scene[32 + i_1];
        float cosine = dot(direction_1, _248_car_scene[24 + i_1].xyz);
        if (cosine > cone.x)
        {
            _396 = 1.0f;
        }
        else
        {
            _396 = (cosine - cone.y) * cone.z;
        }
        float spot = _396;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_15 = dot(normal, direction_1);
            float3 param_16 = _248_car_scene[47 + i_1].xyz * _184_car_material[3].w;
            float param_17 = light_facing(param_15);
            float3 diffuse_1 = scale_color(param_16, param_17);
            float3 param_18 = diffuse_1;
            float param_19 = strength;
            light.diffuse += scale_color(param_18, param_19);
            float3 param_20 = reflection;
            float3 param_21 = direction_1;
            float param_22 = highlight_cosine(param_20, param_21);
            float param_23 = _184_car_material[2].x;
            float3 param_24 = _248_car_scene[55 + i_1].xyz * material_specular;
            float param_25 = specular_power(param_22, param_23);
            float3 highlight_1 = scale_color(param_24, param_25);
            float3 param_26 = normal;
            float3 param_27 = direction_1;
            float3 param_28 = highlight_1;
            float param_29 = highlight_facing(param_26, param_27);
            highlight_1 = scale_color(param_28, param_29);
            float3 param_30 = highlight_1;
            float param_31 = strength;
            light.specular += scale_color(param_30, param_31);
        }
    }
    return light;
}

float4 surface_color()
{
    float4 texel = t0.Sample(s0, float3(v_uv01.xy, float(v_layers.x)));
    return float4(texel.xyz, texel.w * _184_car_material[5].x);
}

float times(float a, float b)
{
    float _88;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _88 = 0.0f;
    }
    else
    {
        _88 = a * b;
    }
    return _88;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
}

bool alpha_test(float alpha)
{
    uint function = uint(_184_car_material[6].x) & 7u;
    float reference = _184_car_material[6].y;
    bool _501 = alpha < reference;
    bool _507;
    if (_501)
    {
        _507 = (function & 1u) != 0u;
    }
    else
    {
        _507 = _501;
    }
    bool _520;
    if (!_507)
    {
        bool _513 = alpha == reference;
        bool _519;
        if (_513)
        {
            _519 = (function & 2u) != 0u;
        }
        else
        {
            _519 = _513;
        }
        _520 = _519;
    }
    else
    {
        _520 = _507;
    }
    bool _534;
    if (!_520)
    {
        bool _526 = alpha > reference;
        bool _533;
        if (_526)
        {
            _533 = (function & 4u) != 0u;
        }
        else
        {
            _533 = _526;
        }
        _534 = _533;
    }
    else
    {
        _534 = _520;
    }
    return _534;
}

void frag_main()
{
    float3 position = v_world;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float3 to_eye = normalize(_248_car_scene[4].xyz - position);
    reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 param = normal;
    float3 param_1 = to_eye;
    view_factor = fresnel(param, param_1);
    float shadow = 1.0f;
    float3 param_2 = position;
    float3 param_3 = normal;
    float3 param_4 = reflection;
    float param_5 = shadow;
    float param_6 = view_factor;
    Light light = gather_light(param_2, param_3, param_4, param_5, param_6);
    float4 surface = surface_color();
    float3 lighting = (_248_car_scene[40].xyz + _184_car_material[3].xyz) + light.diffuse;
    float3 param_7 = surface.xyz;
    float3 param_8 = v_color.xyz;
    float3 param_9 = times(param_7, param_8);
    float3 param_10 = lighting;
    float3 _607 = times(param_9, param_10) + light.specular;
    float4 color;
    color.x = _607.x;
    color.y = _607.y;
    color.z = _607.z;
    color.w = surface.w * v_color.w;
    color.w = clamp(color.w, 0.0f, 1.0f);
    float4 _639 = color;
    float3 _641 = _639.xyz + (t1.Sample(s1, reflection).xyz * _184_car_material[2].y);
    color.x = _641.x;
    color.y = _641.y;
    color.z = _641.z;
    if (_248_car_scene[68].x != 0.0f)
    {
        float4 _654 = color;
        float3 _657 = max(_654.xyz, 0.0f.xxx);
        color.x = _657.x;
        color.y = _657.y;
        color.z = _657.z;
    }
    float param_11 = color.w;
    if (!alpha_test(param_11))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_uv01 = stage_input.v_uv01;
    v_layers = stage_input.v_layers;
    v_world = stage_input.v_world;
    v_color = stage_input.v_color;
    v_tangent = stage_input.v_tangent;
    v_uv2 = stage_input.v_uv2;
    v_shadow = stage_input.v_shadow;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_27[] = R"hlsl(struct Light
{
    float3 diffuse;
    float3 specular;
};

static const float2 _305[16] = { float2(0.460799992084503173828125f, -2.40332794189453125f), float2(-0.708607971668243408203125f, -0.88883197307586669921875f), float2(1.92511999607086181640625f, -1.63020801544189453125f), float2(0.791552007198333740234375f, -2.0910079479217529296875f), float2(-0.9369599819183349609375f, -0.4352000057697296142578125f), float2(-1.23699200153350830078125f, -1.2267520427703857421875f), float2(1.7602560520172119140625f, -0.771071970462799072265625f), float2(-0.0511999987065792083740234375f, 0.10751999914646148681640625f), float2(-1.24108803272247314453125f, 1.16735994815826416015625f), float2(-1.89952003955841064453125f, -0.0040959999896585941314697265625f), float2(0.662527978420257568359375f, 0.18124799430370330810546875f), float2(0.700416028499603271484375f, 0.2795520126819610595703125f), float2(0.431104004383087158203125f, 0.83046400547027587890625f), float2(-1.48275196552276611328125f, 2.14527988433837890625f), float2(2.42380809783935546875f, 0.54988801479339599609375f), float2(0.555007994174957275390625f, 1.52678394317626953125f) };
static const Light _461 = { 0.0f.xxx, 0.0f.xxx };

cbuffer CarScene : register(b0)
{
    float4 _224_car_scene[69] : packoffset(c0);
};

cbuffer CarMaterial : register(b3)
{
    float4 _375_car_material[9] : packoffset(c0);
};

Texture2DArray<float4> t2 : register(t2);
SamplerState s2 : register(s5);
Texture2DArray<float4> t0 : register(t0);
SamplerState s0 : register(s3);
Texture2DArray<float4> t1 : register(t1);
SamplerState s1 : register(s4);

static float3 v_normal;
static float4 v_uv01;
static uint2 v_layers;
static float3 v_world;
static float4 v_shadow;
static float4 v_color;
static float4 out_color;
static float4 v_tangent;
static float2 v_uv2;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    return normalize(v_normal);
}

float fresnel(float3 normal, float3 to_eye)
{
    float facing = 1.0f - max(dot(to_eye, normal), 0.0f);
    float square = facing * facing;
    return (((square * square) * facing) * 0.800000011920928955078125f) + 0.20000000298023223876953125f;
}

bool in_light_frustum(float4 coords, out float2 uv, out float depth)
{
    float3 p = coords.xyz * (1.0f / coords.w);
    uv = float2((p.x * 0.5f) + 0.5f, 1.0f - ((p.y * 0.5f) + 0.5f));
    depth = p.z;
    bool _186 = abs(p.x) < 1.0f;
    bool _193;
    if (_186)
    {
        _193 = abs(p.y) < 1.0f;
    }
    else
    {
        _193 = _186;
    }
    bool _199;
    if (_193)
    {
        _199 = p.z < 1.0f;
    }
    else
    {
        _199 = _193;
    }
    bool _205;
    if (_199)
    {
        _205 = p.z > 0.0f;
    }
    else
    {
        _205 = _199;
    }
    return _205;
}

float shadow_taps(float4 coords)
{
    float4 param = coords;
    float2 param_1;
    float param_2;
    bool _216 = in_light_frustum(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _216;
    float texel = 1.0f / _224_car_scene[67].x;
    float count = 0.0f;
    for (int k = 0; k < 16; k++)
    {
        float stored = t2.SampleLevel(s2, float3(uv + (_305[k] * texel), 0.0f), 0.0f).x;
        if (stored < depth)
        {
            count += 1.0f;
        }
    }
    float _330;
    if (inside)
    {
        _330 = count / 16.0f;
    }
    else
    {
        _330 = 1.0f;
    }
    return _330;
}

float reflection_mask()
{
    return t0.Sample(s0, float3(v_uv01.xy, float(v_layers.x))).w;
}

float3 specular_color()
{
    float3 color = _375_car_material[4].xyz;
    color = lerp(color, 0.100000001490116119384765625f.xxx, reflection_mask().xxx);
    return color;
}

float light_facing(float cosine)
{
    return max(cosine, 0.0f);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _126 = color * factor;
    bool3 _129 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_129.x ? 0.0f.xxx.x : _126.x, _129.y ? 0.0f.xxx.y : _126.y, _129.z ? 0.0f.xxx.z : _126.z);
}

float highlight_cosine(float3 reflection, float3 direction)
{
    return dot(reflection, direction);
}

float specular_power(float cosine, float shininess)
{
    float log_cosine = max(log2(max(cosine, 9.9999997473787516355514526367188e-06f)), -3.4028234663852885981170418348452e+38f);
    return exp2(shininess * log_cosine);
}

float highlight_facing(float3 normal, float3 direction)
{
    return 1.0f - min(dot(normal, direction), 0.0f);
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _461;
    float3 material_specular = specular_color() * view_factor;
    for (int i = 0; i < 3; i++)
    {
        float3 direction = _224_car_scene[5 + i].xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param = dot(normal, direction);
        float3 diffuse = (_224_car_scene[41 + i].xyz * _375_car_material[3].w) * light_facing(param);
        float3 param_1 = diffuse;
        float param_2 = reach;
        light.diffuse += scale_color(param_1, param_2);
        float3 param_3 = reflection;
        float3 param_4 = direction;
        float param_5 = highlight_cosine(param_3, param_4);
        float param_6 = _375_car_material[2].x;
        float3 param_7 = _224_car_scene[44 + i].xyz * material_specular;
        float param_8 = specular_power(param_5, param_6);
        float3 highlight = scale_color(param_7, param_8);
        float3 param_9 = normal;
        float3 param_10 = direction;
        float3 param_11 = highlight;
        float param_12 = highlight_facing(param_9, param_10);
        highlight = scale_color(param_11, param_12);
        float3 param_13 = highlight;
        float param_14 = reach;
        light.specular += scale_color(param_13, param_14);
    }
    float _622;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float3 to_light = _224_car_scene[8 + i_1].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = _224_car_scene[16 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _224_car_scene[32 + i_1];
        float cosine = dot(direction_1, _224_car_scene[24 + i_1].xyz);
        if (cosine > cone.x)
        {
            _622 = 1.0f;
        }
        else
        {
            _622 = (cosine - cone.y) * cone.z;
        }
        float spot = _622;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_15 = dot(normal, direction_1);
            float3 param_16 = _224_car_scene[47 + i_1].xyz * _375_car_material[3].w;
            float param_17 = light_facing(param_15);
            float3 diffuse_1 = scale_color(param_16, param_17);
            float3 param_18 = diffuse_1;
            float param_19 = strength;
            light.diffuse += scale_color(param_18, param_19);
            float3 param_20 = reflection;
            float3 param_21 = direction_1;
            float param_22 = highlight_cosine(param_20, param_21);
            float param_23 = _375_car_material[2].x;
            float3 param_24 = _224_car_scene[55 + i_1].xyz * material_specular;
            float param_25 = specular_power(param_22, param_23);
            float3 highlight_1 = scale_color(param_24, param_25);
            float3 param_26 = normal;
            float3 param_27 = direction_1;
            float3 param_28 = highlight_1;
            float param_29 = highlight_facing(param_26, param_27);
            highlight_1 = scale_color(param_28, param_29);
            float3 param_30 = highlight_1;
            float param_31 = strength;
            light.specular += scale_color(param_30, param_31);
        }
    }
    return light;
}

float4 surface_color()
{
    float4 texel = t0.Sample(s0, float3(v_uv01.xy, float(v_layers.x)));
    float alpha = texel.w * 1.0f;
    return float4(lerp(_375_car_material[1].xyz, texel.xyz, alpha.xxx), _375_car_material[1].w);
}

float times(float a, float b)
{
    float _108;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _108 = 0.0f;
    }
    else
    {
        _108 = a * b;
    }
    return _108;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
}

float3 sphere_reflection(float3 reflection)
{
    float3 view = ((_224_car_scene[0].xyz * reflection.x) + (_224_car_scene[1].xyz * reflection.y)) + (_224_car_scene[2].xyz * reflection.z);
    view = normalize(view);
    float3 r = float3(-view.xy, 1.0f - view.z);
    float2 uv = (r.xy / (2.0f * length(r)).xx) + 0.5f.xx;
    return t1.Sample(s1, float3(uv, 0.0f)).xyz;
}

bool alpha_test(float alpha)
{
    uint function = uint(_375_car_material[6].x) & 7u;
    float reference = _375_car_material[6].y;
    bool _784 = alpha < reference;
    bool _790;
    if (_784)
    {
        _790 = (function & 1u) != 0u;
    }
    else
    {
        _790 = _784;
    }
    bool _803;
    if (!_790)
    {
        bool _796 = alpha == reference;
        bool _802;
        if (_796)
        {
            _802 = (function & 2u) != 0u;
        }
        else
        {
            _802 = _796;
        }
        _803 = _802;
    }
    else
    {
        _803 = _790;
    }
    bool _817;
    if (!_803)
    {
        bool _809 = alpha > reference;
        bool _816;
        if (_809)
        {
            _816 = (function & 4u) != 0u;
        }
        else
        {
            _816 = _809;
        }
        _817 = _816;
    }
    else
    {
        _817 = _803;
    }
    return _817;
}

void frag_main()
{
    float3 position = v_world;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float3 to_eye = normalize(_224_car_scene[4].xyz - position);
    reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 param = normal;
    float3 param_1 = to_eye;
    view_factor = fresnel(param, param_1);
    float shadow = 1.0f;
    if (_224_car_scene[68].x != 0.0f)
    {
        float4 param_2 = v_shadow;
        shadow = shadow_taps(param_2);
    }
    float3 param_3 = position;
    float3 param_4 = normal;
    float3 param_5 = reflection;
    float param_6 = shadow;
    float param_7 = view_factor;
    Light light = gather_light(param_3, param_4, param_5, param_6, param_7);
    float4 surface = surface_color();
    float3 lighting = (_224_car_scene[40].xyz + _375_car_material[3].xyz) + light.diffuse;
    float3 param_8 = surface.xyz;
    float3 param_9 = v_color.xyz;
    float3 param_10 = times(param_8, param_9);
    float3 param_11 = lighting;
    float3 _899 = times(param_10, param_11) + light.specular;
    float4 color;
    color.x = _899.x;
    color.y = _899.y;
    color.z = _899.z;
    color.w = surface.w * v_color.w;
    float strength = _375_car_material[2].y;
    strength = lerp(strength, 0.699999988079071044921875f, reflection_mask());
    float3 param_12 = reflection;
    float4 _927 = color;
    float3 _929 = _927.xyz + ((sphere_reflection(param_12) * strength) * view_factor);
    color.x = _929.x;
    color.y = _929.y;
    color.z = _929.z;
    if (_224_car_scene[68].x != 0.0f)
    {
        float4 _941 = color;
        float3 _944 = max(_941.xyz, 0.0f.xxx);
        color.x = _944.x;
        color.y = _944.y;
        color.z = _944.z;
    }
    float param_13 = color.w;
    if (!alpha_test(param_13))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_uv01 = stage_input.v_uv01;
    v_layers = stage_input.v_layers;
    v_world = stage_input.v_world;
    v_shadow = stage_input.v_shadow;
    v_color = stage_input.v_color;
    v_tangent = stage_input.v_tangent;
    v_uv2 = stage_input.v_uv2;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_28[] = R"hlsl(struct Light
{
    float3 diffuse;
    float3 specular;
};

static const float2 _302[16] = { float2(0.460799992084503173828125f, -2.40332794189453125f), float2(-0.708607971668243408203125f, -0.88883197307586669921875f), float2(1.92511999607086181640625f, -1.63020801544189453125f), float2(0.791552007198333740234375f, -2.0910079479217529296875f), float2(-0.9369599819183349609375f, -0.4352000057697296142578125f), float2(-1.23699200153350830078125f, -1.2267520427703857421875f), float2(1.7602560520172119140625f, -0.771071970462799072265625f), float2(-0.0511999987065792083740234375f, 0.10751999914646148681640625f), float2(-1.24108803272247314453125f, 1.16735994815826416015625f), float2(-1.89952003955841064453125f, -0.0040959999896585941314697265625f), float2(0.662527978420257568359375f, 0.18124799430370330810546875f), float2(0.700416028499603271484375f, 0.2795520126819610595703125f), float2(0.431104004383087158203125f, 0.83046400547027587890625f), float2(-1.48275196552276611328125f, 2.14527988433837890625f), float2(2.42380809783935546875f, 0.54988801479339599609375f), float2(0.555007994174957275390625f, 1.52678394317626953125f) };
static const Light _452 = { 0.0f.xxx, 0.0f.xxx };

cbuffer CarScene : register(b0)
{
    float4 _221_car_scene[69] : packoffset(c0);
};

cbuffer CarMaterial : register(b3)
{
    float4 _374_car_material[9] : packoffset(c0);
};

Texture2DArray<float4> t2 : register(t2);
SamplerState s2 : register(s5);
Texture2DArray<float4> t0 : register(t0);
SamplerState s0 : register(s3);
Texture2DArray<float4> t1 : register(t1);
SamplerState s1 : register(s4);

static float3 v_normal;
static float4 v_uv01;
static uint2 v_layers;
static float3 v_world;
static float4 v_shadow;
static float4 v_color;
static float4 out_color;
static float4 v_tangent;
static float2 v_uv2;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    return normalize(v_normal);
}

float fresnel(float3 normal, float3 to_eye)
{
    float facing = 1.0f - max(dot(to_eye, normal), 0.0f);
    float square = facing * facing;
    return (((square * square) * facing) * 0.800000011920928955078125f) + 0.20000000298023223876953125f;
}

bool in_light_frustum(float4 coords, out float2 uv, out float depth)
{
    float3 p = coords.xyz * (1.0f / coords.w);
    uv = float2((p.x * 0.5f) + 0.5f, 1.0f - ((p.y * 0.5f) + 0.5f));
    depth = p.z;
    bool _183 = abs(p.x) < 1.0f;
    bool _190;
    if (_183)
    {
        _190 = abs(p.y) < 1.0f;
    }
    else
    {
        _190 = _183;
    }
    bool _196;
    if (_190)
    {
        _196 = p.z < 1.0f;
    }
    else
    {
        _196 = _190;
    }
    bool _202;
    if (_196)
    {
        _202 = p.z > 0.0f;
    }
    else
    {
        _202 = _196;
    }
    return _202;
}

float shadow_taps(float4 coords)
{
    float4 param = coords;
    float2 param_1;
    float param_2;
    bool _213 = in_light_frustum(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _213;
    float texel = 1.0f / _221_car_scene[67].x;
    float count = 0.0f;
    for (int k = 0; k < 16; k++)
    {
        float stored = t2.SampleLevel(s2, float3(uv + (_302[k] * texel), 0.0f), 0.0f).x;
        if (stored < depth)
        {
            count += 1.0f;
        }
    }
    float _327;
    if (inside)
    {
        _327 = count / 16.0f;
    }
    else
    {
        _327 = 1.0f;
    }
    return _327;
}

float3 specular_color()
{
    float3 color = _374_car_material[4].xyz;
    color *= t0.Sample(s0, float3(v_uv01.xy, float(v_layers.x))).w;
    return color;
}

float light_facing(float cosine)
{
    return max(cosine, 0.0f);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _123 = color * factor;
    bool3 _126 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_126.x ? 0.0f.xxx.x : _123.x, _126.y ? 0.0f.xxx.y : _123.y, _126.z ? 0.0f.xxx.z : _123.z);
}

float highlight_cosine(float3 reflection, float3 direction)
{
    return dot(reflection, direction);
}

float specular_power(float cosine, float shininess)
{
    float log_cosine = max(log2(max(cosine, 9.9999997473787516355514526367188e-06f)), -3.4028234663852885981170418348452e+38f);
    return exp2(shininess * log_cosine);
}

float highlight_facing(float3 normal, float3 direction)
{
    return 1.0f - min(dot(normal, direction), 0.0f);
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _452;
    float3 material_specular = specular_color() * view_factor;
    for (int i = 0; i < 3; i++)
    {
        float3 direction = _221_car_scene[5 + i].xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param = dot(normal, direction);
        float3 diffuse = (_221_car_scene[41 + i].xyz * _374_car_material[3].w) * light_facing(param);
        float3 param_1 = diffuse;
        float param_2 = reach;
        light.diffuse += scale_color(param_1, param_2);
        float3 param_3 = reflection;
        float3 param_4 = direction;
        float param_5 = highlight_cosine(param_3, param_4);
        float param_6 = _374_car_material[2].x;
        float3 param_7 = _221_car_scene[44 + i].xyz * material_specular;
        float param_8 = specular_power(param_5, param_6);
        float3 highlight = scale_color(param_7, param_8);
        float3 param_9 = normal;
        float3 param_10 = direction;
        float3 param_11 = highlight;
        float param_12 = highlight_facing(param_9, param_10);
        highlight = scale_color(param_11, param_12);
        float3 param_13 = highlight;
        float param_14 = reach;
        light.specular += scale_color(param_13, param_14);
    }
    float _613;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float3 to_light = _221_car_scene[8 + i_1].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = _221_car_scene[16 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _221_car_scene[32 + i_1];
        float cosine = dot(direction_1, _221_car_scene[24 + i_1].xyz);
        if (cosine > cone.x)
        {
            _613 = 1.0f;
        }
        else
        {
            _613 = (cosine - cone.y) * cone.z;
        }
        float spot = _613;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_15 = dot(normal, direction_1);
            float3 param_16 = _221_car_scene[47 + i_1].xyz * _374_car_material[3].w;
            float param_17 = light_facing(param_15);
            float3 diffuse_1 = scale_color(param_16, param_17);
            float3 param_18 = diffuse_1;
            float param_19 = strength;
            light.diffuse += scale_color(param_18, param_19);
            float3 param_20 = reflection;
            float3 param_21 = direction_1;
            float param_22 = highlight_cosine(param_20, param_21);
            float param_23 = _374_car_material[2].x;
            float3 param_24 = _221_car_scene[55 + i_1].xyz * material_specular;
            float param_25 = specular_power(param_22, param_23);
            float3 highlight_1 = scale_color(param_24, param_25);
            float3 param_26 = normal;
            float3 param_27 = direction_1;
            float3 param_28 = highlight_1;
            float param_29 = highlight_facing(param_26, param_27);
            highlight_1 = scale_color(param_28, param_29);
            float3 param_30 = highlight_1;
            float param_31 = strength;
            light.specular += scale_color(param_30, param_31);
        }
    }
    return light;
}

float4 surface_color()
{
    float4 texel = t0.Sample(s0, float3(v_uv01.xy, float(v_layers.x)));
    float alpha = texel.w * 1.0f;
    return float4(lerp(texel.xyz, _374_car_material[1].xyz, alpha.xxx), _374_car_material[1].w);
}

float times(float a, float b)
{
    float _105;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _105 = 0.0f;
    }
    else
    {
        _105 = a * b;
    }
    return _105;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
}

float3 sphere_reflection(float3 reflection)
{
    float3 view = ((_221_car_scene[0].xyz * reflection.x) + (_221_car_scene[1].xyz * reflection.y)) + (_221_car_scene[2].xyz * reflection.z);
    view = normalize(view);
    float3 r = float3(-view.xy, 1.0f - view.z);
    float2 uv = (r.xy / (2.0f * length(r)).xx) + 0.5f.xx;
    return t1.Sample(s1, float3(uv, 0.0f)).xyz;
}

bool alpha_test(float alpha)
{
    uint function = uint(_374_car_material[6].x) & 7u;
    float reference = _374_car_material[6].y;
    bool _775 = alpha < reference;
    bool _781;
    if (_775)
    {
        _781 = (function & 1u) != 0u;
    }
    else
    {
        _781 = _775;
    }
    bool _794;
    if (!_781)
    {
        bool _787 = alpha == reference;
        bool _793;
        if (_787)
        {
            _793 = (function & 2u) != 0u;
        }
        else
        {
            _793 = _787;
        }
        _794 = _793;
    }
    else
    {
        _794 = _781;
    }
    bool _808;
    if (!_794)
    {
        bool _800 = alpha > reference;
        bool _807;
        if (_800)
        {
            _807 = (function & 4u) != 0u;
        }
        else
        {
            _807 = _800;
        }
        _808 = _807;
    }
    else
    {
        _808 = _794;
    }
    return _808;
}

void frag_main()
{
    float3 position = v_world;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float3 to_eye = normalize(_221_car_scene[4].xyz - position);
    reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 param = normal;
    float3 param_1 = to_eye;
    view_factor = fresnel(param, param_1);
    float shadow = 1.0f;
    if (_221_car_scene[68].x != 0.0f)
    {
        float4 param_2 = v_shadow;
        shadow = shadow_taps(param_2);
    }
    float3 param_3 = position;
    float3 param_4 = normal;
    float3 param_5 = reflection;
    float param_6 = shadow;
    float param_7 = view_factor;
    Light light = gather_light(param_3, param_4, param_5, param_6, param_7);
    float4 surface = surface_color();
    float3 lighting = (_221_car_scene[40].xyz + _374_car_material[3].xyz) + light.diffuse;
    float3 param_8 = surface.xyz;
    float3 param_9 = v_color.xyz;
    float3 param_10 = times(param_8, param_9);
    float3 param_11 = lighting;
    float3 _890 = times(param_10, param_11) + light.specular;
    float4 color;
    color.x = _890.x;
    color.y = _890.y;
    color.z = _890.z;
    color.w = surface.w * v_color.w;
    float strength = _374_car_material[2].y;
    strength *= t0.Sample(s0, float3(v_uv01.xy, float(v_layers.x))).w;
    float3 param_12 = reflection;
    float4 _929 = color;
    float3 _931 = _929.xyz + ((sphere_reflection(param_12) * strength) * view_factor);
    color.x = _931.x;
    color.y = _931.y;
    color.z = _931.z;
    if (_221_car_scene[68].x != 0.0f)
    {
        float4 _943 = color;
        float3 _946 = max(_943.xyz, 0.0f.xxx);
        color.x = _946.x;
        color.y = _946.y;
        color.z = _946.z;
    }
    float param_13 = color.w;
    if (!alpha_test(param_13))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_uv01 = stage_input.v_uv01;
    v_layers = stage_input.v_layers;
    v_world = stage_input.v_world;
    v_shadow = stage_input.v_shadow;
    v_color = stage_input.v_color;
    v_tangent = stage_input.v_tangent;
    v_uv2 = stage_input.v_uv2;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_29[] = R"hlsl(struct Light
{
    float3 diffuse;
    float3 specular;
};

static const float2 _302[16] = { float2(0.460799992084503173828125f, -2.40332794189453125f), float2(-0.708607971668243408203125f, -0.88883197307586669921875f), float2(1.92511999607086181640625f, -1.63020801544189453125f), float2(0.791552007198333740234375f, -2.0910079479217529296875f), float2(-0.9369599819183349609375f, -0.4352000057697296142578125f), float2(-1.23699200153350830078125f, -1.2267520427703857421875f), float2(1.7602560520172119140625f, -0.771071970462799072265625f), float2(-0.0511999987065792083740234375f, 0.10751999914646148681640625f), float2(-1.24108803272247314453125f, 1.16735994815826416015625f), float2(-1.89952003955841064453125f, -0.0040959999896585941314697265625f), float2(0.662527978420257568359375f, 0.18124799430370330810546875f), float2(0.700416028499603271484375f, 0.2795520126819610595703125f), float2(0.431104004383087158203125f, 0.83046400547027587890625f), float2(-1.48275196552276611328125f, 2.14527988433837890625f), float2(2.42380809783935546875f, 0.54988801479339599609375f), float2(0.555007994174957275390625f, 1.52678394317626953125f) };
static const Light _443 = { 0.0f.xxx, 0.0f.xxx };

cbuffer CarScene : register(b0)
{
    float4 _221_car_scene[69] : packoffset(c0);
};

cbuffer CarMaterial : register(b3)
{
    float4 _413_car_material[9] : packoffset(c0);
};

Texture2DArray<float4> t2 : register(t2);
SamplerState s2 : register(s5);
Texture2DArray<float4> t0 : register(t0);
SamplerState s0 : register(s3);
Texture2DArray<float4> t1 : register(t1);
SamplerState s1 : register(s4);

static float3 v_normal;
static float4 v_uv01;
static uint2 v_layers;
static float3 v_world;
static float4 v_shadow;
static float4 v_color;
static float4 out_color;
static float4 v_tangent;
static float2 v_uv2;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    return normalize(v_normal);
}

float fresnel(float3 normal, float3 to_eye)
{
    float facing = 1.0f - max(dot(to_eye, normal), 0.0f);
    float square = facing * facing;
    return (((square * square) * facing) * 0.800000011920928955078125f) + 0.20000000298023223876953125f;
}

bool in_light_frustum(float4 coords, out float2 uv, out float depth)
{
    float3 p = coords.xyz * (1.0f / coords.w);
    uv = float2((p.x * 0.5f) + 0.5f, 1.0f - ((p.y * 0.5f) + 0.5f));
    depth = p.z;
    bool _183 = abs(p.x) < 1.0f;
    bool _190;
    if (_183)
    {
        _190 = abs(p.y) < 1.0f;
    }
    else
    {
        _190 = _183;
    }
    bool _196;
    if (_190)
    {
        _196 = p.z < 1.0f;
    }
    else
    {
        _196 = _190;
    }
    bool _202;
    if (_196)
    {
        _202 = p.z > 0.0f;
    }
    else
    {
        _202 = _196;
    }
    return _202;
}

float shadow_taps(float4 coords)
{
    float4 param = coords;
    float2 param_1;
    float param_2;
    bool _213 = in_light_frustum(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _213;
    float texel = 1.0f / _221_car_scene[67].x;
    float count = 0.0f;
    for (int k = 0; k < 16; k++)
    {
        float stored = t2.SampleLevel(s2, float3(uv + (_302[k] * texel), 0.0f), 0.0f).x;
        if (stored < depth)
        {
            count += 1.0f;
        }
    }
    float _327;
    if (inside)
    {
        _327 = count / 16.0f;
    }
    else
    {
        _327 = 1.0f;
    }
    return _327;
}

float3 specular_color()
{
    float3 color = _413_car_material[4].xyz;
    color *= t0.Sample(s0, float3(v_uv01.xy, float(v_layers.x))).w;
    return color;
}

float light_facing(float cosine)
{
    return max(cosine, 0.0f);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _123 = color * factor;
    bool3 _126 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_126.x ? 0.0f.xxx.x : _123.x, _126.y ? 0.0f.xxx.y : _123.y, _126.z ? 0.0f.xxx.z : _123.z);
}

float highlight_cosine(float3 reflection, float3 direction)
{
    return dot(reflection, direction);
}

float specular_power(float cosine, float shininess)
{
    float log_cosine = max(log2(max(cosine, 9.9999997473787516355514526367188e-06f)), -3.4028234663852885981170418348452e+38f);
    return exp2(shininess * log_cosine);
}

float highlight_facing(float3 normal, float3 direction)
{
    return 1.0f - min(dot(normal, direction), 0.0f);
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _443;
    float3 material_specular = specular_color() * view_factor;
    for (int i = 0; i < 3; i++)
    {
        float3 direction = _221_car_scene[5 + i].xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param = dot(normal, direction);
        float3 diffuse = (_221_car_scene[41 + i].xyz * _413_car_material[3].w) * light_facing(param);
        float3 param_1 = diffuse;
        float param_2 = reach;
        light.diffuse += scale_color(param_1, param_2);
        float3 param_3 = reflection;
        float3 param_4 = direction;
        float param_5 = highlight_cosine(param_3, param_4);
        float param_6 = _413_car_material[2].x;
        float3 param_7 = _221_car_scene[44 + i].xyz * material_specular;
        float param_8 = specular_power(param_5, param_6);
        float3 highlight = scale_color(param_7, param_8);
        float3 param_9 = normal;
        float3 param_10 = direction;
        float3 param_11 = highlight;
        float param_12 = highlight_facing(param_9, param_10);
        highlight = scale_color(param_11, param_12);
        float3 param_13 = highlight;
        float param_14 = reach;
        light.specular += scale_color(param_13, param_14);
    }
    float _604;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float3 to_light = _221_car_scene[8 + i_1].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = _221_car_scene[16 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _221_car_scene[32 + i_1];
        float cosine = dot(direction_1, _221_car_scene[24 + i_1].xyz);
        if (cosine > cone.x)
        {
            _604 = 1.0f;
        }
        else
        {
            _604 = (cosine - cone.y) * cone.z;
        }
        float spot = _604;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_15 = dot(normal, direction_1);
            float3 param_16 = _221_car_scene[47 + i_1].xyz * _413_car_material[3].w;
            float param_17 = light_facing(param_15);
            float3 diffuse_1 = scale_color(param_16, param_17);
            float3 param_18 = diffuse_1;
            float param_19 = strength;
            light.diffuse += scale_color(param_18, param_19);
            float3 param_20 = reflection;
            float3 param_21 = direction_1;
            float param_22 = highlight_cosine(param_20, param_21);
            float param_23 = _413_car_material[2].x;
            float3 param_24 = _221_car_scene[55 + i_1].xyz * material_specular;
            float param_25 = specular_power(param_22, param_23);
            float3 highlight_1 = scale_color(param_24, param_25);
            float3 param_26 = normal;
            float3 param_27 = direction_1;
            float3 param_28 = highlight_1;
            float param_29 = highlight_facing(param_26, param_27);
            highlight_1 = scale_color(param_28, param_29);
            float3 param_30 = highlight_1;
            float param_31 = strength;
            light.specular += scale_color(param_30, param_31);
        }
    }
    return light;
}

float4 surface_color()
{
    float4 texel = t0.Sample(s0, float3(v_uv01.xy, float(v_layers.x)));
    return float4(texel.xyz, texel.w * 1.0f);
}

float times(float a, float b)
{
    float _105;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _105 = 0.0f;
    }
    else
    {
        _105 = a * b;
    }
    return _105;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
}

float3 sphere_reflection(float3 reflection)
{
    float3 view = ((_221_car_scene[0].xyz * reflection.x) + (_221_car_scene[1].xyz * reflection.y)) + (_221_car_scene[2].xyz * reflection.z);
    view = normalize(view);
    float3 r = float3(-view.xy, 1.0f - view.z);
    float2 uv = (r.xy / (2.0f * length(r)).xx) + 0.5f.xx;
    return t1.Sample(s1, float3(uv, 0.0f)).xyz;
}

bool alpha_test(float alpha)
{
    uint function = uint(_413_car_material[6].x) & 7u;
    float reference = _413_car_material[6].y;
    bool _766 = alpha < reference;
    bool _772;
    if (_766)
    {
        _772 = (function & 1u) != 0u;
    }
    else
    {
        _772 = _766;
    }
    bool _785;
    if (!_772)
    {
        bool _778 = alpha == reference;
        bool _784;
        if (_778)
        {
            _784 = (function & 2u) != 0u;
        }
        else
        {
            _784 = _778;
        }
        _785 = _784;
    }
    else
    {
        _785 = _772;
    }
    bool _799;
    if (!_785)
    {
        bool _791 = alpha > reference;
        bool _798;
        if (_791)
        {
            _798 = (function & 4u) != 0u;
        }
        else
        {
            _798 = _791;
        }
        _799 = _798;
    }
    else
    {
        _799 = _785;
    }
    return _799;
}

void frag_main()
{
    float3 position = v_world;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float3 to_eye = normalize(_221_car_scene[4].xyz - position);
    reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 param = normal;
    float3 param_1 = to_eye;
    view_factor = fresnel(param, param_1);
    float shadow = 1.0f;
    if (_221_car_scene[68].x != 0.0f)
    {
        float4 param_2 = v_shadow;
        shadow = shadow_taps(param_2);
    }
    float3 param_3 = position;
    float3 param_4 = normal;
    float3 param_5 = reflection;
    float param_6 = shadow;
    float param_7 = view_factor;
    Light light = gather_light(param_3, param_4, param_5, param_6, param_7);
    float4 surface = surface_color();
    float3 lighting = (_221_car_scene[40].xyz + _413_car_material[3].xyz) + light.diffuse;
    float3 param_8 = surface.xyz;
    float3 param_9 = v_color.xyz;
    float3 param_10 = times(param_8, param_9);
    float3 param_11 = lighting;
    float3 _881 = times(param_10, param_11) + light.specular;
    float4 color;
    color.x = _881.x;
    color.y = _881.y;
    color.z = _881.z;
    color.w = surface.w * v_color.w;
    float strength = _413_car_material[2].y;
    strength *= t0.Sample(s0, float3(v_uv01.xy, float(v_layers.x))).w;
    float3 param_12 = reflection;
    float4 _920 = color;
    float3 _922 = _920.xyz + ((sphere_reflection(param_12) * strength) * view_factor);
    color.x = _922.x;
    color.y = _922.y;
    color.z = _922.z;
    if (_221_car_scene[68].x != 0.0f)
    {
        float4 _934 = color;
        float3 _937 = max(_934.xyz, 0.0f.xxx);
        color.x = _937.x;
        color.y = _937.y;
        color.z = _937.z;
    }
    float param_13 = color.w;
    if (!alpha_test(param_13))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_uv01 = stage_input.v_uv01;
    v_layers = stage_input.v_layers;
    v_world = stage_input.v_world;
    v_shadow = stage_input.v_shadow;
    v_color = stage_input.v_color;
    v_tangent = stage_input.v_tangent;
    v_uv2 = stage_input.v_uv2;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_3[] = R"hlsl(struct Light
{
    float3 diffuse;
    float3 specular;
};

static const Light _125 = { 0.0f.xxx, 0.0f.xxx };

cbuffer CarScene : register(b0)
{
    float4 _143_car_scene[69] : packoffset(c0);
};

cbuffer CarMaterial : register(b3)
{
    float4 _167_car_material[9] : packoffset(c0);
};


static float3 v_normal;
static float3 v_world;
static float4 v_color;
static float4 out_color;
static float4 v_tangent;
static float4 v_uv01;
static float2 v_uv2;
static float4 v_shadow;
static uint2 v_layers;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    return normalize(v_normal);
}

float light_facing(float cosine)
{
    return max(cosine, 0.0f);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _74 = color * factor;
    bool3 _77 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_77.x ? 0.0f.xxx.x : _74.x, _77.y ? 0.0f.xxx.y : _74.y, _77.z ? 0.0f.xxx.z : _74.z);
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _125;
    for (int i = 0; i < 3; i++)
    {
        float3 direction = _143_car_scene[5 + i].xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param = dot(normal, direction);
        float3 diffuse = (_143_car_scene[41 + i].xyz * _167_car_material[3].w) * light_facing(param);
        float3 param_1 = diffuse;
        float param_2 = reach;
        light.diffuse += scale_color(param_1, param_2);
    }
    float _261;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float3 to_light = _143_car_scene[8 + i_1].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = _143_car_scene[16 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _143_car_scene[32 + i_1];
        float cosine = dot(direction_1, _143_car_scene[24 + i_1].xyz);
        if (cosine > cone.x)
        {
            _261 = 1.0f;
        }
        else
        {
            _261 = (cosine - cone.y) * cone.z;
        }
        float spot = _261;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_3 = dot(normal, direction_1);
            float3 param_4 = _143_car_scene[47 + i_1].xyz * _167_car_material[3].w;
            float param_5 = light_facing(param_3);
            float3 diffuse_1 = scale_color(param_4, param_5);
            float3 param_6 = diffuse_1;
            float param_7 = strength;
            light.diffuse += scale_color(param_6, param_7);
        }
    }
    return light;
}

float4 surface_color()
{
    return 1.0f.xxxx;
}

float times(float a, float b)
{
    float _56;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _56 = 0.0f;
    }
    else
    {
        _56 = a * b;
    }
    return _56;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
}

bool alpha_test(float alpha)
{
    uint function = uint(_167_car_material[6].x) & 7u;
    float reference = _167_car_material[6].y;
    bool _326 = alpha < reference;
    bool _332;
    if (_326)
    {
        _332 = (function & 1u) != 0u;
    }
    else
    {
        _332 = _326;
    }
    bool _345;
    if (!_332)
    {
        bool _338 = alpha == reference;
        bool _344;
        if (_338)
        {
            _344 = (function & 2u) != 0u;
        }
        else
        {
            _344 = _338;
        }
        _345 = _344;
    }
    else
    {
        _345 = _332;
    }
    bool _359;
    if (!_345)
    {
        bool _351 = alpha > reference;
        bool _358;
        if (_351)
        {
            _358 = (function & 4u) != 0u;
        }
        else
        {
            _358 = _351;
        }
        _359 = _358;
    }
    else
    {
        _359 = _345;
    }
    return _359;
}

void frag_main()
{
    float3 position = v_world;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float shadow = 1.0f;
    float3 param = position;
    float3 param_1 = normal;
    float3 param_2 = reflection;
    float param_3 = shadow;
    float param_4 = view_factor;
    Light light = gather_light(param, param_1, param_2, param_3, param_4);
    float4 surface = surface_color();
    float3 lighting = (_143_car_scene[40].xyz + _167_car_material[3].xyz) + light.diffuse;
    float3 param_5 = surface.xyz;
    float3 param_6 = v_color.xyz;
    float3 param_7 = times(param_5, param_6);
    float3 param_8 = lighting;
    float3 _412 = times(param_7, param_8) + light.specular;
    float4 color;
    color.x = _412.x;
    color.y = _412.y;
    color.z = _412.z;
    color.w = surface.w * v_color.w;
    color.w = clamp(color.w, 0.0f, 1.0f);
    float param_9 = color.w;
    if (!alpha_test(param_9))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_world = stage_input.v_world;
    v_color = stage_input.v_color;
    v_tangent = stage_input.v_tangent;
    v_uv01 = stage_input.v_uv01;
    v_uv2 = stage_input.v_uv2;
    v_shadow = stage_input.v_shadow;
    v_layers = stage_input.v_layers;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_30[] = R"hlsl(struct Light
{
    float3 diffuse;
    float3 specular;
};

static const Light _322 = { 0.0f.xxx, 0.0f.xxx };

cbuffer CarMaterial : register(b3)
{
    float4 _299_car_material[9] : packoffset(c0);
};

cbuffer CarScene : register(b0)
{
    float4 _342_car_scene[69] : packoffset(c0);
};

Texture2DArray<float4> t0 : register(t0);
SamplerState s0 : register(s3);
Texture2DArray<float4> t1 : register(t1);
SamplerState s1 : register(s4);
Texture2DArray<float4> t2 : register(t2);
SamplerState s2 : register(s5);

static float3 v_normal;
static float4 v_uv01;
static uint2 v_layers;
static float4 v_color;
static float3 v_world;
static float4 out_color;
static float4 v_tangent;
static float2 v_uv2;
static float4 v_shadow;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    return normalize(v_normal);
}

float fresnel(float3 normal, float3 to_eye)
{
    float facing = 1.0f - max(dot(to_eye, normal), 0.0f);
    float square = facing * facing;
    return (((square * square) * facing) * 0.800000011920928955078125f) + 0.20000000298023223876953125f;
}

float reflection_mask()
{
    return t1.Sample(s1, float3(v_uv01.zw, float(v_layers.y))).w;
}

float3 specular_color()
{
    float3 color = _299_car_material[4].xyz;
    color = lerp(color, 0.100000001490116119384765625f.xxx, reflection_mask().xxx);
    return color;
}

float light_facing(float cosine)
{
    return abs(cosine);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _112 = color * factor;
    bool3 _115 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_115.x ? 0.0f.xxx.x : _112.x, _115.y ? 0.0f.xxx.y : _112.y, _115.z ? 0.0f.xxx.z : _112.z);
}

float highlight_cosine(float3 reflection, float3 direction)
{
    return abs(dot(reflection, direction));
}

float specular_power(float cosine, float shininess)
{
    float log_cosine = max(log2(max(cosine, 0.0f)), -3.4028234663852885981170418348452e+38f);
    return exp2(shininess * log_cosine);
}

float highlight_facing(float3 normal, float3 direction)
{
    return 1.0f;
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _322;
    float3 material_specular = specular_color() * view_factor;
    float _402;
    for (int i = 0; i < 2; i++)
    {
        float3 to_light = _342_car_scene[8 + i].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction = to_light * rsqrt(distance2);
        float3 falloff = _342_car_scene[16 + i].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _342_car_scene[32 + i];
        float cosine = dot(direction, _342_car_scene[24 + i].xyz);
        if (cosine > cone.x)
        {
            _402 = 1.0f;
        }
        else
        {
            _402 = (cosine - cone.y) * cone.z;
        }
        float spot = _402;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param = dot(normal, direction);
            float3 param_1 = _342_car_scene[47 + i].xyz * _299_car_material[3].w;
            float param_2 = light_facing(param);
            float3 diffuse = scale_color(param_1, param_2);
            float3 param_3 = diffuse;
            float param_4 = strength;
            light.diffuse += scale_color(param_3, param_4);
            float3 param_5 = reflection;
            float3 param_6 = direction;
            float param_7 = highlight_cosine(param_5, param_6);
            float param_8 = _299_car_material[2].x;
            float3 param_9 = _342_car_scene[55 + i].xyz * material_specular;
            float param_10 = specular_power(param_7, param_8);
            float3 highlight = scale_color(param_9, param_10);
            float3 param_11 = normal;
            float3 param_12 = direction;
            float3 param_13 = highlight;
            float param_14 = highlight_facing(param_11, param_12);
            highlight = scale_color(param_13, param_14);
            float3 param_15 = highlight;
            float param_16 = strength;
            light.specular += scale_color(param_15, param_16);
        }
    }
    return light;
}

float4 surface_color()
{
    float4 base = t0.Sample(s0, float3(v_uv01.xy, float(v_layers.x)));
    float4 detail = t1.Sample(s1, float3(v_uv01.zw, float(v_layers.y)));
    float base_alpha = max(base.w, v_color.w);
    float alpha = (base_alpha + detail.w) - (base_alpha * detail.w);
    float3 color = (detail.xyz * detail.w) + ((base.xyz * base_alpha) * (1.0f - detail.w));
    float3 _234;
    if (alpha > 0.001000000047497451305389404296875f)
    {
        _234 = color / alpha.xxx;
    }
    else
    {
        _234 = 0.0f.xxx;
    }
    return float4(_234, alpha);
}

float times(float a, float b)
{
    float _94;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _94 = 0.0f;
    }
    else
    {
        _94 = a * b;
    }
    return _94;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
}

float3 sphere_reflection(float3 reflection)
{
    float3 view = ((_342_car_scene[0].xyz * reflection.x) + (_342_car_scene[1].xyz * reflection.y)) + (_342_car_scene[2].xyz * reflection.z);
    view = normalize(view);
    float3 r = float3(-view.xy, 1.0f - view.z);
    float2 uv = (r.xy / (2.0f * length(r)).xx) + 0.5f.xx;
    return t2.Sample(s2, float3(uv, 0.0f)).xyz;
}

bool alpha_test(float alpha)
{
    uint function = uint(_299_car_material[6].x) & 7u;
    float reference = _299_car_material[6].y;
    bool _569 = alpha < reference;
    bool _575;
    if (_569)
    {
        _575 = (function & 1u) != 0u;
    }
    else
    {
        _575 = _569;
    }
    bool _588;
    if (!_575)
    {
        bool _581 = alpha == reference;
        bool _587;
        if (_581)
        {
            _587 = (function & 2u) != 0u;
        }
        else
        {
            _587 = _581;
        }
        _588 = _587;
    }
    else
    {
        _588 = _575;
    }
    bool _602;
    if (!_588)
    {
        bool _594 = alpha > reference;
        bool _601;
        if (_594)
        {
            _601 = (function & 4u) != 0u;
        }
        else
        {
            _601 = _594;
        }
        _602 = _601;
    }
    else
    {
        _602 = _588;
    }
    return _602;
}

void frag_main()
{
    float3 position = v_world;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float3 to_eye = normalize(_342_car_scene[4].xyz - position);
    reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 param = normal;
    float3 param_1 = to_eye;
    view_factor = fresnel(param, param_1);
    float shadow = 1.0f;
    float3 param_2 = position;
    float3 param_3 = normal;
    float3 param_4 = reflection;
    float param_5 = shadow;
    float param_6 = view_factor;
    Light light = gather_light(param_2, param_3, param_4, param_5, param_6);
    float4 surface = surface_color();
    float3 lighting = (_342_car_scene[40].xyz + _299_car_material[3].xyz) + light.diffuse;
    float3 param_7 = surface.xyz;
    float3 param_8 = v_color.xyz;
    float3 param_9 = times(param_7, param_8);
    float3 param_10 = lighting;
    float3 _673 = times(param_9, param_10) + light.specular;
    float4 color;
    color.x = _673.x;
    color.y = _673.y;
    color.z = _673.z;
    color.w = surface.w;
    float strength = _299_car_material[2].y;
    strength = lerp(strength, 0.699999988079071044921875f, reflection_mask());
    float3 param_11 = reflection;
    float4 _697 = color;
    float3 _699 = _697.xyz + ((sphere_reflection(param_11) * strength) * view_factor);
    color.x = _699.x;
    color.y = _699.y;
    color.z = _699.z;
    if (_342_car_scene[68].x != 0.0f)
    {
        float4 _712 = color;
        float3 _715 = max(_712.xyz, 0.0f.xxx);
        color.x = _715.x;
        color.y = _715.y;
        color.z = _715.z;
    }
    float param_12 = color.w;
    if (!alpha_test(param_12))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_uv01 = stage_input.v_uv01;
    v_layers = stage_input.v_layers;
    v_color = stage_input.v_color;
    v_world = stage_input.v_world;
    v_tangent = stage_input.v_tangent;
    v_uv2 = stage_input.v_uv2;
    v_shadow = stage_input.v_shadow;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_4[] = R"hlsl(struct Light
{
    float3 diffuse;
    float3 specular;
};

static const Light _172 = { 0.0f.xxx, 0.0f.xxx };

cbuffer CarMaterial : register(b3)
{
    float4 _152_car_material[9] : packoffset(c0);
};

cbuffer CarScene : register(b0)
{
    float4 _188_car_scene[69] : packoffset(c0);
};

Texture2DArray<float4> t0 : register(t0);
SamplerState s0 : register(s1);

static float3 v_normal;
static float4 v_uv01;
static uint2 v_layers;
static float3 v_world;
static float4 v_color;
static float4 out_color;
static float4 v_tangent;
static float2 v_uv2;
static float4 v_shadow;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    return normalize(v_normal);
}

float light_facing(float cosine)
{
    return max(cosine, 0.0f);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _74 = color * factor;
    bool3 _77 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_77.x ? 0.0f.xxx.x : _74.x, _77.y ? 0.0f.xxx.y : _74.y, _77.z ? 0.0f.xxx.z : _74.z);
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _172;
    for (int i = 0; i < 3; i++)
    {
        float3 direction = _188_car_scene[5 + i].xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param = dot(normal, direction);
        float3 diffuse = (_188_car_scene[41 + i].xyz * _152_car_material[3].w) * light_facing(param);
        float3 param_1 = diffuse;
        float param_2 = reach;
        light.diffuse += scale_color(param_1, param_2);
    }
    float _298;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float3 to_light = _188_car_scene[8 + i_1].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = _188_car_scene[16 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _188_car_scene[32 + i_1];
        float cosine = dot(direction_1, _188_car_scene[24 + i_1].xyz);
        if (cosine > cone.x)
        {
            _298 = 1.0f;
        }
        else
        {
            _298 = (cosine - cone.y) * cone.z;
        }
        float spot = _298;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_3 = dot(normal, direction_1);
            float3 param_4 = _188_car_scene[47 + i_1].xyz * _152_car_material[3].w;
            float param_5 = light_facing(param_3);
            float3 diffuse_1 = scale_color(param_4, param_5);
            float3 param_6 = diffuse_1;
            float param_7 = strength;
            light.diffuse += scale_color(param_6, param_7);
        }
    }
    return light;
}

float4 surface_color()
{
    float4 texel = t0.Sample(s0, float3(v_uv01.zw, float(v_layers.y)));
    return float4(texel.xyz, texel.w * _152_car_material[5].y);
}

float times(float a, float b)
{
    float _56;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _56 = 0.0f;
    }
    else
    {
        _56 = a * b;
    }
    return _56;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
}

bool alpha_test(float alpha)
{
    uint function = uint(_152_car_material[6].x) & 7u;
    float reference = _152_car_material[6].y;
    bool _363 = alpha < reference;
    bool _369;
    if (_363)
    {
        _369 = (function & 1u) != 0u;
    }
    else
    {
        _369 = _363;
    }
    bool _382;
    if (!_369)
    {
        bool _375 = alpha == reference;
        bool _381;
        if (_375)
        {
            _381 = (function & 2u) != 0u;
        }
        else
        {
            _381 = _375;
        }
        _382 = _381;
    }
    else
    {
        _382 = _369;
    }
    bool _396;
    if (!_382)
    {
        bool _388 = alpha > reference;
        bool _395;
        if (_388)
        {
            _395 = (function & 4u) != 0u;
        }
        else
        {
            _395 = _388;
        }
        _396 = _395;
    }
    else
    {
        _396 = _382;
    }
    return _396;
}

void frag_main()
{
    float3 position = v_world;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float shadow = 1.0f;
    float3 param = position;
    float3 param_1 = normal;
    float3 param_2 = reflection;
    float param_3 = shadow;
    float param_4 = view_factor;
    Light light = gather_light(param, param_1, param_2, param_3, param_4);
    float4 surface = surface_color();
    float3 lighting = (_188_car_scene[40].xyz + _152_car_material[3].xyz) + light.diffuse;
    float3 param_5 = surface.xyz;
    float3 param_6 = v_color.xyz;
    float3 param_7 = times(param_5, param_6);
    float3 param_8 = lighting;
    float3 _448 = times(param_7, param_8) + light.specular;
    float4 color;
    color.x = _448.x;
    color.y = _448.y;
    color.z = _448.z;
    color.w = surface.w * v_color.w;
    color.w = clamp(color.w, 0.0f, 1.0f);
    float param_9 = color.w;
    if (!alpha_test(param_9))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_uv01 = stage_input.v_uv01;
    v_layers = stage_input.v_layers;
    v_world = stage_input.v_world;
    v_color = stage_input.v_color;
    v_tangent = stage_input.v_tangent;
    v_uv2 = stage_input.v_uv2;
    v_shadow = stage_input.v_shadow;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_5[] = R"hlsl(struct Light
{
    float3 diffuse;
    float3 specular;
};

static const Light _124 = { 0.0f.xxx, 0.0f.xxx };

cbuffer CarScene : register(b0)
{
    float4 _142_car_scene[69] : packoffset(c0);
};

cbuffer CarMaterial : register(b3)
{
    float4 _166_car_material[9] : packoffset(c0);
};


static float3 v_normal;
static float3 v_world;
static float4 v_color;
static float4 out_color;
static float4 v_tangent;
static float4 v_uv01;
static float2 v_uv2;
static float4 v_shadow;
static uint2 v_layers;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    return v_normal;
}

float light_facing(float cosine)
{
    return max(cosine, 0.0f);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _74 = color * factor;
    bool3 _77 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_77.x ? 0.0f.xxx.x : _74.x, _77.y ? 0.0f.xxx.y : _74.y, _77.z ? 0.0f.xxx.z : _74.z);
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _124;
    for (int i = 0; i < 3; i++)
    {
        float3 direction = _142_car_scene[5 + i].xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param = dot(normal, direction);
        float3 diffuse = (_142_car_scene[41 + i].xyz * _166_car_material[3].w) * light_facing(param);
        float3 param_1 = diffuse;
        float param_2 = reach;
        light.diffuse += scale_color(param_1, param_2);
    }
    float _260;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float3 to_light = _142_car_scene[8 + i_1].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = _142_car_scene[16 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _142_car_scene[32 + i_1];
        float cosine = dot(direction_1, _142_car_scene[24 + i_1].xyz);
        if (cosine > cone.x)
        {
            _260 = 1.0f;
        }
        else
        {
            _260 = (cosine - cone.y) * cone.z;
        }
        float spot = _260;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_3 = dot(normal, direction_1);
            float3 param_4 = _142_car_scene[47 + i_1].xyz * _166_car_material[3].w;
            float param_5 = light_facing(param_3);
            float3 diffuse_1 = scale_color(param_4, param_5);
            float3 param_6 = diffuse_1;
            float param_7 = strength;
            light.diffuse += scale_color(param_6, param_7);
        }
    }
    return light;
}

float4 surface_color()
{
    return 1.0f.xxxx;
}

float times(float a, float b)
{
    float _56;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _56 = 0.0f;
    }
    else
    {
        _56 = a * b;
    }
    return _56;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
}

bool alpha_test(float alpha)
{
    uint function = uint(_166_car_material[6].x) & 7u;
    float reference = _166_car_material[6].y;
    bool _325 = alpha < reference;
    bool _331;
    if (_325)
    {
        _331 = (function & 1u) != 0u;
    }
    else
    {
        _331 = _325;
    }
    bool _344;
    if (!_331)
    {
        bool _337 = alpha == reference;
        bool _343;
        if (_337)
        {
            _343 = (function & 2u) != 0u;
        }
        else
        {
            _343 = _337;
        }
        _344 = _343;
    }
    else
    {
        _344 = _331;
    }
    bool _358;
    if (!_344)
    {
        bool _350 = alpha > reference;
        bool _357;
        if (_350)
        {
            _357 = (function & 4u) != 0u;
        }
        else
        {
            _357 = _350;
        }
        _358 = _357;
    }
    else
    {
        _358 = _344;
    }
    return _358;
}

void frag_main()
{
    float3 position = v_world;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float shadow = 1.0f;
    float3 param = position;
    float3 param_1 = normal;
    float3 param_2 = reflection;
    float param_3 = shadow;
    float param_4 = view_factor;
    Light light = gather_light(param, param_1, param_2, param_3, param_4);
    float4 surface = surface_color();
    float3 lighting = (_142_car_scene[40].xyz + _166_car_material[3].xyz) + light.diffuse;
    float3 param_5 = surface.xyz;
    float3 param_6 = v_color.xyz;
    float3 param_7 = times(param_5, param_6);
    float3 param_8 = lighting;
    float3 _411 = times(param_7, param_8) + light.specular;
    float4 color;
    color.x = _411.x;
    color.y = _411.y;
    color.z = _411.z;
    color.w = surface.w * v_color.w;
    float param_9 = color.w;
    if (!alpha_test(param_9))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_world = stage_input.v_world;
    v_color = stage_input.v_color;
    v_tangent = stage_input.v_tangent;
    v_uv01 = stage_input.v_uv01;
    v_uv2 = stage_input.v_uv2;
    v_shadow = stage_input.v_shadow;
    v_layers = stage_input.v_layers;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_6[] = R"hlsl(struct Light
{
    float3 diffuse;
    float3 specular;
};

static const Light _171 = { 0.0f.xxx, 0.0f.xxx };

cbuffer CarMaterial : register(b3)
{
    float4 _151_car_material[9] : packoffset(c0);
};

cbuffer CarScene : register(b0)
{
    float4 _187_car_scene[69] : packoffset(c0);
};

Texture2DArray<float4> t0 : register(t0);
SamplerState s0 : register(s1);

static float3 v_normal;
static float4 v_uv01;
static uint2 v_layers;
static float3 v_world;
static float4 v_color;
static float4 out_color;
static float4 v_tangent;
static float2 v_uv2;
static float4 v_shadow;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    return v_normal;
}

float light_facing(float cosine)
{
    return max(cosine, 0.0f);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _74 = color * factor;
    bool3 _77 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_77.x ? 0.0f.xxx.x : _74.x, _77.y ? 0.0f.xxx.y : _74.y, _77.z ? 0.0f.xxx.z : _74.z);
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _171;
    for (int i = 0; i < 3; i++)
    {
        float3 direction = _187_car_scene[5 + i].xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param = dot(normal, direction);
        float3 diffuse = (_187_car_scene[41 + i].xyz * _151_car_material[3].w) * light_facing(param);
        float3 param_1 = diffuse;
        float param_2 = reach;
        light.diffuse += scale_color(param_1, param_2);
    }
    float _297;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float3 to_light = _187_car_scene[8 + i_1].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = _187_car_scene[16 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _187_car_scene[32 + i_1];
        float cosine = dot(direction_1, _187_car_scene[24 + i_1].xyz);
        if (cosine > cone.x)
        {
            _297 = 1.0f;
        }
        else
        {
            _297 = (cosine - cone.y) * cone.z;
        }
        float spot = _297;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_3 = dot(normal, direction_1);
            float3 param_4 = _187_car_scene[47 + i_1].xyz * _151_car_material[3].w;
            float param_5 = light_facing(param_3);
            float3 diffuse_1 = scale_color(param_4, param_5);
            float3 param_6 = diffuse_1;
            float param_7 = strength;
            light.diffuse += scale_color(param_6, param_7);
        }
    }
    return light;
}

float4 surface_color()
{
    float4 texel = t0.Sample(s0, float3(v_uv01.xy, float(v_layers.x)));
    return float4(texel.xyz, texel.w * _151_car_material[5].x);
}

float times(float a, float b)
{
    float _56;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _56 = 0.0f;
    }
    else
    {
        _56 = a * b;
    }
    return _56;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
}

bool alpha_test(float alpha)
{
    uint function = uint(_151_car_material[6].x) & 7u;
    float reference = _151_car_material[6].y;
    bool _362 = alpha < reference;
    bool _368;
    if (_362)
    {
        _368 = (function & 1u) != 0u;
    }
    else
    {
        _368 = _362;
    }
    bool _381;
    if (!_368)
    {
        bool _374 = alpha == reference;
        bool _380;
        if (_374)
        {
            _380 = (function & 2u) != 0u;
        }
        else
        {
            _380 = _374;
        }
        _381 = _380;
    }
    else
    {
        _381 = _368;
    }
    bool _395;
    if (!_381)
    {
        bool _387 = alpha > reference;
        bool _394;
        if (_387)
        {
            _394 = (function & 4u) != 0u;
        }
        else
        {
            _394 = _387;
        }
        _395 = _394;
    }
    else
    {
        _395 = _381;
    }
    return _395;
}

void frag_main()
{
    float3 position = v_world;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float shadow = 1.0f;
    float3 param = position;
    float3 param_1 = normal;
    float3 param_2 = reflection;
    float param_3 = shadow;
    float param_4 = view_factor;
    Light light = gather_light(param, param_1, param_2, param_3, param_4);
    float4 surface = surface_color();
    float3 lighting = (_187_car_scene[40].xyz + _151_car_material[3].xyz) + light.diffuse;
    float3 param_5 = surface.xyz;
    float3 param_6 = v_color.xyz;
    float3 param_7 = times(param_5, param_6);
    float3 param_8 = lighting;
    float3 _447 = times(param_7, param_8) + light.specular;
    float4 color;
    color.x = _447.x;
    color.y = _447.y;
    color.z = _447.z;
    color.w = surface.w * v_color.w;
    float param_9 = color.w;
    if (!alpha_test(param_9))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_uv01 = stage_input.v_uv01;
    v_layers = stage_input.v_layers;
    v_world = stage_input.v_world;
    v_color = stage_input.v_color;
    v_tangent = stage_input.v_tangent;
    v_uv2 = stage_input.v_uv2;
    v_shadow = stage_input.v_shadow;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_7[] = R"hlsl(struct Light
{
    float3 diffuse;
    float3 specular;
};

static const Light _180 = { 0.0f.xxx, 0.0f.xxx };

cbuffer CarMaterial : register(b3)
{
    float4 _163_car_material[9] : packoffset(c0);
};

cbuffer CarScene : register(b0)
{
    float4 _200_car_scene[69] : packoffset(c0);
};


static float3 v_normal;
static float3 v_world;
static float4 v_color;
static float4 out_color;
static float4 v_tangent;
static float4 v_uv01;
static float2 v_uv2;
static float4 v_shadow;
static uint2 v_layers;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    return v_normal;
}

float fresnel(float3 normal, float3 to_eye)
{
    return 1.0f;
}

float3 specular_color()
{
    float3 color = _163_car_material[4].xyz;
    return color;
}

float light_facing(float cosine)
{
    return max(cosine, 0.0f);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _105 = color * factor;
    bool3 _108 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_108.x ? 0.0f.xxx.x : _105.x, _108.y ? 0.0f.xxx.y : _105.y, _108.z ? 0.0f.xxx.z : _105.z);
}

float highlight_cosine(float3 reflection, float3 direction)
{
    return dot(reflection, direction);
}

float specular_power(float cosine, float shininess)
{
    float log_cosine = max(log2(max(cosine, 0.0f)), -3.4028234663852885981170418348452e+38f);
    return exp2(shininess * log_cosine);
}

float highlight_facing(float3 normal, float3 direction)
{
    return 1.0f;
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _180;
    float3 material_specular = specular_color() * view_factor;
    for (int i = 0; i < 3; i++)
    {
        float3 direction = _200_car_scene[5 + i].xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param = dot(normal, direction);
        float3 diffuse = (_200_car_scene[41 + i].xyz * _163_car_material[3].w) * light_facing(param);
        float3 param_1 = diffuse;
        float param_2 = reach;
        light.diffuse += scale_color(param_1, param_2);
        float3 param_3 = reflection;
        float3 param_4 = direction;
        float param_5 = highlight_cosine(param_3, param_4);
        float param_6 = _163_car_material[2].x;
        float3 param_7 = _200_car_scene[44 + i].xyz * material_specular;
        float param_8 = specular_power(param_5, param_6);
        float3 highlight = scale_color(param_7, param_8);
        float3 param_9 = normal;
        float3 param_10 = direction;
        float3 param_11 = highlight;
        float param_12 = highlight_facing(param_9, param_10);
        highlight = scale_color(param_11, param_12);
        float3 param_13 = highlight;
        float param_14 = reach;
        light.specular += scale_color(param_13, param_14);
    }
    float _352;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float3 to_light = _200_car_scene[8 + i_1].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = _200_car_scene[16 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _200_car_scene[32 + i_1];
        float cosine = dot(direction_1, _200_car_scene[24 + i_1].xyz);
        if (cosine > cone.x)
        {
            _352 = 1.0f;
        }
        else
        {
            _352 = (cosine - cone.y) * cone.z;
        }
        float spot = _352;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_15 = dot(normal, direction_1);
            float3 param_16 = _200_car_scene[47 + i_1].xyz * _163_car_material[3].w;
            float param_17 = light_facing(param_15);
            float3 diffuse_1 = scale_color(param_16, param_17);
            float3 param_18 = diffuse_1;
            float param_19 = strength;
            light.diffuse += scale_color(param_18, param_19);
            float3 param_20 = reflection;
            float3 param_21 = direction_1;
            float param_22 = highlight_cosine(param_20, param_21);
            float param_23 = _163_car_material[2].x;
            float3 param_24 = _200_car_scene[55 + i_1].xyz * material_specular;
            float param_25 = specular_power(param_22, param_23);
            float3 highlight_1 = scale_color(param_24, param_25);
            float3 param_26 = normal;
            float3 param_27 = direction_1;
            float3 param_28 = highlight_1;
            float param_29 = highlight_facing(param_26, param_27);
            highlight_1 = scale_color(param_28, param_29);
            float3 param_30 = highlight_1;
            float param_31 = strength;
            light.specular += scale_color(param_30, param_31);
        }
    }
    return light;
}

float4 surface_color()
{
    return 1.0f.xxxx;
}

float times(float a, float b)
{
    float _87;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _87 = 0.0f;
    }
    else
    {
        _87 = a * b;
    }
    return _87;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
}

bool alpha_test(float alpha)
{
    uint function = uint(_163_car_material[6].x) & 7u;
    float reference = _163_car_material[6].y;
    bool _457 = alpha < reference;
    bool _463;
    if (_457)
    {
        _463 = (function & 1u) != 0u;
    }
    else
    {
        _463 = _457;
    }
    bool _476;
    if (!_463)
    {
        bool _469 = alpha == reference;
        bool _475;
        if (_469)
        {
            _475 = (function & 2u) != 0u;
        }
        else
        {
            _475 = _469;
        }
        _476 = _475;
    }
    else
    {
        _476 = _463;
    }
    bool _490;
    if (!_476)
    {
        bool _482 = alpha > reference;
        bool _489;
        if (_482)
        {
            _489 = (function & 4u) != 0u;
        }
        else
        {
            _489 = _482;
        }
        _490 = _489;
    }
    else
    {
        _490 = _476;
    }
    return _490;
}

void frag_main()
{
    float3 position = v_world;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float3 to_eye = normalize(_200_car_scene[4].xyz - position);
    reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 param = normal;
    float3 param_1 = to_eye;
    view_factor = fresnel(param, param_1);
    float shadow = 1.0f;
    float3 param_2 = position;
    float3 param_3 = normal;
    float3 param_4 = reflection;
    float param_5 = shadow;
    float param_6 = view_factor;
    Light light = gather_light(param_2, param_3, param_4, param_5, param_6);
    float4 surface = surface_color();
    float3 lighting = (_200_car_scene[40].xyz + _163_car_material[3].xyz) + light.diffuse;
    float3 param_7 = surface.xyz;
    float3 param_8 = v_color.xyz;
    float3 param_9 = times(param_7, param_8);
    float3 param_10 = lighting;
    float3 _564 = times(param_9, param_10) + light.specular;
    float4 color;
    color.x = _564.x;
    color.y = _564.y;
    color.z = _564.z;
    color.w = surface.w * v_color.w;
    float param_11 = color.w;
    if (!alpha_test(param_11))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_world = stage_input.v_world;
    v_color = stage_input.v_color;
    v_tangent = stage_input.v_tangent;
    v_uv01 = stage_input.v_uv01;
    v_uv2 = stage_input.v_uv2;
    v_shadow = stage_input.v_shadow;
    v_layers = stage_input.v_layers;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_8[] = R"hlsl(struct Light
{
    float3 diffuse;
    float3 specular;
};

static const Light _221 = { 0.0f.xxx, 0.0f.xxx };

cbuffer CarMaterial : register(b3)
{
    float4 _182_car_material[9] : packoffset(c0);
};

cbuffer CarScene : register(b0)
{
    float4 _241_car_scene[69] : packoffset(c0);
};

Texture2DArray<float4> t0 : register(t0);
SamplerState s0 : register(s1);

static float3 v_normal;
static float4 v_uv01;
static uint2 v_layers;
static float3 v_world;
static float4 v_color;
static float4 out_color;
static float4 v_tangent;
static float2 v_uv2;
static float4 v_shadow;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    return v_normal;
}

float fresnel(float3 normal, float3 to_eye)
{
    return 1.0f;
}

float3 specular_color()
{
    float3 color = _182_car_material[4].xyz;
    return color;
}

float light_facing(float cosine)
{
    return max(cosine, 0.0f);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _105 = color * factor;
    bool3 _108 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_108.x ? 0.0f.xxx.x : _105.x, _108.y ? 0.0f.xxx.y : _105.y, _108.z ? 0.0f.xxx.z : _105.z);
}

float highlight_cosine(float3 reflection, float3 direction)
{
    return dot(reflection, direction);
}

float specular_power(float cosine, float shininess)
{
    float log_cosine = max(log2(max(cosine, 0.0f)), -3.4028234663852885981170418348452e+38f);
    return exp2(shininess * log_cosine);
}

float highlight_facing(float3 normal, float3 direction)
{
    return 1.0f;
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _221;
    float3 material_specular = specular_color() * view_factor;
    for (int i = 0; i < 3; i++)
    {
        float3 direction = _241_car_scene[5 + i].xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param = dot(normal, direction);
        float3 diffuse = (_241_car_scene[41 + i].xyz * _182_car_material[3].w) * light_facing(param);
        float3 param_1 = diffuse;
        float param_2 = reach;
        light.diffuse += scale_color(param_1, param_2);
        float3 param_3 = reflection;
        float3 param_4 = direction;
        float param_5 = highlight_cosine(param_3, param_4);
        float param_6 = _182_car_material[2].x;
        float3 param_7 = _241_car_scene[44 + i].xyz * material_specular;
        float param_8 = specular_power(param_5, param_6);
        float3 highlight = scale_color(param_7, param_8);
        float3 param_9 = normal;
        float3 param_10 = direction;
        float3 param_11 = highlight;
        float param_12 = highlight_facing(param_9, param_10);
        highlight = scale_color(param_11, param_12);
        float3 param_13 = highlight;
        float param_14 = reach;
        light.specular += scale_color(param_13, param_14);
    }
    float _389;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float3 to_light = _241_car_scene[8 + i_1].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = _241_car_scene[16 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _241_car_scene[32 + i_1];
        float cosine = dot(direction_1, _241_car_scene[24 + i_1].xyz);
        if (cosine > cone.x)
        {
            _389 = 1.0f;
        }
        else
        {
            _389 = (cosine - cone.y) * cone.z;
        }
        float spot = _389;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_15 = dot(normal, direction_1);
            float3 param_16 = _241_car_scene[47 + i_1].xyz * _182_car_material[3].w;
            float param_17 = light_facing(param_15);
            float3 diffuse_1 = scale_color(param_16, param_17);
            float3 param_18 = diffuse_1;
            float param_19 = strength;
            light.diffuse += scale_color(param_18, param_19);
            float3 param_20 = reflection;
            float3 param_21 = direction_1;
            float param_22 = highlight_cosine(param_20, param_21);
            float param_23 = _182_car_material[2].x;
            float3 param_24 = _241_car_scene[55 + i_1].xyz * material_specular;
            float param_25 = specular_power(param_22, param_23);
            float3 highlight_1 = scale_color(param_24, param_25);
            float3 param_26 = normal;
            float3 param_27 = direction_1;
            float3 param_28 = highlight_1;
            float param_29 = highlight_facing(param_26, param_27);
            highlight_1 = scale_color(param_28, param_29);
            float3 param_30 = highlight_1;
            float param_31 = strength;
            light.specular += scale_color(param_30, param_31);
        }
    }
    return light;
}

float4 surface_color()
{
    float4 texel = t0.Sample(s0, float3(v_uv01.xy, float(v_layers.x)));
    return float4(texel.xyz, texel.w * _182_car_material[5].x);
}

float times(float a, float b)
{
    float _87;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _87 = 0.0f;
    }
    else
    {
        _87 = a * b;
    }
    return _87;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
}

bool alpha_test(float alpha)
{
    uint function = uint(_182_car_material[6].x) & 7u;
    float reference = _182_car_material[6].y;
    bool _494 = alpha < reference;
    bool _500;
    if (_494)
    {
        _500 = (function & 1u) != 0u;
    }
    else
    {
        _500 = _494;
    }
    bool _513;
    if (!_500)
    {
        bool _506 = alpha == reference;
        bool _512;
        if (_506)
        {
            _512 = (function & 2u) != 0u;
        }
        else
        {
            _512 = _506;
        }
        _513 = _512;
    }
    else
    {
        _513 = _500;
    }
    bool _527;
    if (!_513)
    {
        bool _519 = alpha > reference;
        bool _526;
        if (_519)
        {
            _526 = (function & 4u) != 0u;
        }
        else
        {
            _526 = _519;
        }
        _527 = _526;
    }
    else
    {
        _527 = _513;
    }
    return _527;
}

void frag_main()
{
    float3 position = v_world;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float3 to_eye = normalize(_241_car_scene[4].xyz - position);
    reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 param = normal;
    float3 param_1 = to_eye;
    view_factor = fresnel(param, param_1);
    float shadow = 1.0f;
    float3 param_2 = position;
    float3 param_3 = normal;
    float3 param_4 = reflection;
    float param_5 = shadow;
    float param_6 = view_factor;
    Light light = gather_light(param_2, param_3, param_4, param_5, param_6);
    float4 surface = surface_color();
    float3 lighting = (_241_car_scene[40].xyz + _182_car_material[3].xyz) + light.diffuse;
    float3 param_7 = surface.xyz;
    float3 param_8 = v_color.xyz;
    float3 param_9 = times(param_7, param_8);
    float3 param_10 = lighting;
    float3 _600 = times(param_9, param_10) + light.specular;
    float4 color;
    color.x = _600.x;
    color.y = _600.y;
    color.z = _600.z;
    color.w = surface.w * v_color.w;
    float param_11 = color.w;
    if (!alpha_test(param_11))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_uv01 = stage_input.v_uv01;
    v_layers = stage_input.v_layers;
    v_world = stage_input.v_world;
    v_color = stage_input.v_color;
    v_tangent = stage_input.v_tangent;
    v_uv2 = stage_input.v_uv2;
    v_shadow = stage_input.v_shadow;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_ps_9[] = R"hlsl(struct Light
{
    float3 diffuse;
    float3 specular;
};

static const Light _182 = { 0.0f.xxx, 0.0f.xxx };

cbuffer CarMaterial : register(b3)
{
    float4 _165_car_material[9] : packoffset(c0);
};

cbuffer CarScene : register(b0)
{
    float4 _202_car_scene[69] : packoffset(c0);
};


static float3 v_normal;
static float3 v_world;
static float4 v_color;
static float4 out_color;
static float4 v_tangent;
static float4 v_uv01;
static float2 v_uv2;
static float4 v_shadow;
static uint2 v_layers;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    return normalize(v_normal);
}

float fresnel(float3 normal, float3 to_eye)
{
    return 1.0f;
}

float3 specular_color()
{
    float3 color = _165_car_material[4].xyz;
    return color;
}

float light_facing(float cosine)
{
    return max(cosine, 0.0f);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _106 = color * factor;
    bool3 _109 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_109.x ? 0.0f.xxx.x : _106.x, _109.y ? 0.0f.xxx.y : _106.y, _109.z ? 0.0f.xxx.z : _106.z);
}

float highlight_cosine(float3 reflection, float3 direction)
{
    return dot(reflection, direction);
}

float specular_power(float cosine, float shininess)
{
    float log_cosine = max(log2(max(cosine, 9.9999997473787516355514526367188e-06f)), -3.4028234663852885981170418348452e+38f);
    return exp2(shininess * log_cosine);
}

float highlight_facing(float3 normal, float3 direction)
{
    return 1.0f;
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _182;
    float3 material_specular = specular_color() * view_factor;
    for (int i = 0; i < 3; i++)
    {
        float3 direction = _202_car_scene[5 + i].xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param = dot(normal, direction);
        float3 diffuse = (_202_car_scene[41 + i].xyz * _165_car_material[3].w) * light_facing(param);
        float3 param_1 = diffuse;
        float param_2 = reach;
        light.diffuse += scale_color(param_1, param_2);
        float3 param_3 = reflection;
        float3 param_4 = direction;
        float param_5 = highlight_cosine(param_3, param_4);
        float param_6 = _165_car_material[2].x;
        float3 param_7 = _202_car_scene[44 + i].xyz * material_specular;
        float param_8 = specular_power(param_5, param_6);
        float3 highlight = scale_color(param_7, param_8);
        float3 param_9 = normal;
        float3 param_10 = direction;
        float3 param_11 = highlight;
        float param_12 = highlight_facing(param_9, param_10);
        highlight = scale_color(param_11, param_12);
        float3 param_13 = highlight;
        float param_14 = reach;
        light.specular += scale_color(param_13, param_14);
    }
    float _354;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float3 to_light = _202_car_scene[8 + i_1].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = _202_car_scene[16 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _202_car_scene[32 + i_1];
        float cosine = dot(direction_1, _202_car_scene[24 + i_1].xyz);
        if (cosine > cone.x)
        {
            _354 = 1.0f;
        }
        else
        {
            _354 = (cosine - cone.y) * cone.z;
        }
        float spot = _354;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_15 = dot(normal, direction_1);
            float3 param_16 = _202_car_scene[47 + i_1].xyz * _165_car_material[3].w;
            float param_17 = light_facing(param_15);
            float3 diffuse_1 = scale_color(param_16, param_17);
            float3 param_18 = diffuse_1;
            float param_19 = strength;
            light.diffuse += scale_color(param_18, param_19);
            float3 param_20 = reflection;
            float3 param_21 = direction_1;
            float param_22 = highlight_cosine(param_20, param_21);
            float param_23 = _165_car_material[2].x;
            float3 param_24 = _202_car_scene[55 + i_1].xyz * material_specular;
            float param_25 = specular_power(param_22, param_23);
            float3 highlight_1 = scale_color(param_24, param_25);
            float3 param_26 = normal;
            float3 param_27 = direction_1;
            float3 param_28 = highlight_1;
            float param_29 = highlight_facing(param_26, param_27);
            highlight_1 = scale_color(param_28, param_29);
            float3 param_30 = highlight_1;
            float param_31 = strength;
            light.specular += scale_color(param_30, param_31);
        }
    }
    return light;
}

float4 surface_color()
{
    return 1.0f.xxxx;
}

float times(float a, float b)
{
    float _88;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _88 = 0.0f;
    }
    else
    {
        _88 = a * b;
    }
    return _88;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
}

bool alpha_test(float alpha)
{
    uint function = uint(_165_car_material[6].x) & 7u;
    float reference = _165_car_material[6].y;
    bool _459 = alpha < reference;
    bool _465;
    if (_459)
    {
        _465 = (function & 1u) != 0u;
    }
    else
    {
        _465 = _459;
    }
    bool _478;
    if (!_465)
    {
        bool _471 = alpha == reference;
        bool _477;
        if (_471)
        {
            _477 = (function & 2u) != 0u;
        }
        else
        {
            _477 = _471;
        }
        _478 = _477;
    }
    else
    {
        _478 = _465;
    }
    bool _492;
    if (!_478)
    {
        bool _484 = alpha > reference;
        bool _491;
        if (_484)
        {
            _491 = (function & 4u) != 0u;
        }
        else
        {
            _491 = _484;
        }
        _492 = _491;
    }
    else
    {
        _492 = _478;
    }
    return _492;
}

void frag_main()
{
    float3 position = v_world;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float3 to_eye = normalize(_202_car_scene[4].xyz - position);
    reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 param = normal;
    float3 param_1 = to_eye;
    view_factor = fresnel(param, param_1);
    float shadow = 1.0f;
    float3 param_2 = position;
    float3 param_3 = normal;
    float3 param_4 = reflection;
    float param_5 = shadow;
    float param_6 = view_factor;
    Light light = gather_light(param_2, param_3, param_4, param_5, param_6);
    float4 surface = surface_color();
    float3 lighting = (_202_car_scene[40].xyz + _165_car_material[3].xyz) + light.diffuse;
    float3 param_7 = surface.xyz;
    float3 param_8 = v_color.xyz;
    float3 param_9 = times(param_7, param_8);
    float3 param_10 = lighting;
    float3 _566 = times(param_9, param_10) + light.specular;
    float4 color;
    color.x = _566.x;
    color.y = _566.y;
    color.z = _566.z;
    color.w = surface.w * v_color.w;
    color.w = clamp(color.w, 0.0f, 1.0f);
    if (_202_car_scene[68].x != 0.0f)
    {
        float4 _590 = color;
        float3 _593 = max(_590.xyz, 0.0f.xxx);
        color.x = _593.x;
        color.y = _593.y;
        color.z = _593.z;
    }
    float param_11 = color.w;
    if (!alpha_test(param_11))
    {
        discard;
    }
    out_color = color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_world = stage_input.v_world;
    v_color = stage_input.v_color;
    v_tangent = stage_input.v_tangent;
    v_uv01 = stage_input.v_uv01;
    v_uv2 = stage_input.v_uv2;
    v_shadow = stage_input.v_shadow;
    v_layers = stage_input.v_layers;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_vs_0[] = R"hlsl(cbuffer CarObject : register(b1)
{
    float4 _26_car_object[128] : packoffset(c0);
};

cbuffer CarMaterial : register(b3)
{
    float4 _212_car_material[9] : packoffset(c0);
};

cbuffer CarScene : register(b0)
{
    float4 _263_car_scene[69] : packoffset(c0);
};


static float4 gl_Position;
static uint in_part;
static float4 in_position;
static float3 v_world;
static float4 in_normal;
static float3 v_normal;
static float4 v_tangent;
static float4 in_tangent;
static float4 v_color;
static float4 in_color;
static float4 in_offsets01;
static float4 in_offsets23;
static float4 v_uv01;
static float4 in_uv0;
static float4 in_uv1;
static float2 v_uv2;
static float4 in_uv2;
static float4 v_shadow;
static uint2 v_layers;
static uint2 in_layers;

struct SPIRV_Cross_Input
{
    float4 in_position : TEXCOORD0;
    float4 in_normal : TEXCOORD1;
    float4 in_tangent : TEXCOORD2;
    float4 in_color : TEXCOORD3;
    float4 in_uv0 : TEXCOORD4;
    float4 in_uv1 : TEXCOORD5;
    float4 in_uv2 : TEXCOORD6;
    uint2 in_layers : TEXCOORD7;
    float4 in_offsets01 : TEXCOORD8;
    float4 in_offsets23 : TEXCOORD9;
    uint in_part : TEXCOORD10;
};

struct SPIRV_Cross_Output
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
    float4 gl_Position : SV_Position;
};

float4x4 object_matrix(int first)
{
    return float4x4(float4(_26_car_object[first]), float4(_26_car_object[first + 1]), float4(_26_car_object[first + 2]), float4(_26_car_object[first + 3]));
}

float3 normalized(float3 v)
{
    float d = dot(v, v);
    float3 _80;
    if (d > 0.0f)
    {
        _80 = v * rsqrt(d);
    }
    else
    {
        _80 = 0.0f.xxx;
    }
    return _80;
}

void vert_main()
{
    int part = int(min(in_part, 15u));
    int first = part * 8;
    int param = first + 0;
    float4x4 wvp = object_matrix(param);
    int param_1 = first + 4;
    float4x4 world_matrix = object_matrix(param_1);
    float4 position = float4(in_position.xyz, 1.0f);
    float4 clip = mul(position, wvp);
    gl_Position = float4(clip.x, -clip.y, clip.z, clip.w);
    float4 world = mul(position, world_matrix);
    v_world = world.xyz;
    float3x3 rotation = float3x3(float3(world_matrix[0].xyz), float3(world_matrix[1].xyz), float3(world_matrix[2].xyz));
    float3 normal = mul(in_normal.xyz, rotation);
    v_normal = normal;
    float3 param_2 = mul(in_tangent.xyz, rotation);
    v_tangent = float4(normalized(param_2), in_tangent.w);
    v_color = in_color * _212_car_material[0];
    float4 offsets01 = in_offsets01 + _212_car_material[7];
    float2 offsets23 = in_offsets23.xy + _212_car_material[8].xy;
    v_uv01 = float4(in_uv0.xy + offsets01.xy, in_uv1.xy + offsets01.zw);
    v_uv2 = in_uv2.xy + offsets23;
    float4x4 shadow = float4x4(float4(_263_car_scene[63]), float4(_263_car_scene[64]), float4(_263_car_scene[65]), float4(_263_car_scene[66]));
    v_shadow = mul(world, shadow);
    v_layers = in_layers;
    gl_Position.y = -gl_Position.y;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_part = stage_input.in_part;
    in_position = stage_input.in_position;
    in_normal = stage_input.in_normal;
    in_tangent = stage_input.in_tangent;
    in_color = stage_input.in_color;
    in_offsets01 = stage_input.in_offsets01;
    in_offsets23 = stage_input.in_offsets23;
    in_uv0 = stage_input.in_uv0;
    in_uv1 = stage_input.in_uv1;
    in_uv2 = stage_input.in_uv2;
    in_layers = stage_input.in_layers;
    vert_main();
    SPIRV_Cross_Output stage_output;
    stage_output.gl_Position = gl_Position;
    stage_output.v_world = v_world;
    stage_output.v_normal = v_normal;
    stage_output.v_tangent = v_tangent;
    stage_output.v_color = v_color;
    stage_output.v_uv01 = v_uv01;
    stage_output.v_uv2 = v_uv2;
    stage_output.v_shadow = v_shadow;
    stage_output.v_layers = v_layers;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_car_vs_1[] = R"hlsl(cbuffer CarObject : register(b1)
{
    float4 _26_car_object[128] : packoffset(c0);
};

cbuffer CarMaterial : register(b3)
{
    float4 _215_car_material[9] : packoffset(c0);
};

cbuffer CarScene : register(b0)
{
    float4 _266_car_scene[69] : packoffset(c0);
};


static float4 gl_Position;
static uint in_part;
static float4 in_position;
static float3 v_world;
static float4 in_normal;
static float3 v_normal;
static float4 v_tangent;
static float4 in_tangent;
static float4 v_color;
static float4 in_color;
static float4 in_offsets01;
static float4 in_offsets23;
static float4 v_uv01;
static float4 in_uv0;
static float4 in_uv1;
static float2 v_uv2;
static float4 in_uv2;
static float4 v_shadow;
static uint2 v_layers;
static uint2 in_layers;

struct SPIRV_Cross_Input
{
    float4 in_position : TEXCOORD0;
    float4 in_normal : TEXCOORD1;
    float4 in_tangent : TEXCOORD2;
    float4 in_color : TEXCOORD3;
    float4 in_uv0 : TEXCOORD4;
    float4 in_uv1 : TEXCOORD5;
    float4 in_uv2 : TEXCOORD6;
    uint2 in_layers : TEXCOORD7;
    float4 in_offsets01 : TEXCOORD8;
    float4 in_offsets23 : TEXCOORD9;
    uint in_part : TEXCOORD10;
};

struct SPIRV_Cross_Output
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_uv01 : TEXCOORD4;
    float2 v_uv2 : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    nointerpolation uint2 v_layers : TEXCOORD7;
    float4 gl_Position : SV_Position;
};

float4x4 object_matrix(int first)
{
    return float4x4(float4(_26_car_object[first]), float4(_26_car_object[first + 1]), float4(_26_car_object[first + 2]), float4(_26_car_object[first + 3]));
}

float3 normalized(float3 v)
{
    float d = dot(v, v);
    float3 _80;
    if (d > 0.0f)
    {
        _80 = v * rsqrt(d);
    }
    else
    {
        _80 = 0.0f.xxx;
    }
    return _80;
}

void vert_main()
{
    int part = int(min(in_part, 15u));
    int first = part * 8;
    int param = first + 0;
    float4x4 wvp = object_matrix(param);
    int param_1 = first + 4;
    float4x4 world_matrix = object_matrix(param_1);
    float4 position = float4(in_position.xyz, 1.0f);
    float4 clip = mul(position, wvp);
    gl_Position = float4(clip.x, -clip.y, clip.z, clip.w);
    float4 world = mul(position, world_matrix);
    v_world = world.xyz;
    float3x3 rotation = float3x3(float3(world_matrix[0].xyz), float3(world_matrix[1].xyz), float3(world_matrix[2].xyz));
    float3 normal = mul(in_normal.xyz, rotation);
    float3 param_2 = normal;
    normal = normalized(param_2);
    v_normal = normal;
    float3 param_3 = mul(in_tangent.xyz, rotation);
    v_tangent = float4(normalized(param_3), in_tangent.w);
    v_color = in_color * _215_car_material[0];
    float4 offsets01 = in_offsets01 + _215_car_material[7];
    float2 offsets23 = in_offsets23.xy + _215_car_material[8].xy;
    v_uv01 = float4(in_uv0.xy + offsets01.xy, in_uv1.xy + offsets01.zw);
    v_uv2 = in_uv2.xy + offsets23;
    float4x4 shadow = float4x4(float4(_266_car_scene[63]), float4(_266_car_scene[64]), float4(_266_car_scene[65]), float4(_266_car_scene[66]));
    v_shadow = mul(world, shadow);
    v_layers = in_layers;
    gl_Position.y = -gl_Position.y;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_part = stage_input.in_part;
    in_position = stage_input.in_position;
    in_normal = stage_input.in_normal;
    in_tangent = stage_input.in_tangent;
    in_color = stage_input.in_color;
    in_offsets01 = stage_input.in_offsets01;
    in_offsets23 = stage_input.in_offsets23;
    in_uv0 = stage_input.in_uv0;
    in_uv1 = stage_input.in_uv1;
    in_uv2 = stage_input.in_uv2;
    in_layers = stage_input.in_layers;
    vert_main();
    SPIRV_Cross_Output stage_output;
    stage_output.gl_Position = gl_Position;
    stage_output.v_world = v_world;
    stage_output.v_normal = v_normal;
    stage_output.v_tangent = v_tangent;
    stage_output.v_color = v_color;
    stage_output.v_uv01 = v_uv01;
    stage_output.v_uv2 = v_uv2;
    stage_output.v_shadow = v_shadow;
    stage_output.v_layers = v_layers;
    return stage_output;
}
)hlsl";

// By kPrograms' vertex_hlsl and pixel_hlsl.
inline constexpr const char* kHlsl[] = {
    k_sm3_scene_car_ps_0,
    k_sm3_scene_car_ps_1,
    k_sm3_scene_car_ps_10,
    k_sm3_scene_car_ps_11,
    k_sm3_scene_car_ps_12,
    k_sm3_scene_car_ps_13,
    k_sm3_scene_car_ps_14,
    k_sm3_scene_car_ps_15,
    k_sm3_scene_car_ps_16,
    k_sm3_scene_car_ps_17,
    k_sm3_scene_car_ps_18,
    k_sm3_scene_car_ps_19,
    k_sm3_scene_car_ps_2,
    k_sm3_scene_car_ps_20,
    k_sm3_scene_car_ps_21,
    k_sm3_scene_car_ps_22,
    k_sm3_scene_car_ps_23,
    k_sm3_scene_car_ps_24,
    k_sm3_scene_car_ps_25,
    k_sm3_scene_car_ps_26,
    k_sm3_scene_car_ps_27,
    k_sm3_scene_car_ps_28,
    k_sm3_scene_car_ps_29,
    k_sm3_scene_car_ps_3,
    k_sm3_scene_car_ps_30,
    k_sm3_scene_car_ps_4,
    k_sm3_scene_car_ps_5,
    k_sm3_scene_car_ps_6,
    k_sm3_scene_car_ps_7,
    k_sm3_scene_car_ps_8,
    k_sm3_scene_car_ps_9,
    k_sm3_scene_car_vs_0,
    k_sm3_scene_car_vs_1,
};
#endif

}  // namespace native::d3d9::scene_cars
