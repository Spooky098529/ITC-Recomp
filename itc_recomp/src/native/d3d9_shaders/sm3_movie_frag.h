// Shader model 3 HLSL (vs_3_0/ps_3_0) for a Direct3D 9.0c backend: started as
// a copy of src/native/generated_movie_frag_hlsl.h (the D3D11 set, which it is kept apart
// from) and hand-edited until it compiles as shader model 3. Nothing generates
// this file; check it with tools/check_sm3_shaders.py. Conventions:
// docs/d3d9-shaders.md.
#pragma once

namespace native::d3d9 {

inline constexpr char k_sm3_movie_frag[] = R"hlsl(// c0: origin (xy) and size (zw) of the movie's rectangle, in pixels.
float4 constants_rect : register(c0);

sampler2D y_plane : register(s0);
sampler2D u_plane : register(s1);
sampler2D v_plane : register(s2);

// VPOS is the pixel's corner in D3D9; SV_Position was its center.
float4 main(float2 vpos : VPOS) : COLOR0
{
    float2 uv = ((vpos + 0.5f) - constants_rect.xy) / constants_rect.zw;
    float y = 1.16438305377960205078125f * (tex2D(y_plane, uv).x - 0.0625f);
    float u = tex2D(u_plane, uv).x - 0.5f;
    float v = tex2D(v_plane, uv).x - 0.5f;
    return float4(y + (1.79265201091766357421875f * v),
                  (y - (0.2132380008697509765625f * u)) - (0.533003985881805419921875f * v),
                  y + (2.1124179363250732421875f * u), 1.0f);
}
)hlsl";

}  // namespace native::d3d9
