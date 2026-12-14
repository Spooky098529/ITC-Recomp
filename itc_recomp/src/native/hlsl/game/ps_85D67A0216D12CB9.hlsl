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
#ifndef SPIRV_CROSS_CONSTANT_ID_11
#define SPIRV_CROSS_CONSTANT_ID_11 1
#endif
static const int BLOOM_QUALITY = SPIRV_CROSS_CONSTANT_ID_11;

static const float _278[7] = { 0.09517200291156768798828125f, 0.093598999083042144775390625f, 0.089033998548984527587890625f, 0.081914998590946197509765625f, 0.072894997894763946533203125f, 0.06274099647998809814453125f, 0.05223099887371063232421875f };
static const float2 _502[16] = { float2(0.460799992084503173828125f, -2.40332794189453125f), float2(-0.708607971668243408203125f, -0.88883197307586669921875f), float2(1.92511999607086181640625f, -1.63020801544189453125f), float2(0.791552007198333740234375f, -2.0910079479217529296875f), float2(-0.9369599819183349609375f, -0.4352000057697296142578125f), float2(-1.23699200153350830078125f, -1.2267520427703857421875f), float2(1.7602560520172119140625f, -0.771071970462799072265625f), float2(-0.0511999987065792083740234375f, 0.10751999914646148681640625f), float2(-1.24108803272247314453125f, 1.16735994815826416015625f), float2(-1.89952003955841064453125f, -0.0040959999896585941314697265625f), float2(0.662527978420257568359375f, 0.18124799430370330810546875f), float2(0.700416028499603271484375f, 0.2795520126819610595703125f), float2(0.431104004383087158203125f, 0.83046400547027587890625f), float2(-1.48275196552276611328125f, 2.14527988433837890625f), float2(2.42380809783935546875f, 0.54988801479339599609375f), float2(0.555007994174957275390625f, 1.52678394317626953125f) };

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
    float4 _68_xe_draw[11] : packoffset(c0);
};

cbuffer XeFloatConstants : register(b2)
{
    float4 _310_xe_fc[1] : packoffset(c0);
};

cbuffer XeBoolLoopConstants : register(b3)
{
    uint4 _450_xe_bools[2] : packoffset(c0);
    int4 _450_xe_loops[32] : packoffset(c2);
};

float4 xe_cb_draw(int i) { return _68_xe_draw[i]; }
float4 xe_cb_fc(int i) { return _310_xe_fc[i]; }
uint4 xe_cb_bools(int i) { return _450_xe_bools[i]; }
int4 xe_cb_loops(int i) { return _450_xe_loops[i]; }
#endif

Texture2DArray<float4> tx0_view : register(t0);
SamplerState tx0_sampler : register(s1);

static float4 uv;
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
    uint _138_dummy_parameter;
    precise float2 _142 = offset / float2(int3(spvTextureSize(view, uint(0), _138_dummy_parameter)).xy);
    precise float2 _143 = uv_1 + _142;
    float2 c = _143;
    if (computed_lod)
    {
        float gradient_scale = exp2(bias);
        precise float2 _154 = ddx_coarse(c) * gradient_scale;
        float2 dx = _154;
        precise float2 _159 = ddy_coarse(c) * gradient_scale;
        float2 dy = _159;
        float4 param = view.SampleGrad(s, float3(c, 0.0f), dx, dy);
        uint param_1 = stage;
        float4 _174 = xe_texture_result(param, param_1);
        return _174;
    }
    float4 param_2 = view.SampleLevel(s, float3(c, 0.0f), bias);
    uint param_3 = stage;
    float4 _188 = xe_texture_result(param_2, param_3);
    return _188;
}

float kernel_weight(float texels)
{
    int below = int(texels);
    float between = texels - float(below);
    float a = _278[below];
    float _290;
    if ((below + 1) < 7)
    {
        _290 = _278[below + 1];
    }
    else
    {
        _290 = 0.0f;
    }
    float b = _290;
    return lerp(a, b, between);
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
    bool _216 = alpha < reference;
    bool _222;
    if (_216)
    {
        _222 = (function & 1u) != 0u;
    }
    else
    {
        _222 = _216;
    }
    bool _235;
    if (!_222)
    {
        bool _228 = alpha == reference;
        bool _234;
        if (_228)
        {
            _234 = (function & 2u) != 0u;
        }
        else
        {
            _234 = _228;
        }
        _235 = _234;
    }
    else
    {
        _235 = _222;
    }
    bool _249;
    if (!_235)
    {
        bool _241 = alpha > reference;
        bool _248;
        if (_241)
        {
            _248 = (function & 4u) != 0u;
        }
        else
        {
            _248 = _241;
        }
        _249 = _248;
    }
    else
    {
        _249 = _235;
    }
    return _249;
}

float xe_draw_color_exp_bias(int target)
{
    return xe_cb_draw(2)[target];
}

float4 xe_color_output(float4 color, int target)
{
    int param = target;
    precise float4 _257 = color * xe_draw_color_exp_bias(param);
    float4 c = _257;
    return c;
}

void frag_main()
{
    float2 _step = float2(0.0f, xe_cb_fc(0).y);
    int per_texel = clamp(BLOOM_QUALITY, 1, 8);
    int last = 6 * per_texel;
    uint param = 0u;
    float2 param_1 = uv.xy;
    float2 param_2 = 0.00146484375f.xx;
    float param_3 = 0.0f;
    bool param_4 = true;
    float4 sum = xe_tfetch2d(tx0_view, tx0_sampler, param, param_1, param_2, param_3, param_4) * 0.09517200291156768798828125f;
    float total = 0.09517200291156768798828125f;
    float kernel_total = 0.09517200291156768798828125f;
    for (int k = 1; k < 7; k++)
    {
        kernel_total += (2.0f * _278[k]);
    }
    for (int k_1 = 1; k_1 <= last; k_1++)
    {
        float texels = float(k_1) / float(per_texel);
        float param_5 = texels;
        float weight = kernel_weight(param_5);
        uint param_6 = 0u;
        float2 param_7 = uv.xy + (_step * texels);
        float2 param_8 = 0.00146484375f.xx;
        float param_9 = 0.0f;
        bool param_10 = true;
        uint param_11 = 0u;
        float2 param_12 = uv.xy - (_step * texels);
        float2 param_13 = 0.00146484375f.xx;
        float param_14 = 0.0f;
        bool param_15 = true;
        sum += ((xe_tfetch2d(tx0_view, tx0_sampler, param_6, param_7, param_8, param_9, param_10) + xe_tfetch2d(tx0_view, tx0_sampler, param_11, param_12, param_13, param_14, param_15)) * weight);
        total += (2.0f * weight);
    }
    sum *= (kernel_total / total);
    float4 color = float4(sum.xyz * v_color.xyz, sum.w);
    float param_16 = color.w;
    if (!xe_alpha_test_passes(param_16))
    {
        discard;
    }
    float4 param_17 = color;
    int param_18 = 0;
    out_color = xe_color_output(param_17, param_18);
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
#if XE_SLOT_1_ON
    v_color = stage_input.XE_SLOT_1;
#else
    v_color = 0.0f.xxxx;
#endif
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
