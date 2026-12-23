// The headset, through OpenXR (docs/vulkan-vr.md): the runtime (SteamVR, Monado...) knows the
// hardware; we ask it where the head and eyes are and hand it the frames. Its loader is opened at
// run time, so the game starts without one. Only vr.cpp and the VR backend use this.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif
#include <vulkan/vulkan.h>

#include "vr/vr.h"

namespace vr::xr {

// Before the Vulkan instance: whether there's a runtime with a headset; then what it asks of Vulkan.
bool Connect();
bool Connected();
std::vector<std::string> InstanceExtensions();
std::vector<std::string> DeviceExtensions();
VkPhysicalDevice PickDevice(VkInstance instance);  // the one the headset is on
// The session and its images. False (logged): no headset after all.
bool Open(VkInstance instance, VkPhysicalDevice physical_device, VkDevice device,
          uint32_t queue_family);

// The size of a picture for both eyes side by side (the game's shape, 16:9).
VkExtent2D PictureSize();

// The render thread, a frame (the queue isn't used meanwhile). BeginFrame waits for the headset's
// time. NextImage: what to copy the frame's picture to before the commands are submitted, left as a
// color attachment; null when the headset takes none now. EndFrame, once they are: shows it, as the
// eyes' views of `view`, or flat if it's not on.
void BeginFrame();
VkImage NextImage();
VkExtent2D ImageSize();
void EndFrame(const View& view);
// The settings' panel, over that frame: as NextImage, for an image of `size` (the same every time).
VkImage NextPanelImage(VkExtent2D size);

// Any thread: the head and the eyes at the time the frame after the one being drawn is shown, the
// head from where "ahead" is. False when it isn't tracked or not in use.
bool Locate(Head& head, Pose& pose, Eye eyes[2]);
void LookAhead();  // "ahead" is where the head is now

}  // namespace vr::xr
