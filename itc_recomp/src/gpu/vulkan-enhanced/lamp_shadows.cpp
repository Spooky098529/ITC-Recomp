// The street lamps' shadow maps (docs/vulkan-enhanced.md, "Lamp shadows"): two depth images, a
// layer a lamp, one for the course (each drawn once and kept) and one for the cars (every frame).

#include <algorithm>
#include <cstring>
#include <iterator>
#include <vector>

#include "base/log.h"
#include "gpu/vulkan-enhanced/backend.h"
#include "gpu/vulkan-enhanced/types.h"
#include "native/generated_enhanced_lamp_shadows.h"

namespace gpu::vulkan_enhanced {

namespace {
constexpr VkFormat kFormat = VK_FORMAT_D16_UNORM;
constexpr uint32_t kSizes[2] = {512, 1024}, kLayers[2] = {Backend::kCourseMaps, Backend::kCarMaps};
constexpr uint32_t kMostLamps = 64;  // lamp_shadows.vert's
static_assert(Backend::kCourseMapsAFrame + Backend::kCarMaps <= kMostLamps);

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

struct Backend::LampShadows {
  struct Maps {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
  } maps[2];  // the course's, the cars'
  VkSampler sampler = VK_NULL_HANDLE;
  VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
  VkPipelineLayout layout = VK_NULL_HANDLE;
  VkPipeline pipeline = VK_NULL_HANDLE;
  VkDescriptorPool pool = VK_NULL_HANDLE;
  std::vector<VkDescriptorSet> sets;  // one a frame in flight
  std::vector<Buffer*> lamps;         // and what they read
  bool started = false;               // the images have been cleared once
  bool failed = false;                // none: everything's lit
};

bool Backend::MakeLampShadows() {
  LampShadows& s = *lamp_shadows_;
  for (int i = 0; i < 2; i++) {
    VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = kFormat;
    info.extent = {kSizes[i], kSizes[i], 1};
    info.mipLevels = 1;
    info.arrayLayers = kLayers[i];
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    if (vk::vkCreateImage(device_, &info, nullptr, &s.maps[i].image) != VK_SUCCESS) {
      return false;
    }
    VkMemoryRequirements needs;
    vk::vkGetImageMemoryRequirements(device_, s.maps[i].image, &needs);
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    alloc.allocationSize = needs.size;
    alloc.memoryTypeIndex = DeviceMemory(memory_properties_, needs.memoryTypeBits);
    if (alloc.memoryTypeIndex == UINT32_MAX ||
        vk::vkAllocateMemory(device_, &alloc, nullptr, &s.maps[i].memory) != VK_SUCCESS ||
        vk::vkBindImageMemory(device_, s.maps[i].image, s.maps[i].memory, 0) != VK_SUCCESS) {
      return false;
    }
    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image = s.maps[i].image;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
    view.format = kFormat;
    view.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, kLayers[i]};
    if (vk::vkCreateImageView(device_, &view, nullptr, &s.maps[i].view) != VK_SUCCESS) {
      return false;
    }
  }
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
  const VkDescriptorSetLayoutBinding binding{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1,
                                             VK_SHADER_STAGE_VERTEX_BIT, nullptr};
  VkDescriptorSetLayoutCreateInfo set_info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  set_info.bindingCount = 1;
  set_info.pBindings = &binding;
  const uint32_t frames = uint32_t(std::size(frames_));
  const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, frames};
  VkDescriptorPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pool_info.maxSets = frames;
  pool_info.poolSizeCount = 1;
  pool_info.pPoolSizes = &size;
  if (vk::vkCreateSampler(device_, &sampler, nullptr, &s.sampler) != VK_SUCCESS ||
      vk::vkCreateDescriptorSetLayout(device_, &set_info, nullptr, &s.set_layout) != VK_SUCCESS ||
      vk::vkCreateDescriptorPool(device_, &pool_info, nullptr, &s.pool) != VK_SUCCESS) {
    return false;
  }
  const std::vector<VkDescriptorSetLayout> set_layouts(frames, s.set_layout);
  s.sets.resize(frames);
  VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  alloc.descriptorPool = s.pool;
  alloc.descriptorSetCount = frames;
  alloc.pSetLayouts = set_layouts.data();
  const VkPushConstantRange push{VK_SHADER_STAGE_VERTEX_BIT, 0, 48};
  VkPipelineLayoutCreateInfo layout_info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  layout_info.setLayoutCount = 1;
  layout_info.pSetLayouts = &s.set_layout;
  layout_info.pushConstantRangeCount = 1;
  layout_info.pPushConstantRanges = &push;
  if (vk::vkAllocateDescriptorSets(device_, &alloc, s.sets.data()) != VK_SUCCESS ||
      vk::vkCreatePipelineLayout(device_, &layout_info, nullptr, &s.layout) != VK_SUCCESS) {
    return false;
  }
  for (uint32_t i = 0; i < frames; i++) {
    s.lamps.push_back(CreateBuffer({kMostLamps * 16, kBufferUniform, true}));
    if (!s.lamps.back()) {
      return false;
    }
    const VkDescriptorBufferInfo buffer{Object(s.lamps.back()).buffer, 0, kMostLamps * 16};
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = s.sets[i];
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    write.pBufferInfo = &buffer;
    vk::vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
  }
  return MakeLampShadowPipeline();
}

bool Backend::MakeLampShadowPipeline() {
  LampShadows& s = *lamp_shadows_;
  VkShaderModuleCreateInfo module_info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  module_info.codeSize = sizeof(k_enhanced_lamp_shadows_vert);
  module_info.pCode = k_enhanced_lamp_shadows_vert;
  VkPipelineShaderStageCreateInfo stage{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
  stage.stage = VK_SHADER_STAGE_VERTEX_BIT;
  stage.pName = "main";
  if (vk::vkCreateShaderModule(device_, &module_info, nullptr, &stage.module) != VK_SUCCESS) {
    return false;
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
  info.stageCount = 1;
  info.pStages = &stage;
  info.pVertexInputState = &input;
  info.pInputAssemblyState = &assembly;
  info.pViewportState = &viewport;
  info.pRasterizationState = &raster;
  info.pMultisampleState = &multisample;
  info.pDepthStencilState = &depth;
  info.pDynamicState = &dynamic;
  info.layout = s.layout;
  const bool made = vk::vkCreateGraphicsPipelines(device_, pipeline_cache_, 1, &info, nullptr,
                                                  &s.pipeline) == VK_SUCCESS;
  vk::vkDestroyShaderModule(device_, stage.module, nullptr);
  return made;
}

bool Backend::LampShadowMaps(VkDescriptorImageInfo to[2]) {
  if (!lamp_shadows_) {
    lamp_shadows_ = new LampShadows;  // for the backend's life, as its other objects
    lamp_shadows_->failed = !can_layer_ || !MakeLampShadows();
    if (lamp_shadows_->failed) {
      ITC_LOG_ERROR("native renderer: the lamps' shadow maps couldn't be made");
    }
  }
  for (int i = 0; i < 2 && !lamp_shadows_->failed; i++) {
    to[i] = {lamp_shadows_->sampler, lamp_shadows_->maps[i].view,
             VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  }
  return !lamp_shadows_->failed;
}

bool Backend::DrawLampShadows(const ShadowMap* course, uint32_t course_count, const ShadowMap* cars,
                              uint32_t car_count) {
  VkDescriptorImageInfo unused[2];
  if (!LampShadowMaps(unused)) {
    return false;
  }
  LampShadows& s = *lamp_shadows_;
  course_count = std::min(course_count, kCourseMapsAFrame);
  car_count = std::min(car_count, kCarMaps);
  if (s.started && !course_count && !car_count) {
    return true;
  }
  float(*lamps)[4] = static_cast<float(*)[4]>(static_cast<void*>(Object(s.lamps[frame_index_]).mapped));
  for (uint32_t i = 0; i < course_count + car_count; i++) {
    const ShadowMap& map = i < course_count ? course[i] : cars[i - course_count];
    std::memcpy(lamps[i], map.lamp, sizeof(map.lamp));
    lamps[i][3] = float(map.layer);
  }
  const VkCommandBuffer commands = this->commands();
  for (int which = 0; which < 2; which++) {
    const uint32_t count = which ? car_count : course_count;
    if (s.started && !count) {
      continue;
    }
    // (What's in the cars' maps is the last frame's.)
    const bool fresh = !s.started || which == 1;
    VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    barrier.srcAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                            VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    barrier.oldLayout = fresh ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = s.maps[which].image;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, kLayers[which]};
    vk::vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                             VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);
    VkRenderingAttachmentInfo target{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    target.imageView = s.maps[which].view;
    target.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    target.loadOp = fresh ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
    target.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    const VkRect2D whole{{0, 0}, {kSizes[which], kSizes[which]}};
    VkRenderingInfo info{VK_STRUCTURE_TYPE_RENDERING_INFO};
    info.renderArea = whole;
    info.layerCount = kLayers[which];
    info.pDepthAttachment = &target;
    vk::vkCmdBeginRendering(commands, &info);
    const VkViewport viewport{0.0f, 0.0f, float(kSizes[which]), float(kSizes[which]), 0.0f, 1.0f};
    vk::vkCmdSetViewport(commands, 0, 1, &viewport);
    vk::vkCmdSetScissor(commands, 0, 1, &whole);
    vk::vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, s.pipeline);
    vk::vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, s.layout, 0, 1,
                                &s.sets[frame_index_], 0, nullptr);
    if (!fresh) {
      const VkClearAttachment clear{VK_IMAGE_ASPECT_DEPTH_BIT, 0, {}};
      VkClearRect rects[kCourseMapsAFrame];
      for (uint32_t i = 0; i < count; i++) {
        rects[i] = {whole, course[i].layer, 1};
      }
      vk::vkCmdClearAttachments(commands, 1, &clear, count, rects);
    }
    auto draw = [&](const ShadowMap& map, uint32_t first, uint32_t lamps_drawn) {
      for (uint32_t n = 0; n < map.part_count; n++) {
        const UpscalePart& part = map.parts[n];
        float rows[12];
        for (int r = 0; r < 3; r++) {
          for (int c = 0; c < 4; c++) {
            rows[r * 4 + c] = part.to_clip[c * 4 + r];
          }
        }
        vk::vkCmdPushConstants(commands, s.layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(rows), rows);
        const VkBuffer vertices = Handle(part.vertices);
        const VkDeviceSize offset = part.vertex_offset, stride = part.stride;
        vk::vkCmdBindVertexBuffers2(commands, 0, 1, &vertices, &offset, nullptr, &stride);
        vk::vkCmdBindIndexBuffer(commands, Handle(part.indices), part.index_offset,
                                 part.index_32bit ? VK_INDEX_TYPE_UINT32 : VK_INDEX_TYPE_UINT16);
        vk::vkCmdDrawIndexed(commands, part.index_count, lamps_drawn, part.first_index,
                             part.base_vertex, first);
      }
    };
    if (which == 0) {
      for (uint32_t i = 0; i < count; i++) {
        draw(course[i], i, 1);
      }
    } else if (count) {
      draw(cars[0], course_count, count);
    }
    vk::vkCmdEndRendering(commands);
    barrier.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    barrier.oldLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    vk::vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT,
                             VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1,
                             &barrier);
  }
  s.started = true;
  ForgetOwnPass();
  return true;
}

}  // namespace gpu::vulkan_enhanced
