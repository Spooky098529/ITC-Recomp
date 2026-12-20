// The world-space sprites' recorders (docs/functions/sprites.md) as plain
// C++: a single sprite (the marker above opponents) and a sprite list (the
// light trails, smoke, particles), each drawn through our renderer
// (draws/sprites/sprites.h): its quads built on the CPU, a chunk holding only
// its list's marker on the command list at [0x826C5D60], handed to the
// render queue at [0x826C5D5C] (the queue's Add straight from the registers
// where lifted::TryDirect answers it). Render-path code: checked by frame
// dumps. Their wraps in src/frame_pacing/per_frame_logic.cpp (the corners
// blended between ticks) stay.

#pragma once

#include "lifted/lifted.h"

#include <cstdint>

namespace sprites {

// Sprite::Record (sub_821281A8): r3 = the sprite (+0 its matrix, +68 and +72
// the blend and depth kinds, +80 its four corners, +144 the corners' colors,
// +208 to +220 the texture coordinates, +224 a state word), r4 = the camera
// pass (+144 its view-projection), r5 = the render queue's layer. From its
// 272-byte frame below `sp`; returns the queue call's r3.
uint64_t SpriteRecord(uint32_t sp, uint64_t r13, uint32_t sprite, uint32_t camera,
                      uint32_t layer);

// SpriteList::Record (sub_82128750): r3 = the list (as a sprite, with up to
// 500 sprites: count at +0x109F0, the state word at +0x109F4, corners at +80
// + 64i, colors at +32080 + 64i, texture coordinate choices at +64080 + 4i
// and +66080 + 4i), r4 = the camera pass, r5 = the layer. From its 368-byte
// frame below `sp`; returns the queue call's r3.
uint64_t SpriteListRecord(uint32_t sp, uint64_t r13, uint32_t list,
                          uint32_t camera, uint32_t layer);
// The light trails under delta time (race_overlays/light_trails.h): while
// set (not null), SpriteListRecord draws with draws::sprites::kProgramTrail,
// sprite i's alpha `alphas[i]` (0-1) and its gray its color's red byte, in
// place of the corners' alpha bytes. Set around the trail's list draws only.
void SetTrailAlphas(const float* alphas);

// SpriteList::Draw (sub_821292B0) and Sprite::Draw (sub_82129298), the
// lifted callers' entry points, without their registers: when the object's
// +64 word is 0, its recorder's entry (sub_82128750's, sub_821281A8's, in
// src/frame_pacing/per_frame_logic.cpp: the corners blended around the
// recording, --debug_hide, the originals with --native_world_sprites off),
// else nothing ({r3, f1} as they came). The registers are the lifted
// Draws' (r6 to r9 reach the originals as they would); `lr` the return
// address the Draw was called with (Sprite::Record's wrap pairs sprites by
// it). r3 and f1 as the recorder's entry leaves them.
lifted::Result DrawSpriteList(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5,
                              uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, double f1);
lifted::Result DrawSprite(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5,
                          uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, double f1,
                          uint32_t lr);

}  // namespace sprites
