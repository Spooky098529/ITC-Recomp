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
    float4 _132_xe_draw[11] : packoffset(c0);
};

cbuffer XeFloatConstants : register(b2)
{
    float4 _802_xe_fc[73] : packoffset(c0);
};

cbuffer XeBoolLoopConstants : register(b3)
{
    uint4 _1156_xe_bools[2] : packoffset(c0);
    int4 _1156_xe_loops[32] : packoffset(c2);
};
float4 xe_cb_draw(int i) { return _132_xe_draw[i]; }
float4 xe_cb_fc(int i) { return _802_xe_fc[i]; }
uint4 xe_cb_bools(int i) { return _1156_xe_bools[i]; }
int4 xe_cb_loops(int i) { return _1156_xe_loops[i]; }
#endif

TextureCube<float4> xe_texture0 : register(t0);
SamplerState xe_sampler0 : register(s3);
Texture2DArray<float4> xe_texture2 : register(t1);
SamplerState xe_sampler1 : register(s4);
Texture2DArray<float4> xe_texture4 : register(t2);
SamplerState xe_sampler2 : register(s5);

static float4 gl_FragCoord;
static bool gl_FrontFacing;
static float4 xe_in_interpolator_0;
static float4 xe_in_interpolator_1;
static float4 xe_in_interpolator_2;
static float4 xe_in_interpolator_3;
static float4 xe_in_interpolator_4;
static float4 xe_in_interpolator_5;
static float4 xe_in_interpolator_6;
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

uint2 spvTextureSize(TextureCube<float4> Tex, uint Level, out uint Param)
{
    uint2 ret;
    Tex.GetDimensions(Level, ret.x, ret.y, Param);
    return ret;
}

uint xe_draw_flags()
{
    return asuint(xe_cb_draw(0).x);
}

float4 xe_param_gen()
{
    float x = abs(floor(gl_FragCoord.x));
    bool _626 = (xe_draw_flags() & 1u) != 0u;
    bool _633;
    if (_626)
    {
        _633 = !gl_FrontFacing;
    }
    else
    {
        _633 = _626;
    }
    if (_633)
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

float xe_mul(float a, float b)
{
    precise float _166 = a * b;
    float product = _166;
    return ((a == 0.0f) || (b == 0.0f)) ? 0.0f : product;
}

float xe_dp3(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    precise float _227 = xe_mul(param, param_1) + xe_mul(param_2, param_3);
    float sum = _227;
    float param_4 = a.z;
    float param_5 = b.z;
    precise float _236 = sum + xe_mul(param_4, param_5);
    sum = _236;
    return sum;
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

float xe_dp4(float4 a, float4 b)
{
    float3 param = a.xyz;
    float3 param_1 = b.xyz;
    float param_2 = a.w;
    float param_3 = b.w;
    precise float _255 = xe_dp3(param, param_1) + xe_mul(param_2, param_3);
    float sum = _255;
    return sum;
}

float4 xe_cube(float4 src)
{
    float3 d = float3(src.z, src.w, src.x);
    float3 m = abs(d);
    bool _290 = m.z >= m.x;
    bool _298;
    if (_290)
    {
        _298 = m.z >= m.y;
    }
    else
    {
        _298 = _290;
    }
    float4 r;
    if (_298)
    {
        float _308;
        if (d.z < 0.0f)
        {
            _308 = -d.x;
        }
        else
        {
            _308 = d.x;
        }
        precise float _321 = 2.0f * d.z;
        r = float4(-d.y, _308, _321, (d.z < 0.0f) ? 5.0f : 4.0f);
    }
    else
    {
        if (m.y >= m.x)
        {
            float _340;
            if (d.y < 0.0f)
            {
                _340 = -d.z;
            }
            else
            {
                _340 = d.z;
            }
            precise float _354 = 2.0f * d.y;
            r = float4(_340, d.x, _354, (d.y < 0.0f) ? 3.0f : 2.0f);
        }
        else
        {
            float _368;
            if (d.x < 0.0f)
            {
                _368 = d.z;
            }
            else
            {
                _368 = -d.z;
            }
            precise float _380 = 2.0f * d.x;
            r = float4(-d.y, _368, _380, float(d.x < 0.0f));
        }
    }
    return r;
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

float4 xe_tfetchcube(TextureCube<float4> view, SamplerState s, uint stage, float3 stf, float3 offset, float bias, bool computed_lod)
{
    uint _489_dummy_parameter;
    precise float2 _491 = offset.xy / float2(int2(spvTextureSize(view, uint(0), _489_dummy_parameter)));
    precise float2 _492 = stf.xy + _491;
    float2 st = _492;
    precise float2 _494 = st * 2.0f;
    precise float2 _497 = _494 + (-3.0f).xx;
    st = _497;
    precise float _503 = stf.z + offset.z;
    float face_value = _503;
    uint face = uint(clamp(face_value, 0.0f, 5.0f));
    bool negative = (face & 1u) != 0u;
    float face_sign = negative ? (-1.0f) : 1.0f;
    float3 direction;
    if ((face >> 1u) == 0u)
    {
        float _527;
        if (negative)
        {
            _527 = st.x;
        }
        else
        {
            _527 = -st.x;
        }
        direction = float3(face_sign, -st.y, _527);
    }
    else
    {
        if ((face >> 1u) == 1u)
        {
            float _548;
            if (negative)
            {
                _548 = -st.y;
            }
            else
            {
                _548 = st.y;
            }
            direction = float3(st.x, face_sign, _548);
        }
        else
        {
            float _561;
            if (negative)
            {
                _561 = -st.x;
            }
            else
            {
                _561 = st.x;
            }
            direction = float3(_561, -st.y, face_sign);
        }
    }
    if (computed_lod)
    {
        float gradient_scale = exp2(bias);
        precise float3 _586 = ddx_coarse(direction) * gradient_scale;
        float3 dx = _586;
        precise float3 _591 = ddy_coarse(direction) * gradient_scale;
        float3 dy = _591;
        float4 param = view.SampleGrad(s, direction, dx, dy);
        uint param_1 = stage;
        float4 _602 = xe_texture_result(param, param_1);
        return _602;
    }
    float4 param_2 = view.SampleLevel(s, direction, bias);
    uint param_3 = stage;
    float4 _613 = xe_texture_result(param_2, param_3);
    return _613;
}

float4 xe_tfetch2d(Texture2DArray<float4> view, SamplerState s, uint stage, float2 uv, float2 offset, float bias, bool computed_lod)
{
    uint _427_dummy_parameter;
    precise float2 _431 = offset / float2(int3(spvTextureSize(view, uint(0), _427_dummy_parameter)).xy);
    precise float2 _432 = uv + _431;
    float2 c = _432;
    if (computed_lod)
    {
        float gradient_scale = exp2(bias);
        precise float2 _443 = ddx_coarse(c) * gradient_scale;
        float2 dx = _443;
        precise float2 _448 = ddy_coarse(c) * gradient_scale;
        float2 dy = _448;
        float4 param = view.SampleGrad(s, float3(c, 0.0f), dx, dy);
        uint param_1 = stage;
        float4 _462 = xe_texture_result(param, param_1);
        return _462;
    }
    float4 param_2 = view.SampleLevel(s, float3(c, 0.0f), bias);
    uint param_3 = stage;
    float4 _476 = xe_texture_result(param_2, param_3);
    return _476;
}

float xe_max(float a, float b)
{
    return (a >= b) ? a : b;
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
    int param_10 = 5;
    float4 param_11 = xe_in_interpolator_5;
    float4 r5 = xe_input(param_10, param_11);
    int param_12 = 6;
    float4 param_13 = xe_in_interpolator_6;
    float4 r6 = xe_input(param_12, param_13);
    bool p = false;
    for (;;)
    {
        precise float3 _807 = (-r0.xyz) + xe_cb_fc(0).xyz;
        r0.y = _807.x;
        r0.z = _807.y;
        r0.w = _807.z;
        float3 param_14 = r1.zxy;
        float3 param_15 = r1.zxy;
        r1.w = xe_dp3(param_14, param_15);
        float3 param_16 = r0.wyz;
        float3 param_17 = r0.wyz;
        float v = xe_dp3(param_16, param_17);
        float s = rsqrt(abs(r1.w));
        r0.x = v;
        r1.w = s;
        float3 param_18 = r1.www;
        float3 param_19 = r1.xyz;
        float3 v_1 = xe_mul(param_18, param_19);
        float s_1 = rsqrt(abs(r0.x));
        r1.x = v_1.x;
        r1.y = v_1.y;
        r1.z = v_1.z;
        r0.x = s_1;
        float3 param_20 = r0.wyz;
        float3 param_21 = r0.xxx;
        float3 _867 = xe_mul(param_20, param_21);
        r0.x = _867.x;
        r0.y = _867.y;
        r0.z = _867.z;
        precise float4 _877 = -r0.xyzz;
        r6 = float4(bool4(true, true, true, false).x ? _877.x : 1.0f.xxxx.x, bool4(true, true, true, false).y ? _877.y : 1.0f.xxxx.y, bool4(true, true, true, false).z ? _877.z : 1.0f.xxxx.z, bool4(true, true, true, false).w ? _877.w : 1.0f.xxxx.w);
        float3 param_22 = -r0.xyz;
        float3 param_23 = r1.zxy;
        r1.w = xe_dp3(param_22, param_23);
        float4 param_24 = r1.zxyw;
        float4 param_25 = r6;
        r0.w = xe_dp4(param_24, param_25);
        float3 param_26 = -r1.xzy;
        float3 param_27 = r0.www;
        precise float3 _908 = xe_mul(param_26, param_27) + (-r0.yxz);
        r0.x = _908.x;
        r0.y = _908.y;
        r0.z = _908.z;
        float4 param_28 = r0.yyxz;
        r0 = xe_cube(param_28);
        float v_2 = r0.w;
        precise float _926 = 1.0f / abs(r0.z);
        float s_2 = _926;
        r1.z = v_2;
        r1.x = s_2;
        float2 param_29 = r0.yx;
        float2 param_30 = r1.xx;
        precise float2 _940 = xe_mul(param_29, param_30) + 1.5f.xx;
        r1.x = _940.x;
        r1.y = _940.y;
        uint param_31 = 6u;
        float3 param_32 = r1.xyz;
        float3 param_33 = float3(0.00146484375f, 0.00146484375f, 0.0f);
        float param_34 = 0.0f;
        bool param_35 = true;
        float3 _958 = xe_tfetchcube(xe_texture0, xe_sampler0, param_31, param_32, param_33, param_34, param_35).xyz;
        r1.x = _958.x;
        r1.y = _958.y;
        r1.z = _958.z;
        uint param_36 = 1u;
        float2 param_37 = r4.xy;
        float2 param_38 = 0.00146484375f.xx;
        float param_39 = 0.0f;
        bool param_40 = true;
        r4 = xe_tfetch2d(xe_texture2, xe_sampler1, param_36, param_37, param_38, param_39, param_40);
        uint param_41 = 0u;
        float2 param_42 = r3.xy;
        float2 param_43 = 0.00146484375f.xx;
        float param_44 = 0.0f;
        bool param_45 = true;
        r3 = xe_tfetch2d(xe_texture4, xe_sampler2, param_41, param_42, param_43, param_44, param_45);
        float param_46 = r2.x;
        float param_47 = xe_cb_fc(72).w;
        r0.x = xe_max(param_46, param_47);
        float3 param_48 = r4.xyz;
        float3 param_49 = r5.xyz;
        precise float3 _1005 = xe_mul(param_48, param_49) + (-r3.xyz);
        r2.x = _1005.x;
        r2.y = _1005.y;
        r2.z = _1005.z;
        float param_50 = r4.w;
        float param_51 = xe_cb_fc(63).y;
        float v_3 = xe_mul(param_50, param_51);
        float s_3 = r0.x;
        r0.y = v_3;
        r0.x = s_3;
        float param_52 = r3.w;
        float param_53 = xe_cb_fc(63).x;
        precise float _1038 = xe_mul(param_52, param_53) + r0.y;
        float e = clamp(_1038, 0.0f, 1.0f);
        xe_color0.w = e;
        float param_54 = r0.y;
        float param_55 = r5.w;
        float v_4 = xe_mul(param_54, param_55);
        float s_4 = 1.0f;
        r5.x = v_4;
        r0.y = s_4;
        float3 param_56 = r5.xxx;
        float3 param_57 = r2.yzx;
        precise float3 _1065 = xe_mul(param_56, param_57) + r3.yzx;
        r5.x = _1065.x;
        r5.y = _1065.y;
        r5.z = _1065.z;
        float3 param_58 = r1.xyz;
        float3 param_59 = xe_cb_fc(60).yyy;
        precise float3 _1083 = xe_mul(param_58, param_59) + r5.zxy;
        r5.x = _1083.x;
        r5.y = _1083.y;
        r5.z = _1083.z;
        precise float3 _1097 = r5.zxy + (-xe_cb_fc(72).zxy);
        float3 v_5 = _1097;
        float param_60 = r0.x;
        float param_61 = r0.y;
        float s_5 = xe_min(param_60, param_61);
        r5.y = v_5.x;
        r5.z = v_5.y;
        r5.w = v_5.z;
        r5.x = s_5;
        float3 param_62 = r5.zwy;
        float3 param_63 = r5.xxx;
        precise float3 _1126 = xe_mul(param_62, param_63) + xe_cb_fc(72).xyz;
        float3 e_1 = _1126;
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
    bool _681 = alpha < reference;
    bool _687;
    if (_681)
    {
        _687 = (function & 1u) != 0u;
    }
    else
    {
        _687 = _681;
    }
    bool _700;
    if (!_687)
    {
        bool _693 = alpha == reference;
        bool _699;
        if (_693)
        {
            _699 = (function & 2u) != 0u;
        }
        else
        {
            _699 = _693;
        }
        _700 = _699;
    }
    else
    {
        _700 = _687;
    }
    bool _714;
    if (!_700)
    {
        bool _706 = alpha > reference;
        bool _713;
        if (_706)
        {
            _713 = (function & 4u) != 0u;
        }
        else
        {
            _713 = _706;
        }
        _714 = _713;
    }
    else
    {
        _714 = _700;
    }
    return _714;
}

float xe_draw_color_exp_bias(int target)
{
    return xe_cb_draw(2)[target];
}

float4 xe_color_output(float4 color, int target)
{
    int param = target;
    precise float4 _722 = color * xe_draw_color_exp_bias(param);
    float4 c = _722;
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
#if XE_SLOT_5_ON
    xe_in_interpolator_5 = stage_input.XE_SLOT_5;
#else
    xe_in_interpolator_5 = 0.0f.xxxx;
#endif
#if XE_SLOT_6_ON
    xe_in_interpolator_6 = stage_input.XE_SLOT_6;
#else
    xe_in_interpolator_6 = 0.0f.xxxx;
#endif
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.xe_out_color_0 = xe_out_color_0;
    return stage_output;
}
