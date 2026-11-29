// The render command handlers' adapters (src/hooks/replay_commands.cpp): the
// guest calls their plain C++ (src/graphics/replay_commands.h) makes, shared
// with command 7's in src/interpolation/blend_state.cpp.

#pragma once

#include "guest.h"
#include "hooks/native_entry.h"

#include "graphics/replay_commands.h"

#include <optional>

namespace hooks {

// Guest calls through `ctx`: r1, lr and the registers given set (f1 when
// given), r1 put back and the flush mode turned off again after each.
graphics::replay_commands::GuestCall ReplayCall(lifted::Regs& ctx);

// The command handlers that make no guest calls (render states, sampler
// states, blend controls, textures, pixel shaders, vertex declarations,
// stream sources, indices, indexed draws), run as their entries run them
// (the stats and renderer hooks, the current command, the scalar float
// mode, the plain C++) without the dispatch table and the registers' round
// trip: the r3 the entry would leave, f1 left as it was (none of them calls
// anything that sets it). nullopt for any other address, or with
// --native_replay_commands off (the originals).
std::optional<uint64_t> DirectReplayCommand(uint32_t function, uint32_t sp, uint32_t payload,
                                            uint32_t arg1, uint32_t arg2);

}  // namespace hooks
