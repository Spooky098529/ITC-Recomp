// Shader model 3 HLSL (vs_3_0/ps_3_0) for a Direct3D 9.0c backend: started as
// a copy of src/native/generated_resolve_vert_hlsl.h (the D3D11 set, which it is kept apart
// from) and hand-edited until it compiles as shader model 3. Nothing generates
// this file; check it with tools/check_sm3_shaders.py. Conventions:
// docs/d3d9-shaders.md.
#pragma once

namespace native::d3d9 {

inline constexpr char k_sm3_resolve_vert[] = R"hlsl(// The full-screen triangle of the backend's own passes. vs_3_0 has no vertex
// id: the backend feeds the index (0, 1, 2) as a float in TEXCOORD0.
struct Input
{
    float vertex_index : TEXCOORD0;
};

struct Output
{
    float4 position : POSITION;
};

Output main(Input input)
{
    // (index << 1) & 2 and index & 2 for 0, 1 and 2.
    float2 position = float2(input.vertex_index == 1.0f ? 2.0f : 0.0f,
                             input.vertex_index == 2.0f ? 2.0f : 0.0f);
    Output output;
    output.position = float4((position * 2.0f) - 1.0f.xx, 0.0f, 1.0f);
    output.position.y = -output.position.y;
    return output;
}
)hlsl";

}  // namespace native::d3d9
