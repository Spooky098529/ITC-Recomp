// The cars moved to our own draws (docs/archived_docs/shader-rework.md, step 4;
// docs/archived_docs/shader-rework-step4-cars.md): the contract the cars' pieces share.
// Uniform blocks are arrays of vec4 (std140), a slot each; their slots, the
// vertex layout and the textures are fixed here, and every piece (the game
// thread's writers in draws/cars/, the shaders in native/glsl/scene/cars/,
// the render thread's descriptions in native/scene/cars.cpp) follows them.
//
// Names are the game shaders' own (their constant tables in
// native/glsl/game/shaders.json); "c" numbers are the vec4 slots they had in
// the 360's constant array, for reference.
//
// What's moved: the merged car parts (car_draw/part_batches.cpp: each car's
// opaque group 0 materials joined in segments, a segment a vertex shader,
// drawn a run of parts at a time). A run is drawn from our list in place of
// its lights, part markers (0x42), state chunks and joined draws.

#pragma once

#include <cstdint>

namespace draws::cars {

// --- Block 0: the scene (a run's: the car's lights in its pass; both
// stages) ---
// Slots 0-62 are pixel c0-c62 as Recorder::RecordSceneLights records them
// for the run's parts (slot = c): matView c0-c3 (rows), EyePos c4, DLightDir
// c5-7, PntLightPos c8-15, PntLightAtten c16-23, SpotLightDir c24-31,
// SpotLightCone c32-39, AmbientColor c40, DLightColor c41-43,
// DLightSpecularColor c44-46, PntLightColor c47-54, PntLightSpecularColor
// c55-62. Then what the queue's chunks leave at the run's key (CarScene::
// Draw's light chunk, CameraPass::RecordBegin's constants).
namespace scene {
constexpr uint32_t kView = 0;          // 4 slots (PS c0-c3)
constexpr uint32_t kEye = 4;           // PS c4 (and VS c8)
constexpr uint32_t kLightsC0 = 0;      // PS c5-c62 at slots 5-62
constexpr uint32_t kShadowMatrix = 63; // 4 slots: matDLVPVS (VS c14-c17)
constexpr uint32_t kShadowMapSize = 67;// PS c77
constexpr uint32_t kFlags = 68;        // x UseProjTex (PS b0) as 0 or 1
constexpr uint32_t kSlots = 69;
}  // namespace scene

// --- Block 1: the object (a run's parts: each part's matrices as
// Recorder::RecordObject records them for its draw) ---
namespace object {
constexpr uint32_t kParts = 16;       // a segment's parts (part_batches.cpp's kCarParts)
constexpr uint32_t kPartSlots = 8;
constexpr uint32_t kWvp = 0;          // + 8 * part: 4 slots, matWVPVS (VS c0-c3), rows
constexpr uint32_t kWorld = 4;        // + 8 * part: 4 slots, matWorldVS (VS c4-c7), rows
constexpr uint32_t kSlots = 128;     // what the shaders declare
static_assert(kSlots == kParts * kPartSlots);
// What's sent: every mesh's vertices carry part 0 (cars.cpp, ReadStreams:
// kNoWords, so ConvertVertices zeroes vertex::kPart), so the shaders read
// slots 0-7 alone and the block holds those. Past them the shaders would
// see other bytes, not zeros: Vulkan and Direct3D 11.1 bind
// gpu::Backend::kMaxBlockSize from a block's offset (the arena's neighboring
// blocks), and Direct3D 11.0 copies the block into a 256-byte buffer whose
// rest is undefined. Should part numbers come back, send kSlots.
constexpr uint32_t kSentSlots = kPartSlots;
}  // namespace object

// --- Block 3: the material (a group's first material's record, sent again
// only when its bytes change) ---
namespace material {
constexpr uint32_t kMatColorVS = 0;         // VS c13
constexpr uint32_t kBaseColor = 1;          // PS c63
constexpr uint32_t kMatParam = 2;           // PS c64
constexpr uint32_t kMatAmbientDiffuse = 3;  // PS c65
constexpr uint32_t kMatSpecularColor = 4;   // PS c66
constexpr uint32_t kModTexAlpha = 5;        // PS c67
// The alpha test: x the function (gpu::CompareOp; 7 always: none), y the
// reference (0-1).
constexpr uint32_t kAlphaTest = 6;
// A part drawn whole (step 5, its own mesh): TexOffsetVS c9-c12's x and y
// (xy uv0's, zw uv1's; xy uv2's), added to the vertex's (0 there); 0 for
// the merged parts, whose vertices carry them.
constexpr uint32_t kOffsets01 = 7;
constexpr uint32_t kOffsets23 = 8;
constexpr uint32_t kSlots = 9;
}  // namespace material

// --- Vertices: one host-order mesh a segment of a car's plan, this layout
// ---
// Made when the plan is finished from the segment's joined streams: the
// 360's declaration's elements (positions, normals, tangents, colors and
// texture coordinates in any of the formats the cars use: 32-bit floats,
// half floats, D3DCOLOR) each made four floats (exact: halves and bytes
// widen without rounding), and the words part_batches.cpp writes after
// each vertex of stream 0 (the part's number in its segment, the layers of
// stages 0 and 1, the material's c9-c12 x and y).
namespace vertex {
constexpr uint32_t kStride = 160;
// offset, format (gpu::Format), shader location
constexpr uint32_t kPosition = 0;    // R32G32B32A32Float (w 1), location 0
constexpr uint32_t kNormal = 16;     // R32G32B32A32Float, location 1
constexpr uint32_t kTangent = 32;    // R32G32B32A32Float, location 2
constexpr uint32_t kColor = 48;      // R32G32B32A32Float (r, g, b, a; white when none), location 3
constexpr uint32_t kUv0 = 64;        // R32G32B32A32Float, location 4
constexpr uint32_t kUv1 = 80;        // R32G32B32A32Float, location 5
constexpr uint32_t kUv2 = 96;        // R32G32B32A32Float, location 6
constexpr uint32_t kLayers = 112;    // R32G32Uint: stages 0 and 1's layers, location 7
constexpr uint32_t kOffsets01 = 120; // R32G32B32A32Float: TexOffsetVS c9.xy, c10.xy, location 8
constexpr uint32_t kOffsets23 = 136; // R32G32B32A32Float: TexOffsetVS c11.xy, c12.xy, location 9
constexpr uint32_t kPart = 152;      // R32Uint: the part's number in its segment, location 10
}  // namespace vertex

// --- The programs (native/glsl/scene/cars/, systems/cars.py) ---
// A program is one of the game's car pixel shaders written again over our
// blocks (cars/lit.frag or cars/unlit.frag with that shader's features as
// defines, as native/glsl/materials/variants.txt lists them), with our
// vertex shader (cars/part.vert). Draw::variant: the pixel shader's index in
// systems/cars.py's list, | kNormalizeNormal when the game's vertex shader
// normalizes the normal.
namespace variant {
constexpr uint32_t kPixelMask = 0xFF;
constexpr uint32_t kNormalizeNormal = 1u << 8;
}  // namespace variant

// The fixed state of the car parts' draws (not the record's): what
// FramePasses' state head before the cars' keys leaves (seen at the
// replay's car part draws): Z test on, greater or equal (gpu::CompareOp),
// the alpha function greater, color write 0xF.
constexpr uint8_t kZFunc = 6;
constexpr uint8_t kAlphaFunc = 4;

}  // namespace draws::cars
