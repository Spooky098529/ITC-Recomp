// See shadows.h.

#include "draws/shadows/shadows.h"

#include "base/flags.h"

ITC_FLAG_BOOL(scene_shadows_draws, false, "ITC",
              "docs/shader-rework.md, step 4: the depth, shadow and projection passes drawn "
              "by our own programs and blocks instead of the 360 command list's replay");

namespace draws::shadows {

bool Enabled() { return ITC_FLAG(scene_shadows_draws); }

void HandOver() {}

}  // namespace draws::shadows
