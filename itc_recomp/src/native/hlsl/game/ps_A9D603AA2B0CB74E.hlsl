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
    float4 _130_xe_draw[11] : packoffset(c0);
};

cbuffer XeBoolLoopConstants : register(b3)
{
    uint4 _168_xe_bools[2] : packoffset(c0);
    int4 _168_xe_loops[32] : packoffset(c2);
};

cbuffer XeFloatConstants : register(b2)
{
    float4 _631_xe_fc[256] : packoffset(c0);
};
float4 xe_cb_draw(int i) { return _130_xe_draw[i]; }
float4 xe_cb_fc(int i) { return _631_xe_fc[i]; }
uint4 xe_cb_bools(int i) { return _168_xe_bools[i]; }
int4 xe_cb_loops(int i) { return _168_xe_loops[i]; }
#endif

Texture2DArray<float4> xe_texture0 : register(t0);
SamplerState xe_sampler0 : register(s1);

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
    bool _406 = (xe_draw_flags() & 1u) != 0u;
    bool _413;
    if (_406)
    {
        _413 = !gl_FrontFacing;
    }
    else
    {
        _413 = _406;
    }
    if (_413)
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
    precise float _208 = a * b;
    float product = _208;
    return ((a == 0.0f) || (b == 0.0f)) ? 0.0f : product;
}

float xe_dp3(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    precise float _269 = xe_mul(param, param_1) + xe_mul(param_2, param_3);
    float sum = _269;
    float param_4 = a.z;
    float param_5 = b.z;
    precise float _278 = sum + xe_mul(param_4, param_5);
    sum = _278;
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
    uint _344_dummy_parameter;
    precise float2 _348 = offset / float2(int3(spvTextureSize(view, uint(0), _344_dummy_parameter)).xy);
    precise float2 _349 = uv + _348;
    float2 c = _349;
    if (computed_lod)
    {
        float gradient_scale = exp2(bias);
        precise float2 _360 = ddx_coarse(c) * gradient_scale;
        float2 dx = _360;
        precise float2 _365 = ddy_coarse(c) * gradient_scale;
        float2 dy = _365;
        float4 param = view.SampleGrad(s, float3(c, 0.0f), dx, dy);
        uint param_1 = stage;
        float4 _379 = xe_texture_result(param, param_1);
        return _379;
    }
    float4 param_2 = view.SampleLevel(s, float3(c, 0.0f), bias);
    uint param_3 = stage;
    float4 _393 = xe_texture_result(param_2, param_3);
    return _393;
}

bool xe_bool(uint n)
{
    return (xe_cb_bools(n >> 7u)[(n >> 5u) & 3u] & (1u << (n & 31u))) != 0u;
}

float3 xe_max(float3 a, float3 b)
{
    bool3 _295 = bool3(a.x >= b.x, a.y >= b.y, a.z >= b.z);
    return float3(_295.x ? a.x : b.x, _295.y ? a.y : b.y, _295.z ? a.z : b.z);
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
    float _1037;
    float _1155;
    while (true)
    {
        switch (pc)
        {
            case 0:
            {
                precise float3 _613 = -abs(r3.xxx);
                float3 _617 = float3(bool3(_613.x > 0.0f.xxx.x, _613.y > 0.0f.xxx.y, _613.z > 0.0f.xxx.z));
                r8.x = _617.x;
                r8.y = _617.y;
                r8.z = _617.z;
                precise float3 _636 = (-r0.xyz) + xe_cb_fc(4).xyz;
                r4.x = _636.x;
                r4.y = _636.y;
                r4.z = _636.z;
                float3 param_20 = r1.zxy;
                float3 param_21 = r1.zxy;
                float v = xe_dp3(param_20, param_21);
                float s = 0.0f;
                ps = s;
                r2.z = v;
                r6.x = s;
                float3 param_22 = r4.zxy;
                float3 param_23 = r4.zxy;
                float v_1 = xe_dp3(param_22, param_23);
                float s_1 = rsqrt(abs(r2.z));
                ps = s_1;
                r0.w = v_1;
                r2.z = s_1;
                float3 param_24 = r2.zzz;
                float3 param_25 = r1.zyx;
                float3 v_2 = xe_mul(param_24, param_25);
                float s_2 = rsqrt(abs(r0.w));
                ps = s_2;
                r7.x = v_2.x;
                r7.y = v_2.y;
                r7.z = v_2.z;
                r0.w = s_2;
                float3 param_26 = r4.zxy;
                float3 param_27 = r0.www;
                float3 v_3 = xe_mul(param_26, param_27);
                float s_3 = 0.0f;
                ps = s_3;
                r4.x = v_3.x;
                r4.y = v_3.y;
                r4.z = v_3.z;
                r6.z = s_3;
                float3 param_28 = -r4.xyz;
                float3 param_29 = r7.xzy;
                float v_4 = xe_dp3(param_28, param_29);
                float s_4 = 0.0f;
                ps = s_4;
                r0.w = v_4;
                r6.y = s_4;
                precise float _737 = r0.w + r0.w;
                float v_5 = _737;
                float s_5 = 1.0f;
                ps = s_5;
                r0.w = v_5;
                r2.z = s_5;
                float3 param_30 = -r7.xyz;
                float3 param_31 = r0.www;
                precise float3 _755 = xe_mul(param_30, param_31) + (-r4.xzy);
                r5.x = _755.x;
                r5.y = _755.y;
                r5.z = _755.z;
                uint param_32 = 31u;
                loop_count = uint4(xe_loop_count(param_32), loop_count.xyz);
                uint param_33 = 31u;
                loop_aL = int4(xe_loop_start(param_33), loop_aL.xyz);
                if (loop_count.x == 0u)
                {
                    pc = 18;
                    break;
                }
                float4 _787 = r0;
                precise float3 _789 = -_787.xzy;
                int _792 = loop_aL.x + 8;
                precise float3 _796 = _789 + xe_cb_fc(_792).xzy;
                float3 v_6 = _796;
                float _800 = abs(r3.x);
                precise float _801 = -_800;
                bool _802 = _801 > 0.0f;
                float _803 = float(_802);
                float s_6 = _803;
                float _804 = s_6;
                ps = _804;
                float3 _805 = v_6;
                r4.x = _805.x;
                r4.y = _805.y;
                r4.z = _805.z;
                float _812 = s_6;
                r1.x = _812;
                float4 _816 = r4;
                float3 param_34 = _816.yxz;
                float4 _819 = r4;
                float3 param_35 = _819.yxz;
                float _821 = xe_dp3(param_34, param_35);
                float v_7 = _821;
                bool _824 = r2.z == 0.0f;
                p = _824;
                bool _826 = p;
                float _827 = _826 ? 0.0f : 1.0f;
                float s_7 = _827;
                float _828 = s_7;
                ps = _828;
                float _829 = v_7;
                r9.y = _829;
                float v_8 = 1.0f;
                float _834 = r9.y;
                float _835 = abs(_834);
                float _836 = sqrt(_835);
                float s_8 = _836;
                float _837 = s_8;
                ps = _837;
                float _838 = v_8;
                r9.z = _838;
                float _840 = s_8;
                r9.x = _840;
                int _846 = loop_aL.x + 16;
                float3 param_36 = xe_cb_fc(_846).xyz;
                float4 _852 = r9;
                float3 param_37 = _852.yxz;
                float _854 = xe_dp3(param_36, param_37);
                float v_9 = _854;
                float _857 = r9.y;
                float _858 = abs(_857);
                float _859 = rsqrt(_858);
                float s_9 = _859;
                float _860 = s_9;
                ps = _860;
                float _861 = v_9;
                r0.w = _861;
                float _863 = s_9;
                r1.y = _863;
                float4 _867 = r4;
                float3 param_38 = _867.yzx;
                float4 _870 = r1;
                float3 param_39 = _870.yyy;
                float3 _872 = xe_mul(param_38, param_39);
                float3 v_10 = _872;
                float _875 = r0.w;
                precise float _876 = 1.0f / _875;
                float s_10 = _876;
                float _877 = s_10;
                ps = _877;
                float3 _878 = v_10;
                r4.x = _878.x;
                r4.y = _878.y;
                r4.z = _878.z;
                float _885 = s_10;
                r1.y = _885;
                bool _887 = p;
                bool _888 = !_887;
                if (_888)
                {
                    pc = 7;
                    break;
                }
                int _895 = loop_aL.x + 47;
                float3 param_40 = xe_cb_fc(_895).xzy;
                float3 param_41 = xe_cb_fc(65).www;
                float3 _905 = xe_mul(param_40, param_41);
                float _907 = _905.x;
                r9.x = _907;
                float _909 = _905.y;
                r9.y = _909;
                float _911 = _905.z;
                r9.z = _911;
                float3 param_42 = r7.xzy;
                float4 _916 = r4;
                float3 param_43 = _916.xzy;
                float _918 = xe_dp3(param_42, param_43);
                r0.w = _918;
                float _922 = r0.w;
                float param_44 = _922;
                float param_45 = 0.0f;
                float _924 = xe_max(param_44, param_45);
                r0.w = _924;
                float4 _927 = r9;
                float3 param_46 = _927.zxy;
                float4 _930 = r0;
                float3 param_47 = _930.www;
                float3 _932 = xe_mul(param_46, param_47);
                float _934 = _932.x;
                r4.x = _934;
                float _936 = _932.y;
                r4.y = _936;
                float _938 = _932.z;
                r4.z = _938;
                float4 _940 = r4;
                float3 param_48 = _940.yzx;
                float4 _943 = r1;
                float3 param_49 = _943.yyy;
                float3 _945 = xe_mul(param_48, param_49);
                float4 _946 = r6;
                precise float3 _948 = _945 + _946.xyz;
                r6.x = _948.x;
                r6.y = _948.y;
                r6.z = _948.z;
                pc = 16;
                break;
            }
            case 3:
            {
                float4 _787 = r0;
                precise float3 _789 = -_787.xzy;
                int _792 = loop_aL.x + 8;
                precise float3 _796 = _789 + xe_cb_fc(_792).xzy;
                float3 v_6 = _796;
                float _800 = abs(r3.x);
                precise float _801 = -_800;
                bool _802 = _801 > 0.0f;
                float _803 = float(_802);
                float s_6 = _803;
                float _804 = s_6;
                ps = _804;
                float3 _805 = v_6;
                r4.x = _805.x;
                r4.y = _805.y;
                r4.z = _805.z;
                float _812 = s_6;
                r1.x = _812;
                float4 _816 = r4;
                float3 param_34 = _816.yxz;
                float4 _819 = r4;
                float3 param_35 = _819.yxz;
                float _821 = xe_dp3(param_34, param_35);
                float v_7 = _821;
                bool _824 = r2.z == 0.0f;
                p = _824;
                bool _826 = p;
                float _827 = _826 ? 0.0f : 1.0f;
                float s_7 = _827;
                float _828 = s_7;
                ps = _828;
                float _829 = v_7;
                r9.y = _829;
                float v_8 = 1.0f;
                float _834 = r9.y;
                float _835 = abs(_834);
                float _836 = sqrt(_835);
                float s_8 = _836;
                float _837 = s_8;
                ps = _837;
                float _838 = v_8;
                r9.z = _838;
                float _840 = s_8;
                r9.x = _840;
                int _846 = loop_aL.x + 16;
                float3 param_36 = xe_cb_fc(_846).xyz;
                float4 _852 = r9;
                float3 param_37 = _852.yxz;
                float _854 = xe_dp3(param_36, param_37);
                float v_9 = _854;
                float _857 = r9.y;
                float _858 = abs(_857);
                float _859 = rsqrt(_858);
                float s_9 = _859;
                float _860 = s_9;
                ps = _860;
                float _861 = v_9;
                r0.w = _861;
                float _863 = s_9;
                r1.y = _863;
                float4 _867 = r4;
                float3 param_38 = _867.yzx;
                float4 _870 = r1;
                float3 param_39 = _870.yyy;
                float3 _872 = xe_mul(param_38, param_39);
                float3 v_10 = _872;
                float _875 = r0.w;
                precise float _876 = 1.0f / _875;
                float s_10 = _876;
                float _877 = s_10;
                ps = _877;
                float3 _878 = v_10;
                r4.x = _878.x;
                r4.y = _878.y;
                r4.z = _878.z;
                float _885 = s_10;
                r1.y = _885;
                bool _887 = p;
                bool _888 = !_887;
                if (_888)
                {
                    pc = 7;
                    break;
                }
                int _895 = loop_aL.x + 47;
                float3 param_40 = xe_cb_fc(_895).xzy;
                float3 param_41 = xe_cb_fc(65).www;
                float3 _905 = xe_mul(param_40, param_41);
                float _907 = _905.x;
                r9.x = _907;
                float _909 = _905.y;
                r9.y = _909;
                float _911 = _905.z;
                r9.z = _911;
                float3 param_42 = r7.xzy;
                float4 _916 = r4;
                float3 param_43 = _916.xzy;
                float _918 = xe_dp3(param_42, param_43);
                r0.w = _918;
                float _922 = r0.w;
                float param_44 = _922;
                float param_45 = 0.0f;
                float _924 = xe_max(param_44, param_45);
                r0.w = _924;
                float4 _927 = r9;
                float3 param_46 = _927.zxy;
                float4 _930 = r0;
                float3 param_47 = _930.www;
                float3 _932 = xe_mul(param_46, param_47);
                float _934 = _932.x;
                r4.x = _934;
                float _936 = _932.y;
                r4.y = _936;
                float _938 = _932.z;
                r4.z = _938;
                float4 _940 = r4;
                float3 param_48 = _940.yzx;
                float4 _943 = r1;
                float3 param_49 = _943.yyy;
                float3 _945 = xe_mul(param_48, param_49);
                float4 _946 = r6;
                precise float3 _948 = _945 + _946.xyz;
                r6.x = _948.x;
                r6.y = _948.y;
                r6.z = _948.z;
                pc = 16;
                break;
            }
            case 7:
            {
                float3 param_50 = r4.xzy;
                float3 param_51 = xe_cb_fc(loop_aL.x + 24).zxy;
                r0.w = xe_dp3(param_50, param_51);
                r2.w = float(r0.w > xe_cb_fc(loop_aL.x + 32).x);
                p = r2.w == 0.0f;
                ps = p ? 0.0f : 1.0f;
                if (p)
                {
                    precise float _996 = r0.w + (-xe_cb_fc(loop_aL.x + 32).y);
                    r0.w = _996;
                    float param_52 = r0.w;
                    float param_53 = xe_cb_fc(loop_aL.x + 32).z;
                    r0.w = xe_mul(param_52, param_53);
                }
                if (!p)
                {
                    ps = 1.0f;
                    r0.w = ps;
                }
                float4 pa = 0.0f.xxxx;
                float4 pb = r0.wwww;
                bool _1021 = pa.w == 0.0f;
                bool _1027;
                if (_1021)
                {
                    _1027 = pb.w > 0.0f;
                }
                else
                {
                    _1027 = _1021;
                }
                p = _1027;
                bool _1030 = pa.x == 0.0f;
                bool _1036;
                if (_1030)
                {
                    _1036 = pb.x > 0.0f;
                }
                else
                {
                    _1036 = _1030;
                }
                if (_1036)
                {
                    _1037 = -1.0f;
                }
                else
                {
                    _1037 = pa.x;
                }
                precise float _1045 = _1037 + 1.0f;
                r1.z = _1045;
                if (p)
                {
                    float3 param_54 = xe_cb_fc(loop_aL.x + 47).xyz;
                    float3 param_55 = xe_cb_fc(65).www;
                    float3 _1061 = xe_mul(param_54, param_55);
                    r9.x = _1061.x;
                    r9.y = _1061.y;
                    r9.z = _1061.z;
                    float3 param_56 = r7.xzy;
                    float3 param_57 = r4.xzy;
                    r2.w = xe_dp3(param_56, param_57);
                    float param_58 = r2.w;
                    float param_59 = 0.0f;
                    float v_11 = xe_max(param_58, param_59);
                    float s_11 = r1.y;
                    ps = s_11;
                    r2.w = v_11;
                    float3 param_60 = r9.zxy;
                    float3 param_61 = r2.www;
                    float3 v_12 = xe_mul(param_60, param_61);
                    float param_62 = r0.w;
                    float param_63 = ps;
                    float s_12 = xe_mul(param_62, param_63);
                    ps = s_12;
                    r9.x = v_12.x;
                    r9.y = v_12.y;
                    r9.z = v_12.z;
                    r1.y = s_12;
                    float3 param_64 = r9.yxz;
                    float3 param_65 = r1.yyy;
                    precise float3 _1122 = xe_mul(param_64, param_65) + r6.xyz;
                    r6.x = _1122.x;
                    r6.y = _1122.y;
                    r6.z = _1122.z;
                }
                float4 pa_1 = r1.zzzz;
                float4 pb_1 = r2.zzzz;
                bool _1137 = pa_1.w == 0.0f;
                bool _1144;
                if (_1137)
                {
                    _1144 = !(pb_1.w == 0.0f);
                }
                else
                {
                    _1144 = _1137;
                }
                p = _1144;
                bool _1147 = pa_1.x == 0.0f;
                bool _1154;
                if (_1147)
                {
                    _1154 = !(pb_1.x == 0.0f);
                }
                else
                {
                    _1154 = _1147;
                }
                if (_1154)
                {
                    _1155 = -1.0f;
                }
                else
                {
                    _1155 = pa_1.x;
                }
                precise float _1162 = _1155 + 1.0f;
                r1.z = _1162;
                if (p)
                {
                    float3 param_66 = r4.xzy;
                    float3 param_67 = r5.xzy;
                    r0.w = xe_dp3(param_66, param_67);
                    float param_68 = r0.w;
                    float param_69 = 9.9999997473787516355514526367188e-06f;
                    r0.w = xe_max(param_68, param_69);
                    ps = log2(abs(r0.w));
                    r0.w = ps;
                    float param_70 = xe_cb_fc(64).x;
                    float param_71 = r0.w;
                    ps = xe_mul(param_70, param_71);
                    r0.w = ps;
                    float3 param_72 = xe_cb_fc(loop_aL.x + 55).xyz;
                    float3 param_73 = xe_cb_fc(66).xyz;
                    float3 v_13 = xe_mul(param_72, param_73);
                    float s_13 = exp2(r0.w);
                    ps = s_13;
                    r4.x = v_13.x;
                    r4.y = v_13.y;
                    r4.z = v_13.z;
                    r0.w = s_13;
                    float3 param_74 = r4.zxy;
                    float3 param_75 = r0.www;
                    float3 _1233 = xe_mul(param_74, param_75);
                    r4.x = _1233.x;
                    r4.y = _1233.y;
                    r4.z = _1233.z;
                }
                if (p)
                {
                    float3 param_76 = r4.xyz;
                    float3 param_77 = r1.yyy;
                    precise float3 _1252 = xe_mul(param_76, param_77) + r8.xyz;
                    r8.x = _1252.x;
                    r8.y = _1252.y;
                    r8.z = _1252.z;
                }
                precise float _1262 = r1.z - 1.0f;
                float pop = _1262;
                p = pop <= 0.0f;
                ps = p ? 0.0f : pop;
                r1.z = ps;
                precise float _1273 = r1.z - 1.0f;
                float pop_1 = _1273;
                p = pop_1 <= 0.0f;
                ps = p ? 0.0f : pop_1;
                r1.z = ps;
                precise float _1283 = 1.0f + r1.x;
                ps = _1283;
                float _1284 = ps;
                r0.w = _1284;
                float _1288 = r0.w;
                bool _1289 = 2.0f > _1288;
                float _1290 = float(_1289);
                r2.z = _1290;
                uint _1294 = loop_count.x;
                uint _1295 = _1294 - 1u;
                uint count = _1295;
                uint _1296 = count;
                bool _1297 = _1296 != 0u;
                if (_1297)
                {
                    uint _1300 = count;
                    loop_count.x = _1300;
                    uint param_78 = 31u;
                    int _1303 = xe_loop_step(param_78);
                    int _1305 = loop_aL.x;
                    int _1306 = _1305 + _1303;
                    loop_aL.x = _1306;
                    pc = 3;
                    break;
                }
                uint4 _1309 = loop_count;
                uint4 _1314 = uint4(_1309.yzw, 0u);
                loop_count = _1314;
                int4 _1315 = loop_aL;
                int4 _1320 = int4(_1315.yzw, 0);
                loop_aL = _1320;
                uint param_79 = 0u;
                float4 _1327 = r2;
                float2 param_80 = _1327.xy;
                float2 param_81 = 0.00146484375f.xx;
                float param_82 = 0.0f;
                bool param_83 = true;
                float4 _1332 = xe_tfetch2d(xe_texture0, xe_sampler0, param_79, param_80, param_81, param_82, param_83);
                r0 = _1332;
                precise float3 _1340 = xe_cb_fc(40).zyx + xe_cb_fc(65).zyx;
                r2.x = _1340.x;
                r2.y = _1340.y;
                r2.z = _1340.z;
                float4 _1347 = r2;
                precise float3 _1351 = _1347.zxy + r6.xyz;
                r2.x = _1351.x;
                r2.y = _1351.y;
                r2.z = _1351.z;
                float _1361 = r0.w;
                float param_84 = _1361;
                float param_85 = xe_cb_fc(67).x;
                float _1365 = xe_mul(param_84, param_85);
                r2.w = _1365;
                float _1369 = r2.w;
                float param_86 = _1369;
                float _1372 = r3.w;
                float param_87 = _1372;
                float _1373 = xe_mul(param_86, param_87);
                float _1374 = clamp(_1373, 0.0f, 1.0f);
                r3.w = _1374;
                float4 _1377 = r2;
                float3 param_88 = _1377.yxz;
                float4 _1380 = r3;
                float3 param_89 = _1380.zxy;
                float3 _1382 = xe_mul(param_88, param_89);
                float _1384 = _1382.x;
                r3.x = _1384;
                float _1386 = _1382.y;
                r3.y = _1386;
                float _1388 = _1382.z;
                r3.z = _1388;
                float4 _1390 = r3;
                float3 param_90 = _1390.xzy;
                float4 _1393 = r0;
                float3 param_91 = _1393.zyx;
                float3 _1395 = xe_mul(param_90, param_91);
                precise float3 _1398 = _1395 + r8.xzy;
                r3.x = _1398.x;
                r3.y = _1398.y;
                r3.z = _1398.z;
                uint param_92 = 128u;
                bool _1407 = xe_bool(param_92);
                bool _1408 = !_1407;
                if (_1408)
                {
                    pc = 22;
                    break;
                }
                float4 _1414 = r3;
                float3 param_93 = _1414.xyz;
                float3 param_94 = 0.0f.xxx;
                float3 _1417 = xe_max(param_93, param_94);
                float _1419 = _1417.x;
                r3.x = _1419;
                float _1421 = _1417.y;
                r3.y = _1421;
                float _1423 = _1417.z;
                r3.z = _1423;
                float param_95 = r1.w;
                float param_96 = xe_cb_fc(76).w;
                float _1431 = xe_max(param_95, param_96);
                r0.x = _1431;
                float _1435 = r0.x;
                float param_97 = _1435;
                float param_98 = 1.0f;
                float _1437 = xe_min(param_97, param_98);
                r0.x = _1437;
                float4 _1439 = r3;
                precise float3 _1444 = -xe_cb_fc(76).zyx;
                precise float3 _1445 = _1439.xyz + _1444;
                r3.x = _1445.x;
                r3.y = _1445.y;
                r3.z = _1445.z;
                float4 _1453 = r3;
                float3 param_99 = _1453.zyx;
                float4 _1456 = r0;
                float3 param_100 = _1456.xxx;
                float3 _1458 = xe_mul(param_99, param_100);
                precise float3 _1462 = _1458 + xe_cb_fc(76).xyz;
                r3.x = _1462.x;
                r3.y = _1462.y;
                r3.z = _1462.z;
                float4 _1470 = r3;
                float4 e = _1470;
                float4 _1471 = e;
                xe_color0 = _1471;
                pc = -1;
                break;
            }
            case 16:
            {
                precise float _1283 = 1.0f + r1.x;
                ps = _1283;
                float _1284 = ps;
                r0.w = _1284;
                float _1288 = r0.w;
                bool _1289 = 2.0f > _1288;
                float _1290 = float(_1289);
                r2.z = _1290;
                uint _1294 = loop_count.x;
                uint _1295 = _1294 - 1u;
                uint count = _1295;
                uint _1296 = count;
                bool _1297 = _1296 != 0u;
                if (_1297)
                {
                    uint _1300 = count;
                    loop_count.x = _1300;
                    uint param_78 = 31u;
                    int _1303 = xe_loop_step(param_78);
                    int _1305 = loop_aL.x;
                    int _1306 = _1305 + _1303;
                    loop_aL.x = _1306;
                    pc = 3;
                    break;
                }
                uint4 _1309 = loop_count;
                uint4 _1314 = uint4(_1309.yzw, 0u);
                loop_count = _1314;
                int4 _1315 = loop_aL;
                int4 _1320 = int4(_1315.yzw, 0);
                loop_aL = _1320;
                uint param_79 = 0u;
                float4 _1327 = r2;
                float2 param_80 = _1327.xy;
                float2 param_81 = 0.00146484375f.xx;
                float param_82 = 0.0f;
                bool param_83 = true;
                float4 _1332 = xe_tfetch2d(xe_texture0, xe_sampler0, param_79, param_80, param_81, param_82, param_83);
                r0 = _1332;
                precise float3 _1340 = xe_cb_fc(40).zyx + xe_cb_fc(65).zyx;
                r2.x = _1340.x;
                r2.y = _1340.y;
                r2.z = _1340.z;
                float4 _1347 = r2;
                precise float3 _1351 = _1347.zxy + r6.xyz;
                r2.x = _1351.x;
                r2.y = _1351.y;
                r2.z = _1351.z;
                float _1361 = r0.w;
                float param_84 = _1361;
                float param_85 = xe_cb_fc(67).x;
                float _1365 = xe_mul(param_84, param_85);
                r2.w = _1365;
                float _1369 = r2.w;
                float param_86 = _1369;
                float _1372 = r3.w;
                float param_87 = _1372;
                float _1373 = xe_mul(param_86, param_87);
                float _1374 = clamp(_1373, 0.0f, 1.0f);
                r3.w = _1374;
                float4 _1377 = r2;
                float3 param_88 = _1377.yxz;
                float4 _1380 = r3;
                float3 param_89 = _1380.zxy;
                float3 _1382 = xe_mul(param_88, param_89);
                float _1384 = _1382.x;
                r3.x = _1384;
                float _1386 = _1382.y;
                r3.y = _1386;
                float _1388 = _1382.z;
                r3.z = _1388;
                float4 _1390 = r3;
                float3 param_90 = _1390.xzy;
                float4 _1393 = r0;
                float3 param_91 = _1393.zyx;
                float3 _1395 = xe_mul(param_90, param_91);
                precise float3 _1398 = _1395 + r8.xzy;
                r3.x = _1398.x;
                r3.y = _1398.y;
                r3.z = _1398.z;
                uint param_92 = 128u;
                bool _1407 = xe_bool(param_92);
                bool _1408 = !_1407;
                if (_1408)
                {
                    pc = 22;
                    break;
                }
                float4 _1414 = r3;
                float3 param_93 = _1414.xyz;
                float3 param_94 = 0.0f.xxx;
                float3 _1417 = xe_max(param_93, param_94);
                float _1419 = _1417.x;
                r3.x = _1419;
                float _1421 = _1417.y;
                r3.y = _1421;
                float _1423 = _1417.z;
                r3.z = _1423;
                float param_95 = r1.w;
                float param_96 = xe_cb_fc(76).w;
                float _1431 = xe_max(param_95, param_96);
                r0.x = _1431;
                float _1435 = r0.x;
                float param_97 = _1435;
                float param_98 = 1.0f;
                float _1437 = xe_min(param_97, param_98);
                r0.x = _1437;
                float4 _1439 = r3;
                precise float3 _1444 = -xe_cb_fc(76).zyx;
                precise float3 _1445 = _1439.xyz + _1444;
                r3.x = _1445.x;
                r3.y = _1445.y;
                r3.z = _1445.z;
                float4 _1453 = r3;
                float3 param_99 = _1453.zyx;
                float4 _1456 = r0;
                float3 param_100 = _1456.xxx;
                float3 _1458 = xe_mul(param_99, param_100);
                precise float3 _1462 = _1458 + xe_cb_fc(76).xyz;
                r3.x = _1462.x;
                r3.y = _1462.y;
                r3.z = _1462.z;
                float4 _1470 = r3;
                float4 e = _1470;
                float4 _1471 = e;
                xe_color0 = _1471;
                pc = -1;
                break;
            }
            case 18:
            {
                uint param_79 = 0u;
                float4 _1327 = r2;
                float2 param_80 = _1327.xy;
                float2 param_81 = 0.00146484375f.xx;
                float param_82 = 0.0f;
                bool param_83 = true;
                float4 _1332 = xe_tfetch2d(xe_texture0, xe_sampler0, param_79, param_80, param_81, param_82, param_83);
                r0 = _1332;
                precise float3 _1340 = xe_cb_fc(40).zyx + xe_cb_fc(65).zyx;
                r2.x = _1340.x;
                r2.y = _1340.y;
                r2.z = _1340.z;
                float4 _1347 = r2;
                precise float3 _1351 = _1347.zxy + r6.xyz;
                r2.x = _1351.x;
                r2.y = _1351.y;
                r2.z = _1351.z;
                float _1361 = r0.w;
                float param_84 = _1361;
                float param_85 = xe_cb_fc(67).x;
                float _1365 = xe_mul(param_84, param_85);
                r2.w = _1365;
                float _1369 = r2.w;
                float param_86 = _1369;
                float _1372 = r3.w;
                float param_87 = _1372;
                float _1373 = xe_mul(param_86, param_87);
                float _1374 = clamp(_1373, 0.0f, 1.0f);
                r3.w = _1374;
                float4 _1377 = r2;
                float3 param_88 = _1377.yxz;
                float4 _1380 = r3;
                float3 param_89 = _1380.zxy;
                float3 _1382 = xe_mul(param_88, param_89);
                float _1384 = _1382.x;
                r3.x = _1384;
                float _1386 = _1382.y;
                r3.y = _1386;
                float _1388 = _1382.z;
                r3.z = _1388;
                float4 _1390 = r3;
                float3 param_90 = _1390.xzy;
                float4 _1393 = r0;
                float3 param_91 = _1393.zyx;
                float3 _1395 = xe_mul(param_90, param_91);
                precise float3 _1398 = _1395 + r8.xzy;
                r3.x = _1398.x;
                r3.y = _1398.y;
                r3.z = _1398.z;
                uint param_92 = 128u;
                bool _1407 = xe_bool(param_92);
                bool _1408 = !_1407;
                if (_1408)
                {
                    pc = 22;
                    break;
                }
                float4 _1414 = r3;
                float3 param_93 = _1414.xyz;
                float3 param_94 = 0.0f.xxx;
                float3 _1417 = xe_max(param_93, param_94);
                float _1419 = _1417.x;
                r3.x = _1419;
                float _1421 = _1417.y;
                r3.y = _1421;
                float _1423 = _1417.z;
                r3.z = _1423;
                float param_95 = r1.w;
                float param_96 = xe_cb_fc(76).w;
                float _1431 = xe_max(param_95, param_96);
                r0.x = _1431;
                float _1435 = r0.x;
                float param_97 = _1435;
                float param_98 = 1.0f;
                float _1437 = xe_min(param_97, param_98);
                r0.x = _1437;
                float4 _1439 = r3;
                precise float3 _1444 = -xe_cb_fc(76).zyx;
                precise float3 _1445 = _1439.xyz + _1444;
                r3.x = _1445.x;
                r3.y = _1445.y;
                r3.z = _1445.z;
                float4 _1453 = r3;
                float3 param_99 = _1453.zyx;
                float4 _1456 = r0;
                float3 param_100 = _1456.xxx;
                float3 _1458 = xe_mul(param_99, param_100);
                precise float3 _1462 = _1458 + xe_cb_fc(76).xyz;
                r3.x = _1462.x;
                r3.y = _1462.y;
                r3.z = _1462.z;
                float4 _1470 = r3;
                float4 e = _1470;
                float4 _1471 = e;
                xe_color0 = _1471;
                pc = -1;
                break;
            }
            case 22:
            {
                float param_95 = r1.w;
                float param_96 = xe_cb_fc(76).w;
                float _1431 = xe_max(param_95, param_96);
                r0.x = _1431;
                float _1435 = r0.x;
                float param_97 = _1435;
                float param_98 = 1.0f;
                float _1437 = xe_min(param_97, param_98);
                r0.x = _1437;
                float4 _1439 = r3;
                precise float3 _1444 = -xe_cb_fc(76).zyx;
                precise float3 _1445 = _1439.xyz + _1444;
                r3.x = _1445.x;
                r3.y = _1445.y;
                r3.z = _1445.z;
                float4 _1453 = r3;
                float3 param_99 = _1453.zyx;
                float4 _1456 = r0;
                float3 param_100 = _1456.xxx;
                float3 _1458 = xe_mul(param_99, param_100);
                precise float3 _1462 = _1458 + xe_cb_fc(76).xyz;
                r3.x = _1462.x;
                r3.y = _1462.y;
                r3.z = _1462.z;
                float4 _1470 = r3;
                float4 e = _1470;
                float4 _1471 = e;
                xe_color0 = _1471;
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
    bool _459 = alpha < reference;
    bool _465;
    if (_459)
    {
        _465 = (function & 1u) != 0u;
    }
    else
    {
        _465 = _459;
    }
    bool _478;
    if (!_465)
    {
        bool _471 = alpha == reference;
        bool _477;
        if (_471)
        {
            _477 = (function & 2u) != 0u;
        }
        else
        {
            _477 = _471;
        }
        _478 = _477;
    }
    else
    {
        _478 = _465;
    }
    bool _492;
    if (!_478)
    {
        bool _484 = alpha > reference;
        bool _491;
        if (_484)
        {
            _491 = (function & 4u) != 0u;
        }
        else
        {
            _491 = _484;
        }
        _492 = _491;
    }
    else
    {
        _492 = _478;
    }
    return _492;
}

float xe_draw_color_exp_bias(int target)
{
    return xe_cb_draw(2)[target];
}

float4 xe_color_output(float4 color, int target)
{
    int param = target;
    precise float4 _500 = color * xe_draw_color_exp_bias(param);
    float4 c = _500;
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
