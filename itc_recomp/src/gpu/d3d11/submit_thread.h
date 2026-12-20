// The D3D11 backend with its context's calls on a thread of their own
// (--d3d11_submit_thread, docs/archived_docs/windows.md, round thirteen): the render thread
// records a frame's calls (state, constants, draws, passes, copies, uploads,
// the present) into chunks handed to the submit thread, which makes them on
// the D3D11 backend (d3d11/backend.h) in order. On an Athlon II X4 the D3D11
// calls (the backend's own work, the runtime's and the driver's) were about a
// quarter of the render thread, the limit.
//
// What answers at once stays on the render thread: objects made (the device
// is free-threaded; the context isn't touched), pipelines, texture sets
// (BeginRecording gives them the recorded frame's slot), descriptions. A call
// needing the context there (WaitIdle, an image made with its texels) waits
// for the submit thread to finish what's queued first. The render thread
// starts frame N once the submit thread is done with frame N - 2: the slots'
// memory (the constant rings, the staging buffers) is then free, as when the
// GPU is done with a frame. Objects destroyed are destroyed in order on the
// submit thread. Constant blocks given by their bytes (Windows 7's path,
// CopiesConstantsAtBind) are copied into the recording.

#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "gpu/d3d11/backend.h"

namespace gpu::d3d11 {

class SubmitThread final : public gpu::Backend {
 public:
  explicit SubmitThread(std::unique_ptr<d3d11::Backend> inner);
  ~SubmitThread() override;

  SDL_WindowFlags WindowFlags() const override { return inner_->WindowFlags(); }
  std::string AttachWindow(SDL_Window* window) override { return inner_->AttachWindow(window); }
  bool TakeDisplayMode(uint32_t width, uint32_t height, uint32_t refresh_numerator,
                       uint32_t refresh_denominator) override {
    return inner_->TakeDisplayMode(width, height, refresh_numerator, refresh_denominator);
  }
  bool Init() override;
  void OpenDiskCache(const std::filesystem::path& directory) override {
    inner_->OpenDiskCache(directory);
  }
  Extent2D OutputSize() const override { return inner_->OutputSize(); }
  void WindowResized() override { inner_->WindowResized(); }
  uint32_t BeginFrame() override;
  bool EndFrame(Image* shown, Extent2D size) override;
  void WaitIdle() override;
  uint32_t ConstantsAlignment() const override { return inner_->ConstantsAlignment(); }
  bool CopiesConstantsAtBind() const override { return inner_->CopiesConstantsAtBind(); }
  // (Before any frame is recorded.)
  void SetStreamRegion(Buffer* buffer, uint64_t start, uint64_t slot_bytes,
                       uint32_t slots) override {
    inner_->SetStreamRegion(buffer, start, slot_bytes, slots);
  }
  bool CanFilter(Format format) const override { return inner_->CanFilter(format); }
  uint32_t MaxSamples(Format format, uint32_t wanted) const override {
    return inner_->MaxSamples(format, wanted);
  }
  uint32_t MaxImageSize() const override { return inner_->MaxImageSize(); }
  uint32_t MaxArrayLayers() const override { return inner_->MaxArrayLayers(); }
  Sampler* CreateSampler(const SamplerDesc& desc) override { return inner_->CreateSampler(desc); }
  Image* CreateImage(const ImageDesc& desc, const void* initial = nullptr) override;
  void DestroyImage(Image* image) override;
  const ImageDesc& Describe(const Image* image) const override { return inner_->Describe(image); }
  uint64_t MemorySize(const Image* image) const override { return inner_->MemorySize(image); }
  void Use(Image*, Usage) override {}
  Buffer* CreateBuffer(const BufferDesc& desc) override { return inner_->CreateBuffer(desc); }
  void DestroyBuffer(Buffer* buffer) override;
  uint8_t* Mapped(Buffer* buffer) override { return inner_->Mapped(buffer); }
  uint64_t MemorySize(const Buffer* buffer) const override { return inner_->MemorySize(buffer); }
  void UploadImage(Buffer* staging, Image* image, const ImageUpload* regions,
                   uint32_t count) override;
  void UploadBuffer(Buffer* staging, Buffer* buffer, const BufferUpload& region) override;
  Shader* CreateShader(const ShaderDesc& desc) override { return inner_->CreateShader(desc); }
  Pipeline* GetPipeline(const PipelineDesc& desc, bool* made = nullptr) override {
    return inner_->GetPipeline(desc, made);
  }
  TextureSet* MakeTextureSet(Shader* shader, ShaderStage stage, View* const* views,
                             uint32_t view_count, Sampler* const* samplers, uint32_t sampler_count,
                             bool* found = nullptr) override {
    return inner_->MakeTextureSet(shader, stage, views, view_count, samplers, sampler_count,
                                  found);
  }
  bool DescribeConstants(Buffer* buffer, const uint32_t ranges[4]) override {
    return inner_->DescribeConstants(buffer, ranges);
  }
  const void* ResourceLayout(Pipeline* pipeline) const override {
    return inner_->ResourceLayout(pipeline);
  }
  // Blocks: made on the device (thread safe) at once; updates (their bytes
  // copied), destroys and binds in order on the submit thread.
  Block* CreateBlock(uint32_t size, const void* initial, bool changes) override {
    return inner_->CreateBlock(size, initial, changes);
  }
  void UpdateBlock(Block* block, const void* data, uint32_t size) override;
  void DestroyBlock(Block* block) override;
  void BindBlocks(Pipeline* pipeline, TextureSet* vertex, TextureSet* pixel,
                  Block* const blocks[4]) override;
  void BindResources(Pipeline* pipeline, TextureSet* vertex, TextureSet* pixel, Buffer* constants,
                     const uint32_t offsets[4], const uint32_t sizes[4],
                     const uint8_t* const sources[4]) override;
  void BeginPass(const PassTarget& color, const PassTarget& depth, const Rect& area) override;
  void EndPass() override;
  void SetViewport(const Viewport& viewport) override;
  void SetScissor(const Rect& scissor) override;
  void SetDepthBias(float constant, float slope) override;
  void SetBlendConstants(const float constants[4]) override;
  void BindPipeline(Pipeline* pipeline) override;
  void BindVertexBuffers(Buffer* buffer, uint32_t count, const uint64_t* offsets) override;
  void BindIndexBuffer(Buffer* buffer, uint64_t offset, bool index_32bit) override;
  void Draw(uint32_t vertices, uint32_t instances, uint32_t first_vertex,
            uint32_t first_instance) override;
  void DrawIndexed(uint32_t indices, uint32_t instances, uint32_t first_index, int32_t base_vertex,
                   uint32_t first_instance) override;
  void ClearColor(Image* image, const uint32_t bits[4]) override;
  void ClearDepthStencil(Image* image, float depth, uint32_t stencil, bool clear_depth,
                         bool clear_stencil) override;
  void CopyImage(Image* source, Image* dest, uint32_t width, uint32_t height) override;
  void CopyImageLayer(Image* source, uint32_t source_layer, Image* dest, uint32_t dest_layer,
                      uint32_t levels) override;
  void BlitImage(Image* source, const Rect& from, Image* dest, const Rect& to,
                 Filter filter) override;
  void ResolveImage(Image* source, Image* dest, uint32_t width, uint32_t height) override;
  void CopyBufferToImage(Buffer* buffer, Image* image, const ImageUpload* regions,
                         uint32_t count) override;
  void CopyImageToBuffer(Image* image, Buffer* buffer, uint64_t offset, uint32_t width,
                         uint32_t height) override;
  View* CreateView(Image* image, const ViewDesc& desc) override {
    return inner_->CreateView(image, desc);
  }
  void DestroyView(View* view) override;
  bool DrawResolve(const ResolveDraw& draw) override;
  bool DrawMovie(Image* const planes[3], Image* target, const Rect& area) override;
  bool ApplyGamma(Image* image, Extent2D size, const uint16_t table[256]) override;
  Pipeline* GetIdPipeline(const PipelineDesc& desc) override {
    return inner_->GetIdPipeline(desc);
  }
  void SetDrawId(uint32_t id) override;

  enum class Op : uint16_t;

 private:
  std::chrono::steady_clock::time_point cost_start_{};  // --log_frame_costs
  std::chrono::steady_clock::duration cost_wait_{};
  // A piece of the recording: commands one after another, each a header and
  // its payload (8-byte aligned), with the bytes they point to after them.
  struct Chunk {
    std::unique_ptr<uint8_t[]> data;
    size_t capacity = 0, used = 0;
  };
  struct Header {
    Op op;
    uint16_t pad = 0;
    uint32_t size;  // the payload's, rounded up to 8
  };

  // Room for a command's payload (`T`) and `extra` bytes after it, both
  // 8-byte aligned; the extra bytes' place in `*extra_at`.
  template <typename T>
  T* Put(Op op, size_t extra = 0, uint8_t** extra_at = nullptr) {
    return PutIn<T>(current_, op, extra, extra_at);
  }
  // Into `into` (current_, or uploads_ for a frame's image uploads).
  template <typename T>
  T* PutIn(Chunk*& into, Op op, size_t extra = 0, uint8_t** extra_at = nullptr);
  uint8_t* Reserve(size_t bytes, Chunk*& into);
  // The current chunk to the submit thread; in a frame, held until the
  // frame's end (Release).
  void Hand();
  // The frame's held chunks to the submit thread, its image uploads first.
  void Release();
  void Drain();         // until the submit thread has run everything recorded
  void Run();           // the submit thread
  void Execute(const Chunk& chunk);
  // A frame's uploads to the stream region in a chunk, from `from` to the
  // next BeginFrame or EndFrame, written in one map before its commands run; the ones
  // written kept in `streamed_` (their payloads, in order) for Execute to skip.
  void WriteStream(const uint8_t* from, const uint8_t* end);
  std::vector<const void*> streamed_;
  size_t streamed_next_ = 0;

  std::unique_ptr<d3d11::Backend> inner_;
  std::thread thread_;
  std::mutex mutex_;
  std::condition_variable work_;  // the submit thread: a chunk, or stop
  std::condition_variable done_;  // the render thread: a frame or everything done
  std::deque<Chunk*> queue_;      // handed, not yet run
  std::vector<std::unique_ptr<Chunk>> chunks_;  // every chunk made
  std::vector<Chunk*> free_;      // run, ready to fill again
  bool running_ = false;          // the submit thread runs a chunk
  bool waiting_ = false;          // the submit thread waits for work
  bool stop_ = false;
  uint64_t frames_done_ = 0;      // frames whose EndFrame the submit thread ran
  // The render thread's.
  Chunk* current_ = nullptr;
  // A frame's commands are held until its end, its image uploads recorded
  // apart and run first (the interface's order: uploads before the frame's
  // commands, as Vulkan's): an upload between the draws that sample its
  // image makes the driver keep the image's earlier contents for them (the
  // merged draws' material tables, ~90 a frame, kept the Athlon's NVIDIA
  // driver's worker threads busy; docs/archived_docs/scenery-batches.md).
  bool holding_ = false;
  std::vector<Chunk*> held_chunks_;
  Chunk* uploads_ = nullptr;
  std::vector<Chunk*> upload_chunks_;
  uint64_t frames_begun_ = 0;
  bool started_ = false;
  // Constant blocks copied (CopiesConstantsAtBind): each block's last, as
  // the backend keeps it (BindBlocksWithoutOffsets), so repeats aren't
  // copied again; cleared at each frame's start.
  struct HeldBlock {
    const Buffer* buffer = nullptr;
    uint32_t offset = 0, size = 0;
  };
  HeldBlock held_[4];
};

}  // namespace gpu::d3d11
