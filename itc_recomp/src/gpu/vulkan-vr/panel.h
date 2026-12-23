// The VR renderer's settings (docs/vulkan-vr.md): where you sit, the HUD's panel and the lighting.
// Dear ImGui, drawn into an image of its own that the window shows over the game and the headset as a
// panel in the car, with a pointer the mouse moves. hotkeys.rt_panel (F1) opens and closes it. The
// other renderers' panel (gpu/vulkan-rt/panel.h) isn't used here, nor this one there.

#pragma once

#include "gpu/vulkan-vr/functions.h"

#include <SDL3/SDL.h>

namespace gpu::vulkan_vr {

// Any thread: whether there's a panel to open (the VR renderer runs). The main thread: opens or closes it.
bool Panel_Available();
void Panel_Toggle();

// The render thread's.
struct PanelDevice {
  PFN_vkGetInstanceProcAddr get_instance_proc_addr;
  VkInstance instance;
  VkPhysicalDevice physical_device;
  VkDevice device;
  uint32_t queue_family;
  VkQueue queue;
  uint32_t frames;  // in flight
  SDL_Window* window;
};
constexpr VkExtent2D kPanelImage{640, 860};
constexpr VkFormat kPanelFormat = VK_FORMAT_R8G8B8A8_UNORM;
void Panel_Start(const PanelDevice& device);
// Once a frame, open or not: the numbers it shows.
void Panel_CountFrame();
void Panel_CountGpu(double ms);
bool Panel_Open();
// Its draws, in a pass open on its image; where the window shows that, for the mouse.
void Panel_Draw(VkCommandBuffer commands);
VkRect2D Panel_Place(VkExtent2D window);

}  // namespace gpu::vulkan_vr
