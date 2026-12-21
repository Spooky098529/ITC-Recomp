// Shader model 3 HLSL (vs_3_0/ps_3_0) for a Direct3D 9.0c backend: started as
// a copy of src/native/generated_id_frag_hlsl.h (the D3D11 set, which it is kept apart
// from) and hand-edited until it compiles as shader model 3. Nothing generates
// this file; check it with tools/check_sm3_shaders.py. Conventions:
// docs/d3d9-shaders.md.
#pragma once

namespace native::d3d9 {

inline constexpr char k_sm3_id_frag[] = R"hlsl(// The id pass. D3D9 has no integer render targets: the id is written as a
// float (exact up to 2^24) into an R32F target; the backend sets it in c0.x.
float4 constants_id : register(c0);

float4 main() : COLOR0
{
    return float4(constants_id.x, 0.0f, 0.0f, 0.0f);
}
)hlsl";

}  // namespace native::d3d9
