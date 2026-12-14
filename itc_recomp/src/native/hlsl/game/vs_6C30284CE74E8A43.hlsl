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
#ifndef SPIRV_CROSS_CONSTANT_ID_2
#define SPIRV_CROSS_CONSTANT_ID_2 false
#endif
static const bool XE_RECTANGLE_LIST = SPIRV_CROSS_CONSTANT_ID_2;
static const uint _788 = XE_RECTANGLE_LIST ? 3u : 1u;
static const bool _849 = (!XE_RECTANGLE_LIST);
#ifndef SPIRV_CROSS_CONSTANT_ID_100
#define SPIRV_CROSS_CONSTANT_ID_100 95u
#endif
static const uint XE_VF0_CONSTANT = SPIRV_CROSS_CONSTANT_ID_100;
#ifndef SPIRV_CROSS_CONSTANT_ID_103
#define SPIRV_CROSS_CONSTANT_ID_103 0u
#endif
static const uint XE_VF0_FORMAT = SPIRV_CROSS_CONSTANT_ID_103;
#ifndef SPIRV_CROSS_CONSTANT_ID_104
#define SPIRV_CROSS_CONSTANT_ID_104 0u
#endif
static const uint XE_VF0_FLAGS = SPIRV_CROSS_CONSTANT_ID_104;
#ifndef SPIRV_CROSS_CONSTANT_ID_105
#define SPIRV_CROSS_CONSTANT_ID_105 0
#endif
static const int XE_VF0_EXP_ADJUST = SPIRV_CROSS_CONSTANT_ID_105;
#ifndef SPIRV_CROSS_CONSTANT_ID_106
#define SPIRV_CROSS_CONSTANT_ID_106 1672u
#endif
static const uint XE_VF0_SWIZZLE = SPIRV_CROSS_CONSTANT_ID_106;
#ifndef SPIRV_CROSS_CONSTANT_ID_110
#define SPIRV_CROSS_CONSTANT_ID_110 95u
#endif
static const uint XE_VF1_CONSTANT = SPIRV_CROSS_CONSTANT_ID_110;
#ifndef SPIRV_CROSS_CONSTANT_ID_113
#define SPIRV_CROSS_CONSTANT_ID_113 0u
#endif
static const uint XE_VF1_FORMAT = SPIRV_CROSS_CONSTANT_ID_113;
#ifndef SPIRV_CROSS_CONSTANT_ID_114
#define SPIRV_CROSS_CONSTANT_ID_114 0u
#endif
static const uint XE_VF1_FLAGS = SPIRV_CROSS_CONSTANT_ID_114;
#ifndef SPIRV_CROSS_CONSTANT_ID_115
#define SPIRV_CROSS_CONSTANT_ID_115 0
#endif
static const int XE_VF1_EXP_ADJUST = SPIRV_CROSS_CONSTANT_ID_115;
#ifndef SPIRV_CROSS_CONSTANT_ID_116
#define SPIRV_CROSS_CONSTANT_ID_116 1672u
#endif
static const uint XE_VF1_SWIZZLE = SPIRV_CROSS_CONSTANT_ID_116;
#ifndef SPIRV_CROSS_CONSTANT_ID_120
#define SPIRV_CROSS_CONSTANT_ID_120 95u
#endif
static const uint XE_VF2_CONSTANT = SPIRV_CROSS_CONSTANT_ID_120;
#ifndef SPIRV_CROSS_CONSTANT_ID_123
#define SPIRV_CROSS_CONSTANT_ID_123 0u
#endif
static const uint XE_VF2_FORMAT = SPIRV_CROSS_CONSTANT_ID_123;
#ifndef SPIRV_CROSS_CONSTANT_ID_124
#define SPIRV_CROSS_CONSTANT_ID_124 0u
#endif
static const uint XE_VF2_FLAGS = SPIRV_CROSS_CONSTANT_ID_124;
#ifndef SPIRV_CROSS_CONSTANT_ID_125
#define SPIRV_CROSS_CONSTANT_ID_125 0
#endif
static const int XE_VF2_EXP_ADJUST = SPIRV_CROSS_CONSTANT_ID_125;
#ifndef SPIRV_CROSS_CONSTANT_ID_126
#define SPIRV_CROSS_CONSTANT_ID_126 1672u
#endif
static const uint XE_VF2_SWIZZLE = SPIRV_CROSS_CONSTANT_ID_126;
#ifndef SPIRV_CROSS_CONSTANT_ID_140
#define SPIRV_CROSS_CONSTANT_ID_140 95u
#endif
static const uint XE_VF4_CONSTANT = SPIRV_CROSS_CONSTANT_ID_140;
#ifndef SPIRV_CROSS_CONSTANT_ID_143
#define SPIRV_CROSS_CONSTANT_ID_143 0u
#endif
static const uint XE_VF4_FORMAT = SPIRV_CROSS_CONSTANT_ID_143;
#ifndef SPIRV_CROSS_CONSTANT_ID_144
#define SPIRV_CROSS_CONSTANT_ID_144 0u
#endif
static const uint XE_VF4_FLAGS = SPIRV_CROSS_CONSTANT_ID_144;
#ifndef SPIRV_CROSS_CONSTANT_ID_145
#define SPIRV_CROSS_CONSTANT_ID_145 0
#endif
static const int XE_VF4_EXP_ADJUST = SPIRV_CROSS_CONSTANT_ID_145;
#ifndef SPIRV_CROSS_CONSTANT_ID_146
#define SPIRV_CROSS_CONSTANT_ID_146 1672u
#endif
static const uint XE_VF4_SWIZZLE = SPIRV_CROSS_CONSTANT_ID_146;
#ifndef SPIRV_CROSS_CONSTANT_ID_150
#define SPIRV_CROSS_CONSTANT_ID_150 95u
#endif
static const uint XE_VF5_CONSTANT = SPIRV_CROSS_CONSTANT_ID_150;
#ifndef SPIRV_CROSS_CONSTANT_ID_153
#define SPIRV_CROSS_CONSTANT_ID_153 0u
#endif
static const uint XE_VF5_FORMAT = SPIRV_CROSS_CONSTANT_ID_153;
#ifndef SPIRV_CROSS_CONSTANT_ID_154
#define SPIRV_CROSS_CONSTANT_ID_154 0u
#endif
static const uint XE_VF5_FLAGS = SPIRV_CROSS_CONSTANT_ID_154;
#ifndef SPIRV_CROSS_CONSTANT_ID_155
#define SPIRV_CROSS_CONSTANT_ID_155 0
#endif
static const int XE_VF5_EXP_ADJUST = SPIRV_CROSS_CONSTANT_ID_155;
#ifndef SPIRV_CROSS_CONSTANT_ID_156
#define SPIRV_CROSS_CONSTANT_ID_156 1672u
#endif
static const uint XE_VF5_SWIZZLE = SPIRV_CROSS_CONSTANT_ID_156;
#ifndef SPIRV_CROSS_CONSTANT_ID_130
#define SPIRV_CROSS_CONSTANT_ID_130 95u
#endif
static const uint XE_VF3_CONSTANT = SPIRV_CROSS_CONSTANT_ID_130;
#ifndef SPIRV_CROSS_CONSTANT_ID_133
#define SPIRV_CROSS_CONSTANT_ID_133 0u
#endif
static const uint XE_VF3_FORMAT = SPIRV_CROSS_CONSTANT_ID_133;
#ifndef SPIRV_CROSS_CONSTANT_ID_134
#define SPIRV_CROSS_CONSTANT_ID_134 0u
#endif
static const uint XE_VF3_FLAGS = SPIRV_CROSS_CONSTANT_ID_134;
#ifndef SPIRV_CROSS_CONSTANT_ID_135
#define SPIRV_CROSS_CONSTANT_ID_135 0
#endif
static const int XE_VF3_EXP_ADJUST = SPIRV_CROSS_CONSTANT_ID_135;
#ifndef SPIRV_CROSS_CONSTANT_ID_136
#define SPIRV_CROSS_CONSTANT_ID_136 1672u
#endif
static const uint XE_VF3_SWIZZLE = SPIRV_CROSS_CONSTANT_ID_136;
#ifndef SPIRV_CROSS_CONSTANT_ID_101
#define SPIRV_CROSS_CONSTANT_ID_101 0
#endif
static const int XE_VF0_OFFSET = SPIRV_CROSS_CONSTANT_ID_101;
#ifndef SPIRV_CROSS_CONSTANT_ID_102
#define SPIRV_CROSS_CONSTANT_ID_102 0u
#endif
static const uint XE_VF0_STRIDE = SPIRV_CROSS_CONSTANT_ID_102;
#ifndef SPIRV_CROSS_CONSTANT_ID_111
#define SPIRV_CROSS_CONSTANT_ID_111 0
#endif
static const int XE_VF1_OFFSET = SPIRV_CROSS_CONSTANT_ID_111;
#ifndef SPIRV_CROSS_CONSTANT_ID_112
#define SPIRV_CROSS_CONSTANT_ID_112 0u
#endif
static const uint XE_VF1_STRIDE = SPIRV_CROSS_CONSTANT_ID_112;
#ifndef SPIRV_CROSS_CONSTANT_ID_121
#define SPIRV_CROSS_CONSTANT_ID_121 0
#endif
static const int XE_VF2_OFFSET = SPIRV_CROSS_CONSTANT_ID_121;
#ifndef SPIRV_CROSS_CONSTANT_ID_122
#define SPIRV_CROSS_CONSTANT_ID_122 0u
#endif
static const uint XE_VF2_STRIDE = SPIRV_CROSS_CONSTANT_ID_122;
#ifndef SPIRV_CROSS_CONSTANT_ID_131
#define SPIRV_CROSS_CONSTANT_ID_131 0
#endif
static const int XE_VF3_OFFSET = SPIRV_CROSS_CONSTANT_ID_131;
#ifndef SPIRV_CROSS_CONSTANT_ID_132
#define SPIRV_CROSS_CONSTANT_ID_132 0u
#endif
static const uint XE_VF3_STRIDE = SPIRV_CROSS_CONSTANT_ID_132;
#ifndef SPIRV_CROSS_CONSTANT_ID_141
#define SPIRV_CROSS_CONSTANT_ID_141 0
#endif
static const int XE_VF4_OFFSET = SPIRV_CROSS_CONSTANT_ID_141;
#ifndef SPIRV_CROSS_CONSTANT_ID_142
#define SPIRV_CROSS_CONSTANT_ID_142 0u
#endif
static const uint XE_VF4_STRIDE = SPIRV_CROSS_CONSTANT_ID_142;
#ifndef SPIRV_CROSS_CONSTANT_ID_151
#define SPIRV_CROSS_CONSTANT_ID_151 0
#endif
static const int XE_VF5_OFFSET = SPIRV_CROSS_CONSTANT_ID_151;
#ifndef SPIRV_CROSS_CONSTANT_ID_152
#define SPIRV_CROSS_CONSTANT_ID_152 0u
#endif
static const uint XE_VF5_STRIDE = SPIRV_CROSS_CONSTANT_ID_152;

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
float4 xe_cb_fc(int i) { return xe_blocks[xe_block_base.y + uint(i)]; }
uint4 xe_cb_bools(int i) { return asuint(xe_blocks[xe_block_base.w + uint(i)]); }
int4 xe_cb_loops(int i) { return asint(xe_blocks[xe_block_base.w + 2u + uint(i)]); }
#else
cbuffer XeDrawConstants : register(b0)
{
    float4 _88_xe_draw[11] : packoffset(c0);
};

cbuffer XeFloatConstants : register(b1)
{
    float4 _1059_xe_fc[135] : packoffset(c0);
};

cbuffer XeBoolLoopConstants : register(b3)
{
    uint4 _1533_xe_bools[2] : packoffset(c0);
    int4 _1533_xe_loops[32] : packoffset(c2);
};
float4 xe_cb_draw(int i) { return _88_xe_draw[i]; }
float4 xe_cb_fc(int i) { return _1059_xe_fc[i]; }
uint4 xe_cb_bools(int i) { return _1533_xe_bools[i]; }
int4 xe_cb_loops(int i) { return _1533_xe_loops[i]; }
#endif


static float4 gl_Position;
static int gl_VertexIndex;
static int gl_InstanceIndex;
cbuffer SPIRV_Cross_VertexInfo : register(b4)
{
    int SPIRV_Cross_BaseVertex;
    int SPIRV_Cross_BaseInstance;
};

static float4 xe_out_interpolator_0;
static float4 xe_out_interpolator_1;
static float4 xe_out_interpolator_2;
static float4 xe_out_interpolator_3;
static float4 xe_out_interpolator_4;
static float4 xe_out_interpolator_5;
static float4 xe_out_interpolator_6;
static float4 xe_out_interpolator_7;
static float4 xe_out_interpolator_8;
static float4 xe_out_interpolator_9;
static float4 xe_out_interpolator_10;
static float4 xe_out_interpolator_11;
static float4 xe_out_interpolator_12;
static float4 xe_out_interpolator_13;
static float4 xe_out_interpolator_14;
static float4 xe_out_interpolator_15;
static uint4 xe_vf_in_0_0;
static uint4 xe_vf_in_0_1;
static uint4 xe_vf_in_0_2;
static uint4 xe_vf_in_1_0;
static uint4 xe_vf_in_1_1;
static uint4 xe_vf_in_1_2;
static uint4 xe_vf_in_2_0;
static uint4 xe_vf_in_2_1;
static uint4 xe_vf_in_2_2;
static uint4 xe_vf_in_4_0;
static uint4 xe_vf_in_4_1;
static uint4 xe_vf_in_4_2;
static uint4 xe_vf_in_5_0;
static uint4 xe_vf_in_5_1;
static uint4 xe_vf_in_5_2;
static uint4 xe_vf_in_3_0;
static uint4 xe_vf_in_3_1;
static uint4 xe_vf_in_3_2;

struct SPIRV_Cross_Input
{
    uint4 xe_vf_in_0_0 : TEXCOORD0;
    uint4 xe_vf_in_0_1 : TEXCOORD1;
    uint4 xe_vf_in_0_2 : TEXCOORD2;
    uint4 xe_vf_in_1_0 : TEXCOORD3;
    uint4 xe_vf_in_1_1 : TEXCOORD4;
    uint4 xe_vf_in_1_2 : TEXCOORD5;
    uint4 xe_vf_in_2_0 : TEXCOORD6;
    uint4 xe_vf_in_2_1 : TEXCOORD7;
    uint4 xe_vf_in_2_2 : TEXCOORD8;
    uint4 xe_vf_in_3_0 : TEXCOORD9;
    uint4 xe_vf_in_3_1 : TEXCOORD10;
    uint4 xe_vf_in_3_2 : TEXCOORD11;
    uint4 xe_vf_in_4_0 : TEXCOORD12;
    uint4 xe_vf_in_4_1 : TEXCOORD13;
    uint4 xe_vf_in_4_2 : TEXCOORD14;
    uint4 xe_vf_in_5_0 : TEXCOORD15;
    uint4 xe_vf_in_5_1 : TEXCOORD16;
    uint4 xe_vf_in_5_2 : TEXCOORD17;
    uint gl_VertexIndex : SV_VertexID;
    uint gl_InstanceIndex : SV_InstanceID;
#if XE_STRUCTURED_BLOCKS
    uint4 xe_block_base_in : XE_BLOCKS;
#endif
};

struct SPIRV_Cross_Output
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
    nointerpolation uint4 xe_block_base_out : TEXCOORD16;
#endif
    float4 gl_Position : SV_Position;
};

static uint xe_vf_slot;
static float4 out_position;
static float4 out_interpolators[16];

uint spvPackHalf2x16(float2 value)
{
    uint2 Packed = f32tof16(value);
    return Packed.x | (Packed.y << 16);
}

float2 spvUnpackHalf2x16(uint value)
{
    return f16tof32(uint2(value & 0xffff, value >> 16));
}

uint spvBitfieldUExtract(uint Base, uint Offset, uint Count)
{
    uint Mask = Count == 32 ? 0xffffffff : ((1 << Count) - 1);
    return (Base >> Offset) & Mask;
}

uint2 spvBitfieldUExtract(uint2 Base, uint Offset, uint Count)
{
    uint Mask = Count == 32 ? 0xffffffff : ((1 << Count) - 1);
    return (Base >> Offset) & Mask;
}

uint3 spvBitfieldUExtract(uint3 Base, uint Offset, uint Count)
{
    uint Mask = Count == 32 ? 0xffffffff : ((1 << Count) - 1);
    return (Base >> Offset) & Mask;
}

uint4 spvBitfieldUExtract(uint4 Base, uint Offset, uint Count)
{
    uint Mask = Count == 32 ? 0xffffffff : ((1 << Count) - 1);
    return (Base >> Offset) & Mask;
}

int spvBitfieldSExtract(int Base, int Offset, int Count)
{
    int Mask = Count == 32 ? -1 : ((1 << Count) - 1);
    int Masked = (Base >> Offset) & Mask;
    int ExtendShift = (32 - Count) & 31;
    return (Masked << ExtendShift) >> ExtendShift;
}

int2 spvBitfieldSExtract(int2 Base, int Offset, int Count)
{
    int Mask = Count == 32 ? -1 : ((1 << Count) - 1);
    int2 Masked = (Base >> Offset) & Mask;
    int ExtendShift = (32 - Count) & 31;
    return (Masked << ExtendShift) >> ExtendShift;
}

int3 spvBitfieldSExtract(int3 Base, int Offset, int Count)
{
    int Mask = Count == 32 ? -1 : ((1 << Count) - 1);
    int3 Masked = (Base >> Offset) & Mask;
    int ExtendShift = (32 - Count) & 31;
    return (Masked << ExtendShift) >> ExtendShift;
}

int4 spvBitfieldSExtract(int4 Base, int Offset, int Count)
{
    int Mask = Count == 32 ? -1 : ((1 << Count) - 1);
    int4 Masked = (Base >> Offset) & Mask;
    int ExtendShift = (32 - Count) & 31;
    return (Masked << ExtendShift) >> ExtendShift;
}

uint xe_vf_needed_words(uint format, uint used)
{
    switch (format)
    {
        case 6u:
        case 7u:
        {
            return 1u;
        }
        case 16u:
        case 17u:
        {
            return uint((used & 7u) != 0u);
        }
        case 25u:
        case 31u:
        {
            return uint((used & 3u) != 0u);
        }
        case 26u:
        case 32u:
        {
            return uint((used & 3u) != 0u) | (((used & 12u) != 0u) ? 2u : 0u);
        }
        case 33u:
        case 36u:
        {
            return used & 1u;
        }
        case 34u:
        case 37u:
        {
            return used & 3u;
        }
        case 57u:
        {
            return used & 7u;
        }
    }
    return used;
}

float xe_vf_scale(int width, bool is_signed, bool no_zero)
{
    if (!is_signed)
    {
        switch (width)
        {
            case 2:
            {
                return 0.3333333432674407958984375f;
            }
            case 8:
            {
                return 0.0039215688593685626983642578125f;
            }
            case 10:
            {
                return 0.000977517105638980865478515625f;
            }
            case 11:
            {
                return 0.000488519784994423389434814453125f;
            }
            case 16:
            {
                return 1.525902189314365386962890625e-05f;
            }
        }
        return 2.3283064365386962890625e-10f;
    }
    if (no_zero)
    {
        switch (width)
        {
            case 2:
            {
                return 0.666666686534881591796875f;
            }
            case 8:
            {
                return 0.007843137718737125396728515625f;
            }
            case 10:
            {
                return 0.00195503421127796173095703125f;
            }
            case 11:
            {
                return 0.00097703956998884677886962890625f;
            }
            case 16:
            {
                return 3.05180437862873077392578125e-05f;
            }
        }
        return 4.656612873077392578125e-10f;
    }
    switch (width)
    {
        case 2:
        {
            return 1.0f;
        }
        case 8:
        {
            return 0.0078740157186985015869140625f;
        }
        case 10:
        {
            return 0.001956947147846221923828125f;
        }
        case 11:
        {
            return 0.000977517105638980865478515625f;
        }
        case 16:
        {
            return 3.0518509447574615478515625e-05f;
        }
    }
    return 4.656612873077392578125e-10f;
}

float xe_vf_packed(uint word, int at, int width, uint flags)
{
    bool is_signed = (flags & 1u) != 0u;
    float _182;
    if (is_signed)
    {
        _182 = float(spvBitfieldSExtract(int(word), at, width));
    }
    else
    {
        _182 = float(spvBitfieldUExtract(word, at, width));
    }
    float value = _182;
    if ((flags & 2u) != 0u)
    {
        return value;
    }
    bool no_zero = (flags & 4u) != 0u;
    int param = width;
    bool param_1 = is_signed;
    bool param_2 = no_zero;
    precise float _220 = value * xe_vf_scale(param, param_1, param_2);
    float scaled = _220;
    if (is_signed)
    {
        float _225;
        if (no_zero)
        {
            int param_3 = width;
            bool param_4 = true;
            bool param_5 = true;
            precise float _236 = 0.5f * xe_vf_scale(param_3, param_4, param_5);
            precise float _237 = scaled + _236;
            _225 = _237;
        }
        else
        {
            _225 = max(scaled, -1.0f);
        }
        scaled = _225;
    }
    return scaled;
}

float xe_vf_32(uint word, uint flags)
{
    bool is_signed = (flags & 1u) != 0u;
    float _252;
    if (is_signed)
    {
        _252 = float(int(word));
    }
    else
    {
        _252 = float(word);
    }
    float value = _252;
    if ((flags & 2u) != 0u)
    {
        return value;
    }
    bool no_zero = (flags & 4u) != 0u;
    int param = 32;
    bool param_1 = is_signed;
    bool param_2 = no_zero;
    precise float _282 = value * xe_vf_scale(param, param_1, param_2);
    float scaled = _282;
    if (is_signed && no_zero)
    {
        precise float _289 = scaled + 2.3283064365386962890625e-10f;
        scaled = _289;
    }
    return scaled;
}

uint xe_vf_component_count(uint format)
{
    switch (format)
    {
        case 6u:
        case 7u:
        case 26u:
        case 32u:
        case 35u:
        case 38u:
        {
            return 4u;
        }
        case 16u:
        case 17u:
        case 57u:
        {
            return 3u;
        }
        case 25u:
        case 31u:
        case 34u:
        case 37u:
        {
            return 2u;
        }
    }
    return 1u;
}

float4 xe_vfetch_words(uint4 words, uint fetch_constant, uint format, uint flags, int exp_adjust, uint swizzle, uint used)
{
    uint param = format;
    uint param_1 = used;
    uint needed = xe_vf_needed_words(param, param_1);
    uint4 w = uint4(0u, 0u, 0u, 0u);
    for (int i = 0; i < 4; i++)
    {
        if ((needed & (1u << uint(i))) != 0u)
        {
            w[i] = words[i];
        }
    }
    float4 r = 0.0f.xxxx;
    switch (format)
    {
        case 6u:
        {
            for (int c = 0; c < 4; c++)
            {
                uint param_2 = w.x;
                int param_3 = 8 * c;
                int param_4 = 8;
                uint param_5 = flags;
                r[c] = xe_vf_packed(param_2, param_3, param_4, param_5);
            }
            break;
        }
        case 7u:
        {
            uint param_6 = w.x;
            int param_7 = 0;
            int param_8 = 10;
            uint param_9 = flags;
            uint param_10 = w.x;
            int param_11 = 10;
            int param_12 = 10;
            uint param_13 = flags;
            uint param_14 = w.x;
            int param_15 = 20;
            int param_16 = 10;
            uint param_17 = flags;
            uint param_18 = w.x;
            int param_19 = 30;
            int param_20 = 2;
            uint param_21 = flags;
            r = float4(xe_vf_packed(param_6, param_7, param_8, param_9), xe_vf_packed(param_10, param_11, param_12, param_13), xe_vf_packed(param_14, param_15, param_16, param_17), xe_vf_packed(param_18, param_19, param_20, param_21));
            break;
        }
        case 16u:
        {
            uint param_22 = w.x;
            int param_23 = 0;
            int param_24 = 11;
            uint param_25 = flags;
            uint param_26 = w.x;
            int param_27 = 11;
            int param_28 = 11;
            uint param_29 = flags;
            uint param_30 = w.x;
            int param_31 = 22;
            int param_32 = 10;
            uint param_33 = flags;
            float3 _484 = float3(xe_vf_packed(param_22, param_23, param_24, param_25), xe_vf_packed(param_26, param_27, param_28, param_29), xe_vf_packed(param_30, param_31, param_32, param_33));
            r.x = _484.x;
            r.y = _484.y;
            r.z = _484.z;
            break;
        }
        case 17u:
        {
            uint param_34 = w.x;
            int param_35 = 0;
            int param_36 = 10;
            uint param_37 = flags;
            uint param_38 = w.x;
            int param_39 = 10;
            int param_40 = 11;
            uint param_41 = flags;
            uint param_42 = w.x;
            int param_43 = 21;
            int param_44 = 11;
            uint param_45 = flags;
            float3 _517 = float3(xe_vf_packed(param_34, param_35, param_36, param_37), xe_vf_packed(param_38, param_39, param_40, param_41), xe_vf_packed(param_42, param_43, param_44, param_45));
            r.x = _517.x;
            r.y = _517.y;
            r.z = _517.z;
            break;
        }
        case 25u:
        {
            uint param_46 = w.x;
            int param_47 = 0;
            int param_48 = 16;
            uint param_49 = flags;
            uint param_50 = w.x;
            int param_51 = 16;
            int param_52 = 16;
            uint param_53 = flags;
            float2 _542 = float2(xe_vf_packed(param_46, param_47, param_48, param_49), xe_vf_packed(param_50, param_51, param_52, param_53));
            r.x = _542.x;
            r.y = _542.y;
            break;
        }
        case 26u:
        {
            uint param_54 = w.x;
            int param_55 = 0;
            int param_56 = 16;
            uint param_57 = flags;
            uint param_58 = w.x;
            int param_59 = 16;
            int param_60 = 16;
            uint param_61 = flags;
            uint param_62 = w.y;
            int param_63 = 0;
            int param_64 = 16;
            uint param_65 = flags;
            uint param_66 = w.y;
            int param_67 = 16;
            int param_68 = 16;
            uint param_69 = flags;
            r = float4(xe_vf_packed(param_54, param_55, param_56, param_57), xe_vf_packed(param_58, param_59, param_60, param_61), xe_vf_packed(param_62, param_63, param_64, param_65), xe_vf_packed(param_66, param_67, param_68, param_69));
            break;
        }
        case 31u:
        {
            float2 _584 = spvUnpackHalf2x16(w.x);
            r.x = _584.x;
            r.y = _584.y;
            break;
        }
        case 32u:
        {
            r = float4(spvUnpackHalf2x16(w.x), spvUnpackHalf2x16(w.y));
            break;
        }
        case 33u:
        case 34u:
        case 35u:
        {
            for (int c_1 = 0; c_1 < 4; c_1++)
            {
                uint param_70 = w[c_1];
                uint param_71 = flags;
                r[c_1] = xe_vf_32(param_70, param_71);
            }
            break;
        }
        default:
        {
            r = asfloat(w);
            break;
        }
    }
    uint param_72 = format;
    uint _629 = xe_vf_component_count(param_72);
    for (uint c_2 = _629; c_2 < 4u; c_2++)
    {
        r[c_2] = 0.0f;
    }
    precise float4 _645 = r * ldexp(1.0f, exp_adjust);
    float4 result = _645;
    if (swizzle == 1672u)
    {
        return result;
    }
    float4 swizzled;
    float _672;
    for (int c_3 = 0; c_3 < 4; c_3++)
    {
        uint s = (swizzle >> (3u * uint(c_3))) & 7u;
        if (s < 4u)
        {
            _672 = result[s];
        }
        else
        {
            _672 = float(s == 5u);
        }
        swizzled[c_3] = _672;
    }
    return swizzled;
}

float3 normalized(float3 v)
{
    float length_squared = dot(v, v);
    float3 _715;
    if (length_squared == 0.0f)
    {
        _715 = 0.0f.xxx;
    }
    else
    {
        _715 = v * rsqrt(abs(length_squared));
    }
    return _715;
}

void vertex_shader(float vertex_index)
{
    uint4 _1026;
    if (xe_vf_slot == 0u)
    {
        _1026 = xe_vf_in_0_0;
    }
    else
    {
        _1026 = (xe_vf_slot == 1u) ? xe_vf_in_0_1 : xe_vf_in_0_2;
    }
    uint4 param = _1026;
    uint param_1 = XE_VF0_CONSTANT;
    uint param_2 = XE_VF0_FORMAT;
    uint param_3 = XE_VF0_FLAGS;
    int param_4 = XE_VF0_EXP_ADJUST;
    uint param_5 = XE_VF0_SWIZZLE;
    uint param_6 = 15u;
    float4 position = xe_vfetch_words(param, param_1, param_2, param_3, param_4, param_5, param_6);
    out_position = mul(position, float4x4(float4(xe_cb_fc(0)), float4(xe_cb_fc(1)), float4(xe_cb_fc(2)), float4(xe_cb_fc(3))));
    float4 world_position = mul(position, float4x4(float4(xe_cb_fc(4)), float4(xe_cb_fc(5)), float4(xe_cb_fc(6)), float4(xe_cb_fc(7))));
    out_interpolators[0].x = world_position.xyz.x;
    out_interpolators[0].y = world_position.xyz.y;
    out_interpolators[0].z = world_position.xyz.z;
    uint4 _1159;
    if (xe_vf_slot == 0u)
    {
        _1159 = xe_vf_in_1_0;
    }
    else
    {
        _1159 = (xe_vf_slot == 1u) ? xe_vf_in_1_1 : xe_vf_in_1_2;
    }
    uint4 param_7 = _1159;
    uint param_8 = XE_VF1_CONSTANT;
    uint param_9 = XE_VF1_FORMAT;
    uint param_10 = XE_VF1_FLAGS;
    int param_11 = XE_VF1_EXP_ADJUST;
    uint param_12 = XE_VF1_SWIZZLE;
    uint param_13 = 7u;
    float3 normal = mul(xe_vfetch_words(param_7, param_8, param_9, param_10, param_11, param_12, param_13).xyz, float3x3(float3(xe_cb_fc(4).xyz), float3(xe_cb_fc(5).xyz), float3(xe_cb_fc(6).xyz)));
    float3 param_14 = normal;
    normal = normalized(param_14);
    out_interpolators[1].x = normal.x;
    out_interpolators[1].y = normal.y;
    out_interpolators[1].z = normal.z;
    uint4 _1201;
    if (xe_vf_slot == 0u)
    {
        _1201 = xe_vf_in_2_0;
    }
    else
    {
        _1201 = (xe_vf_slot == 1u) ? xe_vf_in_2_1 : xe_vf_in_2_2;
    }
    uint4 param_15 = _1201;
    uint param_16 = XE_VF2_CONSTANT;
    uint param_17 = XE_VF2_FORMAT;
    uint param_18 = XE_VF2_FLAGS;
    int param_19 = XE_VF2_EXP_ADJUST;
    uint param_20 = XE_VF2_SWIZZLE;
    uint param_21 = 15u;
    float4 tangent = xe_vfetch_words(param_15, param_16, param_17, param_18, param_19, param_20, param_21);
    float3 param_22 = mul(tangent.xyz, float3x3(float3(xe_cb_fc(4).xyz), float3(xe_cb_fc(5).xyz), float3(xe_cb_fc(6).xyz)));
    out_interpolators[2] = float4(normalized(param_22), tangent.w);
    uint4 _1264;
    if (xe_vf_slot == 0u)
    {
        _1264 = xe_vf_in_4_0;
    }
    else
    {
        _1264 = (xe_vf_slot == 1u) ? xe_vf_in_4_1 : xe_vf_in_4_2;
    }
    uint4 param_23 = _1264;
    uint param_24 = XE_VF4_CONSTANT;
    uint param_25 = XE_VF4_FORMAT;
    uint param_26 = XE_VF4_FLAGS;
    int param_27 = XE_VF4_EXP_ADJUST;
    uint param_28 = XE_VF4_SWIZZLE;
    uint param_29 = 3u;
    precise float2 _1295 = xe_vfetch_words(param_23, param_24, param_25, param_26, param_27, param_28, param_29).xy + xe_cb_fc(9).xy;
    out_interpolators[3].x = _1295.x;
    out_interpolators[3].y = _1295.y;
    uint4 _1302;
    if (xe_vf_slot == 0u)
    {
        _1302 = xe_vf_in_5_0;
    }
    else
    {
        _1302 = (xe_vf_slot == 1u) ? xe_vf_in_5_1 : xe_vf_in_5_2;
    }
    uint4 param_30 = _1302;
    uint param_31 = XE_VF5_CONSTANT;
    uint param_32 = XE_VF5_FORMAT;
    uint param_33 = XE_VF5_FLAGS;
    int param_34 = XE_VF5_EXP_ADJUST;
    uint param_35 = XE_VF5_SWIZZLE;
    uint param_36 = 3u;
    precise float2 _1333 = xe_vfetch_words(param_30, param_31, param_32, param_33, param_34, param_35, param_36).xy + xe_cb_fc(10).xy;
    out_interpolators[4].x = _1333.x;
    out_interpolators[4].y = _1333.y;
    uint4 _1340;
    if (xe_vf_slot == 0u)
    {
        _1340 = xe_vf_in_3_0;
    }
    else
    {
        _1340 = (xe_vf_slot == 1u) ? xe_vf_in_3_1 : xe_vf_in_3_2;
    }
    uint4 param_37 = _1340;
    uint param_38 = XE_VF3_CONSTANT;
    uint param_39 = XE_VF3_FORMAT;
    uint param_40 = XE_VF3_FLAGS;
    int param_41 = XE_VF3_EXP_ADJUST;
    uint param_42 = XE_VF3_SWIZZLE;
    uint param_43 = 15u;
    precise float4 _1369 = xe_vfetch_words(param_37, param_38, param_39, param_40, param_41, param_42, param_43) * xe_cb_fc(13);
    out_interpolators[12] = _1369;
    out_interpolators[5] = mul(world_position, float4x4(float4(xe_cb_fc(87)), float4(xe_cb_fc(88)), float4(xe_cb_fc(89)), float4(xe_cb_fc(90))));
    for (int i = 0; i < 2; i++)
    {
        out_interpolators[6 + i] = mul(world_position, float4x4(float4(xe_cb_fc(70 + (4 * i))), float4(xe_cb_fc(70 + ((4 * i) + 1))), float4(xe_cb_fc(70 + ((4 * i) + 2))), float4(xe_cb_fc(70 + ((4 * i) + 3)))));
    }
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        out_interpolators[8 + i_1] = mul(world_position, float4x4(float4(xe_cb_fc(119 + (4 * i_1))), float4(xe_cb_fc(119 + ((4 * i_1) + 1))), float4(xe_cb_fc(119 + ((4 * i_1) + 2))), float4(xe_cb_fc(119 + ((4 * i_1) + 3)))));
    }
}

float3 xe_draw_ndc_scale()
{
    return float3(xe_cb_draw(0).zw, xe_cb_draw(1).x);
}

float3 xe_draw_ndc_offset()
{
    return xe_cb_draw(1).yzw;
}

float4 xe_host_position(float4 guest)
{
    precise float3 _694 = guest.xyz * xe_draw_ndc_scale();
    precise float3 _698 = xe_draw_ndc_offset() * guest.w;
    precise float3 _699 = _694 + _698;
    float3 xyz = _699;
    return float4(xyz, guest.w);
}

void write_interpolators(float4 interpolators[16])
{
    xe_out_interpolator_0 = interpolators[0];
    xe_out_interpolator_1 = interpolators[1];
    xe_out_interpolator_2 = interpolators[2];
    xe_out_interpolator_3 = interpolators[3];
    xe_out_interpolator_4 = interpolators[4];
    xe_out_interpolator_5 = interpolators[5];
    xe_out_interpolator_6 = interpolators[6];
    xe_out_interpolator_7 = interpolators[7];
    xe_out_interpolator_8 = interpolators[8];
    xe_out_interpolator_9 = interpolators[9];
    xe_out_interpolator_10 = interpolators[10];
    xe_out_interpolator_11 = interpolators[11];
    xe_out_interpolator_12 = interpolators[12];
    xe_out_interpolator_13 = interpolators[13];
    xe_out_interpolator_14 = interpolators[14];
    xe_out_interpolator_15 = interpolators[15];
}

void vert_main()
{
    xe_vf_slot = 0u;
    uint runs = _788;
    float _815;
    float4 positions[3];
    float4 interpolators[3][16];
    for (uint g = 0u; g < runs; g++)
    {
        xe_vf_slot = g;
        out_position = 0.0f.xxxx;
        for (int i = 0; i < 16; i++)
        {
            out_interpolators[i] = 0.0f.xxxx;
        }
        if (XE_RECTANGLE_LIST)
        {
            _815 = float((uint(gl_InstanceIndex) * 3u) + g);
        }
        else
        {
            _815 = float(gl_VertexIndex);
        }
        float param = _815;
        vertex_shader(param);
        float4 param_1 = out_position;
        positions[g] = xe_host_position(param_1);
        interpolators[g] = out_interpolators;
    }
    if (_849)
    {
        gl_Position = positions[0];
        float4 param_2[16] = interpolators[0];
        write_interpolators(param_2);
        gl_Position.y = -gl_Position.y;
        return;
    }
    float edges[3];
    for (int e = 0; e < 3; e++)
    {
        float2 d = positions[(2 + e) % 3].xy - positions[(1 + e) % 3].xy;
        edges[e] = (d.x * d.x) + (d.y * d.y);
    }
    bool _910 = edges[0] > edges[1];
    bool _918;
    if (_910)
    {
        _918 = edges[0] > edges[2];
    }
    else
    {
        _918 = _910;
    }
    int _919;
    if (_918)
    {
        _919 = 0;
    }
    else
    {
        _919 = (edges[1] > edges[2]) ? 1 : 2;
    }
    int v0 = _919;
    int v1 = (v0 + 1) % 3;
    int v2 = (v0 + 2) % 3;
    uint corner = uint(gl_VertexIndex) & 3u;
    int _945;
    if (corner == 0u)
    {
        _945 = v0;
    }
    else
    {
        _945 = (corner == 1u) ? v1 : v2;
    }
    int pick = _945;
    precise float4 _963 = positions[v1] - positions[v0];
    precise float4 _967 = _963 + positions[v2];
    float4 fourth_position = _967;
    float4 _970;
    if (corner == 3u)
    {
        _970 = fourth_position;
    }
    else
    {
        _970 = positions[pick];
    }
    gl_Position = _970;
    float4 corner_interpolators[16];
    float4 _1007;
    for (int i_1 = 0; i_1 < 16; i_1++)
    {
        precise float4 _997 = interpolators[v1][i_1] - interpolators[v0][i_1];
        precise float4 _1002 = _997 + interpolators[v2][i_1];
        float4 fourth = _1002;
        if (corner == 3u)
        {
            _1007 = fourth;
        }
        else
        {
            _1007 = interpolators[pick][i_1];
        }
        corner_interpolators[i_1] = _1007;
    }
    float4 param_3[16] = corner_interpolators;
    write_interpolators(param_3);
    gl_Position.y = -gl_Position.y;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
#if XE_STRUCTURED_BLOCKS
    xe_block_base = stage_input.xe_block_base_in;
#endif
    gl_VertexIndex = int(stage_input.gl_VertexIndex) + SPIRV_Cross_BaseVertex;
    gl_InstanceIndex = int(stage_input.gl_InstanceIndex) + SPIRV_Cross_BaseInstance;
    xe_vf_in_0_0 = stage_input.xe_vf_in_0_0;
    xe_vf_in_0_1 = stage_input.xe_vf_in_0_1;
    xe_vf_in_0_2 = stage_input.xe_vf_in_0_2;
    xe_vf_in_1_0 = stage_input.xe_vf_in_1_0;
    xe_vf_in_1_1 = stage_input.xe_vf_in_1_1;
    xe_vf_in_1_2 = stage_input.xe_vf_in_1_2;
    xe_vf_in_2_0 = stage_input.xe_vf_in_2_0;
    xe_vf_in_2_1 = stage_input.xe_vf_in_2_1;
    xe_vf_in_2_2 = stage_input.xe_vf_in_2_2;
    xe_vf_in_4_0 = stage_input.xe_vf_in_4_0;
    xe_vf_in_4_1 = stage_input.xe_vf_in_4_1;
    xe_vf_in_4_2 = stage_input.xe_vf_in_4_2;
    xe_vf_in_5_0 = stage_input.xe_vf_in_5_0;
    xe_vf_in_5_1 = stage_input.xe_vf_in_5_1;
    xe_vf_in_5_2 = stage_input.xe_vf_in_5_2;
    xe_vf_in_3_0 = stage_input.xe_vf_in_3_0;
    xe_vf_in_3_1 = stage_input.xe_vf_in_3_1;
    xe_vf_in_3_2 = stage_input.xe_vf_in_3_2;
    vert_main();
    SPIRV_Cross_Output stage_output;
#if XE_STRUCTURED_BLOCKS
    stage_output.xe_block_base_out = xe_block_base;
#endif
    stage_output.gl_Position = gl_Position;
#if XE_SLOT_0_ON
    stage_output.XE_SLOT_0 = xe_out_interpolator_0;
#endif
#if XE_SLOT_1_ON
    stage_output.XE_SLOT_1 = xe_out_interpolator_1;
#endif
#if XE_SLOT_2_ON
    stage_output.XE_SLOT_2 = xe_out_interpolator_2;
#endif
#if XE_SLOT_3_ON
    stage_output.XE_SLOT_3 = xe_out_interpolator_3;
#endif
#if XE_SLOT_4_ON
    stage_output.XE_SLOT_4 = xe_out_interpolator_4;
#endif
#if XE_SLOT_5_ON
    stage_output.XE_SLOT_5 = xe_out_interpolator_5;
#endif
#if XE_SLOT_6_ON
    stage_output.XE_SLOT_6 = xe_out_interpolator_6;
#endif
#if XE_SLOT_7_ON
    stage_output.XE_SLOT_7 = xe_out_interpolator_7;
#endif
#if XE_SLOT_8_ON
    stage_output.XE_SLOT_8 = xe_out_interpolator_8;
#endif
#if XE_SLOT_9_ON
    stage_output.XE_SLOT_9 = xe_out_interpolator_9;
#endif
#if XE_SLOT_10_ON
    stage_output.XE_SLOT_10 = xe_out_interpolator_10;
#endif
#if XE_SLOT_11_ON
    stage_output.XE_SLOT_11 = xe_out_interpolator_11;
#endif
#if XE_SLOT_12_ON
    stage_output.XE_SLOT_12 = xe_out_interpolator_12;
#endif
#if XE_SLOT_13_ON
    stage_output.XE_SLOT_13 = xe_out_interpolator_13;
#endif
#if XE_SLOT_14_ON
    stage_output.XE_SLOT_14 = xe_out_interpolator_14;
#endif
#if XE_SLOT_15_ON
    stage_output.XE_SLOT_15 = xe_out_interpolator_15;
#endif
    return stage_output;
}
