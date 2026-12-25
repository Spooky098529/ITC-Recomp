// The 3D view drawn smaller and made the frame's size by an upscaler
// (docs/ray-tracing.md, step 17): how each pixel moved (glsl/rt/motion.comp), then AMD's FSR 3.1
// (thirdparty/FidelityFX-SDK). Another upscaler takes the same inputs in FSR's place.

#include <cstring>
#include <iterator>
#include <string>
#include <vector>

#include "gpu/vulkan-rt/fsr/context_size.h"
#include "gpu/vulkan-rt/fsr/device_functions.h"

#include "base/log.h"
#include "gpu/vulkan-rt/backend.h"
#include "gpu/vulkan-rt/types.h"
#include "native/generated_rt_motion_comp.h"

#include <FidelityFX/host/backends/vk/ffx_vk.h>
#include <FidelityFX/host/ffx_fsr3upscaler.h>

namespace gpu::vulkan_rt {

struct Backend::Upscaler {
  VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
  VkPipelineLayout layout = VK_NULL_HANDLE;
  VkPipeline pipeline = VK_NULL_HANDLE;
  VkSampler sampler = VK_NULL_HANDLE;
  VkDescriptorPool pool = VK_NULL_HANDLE;
  std::vector<VkDescriptorSet> sets;  // one a frame in flight
  Image* motion = nullptr;
  Image* depth = nullptr;   // the view's in a color format, as FSR reads it
  Image* result = nullptr;
  Image* shared[3] = {};    // FSR's dilated depth and motion, and the last depth moved
  Extent2D render{}, output{};
  FfxFsr3UpscalerContext context{};
  std::vector<uint8_t> scratch;
  bool made = false;    // the context
  bool failed = false;  // off from now on
};

namespace {

void Message(FfxMsgType type, const wchar_t* message) {
  std::string text;
  for (; message && *message; message++) {
    text += *message < 0x80 ? char(*message) : '?';
  }
  if (type == FFX_MESSAGE_TYPE_ERROR) {
    ITC_LOG_ERROR("native renderer: FSR: {}", text);
  } else {
    ITC_LOG_WARN("native renderer: FSR: {}", text);
  }
}

}  // namespace

bool Backend::MakeMotionPass() {
  Upscaler& u = *upscaler_;
  VkDescriptorSetLayoutBinding bindings[3];
  for (uint32_t i = 0; i < 3; i++) {
    bindings[i] = {i, i ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                   1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  }
  VkDescriptorSetLayoutCreateInfo set_info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  set_info.bindingCount = 3;
  set_info.pBindings = bindings;
  VkSamplerCreateInfo sampler_info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};  // (texels are fetched)
  if (vk::vkCreateDescriptorSetLayout(device_, &set_info, nullptr, &u.set_layout) != VK_SUCCESS ||
      vk::vkCreateSampler(device_, &sampler_info, nullptr, &u.sampler) != VK_SUCCESS) {
    return false;
  }
  const uint32_t frames = uint32_t(std::size(frames_));
  const VkDescriptorPoolSize sizes[2] = {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, frames},
                                         {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 2 * frames}};
  VkDescriptorPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pool_info.maxSets = frames;
  pool_info.poolSizeCount = 2;
  pool_info.pPoolSizes = sizes;
  if (vk::vkCreateDescriptorPool(device_, &pool_info, nullptr, &u.pool) != VK_SUCCESS) {
    return false;
  }
  const std::vector<VkDescriptorSetLayout> set_layouts(frames, u.set_layout);
  u.sets.resize(frames);
  VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  alloc.descriptorPool = u.pool;
  alloc.descriptorSetCount = frames;
  alloc.pSetLayouts = set_layouts.data();
  if (vk::vkAllocateDescriptorSets(device_, &alloc, u.sets.data()) != VK_SUCCESS) {
    return false;
  }
  const VkDescriptorSetLayout layouts[2] = {TraceSetLayout(), u.set_layout};
  const VkPushConstantRange push{VK_SHADER_STAGE_COMPUTE_BIT, 0, 8};
  VkPipelineLayoutCreateInfo layout_info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  layout_info.setLayoutCount = 2;
  layout_info.pSetLayouts = layouts;
  layout_info.pushConstantRangeCount = 1;
  layout_info.pPushConstantRanges = &push;
  VkShaderModuleCreateInfo module_info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  module_info.codeSize = sizeof(k_rt_motion_comp);
  module_info.pCode = k_rt_motion_comp;
  VkShaderModule module;
  if (vk::vkCreatePipelineLayout(device_, &layout_info, nullptr, &u.layout) != VK_SUCCESS ||
      vk::vkCreateShaderModule(device_, &module_info, nullptr, &module) != VK_SUCCESS) {
    return false;
  }
  VkComputePipelineCreateInfo info{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
  info.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
  info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
  info.stage.module = module;
  info.stage.pName = "main";
  info.layout = u.layout;
  const VkResult made =
      vk::vkCreateComputePipelines(device_, pipeline_cache_, 1, &info, nullptr, &u.pipeline);
  vk::vkDestroyShaderModule(device_, module, nullptr);
  return made == VK_SUCCESS;
}

bool Backend::SizeUpscaler(Extent2D render, Extent2D output) {
  Upscaler& u = *upscaler_;
  // (The view's or the window's size changed: rare, so the frames in flight are waited for.)
  vk::vkDeviceWaitIdle(device_);
  if (u.made) {
    ffxFsr3UpscalerContextDestroy(&u.context);
    u.made = false;
  }
  auto make = [&](Image*& image, Format format, Extent2D size) {
    if (image) {
      DestroyImage(image);
    }
    ImageDesc desc;
    desc.format = format;
    desc.width = size.width;
    desc.height = size.height;
    desc.usage = kImageStorage | kImageSampled | kImageCopySource | kImageCopyDest;
    image = CreateImage(desc, nullptr);
    return image != nullptr;
  };
  if (!make(u.motion, Format::kR16G16Float, render) || !make(u.depth, Format::kR32Float, render) ||
      !make(u.result, Format::kR16G16B16A16Float, output)) {
    return false;
  }
  fsr::SetDeviceFunctions({vk::vkCreateBuffer, vk::vkGetDeviceProcAddr,
                           vk::vkGetPhysicalDeviceFeatures2,
                           vk::vkGetPhysicalDeviceMemoryProperties,
                           vk::vkGetPhysicalDeviceProperties, vk::vkGetPhysicalDeviceProperties2});
  VkDeviceContext device{device_, physical_device_, vk::vkGetDeviceProcAddr};
  FfxFsr3UpscalerContextDescription desc{};
  // (Near is 0 in the depth motion.comp writes for it; the light's own brightness judged by FSR.)
  desc.flags = FFX_FSR3UPSCALER_ENABLE_HIGH_DYNAMIC_RANGE | FFX_FSR3UPSCALER_ENABLE_AUTO_EXPOSURE;
  desc.maxRenderSize = {render.width, render.height};
  desc.maxUpscaleSize = {output.width, output.height};
  desc.fpMessage = Message;
  u.scratch.assign(ffxGetScratchMemorySizeVK(physical_device_, 1), 0);
  FfxErrorCode error = ffxGetInterfaceVK(&desc.backendInterface, ffxGetDeviceVK(&device),
                                         u.scratch.data(), u.scratch.size(), 1);
  if (error == FFX_OK) {
    std::memset(&u.context, 0, sizeof(u.context));
    error = ffxFsr3UpscalerContextCreate(&u.context, &desc);
  }
  if (error != FFX_OK) {
    ITC_LOG_ERROR("native renderer: FSR couldn't be made ({:08X})", uint32_t(error));
    return false;
  }
  u.made = true;
  FfxFsr3UpscalerSharedResourceDescriptions shared{};
  ffxFsr3UpscalerGetSharedResourceDescriptions(&u.context, &shared);
  if (!make(u.shared[0], Format::kR32Float, render) ||
      !make(u.shared[1], Format::kR16G16Float, render) ||
      !make(u.shared[2], Format::kR32Uint, render)) {
    return false;
  }
  u.render = render;
  u.output = output;
  const FfxVersionNumber version = ffxFsr3UpscalerGetEffectVersion();
  ITC_LOG_INFO("native renderer: FSR {}.{}.{}: the 3D view {}x{} to {}x{}", version >> 22,
               (version >> 12) & 0x3FF, version & 0xFFF, render.width, render.height, output.width,
               output.height);
  return true;
}

Image* Backend::UpscaleMotion() const {
  return upscaler_ && !upscaler_->failed ? upscaler_->motion : nullptr;
}

Image* Backend::Upscale(const UpscaleRun& run) {
  if (!upscaler_) {
    upscaler_ = new Upscaler;  // for the backend's life, as its other objects
    upscaler_->failed = !can_upscale_ || !MakeMotionPass();
    if (upscaler_->failed) {
      ITC_LOG_ERROR("native renderer: the upscaler couldn't be made: the 3D view is stretched");
    }
  }
  Upscaler& u = *upscaler_;
  if (u.failed || !RaysReady()) {
    return nullptr;
  }
  const Extent2D render{run.color_size.width, run.color_size.height};
  bool reset = run.reset;
  if (u.render.width != render.width || u.render.height != render.height ||
      u.output.width != run.output.width || u.output.height != run.output.height) {
    reset = true;
    if (!SizeUpscaler(render, run.output)) {
      u.failed = true;
      ITC_LOG_ERROR("native renderer: the upscaler's images couldn't be made: the 3D view is "
                    "stretched");
      return nullptr;
    }
  }
  const VkDescriptorSet set = u.sets[frame_index_];  // (its last frame is done; once a frame)
  const VkCommandBuffer commands = this->commands();
  Use(run.depth, Usage::kDepthSampled);
  Use(u.motion, Usage::kStorage);
  Use(u.depth, Usage::kStorage);
  const ImageObject& view_depth = Object(run.depth);
  const VkDescriptorImageInfo infos[3] = {
      {u.sampler, view_depth.depth_view ? view_depth.depth_view : view_depth.view, view_depth.layout},
      {VK_NULL_HANDLE, Object(u.motion).view, VK_IMAGE_LAYOUT_GENERAL},
      {VK_NULL_HANDLE, Object(u.depth).view, VK_IMAGE_LAYOUT_GENERAL}};
  VkWriteDescriptorSet writes[3];
  for (uint32_t i = 0; i < 3; i++) {
    writes[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    writes[i].dstSet = set;
    writes[i].dstBinding = i;
    writes[i].descriptorCount = 1;
    writes[i].descriptorType =
        i ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[i].pImageInfo = &infos[i];
  }
  vk::vkUpdateDescriptorSets(device_, 3, writes, 0, nullptr);
  const VkDescriptorSet sets[2] = {TraceSet(), set};
  vk::vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_COMPUTE, u.pipeline);
  vk::vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_COMPUTE, u.layout, 0, 2, sets, 0,
                              nullptr);
  const uint32_t push[2] = {run.numbers, run.show_motion ? 1u : 0u};
  vk::vkCmdPushConstants(commands, u.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(push), push);
  vk::vkCmdDispatch(commands, (render.width + 7) / 8, (render.height + 7) / 8, 1);

  Use(run.color, Usage::kSampled);
  Use(u.motion, Usage::kSampled);
  Use(u.depth, Usage::kSampled);
  Use(u.result, Usage::kStorage);
  for (Image* image : u.shared) {
    Use(image, Usage::kStorage);
  }
  auto resource = [&](Image* image, const wchar_t* name, bool written) {
    const ImageObject& o = Object(image);
    FfxResourceDescription d{};
    d.type = FFX_RESOURCE_TYPE_TEXTURE2D;
    d.format = ffxGetSurfaceFormatVK(o.format);
    d.width = o.desc.width;
    d.height = o.desc.height;
    d.depth = 1;
    d.mipCount = 1;
    d.flags = FFX_RESOURCE_FLAGS_NONE;
    d.usage = written ? FFX_RESOURCE_USAGE_UAV : FFX_RESOURCE_USAGE_READ_ONLY;
    return ffxGetResourceVK(reinterpret_cast<void*>(o.image), d, name,
                            written ? FFX_RESOURCE_STATE_UNORDERED_ACCESS
                                    : FFX_RESOURCE_STATE_COMPUTE_READ);
  };
  FfxFsr3UpscalerDispatchDescription d{};
  d.commandList = ffxGetCommandListVK(commands);
  d.color = resource(run.color, L"the 3D view", false);
  d.depth = resource(u.depth, L"its depth", false);
  d.motionVectors = resource(u.motion, L"its motion", false);
  d.dilatedDepth = resource(u.shared[0], L"FSR's depth", true);
  d.dilatedMotionVectors = resource(u.shared[1], L"FSR's motion", true);
  d.reconstructedPrevNearestDepth = resource(u.shared[2], L"FSR's last depth", true);
  d.output = resource(u.result, L"the 3D view upscaled", true);
  d.jitterOffset = {run.jitter[0], run.jitter[1]};
  d.motionVectorScale = {1.0f, 1.0f};
  d.renderSize = {render.width, render.height};
  d.upscaleSize = {run.output.width, run.output.height};
  d.frameTimeDelta = run.frame_ms;
  d.enableSharpening = run.sharpness > 0.0f;
  d.sharpness = run.sharpness;
  d.preExposure = 1.0f;
  d.reset = reset;
  d.cameraNear = run.camera_near;
  d.cameraFar = run.camera_far;
  d.cameraFovAngleVertical = run.camera_fov;
  d.viewSpaceToMetersFactor = 1.0f;
  const FfxErrorCode error = ffxFsr3UpscalerContextDispatch(&u.context, &d);
  ForgetOwnPass();
  if (error != FFX_OK) {
    u.failed = true;
    ITC_LOG_ERROR("native renderer: FSR failed ({:08X}): the 3D view is stretched",
                  uint32_t(error));
    return nullptr;
  }
  Use(u.result, Usage::kSampled);
  return run.show_motion ? u.motion : u.result;
}

}  // namespace gpu::vulkan_rt
