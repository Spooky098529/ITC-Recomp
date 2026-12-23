// Ambient occlusion for the 3D view (docs/vulkan-enhanced.md): how open each place is, from the
// view's depth (glsl/enhanced/occlusion*), multiplied into its color between its solid draws
// and the see-through ones.

#include <cmath>
#include <iterator>
#include <map>
#include <span>
#include <tuple>
#include <vector>

#include "base/log.h"
#include "gpu/vulkan-enhanced/backend.h"
#include "gpu/vulkan-enhanced/types.h"
#include "native/generated_enhanced_occlusion.h"

namespace gpu::vulkan_enhanced {

namespace {
enum Pass : uint32_t { kDepth, kDepthMultisampled, kOpen, kBlur, kBlurMultisampled, kComputePasses };
constexpr uint32_t kSetsAFrame = 4;  // the depth's, the occlusion's, the blur's, the drawing's
constexpr VkShaderStageFlags kStages = VK_SHADER_STAGE_COMPUTE_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
struct Push {  // occlusion.glsl's
  float right[4], up[4], ahead[4], size_shift[4];
  float strength, turn;
  uint32_t turned;
};
static_assert(sizeof(Push) <= 128);  // what every GPU has
}  // namespace

struct Backend::Occlusion {
  VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
  VkPipelineLayout layout = VK_NULL_HANDLE;
  VkSampler sampler = VK_NULL_HANDLE;
  VkDescriptorPool pool = VK_NULL_HANDLE;
  std::vector<VkDescriptorSet> sets;  // kSetsAFrame for each frame in flight
  VkPipeline compute[kComputePasses] = {};
  VkShaderModule pixel = VK_NULL_HANDLE;
  // By the color's format, its samples, whether it's multiplied (else shown alone).
  std::map<std::tuple<VkFormat, uint32_t, bool>, VkPipeline> draws;
  Image* distances = nullptr;
  Image* open = nullptr;
  Image* smooth = nullptr;
  Extent2D size{};
  uint32_t frames = 0;  // drawn, for the turn
  bool failed = false;  // off from now on
};

bool Backend::MakeOcclusion() {
  Occlusion& o = *occlusion_;
  const VkDescriptorSetLayoutBinding bindings[4] = {
      {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, kStages, nullptr},
      {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, kStages, nullptr},
      {2, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
      {3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, kStages, nullptr}};
  VkDescriptorSetLayoutCreateInfo set_info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  set_info.bindingCount = 4;
  set_info.pBindings = bindings;
  VkSamplerCreateInfo sampler_info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};  // (texels are fetched)
  const uint32_t sets = kSetsAFrame * uint32_t(std::size(frames_));
  const VkDescriptorPoolSize sizes[2] = {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 3 * sets},
                                         {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, sets}};
  VkDescriptorPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pool_info.maxSets = sets;
  pool_info.poolSizeCount = 2;
  pool_info.pPoolSizes = sizes;
  if (vk::vkCreateDescriptorSetLayout(device_, &set_info, nullptr, &o.set_layout) != VK_SUCCESS ||
      vk::vkCreateSampler(device_, &sampler_info, nullptr, &o.sampler) != VK_SUCCESS ||
      vk::vkCreateDescriptorPool(device_, &pool_info, nullptr, &o.pool) != VK_SUCCESS) {
    return false;
  }
  const std::vector<VkDescriptorSetLayout> set_layouts(sets, o.set_layout);
  o.sets.resize(sets);
  VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  alloc.descriptorPool = o.pool;
  alloc.descriptorSetCount = sets;
  alloc.pSetLayouts = set_layouts.data();
  const VkPushConstantRange push{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(Push)};
  VkPipelineLayoutCreateInfo layout_info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  layout_info.setLayoutCount = 1;
  layout_info.pSetLayouts = &o.set_layout;
  layout_info.pushConstantRangeCount = 1;
  layout_info.pPushConstantRanges = &push;
  if (vk::vkAllocateDescriptorSets(device_, &alloc, o.sets.data()) != VK_SUCCESS ||
      vk::vkCreatePipelineLayout(device_, &layout_info, nullptr, &o.layout) != VK_SUCCESS) {
    return false;
  }
  auto module = [&](std::span<const uint32_t> code, VkShaderModule& made) {
    VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    info.codeSize = code.size_bytes();
    info.pCode = code.data();
    return vk::vkCreateShaderModule(device_, &info, nullptr, &made) == VK_SUCCESS;
  };
  const std::span<const uint32_t> code[kComputePasses] = {
      k_enhanced_occlusion_depth_comp, k_enhanced_occlusion_depth_ms_comp, k_enhanced_occlusion_comp,
      k_enhanced_occlusion_blur_comp, k_enhanced_occlusion_blur_ms_comp};
  for (uint32_t i = 0; i < kComputePasses; i++) {
    VkShaderModule shader = VK_NULL_HANDLE;
    if (!module(code[i], shader)) {
      return false;
    }
    VkComputePipelineCreateInfo info{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    info.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    info.stage.module = shader;
    info.stage.pName = "main";
    info.layout = o.layout;
    const VkResult result =
        vk::vkCreateComputePipelines(device_, pipeline_cache_, 1, &info, nullptr, &o.compute[i]);
    vk::vkDestroyShaderModule(device_, shader, nullptr);
    if (result != VK_SUCCESS) {
      return false;
    }
  }
  return module(k_enhanced_occlusion_frag, o.pixel);
}

bool Backend::SizeOcclusion(Extent2D size) {
  Occlusion& o = *occlusion_;
  // (The view's size changed: rare, so the frames in flight are waited for.)
  vk::vkDeviceWaitIdle(device_);
  auto make = [&](Image*& image, Format format) {
    if (image) {
      DestroyImage(image);
    }
    ImageDesc desc;
    desc.format = format;
    desc.width = size.width;
    desc.height = size.height;
    desc.usage = kImageStorage | kImageSampled;
    image = CreateImage(desc, nullptr);
    return image != nullptr;
  };
  if (!make(o.distances, Format::kR32Float) || !make(o.open, Format::kR8Unorm) ||
      !make(o.smooth, Format::kR8Unorm)) {
    return false;
  }
  o.size = size;
  ITC_LOG_INFO("native renderer: ambient occlusion at {}x{}", size.width, size.height);
  return true;
}

bool Backend::DrawOcclusion(const OcclusionRun& run) {
  if (!occlusion_) {
    occlusion_ = new Occlusion;  // for the backend's life, as its other objects
    // (can_upscale_: the features its images need are the upscaler's.)
    occlusion_->failed = !can_upscale_ || !MakeOcclusion();
    if (occlusion_->failed) {
      ITC_LOG_ERROR("native renderer: ambient occlusion couldn't be made: it's off");
    }
  }
  Occlusion& o = *occlusion_;
  if (o.failed) {
    return false;
  }
  const Extent2D size = run.size;
  if ((o.size.width != size.width || o.size.height != size.height) && !SizeOcclusion(size)) {
    o.failed = true;
    ITC_LOG_ERROR("native renderer: the ambient occlusion's images couldn't be made: it's off");
    return false;
  }
  const ImageObject& color = Object(run.color);
  const uint32_t samples = color.desc.samples;
  auto [draw, added] = o.draws.try_emplace({color.format, samples, !run.show}, VK_NULL_HANDLE);
  if (added) {
    draw->second = MakeFullscreenPipeline(o.pixel, o.layout, color.format,
                                          VkSampleCountFlagBits(samples), !run.show);
  }
  if (!draw->second) {
    if (added) {
      ITC_LOG_ERROR("native renderer: the ambient occlusion's pipeline couldn't be made");
    }
    return false;
  }
  Push push{};
  for (int i = 0; i < 4; i++) {
    push.right[i] = run.right[i];
    push.up[i] = run.up[i];
    push.ahead[i] = i < 3 ? run.ahead[i] : run.reach;
  }
  push.size_shift[0] = float(size.width);
  push.size_shift[1] = float(size.height);
  push.size_shift[2] = run.jitter[0];
  push.size_shift[3] = run.jitter[1];
  push.strength = run.strength;
  push.turn = run.turning ? std::fmod(float(o.frames++ % 64) * 0.618034f, 1.0f) : 0.0f;
  push.turned = run.turned ? 1 : 0;

  const VkCommandBuffer commands = this->commands();
  VkDescriptorSet* const sets = &o.sets[frame_index_ * kSetsAFrame];  // (its last frame is done)
  auto bind = [&](uint32_t which, Image* first, Image* second, Image* third, Image* to) {
    const ImageObject& a = Object(first);
    const ImageObject& b = Object(second);
    const ImageObject& c = Object(third);
    const VkDescriptorImageInfo infos[4] = {
        {o.sampler, a.depth_view ? a.depth_view : a.view, a.layout},
        {o.sampler, b.depth_view ? b.depth_view : b.view, b.layout},
        {VK_NULL_HANDLE, Object(to).view, VK_IMAGE_LAYOUT_GENERAL},
        {o.sampler, c.depth_view ? c.depth_view : c.view, c.layout}};
    VkWriteDescriptorSet writes[4];
    for (uint32_t i = 0; i < 4; i++) {
      writes[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
      writes[i].dstSet = sets[which];
      writes[i].dstBinding = i;
      writes[i].descriptorCount = 1;
      writes[i].descriptorType =
          i != 2 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
      writes[i].pImageInfo = &infos[i];
    }
    vk::vkUpdateDescriptorSets(device_, 4, writes, 0, nullptr);
  };
  auto dispatch = [&](uint32_t which, Pass pass) {
    vk::vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_COMPUTE, o.compute[pass]);
    vk::vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_COMPUTE, o.layout, 0, 1,
                                &sets[which], 0, nullptr);
    vk::vkCmdPushConstants(commands, o.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(push), &push);
    vk::vkCmdDispatch(commands, (size.width + 7) / 8, (size.height + 7) / 8, 1);
  };
  Use(run.depth, Usage::kDepthSampled);
  Use(o.distances, Usage::kStorage);
  bind(0, run.depth, run.depth, run.depth, o.distances);
  dispatch(0, Object(run.depth).desc.samples > 1 ? kDepthMultisampled : kDepth);
  Use(o.distances, Usage::kSampled);
  Use(o.open, Usage::kStorage);
  bind(1, o.distances, o.distances, o.distances, o.open);
  dispatch(1, kOpen);
  Use(o.open, Usage::kSampled);
  Use(run.color, Usage::kSampled);
  Use(o.smooth, Usage::kStorage);
  bind(2, o.distances, o.open, run.color, o.smooth);
  dispatch(2, samples > 1 ? kBlurMultisampled : kBlur);
  Use(o.smooth, Usage::kSampled);
  bind(3, o.smooth, o.smooth, o.smooth, o.open);  // (the last isn't used)

  Use(run.color, Usage::kColorTarget);
  PassTarget target;
  target.image = run.color;
  const Rect area{0, 0, size.width, size.height};
  BeginPass(target, {}, area);
  SetViewport({0.0f, 0.0f, float(size.width), float(size.height), 0.0f, 1.0f});
  SetScissor(area);
  vk::vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, draw->second);
  vk::vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, o.layout, 0, 1, &sets[3], 0,
                              nullptr);
  vk::vkCmdDraw(commands, 3, 1, 0, 0);
  EndPass();
  ForgetOwnPass();
  return true;
}

}  // namespace gpu::vulkan_enhanced
