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
    float4 _135_xe_draw[11] : packoffset(c0);
};

cbuffer XeBoolLoopConstants : register(b3)
{
    uint4 _173_xe_bools[2] : packoffset(c0);
    int4 _173_xe_loops[32] : packoffset(c2);
};

cbuffer XeFloatConstants : register(b2)
{
    float4 _669_xe_fc[256] : packoffset(c0);
};
float4 xe_cb_draw(int i) { return _135_xe_draw[i]; }
float4 xe_cb_fc(int i) { return _669_xe_fc[i]; }
uint4 xe_cb_bools(int i) { return _173_xe_bools[i]; }
int4 xe_cb_loops(int i) { return _173_xe_loops[i]; }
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
static float4 xe_in_interpolator_5;
static float4 xe_in_interpolator_6;
static float4 xe_in_interpolator_7;
static float4 xe_in_interpolator_8;
static float4 xe_in_interpolator_9;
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
    bool _432 = (xe_draw_flags() & 1u) != 0u;
    bool _439;
    if (_432)
    {
        _439 = !gl_FrontFacing;
    }
    else
    {
        _439 = _432;
    }
    if (_439)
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
    uint _370_dummy_parameter;
    precise float2 _374 = offset / float2(int3(spvTextureSize(view, uint(0), _370_dummy_parameter)).xy);
    precise float2 _375 = uv + _374;
    float2 c = _375;
    if (computed_lod)
    {
        float gradient_scale = exp2(bias);
        precise float2 _386 = ddx_coarse(c) * gradient_scale;
        float2 dx = _386;
        precise float2 _391 = ddy_coarse(c) * gradient_scale;
        float2 dy = _391;
        float4 param = view.SampleGrad(s, float3(c, 0.0f), dx, dy);
        uint param_1 = stage;
        float4 _405 = xe_texture_result(param, param_1);
        return _405;
    }
    float4 param_2 = view.SampleLevel(s, float3(c, 0.0f), bias);
    uint param_3 = stage;
    float4 _419 = xe_texture_result(param_2, param_3);
    return _419;
}

float xe_mul(float a, float b)
{
    precise float _213 = a * b;
    float product = _213;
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

float4 xe_mul(float4 a, float4 b)
{
    float2 param = a.xy;
    float2 param_1 = b.xy;
    float2 param_2 = a.zw;
    float2 param_3 = b.zw;
    return float4(xe_mul(param, param_1), xe_mul(param_2, param_3));
}

float xe_dp3(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    precise float _295 = xe_mul(param, param_1) + xe_mul(param_2, param_3);
    float sum = _295;
    float param_4 = a.z;
    float param_5 = b.z;
    precise float _304 = sum + xe_mul(param_4, param_5);
    sum = _304;
    return sum;
}

float3 xe_mul(float3 a, float3 b)
{
    float2 param = a.xy;
    float2 param_1 = b.xy;
    float param_2 = a.z;
    float param_3 = b.z;
    return float3(xe_mul(param, param_1), xe_mul(param_2, param_3));
}

uint xe_loop_count(uint n)
{
    return uint(xe_cb_loops(n).x);
}

int xe_loop_start(uint n)
{
    return xe_cb_loops(n).y;
}

float xe_max(float a, float b)
{
    return (a >= b) ? a : b;
}

int xe_loop_step(uint n)
{
    return xe_cb_loops(n).z;
}

bool xe_bool(uint n)
{
    return (xe_cb_bools(n >> 7u)[(n >> 5u) & 3u] & (1u << (n & 31u))) != 0u;
}

float3 xe_max(float3 a, float3 b)
{
    bool3 _321 = bool3(a.x >= b.x, a.y >= b.y, a.z >= b.z);
    return float3(_321.x ? a.x : b.x, _321.y ? a.y : b.y, _321.z ? a.z : b.z);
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
    int param_14 = 7;
    float4 param_15 = xe_in_interpolator_7;
    float4 r7 = xe_input(param_14, param_15);
    int param_16 = 8;
    float4 param_17 = xe_in_interpolator_8;
    float4 r8 = xe_input(param_16, param_17);
    int param_18 = 9;
    float4 param_19 = xe_in_interpolator_9;
    float4 r9 = xe_input(param_18, param_19);
    bool p = false;
    float ps = 0.0f;
    int pc = 0;
    uint4 loop_count = uint4(0u, 0u, 0u, 0u);
    int4 loop_aL = int4(0, 0, 0, 0);
    float _1208;
    float _1325;
    while (true)
    {
        switch (pc)
        {
            case 0:
            {
                uint param_20 = 1u;
                float2 param_21 = r4.xy;
                float2 param_22 = 0.00146484375f.xx;
                float param_23 = 0.0f;
                bool param_24 = true;
                float3 _648 = xe_tfetch2d(xe_texture0, xe_sampler0, param_20, param_21, param_22, param_23, param_24).xyz;
                r4.x = _648.x;
                r4.y = _648.y;
                r4.z = _648.z;
                float4 param_25 = r2.yzxy;
                float4 param_26 = r1.zxyx;
                r9 = xe_mul(param_25, param_26);
                precise float3 _674 = (-r0.xyz) + xe_cb_fc(4).xyz;
                r6.y = _674.x;
                r6.z = _674.y;
                r6.w = _674.z;
                float3 param_27 = r6.wyz;
                float3 param_28 = r6.wyz;
                float v = xe_dp3(param_27, param_28);
                float s = float((-abs(r5.x)) > 0.0f);
                ps = s;
                r3.z = v;
                r8.y = s;
                float3 param_29 = r4.xzy;
                float3 param_30 = 2.0f.xxx;
                precise float3 _710 = xe_mul(param_29, param_30) + (-1.0f).xxx;
                r4.x = _710.x;
                r4.y = _710.y;
                r4.z = _710.z;
                precise float _723 = r9.z + (-r9.w);
                float v_1 = _723;
                float s_1 = float((-abs(r5.x)) > 0.0f);
                ps = s_1;
                r7.z = v_1;
                r8.z = s_1;
                float2 param_31 = -r2.zx;
                float2 param_32 = r1.yz;
                precise float2 _746 = xe_mul(param_31, param_32) + r9.xy;
                r7.x = _746.x;
                r7.y = _746.y;
                float3 param_33 = r7.yxz;
                float3 param_34 = r2.www;
                float3 v_2 = xe_mul(param_33, param_34);
                float s_2 = float((-abs(r5.x)) > 0.0f);
                ps = s_2;
                r7.x = v_2.x;
                r7.y = v_2.y;
                r7.z = v_2.z;
                r8.x = s_2;
                float3 param_35 = r7.zyx;
                float3 param_36 = r4.zzz;
                float3 v_3 = xe_mul(param_35, param_36);
                float s_3 = 0.0f;
                ps = s_3;
                r7.x = v_3.x;
                r7.y = v_3.y;
                r7.z = v_3.z;
                r6.x = s_3;
                float3 param_37 = r4.xxx;
                float3 param_38 = r2.yxz;
                precise float3 _804 = xe_mul(param_37, param_38) + r7.zyx;
                r2.x = _804.x;
                r2.y = _804.y;
                r2.z = _804.z;
                float3 param_39 = r4.yyy;
                float3 param_40 = r1.zxy;
                precise float3 _820 = xe_mul(param_39, param_40) + r2.zyx;
                r4.x = _820.x;
                r4.y = _820.y;
                r4.z = _820.z;
                float3 param_41 = r4.xyz;
                float3 param_42 = r4.xyz;
                float v_4 = xe_dp3(param_41, param_42);
                float s_4 = rsqrt(abs(r3.z));
                ps = s_4;
                r0.w = v_4;
                r2.x = s_4;
                float3 param_43 = r6.wyz;
                float3 param_44 = r2.xxx;
                float3 v_5 = xe_mul(param_43, param_44);
                float s_5 = rsqrt(abs(r0.w));
                ps = s_5;
                r2.x = v_5.x;
                r2.y = v_5.y;
                r2.z = v_5.z;
                r0.w = s_5;
                float3 param_45 = r4.xzy;
                float3 param_46 = r0.www;
                float3 v_6 = xe_mul(param_45, param_46);
                float s_6 = 0.0f;
                ps = s_6;
                r7.x = v_6.x;
                r7.y = v_6.y;
                r7.z = v_6.z;
                r6.z = s_6;
                float3 param_47 = -r2.xyz;
                float3 param_48 = r7.xzy;
                float v_7 = xe_dp3(param_47, param_48);
                float s_7 = 0.0f;
                ps = s_7;
                r0.w = v_7;
                r6.y = s_7;
                precise float _907 = r0.w + r0.w;
                float v_8 = _907;
                float s_8 = 1.0f;
                ps = s_8;
                r0.w = v_8;
                r2.w = s_8;
                float3 param_49 = -r7.xyz;
                float3 param_50 = r0.www;
                precise float3 _925 = xe_mul(param_49, param_50) + (-r2.xzy);
                r2.x = _925.x;
                r2.y = _925.y;
                r2.z = _925.z;
                uint param_51 = 31u;
                loop_count = uint4(xe_loop_count(param_51), loop_count.xyz);
                uint param_52 = 31u;
                loop_aL = int4(xe_loop_start(param_52), loop_aL.xyz);
                if (loop_count.x == 0u)
                {
                    pc = 19;
                    break;
                }
                float4 _957 = r0;
                precise float3 _959 = -_957.xzy;
                int _962 = loop_aL.x + 8;
                precise float3 _966 = _959 + xe_cb_fc(_962).xzy;
                float3 v_9 = _966;
                float _970 = abs(r5.x);
                precise float _971 = -_970;
                bool _972 = _971 > 0.0f;
                float _973 = float(_972);
                float s_9 = _973;
                float _974 = s_9;
                ps = _974;
                float3 _975 = v_9;
                r4.x = _975.x;
                r4.y = _975.y;
                r4.z = _975.z;
                float _982 = s_9;
                r1.x = _982;
                float4 _986 = r4;
                float3 param_53 = _986.yxz;
                float4 _989 = r4;
                float3 param_54 = _989.yxz;
                float _991 = xe_dp3(param_53, param_54);
                float v_10 = _991;
                bool _994 = r2.w == 0.0f;
                p = _994;
                bool _996 = p;
                float _997 = _996 ? 0.0f : 1.0f;
                float s_10 = _997;
                float _998 = s_10;
                ps = _998;
                float _999 = v_10;
                r9.y = _999;
                float v_11 = 1.0f;
                float _1004 = r9.y;
                float _1005 = abs(_1004);
                float _1006 = sqrt(_1005);
                float s_11 = _1006;
                float _1007 = s_11;
                ps = _1007;
                float _1008 = v_11;
                r9.z = _1008;
                float _1010 = s_11;
                r9.x = _1010;
                int _1016 = loop_aL.x + 16;
                float3 param_55 = xe_cb_fc(_1016).xyz;
                float4 _1022 = r9;
                float3 param_56 = _1022.yxz;
                float _1024 = xe_dp3(param_55, param_56);
                float v_12 = _1024;
                float _1027 = r9.y;
                float _1028 = abs(_1027);
                float _1029 = rsqrt(_1028);
                float s_12 = _1029;
                float _1030 = s_12;
                ps = _1030;
                float _1031 = v_12;
                r0.w = _1031;
                float _1033 = s_12;
                r1.y = _1033;
                float4 _1037 = r4;
                float3 param_57 = _1037.yzx;
                float4 _1040 = r1;
                float3 param_58 = _1040.yyy;
                float3 _1042 = xe_mul(param_57, param_58);
                float3 v_13 = _1042;
                float _1045 = r0.w;
                precise float _1046 = 1.0f / _1045;
                float s_13 = _1046;
                float _1047 = s_13;
                ps = _1047;
                float3 _1048 = v_13;
                r4.x = _1048.x;
                r4.y = _1048.y;
                r4.z = _1048.z;
                float _1055 = s_13;
                r1.y = _1055;
                bool _1057 = p;
                bool _1058 = !_1057;
                if (_1058)
                {
                    pc = 8;
                    break;
                }
                int _1065 = loop_aL.x + 47;
                float3 param_59 = xe_cb_fc(_1065).xzy;
                float3 param_60 = xe_cb_fc(65).www;
                float3 _1075 = xe_mul(param_59, param_60);
                float _1077 = _1075.x;
                r9.x = _1077;
                float _1079 = _1075.y;
                r9.y = _1079;
                float _1081 = _1075.z;
                r9.z = _1081;
                float3 param_61 = r7.xzy;
                float4 _1086 = r4;
                float3 param_62 = _1086.xzy;
                float _1088 = xe_dp3(param_61, param_62);
                r0.w = _1088;
                float _1092 = r0.w;
                float param_63 = _1092;
                float param_64 = 0.0f;
                float _1094 = xe_max(param_63, param_64);
                r0.w = _1094;
                float4 _1097 = r9;
                float3 param_65 = _1097.zxy;
                float4 _1100 = r0;
                float3 param_66 = _1100.www;
                float3 _1102 = xe_mul(param_65, param_66);
                float _1104 = _1102.x;
                r4.x = _1104;
                float _1106 = _1102.y;
                r4.y = _1106;
                float _1108 = _1102.z;
                r4.z = _1108;
                float4 _1110 = r4;
                float3 param_67 = _1110.yzx;
                float4 _1113 = r1;
                float3 param_68 = _1113.yyy;
                float3 _1115 = xe_mul(param_67, param_68);
                float4 _1116 = r6;
                precise float3 _1118 = _1115 + _1116.xyz;
                r6.x = _1118.x;
                r6.y = _1118.y;
                r6.z = _1118.z;
                pc = 17;
                break;
            }
            case 4:
            {
                float4 _957 = r0;
                precise float3 _959 = -_957.xzy;
                int _962 = loop_aL.x + 8;
                precise float3 _966 = _959 + xe_cb_fc(_962).xzy;
                float3 v_9 = _966;
                float _970 = abs(r5.x);
                precise float _971 = -_970;
                bool _972 = _971 > 0.0f;
                float _973 = float(_972);
                float s_9 = _973;
                float _974 = s_9;
                ps = _974;
                float3 _975 = v_9;
                r4.x = _975.x;
                r4.y = _975.y;
                r4.z = _975.z;
                float _982 = s_9;
                r1.x = _982;
                float4 _986 = r4;
                float3 param_53 = _986.yxz;
                float4 _989 = r4;
                float3 param_54 = _989.yxz;
                float _991 = xe_dp3(param_53, param_54);
                float v_10 = _991;
                bool _994 = r2.w == 0.0f;
                p = _994;
                bool _996 = p;
                float _997 = _996 ? 0.0f : 1.0f;
                float s_10 = _997;
                float _998 = s_10;
                ps = _998;
                float _999 = v_10;
                r9.y = _999;
                float v_11 = 1.0f;
                float _1004 = r9.y;
                float _1005 = abs(_1004);
                float _1006 = sqrt(_1005);
                float s_11 = _1006;
                float _1007 = s_11;
                ps = _1007;
                float _1008 = v_11;
                r9.z = _1008;
                float _1010 = s_11;
                r9.x = _1010;
                int _1016 = loop_aL.x + 16;
                float3 param_55 = xe_cb_fc(_1016).xyz;
                float4 _1022 = r9;
                float3 param_56 = _1022.yxz;
                float _1024 = xe_dp3(param_55, param_56);
                float v_12 = _1024;
                float _1027 = r9.y;
                float _1028 = abs(_1027);
                float _1029 = rsqrt(_1028);
                float s_12 = _1029;
                float _1030 = s_12;
                ps = _1030;
                float _1031 = v_12;
                r0.w = _1031;
                float _1033 = s_12;
                r1.y = _1033;
                float4 _1037 = r4;
                float3 param_57 = _1037.yzx;
                float4 _1040 = r1;
                float3 param_58 = _1040.yyy;
                float3 _1042 = xe_mul(param_57, param_58);
                float3 v_13 = _1042;
                float _1045 = r0.w;
                precise float _1046 = 1.0f / _1045;
                float s_13 = _1046;
                float _1047 = s_13;
                ps = _1047;
                float3 _1048 = v_13;
                r4.x = _1048.x;
                r4.y = _1048.y;
                r4.z = _1048.z;
                float _1055 = s_13;
                r1.y = _1055;
                bool _1057 = p;
                bool _1058 = !_1057;
                if (_1058)
                {
                    pc = 8;
                    break;
                }
                int _1065 = loop_aL.x + 47;
                float3 param_59 = xe_cb_fc(_1065).xzy;
                float3 param_60 = xe_cb_fc(65).www;
                float3 _1075 = xe_mul(param_59, param_60);
                float _1077 = _1075.x;
                r9.x = _1077;
                float _1079 = _1075.y;
                r9.y = _1079;
                float _1081 = _1075.z;
                r9.z = _1081;
                float3 param_61 = r7.xzy;
                float4 _1086 = r4;
                float3 param_62 = _1086.xzy;
                float _1088 = xe_dp3(param_61, param_62);
                r0.w = _1088;
                float _1092 = r0.w;
                float param_63 = _1092;
                float param_64 = 0.0f;
                float _1094 = xe_max(param_63, param_64);
                r0.w = _1094;
                float4 _1097 = r9;
                float3 param_65 = _1097.zxy;
                float4 _1100 = r0;
                float3 param_66 = _1100.www;
                float3 _1102 = xe_mul(param_65, param_66);
                float _1104 = _1102.x;
                r4.x = _1104;
                float _1106 = _1102.y;
                r4.y = _1106;
                float _1108 = _1102.z;
                r4.z = _1108;
                float4 _1110 = r4;
                float3 param_67 = _1110.yzx;
                float4 _1113 = r1;
                float3 param_68 = _1113.yyy;
                float3 _1115 = xe_mul(param_67, param_68);
                float4 _1116 = r6;
                precise float3 _1118 = _1115 + _1116.xyz;
                r6.x = _1118.x;
                r6.y = _1118.y;
                r6.z = _1118.z;
                pc = 17;
                break;
            }
            case 8:
            {
                float3 param_69 = r4.xzy;
                float3 param_70 = xe_cb_fc(loop_aL.x + 24).zxy;
                r0.w = xe_dp3(param_69, param_70);
                r3.z = float(r0.w > xe_cb_fc(loop_aL.x + 32).x);
                p = r3.z == 0.0f;
                ps = p ? 0.0f : 1.0f;
                if (p)
                {
                    precise float _1167 = r0.w + (-xe_cb_fc(loop_aL.x + 32).y);
                    r0.w = _1167;
                    float param_71 = r0.w;
                    float param_72 = xe_cb_fc(loop_aL.x + 32).z;
                    r0.w = xe_mul(param_71, param_72);
                }
                if (!p)
                {
                    ps = 1.0f;
                    r0.w = ps;
                }
                float4 pa = 0.0f.xxxx;
                float4 pb = r0.wwww;
                bool _1192 = pa.w == 0.0f;
                bool _1198;
                if (_1192)
                {
                    _1198 = pb.w > 0.0f;
                }
                else
                {
                    _1198 = _1192;
                }
                p = _1198;
                bool _1201 = pa.x == 0.0f;
                bool _1207;
                if (_1201)
                {
                    _1207 = pb.x > 0.0f;
                }
                else
                {
                    _1207 = _1201;
                }
                if (_1207)
                {
                    _1208 = -1.0f;
                }
                else
                {
                    _1208 = pa.x;
                }
                precise float _1215 = _1208 + 1.0f;
                r1.z = _1215;
                if (p)
                {
                    float3 param_73 = xe_cb_fc(loop_aL.x + 47).xyz;
                    float3 param_74 = xe_cb_fc(65).www;
                    float3 _1231 = xe_mul(param_73, param_74);
                    r9.x = _1231.x;
                    r9.y = _1231.y;
                    r9.z = _1231.z;
                    float3 param_75 = r7.xzy;
                    float3 param_76 = r4.xzy;
                    r3.z = xe_dp3(param_75, param_76);
                    float param_77 = r3.z;
                    float param_78 = 0.0f;
                    float v_14 = xe_max(param_77, param_78);
                    float s_14 = r1.y;
                    ps = s_14;
                    r3.z = v_14;
                    float3 param_79 = r9.zxy;
                    float3 param_80 = r3.zzz;
                    float3 v_15 = xe_mul(param_79, param_80);
                    float param_81 = r0.w;
                    float param_82 = ps;
                    float s_15 = xe_mul(param_81, param_82);
                    ps = s_15;
                    r9.x = v_15.x;
                    r9.y = v_15.y;
                    r9.z = v_15.z;
                    r1.y = s_15;
                    float3 param_83 = r9.yxz;
                    float3 param_84 = r1.yyy;
                    precise float3 _1292 = xe_mul(param_83, param_84) + r6.xyz;
                    r6.x = _1292.x;
                    r6.y = _1292.y;
                    r6.z = _1292.z;
                }
                float4 pa_1 = r1.zzzz;
                float4 pb_1 = r2.wwww;
                bool _1307 = pa_1.w == 0.0f;
                bool _1314;
                if (_1307)
                {
                    _1314 = !(pb_1.w == 0.0f);
                }
                else
                {
                    _1314 = _1307;
                }
                p = _1314;
                bool _1317 = pa_1.x == 0.0f;
                bool _1324;
                if (_1317)
                {
                    _1324 = !(pb_1.x == 0.0f);
                }
                else
                {
                    _1324 = _1317;
                }
                if (_1324)
                {
                    _1325 = -1.0f;
                }
                else
                {
                    _1325 = pa_1.x;
                }
                precise float _1332 = _1325 + 1.0f;
                r1.z = _1332;
                if (p)
                {
                    float3 param_85 = r4.xzy;
                    float3 param_86 = r2.xzy;
                    r0.w = xe_dp3(param_85, param_86);
                    float param_87 = r0.w;
                    float param_88 = 9.9999997473787516355514526367188e-06f;
                    r0.w = xe_max(param_87, param_88);
                    ps = log2(abs(r0.w));
                    r0.w = ps;
                    float param_89 = xe_cb_fc(64).x;
                    float param_90 = r0.w;
                    ps = xe_mul(param_89, param_90);
                    r0.w = ps;
                    float3 param_91 = xe_cb_fc(loop_aL.x + 55).xyz;
                    float3 param_92 = xe_cb_fc(66).xyz;
                    float3 v_16 = xe_mul(param_91, param_92);
                    float s_16 = exp2(r0.w);
                    ps = s_16;
                    r4.x = v_16.x;
                    r4.y = v_16.y;
                    r4.z = v_16.z;
                    r0.w = s_16;
                    float3 param_93 = r4.zxy;
                    float3 param_94 = r0.www;
                    float3 _1403 = xe_mul(param_93, param_94);
                    r4.x = _1403.x;
                    r4.y = _1403.y;
                    r4.z = _1403.z;
                }
                if (p)
                {
                    float3 param_95 = r4.xyz;
                    float3 param_96 = r1.yyy;
                    precise float3 _1422 = xe_mul(param_95, param_96) + r8.xyz;
                    r8.x = _1422.x;
                    r8.y = _1422.y;
                    r8.z = _1422.z;
                }
                precise float _1432 = r1.z - 1.0f;
                float pop = _1432;
                p = pop <= 0.0f;
                ps = p ? 0.0f : pop;
                r1.z = ps;
                precise float _1443 = r1.z - 1.0f;
                float pop_1 = _1443;
                p = pop_1 <= 0.0f;
                ps = p ? 0.0f : pop_1;
                r1.z = ps;
                precise float _1453 = 1.0f + r1.x;
                ps = _1453;
                float _1454 = ps;
                r0.w = _1454;
                float _1457 = r0.w;
                bool _1458 = 2.0f > _1457;
                float _1459 = float(_1458);
                r2.w = _1459;
                uint _1463 = loop_count.x;
                uint _1464 = _1463 - 1u;
                uint count = _1464;
                uint _1465 = count;
                bool _1466 = _1465 != 0u;
                if (_1466)
                {
                    uint _1469 = count;
                    loop_count.x = _1469;
                    uint param_97 = 31u;
                    int _1472 = xe_loop_step(param_97);
                    int _1474 = loop_aL.x;
                    int _1475 = _1474 + _1472;
                    loop_aL.x = _1475;
                    pc = 4;
                    break;
                }
                uint4 _1478 = loop_count;
                uint4 _1483 = uint4(_1478.yzw, 0u);
                loop_count = _1483;
                int4 _1484 = loop_aL;
                int4 _1489 = int4(_1484.yzw, 0);
                loop_aL = _1489;
                uint param_98 = 0u;
                float2 param_99 = r3.xy;
                float2 param_100 = 0.00146484375f.xx;
                float param_101 = 0.0f;
                bool param_102 = true;
                float4 _1499 = xe_tfetch2d(xe_texture2, xe_sampler1, param_98, param_99, param_100, param_101, param_102);
                r0 = _1499;
                precise float3 _1507 = xe_cb_fc(40).zyx + xe_cb_fc(65).zyx;
                r2.x = _1507.x;
                r2.y = _1507.y;
                r2.z = _1507.z;
                float4 _1514 = r2;
                precise float3 _1518 = _1514.zxy + r6.xyz;
                r2.x = _1518.x;
                r2.y = _1518.y;
                r2.z = _1518.z;
                float _1528 = r0.w;
                float param_103 = _1528;
                float param_104 = xe_cb_fc(67).x;
                float _1532 = xe_mul(param_103, param_104);
                r2.w = _1532;
                float _1536 = r2.w;
                float param_105 = _1536;
                float _1539 = r5.w;
                float param_106 = _1539;
                float _1540 = xe_mul(param_105, param_106);
                float _1541 = clamp(_1540, 0.0f, 1.0f);
                r5.w = _1541;
                float4 _1544 = r2;
                float3 param_107 = _1544.yxz;
                float4 _1547 = r5;
                float3 param_108 = _1547.zxy;
                float3 _1549 = xe_mul(param_107, param_108);
                float _1551 = _1549.x;
                r5.x = _1551;
                float _1553 = _1549.y;
                r5.y = _1553;
                float _1555 = _1549.z;
                r5.z = _1555;
                float4 _1557 = r5;
                float3 param_109 = _1557.xzy;
                float4 _1560 = r0;
                float3 param_110 = _1560.zyx;
                float3 _1562 = xe_mul(param_109, param_110);
                precise float3 _1565 = _1562 + r8.xzy;
                r5.x = _1565.x;
                r5.y = _1565.y;
                r5.z = _1565.z;
                uint param_111 = 128u;
                bool _1574 = xe_bool(param_111);
                bool _1575 = !_1574;
                if (_1575)
                {
                    pc = 23;
                    break;
                }
                float4 _1582 = r5;
                float3 param_112 = _1582.xyz;
                float3 param_113 = 0.0f.xxx;
                float3 _1585 = xe_max(param_112, param_113);
                float _1587 = _1585.x;
                r5.x = _1587;
                float _1589 = _1585.y;
                r5.y = _1589;
                float _1591 = _1585.z;
                r5.z = _1591;
                float param_114 = r1.w;
                float param_115 = xe_cb_fc(76).w;
                float _1599 = xe_max(param_114, param_115);
                r0.x = _1599;
                float _1603 = r0.x;
                float param_116 = _1603;
                float param_117 = 1.0f;
                float _1605 = xe_min(param_116, param_117);
                r0.x = _1605;
                float4 _1607 = r5;
                precise float3 _1612 = -xe_cb_fc(76).zyx;
                precise float3 _1613 = _1607.xyz + _1612;
                r5.x = _1613.x;
                r5.y = _1613.y;
                r5.z = _1613.z;
                float4 _1621 = r5;
                float3 param_118 = _1621.zyx;
                float4 _1624 = r0;
                float3 param_119 = _1624.xxx;
                float3 _1626 = xe_mul(param_118, param_119);
                precise float3 _1630 = _1626 + xe_cb_fc(76).xyz;
                r5.x = _1630.x;
                r5.y = _1630.y;
                r5.z = _1630.z;
                float4 _1638 = r5;
                float4 e = _1638;
                float4 _1639 = e;
                xe_color0 = _1639;
                pc = -1;
                break;
            }
            case 17:
            {
                precise float _1453 = 1.0f + r1.x;
                ps = _1453;
                float _1454 = ps;
                r0.w = _1454;
                float _1457 = r0.w;
                bool _1458 = 2.0f > _1457;
                float _1459 = float(_1458);
                r2.w = _1459;
                uint _1463 = loop_count.x;
                uint _1464 = _1463 - 1u;
                uint count = _1464;
                uint _1465 = count;
                bool _1466 = _1465 != 0u;
                if (_1466)
                {
                    uint _1469 = count;
                    loop_count.x = _1469;
                    uint param_97 = 31u;
                    int _1472 = xe_loop_step(param_97);
                    int _1474 = loop_aL.x;
                    int _1475 = _1474 + _1472;
                    loop_aL.x = _1475;
                    pc = 4;
                    break;
                }
                uint4 _1478 = loop_count;
                uint4 _1483 = uint4(_1478.yzw, 0u);
                loop_count = _1483;
                int4 _1484 = loop_aL;
                int4 _1489 = int4(_1484.yzw, 0);
                loop_aL = _1489;
                uint param_98 = 0u;
                float2 param_99 = r3.xy;
                float2 param_100 = 0.00146484375f.xx;
                float param_101 = 0.0f;
                bool param_102 = true;
                float4 _1499 = xe_tfetch2d(xe_texture2, xe_sampler1, param_98, param_99, param_100, param_101, param_102);
                r0 = _1499;
                precise float3 _1507 = xe_cb_fc(40).zyx + xe_cb_fc(65).zyx;
                r2.x = _1507.x;
                r2.y = _1507.y;
                r2.z = _1507.z;
                float4 _1514 = r2;
                precise float3 _1518 = _1514.zxy + r6.xyz;
                r2.x = _1518.x;
                r2.y = _1518.y;
                r2.z = _1518.z;
                float _1528 = r0.w;
                float param_103 = _1528;
                float param_104 = xe_cb_fc(67).x;
                float _1532 = xe_mul(param_103, param_104);
                r2.w = _1532;
                float _1536 = r2.w;
                float param_105 = _1536;
                float _1539 = r5.w;
                float param_106 = _1539;
                float _1540 = xe_mul(param_105, param_106);
                float _1541 = clamp(_1540, 0.0f, 1.0f);
                r5.w = _1541;
                float4 _1544 = r2;
                float3 param_107 = _1544.yxz;
                float4 _1547 = r5;
                float3 param_108 = _1547.zxy;
                float3 _1549 = xe_mul(param_107, param_108);
                float _1551 = _1549.x;
                r5.x = _1551;
                float _1553 = _1549.y;
                r5.y = _1553;
                float _1555 = _1549.z;
                r5.z = _1555;
                float4 _1557 = r5;
                float3 param_109 = _1557.xzy;
                float4 _1560 = r0;
                float3 param_110 = _1560.zyx;
                float3 _1562 = xe_mul(param_109, param_110);
                precise float3 _1565 = _1562 + r8.xzy;
                r5.x = _1565.x;
                r5.y = _1565.y;
                r5.z = _1565.z;
                uint param_111 = 128u;
                bool _1574 = xe_bool(param_111);
                bool _1575 = !_1574;
                if (_1575)
                {
                    pc = 23;
                    break;
                }
                float4 _1582 = r5;
                float3 param_112 = _1582.xyz;
                float3 param_113 = 0.0f.xxx;
                float3 _1585 = xe_max(param_112, param_113);
                float _1587 = _1585.x;
                r5.x = _1587;
                float _1589 = _1585.y;
                r5.y = _1589;
                float _1591 = _1585.z;
                r5.z = _1591;
                float param_114 = r1.w;
                float param_115 = xe_cb_fc(76).w;
                float _1599 = xe_max(param_114, param_115);
                r0.x = _1599;
                float _1603 = r0.x;
                float param_116 = _1603;
                float param_117 = 1.0f;
                float _1605 = xe_min(param_116, param_117);
                r0.x = _1605;
                float4 _1607 = r5;
                precise float3 _1612 = -xe_cb_fc(76).zyx;
                precise float3 _1613 = _1607.xyz + _1612;
                r5.x = _1613.x;
                r5.y = _1613.y;
                r5.z = _1613.z;
                float4 _1621 = r5;
                float3 param_118 = _1621.zyx;
                float4 _1624 = r0;
                float3 param_119 = _1624.xxx;
                float3 _1626 = xe_mul(param_118, param_119);
                precise float3 _1630 = _1626 + xe_cb_fc(76).xyz;
                r5.x = _1630.x;
                r5.y = _1630.y;
                r5.z = _1630.z;
                float4 _1638 = r5;
                float4 e = _1638;
                float4 _1639 = e;
                xe_color0 = _1639;
                pc = -1;
                break;
            }
            case 19:
            {
                uint param_98 = 0u;
                float2 param_99 = r3.xy;
                float2 param_100 = 0.00146484375f.xx;
                float param_101 = 0.0f;
                bool param_102 = true;
                float4 _1499 = xe_tfetch2d(xe_texture2, xe_sampler1, param_98, param_99, param_100, param_101, param_102);
                r0 = _1499;
                precise float3 _1507 = xe_cb_fc(40).zyx + xe_cb_fc(65).zyx;
                r2.x = _1507.x;
                r2.y = _1507.y;
                r2.z = _1507.z;
                float4 _1514 = r2;
                precise float3 _1518 = _1514.zxy + r6.xyz;
                r2.x = _1518.x;
                r2.y = _1518.y;
                r2.z = _1518.z;
                float _1528 = r0.w;
                float param_103 = _1528;
                float param_104 = xe_cb_fc(67).x;
                float _1532 = xe_mul(param_103, param_104);
                r2.w = _1532;
                float _1536 = r2.w;
                float param_105 = _1536;
                float _1539 = r5.w;
                float param_106 = _1539;
                float _1540 = xe_mul(param_105, param_106);
                float _1541 = clamp(_1540, 0.0f, 1.0f);
                r5.w = _1541;
                float4 _1544 = r2;
                float3 param_107 = _1544.yxz;
                float4 _1547 = r5;
                float3 param_108 = _1547.zxy;
                float3 _1549 = xe_mul(param_107, param_108);
                float _1551 = _1549.x;
                r5.x = _1551;
                float _1553 = _1549.y;
                r5.y = _1553;
                float _1555 = _1549.z;
                r5.z = _1555;
                float4 _1557 = r5;
                float3 param_109 = _1557.xzy;
                float4 _1560 = r0;
                float3 param_110 = _1560.zyx;
                float3 _1562 = xe_mul(param_109, param_110);
                precise float3 _1565 = _1562 + r8.xzy;
                r5.x = _1565.x;
                r5.y = _1565.y;
                r5.z = _1565.z;
                uint param_111 = 128u;
                bool _1574 = xe_bool(param_111);
                bool _1575 = !_1574;
                if (_1575)
                {
                    pc = 23;
                    break;
                }
                float4 _1582 = r5;
                float3 param_112 = _1582.xyz;
                float3 param_113 = 0.0f.xxx;
                float3 _1585 = xe_max(param_112, param_113);
                float _1587 = _1585.x;
                r5.x = _1587;
                float _1589 = _1585.y;
                r5.y = _1589;
                float _1591 = _1585.z;
                r5.z = _1591;
                float param_114 = r1.w;
                float param_115 = xe_cb_fc(76).w;
                float _1599 = xe_max(param_114, param_115);
                r0.x = _1599;
                float _1603 = r0.x;
                float param_116 = _1603;
                float param_117 = 1.0f;
                float _1605 = xe_min(param_116, param_117);
                r0.x = _1605;
                float4 _1607 = r5;
                precise float3 _1612 = -xe_cb_fc(76).zyx;
                precise float3 _1613 = _1607.xyz + _1612;
                r5.x = _1613.x;
                r5.y = _1613.y;
                r5.z = _1613.z;
                float4 _1621 = r5;
                float3 param_118 = _1621.zyx;
                float4 _1624 = r0;
                float3 param_119 = _1624.xxx;
                float3 _1626 = xe_mul(param_118, param_119);
                precise float3 _1630 = _1626 + xe_cb_fc(76).xyz;
                r5.x = _1630.x;
                r5.y = _1630.y;
                r5.z = _1630.z;
                float4 _1638 = r5;
                float4 e = _1638;
                float4 _1639 = e;
                xe_color0 = _1639;
                pc = -1;
                break;
            }
            case 23:
            {
                float param_114 = r1.w;
                float param_115 = xe_cb_fc(76).w;
                float _1599 = xe_max(param_114, param_115);
                r0.x = _1599;
                float _1603 = r0.x;
                float param_116 = _1603;
                float param_117 = 1.0f;
                float _1605 = xe_min(param_116, param_117);
                r0.x = _1605;
                float4 _1607 = r5;
                precise float3 _1612 = -xe_cb_fc(76).zyx;
                precise float3 _1613 = _1607.xyz + _1612;
                r5.x = _1613.x;
                r5.y = _1613.y;
                r5.z = _1613.z;
                float4 _1621 = r5;
                float3 param_118 = _1621.zyx;
                float4 _1624 = r0;
                float3 param_119 = _1624.xxx;
                float3 _1626 = xe_mul(param_118, param_119);
                precise float3 _1630 = _1626 + xe_cb_fc(76).xyz;
                r5.x = _1630.x;
                r5.y = _1630.y;
                r5.z = _1630.z;
                float4 _1638 = r5;
                float4 e = _1638;
                float4 _1639 = e;
                xe_color0 = _1639;
                pc = -1;
                break;
            }
        }
        if (pc < 0)
        {
            break;
        }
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
    bool _485 = alpha < reference;
    bool _491;
    if (_485)
    {
        _491 = (function & 1u) != 0u;
    }
    else
    {
        _491 = _485;
    }
    bool _504;
    if (!_491)
    {
        bool _497 = alpha == reference;
        bool _503;
        if (_497)
        {
            _503 = (function & 2u) != 0u;
        }
        else
        {
            _503 = _497;
        }
        _504 = _503;
    }
    else
    {
        _504 = _491;
    }
    bool _518;
    if (!_504)
    {
        bool _510 = alpha > reference;
        bool _517;
        if (_510)
        {
            _517 = (function & 4u) != 0u;
        }
        else
        {
            _517 = _510;
        }
        _518 = _517;
    }
    else
    {
        _518 = _504;
    }
    return _518;
}

float xe_draw_color_exp_bias(int target)
{
    return xe_cb_draw(2)[target];
}

float4 xe_color_output(float4 color, int target)
{
    int param = target;
    precise float4 _526 = color * xe_draw_color_exp_bias(param);
    float4 c = _526;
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
#if XE_SLOT_7_ON
    xe_in_interpolator_7 = stage_input.XE_SLOT_7;
#else
    xe_in_interpolator_7 = 0.0f.xxxx;
#endif
#if XE_SLOT_8_ON
    xe_in_interpolator_8 = stage_input.XE_SLOT_8;
#else
    xe_in_interpolator_8 = 0.0f.xxxx;
#endif
#if XE_SLOT_9_ON
    xe_in_interpolator_9 = stage_input.XE_SLOT_9;
#else
    xe_in_interpolator_9 = 0.0f.xxxx;
#endif
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.xe_out_color_0 = xe_out_color_0;
    return stage_output;
}
