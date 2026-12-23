// The last frame's picture and how far each of its pixels is, for the cars' paint to reflect
// (docs/vulkan-enhanced.md, "Car reflections"): copied here once the 3D view is in the frame,
// read by the cars' shaders at set 0 (lamp_light.cpp) in the next.

#include <algorithm>
#include <iterator>
#include <span>
#include <vector>

#include "base/log.h"
#include "gpu/vulkan-enhanced/backend.h"
#include "gpu/vulkan-enhanced/types.h"
#include "native/generated_enhanced_car_mirror.h"

namespace gpu::vulkan_enhanced {

namespace {
struct Push {  // car_mirror_keep.comp's
  int32_t picture[2], depth[2];
  float scale, slope, add;
  uint32_t turned;
};
}  // namespace

struct Backend::CarMirror {
  VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
  VkPipelineLayout layout = VK_NULL_HANDLE;
  VkSampler smooth = VK_NULL_HANDLE, sharp = VK_NULL_HANDLE;
  VkDescriptorPool pool = VK_NULL_HANDLE;
  std::vector<VkDescriptorSet> sets;  // one a frame in flight
  VkPipeline pipelines[2] = {};       // the second for a depth with samples
  Image* picture = nullptr;
  Image* distances = nullptr;
  // Images replaced by others of another size: this frame's draws and those in flight still read
  // them, so they go once those are done.
  struct Old {
    Image* image;
    uint32_t frames;  // begun since
  };
  std::vector<Old> old;
  bool failed = false;  // off from now on
};

bool Backend::SizeCarMirror(Extent2D picture, Extent2D depth) {
  CarMirror& m = *car_mirror_;
  auto make = [&](Image*& image, Format format, Extent2D size) {
    if (image) {
      const ImageDesc& now = Object(image).desc;
      if (now.width == size.width && now.height == size.height) {
        return true;
      }
      m.old.push_back({image, 0});
      image = nullptr;
    }
    ImageDesc desc;
    desc.format = format;
    desc.width = size.width;
    desc.height = size.height;
    desc.usage = kImageStorage | kImageSampled;
    image = CreateImage(desc, nullptr);
    return image != nullptr;
  };
  return make(m.picture, Format::kR16G16B16A16Float, picture) &&
         make(m.distances, Format::kR32Float, depth);
}

bool Backend::MakeCarMirror() {
  CarMirror& m = *car_mirror_;
  VkDescriptorSetLayoutBinding bindings[4];
  for (uint32_t i = 0; i < 4; i++) {
    bindings[i] = {i, i < 2 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
                   1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  }
  VkDescriptorSetLayoutCreateInfo set_info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  set_info.bindingCount = 4;
  set_info.pBindings = bindings;
  VkSamplerCreateInfo sharp{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  sharp.addressModeU = sharp.addressModeV = sharp.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  VkSamplerCreateInfo smooth = sharp;
  smooth.magFilter = smooth.minFilter = VK_FILTER_LINEAR;
  const uint32_t frames = uint32_t(std::size(frames_));
  const VkDescriptorPoolSize sizes[2] = {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2 * frames},
                                         {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 2 * frames}};
  VkDescriptorPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pool_info.maxSets = frames;
  pool_info.poolSizeCount = 2;
  pool_info.pPoolSizes = sizes;
  if (vk::vkCreateDescriptorSetLayout(device_, &set_info, nullptr, &m.set_layout) != VK_SUCCESS ||
      vk::vkCreateSampler(device_, &sharp, nullptr, &m.sharp) != VK_SUCCESS ||
      vk::vkCreateSampler(device_, &smooth, nullptr, &m.smooth) != VK_SUCCESS ||
      vk::vkCreateDescriptorPool(device_, &pool_info, nullptr, &m.pool) != VK_SUCCESS) {
    return false;
  }
  const std::vector<VkDescriptorSetLayout> layouts(frames, m.set_layout);
  m.sets.resize(frames);
  VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  alloc.descriptorPool = m.pool;
  alloc.descriptorSetCount = frames;
  alloc.pSetLayouts = layouts.data();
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
  const std::span<const uint32_t> code[2] = {k_enhanced_car_mirror_keep_comp,
                                             k_enhanced_car_mirror_keep_ms_comp};
  for (int i = 0; i < 2; i++) {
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
  return SizeCarMirror({1, 1}, {1, 1});  // (something to bind until there's a picture)
}

bool Backend::CarMirrorImages(VkDescriptorImageInfo to[2]) {
  if (!car_mirror_) {
    car_mirror_ = new CarMirror;  // for the backend's life, as its other objects
    car_mirror_->failed = !MakeCarMirror();
    if (car_mirror_->failed) {
      ITC_LOG_ERROR("native renderer: the enhanced car reflections couldn't be made: they're off");
    }
  }
  CarMirror& m = *car_mirror_;
  if (!m.picture || !m.distances) {
    return false;
  }
  Use(m.picture, Usage::kSampled);
  Use(m.distances, Usage::kSampled);
  to[0] = {m.smooth, Object(m.picture).view, Object(m.picture).layout};
  to[1] = {m.sharp, Object(m.distances).view, Object(m.distances).layout};
  return true;
}

void Backend::DropOldCarMirrors() {
  if (!car_mirror_) {
    return;
  }
  std::erase_if(car_mirror_->old, [&](CarMirror::Old& old) {
    if (++old.frames <= std::size(frames_)) {
      return false;
    }
    DestroyImage(old.image);
    return true;
  });
}

bool Backend::KeepCarMirror(const CarMirrorRun& run) {
  VkDescriptorImageInfo images[2];
  if (!can_upscale_ || !CarMirrorImages(images) || car_mirror_->failed) {
    return false;
  }
  CarMirror& m = *car_mirror_;
  if (!SizeCarMirror(run.picture_size, run.depth_size)) {
    m.failed = true;
    ITC_LOG_ERROR("native renderer: the car reflections' images couldn't be made: they're off");
    return false;
  }
  Use(run.picture, Usage::kSampled);
  Use(run.depth, Usage::kDepthSampled);
  Use(m.picture, Usage::kStorage);
  Use(m.distances, Usage::kStorage);
  const ImageObject& from = Object(run.picture);
  const ImageObject& depth = Object(run.depth);
  const VkDescriptorImageInfo infos[4] = {
      {m.sharp, from.view, from.layout},
      {m.sharp, depth.depth_view ? depth.depth_view : depth.view, depth.layout},
      {VK_NULL_HANDLE, Object(m.picture).view, VK_IMAGE_LAYOUT_GENERAL},
      {VK_NULL_HANDLE, Object(m.distances).view, VK_IMAGE_LAYOUT_GENERAL}};
  const VkDescriptorSet set = m.sets[frame_index_];  // (its last frame is done)
  VkWriteDescriptorSet writes[4];
  for (uint32_t i = 0; i < 4; i++) {
    writes[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    writes[i].dstSet = set;
    writes[i].dstBinding = i;
    writes[i].descriptorCount = 1;
    writes[i].descriptorType =
        i < 2 ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    writes[i].pImageInfo = &infos[i];
  }
  vk::vkUpdateDescriptorSets(device_, 4, writes, 0, nullptr);
  const Push push{{int32_t(run.picture_size.width), int32_t(run.picture_size.height)},
                  {int32_t(run.depth_size.width), int32_t(run.depth_size.height)},
                  run.scale, run.slope, run.add, run.turned ? 1u : 0u};
  const VkCommandBuffer commands = this->commands();
  vk::vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_COMPUTE,
                        m.pipelines[depth.desc.samples > 1 ? 1 : 0]);
  vk::vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_COMPUTE, m.layout, 0, 1, &set, 0,
                              nullptr);
  vk::vkCmdPushConstants(commands, m.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(push), &push);
  vk::vkCmdDispatch(commands, (std::max(run.picture_size.width, run.depth_size.width) + 7) / 8,
                    (std::max(run.picture_size.height, run.depth_size.height) + 7) / 8, 1);
  Use(m.picture, Usage::kSampled);
  Use(m.distances, Usage::kSampled);
  Use(run.picture, Usage::kColorTarget);
  ForgetOwnPass();
  return true;
}

}  // namespace gpu::vulkan_enhanced
