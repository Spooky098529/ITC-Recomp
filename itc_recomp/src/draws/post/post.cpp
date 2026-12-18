// See post.h.

#include "draws/post/post.h"

#include "base/flags.h"

ITC_FLAG_BOOL(scene_post_draws, false, "ITC",
              "docs/shader-rework.md, step 4: the post effects and full-screen passes drawn "
              "by our own programs and blocks instead of the 360 command list's replay");

namespace draws::post {

bool Enabled() { return ITC_FLAG(scene_post_draws); }

void HandOver() {}

}  // namespace draws::post
