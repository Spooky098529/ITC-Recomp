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

#ifndef SPIRV_CROSS_CONSTANT_ID_901
#define SPIRV_CROSS_CONSTANT_ID_901 3
#endif
static const int SBX_FAMILY = SPIRV_CROSS_CONSTANT_ID_901;

static const float2 _660[16] = { float2(0.460799992084503173828125f, -2.40332794189453125f), float2(-0.708607971668243408203125f, -0.88883197307586669921875f), float2(1.92511999607086181640625f, -1.63020801544189453125f), float2(0.791552007198333740234375f, -2.0910079479217529296875f), float2(-0.9369599819183349609375f, -0.4352000057697296142578125f), float2(-1.23699200153350830078125f, -1.2267520427703857421875f), float2(1.7602560520172119140625f, -0.771071970462799072265625f), float2(-0.0511999987065792083740234375f, 0.10751999914646148681640625f), float2(-1.24108803272247314453125f, 1.16735994815826416015625f), float2(-1.89952003955841064453125f, -0.0040959999896585941314697265625f), float2(0.662527978420257568359375f, 0.18124799430370330810546875f), float2(0.700416028499603271484375f, 0.2795520126819610595703125f), float2(0.431104004383087158203125f, 0.83046400547027587890625f), float2(-1.48275196552276611328125f, 2.14527988433837890625f), float2(2.42380809783935546875f, 0.54988801479339599609375f), float2(0.555007994174957275390625f, 1.52678394317626953125f) };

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
    float4 _96_xe_draw[11] : packoffset(c0);
};

cbuffer XeBoolLoopConstants : register(b3)
{
    uint4 _134_xe_bools[2] : packoffset(c0);
    int4 _134_xe_loops[32] : packoffset(c2);
};

cbuffer XeFloatConstants : register(b2)
{
    float4 _348_xe_fc[60] : packoffset(c0);
};
float4 xe_cb_draw(int i) { return _96_xe_draw[i]; }
float4 xe_cb_fc(int i) { return _348_xe_fc[i]; }
uint4 xe_cb_bools(int i) { return _134_xe_bools[i]; }
int4 xe_cb_loops(int i) { return _134_xe_loops[i]; }
#endif

Texture2DArray<float4> tx0_view : register(t1);
SamplerState tx0_sampler : register(s3);
Texture2DArray<float4> tx1_view : register(t0);
SamplerState tx1_sampler : register(s2);

static float4 uv0;
static float4 uv1;
static float4 v_color;
static float4 v_position;
static float4 v_normal;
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

bool course_light_on(int i)
{
    return xe_cb_fc(39 + i).w > 0.5f;
}

LightReach course_light_reach(int i, float3 position)
{
    float3 to_light = xe_cb_fc(0 + i).xyz - position;
    float distance2 = dot(to_light, to_light);
    float3 direction = to_light * rsqrt(distance2);
    float3 falloff = xe_cb_fc(8 + i).xyz;
    float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
    float4 cone = xe_cb_fc(24 + i);
    float cosine = dot(direction, xe_cb_fc(16 + i).xyz);
    float _475;
    if (cosine > cone.x)
    {
        _475 = 1.0f;
    }
    else
    {
        _475 = (cosine - cone.y) * cone.z;
    }
    float spot = _475;
    LightReach _493 = { spot > 0.0f, direction, spot * attenuation };
    return _493;
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _319 = color * factor;
    bool3 _322 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_322.x ? 0.0f.xxx.x : _319.x, _322.y ? 0.0f.xxx.y : _319.y, _322.z ? 0.0f.xxx.z : _319.z);
}

float3 point_light(float3 position, float3 normal)
{
    float3 light = 0.0f.xxx;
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
        if (reach.reaches)
        {
            float3 param_3 = xe_cb_fc(39 + i).xyz;
            float param_4 = max(dot(normal, reach.direction), 0.0f);
            float3 diffuse = scale_color(param_3, param_4);
            float3 param_5 = diffuse;
            float param_6 = reach.strength;
            light += scale_color(param_5, param_6);
        }
    }
    return light;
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
    uint _191_dummy_parameter;
    precise float2 _195 = offset / float2(int3(spvTextureSize(view, uint(0), _191_dummy_parameter)).xy);
    precise float2 _196 = uv + _195;
    float2 c = _196;
    if (computed_lod)
    {
        float gradient_scale = exp2(bias);
        precise float2 _207 = ddx_coarse(c) * gradient_scale;
        float2 dx = _207;
        precise float2 _212 = ddy_coarse(c) * gradient_scale;
        float2 dy = _212;
        float4 param = view.SampleGrad(s, float3(c, 0.0f), dx, dy);
        uint param_1 = stage;
        float4 _226 = xe_texture_result(param, param_1);
        return _226;
    }
    float4 param_2 = view.SampleLevel(s, float3(c, 0.0f), bias);
    uint param_3 = stage;
    float4 _240 = xe_texture_result(param_2, param_3);
    return _240;
}

Surface course_surface(float3 shade, float vertex_alpha)
{
    uint param = 0u;
    float2 param_1 = uv0.xy;
    float2 param_2 = 0.00146484375f.xx;
    float param_3 = 0.0f;
    bool param_4 = true;
    float4 base = xe_tfetch2d(tx0_view, tx0_sampler, param, param_1, param_2, param_3, param_4);
    float3 color = base.xyz * xe_cb_fc(59).x;
    float alpha_scale = 1.0f;
    uint param_5 = 1u;
    float2 param_6 = uv1.xy;
    float2 param_7 = 0.00146484375f.xx;
    float param_8 = 0.0f;
    bool param_9 = true;
    float4 detail = xe_tfetch2d(tx1_view, tx1_sampler, param_5, param_6, param_7, param_8, param_9);
    float3 detail_color = detail.xyz * xe_cb_fc(59).y;
    detail_color *= shade;
    float coverage = detail.w * alpha_scale;
    color = lerp(color, detail_color, coverage.xxx);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    color *= shade;
    Surface _403 = { float4(color, alpha), detail.w };
    return _403;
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
    bool _266 = alpha < reference;
    bool _272;
    if (_266)
    {
        _272 = (function & 1u) != 0u;
    }
    else
    {
        _272 = _266;
    }
    bool _285;
    if (!_272)
    {
        bool _278 = alpha == reference;
        bool _284;
        if (_278)
        {
            _284 = (function & 2u) != 0u;
        }
        else
        {
            _284 = _278;
        }
        _285 = _284;
    }
    else
    {
        _285 = _272;
    }
    bool _299;
    if (!_285)
    {
        bool _291 = alpha > reference;
        bool _298;
        if (_291)
        {
            _298 = (function & 4u) != 0u;
        }
        else
        {
            _298 = _291;
        }
        _299 = _298;
    }
    else
    {
        _299 = _285;
    }
    return _299;
}

float xe_draw_color_exp_bias(int target)
{
    return xe_cb_draw(2)[target];
}

float4 xe_color_output(float4 color, int target)
{
    int param = target;
    precise float4 _307 = color * xe_draw_color_exp_bias(param);
    float4 c = _307;
    return c;
}

void frag_main()
{
    float4 vertex_color = v_color;
    float3 shade = vertex_color.xyz;
    float3 param = v_position.xyz;
    float3 param_1 = normalize(v_normal.xyz);
    shade += point_light(param, param_1);
    float3 param_2 = shade;
    float param_3 = vertex_color.w;
    Surface surface = course_surface(param_2, param_3);
    float4 color = surface.color;
    uint param_4 = 128u;
    if (xe_bool(param_4))
    {
        float4 _586 = color;
        float3 _589 = max(_586.xyz, 0.0f.xxx);
        color.x = _589.x;
        color.y = _589.y;
        color.z = _589.z;
    }
    float param_5 = color.w;
    if (!xe_alpha_test_passes(param_5))
    {
        discard;
    }
    float4 param_6 = color;
    int param_7 = 0;
    out_color = xe_color_output(param_6, param_7);
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
#if XE_STRUCTURED_BLOCKS
    xe_block_base = stage_input.xe_block_base_in;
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
#if XE_SLOT_1_ON
    v_normal = stage_input.XE_SLOT_1;
#else
    v_normal = 0.0f.xxxx;
#endif
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
