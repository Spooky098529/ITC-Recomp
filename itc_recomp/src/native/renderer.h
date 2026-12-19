// The native renderer: draws our own draws (draws/draws.h) with Vulkan or
// Direct3D 11 in its own window. See docs/archived_docs/native-renderer.md and
// docs/archived_docs/shader-rework.md.

#pragma once

#include <cstdint>

namespace native {

// Main thread, as a pass's command list is handed to the render thread
// (before Renderer::WaitForFrame): whether a logic pass recorded it. Render
// thread, as a frame's replay starts: takes the next list's. Then whether
// the list being replayed came from a logic pass (--native_renderer_mirror_by_tick).
void Renderer_OnListHandedOver(bool logic_pass);
void Renderer_OnReplayStart();
bool Renderer_ReplayingLogicList();
// Since the last call: frames replayed with no list handed over, and the
// most lists waiting at a frame's start.
void Renderer_TakeListStats(uint64_t& missing, uint64_t& most);

// Render thread, at the frame's end (sub_8258D998, outside the command
// list): the game resolves render target 0 of `device` into the front buffer
// texture `front_buffer`.
void Renderer_FrontBufferResolve(uint32_t device, uint32_t front_buffer);

// Render thread, in Movie::RenderFrame (src/hooks/movies.cpp): a
// movie's frame drawn over render target 0 of `device` (docs/archived_docs/native-movies.md):
// the Y plane (width x height) and the half-size U and V, rows with no padding.
void Renderer_DrawMovie(uint32_t device, uint32_t width, uint32_t height,
                        const uint8_t* y, const uint8_t* u, const uint8_t* v);

// Render thread, after each frame's replay and present.
void Renderer_EndFrame();

}  // namespace native
