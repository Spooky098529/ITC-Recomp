// The ray tracing settings over the game (docs/ray-tracing.md, step 20): Dear ImGui, drawn last, on the
// window's own image, so it's in no frame dump. The enhanced Vulkan renderer shows it too, with the
// upscaling's settings and its ambient occlusion's. hotkeys.rt_panel (F1) opens and closes it, with those
// renderers only. It's used with the mouse alone: the keyboard and the pad stay the game's.

#pragma once

#include <cstdint>

namespace gpu::vulkan_rt {

// Any thread: whether there's a panel to open (the renderer runs).
bool Panel_Available();
// The main thread: opens or closes it.
void Panel_Toggle();

}  // namespace gpu::vulkan_rt
