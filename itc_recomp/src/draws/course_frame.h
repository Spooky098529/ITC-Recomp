// The course's per-pass uniform data for our own draws (docs/shader-rework.md,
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
// The same from the command list's slots (host order): a projection chunk
// of CarScene::Draw (vertex `reg` x4 at `matrix_slots`; pixel `pixel_reg`
// at `pixel_slot` when `pixel_slot` isn't 0).
void OnProjectionChunk(uint32_t key, uint32_t reg, uint32_t matrix_slots, uint32_t pixel_reg,
                       uint32_t pixel_slot);
// UseProjTex (pixel bool b0) set to `on` by a chunk at `key`
// (CameraPass::RecordBegin and RecordEnd's constants chunks).
void OnUseProjTex(uint32_t key, bool on);

// At the frame's hand-over, before the packet goes (draws::HandOver): each
// pass set up this frame gets its blocks updated where they changed.
void HandOver();

}  // namespace draws::course_frame
