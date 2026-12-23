// The per-object motion blur (docs/vulkan-enhanced.md): the frame blurred along how each thing
// in it moved (motion.cpp), by glsl/enhanced/motion_blur*, in place of the game's own blur.

#include <algorithm>
#include <cmath>
#include <iterator>
#include <span>
#include <vector>

#include "base/log.h"
#include "gpu/vulkan-enhanced/backend.h"
#include "gpu/vulkan-enhanced/types.h"
#include "native/generated_enhanced_motion_blur.h"

namespace gpu::vulkan_enhanced {

namespace {
enum Pass : uint32_t { kTiles, kNeighbors, kBlur, kPasses };
constexpr uint32_t kSampled = 4, kBindings = 5;
struct Push {  // motion_blur.glsl's
  int32_t size[2], view[2];
  float shift[2];
  float open, most;
  int32_t tile;
  uint32_t show;
};
}  // namespace

struct Backend::MotionBlur {
  VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
  VkPipelineLayout layout = VK_NULL_HANDLE;
  VkSampler sampler = VK_NULL_HANDLE;
  VkDescriptorPool pool = VK_NULL_HANDLE;
  std::vector<VkDescriptorSet> sets;  // kPasses for each frame in flight
  VkPipeline pipelines[kPasses] = {};
  Image* motion = nullptr;
  Image* distances = nullptr;
  Image* tiles = nullptr;
  Image* neighbors = nullptr;
  Image* result = nullptr;
  Extent2D view{}, size{};
  int tile = 0;
  float shift[2] = {};  // this frame's, in the view's pixels
  bool failed = false;  // off from now on
};

bool Backend::MakeMotionBlur() {
  MotionBlur& m = *motion_blur_;
  VkDescriptorSetLayoutBinding bindings[kBindings];
  for (uint32_t i = 0; i < kBindings; i++) {
    bindings[i] = {i, i < kSampled ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER
                                   : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
                   1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  }
  VkDescriptorSetLayoutCreateInfo set_info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  set_info.bindingCount = kBindings;
  set_info.pBindings = bindings;
  VkSamplerCreateInfo sampler_info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};  // (texels are fetched)
  const uint32_t sets = kPasses * uint32_t(std::size(frames_));
  const VkDescriptorPoolSize sizes[2] = {
      {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kSampled * sets},
      {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, sets}};
  VkDescriptorPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pool_info.maxSets = sets;
  pool_info.poolSizeCount = 2;
  pool_info.pPoolSizes = sizes;
  if (vk::vkCreateDescriptorSetLayout(device_, &set_info, nullptr, &m.set_layout) != VK_SUCCESS ||
      vk::vkCreateSampler(device_, &sampler_info, nullptr, &m.sampler) != VK_SUCCESS ||
      vk::vkCreateDescriptorPool(device_, &pool_info, nullptr, &m.pool) != VK_SUCCESS) {
    return false;
  }
  const std::vector<VkDescriptorSetLayout> set_layouts(sets, m.set_layout);
  m.sets.resize(sets);
  VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  alloc.descriptorPool = m.pool;
  alloc.descriptorSetCount = sets;
  alloc.pSetLayouts = set_layouts.data();
  const VkPushConstantRange push{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(Push)};
  VkPipelineLayoutCreateInfo layout_info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  layout_info.setLayoutCount = 1;
  layout_info.pSetLayouts = &m.set_layout;
  layout_info.pushConstantRangeCount = 1;
  layout_info.pPushConstantRanges = &push;
  if (vk::vkAllocateDescriptorSets(device_, &alloc, m.sets.data()) != VK_SUCCESS ||
      vk::vkCreatePipelineLayout(device_, &layout_info, nullptr, &m.layout) != VK_SUCCESS) {
    return false;
  }
  const std::span<const uint32_t> code[kPasses] = {k_enhanced_motion_blur_tiles_comp,
                                                   k_enhanced_motion_blur_neighbors_comp,
                                                   k_enhanced_motion_blur_comp};
  for (uint32_t i = 0; i < kPasses; i++) {
    VkShaderModule shader = VK_NULL_HANDLE;
    VkShaderModuleCreateInfo module_info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    module_info.codeSize = code[i].size_bytes();
    module_info.pCode = code[i].data();
    if (vk::vkCreateShaderModule(device_, &module_info, nullptr, &shader) != VK_SUCCESS) {
      return false;
    }
    VkComputePipelineCreateInfo info{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    info.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    info.stage.module = shader;
    info.stage.pName = "main";
    info.layout = m.layout;
    const VkResult result =
        vk::vkCreateComputePipelines(device_, pipeline_cache_, 1, &info, nullptr, &m.pipelines[i]);
    vk::vkDestroyShaderModule(device_, shader, nullptr);
    if (result != VK_SUCCESS) {
      return false;
    }
  }
  return true;
}

bool Backend::PrepareMotionBlur(const UpscaleRun& run) {
  if (!motion_blur_) {
    motion_blur_ = new MotionBlur;  // for the backend's life, as its other objects
    // (can_upscale_: the features its images need are the upscaler's.)
    motion_blur_->failed = !can_upscale_ || !MakeMotionPasses() || !MakeMotionBlur();
    if (motion_blur_->failed) {
      ITC_LOG_ERROR("native renderer: the per-object motion blur couldn't be made: it's off");
    }
  }
  MotionBlur& m = *motion_blur_;
  if (m.failed || !run.camera) {
    return false;
  }
  const Extent2D view = run.color_size, size = run.output;
  if (m.view.width != view.width || m.view.height != view.height || m.size.width != size.width ||
      m.size.height != size.height) {
    // (Rare, so the frames in flight are waited for.)
    vk::vkDeviceWaitIdle(device_);
    auto make = [&](Image*& image, Format format, uint32_t width, uint32_t height, uint32_t more) {
      if (image) {
        DestroyImage(image);
      }
      ImageDesc desc;
      desc.format = format;
      desc.width = width;
      desc.height = height;
      desc.usage = kImageStorage | kImageSampled | more;
      image = CreateImage(desc, nullptr);
      return image != nullptr;
    };
    // As long to each side as a 27th of the picture's height at most: 40 pixels of 1080.
    m.tile = std::max(int(std::ceil(float(view.height) / 27.0f)), 1);
    const uint32_t across = (view.width + m.tile - 1) / m.tile;
    const uint32_t down = (view.height + m.tile - 1) / m.tile;
    if (!make(m.motion, Format::kR16G16Float, view.width, view.height, kImageColorTarget) ||
        !make(m.distances, Format::kR32Float, view.width, view.height, 0) ||
        !make(m.tiles, Format::kR16G16Float, across, down, 0) ||
        !make(m.neighbors, Format::kR16G16Float, across, down, 0) ||
        !make(m.result, Format::kR16G16B16A16Float, size.width, size.height, 0)) {
      m.failed = true;
      ITC_LOG_ERROR("native renderer: the motion blur's images couldn't be made: it's off");
      return false;
    }
    m.view = view;
    m.size = size;
    ITC_LOG_INFO("native renderer: per-object motion blur: the 3D view's {}x{}, the frame's {}x{}",
                 view.width, view.height, size.width, size.height);
  }
  m.shift[0] = run.jitter[0];
  m.shift[1] = run.jitter[1];
  DrawMotion(run, m.motion, m.distances, true);
  ForgetOwnPass();
  return true;
}

bool Backend::DrawMotionBlur(const MotionBlurRun& run) {
  if (!motion_blur_ || motion_blur_->failed || run.size.width != motion_blur_->size.width ||
      run.size.height != motion_blur_->size.height) {
    return false;
  }
  MotionBlur& m = *motion_blur_;
  Push push{{int32_t(m.size.width), int32_t(m.size.height)},
            {int32_t(m.view.width), int32_t(m.view.height)},
            {m.shift[0], m.shift[1]},
            run.open,
            float(m.size.height) / 27.0f,
            m.tile,
            run.show ? 1u : 0u};
  const VkCommandBuffer commands = this->commands();
  auto pass = [&](Pass which, std::span<Image* const> from, Image* to, Extent2D groups) {
    for (Image* image : from) {
      Use(image, Usage::kSampled);
    }
    Use(to, Usage::kStorage);
    const VkDescriptorSet set = m.sets[frame_index_ * kPasses + which];  // (its last frame is done)
    VkDescriptorImageInfo infos[kBindings];
    VkWriteDescriptorSet writes[kBindings];
    for (uint32_t i = 0; i < kBindings; i++) {
      const ImageObject& o = Object(i == kSampled ? to : from[std::min<size_t>(i, from.size() - 1)]);
      infos[i] = {i == kSampled ? VK_NULL_HANDLE : m.sampler, o.view,
                  i == kSampled ? VK_IMAGE_LAYOUT_GENERAL : o.layout};
      writes[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
      writes[i].dstSet = set;
      writes[i].dstBinding = i;
      writes[i].descriptorCount = 1;
      writes[i].descriptorType = i == kSampled ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE
                                               : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
      writes[i].pImageInfo = &infos[i];
    }
    vk::vkUpdateDescriptorSets(device_, kBindings, writes, 0, nullptr);
    vk::vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_COMPUTE, m.pipelines[which]);
    vk::vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_COMPUTE, m.layout, 0, 1, &set, 0,
                                nullptr);
    vk::vkCmdPushConstants(commands, m.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(push), &push);
    vk::vkCmdDispatch(commands, (groups.width + 7) / 8, (groups.height + 7) / 8, 1);
  };
  const ImageDesc& tiles = Object(m.tiles).desc;
  const Extent2D grid{tiles.width, tiles.height};
  Image* const motion[] = {m.motion};
  Image* const longest[] = {m.tiles};
  Image* const all[] = {run.frame, m.motion, m.distances, m.neighbors};
  pass(kTiles, motion, m.tiles, grid);
  pass(kNeighbors, longest, m.neighbors, grid);
  pass(kBlur, all, m.result, m.size);
  Use(m.result, Usage::kSampled);
  Use(run.frame, Usage::kColorTarget);
  ForgetOwnPass();
  ResolveDraw draw;
  draw.source = m.result;
  draw.dest = run.frame;
  draw.area = {0, 0, m.size.width, m.size.height};
  return DrawResolve(draw);
}

}  // namespace gpu::vulkan_enhanced
