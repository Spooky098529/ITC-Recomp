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

static const Light _839 = { 0.0f.xxx, 0.0f.xxx };
static const float2 _1313[16] = { float2(0.460799992084503173828125f, -2.40332794189453125f), float2(-0.708607971668243408203125f, -0.88883197307586669921875f), float2(1.92511999607086181640625f, -1.63020801544189453125f), float2(0.791552007198333740234375f, -2.0910079479217529296875f), float2(-0.9369599819183349609375f, -0.4352000057697296142578125f), float2(-1.23699200153350830078125f, -1.2267520427703857421875f), float2(1.7602560520172119140625f, -0.771071970462799072265625f), float2(-0.0511999987065792083740234375f, 0.10751999914646148681640625f), float2(-1.24108803272247314453125f, 1.16735994815826416015625f), float2(-1.89952003955841064453125f, -0.0040959999896585941314697265625f), float2(0.662527978420257568359375f, 0.18124799430370330810546875f), float2(0.700416028499603271484375f, 0.2795520126819610595703125f), float2(0.431104004383087158203125f, 0.83046400547027587890625f), float2(-1.48275196552276611328125f, 2.14527988433837890625f), float2(2.42380809783935546875f, 0.54988801479339599609375f), float2(0.555007994174957275390625f, 1.52678394317626953125f) };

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
    float4 _159_xe_draw[11] : packoffset(c0);
};

cbuffer XeBoolLoopConstants : register(b3)
{
    uint4 _197_xe_bools[2] : packoffset(c0);
    int4 _197_xe_loops[32] : packoffset(c2);
};

cbuffer XeFloatConstants : register(b2)
{
    float4 _785_xe_fc[256] : packoffset(c0);
};
float4 xe_cb_draw(int i) { return _159_xe_draw[i]; }
float4 xe_cb_fc(int i) { return _785_xe_fc[i]; }
uint4 xe_cb_bools(int i) { return _197_xe_bools[i]; }
int4 xe_cb_loops(int i) { return _197_xe_loops[i]; }
#endif

Texture2DArray<float4> tx0_view : register(t1);
SamplerState tx0_sampler : register(s4);
Texture2DArray<float4> tx1_view : register(t2);
SamplerState tx1_sampler : register(s5);
TextureCube<float4> cubetx0_view : register(t0);
SamplerState cubetx0_sampler : register(s3);

static float4 v_normal;
static float4 uv0;
static float4 uv1;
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

float3 surface_normal()
{
    return normalize(v_normal.xyz);
}

float fresnel(float3 normal, float3 to_eye)
{
    return 1.0f;
}

float3 specular_color()
{
    float3 color = xe_cb_fc(66).xyz;
    return color;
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
    LightRange _675 = { int(xe_loop_count(param)), xe_loop_start(param_1), xe_loop_step(param_2) };
    return _675;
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
    float3 _714 = color * factor;
    bool3 _717 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_717.x ? 0.0f.xxx.x : _714.x, _717.y ? 0.0f.xxx.y : _714.y, _717.z ? 0.0f.xxx.z : _714.z);
}

float highlight_cosine(float3 reflection, float3 direction)
{
    return dot(reflection, direction);
}

float specular_power(float cosine, float shininess)
{
    float log_cosine = max(log2(max(cosine, 9.9999997473787516355514526367188e-06f)), -3.4028234663852885981170418348452e+38f);
    return exp2(shininess * log_cosine);
}

float highlight_facing(float3 normal, float3 direction)
{
    return 1.0f;
}

Light gather_light(float3 position, float3 normal, float3 reflection, float shadow, float view_factor)
{
    Light light = _839;
    float3 material_specular = specular_color() * view_factor;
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
        float3 param_5 = reflection;
        float3 param_6 = direction;
        float param_7 = highlight_cosine(param_5, param_6);
        float param_8 = xe_cb_fc(64).x;
        float3 param_9 = xe_cb_fc(44 + i).xyz * material_specular;
        float param_10 = specular_power(param_7, param_8);
        float3 highlight = scale_color(param_9, param_10);
        float3 param_11 = normal;
        float3 param_12 = direction;
        float3 param_13 = highlight;
        float param_14 = highlight_facing(param_11, param_12);
        highlight = scale_color(param_13, param_14);
        float3 param_15 = highlight;
        float param_16 = reach;
        light.specular += scale_color(param_15, param_16);
    }
    float _1023;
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
            _1023 = 1.0f;
        }
        else
        {
            _1023 = (cosine - cone.y) * cone.z;
        }
        float spot = _1023;
        if (spot > 0.0f)
        {
            float strength = spot * attenuation;
            float param_17 = dot(normal, direction_1);
            float3 param_18 = xe_cb_fc(47 + i_1).xyz * xe_cb_fc(65).w;
            float param_19 = light_facing(param_17);
            float3 diffuse_1 = scale_color(param_18, param_19);
            float3 param_20 = diffuse_1;
            float param_21 = strength;
            light.diffuse += scale_color(param_20, param_21);
            float3 param_22 = reflection;
            float3 param_23 = direction_1;
            float param_24 = highlight_cosine(param_22, param_23);
            float param_25 = xe_cb_fc(64).x;
            float3 param_26 = xe_cb_fc(55 + i_1).xyz * material_specular;
            float param_27 = specular_power(param_24, param_25);
            float3 highlight_1 = scale_color(param_26, param_27);
            float3 param_28 = normal;
            float3 param_29 = direction_1;
            float3 param_30 = highlight_1;
            float param_31 = highlight_facing(param_28, param_29);
            highlight_1 = scale_color(param_30, param_31);
            float3 param_32 = highlight_1;
            float param_33 = strength;
            light.specular += scale_color(param_32, param_33);
        }
    }
    return light;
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
    uint _386_dummy_parameter;
    precise float2 _390 = offset / float2(int3(spvTextureSize(view, uint(0), _386_dummy_parameter)).xy);
    precise float2 _391 = uv + _390;
    float2 c = _391;
    if (computed_lod)
    {
        float gradient_scale = exp2(bias);
        precise float2 _402 = ddx_coarse(c) * gradient_scale;
        float2 dx = _402;
        precise float2 _407 = ddy_coarse(c) * gradient_scale;
        float2 dy = _407;
        float4 param = view.SampleGrad(s, float3(c, 0.0f), dx, dy);
        uint param_1 = stage;
        float4 _421 = xe_texture_result(param, param_1);
        return _421;
    }
    float4 param_2 = view.SampleLevel(s, float3(c, 0.0f), bias);
    uint param_3 = stage;
    float4 _435 = xe_texture_result(param_2, param_3);
    return _435;
}

float4 surface_color()
{
    uint param = 0u;
    float2 param_1 = uv0.xy;
    float2 param_2 = 0.00146484375f.xx;
    float param_3 = 0.0f;
    bool param_4 = true;
    float4 base = xe_tfetch2d(tx0_view, tx0_sampler, param, param_1, param_2, param_3, param_4);
    uint param_5 = 1u;
    float2 param_6 = uv1.xy;
    float2 param_7 = 0.00146484375f.xx;
    float param_8 = 0.0f;
    bool param_9 = true;
    float4 detail = xe_tfetch2d(tx1_view, tx1_sampler, param_5, param_6, param_7, param_8, param_9);
    float base_alpha = base.w * xe_cb_fc(67).x;
    float detail_alpha = detail.w * xe_cb_fc(67).y;
    return float4(lerp(base.xyz, detail.xyz, detail_alpha.xxx), 1.0f - ((1.0f - base_alpha) * (1.0f - detail_alpha)));
}

float times(float a, float b)
{
    float _696;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _696 = 0.0f;
    }
    else
    {
        _696 = a * b;
    }
    return _696;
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

float4 xe_cube(float4 src)
{
    float3 d = float3(src.z, src.w, src.x);
    float3 m = abs(d);
    bool _249 = m.z >= m.x;
    bool _257;
    if (_249)
    {
        _257 = m.z >= m.y;
    }
    else
    {
        _257 = _249;
    }
    float4 r;
    if (_257)
    {
        float _268;
        if (d.z < 0.0f)
        {
            _268 = -d.x;
        }
        else
        {
            _268 = d.x;
        }
        precise float _281 = 2.0f * d.z;
        r = float4(-d.y, _268, _281, (d.z < 0.0f) ? 5.0f : 4.0f);
    }
    else
    {
        if (m.y >= m.x)
        {
            float _300;
            if (d.y < 0.0f)
            {
                _300 = -d.z;
            }
            else
            {
                _300 = d.z;
            }
            precise float _314 = 2.0f * d.y;
            r = float4(_300, d.x, _314, (d.y < 0.0f) ? 3.0f : 2.0f);
        }
        else
        {
            float _328;
            if (d.x < 0.0f)
            {
                _328 = d.z;
            }
            else
            {
                _328 = -d.z;
            }
            precise float _340 = 2.0f * d.x;
            r = float4(-d.y, _328, _340, float(d.x < 0.0f));
        }
    }
    return r;
}

float3 cube_face_coords(float3 direction)
{
    float4 param = direction.zzxy;
    float4 cube = xe_cube(param);
    return float3((cube.yx / abs(cube.z).xx) + 1.5f.xx, cube.w);
}

float4 xe_tfetchcube(TextureCube<float4> view, SamplerState s, uint stage, float3 stf, float3 offset, float bias, bool computed_lod)
{
    uint _448_dummy_parameter;
    precise float2 _450 = offset.xy / float2(int2(spvTextureSize(view, uint(0), _448_dummy_parameter)));
    precise float2 _451 = stf.xy + _450;
    float2 st = _451;
    precise float2 _453 = st * 2.0f;
    precise float2 _456 = _453 + (-3.0f).xx;
    st = _456;
    precise float _462 = stf.z + offset.z;
    float face_value = _462;
    uint face = uint(clamp(face_value, 0.0f, 5.0f));
    bool negative = (face & 1u) != 0u;
    float face_sign = negative ? (-1.0f) : 1.0f;
    float3 direction;
    if ((face >> 1u) == 0u)
    {
        float _486;
        if (negative)
        {
            _486 = st.x;
        }
        else
        {
            _486 = -st.x;
        }
        direction = float3(face_sign, -st.y, _486);
    }
    else
    {
        if ((face >> 1u) == 1u)
        {
            float _507;
            if (negative)
            {
                _507 = -st.y;
            }
            else
            {
                _507 = st.y;
            }
            direction = float3(st.x, face_sign, _507);
        }
        else
        {
            float _520;
            if (negative)
            {
                _520 = -st.x;
            }
            else
            {
                _520 = st.x;
            }
            direction = float3(_520, -st.y, face_sign);
        }
    }
    if (computed_lod)
    {
        float gradient_scale = exp2(bias);
        precise float3 _545 = ddx_coarse(direction) * gradient_scale;
        float3 dx = _545;
        precise float3 _550 = ddy_coarse(direction) * gradient_scale;
        float3 dy = _550;
        float4 param = view.SampleGrad(s, direction, dx, dy);
        uint param_1 = stage;
        float4 _561 = xe_texture_result(param, param_1);
        return _561;
    }
    float4 param_2 = view.SampleLevel(s, direction, bias);
    uint param_3 = stage;
    float4 _572 = xe_texture_result(param_2, param_3);
    return _572;
}

bool xe_bool(uint n)
{
    return (xe_cb_bools(n >> 7u)[(n >> 5u) & 3u] & (1u << (n & 31u))) != 0u;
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
    bool _598 = alpha < reference;
    bool _604;
    if (_598)
    {
        _604 = (function & 1u) != 0u;
    }
    else
    {
        _604 = _598;
    }
    bool _617;
    if (!_604)
    {
        bool _610 = alpha == reference;
        bool _616;
        if (_610)
        {
            _616 = (function & 2u) != 0u;
        }
        else
        {
            _616 = _610;
        }
        _617 = _616;
    }
    else
    {
        _617 = _604;
    }
    bool _631;
    if (!_617)
    {
        bool _623 = alpha > reference;
        bool _630;
        if (_623)
        {
            _630 = (function & 4u) != 0u;
        }
        else
        {
            _630 = _623;
        }
        _631 = _630;
    }
    else
    {
        _631 = _617;
    }
    return _631;
}

float xe_draw_color_exp_bias(int target)
{
    return xe_cb_draw(2)[target];
}

float4 xe_color_output(float4 color, int target)
{
    int param = target;
    precise float4 _639 = color * xe_draw_color_exp_bias(param);
    float4 c = _639;
    return c;
}

void frag_main()
{
    float3 position = v_position.xyz;
    float3 normal = surface_normal();
    float3 reflection = 0.0f.xxx;
    float view_factor = 1.0f;
    float3 to_eye = normalize(xe_cb_fc(4).xyz - position);
    reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 param = normal;
    float3 param_1 = to_eye;
    view_factor = fresnel(param, param_1);
    float shadow = 1.0f;
    float3 param_2 = position;
    float3 param_3 = normal;
    float3 param_4 = reflection;
    float param_5 = shadow;
    float param_6 = view_factor;
    Light light = gather_light(param_2, param_3, param_4, param_5, param_6);
    float4 surface = surface_color();
    float3 lighting = (xe_cb_fc(40).xyz + xe_cb_fc(65).xyz) + light.diffuse;
    float3 param_7 = surface.xyz;
    float3 param_8 = v_color.xyz;
    float3 param_9 = times(param_7, param_8);
    float3 param_10 = lighting;
    float3 _1190 = times(param_9, param_10) + light.specular;
    float4 color;
    color.x = _1190.x;
    color.y = _1190.y;
    color.z = _1190.z;
    color.w = surface.w * v_color.w;
    color.w = clamp(color.w, 0.0f, 1.0f);
    float3 param_11 = reflection;
    uint param_12 = 6u;
    float3 param_13 = cube_face_coords(param_11);
    float3 param_14 = float3(0.00146484375f, 0.00146484375f, 0.0f);
    float param_15 = 0.0f;
    bool param_16 = true;
    float4 _1225 = color;
    float3 _1227 = _1225.xyz + (xe_tfetchcube(cubetx0_view, cubetx0_sampler, param_12, param_13, param_14, param_15, param_16).xyz * xe_cb_fc(64).y);
    color.x = _1227.x;
    color.y = _1227.y;
    color.z = _1227.z;
    uint param_17 = 128u;
    if (xe_bool(param_17))
    {
        float4 _1239 = color;
        float3 _1242 = max(_1239.xyz, 0.0f.xxx);
        color.x = _1242.x;
        color.y = _1242.y;
        color.z = _1242.z;
    }
    float param_18 = color.w;
    if (!xe_alpha_test_passes(param_18))
    {
        discard;
    }
    float4 param_19 = color;
    int param_20 = 0;
    out_color = xe_color_output(param_19, param_20);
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
#if XE_SLOT_2_ON
    uv0 = stage_input.XE_SLOT_2;
#else
    uv0 = 0.0f.xxxx;
#endif
#if XE_SLOT_3_ON
    uv1 = stage_input.XE_SLOT_3;
#else
    uv1 = 0.0f.xxxx;
#endif
#if XE_SLOT_0_ON
    v_position = stage_input.XE_SLOT_0;
#else
    v_position = 0.0f.xxxx;
#endif
#if XE_SLOT_4_ON
    v_color = stage_input.XE_SLOT_4;
#else
    v_color = 0.0f.xxxx;
#endif
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
