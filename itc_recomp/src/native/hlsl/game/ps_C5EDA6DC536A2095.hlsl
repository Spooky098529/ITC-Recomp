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
static const float2 _728[16] = { float2(0.460799992084503173828125f, -2.40332794189453125f), float2(-0.708607971668243408203125f, -0.88883197307586669921875f), float2(1.92511999607086181640625f, -1.63020801544189453125f), float2(0.791552007198333740234375f, -2.0910079479217529296875f), float2(-0.9369599819183349609375f, -0.4352000057697296142578125f), float2(-1.23699200153350830078125f, -1.2267520427703857421875f), float2(1.7602560520172119140625f, -0.771071970462799072265625f), float2(-0.0511999987065792083740234375f, 0.10751999914646148681640625f), float2(-1.24108803272247314453125f, 1.16735994815826416015625f), float2(-1.89952003955841064453125f, -0.0040959999896585941314697265625f), float2(0.662527978420257568359375f, 0.18124799430370330810546875f), float2(0.700416028499603271484375f, 0.2795520126819610595703125f), float2(0.431104004383087158203125f, 0.83046400547027587890625f), float2(-1.48275196552276611328125f, 2.14527988433837890625f), float2(2.42380809783935546875f, 0.54988801479339599609375f), float2(0.555007994174957275390625f, 1.52678394317626953125f) };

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
    float4 _82_xe_draw[11] : packoffset(c0);
};

cbuffer XeBoolLoopConstants : register(b3)
{
    uint4 _120_xe_bools[2] : packoffset(c0);
    int4 _120_xe_loops[32] : packoffset(c2);
};

cbuffer XeFloatConstants : register(b2)
{
    float4 _538_xe_fc[3] : packoffset(c0);
};

float4 xe_cb_draw(int i) { return _82_xe_draw[i]; }
float4 xe_cb_fc(int i) { return _538_xe_fc[i]; }
uint4 xe_cb_bools(int i) { return _120_xe_bools[i]; }
int4 xe_cb_loops(int i) { return _120_xe_loops[i]; }
#endif

Texture2DArray<float4> tx0_view : register(t0);
SamplerState tx0_sampler : register(s1);

static float4 uv;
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

float4 xe_tfetch2d(Texture2DArray<float4> view, SamplerState s, uint stage, float2 uv_1, float2 offset, float bias, bool computed_lod)
{
    uint _177_dummy_parameter;
    precise float2 _181 = offset / float2(int3(spvTextureSize(view, uint(0), _177_dummy_parameter)).xy);
    precise float2 _182 = uv_1 + _181;
    float2 c = _182;
    if (computed_lod)
    {
        float gradient_scale = exp2(bias);
        precise float2 _193 = ddx_coarse(c) * gradient_scale;
        float2 dx = _193;
        precise float2 _198 = ddy_coarse(c) * gradient_scale;
        float2 dy = _198;
        float4 param = view.SampleGrad(s, float3(c, 0.0f), dx, dy);
        uint param_1 = stage;
        float4 _212 = xe_texture_result(param, param_1);
        return _212;
    }
    float4 param_2 = view.SampleLevel(s, float3(c, 0.0f), bias);
    uint param_3 = stage;
    float4 _226 = xe_texture_result(param_2, param_3);
    return _226;
}

bool xe_bool(uint n)
{
    return (xe_cb_bools(n >> 7u)[(n >> 5u) & 3u] & (1u << (n & 31u))) != 0u;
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
    float _302;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _302 = 0.0f;
    }
    else
    {
        _302 = a * b;
    }
    return _302;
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
    bool _252 = alpha < reference;
    bool _258;
    if (_252)
    {
        _258 = (function & 1u) != 0u;
    }
    else
    {
        _258 = _252;
    }
    bool _271;
    if (!_258)
    {
        bool _264 = alpha == reference;
        bool _270;
        if (_264)
        {
            _270 = (function & 2u) != 0u;
        }
        else
        {
            _270 = _264;
        }
        _271 = _270;
    }
    else
    {
        _271 = _258;
    }
    bool _285;
    if (!_271)
    {
        bool _277 = alpha > reference;
        bool _284;
        if (_277)
        {
            _284 = (function & 4u) != 0u;
        }
        else
        {
            _284 = _277;
        }
        _285 = _284;
    }
    else
    {
        _285 = _271;
    }
    return _285;
}

float xe_draw_color_exp_bias(int target)
{
    return xe_cb_draw(2)[target];
}

float4 xe_color_output(float4 color, int target)
{
    int param = target;
    precise float4 _293 = color * xe_draw_color_exp_bias(param);
    float4 c = _293;
    return c;
}

void frag_main()
{
    uint param = 0u;
    float2 param_1 = uv.xy;
    float2 param_2 = 0.00146484375f.xx;
    float param_3 = 0.0f;
    bool param_4 = true;
    float4 color = clamp(xe_tfetch2d(tx0_view, tx0_sampler, param, param_1, param_2, param_3, param_4), 0.0f.xxxx, 1.0f.xxxx);
    uint param_5 = 129u;
    if (xe_bool(param_5))
    {
        float4 scale = xe_cb_fc(2);
        float3 param_6 = color.xyz;
        float3 hsv = rgb_to_hsv(param_6);
        float3 param_7 = float3(hsv.x + scale.x, hsv.y * scale.y, hsv.z * scale.z);
        float3 _564 = hsv_to_rgb(param_7);
        color.x = _564.x;
        color.y = _564.y;
        color.z = _564.z;
    }
    float4 calibration = xe_cb_fc(1);
    color = clamp(color + calibration.x.xxxx, 0.0f.xxxx, 1.0f.xxxx);
    uint param_8 = 128u;
    if (xe_bool(param_8))
    {
        float3 log_color = log2(abs(color.xyz));
        float3 gamma = xe_cb_fc(0).xyz;
        float param_9 = log_color.x;
        float param_10 = gamma.x;
        float param_11 = log_color.y;
        float param_12 = gamma.y;
        float param_13 = log_color.z;
        float param_14 = gamma.z;
        float3 power = float3(times(param_9, param_10), times(param_11, param_12), times(param_13, param_14));
        float3 _624 = clamp(exp2(power), 0.0f.xxx, 1.0f.xxx);
        color.x = _624.x;
        color.y = _624.y;
        color.z = _624.z;
    }
    color = clamp(((color - 0.5f.xxxx) * calibration.y) + 0.5f.xxxx, 0.0f.xxxx, 1.0f.xxxx);
    float luminance = dot(color.xyz, float3(0.2989999949932098388671875f, 0.58700001239776611328125f, 0.114000000059604644775390625f));
    float4 _650 = color;
    float3 _657 = lerp(_650.xyz, luminance.xxx, calibration.z.xxx);
    color.x = _657.x;
    color.y = _657.y;
    color.z = _657.z;
    float param_15 = color.w;
    if (!xe_alpha_test_passes(param_15))
    {
        discard;
    }
    float4 param_16 = color;
    int param_17 = 0;
    out_color = xe_color_output(param_16, param_17);
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
#if XE_STRUCTURED_BLOCKS
    xe_block_base = stage_input.xe_block_base_in;
#endif
#if XE_SLOT_0_ON
    uv = stage_input.XE_SLOT_0;
#else
    uv = 0.0f.xxxx;
#endif
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
