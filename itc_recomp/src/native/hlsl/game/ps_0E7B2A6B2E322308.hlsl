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

static const Light _561 = { 0.0f.xxx, 0.0f.xxx };
static const LightRange _571 = { 3, 0, 1 };
static const LightRange _573 = { 2, 0, 1 };
static const float2 _985[16] = { float2(0.460799992084503173828125f, -2.40332794189453125f), float2(-0.708607971668243408203125f, -0.88883197307586669921875f), float2(1.92511999607086181640625f, -1.63020801544189453125f), float2(0.791552007198333740234375f, -2.0910079479217529296875f), float2(-0.9369599819183349609375f, -0.4352000057697296142578125f), float2(-1.23699200153350830078125f, -1.2267520427703857421875f), float2(1.7602560520172119140625f, -0.771071970462799072265625f), float2(-0.0511999987065792083740234375f, 0.10751999914646148681640625f), float2(-1.24108803272247314453125f, 1.16735994815826416015625f), float2(-1.89952003955841064453125f, -0.0040959999896585941314697265625f), float2(0.662527978420257568359375f, 0.18124799430370330810546875f), float2(0.700416028499603271484375f, 0.2795520126819610595703125f), float2(0.431104004383087158203125f, 0.83046400547027587890625f), float2(-1.48275196552276611328125f, 2.14527988433837890625f), float2(2.42380809783935546875f, 0.54988801479339599609375f), float2(0.555007994174957275390625f, 1.52678394317626953125f) };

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
    float4 _129_xe_draw[11] : packoffset(c0);
};

cbuffer XeBoolLoopConstants : register(b3)
{
    uint4 _167_xe_bools[2] : packoffset(c0);
    int4 _167_xe_loops[32] : packoffset(c2);
};

cbuffer XeFloatConstants : register(b2)
{
    float4 _540_xe_fc[67] : packoffset(c0);
};

float4 xe_cb_draw(int i) { return _129_xe_draw[i]; }
float4 xe_cb_fc(int i) { return _540_xe_fc[i]; }
uint4 xe_cb_bools(int i) { return _167_xe_bools[i]; }
int4 xe_cb_loops(int i) { return _167_xe_loops[i]; }
#endif

Texture2DArray<float4> tx0_view : register(t1);
SamplerState tx0_sampler : register(s4);
Texture2DArray<float4> refmasktx0_view : register(t0);
SamplerState refmasktx0_sampler : register(s3);
Texture2DArray<float4> spheretx0_view : register(t2);
SamplerState spheretx0_sampler : register(s5);

static float4 v_normal;
static float4 uv0;
static float4 uv1;
static float4 v_color;
static float4 v_position;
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
    uint _224_dummy_parameter;
    precise float2 _228 = offset / float2(int3(spvTextureSize(view, uint(0), _224_dummy_parameter)).xy);
    precise float2 _229 = uv + _228;
    float2 c = _229;
    if (computed_lod)
    {
        float gradient_scale = exp2(bias);
        precise float2 _240 = ddx_coarse(c) * gradient_scale;
        float2 dx = _240;
        precise float2 _245 = ddy_coarse(c) * gradient_scale;
        float2 dy = _245;
        float4 param = view.SampleGrad(s, float3(c, 0.0f), dx, dy);
        uint param_1 = stage;
        float4 _259 = xe_texture_result(param, param_1);
        return _259;
    }
    float4 param_2 = view.SampleLevel(s, float3(c, 0.0f), bias);
    uint param_3 = stage;
    float4 _273 = xe_texture_result(param_2, param_3);
    return _273;
}

float reflection_mask()
{
    uint param = 1u;
    float2 param_1 = uv1.xy;
    float2 param_2 = 0.00146484375f.xx;
    float param_3 = 0.0f;
    bool param_4 = true;
    return xe_tfetch2d(refmasktx0_view, refmasktx0_sampler, param, param_1, param_2, param_3, param_4).w;
}

float3 specular_color()
{
    float3 color = xe_cb_fc(66).xyz;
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
    float3 _379 = color * factor;
    bool3 _382 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_382.x ? 0.0f.xxx.x : _379.x, _382.y ? 0.0f.xxx.y : _379.y, _382.z ? 0.0f.xxx.z : _379.z);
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
    Light light = _561;
    float3 material_specular = specular_color() * view_factor;
    LightRange directional = _571;
    LightRange points = _573;
    float _647;
    for (int n = 0, i = points.first; n < points.count; n++, i += points._step)
    {
        float3 to_light = xe_cb_fc(8 + i).xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction = to_light * rsqrt(distance2);
        float3 falloff = xe_cb_fc(16 + i).xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = xe_cb_fc(32 + i);
        float cosine = dot(direction, xe_cb_fc(24 + i).xyz);
        if (cosine > cone.x)
        {
            _647 = 1.0f;
        }
        else
        {
            _647 = (cosine - cone.y) * cone.z;
        }
        float spot = _647;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param = dot(normal, direction);
            float3 param_1 = xe_cb_fc(47 + i).xyz * xe_cb_fc(65).w;
            float param_2 = light_facing(param);
            float3 diffuse = scale_color(param_1, param_2);
            float3 param_3 = diffuse;
            float param_4 = strength;
            light.diffuse += scale_color(param_3, param_4);
            float3 param_5 = reflection;
            float3 param_6 = direction;
            float param_7 = highlight_cosine(param_5, param_6);
            float param_8 = xe_cb_fc(64).x;
            float3 param_9 = xe_cb_fc(55 + i).xyz * material_specular;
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
    uint param = 0u;
    float2 param_1 = uv0.xy;
    float2 param_2 = 0.00146484375f.xx;
    float param_3 = 0.0f;
    bool param_4 = true;
    float4 base = xe_tfetch2d(tx0_view, tx0_sampler, param, param_1, param_2, param_3, param_4);
    uint param_5 = 1u;
    float2 param_6 = uv1.xy;
    float2 param_7 = 0.00146484375f.xx;
    float param_8 = 0.0f;
    bool param_9 = true;
    float4 detail = xe_tfetch2d(refmasktx0_view, refmasktx0_sampler, param_5, param_6, param_7, param_8, param_9);
    float base_alpha = max(base.w, v_color.w);
    float alpha = (base_alpha + detail.w) - (base_alpha * detail.w);
    float3 color = (detail.xyz * detail.w) + ((base.xyz * base_alpha) * (1.0f - detail.w));
    float3 _479;
    if (alpha > 0.001000000047497451305389404296875f)
    {
        _479 = color / alpha.xxx;
    }
    else
    {
        _479 = 0.0f.xxx;
    }
    return float4(_479, alpha);
}

float times(float a, float b)
{
    float _361;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _361 = 0.0f;
    }
    else
    {
        _361 = a * b;
    }
    return _361;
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

bool xe_bool(uint n)
{
    return (xe_cb_bools(n >> 7u)[(n >> 5u) & 3u] & (1u << (n & 31u))) != 0u;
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
    bool _299 = alpha < reference;
    bool _305;
    if (_299)
    {
        _305 = (function & 1u) != 0u;
    }
    else
    {
        _305 = _299;
    }
    bool _318;
    if (!_305)
    {
        bool _311 = alpha == reference;
        bool _317;
        if (_311)
        {
            _317 = (function & 2u) != 0u;
        }
        else
        {
            _317 = _311;
        }
        _318 = _317;
    }
    else
    {
        _318 = _305;
    }
    bool _332;
    if (!_318)
    {
        bool _324 = alpha > reference;
        bool _331;
        if (_324)
        {
            _331 = (function & 4u) != 0u;
        }
        else
        {
            _331 = _324;
        }
        _332 = _331;
    }
    else
    {
        _332 = _318;
    }
    return _332;
}

float xe_draw_color_exp_bias(int target)
{
    return xe_cb_draw(2)[target];
}

float4 xe_color_output(float4 color, int target)
{
    int param = target;
    precise float4 _340 = color * xe_draw_color_exp_bias(param);
    float4 c = _340;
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
    float3 param_2 = position;
    float3 param_3 = normal;
    float3 param_4 = reflection;
    float param_5 = shadow;
    float param_6 = view_factor;
    Light light = gather_light(param_2, param_3, param_4, param_5, param_6);
    float4 surface = surface_color();
    float3 lighting = (xe_cb_fc(40).xyz + xe_cb_fc(65).xyz) + light.diffuse;
    float3 param_7 = surface.xyz;
    float3 param_8 = v_color.xyz;
    float3 param_9 = times(param_7, param_8);
    float3 param_10 = lighting;
    float3 _873 = times(param_9, param_10) + light.specular;
    float4 color;
    color.x = _873.x;
    color.y = _873.y;
    color.z = _873.z;
    color.w = surface.w;
    float strength = xe_cb_fc(64).y;
    strength = lerp(strength, 0.699999988079071044921875f, reflection_mask());
    float3 param_11 = reflection;
    float4 _897 = color;
    float3 _899 = _897.xyz + ((sphere_reflection(param_11) * strength) * view_factor);
    color.x = _899.x;
    color.y = _899.y;
    color.z = _899.z;
    uint param_12 = 128u;
    if (xe_bool(param_12))
    {
        float4 _911 = color;
        float3 _914 = max(_911.xyz, 0.0f.xxx);
        color.x = _914.x;
        color.y = _914.y;
        color.z = _914.z;
    }
    float param_13 = color.w;
    if (!xe_alpha_test_passes(param_13))
    {
        discard;
    }
    float4 param_14 = color;
    int param_15 = 0;
    out_color = xe_color_output(param_14, param_15);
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
#if XE_SLOT_3_ON
    uv1 = stage_input.XE_SLOT_3;
#else
    uv1 = 0.0f.xxxx;
#endif
#if XE_SLOT_4_ON
    v_color = stage_input.XE_SLOT_4;
#else
    v_color = 0.0f.xxxx;
#endif
#if XE_SLOT_0_ON
    v_position = stage_input.XE_SLOT_0;
#else
    v_position = 0.0f.xxxx;
#endif
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
