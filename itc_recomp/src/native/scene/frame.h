// The frame's pass lists on the render thread (draws/frame/frame.h,
// docs/archived_docs/shader-rework-step5-frame.md): a pass list's ops applied in order
// where the render queue's order meets the list, through the calls the 360
// commands' handlers they replace made (render/state.h). The shader and
// constant ops set nothing since the replay went (our draws carry their
// own).

#pragma once

#include <span>

#include "draws/draws.h"

namespace native::scene_frame {

void Apply(std::span<const draws::PassOp> ops);

}  // namespace native::scene_frame
