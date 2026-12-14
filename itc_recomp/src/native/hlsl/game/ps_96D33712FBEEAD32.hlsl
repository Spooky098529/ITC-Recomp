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
    float4 _73_xe_draw[11] : packoffset(c0);
};

cbuffer XeFloatConstants : register(b2)
{
    float4 _300_xe_fc[2] : packoffset(c0);
};

cbuffer XeBoolLoopConstants : register(b3)
{
    uint4 _897_xe_bools[2] : packoffset(c0);
    int4 _897_xe_loops[32] : packoffset(c2);
};
float4 xe_cb_draw(int i) { return _73_xe_draw[i]; }
float4 xe_cb_fc(int i) { return _300_xe_fc[i]; }
uint4 xe_cb_bools(int i) { return _897_xe_bools[i]; }
int4 xe_cb_loops(int i) { return _897_xe_loops[i]; }
#endif


static float4 gl_FragCoord;
static bool gl_FrontFacing;
static float4 xe_in_interpolator_0;
static float4 xe_in_interpolator_1;
static float4 xe_in_interpolator_2;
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

uint xe_draw_flags()
{
    return asuint(xe_cb_draw(0).x);
}

float4 xe_param_gen()
{
    float x = abs(floor(gl_FragCoord.x));
    bool _153 = (xe_draw_flags() & 1u) != 0u;
    bool _160;
    if (_153)
    {
        _160 = !gl_FrontFacing;
    }
    else
    {
        _160 = _153;
    }
    if (_160)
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
    precise float _96 = a * b;
    float product = _96;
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
    bool p = false;
    float ps = 0.0f;
    float _347;
    float _407;
    float _448;
    float _455;
    float _500;
    float _520;
    float _527;
    float _572;
    float _600;
    float _607;
    float _652;
    float _679;
    float _686;
    float _731;
    float _749;
    float _756;
    for (;;)
    {
        precise float _306 = xe_cb_fc(1).y + (-xe_cb_fc(0).y);
        r0.x = _306;
        precise float _315 = abs(r2.y) + (-xe_cb_fc(0).y);
        float v = _315;
        precise float _320 = 1.0f / r0.x;
        float s = _320;
        ps = s;
        r0.y = v;
        r0.x = s;
        float param_6 = r0.y;
        float param_7 = r0.x;
        r0.y = xe_mul(param_6, param_7);
        precise float _337 = r0.y + (-1.0f);
        r0.x = _337;
        r0.z = float(r0.y >= 1.0f);
        if (r0.z == 0.0f)
        {
            _347 = r0.y;
        }
        else
        {
            _347 = r0.x;
        }
        r0.x = _347;
        float param_8 = 6.0f;
        float param_9 = r0.x;
        ps = xe_mul(param_8, param_9);
        r0.y = ps;
        ps = floor(r0.y);
        r0.z = ps;
        float v_1 = float(1.0f > r0.z);
        float s_1 = r0.y;
        ps = s_1;
        r0.x = v_1;
        float4 pa = 0.0f.xxxx;
        float4 pb = r0.xxxx;
        bool _388 = pa.w == 0.0f;
        bool _395;
        if (_388)
        {
            _395 = !(pb.w == 0.0f);
        }
        else
        {
            _395 = _388;
        }
        p = _395;
        bool _399 = pa.x == 0.0f;
        bool _406;
        if (_399)
        {
            _406 = !(pb.x == 0.0f);
        }
        else
        {
            _406 = _399;
        }
        if (_406)
        {
            _407 = -1.0f;
        }
        else
        {
            _407 = pa.x;
        }
        precise float _414 = _407 + 1.0f;
        float v_2 = _414;
        precise float _420 = (-r0.z) + ps;
        float s_2 = _420;
        ps = s_2;
        r2.x = v_2;
        r0.x = s_2;
        precise float _428 = 1.0f - r0.x;
        ps = _428;
        r0.x = ps;
        precise float _433 = 1.0f - r0.x;
        ps = _433;
        r0.y = ps;
        if (p)
        {
            r0.x = 1.0f;
            r0.z = 0.0f;
        }
        p = r2.x == 1.0f;
        if (p)
        {
            _448 = 0.0f;
        }
        else
        {
            if (r2.x == 0.0f)
            {
                _455 = 1.0f;
            }
            else
            {
                _455 = r2.x;
            }
            _448 = _455;
        }
        ps = _448;
        r2.x = ps;
        if (p)
        {
            r0.w = float(2.0f > r0.z);
        }
        float4 pa_1 = r2.xxxx;
        float4 pb_1 = r0.wwww;
        bool _482 = pa_1.w == 0.0f;
        bool _489;
        if (_482)
        {
            _489 = !(pb_1.w == 0.0f);
        }
        else
        {
            _489 = _482;
        }
        p = _489;
        bool _492 = pa_1.x == 0.0f;
        bool _499;
        if (_492)
        {
            _499 = !(pb_1.x == 0.0f);
        }
        else
        {
            _499 = _492;
        }
        if (_499)
        {
            _500 = -1.0f;
        }
        else
        {
            _500 = pa_1.x;
        }
        precise float _507 = _500 + 1.0f;
        r2.x = _507;
        if (p)
        {
            r0.y = 1.0f;
            r0.z = 0.0f;
        }
        p = r2.x == 1.0f;
        if (p)
        {
            _520 = 0.0f;
        }
        else
        {
            if (r2.x == 0.0f)
            {
                _527 = 1.0f;
            }
            else
            {
                _527 = r2.x;
            }
            _520 = _527;
        }
        ps = _520;
        r2.x = ps;
        if (p)
        {
            r0.w = float(3.0f > r0.z);
        }
        float4 pa_2 = r2.xxxx;
        float4 pb_2 = r0.wwww;
        bool _554 = pa_2.w == 0.0f;
        bool _561;
        if (_554)
        {
            _561 = !(pb_2.w == 0.0f);
        }
        else
        {
            _561 = _554;
        }
        p = _561;
        bool _564 = pa_2.x == 0.0f;
        bool _571;
        if (_564)
        {
            _571 = !(pb_2.x == 0.0f);
        }
        else
        {
            _571 = _564;
        }
        if (_571)
        {
            _572 = -1.0f;
        }
        else
        {
            _572 = pa_2.x;
        }
        precise float _579 = _572 + 1.0f;
        r2.x = _579;
        if (p)
        {
            r0.x = 0.0f;
            r0.w = 1.0f;
        }
        if (p)
        {
            ps = r0.y;
            r0.z = ps;
        }
        p = r2.x == 1.0f;
        if (p)
        {
            _600 = 0.0f;
        }
        else
        {
            if (r2.x == 0.0f)
            {
                _607 = 1.0f;
            }
            else
            {
                _607 = r2.x;
            }
            _600 = _607;
        }
        ps = _600;
        r2.x = ps;
        if (p)
        {
            r0.w = float(4.0f > r0.z);
        }
        float4 pa_3 = r2.xxxx;
        float4 pb_3 = r0.wwww;
        bool _634 = pa_3.w == 0.0f;
        bool _641;
        if (_634)
        {
            _641 = !(pb_3.w == 0.0f);
        }
        else
        {
            _641 = _634;
        }
        p = _641;
        bool _644 = pa_3.x == 0.0f;
        bool _651;
        if (_644)
        {
            _651 = !(pb_3.x == 0.0f);
        }
        else
        {
            _651 = _644;
        }
        if (_651)
        {
            _652 = -1.0f;
        }
        else
        {
            _652 = pa_3.x;
        }
        precise float _659 = _652 + 1.0f;
        r2.x = _659;
        if (p)
        {
            r0.y = 0.0f;
            r0.z = 1.0f;
        }
        if (p)
        {
            ps = r0.x;
            r0.w = ps;
        }
        p = r2.x == 1.0f;
        if (p)
        {
            _679 = 0.0f;
        }
        else
        {
            if (r2.x == 0.0f)
            {
                _686 = 1.0f;
            }
            else
            {
                _686 = r2.x;
            }
            _679 = _686;
        }
        ps = _679;
        r2.x = ps;
        if (p)
        {
            r0.z = float(5.0f > r0.z);
        }
        float4 pa_4 = r2.xxxx;
        float4 pb_4 = r0.zzzz;
        bool _713 = pa_4.w == 0.0f;
        bool _720;
        if (_713)
        {
            _720 = !(pb_4.w == 0.0f);
        }
        else
        {
            _720 = _713;
        }
        p = _720;
        bool _723 = pa_4.x == 0.0f;
        bool _730;
        if (_723)
        {
            _730 = !(pb_4.x == 0.0f);
        }
        else
        {
            _730 = _723;
        }
        if (_730)
        {
            _731 = -1.0f;
        }
        else
        {
            _731 = pa_4.x;
        }
        precise float _738 = _731 + 1.0f;
        r2.x = _738;
        if (p)
        {
            ps = 1.0f;
            r0.x = ps;
        }
        p = r2.x == 1.0f;
        if (p)
        {
            _749 = 0.0f;
        }
        else
        {
            if (r2.x == 0.0f)
            {
                _756 = 1.0f;
            }
            else
            {
                _756 = r2.x;
            }
            _749 = _756;
        }
        ps = _749;
        r2.x = ps;
        if (p)
        {
            ps = 1.0f;
            r0.y = ps;
        }
        precise float _774 = r2.x - 1.0f;
        float pop = _774;
        p = pop <= 0.0f;
        ps = p ? 0.0f : pop;
        r2.x = ps;
        if (p)
        {
            float v_3 = float((-abs(r1.x)) > 0.0f);
            float s_3 = r0.x;
            ps = s_3;
            r0.w = v_3;
            r0.z = s_3;
        }
        precise float _803 = r2.x - 1.0f;
        float pop_1 = _803;
        p = pop_1 <= 0.0f;
        ps = p ? 0.0f : pop_1;
        r2.x = ps;
        if (p)
        {
            ps = r0.y;
            r0.x = ps;
        }
        precise float _821 = r2.x - 1.0f;
        float pop_2 = _821;
        p = pop_2 <= 0.0f;
        ps = p ? 0.0f : pop_2;
        r2.x = ps;
        if (p)
        {
            ps = r0.w;
            r0.y = ps;
        }
        precise float _839 = r2.x - 1.0f;
        float pop_3 = _839;
        p = pop_3 <= 0.0f;
        ps = p ? 0.0f : pop_3;
        r2.x = ps;
        precise float _850 = r2.x - 1.0f;
        float pop_4 = _850;
        p = pop_4 <= 0.0f;
        ps = p ? 0.0f : pop_4;
        r2.x = ps;
        float3 param_10 = r0.xyz;
        float3 param_11 = r1.xyz;
        float3 _864 = xe_mul(param_10, param_11);
        r1.x = _864.x;
        r1.y = _864.y;
        r1.z = _864.z;
        float4 e = r1;
        xe_color0 = e;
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
    bool _209 = alpha < reference;
    bool _215;
    if (_209)
    {
        _215 = (function & 1u) != 0u;
    }
    else
    {
        _215 = _209;
    }
    bool _228;
    if (!_215)
    {
        bool _221 = alpha == reference;
        bool _227;
        if (_221)
        {
            _227 = (function & 2u) != 0u;
        }
        else
        {
            _227 = _221;
        }
        _228 = _227;
    }
    else
    {
        _228 = _215;
    }
    bool _242;
    if (!_228)
    {
        bool _234 = alpha > reference;
        bool _241;
        if (_234)
        {
            _241 = (function & 4u) != 0u;
        }
        else
        {
            _241 = _234;
        }
        _242 = _241;
    }
    else
    {
        _242 = _228;
    }
    return _242;
}

float xe_draw_color_exp_bias(int target)
{
    return xe_cb_draw(2)[target];
}

float4 xe_color_output(float4 color, int target)
{
    int param = target;
    precise float4 _250 = color * xe_draw_color_exp_bias(param);
    float4 c = _250;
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
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.xe_out_color_0 = xe_out_color_0;
    return stage_output;
}
