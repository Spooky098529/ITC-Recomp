// The render command handlers' adapters (src/hooks/replay_commands.cpp): the
// guest calls their plain C++ (src/graphics/replay_commands.h) makes, shared
// with command 7's in src/interpolation/blend_state.cpp.

#pragma once

#include "guest.h"
#include "hooks/native_entry.h"

#include "graphics/replay_commands.h"


namespace hooks {

// Guest calls through `ctx`: r1, lr and the registers given set (f1 when
// given), r1 put back and the flush mode turned off again after each.
graphics::replay_commands::GuestCall ReplayCall(lifted::Regs& ctx);

// The replay's direct path (graphics::render_queue::DirectCommand, set by
// hooks::NativeRenderQueueReplay with the replay's registers as `context`):
// the command handlers that make no guest calls (render states, sampler
// states, blend controls, textures, shader constants, pixel shaders, vertex
// declarations, stream sources, indices, indexed draws), run as their
// entries run them (the stats and renderer hooks, the current command, the
// scalar float mode, the plain C++) without the dispatch table and the
// registers' round trip. Taken when `function` is the handler the table
// 0x8265EDE0 holds for `id` in the original; false otherwise, or with
// --native_replay_commands off (the originals, through the call). Leaves
// r3 (also in `*result`), r4, r5, lr and ctr in the replay's registers as
// the call would, f1 as it was (none of them calls anything that sets it).
// `scalar`: the scalar float mode known to be set (RunCommands: after a
// command), so the entry's step that sets it is left out (MXCSR not read).
bool DirectReplayCommand(void* context, uint32_t id, uint32_t function, uint32_t sp,
                         uint32_t return_address, uint64_t r3, uint64_t r4, uint64_t r5,
                         bool scalar, uint64_t* result);

}  // namespace hooks
