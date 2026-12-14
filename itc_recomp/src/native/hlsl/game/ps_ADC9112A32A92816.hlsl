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
struct LightRange
{
    int count;
    int first;
    int _step;
};

struct Light
{
    float3 diffuse;
    float3 specular;
};

#ifndef SPIRV_CROSS_CONSTANT_ID_901
#define SPIRV_CROSS_CONSTANT_ID_901 1
#endif
static const int SBX_FAMILY = SPIRV_CROSS_CONSTANT_ID_901;

static const Light _292 = { 0.0f.xxx, 0.0f.xxx };
static const float2 _629[16] = { float2(0.460799992084503173828125f, -2.40332794189453125f), float2(-0.708607971668243408203125f, -0.88883197307586669921875f), float2(1.92511999607086181640625f, -1.63020801544189453125f), float2(0.791552007198333740234375f, -2.0910079479217529296875f), float2(-0.9369599819183349609375f, -0.4352000057697296142578125f), float2(-1.23699200153350830078125f, -1.2267520427703857421875f), float2(1.7602560520172119140625f, -0.771071970462799072265625f), float2(-0.0511999987065792083740234375f, 0.10751999914646148681640625f), float2(-1.24108803272247314453125f, 1.16735994815826416015625f), float2(-1.89952003955841064453125f, -0.0040959999896585941314697265625f), float2(0.662527978420257568359375f, 0.18124799430370330810546875f), float2(0.700416028499603271484375f, 0.2795520126819610595703125f), float2(0.431104004383087158203125f, 0.83046400547027587890625f), float2(-1.48275196552276611328125f, 2.14527988433837890625f), float2(2.42380809783935546875f, 0.54988801479339599609375f), float2(0.555007994174957275390625f, 1.52678394317626953125f) };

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
    float4 _90_xe_draw[11] : packoffset(c0);
};

cbuffer XeBoolLoopConstants : register(b3)
{
    uint4 _118_xe_bools[2] : packoffset(c0);
    int4 _118_xe_loops[32] : packoffset(c2);
};

cbuffer XeFloatConstants : register(b2)
{
    float4 _320_xe_fc[256] : packoffset(c0);
};

float4 xe_cb_draw(int i) { return _90_xe_draw[i]; }
float4 xe_cb_fc(int i) { return _320_xe_fc[i]; }
uint4 xe_cb_bools(int i) { return _118_xe_bools[i]; }
int4 xe_cb_loops(int i) { return _118_xe_loops[i]; }
#endif


static float4 v_normal;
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
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 surface_normal()
{
    return normalize(v_normal.xyz);
}

uint xe_loop_count(uint n)
{
    return uint(xe_cb_loops(n).x);
}

int xe_loop_start(uint n)
{
    return xe_cb_loops(n).y;
}

int xe_loop_step(uint n)
{
    return xe_cb_loops(n).z;
}

LightRange light_range(uint loop_constant)
{
    uint param = loop_constant;
    uint param_1 = loop_constant;
    uint param_2 = loop_constant;
    LightRange _217 = { int(xe_loop_count(param)), xe_loop_start(param_1), xe_loop_step(param_2) };
    return _217;
}

float light_facing(float cosine)
{
    return max(cosine, 0.0f);
}

float3 scale_color(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _244 = color * factor;
    bool3 _247 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_247.x ? 0.0f.xxx.x : _244.x, _247.y ? 0.0f.xxx.y : _244.y, _247.z ? 0.0f.xxx.z : _244.z);
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _292;
    uint param = 31u;
    LightRange directional = light_range(param);
    uint param_1 = 30u;
    LightRange points = light_range(param_1);
    for (int n = 0, i = directional.first; n < directional.count; n++, i += directional._step)
    {
        float3 direction = xe_cb_fc(5 + i).xyz;
        float reach = (i == 0) ? shadow : 1.0f;
        float param_2 = dot(normal, direction);
        float3 diffuse = (xe_cb_fc(41 + i).xyz * xe_cb_fc(65).w) * light_facing(param_2);
        float3 param_3 = diffuse;
        float param_4 = reach;
        light.diffuse += scale_color(param_3, param_4);
    }
    float _439;
    for (int n_1 = 0, i_1 = points.first; n_1 < points.count; n_1++, i_1 += points._step)
    {
        float3 to_light = xe_cb_fc(8 + i_1).xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction_1 = to_light * rsqrt(distance2);
        float3 falloff = xe_cb_fc(16 + i_1).xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = xe_cb_fc(32 + i_1);
        float cosine = dot(direction_1, xe_cb_fc(24 + i_1).xyz);
        if (cosine > cone.x)
        {
            _439 = 1.0f;
        }
        else
        {
            _439 = (cosine - cone.y) * cone.z;
        }
        float spot = _439;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_5 = dot(normal, direction_1);
            float3 param_6 = xe_cb_fc(47 + i_1).xyz * xe_cb_fc(65).w;
            float param_7 = light_facing(param_5);
            float3 diffuse_1 = scale_color(param_6, param_7);
            float3 param_8 = diffuse_1;
            float param_9 = strength;
            light.diffuse += scale_color(param_8, param_9);
        }
    }
    return light;
}

float4 surface_color()
{
    return 1.0f.xxxx;
}

float times(float a, float b)
{
    float _226;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _226 = 0.0f;
    }
    else
    {
        _226 = a * b;
    }
    return _226;
}

float3 times(float3 a, float3 b)
{
    float param = a.x;
    float param_1 = b.x;
    float param_2 = a.y;
    float param_3 = b.y;
    float param_4 = a.z;
    float param_5 = b.z;
    return float3(times(param, param_1), times(param_2, param_3), times(param_4, param_5));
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
    bool _162 = alpha < reference;
    bool _168;
    if (_162)
    {
        _168 = (function & 1u) != 0u;
    }
    else
    {
        _168 = _162;
    }
    bool _181;
    if (!_168)
    {
        bool _174 = alpha == reference;
        bool _180;
        if (_174)
        {
            _180 = (function & 2u) != 0u;
        }
        else
        {
            _180 = _174;
        }
        _181 = _180;
    }
    else
    {
        _181 = _168;
    }
    bool _195;
    if (!_181)
    {
        bool _187 = alpha > reference;
        bool _194;
        if (_187)
        {
            _194 = (function & 4u) != 0u;
        }
        else
        {
            _194 = _187;
        }
        _195 = _194;
    }
    else
    {
        _195 = _181;
    }
    return _195;
}

float xe_draw_color_exp_bias(int target)
{
    return xe_cb_draw(2)[target];
}

float4 xe_color_output(float4 color, int target)
{
    int param = target;
    precise float4 _203 = color * xe_draw_color_exp_bias(param);
    float4 c = _203;
    return c;
}

void frag_main()
{
    float3 position = v_position.xyz;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float shadow = 1.0f;
    float3 param = position;
    float3 param_1 = normal;
    float3 param_2 = reflection;
    float param_3 = shadow;
    float param_4 = view_factor;
    Light light = gather_light(param, param_1, param_2, param_3, param_4);
    float4 surface = surface_color();
    float3 lighting = (xe_cb_fc(40).xyz + xe_cb_fc(65).xyz) + light.diffuse;
    float3 param_5 = surface.xyz;
    float3 param_6 = v_color.xyz;
    float3 param_7 = times(param_5, param_6);
    float3 param_8 = lighting;
    float3 _545 = times(param_7, param_8) + light.specular;
    float4 color;
    color.x = _545.x;
    color.y = _545.y;
    color.z = _545.z;
    color.w = surface.w * v_color.w;
    color.w = clamp(color.w, 0.0f, 1.0f);
    float param_9 = color.w;
    if (!xe_alpha_test_passes(param_9))
    {
        discard;
    }
    float4 param_10 = color;
    int param_11 = 0;
    out_color = xe_color_output(param_10, param_11);
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
#if XE_STRUCTURED_BLOCKS
    xe_block_base = stage_input.xe_block_base_in;
#endif
#if XE_SLOT_1_ON
    v_normal = stage_input.XE_SLOT_1;
#else
    v_normal = 0.0f.xxxx;
#endif
#if XE_SLOT_0_ON
    v_position = stage_input.XE_SLOT_0;
#else
    v_position = 0.0f.xxxx;
#endif
#if XE_SLOT_2_ON
    v_color = stage_input.XE_SLOT_2;
#else
    v_color = 0.0f.xxxx;
#endif
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
