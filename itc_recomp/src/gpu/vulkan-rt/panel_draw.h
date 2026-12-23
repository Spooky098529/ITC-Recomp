// The panel's side for the backend (panel.h), all on the render thread.

#pragma once

#include "gpu/vulkan-rt/functions.h"

#include <SDL3/SDL.h>

namespace gpu::vulkan_rt {

struct PanelDevice {
  PFN_vkGetInstanceProcAddr get_instance_proc_addr;
  VkInstance instance;
  VkPhysicalDevice physical_device;
  VkDevice device;
  uint32_t queue_family;
  VkQueue queue;
  uint32_t frames;  // in flight
  SDL_Window* window;
  bool rays = true;  // else the vulkan-enhanced backend's: the upscaling and the ambient occlusion
  bool vr = false;   // the vulkan-vr backend's, without `rays`: the lighting alone
};
// Once, at the renderer's start.
void Panel_Start(const PanelDevice& device);
// Once a frame, open or not: the numbers it shows. `ms`: a frame's GPU time.
void Panel_CountFrame();
void Panel_CountGpu(double ms);
// Whether there's something to draw: the panel, or that `compiling` shaders are left to compile (once
// that has taken a moment).
bool Panel_Wanted(uint32_t compiling);
// Its draws, in a pass open on the window's image.
void Panel_Draw(VkCommandBuffer commands, VkFormat format, VkExtent2D size);

}  // namespace gpu::vulkan_rt
