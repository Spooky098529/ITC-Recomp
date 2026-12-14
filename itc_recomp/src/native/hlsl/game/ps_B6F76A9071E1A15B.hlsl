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
struct Surface
{
    float4 color;
    float detail_alpha;
};

struct LightReach
{
    bool reaches;
    float3 direction;
    float strength;
};

struct Light
{
    float3 diffuse;
    float3 specular;
};

#ifndef SPIRV_CROSS_CONSTANT_ID_901
#define SPIRV_CROSS_CONSTANT_ID_901 3
#endif
static const int SBX_FAMILY = SPIRV_CROSS_CONSTANT_ID_901;

static const float2 _468[16] = { float2(0.460799992084503173828125f, -2.40332794189453125f), float2(-0.708607971668243408203125f, -0.88883197307586669921875f), float2(1.92511999607086181640625f, -1.63020801544189453125f), float2(0.791552007198333740234375f, -2.0910079479217529296875f), float2(-0.9369599819183349609375f, -0.4352000057697296142578125f), float2(-1.23699200153350830078125f, -1.2267520427703857421875f), float2(1.7602560520172119140625f, -0.771071970462799072265625f), float2(-0.0511999987065792083740234375f, 0.10751999914646148681640625f), float2(-1.24108803272247314453125f, 1.16735994815826416015625f), float2(-1.89952003955841064453125f, -0.0040959999896585941314697265625f), float2(0.662527978420257568359375f, 0.18124799430370330810546875f), float2(0.700416028499603271484375f, 0.2795520126819610595703125f), float2(0.431104004383087158203125f, 0.83046400547027587890625f), float2(-1.48275196552276611328125f, 2.14527988433837890625f), float2(2.42380809783935546875f, 0.54988801479339599609375f), float2(0.555007994174957275390625f, 1.52678394317626953125f) };
static const Light _751 = { 0.0f.xxx, 0.0f.xxx };
static const float _1005[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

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
    float4 _134_xe_draw[11] : packoffset(c0);
};

cbuffer XeBoolLoopConstants : register(b3)
{
    uint4 _172_xe_bools[2] : packoffset(c0);
    int4 _172_xe_loops[32] : packoffset(c2);
};

cbuffer XeFloatConstants : register(b2)
{
    float4 _571_xe_fc[78] : packoffset(c0);
};

float4 xe_cb_draw(int i) { return _134_xe_draw[i]; }
float4 xe_cb_fc(int i) { return _571_xe_fc[i]; }
uint4 xe_cb_bools(int i) { return _172_xe_bools[i]; }
int4 xe_cb_loops(int i) { return _172_xe_loops[i]; }
#endif

Texture2DArray<float4> tx0_view : register(t4);
SamplerState tx0_sampler : register(s11);
Texture2DArray<float4> tx1_view : register(t3);
SamplerState tx1_sampler : register(s10);
Texture2DArray<float4> plmask00_view : register(t2);
SamplerState plmask00_sampler : register(s9);
Texture2DArray<float4> btx0_view : register(t0);
SamplerState btx0_sampler : register(s7);
Texture2DArray<float4> plshd00_view : register(t1);
SamplerState plshd00_sampler : register(s8);
Texture2DArray<float4> prjtx0_view : register(t5);
SamplerState prjtx0_sampler : register(s12);
Texture2DArray<float4> prjtx1_view : register(t6);
SamplerState prjtx1_sampler : register(s13);

static float4 uv0;
static float4 uv1;
static float4 v_mask[4];
static float4 v_normal;
static float4 v_position;
static float4 v_tangent;
static float4 v_shadow;
static float4 v_color;
static float4 v_projector0;
static float4 v_projector1;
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
    uint _229_dummy_parameter;
    precise float2 _233 = offset / float2(int3(spvTextureSize(view, uint(0), _229_dummy_parameter)).xy);
    precise float2 _234 = uv + _233;
    float2 c = _234;
    if (computed_lod)
    {
        float gradient_scale = exp2(bias);
        precise float2 _245 = ddx_coarse(c) * gradient_scale;
        float2 dx = _245;
        precise float2 _250 = ddy_coarse(c) * gradient_scale;
        float2 dy = _250;
        float4 param = view.SampleGrad(s, float3(c, 0.0f), dx, dy);
        uint param_1 = stage;
        float4 _264 = xe_texture_result(param, param_1);
        return _264;
    }
    float4 param_2 = view.SampleLevel(s, float3(c, 0.0f), bias);
    uint param_3 = stage;
    float4 _278 = xe_texture_result(param_2, param_3);
    return _278;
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
    bool _371 = abs(p.x) < 1.0f;
    bool _378;
    if (_371)
    {
        _378 = abs(p.y) < 1.0f;
    }
    else
    {
        _378 = _371;
    }
    bool _384;
    if (_378)
    {
        _384 = p.z < 1.0f;
    }
    else
    {
        _384 = _378;
    }
    bool _390;
    if (_384)
    {
        _390 = p.z > 0.0f;
    }
    else
    {
        _390 = _384;
    }
    return _390;
}

float shadow_taps(Texture2DArray<float4> view, SamplerState s, uint fetch_constant, float4 coords, float map_size)
{
    float4 param = coords;
    float2 param_1;
    float param_2;
    bool _400 = in_light_frustum(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _400;
    float texel = 1.0f / map_size;
    float count = 0.0f;
    for (int k = 0; k < 16; k++)
    {
        uint param_3 = fetch_constant;
        float2 param_4 = uv + (_468[k] * texel);
        float2 param_5 = 0.00146484375f.xx;
        float param_6 = 0.0f;
        bool param_7 = true;
        float stored = xe_tfetch2d(view, s, param_3, param_4, param_5, param_6, param_7).x;
        if (stored < depth)
        {
            count += 1.0f;
        }
    }
    float _498;
    if (inside)
    {
        _498 = count / 16.0f;
    }
    else
    {
        _498 = 1.0f;
    }
    return _498;
}

float light_mask(int i)
{
    float4 param = v_mask[i];
    float2 param_1;
    float param_2;
    bool _730 = in_light_frustum(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _730;
    uint param_3 = 11u;
    float2 param_4 = uv;
    float2 param_5 = 0.00146484375f.xx;
    float param_6 = 0.0f;
    bool param_7 = true;
    float mask = xe_tfetch2d(plmask00_view, plmask00_sampler, param_3, param_4, param_5, param_6, param_7).x;
    return inside ? mask : 0.0f;
}

bool course_light_on(int i)
{
    return xe_cb_fc(47 + i).w > 0.5f;
}

LightReach course_light_reach(int i, float3 position)
{
    float3 to_light = xe_cb_fc(8 + i).xyz - position;
    float distance2 = dot(to_light, to_light);
    float3 direction = to_light * rsqrt(distance2);
    float3 falloff = xe_cb_fc(16 + i).xyz;
    float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
    float4 cone = xe_cb_fc(32 + i);
    float cosine = dot(direction, xe_cb_fc(24 + i).xyz);
    float _697;
    if (cosine > cone.x)
    {
        _697 = 1.0f;
    }
    else
    {
        _697 = (cosine - cone.y) * cone.z;
    }
    float spot = _697;
    LightReach _715 = { spot > 0.0f, direction, spot * attenuation };
    return _715;
}

float times(float a, float b)
{
    float _526;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _526 = 0.0f;
    }
    else
    {
        _526 = a * b;
    }
    return _526;
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _544 = color * factor;
    bool3 _547 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_547.x ? 0.0f.xxx.x : _544.x, _547.y ? 0.0f.xxx.y : _544.y, _547.z ? 0.0f.xxx.z : _544.z);
}

float specular_power(float cosine, float shininess)
{
    float log_cosine = max(log2(max(cosine, 9.9999997473787516355514526367188e-06f)), -3.4028234663852885981170418348452e+38f);
    return exp2(shininess * log_cosine);
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadowing[4])
{
    Light light = _751;
    for (int i = 0; i < 4; i++)
    {
        int param = i;
        if (!course_light_on(param))
        {
            continue;
        }
        int param_1 = i;
        float3 param_2 = position;
        LightReach reach = course_light_reach(param_1, param_2);
        if (!reach.reaches)
        {
            continue;
        }
        float param_3 = reach.strength;
        float param_4 = shadowing[i];
        float strength = times(param_3, param_4);
        float3 param_5 = xe_cb_fc(47 + i).xyz;
        float param_6 = max(dot(normal, reach.direction), 0.0f);
        float3 diffuse = scale_color(param_5, param_6);
        float3 param_7 = diffuse;
        float param_8 = strength;
        light.diffuse += scale_color(param_7, param_8);
        float param_9 = dot(reflection, reach.direction);
        float param_10 = 30.0f;
        float3 param_11 = xe_cb_fc(55 + i).xyz * xe_cb_fc(66).xyz;
        float param_12 = specular_power(param_9, param_10);
        float3 highlight = scale_color(param_11, param_12);
        float3 param_13 = highlight;
        float param_14 = strength;
        light.specular += scale_color(param_13, param_14);
    }
    return light;
}

Surface course_surface(float3 shade, float vertex_alpha)
{
    uint param = 0u;
    float2 param_1 = uv0.xy;
    float2 param_2 = 0.00146484375f.xx;
    float param_3 = 0.0f;
    bool param_4 = true;
    float4 base = xe_tfetch2d(tx0_view, tx0_sampler, param, param_1, param_2, param_3, param_4);
    float3 color = base.xyz * xe_cb_fc(67).x;
    float alpha_scale = 1.0f;
    uint param_5 = 1u;
    float2 param_6 = uv1.xy;
    float2 param_7 = 0.00146484375f.xx;
    float param_8 = 0.0f;
    bool param_9 = true;
    float4 detail = xe_tfetch2d(tx1_view, tx1_sampler, param_5, param_6, param_7, param_8, param_9);
    float3 detail_color = detail.xyz * xe_cb_fc(67).y;
    detail_color *= shade;
    float coverage = detail.w * alpha_scale;
    color = lerp(color, detail_color, coverage.xxx);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    color *= shade;
    Surface _626 = { float4(color, alpha), detail.w };
    return _626;
}

float projector_reach(float4 coords, float4 projection, out float2 uv)
{
    float facing = dot(v_normal.xyz, projection.xyz);
    float fade = 1.0f - clamp(abs(projection.w - v_position.y) / 3.0f, 0.0f, 1.0f);
    float inverse_w = 1.0f / coords.w;
    float2 p = ((coords.xy * 0.5f) * inverse_w) + 0.5f.xx;
    uv = float2(p.x, 1.0f - p.y);
    bool _893 = (coords.z * inverse_w) < 1.0f;
    bool _899;
    if (_893)
    {
        _899 = coords.z > 0.0f;
    }
    else
    {
        _899 = _893;
    }
    bool _905 = (_899 && (facing > 0.0f)) && (fade > 0.0f);
    bool _913;
    if (_905)
    {
        _913 = all(bool2(p.x > 0.0f.xx.x, p.y > 0.0f.xx.y));
    }
    else
    {
        _913 = _905;
    }
    bool _920;
    if (_913)
    {
        _920 = all(bool2(p.x < 1.0f.xx.x, p.y < 1.0f.xx.y));
    }
    else
    {
        _920 = _913;
    }
    bool inside = _920;
    float _922;
    if (inside)
    {
        _922 = facing * fade;
    }
    else
    {
        _922 = 0.0f;
    }
    return _922;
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
    bool _304 = alpha < reference;
    bool _310;
    if (_304)
    {
        _310 = (function & 1u) != 0u;
    }
    else
    {
        _310 = _304;
    }
    bool _323;
    if (!_310)
    {
        bool _316 = alpha == reference;
        bool _322;
        if (_316)
        {
            _322 = (function & 2u) != 0u;
        }
        else
        {
            _322 = _316;
        }
        _323 = _322;
    }
    else
    {
        _323 = _310;
    }
    bool _336;
    if (!_323)
    {
        bool _329 = alpha > reference;
        bool _335;
        if (_329)
        {
            _335 = (function & 4u) != 0u;
        }
        else
        {
            _335 = _329;
        }
        _336 = _335;
    }
    else
    {
        _336 = _323;
    }
    return _336;
}

float xe_draw_color_exp_bias(int target)
{
    return xe_cb_draw(2)[target];
}

float4 xe_color_output(float4 color, int target)
{
    int param = target;
    precise float4 _344 = color * xe_draw_color_exp_bias(param);
    float4 c = _344;
    return c;
}

void frag_main()
{
    float3 position = v_position.xyz;
    uint param = 2u;
    float2 param_1 = uv0.xy;
    float2 param_2 = 0.00146484375f.xx;
    float param_3 = 0.0f;
    bool param_4 = true;
    float4 bump_texel = xe_tfetch2d(btx0_view, btx0_sampler, param, param_1, param_2, param_3, param_4);
    float3 bump = (bump_texel.xyz * 2.0f) - 1.0f.xxx;
    float3 bitangent = cross(v_tangent.xyz, v_normal.xyz) * v_tangent.w;
    float3 normal = normalize(((v_tangent.xyz * bump.x) + (bitangent * bump.y)) + (v_normal.xyz * bump.z)) * bump_texel.w;
    float3 to_eye = normalize(xe_cb_fc(4).xyz - position);
    float3 reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    uint param_5 = 128u;
    bool projected = xe_bool(param_5);
    float shadowing[4] = _1005;
    if (projected)
    {
        uint param_6 = 8u;
        float4 param_7 = v_shadow;
        float param_8 = xe_cb_fc(77).x;
        shadowing[0] = shadow_taps(plshd00_view, plshd00_sampler, param_6, param_7, param_8);
        for (int i = 0; i < 4; i++)
        {
            int param_9 = i;
            shadowing[i] *= light_mask(param_9);
        }
    }
    float3 param_10 = position;
    float3 param_11 = normal;
    float3 param_12 = reflection;
    float param_13[4] = shadowing;
    Light light = gather_light(param_10, param_11, param_12, param_13);
    float3 param_14 = v_color.xyz + light.diffuse;
    float param_15 = v_color.w;
    Surface surface = course_surface(param_14, param_15);
    float4 color = surface.color;
    float4 _1068 = color;
    float3 _1070 = _1068.xyz + light.specular;
    color.x = _1070.x;
    color.y = _1070.y;
    color.z = _1070.z;
    if (projected)
    {
        float4 param_16 = v_projector0;
        float4 param_17 = xe_cb_fc(68);
        float2 param_18;
        float _1090 = projector_reach(param_16, param_17, param_18);
        float2 shade_uv = param_18;
        float shade = _1090;
        float4 param_19 = v_projector1;
        float4 param_20 = xe_cb_fc(69);
        float2 param_21;
        float _1102 = projector_reach(param_19, param_20, param_21);
        float2 light_uv = param_21;
        float lit = _1102;
        uint param_22 = 9u;
        float2 param_23 = shade_uv;
        float2 param_24 = 0.00146484375f.xx;
        float param_25 = 0.0f;
        bool param_26 = true;
        float4 shade_texel = xe_tfetch2d(prjtx0_view, prjtx0_sampler, param_22, param_23, param_24, param_25, param_26);
        uint param_27 = 10u;
        float2 param_28 = light_uv;
        float2 param_29 = 0.00146484375f.xx;
        float param_30 = 0.0f;
        bool param_31 = true;
        float4 light_texel = xe_tfetch2d(prjtx1_view, prjtx1_sampler, param_27, param_28, param_29, param_30, param_31);
        if (shade != 0.0f)
        {
            float4 _1135 = color;
            float3 _1138 = _1135.xyz - (dot(shade_texel, 1.0f.xxxx) * shade).xxx;
            color.x = _1138.x;
            color.y = _1138.y;
            color.z = _1138.z;
        }
        float3 _1148;
        if (lit != 0.0f)
        {
            _1148 = (light_texel.xyz * lit) * 3.0f;
        }
        else
        {
            _1148 = 0.0f.xxx;
        }
        float3 added = _1148;
        float4 _1158 = color;
        float3 _1163 = max(_1158.xyz + added, 0.0f.xxx);
        color.x = _1163.x;
        color.y = _1163.y;
        color.z = _1163.z;
    }
    float param_32 = color.w;
    if (!xe_alpha_test_passes(param_32))
    {
        discard;
    }
    float4 param_33 = color;
    int param_34 = 0;
    out_color = xe_color_output(param_33, param_34);
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
#if XE_STRUCTURED_BLOCKS
    xe_block_base = stage_input.xe_block_base_in;
#endif
#if XE_SLOT_3_ON
    uv0 = stage_input.XE_SLOT_3;
#else
    uv0 = 0.0f.xxxx;
#endif
#if XE_SLOT_4_ON
    uv1 = stage_input.XE_SLOT_4;
#else
    uv1 = 0.0f.xxxx;
#endif
#if XE_SLOT_8_ON
    v_mask[0] = stage_input.XE_SLOT_8;
#else
    v_mask[0] = 0.0f.xxxx;
#endif
#if XE_SLOT_9_ON
    v_mask[1] = stage_input.XE_SLOT_9;
#else
    v_mask[1] = 0.0f.xxxx;
#endif
#if XE_SLOT_10_ON
    v_mask[2] = stage_input.XE_SLOT_10;
#else
    v_mask[2] = 0.0f.xxxx;
#endif
#if XE_SLOT_11_ON
    v_mask[3] = stage_input.XE_SLOT_11;
#else
    v_mask[3] = 0.0f.xxxx;
#endif
#if XE_SLOT_1_ON
    v_normal = stage_input.XE_SLOT_1;
#else
    v_normal = 0.0f.xxxx;
#endif
#if XE_SLOT_0_ON
    v_position = stage_input.XE_SLOT_0;
#else
    v_position = 0.0f.xxxx;
#endif
#if XE_SLOT_2_ON
    v_tangent = stage_input.XE_SLOT_2;
#else
    v_tangent = 0.0f.xxxx;
#endif
#if XE_SLOT_5_ON
    v_shadow = stage_input.XE_SLOT_5;
#else
    v_shadow = 0.0f.xxxx;
#endif
#if XE_SLOT_12_ON
    v_color = stage_input.XE_SLOT_12;
#else
    v_color = 0.0f.xxxx;
#endif
#if XE_SLOT_6_ON
    v_projector0 = stage_input.XE_SLOT_6;
#else
    v_projector0 = 0.0f.xxxx;
#endif
#if XE_SLOT_7_ON
    v_projector1 = stage_input.XE_SLOT_7;
#else
    v_projector1 = 0.0f.xxxx;
#endif
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
