// The interpolator slots (to_hlsl in compile_game.py): interpolator n in
// slot XE_SLOT_n if XE_SLOT_n_ON, as the renderer defines them.
#ifndef XE_SLOT_0
#define XE_SLOT_0 xe_slot_0
#define XE_SLOT_0_ON 1
#endif
#ifndef XE_SLOT_1
#define XE_SLOT_1 xe_slot_1
#define XE_SLOT_1_ON 1
#endif
#ifndef XE_SLOT_2
#define XE_SLOT_2 xe_slot_2
#define XE_SLOT_2_ON 1
#endif
#ifndef XE_SLOT_3
#define XE_SLOT_3 xe_slot_3
#define XE_SLOT_3_ON 1
#endif
#ifndef XE_SLOT_4
#define XE_SLOT_4 xe_slot_4
#define XE_SLOT_4_ON 1
#endif
#ifndef XE_SLOT_5
#define XE_SLOT_5 xe_slot_5
#define XE_SLOT_5_ON 1
#endif
#ifndef XE_SLOT_6
#define XE_SLOT_6 xe_slot_6
#define XE_SLOT_6_ON 1
#endif
#ifndef XE_SLOT_7
#define XE_SLOT_7 xe_slot_7
#define XE_SLOT_7_ON 1
#endif
#ifndef XE_SLOT_8
#define XE_SLOT_8 xe_slot_8
#define XE_SLOT_8_ON 1
#endif
#ifndef XE_SLOT_9
#define XE_SLOT_9 xe_slot_9
#define XE_SLOT_9_ON 1
#endif
#ifndef XE_SLOT_10
#define XE_SLOT_10 xe_slot_10
#define XE_SLOT_10_ON 1
#endif
#ifndef XE_SLOT_11
#define XE_SLOT_11 xe_slot_11
#define XE_SLOT_11_ON 1
#endif
#ifndef XE_SLOT_12
#define XE_SLOT_12 xe_slot_12
#define XE_SLOT_12_ON 1
#endif
#ifndef XE_SLOT_13
#define XE_SLOT_13 xe_slot_13
#define XE_SLOT_13_ON 1
#endif
#ifndef XE_SLOT_14
#define XE_SLOT_14 xe_slot_14
#define XE_SLOT_14_ON 1
#endif
#ifndef XE_SLOT_15
#define XE_SLOT_15 xe_slot_15
#define XE_SLOT_15_ON 1
#endif
struct Light
{
    float3 diffuse;
    float3 specular;
};

struct LightRange
{
    int count;
    int first;
    int _step;
};

#ifndef SPIRV_CROSS_CONSTANT_ID_901
#define SPIRV_CROSS_CONSTANT_ID_901 1
#endif
static const int SBX_FAMILY = SPIRV_CROSS_CONSTANT_ID_901;

static const float2 _476[16] = { float2(0.460799992084503173828125f, -2.40332794189453125f), float2(-0.708607971668243408203125f, -0.88883197307586669921875f), float2(1.92511999607086181640625f, -1.63020801544189453125f), float2(0.791552007198333740234375f, -2.0910079479217529296875f), float2(-0.9369599819183349609375f, -0.4352000057697296142578125f), float2(-1.23699200153350830078125f, -1.2267520427703857421875f), float2(1.7602560520172119140625f, -0.771071970462799072265625f), float2(-0.0511999987065792083740234375f, 0.10751999914646148681640625f), float2(-1.24108803272247314453125f, 1.16735994815826416015625f), float2(-1.89952003955841064453125f, -0.0040959999896585941314697265625f), float2(0.662527978420257568359375f, 0.18124799430370330810546875f), float2(0.700416028499603271484375f, 0.2795520126819610595703125f), float2(0.431104004383087158203125f, 0.83046400547027587890625f), float2(-1.48275196552276611328125f, 2.14527988433837890625f), float2(2.42380809783935546875f, 0.54988801479339599609375f), float2(0.555007994174957275390625f, 1.52678394317626953125f) };
static const Light _687 = { 0.0f.xxx, 0.0f.xxx };
static const LightRange _696 = { 3, 0, 1 };
static const LightRange _699 = { 4, 0, 1 };

#ifndef XE_STRUCTURED_BLOCKS
#define XE_STRUCTURED_BLOCKS 0
#endif
#if XE_STRUCTURED_BLOCKS
// The draw's constant blocks in one buffer (float4 units); xe_block_base: x the draw
// constants (b0), y the vertex float constants (b1), z the pixel float constants (b2),
// w the bools (2 entries) then the loops (32), as b3.
StructuredBuffer<float4> xe_blocks : register(t64);
static uint4 xe_block_base;
float4 xe_cb_draw(int i) { return xe_blocks[xe_block_base.x + uint(i)]; }
float4 xe_cb_fc(int i) { return xe_blocks[xe_block_base.z + uint(i)]; }
uint4 xe_cb_bools(int i) { return asuint(xe_blocks[xe_block_base.w + uint(i)]); }
int4 xe_cb_loops(int i) { return asint(xe_blocks[xe_block_base.w + 2u + uint(i)]); }
#else
cbuffer XeDrawConstants : register(b0)
{
    float4 _141_xe_draw[11] : packoffset(c0);
};

cbuffer XeBoolLoopConstants : register(b3)
{
    uint4 _179_xe_bools[2] : packoffset(c0);
    int4 _179_xe_loops[32] : packoffset(c2);
};

cbuffer XeFloatConstants : register(b2)
{
    float4 _612_xe_fc[78] : packoffset(c0);
};
float4 xe_cb_draw(int i) { return _141_xe_draw[i]; }
float4 xe_cb_fc(int i) { return _612_xe_fc[i]; }
uint4 xe_cb_bools(int i) { return _179_xe_bools[i]; }
int4 xe_cb_loops(int i) { return _179_xe_loops[i]; }
#endif

Texture2DArray<float4> sprefalphatx0_view : register(t0);
SamplerState sprefalphatx0_sampler : register(s3);
Texture2DArray<float4> spheretx0_view : register(t2);
SamplerState spheretx0_sampler : register(s5);
Texture2DArray<float4> dlshd00_view : register(t1);
SamplerState dlshd00_sampler : register(s4);

static float4 v_normal;
static float4 uv0;
static float4 v_position;
static float4 v_shadow;
static float4 v_color;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float4 xe_slot_0 : TEXCOORD0;
    float4 xe_slot_1 : TEXCOORD1;
    float4 xe_slot_2 : TEXCOORD2;
    float4 xe_slot_3 : TEXCOORD3;
    float4 xe_slot_4 : TEXCOORD4;
    float4 xe_slot_5 : TEXCOORD5;
    float4 xe_slot_6 : TEXCOORD6;
    float4 xe_slot_7 : TEXCOORD7;
    float4 xe_slot_8 : TEXCOORD8;
    float4 xe_slot_9 : TEXCOORD9;
    float4 xe_slot_10 : TEXCOORD10;
    float4 xe_slot_11 : TEXCOORD11;
    float4 xe_slot_12 : TEXCOORD12;
    float4 xe_slot_13 : TEXCOORD13;
    float4 xe_slot_14 : TEXCOORD14;
    float4 xe_slot_15 : TEXCOORD15;
#if XE_STRUCTURED_BLOCKS
    nointerpolation uint4 xe_block_base_in : TEXCOORD16;
#endif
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

float3 surface_normal()
{
    return normalize(v_normal.xyz);
}

float fresnel(float3 normal, float3 to_eye)
{
    float facing = 1.0f - max(dot(to_eye, normal), 0.0f);
    float square = facing * facing;
    return (((square * square) * facing) * 0.800000011920928955078125f) + 0.20000000298023223876953125f;
}

bool xe_bool(uint n)
{
    return (xe_cb_bools(n >> 7u)[(n >> 5u) & 3u] & (1u << (n & 31u))) != 0u;
}

bool in_light_frustum(float4 coords, out float2 uv, out float depth)
{
    float3 p = coords.xyz * (1.0f / coords.w);
    uv = float2((p.x * 0.5f) + 0.5f, 1.0f - ((p.y * 0.5f) + 0.5f));
    depth = p.z;
    bool _379 = abs(p.x) < 1.0f;
    bool _386;
    if (_379)
    {
        _386 = abs(p.y) < 1.0f;
    }
    else
    {
        _386 = _379;
    }
    bool _392;
    if (_386)
    {
        _392 = p.z < 1.0f;
    }
    else
    {
        _392 = _386;
    }
    bool _398;
    if (_392)
    {
        _398 = p.z > 0.0f;
    }
    else
    {
        _398 = _392;
    }
    return _398;
}

float xe_draw_texture_scale(uint stage)
{
    return xe_cb_draw(3u + (stage >> 2u))[stage & 3u];
}

float4 xe_texture_result(inout float4 texel, uint stage)
{
    uint param = stage & 31u;
    float reader_scale = xe_draw_texture_scale(param);
    if (reader_scale > 0.0f)
    {
        texel = clamp(texel * reader_scale, 0.0f.xxxx, 1.0f.xxxx);
    }
    else
    {
        if (reader_scale < 0.0f)
        {
            texel *= (-reader_scale);
        }
    }
    return texel;
}

float4 xe_tfetch2d(Texture2DArray<float4> view, SamplerState s, uint stage, float2 uv, float2 offset, float bias, bool computed_lod)
{
    uint _236_dummy_parameter;
    precise float2 _240 = offset / float2(int3(spvTextureSize(view, uint(0), _236_dummy_parameter)).xy);
    precise float2 _241 = uv + _240;
    float2 c = _241;
    if (computed_lod)
    {
        float gradient_scale = exp2(bias);
        precise float2 _252 = ddx_coarse(c) * gradient_scale;
        float2 dx = _252;
        precise float2 _257 = ddy_coarse(c) * gradient_scale;
        float2 dy = _257;
        float4 param = view.SampleGrad(s, float3(c, 0.0f), dx, dy);
        uint param_1 = stage;
        float4 _271 = xe_texture_result(param, param_1);
        return _271;
    }
    float4 param_2 = view.SampleLevel(s, float3(c, 0.0f), bias);
    uint param_3 = stage;
    float4 _285 = xe_texture_result(param_2, param_3);
    return _285;
}

float shadow_taps(Texture2DArray<float4> view, SamplerState s, uint fetch_constant, float4 coords, float map_size)
{
    float4 param = coords;
    float2 param_1;
    float param_2;
    bool _408 = in_light_frustum(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _408;
    float texel = 1.0f / map_size;
    float count = 0.0f;
    for (int k = 0; k < 16; k++)
    {
        uint param_3 = fetch_constant;
        float2 param_4 = uv + (_476[k] * texel);
        float2 param_5 = 0.00146484375f.xx;
        float param_6 = 0.0f;
        bool param_7 = true;
        float stored = xe_tfetch2d(view, s, param_3, param_4, param_5, param_6, param_7).x;
        if (stored < depth)
        {
            count += 1.0f;
        }
    }
    float _506;
    if (inside)
    {
        _506 = count / 16.0f;
    }
    else
    {
        _506 = 1.0f;
    }
    return _506;
}

float3 specular_color()
{
    float3 color = xe_cb_fc(66).xyz;
    uint param = 0u;
    float2 param_1 = uv0.xy;
    float2 param_2 = 0.00146484375f.xx;
    float param_3 = 0.0f;
    bool param_4 = true;
    color *= xe_tfetch2d(sprefalphatx0_view, sprefalphatx0_sampler, param, param_1, param_2, param_3, param_4).w;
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
    float3 _552 = color * factor;
    bool3 _555 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_555.x ? 0.0f.xxx.x : _552.x, _555.y ? 0.0f.xxx.y : _552.y, _555.z ? 0.0f.xxx.z : _552.z);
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
    Light light = _687;
    float3 material_specular = specular_color() * view_factor;
    LightRange directional = _696;
    LightRange points = _699;
    for (int n = 0, i = directional.first; n < directional.count; n++, i += directional._step)
    {
        float3 direction = xe_cb_fc(5 + i).xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param = dot(normal, direction);
        float3 diffuse = (xe_cb_fc(41 + i).xyz * xe_cb_fc(65).w) * light_facing(param);
        float3 param_1 = diffuse;
        float param_2 = reach;
        light.diffuse += scale_color(param_1, param_2);
        float3 param_3 = reflection;
        float3 param_4 = direction;
        float param_5 = highlight_cosine(param_3, param_4);
        float param_6 = xe_cb_fc(64).x;
        float3 param_7 = xe_cb_fc(44 + i).xyz * material_specular;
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
    float _870;
    for (int n_1 = 0, i_1 = points.first; n_1 < points.count; n_1++, i_1 += points._step)
    {
        float3 to_light = xe_cb_fc(8 + i_1).xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = xe_cb_fc(16 + i_1).xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = xe_cb_fc(32 + i_1);
        float cosine = dot(direction_1, xe_cb_fc(24 + i_1).xyz);
        if (cosine > cone.x)
        {
            _870 = 1.0f;
        }
        else
        {
            _870 = (cosine - cone.y) * cone.z;
        }
        float spot = _870;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_15 = dot(normal, direction_1);
            float3 param_16 = xe_cb_fc(47 + i_1).xyz * xe_cb_fc(65).w;
            float param_17 = light_facing(param_15);
            float3 diffuse_1 = scale_color(param_16, param_17);
            float3 param_18 = diffuse_1;
            float param_19 = strength;
            light.diffuse += scale_color(param_18, param_19);
            float3 param_20 = reflection;
            float3 param_21 = direction_1;
            float param_22 = highlight_cosine(param_20, param_21);
            float param_23 = xe_cb_fc(64).x;
            float3 param_24 = xe_cb_fc(55 + i_1).xyz * material_specular;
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
    uint param = 0u;
    float2 param_1 = uv0.xy;
    float2 param_2 = 0.00146484375f.xx;
    float param_3 = 0.0f;
    bool param_4 = true;
    float4 texel = xe_tfetch2d(sprefalphatx0_view, sprefalphatx0_sampler, param, param_1, param_2, param_3, param_4);
    float alpha = texel.w * 1.0f;
    return float4(lerp(texel.xyz, xe_cb_fc(63).xyz, alpha.xxx), xe_cb_fc(63).w);
}

float times(float a, float b)
{
    float _534;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _534 = 0.0f;
    }
    else
    {
        _534 = a * b;
    }
    return _534;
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
    float3 view = ((xe_cb_fc(0).xyz * reflection.x) + (xe_cb_fc(1).xyz * reflection.y)) + (xe_cb_fc(2).xyz * reflection.z);
    view = normalize(view);
    float3 r = float3(-view.xy, 1.0f - view.z);
    float2 uv = (r.xy / (2.0f * length(r)).xx) + 0.5f.xx;
    uint param = 6u;
    float2 param_1 = uv;
    float2 param_2 = 0.00146484375f.xx;
    float param_3 = 0.0f;
    bool param_4 = true;
    return xe_tfetch2d(spheretx0_view, spheretx0_sampler, param, param_1, param_2, param_3, param_4).xyz;
}

uint xe_draw_flags()
{
    return asuint(xe_cb_draw(0).x);
}

float xe_draw_alpha_test_reference()
{
    return xe_cb_draw(0).y;
}

bool xe_alpha_test_passes(float alpha)
{
    uint function = (xe_draw_flags() >> 2u) & 7u;
    float reference = xe_draw_alpha_test_reference();
    if (function == 7u)
    {
        return true;
    }
    if (function == 5u)
    {
        return !(alpha == reference);
    }
    bool _311 = alpha < reference;
    bool _317;
    if (_311)
    {
        _317 = (function & 1u) != 0u;
    }
    else
    {
        _317 = _311;
    }
    bool _330;
    if (!_317)
    {
        bool _323 = alpha == reference;
        bool _329;
        if (_323)
        {
            _329 = (function & 2u) != 0u;
        }
        else
        {
            _329 = _323;
        }
        _330 = _329;
    }
    else
    {
        _330 = _317;
    }
    bool _344;
    if (!_330)
    {
        bool _336 = alpha > reference;
        bool _343;
        if (_336)
        {
            _343 = (function & 4u) != 0u;
        }
        else
        {
            _343 = _336;
        }
        _344 = _343;
    }
    else
    {
        _344 = _330;
    }
    return _344;
}

float xe_draw_color_exp_bias(int target)
{
    return xe_cb_draw(2)[target];
}

float4 xe_color_output(float4 color, int target)
{
    int param = target;
    precise float4 _352 = color * xe_draw_color_exp_bias(param);
    float4 c = _352;
    return c;
}

void frag_main()
{
    float3 position = v_position.xyz;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float3 to_eye = normalize(xe_cb_fc(4).xyz - position);
    reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 param = normal;
    float3 param_1 = to_eye;
    view_factor = fresnel(param, param_1);
    float shadow = 1.0f;
    uint param_2 = 128u;
    if (xe_bool(param_2))
    {
        uint param_3 = 7u;
        float4 param_4 = v_shadow;
        float param_5 = xe_cb_fc(77).x;
        shadow = shadow_taps(dlshd00_view, dlshd00_sampler, param_3, param_4, param_5);
    }
    float3 param_6 = position;
    float3 param_7 = normal;
    float3 param_8 = reflection;
    float param_9 = shadow;
    float param_10 = view_factor;
    Light light = gather_light(param_6, param_7, param_8, param_9, param_10);
    float4 surface = surface_color();
    float3 lighting = (xe_cb_fc(40).xyz + xe_cb_fc(65).xyz) + light.diffuse;
    float3 param_11 = surface.xyz;
    float3 param_12 = v_color.xyz;
    float3 param_13 = times(param_11, param_12);
    float3 param_14 = lighting;
    float3 _1109 = times(param_13, param_14) + light.specular;
    float4 color;
    color.x = _1109.x;
    color.y = _1109.y;
    color.z = _1109.z;
    color.w = surface.w * v_color.w;
    float strength = xe_cb_fc(64).y;
    uint param_15 = 0u;
    float2 param_16 = uv0.xy;
    float2 param_17 = 0.00146484375f.xx;
    float param_18 = 0.0f;
    bool param_19 = true;
    strength *= xe_tfetch2d(sprefalphatx0_view, sprefalphatx0_sampler, param_15, param_16, param_17, param_18, param_19).w;
    float3 param_20 = reflection;
    float4 _1144 = color;
    float3 _1146 = _1144.xyz + ((sphere_reflection(param_20) * strength) * view_factor);
    color.x = _1146.x;
    color.y = _1146.y;
    color.z = _1146.z;
    uint param_21 = 128u;
    if (xe_bool(param_21))
    {
        float4 _1157 = color;
        float3 _1160 = max(_1157.xyz, 0.0f.xxx);
        color.x = _1160.x;
        color.y = _1160.y;
        color.z = _1160.z;
    }
    float param_22 = color.w;
    if (!xe_alpha_test_passes(param_22))
    {
        discard;
    }
    float4 param_23 = color;
    int param_24 = 0;
    out_color = xe_color_output(param_23, param_24);
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
#if XE_STRUCTURED_BLOCKS
    xe_block_base = stage_input.xe_block_base_in;
#endif
#if XE_SLOT_1_ON
    v_normal = stage_input.XE_SLOT_1;
#else
    v_normal = 0.0f.xxxx;
#endif
#if XE_SLOT_2_ON
    uv0 = stage_input.XE_SLOT_2;
#else
    uv0 = 0.0f.xxxx;
#endif
#if XE_SLOT_0_ON
    v_position = stage_input.XE_SLOT_0;
#else
    v_position = 0.0f.xxxx;
#endif
#if XE_SLOT_3_ON
    v_shadow = stage_input.XE_SLOT_3;
#else
    v_shadow = 0.0f.xxxx;
#endif
#if XE_SLOT_4_ON
    v_color = stage_input.XE_SLOT_4;
#else
    v_color = 0.0f.xxxx;
#endif
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
