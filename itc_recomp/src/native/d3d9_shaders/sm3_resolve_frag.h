// Shader model 3 HLSL (vs_3_0/ps_3_0) for a Direct3D 9.0c backend: started as
// a copy of src/native/generated_resolve_frag_hlsl.h (the D3D11 set, which it is kept apart
// from) and hand-edited until it compiles as shader model 3. Nothing generates
// this file; check it with tools/check_sm3_shaders.py. Conventions:
// docs/d3d9-shaders.md.
#pragma once

namespace native::d3d9 {

inline constexpr char k_sm3_resolve_frag[] = R"hlsl(// A copy with an offset, scale and optional red/blue swap and clamp. SM3 has
// no texel loads: the source is point-sampled at the texel's center, so the
// backend sets its size and a point filter.
//   c0: offset (xy, texels), samples (z, unused), scale (w)
//   c1: swap red and blue (x, nonzero), clamp to 0-1 (y, nonzero),
//       the source's size in texels (zw)
float4 constants0 : register(c0);
float4 constants1 : register(c1);

sampler2D source : register(s0);

float4 main(float2 vpos : VPOS) : COLOR0
{
    float2 position = vpos + constants0.xy;
    float4 color = tex2Dlod(source, float4((position + 0.5f) / constants1.zw, 0.0f, 0.0f)) *
                   constants0.w;
    if (constants1.x != 0.0f)
    {
        color = color.zyxw;
    }
    if (constants1.y != 0.0f)
    {
        color = saturate(color);
    }
    return color;
}
)hlsl";

}  // namespace native::d3d9
