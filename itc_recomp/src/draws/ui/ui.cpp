// See ui.h.

#include "draws/ui/ui.h"

#include "base/flags.h"

ITC_FLAG_BOOL(scene_ui_draws, false, "ITC",
              "docs/shader-rework.md, step 4: the HUD and UI movies drawn by our own programs "
              "and blocks instead of the 360 command list's replay");

namespace draws::ui {

bool Enabled() { return ITC_FLAG(scene_ui_draws); }

void HandOver() {}

}  // namespace draws::ui
