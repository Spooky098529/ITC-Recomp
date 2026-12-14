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
#ifndef SPIRV_CROSS_CONSTANT_ID_1
#define SPIRV_CROSS_CONSTANT_ID_1 -1
#endif
static const int XE_PARAM_GEN_REGISTER = SPIRV_CROSS_CONSTANT_ID_1;
static const bool _234 = (XE_PARAM_GEN_REGISTER == 2);

static const float2 _359[16] = { float2(0.460799992084503173828125f, -2.40332794189453125f), float2(-0.708607971668243408203125f, -0.88883197307586669921875f), float2(1.92511999607086181640625f, -1.63020801544189453125f), float2(0.791552007198333740234375f, -2.0910079479217529296875f), float2(-0.9369599819183349609375f, -0.4352000057697296142578125f), float2(-1.23699200153350830078125f, -1.2267520427703857421875f), float2(1.7602560520172119140625f, -0.771071970462799072265625f), float2(-0.0511999987065792083740234375f, 0.10751999914646148681640625f), float2(-1.24108803272247314453125f, 1.16735994815826416015625f), float2(-1.89952003955841064453125f, -0.0040959999896585941314697265625f), float2(0.662527978420257568359375f, 0.18124799430370330810546875f), float2(0.700416028499603271484375f, 0.2795520126819610595703125f), float2(0.431104004383087158203125f, 0.83046400547027587890625f), float2(-1.48275196552276611328125f, 2.14527988433837890625f), float2(2.42380809783935546875f, 0.54988801479339599609375f), float2(0.555007994174957275390625f, 1.52678394317626953125f) };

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
    float4 _45_xe_draw[11] : packoffset(c0);
};

cbuffer XeFloatConstants : register(b2)
{
    float4 _250_xe_fc[2] : packoffset(c0);
};

cbuffer XeBoolLoopConstants : register(b3)
{
    uint4 _305_xe_bools[2] : packoffset(c0);
    int4 _305_xe_loops[32] : packoffset(c2);
};
float4 xe_cb_draw(int i) { return _45_xe_draw[i]; }
float4 xe_cb_fc(int i) { return _250_xe_fc[i]; }
uint4 xe_cb_bools(int i) { return _305_xe_bools[i]; }
int4 xe_cb_loops(int i) { return _305_xe_loops[i]; }
#endif


static float4 gl_FragCoord;
static bool gl_FrontFacing;
static float4 v_position;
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
    float4 gl_FragCoord : SV_Position;
    bool gl_FrontFacing : SV_IsFrontFace;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

uint xe_draw_flags()
{
    return asuint(xe_cb_draw(0).x);
}

float4 xe_param_gen()
{
    float x = abs(floor(gl_FragCoord.x));
    bool _75 = (xe_draw_flags() & 1u) != 0u;
    bool _82;
    if (_75)
    {
        _82 = !gl_FrontFacing;
    }
    else
    {
        _82 = _75;
    }
    if (_82)
    {
        x = asfloat(asuint(x) ^ 2147483648u);
    }
    float z = ((xe_draw_flags() & 2u) != 0u) ? (-0.0f) : 0.0f;
    return float4(x, abs(floor(gl_FragCoord.y)), z, 0.0f);
}

float3 hue_color(float h)
{
    float sector = floor(h);
    float f = h - sector;
    if (sector < 1.0f)
    {
        return float3(1.0f, f, 0.0f);
    }
    if (sector < 2.0f)
    {
        return float3(1.0f - f, 1.0f, 0.0f);
    }
    if (sector < 3.0f)
    {
        return float3(0.0f, 1.0f, f);
    }
    if (sector < 4.0f)
    {
        return float3(0.0f, 1.0f - f, 1.0f);
    }
    if (sector < 5.0f)
    {
        return float3(f, 0.0f, 1.0f);
    }
    return float3(1.0f, 0.0f, 1.0f - f);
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
    bool _133 = alpha < reference;
    bool _139;
    if (_133)
    {
        _139 = (function & 1u) != 0u;
    }
    else
    {
        _139 = _133;
    }
    bool _152;
    if (!_139)
    {
        bool _145 = alpha == reference;
        bool _151;
        if (_145)
        {
            _151 = (function & 2u) != 0u;
        }
        else
        {
            _151 = _145;
        }
        _152 = _151;
    }
    else
    {
        _152 = _139;
    }
    bool _166;
    if (!_152)
    {
        bool _158 = alpha > reference;
        bool _165;
        if (_158)
        {
            _165 = (function & 4u) != 0u;
        }
        else
        {
            _165 = _158;
        }
        _166 = _165;
    }
    else
    {
        _166 = _152;
    }
    return _166;
}

float xe_draw_color_exp_bias(int target)
{
    return xe_cb_draw(2)[target];
}

float4 xe_color_output(float4 color, int target)
{
    int param = target;
    precise float4 _174 = color * xe_draw_color_exp_bias(param);
    float4 c = _174;
    return c;
}

void frag_main()
{
    float4 _235;
    if (_234)
    {
        _235 = xe_param_gen();
    }
    else
    {
        _235 = v_position;
    }
    float4 position = _235;
    float t = (abs(position.y) - xe_cb_fc(0).y) * (1.0f / (xe_cb_fc(1).y - xe_cb_fc(0).y));
    if (t >= 1.0f)
    {
        t -= 1.0f;
    }
    float param = 6.0f * t;
    float4 color = float4(hue_color(param) * v_color.xyz, v_color.w);
    float param_1 = color.w;
    if (!xe_alpha_test_passes(param_1))
    {
        discard;
    }
    float4 param_2 = color;
    int param_3 = 0;
    out_color = xe_color_output(param_2, param_3);
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
#if XE_STRUCTURED_BLOCKS
    xe_block_base = stage_input.xe_block_base_in;
#endif
    gl_FragCoord = stage_input.gl_FragCoord;
    gl_FragCoord.w = 1.0 / gl_FragCoord.w;
    gl_FrontFacing = stage_input.gl_FrontFacing;
#if XE_SLOT_2_ON
    v_position = stage_input.XE_SLOT_2;
#else
    v_position = 0.0f.xxxx;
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
