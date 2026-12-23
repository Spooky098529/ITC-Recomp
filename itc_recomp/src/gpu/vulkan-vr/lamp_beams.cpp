// The street lamps' beams (docs/vulkan-enhanced.md): a cone a lamp added to the 3D view, each pixel
// of it the light the air sends (glsl/enhanced/lamp_beams.*).

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <map>
#include <span>
#include <utility>
#include <vector>

#include "base/log.h"
#include "gpu/vulkan-vr/backend.h"
#include "gpu/vulkan-vr/types.h"
#include "native/generated_enhanced_headlights.h"
#include "native/generated_enhanced_lamp_beams.h"

namespace gpu::vulkan_vr {

namespace {
constexpr uint32_t kVertices = 3 * (16 + 14);  // lamp_beams.vert's cone
// The beam's shape, by eye: a lamp hangs about 12.5 m over its road.
constexpr float kLength = 15.0f, kEdge = 50.0f, kFull = 15.0f;  // meters, degrees from straight down
constexpr float kStrength = 0.7f;                                // at 100%, by eye
constexpr float kHeadStrength = 0.004f;                           // the headlights', a meter of air
struct Numbers {  // lamp_beams.glsl's
  float to_clip[16], right[4], up[4], ahead[4], size_shift[4], shape[4], light[4];
  Backend::BeamLamp lamps[Backend::kMostBeams];
  Backend::Headlight heads[Backend::kHeadBeams];
};
static_assert(sizeof(Numbers) <= 16384);  // what every GPU has
}  // namespace

struct Backend::Beams {
  VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
  VkPipelineLayout layout = VK_NULL_HANDLE;
  VkSampler sampler = VK_NULL_HANDLE;
  VkDescriptorPool pool = VK_NULL_HANDLE;
  std::vector<VkDescriptorSet> sets;  // one a frame in flight
  std::vector<Buffer*> numbers;       // and what they read
  VkShaderModule vertex = VK_NULL_HANDLE, pixel[2] = {};  // for one sample, several
  VkShaderModule head_vertex = VK_NULL_HANDLE, head_pixel[2] = {};  // the headlights'
  std::map<std::pair<VkFormat, uint32_t>, VkPipeline> pipelines[2];  // by the color's format,
                                                                     // samples; the headlights'
  uint32_t frames = 0;
  bool failed = false;  // off from now on
};

bool Backend::MakeBeams() {
  Beams& b = *beams_;
  constexpr VkShaderStageFlags kBoth = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
  const VkDescriptorSetLayoutBinding bindings[5] = {
      {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
      {1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, kBoth, nullptr},
      {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
      {3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
      {4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
  VkDescriptorSetLayoutCreateInfo set_info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  set_info.bindingCount = 5;
  set_info.pBindings = bindings;
  VkSamplerCreateInfo sampler_info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};  // (texels are fetched)
  const uint32_t frames = 2 * uint32_t(std::size(frames_));  // (an eye's each)
  const VkDescriptorPoolSize sizes[2] = {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4 * frames},
                                         {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, frames}};
  VkDescriptorPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pool_info.maxSets = frames;
  pool_info.poolSizeCount = 2;
  pool_info.pPoolSizes = sizes;
  if (vk::vkCreateDescriptorSetLayout(device_, &set_info, nullptr, &b.set_layout) != VK_SUCCESS ||
      vk::vkCreateSampler(device_, &sampler_info, nullptr, &b.sampler) != VK_SUCCESS ||
      vk::vkCreateDescriptorPool(device_, &pool_info, nullptr, &b.pool) != VK_SUCCESS) {
    return false;
  }
  const std::vector<VkDescriptorSetLayout> set_layouts(frames, b.set_layout);
  b.sets.resize(frames);
  VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  alloc.descriptorPool = b.pool;
  alloc.descriptorSetCount = frames;
  alloc.pSetLayouts = set_layouts.data();
  VkPipelineLayoutCreateInfo layout_info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  layout_info.setLayoutCount = 1;
  layout_info.pSetLayouts = &b.set_layout;
  if (vk::vkAllocateDescriptorSets(device_, &alloc, b.sets.data()) != VK_SUCCESS ||
      vk::vkCreatePipelineLayout(device_, &layout_info, nullptr, &b.layout) != VK_SUCCESS) {
    return false;
  }
  for (uint32_t i = 0; i < frames; i++) {
    b.numbers.push_back(CreateBuffer({sizeof(Numbers), kBufferUniform, true}));
    if (!b.numbers.back()) {
      return false;
    }
  }
  auto module = [&](std::span<const uint32_t> code, VkShaderModule& made) {
    VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    info.codeSize = code.size_bytes();
    info.pCode = code.data();
    return vk::vkCreateShaderModule(device_, &info, nullptr, &made) == VK_SUCCESS;
  };
  return module(k_enhanced_lamp_beams_vert, b.vertex) &&
         module(k_enhanced_lamp_beams_frag, b.pixel[0]) &&
         module(k_enhanced_lamp_beams_ms_frag, b.pixel[1]) &&
         module(k_enhanced_headlight_beams_vert, b.head_vertex) &&
         module(k_enhanced_headlight_beams_frag, b.head_pixel[0]) &&
         module(k_enhanced_headlight_beams_ms_frag, b.head_pixel[1]);
}

VkPipeline Backend::MakeBeamPipeline(VkFormat format, uint32_t samples, bool heads) {
  const Beams& b = *beams_;
  VkPipelineShaderStageCreateInfo stages[2] = {};
  for (VkPipelineShaderStageCreateInfo& stage : stages) {
    stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    stage.pName = "main";
  }
  stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
  stages[0].module = heads ? b.head_vertex : b.vertex;
  stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
  stages[1].module = (heads ? b.head_pixel : b.pixel)[samples > 1 ? 1 : 0];
  VkPipelineVertexInputStateCreateInfo input{
      VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
  VkPipelineInputAssemblyStateCreateInfo assembly{
      VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
  assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
  viewport.viewportCount = viewport.scissorCount = 1;
  VkPipelineRasterizationStateCreateInfo raster{
      VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
  raster.lineWidth = 1.0f;  // (both sides: the pixel shader keeps the far one)
  VkPipelineMultisampleStateCreateInfo multisample{
      VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
  multisample.rasterizationSamples = VkSampleCountFlagBits(samples);
  VkPipelineColorBlendAttachmentState attachment{};
  attachment.blendEnable = VK_TRUE;
  attachment.srcColorBlendFactor = attachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
  attachment.srcAlphaBlendFactor = attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
  attachment.colorWriteMask =
      VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
  VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
  blend.attachmentCount = 1;
  blend.pAttachments = &attachment;
  const VkDynamicState states[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
  VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
  dynamic.dynamicStateCount = 2;
  dynamic.pDynamicStates = states;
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
  info.layout = b.layout;
  VkPipeline pipeline = VK_NULL_HANDLE;
  if (vk::vkCreateGraphicsPipelines(device_, pipeline_cache_, 1, &info, nullptr, &pipeline) !=
      VK_SUCCESS) {
    ITC_LOG_ERROR("native renderer: the lamp beams' pipeline couldn't be made");
    return VK_NULL_HANDLE;
  }
  return pipeline;
}

bool Backend::DrawBeams(const BeamRun& run) {
  if (!beams_) {
    beams_ = new Beams;  // for the backend's life, as its other objects
    beams_->failed = !MakeBeams();
    if (beams_->failed) {
      ITC_LOG_ERROR("native renderer: the lamps' beams couldn't be made: they're off");
    }
  }
  Beams& b = *beams_;
  if (b.failed || (!run.lamp_count && !run.head_count)) {
    return false;
  }
  const ImageObject& color = Object(run.view.color);
  VkPipeline pipelines[2];
  for (int i = 0; i < 2; i++) {
    auto [pipeline, added] =
        b.pipelines[i].try_emplace({color.format, uint32_t(color.desc.samples)}, VK_NULL_HANDLE);
    if (added) {
      pipeline->second = MakeBeamPipeline(color.format, color.desc.samples, i == 1);
    }
    if (!pipeline->second) {
      return false;
    }
    pipelines[i] = pipeline->second;
  }
  const OcclusionRun& view = run.view;
  const uint32_t slot = 2 * frame_index_ + view.eye;
  const uint32_t wide = view.size.width / view.eyes;
  const float left = float(wide * view.eye);
  Numbers& to = *static_cast<Numbers*>(static_cast<void*>(Object(b.numbers[slot]).mapped));
  std::memcpy(to.to_clip, run.to_clip, sizeof(to.to_clip));
  std::memcpy(to.right, view.right, sizeof(to.right));
  std::memcpy(to.up, view.up, sizeof(to.up));
  for (int i = 0; i < 4; i++) {
    to.ahead[i] = i < 3 ? view.ahead[i] : 0.0f;
  }
  const float size_shift[4] = {float(wide), float(view.size.height), left + view.jitter[0],
                               view.jitter[1]};
  std::memcpy(to.size_shift, size_shift, sizeof(size_shift));
  constexpr float kRadian = 3.14159265f / 180.0f;
  const float shape[4] = {kLength, std::tan(kEdge * kRadian), std::cos(kEdge * kRadian),
                          std::cos(kFull * kRadian)};
  std::memcpy(to.shape, shape, sizeof(shape));
  const float light[4] = {kStrength * run.strength,
                          view.turning ? std::fmod(float(b.frames++ % 64) * 0.618034f, 1.0f) : 0.0f,
                          view.turned ? 1.0f : 0.0f, kHeadStrength * run.strength};
  std::memcpy(to.light, light, sizeof(light));
  const uint32_t count = std::min(run.lamp_count, kMostBeams);
  if (count) {
    std::memcpy(to.lamps, run.lamps, count * sizeof(BeamLamp));
  }
  const uint32_t heads = std::min(run.head_count, kHeadBeams);
  if (heads) {
    std::memcpy(to.heads, run.heads, heads * sizeof(Headlight));
  }

  VkDescriptorImageInfo images[4];
  if (!LampShadowMaps(images + 1) || !DrawLampShadows(nullptr, 0, nullptr, 0) ||
      !HeadlightMapImage(images[3]) || !DrawHeadlightMaps(nullptr, nullptr, 0)) {
    return false;
  }
  Use(view.depth, Usage::kDepthSampled);
  Use(view.color, Usage::kColorTarget);
  const VkDescriptorSet set = b.sets[slot];  // (its last frame is done; once a frame and eye)
  const ImageObject& depth = Object(view.depth);
  images[0] = {b.sampler, depth.depth_view ? depth.depth_view : depth.view, depth.layout};
  const VkDescriptorBufferInfo buffer{Object(b.numbers[slot]).buffer, 0, sizeof(Numbers)};
  VkWriteDescriptorSet writes[5];
  for (uint32_t i = 0; i < 5; i++) {
    writes[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    writes[i].dstSet = set;
    writes[i].dstBinding = i;
    writes[i].descriptorCount = 1;
    writes[i].descriptorType =
        i == 1 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[i].pImageInfo = i == 1 ? nullptr : &images[i ? i - 1 : 0];
    writes[i].pBufferInfo = i == 1 ? &buffer : nullptr;
  }
  vk::vkUpdateDescriptorSets(device_, 5, writes, 0, nullptr);
  const VkCommandBuffer commands = this->commands();
  PassTarget target;
  target.image = view.color;
  const Rect area{int32_t(wide * view.eye), 0, wide, view.size.height};
  BeginPass(target, {}, area);
  // (Moved as the view's draws were, so its pixels are theirs.)
  SetViewport({left + view.jitter[0], view.jitter[1], float(wide), float(view.size.height), 0.0f,
               1.0f});
  SetScissor(area);
  vk::vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, b.layout, 0, 1, &set, 0,
                              nullptr);
  for (int i = 0; i < 2; i++) {
    if (const uint32_t drawn = i ? heads : count) {
      vk::vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines[i]);
      vk::vkCmdDraw(commands, i ? 3 : kVertices, drawn, 0, 0);
    }
  }
  EndPass();
  ForgetOwnPass();
  return true;
}

}  // namespace gpu::vulkan_vr
