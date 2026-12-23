// How each pixel of the 3D view moved since the last frame (glsl/enhanced/motion.comp,
// part_motion.*), for the upscaler (upscale.cpp) and the per-object motion blur (motion_blur.cpp).
// docs/vulkan-enhanced.md.

#include <cstring>
#include <iterator>
#include <span>
#include <vector>

#include "gpu/vulkan-enhanced/backend.h"
#include "gpu/vulkan-enhanced/types.h"
#include "native/generated_enhanced_motion.h"
#include "native/generated_enhanced_motion_blur.h"

namespace gpu::vulkan_enhanced {

namespace {

// motion.comp's: with the depth as FSR reads it, or the distance, from one sample or several.
enum Picture : int { kForUpscaler, kDistance, kDistanceMultisampled, kPictures };

constexpr VkShaderStageFlags kPartStages =
    VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
struct PartPush {  // part_motion.vert's and .frag's
  float to_clip[16], change[12];
  uint32_t show;
};
static_assert(sizeof(PartPush) <= 128);  // what every GPU has

}  // namespace

struct Backend::MotionPasses {
  VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
  VkPipelineLayout layout = VK_NULL_HANDLE;
  VkPipeline pipelines[kPictures] = {};
  VkSampler sampler = VK_NULL_HANDLE;
  VkDescriptorPool pool = VK_NULL_HANDLE;
  std::vector<VkDescriptorSet> sets;  // two a frame in flight: FSR's, the motion blur's
  std::vector<Buffer*> cameras;       // and the numbers they read
  VkPipelineLayout part_layout = VK_NULL_HANDLE;
  VkPipeline part_pipelines[2] = {};  // one sample, several
  bool made = false;
};

bool Backend::MakeMotionPasses() {
  if (motion_passes_) {
    return motion_passes_->made;
  }
  motion_passes_ = new MotionPasses;  // for the backend's life, as its other objects
  MotionPasses& u = *motion_passes_;
  constexpr VkShaderStageFlags kBoth = VK_SHADER_STAGE_COMPUTE_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
  const VkDescriptorSetLayoutBinding bindings[4] = {
      {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, kBoth, nullptr},
      {1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
      {2, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
      {3, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, kBoth, nullptr}};
  VkDescriptorSetLayoutCreateInfo set_info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  set_info.bindingCount = 4;
  set_info.pBindings = bindings;
  VkSamplerCreateInfo sampler_info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};  // (texels are fetched)
  if (vk::vkCreateDescriptorSetLayout(device_, &set_info, nullptr, &u.set_layout) != VK_SUCCESS ||
      vk::vkCreateSampler(device_, &sampler_info, nullptr, &u.sampler) != VK_SUCCESS) {
    return false;
  }
  const uint32_t frames = 2 * uint32_t(std::size(frames_));
  const VkDescriptorPoolSize sizes[3] = {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, frames},
                                         {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 2 * frames},
                                         {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, frames}};
  VkDescriptorPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pool_info.maxSets = frames;
  pool_info.poolSizeCount = 3;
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
  for (uint32_t i = 0; i < frames; i++) {
    u.cameras.push_back(CreateBuffer({sizeof(UpscaleCamera), kBufferUniform, true}));
    if (!u.cameras.back()) {
      return false;
    }
  }
  const VkPushConstantRange compute_push{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(uint32_t)};
  const VkPushConstantRange part_push{kPartStages, 0, sizeof(PartPush)};
  VkPipelineLayoutCreateInfo layout_info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  layout_info.setLayoutCount = 1;
  layout_info.pSetLayouts = &u.set_layout;
  layout_info.pushConstantRangeCount = 1;
  layout_info.pPushConstantRanges = &compute_push;
  if (vk::vkCreatePipelineLayout(device_, &layout_info, nullptr, &u.layout) != VK_SUCCESS) {
    return false;
  }
  layout_info.pPushConstantRanges = &part_push;
  if (vk::vkCreatePipelineLayout(device_, &layout_info, nullptr, &u.part_layout) != VK_SUCCESS) {
    return false;
  }
  constexpr int kModules = 6;
  VkShaderModule modules[kModules] = {};
  const std::span<const uint32_t> code[kModules] = {
      k_enhanced_motion_comp,      k_enhanced_motion_distance_comp, k_enhanced_motion_distance_ms_comp,
      k_enhanced_part_motion_vert, k_enhanced_part_motion_frag,     k_enhanced_part_motion_ms_frag};
  bool made = true;
  for (int i = 0; i < kModules; i++) {
    VkShaderModuleCreateInfo module_info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    module_info.codeSize = code[i].size_bytes();
    module_info.pCode = code[i].data();
    made &= vk::vkCreateShaderModule(device_, &module_info, nullptr, &modules[i]) == VK_SUCCESS;
  }
  auto stage = [](VkShaderStageFlagBits which, VkShaderModule module) {
    VkPipelineShaderStageCreateInfo info{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    info.stage = which;
    info.module = module;
    info.pName = "main";
    return info;
  };
  for (int i = 0; made && i < kPictures; i++) {
    VkComputePipelineCreateInfo info{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    info.stage = stage(VK_SHADER_STAGE_COMPUTE_BIT, modules[i]);
    info.layout = u.layout;
    made = vk::vkCreateComputePipelines(device_, pipeline_cache_, 1, &info, nullptr,
                                        &u.pipelines[i]) == VK_SUCCESS;
  }
  for (int i = 0; made && i < 2; i++) {
    const VkPipelineShaderStageCreateInfo stages[2] = {
        stage(VK_SHADER_STAGE_VERTEX_BIT, modules[kPictures]),
        stage(VK_SHADER_STAGE_FRAGMENT_BIT, modules[kPictures + 1 + i])};
    const VkVertexInputBindingDescription binding{0, 0, VK_VERTEX_INPUT_RATE_VERTEX};
    const VkVertexInputAttributeDescription position{0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0};
    VkPipelineVertexInputStateCreateInfo input{
        VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    input.vertexBindingDescriptionCount = 1;
    input.pVertexBindingDescriptions = &binding;
    input.vertexAttributeDescriptionCount = 1;
    input.pVertexAttributeDescriptions = &position;
    VkPipelineInputAssemblyStateCreateInfo assembly{
        VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewport{
        VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    viewport.viewportCount = viewport.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster{
        VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    raster.lineWidth = 1.0f;  // (both sides drawn: what isn't seen fails the depth's check)
    VkPipelineMultisampleStateCreateInfo multisample{
        VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineColorBlendAttachmentState attachment{};
    attachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT;
    VkPipelineColorBlendStateCreateInfo blend{
        VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    blend.attachmentCount = 1;
    blend.pAttachments = &attachment;
    const VkDynamicState states[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR,
                                     VK_DYNAMIC_STATE_VERTEX_INPUT_BINDING_STRIDE};
    VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic.dynamicStateCount = uint32_t(std::size(states));
    dynamic.pDynamicStates = states;
    const VkFormat format = VK_FORMAT_R16G16_SFLOAT;
    VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachmentFormats = &format;
    VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    info.pNext = &rendering;
    info.stageCount = 2;
    info.pStages = stages;
    info.pVertexInputState = &input;
    info.pInputAssemblyState = &assembly;
    info.pViewportState = &viewport;
    info.pRasterizationState = &raster;
    info.pMultisampleState = &multisample;
    info.pColorBlendState = &blend;
    info.pDynamicState = &dynamic;
    info.layout = u.part_layout;
    made = vk::vkCreateGraphicsPipelines(device_, pipeline_cache_, 1, &info, nullptr,
                                         &u.part_pipelines[i]) == VK_SUCCESS;
  }
  for (VkShaderModule module : modules) {
    vk::vkDestroyShaderModule(device_, module, nullptr);
  }
  u.made = made;
  return made;
}

// How each pixel moved: by the camera's move, then the cars' parts' own over it.
void Backend::DrawMotion(const UpscaleRun& run, Image* motion, Image* depth, bool distances) {
  MotionPasses& u = *motion_passes_;
  const uint32_t index = 2 * frame_index_ + (distances ? 1 : 0);
  const VkDescriptorSet set = u.sets[index];  // (its last frame is done; each once a frame)
  const Extent2D size = run.color_size;
  const bool multisampled = Object(run.depth).desc.samples > 1;  // (never FSR's)
  const VkCommandBuffer commands = this->commands();
  BufferObject& camera = Object(u.cameras[index]);
  std::memcpy(camera.mapped, run.camera, sizeof(*run.camera));
  Use(run.depth, Usage::kDepthSampled);
  Use(motion, Usage::kStorage);
  Use(depth, Usage::kStorage);
  const ImageObject& view_depth = Object(run.depth);
  const VkDescriptorImageInfo infos[3] = {
      {u.sampler, view_depth.depth_view ? view_depth.depth_view : view_depth.view, view_depth.layout},
      {VK_NULL_HANDLE, Object(motion).view, VK_IMAGE_LAYOUT_GENERAL},
      {VK_NULL_HANDLE, Object(depth).view, VK_IMAGE_LAYOUT_GENERAL}};
  const VkDescriptorBufferInfo buffer_info{camera.buffer, 0, sizeof(*run.camera)};
  VkWriteDescriptorSet writes[4];
  for (uint32_t i = 0; i < 4; i++) {
    writes[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    writes[i].dstSet = set;
    writes[i].dstBinding = i;
    writes[i].descriptorCount = 1;
    writes[i].descriptorType = i == 0   ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER
                               : i == 3 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER
                                        : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    writes[i].pImageInfo = i < 3 ? &infos[i] : nullptr;
    writes[i].pBufferInfo = i == 3 ? &buffer_info : nullptr;
  }
  vk::vkUpdateDescriptorSets(device_, 4, writes, 0, nullptr);
  vk::vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_COMPUTE, u.pipelines[!distances ? kForUpscaler : multisampled ? kDistanceMultisampled
                                                                      : kDistance]);
  vk::vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_COMPUTE, u.layout, 0, 1, &set, 0,
                              nullptr);
  const uint32_t show = run.show_motion ? 1u : 0u;
  vk::vkCmdPushConstants(commands, u.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(show), &show);
  vk::vkCmdDispatch(commands, (size.width + 7) / 8, (size.height + 7) / 8, 1);
  if (!run.part_count) {
    return;
  }
  Use(motion, Usage::kColorTarget);
  PassTarget target;
  target.image = motion;
  BeginPass(target, {}, {0, 0, size.width, size.height});
  // (Moved as the view's draws were, so its pixels are theirs.)
  SetViewport({run.jitter[0], run.jitter[1], float(size.width), float(size.height), 0.0f,
               1.0f});
  SetScissor({0, 0, size.width, size.height});
  vk::vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, u.part_pipelines[multisampled ? 1 : 0]);
  vk::vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, u.part_layout, 0, 1, &set,
                              0, nullptr);
  for (uint32_t i = 0; i < run.part_count; i++) {
    const UpscalePart& part = run.parts[i];
    PartPush push;
    std::memcpy(push.to_clip, part.to_clip, sizeof(push.to_clip));
    std::memcpy(push.change, part.change, sizeof(push.change));
    push.show = show;
    vk::vkCmdPushConstants(commands, u.part_layout, kPartStages, 0, sizeof(push), &push);
    const VkBuffer vertices = Handle(part.vertices);
    const VkDeviceSize offset = part.vertex_offset, stride = part.stride;
    vk::vkCmdBindVertexBuffers2(commands, 0, 1, &vertices, &offset, nullptr, &stride);
    vk::vkCmdBindIndexBuffer(commands, Handle(part.indices), part.index_offset,
                             part.index_32bit ? VK_INDEX_TYPE_UINT32 : VK_INDEX_TYPE_UINT16);
    vk::vkCmdDrawIndexed(commands, part.index_count, 1, part.first_index, part.base_vertex, 0);
  }
  EndPass();
}

}  // namespace gpu::vulkan_enhanced
