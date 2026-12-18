// Sprites through our renderer (docs/shader-rework.md, step 4; "Step 4's
// groundwork"): the billboards (LightGroups::Draw, Billboards::BuildVertices) and the race overlays (trails, smoke, particles, sparks, light sprites, the marker: SpriteList::Record, Sprite::Record).
//
// This system's slot: its game thread code lives in draws/sprites/ (any .cpp
// there is built: CMakeLists.txt's glob), its shaders in
// native/glsl/scene/sprites/ (listed by native/glsl/scene/systems/sprites.py,
// compiled by compile_scene.py into native/generated_scene_sprites*.h), its
// programs described on the render thread by native/scene/sprites.cpp. Its
// draws name draws::Program::kSprites and their program in Draw::variant.
//
// Behind --scene_sprites_draws (off: the replay draws it as before).

#pragma once

#include <cstdint>

namespace draws::sprites {

// --scene_sprites_draws.
bool Enabled();

// At the frame's hand-over (draws::HandOver, main thread), before the
// packet goes: blocks to update, values known only now.
void HandOver();

}  // namespace draws::sprites
