// See sprites.h.

#include "draws/sprites/sprites.h"

#include "base/flags.h"

ITC_FLAG_BOOL(scene_sprites_draws, false, "ITC",
              "docs/shader-rework.md, step 4: the billboards and race overlays drawn by our "
              "own programs and blocks instead of the 360 command list's replay");

namespace draws::sprites {

bool Enabled() { return ITC_FLAG(scene_sprites_draws); }

void HandOver() {}

}  // namespace draws::sprites
