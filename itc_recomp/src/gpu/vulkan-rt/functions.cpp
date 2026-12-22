#include "gpu/vulkan-rt/functions.h"

#include "base/log.h"

namespace gpu::vulkan_rt::vk {

#define ITC_VKRT_DEFINE(name) PFN_##name name = nullptr;
ITC_VKRT_GLOBAL_FUNCTIONS(ITC_VKRT_DEFINE)
ITC_VKRT_INSTANCE_FUNCTIONS(ITC_VKRT_DEFINE)
ITC_VKRT_DEVICE_FUNCTIONS(ITC_VKRT_DEFINE)
#undef ITC_VKRT_DEFINE

namespace {
PFN_vkGetInstanceProcAddr g_get_instance_proc_addr = nullptr;
}  // namespace

#define ITC_VKRT_LOAD(name, getter, handle)                                   \
  name = reinterpret_cast<PFN_##name>(getter(handle, #name));                  \
  if (!name) {                                                                 \
    ITC_LOG_ERROR("native renderer: Vulkan function {} is missing", #name);    \
    ok = false;                                                                \
  }

bool LoadGlobal(PFN_vkGetInstanceProcAddr get_instance_proc_addr) {
  g_get_instance_proc_addr = get_instance_proc_addr;
  bool ok = true;
#define X(name) ITC_VKRT_LOAD(name, g_get_instance_proc_addr, VK_NULL_HANDLE)
  ITC_VKRT_GLOBAL_FUNCTIONS(X)
#undef X
  return ok;
}

bool LoadInstance(VkInstance instance) {
  bool ok = true;
#define X(name) ITC_VKRT_LOAD(name, g_get_instance_proc_addr, instance)
  ITC_VKRT_INSTANCE_FUNCTIONS(X)
#undef X
  return ok;
}

bool LoadDevice(VkDevice device) {
  bool ok = true;
#define X(name) ITC_VKRT_LOAD(name, vkGetDeviceProcAddr, device)
  ITC_VKRT_DEVICE_FUNCTIONS(X)
#undef X
  return ok;
}

}  // namespace gpu::vulkan_rt::vk
