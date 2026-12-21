// The course's draws through our renderer (docs/archived_docs/shader-rework.md, steps 3
// and 5): a merged group, or a material drawn alone, that
// SceneryModel::DrawShape would record into the 360 command list is a draw
// in our list instead, its mesh range (course_meshes), program
// (draws/course.h's kind and variant, from the record's shared shader
// pair), render state (the record's), textures (a group's layer classes or
// a lone material's own, the game's textures, course_frame's projection
// textures) and blocks (course_frame's pass and lights, a material block a
// group or lone material) given here.
//
// The only path (the step 3 flag is gone) where the course's meshes are
// made (the shapes' copies, scenery_lists/batches.h).
// Game thread only.

#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include "draws/draws.h"

namespace scenery_batches {
struct Shape;
struct Group;
struct ShapeCopy;
}  // namespace scenery_batches

namespace draws::course_draws {

bool Enabled();

// What the recorder has for a group's draw (its first material's record), or
// a lone material's (`group` null: `copy` and `record`).
struct GroupDraw {
  const scenery_batches::Shape* shape = nullptr;
  const scenery_batches::Group* group = nullptr;
  // A material drawn alone: its shape's copy (whose mesh holds its
  // triangles) and its record; `offsets` its TexOffsetVS (vertex c9.xy,
  // c10.xy, as float bits; the group's are in its vertices).
  const scenery_batches::ShapeCopy* copy = nullptr;
  uint32_t record = 0;
  uint32_t offsets[4] = {};
  // The shader objects it sets (0: none set by the shape: not drawn here).
  uint32_t vertex_object = 0, pixel_object = 0;
  // The shared pair they are (rec.shared_pair() + the pass's pair offset;
  // 0: the model's own pair, none of ours).
  uint32_t pair = 0;
  // Render state 56 (bits 0-1 the faces culled, bit 2 front is clockwise)
  // and the blend control command 3 sets for target 0 (the blend table's
  // word: source color bits 0-4, color op 5-7, destination color 8-12,
  // source alpha 16-20, alpha op 21-23, destination alpha 24-28).
  uint32_t cull = 0;
  uint32_t blend_control = 0;
  // Vertex c13 (MatColorVS), pixel c63-c67 (20 words), pixel c76 (when set),
  // all float bits in host order.
  uint32_t c13[4] = {};
  uint32_t pixel[20] = {};
  bool has_c76 = false;
  uint32_t c76[4] = {};
  // Render states 96 and 100 (AlphaTestEnable, AlphaRef 0-255).
  bool alpha_test = false;
  uint32_t alpha_ref = 0;
  // The textures it sets at stages 0-3 and 6 (game texture objects; stages 0
  // and 1 are the group's layer classes instead), and stages 0-3's sampler
  // states (AddressU, AddressV; MipFilter, Min/MagFilter shared).
  uint32_t textures[4] = {};
  uint32_t environment = 0;
  uint32_t address_u[4] = {}, address_v[4] = {};
  uint32_t mip_filter = 0, filter = 0;
  // Stages 0-3's MaxAnisotropy and MipMapLodBias (the shape's, float bits).
  uint32_t max_anisotropy = 0, lod_bias = 0;
  // Not a course pass's own draw (course_frame::LoosePassBlock: another
  // view-projection, world or range): its pass and lights blocks (0: the
  // current pass's), and whether its world is the identity (the kinds that
  // place lights or reflections by the vertex's position take only that).
  uint32_t pass_block = 0, lights_block = 0;
  bool world_identity = true;
  // Such a draw's queue key: its Z, alpha blend and alpha function are the
  // state head's before it (HeadBefore), not the course's (0: the course's).
  uint32_t key = 0;
};

// The state FramePasses' heads leave for the draws after them (heads 1 and
// 2 before the course's keys, 5 and 6, 16 and 17: frame_passes/record_part*):
// Z test and write (function 6), alpha blend on, the alpha test on (its
// reference 0) and its function.
struct HeadState {
  bool z = true, blend = false, alpha_test = false;
  uint8_t alpha_func = 4;
};
HeadState HeadBefore(uint32_t key);

// Why a draw wasn't made (Make's refusals, counted and logged).
enum class Refusal : uint8_t { kNone, kNoShaders, kNoProgram, kNoBlocks, kNoMesh };

// The draw for a group or lone material, built in `d`, which must arrive
// value-initialized (as `Draw d{}`); false when refused (`why`: no shaders
// set, no program for its pair, no pass set up, no mesh). Nothing is added:
// a list takes it (RecordList).
// `material_out` (kMaterialFloats floats; may be null): the material
// block's bytes it made (kept draws patch and send them, SendMaterial).
bool Make(const GroupDraw& draw, draws::Draw& d, Refusal* why = nullptr,
          float* material_out = nullptr);
// A material block's floats (draws/course.h's material::kSlots vec4s).
constexpr uint32_t kMaterialFloats = 40;
// A lone material's block (by its record; never freed, so kept draws hold
// the pointer).
struct LoneBlock;
LoneBlock* LoneBlockOf(uint32_t record);
// A group's (`group`) or lone material's (`lone`) block number, with
// `bytes` sent to it when they differ from what it was last sent (as Make
// sends them).
uint32_t SendMaterial(const scenery_batches::Group* group, LoneBlock* lone,
                      const float bytes[kMaterialFloats]);
// The first field where two of Make's draws differ (null: none; for the
// kept draws' check).
const char* DrawDifference(const draws::Draw& a, const draws::Draw& b);
// A list of draws made by Make (their order kept), its number for the
// marker; their projection textures are filled at the hand-over.
uint32_t RecordList(std::span<const draws::Draw> draws);
// Make and RecordList for one draw: the list whose marker stands in for the
// group's marker and draw, or none.
std::optional<uint32_t> Record(const GroupDraw& draw);

// At the frame's hand-over, after course_frame::HandOver: the projection
// textures (samplers 8-11) of the lit kinds' draws recorded this frame, as
// the queue leaves them at their pass's key.
void HandOver();

// A group's material block no longer used (its group reset or freed): kept
// for the next group made.
void ReleaseBlock(uint32_t block);

// The refusals so far, by kind (for the log).
struct Counts {
  uint64_t drawn = 0, no_shaders = 0, no_program = 0, no_blocks = 0, no_mesh = 0;
};
const Counts& CountsSoFar();

}  // namespace draws::course_draws
