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
#ifndef SPIRV_CROSS_CONSTANT_ID_0
#define SPIRV_CROSS_CONSTANT_ID_0 65535u
#endif
static const uint XE_INTERPOLATOR_MASK = SPIRV_CROSS_CONSTANT_ID_0;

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
    float4 _106_xe_draw[11] : packoffset(c0);
};

cbuffer XeFloatConstants : register(b2)
{
    float4 _483_xe_fc[10] : packoffset(c0);
};

cbuffer XeBoolLoopConstants : register(b3)
{
    uint4 _636_xe_bools[2] : packoffset(c0);
    int4 _636_xe_loops[32] : packoffset(c2);
};
float4 xe_cb_draw(int i) { return _106_xe_draw[i]; }
float4 xe_cb_fc(int i) { return _483_xe_fc[i]; }
uint4 xe_cb_bools(int i) { return _636_xe_bools[i]; }
int4 xe_cb_loops(int i) { return _636_xe_loops[i]; }
#endif

Texture2DArray<float4> xe_texture0 : register(t0);
SamplerState xe_sampler0 : register(s2);
Texture2DArray<float4> xe_texture2 : register(t1);
SamplerState xe_sampler1 : register(s3);

static float4 gl_FragCoord;
static bool gl_FrontFacing;
static float4 xe_in_interpolator_0;
static float4 xe_in_interpolator_1;
static float4 xe_in_interpolator_2;
static float4 xe_in_interpolator_3;
static float4 xe_in_interpolator_4;
static float4 xe_out_color_0;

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
    float4 xe_out_color_0 : SV_Target0;
};

static float4 xe_color0;
static bool xe_killed;

uint3 spvTextureSize(Texture2DArray<float4> Tex, uint Level, out uint Param)
{
    uint3 ret;
    Tex.GetDimensions(Level, ret.x, ret.y, ret.z, Param);
    return ret;
}

uint xe_draw_flags()
{
    return asuint(xe_cb_draw(0).x);
}

float4 xe_param_gen()
{
    float x = abs(floor(gl_FragCoord.x));
    bool _302 = (xe_draw_flags() & 1u) != 0u;
    bool _309;
    if (_302)
    {
        _309 = !gl_FrontFacing;
    }
    else
    {
        _309 = _302;
    }
    if (_309)
    {
        x = asfloat(asuint(x) ^ 2147483648u);
    }
    float z = ((xe_draw_flags() & 2u) != 0u) ? (-0.0f) : 0.0f;
    return float4(x, abs(floor(gl_FragCoord.y)), z, 0.0f);
}

float4 xe_input(int n, float4 interpolator)
{
    if (n == XE_PARAM_GEN_REGISTER)
    {
        return xe_param_gen();
    }
    return (((XE_INTERPOLATOR_MASK >> uint(n)) & 1u) != 0u) ? interpolator : 0.0f.xxxx;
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
    uint _240_dummy_parameter;
    precise float2 _244 = offset / float2(int3(spvTextureSize(view, uint(0), _240_dummy_parameter)).xy);
    precise float2 _245 = uv + _244;
    float2 c = _245;
    if (computed_lod)
    {
        float gradient_scale = exp2(bias);
        precise float2 _256 = ddx_coarse(c) * gradient_scale;
        float2 dx = _256;
        precise float2 _261 = ddy_coarse(c) * gradient_scale;
        float2 dy = _261;
        float4 param = view.SampleGrad(s, float3(c, 0.0f), dx, dy);
        uint param_1 = stage;
        float4 _275 = xe_texture_result(param, param_1);
        return _275;
    }
    float4 param_2 = view.SampleLevel(s, float3(c, 0.0f), bias);
    uint param_3 = stage;
    float4 _289 = xe_texture_result(param_2, param_3);
    return _289;
}

float xe_max(float a, float b)
{
    return (a >= b) ? a : b;
}

float xe_mul(float a, float b)
{
    precise float _140 = a * b;
    float product = _140;
    return ((a == 0.0f) || (b == 0.0f)) ? 0.0f : product;
}

float2 xe_mul(float2 a, float2 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    return float2(xe_mul(param, param_1), xe_mul(param_2, param_3));
}

float3 xe_mul(float3 a, float3 b)
{
    float2 param = a.xy;
    float2 param_1 = b.xy;
    float param_2 = a.z;
    float param_3 = b.z;
    return float3(xe_mul(param, param_1), xe_mul(param_2, param_3));
}

float xe_min(float a, float b)
{
    return (a < b) ? a : b;
}

void xe_shader()
{
    int param = 0;
    float4 param_1 = xe_in_interpolator_0;
    float4 r0 = xe_input(param, param_1);
    int param_2 = 1;
    float4 param_3 = xe_in_interpolator_1;
    float4 r1 = xe_input(param_2, param_3);
    int param_4 = 2;
    float4 param_5 = xe_in_interpolator_2;
    float4 r2 = xe_input(param_4, param_5);
    int param_6 = 3;
    float4 param_7 = xe_in_interpolator_3;
    float4 r3 = xe_input(param_6, param_7);
    int param_8 = 4;
    float4 param_9 = xe_in_interpolator_4;
    float4 r4 = xe_input(param_8, param_9);
    bool p = false;
    for (;;)
    {
        uint param_10 = 1u;
        float2 param_11 = r2.xy;
        float2 param_12 = 0.00146484375f.xx;
        float param_13 = 0.0f;
        bool param_14 = true;
        r4 = xe_tfetch2d(xe_texture0, xe_sampler0, param_10, param_11, param_12, param_13, param_14);
        uint param_15 = 0u;
        float2 param_16 = r1.xy;
        float2 param_17 = 0.00146484375f.xx;
        float param_18 = 0.0f;
        bool param_19 = true;
        r1 = xe_tfetch2d(xe_texture2, xe_sampler1, param_15, param_16, param_17, param_18, param_19);
        float param_20 = r0.x;
        float param_21 = xe_cb_fc(9).w;
        r0.x = xe_max(param_20, param_21);
        float3 param_22 = r4.xyz;
        float3 param_23 = r3.xyz;
        precise float3 _503 = xe_mul(param_22, param_23) + (-r1.xyz);
        r2.x = _503.x;
        r2.y = _503.y;
        r2.z = _503.z;
        float param_24 = r4.w;
        float param_25 = xe_cb_fc(0).y;
        float v = xe_mul(param_24, param_25);
        float s = r0.x;
        r0.y = v;
        r0.x = s;
        float param_26 = r1.w;
        float param_27 = xe_cb_fc(0).x;
        precise float _535 = xe_mul(param_26, param_27) + r0.y;
        float e = clamp(_535, 0.0f, 1.0f);
        xe_color0.w = e;
        float param_28 = r0.y;
        float param_29 = r3.w;
        float v_1 = xe_mul(param_28, param_29);
        float s_1 = 1.0f;
        r3.x = v_1;
        r0.y = s_1;
        float3 param_30 = r3.xxx;
        float3 param_31 = r2.yzx;
        precise float3 _562 = xe_mul(param_30, param_31) + r1.yzx;
        r3.x = _562.x;
        r3.y = _562.y;
        r3.z = _562.z;
        precise float3 _577 = r3.zxy + (-xe_cb_fc(9).xyz);
        float3 v_2 = _577;
        float param_32 = r0.x;
        float param_33 = r0.y;
        float s_2 = xe_min(param_32, param_33);
        r3.y = v_2.x;
        r3.z = v_2.y;
        r3.w = v_2.z;
        r3.x = s_2;
        float3 param_34 = r3.yzw;
        float3 param_35 = r3.xxx;
        precise float3 _606 = xe_mul(param_34, param_35) + xe_cb_fc(9).xyz;
        float3 e_1 = _606;
        xe_color0.x = e_1.x;
        xe_color0.y = e_1.y;
        xe_color0.z = e_1.z;
        break;
    }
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
    bool _357 = alpha < reference;
    bool _363;
    if (_357)
    {
        _363 = (function & 1u) != 0u;
    }
    else
    {
        _363 = _357;
    }
    bool _376;
    if (!_363)
    {
        bool _369 = alpha == reference;
        bool _375;
        if (_369)
        {
            _375 = (function & 2u) != 0u;
        }
        else
        {
            _375 = _369;
        }
        _376 = _375;
    }
    else
    {
        _376 = _363;
    }
    bool _390;
    if (!_376)
    {
        bool _382 = alpha > reference;
        bool _389;
        if (_382)
        {
            _389 = (function & 4u) != 0u;
        }
        else
        {
            _389 = _382;
        }
        _390 = _389;
    }
    else
    {
        _390 = _376;
    }
    return _390;
}

float xe_draw_color_exp_bias(int target)
{
    return xe_cb_draw(2)[target];
}

float4 xe_color_output(float4 color, int target)
{
    int param = target;
    precise float4 _398 = color * xe_draw_color_exp_bias(param);
    float4 c = _398;
    return c;
}

void frag_main()
{
    xe_color0 = 0.0f.xxxx;
    xe_killed = false;
    xe_shader();
    float param = xe_color0.w;
    if (!xe_alpha_test_passes(param))
    {
        discard;
    }
    float4 param_1 = xe_color0;
    int param_2 = 0;
    xe_out_color_0 = xe_color_output(param_1, param_2);
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
#if XE_STRUCTURED_BLOCKS
    xe_block_base = stage_input.xe_block_base_in;
#endif
    gl_FragCoord = stage_input.gl_FragCoord;
    gl_FragCoord.w = 1.0 / gl_FragCoord.w;
    gl_FrontFacing = stage_input.gl_FrontFacing;
#if XE_SLOT_0_ON
    xe_in_interpolator_0 = stage_input.XE_SLOT_0;
#else
    xe_in_interpolator_0 = 0.0f.xxxx;
#endif
#if XE_SLOT_1_ON
    xe_in_interpolator_1 = stage_input.XE_SLOT_1;
#else
    xe_in_interpolator_1 = 0.0f.xxxx;
#endif
#if XE_SLOT_2_ON
    xe_in_interpolator_2 = stage_input.XE_SLOT_2;
#else
    xe_in_interpolator_2 = 0.0f.xxxx;
#endif
#if XE_SLOT_3_ON
    xe_in_interpolator_3 = stage_input.XE_SLOT_3;
#else
    xe_in_interpolator_3 = 0.0f.xxxx;
#endif
#if XE_SLOT_4_ON
    xe_in_interpolator_4 = stage_input.XE_SLOT_4;
#else
    xe_in_interpolator_4 = 0.0f.xxxx;
#endif
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.xe_out_color_0 = xe_out_color_0;
    return stage_output;
}
