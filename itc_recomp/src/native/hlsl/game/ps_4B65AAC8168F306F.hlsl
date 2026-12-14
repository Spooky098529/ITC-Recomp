static const int _161[3] = { 0, 0, 0 };
static const float2 _214[16] = { float2(0.460799992084503173828125f, -2.40332794189453125f), float2(-0.708607971668243408203125f, -0.88883197307586669921875f), float2(1.92511999607086181640625f, -1.63020801544189453125f), float2(0.791552007198333740234375f, -2.0910079479217529296875f), float2(-0.9369599819183349609375f, -0.4352000057697296142578125f), float2(-1.23699200153350830078125f, -1.2267520427703857421875f), float2(1.7602560520172119140625f, -0.771071970462799072265625f), float2(-0.0511999987065792083740234375f, 0.10751999914646148681640625f), float2(-1.24108803272247314453125f, 1.16735994815826416015625f), float2(-1.89952003955841064453125f, -0.0040959999896585941314697265625f), float2(0.662527978420257568359375f, 0.18124799430370330810546875f), float2(0.700416028499603271484375f, 0.2795520126819610595703125f), float2(0.431104004383087158203125f, 0.83046400547027587890625f), float2(-1.48275196552276611328125f, 2.14527988433837890625f), float2(2.42380809783935546875f, 0.54988801479339599609375f), float2(0.555007994174957275390625f, 1.52678394317626953125f) };

cbuffer XeDrawConstants : register(b0)
{
    float4 _37_xe_draw[11] : packoffset(c0);
};

cbuffer XeFloatConstants : register(b2)
{
    float4 _133_xe_fc[1] : packoffset(c0);
};

cbuffer XeBoolLoopConstants : register(b3)
{
    uint4 _158_xe_bools[2] : packoffset(c0);
    int4 _158_xe_loops[32] : packoffset(c2);
};


static float4 out_color;

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

uint xe_draw_flags()
{
    return asuint(_37_xe_draw[0].x);
}

float xe_draw_alpha_test_reference()
{
    return _37_xe_draw[0].y;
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
    bool _84 = alpha < reference;
    bool _90;
    if (_84)
    {
        _90 = (function & 1u) != 0u;
    }
    else
    {
        _90 = _84;
    }
    bool _103;
    if (!_90)
    {
        bool _96 = alpha == reference;
        bool _102;
        if (_96)
        {
            _102 = (function & 2u) != 0u;
        }
        else
        {
            _102 = _96;
        }
        _103 = _102;
    }
    else
    {
        _103 = _90;
    }
    bool _117;
    if (!_103)
    {
        bool _109 = alpha > reference;
        bool _116;
        if (_109)
        {
            _116 = (function & 4u) != 0u;
        }
        else
        {
            _116 = _109;
        }
        _117 = _116;
    }
    else
    {
        _117 = _103;
    }
    return _117;
}

float xe_draw_color_exp_bias(int target)
{
    return _37_xe_draw[2][target];
}

float4 xe_color_output(float4 color, int target)
{
    int param = target;
    precise float4 _125 = color * xe_draw_color_exp_bias(param);
    float4 c = _125;
    return c;
}

void frag_main()
{
    float4 color = _133_xe_fc[0];
    float param = color.w;
    if (!xe_alpha_test_passes(param))
    {
        discard;
    }
    float4 param_1 = color;
    int param_2 = 0;
    out_color = xe_color_output(param_1, param_2);
}

SPIRV_Cross_Output main()
{
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
