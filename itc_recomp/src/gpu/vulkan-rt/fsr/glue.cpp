// What FSR's Vulkan part asks for that the SDK's own build makes elsewhere:
// its shaders (tools/compile_fsr.py), the parts of the SDK we don't build, and
// the Vulkan functions it calls by name (compat.h renames them to these).

#include "gpu/vulkan-rt/fsr/context_size.h"

#include "gpu/vulkan-rt/fsr/device_functions.h"
#include "native/generated_rt_fsr.h"

#include <FidelityFX/host/ffx_interface.h>
#include <fsr3upscaler/ffx_fsr3upscaler_private.h>

#include <algorithm>
#include <cstring>

namespace {
gpu::fsr::DeviceFunctions g_vk{};
}  // namespace

void gpu::fsr::SetDeviceFunctions(const DeviceFunctions& functions) { g_vk = functions; }

extern "C" {

FfxErrorCode ffxGetPermutationBlobByIndex(FfxEffect effect, FfxPass pass, FfxBindStage,
                                          uint32_t options, FfxShaderBlob* out) {
  // (FSR asks for 16-bit math where the GPU has it: the shader is the 32-bit
  // one either way, the device being made without it.)
  constexpr uint32_t kBuilt = FSR3UPSCALER_SHADER_PERMUTATION_HDR_COLOR_INPUT |
                              FSR3UPSCALER_SHADER_PERMUTATION_LOW_RES_MOTION_VECTORS;
  constexpr uint32_t kNotBuilt = FSR3UPSCALER_SHADER_PERMUTATION_JITTER_MOTION_VECTORS |
                                 FSR3UPSCALER_SHADER_PERMUTATION_DEPTH_INVERTED;
  if (effect != FFX_EFFECT_FSR3UPSCALER || (options & kBuilt) != kBuilt || (options & kNotBuilt)) {
    return FFX_ERROR_INVALID_ENUM;
  }
  const bool table = options & FSR3UPSCALER_SHADER_PERMUTATION_USE_LANCZOS_TYPE;
  // Each binding is one resource, all in set 0.
  static const uint32_t ones[16] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1};
  static const uint32_t zeros[16] = {};
  for (const fsr_shaders::Shader& s : fsr_shaders::kShaders) {
    if (uint32_t(s.pass) != uint32_t(pass) || s.lanczos_table != table) {
      continue;
    }
    const FfxShaderBlob blob = {
        reinterpret_cast<const uint8_t*>(s.code), s.bytes,
        s.cbv.count, s.srv_texture.count, s.uav_texture.count, s.srv_buffer.count,
        s.uav_buffer.count, s.sampler.count, 0,
        s.cbv.names, s.cbv.bindings, ones, zeros,
        s.srv_texture.names, s.srv_texture.bindings, ones, zeros,
        s.uav_texture.names, s.uav_texture.bindings, ones, zeros,
        s.srv_buffer.names, s.srv_buffer.bindings, ones, zeros,
        s.uav_buffer.names, s.uav_buffer.bindings, ones, zeros,
        s.sampler.names, s.sampler.bindings, ones, zeros,
        nullptr, nullptr, nullptr, nullptr};
    std::memcpy(static_cast<void*>(out), &blob, sizeof(blob));
    return FFX_OK;
  }
  return FFX_ERROR_INVALID_ENUM;
}

FfxErrorCode ffxIsWave64(FfxEffect, uint32_t, bool& wave64) {
  wave64 = false;
  return FFX_OK;
}

// Frame generation's and the crash markers': neither is used.
FfxErrorCode ffxSetFrameGenerationConfigToSwapchainVK(FfxFrameGenerationConfig const*) {
  return FFX_ERROR_INVALID_ARGUMENT;
}

VKAPI_ATTR VkResult VKAPI_CALL itc_fsr_vkCreateBuffer(VkDevice device,
                                                      const VkBufferCreateInfo* info,
                                                      const VkAllocationCallbacks* allocator,
                                                      VkBuffer* buffer) {
  return g_vk.create_buffer(device, info, allocator, buffer);
}
VKAPI_ATTR VkResult VKAPI_CALL itc_fsr_vkEnumerateDeviceExtensionProperties(
    VkPhysicalDevice device, const char* layer, uint32_t* count, VkExtensionProperties* out) {
  // FSR takes every extension the GPU has as one the device was made with, and
  // calls its functions. Only this one is told: part of Vulkan 1.3, it says how
  // many pixels the GPU works on at once.
  (void)device, (void)layer;
  if (out && *count) {
    out[0] = {VK_EXT_SUBGROUP_SIZE_CONTROL_EXTENSION_NAME,
              VK_EXT_SUBGROUP_SIZE_CONTROL_SPEC_VERSION};
  }
  *count = out ? std::min(*count, 1u) : 1u;
  return VK_SUCCESS;
}
VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL itc_fsr_vkGetDeviceProcAddr(VkDevice device,
                                                                     const char* name) {
  return g_vk.get_device_proc_addr(device, name);
}
VKAPI_ATTR void VKAPI_CALL itc_fsr_vkGetPhysicalDeviceFeatures(VkPhysicalDevice device,
                                                               VkPhysicalDeviceFeatures* out) {
  VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
  g_vk.get_features2(device, &features);
  *out = features.features;
}
VKAPI_ATTR void VKAPI_CALL itc_fsr_vkGetPhysicalDeviceFeatures2(VkPhysicalDevice device,
                                                                VkPhysicalDeviceFeatures2* out) {
  g_vk.get_features2(device, out);
}
VKAPI_ATTR void VKAPI_CALL itc_fsr_vkGetPhysicalDeviceMemoryProperties(
    VkPhysicalDevice device, VkPhysicalDeviceMemoryProperties* out) {
  g_vk.get_memory_properties(device, out);
}
VKAPI_ATTR void VKAPI_CALL itc_fsr_vkGetPhysicalDeviceProperties(VkPhysicalDevice device,
                                                                 VkPhysicalDeviceProperties* out) {
  g_vk.get_properties(device, out);
}
VKAPI_ATTR void VKAPI_CALL itc_fsr_vkGetPhysicalDeviceProperties2(
    VkPhysicalDevice device, VkPhysicalDeviceProperties2* out) {
  g_vk.get_properties2(device, out);
}

}  // extern "C"
