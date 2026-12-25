// The course moved to our own draws (docs/archived_docs/shader-rework.md, step 3): the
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
// (With draws::camera_relative::PreciseVertices, y, z, w of kFlags and of
// kColorScale: the main camera's place in two parts, which the vertex shaders
// take off the vertices; the rest of both blocks is measured from there.)
// A factor on the color (x): 1, or 0 for --scene_course_draws_black.
constexpr uint32_t kColorScale = 11;
constexpr uint32_t kSlots = 12;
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
constexpr uint32_t kSlots = 89;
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
// A material drawn alone (not in a merged group, draws/course_draws.h's
// GroupDraw::record): its vertices' layer and offset words aren't its own
// (zero, or a group's it left), so the shaders take layer 0 of stages 0
// and 1 (its own game textures) and these offsets instead.
constexpr uint32_t kTexOffsets = 8;  // TexOffsetVS: c9.xy in xy, c10.xy in zw
constexpr uint32_t kAlone = 9;       // x: 1 drawn alone, 0 a merged group
constexpr uint32_t kSlots = 10;
}  // namespace material
// (Block 1, the object, isn't used by the course: its world is the
// identity. Cars will use it.)

// --- Vertices: one host-order copy a merged segment, this layout ---
// Made once at load from the merged copy (scenery_batches): the 360's
// declaration's streams (stream 1 FLOAT3 positions, stream 2 FLOAT16_4
// normal and tangent, stream 0 D3DCOLOR and FLOAT16_2 UV0-2, then the
// merged copy's layer words), byte-swapped into PC formats.
// A mesh's vertex buffer holds two regions: every vertex's base (kBaseStride
// bytes each, binding 0), then from WordsAt(count) every vertex's layer and
// offset words (kWordStride bytes each, binding 1), so a run of vertices'
// words, rewritten when a group is made or its offsets move, is one
// contiguous range. The draw binds both from the same buffer.
namespace vertex {
// Binding 0: offset, format (gpu::Format), shader location.
constexpr uint32_t kBaseStride = 48;
constexpr uint32_t kPosition = 0;   // R32G32B32A32Float (w 1), location 0
constexpr uint32_t kNormal = 16;    // R16G16B16A16Float, location 1
constexpr uint32_t kTangent = 24;   // R16G16B16A16Float (NORMAL 1), location 2
constexpr uint32_t kColor = 32;     // R8G8B8A8Unorm (r, g, b, a in memory), location 3
constexpr uint32_t kUv0 = 36;       // R16G16Float, location 4
constexpr uint32_t kUv1 = 40;       // R16G16Float, location 5
constexpr uint32_t kUv2 = 44;       // R16G16Float, location 6
// Binding 1: the same, in the words region.
constexpr uint32_t kWordStride = 40;
constexpr uint32_t kLayers = 0;     // R32G32Uint: stages 0 and 1's layers, location 7
constexpr uint32_t kOffsets01 = 8;  // R32G32B32A32Float: TexOffsetVS c9.xy, c10.xy, location 8
constexpr uint32_t kOffsets23 = 24; // R32G32B32A32Float: TexOffsetVS c11.xy, c12.xy, location 9
// Both regions' bytes a vertex.
constexpr uint32_t kBytes = kBaseStride + kWordStride;
// Where the words region starts in a mesh of `count` vertices: right after
// the bases (kBaseStride keeps it 16-byte aligned).
static_assert(kBaseStride % 16 == 0);
constexpr uint32_t WordsAt(uint32_t count) { return count * kBaseStride; }
}  // namespace vertex

// --- The programs: our hand-written course shaders (step 3) ---
// Four kinds, each with variants (switches compiled in). The game thread
// picks a group's from the shared shader pair its record sets
// (ProgramOfPair: the pair's index, rec.shared_pair() + the pass's pair
// offset); the render thread makes the shaders for a kind and variant.
enum class Kind : uint8_t {
  kVertexColor,       // no normal, no lights: textures times the vertex color
  kVertexColorWorld,  // the same with a world position and normal: an
                      // environment cube or the point lights
  kLitProjected,      // the point lights (diffuse, specular), the shadow and
                      // the projection textures
  kLitProjectedBump,  // kLitProjected with a tangent-space normal map
  // The minimap's map (the course set's +1064 list drawn from above,
  // minimap/draw.cpp): a model's own pair, vs_0F5D4997 and ps_7436AD1E: the
  // vertex color times MatColorVS, faded to fogColor (pixel c76, the
  // material block's kPixelC76) by the distance (VS c86, the pass block's
  // kRange). No textures.
  kFog,
  kNone,              // no program: the group stays with the replay
};

// The variant's switches (bits), as the game's shaders have them.
namespace variant {
constexpr uint16_t kTwoTextures = 1 << 0;  // tx1 at stage 1 (uv1); else tx0 only
constexpr uint16_t kDetailBlend = 1 << 1;  // tx1 mixed over tx0 (else added)
constexpr uint16_t kShadeBase = 1 << 2;    // the shade on tx0's color
constexpr uint16_t kShadeDetail = 1 << 3;  // the shade on tx1's color
constexpr uint16_t kShadeResult = 1 << 4;  // the shade on the result
constexpr uint16_t kVertexAlpha = 1 << 5;  // the vertex color's alpha scales coverage
constexpr uint16_t kColor = 1 << 6;        // the vertex color is read (the lit kinds
                                           // without it: shade 1, diffuse dropped)
constexpr uint16_t kEnvCube = 1 << 7;      // kVertexColorWorld: the environment cube
                                           // (kTwoTextures: where tx1 doesn't cover)
constexpr uint16_t kPointLights = 1 << 8;  // kVertexColorWorld: the 4 point lights' diffuse
}  // namespace variant

struct Program {
  Kind kind = Kind::kNone;
  uint16_t variant = 0;
  bool operator==(const Program&) const = default;
};

// The course's shared pairs (Shaders::LoadAll's third run: assets 24258-24368,
// the course's files 1247-1358, pair 2000 + (file - 1247) / 2), from their
// shaders (game/shaders.json's found_in, materials/variants.txt's defines).
// Pairs 2000-2026 draw the main passes, 2028 on (+28) the mirrored ones.
// The vertex shaders of 2027, 2031-2035 and 2037-2054 are the same
// microcode as the others' (game/shaders.json's found_in lists only a
// shader's first 8 files; its found_count has them all: vs_86F28F82 is
// 2001-2006, 2029-2034 and 2049-2054's, vs_0AA13C6A 2021-2027 and the
// point lights' 2035-2048), so their kind is their pixel shader's
// (materials/variants.txt names each one's features).
constexpr Program ProgramOfPair(uint32_t pair) {
  using namespace variant;
  constexpr uint16_t kVc = kColor | kVertexAlpha | kTwoTextures;  // vertex_color's two-texture ones
  switch (pair) {
    case 2000:
    case 2028:
    case 2055:
      return {Kind::kVertexColor, kColor | kVertexAlpha | kShadeResult};
    case 2001:
    case 2029:
    case 2049:
      return {Kind::kVertexColor, kVc | kShadeBase};
    case 2002:
    case 2030:
    case 2050:
      return {Kind::kVertexColor, kVc | kDetailBlend | kShadeResult};
    case 2003:
    case 2031:
    case 2051:
      return {Kind::kVertexColor, kVc | kDetailBlend | kShadeDetail | kShadeResult};
    case 2004:
    case 2032:
    case 2052:
      return {Kind::kVertexColor, kVc};
    case 2005:
    case 2033:
    case 2053:
      return {Kind::kVertexColor, kVc | kDetailBlend | kShadeDetail};
    case 2006:
    case 2034:
    case 2054:
      return {Kind::kVertexColor, kVc | kDetailBlend};
    // ps_72A2 and ps_A31B: two textures, no vertex color (the shade white).
    case 2039:
    case 2046:
      return {Kind::kVertexColor, kTwoTextures};
    case 2041:
    case 2048:
      return {Kind::kVertexColor, kTwoTextures | kDetailBlend};

    case 2007: return {Kind::kLitProjected, kColor | kShadeResult};
    case 2008: return {Kind::kLitProjected, kTwoTextures | kColor | kShadeBase};
    case 2009: return {Kind::kLitProjected, kTwoTextures | kDetailBlend | kColor | kShadeResult};
    case 2010:
      return {Kind::kLitProjected,
              kTwoTextures | kDetailBlend | kColor | kShadeDetail | kShadeResult};
    case 2011: return {Kind::kLitProjected, kTwoTextures};
    case 2012: return {Kind::kLitProjected, kTwoTextures | kDetailBlend | kColor | kShadeDetail};
    case 2013: return {Kind::kLitProjected, kTwoTextures | kDetailBlend};

    // 2014's normal map is at stage 1 (no tx1), the others' at stage 2.
    case 2014: return {Kind::kLitProjectedBump, kColor | kShadeResult};
    case 2015: return {Kind::kLitProjectedBump, kTwoTextures | kColor | kShadeBase};
    case 2016:
      return {Kind::kLitProjectedBump, kTwoTextures | kDetailBlend | kColor | kShadeResult};
    case 2017:
      return {Kind::kLitProjectedBump,
              kTwoTextures | kDetailBlend | kColor | kShadeDetail | kShadeResult};
    case 2018: return {Kind::kLitProjectedBump, kTwoTextures};
    case 2019:
      return {Kind::kLitProjectedBump, kTwoTextures | kDetailBlend | kColor | kShadeDetail};
    case 2020: return {Kind::kLitProjectedBump, kTwoTextures | kDetailBlend};

    case 2021: return {Kind::kVertexColorWorld, kVc | kShadeBase | kEnvCube};
    case 2022: return {Kind::kVertexColorWorld, kVc | kDetailBlend | kShadeResult | kEnvCube};
    case 2023:
      return {Kind::kVertexColorWorld,
              kVc | kDetailBlend | kShadeDetail | kShadeResult | kEnvCube};
    case 2024: return {Kind::kVertexColorWorld, kVc | kEnvCube};
    case 2025: return {Kind::kVertexColorWorld, kVc | kDetailBlend | kShadeDetail | kEnvCube};
    case 2026: return {Kind::kVertexColorWorld, kVc | kDetailBlend | kEnvCube};
    // ps_BEBB: one texture and the environment cube.
    case 2027: return {Kind::kVertexColorWorld, kColor | kVertexAlpha | kShadeResult | kEnvCube};
    // The point lights' diffuse (the +28 passes' lit shaders): ps_CACE8,
    // ps_02E1, ps_FBC2D, ps_0D4B, ps_10A7.
    case 2035:
    case 2042:
      return {Kind::kVertexColorWorld, kColor | kShadeResult | kPointLights};
    case 2036:
    case 2043:
      return {Kind::kVertexColorWorld, kTwoTextures | kColor | kShadeBase | kPointLights};
    case 2037:
    case 2044:
      return {Kind::kVertexColorWorld,
              kTwoTextures | kDetailBlend | kColor | kShadeResult | kPointLights};
    case 2038:
    case 2045:
      return {Kind::kVertexColorWorld,
              kTwoTextures | kDetailBlend | kColor | kShadeDetail | kShadeResult | kPointLights};
    case 2040:
    case 2047:
      return {Kind::kVertexColorWorld,
              kTwoTextures | kDetailBlend | kColor | kShadeDetail | kPointLights};
    // Not shared pairs: a model's own pair's shaders, named by
    // ProgramOfShaders' pseudo pair numbers.
    case 3000: return {Kind::kFog, 0};
    default: return {};
  }
}

// A model's own shader pair (a material whose shared pair is 0) by its
// shaders' microcode hashes: the pseudo pair ProgramOfPair takes for it, or
// 0 (none of ours).
constexpr uint32_t kFogPair = 3000;
constexpr uint32_t PairOfShaders(uint64_t vertex_shader, uint64_t pixel_shader) {
  if (pixel_shader == 0x7436AD1E3A817843ull) {
    static_cast<void>(vertex_shader);  // vs_0F5D4997 (its draws' hash differs by patching)
    return kFogPair;
  }
  return 0;
}

// A program's pixel textures in binding order (views at bindings 0..n-1 of
// set 3, then a sampler each): the game sampler stage each binding reads
// (draws::Draw::textures[i] is stage stages[i]'s texture). Stages 0 and 1
// are the group's layer class arrays (2D arrays, sampled at the vertex's
// layers); 2 the normal map (a game texture); 6 the environment cube;
// 8 the headlight projector's depth (plshd00), 9 and 10 the projection
// images (prjtx0, prjtx1), 11 the projectors' mask (plmask00).
struct TextureStages {
  uint32_t count = 0;
  uint8_t stages[8] = {};
  uint16_t cube = 0;  // bit i: binding i is a cube
};
constexpr TextureStages TexturesOf(Program p) {
  TextureStages t;
  auto add = [&](uint8_t stage) { t.stages[t.count++] = stage; };
  const bool two = (p.variant & variant::kTwoTextures) != 0;
  switch (p.kind) {
    case Kind::kVertexColor:
      add(0);
      if (two) add(1);
      break;
    case Kind::kVertexColorWorld:
      add(0);
      if (two) add(1);
      if (p.variant & variant::kEnvCube) {
        t.cube |= uint16_t(1u << t.count);
        add(6);
      }
      break;
    case Kind::kLitProjected:
    case Kind::kLitProjectedBump:
      add(0);
      if (p.kind == Kind::kLitProjectedBump) {
        add(1);  // tx1, or the normal map for the one-texture variant
        if (two) add(2);
      } else if (two) {
        add(1);
      }
      add(8);
      add(9);
      add(10);
      add(11);
      break;
    case Kind::kFog:
    case Kind::kNone:
      break;
  }
  return t;
}

constexpr const char* KindName(Kind kind) {
  switch (kind) {
    case Kind::kVertexColor: return "vertex_color";
    case Kind::kVertexColorWorld: return "vertex_color_world";
    case Kind::kLitProjected: return "lit_projected";
    case Kind::kLitProjectedBump: return "lit_projected_bump";
    case Kind::kFog: return "fog";
    default: return "none";
  }
}

// The fixed state of the course's group draws (not the record's): the
// FramePasses state head before every course key (head 1, the key before
// each pass's group keys; record_part1.cpp) sets Z test and write on, Z
// function 6 (greater or equal, gpu::CompareOp), the alpha function 4
// (greater), color write 0xF and no depth bias.
constexpr uint8_t kZFunc = 6;
constexpr uint8_t kAlphaFunc = 4;

}  // namespace draws::course
