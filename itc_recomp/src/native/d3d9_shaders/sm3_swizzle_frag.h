// Shader model 3 HLSL (vs_3_0/ps_3_0) for a Direct3D 9.0c backend: started as
// a copy of src/native/generated_swizzle_frag_hlsl.h (the D3D11 set, which it is kept apart
// from) and hand-edited until it compiles as shader model 3. Nothing generates
// this file; check it with tools/check_sm3_shaders.py. Conventions:
// docs/d3d9-shaders.md.
#pragma once

namespace native::d3d9 {

inline constexpr char k_sm3_swizzle_frag[] = R"hlsl(// A copy that rearranges components (D3D9, like D3D11, has no view
// swizzles). The source is point-sampled at the texel's center of the given
// mip level; no layer (no texture arrays).
//   c0: select for r, g, b, a (0-3 a component, 4 zero, 5 one)
//   c1: level (x), the level's size in texels (zw)
float4 constants_select : register(c0);
float4 constants1 : register(c1);

sampler2D source : register(s0);

float Component(float4 texel, float select)
{
    if (select < 4.0f)
    {
        // No dynamic component index in SM3.
        float4 mask = float4(select == 0.0f, select == 1.0f, select == 2.0f, select == 3.0f);
        return dot(texel, mask);
    }
    return float(select == 5.0f);
}

float4 main(float2 vpos : VPOS) : COLOR0
{
    float4 texel = tex2Dlod(source, float4((vpos + 0.5f) / constants1.zw, 0.0f, constants1.x));
    return float4(Component(texel, constants_select.x), Component(texel, constants_select.y),
                  Component(texel, constants_select.z), Component(texel, constants_select.w));
}
)hlsl";

}  // namespace native::d3d9
