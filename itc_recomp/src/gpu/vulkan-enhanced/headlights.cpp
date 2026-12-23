// The headlights' shadow maps (docs/vulkan-enhanced.md, "Headlights"): a depth image, a layer a lamp,
// all drawn every frame. Their beams are in lamp_beams.cpp.

#include <algorithm>
#include <cstring>
#include <iterator>
#include <span>

#include "base/log.h"
#include "gpu/vulkan-enhanced/backend.h"
#include "gpu/vulkan-enhanced/types.h"
#include "native/generated_enhanced_headlights.h"

namespace gpu::vulkan_enhanced {

namespace {
constexpr VkFormat kFormat = VK_FORMAT_D32_SFLOAT;
constexpr uint32_t kSize = 1024;
struct Push {  // headlight_maps.vert's
  float rows[12], place[4], ahead[4], right[4], top[4];
};
static_assert(sizeof(Push) <= 128);  // what every GPU has

uint32_t DeviceMemory(const VkPhysicalDeviceMemoryProperties& memory, uint32_t allowed) {
  for (uint32_t i = 0; i < memory.memoryTypeCount; i++) {
    if ((allowed >> i & 1) &&
        (memory.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) {
      return i;
    }
  }
  return UINT32_MAX;
}
}  // namespace

struct Backend::HeadlightMaps {
  VkImage image = VK_NULL_HANDLE;
  VkDeviceMemory memory = VK_NULL_HANDLE;
  VkImageView view = VK_NULL_HANDLE;
  VkSampler sampler = VK_NULL_HANDLE;
  VkPipelineLayout layout = VK_NULL_HANDLE;
  VkPipeline course = VK_NULL_HANDLE, cars = VK_NULL_HANDLE;
  bool started = false;  // the image has been cleared once
  bool failed = false;
};

bool Backend::MakeHeadlightMaps() {
  HeadlightMaps& m = *headlight_maps_;
  VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  info.imageType = VK_IMAGE_TYPE_2D;
  info.format = kFormat;
  info.extent = {kSize, kSize, 1};
  info.mipLevels = 1;
  info.arrayLayers = kHeadMaps;
  info.samples = VK_SAMPLE_COUNT_1_BIT;
  info.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
  if (vk::vkCreateImage(device_, &info, nullptr, &m.image) != VK_SUCCESS) {
    return false;
  }
  VkMemoryRequirements needs;
  vk::vkGetImageMemoryRequirements(device_, m.image, &needs);
  VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  alloc.allocationSize = needs.size;
  alloc.memoryTypeIndex = DeviceMemory(memory_properties_, needs.memoryTypeBits);
  if (alloc.memoryTypeIndex == UINT32_MAX ||
      vk::vkAllocateMemory(device_, &alloc, nullptr, &m.memory) != VK_SUCCESS ||
      vk::vkBindImageMemory(device_, m.image, m.memory, 0) != VK_SUCCESS) {
    return false;
  }
  VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  view.image = m.image;
  view.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
  view.format = kFormat;
  view.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, kHeadMaps};
  VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  VkFormatProperties properties{};
  vk::vkGetPhysicalDeviceFormatProperties(physical_device_, kFormat, &properties);
  if (properties.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) {
    sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
  }
  sampler.addressModeU = sampler.addressModeV = sampler.addressModeW =
      VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  sampler.compareEnable = VK_TRUE;
  sampler.compareOp = VK_COMPARE_OP_GREATER_OR_EQUAL;  // lit: nothing nearer (near is 1)
  const VkPushConstantRange push{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Push)};
  VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  layout.pushConstantRangeCount = 1;
  layout.pPushConstantRanges = &push;
  if (vk::vkCreateImageView(device_, &view, nullptr, &m.view) != VK_SUCCESS ||
      vk::vkCreateSampler(device_, &sampler, nullptr, &m.sampler) != VK_SUCCESS ||
      vk::vkCreatePipelineLayout(device_, &layout, nullptr, &m.layout) != VK_SUCCESS) {
    return false;
  }
  m.course = MakeHeadlightMapPipeline(true);
  m.cars = MakeHeadlightMapPipeline(false);
  return m.course && m.cars;
}

VkPipeline Backend::MakeHeadlightMapPipeline(bool course) {
  const HeadlightMaps& m = *headlight_maps_;
  const std::span<const uint32_t> code[2] = {k_enhanced_headlight_maps_vert,
                                             k_enhanced_headlight_maps_frag};
  VkPipelineShaderStageCreateInfo stages[2] = {};
  for (int i = 0; i < (course ? 2 : 1); i++) {
    VkShaderModuleCreateInfo module_info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    module_info.codeSize = code[i].size_bytes();
    module_info.pCode = code[i].data();
    stages[i] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    stages[i].stage = i ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT;
    stages[i].pName = "main";
    if (vk::vkCreateShaderModule(device_, &module_info, nullptr, &stages[i].module) != VK_SUCCESS) {
      return VK_NULL_HANDLE;
    }
  }
  const VkVertexInputBindingDescription vertices{0, 0, VK_VERTEX_INPUT_RATE_VERTEX};
  const VkVertexInputAttributeDescription position{0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0};
  VkPipelineVertexInputStateCreateInfo input{
      VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  input.vertexBindingDescriptionCount = input.vertexAttributeDescriptionCount = 1;
  input.pVertexBindingDescriptions = &vertices;
  input.pVertexAttributeDescriptions = &position;
  VkPipelineInputAssemblyStateCreateInfo assembly{
      VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
  assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
  viewport.viewportCount = viewport.scissorCount = 1;
  VkPipelineRasterizationStateCreateInfo raster{
      VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
  raster.lineWidth = 1.0f;  // (both sides)
  VkPipelineMultisampleStateCreateInfo multisample{
      VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
  multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
  VkPipelineDepthStencilStateCreateInfo depth{
      VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
  depth.depthTestEnable = depth.depthWriteEnable = VK_TRUE;
  depth.depthCompareOp = VK_COMPARE_OP_GREATER;
  const VkDynamicState states[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR,
                                   VK_DYNAMIC_STATE_VERTEX_INPUT_BINDING_STRIDE};
  VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
  dynamic.dynamicStateCount = 3;
  dynamic.pDynamicStates = states;
  VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
  rendering.depthAttachmentFormat = kFormat;
  VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
  info.pNext = &rendering;
  info.stageCount = course ? 2 : 1;
  info.pStages = stages;
  info.pVertexInputState = &input;
  info.pInputAssemblyState = &assembly;
  info.pViewportState = &viewport;
  info.pRasterizationState = &raster;
  info.pMultisampleState = &multisample;
  info.pDepthStencilState = &depth;
  info.pDynamicState = &dynamic;
  info.layout = m.layout;
  VkPipeline pipeline = VK_NULL_HANDLE;
  if (vk::vkCreateGraphicsPipelines(device_, pipeline_cache_, 1, &info, nullptr, &pipeline) != VK_SUCCESS) {
    pipeline = VK_NULL_HANDLE;
  }
  for (int i = 0; i < (course ? 2 : 1); i++) {
    vk::vkDestroyShaderModule(device_, stages[i].module, nullptr);
  }
  return pipeline;
}

bool Backend::HeadlightMapImage(VkDescriptorImageInfo& to) {
  if (!headlight_maps_) {
    headlight_maps_ = new HeadlightMaps;  // for the backend's life, as its other objects
    headlight_maps_->failed = !can_layer_ || !MakeHeadlightMaps();
    if (headlight_maps_->failed) {
      ITC_LOG_ERROR("native renderer: the headlights' shadow maps couldn't be made");
    }
  }
  to = {headlight_maps_->sampler, headlight_maps_->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  return !headlight_maps_->failed;
}

bool Backend::DrawHeadlightMaps(const Headlight* lights, const HeadlightMap* maps, uint32_t count) {
  VkDescriptorImageInfo unused;
  if (!HeadlightMapImage(unused)) {
    return false;
  }
  HeadlightMaps& m = *headlight_maps_;
  if (m.started && !count) {
    return true;
  }
  const VkCommandBuffer commands = this->commands();
  VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  barrier.srcAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
  barrier.dstAccessMask =
      VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
  barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;  // (what's in them is the last frame's)
  barrier.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
  barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.image = m.image;
  barrier.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, kHeadMaps};
  vk::vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                           VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);
  VkRenderingAttachmentInfo target{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  target.imageView = m.view;
  target.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
  target.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
  target.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  const VkRect2D whole{{0, 0}, {kSize, kSize}};
  VkRenderingInfo info{VK_STRUCTURE_TYPE_RENDERING_INFO};
  info.renderArea = whole;
  info.layerCount = kHeadMaps;
  info.pDepthAttachment = &target;
  vk::vkCmdBeginRendering(commands, &info);
  const VkViewport viewport{0.0f, 0.0f, float(kSize), float(kSize), 0.0f, 1.0f};
  vk::vkCmdSetViewport(commands, 0, 1, &viewport);
  vk::vkCmdSetScissor(commands, 0, 1, &whole);
  for (int cars = 0; cars < 2; cars++) {
    vk::vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, cars ? m.cars : m.course);
    for (uint32_t i = 0; i < std::min(count, kHeadMaps); i++) {
      Push push;
      std::memcpy(push.place, lights[i].place, sizeof(push.place));
      push.place[3] = float(i);
      std::memcpy(push.ahead, lights[i].ahead, sizeof(push.ahead));
      push.ahead[3] = lights[i].color[3];
      std::memcpy(push.right, lights[i].right, sizeof(push.right));
      std::memcpy(push.top, lights[i].top, sizeof(push.top));
      const std::span<const UpscalePart> parts =
          cars ? std::span(maps[i].cars, maps[i].car_count) : std::span(maps[i].course, maps[i].course_count);
      for (const UpscalePart& part : parts) {
        for (int r = 0; r < 3; r++) {
          for (int c = 0; c < 4; c++) {
            push.rows[r * 4 + c] = part.to_clip[c * 4 + r];
          }
        }
        vk::vkCmdPushConstants(commands, m.layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(push), &push);
        const VkBuffer vertices = Handle(part.vertices);
        const VkDeviceSize offset = part.vertex_offset, stride = part.stride;
        vk::vkCmdBindVertexBuffers2(commands, 0, 1, &vertices, &offset, nullptr, &stride);
        vk::vkCmdBindIndexBuffer(commands, Handle(part.indices), part.index_offset,
                                 part.index_32bit ? VK_INDEX_TYPE_UINT32 : VK_INDEX_TYPE_UINT16);
        vk::vkCmdDrawIndexed(commands, part.index_count, 1, part.first_index, part.base_vertex, 0);
      }
    }
  }
  vk::vkCmdEndRendering(commands);
  barrier.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
  barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
  barrier.oldLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
  barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  vk::vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT,
                           VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);
  m.started = true;
  ForgetOwnPass();
  return true;
}

}  // namespace gpu::vulkan_enhanced
