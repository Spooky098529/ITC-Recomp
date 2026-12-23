// The 3D view drawn smaller and made the frame's size by an upscaler
// (docs/vulkan-enhanced.md): how each pixel moved (glsl/enhanced/), then AMD's FSR 3.1
// (thirdparty/FidelityFX-SDK), as the ray tracing backend does it (gpu/vulkan-rt/upscale.cpp).

#include <cstring>
#include <iterator>
#include <span>
#include <string>
#include <vector>

#include "gpu/vulkan-rt/fsr/context_size.h"
#include "gpu/vulkan-rt/fsr/device_functions.h"

#include "base/log.h"
#include "gpu/vulkan-enhanced/backend.h"
#include "gpu/vulkan-enhanced/types.h"
#include "native/generated_enhanced_motion.h"

#include <FidelityFX/host/backends/vk/ffx_vk.h>
#include <FidelityFX/host/ffx_fsr3upscaler.h>

namespace gpu::vulkan_enhanced {

struct Backend::Upscaler {
  VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
  VkPipelineLayout layout = VK_NULL_HANDLE;
  VkPipeline pipeline = VK_NULL_HANDLE;
  VkSampler sampler = VK_NULL_HANDLE;
  VkDescriptorPool pool = VK_NULL_HANDLE;
  std::vector<VkDescriptorSet> sets;  // one a frame in flight
  std::vector<Buffer*> cameras;       // and the numbers they read
  VkPipelineLayout part_layout = VK_NULL_HANDLE;
  VkPipeline part_pipeline = VK_NULL_HANDLE;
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

constexpr VkShaderStageFlags kPartStages =
    VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
struct PartPush {  // part_motion.vert's and .frag's
  float to_clip[16], change[12];
  uint32_t show;
};
static_assert(sizeof(PartPush) <= 128);  // what every GPU has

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

bool Backend::MakeMotionPasses() {
  Upscaler& u = *upscaler_;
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
  const uint32_t frames = uint32_t(std::size(frames_));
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
  VkShaderModule modules[3] = {};
  const std::span<const uint32_t> code[3] = {k_enhanced_motion_comp, k_enhanced_part_motion_vert,
                                             k_enhanced_part_motion_frag};
  bool made = true;
  for (int i = 0; i < 3; i++) {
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
  if (made) {
    VkComputePipelineCreateInfo info{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    info.stage = stage(VK_SHADER_STAGE_COMPUTE_BIT, modules[0]);
    info.layout = u.layout;
    made = vk::vkCreateComputePipelines(device_, pipeline_cache_, 1, &info, nullptr,
                                        &u.pipeline) == VK_SUCCESS;
  }
  if (made) {
    const VkPipelineShaderStageCreateInfo stages[2] = {
        stage(VK_SHADER_STAGE_VERTEX_BIT, modules[1]),
        stage(VK_SHADER_STAGE_FRAGMENT_BIT, modules[2])};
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
                                         &u.part_pipeline) == VK_SUCCESS;
  }
  for (VkShaderModule module : modules) {
    vk::vkDestroyShaderModule(device_, module, nullptr);
  }
  return made;
}

// How each pixel moved: by the camera's move, then the cars' parts' own over it.
void Backend::DrawMotion(const UpscaleRun& run) {
  Upscaler& u = *upscaler_;
  const VkDescriptorSet set = u.sets[frame_index_];  // (its last frame is done; once a frame)
  const VkCommandBuffer commands = this->commands();
  BufferObject& camera = Object(u.cameras[frame_index_]);
  std::memcpy(camera.mapped, run.camera, sizeof(*run.camera));
  Use(run.depth, Usage::kDepthSampled);
  Use(u.motion, Usage::kStorage);
  Use(u.depth, Usage::kStorage);
  const ImageObject& view_depth = Object(run.depth);
  const VkDescriptorImageInfo infos[3] = {
      {u.sampler, view_depth.depth_view ? view_depth.depth_view : view_depth.view, view_depth.layout},
      {VK_NULL_HANDLE, Object(u.motion).view, VK_IMAGE_LAYOUT_GENERAL},
      {VK_NULL_HANDLE, Object(u.depth).view, VK_IMAGE_LAYOUT_GENERAL}};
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
  vk::vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_COMPUTE, u.pipeline);
  vk::vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_COMPUTE, u.layout, 0, 1, &set, 0,
                              nullptr);
  const uint32_t show = run.show_motion ? 1u : 0u;
  vk::vkCmdPushConstants(commands, u.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(show), &show);
  vk::vkCmdDispatch(commands, (u.render.width + 7) / 8, (u.render.height + 7) / 8, 1);
  if (!run.part_count) {
    return;
  }
  Use(u.motion, Usage::kColorTarget);
  PassTarget target;
  target.image = u.motion;
  BeginPass(target, {}, {0, 0, u.render.width, u.render.height});
  // (Moved as the view's draws were, so its pixels are theirs.)
  SetViewport({run.jitter[0], run.jitter[1], float(u.render.width), float(u.render.height), 0.0f,
               1.0f});
  SetScissor({0, 0, u.render.width, u.render.height});
  vk::vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, u.part_pipeline);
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
    desc.usage = kImageStorage | kImageSampled | kImageCopySource | kImageCopyDest |
                 (format == Format::kR16G16Float ? kImageColorTarget : 0u);  // (DrawMotion's)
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

Image* Backend::Upscale(const UpscaleRun& run) {
  if (!upscaler_) {
    upscaler_ = new Upscaler;  // for the backend's life, as its other objects
    upscaler_->failed = !can_upscale_ || !MakeMotionPasses();
    if (upscaler_->failed) {
      ITC_LOG_ERROR("native renderer: the upscaler couldn't be made: the 3D view is stretched");
    }
  }
  Upscaler& u = *upscaler_;
  if (u.failed || !run.camera) {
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
  DrawMotion(run);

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
  d.commandList = ffxGetCommandListVK(commands());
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

}  // namespace gpu::vulkan_enhanced
