// The race overlays' camera-facing sprites as plain C++ (B7 in
// docs/archived_docs/rexglue-removal.md; the functions are in docs/functions/sprites.md).
// The sprite lists live on the overlays' guest stacks and are read by
// recompiled recorders, so these work on guest memory (level 1 of "The
// boundary rule"). Adapters: src/hooks/sprites.cpp.

#pragma once

#include <cstdint>

#include "base/flags.h"

ITC_FLAG_DECLARE(bool, log_sprite_counts);

namespace sprites {

// A sprite list's corners (500 sprites of 4) and a single sprite's.
constexpr uint32_t kListCorners = 2000;
constexpr uint32_t kSpriteCorners = 4;

// SpriteList::Reset (sub_821298C0) and Sprite::Reset (sub_8211EB60), the
// same code for `corners` corners: at `sprite`, the identity matrix (+0,
// written to the 16-byte aligned rows as the game's vector stores do, after
// w = 1.0 at +12, +28, +44 and +60), +64, +68 and +72 cleared, and w = 1.0 in
// each corner (16 bytes apart from +80, the float at +92), whatever the
// count will be.
// `caller` names the calling function for --log_sprite_counts.
void ResetSprites(uint32_t sprite, uint32_t corners, const char* caller = __builtin_FUNCTION());

// --log_sprite_counts: a sprite list recorded (SpriteList::Record) with
// `count` sprites (its count word, before the 500 cap).
void NoteSpriteListDrawn(uint32_t list, uint32_t count);

// Overlay::LayerFor (sub_82126630): the render queue layer the overlays
// submit their sprites with for a camera pass index: 2 -> 491, 3 -> 53,
// anything else 270.
uint32_t LayerFor(uint32_t pass_index);

// Vec4::Equal (sub_82123300): whether all four components are equal (as
// floats: -0 equals 0, NaN equals nothing).
bool Equal4(const float a[4], const float b[4]);

// Trail::TurnSide (sub_82129940): which way a trail turns about the vertical
// from direction a to direction b: 0 if they're equal (Equal4), 1 if their
// cross product's y (as the game computes it, -(a.x b.z - a.z b.x), flushing
// denormals to zero) is above `zero` (the game's 0.0), else -1.
int32_t TurnSide(const float a[4], const float b[4], float zero);

// ScreenRect::Record (sub_82128E70)'s recording, before its submit, through
// our renderer (draws/sprites/sprites.h): a quad of four white vertices at
// the rectangle's pixels (+80 x, +84 y, +88 width, +92 height, integers;
// +96-+108 the texture coordinates u0, v0, u1, v1) with its texture (+112),
// alpha blended or not (+116), and a chunk holding only its marker. Returns
// the chunk, which the caller then submits to the render queue.
uint32_t RecordScreenRect(uint32_t rect);

}  // namespace sprites
