// Shader model 3 HLSL (vs_3_0/ps_3_0) for a Direct3D 9.0c backend: started as
// a copy of src/native/generated_scene_ui_hlsl.h (the D3D11 set, which it is kept apart
// from) and hand-edited until it compiles as shader model 3. Nothing generates
// this file; check it with tools/check_sm3_shaders.py. Conventions:
// src/native/d3d9_shaders/README.md.
#pragma once

namespace native::d3d9::scene_ui {

#if defined(_WIN32)
inline constexpr char k_sm3_scene_ui_ps_0[] = R"hlsl(static float4 out_color;
static float4 in_color;
static float2 in_uv;

struct SPIRV_Cross_Input
{
    float4 in_color : TEXCOORD0;
    float2 in_uv : TEXCOORD1;
};

struct SPIRV_Cross_Output
{
    float4 out_color : SV_Target0;
};

void frag_main()
{
    out_color = in_color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_color = stage_input.in_color;
    in_uv = stage_input.in_uv;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_ui_ps_1[] = R"hlsl(Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s1);

static float4 out_color;
static float2 in_uv;
static float4 in_color;

struct SPIRV_Cross_Input
{
    float4 in_color : TEXCOORD0;
    float2 in_uv : TEXCOORD1;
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

float4 Sample(float2 uv)
{
    uint _29_dummy_parameter;
    float2 size = float2(int3(spvTextureSize(tx0, uint(0), _29_dummy_parameter)).xy);
    return tx0.Sample(tx0_sampler, float3(uv + (0.00146484375f.xx / size), 0.0f));
}

void frag_main()
{
    float2 param = in_uv;
    out_color = Sample(param) * in_color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_uv = stage_input.in_uv;
    in_color = stage_input.in_color;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_ui_ps_2[] = R"hlsl(Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s1);

static float4 out_color;
static float4 in_color;
static float2 in_uv;

struct SPIRV_Cross_Input
{
    float4 in_color : TEXCOORD0;
    float2 in_uv : TEXCOORD1;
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

float4 Sample(float2 uv)
{
    uint _29_dummy_parameter;
    float2 size = float2(int3(spvTextureSize(tx0, uint(0), _29_dummy_parameter)).xy);
    return tx0.Sample(tx0_sampler, float3(uv + (0.00146484375f.xx / size), 0.0f));
}

void frag_main()
{
    float2 param = in_uv;
    out_color = float4(in_color.xyz, Sample(param).x * in_color.w);
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_color = stage_input.in_color;
    in_uv = stage_input.in_uv;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_ui_ps_3[] = R"hlsl(Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s1);

static float4 out_color;
static float4 in_color;
static float2 in_uv;

struct SPIRV_Cross_Input
{
    float4 in_color : TEXCOORD0;
    float2 in_uv : TEXCOORD1;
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

float4 Sample(float2 uv)
{
    uint _29_dummy_parameter;
    float2 size = float2(int3(spvTextureSize(tx0, uint(0), _29_dummy_parameter)).xy);
    return tx0.Sample(tx0_sampler, float3(uv + (0.00146484375f.xx / size), 0.0f));
}

void frag_main()
{
    float2 param = in_uv;
    out_color = float4(in_color.xyz, Sample(param).y * in_color.w);
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_color = stage_input.in_color;
    in_uv = stage_input.in_uv;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_ui_ps_4[] = R"hlsl(Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s1);

static float4 out_color;
static float4 in_color;
static float2 in_uv;

struct SPIRV_Cross_Input
{
    float4 in_color : TEXCOORD0;
    float2 in_uv : TEXCOORD1;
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

float4 Sample(float2 uv)
{
    uint _29_dummy_parameter;
    float2 size = float2(int3(spvTextureSize(tx0, uint(0), _29_dummy_parameter)).xy);
    return tx0.Sample(tx0_sampler, float3(uv + (0.00146484375f.xx / size), 0.0f));
}

void frag_main()
{
    float2 param = in_uv;
    out_color = float4(in_color.xyz, Sample(param).z * in_color.w);
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_color = stage_input.in_color;
    in_uv = stage_input.in_uv;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_ui_ps_5[] = R"hlsl(Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s1);

static float4 out_color;
static float4 in_color;
static float2 in_uv;

struct SPIRV_Cross_Input
{
    float4 in_color : TEXCOORD0;
    float2 in_uv : TEXCOORD1;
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

float4 Sample(float2 uv)
{
    uint _29_dummy_parameter;
    float2 size = float2(int3(spvTextureSize(tx0, uint(0), _29_dummy_parameter)).xy);
    return tx0.Sample(tx0_sampler, float3(uv + (0.00146484375f.xx / size), 0.0f));
}

void frag_main()
{
    float2 param = in_uv;
    out_color = float4(in_color.xyz, Sample(param).w * in_color.w);
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_color = stage_input.in_color;
    in_uv = stage_input.in_uv;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_ui_ps_6[] = R"hlsl(Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s1);

static float4 out_color;
static float2 in_uv;
static float4 in_color;

struct SPIRV_Cross_Input
{
    float4 in_color : TEXCOORD0;
    float2 in_uv : TEXCOORD1;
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

float4 Fetch(float2 uv, float2 size)
{
    return tx0.Sample(tx0_sampler, float3(uv + (0.00146484375f.xx / size), 0.0f));
}

float4 Sample(float2 uv)
{
    uint _51_dummy_parameter;
    float2 size = float2(int3(spvTextureSize(tx0, uint(0), _51_dummy_parameter)).xy);
    float2 p = uv * size;
    float2 seam = floor(p + 0.5f.xx);
    float2 w = clamp(fwidth(p), 9.9999997473787516355514526367188e-06f.xx, 1.0f.xx);
    p = seam + clamp((p - seam) / w, (-0.5f).xx, 0.5f.xx);
    float2 param = p / size;
    float2 param_1 = size;
    return Fetch(param, param_1);
}

void frag_main()
{
    float2 param = in_uv;
    out_color = Sample(param) * in_color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_uv = stage_input.in_uv;
    in_color = stage_input.in_color;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_ui_ps_7[] = R"hlsl(Texture2DArray<float4> tx0 : register(t0);
SamplerState tx0_sampler : register(s1);

static float4 out_color;
static float2 in_uv;
static float4 in_color;

struct SPIRV_Cross_Input
{
    float4 in_color : TEXCOORD0;
    float2 in_uv : TEXCOORD1;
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

float4 Fetch(float2 uv, float2 size)
{
    return tx0.Sample(tx0_sampler, float3(uv + (0.00146484375f.xx / size), 0.0f));
}

float4 Sample(float2 uv)
{
    uint _51_dummy_parameter;
    float2 size = float2(int3(spvTextureSize(tx0, uint(0), _51_dummy_parameter)).xy);
    float2 p = uv * size;
    float2 p1 = floor(p - 0.5f.xx) + 0.5f.xx;
    float2 f = p - p1;
    float2 w0 = f * ((-0.5f).xx + (f * (1.0f.xx - (f * 0.5f))));
    float2 w1 = 1.0f.xx + ((f * f) * ((-2.5f).xx + (f * 1.5f)));
    float2 w2 = f * (0.5f.xx + (f * (2.0f.xx - (f * 1.5f))));
    float2 w3 = (f * f) * ((-0.5f).xx + (f * 0.5f));
    float2 w12 = w1 + w2;
    float2 at0 = (p1 - 1.0f.xx) / size;
    float2 at3 = (p1 + 2.0f.xx) / size;
    float2 at12 = (p1 + (w2 / w12)) / size;
    float2 _164[3] = { float2(at0.x, w0.x), float2(at12.x, w12.x), float2(at3.x, w3.x) };
    float2 xs[3] = _164;
    float2 _182[3] = { float2(at0.y, w0.y), float2(at12.y, w12.y), float2(at3.y, w3.y) };
    float2 ys[3] = _182;
    float4 sum = 0.0f.xxxx;
    for (int y = 0; y < 3; y++)
    {
        for (int x = 0; x < 3; x++)
        {
            float2 param = float2(xs[x].x, ys[y].x);
            float2 param_1 = size;
            sum += (Fetch(param, param_1) * (xs[x].y * ys[y].y));
        }
    }
    return clamp(sum, 0.0f.xxxx, 1.0f.xxxx);
}

void frag_main()
{
    float2 param = in_uv;
    out_color = Sample(param) * in_color;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_uv = stage_input.in_uv;
    in_color = stage_input.in_color;
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.out_color = out_color;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_ui_vs_0[] = R"hlsl(cbuffer UiScreen : register(b0)
{
    float4 _15_screen_slots[1] : packoffset(c0);
};


static float4 gl_Position;
static float4 in_position;
static float4 out_color;
static float4 in_color;
static float2 out_uv;
static float2 in_uv;

struct SPIRV_Cross_Input
{
    float4 in_position : TEXCOORD0;
    float4 in_color : TEXCOORD1;
    float2 in_uv : TEXCOORD2;
};

struct SPIRV_Cross_Output
{
    float4 out_color : TEXCOORD0;
    float2 out_uv : TEXCOORD1;
    float4 gl_Position : SV_Position;
};

void vert_main()
{
    float4 screen = _15_screen_slots[0];
    float2 pixel = in_position.xy - screen.z.xx;
    float2 ndc = (pixel * screen.xy) - 1.0f.xx;
    float z = in_position.z;
    gl_Position = float4(ndc, z, 1.0f);
    out_color = in_color.zyxw;
    out_uv = in_uv;
    gl_Position.y = -gl_Position.y;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_position = stage_input.in_position;
    in_color = stage_input.in_color;
    in_uv = stage_input.in_uv;
    vert_main();
    SPIRV_Cross_Output stage_output;
    stage_output.gl_Position = gl_Position;
    stage_output.out_color = out_color;
    stage_output.out_uv = out_uv;
    return stage_output;
}
)hlsl";
inline constexpr char k_sm3_scene_ui_vs_1[] = R"hlsl(cbuffer UiScreen : register(b0)
{
    float4 _15_screen_slots[1] : packoffset(c0);
};


static float4 gl_Position;
static float4 in_position;
static float4 out_color;
static float4 in_color;
static float2 out_uv;
static float2 in_uv;

struct SPIRV_Cross_Input
{
    float4 in_position : TEXCOORD0;
    float4 in_color : TEXCOORD1;
    float2 in_uv : TEXCOORD2;
};

struct SPIRV_Cross_Output
{
    float4 out_color : TEXCOORD0;
    float2 out_uv : TEXCOORD1;
    float4 gl_Position : SV_Position;
};

void vert_main()
{
    float4 screen = _15_screen_slots[0];
    float2 pixel = in_position.xy - screen.z.xx;
    float2 ndc = (pixel * screen.xy) - 1.0f.xx;
    float z = 0.0f;
    gl_Position = float4(ndc, z, 1.0f);
    out_color = in_color.zyxw;
    out_uv = in_uv;
    gl_Position.y = -gl_Position.y;
}

SPIRV_Cross_Output main(SPIRV_Cross_Input stage_input)
{
    in_position = stage_input.in_position;
    in_color = stage_input.in_color;
    in_uv = stage_input.in_uv;
    vert_main();
    SPIRV_Cross_Output stage_output;
    stage_output.gl_Position = gl_Position;
    stage_output.out_color = out_color;
    stage_output.out_uv = out_uv;
    return stage_output;
}
)hlsl";

// By kPrograms' vertex_hlsl and pixel_hlsl.
inline constexpr const char* kHlsl[] = {
    k_sm3_scene_ui_ps_0,
    k_sm3_scene_ui_ps_1,
    k_sm3_scene_ui_ps_2,
    k_sm3_scene_ui_ps_3,
    k_sm3_scene_ui_ps_4,
    k_sm3_scene_ui_ps_5,
    k_sm3_scene_ui_ps_6,
    k_sm3_scene_ui_ps_7,
    k_sm3_scene_ui_vs_0,
    k_sm3_scene_ui_vs_1,
};
#endif

}  // namespace native::d3d9::scene_ui
