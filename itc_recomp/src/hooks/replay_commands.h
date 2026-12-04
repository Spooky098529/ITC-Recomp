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

// The replay's direct path (graphics::render_queue::DirectCommands, set by
// hooks::NativeRenderQueueReplay with the replay's registers as `context`):
// the command handlers that make no guest calls (render states, sampler
// states, blend controls, textures, shader constants, pixel shaders, vertex
// declarations, stream sources, indices, indexed draws) and vertex shaders
// (command 8: D3DDevice_SetVertexShader by SetVertexShaderDirect), run as their
// entries run them (the stats and renderer hooks, the current command, the
// scalar float mode, the plain C++) without the dispatch table and the
// registers' round trip, one command after another from `*command` while
// each is one it takes: its handler in the table is the one 0x8265EDE0 holds
// for its id in the original, and --native_replay_commands is on (else the
// originals, through the call). Stops before id 36 or a command it doesn't
// take, `*command` left there; false when it takes none. Leaves r3, r4, r5,
// lr and ctr in the replay's registers as the last command's call would, f1
// as it was (but as command 8's guest calls leave it). `scalar`: the scalar
// float mode known to be set (RunCommands: after a command), so the first
// command's step that sets it is left out (MXCSR not read).
bool DirectReplayCommands(void* context, uint32_t* command, uint32_t sp,
                          uint32_t return_address, bool scalar);

// D3DDevice_SetVertexShader (sub_822A8958) as command 8's guest call to it
// runs it (src/hooks/device_shaders.cpp): its plain C++ with Release's
// common path made directly, the call's registers (`replay`'s, r1 `frame`,
// r3 `device`, r4 `shader`, r5 `arg2`, f1 `f1`, lr 0x8258FF80) made only
// for a guest call it makes (Release's path to 0, the patches' memcpy).
// Its r3; `f1` the f1 the call leaves, `called` whether it made a guest
// call (which may change the float mode). nullopt with
// --native_device_shaders off (the call then).
std::optional<uint32_t> SetVertexShaderDirect(const lifted::Regs& replay, uint32_t frame,
                                              uint32_t device, uint32_t shader, uint32_t arg2,
                                              double& f1, bool& called);

}  // namespace hooks
