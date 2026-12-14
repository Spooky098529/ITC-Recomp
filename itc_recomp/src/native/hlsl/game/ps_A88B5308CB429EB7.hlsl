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
struct Surface
{
    float4 color;
    float detail_alpha;
};

#ifndef SPIRV_CROSS_CONSTANT_ID_901
#define SPIRV_CROSS_CONSTANT_ID_901 3
#endif
static const int SBX_FAMILY = SPIRV_CROSS_CONSTANT_ID_901;

static const float2 _817[16] = { float2(0.460799992084503173828125f, -2.40332794189453125f), float2(-0.708607971668243408203125f, -0.88883197307586669921875f), float2(1.92511999607086181640625f, -1.63020801544189453125f), float2(0.791552007198333740234375f, -2.0910079479217529296875f), float2(-0.9369599819183349609375f, -0.4352000057697296142578125f), float2(-1.23699200153350830078125f, -1.2267520427703857421875f), float2(1.7602560520172119140625f, -0.771071970462799072265625f), float2(-0.0511999987065792083740234375f, 0.10751999914646148681640625f), float2(-1.24108803272247314453125f, 1.16735994815826416015625f), float2(-1.89952003955841064453125f, -0.0040959999896585941314697265625f), float2(0.662527978420257568359375f, 0.18124799430370330810546875f), float2(0.700416028499603271484375f, 0.2795520126819610595703125f), float2(0.431104004383087158203125f, 0.83046400547027587890625f), float2(-1.48275196552276611328125f, 2.14527988433837890625f), float2(2.42380809783935546875f, 0.54988801479339599609375f), float2(0.555007994174957275390625f, 1.52678394317626953125f) };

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
    float4 _96_xe_draw[11] : packoffset(c0);
};

cbuffer XeBoolLoopConstants : register(b3)
{
    uint4 _134_xe_bools[2] : packoffset(c0);
    int4 _134_xe_loops[32] : packoffset(c2);
};

cbuffer XeFloatConstants : register(b2)
{
    float4 _606_xe_fc[64] : packoffset(c0);
};
float4 xe_cb_draw(int i) { return _96_xe_draw[i]; }
float4 xe_cb_fc(int i) { return _606_xe_fc[i]; }
uint4 xe_cb_bools(int i) { return _134_xe_bools[i]; }
int4 xe_cb_loops(int i) { return _134_xe_loops[i]; }
#endif

Texture2DArray<float4> tx0_view : register(t2);
SamplerState tx0_sampler : register(s5);
Texture2DArray<float4> tx1_view : register(t1);
SamplerState tx1_sampler : register(s4);
TextureCube<float4> cubetx0_view : register(t0);
SamplerState cubetx0_sampler : register(s3);

static float4 uv0;
static float4 uv1;
static float4 v_color;
static float4 v_normal;
static float4 v_position;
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
    uint _305_dummy_parameter;
    precise float2 _309 = offset / float2(int3(spvTextureSize(view, uint(0), _305_dummy_parameter)).xy);
    precise float2 _310 = uv + _309;
    float2 c = _310;
    if (computed_lod)
    {
        float gradient_scale = exp2(bias);
        precise float2 _321 = ddx_coarse(c) * gradient_scale;
        float2 dx = _321;
        precise float2 _326 = ddy_coarse(c) * gradient_scale;
        float2 dy = _326;
        float4 param = view.SampleGrad(s, float3(c, 0.0f), dx, dy);
        uint param_1 = stage;
        float4 _340 = xe_texture_result(param, param_1);
        return _340;
    }
    float4 param_2 = view.SampleLevel(s, float3(c, 0.0f), bias);
    uint param_3 = stage;
    float4 _354 = xe_texture_result(param_2, param_3);
    return _354;
}

Surface course_surface(float3 shade, float vertex_alpha)
{
    uint param = 0u;
    float2 param_1 = uv0.xy;
    float2 param_2 = 0.00146484375f.xx;
    float param_3 = 0.0f;
    bool param_4 = true;
    float4 base = xe_tfetch2d(tx0_view, tx0_sampler, param, param_1, param_2, param_3, param_4);
    float3 color = base.xyz * xe_cb_fc(63).x;
    float alpha_scale = vertex_alpha;
    uint param_5 = 1u;
    float2 param_6 = uv1.xy;
    float2 param_7 = 0.00146484375f.xx;
    float param_8 = 0.0f;
    bool param_9 = true;
    float4 detail = xe_tfetch2d(tx1_view, tx1_sampler, param_5, param_6, param_7, param_8, param_9);
    float3 detail_color = detail.xyz * xe_cb_fc(63).y;
    detail_color *= shade;
    float coverage = detail.w * alpha_scale;
    color = lerp(color, detail_color, coverage.xxx);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    color *= shade;
    Surface _662 = { float4(color, alpha), detail.w };
    return _662;
}

float4 xe_cube(float4 src)
{
    float3 d = float3(src.z, src.w, src.x);
    float3 m = abs(d);
    bool _168 = m.z >= m.x;
    bool _176;
    if (_168)
    {
        _176 = m.z >= m.y;
    }
    else
    {
        _176 = _168;
    }
    float4 r;
    if (_176)
    {
        float _187;
        if (d.z < 0.0f)
        {
            _187 = -d.x;
        }
        else
        {
            _187 = d.x;
        }
        precise float _200 = 2.0f * d.z;
        r = float4(-d.y, _187, _200, (d.z < 0.0f) ? 5.0f : 4.0f);
    }
    else
    {
        if (m.y >= m.x)
        {
            float _219;
            if (d.y < 0.0f)
            {
                _219 = -d.z;
            }
            else
            {
                _219 = d.z;
            }
            precise float _233 = 2.0f * d.y;
            r = float4(_219, d.x, _233, (d.y < 0.0f) ? 3.0f : 2.0f);
        }
        else
        {
            float _247;
            if (d.x < 0.0f)
            {
                _247 = d.z;
            }
            else
            {
                _247 = -d.z;
            }
            precise float _259 = 2.0f * d.x;
            r = float4(-d.y, _247, _259, float(d.x < 0.0f));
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
    uint _367_dummy_parameter;
    precise float2 _369 = offset.xy / float2(int2(spvTextureSize(view, uint(0), _367_dummy_parameter)));
    precise float2 _370 = stf.xy + _369;
    float2 st = _370;
    precise float2 _372 = st * 2.0f;
    precise float2 _375 = _372 + (-3.0f).xx;
    st = _375;
    precise float _381 = stf.z + offset.z;
    float face_value = _381;
    uint face = uint(clamp(face_value, 0.0f, 5.0f));
    bool negative = (face & 1u) != 0u;
    float face_sign = negative ? (-1.0f) : 1.0f;
    float3 direction;
    if ((face >> 1u) == 0u)
    {
        float _405;
        if (negative)
        {
            _405 = st.x;
        }
        else
        {
            _405 = -st.x;
        }
        direction = float3(face_sign, -st.y, _405);
    }
    else
    {
        if ((face >> 1u) == 1u)
        {
            float _426;
            if (negative)
            {
                _426 = -st.y;
            }
            else
            {
                _426 = st.y;
            }
            direction = float3(st.x, face_sign, _426);
        }
        else
        {
            float _439;
            if (negative)
            {
                _439 = -st.x;
            }
            else
            {
                _439 = st.x;
            }
            direction = float3(_439, -st.y, face_sign);
        }
    }
    if (computed_lod)
    {
        float gradient_scale = exp2(bias);
        precise float3 _464 = ddx_coarse(direction) * gradient_scale;
        float3 dx = _464;
        precise float3 _469 = ddy_coarse(direction) * gradient_scale;
        float3 dy = _469;
        float4 param = view.SampleGrad(s, direction, dx, dy);
        uint param_1 = stage;
        float4 _480 = xe_texture_result(param, param_1);
        return _480;
    }
    float4 param_2 = view.SampleLevel(s, direction, bias);
    uint param_3 = stage;
    float4 _491 = xe_texture_result(param_2, param_3);
    return _491;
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
    bool _517 = alpha < reference;
    bool _523;
    if (_517)
    {
        _523 = (function & 1u) != 0u;
    }
    else
    {
        _523 = _517;
    }
    bool _536;
    if (!_523)
    {
        bool _529 = alpha == reference;
        bool _535;
        if (_529)
        {
            _535 = (function & 2u) != 0u;
        }
        else
        {
            _535 = _529;
        }
        _536 = _535;
    }
    else
    {
        _536 = _523;
    }
    bool _550;
    if (!_536)
    {
        bool _542 = alpha > reference;
        bool _549;
        if (_542)
        {
            _549 = (function & 4u) != 0u;
        }
        else
        {
            _549 = _542;
        }
        _550 = _549;
    }
    else
    {
        _550 = _536;
    }
    return _550;
}

float xe_draw_color_exp_bias(int target)
{
    return xe_cb_draw(2)[target];
}

float4 xe_color_output(float4 color, int target)
{
    int param = target;
    precise float4 _558 = color * xe_draw_color_exp_bias(param);
    float4 c = _558;
    return c;
}

void frag_main()
{
    float4 vertex_color = v_color;
    float3 shade = vertex_color.xyz;
    float3 param = shade;
    float param_1 = vertex_color.w;
    Surface surface = course_surface(param, param_1);
    float4 color = surface.color;
    float3 normal = normalize(v_normal.xyz);
    float3 to_eye = normalize(xe_cb_fc(0).xyz - v_position.xyz);
    float3 reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 param_2 = reflection;
    uint param_3 = 6u;
    float3 param_4 = cube_face_coords(param_2);
    float3 param_5 = float3(0.00146484375f, 0.00146484375f, 0.0f);
    float param_6 = 0.0f;
    bool param_7 = true;
    float4 _729 = color;
    float3 _731 = _729.xyz + ((xe_tfetchcube(cubetx0_view, cubetx0_sampler, param_3, param_4, param_5, param_6, param_7).xyz * xe_cb_fc(60).y) * (1.0f - surface.detail_alpha));
    color.x = _731.x;
    color.y = _731.y;
    color.z = _731.z;
    uint param_8 = 128u;
    if (xe_bool(param_8))
    {
        float4 _743 = color;
        float3 _746 = max(_743.xyz, 0.0f.xxx);
        color.x = _746.x;
        color.y = _746.y;
        color.z = _746.z;
    }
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
#if XE_SLOT_4_ON
    v_color = stage_input.XE_SLOT_4;
#else
    v_color = 0.0f.xxxx;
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
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
