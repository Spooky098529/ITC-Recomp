// The lamps that light the course and the cars (docs/vulkan-enhanced.md, "Lamp light"): the buffer
// the shaders with ShaderDesc::reads_lamps read at set 0, one a frame in flight.

#include <cstring>
#include <iterator>
#include <vector>

#include "base/log.h"
#include "gpu/vulkan-vr/backend.h"
#include "gpu/vulkan-vr/types.h"

namespace gpu::vulkan_vr {

struct Backend::LampLight {
  VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
  VkDescriptorPool pool = VK_NULL_HANDLE;
  std::vector<VkDescriptorSet> sets;  // one a frame in flight
  std::vector<Buffer*> buffers;       // and what they read
  // The car shaders' picture to reflect (the enhanced backend's car_mirror.cpp), never read here
  // (their numbers say there's none), but a set needs something bound: one texel each.
  Image* no_mirror[2] = {};
  VkSampler sampler = VK_NULL_HANDLE;
  bool failed = false;                // off from now on
};

namespace {
constexpr uint32_t kBytes = 4u << 20;  // room for every lamp and the squares they reach
}

bool Backend::MakeLampLight() {
  LampLight& l = *lamp_light_;
  VkDescriptorImageInfo maps[5];
  if (!LampShadowMaps(maps) || !HeadlightMapImage(maps[2])) {
    return false;
  }
  VkSamplerCreateInfo sampler_info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  if (vk::vkCreateSampler(device_, &sampler_info, nullptr, &l.sampler) != VK_SUCCESS) {
    return false;
  }
  for (uint32_t i = 0; i < 2; i++) {
    const uint32_t nothing[2] = {};
    ImageDesc desc;
    desc.format = i == 0 ? Format::kR16G16B16A16Float : Format::kR32Float;
    desc.width = desc.height = 1;
    desc.usage = kImageSampled | kImageCopyDest;
    l.no_mirror[i] = CreateImage(desc, nothing);
    if (!l.no_mirror[i]) {
      return false;
    }
    maps[3 + i] = {l.sampler, Object(l.no_mirror[i]).view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  }
  const VkDescriptorSetLayoutBinding bindings[6] = {
      {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
      {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
      {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
      {3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
      {4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
      {5, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
  VkDescriptorSetLayoutCreateInfo set_info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  set_info.bindingCount = 6;
  set_info.pBindings = bindings;
  const uint32_t frames = uint32_t(std::size(frames_));
  const VkDescriptorPoolSize sizes[2] = {{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, frames},
                                         {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 5 * frames}};
  VkDescriptorPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pool_info.maxSets = frames;
  pool_info.poolSizeCount = 2;
  pool_info.pPoolSizes = sizes;
  if (vk::vkCreateDescriptorSetLayout(device_, &set_info, nullptr, &l.set_layout) != VK_SUCCESS ||
      vk::vkCreateDescriptorPool(device_, &pool_info, nullptr, &l.pool) != VK_SUCCESS) {
    return false;
  }
  const std::vector<VkDescriptorSetLayout> layouts(frames, l.set_layout);
  l.sets.resize(frames);
  VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  alloc.descriptorPool = l.pool;
  alloc.descriptorSetCount = frames;
  alloc.pSetLayouts = layouts.data();
  if (vk::vkAllocateDescriptorSets(device_, &alloc, l.sets.data()) != VK_SUCCESS) {
    return false;
  }
  for (uint32_t i = 0; i < frames; i++) {
    l.buffers.push_back(CreateBuffer({kBytes, kBufferStorage, true}));
    if (!l.buffers.back()) {
      return false;
    }
    const VkDescriptorBufferInfo buffer{Object(l.buffers.back()).buffer, 0, kBytes};
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = l.sets[i];
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    write.pBufferInfo = &buffer;
    vk::vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
    for (uint32_t n = 0; n < 5; n++) {
      write.dstBinding = 1 + n;
      write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
      write.pImageInfo = &maps[n];
      vk::vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
    }
  }
  return true;
}

bool Backend::SetLamps(const void* data, uint32_t bytes) {
  if (!lamp_light_) {
    lamp_light_ = new LampLight;  // for the backend's life, as its other objects
    lamp_light_->failed = !MakeLampLight();
    if (lamp_light_->failed) {
      ITC_LOG_ERROR("native renderer: the lamps' light couldn't be made: it's off");
    }
  }
  if (lamp_light_->failed || bytes > kBytes) {
    return false;
  }
  if (!DrawLampShadows(nullptr, 0, nullptr, 0) || !DrawHeadlightMaps(nullptr, nullptr, 0)) {  // (makes the maps readable, the first time)
    return false;
  }
  std::memcpy(Object(lamp_light_->buffers[frame_index_]).mapped, data, bytes);
  return true;
}

VkDescriptorSetLayout Backend::LampSetLayout() const { return lamp_light_->set_layout; }
VkDescriptorSet Backend::LampSet() const { return lamp_light_->sets[frame_index_]; }

}  // namespace gpu::vulkan_vr
