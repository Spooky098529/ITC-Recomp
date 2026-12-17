// The native renderer (--native_renderer): draws the game's render commands
// with Vulkan in its own window. See docs/native-renderer.md.
//
// Milestone 1: the renderer owns a window, device and swapchain and is fed
// every replayed command; each frame it clears and presents.

#pragma once

#include <chrono>
#include <cstdint>

namespace native {

// Main thread, as a pass's command list is handed to the render thread
// (before Renderer::WaitForFrame): whether a logic pass recorded it. Render
// thread, as a frame's replay starts: takes the next list's. Then whether
// the list being replayed came from a logic pass (--native_renderer_mirror_by_tick).
void Renderer_OnListHandedOver(bool logic_pass);
void Renderer_OnReplayStart();
bool Renderer_ReplayingLogicList();
// The tick replay (docs/tick-replay.md): whether --tick_replay=on (with
// interpolation); render thread: whether the last list's frame was kept and
// can be drawn again (its amount, for the in-between frames' own), and an
// in-between frame drawn from it at `amount` (false if it couldn't be).
bool Renderer_TickReplayOn();
bool Renderer_CanDrawInBetween(float& kept_amount);
bool Renderer_DrawInBetween(float amount);
// With --vsync: the screen's refresh period (from the window's display
// mode; zero when unknown or without vsync). Any thread.
std::chrono::nanoseconds Renderer_RefreshPeriod();
// Since the last call: frames replayed with no list handed over, and the
// most lists waiting at a frame's start.
void Renderer_TakeListStats(uint64_t& missing, uint64_t& most);

// Render thread, before a command handler runs (see the table in
// docs/gpu-functions.md): r3 = payload, r4 = arg1, r5 = arg2.
void Renderer_OnCommand(uint32_t id, uint32_t payload, uint32_t arg1,
                        uint32_t arg2);

// Render thread, at the frame's end (sub_8258D998, outside the command
// list): the game resolves render target 0 of `device` into the front buffer
// texture `front_buffer`.
void Renderer_FrontBufferResolve(uint32_t device, uint32_t front_buffer);

// Render thread, in command 28 (Movie::RenderFrame, src/hooks/movies.cpp): a
// movie's frame drawn over render target 0 of `device` (docs/native-movies.md):
// the Y plane (width x height) and the half-size U and V, rows with no padding.
void Renderer_DrawMovie(uint32_t device, uint32_t width, uint32_t height,
                        const uint8_t* y, const uint8_t* u, const uint8_t* v);

// Render thread, after each frame's replay and present.
void Renderer_EndFrame();

}  // namespace native
