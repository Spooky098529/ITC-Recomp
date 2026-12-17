// The course moved to our own draws (docs/shader-rework.md, step 3): the
// contract its pieces share. Uniform blocks are arrays of vec4 (std140), a
// slot each; their slots, the vertex layout and the textures are fixed here,
// and every piece (the game thread's writers, the shaders' generated
// headers, the vertex copies, the render thread's binding) follows them.
//
// Names are the game shaders' own (their D3DX constant tables in
// native/glsl/game/shaders.json); "c" numbers are the slots they had in the
// 360's constant array, for reference.

#pragma once

#include <cstdint>

namespace draws::course {

// --- Block 0: the pass (per pass, both stages; updated once a tick) ---
// The course's world is the identity, so matWVPVS is the pass's
// view-projection and matWorldVS the identity (the shaders' headers give it
// as a constant).
namespace pass {
constexpr uint32_t kViewProjection = 0;  // 4 slots: matWVPVS (VS c0-c3), rows as the game's
constexpr uint32_t kView = 4;            // 4 slots: the view (PS c0-c3)
constexpr uint32_t kEye = 8;             // 1 slot: the eye (VS c8, PS c4 EyePos), 0x8265ECE0
constexpr uint32_t kRange = 9;           // 1 slot: VS c86 (near, far, 1/(far-near), 0)
constexpr uint32_t kFlags = 10;          // 1 slot: x UseProjTex (PS b0) as 0 or 1
// The replay's half-pixel offset (DrawConstants::ndc_offset): xy added to
// the clip position times w.
constexpr uint32_t kNdcOffset = 11;
// The target's exponent bias as a factor on the color (x; passes.cpp's
// draw constants), 1 for the main view.
constexpr uint32_t kColorScale = 12;
constexpr uint32_t kSlots = 13;
}  // namespace pass

// --- Block 2: the lights and projections (per pass; updated once a tick) ---
namespace lights {
// PS c5-c62 in order, at slot (c - 5): DLightDir c5-7, PntLightPos c8-15,
// PntLightAtten c16-23, SpotLightDir c24-31, SpotLightCone c32-39,
// AmbientColor c40, DLightColor c41-43, DLightSpecularColor c44-46,
// PntLightColor c47-54, PntLightSpecularColor c55-62.
constexpr uint32_t kPixelFirst = 0;  // 58 slots
constexpr uint32_t kPixelC0 = 5;     // the first's c number
constexpr uint32_t kTextureProjection = 58;  // 8 slots: matTXVPVS[2] (VS c70-c77)
constexpr uint32_t kProjector = 66;          // 4 slots: matPLVPVS (VS c87-c90)
constexpr uint32_t kProjectorMasks = 70;     // 16 slots: matPLMVPVS (VS c119-c134)
constexpr uint32_t kProjectionPos = 86;      // 2 slots: ProjectionPos[2] (PS c68-c69)
constexpr uint32_t kShadowMapSize = 88;      // 1 slot: shadowMapSize (PS c77)
// The projection images' reader scales (stages 8-11 in x-w; the replay's
// per-texture scale), 1 when they're read as they are.
constexpr uint32_t kReaderScales = 89;
constexpr uint32_t kSlots = 90;
}  // namespace lights

// --- Block 3: the material (a merged group's: set once at the group's
// making, again only when the game changes it) ---
namespace material {
constexpr uint32_t kMatColorVS = 0;         // VS c13
constexpr uint32_t kBaseColor = 1;          // PS c63
constexpr uint32_t kMatParam = 2;           // PS c64
constexpr uint32_t kMatAmbientDiffuse = 3;  // PS c65
constexpr uint32_t kMatSpecularColor = 4;   // PS c66
constexpr uint32_t kModTexAlpha = 5;        // PS c67
constexpr uint32_t kPixelC76 = 6;           // PS c76 (rarely set)
// The alpha test: x the function (gpu::CompareOp; 7 always: none), y the
// reference (0-1).
constexpr uint32_t kAlphaTest = 7;
constexpr uint32_t kSlots = 8;
}  // namespace material
// (Block 1, the object, isn't used by the course: its world is the
// identity. Cars will use it.)

// --- Vertices: one host-order copy a merged segment, this layout ---
// Made once at load from the merged copy (scenery_batches): the 360's
// declaration's streams (stream 1 FLOAT3 positions, stream 2 FLOAT16_4
// normal and tangent, stream 0 D3DCOLOR and FLOAT16_2 UV0-2, then the
// merged copy's layer words), byte-swapped into PC formats.
namespace vertex {
constexpr uint32_t kStride = 88;
// offset, format (gpu::Format), shader location
constexpr uint32_t kPosition = 0;   // R32G32B32A32Float (w 1), location 0
constexpr uint32_t kNormal = 16;    // R16G16B16A16Float, location 1
constexpr uint32_t kTangent = 24;   // R16G16B16A16Float (NORMAL 1), location 2
constexpr uint32_t kColor = 32;     // R8G8B8A8Unorm (r, g, b, a in memory), location 3
constexpr uint32_t kUv0 = 36;       // R16G16Float, location 4
constexpr uint32_t kUv1 = 40;       // R16G16Float, location 5
constexpr uint32_t kUv2 = 44;       // R16G16Float, location 6
constexpr uint32_t kLayers = 48;    // R32G32Uint: stages 0 and 1's layers, location 7
constexpr uint32_t kOffsets01 = 56; // R32G32B32A32Float: TexOffsetVS c9.xy, c10.xy, location 8
constexpr uint32_t kOffsets23 = 72; // R32G32B32A32Float: TexOffsetVS c11.xy, c12.xy, location 9
}  // namespace vertex

}  // namespace draws::course
