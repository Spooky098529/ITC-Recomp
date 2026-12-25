// The course's per-pass uniform data for our own draws (docs/archived_docs/shader-rework.md,
// step 3): blocks 0 (the pass) and 2 (the lights and projections) of
// draws/course.h, filled on the game thread from where the game computes
// them today, one pair of blocks per camera pass that draws the course.
//
// Two kinds of values feed them:
// - Values the game reads from its globals while it records a pass's draws
//   (the view-projection, the view, the eye, VS c86, the pixel lights): taken
//   by OnPass where the course's draw code sets them up for a pass.
// - Values the game sets in chunks ordered by key in the render queue, which
//   stay in the shaders' constant array until the next chunk sets them (the
//   projector and fit matrices, the headlight projectors' masks, their pixel
//   values, UseProjTex): recorded with their keys as they're made, and
//   resolved at the hand-over for each pass's key, as the queue's order
//   would leave them when that pass's draws run.
// At the hand-over (once a frame, the backend's rule) each pass's blocks are
// updated only when their bytes differ from the last update.

#pragma once

#include <cstdint>

namespace draws::course_frame {

// The course's camera passes (the pass table's 0-19 and the cars' shadow
// map, 20).
constexpr uint32_t kCameraPasses = 21;

// Block numbers (draws::NewBlock) for Draw::blocks[0] and [2]; 0 when the
// pass hasn't been set up yet.
struct Blocks {
  uint32_t pass = 0;    // Draw::blocks[0]
  uint32_t lights = 0;  // Draw::blocks[2]
};
// A camera pass's blocks (made on its first OnPass).
Blocks BlocksFor(uint32_t camera_pass);
// The blocks of the pass OnPass last set up (the one whose draws are being
// recorded now, as SceneryModel::RecordShape runs inside Scenery::DrawArea).
Blocks Current();

// Game thread hooks.
// A pass's draws about to be recorded: `description` the pass description
// (schema::SceneryPassDesc: its camera pass and keys), `view_projection` the
// guest address of the view-projection copy the draws use. Called after
// RecordHeadlightProjectors and the view's copy to 0x8265ECA0.
void OnPass(uint32_t description, uint32_t view_projection);
// A queue chunk setting vertex slots `first_c` on (`count` vec4s, host-order
// floats) at `key`; slots the course doesn't read are ignored.
void OnVertexChunk(uint32_t key, uint32_t first_c, const float* values, uint32_t count);
// The same for a pixel stage vec4 (c68, c69, c77).
void OnPixelChunk(uint32_t key, uint32_t c, const float values[4]);
// What CarScene::Draw's projection chunk set (its values handed over, the
// chunk no longer recorded): vertex `reg` x4 = `matrix` (16 host-order
// floats), pixel `pixel_reg` = `pixel` (4 floats; none when null), and the
// texture bound at `sampler` (a render target's texture object;
// Min/MagFilter `filter`, MipFilter 2).
void OnProjectionChunk(uint32_t key, uint32_t reg, const float* matrix, uint32_t pixel_reg,
                       const float* pixel, uint32_t sampler, uint32_t filter,
                       uint32_t texture);
// A queue chunk binding `texture` (a game texture object) at `sampler` with
// these sampler states at `key` (SceneDraw::SharedTextures' plmask00 at 11);
// samplers other than 8-11 are ignored.
void OnTextureChunk(uint32_t key, uint32_t sampler, uint32_t texture, uint32_t filter,
                    uint32_t mip_filter);

// The camera pass OnPass last set up (kCameraPasses: none).
uint32_t CurrentPass();
// Whether the view-projection at `view_projection` (a guest address) is the
// one OnPass took for the current pass: a draw with it (and the identity
// world) is the course's in that pass; others (the minimap's top view) have
// no blocks of ours.
bool MatchesCurrent(uint32_t view_projection);
// The same for a view-projection's 16 words already read (as
// guest::LoadWords gives them).
bool MatchesCurrentWords(const uint32_t view_projection[16]);

// A pass block for a draw that isn't a course pass's own (another
// view-projection: the minimap's top view; a world other than the identity:
// the point lists, the course set's model; a range of its own): the current
// pass's values (none: zeros, the color scale 1) with the view-projection
// slots `world_view_projection` (16 floats, the game's rows: world x
// view-projection) and the range `range` (VS c86). This frame's (blocks
// reused frame to frame in the order asked, sent when their bytes differ).
// `in_world`: with PreciseVertices, the vertices are in the world, and
// `world_view_projection` takes them measured from the main camera.
uint32_t LoosePassBlock(const float world_view_projection[16], const float range[4],
                        bool in_world = false);
// The current pass's lights block, or an empty one (no pass set up).
uint32_t LightsBlockOrEmpty();

// The textures the course's lit kinds read at samplers 8-11 (the projector's
// depth, the two projection images, the projectors' mask) as the queue
// leaves them at a camera pass's key, resolved by the last HandOver for the
// passes set up in its frame (texture 0: none bound).
struct ProjectionTexture {
  uint32_t texture = 0;
  uint32_t filter = 0, mip_filter = 0;
};
constexpr uint32_t kProjectionSamplerFirst = 8;
constexpr uint32_t kProjectionSamplers = 4;
const ProjectionTexture* ProjectionTextures(uint32_t camera_pass);
// UseProjTex (pixel bool b0) set to `on` by a chunk at `key`
// (CameraPass::RecordBegin and RecordEnd's constants chunks).
void OnUseProjTex(uint32_t key, bool on);

// At the frame's hand-over, before the packet goes (draws::HandOver): each
// pass set up this frame gets its blocks updated where they changed.
void HandOver();

}  // namespace draws::course_frame
