// Shader model 3 HLSL (vs_3_0/ps_3_0) for a Direct3D 9.0c backend: started as
// a copy of src/native/generated_scene_course_hlsl.h (the D3D11 set, which it is kept apart
// from) and hand-edited until it compiles as shader model 3. Nothing generates
// this file; check it with tools/check_sm3_shaders.py. Conventions:
// src/native/d3d9_shaders/README.md.
#pragma once

namespace native::d3d9::scene_course {

#if defined(_WIN32)
inline constexpr char k_sm3_scene_fog_ps_0[] = R"hlsl(cbuffer CourseMaterial : register(b3)
{
    float4 _15_material_slots[10] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 _63_pass_slots[12] : packoffset(c0);
};


static float in_fade;
static float4 in_color;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float4 in_color : TEXCOORD0;
    float in_fade : TEXCOORD1;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

void frag_main()
{
    float4 fog = _15_material_slots[6];
    float fade = min(max(in_fade, fog.w), 1.0f);
    float3 color = ((in_color.xyz - fog.xyz) * fade) + fog.xyz;
    out_color = float4(color, clamp(in_color.w, 0.0f, 1.0f)) * _63_pass_slots[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_fade = stage_input.in_fade;
    in_color = stage_input.in_color;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_fog_vs_0[] = R"hlsl(cbuffer CoursePass : register(b0)
{
    float4 _16_pass_slots[12] : packoffset(c0);
};

cbuffer CourseMaterial : register(b3)
{
    float4 _93_material_slots[10] : packoffset(c0);
};


static float4 gl_Position;
static float4 in_position;
static float out_fade;
static float4 out_color;
static float4 in_color;

struct SPIRV_Cross_Input
{
    float4 in_position : TEXCOORD0;
    float4 in_color : TEXCOORD3;
};

struct SPIRV_Cross_Output
{
    float4 out_color : TEXCOORD0;
    float out_fade : TEXCOORD1;
    float4 gl_Position : SV_Position;
};

void vert_main()
{
    float4x4 view_projection = float4x4(float4(_16_pass_slots[0]), float4(_16_pass_slots[1]), float4(_16_pass_slots[2]), float4(_16_pass_slots[3]));
    float4 clip = mul(float4(in_position.xyz, 1.0f), view_projection);
    float4 range = _16_pass_slots[9];
    out_fade = (range.y - clip.w) * range.z;
    out_color = in_color * _93_material_slots[0];
    gl_Position = float4(clip.x, -clip.y, clip.z, clip.w);
    gl_Position.y = -gl_Position.y;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_position = stage_input.in_position;
    in_color = stage_input.in_color;
    vert_main();
    SPIRV_Cross_Output stage_output;
    stage_output.gl_Position = gl_Position;
    stage_output.out_fade = out_fade;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_lit_projected_bump_ps_0[] = R"hlsl(static const float2 _231[16] = { float2(0.460799992084503173828125f, -2.40332794189453125f), float2(-0.708607971668243408203125f, -0.88883197307586669921875f), float2(1.92511999607086181640625f, -1.63020801544189453125f), float2(0.791552007198333740234375f, -2.0910079479217529296875f), float2(-0.9369599819183349609375f, -0.4352000057697296142578125f), float2(-1.23699200153350830078125f, -1.2267520427703857421875f), float2(1.7602560520172119140625f, -0.771071970462799072265625f), float2(-0.0511999987065792083740234375f, 0.10751999914646148681640625f), float2(-1.24108803272247314453125f, 1.16735994815826416015625f), float2(-1.89952003955841064453125f, -0.0040959999896585941314697265625f), float2(0.662527978420257568359375f, 0.18124799430370330810546875f), float2(0.700416028499603271484375f, 0.2795520126819610595703125f), float2(0.431104004383087158203125f, 0.83046400547027587890625f), float2(-1.48275196552276611328125f, 2.14527988433837890625f), float2(2.42380809783935546875f, 0.54988801479339599609375f), float2(0.555007994174957275390625f, 1.52678394317626953125f) };
static const float _512[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

cbuffer CourseLights : register(b2)
{
    float4 _149_light_slots[89] : packoffset(c0);
};

cbuffer CourseMaterial : register(b3)
{
    float4 _379_material_slots[10] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 _486_pass_slots[12] : packoffset(c0);
};

Texture2DArray<float4> plshd00 : register(t3);
SamplerState plshd00_sampler : register(s10);
Texture2DArray<float4> plmask00 : register(t6);
SamplerState plmask00_sampler : register(s13);
Texture2DArray<float4> btx0 : register(t2);
SamplerState btx0_sampler : register(s9);
Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s7);
Texture2DArray<float4> tx1 : register(t1);
SamplerState tx1_sampler : register(s8);
Texture2DArray<float4> prjtx0 : register(t4);
SamplerState prjtx0_sampler : register(s11);
Texture2DArray<float4> prjtx1 : register(t5);
SamplerState prjtx1_sampler : register(s12);

static float3 v_normal;
static float3 v_world;
static float4 v_uv;
static uint2 v_layers;
static float4 v_tangent;
static float4 v_shadow;
static float4 v_masks[4];
static float4 v_projection0;
static float4 v_projection1;
static float4 out_color;
static float4 v_color;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_uv : TEXCOORD3;
    float4 v_color : TEXCOORD4;
    nointerpolation uint2 v_layers : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    float4 v_projection0 : TEXCOORD7;
    float4 v_projection1 : TEXCOORD8;
    float4 v_masks[4] : TEXCOORD9;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

bool light_space(float4 coords, out float2 uv, inout float depth)
{
    float3 p = coords.xyz / coords.w.xxx;
    uv = float2((p.x * 0.5f) + 0.5f, 0.5f - (p.y * 0.5f));
    depth = p.z;
    bool _113 = abs(p.x) < 1.0f;
    bool _120;
    if (_113)
    {
        _120 = abs(p.y) < 1.0f;
    }
    else
    {
        _120 = _113;
    }
    bool _125;
    if (_120)
    {
        _125 = depth > 0.0f;
    }
    else
    {
        _125 = _120;
    }
    bool _130;
    if (_125)
    {
        _130 = depth < 1.0f;
    }
    else
    {
        _130 = _125;
    }
    return _130;
}

float shadow_light(float4 coords)
{
    float4 param = coords;
    float2 param_1;
    float param_2;
    bool _141 = light_space(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _141;
    float2 texel = (1.0f / _149_light_slots[88].x).xx;
    float behind = 0.0f;
    for (int k = 0; k < 16; k++)
    {
        float stored = plshd00.SampleLevel(plshd00_sampler, float3(uv + (_231[k] * texel), 0.0f), 0.0f).x;
        behind += float(stored < depth);
    }
    float _255;
    if (inside)
    {
        _255 = behind / 16.0f;
    }
    else
    {
        _255 = 1.0f;
    }
    return _255;
}

float light_mask(float4 coords)
{
    float4 param = coords;
    float2 param_1;
    float param_2;
    bool _272 = light_space(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _272;
    float mask = plmask00.Sample(plmask00_sampler, float3(uv, 0.0f)).x;
    return inside ? mask : 0.0f;
}

float product(float a, float b)
{
    float _54;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _54 = 0.0f;
    }
    else
    {
        _54 = a * b;
    }
    return _54;
}

float3 product(float3 color, float factor)
{
    float param = color.x;
    float param_1 = factor;
    float param_2 = color.y;
    float param_3 = factor;
    float param_4 = color.z;
    float param_5 = factor;
    return float3(product(param, param_1), product(param_2, param_3), product(param_4, param_5));
}

float projector_reach(float4 coords, float4 projector, out float2 uv)
{
    float facing = dot(v_normal, projector.xyz);
    float fade = 1.0f - clamp(abs(projector.w - v_world.y) / 3.0f, 0.0f, 1.0f);
    float2 t = ((coords.xy / coords.w.xx) * 0.5f) + 0.5f.xx;
    uv = float2(t.x, 1.0f - t.y);
    bool _334 = (coords.z / coords.w) < 1.0f;
    bool _340;
    if (_334)
    {
        _340 = coords.z > 0.0f;
    }
    else
    {
        _340 = _334;
    }
    bool _346 = (_340 && (facing > 0.0f)) && (fade > 0.0f);
    bool _354;
    if (_346)
    {
        _354 = all(bool2(t.x > 0.0f.xx.x, t.y > 0.0f.xx.y));
    }
    else
    {
        _354 = _346;
    }
    bool _361;
    if (_354)
    {
        _361 = all(bool2(t.x < 1.0f.xx.x, t.y < 1.0f.xx.y));
    }
    else
    {
        _361 = _354;
    }
    bool reaches = _361;
    float _363;
    if (reaches)
    {
        _363 = facing * fade;
    }
    else
    {
        _363 = 0.0f;
    }
    return _363;
}

bool alpha_test_passes(float alpha)
{
    uint function = uint(_379_material_slots[7].x) & 7u;
    float reference = _379_material_slots[7].y;
    bool _395 = ((function & 1u) != 0u) && (alpha < reference);
    bool _406;
    if (!_395)
    {
        _406 = ((function & 2u) != 0u) && (alpha == reference);
    }
    else
    {
        _406 = _395;
    }
    bool _418;
    if (!_406)
    {
        _418 = ((function & 4u) != 0u) && (alpha > reference);
    }
    else
    {
        _418 = _406;
    }
    return _418;
}

void frag_main()
{
    float2 uv0 = v_uv.xy;
    float layer0 = float(v_layers.x);
    float4 bump = btx0.Sample(btx0_sampler, float3(uv0, 0.0f));
    float3 b = (bump.xyz * 2.0f) - 1.0f.xxx;
    float3 bitangent = cross(v_tangent.xyz, v_normal) * v_tangent.w;
    float3 normal = normalize(((v_tangent.xyz * b.x) + (bitangent * b.y)) + (v_normal * b.z)) * bump.w;
    float3 to_eye = normalize(_486_pass_slots[8].xyz - v_world);
    float3 reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    bool projected = _486_pass_slots[10].x != 0.0f;
    float through[4] = _512;
    if (projected)
    {
        float4 param = v_shadow;
        through[0] = shadow_light(param);
        for (int i = 0; i < 4; i++)
        {
            float4 param_1 = v_masks[i];
            through[i] *= light_mask(param_1);
        }
    }
    float3 diffuse = 0.0f.xxx;
    float3 highlight = 0.0f.xxx;
    float3 specular_color = _379_material_slots[4].xyz;
    float _632;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float4 light_color = _149_light_slots[42 + i_1];
        if (light_color.w <= 0.5f)
        {
            continue;
        }
        float3 to_light = _149_light_slots[3 + i_1].xyz - v_world;
        float distance2 = dot(to_light, to_light);
        float3 direction = to_light * rsqrt(distance2);
        float3 falloff = _149_light_slots[11 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _149_light_slots[27 + i_1];
        float cosine = dot(direction, _149_light_slots[19 + i_1].xyz);
        if (cosine > cone.x)
        {
            _632 = 1.0f;
        }
        else
        {
            _632 = (cosine - cone.y) * cone.z;
        }
        float spot = _632;
        if (spot <= 0.0f)
        {
            continue;
        }
        float param_2 = spot;
        float param_3 = attenuation;
        float param_4 = product(param_2, param_3);
        float param_5 = through[i_1];
        float strength = product(param_4, param_5);
        float3 param_6 = light_color.xyz;
        float param_7 = max(dot(normal, direction), 0.0f);
        float3 param_8 = product(param_6, param_7);
        float param_9 = strength;
        diffuse += product(param_8, param_9);
        float power = exp2(30.0f * log2(max(dot(reflection, direction), 9.9999997473787516355514526367188e-06f)));
        float3 param_10 = _149_light_slots[50 + i_1].xyz * specular_color;
        float param_11 = power;
        float3 param_12 = product(param_10, param_11);
        float param_13 = strength;
        highlight += product(param_12, param_13);
    }
    float3 shade = 1.0f.xxx;
    float2 tex_scale = _379_material_slots[5].xy;
    float4 base = tx0.Sample(tx0_sampler, float3(uv0, layer0));
    float3 color = base.xyz * tex_scale.x;
    float4 detail = tx1.Sample(tx1_sampler, float3(v_uv.zw, float(v_layers.y)));
    float3 detail_color = detail.xyz * tex_scale.y;
    color += (detail_color * detail.w);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    color += highlight;
    if (projected)
    {
        float4 param_14 = v_projection0;
        float4 param_15 = _149_light_slots[86];
        float2 param_16;
        float _781 = projector_reach(param_14, param_15, param_16);
        float2 uv_dark = param_16;
        float dark = _781;
        float4 param_17 = v_projection1;
        float4 param_18 = _149_light_slots[87];
        float2 param_19;
        float _793 = projector_reach(param_17, param_18, param_19);
        float2 uv_light = param_19;
        float light = _793;
        float4 dark_texel = prjtx0.SampleLevel(prjtx0_sampler, float3(uv_dark, 0.0f), 0.0f);
        float4 light_texel = prjtx1.SampleLevel(prjtx1_sampler, float3(uv_light, 0.0f), 0.0f);
        if (dark != 0.0f)
        {
            color -= (dot(dark_texel, 1.0f.xxxx) * dark).xxx;
        }
        float3 _832;
        if (light != 0.0f)
        {
            _832 = (light_texel.xyz * light) * 3.0f;
        }
        else
        {
            _832 = 0.0f.xxx;
        }
        float3 added = _832;
        color = max(color + added, 0.0f.xxx);
    }
    float param_20 = alpha;
    if (!alpha_test_passes(param_20))
    {
        discard;
    }
    out_color = float4(color, alpha) * _486_pass_slots[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_world = stage_input.v_world;
    v_uv = stage_input.v_uv;
    v_layers = stage_input.v_layers;
    v_tangent = stage_input.v_tangent;
    v_shadow = stage_input.v_shadow;
    v_masks = stage_input.v_masks;
    v_projection0 = stage_input.v_projection0;
    v_projection1 = stage_input.v_projection1;
    v_color = stage_input.v_color;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_lit_projected_bump_ps_1[] = R"hlsl(static const float2 _231[16] = { float2(0.460799992084503173828125f, -2.40332794189453125f), float2(-0.708607971668243408203125f, -0.88883197307586669921875f), float2(1.92511999607086181640625f, -1.63020801544189453125f), float2(0.791552007198333740234375f, -2.0910079479217529296875f), float2(-0.9369599819183349609375f, -0.4352000057697296142578125f), float2(-1.23699200153350830078125f, -1.2267520427703857421875f), float2(1.7602560520172119140625f, -0.771071970462799072265625f), float2(-0.0511999987065792083740234375f, 0.10751999914646148681640625f), float2(-1.24108803272247314453125f, 1.16735994815826416015625f), float2(-1.89952003955841064453125f, -0.0040959999896585941314697265625f), float2(0.662527978420257568359375f, 0.18124799430370330810546875f), float2(0.700416028499603271484375f, 0.2795520126819610595703125f), float2(0.431104004383087158203125f, 0.83046400547027587890625f), float2(-1.48275196552276611328125f, 2.14527988433837890625f), float2(2.42380809783935546875f, 0.54988801479339599609375f), float2(0.555007994174957275390625f, 1.52678394317626953125f) };
static const float _512[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

cbuffer CourseLights : register(b2)
{
    float4 _149_light_slots[89] : packoffset(c0);
};

cbuffer CourseMaterial : register(b3)
{
    float4 _379_material_slots[10] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 _486_pass_slots[12] : packoffset(c0);
};

Texture2DArray<float4> plshd00 : register(t3);
SamplerState plshd00_sampler : register(s10);
Texture2DArray<float4> plmask00 : register(t6);
SamplerState plmask00_sampler : register(s13);
Texture2DArray<float4> btx0 : register(t2);
SamplerState btx0_sampler : register(s9);
Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s7);
Texture2DArray<float4> tx1 : register(t1);
SamplerState tx1_sampler : register(s8);
Texture2DArray<float4> prjtx0 : register(t4);
SamplerState prjtx0_sampler : register(s11);
Texture2DArray<float4> prjtx1 : register(t5);
SamplerState prjtx1_sampler : register(s12);

static float3 v_normal;
static float3 v_world;
static float4 v_uv;
static uint2 v_layers;
static float4 v_tangent;
static float4 v_shadow;
static float4 v_masks[4];
static float4 v_projection0;
static float4 v_projection1;
static float4 out_color;
static float4 v_color;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_uv : TEXCOORD3;
    float4 v_color : TEXCOORD4;
    nointerpolation uint2 v_layers : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    float4 v_projection0 : TEXCOORD7;
    float4 v_projection1 : TEXCOORD8;
    float4 v_masks[4] : TEXCOORD9;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

bool light_space(float4 coords, out float2 uv, inout float depth)
{
    float3 p = coords.xyz / coords.w.xxx;
    uv = float2((p.x * 0.5f) + 0.5f, 0.5f - (p.y * 0.5f));
    depth = p.z;
    bool _113 = abs(p.x) < 1.0f;
    bool _120;
    if (_113)
    {
        _120 = abs(p.y) < 1.0f;
    }
    else
    {
        _120 = _113;
    }
    bool _125;
    if (_120)
    {
        _125 = depth > 0.0f;
    }
    else
    {
        _125 = _120;
    }
    bool _130;
    if (_125)
    {
        _130 = depth < 1.0f;
    }
    else
    {
        _130 = _125;
    }
    return _130;
}

float shadow_light(float4 coords)
{
    float4 param = coords;
    float2 param_1;
    float param_2;
    bool _141 = light_space(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _141;
    float2 texel = (1.0f / _149_light_slots[88].x).xx;
    float behind = 0.0f;
    for (int k = 0; k < 16; k++)
    {
        float stored = plshd00.SampleLevel(plshd00_sampler, float3(uv + (_231[k] * texel), 0.0f), 0.0f).x;
        behind += float(stored < depth);
    }
    float _255;
    if (inside)
    {
        _255 = behind / 16.0f;
    }
    else
    {
        _255 = 1.0f;
    }
    return _255;
}

float light_mask(float4 coords)
{
    float4 param = coords;
    float2 param_1;
    float param_2;
    bool _272 = light_space(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _272;
    float mask = plmask00.Sample(plmask00_sampler, float3(uv, 0.0f)).x;
    return inside ? mask : 0.0f;
}

float product(float a, float b)
{
    float _54;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _54 = 0.0f;
    }
    else
    {
        _54 = a * b;
    }
    return _54;
}

float3 product(float3 color, float factor)
{
    float param = color.x;
    float param_1 = factor;
    float param_2 = color.y;
    float param_3 = factor;
    float param_4 = color.z;
    float param_5 = factor;
    return float3(product(param, param_1), product(param_2, param_3), product(param_4, param_5));
}

float projector_reach(float4 coords, float4 projector, out float2 uv)
{
    float facing = dot(v_normal, projector.xyz);
    float fade = 1.0f - clamp(abs(projector.w - v_world.y) / 3.0f, 0.0f, 1.0f);
    float2 t = ((coords.xy / coords.w.xx) * 0.5f) + 0.5f.xx;
    uv = float2(t.x, 1.0f - t.y);
    bool _334 = (coords.z / coords.w) < 1.0f;
    bool _340;
    if (_334)
    {
        _340 = coords.z > 0.0f;
    }
    else
    {
        _340 = _334;
    }
    bool _346 = (_340 && (facing > 0.0f)) && (fade > 0.0f);
    bool _354;
    if (_346)
    {
        _354 = all(bool2(t.x > 0.0f.xx.x, t.y > 0.0f.xx.y));
    }
    else
    {
        _354 = _346;
    }
    bool _361;
    if (_354)
    {
        _361 = all(bool2(t.x < 1.0f.xx.x, t.y < 1.0f.xx.y));
    }
    else
    {
        _361 = _354;
    }
    bool reaches = _361;
    float _363;
    if (reaches)
    {
        _363 = facing * fade;
    }
    else
    {
        _363 = 0.0f;
    }
    return _363;
}

bool alpha_test_passes(float alpha)
{
    uint function = uint(_379_material_slots[7].x) & 7u;
    float reference = _379_material_slots[7].y;
    bool _395 = ((function & 1u) != 0u) && (alpha < reference);
    bool _406;
    if (!_395)
    {
        _406 = ((function & 2u) != 0u) && (alpha == reference);
    }
    else
    {
        _406 = _395;
    }
    bool _418;
    if (!_406)
    {
        _418 = ((function & 4u) != 0u) && (alpha > reference);
    }
    else
    {
        _418 = _406;
    }
    return _418;
}

void frag_main()
{
    float2 uv0 = v_uv.xy;
    float layer0 = float(v_layers.x);
    float4 bump = btx0.Sample(btx0_sampler, float3(uv0, 0.0f));
    float3 b = (bump.xyz * 2.0f) - 1.0f.xxx;
    float3 bitangent = cross(v_tangent.xyz, v_normal) * v_tangent.w;
    float3 normal = normalize(((v_tangent.xyz * b.x) + (bitangent * b.y)) + (v_normal * b.z)) * bump.w;
    float3 to_eye = normalize(_486_pass_slots[8].xyz - v_world);
    float3 reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    bool projected = _486_pass_slots[10].x != 0.0f;
    float through[4] = _512;
    if (projected)
    {
        float4 param = v_shadow;
        through[0] = shadow_light(param);
        for (int i = 0; i < 4; i++)
        {
            float4 param_1 = v_masks[i];
            through[i] *= light_mask(param_1);
        }
    }
    float3 diffuse = 0.0f.xxx;
    float3 highlight = 0.0f.xxx;
    float3 specular_color = _379_material_slots[4].xyz;
    float _632;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float4 light_color = _149_light_slots[42 + i_1];
        if (light_color.w <= 0.5f)
        {
            continue;
        }
        float3 to_light = _149_light_slots[3 + i_1].xyz - v_world;
        float distance2 = dot(to_light, to_light);
        float3 direction = to_light * rsqrt(distance2);
        float3 falloff = _149_light_slots[11 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _149_light_slots[27 + i_1];
        float cosine = dot(direction, _149_light_slots[19 + i_1].xyz);
        if (cosine > cone.x)
        {
            _632 = 1.0f;
        }
        else
        {
            _632 = (cosine - cone.y) * cone.z;
        }
        float spot = _632;
        if (spot <= 0.0f)
        {
            continue;
        }
        float param_2 = spot;
        float param_3 = attenuation;
        float param_4 = product(param_2, param_3);
        float param_5 = through[i_1];
        float strength = product(param_4, param_5);
        float3 param_6 = light_color.xyz;
        float param_7 = max(dot(normal, direction), 0.0f);
        float3 param_8 = product(param_6, param_7);
        float param_9 = strength;
        diffuse += product(param_8, param_9);
        float power = exp2(30.0f * log2(max(dot(reflection, direction), 9.9999997473787516355514526367188e-06f)));
        float3 param_10 = _149_light_slots[50 + i_1].xyz * specular_color;
        float param_11 = power;
        float3 param_12 = product(param_10, param_11);
        float param_13 = strength;
        highlight += product(param_12, param_13);
    }
    float3 shade = 1.0f.xxx;
    float2 tex_scale = _379_material_slots[5].xy;
    float4 base = tx0.Sample(tx0_sampler, float3(uv0, layer0));
    float3 color = base.xyz * tex_scale.x;
    float4 detail = tx1.Sample(tx1_sampler, float3(v_uv.zw, float(v_layers.y)));
    float3 detail_color = detail.xyz * tex_scale.y;
    color = lerp(color, detail_color, detail.w.xxx);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    color += highlight;
    if (projected)
    {
        float4 param_14 = v_projection0;
        float4 param_15 = _149_light_slots[86];
        float2 param_16;
        float _781 = projector_reach(param_14, param_15, param_16);
        float2 uv_dark = param_16;
        float dark = _781;
        float4 param_17 = v_projection1;
        float4 param_18 = _149_light_slots[87];
        float2 param_19;
        float _793 = projector_reach(param_17, param_18, param_19);
        float2 uv_light = param_19;
        float light = _793;
        float4 dark_texel = prjtx0.SampleLevel(prjtx0_sampler, float3(uv_dark, 0.0f), 0.0f);
        float4 light_texel = prjtx1.SampleLevel(prjtx1_sampler, float3(uv_light, 0.0f), 0.0f);
        if (dark != 0.0f)
        {
            color -= (dot(dark_texel, 1.0f.xxxx) * dark).xxx;
        }
        float3 _832;
        if (light != 0.0f)
        {
            _832 = (light_texel.xyz * light) * 3.0f;
        }
        else
        {
            _832 = 0.0f.xxx;
        }
        float3 added = _832;
        color = max(color + added, 0.0f.xxx);
    }
    float param_20 = alpha;
    if (!alpha_test_passes(param_20))
    {
        discard;
    }
    out_color = float4(color, alpha) * _486_pass_slots[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_world = stage_input.v_world;
    v_uv = stage_input.v_uv;
    v_layers = stage_input.v_layers;
    v_tangent = stage_input.v_tangent;
    v_shadow = stage_input.v_shadow;
    v_masks = stage_input.v_masks;
    v_projection0 = stage_input.v_projection0;
    v_projection1 = stage_input.v_projection1;
    v_color = stage_input.v_color;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_lit_projected_bump_ps_2[] = R"hlsl(static const float2 _231[16] = { float2(0.460799992084503173828125f, -2.40332794189453125f), float2(-0.708607971668243408203125f, -0.88883197307586669921875f), float2(1.92511999607086181640625f, -1.63020801544189453125f), float2(0.791552007198333740234375f, -2.0910079479217529296875f), float2(-0.9369599819183349609375f, -0.4352000057697296142578125f), float2(-1.23699200153350830078125f, -1.2267520427703857421875f), float2(1.7602560520172119140625f, -0.771071970462799072265625f), float2(-0.0511999987065792083740234375f, 0.10751999914646148681640625f), float2(-1.24108803272247314453125f, 1.16735994815826416015625f), float2(-1.89952003955841064453125f, -0.0040959999896585941314697265625f), float2(0.662527978420257568359375f, 0.18124799430370330810546875f), float2(0.700416028499603271484375f, 0.2795520126819610595703125f), float2(0.431104004383087158203125f, 0.83046400547027587890625f), float2(-1.48275196552276611328125f, 2.14527988433837890625f), float2(2.42380809783935546875f, 0.54988801479339599609375f), float2(0.555007994174957275390625f, 1.52678394317626953125f) };
static const float _512[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

cbuffer CourseLights : register(b2)
{
    float4 _149_light_slots[89] : packoffset(c0);
};

cbuffer CourseMaterial : register(b3)
{
    float4 _379_material_slots[10] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 _486_pass_slots[12] : packoffset(c0);
};

Texture2DArray<float4> plshd00 : register(t3);
SamplerState plshd00_sampler : register(s10);
Texture2DArray<float4> plmask00 : register(t6);
SamplerState plmask00_sampler : register(s13);
Texture2DArray<float4> btx0 : register(t2);
SamplerState btx0_sampler : register(s9);
Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s7);
Texture2DArray<float4> tx1 : register(t1);
SamplerState tx1_sampler : register(s8);
Texture2DArray<float4> prjtx0 : register(t4);
SamplerState prjtx0_sampler : register(s11);
Texture2DArray<float4> prjtx1 : register(t5);
SamplerState prjtx1_sampler : register(s12);

static float3 v_normal;
static float3 v_world;
static float4 v_uv;
static uint2 v_layers;
static float4 v_tangent;
static float4 v_shadow;
static float4 v_masks[4];
static float4 v_color;
static float4 v_projection0;
static float4 v_projection1;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_uv : TEXCOORD3;
    float4 v_color : TEXCOORD4;
    nointerpolation uint2 v_layers : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    float4 v_projection0 : TEXCOORD7;
    float4 v_projection1 : TEXCOORD8;
    float4 v_masks[4] : TEXCOORD9;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

bool light_space(float4 coords, out float2 uv, inout float depth)
{
    float3 p = coords.xyz / coords.w.xxx;
    uv = float2((p.x * 0.5f) + 0.5f, 0.5f - (p.y * 0.5f));
    depth = p.z;
    bool _113 = abs(p.x) < 1.0f;
    bool _120;
    if (_113)
    {
        _120 = abs(p.y) < 1.0f;
    }
    else
    {
        _120 = _113;
    }
    bool _125;
    if (_120)
    {
        _125 = depth > 0.0f;
    }
    else
    {
        _125 = _120;
    }
    bool _130;
    if (_125)
    {
        _130 = depth < 1.0f;
    }
    else
    {
        _130 = _125;
    }
    return _130;
}

float shadow_light(float4 coords)
{
    float4 param = coords;
    float2 param_1;
    float param_2;
    bool _141 = light_space(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _141;
    float2 texel = (1.0f / _149_light_slots[88].x).xx;
    float behind = 0.0f;
    for (int k = 0; k < 16; k++)
    {
        float stored = plshd00.SampleLevel(plshd00_sampler, float3(uv + (_231[k] * texel), 0.0f), 0.0f).x;
        behind += float(stored < depth);
    }
    float _255;
    if (inside)
    {
        _255 = behind / 16.0f;
    }
    else
    {
        _255 = 1.0f;
    }
    return _255;
}

float light_mask(float4 coords)
{
    float4 param = coords;
    float2 param_1;
    float param_2;
    bool _272 = light_space(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _272;
    float mask = plmask00.Sample(plmask00_sampler, float3(uv, 0.0f)).x;
    return inside ? mask : 0.0f;
}

float product(float a, float b)
{
    float _54;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _54 = 0.0f;
    }
    else
    {
        _54 = a * b;
    }
    return _54;
}

float3 product(float3 color, float factor)
{
    float param = color.x;
    float param_1 = factor;
    float param_2 = color.y;
    float param_3 = factor;
    float param_4 = color.z;
    float param_5 = factor;
    return float3(product(param, param_1), product(param_2, param_3), product(param_4, param_5));
}

float projector_reach(float4 coords, float4 projector, out float2 uv)
{
    float facing = dot(v_normal, projector.xyz);
    float fade = 1.0f - clamp(abs(projector.w - v_world.y) / 3.0f, 0.0f, 1.0f);
    float2 t = ((coords.xy / coords.w.xx) * 0.5f) + 0.5f.xx;
    uv = float2(t.x, 1.0f - t.y);
    bool _334 = (coords.z / coords.w) < 1.0f;
    bool _340;
    if (_334)
    {
        _340 = coords.z > 0.0f;
    }
    else
    {
        _340 = _334;
    }
    bool _346 = (_340 && (facing > 0.0f)) && (fade > 0.0f);
    bool _354;
    if (_346)
    {
        _354 = all(bool2(t.x > 0.0f.xx.x, t.y > 0.0f.xx.y));
    }
    else
    {
        _354 = _346;
    }
    bool _361;
    if (_354)
    {
        _361 = all(bool2(t.x < 1.0f.xx.x, t.y < 1.0f.xx.y));
    }
    else
    {
        _361 = _354;
    }
    bool reaches = _361;
    float _363;
    if (reaches)
    {
        _363 = facing * fade;
    }
    else
    {
        _363 = 0.0f;
    }
    return _363;
}

bool alpha_test_passes(float alpha)
{
    uint function = uint(_379_material_slots[7].x) & 7u;
    float reference = _379_material_slots[7].y;
    bool _395 = ((function & 1u) != 0u) && (alpha < reference);
    bool _406;
    if (!_395)
    {
        _406 = ((function & 2u) != 0u) && (alpha == reference);
    }
    else
    {
        _406 = _395;
    }
    bool _418;
    if (!_406)
    {
        _418 = ((function & 4u) != 0u) && (alpha > reference);
    }
    else
    {
        _418 = _406;
    }
    return _418;
}

void frag_main()
{
    float2 uv0 = v_uv.xy;
    float layer0 = float(v_layers.x);
    float4 bump = btx0.Sample(btx0_sampler, float3(uv0, 0.0f));
    float3 b = (bump.xyz * 2.0f) - 1.0f.xxx;
    float3 bitangent = cross(v_tangent.xyz, v_normal) * v_tangent.w;
    float3 normal = normalize(((v_tangent.xyz * b.x) + (bitangent * b.y)) + (v_normal * b.z)) * bump.w;
    float3 to_eye = normalize(_486_pass_slots[8].xyz - v_world);
    float3 reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    bool projected = _486_pass_slots[10].x != 0.0f;
    float through[4] = _512;
    if (projected)
    {
        float4 param = v_shadow;
        through[0] = shadow_light(param);
        for (int i = 0; i < 4; i++)
        {
            float4 param_1 = v_masks[i];
            through[i] *= light_mask(param_1);
        }
    }
    float3 diffuse = 0.0f.xxx;
    float3 highlight = 0.0f.xxx;
    float3 specular_color = _379_material_slots[4].xyz;
    float _632;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float4 light_color = _149_light_slots[42 + i_1];
        if (light_color.w <= 0.5f)
        {
            continue;
        }
        float3 to_light = _149_light_slots[3 + i_1].xyz - v_world;
        float distance2 = dot(to_light, to_light);
        float3 direction = to_light * rsqrt(distance2);
        float3 falloff = _149_light_slots[11 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _149_light_slots[27 + i_1];
        float cosine = dot(direction, _149_light_slots[19 + i_1].xyz);
        if (cosine > cone.x)
        {
            _632 = 1.0f;
        }
        else
        {
            _632 = (cosine - cone.y) * cone.z;
        }
        float spot = _632;
        if (spot <= 0.0f)
        {
            continue;
        }
        float param_2 = spot;
        float param_3 = attenuation;
        float param_4 = product(param_2, param_3);
        float param_5 = through[i_1];
        float strength = product(param_4, param_5);
        float3 param_6 = light_color.xyz;
        float param_7 = max(dot(normal, direction), 0.0f);
        float3 param_8 = product(param_6, param_7);
        float param_9 = strength;
        diffuse += product(param_8, param_9);
        float power = exp2(30.0f * log2(max(dot(reflection, direction), 9.9999997473787516355514526367188e-06f)));
        float3 param_10 = _149_light_slots[50 + i_1].xyz * specular_color;
        float param_11 = power;
        float3 param_12 = product(param_10, param_11);
        float param_13 = strength;
        highlight += product(param_12, param_13);
    }
    float3 shade = v_color.xyz + diffuse;
    float2 tex_scale = _379_material_slots[5].xy;
    float4 base = tx0.Sample(tx0_sampler, float3(uv0, layer0));
    float3 color = base.xyz * tex_scale.x;
    color *= shade;
    float4 detail = tx1.Sample(tx1_sampler, float3(v_uv.zw, float(v_layers.y)));
    float3 detail_color = detail.xyz * tex_scale.y;
    color += (detail_color * detail.w);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    color += highlight;
    if (projected)
    {
        float4 param_14 = v_projection0;
        float4 param_15 = _149_light_slots[86];
        float2 param_16;
        float _788 = projector_reach(param_14, param_15, param_16);
        float2 uv_dark = param_16;
        float dark = _788;
        float4 param_17 = v_projection1;
        float4 param_18 = _149_light_slots[87];
        float2 param_19;
        float _800 = projector_reach(param_17, param_18, param_19);
        float2 uv_light = param_19;
        float light = _800;
        float4 dark_texel = prjtx0.SampleLevel(prjtx0_sampler, float3(uv_dark, 0.0f), 0.0f);
        float4 light_texel = prjtx1.SampleLevel(prjtx1_sampler, float3(uv_light, 0.0f), 0.0f);
        if (dark != 0.0f)
        {
            color -= (dot(dark_texel, 1.0f.xxxx) * dark).xxx;
        }
        float3 _839;
        if (light != 0.0f)
        {
            _839 = (light_texel.xyz * light) * 3.0f;
        }
        else
        {
            _839 = 0.0f.xxx;
        }
        float3 added = _839;
        color = max(color + added, 0.0f.xxx);
    }
    float param_20 = alpha;
    if (!alpha_test_passes(param_20))
    {
        discard;
    }
    out_color = float4(color, alpha) * _486_pass_slots[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_world = stage_input.v_world;
    v_uv = stage_input.v_uv;
    v_layers = stage_input.v_layers;
    v_tangent = stage_input.v_tangent;
    v_shadow = stage_input.v_shadow;
    v_masks = stage_input.v_masks;
    v_color = stage_input.v_color;
    v_projection0 = stage_input.v_projection0;
    v_projection1 = stage_input.v_projection1;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_lit_projected_bump_ps_3[] = R"hlsl(static const float2 _231[16] = { float2(0.460799992084503173828125f, -2.40332794189453125f), float2(-0.708607971668243408203125f, -0.88883197307586669921875f), float2(1.92511999607086181640625f, -1.63020801544189453125f), float2(0.791552007198333740234375f, -2.0910079479217529296875f), float2(-0.9369599819183349609375f, -0.4352000057697296142578125f), float2(-1.23699200153350830078125f, -1.2267520427703857421875f), float2(1.7602560520172119140625f, -0.771071970462799072265625f), float2(-0.0511999987065792083740234375f, 0.10751999914646148681640625f), float2(-1.24108803272247314453125f, 1.16735994815826416015625f), float2(-1.89952003955841064453125f, -0.0040959999896585941314697265625f), float2(0.662527978420257568359375f, 0.18124799430370330810546875f), float2(0.700416028499603271484375f, 0.2795520126819610595703125f), float2(0.431104004383087158203125f, 0.83046400547027587890625f), float2(-1.48275196552276611328125f, 2.14527988433837890625f), float2(2.42380809783935546875f, 0.54988801479339599609375f), float2(0.555007994174957275390625f, 1.52678394317626953125f) };
static const float _512[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

cbuffer CourseLights : register(b2)
{
    float4 _149_light_slots[89] : packoffset(c0);
};

cbuffer CourseMaterial : register(b3)
{
    float4 _379_material_slots[10] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 _486_pass_slots[12] : packoffset(c0);
};

Texture2DArray<float4> plshd00 : register(t3);
SamplerState plshd00_sampler : register(s10);
Texture2DArray<float4> plmask00 : register(t6);
SamplerState plmask00_sampler : register(s13);
Texture2DArray<float4> btx0 : register(t2);
SamplerState btx0_sampler : register(s9);
Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s7);
Texture2DArray<float4> tx1 : register(t1);
SamplerState tx1_sampler : register(s8);
Texture2DArray<float4> prjtx0 : register(t4);
SamplerState prjtx0_sampler : register(s11);
Texture2DArray<float4> prjtx1 : register(t5);
SamplerState prjtx1_sampler : register(s12);

static float3 v_normal;
static float3 v_world;
static float4 v_uv;
static uint2 v_layers;
static float4 v_tangent;
static float4 v_shadow;
static float4 v_masks[4];
static float4 v_color;
static float4 v_projection0;
static float4 v_projection1;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_uv : TEXCOORD3;
    float4 v_color : TEXCOORD4;
    nointerpolation uint2 v_layers : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    float4 v_projection0 : TEXCOORD7;
    float4 v_projection1 : TEXCOORD8;
    float4 v_masks[4] : TEXCOORD9;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

bool light_space(float4 coords, out float2 uv, inout float depth)
{
    float3 p = coords.xyz / coords.w.xxx;
    uv = float2((p.x * 0.5f) + 0.5f, 0.5f - (p.y * 0.5f));
    depth = p.z;
    bool _113 = abs(p.x) < 1.0f;
    bool _120;
    if (_113)
    {
        _120 = abs(p.y) < 1.0f;
    }
    else
    {
        _120 = _113;
    }
    bool _125;
    if (_120)
    {
        _125 = depth > 0.0f;
    }
    else
    {
        _125 = _120;
    }
    bool _130;
    if (_125)
    {
        _130 = depth < 1.0f;
    }
    else
    {
        _130 = _125;
    }
    return _130;
}

float shadow_light(float4 coords)
{
    float4 param = coords;
    float2 param_1;
    float param_2;
    bool _141 = light_space(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _141;
    float2 texel = (1.0f / _149_light_slots[88].x).xx;
    float behind = 0.0f;
    for (int k = 0; k < 16; k++)
    {
        float stored = plshd00.SampleLevel(plshd00_sampler, float3(uv + (_231[k] * texel), 0.0f), 0.0f).x;
        behind += float(stored < depth);
    }
    float _255;
    if (inside)
    {
        _255 = behind / 16.0f;
    }
    else
    {
        _255 = 1.0f;
    }
    return _255;
}

float light_mask(float4 coords)
{
    float4 param = coords;
    float2 param_1;
    float param_2;
    bool _272 = light_space(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _272;
    float mask = plmask00.Sample(plmask00_sampler, float3(uv, 0.0f)).x;
    return inside ? mask : 0.0f;
}

float product(float a, float b)
{
    float _54;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _54 = 0.0f;
    }
    else
    {
        _54 = a * b;
    }
    return _54;
}

float3 product(float3 color, float factor)
{
    float param = color.x;
    float param_1 = factor;
    float param_2 = color.y;
    float param_3 = factor;
    float param_4 = color.z;
    float param_5 = factor;
    return float3(product(param, param_1), product(param_2, param_3), product(param_4, param_5));
}

float projector_reach(float4 coords, float4 projector, out float2 uv)
{
    float facing = dot(v_normal, projector.xyz);
    float fade = 1.0f - clamp(abs(projector.w - v_world.y) / 3.0f, 0.0f, 1.0f);
    float2 t = ((coords.xy / coords.w.xx) * 0.5f) + 0.5f.xx;
    uv = float2(t.x, 1.0f - t.y);
    bool _334 = (coords.z / coords.w) < 1.0f;
    bool _340;
    if (_334)
    {
        _340 = coords.z > 0.0f;
    }
    else
    {
        _340 = _334;
    }
    bool _346 = (_340 && (facing > 0.0f)) && (fade > 0.0f);
    bool _354;
    if (_346)
    {
        _354 = all(bool2(t.x > 0.0f.xx.x, t.y > 0.0f.xx.y));
    }
    else
    {
        _354 = _346;
    }
    bool _361;
    if (_354)
    {
        _361 = all(bool2(t.x < 1.0f.xx.x, t.y < 1.0f.xx.y));
    }
    else
    {
        _361 = _354;
    }
    bool reaches = _361;
    float _363;
    if (reaches)
    {
        _363 = facing * fade;
    }
    else
    {
        _363 = 0.0f;
    }
    return _363;
}

bool alpha_test_passes(float alpha)
{
    uint function = uint(_379_material_slots[7].x) & 7u;
    float reference = _379_material_slots[7].y;
    bool _395 = ((function & 1u) != 0u) && (alpha < reference);
    bool _406;
    if (!_395)
    {
        _406 = ((function & 2u) != 0u) && (alpha == reference);
    }
    else
    {
        _406 = _395;
    }
    bool _418;
    if (!_406)
    {
        _418 = ((function & 4u) != 0u) && (alpha > reference);
    }
    else
    {
        _418 = _406;
    }
    return _418;
}

void frag_main()
{
    float2 uv0 = v_uv.xy;
    float layer0 = float(v_layers.x);
    float4 bump = btx0.Sample(btx0_sampler, float3(uv0, 0.0f));
    float3 b = (bump.xyz * 2.0f) - 1.0f.xxx;
    float3 bitangent = cross(v_tangent.xyz, v_normal) * v_tangent.w;
    float3 normal = normalize(((v_tangent.xyz * b.x) + (bitangent * b.y)) + (v_normal * b.z)) * bump.w;
    float3 to_eye = normalize(_486_pass_slots[8].xyz - v_world);
    float3 reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    bool projected = _486_pass_slots[10].x != 0.0f;
    float through[4] = _512;
    if (projected)
    {
        float4 param = v_shadow;
        through[0] = shadow_light(param);
        for (int i = 0; i < 4; i++)
        {
            float4 param_1 = v_masks[i];
            through[i] *= light_mask(param_1);
        }
    }
    float3 diffuse = 0.0f.xxx;
    float3 highlight = 0.0f.xxx;
    float3 specular_color = _379_material_slots[4].xyz;
    float _632;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float4 light_color = _149_light_slots[42 + i_1];
        if (light_color.w <= 0.5f)
        {
            continue;
        }
        float3 to_light = _149_light_slots[3 + i_1].xyz - v_world;
        float distance2 = dot(to_light, to_light);
        float3 direction = to_light * rsqrt(distance2);
        float3 falloff = _149_light_slots[11 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _149_light_slots[27 + i_1];
        float cosine = dot(direction, _149_light_slots[19 + i_1].xyz);
        if (cosine > cone.x)
        {
            _632 = 1.0f;
        }
        else
        {
            _632 = (cosine - cone.y) * cone.z;
        }
        float spot = _632;
        if (spot <= 0.0f)
        {
            continue;
        }
        float param_2 = spot;
        float param_3 = attenuation;
        float param_4 = product(param_2, param_3);
        float param_5 = through[i_1];
        float strength = product(param_4, param_5);
        float3 param_6 = light_color.xyz;
        float param_7 = max(dot(normal, direction), 0.0f);
        float3 param_8 = product(param_6, param_7);
        float param_9 = strength;
        diffuse += product(param_8, param_9);
        float power = exp2(30.0f * log2(max(dot(reflection, direction), 9.9999997473787516355514526367188e-06f)));
        float3 param_10 = _149_light_slots[50 + i_1].xyz * specular_color;
        float param_11 = power;
        float3 param_12 = product(param_10, param_11);
        float param_13 = strength;
        highlight += product(param_12, param_13);
    }
    float3 shade = v_color.xyz + diffuse;
    float2 tex_scale = _379_material_slots[5].xy;
    float4 base = tx0.Sample(tx0_sampler, float3(uv0, layer0));
    float3 color = base.xyz * tex_scale.x;
    float4 detail = tx1.Sample(tx1_sampler, float3(v_uv.zw, float(v_layers.y)));
    float3 detail_color = detail.xyz * tex_scale.y;
    detail_color *= shade;
    color = lerp(color, detail_color, detail.w.xxx);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    color += highlight;
    if (projected)
    {
        float4 param_14 = v_projection0;
        float4 param_15 = _149_light_slots[86];
        float2 param_16;
        float _788 = projector_reach(param_14, param_15, param_16);
        float2 uv_dark = param_16;
        float dark = _788;
        float4 param_17 = v_projection1;
        float4 param_18 = _149_light_slots[87];
        float2 param_19;
        float _800 = projector_reach(param_17, param_18, param_19);
        float2 uv_light = param_19;
        float light = _800;
        float4 dark_texel = prjtx0.SampleLevel(prjtx0_sampler, float3(uv_dark, 0.0f), 0.0f);
        float4 light_texel = prjtx1.SampleLevel(prjtx1_sampler, float3(uv_light, 0.0f), 0.0f);
        if (dark != 0.0f)
        {
            color -= (dot(dark_texel, 1.0f.xxxx) * dark).xxx;
        }
        float3 _839;
        if (light != 0.0f)
        {
            _839 = (light_texel.xyz * light) * 3.0f;
        }
        else
        {
            _839 = 0.0f.xxx;
        }
        float3 added = _839;
        color = max(color + added, 0.0f.xxx);
    }
    float param_20 = alpha;
    if (!alpha_test_passes(param_20))
    {
        discard;
    }
    out_color = float4(color, alpha) * _486_pass_slots[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_world = stage_input.v_world;
    v_uv = stage_input.v_uv;
    v_layers = stage_input.v_layers;
    v_tangent = stage_input.v_tangent;
    v_shadow = stage_input.v_shadow;
    v_masks = stage_input.v_masks;
    v_color = stage_input.v_color;
    v_projection0 = stage_input.v_projection0;
    v_projection1 = stage_input.v_projection1;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_lit_projected_bump_ps_4[] = R"hlsl(static const float2 _231[16] = { float2(0.460799992084503173828125f, -2.40332794189453125f), float2(-0.708607971668243408203125f, -0.88883197307586669921875f), float2(1.92511999607086181640625f, -1.63020801544189453125f), float2(0.791552007198333740234375f, -2.0910079479217529296875f), float2(-0.9369599819183349609375f, -0.4352000057697296142578125f), float2(-1.23699200153350830078125f, -1.2267520427703857421875f), float2(1.7602560520172119140625f, -0.771071970462799072265625f), float2(-0.0511999987065792083740234375f, 0.10751999914646148681640625f), float2(-1.24108803272247314453125f, 1.16735994815826416015625f), float2(-1.89952003955841064453125f, -0.0040959999896585941314697265625f), float2(0.662527978420257568359375f, 0.18124799430370330810546875f), float2(0.700416028499603271484375f, 0.2795520126819610595703125f), float2(0.431104004383087158203125f, 0.83046400547027587890625f), float2(-1.48275196552276611328125f, 2.14527988433837890625f), float2(2.42380809783935546875f, 0.54988801479339599609375f), float2(0.555007994174957275390625f, 1.52678394317626953125f) };
static const float _515[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

cbuffer CourseLights : register(b2)
{
    float4 _149_light_slots[89] : packoffset(c0);
};

cbuffer CourseMaterial : register(b3)
{
    float4 _379_material_slots[10] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 _489_pass_slots[12] : packoffset(c0);
};

Texture2DArray<float4> plshd00 : register(t2);
SamplerState plshd00_sampler : register(s8);
Texture2DArray<float4> plmask00 : register(t5);
SamplerState plmask00_sampler : register(s11);
Texture2DArray<float4> btx0 : register(t1);
SamplerState btx0_sampler : register(s7);
Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s6);
Texture2DArray<float4> prjtx0 : register(t3);
SamplerState prjtx0_sampler : register(s9);
Texture2DArray<float4> prjtx1 : register(t4);
SamplerState prjtx1_sampler : register(s10);

static float3 v_normal;
static float3 v_world;
static float4 v_uv;
static uint2 v_layers;
static float4 v_tangent;
static float4 v_shadow;
static float4 v_masks[4];
static float4 v_color;
static float4 v_projection0;
static float4 v_projection1;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_uv : TEXCOORD3;
    float4 v_color : TEXCOORD4;
    nointerpolation uint2 v_layers : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    float4 v_projection0 : TEXCOORD7;
    float4 v_projection1 : TEXCOORD8;
    float4 v_masks[4] : TEXCOORD9;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

bool light_space(float4 coords, out float2 uv, inout float depth)
{
    float3 p = coords.xyz / coords.w.xxx;
    uv = float2((p.x * 0.5f) + 0.5f, 0.5f - (p.y * 0.5f));
    depth = p.z;
    bool _113 = abs(p.x) < 1.0f;
    bool _120;
    if (_113)
    {
        _120 = abs(p.y) < 1.0f;
    }
    else
    {
        _120 = _113;
    }
    bool _125;
    if (_120)
    {
        _125 = depth > 0.0f;
    }
    else
    {
        _125 = _120;
    }
    bool _130;
    if (_125)
    {
        _130 = depth < 1.0f;
    }
    else
    {
        _130 = _125;
    }
    return _130;
}

float shadow_light(float4 coords)
{
    float4 param = coords;
    float2 param_1;
    float param_2;
    bool _141 = light_space(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _141;
    float2 texel = (1.0f / _149_light_slots[88].x).xx;
    float behind = 0.0f;
    for (int k = 0; k < 16; k++)
    {
        float stored = plshd00.SampleLevel(plshd00_sampler, float3(uv + (_231[k] * texel), 0.0f), 0.0f).x;
        behind += float(stored < depth);
    }
    float _255;
    if (inside)
    {
        _255 = behind / 16.0f;
    }
    else
    {
        _255 = 1.0f;
    }
    return _255;
}

float light_mask(float4 coords)
{
    float4 param = coords;
    float2 param_1;
    float param_2;
    bool _272 = light_space(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _272;
    float mask = plmask00.Sample(plmask00_sampler, float3(uv, 0.0f)).x;
    return inside ? mask : 0.0f;
}

float product(float a, float b)
{
    float _54;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _54 = 0.0f;
    }
    else
    {
        _54 = a * b;
    }
    return _54;
}

float3 product(float3 color, float factor)
{
    float param = color.x;
    float param_1 = factor;
    float param_2 = color.y;
    float param_3 = factor;
    float param_4 = color.z;
    float param_5 = factor;
    return float3(product(param, param_1), product(param_2, param_3), product(param_4, param_5));
}

float projector_reach(float4 coords, float4 projector, out float2 uv)
{
    float facing = dot(v_normal, projector.xyz);
    float fade = 1.0f - clamp(abs(projector.w - v_world.y) / 3.0f, 0.0f, 1.0f);
    float2 t = ((coords.xy / coords.w.xx) * 0.5f) + 0.5f.xx;
    uv = float2(t.x, 1.0f - t.y);
    bool _334 = (coords.z / coords.w) < 1.0f;
    bool _340;
    if (_334)
    {
        _340 = coords.z > 0.0f;
    }
    else
    {
        _340 = _334;
    }
    bool _346 = (_340 && (facing > 0.0f)) && (fade > 0.0f);
    bool _354;
    if (_346)
    {
        _354 = all(bool2(t.x > 0.0f.xx.x, t.y > 0.0f.xx.y));
    }
    else
    {
        _354 = _346;
    }
    bool _361;
    if (_354)
    {
        _361 = all(bool2(t.x < 1.0f.xx.x, t.y < 1.0f.xx.y));
    }
    else
    {
        _361 = _354;
    }
    bool reaches = _361;
    float _363;
    if (reaches)
    {
        _363 = facing * fade;
    }
    else
    {
        _363 = 0.0f;
    }
    return _363;
}

bool alpha_test_passes(float alpha)
{
    uint function = uint(_379_material_slots[7].x) & 7u;
    float reference = _379_material_slots[7].y;
    bool _395 = ((function & 1u) != 0u) && (alpha < reference);
    bool _406;
    if (!_395)
    {
        _406 = ((function & 2u) != 0u) && (alpha == reference);
    }
    else
    {
        _406 = _395;
    }
    bool _418;
    if (!_406)
    {
        _418 = ((function & 4u) != 0u) && (alpha > reference);
    }
    else
    {
        _418 = _406;
    }
    return _418;
}

void frag_main()
{
    float2 uv0 = v_uv.xy;
    float layer0 = float(v_layers.x);
    float4 bump = btx0.Sample(btx0_sampler, float3(uv0, float(v_layers.y)));
    float3 b = (bump.xyz * 2.0f) - 1.0f.xxx;
    float3 bitangent = cross(v_tangent.xyz, v_normal) * v_tangent.w;
    float3 normal = normalize(((v_tangent.xyz * b.x) + (bitangent * b.y)) + (v_normal * b.z)) * bump.w;
    float3 to_eye = normalize(_489_pass_slots[8].xyz - v_world);
    float3 reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    bool projected = _489_pass_slots[10].x != 0.0f;
    float through[4] = _515;
    if (projected)
    {
        float4 param = v_shadow;
        through[0] = shadow_light(param);
        for (int i = 0; i < 4; i++)
        {
            float4 param_1 = v_masks[i];
            through[i] *= light_mask(param_1);
        }
    }
    float3 diffuse = 0.0f.xxx;
    float3 highlight = 0.0f.xxx;
    float3 specular_color = _379_material_slots[4].xyz;
    float _635;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float4 light_color = _149_light_slots[42 + i_1];
        if (light_color.w <= 0.5f)
        {
            continue;
        }
        float3 to_light = _149_light_slots[3 + i_1].xyz - v_world;
        float distance2 = dot(to_light, to_light);
        float3 direction = to_light * rsqrt(distance2);
        float3 falloff = _149_light_slots[11 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _149_light_slots[27 + i_1];
        float cosine = dot(direction, _149_light_slots[19 + i_1].xyz);
        if (cosine > cone.x)
        {
            _635 = 1.0f;
        }
        else
        {
            _635 = (cosine - cone.y) * cone.z;
        }
        float spot = _635;
        if (spot <= 0.0f)
        {
            continue;
        }
        float param_2 = spot;
        float param_3 = attenuation;
        float param_4 = product(param_2, param_3);
        float param_5 = through[i_1];
        float strength = product(param_4, param_5);
        float3 param_6 = light_color.xyz;
        float param_7 = max(dot(normal, direction), 0.0f);
        float3 param_8 = product(param_6, param_7);
        float param_9 = strength;
        diffuse += product(param_8, param_9);
        float power = exp2(30.0f * log2(max(dot(reflection, direction), 9.9999997473787516355514526367188e-06f)));
        float3 param_10 = _149_light_slots[50 + i_1].xyz * specular_color;
        float param_11 = power;
        float3 param_12 = product(param_10, param_11);
        float param_13 = strength;
        highlight += product(param_12, param_13);
    }
    float3 shade = v_color.xyz + diffuse;
    float2 tex_scale = _379_material_slots[5].xy;
    float4 base = tx0.Sample(tx0_sampler, float3(uv0, layer0));
    float3 color = base.xyz * tex_scale.x;
    float alpha = clamp(base.w, 0.0f, 1.0f);
    color *= shade;
    color += highlight;
    if (projected)
    {
        float4 param_14 = v_projection0;
        float4 param_15 = _149_light_slots[86];
        float2 param_16;
        float _761 = projector_reach(param_14, param_15, param_16);
        float2 uv_dark = param_16;
        float dark = _761;
        float4 param_17 = v_projection1;
        float4 param_18 = _149_light_slots[87];
        float2 param_19;
        float _773 = projector_reach(param_17, param_18, param_19);
        float2 uv_light = param_19;
        float light = _773;
        float4 dark_texel = prjtx0.SampleLevel(prjtx0_sampler, float3(uv_dark, 0.0f), 0.0f);
        float4 light_texel = prjtx1.SampleLevel(prjtx1_sampler, float3(uv_light, 0.0f), 0.0f);
        if (dark != 0.0f)
        {
            color -= (dot(dark_texel, 1.0f.xxxx) * dark).xxx;
        }
        float3 _812;
        if (light != 0.0f)
        {
            _812 = (light_texel.xyz * light) * 3.0f;
        }
        else
        {
            _812 = 0.0f.xxx;
        }
        float3 added = _812;
        color = max(color + added, 0.0f.xxx);
    }
    float param_20 = alpha;
    if (!alpha_test_passes(param_20))
    {
        discard;
    }
    out_color = float4(color, alpha) * _489_pass_slots[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_world = stage_input.v_world;
    v_uv = stage_input.v_uv;
    v_layers = stage_input.v_layers;
    v_tangent = stage_input.v_tangent;
    v_shadow = stage_input.v_shadow;
    v_masks = stage_input.v_masks;
    v_color = stage_input.v_color;
    v_projection0 = stage_input.v_projection0;
    v_projection1 = stage_input.v_projection1;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_lit_projected_bump_ps_5[] = R"hlsl(static const float2 _231[16] = { float2(0.460799992084503173828125f, -2.40332794189453125f), float2(-0.708607971668243408203125f, -0.88883197307586669921875f), float2(1.92511999607086181640625f, -1.63020801544189453125f), float2(0.791552007198333740234375f, -2.0910079479217529296875f), float2(-0.9369599819183349609375f, -0.4352000057697296142578125f), float2(-1.23699200153350830078125f, -1.2267520427703857421875f), float2(1.7602560520172119140625f, -0.771071970462799072265625f), float2(-0.0511999987065792083740234375f, 0.10751999914646148681640625f), float2(-1.24108803272247314453125f, 1.16735994815826416015625f), float2(-1.89952003955841064453125f, -0.0040959999896585941314697265625f), float2(0.662527978420257568359375f, 0.18124799430370330810546875f), float2(0.700416028499603271484375f, 0.2795520126819610595703125f), float2(0.431104004383087158203125f, 0.83046400547027587890625f), float2(-1.48275196552276611328125f, 2.14527988433837890625f), float2(2.42380809783935546875f, 0.54988801479339599609375f), float2(0.555007994174957275390625f, 1.52678394317626953125f) };
static const float _512[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

cbuffer CourseLights : register(b2)
{
    float4 _149_light_slots[89] : packoffset(c0);
};

cbuffer CourseMaterial : register(b3)
{
    float4 _379_material_slots[10] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 _486_pass_slots[12] : packoffset(c0);
};

Texture2DArray<float4> plshd00 : register(t3);
SamplerState plshd00_sampler : register(s10);
Texture2DArray<float4> plmask00 : register(t6);
SamplerState plmask00_sampler : register(s13);
Texture2DArray<float4> btx0 : register(t2);
SamplerState btx0_sampler : register(s9);
Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s7);
Texture2DArray<float4> tx1 : register(t1);
SamplerState tx1_sampler : register(s8);
Texture2DArray<float4> prjtx0 : register(t4);
SamplerState prjtx0_sampler : register(s11);
Texture2DArray<float4> prjtx1 : register(t5);
SamplerState prjtx1_sampler : register(s12);

static float3 v_normal;
static float3 v_world;
static float4 v_uv;
static uint2 v_layers;
static float4 v_tangent;
static float4 v_shadow;
static float4 v_masks[4];
static float4 v_color;
static float4 v_projection0;
static float4 v_projection1;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_uv : TEXCOORD3;
    float4 v_color : TEXCOORD4;
    nointerpolation uint2 v_layers : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    float4 v_projection0 : TEXCOORD7;
    float4 v_projection1 : TEXCOORD8;
    float4 v_masks[4] : TEXCOORD9;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

bool light_space(float4 coords, out float2 uv, inout float depth)
{
    float3 p = coords.xyz / coords.w.xxx;
    uv = float2((p.x * 0.5f) + 0.5f, 0.5f - (p.y * 0.5f));
    depth = p.z;
    bool _113 = abs(p.x) < 1.0f;
    bool _120;
    if (_113)
    {
        _120 = abs(p.y) < 1.0f;
    }
    else
    {
        _120 = _113;
    }
    bool _125;
    if (_120)
    {
        _125 = depth > 0.0f;
    }
    else
    {
        _125 = _120;
    }
    bool _130;
    if (_125)
    {
        _130 = depth < 1.0f;
    }
    else
    {
        _130 = _125;
    }
    return _130;
}

float shadow_light(float4 coords)
{
    float4 param = coords;
    float2 param_1;
    float param_2;
    bool _141 = light_space(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _141;
    float2 texel = (1.0f / _149_light_slots[88].x).xx;
    float behind = 0.0f;
    for (int k = 0; k < 16; k++)
    {
        float stored = plshd00.SampleLevel(plshd00_sampler, float3(uv + (_231[k] * texel), 0.0f), 0.0f).x;
        behind += float(stored < depth);
    }
    float _255;
    if (inside)
    {
        _255 = behind / 16.0f;
    }
    else
    {
        _255 = 1.0f;
    }
    return _255;
}

float light_mask(float4 coords)
{
    float4 param = coords;
    float2 param_1;
    float param_2;
    bool _272 = light_space(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _272;
    float mask = plmask00.Sample(plmask00_sampler, float3(uv, 0.0f)).x;
    return inside ? mask : 0.0f;
}

float product(float a, float b)
{
    float _54;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _54 = 0.0f;
    }
    else
    {
        _54 = a * b;
    }
    return _54;
}

float3 product(float3 color, float factor)
{
    float param = color.x;
    float param_1 = factor;
    float param_2 = color.y;
    float param_3 = factor;
    float param_4 = color.z;
    float param_5 = factor;
    return float3(product(param, param_1), product(param_2, param_3), product(param_4, param_5));
}

float projector_reach(float4 coords, float4 projector, out float2 uv)
{
    float facing = dot(v_normal, projector.xyz);
    float fade = 1.0f - clamp(abs(projector.w - v_world.y) / 3.0f, 0.0f, 1.0f);
    float2 t = ((coords.xy / coords.w.xx) * 0.5f) + 0.5f.xx;
    uv = float2(t.x, 1.0f - t.y);
    bool _334 = (coords.z / coords.w) < 1.0f;
    bool _340;
    if (_334)
    {
        _340 = coords.z > 0.0f;
    }
    else
    {
        _340 = _334;
    }
    bool _346 = (_340 && (facing > 0.0f)) && (fade > 0.0f);
    bool _354;
    if (_346)
    {
        _354 = all(bool2(t.x > 0.0f.xx.x, t.y > 0.0f.xx.y));
    }
    else
    {
        _354 = _346;
    }
    bool _361;
    if (_354)
    {
        _361 = all(bool2(t.x < 1.0f.xx.x, t.y < 1.0f.xx.y));
    }
    else
    {
        _361 = _354;
    }
    bool reaches = _361;
    float _363;
    if (reaches)
    {
        _363 = facing * fade;
    }
    else
    {
        _363 = 0.0f;
    }
    return _363;
}

bool alpha_test_passes(float alpha)
{
    uint function = uint(_379_material_slots[7].x) & 7u;
    float reference = _379_material_slots[7].y;
    bool _395 = ((function & 1u) != 0u) && (alpha < reference);
    bool _406;
    if (!_395)
    {
        _406 = ((function & 2u) != 0u) && (alpha == reference);
    }
    else
    {
        _406 = _395;
    }
    bool _418;
    if (!_406)
    {
        _418 = ((function & 4u) != 0u) && (alpha > reference);
    }
    else
    {
        _418 = _406;
    }
    return _418;
}

void frag_main()
{
    float2 uv0 = v_uv.xy;
    float layer0 = float(v_layers.x);
    float4 bump = btx0.Sample(btx0_sampler, float3(uv0, 0.0f));
    float3 b = (bump.xyz * 2.0f) - 1.0f.xxx;
    float3 bitangent = cross(v_tangent.xyz, v_normal) * v_tangent.w;
    float3 normal = normalize(((v_tangent.xyz * b.x) + (bitangent * b.y)) + (v_normal * b.z)) * bump.w;
    float3 to_eye = normalize(_486_pass_slots[8].xyz - v_world);
    float3 reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    bool projected = _486_pass_slots[10].x != 0.0f;
    float through[4] = _512;
    if (projected)
    {
        float4 param = v_shadow;
        through[0] = shadow_light(param);
        for (int i = 0; i < 4; i++)
        {
            float4 param_1 = v_masks[i];
            through[i] *= light_mask(param_1);
        }
    }
    float3 diffuse = 0.0f.xxx;
    float3 highlight = 0.0f.xxx;
    float3 specular_color = _379_material_slots[4].xyz;
    float _632;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float4 light_color = _149_light_slots[42 + i_1];
        if (light_color.w <= 0.5f)
        {
            continue;
        }
        float3 to_light = _149_light_slots[3 + i_1].xyz - v_world;
        float distance2 = dot(to_light, to_light);
        float3 direction = to_light * rsqrt(distance2);
        float3 falloff = _149_light_slots[11 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _149_light_slots[27 + i_1];
        float cosine = dot(direction, _149_light_slots[19 + i_1].xyz);
        if (cosine > cone.x)
        {
            _632 = 1.0f;
        }
        else
        {
            _632 = (cosine - cone.y) * cone.z;
        }
        float spot = _632;
        if (spot <= 0.0f)
        {
            continue;
        }
        float param_2 = spot;
        float param_3 = attenuation;
        float param_4 = product(param_2, param_3);
        float param_5 = through[i_1];
        float strength = product(param_4, param_5);
        float3 param_6 = light_color.xyz;
        float param_7 = max(dot(normal, direction), 0.0f);
        float3 param_8 = product(param_6, param_7);
        float param_9 = strength;
        diffuse += product(param_8, param_9);
        float power = exp2(30.0f * log2(max(dot(reflection, direction), 9.9999997473787516355514526367188e-06f)));
        float3 param_10 = _149_light_slots[50 + i_1].xyz * specular_color;
        float param_11 = power;
        float3 param_12 = product(param_10, param_11);
        float param_13 = strength;
        highlight += product(param_12, param_13);
    }
    float3 shade = v_color.xyz + diffuse;
    float2 tex_scale = _379_material_slots[5].xy;
    float4 base = tx0.Sample(tx0_sampler, float3(uv0, layer0));
    float3 color = base.xyz * tex_scale.x;
    float4 detail = tx1.Sample(tx1_sampler, float3(v_uv.zw, float(v_layers.y)));
    float3 detail_color = detail.xyz * tex_scale.y;
    color = lerp(color, detail_color, detail.w.xxx);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    color *= shade;
    color += highlight;
    if (projected)
    {
        float4 param_14 = v_projection0;
        float4 param_15 = _149_light_slots[86];
        float2 param_16;
        float _788 = projector_reach(param_14, param_15, param_16);
        float2 uv_dark = param_16;
        float dark = _788;
        float4 param_17 = v_projection1;
        float4 param_18 = _149_light_slots[87];
        float2 param_19;
        float _800 = projector_reach(param_17, param_18, param_19);
        float2 uv_light = param_19;
        float light = _800;
        float4 dark_texel = prjtx0.SampleLevel(prjtx0_sampler, float3(uv_dark, 0.0f), 0.0f);
        float4 light_texel = prjtx1.SampleLevel(prjtx1_sampler, float3(uv_light, 0.0f), 0.0f);
        if (dark != 0.0f)
        {
            color -= (dot(dark_texel, 1.0f.xxxx) * dark).xxx;
        }
        float3 _839;
        if (light != 0.0f)
        {
            _839 = (light_texel.xyz * light) * 3.0f;
        }
        else
        {
            _839 = 0.0f.xxx;
        }
        float3 added = _839;
        color = max(color + added, 0.0f.xxx);
    }
    float param_20 = alpha;
    if (!alpha_test_passes(param_20))
    {
        discard;
    }
    out_color = float4(color, alpha) * _486_pass_slots[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_world = stage_input.v_world;
    v_uv = stage_input.v_uv;
    v_layers = stage_input.v_layers;
    v_tangent = stage_input.v_tangent;
    v_shadow = stage_input.v_shadow;
    v_masks = stage_input.v_masks;
    v_color = stage_input.v_color;
    v_projection0 = stage_input.v_projection0;
    v_projection1 = stage_input.v_projection1;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_lit_projected_bump_ps_6[] = R"hlsl(static const float2 _231[16] = { float2(0.460799992084503173828125f, -2.40332794189453125f), float2(-0.708607971668243408203125f, -0.88883197307586669921875f), float2(1.92511999607086181640625f, -1.63020801544189453125f), float2(0.791552007198333740234375f, -2.0910079479217529296875f), float2(-0.9369599819183349609375f, -0.4352000057697296142578125f), float2(-1.23699200153350830078125f, -1.2267520427703857421875f), float2(1.7602560520172119140625f, -0.771071970462799072265625f), float2(-0.0511999987065792083740234375f, 0.10751999914646148681640625f), float2(-1.24108803272247314453125f, 1.16735994815826416015625f), float2(-1.89952003955841064453125f, -0.0040959999896585941314697265625f), float2(0.662527978420257568359375f, 0.18124799430370330810546875f), float2(0.700416028499603271484375f, 0.2795520126819610595703125f), float2(0.431104004383087158203125f, 0.83046400547027587890625f), float2(-1.48275196552276611328125f, 2.14527988433837890625f), float2(2.42380809783935546875f, 0.54988801479339599609375f), float2(0.555007994174957275390625f, 1.52678394317626953125f) };
static const float _512[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

cbuffer CourseLights : register(b2)
{
    float4 _149_light_slots[89] : packoffset(c0);
};

cbuffer CourseMaterial : register(b3)
{
    float4 _379_material_slots[10] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 _486_pass_slots[12] : packoffset(c0);
};

Texture2DArray<float4> plshd00 : register(t3);
SamplerState plshd00_sampler : register(s10);
Texture2DArray<float4> plmask00 : register(t6);
SamplerState plmask00_sampler : register(s13);
Texture2DArray<float4> btx0 : register(t2);
SamplerState btx0_sampler : register(s9);
Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s7);
Texture2DArray<float4> tx1 : register(t1);
SamplerState tx1_sampler : register(s8);
Texture2DArray<float4> prjtx0 : register(t4);
SamplerState prjtx0_sampler : register(s11);
Texture2DArray<float4> prjtx1 : register(t5);
SamplerState prjtx1_sampler : register(s12);

static float3 v_normal;
static float3 v_world;
static float4 v_uv;
static uint2 v_layers;
static float4 v_tangent;
static float4 v_shadow;
static float4 v_masks[4];
static float4 v_color;
static float4 v_projection0;
static float4 v_projection1;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_uv : TEXCOORD3;
    float4 v_color : TEXCOORD4;
    nointerpolation uint2 v_layers : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    float4 v_projection0 : TEXCOORD7;
    float4 v_projection1 : TEXCOORD8;
    float4 v_masks[4] : TEXCOORD9;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

bool light_space(float4 coords, out float2 uv, inout float depth)
{
    float3 p = coords.xyz / coords.w.xxx;
    uv = float2((p.x * 0.5f) + 0.5f, 0.5f - (p.y * 0.5f));
    depth = p.z;
    bool _113 = abs(p.x) < 1.0f;
    bool _120;
    if (_113)
    {
        _120 = abs(p.y) < 1.0f;
    }
    else
    {
        _120 = _113;
    }
    bool _125;
    if (_120)
    {
        _125 = depth > 0.0f;
    }
    else
    {
        _125 = _120;
    }
    bool _130;
    if (_125)
    {
        _130 = depth < 1.0f;
    }
    else
    {
        _130 = _125;
    }
    return _130;
}

float shadow_light(float4 coords)
{
    float4 param = coords;
    float2 param_1;
    float param_2;
    bool _141 = light_space(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _141;
    float2 texel = (1.0f / _149_light_slots[88].x).xx;
    float behind = 0.0f;
    for (int k = 0; k < 16; k++)
    {
        float stored = plshd00.SampleLevel(plshd00_sampler, float3(uv + (_231[k] * texel), 0.0f), 0.0f).x;
        behind += float(stored < depth);
    }
    float _255;
    if (inside)
    {
        _255 = behind / 16.0f;
    }
    else
    {
        _255 = 1.0f;
    }
    return _255;
}

float light_mask(float4 coords)
{
    float4 param = coords;
    float2 param_1;
    float param_2;
    bool _272 = light_space(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _272;
    float mask = plmask00.Sample(plmask00_sampler, float3(uv, 0.0f)).x;
    return inside ? mask : 0.0f;
}

float product(float a, float b)
{
    float _54;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _54 = 0.0f;
    }
    else
    {
        _54 = a * b;
    }
    return _54;
}

float3 product(float3 color, float factor)
{
    float param = color.x;
    float param_1 = factor;
    float param_2 = color.y;
    float param_3 = factor;
    float param_4 = color.z;
    float param_5 = factor;
    return float3(product(param, param_1), product(param_2, param_3), product(param_4, param_5));
}

float projector_reach(float4 coords, float4 projector, out float2 uv)
{
    float facing = dot(v_normal, projector.xyz);
    float fade = 1.0f - clamp(abs(projector.w - v_world.y) / 3.0f, 0.0f, 1.0f);
    float2 t = ((coords.xy / coords.w.xx) * 0.5f) + 0.5f.xx;
    uv = float2(t.x, 1.0f - t.y);
    bool _334 = (coords.z / coords.w) < 1.0f;
    bool _340;
    if (_334)
    {
        _340 = coords.z > 0.0f;
    }
    else
    {
        _340 = _334;
    }
    bool _346 = (_340 && (facing > 0.0f)) && (fade > 0.0f);
    bool _354;
    if (_346)
    {
        _354 = all(bool2(t.x > 0.0f.xx.x, t.y > 0.0f.xx.y));
    }
    else
    {
        _354 = _346;
    }
    bool _361;
    if (_354)
    {
        _361 = all(bool2(t.x < 1.0f.xx.x, t.y < 1.0f.xx.y));
    }
    else
    {
        _361 = _354;
    }
    bool reaches = _361;
    float _363;
    if (reaches)
    {
        _363 = facing * fade;
    }
    else
    {
        _363 = 0.0f;
    }
    return _363;
}

bool alpha_test_passes(float alpha)
{
    uint function = uint(_379_material_slots[7].x) & 7u;
    float reference = _379_material_slots[7].y;
    bool _395 = ((function & 1u) != 0u) && (alpha < reference);
    bool _406;
    if (!_395)
    {
        _406 = ((function & 2u) != 0u) && (alpha == reference);
    }
    else
    {
        _406 = _395;
    }
    bool _418;
    if (!_406)
    {
        _418 = ((function & 4u) != 0u) && (alpha > reference);
    }
    else
    {
        _418 = _406;
    }
    return _418;
}

void frag_main()
{
    float2 uv0 = v_uv.xy;
    float layer0 = float(v_layers.x);
    float4 bump = btx0.Sample(btx0_sampler, float3(uv0, 0.0f));
    float3 b = (bump.xyz * 2.0f) - 1.0f.xxx;
    float3 bitangent = cross(v_tangent.xyz, v_normal) * v_tangent.w;
    float3 normal = normalize(((v_tangent.xyz * b.x) + (bitangent * b.y)) + (v_normal * b.z)) * bump.w;
    float3 to_eye = normalize(_486_pass_slots[8].xyz - v_world);
    float3 reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    bool projected = _486_pass_slots[10].x != 0.0f;
    float through[4] = _512;
    if (projected)
    {
        float4 param = v_shadow;
        through[0] = shadow_light(param);
        for (int i = 0; i < 4; i++)
        {
            float4 param_1 = v_masks[i];
            through[i] *= light_mask(param_1);
        }
    }
    float3 diffuse = 0.0f.xxx;
    float3 highlight = 0.0f.xxx;
    float3 specular_color = _379_material_slots[4].xyz;
    float _632;
    for (int i_1 = 0; i_1 < 4; i_1++)
    {
        float4 light_color = _149_light_slots[42 + i_1];
        if (light_color.w <= 0.5f)
        {
            continue;
        }
        float3 to_light = _149_light_slots[3 + i_1].xyz - v_world;
        float distance2 = dot(to_light, to_light);
        float3 direction = to_light * rsqrt(distance2);
        float3 falloff = _149_light_slots[11 + i_1].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _149_light_slots[27 + i_1];
        float cosine = dot(direction, _149_light_slots[19 + i_1].xyz);
        if (cosine > cone.x)
        {
            _632 = 1.0f;
        }
        else
        {
            _632 = (cosine - cone.y) * cone.z;
        }
        float spot = _632;
        if (spot <= 0.0f)
        {
            continue;
        }
        float param_2 = spot;
        float param_3 = attenuation;
        float param_4 = product(param_2, param_3);
        float param_5 = through[i_1];
        float strength = product(param_4, param_5);
        float3 param_6 = light_color.xyz;
        float param_7 = max(dot(normal, direction), 0.0f);
        float3 param_8 = product(param_6, param_7);
        float param_9 = strength;
        diffuse += product(param_8, param_9);
        float power = exp2(30.0f * log2(max(dot(reflection, direction), 9.9999997473787516355514526367188e-06f)));
        float3 param_10 = _149_light_slots[50 + i_1].xyz * specular_color;
        float param_11 = power;
        float3 param_12 = product(param_10, param_11);
        float param_13 = strength;
        highlight += product(param_12, param_13);
    }
    float3 shade = v_color.xyz + diffuse;
    float2 tex_scale = _379_material_slots[5].xy;
    float4 base = tx0.Sample(tx0_sampler, float3(uv0, layer0));
    float3 color = base.xyz * tex_scale.x;
    float4 detail = tx1.Sample(tx1_sampler, float3(v_uv.zw, float(v_layers.y)));
    float3 detail_color = detail.xyz * tex_scale.y;
    detail_color *= shade;
    color = lerp(color, detail_color, detail.w.xxx);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    color *= shade;
    color += highlight;
    if (projected)
    {
        float4 param_14 = v_projection0;
        float4 param_15 = _149_light_slots[86];
        float2 param_16;
        float _791 = projector_reach(param_14, param_15, param_16);
        float2 uv_dark = param_16;
        float dark = _791;
        float4 param_17 = v_projection1;
        float4 param_18 = _149_light_slots[87];
        float2 param_19;
        float _803 = projector_reach(param_17, param_18, param_19);
        float2 uv_light = param_19;
        float light = _803;
        float4 dark_texel = prjtx0.SampleLevel(prjtx0_sampler, float3(uv_dark, 0.0f), 0.0f);
        float4 light_texel = prjtx1.SampleLevel(prjtx1_sampler, float3(uv_light, 0.0f), 0.0f);
        if (dark != 0.0f)
        {
            color -= (dot(dark_texel, 1.0f.xxxx) * dark).xxx;
        }
        float3 _842;
        if (light != 0.0f)
        {
            _842 = (light_texel.xyz * light) * 3.0f;
        }
        else
        {
            _842 = 0.0f.xxx;
        }
        float3 added = _842;
        color = max(color + added, 0.0f.xxx);
    }
    float param_20 = alpha;
    if (!alpha_test_passes(param_20))
    {
        discard;
    }
    out_color = float4(color, alpha) * _486_pass_slots[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_world = stage_input.v_world;
    v_uv = stage_input.v_uv;
    v_layers = stage_input.v_layers;
    v_tangent = stage_input.v_tangent;
    v_shadow = stage_input.v_shadow;
    v_masks = stage_input.v_masks;
    v_color = stage_input.v_color;
    v_projection0 = stage_input.v_projection0;
    v_projection1 = stage_input.v_projection1;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_lit_projected_bump_vs_0[] = R"hlsl(cbuffer CourseLights : register(b2)
{
    float4 _32_light_slots[89] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 _81_pass_slots[12] : packoffset(c0);
};

cbuffer CourseMaterial : register(b3)
{
    float4 _204_material_slots[10] : packoffset(c0);
};


static float4 gl_Position;
static float4 in_position;
static float3 v_world;
static float3 v_normal;
static float4 in_normal;
static float4 v_tangent;
static float4 in_tangent;
static float4 in_offsets01;
static float4 v_uv;
static float2 in_uv0;
static float2 in_uv1;
static float4 v_color;
static float4 in_color;
static uint2 v_layers;
static uint2 in_layers;
static float4 v_shadow;
static float4 v_projection0;
static float4 v_projection1;
static float4 v_masks[4];

struct SPIRV_Cross_Input
{
    float4 in_position : TEXCOORD0;
    float4 in_normal : TEXCOORD1;
    float4 in_tangent : TEXCOORD2;
    float4 in_color : TEXCOORD3;
    float2 in_uv0 : TEXCOORD4;
    float2 in_uv1 : TEXCOORD5;
    uint2 in_layers : TEXCOORD7;
    float4 in_offsets01 : TEXCOORD8;
};

struct SPIRV_Cross_Output
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_uv : TEXCOORD3;
    float4 v_color : TEXCOORD4;
    nointerpolation uint2 v_layers : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    float4 v_projection0 : TEXCOORD7;
    float4 v_projection1 : TEXCOORD8;
    float4 v_masks[4] : TEXCOORD9;
    float4 gl_Position : SV_Position;
};

float4x4 block_matrix(int at, bool lights)
{
    if (lights)
    {
        return float4x4(float4(_32_light_slots[at]), float4(_32_light_slots[at + 1]), float4(_32_light_slots[at + 2]), float4(_32_light_slots[at + 3]));
    }
    return float4x4(float4(_81_pass_slots[at]), float4(_81_pass_slots[at + 1]), float4(_81_pass_slots[at + 2]), float4(_81_pass_slots[at + 3]));
}

float3 unit(float3 v)
{
    float length_squared = dot(v, v);
    float3 _127;
    if (length_squared > 0.0f)
    {
        _127 = v * rsqrt(length_squared);
    }
    else
    {
        _127 = 0.0f.xxx;
    }
    return _127;
}

void vert_main()
{
    float4 world = float4(in_position.xyz, 1.0f);
    int param = 0;
    bool param_1 = false;
    float4 clip = mul(world, block_matrix(param, param_1));
    gl_Position = float4(clip.x, -clip.y, clip.z, clip.w);
    v_world = world.xyz;
    float3 param_2 = in_normal.xyz;
    v_normal = unit(param_2);
    float3 param_3 = in_tangent.xyz;
    v_tangent = float4(unit(param_3), in_tangent.w);
    bool alone = _204_material_slots[9].x != 0.0f;
    float4 _212;
    if (alone)
    {
        _212 = _204_material_slots[8];
    }
    else
    {
        _212 = in_offsets01;
    }
    float4 offsets = _212;
    float2 _229 = in_uv0 + offsets.xy;
    v_uv.x = _229.x;
    v_uv.y = _229.y;
    float2 _239 = in_uv1 + offsets.zw;
    v_uv.z = _239.x;
    v_uv.w = _239.y;
    v_color = in_color * _204_material_slots[0];
    v_layers = alone ? uint2(0u, 0u) : in_layers;
    int param_4 = 66;
    bool param_5 = true;
    v_shadow = mul(world, block_matrix(param_4, param_5));
    int param_6 = 58;
    bool param_7 = true;
    v_projection0 = mul(world, block_matrix(param_6, param_7));
    int param_8 = 62;
    bool param_9 = true;
    v_projection1 = mul(world, block_matrix(param_8, param_9));
    for (int i = 0; i < 4; i++)
    {
        int param_10 = 70 + (4 * i);
        bool param_11 = true;
        v_masks[i] = mul(world, block_matrix(param_10, param_11));
    }
    gl_Position.y = -gl_Position.y;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_position = stage_input.in_position;
    in_normal = stage_input.in_normal;
    in_tangent = stage_input.in_tangent;
    in_offsets01 = stage_input.in_offsets01;
    in_uv0 = stage_input.in_uv0;
    in_uv1 = stage_input.in_uv1;
    in_color = stage_input.in_color;
    in_layers = stage_input.in_layers;
    vert_main();
    SPIRV_Cross_Output stage_output;
    stage_output.gl_Position = gl_Position;
    stage_output.v_world = v_world;
    stage_output.v_normal = v_normal;
    stage_output.v_tangent = v_tangent;
    stage_output.v_uv = v_uv;
    stage_output.v_color = v_color;
    stage_output.v_layers = v_layers;
    stage_output.v_shadow = v_shadow;
    stage_output.v_projection0 = v_projection0;
    stage_output.v_projection1 = v_projection1;
    stage_output.v_masks = v_masks;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_lit_projected_bump_vs_1[] = R"hlsl(cbuffer CourseLights : register(b2)
{
    float4 _32_light_slots[89] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 _81_pass_slots[12] : packoffset(c0);
};

cbuffer CourseMaterial : register(b3)
{
    float4 _204_material_slots[10] : packoffset(c0);
};


static float4 gl_Position;
static float4 in_position;
static float3 v_world;
static float3 v_normal;
static float4 in_normal;
static float4 v_tangent;
static float4 in_tangent;
static float4 in_offsets01;
static float4 v_uv;
static float2 in_uv0;
static float4 v_color;
static float4 in_color;
static uint2 v_layers;
static uint2 in_layers;
static float4 v_shadow;
static float4 v_projection0;
static float4 v_projection1;
static float4 v_masks[4];

struct SPIRV_Cross_Input
{
    float4 in_position : TEXCOORD0;
    float4 in_normal : TEXCOORD1;
    float4 in_tangent : TEXCOORD2;
    float4 in_color : TEXCOORD3;
    float2 in_uv0 : TEXCOORD4;
    uint2 in_layers : TEXCOORD7;
    float4 in_offsets01 : TEXCOORD8;
};

struct SPIRV_Cross_Output
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_tangent : TEXCOORD2;
    float4 v_uv : TEXCOORD3;
    float4 v_color : TEXCOORD4;
    nointerpolation uint2 v_layers : TEXCOORD5;
    float4 v_shadow : TEXCOORD6;
    float4 v_projection0 : TEXCOORD7;
    float4 v_projection1 : TEXCOORD8;
    float4 v_masks[4] : TEXCOORD9;
    float4 gl_Position : SV_Position;
};

float4x4 block_matrix(int at, bool lights)
{
    if (lights)
    {
        return float4x4(float4(_32_light_slots[at]), float4(_32_light_slots[at + 1]), float4(_32_light_slots[at + 2]), float4(_32_light_slots[at + 3]));
    }
    return float4x4(float4(_81_pass_slots[at]), float4(_81_pass_slots[at + 1]), float4(_81_pass_slots[at + 2]), float4(_81_pass_slots[at + 3]));
}

float3 unit(float3 v)
{
    float length_squared = dot(v, v);
    float3 _127;
    if (length_squared > 0.0f)
    {
        _127 = v * rsqrt(length_squared);
    }
    else
    {
        _127 = 0.0f.xxx;
    }
    return _127;
}

void vert_main()
{
    float4 world = float4(in_position.xyz, 1.0f);
    int param = 0;
    bool param_1 = false;
    float4 clip = mul(world, block_matrix(param, param_1));
    gl_Position = float4(clip.x, -clip.y, clip.z, clip.w);
    v_world = world.xyz;
    float3 param_2 = in_normal.xyz;
    v_normal = unit(param_2);
    float3 param_3 = in_tangent.xyz;
    v_tangent = float4(unit(param_3), in_tangent.w);
    bool alone = _204_material_slots[9].x != 0.0f;
    float4 _212;
    if (alone)
    {
        _212 = _204_material_slots[8];
    }
    else
    {
        _212 = in_offsets01;
    }
    float4 offsets = _212;
    float2 _229 = in_uv0 + offsets.xy;
    v_uv.x = _229.x;
    v_uv.y = _229.y;
    v_uv.z = 0.0f;
    v_uv.w = 0.0f;
    v_color = in_color * _204_material_slots[0];
    v_layers = alone ? uint2(0u, 0u) : in_layers;
    int param_4 = 66;
    bool param_5 = true;
    v_shadow = mul(world, block_matrix(param_4, param_5));
    int param_6 = 58;
    bool param_7 = true;
    v_projection0 = mul(world, block_matrix(param_6, param_7));
    int param_8 = 62;
    bool param_9 = true;
    v_projection1 = mul(world, block_matrix(param_8, param_9));
    for (int i = 0; i < 4; i++)
    {
        int param_10 = 70 + (4 * i);
        bool param_11 = true;
        v_masks[i] = mul(world, block_matrix(param_10, param_11));
    }
    gl_Position.y = -gl_Position.y;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_position = stage_input.in_position;
    in_normal = stage_input.in_normal;
    in_tangent = stage_input.in_tangent;
    in_offsets01 = stage_input.in_offsets01;
    in_uv0 = stage_input.in_uv0;
    in_color = stage_input.in_color;
    in_layers = stage_input.in_layers;
    vert_main();
    SPIRV_Cross_Output stage_output;
    stage_output.gl_Position = gl_Position;
    stage_output.v_world = v_world;
    stage_output.v_normal = v_normal;
    stage_output.v_tangent = v_tangent;
    stage_output.v_uv = v_uv;
    stage_output.v_color = v_color;
    stage_output.v_layers = v_layers;
    stage_output.v_shadow = v_shadow;
    stage_output.v_projection0 = v_projection0;
    stage_output.v_projection1 = v_projection1;
    stage_output.v_masks = v_masks;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_lit_projected_ps_0[] = R"hlsl(static const float2 _225[16] = { float2(0.460799992084503173828125f, -2.40332794189453125f), float2(-0.708607971668243408203125f, -0.88883197307586669921875f), float2(1.92511999607086181640625f, -1.63020801544189453125f), float2(0.791552007198333740234375f, -2.0910079479217529296875f), float2(-0.9369599819183349609375f, -0.4352000057697296142578125f), float2(-1.23699200153350830078125f, -1.2267520427703857421875f), float2(1.7602560520172119140625f, -0.771071970462799072265625f), float2(-0.0511999987065792083740234375f, 0.10751999914646148681640625f), float2(-1.24108803272247314453125f, 1.16735994815826416015625f), float2(-1.89952003955841064453125f, -0.0040959999896585941314697265625f), float2(0.662527978420257568359375f, 0.18124799430370330810546875f), float2(0.700416028499603271484375f, 0.2795520126819610595703125f), float2(0.431104004383087158203125f, 0.83046400547027587890625f), float2(-1.48275196552276611328125f, 2.14527988433837890625f), float2(2.42380809783935546875f, 0.54988801479339599609375f), float2(0.555007994174957275390625f, 1.52678394317626953125f) };
static const float _458[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

cbuffer SceneLights : register(b2)
{
    float4 _143_scene_lights[89] : packoffset(c0);
};

cbuffer SceneMaterial : register(b3)
{
    float4 _374_scene_material[10] : packoffset(c0);
};

cbuffer ScenePass : register(b0)
{
    float4 _430_scene_pass[12] : packoffset(c0);
};

Texture2DArray<float4> plshd00 : register(t2);
SamplerState plshd00_sampler : register(s8);
Texture2DArray<float4> plmask00 : register(t5);
SamplerState plmask00_sampler : register(s11);
Texture2DArray<float4> prjtx0 : register(t3);
SamplerState prjtx0_sampler : register(s9);
Texture2DArray<float4> prjtx1 : register(t4);
SamplerState prjtx1_sampler : register(s10);
Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s6);
Texture2DArray<float4> tx1 : register(t1);
SamplerState tx1_sampler : register(s7);

static float3 v_normal;
static float3 v_world;
static float4 v_shadow;
static float4 v_mask[4];
static float4 v_projector0;
static float4 v_projector1;
static float4 v_uv;
static uint2 v_layers;
static float4 out_color;
static float4 v_color;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_uv : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_shadow : TEXCOORD4;
    float4 v_projector0 : TEXCOORD5;
    float4 v_projector1 : TEXCOORD6;
    float4 v_mask[4] : TEXCOORD7;
    nointerpolation uint2 v_layers : TEXCOORD11;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

bool light_space(float4 position, out float2 uv, inout float depth)
{
    float3 p = position.xyz / position.w.xxx;
    uv = float2((p.x * 0.5f) + 0.5f, 0.5f - (p.y * 0.5f));
    depth = p.z;
    bool _107 = abs(p.x) < 1.0f;
    bool _114;
    if (_107)
    {
        _114 = abs(p.y) < 1.0f;
    }
    else
    {
        _114 = _107;
    }
    bool _119;
    if (_114)
    {
        _119 = depth > 0.0f;
    }
    else
    {
        _119 = _114;
    }
    bool _124;
    if (_119)
    {
        _124 = depth < 1.0f;
    }
    else
    {
        _124 = _119;
    }
    return _124;
}

float shadow(float4 position)
{
    float4 param = position;
    float2 param_1;
    float param_2;
    bool _135 = light_space(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _135;
    float2 texel = (1.0f / _143_scene_lights[88].x).xx;
    float lit = 0.0f;
    for (int k = 0; k < 16; k++)
    {
        float stored = plshd00.SampleLevel(plshd00_sampler, float3(uv + (_225[k] * texel), 0.0f), 0.0f).x;
        if (stored < depth)
        {
            lit += 1.0f;
        }
    }
    float _250;
    if (inside)
    {
        _250 = lit / 16.0f;
    }
    else
    {
        _250 = 1.0f;
    }
    return _250;
}

float mask(float4 position)
{
    float4 param = position;
    float2 param_1;
    float param_2;
    bool _267 = light_space(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _267;
    float m = plmask00.Sample(plmask00_sampler, float3(uv, 0.0f)).x;
    return inside ? m : 0.0f;
}

float projector(float4 position, float4 projection, out float2 uv)
{
    float facing = dot(v_normal, projection.xyz);
    float fade = 1.0f - clamp(abs(projection.w - v_world.y) / 3.0f, 0.0f, 1.0f);
    float2 t = ((position.xy / position.w.xx) * 0.5f) + 0.5f.xx;
    uv = float2(t.x, 1.0f - t.y);
    bool _329 = (position.z / position.w) < 1.0f;
    bool _335;
    if (_329)
    {
        _335 = position.z > 0.0f;
    }
    else
    {
        _335 = _329;
    }
    bool _341 = (_335 && (facing > 0.0f)) && (fade > 0.0f);
    bool _349;
    if (_341)
    {
        _349 = all(bool2(t.x > 0.0f.xx.x, t.y > 0.0f.xx.y));
    }
    else
    {
        _349 = _341;
    }
    bool _356;
    if (_349)
    {
        _356 = all(bool2(t.x < 1.0f.xx.x, t.y < 1.0f.xx.y));
    }
    else
    {
        _356 = _349;
    }
    bool reaches = _356;
    float _358;
    if (reaches)
    {
        _358 = facing * fade;
    }
    else
    {
        _358 = 0.0f;
    }
    return _358;
}

float product(float a, float b)
{
    float _69;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _69 = 0.0f;
    }
    else
    {
        _69 = a * b;
    }
    return _69;
}

float3 scaled(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _57 = color * factor;
    bool3 _60 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_60.x ? 0.0f.xxx.x : _57.x, _60.y ? 0.0f.xxx.y : _57.y, _60.z ? 0.0f.xxx.z : _57.z);
}

bool alpha_test(float alpha)
{
    uint function = uint(_374_scene_material[7].x) & 7u;
    float reference = _374_scene_material[7].y;
    bool _386 = alpha < reference;
    bool _392;
    if (_386)
    {
        _392 = (function & 1u) != 0u;
    }
    else
    {
        _392 = _386;
    }
    bool _405;
    if (!_392)
    {
        bool _398 = alpha == reference;
        bool _404;
        if (_398)
        {
            _404 = (function & 2u) != 0u;
        }
        else
        {
            _404 = _398;
        }
        _405 = _404;
    }
    else
    {
        _405 = _392;
    }
    bool _419;
    if (!_405)
    {
        bool _411 = alpha > reference;
        bool _418;
        if (_411)
        {
            _418 = (function & 4u) != 0u;
        }
        else
        {
            _418 = _411;
        }
        _419 = _418;
    }
    else
    {
        _419 = _405;
    }
    return _419;
}

void frag_main()
{
    float3 n = normalize(v_normal);
    float3 to_eye = normalize(_430_scene_pass[8].xyz - v_world);
    float3 reflected = (n * (2.0f * dot(to_eye, n))) - to_eye;
    bool projected = _430_scene_pass[10].x != 0.0f;
    float light_shadow = 1.0f;
    float light_masks[4] = _458;
    float darken = 0.0f;
    float lighten = 0.0f;
    float4 darken_texel = 0.0f.xxxx;
    float4 lighten_texel = 0.0f.xxxx;
    if (projected)
    {
        float4 param = v_shadow;
        light_shadow = shadow(param);
        float4 param_1 = v_mask[0];
        float4 param_2 = v_mask[1];
        float4 param_3 = v_mask[2];
        float4 param_4 = v_mask[3];
        float _493[4] = { mask(param_1), mask(param_2), mask(param_3), mask(param_4) };
        light_masks = _493;
        float4 param_5 = v_projector0;
        float4 param_6 = _143_scene_lights[86];
        float2 param_7;
        float _503 = projector(param_5, param_6, param_7);
        float2 darken_uv = param_7;
        darken = _503;
        float4 param_8 = v_projector1;
        float4 param_9 = _143_scene_lights[87];
        float2 param_10;
        float _514 = projector(param_8, param_9, param_10);
        float2 lighten_uv = param_10;
        lighten = _514;
        darken_texel = prjtx0.SampleLevel(prjtx0_sampler, float3(darken_uv, 0.0f), 0.0f);
        lighten_texel = prjtx1.SampleLevel(prjtx1_sampler, float3(lighten_uv, 0.0f), 0.0f);
    }
    float3 diffuse = 0.0f.xxx;
    float3 specular = 0.0f.xxx;
    float3 material_specular = _374_scene_material[4].xyz;
    float _622;
    for (int i = 0; i < 4; i++)
    {
        float4 light_color = _143_scene_lights[42 + i];
        if (light_color.w <= 0.5f)
        {
            continue;
        }
        float3 to_light = _143_scene_lights[3 + i].xyz - v_world;
        float distance2 = dot(to_light, to_light);
        float3 direction = to_light * rsqrt(distance2);
        float3 falloff = _143_scene_lights[11 + i].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _143_scene_lights[27 + i];
        float cosine = dot(direction, _143_scene_lights[19 + i].xyz);
        if (cosine > cone.x)
        {
            _622 = 1.0f;
        }
        else
        {
            _622 = (cosine - cone.y) * cone.z;
        }
        float spot = _622;
        if (spot <= 0.0f)
        {
            continue;
        }
        float through = 1.0f;
        if (projected)
        {
            through = ((i == 0) ? light_shadow : 1.0f) * light_masks[i];
        }
        float param_11 = spot * attenuation;
        float param_12 = through;
        float strength = product(param_11, param_12);
        float3 param_13 = light_color.xyz;
        float param_14 = max(dot(n, direction), 0.0f);
        float3 param_15 = scaled(param_13, param_14);
        float param_16 = strength;
        diffuse += scaled(param_15, param_16);
        float highlight = exp2(30.0f * log2(max(dot(reflected, direction), 9.9999997473787516355514526367188e-06f)));
        float3 param_17 = _143_scene_lights[50 + i].xyz * material_specular;
        float param_18 = highlight;
        float3 param_19 = scaled(param_17, param_18);
        float param_20 = strength;
        specular += scaled(param_19, param_20);
    }
    float3 shade = 1.0f.xxx;
    float2 tex_alpha = _374_scene_material[5].xy;
    float4 base = tx0.Sample(tx0_sampler, float3(v_uv.xy, float(v_layers.x)));
    float3 color = base.xyz * tex_alpha.x;
    float4 detail = tx1.Sample(tx1_sampler, float3(v_uv.zw, float(v_layers.y)));
    float3 detail_color = detail.xyz * tex_alpha.y;
    color += (detail_color * detail.w);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    color += specular;
    if (projected)
    {
        if (darken != 0.0f)
        {
            color -= (dot(darken_texel, 1.0f.xxxx) * darken).xxx;
        }
        float3 _792;
        if (lighten != 0.0f)
        {
            _792 = (lighten_texel.xyz * lighten) * 3.0f;
        }
        else
        {
            _792 = 0.0f.xxx;
        }
        float3 added = _792;
        color = max(color + added, 0.0f.xxx);
    }
    float param_21 = alpha;
    if (!alpha_test(param_21))
    {
        discard;
    }
    out_color = float4(color, alpha) * _430_scene_pass[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_world = stage_input.v_world;
    v_shadow = stage_input.v_shadow;
    v_mask = stage_input.v_mask;
    v_projector0 = stage_input.v_projector0;
    v_projector1 = stage_input.v_projector1;
    v_uv = stage_input.v_uv;
    v_layers = stage_input.v_layers;
    v_color = stage_input.v_color;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_lit_projected_ps_1[] = R"hlsl(static const float2 _225[16] = { float2(0.460799992084503173828125f, -2.40332794189453125f), float2(-0.708607971668243408203125f, -0.88883197307586669921875f), float2(1.92511999607086181640625f, -1.63020801544189453125f), float2(0.791552007198333740234375f, -2.0910079479217529296875f), float2(-0.9369599819183349609375f, -0.4352000057697296142578125f), float2(-1.23699200153350830078125f, -1.2267520427703857421875f), float2(1.7602560520172119140625f, -0.771071970462799072265625f), float2(-0.0511999987065792083740234375f, 0.10751999914646148681640625f), float2(-1.24108803272247314453125f, 1.16735994815826416015625f), float2(-1.89952003955841064453125f, -0.0040959999896585941314697265625f), float2(0.662527978420257568359375f, 0.18124799430370330810546875f), float2(0.700416028499603271484375f, 0.2795520126819610595703125f), float2(0.431104004383087158203125f, 0.83046400547027587890625f), float2(-1.48275196552276611328125f, 2.14527988433837890625f), float2(2.42380809783935546875f, 0.54988801479339599609375f), float2(0.555007994174957275390625f, 1.52678394317626953125f) };
static const float _458[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

cbuffer SceneLights : register(b2)
{
    float4 _143_scene_lights[89] : packoffset(c0);
};

cbuffer SceneMaterial : register(b3)
{
    float4 _374_scene_material[10] : packoffset(c0);
};

cbuffer ScenePass : register(b0)
{
    float4 _430_scene_pass[12] : packoffset(c0);
};

Texture2DArray<float4> plshd00 : register(t2);
SamplerState plshd00_sampler : register(s8);
Texture2DArray<float4> plmask00 : register(t5);
SamplerState plmask00_sampler : register(s11);
Texture2DArray<float4> prjtx0 : register(t3);
SamplerState prjtx0_sampler : register(s9);
Texture2DArray<float4> prjtx1 : register(t4);
SamplerState prjtx1_sampler : register(s10);
Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s6);
Texture2DArray<float4> tx1 : register(t1);
SamplerState tx1_sampler : register(s7);

static float3 v_normal;
static float3 v_world;
static float4 v_shadow;
static float4 v_mask[4];
static float4 v_projector0;
static float4 v_projector1;
static float4 v_uv;
static uint2 v_layers;
static float4 out_color;
static float4 v_color;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_uv : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_shadow : TEXCOORD4;
    float4 v_projector0 : TEXCOORD5;
    float4 v_projector1 : TEXCOORD6;
    float4 v_mask[4] : TEXCOORD7;
    nointerpolation uint2 v_layers : TEXCOORD11;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

bool light_space(float4 position, out float2 uv, inout float depth)
{
    float3 p = position.xyz / position.w.xxx;
    uv = float2((p.x * 0.5f) + 0.5f, 0.5f - (p.y * 0.5f));
    depth = p.z;
    bool _107 = abs(p.x) < 1.0f;
    bool _114;
    if (_107)
    {
        _114 = abs(p.y) < 1.0f;
    }
    else
    {
        _114 = _107;
    }
    bool _119;
    if (_114)
    {
        _119 = depth > 0.0f;
    }
    else
    {
        _119 = _114;
    }
    bool _124;
    if (_119)
    {
        _124 = depth < 1.0f;
    }
    else
    {
        _124 = _119;
    }
    return _124;
}

float shadow(float4 position)
{
    float4 param = position;
    float2 param_1;
    float param_2;
    bool _135 = light_space(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _135;
    float2 texel = (1.0f / _143_scene_lights[88].x).xx;
    float lit = 0.0f;
    for (int k = 0; k < 16; k++)
    {
        float stored = plshd00.SampleLevel(plshd00_sampler, float3(uv + (_225[k] * texel), 0.0f), 0.0f).x;
        if (stored < depth)
        {
            lit += 1.0f;
        }
    }
    float _250;
    if (inside)
    {
        _250 = lit / 16.0f;
    }
    else
    {
        _250 = 1.0f;
    }
    return _250;
}

float mask(float4 position)
{
    float4 param = position;
    float2 param_1;
    float param_2;
    bool _267 = light_space(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _267;
    float m = plmask00.Sample(plmask00_sampler, float3(uv, 0.0f)).x;
    return inside ? m : 0.0f;
}

float projector(float4 position, float4 projection, out float2 uv)
{
    float facing = dot(v_normal, projection.xyz);
    float fade = 1.0f - clamp(abs(projection.w - v_world.y) / 3.0f, 0.0f, 1.0f);
    float2 t = ((position.xy / position.w.xx) * 0.5f) + 0.5f.xx;
    uv = float2(t.x, 1.0f - t.y);
    bool _329 = (position.z / position.w) < 1.0f;
    bool _335;
    if (_329)
    {
        _335 = position.z > 0.0f;
    }
    else
    {
        _335 = _329;
    }
    bool _341 = (_335 && (facing > 0.0f)) && (fade > 0.0f);
    bool _349;
    if (_341)
    {
        _349 = all(bool2(t.x > 0.0f.xx.x, t.y > 0.0f.xx.y));
    }
    else
    {
        _349 = _341;
    }
    bool _356;
    if (_349)
    {
        _356 = all(bool2(t.x < 1.0f.xx.x, t.y < 1.0f.xx.y));
    }
    else
    {
        _356 = _349;
    }
    bool reaches = _356;
    float _358;
    if (reaches)
    {
        _358 = facing * fade;
    }
    else
    {
        _358 = 0.0f;
    }
    return _358;
}

float product(float a, float b)
{
    float _69;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _69 = 0.0f;
    }
    else
    {
        _69 = a * b;
    }
    return _69;
}

float3 scaled(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _57 = color * factor;
    bool3 _60 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_60.x ? 0.0f.xxx.x : _57.x, _60.y ? 0.0f.xxx.y : _57.y, _60.z ? 0.0f.xxx.z : _57.z);
}

bool alpha_test(float alpha)
{
    uint function = uint(_374_scene_material[7].x) & 7u;
    float reference = _374_scene_material[7].y;
    bool _386 = alpha < reference;
    bool _392;
    if (_386)
    {
        _392 = (function & 1u) != 0u;
    }
    else
    {
        _392 = _386;
    }
    bool _405;
    if (!_392)
    {
        bool _398 = alpha == reference;
        bool _404;
        if (_398)
        {
            _404 = (function & 2u) != 0u;
        }
        else
        {
            _404 = _398;
        }
        _405 = _404;
    }
    else
    {
        _405 = _392;
    }
    bool _419;
    if (!_405)
    {
        bool _411 = alpha > reference;
        bool _418;
        if (_411)
        {
            _418 = (function & 4u) != 0u;
        }
        else
        {
            _418 = _411;
        }
        _419 = _418;
    }
    else
    {
        _419 = _405;
    }
    return _419;
}

void frag_main()
{
    float3 n = normalize(v_normal);
    float3 to_eye = normalize(_430_scene_pass[8].xyz - v_world);
    float3 reflected = (n * (2.0f * dot(to_eye, n))) - to_eye;
    bool projected = _430_scene_pass[10].x != 0.0f;
    float light_shadow = 1.0f;
    float light_masks[4] = _458;
    float darken = 0.0f;
    float lighten = 0.0f;
    float4 darken_texel = 0.0f.xxxx;
    float4 lighten_texel = 0.0f.xxxx;
    if (projected)
    {
        float4 param = v_shadow;
        light_shadow = shadow(param);
        float4 param_1 = v_mask[0];
        float4 param_2 = v_mask[1];
        float4 param_3 = v_mask[2];
        float4 param_4 = v_mask[3];
        float _493[4] = { mask(param_1), mask(param_2), mask(param_3), mask(param_4) };
        light_masks = _493;
        float4 param_5 = v_projector0;
        float4 param_6 = _143_scene_lights[86];
        float2 param_7;
        float _503 = projector(param_5, param_6, param_7);
        float2 darken_uv = param_7;
        darken = _503;
        float4 param_8 = v_projector1;
        float4 param_9 = _143_scene_lights[87];
        float2 param_10;
        float _514 = projector(param_8, param_9, param_10);
        float2 lighten_uv = param_10;
        lighten = _514;
        darken_texel = prjtx0.SampleLevel(prjtx0_sampler, float3(darken_uv, 0.0f), 0.0f);
        lighten_texel = prjtx1.SampleLevel(prjtx1_sampler, float3(lighten_uv, 0.0f), 0.0f);
    }
    float3 diffuse = 0.0f.xxx;
    float3 specular = 0.0f.xxx;
    float3 material_specular = _374_scene_material[4].xyz;
    float _622;
    for (int i = 0; i < 4; i++)
    {
        float4 light_color = _143_scene_lights[42 + i];
        if (light_color.w <= 0.5f)
        {
            continue;
        }
        float3 to_light = _143_scene_lights[3 + i].xyz - v_world;
        float distance2 = dot(to_light, to_light);
        float3 direction = to_light * rsqrt(distance2);
        float3 falloff = _143_scene_lights[11 + i].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _143_scene_lights[27 + i];
        float cosine = dot(direction, _143_scene_lights[19 + i].xyz);
        if (cosine > cone.x)
        {
            _622 = 1.0f;
        }
        else
        {
            _622 = (cosine - cone.y) * cone.z;
        }
        float spot = _622;
        if (spot <= 0.0f)
        {
            continue;
        }
        float through = 1.0f;
        if (projected)
        {
            through = ((i == 0) ? light_shadow : 1.0f) * light_masks[i];
        }
        float param_11 = spot * attenuation;
        float param_12 = through;
        float strength = product(param_11, param_12);
        float3 param_13 = light_color.xyz;
        float param_14 = max(dot(n, direction), 0.0f);
        float3 param_15 = scaled(param_13, param_14);
        float param_16 = strength;
        diffuse += scaled(param_15, param_16);
        float highlight = exp2(30.0f * log2(max(dot(reflected, direction), 9.9999997473787516355514526367188e-06f)));
        float3 param_17 = _143_scene_lights[50 + i].xyz * material_specular;
        float param_18 = highlight;
        float3 param_19 = scaled(param_17, param_18);
        float param_20 = strength;
        specular += scaled(param_19, param_20);
    }
    float3 shade = 1.0f.xxx;
    float2 tex_alpha = _374_scene_material[5].xy;
    float4 base = tx0.Sample(tx0_sampler, float3(v_uv.xy, float(v_layers.x)));
    float3 color = base.xyz * tex_alpha.x;
    float4 detail = tx1.Sample(tx1_sampler, float3(v_uv.zw, float(v_layers.y)));
    float3 detail_color = detail.xyz * tex_alpha.y;
    color = lerp(color, detail_color, detail.w.xxx);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    color += specular;
    if (projected)
    {
        if (darken != 0.0f)
        {
            color -= (dot(darken_texel, 1.0f.xxxx) * darken).xxx;
        }
        float3 _792;
        if (lighten != 0.0f)
        {
            _792 = (lighten_texel.xyz * lighten) * 3.0f;
        }
        else
        {
            _792 = 0.0f.xxx;
        }
        float3 added = _792;
        color = max(color + added, 0.0f.xxx);
    }
    float param_21 = alpha;
    if (!alpha_test(param_21))
    {
        discard;
    }
    out_color = float4(color, alpha) * _430_scene_pass[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_world = stage_input.v_world;
    v_shadow = stage_input.v_shadow;
    v_mask = stage_input.v_mask;
    v_projector0 = stage_input.v_projector0;
    v_projector1 = stage_input.v_projector1;
    v_uv = stage_input.v_uv;
    v_layers = stage_input.v_layers;
    v_color = stage_input.v_color;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_lit_projected_ps_2[] = R"hlsl(static const float2 _225[16] = { float2(0.460799992084503173828125f, -2.40332794189453125f), float2(-0.708607971668243408203125f, -0.88883197307586669921875f), float2(1.92511999607086181640625f, -1.63020801544189453125f), float2(0.791552007198333740234375f, -2.0910079479217529296875f), float2(-0.9369599819183349609375f, -0.4352000057697296142578125f), float2(-1.23699200153350830078125f, -1.2267520427703857421875f), float2(1.7602560520172119140625f, -0.771071970462799072265625f), float2(-0.0511999987065792083740234375f, 0.10751999914646148681640625f), float2(-1.24108803272247314453125f, 1.16735994815826416015625f), float2(-1.89952003955841064453125f, -0.0040959999896585941314697265625f), float2(0.662527978420257568359375f, 0.18124799430370330810546875f), float2(0.700416028499603271484375f, 0.2795520126819610595703125f), float2(0.431104004383087158203125f, 0.83046400547027587890625f), float2(-1.48275196552276611328125f, 2.14527988433837890625f), float2(2.42380809783935546875f, 0.54988801479339599609375f), float2(0.555007994174957275390625f, 1.52678394317626953125f) };
static const float _458[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

cbuffer SceneLights : register(b2)
{
    float4 _143_scene_lights[89] : packoffset(c0);
};

cbuffer SceneMaterial : register(b3)
{
    float4 _374_scene_material[10] : packoffset(c0);
};

cbuffer ScenePass : register(b0)
{
    float4 _430_scene_pass[12] : packoffset(c0);
};

Texture2DArray<float4> plshd00 : register(t2);
SamplerState plshd00_sampler : register(s8);
Texture2DArray<float4> plmask00 : register(t5);
SamplerState plmask00_sampler : register(s11);
Texture2DArray<float4> prjtx0 : register(t3);
SamplerState prjtx0_sampler : register(s9);
Texture2DArray<float4> prjtx1 : register(t4);
SamplerState prjtx1_sampler : register(s10);
Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s6);
Texture2DArray<float4> tx1 : register(t1);
SamplerState tx1_sampler : register(s7);

static float3 v_normal;
static float3 v_world;
static float4 v_shadow;
static float4 v_mask[4];
static float4 v_projector0;
static float4 v_projector1;
static float4 v_color;
static float4 v_uv;
static uint2 v_layers;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_uv : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_shadow : TEXCOORD4;
    float4 v_projector0 : TEXCOORD5;
    float4 v_projector1 : TEXCOORD6;
    float4 v_mask[4] : TEXCOORD7;
    nointerpolation uint2 v_layers : TEXCOORD11;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

bool light_space(float4 position, out float2 uv, inout float depth)
{
    float3 p = position.xyz / position.w.xxx;
    uv = float2((p.x * 0.5f) + 0.5f, 0.5f - (p.y * 0.5f));
    depth = p.z;
    bool _107 = abs(p.x) < 1.0f;
    bool _114;
    if (_107)
    {
        _114 = abs(p.y) < 1.0f;
    }
    else
    {
        _114 = _107;
    }
    bool _119;
    if (_114)
    {
        _119 = depth > 0.0f;
    }
    else
    {
        _119 = _114;
    }
    bool _124;
    if (_119)
    {
        _124 = depth < 1.0f;
    }
    else
    {
        _124 = _119;
    }
    return _124;
}

float shadow(float4 position)
{
    float4 param = position;
    float2 param_1;
    float param_2;
    bool _135 = light_space(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _135;
    float2 texel = (1.0f / _143_scene_lights[88].x).xx;
    float lit = 0.0f;
    for (int k = 0; k < 16; k++)
    {
        float stored = plshd00.SampleLevel(plshd00_sampler, float3(uv + (_225[k] * texel), 0.0f), 0.0f).x;
        if (stored < depth)
        {
            lit += 1.0f;
        }
    }
    float _250;
    if (inside)
    {
        _250 = lit / 16.0f;
    }
    else
    {
        _250 = 1.0f;
    }
    return _250;
}

float mask(float4 position)
{
    float4 param = position;
    float2 param_1;
    float param_2;
    bool _267 = light_space(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _267;
    float m = plmask00.Sample(plmask00_sampler, float3(uv, 0.0f)).x;
    return inside ? m : 0.0f;
}

float projector(float4 position, float4 projection, out float2 uv)
{
    float facing = dot(v_normal, projection.xyz);
    float fade = 1.0f - clamp(abs(projection.w - v_world.y) / 3.0f, 0.0f, 1.0f);
    float2 t = ((position.xy / position.w.xx) * 0.5f) + 0.5f.xx;
    uv = float2(t.x, 1.0f - t.y);
    bool _329 = (position.z / position.w) < 1.0f;
    bool _335;
    if (_329)
    {
        _335 = position.z > 0.0f;
    }
    else
    {
        _335 = _329;
    }
    bool _341 = (_335 && (facing > 0.0f)) && (fade > 0.0f);
    bool _349;
    if (_341)
    {
        _349 = all(bool2(t.x > 0.0f.xx.x, t.y > 0.0f.xx.y));
    }
    else
    {
        _349 = _341;
    }
    bool _356;
    if (_349)
    {
        _356 = all(bool2(t.x < 1.0f.xx.x, t.y < 1.0f.xx.y));
    }
    else
    {
        _356 = _349;
    }
    bool reaches = _356;
    float _358;
    if (reaches)
    {
        _358 = facing * fade;
    }
    else
    {
        _358 = 0.0f;
    }
    return _358;
}

float product(float a, float b)
{
    float _69;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _69 = 0.0f;
    }
    else
    {
        _69 = a * b;
    }
    return _69;
}

float3 scaled(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _57 = color * factor;
    bool3 _60 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_60.x ? 0.0f.xxx.x : _57.x, _60.y ? 0.0f.xxx.y : _57.y, _60.z ? 0.0f.xxx.z : _57.z);
}

bool alpha_test(float alpha)
{
    uint function = uint(_374_scene_material[7].x) & 7u;
    float reference = _374_scene_material[7].y;
    bool _386 = alpha < reference;
    bool _392;
    if (_386)
    {
        _392 = (function & 1u) != 0u;
    }
    else
    {
        _392 = _386;
    }
    bool _405;
    if (!_392)
    {
        bool _398 = alpha == reference;
        bool _404;
        if (_398)
        {
            _404 = (function & 2u) != 0u;
        }
        else
        {
            _404 = _398;
        }
        _405 = _404;
    }
    else
    {
        _405 = _392;
    }
    bool _419;
    if (!_405)
    {
        bool _411 = alpha > reference;
        bool _418;
        if (_411)
        {
            _418 = (function & 4u) != 0u;
        }
        else
        {
            _418 = _411;
        }
        _419 = _418;
    }
    else
    {
        _419 = _405;
    }
    return _419;
}

void frag_main()
{
    float3 n = normalize(v_normal);
    float3 to_eye = normalize(_430_scene_pass[8].xyz - v_world);
    float3 reflected = (n * (2.0f * dot(to_eye, n))) - to_eye;
    bool projected = _430_scene_pass[10].x != 0.0f;
    float light_shadow = 1.0f;
    float light_masks[4] = _458;
    float darken = 0.0f;
    float lighten = 0.0f;
    float4 darken_texel = 0.0f.xxxx;
    float4 lighten_texel = 0.0f.xxxx;
    if (projected)
    {
        float4 param = v_shadow;
        light_shadow = shadow(param);
        float4 param_1 = v_mask[0];
        float4 param_2 = v_mask[1];
        float4 param_3 = v_mask[2];
        float4 param_4 = v_mask[3];
        float _493[4] = { mask(param_1), mask(param_2), mask(param_3), mask(param_4) };
        light_masks = _493;
        float4 param_5 = v_projector0;
        float4 param_6 = _143_scene_lights[86];
        float2 param_7;
        float _503 = projector(param_5, param_6, param_7);
        float2 darken_uv = param_7;
        darken = _503;
        float4 param_8 = v_projector1;
        float4 param_9 = _143_scene_lights[87];
        float2 param_10;
        float _514 = projector(param_8, param_9, param_10);
        float2 lighten_uv = param_10;
        lighten = _514;
        darken_texel = prjtx0.SampleLevel(prjtx0_sampler, float3(darken_uv, 0.0f), 0.0f);
        lighten_texel = prjtx1.SampleLevel(prjtx1_sampler, float3(lighten_uv, 0.0f), 0.0f);
    }
    float3 diffuse = 0.0f.xxx;
    float3 specular = 0.0f.xxx;
    float3 material_specular = _374_scene_material[4].xyz;
    float _622;
    for (int i = 0; i < 4; i++)
    {
        float4 light_color = _143_scene_lights[42 + i];
        if (light_color.w <= 0.5f)
        {
            continue;
        }
        float3 to_light = _143_scene_lights[3 + i].xyz - v_world;
        float distance2 = dot(to_light, to_light);
        float3 direction = to_light * rsqrt(distance2);
        float3 falloff = _143_scene_lights[11 + i].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _143_scene_lights[27 + i];
        float cosine = dot(direction, _143_scene_lights[19 + i].xyz);
        if (cosine > cone.x)
        {
            _622 = 1.0f;
        }
        else
        {
            _622 = (cosine - cone.y) * cone.z;
        }
        float spot = _622;
        if (spot <= 0.0f)
        {
            continue;
        }
        float through = 1.0f;
        if (projected)
        {
            through = ((i == 0) ? light_shadow : 1.0f) * light_masks[i];
        }
        float param_11 = spot * attenuation;
        float param_12 = through;
        float strength = product(param_11, param_12);
        float3 param_13 = light_color.xyz;
        float param_14 = max(dot(n, direction), 0.0f);
        float3 param_15 = scaled(param_13, param_14);
        float param_16 = strength;
        diffuse += scaled(param_15, param_16);
        float highlight = exp2(30.0f * log2(max(dot(reflected, direction), 9.9999997473787516355514526367188e-06f)));
        float3 param_17 = _143_scene_lights[50 + i].xyz * material_specular;
        float param_18 = highlight;
        float3 param_19 = scaled(param_17, param_18);
        float param_20 = strength;
        specular += scaled(param_19, param_20);
    }
    float3 shade = v_color.xyz + diffuse;
    float2 tex_alpha = _374_scene_material[5].xy;
    float4 base = tx0.Sample(tx0_sampler, float3(v_uv.xy, float(v_layers.x)));
    float3 color = base.xyz * tex_alpha.x;
    color *= shade;
    float4 detail = tx1.Sample(tx1_sampler, float3(v_uv.zw, float(v_layers.y)));
    float3 detail_color = detail.xyz * tex_alpha.y;
    color += (detail_color * detail.w);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    color += specular;
    if (projected)
    {
        if (darken != 0.0f)
        {
            color -= (dot(darken_texel, 1.0f.xxxx) * darken).xxx;
        }
        float3 _799;
        if (lighten != 0.0f)
        {
            _799 = (lighten_texel.xyz * lighten) * 3.0f;
        }
        else
        {
            _799 = 0.0f.xxx;
        }
        float3 added = _799;
        color = max(color + added, 0.0f.xxx);
    }
    float param_21 = alpha;
    if (!alpha_test(param_21))
    {
        discard;
    }
    out_color = float4(color, alpha) * _430_scene_pass[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_world = stage_input.v_world;
    v_shadow = stage_input.v_shadow;
    v_mask = stage_input.v_mask;
    v_projector0 = stage_input.v_projector0;
    v_projector1 = stage_input.v_projector1;
    v_color = stage_input.v_color;
    v_uv = stage_input.v_uv;
    v_layers = stage_input.v_layers;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_lit_projected_ps_3[] = R"hlsl(static const float2 _225[16] = { float2(0.460799992084503173828125f, -2.40332794189453125f), float2(-0.708607971668243408203125f, -0.88883197307586669921875f), float2(1.92511999607086181640625f, -1.63020801544189453125f), float2(0.791552007198333740234375f, -2.0910079479217529296875f), float2(-0.9369599819183349609375f, -0.4352000057697296142578125f), float2(-1.23699200153350830078125f, -1.2267520427703857421875f), float2(1.7602560520172119140625f, -0.771071970462799072265625f), float2(-0.0511999987065792083740234375f, 0.10751999914646148681640625f), float2(-1.24108803272247314453125f, 1.16735994815826416015625f), float2(-1.89952003955841064453125f, -0.0040959999896585941314697265625f), float2(0.662527978420257568359375f, 0.18124799430370330810546875f), float2(0.700416028499603271484375f, 0.2795520126819610595703125f), float2(0.431104004383087158203125f, 0.83046400547027587890625f), float2(-1.48275196552276611328125f, 2.14527988433837890625f), float2(2.42380809783935546875f, 0.54988801479339599609375f), float2(0.555007994174957275390625f, 1.52678394317626953125f) };
static const float _458[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

cbuffer SceneLights : register(b2)
{
    float4 _143_scene_lights[89] : packoffset(c0);
};

cbuffer SceneMaterial : register(b3)
{
    float4 _374_scene_material[10] : packoffset(c0);
};

cbuffer ScenePass : register(b0)
{
    float4 _430_scene_pass[12] : packoffset(c0);
};

Texture2DArray<float4> plshd00 : register(t2);
SamplerState plshd00_sampler : register(s8);
Texture2DArray<float4> plmask00 : register(t5);
SamplerState plmask00_sampler : register(s11);
Texture2DArray<float4> prjtx0 : register(t3);
SamplerState prjtx0_sampler : register(s9);
Texture2DArray<float4> prjtx1 : register(t4);
SamplerState prjtx1_sampler : register(s10);
Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s6);
Texture2DArray<float4> tx1 : register(t1);
SamplerState tx1_sampler : register(s7);

static float3 v_normal;
static float3 v_world;
static float4 v_shadow;
static float4 v_mask[4];
static float4 v_projector0;
static float4 v_projector1;
static float4 v_color;
static float4 v_uv;
static uint2 v_layers;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_uv : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_shadow : TEXCOORD4;
    float4 v_projector0 : TEXCOORD5;
    float4 v_projector1 : TEXCOORD6;
    float4 v_mask[4] : TEXCOORD7;
    nointerpolation uint2 v_layers : TEXCOORD11;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

bool light_space(float4 position, out float2 uv, inout float depth)
{
    float3 p = position.xyz / position.w.xxx;
    uv = float2((p.x * 0.5f) + 0.5f, 0.5f - (p.y * 0.5f));
    depth = p.z;
    bool _107 = abs(p.x) < 1.0f;
    bool _114;
    if (_107)
    {
        _114 = abs(p.y) < 1.0f;
    }
    else
    {
        _114 = _107;
    }
    bool _119;
    if (_114)
    {
        _119 = depth > 0.0f;
    }
    else
    {
        _119 = _114;
    }
    bool _124;
    if (_119)
    {
        _124 = depth < 1.0f;
    }
    else
    {
        _124 = _119;
    }
    return _124;
}

float shadow(float4 position)
{
    float4 param = position;
    float2 param_1;
    float param_2;
    bool _135 = light_space(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _135;
    float2 texel = (1.0f / _143_scene_lights[88].x).xx;
    float lit = 0.0f;
    for (int k = 0; k < 16; k++)
    {
        float stored = plshd00.SampleLevel(plshd00_sampler, float3(uv + (_225[k] * texel), 0.0f), 0.0f).x;
        if (stored < depth)
        {
            lit += 1.0f;
        }
    }
    float _250;
    if (inside)
    {
        _250 = lit / 16.0f;
    }
    else
    {
        _250 = 1.0f;
    }
    return _250;
}

float mask(float4 position)
{
    float4 param = position;
    float2 param_1;
    float param_2;
    bool _267 = light_space(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _267;
    float m = plmask00.Sample(plmask00_sampler, float3(uv, 0.0f)).x;
    return inside ? m : 0.0f;
}

float projector(float4 position, float4 projection, out float2 uv)
{
    float facing = dot(v_normal, projection.xyz);
    float fade = 1.0f - clamp(abs(projection.w - v_world.y) / 3.0f, 0.0f, 1.0f);
    float2 t = ((position.xy / position.w.xx) * 0.5f) + 0.5f.xx;
    uv = float2(t.x, 1.0f - t.y);
    bool _329 = (position.z / position.w) < 1.0f;
    bool _335;
    if (_329)
    {
        _335 = position.z > 0.0f;
    }
    else
    {
        _335 = _329;
    }
    bool _341 = (_335 && (facing > 0.0f)) && (fade > 0.0f);
    bool _349;
    if (_341)
    {
        _349 = all(bool2(t.x > 0.0f.xx.x, t.y > 0.0f.xx.y));
    }
    else
    {
        _349 = _341;
    }
    bool _356;
    if (_349)
    {
        _356 = all(bool2(t.x < 1.0f.xx.x, t.y < 1.0f.xx.y));
    }
    else
    {
        _356 = _349;
    }
    bool reaches = _356;
    float _358;
    if (reaches)
    {
        _358 = facing * fade;
    }
    else
    {
        _358 = 0.0f;
    }
    return _358;
}

float product(float a, float b)
{
    float _69;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _69 = 0.0f;
    }
    else
    {
        _69 = a * b;
    }
    return _69;
}

float3 scaled(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _57 = color * factor;
    bool3 _60 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_60.x ? 0.0f.xxx.x : _57.x, _60.y ? 0.0f.xxx.y : _57.y, _60.z ? 0.0f.xxx.z : _57.z);
}

bool alpha_test(float alpha)
{
    uint function = uint(_374_scene_material[7].x) & 7u;
    float reference = _374_scene_material[7].y;
    bool _386 = alpha < reference;
    bool _392;
    if (_386)
    {
        _392 = (function & 1u) != 0u;
    }
    else
    {
        _392 = _386;
    }
    bool _405;
    if (!_392)
    {
        bool _398 = alpha == reference;
        bool _404;
        if (_398)
        {
            _404 = (function & 2u) != 0u;
        }
        else
        {
            _404 = _398;
        }
        _405 = _404;
    }
    else
    {
        _405 = _392;
    }
    bool _419;
    if (!_405)
    {
        bool _411 = alpha > reference;
        bool _418;
        if (_411)
        {
            _418 = (function & 4u) != 0u;
        }
        else
        {
            _418 = _411;
        }
        _419 = _418;
    }
    else
    {
        _419 = _405;
    }
    return _419;
}

void frag_main()
{
    float3 n = normalize(v_normal);
    float3 to_eye = normalize(_430_scene_pass[8].xyz - v_world);
    float3 reflected = (n * (2.0f * dot(to_eye, n))) - to_eye;
    bool projected = _430_scene_pass[10].x != 0.0f;
    float light_shadow = 1.0f;
    float light_masks[4] = _458;
    float darken = 0.0f;
    float lighten = 0.0f;
    float4 darken_texel = 0.0f.xxxx;
    float4 lighten_texel = 0.0f.xxxx;
    if (projected)
    {
        float4 param = v_shadow;
        light_shadow = shadow(param);
        float4 param_1 = v_mask[0];
        float4 param_2 = v_mask[1];
        float4 param_3 = v_mask[2];
        float4 param_4 = v_mask[3];
        float _493[4] = { mask(param_1), mask(param_2), mask(param_3), mask(param_4) };
        light_masks = _493;
        float4 param_5 = v_projector0;
        float4 param_6 = _143_scene_lights[86];
        float2 param_7;
        float _503 = projector(param_5, param_6, param_7);
        float2 darken_uv = param_7;
        darken = _503;
        float4 param_8 = v_projector1;
        float4 param_9 = _143_scene_lights[87];
        float2 param_10;
        float _514 = projector(param_8, param_9, param_10);
        float2 lighten_uv = param_10;
        lighten = _514;
        darken_texel = prjtx0.SampleLevel(prjtx0_sampler, float3(darken_uv, 0.0f), 0.0f);
        lighten_texel = prjtx1.SampleLevel(prjtx1_sampler, float3(lighten_uv, 0.0f), 0.0f);
    }
    float3 diffuse = 0.0f.xxx;
    float3 specular = 0.0f.xxx;
    float3 material_specular = _374_scene_material[4].xyz;
    float _622;
    for (int i = 0; i < 4; i++)
    {
        float4 light_color = _143_scene_lights[42 + i];
        if (light_color.w <= 0.5f)
        {
            continue;
        }
        float3 to_light = _143_scene_lights[3 + i].xyz - v_world;
        float distance2 = dot(to_light, to_light);
        float3 direction = to_light * rsqrt(distance2);
        float3 falloff = _143_scene_lights[11 + i].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _143_scene_lights[27 + i];
        float cosine = dot(direction, _143_scene_lights[19 + i].xyz);
        if (cosine > cone.x)
        {
            _622 = 1.0f;
        }
        else
        {
            _622 = (cosine - cone.y) * cone.z;
        }
        float spot = _622;
        if (spot <= 0.0f)
        {
            continue;
        }
        float through = 1.0f;
        if (projected)
        {
            through = ((i == 0) ? light_shadow : 1.0f) * light_masks[i];
        }
        float param_11 = spot * attenuation;
        float param_12 = through;
        float strength = product(param_11, param_12);
        float3 param_13 = light_color.xyz;
        float param_14 = max(dot(n, direction), 0.0f);
        float3 param_15 = scaled(param_13, param_14);
        float param_16 = strength;
        diffuse += scaled(param_15, param_16);
        float highlight = exp2(30.0f * log2(max(dot(reflected, direction), 9.9999997473787516355514526367188e-06f)));
        float3 param_17 = _143_scene_lights[50 + i].xyz * material_specular;
        float param_18 = highlight;
        float3 param_19 = scaled(param_17, param_18);
        float param_20 = strength;
        specular += scaled(param_19, param_20);
    }
    float3 shade = v_color.xyz + diffuse;
    float2 tex_alpha = _374_scene_material[5].xy;
    float4 base = tx0.Sample(tx0_sampler, float3(v_uv.xy, float(v_layers.x)));
    float3 color = base.xyz * tex_alpha.x;
    float4 detail = tx1.Sample(tx1_sampler, float3(v_uv.zw, float(v_layers.y)));
    float3 detail_color = detail.xyz * tex_alpha.y;
    detail_color *= shade;
    color = lerp(color, detail_color, detail.w.xxx);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    color += specular;
    if (projected)
    {
        if (darken != 0.0f)
        {
            color -= (dot(darken_texel, 1.0f.xxxx) * darken).xxx;
        }
        float3 _799;
        if (lighten != 0.0f)
        {
            _799 = (lighten_texel.xyz * lighten) * 3.0f;
        }
        else
        {
            _799 = 0.0f.xxx;
        }
        float3 added = _799;
        color = max(color + added, 0.0f.xxx);
    }
    float param_21 = alpha;
    if (!alpha_test(param_21))
    {
        discard;
    }
    out_color = float4(color, alpha) * _430_scene_pass[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_world = stage_input.v_world;
    v_shadow = stage_input.v_shadow;
    v_mask = stage_input.v_mask;
    v_projector0 = stage_input.v_projector0;
    v_projector1 = stage_input.v_projector1;
    v_color = stage_input.v_color;
    v_uv = stage_input.v_uv;
    v_layers = stage_input.v_layers;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_lit_projected_ps_4[] = R"hlsl(static const float2 _225[16] = { float2(0.460799992084503173828125f, -2.40332794189453125f), float2(-0.708607971668243408203125f, -0.88883197307586669921875f), float2(1.92511999607086181640625f, -1.63020801544189453125f), float2(0.791552007198333740234375f, -2.0910079479217529296875f), float2(-0.9369599819183349609375f, -0.4352000057697296142578125f), float2(-1.23699200153350830078125f, -1.2267520427703857421875f), float2(1.7602560520172119140625f, -0.771071970462799072265625f), float2(-0.0511999987065792083740234375f, 0.10751999914646148681640625f), float2(-1.24108803272247314453125f, 1.16735994815826416015625f), float2(-1.89952003955841064453125f, -0.0040959999896585941314697265625f), float2(0.662527978420257568359375f, 0.18124799430370330810546875f), float2(0.700416028499603271484375f, 0.2795520126819610595703125f), float2(0.431104004383087158203125f, 0.83046400547027587890625f), float2(-1.48275196552276611328125f, 2.14527988433837890625f), float2(2.42380809783935546875f, 0.54988801479339599609375f), float2(0.555007994174957275390625f, 1.52678394317626953125f) };
static const float _458[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

cbuffer SceneLights : register(b2)
{
    float4 _143_scene_lights[89] : packoffset(c0);
};

cbuffer SceneMaterial : register(b3)
{
    float4 _374_scene_material[10] : packoffset(c0);
};

cbuffer ScenePass : register(b0)
{
    float4 _430_scene_pass[12] : packoffset(c0);
};

Texture2DArray<float4> plshd00 : register(t1);
SamplerState plshd00_sampler : register(s6);
Texture2DArray<float4> plmask00 : register(t4);
SamplerState plmask00_sampler : register(s9);
Texture2DArray<float4> prjtx0 : register(t2);
SamplerState prjtx0_sampler : register(s7);
Texture2DArray<float4> prjtx1 : register(t3);
SamplerState prjtx1_sampler : register(s8);
Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s5);

static float3 v_normal;
static float3 v_world;
static float4 v_shadow;
static float4 v_mask[4];
static float4 v_projector0;
static float4 v_projector1;
static float4 v_color;
static float4 v_uv;
static uint2 v_layers;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_uv : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_shadow : TEXCOORD4;
    float4 v_projector0 : TEXCOORD5;
    float4 v_projector1 : TEXCOORD6;
    float4 v_mask[4] : TEXCOORD7;
    nointerpolation uint2 v_layers : TEXCOORD11;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

bool light_space(float4 position, out float2 uv, inout float depth)
{
    float3 p = position.xyz / position.w.xxx;
    uv = float2((p.x * 0.5f) + 0.5f, 0.5f - (p.y * 0.5f));
    depth = p.z;
    bool _107 = abs(p.x) < 1.0f;
    bool _114;
    if (_107)
    {
        _114 = abs(p.y) < 1.0f;
    }
    else
    {
        _114 = _107;
    }
    bool _119;
    if (_114)
    {
        _119 = depth > 0.0f;
    }
    else
    {
        _119 = _114;
    }
    bool _124;
    if (_119)
    {
        _124 = depth < 1.0f;
    }
    else
    {
        _124 = _119;
    }
    return _124;
}

float shadow(float4 position)
{
    float4 param = position;
    float2 param_1;
    float param_2;
    bool _135 = light_space(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _135;
    float2 texel = (1.0f / _143_scene_lights[88].x).xx;
    float lit = 0.0f;
    for (int k = 0; k < 16; k++)
    {
        float stored = plshd00.SampleLevel(plshd00_sampler, float3(uv + (_225[k] * texel), 0.0f), 0.0f).x;
        if (stored < depth)
        {
            lit += 1.0f;
        }
    }
    float _250;
    if (inside)
    {
        _250 = lit / 16.0f;
    }
    else
    {
        _250 = 1.0f;
    }
    return _250;
}

float mask(float4 position)
{
    float4 param = position;
    float2 param_1;
    float param_2;
    bool _267 = light_space(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _267;
    float m = plmask00.Sample(plmask00_sampler, float3(uv, 0.0f)).x;
    return inside ? m : 0.0f;
}

float projector(float4 position, float4 projection, out float2 uv)
{
    float facing = dot(v_normal, projection.xyz);
    float fade = 1.0f - clamp(abs(projection.w - v_world.y) / 3.0f, 0.0f, 1.0f);
    float2 t = ((position.xy / position.w.xx) * 0.5f) + 0.5f.xx;
    uv = float2(t.x, 1.0f - t.y);
    bool _329 = (position.z / position.w) < 1.0f;
    bool _335;
    if (_329)
    {
        _335 = position.z > 0.0f;
    }
    else
    {
        _335 = _329;
    }
    bool _341 = (_335 && (facing > 0.0f)) && (fade > 0.0f);
    bool _349;
    if (_341)
    {
        _349 = all(bool2(t.x > 0.0f.xx.x, t.y > 0.0f.xx.y));
    }
    else
    {
        _349 = _341;
    }
    bool _356;
    if (_349)
    {
        _356 = all(bool2(t.x < 1.0f.xx.x, t.y < 1.0f.xx.y));
    }
    else
    {
        _356 = _349;
    }
    bool reaches = _356;
    float _358;
    if (reaches)
    {
        _358 = facing * fade;
    }
    else
    {
        _358 = 0.0f;
    }
    return _358;
}

float product(float a, float b)
{
    float _69;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _69 = 0.0f;
    }
    else
    {
        _69 = a * b;
    }
    return _69;
}

float3 scaled(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _57 = color * factor;
    bool3 _60 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_60.x ? 0.0f.xxx.x : _57.x, _60.y ? 0.0f.xxx.y : _57.y, _60.z ? 0.0f.xxx.z : _57.z);
}

bool alpha_test(float alpha)
{
    uint function = uint(_374_scene_material[7].x) & 7u;
    float reference = _374_scene_material[7].y;
    bool _386 = alpha < reference;
    bool _392;
    if (_386)
    {
        _392 = (function & 1u) != 0u;
    }
    else
    {
        _392 = _386;
    }
    bool _405;
    if (!_392)
    {
        bool _398 = alpha == reference;
        bool _404;
        if (_398)
        {
            _404 = (function & 2u) != 0u;
        }
        else
        {
            _404 = _398;
        }
        _405 = _404;
    }
    else
    {
        _405 = _392;
    }
    bool _419;
    if (!_405)
    {
        bool _411 = alpha > reference;
        bool _418;
        if (_411)
        {
            _418 = (function & 4u) != 0u;
        }
        else
        {
            _418 = _411;
        }
        _419 = _418;
    }
    else
    {
        _419 = _405;
    }
    return _419;
}

void frag_main()
{
    float3 n = normalize(v_normal);
    float3 to_eye = normalize(_430_scene_pass[8].xyz - v_world);
    float3 reflected = (n * (2.0f * dot(to_eye, n))) - to_eye;
    bool projected = _430_scene_pass[10].x != 0.0f;
    float light_shadow = 1.0f;
    float light_masks[4] = _458;
    float darken = 0.0f;
    float lighten = 0.0f;
    float4 darken_texel = 0.0f.xxxx;
    float4 lighten_texel = 0.0f.xxxx;
    if (projected)
    {
        float4 param = v_shadow;
        light_shadow = shadow(param);
        float4 param_1 = v_mask[0];
        float4 param_2 = v_mask[1];
        float4 param_3 = v_mask[2];
        float4 param_4 = v_mask[3];
        float _493[4] = { mask(param_1), mask(param_2), mask(param_3), mask(param_4) };
        light_masks = _493;
        float4 param_5 = v_projector0;
        float4 param_6 = _143_scene_lights[86];
        float2 param_7;
        float _503 = projector(param_5, param_6, param_7);
        float2 darken_uv = param_7;
        darken = _503;
        float4 param_8 = v_projector1;
        float4 param_9 = _143_scene_lights[87];
        float2 param_10;
        float _514 = projector(param_8, param_9, param_10);
        float2 lighten_uv = param_10;
        lighten = _514;
        darken_texel = prjtx0.SampleLevel(prjtx0_sampler, float3(darken_uv, 0.0f), 0.0f);
        lighten_texel = prjtx1.SampleLevel(prjtx1_sampler, float3(lighten_uv, 0.0f), 0.0f);
    }
    float3 diffuse = 0.0f.xxx;
    float3 specular = 0.0f.xxx;
    float3 material_specular = _374_scene_material[4].xyz;
    float _622;
    for (int i = 0; i < 4; i++)
    {
        float4 light_color = _143_scene_lights[42 + i];
        if (light_color.w <= 0.5f)
        {
            continue;
        }
        float3 to_light = _143_scene_lights[3 + i].xyz - v_world;
        float distance2 = dot(to_light, to_light);
        float3 direction = to_light * rsqrt(distance2);
        float3 falloff = _143_scene_lights[11 + i].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _143_scene_lights[27 + i];
        float cosine = dot(direction, _143_scene_lights[19 + i].xyz);
        if (cosine > cone.x)
        {
            _622 = 1.0f;
        }
        else
        {
            _622 = (cosine - cone.y) * cone.z;
        }
        float spot = _622;
        if (spot <= 0.0f)
        {
            continue;
        }
        float through = 1.0f;
        if (projected)
        {
            through = ((i == 0) ? light_shadow : 1.0f) * light_masks[i];
        }
        float param_11 = spot * attenuation;
        float param_12 = through;
        float strength = product(param_11, param_12);
        float3 param_13 = light_color.xyz;
        float param_14 = max(dot(n, direction), 0.0f);
        float3 param_15 = scaled(param_13, param_14);
        float param_16 = strength;
        diffuse += scaled(param_15, param_16);
        float highlight = exp2(30.0f * log2(max(dot(reflected, direction), 9.9999997473787516355514526367188e-06f)));
        float3 param_17 = _143_scene_lights[50 + i].xyz * material_specular;
        float param_18 = highlight;
        float3 param_19 = scaled(param_17, param_18);
        float param_20 = strength;
        specular += scaled(param_19, param_20);
    }
    float3 shade = v_color.xyz + diffuse;
    float2 tex_alpha = _374_scene_material[5].xy;
    float4 base = tx0.Sample(tx0_sampler, float3(v_uv.xy, float(v_layers.x)));
    float3 color = base.xyz * tex_alpha.x;
    float alpha = clamp(base.w, 0.0f, 1.0f);
    color *= shade;
    color += specular;
    if (projected)
    {
        if (darken != 0.0f)
        {
            color -= (dot(darken_texel, 1.0f.xxxx) * darken).xxx;
        }
        float3 _769;
        if (lighten != 0.0f)
        {
            _769 = (lighten_texel.xyz * lighten) * 3.0f;
        }
        else
        {
            _769 = 0.0f.xxx;
        }
        float3 added = _769;
        color = max(color + added, 0.0f.xxx);
    }
    float param_21 = alpha;
    if (!alpha_test(param_21))
    {
        discard;
    }
    out_color = float4(color, alpha) * _430_scene_pass[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_world = stage_input.v_world;
    v_shadow = stage_input.v_shadow;
    v_mask = stage_input.v_mask;
    v_projector0 = stage_input.v_projector0;
    v_projector1 = stage_input.v_projector1;
    v_color = stage_input.v_color;
    v_uv = stage_input.v_uv;
    v_layers = stage_input.v_layers;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_lit_projected_ps_5[] = R"hlsl(static const float2 _225[16] = { float2(0.460799992084503173828125f, -2.40332794189453125f), float2(-0.708607971668243408203125f, -0.88883197307586669921875f), float2(1.92511999607086181640625f, -1.63020801544189453125f), float2(0.791552007198333740234375f, -2.0910079479217529296875f), float2(-0.9369599819183349609375f, -0.4352000057697296142578125f), float2(-1.23699200153350830078125f, -1.2267520427703857421875f), float2(1.7602560520172119140625f, -0.771071970462799072265625f), float2(-0.0511999987065792083740234375f, 0.10751999914646148681640625f), float2(-1.24108803272247314453125f, 1.16735994815826416015625f), float2(-1.89952003955841064453125f, -0.0040959999896585941314697265625f), float2(0.662527978420257568359375f, 0.18124799430370330810546875f), float2(0.700416028499603271484375f, 0.2795520126819610595703125f), float2(0.431104004383087158203125f, 0.83046400547027587890625f), float2(-1.48275196552276611328125f, 2.14527988433837890625f), float2(2.42380809783935546875f, 0.54988801479339599609375f), float2(0.555007994174957275390625f, 1.52678394317626953125f) };
static const float _458[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

cbuffer SceneLights : register(b2)
{
    float4 _143_scene_lights[89] : packoffset(c0);
};

cbuffer SceneMaterial : register(b3)
{
    float4 _374_scene_material[10] : packoffset(c0);
};

cbuffer ScenePass : register(b0)
{
    float4 _430_scene_pass[12] : packoffset(c0);
};

Texture2DArray<float4> plshd00 : register(t2);
SamplerState plshd00_sampler : register(s8);
Texture2DArray<float4> plmask00 : register(t5);
SamplerState plmask00_sampler : register(s11);
Texture2DArray<float4> prjtx0 : register(t3);
SamplerState prjtx0_sampler : register(s9);
Texture2DArray<float4> prjtx1 : register(t4);
SamplerState prjtx1_sampler : register(s10);
Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s6);
Texture2DArray<float4> tx1 : register(t1);
SamplerState tx1_sampler : register(s7);

static float3 v_normal;
static float3 v_world;
static float4 v_shadow;
static float4 v_mask[4];
static float4 v_projector0;
static float4 v_projector1;
static float4 v_color;
static float4 v_uv;
static uint2 v_layers;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_uv : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_shadow : TEXCOORD4;
    float4 v_projector0 : TEXCOORD5;
    float4 v_projector1 : TEXCOORD6;
    float4 v_mask[4] : TEXCOORD7;
    nointerpolation uint2 v_layers : TEXCOORD11;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

bool light_space(float4 position, out float2 uv, inout float depth)
{
    float3 p = position.xyz / position.w.xxx;
    uv = float2((p.x * 0.5f) + 0.5f, 0.5f - (p.y * 0.5f));
    depth = p.z;
    bool _107 = abs(p.x) < 1.0f;
    bool _114;
    if (_107)
    {
        _114 = abs(p.y) < 1.0f;
    }
    else
    {
        _114 = _107;
    }
    bool _119;
    if (_114)
    {
        _119 = depth > 0.0f;
    }
    else
    {
        _119 = _114;
    }
    bool _124;
    if (_119)
    {
        _124 = depth < 1.0f;
    }
    else
    {
        _124 = _119;
    }
    return _124;
}

float shadow(float4 position)
{
    float4 param = position;
    float2 param_1;
    float param_2;
    bool _135 = light_space(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _135;
    float2 texel = (1.0f / _143_scene_lights[88].x).xx;
    float lit = 0.0f;
    for (int k = 0; k < 16; k++)
    {
        float stored = plshd00.SampleLevel(plshd00_sampler, float3(uv + (_225[k] * texel), 0.0f), 0.0f).x;
        if (stored < depth)
        {
            lit += 1.0f;
        }
    }
    float _250;
    if (inside)
    {
        _250 = lit / 16.0f;
    }
    else
    {
        _250 = 1.0f;
    }
    return _250;
}

float mask(float4 position)
{
    float4 param = position;
    float2 param_1;
    float param_2;
    bool _267 = light_space(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _267;
    float m = plmask00.Sample(plmask00_sampler, float3(uv, 0.0f)).x;
    return inside ? m : 0.0f;
}

float projector(float4 position, float4 projection, out float2 uv)
{
    float facing = dot(v_normal, projection.xyz);
    float fade = 1.0f - clamp(abs(projection.w - v_world.y) / 3.0f, 0.0f, 1.0f);
    float2 t = ((position.xy / position.w.xx) * 0.5f) + 0.5f.xx;
    uv = float2(t.x, 1.0f - t.y);
    bool _329 = (position.z / position.w) < 1.0f;
    bool _335;
    if (_329)
    {
        _335 = position.z > 0.0f;
    }
    else
    {
        _335 = _329;
    }
    bool _341 = (_335 && (facing > 0.0f)) && (fade > 0.0f);
    bool _349;
    if (_341)
    {
        _349 = all(bool2(t.x > 0.0f.xx.x, t.y > 0.0f.xx.y));
    }
    else
    {
        _349 = _341;
    }
    bool _356;
    if (_349)
    {
        _356 = all(bool2(t.x < 1.0f.xx.x, t.y < 1.0f.xx.y));
    }
    else
    {
        _356 = _349;
    }
    bool reaches = _356;
    float _358;
    if (reaches)
    {
        _358 = facing * fade;
    }
    else
    {
        _358 = 0.0f;
    }
    return _358;
}

float product(float a, float b)
{
    float _69;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _69 = 0.0f;
    }
    else
    {
        _69 = a * b;
    }
    return _69;
}

float3 scaled(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _57 = color * factor;
    bool3 _60 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_60.x ? 0.0f.xxx.x : _57.x, _60.y ? 0.0f.xxx.y : _57.y, _60.z ? 0.0f.xxx.z : _57.z);
}

bool alpha_test(float alpha)
{
    uint function = uint(_374_scene_material[7].x) & 7u;
    float reference = _374_scene_material[7].y;
    bool _386 = alpha < reference;
    bool _392;
    if (_386)
    {
        _392 = (function & 1u) != 0u;
    }
    else
    {
        _392 = _386;
    }
    bool _405;
    if (!_392)
    {
        bool _398 = alpha == reference;
        bool _404;
        if (_398)
        {
            _404 = (function & 2u) != 0u;
        }
        else
        {
            _404 = _398;
        }
        _405 = _404;
    }
    else
    {
        _405 = _392;
    }
    bool _419;
    if (!_405)
    {
        bool _411 = alpha > reference;
        bool _418;
        if (_411)
        {
            _418 = (function & 4u) != 0u;
        }
        else
        {
            _418 = _411;
        }
        _419 = _418;
    }
    else
    {
        _419 = _405;
    }
    return _419;
}

void frag_main()
{
    float3 n = normalize(v_normal);
    float3 to_eye = normalize(_430_scene_pass[8].xyz - v_world);
    float3 reflected = (n * (2.0f * dot(to_eye, n))) - to_eye;
    bool projected = _430_scene_pass[10].x != 0.0f;
    float light_shadow = 1.0f;
    float light_masks[4] = _458;
    float darken = 0.0f;
    float lighten = 0.0f;
    float4 darken_texel = 0.0f.xxxx;
    float4 lighten_texel = 0.0f.xxxx;
    if (projected)
    {
        float4 param = v_shadow;
        light_shadow = shadow(param);
        float4 param_1 = v_mask[0];
        float4 param_2 = v_mask[1];
        float4 param_3 = v_mask[2];
        float4 param_4 = v_mask[3];
        float _493[4] = { mask(param_1), mask(param_2), mask(param_3), mask(param_4) };
        light_masks = _493;
        float4 param_5 = v_projector0;
        float4 param_6 = _143_scene_lights[86];
        float2 param_7;
        float _503 = projector(param_5, param_6, param_7);
        float2 darken_uv = param_7;
        darken = _503;
        float4 param_8 = v_projector1;
        float4 param_9 = _143_scene_lights[87];
        float2 param_10;
        float _514 = projector(param_8, param_9, param_10);
        float2 lighten_uv = param_10;
        lighten = _514;
        darken_texel = prjtx0.SampleLevel(prjtx0_sampler, float3(darken_uv, 0.0f), 0.0f);
        lighten_texel = prjtx1.SampleLevel(prjtx1_sampler, float3(lighten_uv, 0.0f), 0.0f);
    }
    float3 diffuse = 0.0f.xxx;
    float3 specular = 0.0f.xxx;
    float3 material_specular = _374_scene_material[4].xyz;
    float _622;
    for (int i = 0; i < 4; i++)
    {
        float4 light_color = _143_scene_lights[42 + i];
        if (light_color.w <= 0.5f)
        {
            continue;
        }
        float3 to_light = _143_scene_lights[3 + i].xyz - v_world;
        float distance2 = dot(to_light, to_light);
        float3 direction = to_light * rsqrt(distance2);
        float3 falloff = _143_scene_lights[11 + i].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _143_scene_lights[27 + i];
        float cosine = dot(direction, _143_scene_lights[19 + i].xyz);
        if (cosine > cone.x)
        {
            _622 = 1.0f;
        }
        else
        {
            _622 = (cosine - cone.y) * cone.z;
        }
        float spot = _622;
        if (spot <= 0.0f)
        {
            continue;
        }
        float through = 1.0f;
        if (projected)
        {
            through = ((i == 0) ? light_shadow : 1.0f) * light_masks[i];
        }
        float param_11 = spot * attenuation;
        float param_12 = through;
        float strength = product(param_11, param_12);
        float3 param_13 = light_color.xyz;
        float param_14 = max(dot(n, direction), 0.0f);
        float3 param_15 = scaled(param_13, param_14);
        float param_16 = strength;
        diffuse += scaled(param_15, param_16);
        float highlight = exp2(30.0f * log2(max(dot(reflected, direction), 9.9999997473787516355514526367188e-06f)));
        float3 param_17 = _143_scene_lights[50 + i].xyz * material_specular;
        float param_18 = highlight;
        float3 param_19 = scaled(param_17, param_18);
        float param_20 = strength;
        specular += scaled(param_19, param_20);
    }
    float3 shade = v_color.xyz + diffuse;
    float2 tex_alpha = _374_scene_material[5].xy;
    float4 base = tx0.Sample(tx0_sampler, float3(v_uv.xy, float(v_layers.x)));
    float3 color = base.xyz * tex_alpha.x;
    float4 detail = tx1.Sample(tx1_sampler, float3(v_uv.zw, float(v_layers.y)));
    float3 detail_color = detail.xyz * tex_alpha.y;
    color = lerp(color, detail_color, detail.w.xxx);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    color *= shade;
    color += specular;
    if (projected)
    {
        if (darken != 0.0f)
        {
            color -= (dot(darken_texel, 1.0f.xxxx) * darken).xxx;
        }
        float3 _799;
        if (lighten != 0.0f)
        {
            _799 = (lighten_texel.xyz * lighten) * 3.0f;
        }
        else
        {
            _799 = 0.0f.xxx;
        }
        float3 added = _799;
        color = max(color + added, 0.0f.xxx);
    }
    float param_21 = alpha;
    if (!alpha_test(param_21))
    {
        discard;
    }
    out_color = float4(color, alpha) * _430_scene_pass[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_world = stage_input.v_world;
    v_shadow = stage_input.v_shadow;
    v_mask = stage_input.v_mask;
    v_projector0 = stage_input.v_projector0;
    v_projector1 = stage_input.v_projector1;
    v_color = stage_input.v_color;
    v_uv = stage_input.v_uv;
    v_layers = stage_input.v_layers;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_lit_projected_ps_6[] = R"hlsl(static const float2 _225[16] = { float2(0.460799992084503173828125f, -2.40332794189453125f), float2(-0.708607971668243408203125f, -0.88883197307586669921875f), float2(1.92511999607086181640625f, -1.63020801544189453125f), float2(0.791552007198333740234375f, -2.0910079479217529296875f), float2(-0.9369599819183349609375f, -0.4352000057697296142578125f), float2(-1.23699200153350830078125f, -1.2267520427703857421875f), float2(1.7602560520172119140625f, -0.771071970462799072265625f), float2(-0.0511999987065792083740234375f, 0.10751999914646148681640625f), float2(-1.24108803272247314453125f, 1.16735994815826416015625f), float2(-1.89952003955841064453125f, -0.0040959999896585941314697265625f), float2(0.662527978420257568359375f, 0.18124799430370330810546875f), float2(0.700416028499603271484375f, 0.2795520126819610595703125f), float2(0.431104004383087158203125f, 0.83046400547027587890625f), float2(-1.48275196552276611328125f, 2.14527988433837890625f), float2(2.42380809783935546875f, 0.54988801479339599609375f), float2(0.555007994174957275390625f, 1.52678394317626953125f) };
static const float _458[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

cbuffer SceneLights : register(b2)
{
    float4 _143_scene_lights[89] : packoffset(c0);
};

cbuffer SceneMaterial : register(b3)
{
    float4 _374_scene_material[10] : packoffset(c0);
};

cbuffer ScenePass : register(b0)
{
    float4 _430_scene_pass[12] : packoffset(c0);
};

Texture2DArray<float4> plshd00 : register(t2);
SamplerState plshd00_sampler : register(s8);
Texture2DArray<float4> plmask00 : register(t5);
SamplerState plmask00_sampler : register(s11);
Texture2DArray<float4> prjtx0 : register(t3);
SamplerState prjtx0_sampler : register(s9);
Texture2DArray<float4> prjtx1 : register(t4);
SamplerState prjtx1_sampler : register(s10);
Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s6);
Texture2DArray<float4> tx1 : register(t1);
SamplerState tx1_sampler : register(s7);

static float3 v_normal;
static float3 v_world;
static float4 v_shadow;
static float4 v_mask[4];
static float4 v_projector0;
static float4 v_projector1;
static float4 v_color;
static float4 v_uv;
static uint2 v_layers;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_uv : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_shadow : TEXCOORD4;
    float4 v_projector0 : TEXCOORD5;
    float4 v_projector1 : TEXCOORD6;
    float4 v_mask[4] : TEXCOORD7;
    nointerpolation uint2 v_layers : TEXCOORD11;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

bool light_space(float4 position, out float2 uv, inout float depth)
{
    float3 p = position.xyz / position.w.xxx;
    uv = float2((p.x * 0.5f) + 0.5f, 0.5f - (p.y * 0.5f));
    depth = p.z;
    bool _107 = abs(p.x) < 1.0f;
    bool _114;
    if (_107)
    {
        _114 = abs(p.y) < 1.0f;
    }
    else
    {
        _114 = _107;
    }
    bool _119;
    if (_114)
    {
        _119 = depth > 0.0f;
    }
    else
    {
        _119 = _114;
    }
    bool _124;
    if (_119)
    {
        _124 = depth < 1.0f;
    }
    else
    {
        _124 = _119;
    }
    return _124;
}

float shadow(float4 position)
{
    float4 param = position;
    float2 param_1;
    float param_2;
    bool _135 = light_space(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _135;
    float2 texel = (1.0f / _143_scene_lights[88].x).xx;
    float lit = 0.0f;
    for (int k = 0; k < 16; k++)
    {
        float stored = plshd00.SampleLevel(plshd00_sampler, float3(uv + (_225[k] * texel), 0.0f), 0.0f).x;
        if (stored < depth)
        {
            lit += 1.0f;
        }
    }
    float _250;
    if (inside)
    {
        _250 = lit / 16.0f;
    }
    else
    {
        _250 = 1.0f;
    }
    return _250;
}

float mask(float4 position)
{
    float4 param = position;
    float2 param_1;
    float param_2;
    bool _267 = light_space(param, param_1, param_2);
    float2 uv = param_1;
    float depth = param_2;
    bool inside = _267;
    float m = plmask00.Sample(plmask00_sampler, float3(uv, 0.0f)).x;
    return inside ? m : 0.0f;
}

float projector(float4 position, float4 projection, out float2 uv)
{
    float facing = dot(v_normal, projection.xyz);
    float fade = 1.0f - clamp(abs(projection.w - v_world.y) / 3.0f, 0.0f, 1.0f);
    float2 t = ((position.xy / position.w.xx) * 0.5f) + 0.5f.xx;
    uv = float2(t.x, 1.0f - t.y);
    bool _329 = (position.z / position.w) < 1.0f;
    bool _335;
    if (_329)
    {
        _335 = position.z > 0.0f;
    }
    else
    {
        _335 = _329;
    }
    bool _341 = (_335 && (facing > 0.0f)) && (fade > 0.0f);
    bool _349;
    if (_341)
    {
        _349 = all(bool2(t.x > 0.0f.xx.x, t.y > 0.0f.xx.y));
    }
    else
    {
        _349 = _341;
    }
    bool _356;
    if (_349)
    {
        _356 = all(bool2(t.x < 1.0f.xx.x, t.y < 1.0f.xx.y));
    }
    else
    {
        _356 = _349;
    }
    bool reaches = _356;
    float _358;
    if (reaches)
    {
        _358 = facing * fade;
    }
    else
    {
        _358 = 0.0f;
    }
    return _358;
}

float product(float a, float b)
{
    float _69;
    if ((a == 0.0f) || (b == 0.0f))
    {
        _69 = 0.0f;
    }
    else
    {
        _69 = a * b;
    }
    return _69;
}

float3 scaled(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _57 = color * factor;
    bool3 _60 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_60.x ? 0.0f.xxx.x : _57.x, _60.y ? 0.0f.xxx.y : _57.y, _60.z ? 0.0f.xxx.z : _57.z);
}

bool alpha_test(float alpha)
{
    uint function = uint(_374_scene_material[7].x) & 7u;
    float reference = _374_scene_material[7].y;
    bool _386 = alpha < reference;
    bool _392;
    if (_386)
    {
        _392 = (function & 1u) != 0u;
    }
    else
    {
        _392 = _386;
    }
    bool _405;
    if (!_392)
    {
        bool _398 = alpha == reference;
        bool _404;
        if (_398)
        {
            _404 = (function & 2u) != 0u;
        }
        else
        {
            _404 = _398;
        }
        _405 = _404;
    }
    else
    {
        _405 = _392;
    }
    bool _419;
    if (!_405)
    {
        bool _411 = alpha > reference;
        bool _418;
        if (_411)
        {
            _418 = (function & 4u) != 0u;
        }
        else
        {
            _418 = _411;
        }
        _419 = _418;
    }
    else
    {
        _419 = _405;
    }
    return _419;
}

void frag_main()
{
    float3 n = normalize(v_normal);
    float3 to_eye = normalize(_430_scene_pass[8].xyz - v_world);
    float3 reflected = (n * (2.0f * dot(to_eye, n))) - to_eye;
    bool projected = _430_scene_pass[10].x != 0.0f;
    float light_shadow = 1.0f;
    float light_masks[4] = _458;
    float darken = 0.0f;
    float lighten = 0.0f;
    float4 darken_texel = 0.0f.xxxx;
    float4 lighten_texel = 0.0f.xxxx;
    if (projected)
    {
        float4 param = v_shadow;
        light_shadow = shadow(param);
        float4 param_1 = v_mask[0];
        float4 param_2 = v_mask[1];
        float4 param_3 = v_mask[2];
        float4 param_4 = v_mask[3];
        float _493[4] = { mask(param_1), mask(param_2), mask(param_3), mask(param_4) };
        light_masks = _493;
        float4 param_5 = v_projector0;
        float4 param_6 = _143_scene_lights[86];
        float2 param_7;
        float _503 = projector(param_5, param_6, param_7);
        float2 darken_uv = param_7;
        darken = _503;
        float4 param_8 = v_projector1;
        float4 param_9 = _143_scene_lights[87];
        float2 param_10;
        float _514 = projector(param_8, param_9, param_10);
        float2 lighten_uv = param_10;
        lighten = _514;
        darken_texel = prjtx0.SampleLevel(prjtx0_sampler, float3(darken_uv, 0.0f), 0.0f);
        lighten_texel = prjtx1.SampleLevel(prjtx1_sampler, float3(lighten_uv, 0.0f), 0.0f);
    }
    float3 diffuse = 0.0f.xxx;
    float3 specular = 0.0f.xxx;
    float3 material_specular = _374_scene_material[4].xyz;
    float _622;
    for (int i = 0; i < 4; i++)
    {
        float4 light_color = _143_scene_lights[42 + i];
        if (light_color.w <= 0.5f)
        {
            continue;
        }
        float3 to_light = _143_scene_lights[3 + i].xyz - v_world;
        float distance2 = dot(to_light, to_light);
        float3 direction = to_light * rsqrt(distance2);
        float3 falloff = _143_scene_lights[11 + i].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = _143_scene_lights[27 + i];
        float cosine = dot(direction, _143_scene_lights[19 + i].xyz);
        if (cosine > cone.x)
        {
            _622 = 1.0f;
        }
        else
        {
            _622 = (cosine - cone.y) * cone.z;
        }
        float spot = _622;
        if (spot <= 0.0f)
        {
            continue;
        }
        float through = 1.0f;
        if (projected)
        {
            through = ((i == 0) ? light_shadow : 1.0f) * light_masks[i];
        }
        float param_11 = spot * attenuation;
        float param_12 = through;
        float strength = product(param_11, param_12);
        float3 param_13 = light_color.xyz;
        float param_14 = max(dot(n, direction), 0.0f);
        float3 param_15 = scaled(param_13, param_14);
        float param_16 = strength;
        diffuse += scaled(param_15, param_16);
        float highlight = exp2(30.0f * log2(max(dot(reflected, direction), 9.9999997473787516355514526367188e-06f)));
        float3 param_17 = _143_scene_lights[50 + i].xyz * material_specular;
        float param_18 = highlight;
        float3 param_19 = scaled(param_17, param_18);
        float param_20 = strength;
        specular += scaled(param_19, param_20);
    }
    float3 shade = v_color.xyz + diffuse;
    float2 tex_alpha = _374_scene_material[5].xy;
    float4 base = tx0.Sample(tx0_sampler, float3(v_uv.xy, float(v_layers.x)));
    float3 color = base.xyz * tex_alpha.x;
    float4 detail = tx1.Sample(tx1_sampler, float3(v_uv.zw, float(v_layers.y)));
    float3 detail_color = detail.xyz * tex_alpha.y;
    detail_color *= shade;
    color = lerp(color, detail_color, detail.w.xxx);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    color *= shade;
    color += specular;
    if (projected)
    {
        if (darken != 0.0f)
        {
            color -= (dot(darken_texel, 1.0f.xxxx) * darken).xxx;
        }
        float3 _802;
        if (lighten != 0.0f)
        {
            _802 = (lighten_texel.xyz * lighten) * 3.0f;
        }
        else
        {
            _802 = 0.0f.xxx;
        }
        float3 added = _802;
        color = max(color + added, 0.0f.xxx);
    }
    float param_21 = alpha;
    if (!alpha_test(param_21))
    {
        discard;
    }
    out_color = float4(color, alpha) * _430_scene_pass[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    v_normal = stage_input.v_normal;
    v_world = stage_input.v_world;
    v_shadow = stage_input.v_shadow;
    v_mask = stage_input.v_mask;
    v_projector0 = stage_input.v_projector0;
    v_projector1 = stage_input.v_projector1;
    v_color = stage_input.v_color;
    v_uv = stage_input.v_uv;
    v_layers = stage_input.v_layers;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_lit_projected_vs_0[] = R"hlsl(cbuffer SceneLights : register(b2)
{
    float4 _20_scene_lights[89] : packoffset(c0);
};

cbuffer ScenePass : register(b0)
{
    float4 _83_scene_pass[12] : packoffset(c0);
};

cbuffer SceneMaterial : register(b3)
{
    float4 _153_scene_material[10] : packoffset(c0);
};


static float4 gl_Position;
static float4 in_position;
static float3 v_world;
static float3 v_normal;
static float4 in_normal;
static float4 in_offsets01;
static float4 v_uv;
static float2 in_uv0;
static float2 in_uv1;
static float4 v_color;
static float4 in_color;
static float4 v_shadow;
static float4 v_projector0;
static float4 v_projector1;
static float4 v_mask[4];
static uint2 v_layers;
static uint2 in_layers;

struct SPIRV_Cross_Input
{
    float4 in_position : TEXCOORD0;
    float4 in_normal : TEXCOORD1;
    float4 in_color : TEXCOORD3;
    float2 in_uv0 : TEXCOORD4;
    float2 in_uv1 : TEXCOORD5;
    uint2 in_layers : TEXCOORD7;
    float4 in_offsets01 : TEXCOORD8;
};

struct SPIRV_Cross_Output
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_uv : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_shadow : TEXCOORD4;
    float4 v_projector0 : TEXCOORD5;
    float4 v_projector1 : TEXCOORD6;
    float4 v_mask[4] : TEXCOORD7;
    nointerpolation uint2 v_layers : TEXCOORD11;
    float4 gl_Position : SV_Position;
};

float4x4 lights_matrix(int first)
{
    return float4x4(float4(_20_scene_lights[first]), float4(_20_scene_lights[first + 1]), float4(_20_scene_lights[first + 2]), float4(_20_scene_lights[first + 3]));
}

void vert_main()
{
    float4 world = float4(in_position.xyz, 1.0f);
    float4x4 view_projection = float4x4(float4(_83_scene_pass[0]), float4(_83_scene_pass[1]), float4(_83_scene_pass[2]), float4(_83_scene_pass[3]));
    float4 clip = mul(world, view_projection);
    gl_Position = float4(clip.x, -clip.y, clip.z, clip.w);
    v_world = world.xyz;
    v_normal = in_normal.xyz;
    bool alone = _153_scene_material[9].x != 0.0f;
    float4 _161;
    if (alone)
    {
        _161 = _153_scene_material[8];
    }
    else
    {
        _161 = in_offsets01;
    }
    float4 offsets = _161;
    float2 _178 = in_uv0 + offsets.xy;
    v_uv.x = _178.x;
    v_uv.y = _178.y;
    float2 _188 = in_uv1 + offsets.zw;
    v_uv.z = _188.x;
    v_uv.w = _188.y;
    v_color = in_color * _153_scene_material[0];
    int param = 66;
    v_shadow = mul(world, lights_matrix(param));
    int param_1 = 58;
    v_projector0 = mul(world, lights_matrix(param_1));
    int param_2 = 62;
    v_projector1 = mul(world, lights_matrix(param_2));
    for (int i = 0; i < 4; i++)
    {
        int param_3 = 70 + (4 * i);
        v_mask[i] = mul(world, lights_matrix(param_3));
    }
    v_layers = alone ? uint2(0u, 0u) : in_layers;
    gl_Position.y = -gl_Position.y;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_position = stage_input.in_position;
    in_normal = stage_input.in_normal;
    in_offsets01 = stage_input.in_offsets01;
    in_uv0 = stage_input.in_uv0;
    in_uv1 = stage_input.in_uv1;
    in_color = stage_input.in_color;
    in_layers = stage_input.in_layers;
    vert_main();
    SPIRV_Cross_Output stage_output;
    stage_output.gl_Position = gl_Position;
    stage_output.v_world = v_world;
    stage_output.v_normal = v_normal;
    stage_output.v_uv = v_uv;
    stage_output.v_color = v_color;
    stage_output.v_shadow = v_shadow;
    stage_output.v_projector0 = v_projector0;
    stage_output.v_projector1 = v_projector1;
    stage_output.v_mask = v_mask;
    stage_output.v_layers = v_layers;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_lit_projected_vs_1[] = R"hlsl(cbuffer SceneLights : register(b2)
{
    float4 _20_scene_lights[89] : packoffset(c0);
};

cbuffer ScenePass : register(b0)
{
    float4 _83_scene_pass[12] : packoffset(c0);
};

cbuffer SceneMaterial : register(b3)
{
    float4 _153_scene_material[10] : packoffset(c0);
};


static float4 gl_Position;
static float4 in_position;
static float3 v_world;
static float3 v_normal;
static float4 in_normal;
static float4 in_offsets01;
static float4 v_uv;
static float2 in_uv0;
static float4 v_color;
static float4 in_color;
static float4 v_shadow;
static float4 v_projector0;
static float4 v_projector1;
static float4 v_mask[4];
static uint2 v_layers;
static uint2 in_layers;

struct SPIRV_Cross_Input
{
    float4 in_position : TEXCOORD0;
    float4 in_normal : TEXCOORD1;
    float4 in_color : TEXCOORD3;
    float2 in_uv0 : TEXCOORD4;
    uint2 in_layers : TEXCOORD7;
    float4 in_offsets01 : TEXCOORD8;
};

struct SPIRV_Cross_Output
{
    float3 v_world : TEXCOORD0;
    float3 v_normal : TEXCOORD1;
    float4 v_uv : TEXCOORD2;
    float4 v_color : TEXCOORD3;
    float4 v_shadow : TEXCOORD4;
    float4 v_projector0 : TEXCOORD5;
    float4 v_projector1 : TEXCOORD6;
    float4 v_mask[4] : TEXCOORD7;
    nointerpolation uint2 v_layers : TEXCOORD11;
    float4 gl_Position : SV_Position;
};

float4x4 lights_matrix(int first)
{
    return float4x4(float4(_20_scene_lights[first]), float4(_20_scene_lights[first + 1]), float4(_20_scene_lights[first + 2]), float4(_20_scene_lights[first + 3]));
}

void vert_main()
{
    float4 world = float4(in_position.xyz, 1.0f);
    float4x4 view_projection = float4x4(float4(_83_scene_pass[0]), float4(_83_scene_pass[1]), float4(_83_scene_pass[2]), float4(_83_scene_pass[3]));
    float4 clip = mul(world, view_projection);
    gl_Position = float4(clip.x, -clip.y, clip.z, clip.w);
    v_world = world.xyz;
    v_normal = in_normal.xyz;
    bool alone = _153_scene_material[9].x != 0.0f;
    float4 _161;
    if (alone)
    {
        _161 = _153_scene_material[8];
    }
    else
    {
        _161 = in_offsets01;
    }
    float4 offsets = _161;
    float2 _178 = in_uv0 + offsets.xy;
    v_uv.x = _178.x;
    v_uv.y = _178.y;
    v_uv.z = 0.0f;
    v_uv.w = 0.0f;
    v_color = in_color * _153_scene_material[0];
    int param = 66;
    v_shadow = mul(world, lights_matrix(param));
    int param_1 = 58;
    v_projector0 = mul(world, lights_matrix(param_1));
    int param_2 = 62;
    v_projector1 = mul(world, lights_matrix(param_2));
    for (int i = 0; i < 4; i++)
    {
        int param_3 = 70 + (4 * i);
        v_mask[i] = mul(world, lights_matrix(param_3));
    }
    v_layers = alone ? uint2(0u, 0u) : in_layers;
    gl_Position.y = -gl_Position.y;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_position = stage_input.in_position;
    in_normal = stage_input.in_normal;
    in_offsets01 = stage_input.in_offsets01;
    in_uv0 = stage_input.in_uv0;
    in_color = stage_input.in_color;
    in_layers = stage_input.in_layers;
    vert_main();
    SPIRV_Cross_Output stage_output;
    stage_output.gl_Position = gl_Position;
    stage_output.v_world = v_world;
    stage_output.v_normal = v_normal;
    stage_output.v_uv = v_uv;
    stage_output.v_color = v_color;
    stage_output.v_shadow = v_shadow;
    stage_output.v_projector0 = v_projector0;
    stage_output.v_projector1 = v_projector1;
    stage_output.v_mask = v_mask;
    stage_output.v_layers = v_layers;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_vertex_color_ps_0[] = R"hlsl(cbuffer CourseMaterial : register(b3)
{
    float4 _21_material_slots[10] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 _183_pass_slots[12] : packoffset(c0);
};

Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s2);
Texture2DArray<float4> tx1 : register(t1);
SamplerState tx1_sampler : register(s3);

static float4 in_color;
static float4 in_uv;
static uint2 in_layers;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float4 in_color : TEXCOORD0;
    float4 in_uv : TEXCOORD1;
    nointerpolation uint2 in_layers : TEXCOORD2;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

bool AlphaTestPasses(float alpha)
{
    uint function = uint(_21_material_slots[7].x) & 7u;
    float reference = _21_material_slots[7].y;
    if (function == 7u)
    {
        return true;
    }
    if (function == 5u)
    {
        return alpha != reference;
    }
    bool _53 = alpha < reference;
    bool _59;
    if (_53)
    {
        _59 = (function & 1u) != 0u;
    }
    else
    {
        _59 = _53;
    }
    bool _73;
    if (!_59)
    {
        bool _65 = alpha == reference;
        bool _72;
        if (_65)
        {
            _72 = (function & 2u) != 0u;
        }
        else
        {
            _72 = _65;
        }
        _73 = _72;
    }
    else
    {
        _73 = _59;
    }
    bool _87;
    if (!_73)
    {
        bool _79 = alpha > reference;
        bool _86;
        if (_79)
        {
            _86 = (function & 4u) != 0u;
        }
        else
        {
            _86 = _79;
        }
        _87 = _86;
    }
    else
    {
        _87 = _73;
    }
    return _87;
}

void frag_main()
{
    float3 shade = in_color.xyz;
    float2 factors = _21_material_slots[5].xy;
    float alpha_scale = 1.0f;
    float4 base = tx0.Sample(tx0_sampler, float3(in_uv.xy, float(in_layers.x)));
    float3 color = base.xyz * factors.x;
    float4 detail = tx1.Sample(tx1_sampler, float3(in_uv.zw, float(in_layers.y)));
    float3 detail_color = detail.xyz * factors.y;
    float coverage = detail.w * alpha_scale;
    color += (detail_color * coverage);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    if (_183_pass_slots[10].x != 0.0f)
    {
        color = max(color, 0.0f.xxx);
    }
    float param = alpha;
    if (!AlphaTestPasses(param))
    {
        discard;
    }
    out_color = float4(color, alpha) * _183_pass_slots[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_color = stage_input.in_color;
    in_uv = stage_input.in_uv;
    in_layers = stage_input.in_layers;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_vertex_color_ps_1[] = R"hlsl(cbuffer CourseMaterial : register(b3)
{
    float4 _21_material_slots[10] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 _183_pass_slots[12] : packoffset(c0);
};

Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s2);
Texture2DArray<float4> tx1 : register(t1);
SamplerState tx1_sampler : register(s3);

static float4 in_color;
static float4 in_uv;
static uint2 in_layers;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float4 in_color : TEXCOORD0;
    float4 in_uv : TEXCOORD1;
    nointerpolation uint2 in_layers : TEXCOORD2;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

bool AlphaTestPasses(float alpha)
{
    uint function = uint(_21_material_slots[7].x) & 7u;
    float reference = _21_material_slots[7].y;
    if (function == 7u)
    {
        return true;
    }
    if (function == 5u)
    {
        return alpha != reference;
    }
    bool _53 = alpha < reference;
    bool _59;
    if (_53)
    {
        _59 = (function & 1u) != 0u;
    }
    else
    {
        _59 = _53;
    }
    bool _73;
    if (!_59)
    {
        bool _65 = alpha == reference;
        bool _72;
        if (_65)
        {
            _72 = (function & 2u) != 0u;
        }
        else
        {
            _72 = _65;
        }
        _73 = _72;
    }
    else
    {
        _73 = _59;
    }
    bool _87;
    if (!_73)
    {
        bool _79 = alpha > reference;
        bool _86;
        if (_79)
        {
            _86 = (function & 4u) != 0u;
        }
        else
        {
            _86 = _79;
        }
        _87 = _86;
    }
    else
    {
        _87 = _73;
    }
    return _87;
}

void frag_main()
{
    float3 shade = in_color.xyz;
    float2 factors = _21_material_slots[5].xy;
    float alpha_scale = 1.0f;
    float4 base = tx0.Sample(tx0_sampler, float3(in_uv.xy, float(in_layers.x)));
    float3 color = base.xyz * factors.x;
    float4 detail = tx1.Sample(tx1_sampler, float3(in_uv.zw, float(in_layers.y)));
    float3 detail_color = detail.xyz * factors.y;
    float coverage = detail.w * alpha_scale;
    color = lerp(color, detail_color, coverage.xxx);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    if (_183_pass_slots[10].x != 0.0f)
    {
        color = max(color, 0.0f.xxx);
    }
    float param = alpha;
    if (!AlphaTestPasses(param))
    {
        discard;
    }
    out_color = float4(color, alpha) * _183_pass_slots[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_color = stage_input.in_color;
    in_uv = stage_input.in_uv;
    in_layers = stage_input.in_layers;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_vertex_color_ps_2[] = R"hlsl(cbuffer CourseMaterial : register(b3)
{
    float4 _21_material_slots[10] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 _186_pass_slots[12] : packoffset(c0);
};

Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s2);
Texture2DArray<float4> tx1 : register(t1);
SamplerState tx1_sampler : register(s3);

static float4 in_color;
static float4 in_uv;
static uint2 in_layers;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float4 in_color : TEXCOORD0;
    float4 in_uv : TEXCOORD1;
    nointerpolation uint2 in_layers : TEXCOORD2;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

bool AlphaTestPasses(float alpha)
{
    uint function = uint(_21_material_slots[7].x) & 7u;
    float reference = _21_material_slots[7].y;
    if (function == 7u)
    {
        return true;
    }
    if (function == 5u)
    {
        return alpha != reference;
    }
    bool _53 = alpha < reference;
    bool _59;
    if (_53)
    {
        _59 = (function & 1u) != 0u;
    }
    else
    {
        _59 = _53;
    }
    bool _73;
    if (!_59)
    {
        bool _65 = alpha == reference;
        bool _72;
        if (_65)
        {
            _72 = (function & 2u) != 0u;
        }
        else
        {
            _72 = _65;
        }
        _73 = _72;
    }
    else
    {
        _73 = _59;
    }
    bool _87;
    if (!_73)
    {
        bool _79 = alpha > reference;
        bool _86;
        if (_79)
        {
            _86 = (function & 4u) != 0u;
        }
        else
        {
            _86 = _79;
        }
        _87 = _86;
    }
    else
    {
        _87 = _73;
    }
    return _87;
}

void frag_main()
{
    float3 shade = in_color.xyz;
    float2 factors = _21_material_slots[5].xy;
    float alpha_scale = in_color.w;
    float4 base = tx0.Sample(tx0_sampler, float3(in_uv.xy, float(in_layers.x)));
    float3 color = base.xyz * factors.x;
    float4 detail = tx1.Sample(tx1_sampler, float3(in_uv.zw, float(in_layers.y)));
    float3 detail_color = detail.xyz * factors.y;
    float coverage = detail.w * alpha_scale;
    color += (detail_color * coverage);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    if (_186_pass_slots[10].x != 0.0f)
    {
        color = max(color, 0.0f.xxx);
    }
    float param = alpha;
    if (!AlphaTestPasses(param))
    {
        discard;
    }
    out_color = float4(color, alpha) * _186_pass_slots[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_color = stage_input.in_color;
    in_uv = stage_input.in_uv;
    in_layers = stage_input.in_layers;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_vertex_color_ps_3[] = R"hlsl(cbuffer CourseMaterial : register(b3)
{
    float4 _21_material_slots[10] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 _186_pass_slots[12] : packoffset(c0);
};

Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s2);
Texture2DArray<float4> tx1 : register(t1);
SamplerState tx1_sampler : register(s3);

static float4 in_color;
static float4 in_uv;
static uint2 in_layers;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float4 in_color : TEXCOORD0;
    float4 in_uv : TEXCOORD1;
    nointerpolation uint2 in_layers : TEXCOORD2;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

bool AlphaTestPasses(float alpha)
{
    uint function = uint(_21_material_slots[7].x) & 7u;
    float reference = _21_material_slots[7].y;
    if (function == 7u)
    {
        return true;
    }
    if (function == 5u)
    {
        return alpha != reference;
    }
    bool _53 = alpha < reference;
    bool _59;
    if (_53)
    {
        _59 = (function & 1u) != 0u;
    }
    else
    {
        _59 = _53;
    }
    bool _73;
    if (!_59)
    {
        bool _65 = alpha == reference;
        bool _72;
        if (_65)
        {
            _72 = (function & 2u) != 0u;
        }
        else
        {
            _72 = _65;
        }
        _73 = _72;
    }
    else
    {
        _73 = _59;
    }
    bool _87;
    if (!_73)
    {
        bool _79 = alpha > reference;
        bool _86;
        if (_79)
        {
            _86 = (function & 4u) != 0u;
        }
        else
        {
            _86 = _79;
        }
        _87 = _86;
    }
    else
    {
        _87 = _73;
    }
    return _87;
}

void frag_main()
{
    float3 shade = in_color.xyz;
    float2 factors = _21_material_slots[5].xy;
    float alpha_scale = in_color.w;
    float4 base = tx0.Sample(tx0_sampler, float3(in_uv.xy, float(in_layers.x)));
    float3 color = base.xyz * factors.x;
    float4 detail = tx1.Sample(tx1_sampler, float3(in_uv.zw, float(in_layers.y)));
    float3 detail_color = detail.xyz * factors.y;
    float coverage = detail.w * alpha_scale;
    color = lerp(color, detail_color, coverage.xxx);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    if (_186_pass_slots[10].x != 0.0f)
    {
        color = max(color, 0.0f.xxx);
    }
    float param = alpha;
    if (!AlphaTestPasses(param))
    {
        discard;
    }
    out_color = float4(color, alpha) * _186_pass_slots[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_color = stage_input.in_color;
    in_uv = stage_input.in_uv;
    in_layers = stage_input.in_layers;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_vertex_color_ps_4[] = R"hlsl(cbuffer CourseMaterial : register(b3)
{
    float4 _21_material_slots[10] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 _189_pass_slots[12] : packoffset(c0);
};

Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s2);
Texture2DArray<float4> tx1 : register(t1);
SamplerState tx1_sampler : register(s3);

static float4 in_color;
static float4 in_uv;
static uint2 in_layers;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float4 in_color : TEXCOORD0;
    float4 in_uv : TEXCOORD1;
    nointerpolation uint2 in_layers : TEXCOORD2;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

bool AlphaTestPasses(float alpha)
{
    uint function = uint(_21_material_slots[7].x) & 7u;
    float reference = _21_material_slots[7].y;
    if (function == 7u)
    {
        return true;
    }
    if (function == 5u)
    {
        return alpha != reference;
    }
    bool _53 = alpha < reference;
    bool _59;
    if (_53)
    {
        _59 = (function & 1u) != 0u;
    }
    else
    {
        _59 = _53;
    }
    bool _73;
    if (!_59)
    {
        bool _65 = alpha == reference;
        bool _72;
        if (_65)
        {
            _72 = (function & 2u) != 0u;
        }
        else
        {
            _72 = _65;
        }
        _73 = _72;
    }
    else
    {
        _73 = _59;
    }
    bool _87;
    if (!_73)
    {
        bool _79 = alpha > reference;
        bool _86;
        if (_79)
        {
            _86 = (function & 4u) != 0u;
        }
        else
        {
            _86 = _79;
        }
        _87 = _86;
    }
    else
    {
        _87 = _73;
    }
    return _87;
}

void frag_main()
{
    float3 shade = in_color.xyz;
    float2 factors = _21_material_slots[5].xy;
    float alpha_scale = in_color.w;
    float4 base = tx0.Sample(tx0_sampler, float3(in_uv.xy, float(in_layers.x)));
    float3 color = base.xyz * factors.x;
    color *= shade;
    float4 detail = tx1.Sample(tx1_sampler, float3(in_uv.zw, float(in_layers.y)));
    float3 detail_color = detail.xyz * factors.y;
    float coverage = detail.w * alpha_scale;
    color += (detail_color * coverage);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    if (_189_pass_slots[10].x != 0.0f)
    {
        color = max(color, 0.0f.xxx);
    }
    float param = alpha;
    if (!AlphaTestPasses(param))
    {
        discard;
    }
    out_color = float4(color, alpha) * _189_pass_slots[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_color = stage_input.in_color;
    in_uv = stage_input.in_uv;
    in_layers = stage_input.in_layers;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_vertex_color_ps_5[] = R"hlsl(cbuffer CourseMaterial : register(b3)
{
    float4 _21_material_slots[10] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 _189_pass_slots[12] : packoffset(c0);
};

Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s2);
Texture2DArray<float4> tx1 : register(t1);
SamplerState tx1_sampler : register(s3);

static float4 in_color;
static float4 in_uv;
static uint2 in_layers;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float4 in_color : TEXCOORD0;
    float4 in_uv : TEXCOORD1;
    nointerpolation uint2 in_layers : TEXCOORD2;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

bool AlphaTestPasses(float alpha)
{
    uint function = uint(_21_material_slots[7].x) & 7u;
    float reference = _21_material_slots[7].y;
    if (function == 7u)
    {
        return true;
    }
    if (function == 5u)
    {
        return alpha != reference;
    }
    bool _53 = alpha < reference;
    bool _59;
    if (_53)
    {
        _59 = (function & 1u) != 0u;
    }
    else
    {
        _59 = _53;
    }
    bool _73;
    if (!_59)
    {
        bool _65 = alpha == reference;
        bool _72;
        if (_65)
        {
            _72 = (function & 2u) != 0u;
        }
        else
        {
            _72 = _65;
        }
        _73 = _72;
    }
    else
    {
        _73 = _59;
    }
    bool _87;
    if (!_73)
    {
        bool _79 = alpha > reference;
        bool _86;
        if (_79)
        {
            _86 = (function & 4u) != 0u;
        }
        else
        {
            _86 = _79;
        }
        _87 = _86;
    }
    else
    {
        _87 = _73;
    }
    return _87;
}

void frag_main()
{
    float3 shade = in_color.xyz;
    float2 factors = _21_material_slots[5].xy;
    float alpha_scale = in_color.w;
    float4 base = tx0.Sample(tx0_sampler, float3(in_uv.xy, float(in_layers.x)));
    float3 color = base.xyz * factors.x;
    float4 detail = tx1.Sample(tx1_sampler, float3(in_uv.zw, float(in_layers.y)));
    float3 detail_color = detail.xyz * factors.y;
    detail_color *= shade;
    float coverage = detail.w * alpha_scale;
    color = lerp(color, detail_color, coverage.xxx);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    if (_189_pass_slots[10].x != 0.0f)
    {
        color = max(color, 0.0f.xxx);
    }
    float param = alpha;
    if (!AlphaTestPasses(param))
    {
        discard;
    }
    out_color = float4(color, alpha) * _189_pass_slots[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_color = stage_input.in_color;
    in_uv = stage_input.in_uv;
    in_layers = stage_input.in_layers;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_vertex_color_ps_6[] = R"hlsl(cbuffer CourseMaterial : register(b3)
{
    float4 _21_material_slots[10] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 _157_pass_slots[12] : packoffset(c0);
};

Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s1);

static float4 in_color;
static float4 in_uv;
static uint2 in_layers;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float4 in_color : TEXCOORD0;
    float4 in_uv : TEXCOORD1;
    nointerpolation uint2 in_layers : TEXCOORD2;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

bool AlphaTestPasses(float alpha)
{
    uint function = uint(_21_material_slots[7].x) & 7u;
    float reference = _21_material_slots[7].y;
    if (function == 7u)
    {
        return true;
    }
    if (function == 5u)
    {
        return alpha != reference;
    }
    bool _53 = alpha < reference;
    bool _59;
    if (_53)
    {
        _59 = (function & 1u) != 0u;
    }
    else
    {
        _59 = _53;
    }
    bool _73;
    if (!_59)
    {
        bool _65 = alpha == reference;
        bool _72;
        if (_65)
        {
            _72 = (function & 2u) != 0u;
        }
        else
        {
            _72 = _65;
        }
        _73 = _72;
    }
    else
    {
        _73 = _59;
    }
    bool _87;
    if (!_73)
    {
        bool _79 = alpha > reference;
        bool _86;
        if (_79)
        {
            _86 = (function & 4u) != 0u;
        }
        else
        {
            _86 = _79;
        }
        _87 = _86;
    }
    else
    {
        _87 = _73;
    }
    return _87;
}

void frag_main()
{
    float3 shade = in_color.xyz;
    float2 factors = _21_material_slots[5].xy;
    float alpha_scale = in_color.w;
    float4 base = tx0.Sample(tx0_sampler, float3(in_uv.xy, float(in_layers.x)));
    float3 color = base.xyz * factors.x;
    float alpha = clamp(base.w * alpha_scale, 0.0f, 1.0f);
    color *= shade;
    if (_157_pass_slots[10].x != 0.0f)
    {
        color = max(color, 0.0f.xxx);
    }
    float param = alpha;
    if (!AlphaTestPasses(param))
    {
        discard;
    }
    out_color = float4(color, alpha) * _157_pass_slots[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_color = stage_input.in_color;
    in_uv = stage_input.in_uv;
    in_layers = stage_input.in_layers;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_vertex_color_ps_7[] = R"hlsl(cbuffer CourseMaterial : register(b3)
{
    float4 _21_material_slots[10] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 _189_pass_slots[12] : packoffset(c0);
};

Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s2);
Texture2DArray<float4> tx1 : register(t1);
SamplerState tx1_sampler : register(s3);

static float4 in_color;
static float4 in_uv;
static uint2 in_layers;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float4 in_color : TEXCOORD0;
    float4 in_uv : TEXCOORD1;
    nointerpolation uint2 in_layers : TEXCOORD2;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

bool AlphaTestPasses(float alpha)
{
    uint function = uint(_21_material_slots[7].x) & 7u;
    float reference = _21_material_slots[7].y;
    if (function == 7u)
    {
        return true;
    }
    if (function == 5u)
    {
        return alpha != reference;
    }
    bool _53 = alpha < reference;
    bool _59;
    if (_53)
    {
        _59 = (function & 1u) != 0u;
    }
    else
    {
        _59 = _53;
    }
    bool _73;
    if (!_59)
    {
        bool _65 = alpha == reference;
        bool _72;
        if (_65)
        {
            _72 = (function & 2u) != 0u;
        }
        else
        {
            _72 = _65;
        }
        _73 = _72;
    }
    else
    {
        _73 = _59;
    }
    bool _87;
    if (!_73)
    {
        bool _79 = alpha > reference;
        bool _86;
        if (_79)
        {
            _86 = (function & 4u) != 0u;
        }
        else
        {
            _86 = _79;
        }
        _87 = _86;
    }
    else
    {
        _87 = _73;
    }
    return _87;
}

void frag_main()
{
    float3 shade = in_color.xyz;
    float2 factors = _21_material_slots[5].xy;
    float alpha_scale = in_color.w;
    float4 base = tx0.Sample(tx0_sampler, float3(in_uv.xy, float(in_layers.x)));
    float3 color = base.xyz * factors.x;
    float4 detail = tx1.Sample(tx1_sampler, float3(in_uv.zw, float(in_layers.y)));
    float3 detail_color = detail.xyz * factors.y;
    float coverage = detail.w * alpha_scale;
    color = lerp(color, detail_color, coverage.xxx);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    color *= shade;
    if (_189_pass_slots[10].x != 0.0f)
    {
        color = max(color, 0.0f.xxx);
    }
    float param = alpha;
    if (!AlphaTestPasses(param))
    {
        discard;
    }
    out_color = float4(color, alpha) * _189_pass_slots[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_color = stage_input.in_color;
    in_uv = stage_input.in_uv;
    in_layers = stage_input.in_layers;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_vertex_color_ps_8[] = R"hlsl(cbuffer CourseMaterial : register(b3)
{
    float4 _21_material_slots[10] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 _192_pass_slots[12] : packoffset(c0);
};

Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s2);
Texture2DArray<float4> tx1 : register(t1);
SamplerState tx1_sampler : register(s3);

static float4 in_color;
static float4 in_uv;
static uint2 in_layers;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float4 in_color : TEXCOORD0;
    float4 in_uv : TEXCOORD1;
    nointerpolation uint2 in_layers : TEXCOORD2;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

bool AlphaTestPasses(float alpha)
{
    uint function = uint(_21_material_slots[7].x) & 7u;
    float reference = _21_material_slots[7].y;
    if (function == 7u)
    {
        return true;
    }
    if (function == 5u)
    {
        return alpha != reference;
    }
    bool _53 = alpha < reference;
    bool _59;
    if (_53)
    {
        _59 = (function & 1u) != 0u;
    }
    else
    {
        _59 = _53;
    }
    bool _73;
    if (!_59)
    {
        bool _65 = alpha == reference;
        bool _72;
        if (_65)
        {
            _72 = (function & 2u) != 0u;
        }
        else
        {
            _72 = _65;
        }
        _73 = _72;
    }
    else
    {
        _73 = _59;
    }
    bool _87;
    if (!_73)
    {
        bool _79 = alpha > reference;
        bool _86;
        if (_79)
        {
            _86 = (function & 4u) != 0u;
        }
        else
        {
            _86 = _79;
        }
        _87 = _86;
    }
    else
    {
        _87 = _73;
    }
    return _87;
}

void frag_main()
{
    float3 shade = in_color.xyz;
    float2 factors = _21_material_slots[5].xy;
    float alpha_scale = in_color.w;
    float4 base = tx0.Sample(tx0_sampler, float3(in_uv.xy, float(in_layers.x)));
    float3 color = base.xyz * factors.x;
    float4 detail = tx1.Sample(tx1_sampler, float3(in_uv.zw, float(in_layers.y)));
    float3 detail_color = detail.xyz * factors.y;
    detail_color *= shade;
    float coverage = detail.w * alpha_scale;
    color = lerp(color, detail_color, coverage.xxx);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    color *= shade;
    if (_192_pass_slots[10].x != 0.0f)
    {
        color = max(color, 0.0f.xxx);
    }
    float param = alpha;
    if (!AlphaTestPasses(param))
    {
        discard;
    }
    out_color = float4(color, alpha) * _192_pass_slots[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_color = stage_input.in_color;
    in_uv = stage_input.in_uv;
    in_layers = stage_input.in_layers;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_vertex_color_vs_0[] = R"hlsl(cbuffer CoursePass : register(b0)
{
    float4 _16_pass_slots[12] : packoffset(c0);
};

cbuffer CourseMaterial : register(b3)
{
    float4 _95_material_slots[10] : packoffset(c0);
};


static float4 gl_Position;
static float4 in_position;
static float4 out_color;
static float4 in_color;
static float4 in_offsets01;
static float4 out_uv;
static float2 in_uv0;
static float2 in_uv1;
static uint2 out_layers;
static uint2 in_layers;

struct SPIRV_Cross_Input
{
    float4 in_position : TEXCOORD0;
    float4 in_color : TEXCOORD3;
    float2 in_uv0 : TEXCOORD4;
    float2 in_uv1 : TEXCOORD5;
    uint2 in_layers : TEXCOORD7;
    float4 in_offsets01 : TEXCOORD8;
};

struct SPIRV_Cross_Output
{
    float4 out_color : TEXCOORD0;
    float4 out_uv : TEXCOORD1;
    nointerpolation uint2 out_layers : TEXCOORD2;
    float4 gl_Position : SV_Position;
};

void vert_main()
{
    float4x4 view_projection = float4x4(float4(_16_pass_slots[0]), float4(_16_pass_slots[1]), float4(_16_pass_slots[2]), float4(_16_pass_slots[3]));
    float4 clip = mul(float4(in_position.xyz, 1.0f), view_projection);
    gl_Position = float4(clip.x, -clip.y, clip.z, clip.w);
    out_color = in_color * _95_material_slots[0];
    bool alone = _95_material_slots[9].x != 0.0f;
    float4 _109;
    if (alone)
    {
        _109 = _95_material_slots[8];
    }
    else
    {
        _109 = in_offsets01;
    }
    float4 offsets = _109;
    float2 _126 = in_uv0 + offsets.xy;
    out_uv.x = _126.x;
    out_uv.y = _126.y;
    float2 _136 = in_uv1 + offsets.zw;
    out_uv.z = _136.x;
    out_uv.w = _136.y;
    out_layers = alone ? uint2(0u, 0u) : in_layers;
    gl_Position.y = -gl_Position.y;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_position = stage_input.in_position;
    in_color = stage_input.in_color;
    in_offsets01 = stage_input.in_offsets01;
    in_uv0 = stage_input.in_uv0;
    in_uv1 = stage_input.in_uv1;
    in_layers = stage_input.in_layers;
    vert_main();
    SPIRV_Cross_Output stage_output;
    stage_output.gl_Position = gl_Position;
    stage_output.out_color = out_color;
    stage_output.out_uv = out_uv;
    stage_output.out_layers = out_layers;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_vertex_color_vs_1[] = R"hlsl(cbuffer CoursePass : register(b0)
{
    float4 _16_pass_slots[12] : packoffset(c0);
};

cbuffer CourseMaterial : register(b3)
{
    float4 _95_material_slots[10] : packoffset(c0);
};


static float4 gl_Position;
static float4 in_position;
static float4 out_color;
static float4 in_color;
static float4 in_offsets01;
static float4 out_uv;
static float2 in_uv0;
static uint2 out_layers;
static uint2 in_layers;

struct SPIRV_Cross_Input
{
    float4 in_position : TEXCOORD0;
    float4 in_color : TEXCOORD3;
    float2 in_uv0 : TEXCOORD4;
    uint2 in_layers : TEXCOORD7;
    float4 in_offsets01 : TEXCOORD8;
};

struct SPIRV_Cross_Output
{
    float4 out_color : TEXCOORD0;
    float4 out_uv : TEXCOORD1;
    nointerpolation uint2 out_layers : TEXCOORD2;
    float4 gl_Position : SV_Position;
};

void vert_main()
{
    float4x4 view_projection = float4x4(float4(_16_pass_slots[0]), float4(_16_pass_slots[1]), float4(_16_pass_slots[2]), float4(_16_pass_slots[3]));
    float4 clip = mul(float4(in_position.xyz, 1.0f), view_projection);
    gl_Position = float4(clip.x, -clip.y, clip.z, clip.w);
    out_color = in_color * _95_material_slots[0];
    bool alone = _95_material_slots[9].x != 0.0f;
    float4 _109;
    if (alone)
    {
        _109 = _95_material_slots[8];
    }
    else
    {
        _109 = in_offsets01;
    }
    float4 offsets = _109;
    float2 _126 = in_uv0 + offsets.xy;
    out_uv.x = _126.x;
    out_uv.y = _126.y;
    out_uv.z = 0.0f;
    out_uv.w = 0.0f;
    out_layers = alone ? uint2(0u, 0u) : in_layers;
    gl_Position.y = -gl_Position.y;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_position = stage_input.in_position;
    in_color = stage_input.in_color;
    in_offsets01 = stage_input.in_offsets01;
    in_uv0 = stage_input.in_uv0;
    in_layers = stage_input.in_layers;
    vert_main();
    SPIRV_Cross_Output stage_output;
    stage_output.gl_Position = gl_Position;
    stage_output.out_color = out_color;
    stage_output.out_uv = out_uv;
    stage_output.out_layers = out_layers;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_vertex_color_world_ps_0[] = R"hlsl(cbuffer CourseMaterial : register(b3)
{
    float4 material_block_slots[10] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 pass_block_slots[12] : packoffset(c0);
};

cbuffer CourseLights : register(b2)
{
    float4 lights_block_slots[89] : packoffset(c0);
};

Texture2DArray<float4> base_texture : register(t0);
SamplerState base_sampler : register(s3);
Texture2DArray<float4> detail_texture : register(t1);
SamplerState detail_sampler : register(s4);
TextureCube<float4> environment_texture : register(t2);
SamplerState environment_sampler : register(s5);

static float3 world_normal;
static float4 vertex_color;
static float4 uvs;
static uint2 layers;
static float3 world_position;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float3 world_position : TEXCOORD0;
    float3 world_normal : TEXCOORD1;
    float4 uvs : TEXCOORD2;
    float4 vertex_color : TEXCOORD3;
    nointerpolation uint2 layers : TEXCOORD4;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 unit(float3 v)
{
    float length_squared = dot(v, v);
    float3 _26;
    if (length_squared > 0.0f)
    {
        _26 = v * rsqrt(length_squared);
    }
    else
    {
        _26 = 0.0f.xxx;
    }
    return _26;
}

bool alpha_test_passes(float alpha)
{
    float4 test = material_block_slots[7];
    uint function = uint(test.x) & 7u;
    float reference = test.y;
    if (function == 7u)
    {
        return true;
    }
    bool _73 = alpha < reference;
    bool _79;
    if (_73)
    {
        _79 = (function & 1u) != 0u;
    }
    else
    {
        _79 = _73;
    }
    bool _93;
    if (!_79)
    {
        bool _85 = alpha == reference;
        bool _92;
        if (_85)
        {
            _92 = (function & 2u) != 0u;
        }
        else
        {
            _92 = _85;
        }
        _93 = _92;
    }
    else
    {
        _93 = _79;
    }
    bool _107;
    if (!_93)
    {
        bool _99 = alpha > reference;
        bool _106;
        if (_99)
        {
            _106 = (function & 4u) != 0u;
        }
        else
        {
            _106 = _99;
        }
        _107 = _106;
    }
    else
    {
        _107 = _93;
    }
    return _107;
}

void frag_main()
{
    float3 param = world_normal;
    float3 normal = unit(param);
    float3 shade = vertex_color.xyz;
    float2 texture_scale = material_block_slots[5].xy;
    float4 base = base_texture.Sample(base_sampler, float3(uvs.xy, float(layers.x)));
    float3 color = base.xyz * texture_scale.x;
    float4 detail = detail_texture.Sample(detail_sampler, float3(uvs.zw, float(layers.y)));
    float3 detail_color = detail.xyz * texture_scale.y;
    float coverage = detail.w * vertex_color.w;
    color += (detail_color * coverage);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    float3 to_eye = normalize(pass_block_slots[8].xyz - world_position);
    float3 reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 environment = environment_texture.Sample(environment_sampler, reflection).xyz;
    color += ((environment * material_block_slots[2].y) * (1.0f - detail.w));
    if (pass_block_slots[10].x != 0.0f)
    {
        color = max(color, 0.0f.xxx);
    }
    float param_1 = alpha;
    if (!alpha_test_passes(param_1))
    {
        discard;
    }
    out_color = float4(color, alpha) * pass_block_slots[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    world_normal = stage_input.world_normal;
    vertex_color = stage_input.vertex_color;
    uvs = stage_input.uvs;
    layers = stage_input.layers;
    world_position = stage_input.world_position;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_vertex_color_world_ps_1[] = R"hlsl(cbuffer CourseMaterial : register(b3)
{
    float4 material_block_slots[10] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 pass_block_slots[12] : packoffset(c0);
};

cbuffer CourseLights : register(b2)
{
    float4 lights_block_slots[89] : packoffset(c0);
};

Texture2DArray<float4> base_texture : register(t0);
SamplerState base_sampler : register(s3);
Texture2DArray<float4> detail_texture : register(t1);
SamplerState detail_sampler : register(s4);
TextureCube<float4> environment_texture : register(t2);
SamplerState environment_sampler : register(s5);

static float3 world_normal;
static float4 vertex_color;
static float4 uvs;
static uint2 layers;
static float3 world_position;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float3 world_position : TEXCOORD0;
    float3 world_normal : TEXCOORD1;
    float4 uvs : TEXCOORD2;
    float4 vertex_color : TEXCOORD3;
    nointerpolation uint2 layers : TEXCOORD4;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 unit(float3 v)
{
    float length_squared = dot(v, v);
    float3 _26;
    if (length_squared > 0.0f)
    {
        _26 = v * rsqrt(length_squared);
    }
    else
    {
        _26 = 0.0f.xxx;
    }
    return _26;
}

bool alpha_test_passes(float alpha)
{
    float4 test = material_block_slots[7];
    uint function = uint(test.x) & 7u;
    float reference = test.y;
    if (function == 7u)
    {
        return true;
    }
    bool _73 = alpha < reference;
    bool _79;
    if (_73)
    {
        _79 = (function & 1u) != 0u;
    }
    else
    {
        _79 = _73;
    }
    bool _93;
    if (!_79)
    {
        bool _85 = alpha == reference;
        bool _92;
        if (_85)
        {
            _92 = (function & 2u) != 0u;
        }
        else
        {
            _92 = _85;
        }
        _93 = _92;
    }
    else
    {
        _93 = _79;
    }
    bool _107;
    if (!_93)
    {
        bool _99 = alpha > reference;
        bool _106;
        if (_99)
        {
            _106 = (function & 4u) != 0u;
        }
        else
        {
            _106 = _99;
        }
        _107 = _106;
    }
    else
    {
        _107 = _93;
    }
    return _107;
}

void frag_main()
{
    float3 param = world_normal;
    float3 normal = unit(param);
    float3 shade = vertex_color.xyz;
    float2 texture_scale = material_block_slots[5].xy;
    float4 base = base_texture.Sample(base_sampler, float3(uvs.xy, float(layers.x)));
    float3 color = base.xyz * texture_scale.x;
    float4 detail = detail_texture.Sample(detail_sampler, float3(uvs.zw, float(layers.y)));
    float3 detail_color = detail.xyz * texture_scale.y;
    float coverage = detail.w * vertex_color.w;
    color = lerp(color, detail_color, coverage.xxx);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    float3 to_eye = normalize(pass_block_slots[8].xyz - world_position);
    float3 reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 environment = environment_texture.Sample(environment_sampler, reflection).xyz;
    color += ((environment * material_block_slots[2].y) * (1.0f - detail.w));
    if (pass_block_slots[10].x != 0.0f)
    {
        color = max(color, 0.0f.xxx);
    }
    float param_1 = alpha;
    if (!alpha_test_passes(param_1))
    {
        discard;
    }
    out_color = float4(color, alpha) * pass_block_slots[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    world_normal = stage_input.world_normal;
    vertex_color = stage_input.vertex_color;
    uvs = stage_input.uvs;
    layers = stage_input.layers;
    world_position = stage_input.world_position;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_vertex_color_world_ps_10[] = R"hlsl(cbuffer CourseLights : register(b2)
{
    float4 lights_block_slots[89] : packoffset(c0);
};

cbuffer CourseMaterial : register(b3)
{
    float4 material_block_slots[10] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 pass_block_slots[12] : packoffset(c0);
};

Texture2DArray<float4> base_texture : register(t0);
SamplerState base_sampler : register(s2);
Texture2DArray<float4> detail_texture : register(t1);
SamplerState detail_sampler : register(s3);

static float3 world_normal;
static float4 vertex_color;
static float3 world_position;
static float4 uvs;
static uint2 layers;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float3 world_position : TEXCOORD0;
    float3 world_normal : TEXCOORD1;
    float4 uvs : TEXCOORD2;
    float4 vertex_color : TEXCOORD3;
    nointerpolation uint2 layers : TEXCOORD4;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 unit(float3 v)
{
    float length_squared = dot(v, v);
    float3 _36;
    if (length_squared > 0.0f)
    {
        _36 = v * rsqrt(length_squared);
    }
    else
    {
        _36 = 0.0f.xxx;
    }
    return _36;
}

float3 scaled(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _55 = color * factor;
    bool3 _58 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_58.x ? 0.0f.xxx.x : _55.x, _58.y ? 0.0f.xxx.y : _55.y, _58.z ? 0.0f.xxx.z : _55.z);
}

float3 point_lights(float3 position, float3 normal)
{
    float3 light = 0.0f.xxx;
    float _162;
    for (int i = 0; i < 4; i++)
    {
        float4 color = lights_block_slots[42 + i];
        if (color.w <= 0.5f)
        {
            continue;
        }
        float3 to_light = lights_block_slots[3 + i].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction = to_light * rsqrt(distance2);
        float3 falloff = lights_block_slots[11 + i].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = lights_block_slots[27 + i];
        float cosine = dot(direction, lights_block_slots[19 + i].xyz);
        if (cosine > cone.x)
        {
            _162 = 1.0f;
        }
        else
        {
            _162 = (cosine - cone.y) * cone.z;
        }
        float spot = _162;
        if (spot <= 0.0f)
        {
            continue;
        }
        float3 param = color.xyz;
        float param_1 = max(dot(normal, direction), 0.0f);
        float3 diffuse = scaled(param, param_1);
        float3 param_2 = diffuse;
        float param_3 = spot * attenuation;
        light += scaled(param_2, param_3);
    }
    return light;
}

bool alpha_test_passes(float alpha)
{
    float4 test = material_block_slots[7];
    uint function = uint(test.x) & 7u;
    float reference = test.y;
    if (function == 7u)
    {
        return true;
    }
    bool _231 = alpha < reference;
    bool _237;
    if (_231)
    {
        _237 = (function & 1u) != 0u;
    }
    else
    {
        _237 = _231;
    }
    bool _250;
    if (!_237)
    {
        bool _243 = alpha == reference;
        bool _249;
        if (_243)
        {
            _249 = (function & 2u) != 0u;
        }
        else
        {
            _249 = _243;
        }
        _250 = _249;
    }
    else
    {
        _250 = _237;
    }
    bool _264;
    if (!_250)
    {
        bool _256 = alpha > reference;
        bool _263;
        if (_256)
        {
            _263 = (function & 4u) != 0u;
        }
        else
        {
            _263 = _256;
        }
        _264 = _263;
    }
    else
    {
        _264 = _250;
    }
    return _264;
}

void frag_main()
{
    float3 param = world_normal;
    float3 normal = unit(param);
    float3 shade = vertex_color.xyz;
    float3 param_1 = world_position;
    float3 param_2 = normal;
    shade += point_lights(param_1, param_2);
    float2 texture_scale = material_block_slots[5].xy;
    float4 base = base_texture.Sample(base_sampler, float3(uvs.xy, float(layers.x)));
    float3 color = base.xyz * texture_scale.x;
    float4 detail = detail_texture.Sample(detail_sampler, float3(uvs.zw, float(layers.y)));
    float3 detail_color = detail.xyz * texture_scale.y;
    float coverage = detail.w;
    color = lerp(color, detail_color, coverage.xxx);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    color *= shade;
    if (pass_block_slots[10].x != 0.0f)
    {
        color = max(color, 0.0f.xxx);
    }
    float param_3 = alpha;
    if (!alpha_test_passes(param_3))
    {
        discard;
    }
    out_color = float4(color, alpha) * pass_block_slots[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    world_normal = stage_input.world_normal;
    vertex_color = stage_input.vertex_color;
    world_position = stage_input.world_position;
    uvs = stage_input.uvs;
    layers = stage_input.layers;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_vertex_color_world_ps_11[] = R"hlsl(cbuffer CourseLights : register(b2)
{
    float4 lights_block_slots[89] : packoffset(c0);
};

cbuffer CourseMaterial : register(b3)
{
    float4 material_block_slots[10] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 pass_block_slots[12] : packoffset(c0);
};

Texture2DArray<float4> base_texture : register(t0);
SamplerState base_sampler : register(s2);
Texture2DArray<float4> detail_texture : register(t1);
SamplerState detail_sampler : register(s3);

static float3 world_normal;
static float4 vertex_color;
static float3 world_position;
static float4 uvs;
static uint2 layers;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float3 world_position : TEXCOORD0;
    float3 world_normal : TEXCOORD1;
    float4 uvs : TEXCOORD2;
    float4 vertex_color : TEXCOORD3;
    nointerpolation uint2 layers : TEXCOORD4;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 unit(float3 v)
{
    float length_squared = dot(v, v);
    float3 _36;
    if (length_squared > 0.0f)
    {
        _36 = v * rsqrt(length_squared);
    }
    else
    {
        _36 = 0.0f.xxx;
    }
    return _36;
}

float3 scaled(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _55 = color * factor;
    bool3 _58 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_58.x ? 0.0f.xxx.x : _55.x, _58.y ? 0.0f.xxx.y : _55.y, _58.z ? 0.0f.xxx.z : _55.z);
}

float3 point_lights(float3 position, float3 normal)
{
    float3 light = 0.0f.xxx;
    float _162;
    for (int i = 0; i < 4; i++)
    {
        float4 color = lights_block_slots[42 + i];
        if (color.w <= 0.5f)
        {
            continue;
        }
        float3 to_light = lights_block_slots[3 + i].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction = to_light * rsqrt(distance2);
        float3 falloff = lights_block_slots[11 + i].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = lights_block_slots[27 + i];
        float cosine = dot(direction, lights_block_slots[19 + i].xyz);
        if (cosine > cone.x)
        {
            _162 = 1.0f;
        }
        else
        {
            _162 = (cosine - cone.y) * cone.z;
        }
        float spot = _162;
        if (spot <= 0.0f)
        {
            continue;
        }
        float3 param = color.xyz;
        float param_1 = max(dot(normal, direction), 0.0f);
        float3 diffuse = scaled(param, param_1);
        float3 param_2 = diffuse;
        float param_3 = spot * attenuation;
        light += scaled(param_2, param_3);
    }
    return light;
}

bool alpha_test_passes(float alpha)
{
    float4 test = material_block_slots[7];
    uint function = uint(test.x) & 7u;
    float reference = test.y;
    if (function == 7u)
    {
        return true;
    }
    bool _231 = alpha < reference;
    bool _237;
    if (_231)
    {
        _237 = (function & 1u) != 0u;
    }
    else
    {
        _237 = _231;
    }
    bool _250;
    if (!_237)
    {
        bool _243 = alpha == reference;
        bool _249;
        if (_243)
        {
            _249 = (function & 2u) != 0u;
        }
        else
        {
            _249 = _243;
        }
        _250 = _249;
    }
    else
    {
        _250 = _237;
    }
    bool _264;
    if (!_250)
    {
        bool _256 = alpha > reference;
        bool _263;
        if (_256)
        {
            _263 = (function & 4u) != 0u;
        }
        else
        {
            _263 = _256;
        }
        _264 = _263;
    }
    else
    {
        _264 = _250;
    }
    return _264;
}

void frag_main()
{
    float3 param = world_normal;
    float3 normal = unit(param);
    float3 shade = vertex_color.xyz;
    float3 param_1 = world_position;
    float3 param_2 = normal;
    shade += point_lights(param_1, param_2);
    float2 texture_scale = material_block_slots[5].xy;
    float4 base = base_texture.Sample(base_sampler, float3(uvs.xy, float(layers.x)));
    float3 color = base.xyz * texture_scale.x;
    float4 detail = detail_texture.Sample(detail_sampler, float3(uvs.zw, float(layers.y)));
    float3 detail_color = detail.xyz * texture_scale.y;
    detail_color *= shade;
    float coverage = detail.w;
    color = lerp(color, detail_color, coverage.xxx);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    color *= shade;
    if (pass_block_slots[10].x != 0.0f)
    {
        color = max(color, 0.0f.xxx);
    }
    float param_3 = alpha;
    if (!alpha_test_passes(param_3))
    {
        discard;
    }
    out_color = float4(color, alpha) * pass_block_slots[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    world_normal = stage_input.world_normal;
    vertex_color = stage_input.vertex_color;
    world_position = stage_input.world_position;
    uvs = stage_input.uvs;
    layers = stage_input.layers;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_vertex_color_world_ps_2[] = R"hlsl(cbuffer CourseMaterial : register(b3)
{
    float4 material_block_slots[10] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 pass_block_slots[12] : packoffset(c0);
};

cbuffer CourseLights : register(b2)
{
    float4 lights_block_slots[89] : packoffset(c0);
};

Texture2DArray<float4> base_texture : register(t0);
SamplerState base_sampler : register(s3);
Texture2DArray<float4> detail_texture : register(t1);
SamplerState detail_sampler : register(s4);
TextureCube<float4> environment_texture : register(t2);
SamplerState environment_sampler : register(s5);

static float3 world_normal;
static float4 vertex_color;
static float4 uvs;
static uint2 layers;
static float3 world_position;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float3 world_position : TEXCOORD0;
    float3 world_normal : TEXCOORD1;
    float4 uvs : TEXCOORD2;
    float4 vertex_color : TEXCOORD3;
    nointerpolation uint2 layers : TEXCOORD4;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 unit(float3 v)
{
    float length_squared = dot(v, v);
    float3 _26;
    if (length_squared > 0.0f)
    {
        _26 = v * rsqrt(length_squared);
    }
    else
    {
        _26 = 0.0f.xxx;
    }
    return _26;
}

bool alpha_test_passes(float alpha)
{
    float4 test = material_block_slots[7];
    uint function = uint(test.x) & 7u;
    float reference = test.y;
    if (function == 7u)
    {
        return true;
    }
    bool _73 = alpha < reference;
    bool _79;
    if (_73)
    {
        _79 = (function & 1u) != 0u;
    }
    else
    {
        _79 = _73;
    }
    bool _93;
    if (!_79)
    {
        bool _85 = alpha == reference;
        bool _92;
        if (_85)
        {
            _92 = (function & 2u) != 0u;
        }
        else
        {
            _92 = _85;
        }
        _93 = _92;
    }
    else
    {
        _93 = _79;
    }
    bool _107;
    if (!_93)
    {
        bool _99 = alpha > reference;
        bool _106;
        if (_99)
        {
            _106 = (function & 4u) != 0u;
        }
        else
        {
            _106 = _99;
        }
        _107 = _106;
    }
    else
    {
        _107 = _93;
    }
    return _107;
}

void frag_main()
{
    float3 param = world_normal;
    float3 normal = unit(param);
    float3 shade = vertex_color.xyz;
    float2 texture_scale = material_block_slots[5].xy;
    float4 base = base_texture.Sample(base_sampler, float3(uvs.xy, float(layers.x)));
    float3 color = base.xyz * texture_scale.x;
    color *= shade;
    float4 detail = detail_texture.Sample(detail_sampler, float3(uvs.zw, float(layers.y)));
    float3 detail_color = detail.xyz * texture_scale.y;
    float coverage = detail.w * vertex_color.w;
    color += (detail_color * coverage);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    float3 to_eye = normalize(pass_block_slots[8].xyz - world_position);
    float3 reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 environment = environment_texture.Sample(environment_sampler, reflection).xyz;
    color += ((environment * material_block_slots[2].y) * (1.0f - detail.w));
    if (pass_block_slots[10].x != 0.0f)
    {
        color = max(color, 0.0f.xxx);
    }
    float param_1 = alpha;
    if (!alpha_test_passes(param_1))
    {
        discard;
    }
    out_color = float4(color, alpha) * pass_block_slots[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    world_normal = stage_input.world_normal;
    vertex_color = stage_input.vertex_color;
    uvs = stage_input.uvs;
    layers = stage_input.layers;
    world_position = stage_input.world_position;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_vertex_color_world_ps_3[] = R"hlsl(cbuffer CourseMaterial : register(b3)
{
    float4 material_block_slots[10] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 pass_block_slots[12] : packoffset(c0);
};

cbuffer CourseLights : register(b2)
{
    float4 lights_block_slots[89] : packoffset(c0);
};

Texture2DArray<float4> base_texture : register(t0);
SamplerState base_sampler : register(s3);
Texture2DArray<float4> detail_texture : register(t1);
SamplerState detail_sampler : register(s4);
TextureCube<float4> environment_texture : register(t2);
SamplerState environment_sampler : register(s5);

static float3 world_normal;
static float4 vertex_color;
static float4 uvs;
static uint2 layers;
static float3 world_position;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float3 world_position : TEXCOORD0;
    float3 world_normal : TEXCOORD1;
    float4 uvs : TEXCOORD2;
    float4 vertex_color : TEXCOORD3;
    nointerpolation uint2 layers : TEXCOORD4;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 unit(float3 v)
{
    float length_squared = dot(v, v);
    float3 _26;
    if (length_squared > 0.0f)
    {
        _26 = v * rsqrt(length_squared);
    }
    else
    {
        _26 = 0.0f.xxx;
    }
    return _26;
}

bool alpha_test_passes(float alpha)
{
    float4 test = material_block_slots[7];
    uint function = uint(test.x) & 7u;
    float reference = test.y;
    if (function == 7u)
    {
        return true;
    }
    bool _73 = alpha < reference;
    bool _79;
    if (_73)
    {
        _79 = (function & 1u) != 0u;
    }
    else
    {
        _79 = _73;
    }
    bool _93;
    if (!_79)
    {
        bool _85 = alpha == reference;
        bool _92;
        if (_85)
        {
            _92 = (function & 2u) != 0u;
        }
        else
        {
            _92 = _85;
        }
        _93 = _92;
    }
    else
    {
        _93 = _79;
    }
    bool _107;
    if (!_93)
    {
        bool _99 = alpha > reference;
        bool _106;
        if (_99)
        {
            _106 = (function & 4u) != 0u;
        }
        else
        {
            _106 = _99;
        }
        _107 = _106;
    }
    else
    {
        _107 = _93;
    }
    return _107;
}

void frag_main()
{
    float3 param = world_normal;
    float3 normal = unit(param);
    float3 shade = vertex_color.xyz;
    float2 texture_scale = material_block_slots[5].xy;
    float4 base = base_texture.Sample(base_sampler, float3(uvs.xy, float(layers.x)));
    float3 color = base.xyz * texture_scale.x;
    float4 detail = detail_texture.Sample(detail_sampler, float3(uvs.zw, float(layers.y)));
    float3 detail_color = detail.xyz * texture_scale.y;
    detail_color *= shade;
    float coverage = detail.w * vertex_color.w;
    color = lerp(color, detail_color, coverage.xxx);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    float3 to_eye = normalize(pass_block_slots[8].xyz - world_position);
    float3 reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 environment = environment_texture.Sample(environment_sampler, reflection).xyz;
    color += ((environment * material_block_slots[2].y) * (1.0f - detail.w));
    if (pass_block_slots[10].x != 0.0f)
    {
        color = max(color, 0.0f.xxx);
    }
    float param_1 = alpha;
    if (!alpha_test_passes(param_1))
    {
        discard;
    }
    out_color = float4(color, alpha) * pass_block_slots[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    world_normal = stage_input.world_normal;
    vertex_color = stage_input.vertex_color;
    uvs = stage_input.uvs;
    layers = stage_input.layers;
    world_position = stage_input.world_position;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_vertex_color_world_ps_4[] = R"hlsl(cbuffer CourseMaterial : register(b3)
{
    float4 material_block_slots[10] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 pass_block_slots[12] : packoffset(c0);
};

cbuffer CourseLights : register(b2)
{
    float4 lights_block_slots[89] : packoffset(c0);
};

Texture2DArray<float4> base_texture : register(t0);
SamplerState base_sampler : register(s2);
TextureCube<float4> environment_texture : register(t1);
SamplerState environment_sampler : register(s3);

static float3 world_normal;
static float4 vertex_color;
static float4 uvs;
static uint2 layers;
static float3 world_position;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float3 world_position : TEXCOORD0;
    float3 world_normal : TEXCOORD1;
    float4 uvs : TEXCOORD2;
    float4 vertex_color : TEXCOORD3;
    nointerpolation uint2 layers : TEXCOORD4;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 unit(float3 v)
{
    float length_squared = dot(v, v);
    float3 _26;
    if (length_squared > 0.0f)
    {
        _26 = v * rsqrt(length_squared);
    }
    else
    {
        _26 = 0.0f.xxx;
    }
    return _26;
}

bool alpha_test_passes(float alpha)
{
    float4 test = material_block_slots[7];
    uint function = uint(test.x) & 7u;
    float reference = test.y;
    if (function == 7u)
    {
        return true;
    }
    bool _73 = alpha < reference;
    bool _79;
    if (_73)
    {
        _79 = (function & 1u) != 0u;
    }
    else
    {
        _79 = _73;
    }
    bool _93;
    if (!_79)
    {
        bool _85 = alpha == reference;
        bool _92;
        if (_85)
        {
            _92 = (function & 2u) != 0u;
        }
        else
        {
            _92 = _85;
        }
        _93 = _92;
    }
    else
    {
        _93 = _79;
    }
    bool _107;
    if (!_93)
    {
        bool _99 = alpha > reference;
        bool _106;
        if (_99)
        {
            _106 = (function & 4u) != 0u;
        }
        else
        {
            _106 = _99;
        }
        _107 = _106;
    }
    else
    {
        _107 = _93;
    }
    return _107;
}

void frag_main()
{
    float3 param = world_normal;
    float3 normal = unit(param);
    float3 shade = vertex_color.xyz;
    float2 texture_scale = material_block_slots[5].xy;
    float4 base = base_texture.Sample(base_sampler, float3(uvs.xy, float(layers.x)));
    float3 color = base.xyz * texture_scale.x;
    float4 detail = 0.0f.xxxx;
    float alpha = clamp(base.w * vertex_color.w, 0.0f, 1.0f);
    color *= shade;
    float3 to_eye = normalize(pass_block_slots[8].xyz - world_position);
    float3 reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 environment = environment_texture.Sample(environment_sampler, reflection).xyz;
    color += ((environment * material_block_slots[2].y) * (1.0f - detail.w));
    if (pass_block_slots[10].x != 0.0f)
    {
        color = max(color, 0.0f.xxx);
    }
    float param_1 = alpha;
    if (!alpha_test_passes(param_1))
    {
        discard;
    }
    out_color = float4(color, alpha) * pass_block_slots[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    world_normal = stage_input.world_normal;
    vertex_color = stage_input.vertex_color;
    uvs = stage_input.uvs;
    layers = stage_input.layers;
    world_position = stage_input.world_position;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_vertex_color_world_ps_5[] = R"hlsl(cbuffer CourseMaterial : register(b3)
{
    float4 material_block_slots[10] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 pass_block_slots[12] : packoffset(c0);
};

cbuffer CourseLights : register(b2)
{
    float4 lights_block_slots[89] : packoffset(c0);
};

Texture2DArray<float4> base_texture : register(t0);
SamplerState base_sampler : register(s3);
Texture2DArray<float4> detail_texture : register(t1);
SamplerState detail_sampler : register(s4);
TextureCube<float4> environment_texture : register(t2);
SamplerState environment_sampler : register(s5);

static float3 world_normal;
static float4 vertex_color;
static float4 uvs;
static uint2 layers;
static float3 world_position;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float3 world_position : TEXCOORD0;
    float3 world_normal : TEXCOORD1;
    float4 uvs : TEXCOORD2;
    float4 vertex_color : TEXCOORD3;
    nointerpolation uint2 layers : TEXCOORD4;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 unit(float3 v)
{
    float length_squared = dot(v, v);
    float3 _26;
    if (length_squared > 0.0f)
    {
        _26 = v * rsqrt(length_squared);
    }
    else
    {
        _26 = 0.0f.xxx;
    }
    return _26;
}

bool alpha_test_passes(float alpha)
{
    float4 test = material_block_slots[7];
    uint function = uint(test.x) & 7u;
    float reference = test.y;
    if (function == 7u)
    {
        return true;
    }
    bool _73 = alpha < reference;
    bool _79;
    if (_73)
    {
        _79 = (function & 1u) != 0u;
    }
    else
    {
        _79 = _73;
    }
    bool _93;
    if (!_79)
    {
        bool _85 = alpha == reference;
        bool _92;
        if (_85)
        {
            _92 = (function & 2u) != 0u;
        }
        else
        {
            _92 = _85;
        }
        _93 = _92;
    }
    else
    {
        _93 = _79;
    }
    bool _107;
    if (!_93)
    {
        bool _99 = alpha > reference;
        bool _106;
        if (_99)
        {
            _106 = (function & 4u) != 0u;
        }
        else
        {
            _106 = _99;
        }
        _107 = _106;
    }
    else
    {
        _107 = _93;
    }
    return _107;
}

void frag_main()
{
    float3 param = world_normal;
    float3 normal = unit(param);
    float3 shade = vertex_color.xyz;
    float2 texture_scale = material_block_slots[5].xy;
    float4 base = base_texture.Sample(base_sampler, float3(uvs.xy, float(layers.x)));
    float3 color = base.xyz * texture_scale.x;
    float4 detail = detail_texture.Sample(detail_sampler, float3(uvs.zw, float(layers.y)));
    float3 detail_color = detail.xyz * texture_scale.y;
    float coverage = detail.w * vertex_color.w;
    color = lerp(color, detail_color, coverage.xxx);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    color *= shade;
    float3 to_eye = normalize(pass_block_slots[8].xyz - world_position);
    float3 reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 environment = environment_texture.Sample(environment_sampler, reflection).xyz;
    color += ((environment * material_block_slots[2].y) * (1.0f - detail.w));
    if (pass_block_slots[10].x != 0.0f)
    {
        color = max(color, 0.0f.xxx);
    }
    float param_1 = alpha;
    if (!alpha_test_passes(param_1))
    {
        discard;
    }
    out_color = float4(color, alpha) * pass_block_slots[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    world_normal = stage_input.world_normal;
    vertex_color = stage_input.vertex_color;
    uvs = stage_input.uvs;
    layers = stage_input.layers;
    world_position = stage_input.world_position;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_vertex_color_world_ps_6[] = R"hlsl(cbuffer CourseMaterial : register(b3)
{
    float4 material_block_slots[10] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 pass_block_slots[12] : packoffset(c0);
};

cbuffer CourseLights : register(b2)
{
    float4 lights_block_slots[89] : packoffset(c0);
};

Texture2DArray<float4> base_texture : register(t0);
SamplerState base_sampler : register(s3);
Texture2DArray<float4> detail_texture : register(t1);
SamplerState detail_sampler : register(s4);
TextureCube<float4> environment_texture : register(t2);
SamplerState environment_sampler : register(s5);

static float3 world_normal;
static float4 vertex_color;
static float4 uvs;
static uint2 layers;
static float3 world_position;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float3 world_position : TEXCOORD0;
    float3 world_normal : TEXCOORD1;
    float4 uvs : TEXCOORD2;
    float4 vertex_color : TEXCOORD3;
    nointerpolation uint2 layers : TEXCOORD4;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 unit(float3 v)
{
    float length_squared = dot(v, v);
    float3 _26;
    if (length_squared > 0.0f)
    {
        _26 = v * rsqrt(length_squared);
    }
    else
    {
        _26 = 0.0f.xxx;
    }
    return _26;
}

bool alpha_test_passes(float alpha)
{
    float4 test = material_block_slots[7];
    uint function = uint(test.x) & 7u;
    float reference = test.y;
    if (function == 7u)
    {
        return true;
    }
    bool _73 = alpha < reference;
    bool _79;
    if (_73)
    {
        _79 = (function & 1u) != 0u;
    }
    else
    {
        _79 = _73;
    }
    bool _93;
    if (!_79)
    {
        bool _85 = alpha == reference;
        bool _92;
        if (_85)
        {
            _92 = (function & 2u) != 0u;
        }
        else
        {
            _92 = _85;
        }
        _93 = _92;
    }
    else
    {
        _93 = _79;
    }
    bool _107;
    if (!_93)
    {
        bool _99 = alpha > reference;
        bool _106;
        if (_99)
        {
            _106 = (function & 4u) != 0u;
        }
        else
        {
            _106 = _99;
        }
        _107 = _106;
    }
    else
    {
        _107 = _93;
    }
    return _107;
}

void frag_main()
{
    float3 param = world_normal;
    float3 normal = unit(param);
    float3 shade = vertex_color.xyz;
    float2 texture_scale = material_block_slots[5].xy;
    float4 base = base_texture.Sample(base_sampler, float3(uvs.xy, float(layers.x)));
    float3 color = base.xyz * texture_scale.x;
    float4 detail = detail_texture.Sample(detail_sampler, float3(uvs.zw, float(layers.y)));
    float3 detail_color = detail.xyz * texture_scale.y;
    detail_color *= shade;
    float coverage = detail.w * vertex_color.w;
    color = lerp(color, detail_color, coverage.xxx);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    color *= shade;
    float3 to_eye = normalize(pass_block_slots[8].xyz - world_position);
    float3 reflection = (normal * (2.0f * dot(to_eye, normal))) - to_eye;
    float3 environment = environment_texture.Sample(environment_sampler, reflection).xyz;
    color += ((environment * material_block_slots[2].y) * (1.0f - detail.w));
    if (pass_block_slots[10].x != 0.0f)
    {
        color = max(color, 0.0f.xxx);
    }
    float param_1 = alpha;
    if (!alpha_test_passes(param_1))
    {
        discard;
    }
    out_color = float4(color, alpha) * pass_block_slots[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    world_normal = stage_input.world_normal;
    vertex_color = stage_input.vertex_color;
    uvs = stage_input.uvs;
    layers = stage_input.layers;
    world_position = stage_input.world_position;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_vertex_color_world_ps_7[] = R"hlsl(cbuffer CourseLights : register(b2)
{
    float4 lights_block_slots[89] : packoffset(c0);
};

cbuffer CourseMaterial : register(b3)
{
    float4 material_block_slots[10] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 pass_block_slots[12] : packoffset(c0);
};

Texture2DArray<float4> base_texture : register(t0);
SamplerState base_sampler : register(s2);
Texture2DArray<float4> detail_texture : register(t1);
SamplerState detail_sampler : register(s3);

static float3 world_normal;
static float4 vertex_color;
static float3 world_position;
static float4 uvs;
static uint2 layers;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float3 world_position : TEXCOORD0;
    float3 world_normal : TEXCOORD1;
    float4 uvs : TEXCOORD2;
    float4 vertex_color : TEXCOORD3;
    nointerpolation uint2 layers : TEXCOORD4;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 unit(float3 v)
{
    float length_squared = dot(v, v);
    float3 _36;
    if (length_squared > 0.0f)
    {
        _36 = v * rsqrt(length_squared);
    }
    else
    {
        _36 = 0.0f.xxx;
    }
    return _36;
}

float3 scaled(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _55 = color * factor;
    bool3 _58 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_58.x ? 0.0f.xxx.x : _55.x, _58.y ? 0.0f.xxx.y : _55.y, _58.z ? 0.0f.xxx.z : _55.z);
}

float3 point_lights(float3 position, float3 normal)
{
    float3 light = 0.0f.xxx;
    float _162;
    for (int i = 0; i < 4; i++)
    {
        float4 color = lights_block_slots[42 + i];
        if (color.w <= 0.5f)
        {
            continue;
        }
        float3 to_light = lights_block_slots[3 + i].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction = to_light * rsqrt(distance2);
        float3 falloff = lights_block_slots[11 + i].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = lights_block_slots[27 + i];
        float cosine = dot(direction, lights_block_slots[19 + i].xyz);
        if (cosine > cone.x)
        {
            _162 = 1.0f;
        }
        else
        {
            _162 = (cosine - cone.y) * cone.z;
        }
        float spot = _162;
        if (spot <= 0.0f)
        {
            continue;
        }
        float3 param = color.xyz;
        float param_1 = max(dot(normal, direction), 0.0f);
        float3 diffuse = scaled(param, param_1);
        float3 param_2 = diffuse;
        float param_3 = spot * attenuation;
        light += scaled(param_2, param_3);
    }
    return light;
}

bool alpha_test_passes(float alpha)
{
    float4 test = material_block_slots[7];
    uint function = uint(test.x) & 7u;
    float reference = test.y;
    if (function == 7u)
    {
        return true;
    }
    bool _231 = alpha < reference;
    bool _237;
    if (_231)
    {
        _237 = (function & 1u) != 0u;
    }
    else
    {
        _237 = _231;
    }
    bool _250;
    if (!_237)
    {
        bool _243 = alpha == reference;
        bool _249;
        if (_243)
        {
            _249 = (function & 2u) != 0u;
        }
        else
        {
            _249 = _243;
        }
        _250 = _249;
    }
    else
    {
        _250 = _237;
    }
    bool _264;
    if (!_250)
    {
        bool _256 = alpha > reference;
        bool _263;
        if (_256)
        {
            _263 = (function & 4u) != 0u;
        }
        else
        {
            _263 = _256;
        }
        _264 = _263;
    }
    else
    {
        _264 = _250;
    }
    return _264;
}

void frag_main()
{
    float3 param = world_normal;
    float3 normal = unit(param);
    float3 shade = vertex_color.xyz;
    float3 param_1 = world_position;
    float3 param_2 = normal;
    shade += point_lights(param_1, param_2);
    float2 texture_scale = material_block_slots[5].xy;
    float4 base = base_texture.Sample(base_sampler, float3(uvs.xy, float(layers.x)));
    float3 color = base.xyz * texture_scale.x;
    color *= shade;
    float4 detail = detail_texture.Sample(detail_sampler, float3(uvs.zw, float(layers.y)));
    float3 detail_color = detail.xyz * texture_scale.y;
    float coverage = detail.w;
    color += (detail_color * coverage);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    if (pass_block_slots[10].x != 0.0f)
    {
        color = max(color, 0.0f.xxx);
    }
    float param_3 = alpha;
    if (!alpha_test_passes(param_3))
    {
        discard;
    }
    out_color = float4(color, alpha) * pass_block_slots[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    world_normal = stage_input.world_normal;
    vertex_color = stage_input.vertex_color;
    world_position = stage_input.world_position;
    uvs = stage_input.uvs;
    layers = stage_input.layers;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_vertex_color_world_ps_8[] = R"hlsl(cbuffer CourseLights : register(b2)
{
    float4 lights_block_slots[89] : packoffset(c0);
};

cbuffer CourseMaterial : register(b3)
{
    float4 material_block_slots[10] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 pass_block_slots[12] : packoffset(c0);
};

Texture2DArray<float4> base_texture : register(t0);
SamplerState base_sampler : register(s2);
Texture2DArray<float4> detail_texture : register(t1);
SamplerState detail_sampler : register(s3);

static float3 world_normal;
static float4 vertex_color;
static float3 world_position;
static float4 uvs;
static uint2 layers;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float3 world_position : TEXCOORD0;
    float3 world_normal : TEXCOORD1;
    float4 uvs : TEXCOORD2;
    float4 vertex_color : TEXCOORD3;
    nointerpolation uint2 layers : TEXCOORD4;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 unit(float3 v)
{
    float length_squared = dot(v, v);
    float3 _36;
    if (length_squared > 0.0f)
    {
        _36 = v * rsqrt(length_squared);
    }
    else
    {
        _36 = 0.0f.xxx;
    }
    return _36;
}

float3 scaled(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _55 = color * factor;
    bool3 _58 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_58.x ? 0.0f.xxx.x : _55.x, _58.y ? 0.0f.xxx.y : _55.y, _58.z ? 0.0f.xxx.z : _55.z);
}

float3 point_lights(float3 position, float3 normal)
{
    float3 light = 0.0f.xxx;
    float _162;
    for (int i = 0; i < 4; i++)
    {
        float4 color = lights_block_slots[42 + i];
        if (color.w <= 0.5f)
        {
            continue;
        }
        float3 to_light = lights_block_slots[3 + i].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction = to_light * rsqrt(distance2);
        float3 falloff = lights_block_slots[11 + i].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = lights_block_slots[27 + i];
        float cosine = dot(direction, lights_block_slots[19 + i].xyz);
        if (cosine > cone.x)
        {
            _162 = 1.0f;
        }
        else
        {
            _162 = (cosine - cone.y) * cone.z;
        }
        float spot = _162;
        if (spot <= 0.0f)
        {
            continue;
        }
        float3 param = color.xyz;
        float param_1 = max(dot(normal, direction), 0.0f);
        float3 diffuse = scaled(param, param_1);
        float3 param_2 = diffuse;
        float param_3 = spot * attenuation;
        light += scaled(param_2, param_3);
    }
    return light;
}

bool alpha_test_passes(float alpha)
{
    float4 test = material_block_slots[7];
    uint function = uint(test.x) & 7u;
    float reference = test.y;
    if (function == 7u)
    {
        return true;
    }
    bool _231 = alpha < reference;
    bool _237;
    if (_231)
    {
        _237 = (function & 1u) != 0u;
    }
    else
    {
        _237 = _231;
    }
    bool _250;
    if (!_237)
    {
        bool _243 = alpha == reference;
        bool _249;
        if (_243)
        {
            _249 = (function & 2u) != 0u;
        }
        else
        {
            _249 = _243;
        }
        _250 = _249;
    }
    else
    {
        _250 = _237;
    }
    bool _264;
    if (!_250)
    {
        bool _256 = alpha > reference;
        bool _263;
        if (_256)
        {
            _263 = (function & 4u) != 0u;
        }
        else
        {
            _263 = _256;
        }
        _264 = _263;
    }
    else
    {
        _264 = _250;
    }
    return _264;
}

void frag_main()
{
    float3 param = world_normal;
    float3 normal = unit(param);
    float3 shade = vertex_color.xyz;
    float3 param_1 = world_position;
    float3 param_2 = normal;
    shade += point_lights(param_1, param_2);
    float2 texture_scale = material_block_slots[5].xy;
    float4 base = base_texture.Sample(base_sampler, float3(uvs.xy, float(layers.x)));
    float3 color = base.xyz * texture_scale.x;
    float4 detail = detail_texture.Sample(detail_sampler, float3(uvs.zw, float(layers.y)));
    float3 detail_color = detail.xyz * texture_scale.y;
    detail_color *= shade;
    float coverage = detail.w;
    color = lerp(color, detail_color, coverage.xxx);
    float alpha = clamp(base.w + detail.w, 0.0f, 1.0f);
    if (pass_block_slots[10].x != 0.0f)
    {
        color = max(color, 0.0f.xxx);
    }
    float param_3 = alpha;
    if (!alpha_test_passes(param_3))
    {
        discard;
    }
    out_color = float4(color, alpha) * pass_block_slots[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    world_normal = stage_input.world_normal;
    vertex_color = stage_input.vertex_color;
    world_position = stage_input.world_position;
    uvs = stage_input.uvs;
    layers = stage_input.layers;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_vertex_color_world_ps_9[] = R"hlsl(cbuffer CourseLights : register(b2)
{
    float4 lights_block_slots[89] : packoffset(c0);
};

cbuffer CourseMaterial : register(b3)
{
    float4 material_block_slots[10] : packoffset(c0);
};

cbuffer CoursePass : register(b0)
{
    float4 pass_block_slots[12] : packoffset(c0);
};

Texture2DArray<float4> base_texture : register(t0);
SamplerState base_sampler : register(s1);

static float3 world_normal;
static float4 vertex_color;
static float3 world_position;
static float4 uvs;
static uint2 layers;
static float4 out_color;

struct SPIRV_Cross_Input
{
    float3 world_position : TEXCOORD0;
    float3 world_normal : TEXCOORD1;
    float4 uvs : TEXCOORD2;
    float4 vertex_color : TEXCOORD3;
    nointerpolation uint2 layers : TEXCOORD4;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

float3 unit(float3 v)
{
    float length_squared = dot(v, v);
    float3 _36;
    if (length_squared > 0.0f)
    {
        _36 = v * rsqrt(length_squared);
    }
    else
    {
        _36 = 0.0f.xxx;
    }
    return _36;
}

float3 scaled(float3 color, float factor)
{
    if (factor == 0.0f)
    {
        return 0.0f.xxx;
    }
    float3 _55 = color * factor;
    bool3 _58 = bool3(color.x == 0.0f.xxx.x, color.y == 0.0f.xxx.y, color.z == 0.0f.xxx.z);
    return float3(_58.x ? 0.0f.xxx.x : _55.x, _58.y ? 0.0f.xxx.y : _55.y, _58.z ? 0.0f.xxx.z : _55.z);
}

float3 point_lights(float3 position, float3 normal)
{
    float3 light = 0.0f.xxx;
    float _162;
    for (int i = 0; i < 4; i++)
    {
        float4 color = lights_block_slots[42 + i];
        if (color.w <= 0.5f)
        {
            continue;
        }
        float3 to_light = lights_block_slots[3 + i].xyz - position;
        float distance2 = dot(to_light, to_light);
        float3 direction = to_light * rsqrt(distance2);
        float3 falloff = lights_block_slots[11 + i].xyz;
        float attenuation = 1.0f / (((falloff.x * distance2) + (falloff.y * sqrt(distance2))) + falloff.z);
        float4 cone = lights_block_slots[27 + i];
        float cosine = dot(direction, lights_block_slots[19 + i].xyz);
        if (cosine > cone.x)
        {
            _162 = 1.0f;
        }
        else
        {
            _162 = (cosine - cone.y) * cone.z;
        }
        float spot = _162;
        if (spot <= 0.0f)
        {
            continue;
        }
        float3 param = color.xyz;
        float param_1 = max(dot(normal, direction), 0.0f);
        float3 diffuse = scaled(param, param_1);
        float3 param_2 = diffuse;
        float param_3 = spot * attenuation;
        light += scaled(param_2, param_3);
    }
    return light;
}

bool alpha_test_passes(float alpha)
{
    float4 test = material_block_slots[7];
    uint function = uint(test.x) & 7u;
    float reference = test.y;
    if (function == 7u)
    {
        return true;
    }
    bool _231 = alpha < reference;
    bool _237;
    if (_231)
    {
        _237 = (function & 1u) != 0u;
    }
    else
    {
        _237 = _231;
    }
    bool _250;
    if (!_237)
    {
        bool _243 = alpha == reference;
        bool _249;
        if (_243)
        {
            _249 = (function & 2u) != 0u;
        }
        else
        {
            _249 = _243;
        }
        _250 = _249;
    }
    else
    {
        _250 = _237;
    }
    bool _264;
    if (!_250)
    {
        bool _256 = alpha > reference;
        bool _263;
        if (_256)
        {
            _263 = (function & 4u) != 0u;
        }
        else
        {
            _263 = _256;
        }
        _264 = _263;
    }
    else
    {
        _264 = _250;
    }
    return _264;
}

void frag_main()
{
    float3 param = world_normal;
    float3 normal = unit(param);
    float3 shade = vertex_color.xyz;
    float3 param_1 = world_position;
    float3 param_2 = normal;
    shade += point_lights(param_1, param_2);
    float2 texture_scale = material_block_slots[5].xy;
    float4 base = base_texture.Sample(base_sampler, float3(uvs.xy, float(layers.x)));
    float3 color = base.xyz * texture_scale.x;
    float4 detail = 0.0f.xxxx;
    float alpha = clamp(base.w, 0.0f, 1.0f);
    color *= shade;
    if (pass_block_slots[10].x != 0.0f)
    {
        color = max(color, 0.0f.xxx);
    }
    float param_3 = alpha;
    if (!alpha_test_passes(param_3))
    {
        discard;
    }
    out_color = float4(color, alpha) * pass_block_slots[11].x;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    world_normal = stage_input.world_normal;
    vertex_color = stage_input.vertex_color;
    world_position = stage_input.world_position;
    uvs = stage_input.uvs;
    layers = stage_input.layers;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_vertex_color_world_vs_0[] = R"hlsl(cbuffer CoursePass : register(b0)
{
    float4 pass_block_slots[12] : packoffset(c0);
};

cbuffer CourseMaterial : register(b3)
{
    float4 material_block_slots[10] : packoffset(c0);
};


static float4 gl_Position;
static float4 in_position;
static float3 out_world_position;
static float3 out_normal;
static float4 in_normal;
static float4 in_offsets;
static float4 out_uvs;
static float2 in_uv0;
static float2 in_uv1;
static float4 out_color;
static float4 in_color;
static uint2 out_layers;
static uint2 in_layers;

struct SPIRV_Cross_Input
{
    float4 in_position : TEXCOORD0;
    float4 in_normal : TEXCOORD1;
    float4 in_color : TEXCOORD3;
    float2 in_uv0 : TEXCOORD4;
    float2 in_uv1 : TEXCOORD5;
    uint2 in_layers : TEXCOORD7;
    float4 in_offsets : TEXCOORD8;
};

struct SPIRV_Cross_Output
{
    float3 out_world_position : TEXCOORD0;
    float3 out_normal : TEXCOORD1;
    float4 out_uvs : TEXCOORD2;
    float4 out_color : TEXCOORD3;
    nointerpolation uint2 out_layers : TEXCOORD4;
    float4 gl_Position : SV_Position;
};

void vert_main()
{
    float4x4 view_projection = float4x4(float4(pass_block_slots[0]), float4(pass_block_slots[1]), float4(pass_block_slots[2]), float4(pass_block_slots[3]));
    float4 clip = mul(in_position, view_projection);
    gl_Position = float4(clip.x, -clip.y, clip.z, clip.w);
    out_world_position = in_position.xyz;
    out_normal = in_normal.xyz;
    bool alone = material_block_slots[9].x != 0.0f;
    float4 _106;
    if (alone)
    {
        _106 = material_block_slots[8];
    }
    else
    {
        _106 = in_offsets;
    }
    float4 offsets = _106;
    out_uvs = float4(in_uv0 + offsets.xy, in_uv1 + offsets.zw);
    out_color = in_color * material_block_slots[0];
    out_layers = alone ? uint2(0u, 0u) : in_layers;
    gl_Position.y = -gl_Position.y;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_position = stage_input.in_position;
    in_normal = stage_input.in_normal;
    in_offsets = stage_input.in_offsets;
    in_uv0 = stage_input.in_uv0;
    in_uv1 = stage_input.in_uv1;
    in_color = stage_input.in_color;
    in_layers = stage_input.in_layers;
    vert_main();
    SPIRV_Cross_Output stage_output;
    stage_output.gl_Position = gl_Position;
    stage_output.out_world_position = out_world_position;
    stage_output.out_normal = out_normal;
    stage_output.out_uvs = out_uvs;
    stage_output.out_color = out_color;
    stage_output.out_layers = out_layers;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_vertex_color_world_vs_1[] = R"hlsl(cbuffer CoursePass : register(b0)
{
    float4 pass_block_slots[12] : packoffset(c0);
};

cbuffer CourseMaterial : register(b3)
{
    float4 material_block_slots[10] : packoffset(c0);
};


static float4 gl_Position;
static float4 in_position;
static float3 out_world_position;
static float3 out_normal;
static float4 in_normal;
static float4 in_offsets;
static float4 out_uvs;
static float2 in_uv0;
static float4 out_color;
static float4 in_color;
static uint2 out_layers;
static uint2 in_layers;

struct SPIRV_Cross_Input
{
    float4 in_position : TEXCOORD0;
    float4 in_normal : TEXCOORD1;
    float4 in_color : TEXCOORD3;
    float2 in_uv0 : TEXCOORD4;
    uint2 in_layers : TEXCOORD7;
    float4 in_offsets : TEXCOORD8;
};

struct SPIRV_Cross_Output
{
    float3 out_world_position : TEXCOORD0;
    float3 out_normal : TEXCOORD1;
    float4 out_uvs : TEXCOORD2;
    float4 out_color : TEXCOORD3;
    nointerpolation uint2 out_layers : TEXCOORD4;
    float4 gl_Position : SV_Position;
};

void vert_main()
{
    float4x4 view_projection = float4x4(float4(pass_block_slots[0]), float4(pass_block_slots[1]), float4(pass_block_slots[2]), float4(pass_block_slots[3]));
    float4 clip = mul(in_position, view_projection);
    gl_Position = float4(clip.x, -clip.y, clip.z, clip.w);
    out_world_position = in_position.xyz;
    out_normal = in_normal.xyz;
    bool alone = material_block_slots[9].x != 0.0f;
    float4 _106;
    if (alone)
    {
        _106 = material_block_slots[8];
    }
    else
    {
        _106 = in_offsets;
    }
    float4 offsets = _106;
    out_uvs = float4(in_uv0 + offsets.xy, 0.0f, 0.0f);
    out_color = in_color * material_block_slots[0];
    out_layers = alone ? uint2(0u, 0u) : in_layers;
    gl_Position.y = -gl_Position.y;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_position = stage_input.in_position;
    in_normal = stage_input.in_normal;
    in_offsets = stage_input.in_offsets;
    in_uv0 = stage_input.in_uv0;
    in_color = stage_input.in_color;
    in_layers = stage_input.in_layers;
    vert_main();
    SPIRV_Cross_Output stage_output;
    stage_output.gl_Position = gl_Position;
    stage_output.out_world_position = out_world_position;
    stage_output.out_normal = out_normal;
    stage_output.out_uvs = out_uvs;
    stage_output.out_color = out_color;
    stage_output.out_layers = out_layers;
    return stage_output;
}
)hlsl";

// By kPrograms' vertex_hlsl and pixel_hlsl.
inline constexpr const char* kHlsl[] = {
    k_sm3_scene_fog_ps_0,
    k_sm3_scene_fog_vs_0,
    k_sm3_scene_lit_projected_bump_ps_0,
    k_sm3_scene_lit_projected_bump_ps_1,
    k_sm3_scene_lit_projected_bump_ps_2,
    k_sm3_scene_lit_projected_bump_ps_3,
    k_sm3_scene_lit_projected_bump_ps_4,
    k_sm3_scene_lit_projected_bump_ps_5,
    k_sm3_scene_lit_projected_bump_ps_6,
    k_sm3_scene_lit_projected_bump_vs_0,
    k_sm3_scene_lit_projected_bump_vs_1,
    k_sm3_scene_lit_projected_ps_0,
    k_sm3_scene_lit_projected_ps_1,
    k_sm3_scene_lit_projected_ps_2,
    k_sm3_scene_lit_projected_ps_3,
    k_sm3_scene_lit_projected_ps_4,
    k_sm3_scene_lit_projected_ps_5,
    k_sm3_scene_lit_projected_ps_6,
    k_sm3_scene_lit_projected_vs_0,
    k_sm3_scene_lit_projected_vs_1,
    k_sm3_scene_vertex_color_ps_0,
    k_sm3_scene_vertex_color_ps_1,
    k_sm3_scene_vertex_color_ps_2,
    k_sm3_scene_vertex_color_ps_3,
    k_sm3_scene_vertex_color_ps_4,
    k_sm3_scene_vertex_color_ps_5,
    k_sm3_scene_vertex_color_ps_6,
    k_sm3_scene_vertex_color_ps_7,
    k_sm3_scene_vertex_color_ps_8,
    k_sm3_scene_vertex_color_vs_0,
    k_sm3_scene_vertex_color_vs_1,
    k_sm3_scene_vertex_color_world_ps_0,
    k_sm3_scene_vertex_color_world_ps_1,
    k_sm3_scene_vertex_color_world_ps_10,
    k_sm3_scene_vertex_color_world_ps_11,
    k_sm3_scene_vertex_color_world_ps_2,
    k_sm3_scene_vertex_color_world_ps_3,
    k_sm3_scene_vertex_color_world_ps_4,
    k_sm3_scene_vertex_color_world_ps_5,
    k_sm3_scene_vertex_color_world_ps_6,
    k_sm3_scene_vertex_color_world_ps_7,
    k_sm3_scene_vertex_color_world_ps_8,
    k_sm3_scene_vertex_color_world_ps_9,
    k_sm3_scene_vertex_color_world_vs_0,
    k_sm3_scene_vertex_color_world_vs_1,
};
#endif

}  // namespace native::d3d9::scene_course
