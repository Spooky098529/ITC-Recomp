// The light glows' billboards (the light groups) as plain C++ (B7 in
// docs/archived_docs/rexglue-removal.md; the functions are in docs/functions/sprites.md).
// The material and its lights live on the guest stack and in level data, and
// the vertices go to the game's vertex ring, all read by recompiled code, so
// these work on guest memory (level 1 of "The boundary rule"). Adapters:
// src/hooks/billboards.cpp.

#pragma once

#include <cstdint>

namespace car_scene_draw {
struct SceneDrawCalls;
}

namespace sprites {

// BillboardMaterial::Init (sub_8209F5A0): alpha mode +0 = 1, blend mode
// +4 = 1, +8, +12 (texture), +16, +32 (light count) and +36 (lights) = 0.
void InitBillboardMaterial(uint32_t material);

// BillboardMaterial::SetLights (sub_8209F5C8): +32 = count, +36 = lights,
// unless count is 0.
void SetBillboardLights(uint32_t material, uint32_t count, uint32_t lights);

// Billboards::BuildVertices (sub_8209C6E0): gone since the billboards are
// instanced (draws/sprites/sprites.h, kProgramBillboard): its quads and its
// culling (no size, beyond the camera pass's draw distance, behind its
// flattened look direction) are billboard.vert's; the ring isn't used (its
// room check, 4,096 vertices a half, no longer drops lights).

// The recording (src/sprites/billboard_record.cpp). Each takes `stack`, the
// guest r1 at entry, and keeps the original's frame below it (its back chain
// and temporaries; its guest calls made from it through `calls` with the
// original's return addresses). Flush-to-zero off at entry and exit.

// Billboards::Record (sub_8209CC38): the material's lights drawn through our
// renderer as one instanced draw (draws/sprites/sprites.h, AddBillboards; no
// commands recorded, no vertices built): the states the original's RecordState (sub_8209C1A0) recorded
// by the material's alpha mode (+0) and blend mode (+4), the transform the
// camera pass's (`[set]`) view (+16) x projection (+80), the texture (+12) in
// stage 0; a chunk holding only the marker handed to the render queue (layer
// `set` + 4, depth 0.0) when the material has lights. Returns the original's
// r3 (the list, or the queue call's).
uint64_t RecordBillboards(const car_scene_draw::SceneDrawCalls& calls,
                          uint32_t stack, uint32_t set, uint32_t material);
// Billboards::Draw (sub_8209CDB0): 0 when the material has no lights (+32),
// else Record (inside its wrap's checks) and 1.
uint64_t DrawBillboards(const car_scene_draw::SceneDrawCalls& calls,
                        uint32_t stack, uint32_t set, uint32_t material);

// The light groups' draw (sub_82148658, LightGroups::Draw): for each of the
// groups (`groups` + 0 the count, the first at +16: its flags +0, texture id
// +4, light count +44, lights from +60, 48 bytes each), a material on its
// 192-byte frame (+80): alpha mode 1024 (flag 0x200), else 64 (0x10) or 32;
// blend mode 2 (0x40) or 4; with `xpr`, the texture from the XPR by the id or
// its animation's current frame in `animations`; Draw. Returns the last
// Draw's r3 (`set` with no groups).
uint64_t DrawLightGroups(const car_scene_draw::SceneDrawCalls& calls,
                         uint32_t stack, uint32_t set, uint32_t groups, uint32_t xpr,
                         uint32_t animations);

}  // namespace sprites
