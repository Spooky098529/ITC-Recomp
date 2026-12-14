// The D3D11 backend's context calls on a thread of their own: see
// submit_thread.h.

#include "gpu/d3d11/submit_thread.h"

#include <algorithm>
#include <cstring>
#include <new>
#include <type_traits>

#include "debug/profile_samples.h"

namespace gpu::d3d11 {

enum class SubmitThread::Op : uint16_t {
  kBeginFrame,
  kEndFrame,
  kDestroyImage,
  kDestroyBuffer,
  kDestroyView,
  kUploadImage,
  kUploadBuffer,
  kBindResources,
  kBeginPass,
  kEndPass,
  kViewport,
  kScissor,
  kDepthBias,
  kBlendConstants,
  kBindPipeline,
  kBindVertexBuffers,
  kBindIndexBuffer,
  kDraw,
  kDrawIndexed,
  kClearColor,
  kClearDepthStencil,
  kCopyImage,
  kBlitImage,
  kResolveImage,
  kCopyBufferToImage,
  kCopyImageToBuffer,
  kDrawResolve,
  kDrawMovie,
  kApplyGamma,
  kSetDrawId,
};

namespace {

// A chunk is handed to the submit thread once it holds this much (a few
// hundred commands), so the GPU's work starts while the frame is recorded.
constexpr size_t kHandBytes = 16 * 1024;
constexpr size_t kChunkBytes = 64 * 1024;

constexpr size_t Align8(size_t n) { return (n + 7) & ~size_t(7); }

struct NoArgs {};
struct EndFrameArgs {
  Image* shown;
  Extent2D size;
};
template <typename T>
struct One {
  T* object;
};
struct UploadImageArgs {
  Buffer* staging;
  Image* image;
  uint32_t count;  // regions after
};
struct UploadBufferArgs {
  Buffer* staging;
  Buffer* buffer;
  BufferUpload region;
};
struct BindResourcesArgs {
  Pipeline* pipeline;
  TextureSet* vertex;
  TextureSet* pixel;
  Buffer* constants;
  uint32_t offsets[4];
  uint32_t sizes[4];
  bool has_sizes;
  bool has_sources;
  const uint8_t* sources[4];  // in the chunk, or null: the same as the last
};
struct BeginPassArgs {
  PassTarget color, depth;
  Rect area;
};
struct DepthBiasArgs {
  float constant, slope;
};
struct BlendConstantsArgs {
  float constants[4];
};
struct BindVertexBuffersArgs {
  Buffer* buffer;
  uint32_t count;  // offsets after
};
struct BindIndexBufferArgs {
  Buffer* buffer;
  uint64_t offset;
  bool index_32bit;
};
struct DrawArgs {
  uint32_t vertices, instances, first_vertex, first_instance;
};
struct DrawIndexedArgs {
  uint32_t indices, instances, first_index;
  int32_t base_vertex;
  uint32_t first_instance;
};
struct ClearColorArgs {
  Image* image;
  uint32_t bits[4];
};
struct ClearDepthStencilArgs {
  Image* image;
  float depth;
  uint32_t stencil;
  bool clear_depth, clear_stencil;
};
struct CopyArgs {  // CopyImage, ResolveImage
  Image* source;
  Image* dest;
  uint32_t width, height;
};
struct BlitArgs {
  Image* source;
  Rect from;
  Image* dest;
  Rect to;
  Filter filter;
};
struct CopyBufferToImageArgs {
  Buffer* buffer;
  Image* image;
  uint32_t count;  // regions after
};
struct CopyImageToBufferArgs {
  Image* image;
  Buffer* buffer;
  uint64_t offset;
  uint32_t width, height;
};
struct DrawMovieArgs {
  Image* planes[3];
  Image* target;
  Rect area;
};
struct ApplyGammaArgs {
  Image* image;
  Extent2D size;
  uint16_t table[256];
};
struct SetDrawIdArgs {
  uint32_t id;
};

}  // namespace

SubmitThread::SubmitThread(std::unique_ptr<d3d11::Backend> inner) : inner_(std::move(inner)) {}

SubmitThread::~SubmitThread() {
  if (!started_) {
    return;
  }
  Drain();
  {
    std::lock_guard lock(mutex_);
    stop_ = true;
  }
  work_.notify_one();
  thread_.join();
}

bool SubmitThread::Init() {
  if (!inner_->Init()) {
    return false;
  }
  inner_->SetSplit();
  started_ = true;
  thread_ = std::thread([this] { Run(); });
  return true;
}

uint8_t* SubmitThread::Reserve(size_t bytes) {
  if (current_ && (current_->used >= kHandBytes || current_->used + bytes > current_->capacity)) {
    Hand();
  }
  if (!current_) {
    {
      std::lock_guard lock(mutex_);
      for (size_t i = 0; i < free_.size(); i++) {
        if (free_[i]->capacity >= bytes) {
          current_ = free_[i];
          free_.erase(free_.begin() + ptrdiff_t(i));
          break;
        }
      }
    }
    if (!current_) {
      auto chunk = std::make_unique<Chunk>();
      chunk->capacity = std::max(kChunkBytes, bytes);
      chunk->data.reset(new uint8_t[chunk->capacity]);
      current_ = chunk.get();
      std::lock_guard lock(mutex_);
      chunks_.push_back(std::move(chunk));
    }
    current_->used = 0;
  }
  uint8_t* at = current_->data.get() + current_->used;
  current_->used += bytes;
  return at;
}

template <typename T>
T* SubmitThread::Put(Op op, size_t extra, uint8_t** extra_at) {
  static_assert(std::is_trivially_copyable_v<T> && alignof(T) <= 8);
  const size_t payload = Align8(sizeof(T)) + Align8(extra);
  uint8_t* at = Reserve(sizeof(Header) + payload);
  Header* header = new (at) Header{op, 0, uint32_t(payload)};
  (void)header;
  T* args = new (at + sizeof(Header)) T{};
  if (extra_at) {
    *extra_at = at + sizeof(Header) + Align8(sizeof(T));
  }
  return args;
}

void SubmitThread::Hand() {
  if (!current_) {
    return;
  }
  if (!current_->used) {
    return;  // kept for the next commands
  }
  bool wake;
  {
    std::lock_guard lock(mutex_);
    queue_.push_back(current_);
    wake = waiting_;
  }
  current_ = nullptr;
  if (wake) {
    work_.notify_one();
  }
}

void SubmitThread::Drain() {
  Hand();
  std::unique_lock lock(mutex_);
  done_.wait(lock, [&] { return queue_.empty() && !running_; });
}

void SubmitThread::Run() {
  debug::NameCurrentThread("d3d11 submit");
  std::unique_lock lock(mutex_);
  for (;;) {
    while (queue_.empty() && !stop_) {
      waiting_ = true;
      work_.wait(lock);
      waiting_ = false;
    }
    if (queue_.empty()) {
      return;  // stopped
    }
    Chunk* chunk = queue_.front();
    queue_.pop_front();
    running_ = true;
    lock.unlock();
    Execute(*chunk);
    lock.lock();
    running_ = false;
    free_.push_back(chunk);
    done_.notify_all();
  }
}

// The stream region's uploads (the vertex arena's inline vertices, ~100-200
// a frame) are written in one map of the stream buffer for each frame's
// commands in a chunk instead of one call each: before them, as nothing in
// between reads their bytes (each upload's are new to the frame; the frame's
// slot is free once its BeginFrame ran).
void SubmitThread::WriteStream(const uint8_t* p, const uint8_t* end) {
  d3d11::Backend& b = *inner_;
  streamed_.clear();
  streamed_next_ = 0;
  while (p < end) {
    Header header;
    std::memcpy(&header, p, sizeof(header));
    const uint8_t* args = p + sizeof(Header);
    p = args + header.size;
    if (header.op == Op::kBeginFrame || header.op == Op::kEndFrame) {
      break;
    }
    if (header.op == Op::kUploadBuffer) {
      const auto& a = *reinterpret_cast<const UploadBufferArgs*>(args);
      if (b.WriteStream(a.staging, a.buffer, a.region)) {
        streamed_.push_back(args);
      }
    }
  }
  b.EndStreamWrites();
}

void SubmitThread::Execute(const Chunk& chunk) {
  const uint8_t* p = chunk.data.get();
  const uint8_t* const end = p + chunk.used;
  d3d11::Backend& b = *inner_;
  if (b.StructuredBlocks()) {
    PlaceBlocks(p, end);
  }
  WriteStream(p, end);
  while (p < end) {
    Header header;
    std::memcpy(&header, p, sizeof(header));
    const uint8_t* args = p + sizeof(Header);
    p = args + header.size;
#define ITC_ARGS(...) (*reinterpret_cast<const __VA_ARGS__*>(args))
#define ITC_EXTRA(T) (args + Align8(sizeof(T)))
    switch (header.op) {
      case Op::kBeginFrame:
        b.BeginFrame();
        WriteStream(p, end);
        break;
      case Op::kEndFrame: {
        const auto& a = ITC_ARGS(EndFrameArgs);
        b.EndFrame(a.shown, a.size);
        WriteStream(p, end);
        // Counted as each frame ends, for BeginFrame's wait.
        std::lock_guard lock(mutex_);
        frames_done_++;
        done_.notify_all();
        break;
      }
      case Op::kDestroyImage:
        b.DestroyImage(ITC_ARGS(One<Image>).object);
        break;
      case Op::kDestroyBuffer:
        b.DestroyBuffer(ITC_ARGS(One<Buffer>).object);
        break;
      case Op::kDestroyView:
        b.DestroyView(ITC_ARGS(One<View>).object);
        break;
      case Op::kUploadImage: {
        const auto& a = ITC_ARGS(UploadImageArgs);
        b.UploadImage(a.staging, a.image,
                      reinterpret_cast<const ImageUpload*>(ITC_EXTRA(UploadImageArgs)), a.count);
        break;
      }
      case Op::kUploadBuffer: {
        const auto& a = ITC_ARGS(UploadBufferArgs);
        if (streamed_next_ < streamed_.size() && streamed_[streamed_next_] == args) {
          streamed_next_++;  // written already
        } else {
          b.UploadBuffer(a.staging, a.buffer, a.region);
        }
        break;
      }
      case Op::kBindResources: {
        const auto& a = ITC_ARGS(BindResourcesArgs);
        b.BindResources(a.pipeline, a.vertex, a.pixel, a.constants, a.offsets,
                        a.has_sizes ? a.sizes : nullptr, a.has_sources ? a.sources : nullptr);
        break;
      }
      case Op::kBeginPass: {
        const auto& a = ITC_ARGS(BeginPassArgs);
        b.BeginPass(a.color, a.depth, a.area);
        break;
      }
      case Op::kEndPass:
        b.EndPass();
        break;
      case Op::kViewport:
        b.SetViewport(ITC_ARGS(Viewport));
        break;
      case Op::kScissor:
        b.SetScissor(ITC_ARGS(Rect));
        break;
      case Op::kDepthBias: {
        const auto& a = ITC_ARGS(DepthBiasArgs);
        b.SetDepthBias(a.constant, a.slope);
        break;
      }
      case Op::kBlendConstants:
        b.SetBlendConstants(ITC_ARGS(BlendConstantsArgs).constants);
        break;
      case Op::kBindPipeline:
        b.BindPipeline(ITC_ARGS(One<Pipeline>).object);
        break;
      case Op::kBindVertexBuffers: {
        const auto& a = ITC_ARGS(BindVertexBuffersArgs);
        b.BindVertexBuffers(a.buffer, a.count,
                            reinterpret_cast<const uint64_t*>(ITC_EXTRA(BindVertexBuffersArgs)));
        break;
      }
      case Op::kBindIndexBuffer: {
        const auto& a = ITC_ARGS(BindIndexBufferArgs);
        b.BindIndexBuffer(a.buffer, a.offset, a.index_32bit);
        break;
      }
      case Op::kDraw: {
        const auto& a = ITC_ARGS(DrawArgs);
        b.Draw(a.vertices, a.instances, a.first_vertex, a.first_instance);
        break;
      }
      case Op::kDrawIndexed: {
        const auto& a = ITC_ARGS(DrawIndexedArgs);
        b.DrawIndexed(a.indices, a.instances, a.first_index, a.base_vertex, a.first_instance);
        break;
      }
      case Op::kClearColor: {
        const auto& a = ITC_ARGS(ClearColorArgs);
        b.ClearColor(a.image, a.bits);
        break;
      }
      case Op::kClearDepthStencil: {
        const auto& a = ITC_ARGS(ClearDepthStencilArgs);
        b.ClearDepthStencil(a.image, a.depth, a.stencil, a.clear_depth, a.clear_stencil);
        break;
      }
      case Op::kCopyImage: {
        const auto& a = ITC_ARGS(CopyArgs);
        b.CopyImage(a.source, a.dest, a.width, a.height);
        break;
      }
      case Op::kBlitImage: {
        const auto& a = ITC_ARGS(BlitArgs);
        b.BlitImage(a.source, a.from, a.dest, a.to, a.filter);
        break;
      }
      case Op::kResolveImage: {
        const auto& a = ITC_ARGS(CopyArgs);
        b.ResolveImage(a.source, a.dest, a.width, a.height);
        break;
      }
      case Op::kCopyBufferToImage: {
        const auto& a = ITC_ARGS(CopyBufferToImageArgs);
        b.CopyBufferToImage(
            a.buffer, a.image,
            reinterpret_cast<const ImageUpload*>(ITC_EXTRA(CopyBufferToImageArgs)), a.count);
        break;
      }
      case Op::kCopyImageToBuffer: {
        const auto& a = ITC_ARGS(CopyImageToBufferArgs);
        b.CopyImageToBuffer(a.image, a.buffer, a.offset, a.width, a.height);
        break;
      }
      case Op::kDrawResolve:
        b.DrawResolve(ITC_ARGS(ResolveDraw));
        break;
      case Op::kDrawMovie: {
        const auto& a = ITC_ARGS(DrawMovieArgs);
        b.DrawMovie(a.planes, a.target, a.area);
        break;
      }
      case Op::kApplyGamma: {
        const auto& a = ITC_ARGS(ApplyGammaArgs);
        b.ApplyGamma(a.image, a.size, a.table);
        break;
      }
      case Op::kSetDrawId:
        b.SetDrawId(ITC_ARGS(SetDrawIdArgs).id);
        break;
    }
#undef ITC_ARGS
#undef ITC_EXTRA
  }
}

void SubmitThread::PlaceBlocks(const uint8_t* p, const uint8_t* const end) {
  blocks_.clear();
  block_bases_.clear();
  uint32_t at[4];
  for (int i = 0; i < 4; i++) {
    at[i] = uint32_t(blocks_.size() / 16);
    blocks_.insert(blocks_.end(), last_blocks_[i].begin(), last_blocks_[i].end());
  }
  while (p < end) {
    Header header;
    std::memcpy(&header, p, sizeof(header));
    const uint8_t* args = p + sizeof(Header);
    p = args + header.size;
    if (header.op == Op::kDraw || header.op == Op::kDrawIndexed) {
      block_bases_.insert(block_bases_.end(), at, at + 4);
      continue;
    }
    if (header.op != Op::kBindResources) {
      continue;
    }
    const auto& a = *reinterpret_cast<const BindResourcesArgs*>(args);
    const BufferObject& c = d3d11::Backend::Object(a.constants);
    for (int i = 0; i < 4; i++) {
      if (!c.ranges[i] || a.offsets[i] >= c.desc.size) {
        continue;
      }
      // As the backend copies a block (BindBlocksWithoutOffsets).
      const uint8_t* source = a.has_sources ? a.sources[i] : c.memory.get() + a.offsets[i];
      if (!source) {
        continue;  // the same as the slot's last
      }
      const uint32_t written = a.has_sizes ? std::min(a.sizes[i], c.ranges[i]) : c.ranges[i];
      const uint32_t size =
          uint32_t(std::min<uint64_t>((written + 15) & ~15u, c.desc.size - a.offsets[i]));
      at[i] = uint32_t(blocks_.size() / 16);
      blocks_.insert(blocks_.end(), source, source + size);
      last_blocks_[i].assign(source, source + size);
    }
  }
  inner_->PlaceBlocks(blocks_.data(), blocks_.size(), block_bases_.data(),
                      uint32_t(block_bases_.size() / 4));
}

uint32_t SubmitThread::BeginFrame() {
  const uint64_t frame = frames_begun_++;
  const uint32_t slots = inner_->FramesInFlight();
  // The slot's last frame (frame - slots) run on the submit thread.
  if (frame >= slots) {
    std::unique_lock lock(mutex_);
    done_.wait(lock, [&] { return frames_done_ + slots > frame; });
  }
  const uint32_t slot = uint32_t(frame % slots);
  inner_->BeginRecording(slot);
  for (HeldBlock& held : held_) {
    held = {};
  }
  Put<NoArgs>(Op::kBeginFrame);
  return slot;
}

bool SubmitThread::EndFrame(Image* shown, Extent2D size) {
  *Put<EndFrameArgs>(Op::kEndFrame) = {shown, size};
  Hand();
  // Shown or not is known on the submit thread only (a failed present is
  // logged there).
  return true;
}

void SubmitThread::WaitIdle() {
  Drain();
  inner_->WaitIdle();
}

Image* SubmitThread::CreateImage(const ImageDesc& desc, const void* initial) {
  if (initial) {
    Drain();  // its texels go through the context
  }
  return inner_->CreateImage(desc, initial);
}

void SubmitThread::DestroyImage(Image* image) {
  Put<One<Image>>(Op::kDestroyImage)->object = image;
}

void SubmitThread::DestroyBuffer(Buffer* buffer) {
  Put<One<Buffer>>(Op::kDestroyBuffer)->object = buffer;
}

void SubmitThread::DestroyView(View* view) {
  Put<One<View>>(Op::kDestroyView)->object = view;
}

void SubmitThread::UploadImage(Buffer* staging, Image* image, const ImageUpload* regions,
                               uint32_t count) {
  uint8_t* extra = nullptr;
  *Put<UploadImageArgs>(Op::kUploadImage, sizeof(ImageUpload) * count, &extra) = {staging, image,
                                                                                  count};
  std::memcpy(extra, regions, sizeof(ImageUpload) * count);
}

void SubmitThread::UploadBuffer(Buffer* staging, Buffer* buffer, const BufferUpload& region) {
  *Put<UploadBufferArgs>(Op::kUploadBuffer) = {staging, buffer, region};
}

void SubmitThread::BindResources(Pipeline* pipeline, TextureSet* vertex, TextureSet* pixel,
                                 Buffer* constants, const uint32_t offsets[4],
                                 const uint32_t sizes[4], const uint8_t* const sources[4]) {
  // The constant blocks given by their bytes (Windows 7's path): copied, as
  // their bytes are the renderer's for this draw only. Each block's bytes as
  // the backend copies them (BindBlocksWithoutOffsets); one the same as its
  // last (the same buffer, offset and size this frame) is left out, as the
  // backend keeps it.
  const bool copied = sources && inner_->CopiesConstantsAtBind();
  uint32_t copy_sizes[4] = {};
  size_t extra = 0;
  if (copied) {
    const BufferObject& c = d3d11::Backend::Object(constants);
    const uint64_t total = c.desc.size;
    for (int i = 0; i < 4; i++) {
      if (!c.ranges[i] || offsets[i] >= total) {
        continue;
      }
      const uint32_t written = sizes ? std::min(sizes[i], c.ranges[i]) : c.ranges[i];
      const uint32_t size =
          uint32_t(std::min<uint64_t>((written + 15) & ~15u, total - offsets[i]));
      HeldBlock& held = held_[i];
      if (held.buffer == constants && held.offset == offsets[i] && held.size == size) {
        continue;
      }
      held = {constants, offsets[i], size};
      copy_sizes[i] = size;
      extra += Align8(size);
    }
  }
  uint8_t* bytes = nullptr;
  BindResourcesArgs* a = Put<BindResourcesArgs>(Op::kBindResources, extra, &bytes);
  a->pipeline = pipeline;
  a->vertex = vertex;
  a->pixel = pixel;
  a->constants = constants;
  std::copy(offsets, offsets + 4, a->offsets);
  a->has_sizes = sizes != nullptr;
  if (sizes) {
    std::copy(sizes, sizes + 4, a->sizes);
  }
  a->has_sources = copied;
  for (int i = 0; i < 4; i++) {
    a->sources[i] = nullptr;
    if (copy_sizes[i]) {
      std::memcpy(bytes, sources[i], copy_sizes[i]);
      a->sources[i] = bytes;
      bytes += Align8(copy_sizes[i]);
    }
  }
}

void SubmitThread::BeginPass(const PassTarget& color, const PassTarget& depth, const Rect& area) {
  *Put<BeginPassArgs>(Op::kBeginPass) = {color, depth, area};
}

void SubmitThread::EndPass() { Put<NoArgs>(Op::kEndPass); }

void SubmitThread::SetViewport(const Viewport& viewport) {
  *Put<Viewport>(Op::kViewport) = viewport;
}

void SubmitThread::SetScissor(const Rect& scissor) { *Put<Rect>(Op::kScissor) = scissor; }

void SubmitThread::SetDepthBias(float constant, float slope) {
  *Put<DepthBiasArgs>(Op::kDepthBias) = {constant, slope};
}

void SubmitThread::SetBlendConstants(const float constants[4]) {
  BlendConstantsArgs* a = Put<BlendConstantsArgs>(Op::kBlendConstants);
  std::copy(constants, constants + 4, a->constants);
}

void SubmitThread::BindPipeline(Pipeline* pipeline) {
  Put<One<Pipeline>>(Op::kBindPipeline)->object = pipeline;
}

void SubmitThread::BindVertexBuffers(Buffer* buffer, uint32_t count, const uint64_t* offsets) {
  uint8_t* extra = nullptr;
  *Put<BindVertexBuffersArgs>(Op::kBindVertexBuffers, sizeof(uint64_t) * count, &extra) = {
      buffer, count};
  std::memcpy(extra, offsets, sizeof(uint64_t) * count);
}

void SubmitThread::BindIndexBuffer(Buffer* buffer, uint64_t offset, bool index_32bit) {
  *Put<BindIndexBufferArgs>(Op::kBindIndexBuffer) = {buffer, offset, index_32bit};
}

void SubmitThread::Draw(uint32_t vertices, uint32_t instances, uint32_t first_vertex,
                        uint32_t first_instance) {
  *Put<DrawArgs>(Op::kDraw) = {vertices, instances, first_vertex, first_instance};
}

void SubmitThread::DrawIndexed(uint32_t indices, uint32_t instances, uint32_t first_index,
                               int32_t base_vertex, uint32_t first_instance) {
  *Put<DrawIndexedArgs>(Op::kDrawIndexed) = {indices, instances, first_index, base_vertex,
                                             first_instance};
}

void SubmitThread::ClearColor(Image* image, const uint32_t bits[4]) {
  ClearColorArgs* a = Put<ClearColorArgs>(Op::kClearColor);
  a->image = image;
  std::copy(bits, bits + 4, a->bits);
}

void SubmitThread::ClearDepthStencil(Image* image, float depth, uint32_t stencil,
                                     bool clear_depth, bool clear_stencil) {
  *Put<ClearDepthStencilArgs>(Op::kClearDepthStencil) = {image, depth, stencil, clear_depth,
                                                         clear_stencil};
}

void SubmitThread::CopyImage(Image* source, Image* dest, uint32_t width, uint32_t height) {
  *Put<CopyArgs>(Op::kCopyImage) = {source, dest, width, height};
}

void SubmitThread::BlitImage(Image* source, const Rect& from, Image* dest, const Rect& to,
                             Filter filter) {
  *Put<BlitArgs>(Op::kBlitImage) = {source, from, dest, to, filter};
}

void SubmitThread::ResolveImage(Image* source, Image* dest, uint32_t width, uint32_t height) {
  *Put<CopyArgs>(Op::kResolveImage) = {source, dest, width, height};
}

void SubmitThread::CopyBufferToImage(Buffer* buffer, Image* image, const ImageUpload* regions,
                                     uint32_t count) {
  uint8_t* extra = nullptr;
  *Put<CopyBufferToImageArgs>(Op::kCopyBufferToImage, sizeof(ImageUpload) * count, &extra) = {
      buffer, image, count};
  std::memcpy(extra, regions, sizeof(ImageUpload) * count);
}

void SubmitThread::CopyImageToBuffer(Image* image, Buffer* buffer, uint64_t offset,
                                     uint32_t width, uint32_t height) {
  *Put<CopyImageToBufferArgs>(Op::kCopyImageToBuffer) = {image, buffer, offset, width, height};
}

// The bool calls answer from what the backend checks first (their objects'
// views, fixed when made); their draws run later.
bool SubmitThread::DrawResolve(const ResolveDraw& draw) {
  if (!d3d11::Backend::Object(draw.source).srv_2d || !d3d11::Backend::Object(draw.dest).rtv) {
    return false;
  }
  *Put<ResolveDraw>(Op::kDrawResolve) = draw;
  return true;
}

bool SubmitThread::DrawMovie(Image* const planes[3], Image* target, const Rect& area) {
  if (!d3d11::Backend::Object(target).rtv) {
    return false;
  }
  DrawMovieArgs* a = Put<DrawMovieArgs>(Op::kDrawMovie);
  std::copy(planes, planes + 3, a->planes);
  a->target = target;
  a->area = area;
  return true;
}

bool SubmitThread::ApplyGamma(Image* image, Extent2D size, const uint16_t table[256]) {
  if (!d3d11::Backend::Object(image).uav) {
    return false;
  }
  ApplyGammaArgs* a = Put<ApplyGammaArgs>(Op::kApplyGamma);
  a->image = image;
  a->size = size;
  std::copy(table, table + 256, a->table);
  return true;
}

void SubmitThread::SetDrawId(uint32_t id) { Put<SetDrawIdArgs>(Op::kSetDrawId)->id = id; }

}  // namespace gpu::d3d11
