// The tick replay (docs/tick-replay.md, "What is kept per frame"): a frame's
// backend calls kept, so the render thread can draw the tick's in-between
// frames from them without the game's Draw step or our replay.
//
// KeepingBackend sits between the renderer (Passes, the vertex arena, the
// texture cache) and the backend (Vulkan, or the D3D11 submit thread). It
// forwards every call; on a frame it's asked to keep, it also records the
// frame's calls from BeginFrame to EndFrame: passes, state, texture sets (by
// their views and samplers), constant blocks (their bytes, and the registers
// interpolation blended in them, as patches), inline vertices (their bytes),
// draws, clears, copies, resolves and the present. Uploads that last
// (textures, the arena's models) aren't kept: their data stays in device
// memory. Render thread.
//
// --tick_replay=check keeps each tick's frame and, on each render-only frame
// after it, compares what the kept frame would give at that frame's amount
// with what the replay made, logging every 5 s.

#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "debug/constant_churn.h"
#include "gpu/backend.h"

namespace interpolation {
class KeptSources;
}

namespace native {

class Passes;

// A constant block's register filled by an interpolation source (1-based,
// interpolation::BlendState_EvaluateKeptSources' index + 1), at `offset`
// bytes into the block.
struct KeptPatch {
  uint32_t offset;
  uint32_t source;
};
// A patch's source for a register not written in the frame before the
// block was placed (diagnostics: it holds what an earlier frame left).
constexpr uint32_t kKeptLeftover = UINT32_MAX;

struct KeptFrame;

class KeepingBackend final : public gpu::Backend {
 public:
  explicit KeepingBackend(std::unique_ptr<gpu::Backend> inner);
  ~KeepingBackend() override;

  // What the coming frame is kept as: not at all, as the tick's frame, or as
  // a frame to compare with the tick's (--tick_replay=check).
  enum class Keep { kNone, kTick, kCandidate };
  // Before the frame's first call (at the replay's start): `amount` and
  // `tick` the frame's (interpolation's).
  void PrepareFrame(Keep keep, float amount, uint64_t tick);
  bool keeping() const { return recording_ != nullptr; }
  // A number for the recording under way (0: none).
  uint64_t recording_serial() const;
  // Calls left out of the frame being kept while paused (a dump's copies).
  void PauseRecording(bool pause) {
    if (pause) {
      paused_ = std::exchange(recording_, nullptr);
    } else if (paused_) {
      recording_ = std::exchange(paused_, nullptr);
    }
  }
  // The arena's inline vertices: its buffer, where slot 0's part starts and
  // each slot's size.
  void SetInlineRegion(gpu::Buffer* arena, uint64_t start, uint64_t slot_bytes);
  // Passes, while keeping: a constant block placed at `offset` in `buffer`
  // holds interpolation's blends at `patches`.
  void NotePatches(gpu::Buffer* buffer, uint32_t offset, std::span<const KeptPatch> patches);
  // Passes, while keeping, just before BindResources: the four blocks'
  // bytes as placed (the ring itself may be slow to read back).
  void NoteBlockBytes(const uint8_t* const bytes[4]);
  // Our own draws (scene_draws.cpp), while keeping: a block of theirs whose
  // `size` bytes are `bytes` in this frame, with interpolation's blends at
  // `patches` (offsets into it): an in-between frame rewrites it so patched
  // before drawing. The first note of a block in a frame counts.
  void NoteOwnBlock(gpu::Block* block, const void* bytes, uint32_t size,
                    std::span<const KeptPatch> patches);
  // After the frame's EndFrame: the tick's frame takes its interpolation
  // sources, a candidate is compared with it.
  void FinishFrame(std::shared_ptr<const interpolation::KeptSources> sources);

  // --tick_replay=on: whether the last tick's frame can be drawn again, its
  // amount and tick.
  bool CanDrawKept() const;
  float kept_amount() const;
  uint64_t kept_tick() const;
  // An in-between frame: the kept frame drawn again at `amount` in a frame
  // slot of its own, from BeginFrame to EndFrame (the present). Returns
  // whether it was presented.
  // dump: the shown image's dump name (Passes::DumpShown), or empty.
  bool DrawKept(Passes& passes, float amount, const std::string& dump = {});

  // gpu::Backend, forwarded.
  SDL_WindowFlags WindowFlags() const override { return inner_->WindowFlags(); }
  std::string AttachWindow(SDL_Window* window) override { return inner_->AttachWindow(window); }
  bool Init() override { return inner_->Init(); }
  void OpenDiskCache(const std::filesystem::path& directory) override {
    inner_->OpenDiskCache(directory);
  }
  gpu::Extent2D OutputSize() const override { return inner_->OutputSize(); }
  void WindowResized() override { inner_->WindowResized(); }
  uint32_t BeginFrame() override;
  bool EndFrame(gpu::Image* shown, gpu::Extent2D size) override;
  void WaitIdle() override { inner_->WaitIdle(); }
  uint32_t ConstantsAlignment() const override { return inner_->ConstantsAlignment(); }
  bool CopiesConstantsAtBind() const override { return inner_->CopiesConstantsAtBind(); }
  void SetStreamRegion(gpu::Buffer* buffer, uint64_t start, uint64_t slot_bytes,
                       uint32_t slots) override {
    inner_->SetStreamRegion(buffer, start, slot_bytes, slots);
  }
  bool CanFilter(gpu::Format format) const override { return inner_->CanFilter(format); }
  uint32_t MaxSamples(gpu::Format format, uint32_t wanted) const override {
    return inner_->MaxSamples(format, wanted);
  }
  gpu::Sampler* CreateSampler(const gpu::SamplerDesc& desc) override {
    return inner_->CreateSampler(desc);
  }
  gpu::Image* CreateImage(const gpu::ImageDesc& desc, const void* initial = nullptr) override {
    return inner_->CreateImage(desc, initial);
  }
  void DestroyImage(gpu::Image* image) override;
  const gpu::ImageDesc& Describe(const gpu::Image* image) const override {
    return inner_->Describe(image);
  }
  uint64_t MemorySize(const gpu::Image* image) const override { return inner_->MemorySize(image); }
  void Use(gpu::Image* image, gpu::Usage usage) override;
  gpu::Buffer* CreateBuffer(const gpu::BufferDesc& desc) override {
    return inner_->CreateBuffer(desc);
  }
  void DestroyBuffer(gpu::Buffer* buffer) override;
  uint8_t* Mapped(gpu::Buffer* buffer) override { return inner_->Mapped(buffer); }
  uint64_t MemorySize(const gpu::Buffer* buffer) const override {
    return inner_->MemorySize(buffer);
  }
  void UploadImage(gpu::Buffer* staging, gpu::Image* image, const gpu::ImageUpload* regions,
                   uint32_t count) override;
  void UploadBuffer(gpu::Buffer* staging, gpu::Buffer* buffer,
                    const gpu::BufferUpload& region) override;
  gpu::Shader* CreateShader(const gpu::ShaderDesc& desc) override {
    return inner_->CreateShader(desc);
  }
  gpu::Pipeline* GetPipeline(const gpu::PipelineDesc& desc, bool* made = nullptr) override {
    gpu::Pipeline* pipeline = inner_->GetPipeline(desc, made);
    debug::ConstantChurn_Pipeline(pipeline, desc.vertex, desc.pixel);
    return pipeline;
  }
  gpu::TextureSet* MakeTextureSet(gpu::Shader* shader, gpu::ShaderStage stage,
                                  gpu::View* const* views, uint32_t view_count,
                                  gpu::Sampler* const* samplers, uint32_t sampler_count,
                                  bool* found = nullptr) override;
  uint64_t TextureSetGeneration() const override { return inner_->TextureSetGeneration(); }
  // Passes, while keeping: a set MakeTextureSet made in an earlier frame
  // (TextureSetGeneration), bound again in this one, and what it holds.
  void NoteTextureSet(gpu::TextureSet* set, gpu::Shader* shader, gpu::ShaderStage stage,
                      gpu::View* const* views, uint32_t view_count,
                      gpu::Sampler* const* samplers, uint32_t sampler_count);
  bool DescribeConstants(gpu::Buffer* buffer, const uint32_t ranges[4]) override;
  const void* ResourceLayout(gpu::Pipeline* pipeline) const override {
    return inner_->ResourceLayout(pipeline);
  }
  void BindResources(gpu::Pipeline* pipeline, gpu::TextureSet* vertex, gpu::TextureSet* pixel,
                     gpu::Buffer* constants, const uint32_t offsets[4], const uint32_t sizes[4],
                     const uint8_t* const sources[4]) override;
  // Blocks last (like uploads): only their binds are kept, by block (an
  // in-between frame binds them as they are then).
  gpu::Block* CreateBlock(uint32_t size, const void* initial, bool changes) override {
    return inner_->CreateBlock(size, initial, changes);
  }
  void UpdateBlock(gpu::Block* block, const void* data, uint32_t size) override {
    inner_->UpdateBlock(block, data, size);
  }
  void DestroyBlock(gpu::Block* block) override { inner_->DestroyBlock(block); }
  void BindBlocks(gpu::Pipeline* pipeline, gpu::TextureSet* vertex, gpu::TextureSet* pixel,
                  gpu::Block* const blocks[4]) override;
  void BeginPass(const gpu::PassTarget& color, const gpu::PassTarget& depth,
                 const gpu::Rect& area) override;
  void EndPass() override;
  void SetViewport(const gpu::Viewport& viewport) override;
  void SetScissor(const gpu::Rect& scissor) override;
  void SetDepthBias(float constant, float slope) override;
  void SetBlendConstants(const float constants[4]) override;
  void BindPipeline(gpu::Pipeline* pipeline) override;
  void BindVertexBuffers(gpu::Buffer* buffer, uint32_t count, const uint64_t* offsets) override;
  void BindIndexBuffer(gpu::Buffer* buffer, uint64_t offset, bool index_32bit) override;
  void Draw(uint32_t vertices, uint32_t instances, uint32_t first_vertex,
            uint32_t first_instance) override;
  void DrawIndexed(uint32_t indices, uint32_t instances, uint32_t first_index,
                   int32_t base_vertex, uint32_t first_instance) override;
  void ClearColor(gpu::Image* image, const uint32_t bits[4]) override;
  void ClearDepthStencil(gpu::Image* image, float depth, uint32_t stencil, bool clear_depth,
                         bool clear_stencil) override;
  void CopyImage(gpu::Image* source, gpu::Image* dest, uint32_t width, uint32_t height) override;
  void CopyImageLayer(gpu::Image* source, uint32_t source_layer, gpu::Image* dest,
                      uint32_t dest_layer, uint32_t levels) override;
  void BlitImage(gpu::Image* source, const gpu::Rect& from, gpu::Image* dest, const gpu::Rect& to,
                 gpu::Filter filter) override;
  void ResolveImage(gpu::Image* source, gpu::Image* dest, uint32_t width,
                    uint32_t height) override;
  void CopyBufferToImage(gpu::Buffer* buffer, gpu::Image* image, const gpu::ImageUpload* regions,
                         uint32_t count) override;
  void CopyImageToBuffer(gpu::Image* image, gpu::Buffer* buffer, uint64_t offset, uint32_t width,
                         uint32_t height) override;
  gpu::View* CreateView(gpu::Image* image, const gpu::ViewDesc& desc) override {
    return inner_->CreateView(image, desc);
  }
  void DestroyView(gpu::View* view) override;
  bool DrawResolve(const gpu::ResolveDraw& draw) override;
  bool DrawMovie(gpu::Image* const planes[3], gpu::Image* target, const gpu::Rect& area) override;
  bool ApplyGamma(gpu::Image* image, gpu::Extent2D size, const uint16_t table[256]) override;
  gpu::Pipeline* GetIdPipeline(const gpu::PipelineDesc& desc) override {
    return inner_->GetIdPipeline(desc);
  }
  void SetDrawId(uint32_t id) override;

 private:
  struct Check;
  void NotKept(const char* why);
  void Compare(const KeptFrame& tick, const KeptFrame& frame);

  std::unique_ptr<gpu::Backend> inner_;
  Keep next_ = Keep::kNone;
  float next_amount_ = 1;
  uint64_t next_tick_ = 0;
  KeptFrame* recording_ = nullptr;  // tick_ or candidate_, while recording
  KeptFrame* paused_ = nullptr;
  std::unique_ptr<KeptFrame> tick_, candidate_;
  gpu::Buffer* arena_ = nullptr;
  uint64_t inline_start_ = 0, inline_slot_bytes_ = 0;
  std::unordered_map<const gpu::Buffer*, std::array<uint32_t, 4>> constant_ranges_;
  const uint8_t* block_bytes_[4] = {};
  bool have_block_bytes_ = false;
  std::unique_ptr<Check> check_;
  // DrawKept's sets by the kept frame's, per frame slot: for the recording
  // `serial` while the backend's TextureSetGeneration is `generation`.
  struct MadeSets {
    uint64_t serial = 0, generation = 0;
    std::vector<gpu::TextureSet*> sets;
  };
  std::vector<MadeSets> made_sets_;
  uint64_t recordings_ = 0;  // KeptFrame::serial's last
  // BindResources' last texture sets and constant blocks and their indices
  // in the recording `serial`.
  struct LastBind {
    uint64_t serial = 0;
    const gpu::TextureSet* sets[2] = {};
    uint32_t set_indices[2] = {};
    const gpu::Buffer* blocks[4] = {};
    uint32_t block_offsets[4] = {}, block_indices[4] = {};
  };
  LastBind last_bind_;
  struct Placed {
    gpu::Buffer* buffer;
    uint32_t offset;
    uint8_t* data;            // in the ring, or null: the bytes are elsewhere
    const uint8_t* kept;      // or the kept frame's own (unpatched, bytes given at bind)
    uint32_t scratch_at;      // or patched_ at this (UINT32_MAX: not there)
  };
  std::vector<Placed> placed_;
  // Where patched blocks go when the backend copies blocks at bind (D3D11
  // without offsets): one dense buffer a frame instead of the ring's 4 KB
  // strides, which nothing reads then (docs/windows.md, round sixteen).
  std::vector<uint8_t> patched_;
};

}  // namespace native
