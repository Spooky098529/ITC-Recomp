// The denoiser of the light from all around, the bounced light and the road's reflections
// (docs/ray-tracing.md, steps 12 and 13): glsl/rt/denoise.comp's passes and their images. Before the frame's first pass.

#include <iterator>

#include "base/log.h"
#include "gpu/vulkan-rt/backend.h"
#include "native/generated_rt_denoise_comp.h"

namespace gpu::vulkan_rt {

namespace {
constexpr uint32_t kBindings = 13;
constexpr uint32_t kCell = 3;  // denoise.comp's
}  // namespace

struct Backend::Denoiser {
  // (A layer a signal but for the first: the light, the reflections, how open it is.)
  // The frame's and the last's, by turns: what the camera sees, the rays' light, the filtered
  // light, the brightness's moments.
  Image* pairs[4][2] = {};
  Image* change[2] = {};
  Image* work[2] = {};
  Image* result = nullptr;
  Extent2D size{};
  VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
  VkPipelineLayout layout = VK_NULL_HANDLE;
  VkDescriptorPool pool = VK_NULL_HANDLE;
  VkDescriptorSet sets[2] = {};  // by turns too
  VkPipeline steps[5] = {};
  uint32_t ready = 0;  // of them, compiled
  VkSampler sampler = VK_NULL_HANDLE;
  uint32_t turn = 0;
  bool failed = false;
};

bool Backend::MakeDenoiser() {
  Denoiser& d = *denoiser_;
  VkDescriptorSetLayoutBinding bindings[kBindings];
  for (uint32_t i = 0; i < kBindings; i++) {
    bindings[i] = {i, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
  }
  VkDescriptorSetLayoutCreateInfo set_info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  set_info.bindingCount = kBindings;
  set_info.pBindings = bindings;
  const VkDescriptorPoolSize pool_size{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 2 * kBindings};
  VkDescriptorPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pool_info.maxSets = 2;
  pool_info.poolSizeCount = 1;
  pool_info.pPoolSizes = &pool_size;
  VkSamplerCreateInfo sampler_info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};  // (texels are fetched)
  if (vk::vkCreateDescriptorSetLayout(device_, &set_info, nullptr, &d.set_layout) != VK_SUCCESS ||
      vk::vkCreateDescriptorPool(device_, &pool_info, nullptr, &d.pool) != VK_SUCCESS ||
      vk::vkCreateSampler(device_, &sampler_info, nullptr, &d.sampler) != VK_SUCCESS) {
    return false;
  }
  const VkDescriptorSetLayout set_layouts[2] = {d.set_layout, d.set_layout};
  VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  alloc.descriptorPool = d.pool;
  alloc.descriptorSetCount = 2;
  alloc.pSetLayouts = set_layouts;
  const VkDescriptorSetLayout layouts[2] = {TraceSetLayout(), d.set_layout};
  const VkPushConstantRange push{VK_SHADER_STAGE_COMPUTE_BIT, 0, 12};
  VkPipelineLayoutCreateInfo layout_info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  layout_info.setLayoutCount = 2;
  layout_info.pSetLayouts = layouts;
  layout_info.pushConstantRangeCount = 1;
  layout_info.pPushConstantRanges = &push;
  if (vk::vkAllocateDescriptorSets(device_, &alloc, d.sets) != VK_SUCCESS ||
      vk::vkCreatePipelineLayout(device_, &layout_info, nullptr, &d.layout) != VK_SUCCESS) {
    return false;
  }
  const struct {
    const uint32_t* code;
    size_t bytes;
  } shaders[5] = {{k_rt_denoise_0, sizeof(k_rt_denoise_0)},
                  {k_rt_denoise_1, sizeof(k_rt_denoise_1)},
                  {k_rt_denoise_2, sizeof(k_rt_denoise_2)},
                  {k_rt_denoise_3, sizeof(k_rt_denoise_3)},
                  {k_rt_denoise_4, sizeof(k_rt_denoise_4)}};
  for (uint32_t i = 0; i < 5; i++) {
    VkShaderModuleCreateInfo module_info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    module_info.codeSize = shaders[i].bytes;
    module_info.pCode = shaders[i].code;
    VkShaderModule module;
    if (vk::vkCreateShaderModule(device_, &module_info, nullptr, &module) != VK_SUCCESS) {
      return false;
    }
    VkComputePipelineCreateInfo info{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    info.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    info.stage.module = module;
    info.stage.pName = "main";
    info.layout = d.layout;
    compiles_.Add(
        [this, info] {
          VkPipeline pipeline = VK_NULL_HANDLE;
          if (vk::vkCreateComputePipelines(device_, pipeline_cache_, 1, &info, nullptr, &pipeline) !=
              VK_SUCCESS) {
            pipeline = VK_NULL_HANDLE;
          }
          vk::vkDestroyShaderModule(device_, info.stage.module, nullptr);
          return pipeline;
        },
        [&d, i](VkPipeline made) {
          d.steps[i] = made;
          d.ready += made != VK_NULL_HANDLE;
          if (!made) {
            d.failed = true;
            ITC_LOG_ERROR("native renderer: ray tracing: the denoiser couldn't be compiled: none");
          }
        });
  }
  return true;
}

bool Backend::SizeDenoiser(Extent2D size) {
  Denoiser& d = *denoiser_;
  // (The window's size changed: rare, so the frames in flight are waited for.)
  vk::vkDeviceWaitIdle(device_);
  auto make = [&](Image*& image, Format format, uint32_t width, uint32_t height, uint32_t layers) {
    if (image) {
      DestroyImage(image);
    }
    ImageDesc desc;
    desc.type = layers > 1 ? ImageType::k2DArray : ImageType::k2D;
    desc.format = format;
    desc.width = width;
    desc.height = height;
    desc.layers = layers;
    desc.usage = kImageStorage | kImageSampled;
    image = CreateImage(desc, nullptr);
    return image != nullptr;
  };
  bool ok = make(d.result, Format::kR16G16B16A16Float, size.width, size.height, 4);
  for (uint32_t i = 0; i < 2; i++) {
    for (uint32_t k = 0; k < 4; k++) {
      ok = make(d.pairs[k][i], k ? Format::kR16G16B16A16Float : Format::kR32G32B32A32Uint,
                size.width, size.height, k ? 3 : 1) && ok;
    }
    ok = make(d.change[i], Format::kR16G16B16A16Float, (size.width + kCell - 1) / kCell,
              (size.height + kCell - 1) / kCell, 3) && ok;
    ok = make(d.work[i], Format::kR16G16B16A16Float, size.width, size.height, 3) && ok;
  }
  if (!ok) {
    return false;
  }
  for (uint32_t turn = 0; turn < 2; turn++) {
    // denoise.comp's bindings, in order.
    Image* const images[kBindings] = {
        d.pairs[0][turn], d.pairs[0][1 - turn], d.pairs[1][turn], d.pairs[1][1 - turn],
        d.change[0],      d.change[1],          d.pairs[2][turn], d.pairs[2][1 - turn],
        d.pairs[3][turn], d.pairs[3][1 - turn], d.work[0],        d.work[1],
        d.result};
    VkDescriptorImageInfo infos[kBindings];
    VkWriteDescriptorSet writes[kBindings];
    for (uint32_t i = 0; i < kBindings; i++) {
      infos[i] = {VK_NULL_HANDLE, Object(images[i]).view, VK_IMAGE_LAYOUT_GENERAL};
      writes[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
      writes[i].dstSet = d.sets[turn];
      writes[i].dstBinding = i;
      writes[i].descriptorCount = 1;
      writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
      writes[i].pImageInfo = &infos[i];
    }
    vk::vkUpdateDescriptorSets(device_, kBindings, writes, 0, nullptr);
  }
  d.size = size;
  return true;
}

bool Backend::PrepareDenoiser(Extent2D size, bool* kept) {
  if (!denoiser_) {
    denoiser_ = new Denoiser;  // for the backend's life, as its other objects
    denoiser_->failed = !MakeDenoiser();
    if (denoiser_->failed) {
      ITC_LOG_ERROR("native renderer: ray tracing: the denoiser couldn't be made: none from now on");
    }
  }
  Denoiser& d = *denoiser_;
  if (d.failed || d.ready < std::size(d.steps) || !size.width || !size.height) {
    return false;
  }
  *kept = d.size.width == size.width && d.size.height == size.height;
  if (!*kept && !SizeDenoiser(size)) {
    d.failed = true;
    ITC_LOG_ERROR("native renderer: ray tracing: the denoiser's {}x{} images couldn't be made: "
                  "none from now on", size.width, size.height);
    return false;
  }
  const VkDescriptorImageInfo info{d.sampler, Object(d.result).view, VK_IMAGE_LAYOUT_GENERAL};
  VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
  write.dstSet = TraceSet();  // (the slot's last frame is done)
  write.dstBinding = 3;
  write.dstArrayElement = DenoisedTexture();
  write.descriptorCount = 1;
  write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
  write.pImageInfo = &info;
  vk::vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
  return true;
}

void Backend::Denoise(const DenoiseRun& run) {
  Denoiser& d = *denoiser_;
  const VkCommandBuffer commands = this->commands();
  for (auto& pair : d.pairs) {
    Use(pair[0], Usage::kStorage);
    Use(pair[1], Usage::kStorage);
  }
  for (uint32_t i = 0; i < 2; i++) {
    Use(d.change[i], Usage::kStorage);
    Use(d.work[i], Usage::kStorage);
  }
  Use(d.result, Usage::kStorage);
  constexpr VkPipelineStageFlags kReaders =
      VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
  auto barrier = [&] {
    VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    b.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    vk::vkCmdPipelineBarrier(commands, kReaders, kReaders, 0, 1, &b, 0, nullptr, 0, nullptr);
  };
  barrier();  // the last frame's, and its draws that read the result
  const VkDescriptorSet sets[2] = {TraceSet(), d.sets[d.turn]};
  d.turn = 1 - d.turn;
  vk::vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_COMPUTE, d.layout, 0, 2, sets, 0,
                              nullptr);
  auto dispatch = [&](int32_t turn, int32_t signal, int32_t part, uint32_t width, uint32_t height) {
    const int32_t push[3] = {turn, signal, part};
    vk::vkCmdPushConstants(commands, d.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(push), push);
    vk::vkCmdDispatch(commands, (width + 7) / 8, (height + 7) / 8, 1);
  };
  const uint32_t width = d.size.width, height = d.size.height;
  const int32_t parts[2] = {run.light, run.reflections};
  const bool wanted[3] = {true, run.reflections > 0, run.shadows};
  constexpr int32_t kTurns[5] = {1, 3, 1, 5, 1};
  for (const uint32_t step : {0u, 4u, 1u, 2u, 3u}) {
    vk::vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_COMPUTE, d.steps[step]);
    const uint32_t cell = step == 1 ? kCell : 1;
    for (int32_t turn = 0; turn < kTurns[step]; turn++) {
      // (Each signal has layers of its own. The first step has none, and the first signal's rays
      // tell the third's.)
      for (int32_t signal = 0; signal < (step == 0 ? 1 : step == 4 ? 2 : 3); signal++) {
        if (!wanted[signal]) {
          continue;
        }
        if (step == 4 && parts[signal] < 16) {
          dispatch(0, signal, parts[signal], (width + 3) / 4 * uint32_t(parts[signal]), (height + 3) / 4);
        } else {
          dispatch(turn, signal, 16, (width + cell - 1) / cell, (height + cell - 1) / cell);
        }
      }
      barrier();
    }
  }
}

}  // namespace gpu::vulkan_rt
