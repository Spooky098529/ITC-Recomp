// Variable rate shading (--rt_vrs, docs/ray-tracing.md, step 22): how coarsely the ray tracing
// shaders run in each tile of the next frame's 3D view (glsl/rt/rates.comp), and its image, which
// that view's passes have as their shading rate attachment (BeginPass).

#include <algorithm>
#include <cstring>
#include <iterator>
#include <vector>

#include "base/log.h"
#include "gpu/vulkan-rt/backend.h"
#include "native/generated_rt_rates_comp.h"

namespace gpu::vulkan_rt {

struct Backend::Rates {
  VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
  VkPipelineLayout layout = VK_NULL_HANDLE;
  VkPipeline pipeline = VK_NULL_HANDLE;
  VkSampler sampler = VK_NULL_HANDLE;
  VkDescriptorPool pool = VK_NULL_HANDLE;
  std::vector<VkDescriptorSet> sets;  // one a frame in flight
  VkImage image = VK_NULL_HANDLE;     // a tile a texel
  VkDeviceMemory memory = VK_NULL_HANDLE;
  VkImageView view = VK_NULL_HANDLE;
  bool drawn = false;     // the image has been written
  Image* shown = nullptr;  // --rt_vrs_debug
  Extent2D size{};         // the view's
  uint64_t frame = 0;      // the one they were made in: the next one's to use
  bool failed = false;
};

namespace {
constexpr uint32_t kBindings = 4;

uint32_t FindMemoryType(const VkPhysicalDeviceMemoryProperties& properties, uint32_t type_bits,
                        VkMemoryPropertyFlags flags) {
  for (uint32_t i = 0; i < properties.memoryTypeCount; i++) {
    if ((type_bits & (1u << i)) && (properties.memoryTypes[i].propertyFlags & flags) == flags) {
      return i;
    }
  }
  return UINT32_MAX;
}

struct Push {
  int32_t size[2];
  int32_t tile;
  uint32_t flags;
  float scale, cutoff, motion_factor;
};
}  // namespace

bool Backend::MakeRates() {
  Rates& r = *rates_;
  VkDescriptorSetLayoutBinding bindings[kBindings];
  for (uint32_t i = 0; i < kBindings; i++) {
    bindings[i] = {i, i < 2 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
                   1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  }
  VkDescriptorSetLayoutCreateInfo set_info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  set_info.bindingCount = kBindings;
  set_info.pBindings = bindings;
  VkSamplerCreateInfo sampler_info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};  // (texels are fetched)
  const uint32_t frames = uint32_t(std::size(frames_));
  const VkDescriptorPoolSize sizes[2] = {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2 * frames},
                                         {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 2 * frames}};
  VkDescriptorPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pool_info.maxSets = frames;
  pool_info.poolSizeCount = 2;
  pool_info.pPoolSizes = sizes;
  if (vk::vkCreateDescriptorSetLayout(device_, &set_info, nullptr, &r.set_layout) != VK_SUCCESS ||
      vk::vkCreateSampler(device_, &sampler_info, nullptr, &r.sampler) != VK_SUCCESS ||
      vk::vkCreateDescriptorPool(device_, &pool_info, nullptr, &r.pool) != VK_SUCCESS) {
    return false;
  }
  const std::vector<VkDescriptorSetLayout> set_layouts(frames, r.set_layout);
  r.sets.resize(frames);
  VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  alloc.descriptorPool = r.pool;
  alloc.descriptorSetCount = frames;
  alloc.pSetLayouts = set_layouts.data();
  const VkPushConstantRange push{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(Push)};
  VkPipelineLayoutCreateInfo layout_info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  layout_info.setLayoutCount = 1;
  layout_info.pSetLayouts = &r.set_layout;
  layout_info.pushConstantRangeCount = 1;
  layout_info.pPushConstantRanges = &push;
  VkShaderModuleCreateInfo module_info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  module_info.codeSize = sizeof(k_rt_rates_comp);
  module_info.pCode = k_rt_rates_comp;
  VkShaderModule module;
  if (vk::vkAllocateDescriptorSets(device_, &alloc, r.sets.data()) != VK_SUCCESS ||
      vk::vkCreatePipelineLayout(device_, &layout_info, nullptr, &r.layout) != VK_SUCCESS ||
      vk::vkCreateShaderModule(device_, &module_info, nullptr, &module) != VK_SUCCESS) {
    return false;
  }
  VkComputePipelineCreateInfo info{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
  info.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
  info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
  info.stage.module = module;
  info.stage.pName = "main";
  info.layout = r.layout;
  const VkResult made =
      vk::vkCreateComputePipelines(device_, pipeline_cache_, 1, &info, nullptr, &r.pipeline);
  vk::vkDestroyShaderModule(device_, module, nullptr);
  return made == VK_SUCCESS;
}

bool Backend::SizeRates(Extent2D size) {
  Rates& r = *rates_;
  // (The view's size changed: rare, so the frames in flight are waited for.)
  vk::vkDeviceWaitIdle(device_);
  if (r.view) vk::vkDestroyImageView(device_, r.view, nullptr);
  if (r.image) vk::vkDestroyImage(device_, r.image, nullptr);
  if (r.memory) vk::vkFreeMemory(device_, r.memory, nullptr);
  if (r.shown) DestroyImage(r.shown);
  r.view = VK_NULL_HANDLE;
  r.image = VK_NULL_HANDLE;
  r.memory = VK_NULL_HANDLE;
  r.shown = nullptr;
  r.drawn = false;
  r.size = {};
  const uint32_t width = (size.width + rate_tile_ - 1) / rate_tile_;
  const uint32_t height = (size.height + rate_tile_ - 1) / rate_tile_;
  VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  info.imageType = VK_IMAGE_TYPE_2D;
  info.format = VK_FORMAT_R8_UINT;
  info.extent = {width, height, 1};
  info.mipLevels = info.arrayLayers = 1;
  info.samples = VK_SAMPLE_COUNT_1_BIT;
  info.tiling = VK_IMAGE_TILING_OPTIMAL;
  info.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT_KHR;
  VkImageFormatProperties can{};
  if (vk::vkGetPhysicalDeviceImageFormatProperties(physical_device_, info.format, info.imageType,
                                                   info.tiling, info.usage, 0, &can) != VK_SUCCESS ||
      vk::vkCreateImage(device_, &info, nullptr, &r.image) != VK_SUCCESS) {
    return false;
  }
  VkMemoryRequirements requirements;
  vk::vkGetImageMemoryRequirements(device_, r.image, &requirements);
  VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  alloc.allocationSize = requirements.size;
  alloc.memoryTypeIndex = FindMemoryType(memory_properties_, requirements.memoryTypeBits,
                                         VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  view.image = r.image;
  view.viewType = VK_IMAGE_VIEW_TYPE_2D;
  view.format = info.format;
  view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  if (alloc.memoryTypeIndex == UINT32_MAX ||
      vk::vkAllocateMemory(device_, &alloc, nullptr, &r.memory) != VK_SUCCESS ||
      vk::vkBindImageMemory(device_, r.image, r.memory, 0) != VK_SUCCESS ||
      vk::vkCreateImageView(device_, &view, nullptr, &r.view) != VK_SUCCESS) {
    return false;
  }
  ImageDesc desc;
  desc.format = Format::kR16G16B16A16Float;
  desc.width = width;
  desc.height = height;
  desc.usage = kImageStorage | kImageCopySource;
  r.shown = CreateImage(desc, nullptr);
  if (!r.shown) {
    return false;
  }
  r.size = size;
  ITC_LOG_INFO("native renderer: variable rate shading: {}x{} tiles of {} pixels", width, height,
               rate_tile_);
  return true;
}

Image* Backend::MakeShadingRates(const RatesRun& run, Extent2D* shown) {
  if (!rate_tile_) {
    return nullptr;
  }
  if (!rates_) {
    rates_ = new Rates;  // for the backend's life, as its other objects
    rates_->failed = !MakeRates();
  }
  Rates& r = *rates_;
  if (!r.failed && (r.size.width != run.size.width || r.size.height != run.size.height)) {
    r.failed = !SizeRates(run.size);
  }
  if (r.failed) {
    ITC_LOG_ERROR("native renderer: variable rate shading couldn't be set up: none from now on");
    rate_tile_ = 0;
    return nullptr;
  }
  Image* const motion = run.motion ? run.motion : run.color;
  Use(run.color, Usage::kSampled);
  Use(motion, Usage::kSampled);
  Use(r.shown, Usage::kStorage);
  const VkCommandBuffer commands = this->commands();
  auto barrier = [&](VkImageLayout from, VkImageLayout to) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = r.image;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vk::vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                             VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
  };
  barrier(VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);  // (all written again)
  const VkDescriptorSet set = r.sets[frame_index_];  // (its last frame is done; once a frame)
  const VkDescriptorImageInfo infos[kBindings] = {
      {r.sampler, Object(run.color).view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
      {r.sampler, Object(motion).view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
      {VK_NULL_HANDLE, r.view, VK_IMAGE_LAYOUT_GENERAL},
      {VK_NULL_HANDLE, Object(r.shown).view, VK_IMAGE_LAYOUT_GENERAL}};
  VkWriteDescriptorSet writes[kBindings];
  for (uint32_t i = 0; i < kBindings; i++) {
    writes[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    writes[i].dstSet = set;
    writes[i].dstBinding = i;
    writes[i].descriptorCount = 1;
    writes[i].descriptorType =
        i < 2 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    writes[i].pImageInfo = &infos[i];
  }
  vk::vkUpdateDescriptorSets(device_, kBindings, writes, 0, nullptr);
  const Push push{{int32_t(run.size.width), int32_t(run.size.height)},
                  int32_t(rate_tile_),
                  (run.motion ? 1u : 0u) | (run.reset ? 2u : 0u) | (run.show ? 4u : 0u),
                  run.scale,
                  run.cutoff,
                  run.motion_factor};
  vk::vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_COMPUTE, r.pipeline);
  vk::vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_COMPUTE, r.layout, 0, 1, &set, 0,
                              nullptr);
  vk::vkCmdPushConstants(commands, r.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(push), &push);
  const uint32_t group = 8 * rate_tile_;
  vk::vkCmdDispatch(commands, (run.size.width + group - 1) / group,
                    (run.size.height + group - 1) / group, 1);
  barrier(VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL_KHR);
  ForgetOwnPass();
  r.drawn = true;
  r.frame = frames_begun_;
  *shown = {Object(r.shown).desc.width, Object(r.shown).desc.height};
  return run.show && !run.reset ? r.shown : nullptr;
}

VkImageView Backend::ShadingRates(Extent2D size) const {
  const Rates* r = rates_;
  return rate_tile_ && r && r->drawn && r->frame + 1 == frames_begun_ && r->size.width == size.width &&
                 r->size.height == size.height
             ? r->view
             : VK_NULL_HANDLE;
}

}  // namespace gpu::vulkan_rt
