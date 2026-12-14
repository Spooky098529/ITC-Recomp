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
    float4 _676_xe_fc[256] : packoffset(c0);
};
float4 xe_cb_draw(int i) { return _135_xe_draw[i]; }
float4 xe_cb_fc(int i) { return _676_xe_fc[i]; }
uint4 xe_cb_bools(int i) { return _173_xe_bools[i]; }
int4 xe_cb_loops(int i) { return _173_xe_loops[i]; }
#endif

Texture2DArray<float4> xe_texture0 : register(t0);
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
static float4 xe_in_interpolator_7;
static float4 xe_in_interpolator_8;
static float4 xe_in_interpolator_9;
static float4 xe_in_interpolator_10;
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
    int param_20 = 10;
    float4 param_21 = xe_in_interpolator_10;
    float4 r10 = xe_input(param_20, param_21);
    bool p = false;
    float ps = 0.0f;
    int pc = 0;
    uint4 loop_count = uint4(0u, 0u, 0u, 0u);
    int4 loop_aL = int4(0, 0, 0, 0);
    float _1215;
    float _1332;
    while (true)
    {
        switch (pc)
        {
            case 0:
            {
                uint param_22 = 2u;
                float2 param_23 = r5.xy;
                float2 param_24 = 0.00146484375f.xx;
                float param_25 = 0.0f;
                bool param_26 = true;
                float3 _655 = xe_tfetch2d(xe_texture0, xe_sampler0, param_22, param_23, param_24, param_25, param_26).xyz;
                r5.x = _655.x;
                r5.y = _655.y;
                r5.z = _655.z;
                float4 param_27 = r2.yzxy;
                float4 param_28 = r1.zxyx;
                r10 = xe_mul(param_27, param_28);
                precise float3 _681 = (-r0.xyz) + xe_cb_fc(4).xyz;
                r7.x = _681.x;
                r7.y = _681.y;
                r7.z = _681.z;
                float3 param_29 = r7.zxy;
                float3 param_30 = r7.zxy;
                float v = xe_dp3(param_29, param_30);
                float s = float((-abs(r6.x)) > 0.0f);
                ps = s;
                r3.z = v;
                r8.x = s;
                float3 param_31 = r5.xzy;
                float3 param_32 = 2.0f.xxx;
                precise float3 _717 = xe_mul(param_31, param_32) + (-1.0f).xxx;
                r5.y = _717.x;
                r5.z = _717.y;
                r5.w = _717.z;
                precise float _730 = r10.z + (-r10.w);
                float v_1 = _730;
                float s_1 = float((-abs(r6.x)) > 0.0f);
                ps = s_1;
                r9.z = v_1;
                r8.z = s_1;
                float2 param_33 = -r2.zx;
                float2 param_34 = r1.yz;
                precise float2 _753 = xe_mul(param_33, param_34) + r10.xy;
                r9.x = _753.x;
                r9.y = _753.y;
                float3 param_35 = r9.yxz;
                float3 param_36 = r2.www;
                float3 v_2 = xe_mul(param_35, param_36);
                float s_2 = float((-abs(r6.x)) > 0.0f);
                ps = s_2;
                r9.x = v_2.x;
                r9.y = v_2.y;
                r9.z = v_2.z;
                r8.y = s_2;
                float3 param_37 = r9.zyx;
                float3 param_38 = r5.www;
                float3 v_3 = xe_mul(param_37, param_38);
                float s_3 = 0.0f;
                ps = s_3;
                r9.x = v_3.x;
                r9.y = v_3.y;
                r9.z = v_3.z;
                r5.x = s_3;
                float3 param_39 = r5.yyy;
                float3 param_40 = r2.yxz;
                precise float3 _811 = xe_mul(param_39, param_40) + r9.zyx;
                r2.x = _811.x;
                r2.y = _811.y;
                r2.z = _811.z;
                float3 param_41 = r5.zzz;
                float3 param_42 = r1.zxy;
                precise float3 _827 = xe_mul(param_41, param_42) + r2.zyx;
                r5.y = _827.x;
                r5.z = _827.y;
                r5.w = _827.z;
                float3 param_43 = r5.yzw;
                float3 param_44 = r5.yzw;
                float v_4 = xe_dp3(param_43, param_44);
                float s_4 = rsqrt(abs(r3.z));
                ps = s_4;
                r0.w = v_4;
                r2.x = s_4;
                float3 param_45 = r7.zxy;
                float3 param_46 = r2.xxx;
                float3 v_5 = xe_mul(param_45, param_46);
                float s_5 = rsqrt(abs(r0.w));
                ps = s_5;
                r2.x = v_5.x;
                r2.y = v_5.y;
                r2.z = v_5.z;
                r0.w = s_5;
                float3 param_47 = r5.ywz;
                float3 param_48 = r0.www;
                float3 v_6 = xe_mul(param_47, param_48);
                float s_6 = 0.0f;
                ps = s_6;
                r9.x = v_6.x;
                r9.y = v_6.y;
                r9.z = v_6.z;
                r5.z = s_6;
                float3 param_49 = -r2.xyz;
                float3 param_50 = r9.xzy;
                float v_7 = xe_dp3(param_49, param_50);
                float s_7 = 0.0f;
                ps = s_7;
                r0.w = v_7;
                r5.y = s_7;
                precise float _914 = r0.w + r0.w;
                float v_8 = _914;
                float s_8 = 1.0f;
                ps = s_8;
                r0.w = v_8;
                r2.w = s_8;
                float3 param_51 = -r9.xyz;
                float3 param_52 = r0.www;
                precise float3 _932 = xe_mul(param_51, param_52) + (-r2.xzy);
                r7.x = _932.x;
                r7.y = _932.y;
                r7.z = _932.z;
                uint param_53 = 31u;
                loop_count = uint4(xe_loop_count(param_53), loop_count.xyz);
                uint param_54 = 31u;
                loop_aL = int4(xe_loop_start(param_54), loop_aL.xyz);
                if (loop_count.x == 0u)
                {
                    pc = 19;
                    break;
                }
                float4 _964 = r0;
                precise float3 _966 = -_964.xzy;
                int _969 = loop_aL.x + 8;
                precise float3 _973 = _966 + xe_cb_fc(_969).xzy;
                float3 v_9 = _973;
                float _977 = abs(r6.x);
                precise float _978 = -_977;
                bool _979 = _978 > 0.0f;
                float _980 = float(_979);
                float s_9 = _980;
                float _981 = s_9;
                ps = _981;
                float3 _982 = v_9;
                r2.x = _982.x;
                r2.y = _982.y;
                r2.z = _982.z;
                float _989 = s_9;
                r1.x = _989;
                float4 _993 = r2;
                float3 param_55 = _993.yxz;
                float4 _996 = r2;
                float3 param_56 = _996.yxz;
                float _998 = xe_dp3(param_55, param_56);
                float v_10 = _998;
                float _1000 = r2.w;
                bool _1001 = _1000 == 0.0f;
                p = _1001;
                bool _1003 = p;
                float _1004 = _1003 ? 0.0f : 1.0f;
                float s_10 = _1004;
                float _1005 = s_10;
                ps = _1005;
                float _1006 = v_10;
                r10.y = _1006;
                float v_11 = 1.0f;
                float _1011 = r10.y;
                float _1012 = abs(_1011);
                float _1013 = sqrt(_1012);
                float s_11 = _1013;
                float _1014 = s_11;
                ps = _1014;
                float _1015 = v_11;
                r10.z = _1015;
                float _1017 = s_11;
                r10.x = _1017;
                int _1023 = loop_aL.x + 16;
                float3 param_57 = xe_cb_fc(_1023).xyz;
                float4 _1029 = r10;
                float3 param_58 = _1029.yxz;
                float _1031 = xe_dp3(param_57, param_58);
                float v_12 = _1031;
                float _1034 = r10.y;
                float _1035 = abs(_1034);
                float _1036 = rsqrt(_1035);
                float s_12 = _1036;
                float _1037 = s_12;
                ps = _1037;
                float _1038 = v_12;
                r0.w = _1038;
                float _1040 = s_12;
                r1.y = _1040;
                float4 _1044 = r2;
                float3 param_59 = _1044.yzx;
                float4 _1047 = r1;
                float3 param_60 = _1047.yyy;
                float3 _1049 = xe_mul(param_59, param_60);
                float3 v_13 = _1049;
                float _1052 = r0.w;
                precise float _1053 = 1.0f / _1052;
                float s_13 = _1053;
                float _1054 = s_13;
                ps = _1054;
                float3 _1055 = v_13;
                r2.x = _1055.x;
                r2.y = _1055.y;
                r2.z = _1055.z;
                float _1062 = s_13;
                r1.y = _1062;
                bool _1064 = p;
                bool _1065 = !_1064;
                if (_1065)
                {
                    pc = 8;
                    break;
                }
                int _1072 = loop_aL.x + 47;
                float3 param_61 = xe_cb_fc(_1072).xzy;
                float3 param_62 = xe_cb_fc(65).www;
                float3 _1082 = xe_mul(param_61, param_62);
                float _1084 = _1082.x;
                r10.x = _1084;
                float _1086 = _1082.y;
                r10.y = _1086;
                float _1088 = _1082.z;
                r10.z = _1088;
                float3 param_63 = r9.xzy;
                float4 _1093 = r2;
                float3 param_64 = _1093.xzy;
                float _1095 = xe_dp3(param_63, param_64);
                r0.w = _1095;
                float _1099 = r0.w;
                float param_65 = _1099;
                float param_66 = 0.0f;
                float _1101 = xe_max(param_65, param_66);
                r0.w = _1101;
                float4 _1104 = r10;
                float3 param_67 = _1104.zxy;
                float4 _1107 = r0;
                float3 param_68 = _1107.www;
                float3 _1109 = xe_mul(param_67, param_68);
                float _1111 = _1109.x;
                r2.x = _1111;
                float _1113 = _1109.y;
                r2.y = _1113;
                float _1115 = _1109.z;
                r2.z = _1115;
                float4 _1117 = r2;
                float3 param_69 = _1117.yzx;
                float4 _1120 = r1;
                float3 param_70 = _1120.yyy;
                float3 _1122 = xe_mul(param_69, param_70);
                float4 _1123 = r5;
                precise float3 _1125 = _1122 + _1123.xyz;
                r5.x = _1125.x;
                r5.y = _1125.y;
                r5.z = _1125.z;
                pc = 17;
                break;
            }
            case 4:
            {
                float4 _964 = r0;
                precise float3 _966 = -_964.xzy;
                int _969 = loop_aL.x + 8;
                precise float3 _973 = _966 + xe_cb_fc(_969).xzy;
                float3 v_9 = _973;
                float _977 = abs(r6.x);
                precise float _978 = -_977;
                bool _979 = _978 > 0.0f;
                float _980 = float(_979);
                float s_9 = _980;
                float _981 = s_9;
                ps = _981;
                float3 _982 = v_9;
                r2.x = _982.x;
                r2.y = _982.y;
                r2.z = _982.z;
                float _989 = s_9;
                r1.x = _989;
                float4 _993 = r2;
                float3 param_55 = _993.yxz;
                float4 _996 = r2;
                float3 param_56 = _996.yxz;
                float _998 = xe_dp3(param_55, param_56);
                float v_10 = _998;
                float _1000 = r2.w;
                bool _1001 = _1000 == 0.0f;
                p = _1001;
                bool _1003 = p;
                float _1004 = _1003 ? 0.0f : 1.0f;
                float s_10 = _1004;
                float _1005 = s_10;
                ps = _1005;
                float _1006 = v_10;
                r10.y = _1006;
                float v_11 = 1.0f;
                float _1011 = r10.y;
                float _1012 = abs(_1011);
                float _1013 = sqrt(_1012);
                float s_11 = _1013;
                float _1014 = s_11;
                ps = _1014;
                float _1015 = v_11;
                r10.z = _1015;
                float _1017 = s_11;
                r10.x = _1017;
                int _1023 = loop_aL.x + 16;
                float3 param_57 = xe_cb_fc(_1023).xyz;
                float4 _1029 = r10;
                float3 param_58 = _1029.yxz;
                float _1031 = xe_dp3(param_57, param_58);
                float v_12 = _1031;
                float _1034 = r10.y;
                float _1035 = abs(_1034);
                float _1036 = rsqrt(_1035);
                float s_12 = _1036;
                float _1037 = s_12;
                ps = _1037;
                float _1038 = v_12;
                r0.w = _1038;
                float _1040 = s_12;
                r1.y = _1040;
                float4 _1044 = r2;
                float3 param_59 = _1044.yzx;
                float4 _1047 = r1;
                float3 param_60 = _1047.yyy;
                float3 _1049 = xe_mul(param_59, param_60);
                float3 v_13 = _1049;
                float _1052 = r0.w;
                precise float _1053 = 1.0f / _1052;
                float s_13 = _1053;
                float _1054 = s_13;
                ps = _1054;
                float3 _1055 = v_13;
                r2.x = _1055.x;
                r2.y = _1055.y;
                r2.z = _1055.z;
                float _1062 = s_13;
                r1.y = _1062;
                bool _1064 = p;
                bool _1065 = !_1064;
                if (_1065)
                {
                    pc = 8;
                    break;
                }
                int _1072 = loop_aL.x + 47;
                float3 param_61 = xe_cb_fc(_1072).xzy;
                float3 param_62 = xe_cb_fc(65).www;
                float3 _1082 = xe_mul(param_61, param_62);
                float _1084 = _1082.x;
                r10.x = _1084;
                float _1086 = _1082.y;
                r10.y = _1086;
                float _1088 = _1082.z;
                r10.z = _1088;
                float3 param_63 = r9.xzy;
                float4 _1093 = r2;
                float3 param_64 = _1093.xzy;
                float _1095 = xe_dp3(param_63, param_64);
                r0.w = _1095;
                float _1099 = r0.w;
                float param_65 = _1099;
                float param_66 = 0.0f;
                float _1101 = xe_max(param_65, param_66);
                r0.w = _1101;
                float4 _1104 = r10;
                float3 param_67 = _1104.zxy;
                float4 _1107 = r0;
                float3 param_68 = _1107.www;
                float3 _1109 = xe_mul(param_67, param_68);
                float _1111 = _1109.x;
                r2.x = _1111;
                float _1113 = _1109.y;
                r2.y = _1113;
                float _1115 = _1109.z;
                r2.z = _1115;
                float4 _1117 = r2;
                float3 param_69 = _1117.yzx;
                float4 _1120 = r1;
                float3 param_70 = _1120.yyy;
                float3 _1122 = xe_mul(param_69, param_70);
                float4 _1123 = r5;
                precise float3 _1125 = _1122 + _1123.xyz;
                r5.x = _1125.x;
                r5.y = _1125.y;
                r5.z = _1125.z;
                pc = 17;
                break;
            }
            case 8:
            {
                float3 param_71 = r2.xzy;
                float3 param_72 = xe_cb_fc(loop_aL.x + 24).zxy;
                r0.w = xe_dp3(param_71, param_72);
                r3.z = float(r0.w > xe_cb_fc(loop_aL.x + 32).x);
                p = r3.z == 0.0f;
                ps = p ? 0.0f : 1.0f;
                if (p)
                {
                    precise float _1174 = r0.w + (-xe_cb_fc(loop_aL.x + 32).y);
                    r0.w = _1174;
                    float param_73 = r0.w;
                    float param_74 = xe_cb_fc(loop_aL.x + 32).z;
                    r0.w = xe_mul(param_73, param_74);
                }
                if (!p)
                {
                    ps = 1.0f;
                    r0.w = ps;
                }
                float4 pa = 0.0f.xxxx;
                float4 pb = r0.wwww;
                bool _1199 = pa.w == 0.0f;
                bool _1205;
                if (_1199)
                {
                    _1205 = pb.w > 0.0f;
                }
                else
                {
                    _1205 = _1199;
                }
                p = _1205;
                bool _1208 = pa.x == 0.0f;
                bool _1214;
                if (_1208)
                {
                    _1214 = pb.x > 0.0f;
                }
                else
                {
                    _1214 = _1208;
                }
                if (_1214)
                {
                    _1215 = -1.0f;
                }
                else
                {
                    _1215 = pa.x;
                }
                precise float _1222 = _1215 + 1.0f;
                r1.z = _1222;
                if (p)
                {
                    float3 param_75 = xe_cb_fc(loop_aL.x + 47).xyz;
                    float3 param_76 = xe_cb_fc(65).www;
                    float3 _1238 = xe_mul(param_75, param_76);
                    r10.x = _1238.x;
                    r10.y = _1238.y;
                    r10.z = _1238.z;
                    float3 param_77 = r9.xzy;
                    float3 param_78 = r2.xzy;
                    r3.z = xe_dp3(param_77, param_78);
                    float param_79 = r3.z;
                    float param_80 = 0.0f;
                    float v_14 = xe_max(param_79, param_80);
                    float s_14 = r1.y;
                    ps = s_14;
                    r3.z = v_14;
                    float3 param_81 = r10.zxy;
                    float3 param_82 = r3.zzz;
                    float3 v_15 = xe_mul(param_81, param_82);
                    float param_83 = r0.w;
                    float param_84 = ps;
                    float s_15 = xe_mul(param_83, param_84);
                    ps = s_15;
                    r10.x = v_15.x;
                    r10.y = v_15.y;
                    r10.z = v_15.z;
                    r1.y = s_15;
                    float3 param_85 = r10.yxz;
                    float3 param_86 = r1.yyy;
                    precise float3 _1299 = xe_mul(param_85, param_86) + r5.xyz;
                    r5.x = _1299.x;
                    r5.y = _1299.y;
                    r5.z = _1299.z;
                }
                float4 pa_1 = r1.zzzz;
                float4 pb_1 = r2.wwww;
                bool _1314 = pa_1.w == 0.0f;
                bool _1321;
                if (_1314)
                {
                    _1321 = !(pb_1.w == 0.0f);
                }
                else
                {
                    _1321 = _1314;
                }
                p = _1321;
                bool _1324 = pa_1.x == 0.0f;
                bool _1331;
                if (_1324)
                {
                    _1331 = !(pb_1.x == 0.0f);
                }
                else
                {
                    _1331 = _1324;
                }
                if (_1331)
                {
                    _1332 = -1.0f;
                }
                else
                {
                    _1332 = pa_1.x;
                }
                precise float _1339 = _1332 + 1.0f;
                r1.z = _1339;
                if (p)
                {
                    float3 param_87 = r2.xzy;
                    float3 param_88 = r7.xzy;
                    r0.w = xe_dp3(param_87, param_88);
                    float param_89 = r0.w;
                    float param_90 = 9.9999997473787516355514526367188e-06f;
                    r0.w = xe_max(param_89, param_90);
                    ps = log2(abs(r0.w));
                    r0.w = ps;
                    float param_91 = xe_cb_fc(64).x;
                    float param_92 = r0.w;
                    ps = xe_mul(param_91, param_92);
                    r0.w = ps;
                    float3 param_93 = xe_cb_fc(loop_aL.x + 55).xyz;
                    float3 param_94 = xe_cb_fc(66).xyz;
                    float3 v_16 = xe_mul(param_93, param_94);
                    float s_16 = exp2(r0.w);
                    ps = s_16;
                    r2.x = v_16.x;
                    r2.y = v_16.y;
                    r2.z = v_16.z;
                    r0.w = s_16;
                    float3 param_95 = r2.zxy;
                    float3 param_96 = r0.www;
                    float3 _1410 = xe_mul(param_95, param_96);
                    r2.x = _1410.x;
                    r2.y = _1410.y;
                    r2.z = _1410.z;
                }
                if (p)
                {
                    float3 param_97 = r2.yxz;
                    float3 param_98 = r1.yyy;
                    precise float3 _1429 = xe_mul(param_97, param_98) + r8.xyz;
                    r8.x = _1429.x;
                    r8.y = _1429.y;
                    r8.z = _1429.z;
                }
                precise float _1439 = r1.z - 1.0f;
                float pop = _1439;
                p = pop <= 0.0f;
                ps = p ? 0.0f : pop;
                r1.z = ps;
                precise float _1450 = r1.z - 1.0f;
                float pop_1 = _1450;
                p = pop_1 <= 0.0f;
                ps = p ? 0.0f : pop_1;
                r1.z = ps;
                precise float _1460 = 1.0f + r1.x;
                ps = _1460;
                float _1461 = ps;
                r0.w = _1461;
                float _1464 = r0.w;
                bool _1465 = 2.0f > _1464;
                float _1466 = float(_1465);
                r2.w = _1466;
                uint _1470 = loop_count.x;
                uint _1471 = _1470 - 1u;
                uint count = _1471;
                uint _1472 = count;
                bool _1473 = _1472 != 0u;
                if (_1473)
                {
                    uint _1476 = count;
                    loop_count.x = _1476;
                    uint param_99 = 31u;
                    int _1479 = xe_loop_step(param_99);
                    int _1481 = loop_aL.x;
                    int _1482 = _1481 + _1479;
                    loop_aL.x = _1482;
                    pc = 4;
                    break;
                }
                uint4 _1485 = loop_count;
                uint4 _1490 = uint4(_1485.yzw, 0u);
                loop_count = _1490;
                int4 _1491 = loop_aL;
                int4 _1496 = int4(_1491.yzw, 0);
                loop_aL = _1496;
                uint param_100 = 1u;
                float4 _1501 = r4;
                float2 param_101 = _1501.xy;
                float2 param_102 = 0.00146484375f.xx;
                float param_103 = 0.0f;
                bool param_104 = true;
                float4 _1506 = xe_tfetch2d(xe_texture2, xe_sampler1, param_100, param_101, param_102, param_103, param_104);
                r4 = _1506;
                uint param_105 = 0u;
                float4 _1511 = r3;
                float2 param_106 = _1511.xy;
                float2 param_107 = 0.00146484375f.xx;
                float param_108 = 0.0f;
                bool param_109 = true;
                float4 _1516 = xe_tfetch2d(xe_texture4, xe_sampler2, param_105, param_106, param_107, param_108, param_109);
                r3 = _1516;
                precise float3 _1524 = xe_cb_fc(40).zyx + xe_cb_fc(65).zyx;
                r2.x = _1524.x;
                r2.y = _1524.y;
                r2.z = _1524.z;
                float4 _1531 = r4;
                float4 _1533 = r3;
                precise float3 _1535 = -_1533.xyz;
                precise float3 _1536 = _1531.xyz + _1535;
                r0.x = _1536.x;
                r0.y = _1536.y;
                r0.z = _1536.z;
                float4 _1543 = r2;
                precise float3 _1547 = _1543.zxy + r5.xyz;
                r2.y = _1547.x;
                r2.z = _1547.y;
                r2.w = _1547.z;
                float _1557 = r4.w;
                float param_110 = _1557;
                float param_111 = xe_cb_fc(67).y;
                float _1561 = xe_mul(param_110, param_111);
                r2.x = _1561;
                float _1565 = r3.w;
                float param_112 = _1565;
                float param_113 = xe_cb_fc(67).x;
                float _1569 = xe_mul(param_112, param_113);
                float _1571 = r2.x;
                precise float _1572 = _1569 + _1571;
                float _1573 = clamp(_1572, 0.0f, 1.0f);
                r0.w = _1573;
                float4 _1576 = r2;
                float4 param_114 = _1576.xwyz;
                float4 _1579 = r6;
                float4 param_115 = _1579.wyxz;
                float4 _1581 = xe_mul(param_114, param_115);
                r2 = _1581;
                float4 _1583 = r2;
                float3 param_116 = _1583.xxx;
                float4 _1586 = r0;
                float3 param_117 = _1586.yzx;
                float3 _1588 = xe_mul(param_116, param_117);
                float4 _1589 = r3;
                precise float3 _1591 = _1588 + _1589.yzx;
                r6.x = _1591.x;
                r6.y = _1591.y;
                r6.z = _1591.z;
                float4 _1599 = r2;
                float3 param_118 = _1599.wyz;
                float4 _1602 = r6;
                float3 param_119 = _1602.yxz;
                float3 _1604 = xe_mul(param_118, param_119);
                precise float3 _1607 = _1604 + r8.yzx;
                r6.x = _1607.x;
                r6.y = _1607.y;
                r6.z = _1607.z;
                uint param_120 = 128u;
                bool _1616 = xe_bool(param_120);
                bool _1617 = !_1616;
                if (_1617)
                {
                    pc = 23;
                    break;
                }
                float4 _1624 = r6;
                float3 param_121 = _1624.xyz;
                float3 param_122 = 0.0f.xxx;
                float3 _1627 = xe_max(param_121, param_122);
                float _1629 = _1627.x;
                r6.x = _1629;
                float _1631 = _1627.y;
                r6.y = _1631;
                float _1633 = _1627.z;
                r6.z = _1633;
                float param_123 = r1.w;
                float param_124 = xe_cb_fc(76).w;
                float _1641 = xe_max(param_123, param_124);
                r6.w = _1641;
                float _1645 = r6.w;
                float param_125 = _1645;
                float param_126 = 1.0f;
                float _1647 = xe_min(param_125, param_126);
                r6.w = _1647;
                float4 _1649 = r6;
                precise float3 _1654 = -xe_cb_fc(76).zyx;
                precise float3 _1655 = _1649.xyz + _1654;
                r6.x = _1655.x;
                r6.y = _1655.y;
                r6.z = _1655.z;
                float4 _1663 = r6;
                float3 param_127 = _1663.zyx;
                float4 _1666 = r6;
                float3 param_128 = _1666.www;
                float3 _1668 = xe_mul(param_127, param_128);
                precise float3 _1672 = _1668 + xe_cb_fc(76).xyz;
                r0.x = _1672.x;
                r0.y = _1672.y;
                r0.z = _1672.z;
                float4 _1680 = r0;
                float4 e = _1680;
                float4 _1681 = e;
                xe_color0 = _1681;
                pc = -1;
                break;
            }
            case 17:
            {
                precise float _1460 = 1.0f + r1.x;
                ps = _1460;
                float _1461 = ps;
                r0.w = _1461;
                float _1464 = r0.w;
                bool _1465 = 2.0f > _1464;
                float _1466 = float(_1465);
                r2.w = _1466;
                uint _1470 = loop_count.x;
                uint _1471 = _1470 - 1u;
                uint count = _1471;
                uint _1472 = count;
                bool _1473 = _1472 != 0u;
                if (_1473)
                {
                    uint _1476 = count;
                    loop_count.x = _1476;
                    uint param_99 = 31u;
                    int _1479 = xe_loop_step(param_99);
                    int _1481 = loop_aL.x;
                    int _1482 = _1481 + _1479;
                    loop_aL.x = _1482;
                    pc = 4;
                    break;
                }
                uint4 _1485 = loop_count;
                uint4 _1490 = uint4(_1485.yzw, 0u);
                loop_count = _1490;
                int4 _1491 = loop_aL;
                int4 _1496 = int4(_1491.yzw, 0);
                loop_aL = _1496;
                uint param_100 = 1u;
                float4 _1501 = r4;
                float2 param_101 = _1501.xy;
                float2 param_102 = 0.00146484375f.xx;
                float param_103 = 0.0f;
                bool param_104 = true;
                float4 _1506 = xe_tfetch2d(xe_texture2, xe_sampler1, param_100, param_101, param_102, param_103, param_104);
                r4 = _1506;
                uint param_105 = 0u;
                float4 _1511 = r3;
                float2 param_106 = _1511.xy;
                float2 param_107 = 0.00146484375f.xx;
                float param_108 = 0.0f;
                bool param_109 = true;
                float4 _1516 = xe_tfetch2d(xe_texture4, xe_sampler2, param_105, param_106, param_107, param_108, param_109);
                r3 = _1516;
                precise float3 _1524 = xe_cb_fc(40).zyx + xe_cb_fc(65).zyx;
                r2.x = _1524.x;
                r2.y = _1524.y;
                r2.z = _1524.z;
                float4 _1531 = r4;
                float4 _1533 = r3;
                precise float3 _1535 = -_1533.xyz;
                precise float3 _1536 = _1531.xyz + _1535;
                r0.x = _1536.x;
                r0.y = _1536.y;
                r0.z = _1536.z;
                float4 _1543 = r2;
                precise float3 _1547 = _1543.zxy + r5.xyz;
                r2.y = _1547.x;
                r2.z = _1547.y;
                r2.w = _1547.z;
                float _1557 = r4.w;
                float param_110 = _1557;
                float param_111 = xe_cb_fc(67).y;
                float _1561 = xe_mul(param_110, param_111);
                r2.x = _1561;
                float _1565 = r3.w;
                float param_112 = _1565;
                float param_113 = xe_cb_fc(67).x;
                float _1569 = xe_mul(param_112, param_113);
                float _1571 = r2.x;
                precise float _1572 = _1569 + _1571;
                float _1573 = clamp(_1572, 0.0f, 1.0f);
                r0.w = _1573;
                float4 _1576 = r2;
                float4 param_114 = _1576.xwyz;
                float4 _1579 = r6;
                float4 param_115 = _1579.wyxz;
                float4 _1581 = xe_mul(param_114, param_115);
                r2 = _1581;
                float4 _1583 = r2;
                float3 param_116 = _1583.xxx;
                float4 _1586 = r0;
                float3 param_117 = _1586.yzx;
                float3 _1588 = xe_mul(param_116, param_117);
                float4 _1589 = r3;
                precise float3 _1591 = _1588 + _1589.yzx;
                r6.x = _1591.x;
                r6.y = _1591.y;
                r6.z = _1591.z;
                float4 _1599 = r2;
                float3 param_118 = _1599.wyz;
                float4 _1602 = r6;
                float3 param_119 = _1602.yxz;
                float3 _1604 = xe_mul(param_118, param_119);
                precise float3 _1607 = _1604 + r8.yzx;
                r6.x = _1607.x;
                r6.y = _1607.y;
                r6.z = _1607.z;
                uint param_120 = 128u;
                bool _1616 = xe_bool(param_120);
                bool _1617 = !_1616;
                if (_1617)
                {
                    pc = 23;
                    break;
                }
                float4 _1624 = r6;
                float3 param_121 = _1624.xyz;
                float3 param_122 = 0.0f.xxx;
                float3 _1627 = xe_max(param_121, param_122);
                float _1629 = _1627.x;
                r6.x = _1629;
                float _1631 = _1627.y;
                r6.y = _1631;
                float _1633 = _1627.z;
                r6.z = _1633;
                float param_123 = r1.w;
                float param_124 = xe_cb_fc(76).w;
                float _1641 = xe_max(param_123, param_124);
                r6.w = _1641;
                float _1645 = r6.w;
                float param_125 = _1645;
                float param_126 = 1.0f;
                float _1647 = xe_min(param_125, param_126);
                r6.w = _1647;
                float4 _1649 = r6;
                precise float3 _1654 = -xe_cb_fc(76).zyx;
                precise float3 _1655 = _1649.xyz + _1654;
                r6.x = _1655.x;
                r6.y = _1655.y;
                r6.z = _1655.z;
                float4 _1663 = r6;
                float3 param_127 = _1663.zyx;
                float4 _1666 = r6;
                float3 param_128 = _1666.www;
                float3 _1668 = xe_mul(param_127, param_128);
                precise float3 _1672 = _1668 + xe_cb_fc(76).xyz;
                r0.x = _1672.x;
                r0.y = _1672.y;
                r0.z = _1672.z;
                float4 _1680 = r0;
                float4 e = _1680;
                float4 _1681 = e;
                xe_color0 = _1681;
                pc = -1;
                break;
            }
            case 19:
            {
                uint param_100 = 1u;
                float4 _1501 = r4;
                float2 param_101 = _1501.xy;
                float2 param_102 = 0.00146484375f.xx;
                float param_103 = 0.0f;
                bool param_104 = true;
                float4 _1506 = xe_tfetch2d(xe_texture2, xe_sampler1, param_100, param_101, param_102, param_103, param_104);
                r4 = _1506;
                uint param_105 = 0u;
                float4 _1511 = r3;
                float2 param_106 = _1511.xy;
                float2 param_107 = 0.00146484375f.xx;
                float param_108 = 0.0f;
                bool param_109 = true;
                float4 _1516 = xe_tfetch2d(xe_texture4, xe_sampler2, param_105, param_106, param_107, param_108, param_109);
                r3 = _1516;
                precise float3 _1524 = xe_cb_fc(40).zyx + xe_cb_fc(65).zyx;
                r2.x = _1524.x;
                r2.y = _1524.y;
                r2.z = _1524.z;
                float4 _1531 = r4;
                float4 _1533 = r3;
                precise float3 _1535 = -_1533.xyz;
                precise float3 _1536 = _1531.xyz + _1535;
                r0.x = _1536.x;
                r0.y = _1536.y;
                r0.z = _1536.z;
                float4 _1543 = r2;
                precise float3 _1547 = _1543.zxy + r5.xyz;
                r2.y = _1547.x;
                r2.z = _1547.y;
                r2.w = _1547.z;
                float _1557 = r4.w;
                float param_110 = _1557;
                float param_111 = xe_cb_fc(67).y;
                float _1561 = xe_mul(param_110, param_111);
                r2.x = _1561;
                float _1565 = r3.w;
                float param_112 = _1565;
                float param_113 = xe_cb_fc(67).x;
                float _1569 = xe_mul(param_112, param_113);
                float _1571 = r2.x;
                precise float _1572 = _1569 + _1571;
                float _1573 = clamp(_1572, 0.0f, 1.0f);
                r0.w = _1573;
                float4 _1576 = r2;
                float4 param_114 = _1576.xwyz;
                float4 _1579 = r6;
                float4 param_115 = _1579.wyxz;
                float4 _1581 = xe_mul(param_114, param_115);
                r2 = _1581;
                float4 _1583 = r2;
                float3 param_116 = _1583.xxx;
                float4 _1586 = r0;
                float3 param_117 = _1586.yzx;
                float3 _1588 = xe_mul(param_116, param_117);
                float4 _1589 = r3;
                precise float3 _1591 = _1588 + _1589.yzx;
                r6.x = _1591.x;
                r6.y = _1591.y;
                r6.z = _1591.z;
                float4 _1599 = r2;
                float3 param_118 = _1599.wyz;
                float4 _1602 = r6;
                float3 param_119 = _1602.yxz;
                float3 _1604 = xe_mul(param_118, param_119);
                precise float3 _1607 = _1604 + r8.yzx;
                r6.x = _1607.x;
                r6.y = _1607.y;
                r6.z = _1607.z;
                uint param_120 = 128u;
                bool _1616 = xe_bool(param_120);
                bool _1617 = !_1616;
                if (_1617)
                {
                    pc = 23;
                    break;
                }
                float4 _1624 = r6;
                float3 param_121 = _1624.xyz;
                float3 param_122 = 0.0f.xxx;
                float3 _1627 = xe_max(param_121, param_122);
                float _1629 = _1627.x;
                r6.x = _1629;
                float _1631 = _1627.y;
                r6.y = _1631;
                float _1633 = _1627.z;
                r6.z = _1633;
                float param_123 = r1.w;
                float param_124 = xe_cb_fc(76).w;
                float _1641 = xe_max(param_123, param_124);
                r6.w = _1641;
                float _1645 = r6.w;
                float param_125 = _1645;
                float param_126 = 1.0f;
                float _1647 = xe_min(param_125, param_126);
                r6.w = _1647;
                float4 _1649 = r6;
                precise float3 _1654 = -xe_cb_fc(76).zyx;
                precise float3 _1655 = _1649.xyz + _1654;
                r6.x = _1655.x;
                r6.y = _1655.y;
                r6.z = _1655.z;
                float4 _1663 = r6;
                float3 param_127 = _1663.zyx;
                float4 _1666 = r6;
                float3 param_128 = _1666.www;
                float3 _1668 = xe_mul(param_127, param_128);
                precise float3 _1672 = _1668 + xe_cb_fc(76).xyz;
                r0.x = _1672.x;
                r0.y = _1672.y;
                r0.z = _1672.z;
                float4 _1680 = r0;
                float4 e = _1680;
                float4 _1681 = e;
                xe_color0 = _1681;
                pc = -1;
                break;
            }
            case 23:
            {
                float param_123 = r1.w;
                float param_124 = xe_cb_fc(76).w;
                float _1641 = xe_max(param_123, param_124);
                r6.w = _1641;
                float _1645 = r6.w;
                float param_125 = _1645;
                float param_126 = 1.0f;
                float _1647 = xe_min(param_125, param_126);
                r6.w = _1647;
                float4 _1649 = r6;
                precise float3 _1654 = -xe_cb_fc(76).zyx;
                precise float3 _1655 = _1649.xyz + _1654;
                r6.x = _1655.x;
                r6.y = _1655.y;
                r6.z = _1655.z;
                float4 _1663 = r6;
                float3 param_127 = _1663.zyx;
                float4 _1666 = r6;
                float3 param_128 = _1666.www;
                float3 _1668 = xe_mul(param_127, param_128);
                precise float3 _1672 = _1668 + xe_cb_fc(76).xyz;
                r0.x = _1672.x;
                r0.y = _1672.y;
                r0.z = _1672.z;
                float4 _1680 = r0;
                float4 e = _1680;
                float4 _1681 = e;
                xe_color0 = _1681;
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
#if XE_SLOT_10_ON
    xe_in_interpolator_10 = stage_input.XE_SLOT_10;
#else
    xe_in_interpolator_10 = 0.0f.xxxx;
#endif
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.xe_out_color_0 = xe_out_color_0;
    return stage_output;
}
