// The Vulkan functions FSR's Vulkan part calls through glue.cpp: those of the backend that uses it
// (each has a table of its own), set before its context is made.

#pragma once

#include <vulkan/vulkan.h>

namespace gpu::fsr {

struct DeviceFunctions {
  PFN_vkCreateBuffer create_buffer;
  PFN_vkGetDeviceProcAddr get_device_proc_addr;
  PFN_vkGetPhysicalDeviceFeatures2 get_features2;
  PFN_vkGetPhysicalDeviceMemoryProperties get_memory_properties;
  PFN_vkGetPhysicalDeviceProperties get_properties;
  PFN_vkGetPhysicalDeviceProperties2 get_properties2;
};
void SetDeviceFunctions(const DeviceFunctions& functions);

}  // namespace gpu::fsr
