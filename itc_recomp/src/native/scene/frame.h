// The frame's pass lists on the render thread (draws/frame/frame.h,
// docs/shader-rework-step5-frame.md): a pass list's ops applied in order
// where its marker is met, through the same calls the replay's handlers for
// the commands they replace make (render/state.h, graphics/replay_commands.h).

#pragma once

#include <span>

#include "draws/draws.h"

namespace native::scene_frame {

void Apply(std::span<const draws::PassOp> ops);

}  // namespace native::scene_frame
