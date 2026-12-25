#include "native/overlay_draw.h"

#include <cstddef>
#include <cstring>

#include "base/log.h"
#include "draws/ui/ui.h"
#include "native/scene_programs.h"

namespace native {

using mods::overlay::Picture;

static_assert(sizeof(Picture::Vertex) == draws::ui::vertex::kStride &&
              offsetof(Picture::Vertex, color) == draws::ui::vertex::kColor &&
              offsetof(Picture::Vertex, u) == draws::ui::vertex::kUv);

bool OverlayDraw::Make(gpu::Backend& backend, gpu::Format format) {
  scene_programs::FamilyProgram program;
  if (!scene_programs::ui::Describe(draws::ui::kTextured, program)) {
    return false;
  }
  gpu::PipelineDesc desc;
  std::memset(&desc, 0, sizeof(desc));
  desc.vertex = backend.CreateShader(program.vertex);
  desc.pixel = pixel_ = backend.CreateShader(program.pixel);
  if (!desc.vertex || !desc.pixel) {
    return false;
  }
  desc.topology = uint32_t(gpu::Topology::kTriangleList);
  desc.blend_enable = 1;
  desc.src_color = uint32_t(gpu::BlendFactor::kSrcAlpha);
  desc.dst_color = uint32_t(gpu::BlendFactor::kOneMinusSrcAlpha);
  desc.src_alpha = uint32_t(gpu::BlendFactor::kOne);
  desc.dst_alpha = uint32_t(gpu::BlendFactor::kOneMinusSrcAlpha);
  desc.write_mask = 0xF;
  desc.color_format = uint32_t(format);
  desc.samples = 1;
  pipeline_ = backend.GetPipeline(desc);

  const mods::overlay::Texture& texture = mods::overlay::FontTexture();
  gpu::ImageDesc image;
  image.type = gpu::ImageType::k2DArray;
  image.format = gpu::Format::kR8G8B8A8Unorm;
  image.width = texture.width;
  image.height = texture.height;
  image.usage = gpu::kImageSampled | gpu::kImageCopyDest;
  gpu::Image* font = backend.CreateImage(image, texture.texels.data());
  gpu::ViewDesc view;
  view.type = gpu::ImageType::k2DArray;
  view_ = font ? backend.CreateView(font, view) : nullptr;
  gpu::SamplerDesc sampler;
  sampler.mag_filter = sampler.min_filter = gpu::Filter::kLinear;
  sampler.address[0] = sampler.address[1] = sampler.address[2] = gpu::AddressMode::kClampToEdge;
  sampler_ = backend.CreateSampler(sampler);
  screen_ = backend.CreateBlock(16, nullptr, true);
  return pipeline_ && view_ && sampler_ && screen_;
}

void OverlayDraw::Draw(gpu::Backend& backend, gpu::Image* frame, gpu::Format format,
                       gpu::Extent2D size, uint32_t slot, uint32_t slots,
                       const Picture& picture) {
  if (failed_ || picture.runs.empty() || !size.width || !size.height) {
    return;
  }
  if (!made_) {
    made_ = Make(backend, format);
    failed_ = !made_;
    slots_.resize(slots);
    if (failed_) {
      ITC_LOG_ERROR("mods: the options can't be drawn: a shader, texture or buffer wasn't made");
      return;
    }
  }
  const uint64_t vertex_bytes = picture.vertices.size() * sizeof(Picture::Vertex);
  const uint64_t index_at = (vertex_bytes + 15) & ~uint64_t(15);
  // (A multiple of four, for the upload.)
  const uint64_t index_bytes = (picture.indices.size() * sizeof(uint16_t) + 3) & ~uint64_t(3);
  Slot& s = slots_[slot];
  if (s.bytes < index_at + index_bytes) {
    // The slot's last frame is done, so its buffers are free.
    backend.DestroyBuffer(s.staging);
    backend.DestroyBuffer(s.mesh);
    s.bytes = (index_at + index_bytes) * 2;
    s.staging = backend.CreateBuffer({s.bytes, gpu::kBufferCopySource, true});
    s.mesh = backend.CreateBuffer(
        {s.bytes, gpu::kBufferVertex | gpu::kBufferIndex | gpu::kBufferCopyDest, false});
    if (!s.staging || !s.mesh) {
      failed_ = true;
      ITC_LOG_ERROR("mods: the options can't be drawn: no memory for them");
      return;
    }
  }
  uint8_t* to = backend.Mapped(s.staging);
  std::memcpy(to, picture.vertices.data(), vertex_bytes);
  std::memcpy(to + index_at, picture.indices.data(), picture.indices.size() * sizeof(uint16_t));
  backend.UploadBuffer(s.staging, s.mesh, {0, 0, index_at + index_bytes});
  if (screen_size_.width != picture.width || screen_size_.height != picture.height) {
    screen_size_ = {picture.width, picture.height};
    const float values[4] = {2.0f / float(picture.width), 2.0f / float(picture.height), 0.0f, 0.0f};
    backend.UpdateBlock(screen_, values, sizeof(values));
  }
  gpu::TextureSet* set =
      backend.MakeTextureSet(pixel_, gpu::ShaderStage::kPixel, &view_, 1, &sampler_, 1);
  if (!set) {
    return;
  }

  backend.Use(frame, gpu::Usage::kColorTarget);
  gpu::PassTarget color;
  color.image = frame;
  backend.BeginPass(color, {}, {0, 0, size.width, size.height});
  // (The picture was made for the last frame's size: stretched for one frame if that changed.)
  backend.SetViewport({0.0f, 0.0f, float(size.width), float(size.height), 0.0f, 1.0f});
  backend.SetDepthBias(0.0f, 0.0f);
  backend.BindPipeline(pipeline_);
  gpu::Block* const blocks[4] = {screen_, nullptr, nullptr, nullptr};
  backend.BindBlocks(pipeline_, nullptr, set, blocks);
  const uint64_t offset = 0;
  backend.BindVertexBuffers(s.mesh, 1, &offset);
  backend.BindIndexBuffer(s.mesh, index_at, false);
  const bool same = size.width == picture.width && size.height == picture.height;
  for (const Picture::Run& run : picture.runs) {
    backend.SetScissor(same ? gpu::Rect{run.left, run.top, uint32_t(run.right - run.left),
                                        uint32_t(run.bottom - run.top)}
                            : gpu::Rect{0, 0, size.width, size.height});
    backend.DrawIndexed(run.index_count, 1, run.first_index, 0, 0);
  }
  backend.EndPass();
}

}  // namespace native
