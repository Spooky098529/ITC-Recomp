// Shader model 3 HLSL (vs_3_0/ps_3_0) for a Direct3D 9.0c backend: started as
// a copy of src/native/generated_id_frag_hlsl.h (the D3D11 set, which it is kept apart
// from) and hand-edited until it compiles as shader model 3. Nothing generates
// this file; check it with tools/check_sm3_shaders.py. Conventions:
// src/native/d3d9_shaders/README.md.
#pragma once

namespace native::d3d9 {

inline constexpr char k_sm3_id_frag[] = R"hlsl(cbuffer Constants
{
    uint constants_id : packoffset(c0);
};


static uint id;

struct SPIRV_Cross_Output
{
    uint id : SV_Target0;
};

void frag_main()
{
    id = constants_id;
}

SPIRV_Cross_Output main()
{
    frag_main();
    SPIRV_Cross_Output stage_output;
    stage_output.id = id;
    return stage_output;
}
)hlsl";

}  // namespace native::d3d9
