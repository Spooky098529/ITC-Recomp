// The Direct3D 11 backend (docs/d3d11-backend.md, step 5): gpu::Backend over
// D3D11, Windows only (--renderer=d3d11). It runs on Windows 7's D3D11.0
// (feature level 11_0, no constant buffer offsets, a bitblt swap chain) and
// uses D3D11.1's offsets and DXGI's flip model where they're there. On
// Direct3D 10-class GPUs the device is made at feature level 10_1 or 10_0:
// shader model 4.0, no compute shaders (--xbox_gamma skipped), no
// MSAA at 10_0, smaller images and arrays. Each shader is its HLSL
// (generated_*_hlsl.h, step 4) compiled once with its fit's defines by
// D3DCompile, kept on disk. What D3D11 lacks is done here: views' swizzles
// (a swizzled copy drawn again when its image changes), triangle fans
// (indices made for them), scaled blits (a draw).

#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX  // windows.h's min and max macros off
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <d3d11_1.h>
#include <dxgi1_5.h>
#include <wrl/client.h>

#include "gpu/backend.h"
#include "gpu/frame_time_log.h"

namespace gpu::d3d11 {

using Microsoft::WRL::ComPtr;

struct ImageObject {
  ImageDesc desc;
  ComPtr<ID3D11Resource> resource;
  DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;  // the texels' (typeless for depth)
  ComPtr<ID3D11ShaderResourceView> srv;      // all of it, its own type (depth alone)
  ComPtr<ID3D11ShaderResourceView> srv_2d;   // level 0, layer 0 as a plain 2D (or 2D MS)
  ComPtr<ID3D11ShaderResourceView> srv_array;  // all of it as a 2D array (swizzles)
  ComPtr<ID3D11RenderTargetView> rtv;        // level 0, layer 0
  ComPtr<ID3D11DepthStencilView> dsv;
  ComPtr<ID3D11UnorderedAccessView> uav;
  uint64_t memory_size = 0;
  // A compressed image whose size D3D11 refuses (not a multiple of 4 at its
  // top level): kept decoded, as RGBA8 (RG8 for BC5), its uploads decoded.
  bool decoded = false;
  // Counts writes (uploads, passes, copies): swizzled copies are drawn
  // again when it moves.
  uint64_t generation = 1;
};

struct ViewObject {
  ImageObject* image = nullptr;
  ViewDesc desc;
  ComPtr<ID3D11ShaderResourceView> srv;
  // A swizzle D3D11's views can't give: the image copied through it.
  bool swizzled = false;
  std::unique_ptr<ImageObject> copy;
  std::vector<ComPtr<ID3D11RenderTargetView>> copy_targets;  // level x layer
  uint64_t copied = 0;  // the image's generation copied
  uint32_t base_layer = 0;  // the image's layer the copy's first layer is
};

struct BufferObject {
  BufferDesc desc;
  ComPtr<ID3D11Buffer> buffer;  // none for staging and read-back memory
  std::unique_ptr<uint8_t[]> memory;  // host-visible: what Mapped gives
  uint32_t ranges[4] = {};            // DescribeConstants
  // The frame (Backend::frame_serial_) of the buffer's last DISCARD map: the
  // first map of each frame discards, the rest don't overwrite.
  uint64_t discarded_frame = 0;
};

struct ShaderObject {
  ShaderStage stage = ShaderStage::kVertex;
  ComPtr<ID3D11VertexShader> vertex;
  ComPtr<ID3D11PixelShader> pixel;
  std::vector<uint8_t> bytecode;
  std::vector<VertexBinding> bindings;
  std::vector<VertexAttribute> attributes;
  uint32_t textures = 0, samplers = 0;
  bool samplers_at_zero = false;  // ShaderDesc's
  // A vertex shader whose HLSL reads b4 (SPIRV_Cross_BaseVertex or
  // SPIRV_Cross_BaseInstance): only its draws keep b4 up to date.
  bool reads_vertex_info = false;
};

struct PipelineObject {
  PipelineDesc desc;
  ShaderObject* vertex = nullptr;
  ShaderObject* pixel = nullptr;  // null: depth only (or the ID pass's own)
  ComPtr<ID3D11PixelShader> id_pixel;  // the draw ID pass's
  ComPtr<ID3D11InputLayout> layout;
  ComPtr<ID3D11DepthStencilState> depth;
  ComPtr<ID3D11BlendState> blend;
  D3D11_PRIMITIVE_TOPOLOGY topology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
  bool fan = false;
  bool culls_all = false;  // both faces culled: nothing drawn
  bool constant_alpha = false;  // its color blend reads the constant's alpha
  uint32_t strides[32] = {};
  const void* resource_layout = nullptr;
};

// Flat: a draw reads only the set (what it binds is in it, a view's image
// and shader view taken when made), not two vectors' blocks and each view's
// object (the Athlon's render thread waits on memory: docs/windows.md, round
// sixteen). A swizzled view's copy is still read from the view (it's made
// when drawn).
struct TextureSetObject {
  static constexpr uint32_t kMaxViews = 32, kMaxSamplers = 32;
  ShaderStage stage = ShaderStage::kVertex;
  bool swizzled_views = false;  // a view among them is a swizzled copy
  bool samplers_at_zero = false;  // its shader's (ShaderDesc)
  uint8_t view_count = 0, sampler_count = 0;
  TextureSetObject* next = nullptr;  // another of the frame's sets with the same hash
  ViewObject* views[kMaxViews];
  ID3D11SamplerState* samplers[kMaxSamplers];
  ImageObject* images[kMaxViews];             // each view's image (null: none)
  ID3D11ShaderResourceView* srvs[kMaxViews];  // each view's own (null: none, or swizzled)
};

class Backend final : public gpu::Backend {
 public:
  struct Options {
    uint32_t frames_in_flight = 2;
    bool debug = false;  // the D3D11 debug layer
    // Without D3D11.1 and the flip model even where they're there, as on
    // Windows 7 (to test those paths).
    bool as_windows_7 = false;
    // The device made at this feature level alone (11_0, 10_1 or 10_0), to
    // test the lower levels' paths; 0: the highest of 11_1 to 10_0 there is.
    D3D_FEATURE_LEVEL feature_level = D3D_FEATURE_LEVEL(0);
    // On WARP (Microsoft's software rasterizer, strict about feature level
    // rules) rather than the GPU.
    bool warp = false;
    // Without offsets: each draw's constant blocks in a buffer sized to what
    // the draw wrote (256 bytes to 64 KB, by powers of two) instead of one
    // buffer per slot as big as the largest block ever bound, so each
    // discard renames less of the driver's memory.
    bool sized_constant_blocks = true;
    // Frame waits poll the GPU without flushing after the first poll, and
    // sleep instead of yielding after a millisecond.
    bool wait_without_flush = true;
    // Presents with a sync interval of 1: each frame shown for at least one
    // refresh, none replaced by the next before the screen took it (and at
    // most one frame queued ahead).
    bool vsync = false;
    // Once a second: which refreshes our presents landed in (from the
    // compositor's timing), frames never shown and refreshes with no new frame.
    bool log_present_timing = false;
    // DXGI's exclusive fullscreen (SetFullscreenState) whenever SDL has the
    // window fullscreen and focused: the display taken directly, without the
    // compositor (UpdateExclusive).
    bool exclusive_fullscreen = false;
    // The window's size in pixels out of fullscreen (--width/--height or
    // 1280x720): put back after DXGI leaves exclusive for a window
    // (RestoreWindowed).
    Extent2D windowed_size;
  };
  explicit Backend(const Options& options);
  ~Backend() override;

  SDL_WindowFlags WindowFlags() const override { return 0; }
  std::string AttachWindow(SDL_Window* window) override;
  bool TakeDisplayMode(uint32_t width, uint32_t height, uint32_t refresh_numerator,
                       uint32_t refresh_denominator) override;
  bool Init() override;
  void OpenDiskCache(const std::filesystem::path& directory) override;
  // The disk cache's name for an HLSL with its profile and defines
  // (d3d11_shaders/<key>.dxbc).
  using Defines = std::vector<std::pair<std::string, std::string>>;
  static uint64_t ShaderKey(const char* hlsl, const char* profile, const Defines& defines);
  // Called once a session for each HLSL a shader is first made from (from
  // the memory cache's miss, compiled or read from disk), under the compile
  // lock.
  void SetShaderListener(
      std::function<void(const char* hlsl, const char* profile, const Defines& defines)> f) {
    shader_listener_ = std::move(f);
  }
  Extent2D OutputSize() const override { return shared_output_size_.load(); }
  void WindowResized() override { window_resized_ = true; }
  uint32_t BeginFrame() override;
  bool EndFrame(Image* shown, Extent2D size) override;
  void WaitIdle() override;
  uint32_t ConstantsAlignment() const override { return 256; }
  bool CanFilter(Format format) const override;
  uint32_t MaxSamples(Format format, uint32_t wanted) const override;
  uint32_t MaxImageSize() const override {
    return level_ >= D3D_FEATURE_LEVEL_11_0 ? 16384 : 8192;
  }
  uint32_t MaxArrayLayers() const override {
    return level_ >= D3D_FEATURE_LEVEL_11_0 ? 2048 : 512;
  }
  std::string DescribeMemoryBudget() override;
  // Compute shaders and storage views (feature level 11_0 on): the gamma
  // pass.
  bool HasCompute() const { return level_ >= D3D_FEATURE_LEVEL_11_0; }
  Sampler* CreateSampler(const SamplerDesc& desc) override;
  Image* CreateImage(const ImageDesc& desc, const void* initial = nullptr) override;
  void DestroyImage(Image* image) override;
  const ImageDesc& Describe(const Image* image) const override { return Object(image).desc; }
  uint64_t MemorySize(const Image* image) const override { return Object(image).memory_size; }
  void Use(Image*, Usage) override {}  // D3D11 tracks it itself
  Buffer* CreateBuffer(const BufferDesc& desc) override;
  void DestroyBuffer(Buffer* buffer) override;
  uint8_t* Mapped(Buffer* buffer) override { return Object(buffer).memory.get(); }
  uint64_t MemorySize(const Buffer* buffer) const override {
    return reinterpret_cast<const BufferObject*>(buffer)->desc.size;
  }
  void UploadImage(Buffer* staging, Image* image, const ImageUpload* regions,
                   uint32_t count) override;
  void UploadBuffer(Buffer* staging, Buffer* buffer, const BufferUpload& region) override;
  void SetStreamRegion(Buffer* buffer, uint64_t start, uint64_t slot_bytes,
                       uint32_t slots) override;
  // An upload into the stream region written into the stream buffer (mapped
  // at the first, kept mapped until EndStreamWrites): false if it's to go
  // through UploadBuffer instead. For the submit thread, which writes a
  // frame's uploads in a chunk at once.
  bool WriteStream(Buffer* staging, Buffer* buffer, const BufferUpload& region);
  void EndStreamWrites();
  Shader* CreateShader(const ShaderDesc& desc) override;
  Pipeline* GetPipeline(const PipelineDesc& desc, bool* made = nullptr) override;
  TextureSet* MakeTextureSet(Shader* shader, ShaderStage stage, View* const* views,
                             uint32_t view_count, Sampler* const* samplers, uint32_t sampler_count,
                             bool* found = nullptr) override;
  bool DescribeConstants(Buffer* buffer, const uint32_t ranges[4]) override;
  const void* ResourceLayout(Pipeline* pipeline) const override {
    return Object(pipeline).resource_layout;
  }
  void BindResources(Pipeline* pipeline, TextureSet* vertex, TextureSet* pixel, Buffer* constants,
                     const uint32_t offsets[4], const uint32_t sizes[4],
                     const uint8_t* const sources[4]) override;
  bool CopiesConstantsAtBind() const override { return !constant_offsets_; }
  // Blocks kept on the GPU: each its own constant buffer (a multiple of 256
  // bytes), rewritten with UpdateSubresource, bound as it is.
  Block* CreateBlock(uint32_t size, const void* initial, bool changes) override;
  void UpdateBlock(Block* block, const void* data, uint32_t size) override;
  void DestroyBlock(Block* block) override;
  void BindBlocks(Pipeline* pipeline, TextureSet* vertex, TextureSet* pixel,
                  Block* const blocks[4]) override;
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
  View* CreateView(Image* image, const ViewDesc& desc) override;
  void DestroyView(View* view) override;
  bool DrawResolve(const ResolveDraw& draw) override;
  bool DrawMovie(Image* const planes[3], Image* target, const Rect& area) override;
  bool ApplyGamma(Image* image, Extent2D size, const uint16_t table[256]) override;
  Pipeline* GetIdPipeline(const PipelineDesc& desc) override;
  void SetDrawId(uint32_t id) override;

  // With the submit thread (d3d11/submit_thread.h): the context's calls on
  // that thread, and BeginRecording, there on the render thread, for the
  // texture sets of the frame being recorded (`slot`, its sets started
  // over: the submit thread is done with the slot's last frame).
  void SetSplit() { split_ = true; }
  uint32_t FramesInFlight() const { return options_.frames_in_flight; }
  void BeginRecording(uint32_t slot);

  static ImageObject& Object(Image* image) { return *reinterpret_cast<ImageObject*>(image); }
  static const ImageObject& Object(const Image* image) {
    return *reinterpret_cast<const ImageObject*>(image);
  }
  static BufferObject& Object(Buffer* buffer) { return *reinterpret_cast<BufferObject*>(buffer); }
  static ShaderObject& Object(Shader* shader) { return *reinterpret_cast<ShaderObject*>(shader); }
  static PipelineObject& Object(Pipeline* pipeline) {
    return *reinterpret_cast<PipelineObject*>(pipeline);
  }
  static const PipelineObject& Object(const Pipeline* pipeline) {
    return *reinterpret_cast<const PipelineObject*>(pipeline);
  }

 private:
  struct DescHash {
    size_t operator()(const PipelineDesc& desc) const;
  };
  // A pass of the backend's own (a full-screen triangle into one target).
  struct OwnPass {
    ComPtr<ID3D11PixelShader> pixel;
    ComPtr<ID3D11Buffer> constants;
    uint32_t constants_size = 0;
  };
  struct Readback {
    ComPtr<ID3D11Texture2D> staging;
    BufferObject* buffer = nullptr;
    uint64_t offset = 0;
    uint32_t width = 0, height = 0, texel_bytes = 0;
    bool depth = false;
  };
  struct Frame {
    // Waited for only with timestamps (--log_gpu_frame_time,
    // --log_frame_costs), to read them: nothing else waits for a frame.
    ComPtr<ID3D11Query> done;
    bool submitted = false;
    // --log_gpu_frame_time: timestamps at the frame's start and after its
    // Present, read when the slot comes round again.
    ComPtr<ID3D11Query> disjoint, started, ended;
    bool timed = false;
    uint64_t serial = 0;  // --log_frame_costs: the frame's number
    // The frame's sets: the first sets_used, the rest kept from earlier
    // frames for their memory (a set and its two vectors were allocated for
    // each new set, and freed with the frame: ~2% of an Athlon II's render
    // thread).
    std::vector<std::unique_ptr<TextureSetObject>> sets;
    size_t sets_used = 0;
    // By the hash of a set's stage, views and samplers (MakeTextureSet),
    // sets of the same hash chained by their `next`: an open-addressed table
    // (at most half full) with the slots used this frame listed, so clearing
    // it touches only those.
    struct SetSlot {
      uint64_t hash = 0;
      TextureSetObject* head = nullptr;  // null: empty
    };
    std::vector<SetSlot> set_slots;
    std::vector<uint32_t> set_slots_used;
    // The slot for `hash`: its sets, or an empty slot to put them in.
    SetSlot& FindSetSlot(uint64_t hash);
    std::vector<Readback> readbacks;
  };

  bool CreateDeviceAndSwapchain(HWND window);
  bool CreateOwnResources();
  bool UpdateBackBuffer();
  // The buffers made again at the window's size in pixels (or `size`): when
  // it changed, or always with `force` (after a change of exclusive state).
  void ResizeSwapchain(bool force, Extent2D size = {});
  // Options::exclusive_fullscreen, before each Present: DXGI's exclusive
  // state entered while the window is fullscreen and focused (again after an
  // Alt+Tab took it away), left when it isn't.
  void UpdateExclusive();
  // After exclusive is left for a window (the toggle_fullscreen hotkey): the
  // window looked borderless at fullscreen size on Vista, though its style
  // was SDL's windowed one (logged) — its frame and placement not applied
  // after DXGI's change; the main thread has SDL apply its border, size and
  // position again (fixed it there).
  void RestoreWindowed();
  // `compiled`, when given, is set if the HLSL was compiled (in neither the
  // memory nor the disk cache).
  std::vector<uint8_t> Compile(const char* hlsl, const char* profile,
                               const std::vector<std::pair<std::string, std::string>>& defines,
                               bool* compiled = nullptr);
  bool MakeOwnPass(OwnPass& pass, const char* hlsl, uint32_t constants_size);
  void BeginOwnPass(ID3D11RenderTargetView* target, const Rect& area, OwnPass& pass,
                    const void* constants);
  void EndOwnPass();
  bool MakeViews(ImageObject& o);
  ID3D11SamplerState* SamplerFor(Filter filter);
  void Written(ImageObject& o) { o.generation++; }
  void RefreshSwizzle(ViewObject& view);
  void ApplyStageResources(bool vertex_stage);
  void ApplyTargets();
  bool FlushDraw();
  void FinishReadbacks(Frame& frame);
  void WaitFrame(Frame& frame);
  // Until the event query is done (Options::wait_without_flush).
  void WaitQuery(ID3D11Query* query);
  // Options::log_present_timing: after each present.
  void NotePresent(int64_t present_start_qpc);
  // EndFrame: the back buffer black outside `to`, where the frame goes.
  void ClearBars(const Rect& to);

  Options options_;
  SDL_Window* window_ = nullptr;
  std::string init_error_;
  ComPtr<ID3D11Device> device_;
  ComPtr<ID3D11DeviceContext> context_;
  // D3D11.1's context where the runtime has it (not on Windows 7 without its
  // Platform Update): ClearView. Its constant buffer offsets need a WDDM 1.2
  // driver too (Windows 8 on): constant_offsets_.
  ComPtr<ID3D11DeviceContext1> context1_;
  bool constant_offsets_ = false;
  // The device's feature level, and the shader profiles it takes (shader
  // model 5.0 at 11_0 on, 4.1 at 10_1, 4.0 at 10_0).
  D3D_FEATURE_LEVEL level_ = D3D_FEATURE_LEVEL_11_0;
  const char* vertex_profile_ = "vs_5_0";
  const char* pixel_profile_ = "ps_5_0";
  ComPtr<IDXGISwapChain> swapchain_;
  ComPtr<ID3D11RenderTargetView> back_buffer_;
  // The swapchain's buffers' bytes as reported to native::gpu_memory
  // (UpdateBackBuffer), given back when they're made again.
  uint64_t swapchain_bytes_ = 0;
  // DescribeMemoryBudget's QueryVideoMemoryInfo (DXGI 1.4, Windows 10 on;
  // null on Windows 7).
  ComPtr<IDXGIAdapter3> adapter3_;
  Extent2D output_size_;
  std::atomic<Extent2D> shared_output_size_{};  // output_size_, for any thread
  std::atomic<bool> window_resized_{false};
  bool tearing_ = false;
  // In DXGI's exclusive fullscreen (UpdateExclusive): presents without the
  // tearing flag, which DXGI refuses there (an exclusive swap chain tears
  // without it).
  bool exclusive_ = false;
  // TakeDisplayMode's: the display mode DXGI switches to (ResizeTarget).
  DXGI_MODE_DESC exclusive_mode_{};
  // A refused SetFullscreenState is tried again this long after (each try can
  // block for a second or more while the display changes).
  std::chrono::steady_clock::time_point exclusive_retry_at_{};
  bool exclusive_wanted_ = false;  // for the log: when it changes
  // Options::log_present_timing (the submit thread's or the render thread's).
  struct PresentTiming {
    int64_t last_log_qpc = 0;
    uint64_t last_refresh = 0;  // the refresh the last present was shown at
    int presents = 0, collisions = 0, refreshes_skipped = 0;
    double phase_min = 1e9, phase_max = -1e9, phase_sum = 0;
    double present_ms_max = 0;
    uint64_t frames_displayed = 0, frames_dropped = 0, frames_missed = 0;
    bool dwm_error_logged = false;
  } present_timing_;
  std::filesystem::path cache_directory_;
  using CompileFn = HRESULT(WINAPI*)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO*,
                                     ID3DInclude*, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob**,
                                     ID3DBlob**);
  CompileFn compile_ = nullptr;
  std::mutex compile_mutex_;
  std::function<void(const char*, const char*, const Defines&)> shader_listener_;
  std::unordered_map<uint64_t, std::vector<uint8_t>> compiled_;

  std::vector<Frame> frames_;
  gpu::GpuFrameTimes gpu_times_;
  int gpu_misses_logged_ = 0;
  uint32_t frame_index_ = 0;
  uint64_t frame_serial_ = 0;  // BeginFrame's count (BufferObject::discarded_frame)
  uint32_t record_frame_ = 0;  // MakeTextureSet's slot (BeginRecording)
  bool split_ = false;

  std::unordered_map<PipelineDesc, std::unique_ptr<PipelineObject>, DescHash> pipelines_;
  std::unordered_map<PipelineDesc, std::unique_ptr<PipelineObject>, DescHash> id_pipelines_;
  std::unordered_map<std::string, std::unique_ptr<char>> resource_layouts_;
  std::unordered_map<uint64_t, ComPtr<ID3D11RasterizerState>> rasterizers_;
  std::vector<ComPtr<ID3D11SamplerState>> samplers_;
  std::vector<std::unique_ptr<ShaderObject>> shaders_;

  // What's bound (applied at the draw when it changed).
  PipelineObject* pipeline_ = nullptr;
  bool pipeline_dirty_ = true, raster_dirty_ = true, vertex_buffers_dirty_ = true;
  bool index_dirty_ = true, blend_dirty_ = true;
  ID3D11RenderTargetView* color_target_ = nullptr;
  ID3D11DepthStencilView* depth_target_ = nullptr;
  ImageObject* color_image_ = nullptr;
  ImageObject* depth_image_ = nullptr;
  bool in_pass_ = false;
  D3D11_VIEWPORT viewport_{};
  D3D11_RECT scissor_{};
  // Whether viewport_ and scissor_ are what the context holds (false until
  // the first set, and after ForgetBound): SetViewport and SetScissor skip
  // the call for the same values only then.
  bool viewport_known_ = false, scissor_known_ = false;
  float bias_constant_ = 0.0f, bias_slope_ = 0.0f;
  float blend_constants_[4] = {1.0f, 1.0f, 1.0f, 1.0f};
  BufferObject* vertex_buffer_ = nullptr;
  uint32_t vertex_buffer_count_ = 0;
  uint64_t vertex_offsets_[32] = {};
  BufferObject* index_buffer_ = nullptr;
  uint64_t index_offset_ = 0;
  bool index_32bit_ = false;
  // The stream region (SetStreamRegion: the vertex arena's inline slots,
  // ~100-200 uploads of a few hundred bytes a frame, D3D11's
  // UpdateSubresource each before): the first kStreamSlotBytes of each slot
  // also in a dynamic buffer, written by Map(WRITE_NO_OVERWRITE) (DISCARD on
  // each frame's first map: only the frame's own slot holds bytes there) and
  // bound in the arena's place. An upload past them, or into another slot
  // than the frame's, goes to the arena, and the slot's offsets from it on
  // are bound from there this frame. (Unused since the shader rework: nothing
  // calls SetStreamRegion.)
  static constexpr uint64_t kStreamSlotBytes = 2u << 20;
  struct Stream {
    const BufferObject* arena = nullptr;
    uint64_t start = 0, slot_bytes = 0;
    uint32_t slots = 0;
    ComPtr<ID3D11Buffer> buffer;
    uint8_t* mapped = nullptr;
    uint64_t discarded_frame = 0;  // as BufferObject's
    std::vector<uint64_t> limit;  // each slot's: offsets in it below are in the buffer
  } stream_;
  // Where an arena offset's bytes are in the stream buffer, or UINT64_MAX.
  uint64_t StreamOffset(const BufferObject* buffer, uint64_t offset) const {
    if (buffer != stream_.arena || offset < stream_.start) {
      return UINT64_MAX;
    }
    const uint64_t slot = (offset - stream_.start) / stream_.slot_bytes;
    const uint64_t in = (offset - stream_.start) % stream_.slot_bytes;
    return slot < stream_.slots && in < stream_.limit[slot] ? slot * kStreamSlotBytes + in
                                                            : UINT64_MAX;
  }
  // Each stage's bound textures (as BindResources gave them).
  TextureSetObject* stage_sets_[2] = {};
  // Each stage's view slots from this one on hold nothing (in bound_.views:
  // null); below it, what bound_.views says.
  uint32_t stage_view_counts_[2] = {};
  // What the context has bound, so calls that would bind the same again are
  // skipped. A pointer that's kStale is unknown (set again by the next call).
  // D3D11 holds a reference to what's bound, so a bound object's address
  // can't be freed and reused while bound; where D3D11 unbinds something
  // itself (a view's image bound as a target or UAV), it's made stale.
  struct Bound {
    ID3D11InputLayout* layout;
    D3D11_PRIMITIVE_TOPOLOGY topology;
    ID3D11VertexShader* vertex_shader;
    ID3D11PixelShader* pixel_shader;
    ID3D11DepthStencilState* depth;
    ID3D11BlendState* blend;
    float blend_factor[4];
    ID3D11RasterizerState* raster;
    ID3D11Buffer* vertex_info;  // the vertex stage's b4
    ID3D11Buffer* vertex_buffers[32];
    UINT strides[32], offsets[32];
    ID3D11Buffer* index;
    DXGI_FORMAT index_format;
    UINT index_offset;
    // Each stage's (vertex, pixel) b0-b3; first and number with offsets.
    ID3D11Buffer* constants[2][4];
    UINT first[2][4], number[2][4];
    ID3D11ShaderResourceView* views[2][32];
    ID3D11SamplerState* samplers[2][16];
  };
  Bound bound_{};
  void ForgetBound();
  void ForgetViews();
  void SetBlocks(int stage, ID3D11Buffer* const buffers[4], const UINT* first,
                 const UINT* number);
  void SetVertexInfo();
  // A draw's texture sets bound (their swizzled views drawn again first).
  void BindTextureSets(TextureSet* vertex, TextureSet* pixel);
  void RefreshSwizzles(TextureSet* vertex, TextureSet* pixel);
  std::vector<uint8_t> block_scratch_;  // UpdateBlock's padding
  // The draws' pixel constant blocks (put back after the backend's own passes).
  ID3D11Buffer* pixel_constants_[4] = {};
  UINT pixel_first_[4] = {}, pixel_number_[4] = {};
  // Without offsets: each block in a dynamic buffer of its own, refilled
  // (discarded) every draw, made bigger when a block outgrows it.
  ComPtr<ID3D11Buffer> block_buffers_[4];
  uint32_t block_sizes_[4] = {};
  // Options::sized_constant_blocks: each slot's buffers by size, 256 << n
  // bytes.
  static constexpr int kBlockSizeClasses = 9;  // 256 bytes to 64 KB
  ComPtr<ID3D11Buffer> sized_block_buffers_[4][kBlockSizeClasses];
  // What each holds: its last upload's buffer and offset (the renderer's
  // ring only appends within a frame, and a reused block keeps its offset:
  // the same pair is the same bytes). Cleared at each frame's start.
  struct BlockSource {
    const BufferObject* buffer = nullptr;
    uint32_t offset = 0, size = 0;
    int size_class = -1;  // Options::sized_constant_blocks: the buffer it's in
  };
  BlockSource block_sources_[4];
  bool BindBlocksWithoutOffsets(const BufferObject& c, const uint32_t offsets[4],
                                const uint8_t* const sources[4],
                                const uint32_t sizes[4], ID3D11Buffer* buffers[4]);
  // Counts for the log (every 300 frames): the blocks' maps and the bytes
  // they renamed (without offsets), the stages' constant buffer binds.
  struct Counts {
    uint64_t block_maps = 0, block_bytes = 0, block_binds = 0;
    uint64_t stream_maps = 0, stream_writes = 0, stream_spills = 0;  // the stream buffer's
    // Each context call kind (and viewports and scissors set to what's set).
    uint64_t draws = 0, viewports = 0, viewports_same = 0, scissors = 0, scissors_same = 0;
    // vertex_info: b4's updates; vertex_info_unread: draws whose base vertex
    // or first instance differed from b4's but whose vertex shader doesn't
    // read b4 (the update skipped).
    uint64_t vertex_info_unread = 0;
    uint64_t vertex_info = 0, layouts = 0, topologies = 0, vertex_shaders = 0,
             pixel_shaders = 0, depth_states = 0, blend_states = 0, raster_states = 0;
    uint64_t vertex_buffers = 0, index_buffers = 0, views = 0, samplers = 0, fan_maps = 0;
    uint64_t slot_maps[4] = {};  // block maps by slot (b0 to b3)
    // Swizzled views copied (RefreshSwizzle) and the pixels drawn for them
    // (every level and layer).
    uint64_t swizzle_refreshes = 0, swizzle_pixels = 0;
    uint32_t frames = 0;
  } counts_;
  void LogCounts();
  // b4's contents (base vertex, first instance): what the buffer holds, not
  // the last draw's, since draws whose shader doesn't read b4 leave it.
  int32_t vertex_info_[2] = {INT32_MIN, INT32_MIN};
  void UpdateVertexInfo(int32_t base_vertex, int32_t first_instance);
  ComPtr<ID3D11Buffer> vertex_info_buffer_;

  // The backend's own.
  ComPtr<ID3D11VertexShader> fullscreen_vertex_;
  OwnPass resolve_, resolve_ms_, movie_, blit_, swizzle_;
  // resolve_ms_ isn't made at feature level 10_0 (no MSAA there).
  OwnPass clear_;  // without ClearView: part of a target cleared by a draw
  ComPtr<ID3D11PixelShader> id_pixel_;
  ComPtr<ID3D11Buffer> id_constants_;
  ComPtr<ID3D11ComputeShader> gamma_;
  ComPtr<ID3D11Buffer> gamma_constants_, gamma_table_;
  ComPtr<ID3D11ShaderResourceView> gamma_table_view_;
  bool gamma_failed_ = false, gamma_uploaded_ = false;
  ComPtr<ID3D11SamplerState> point_sampler_, linear_sampler_;
  ComPtr<ID3D11RasterizerState> own_rasterizer_;
  ComPtr<ID3D11DepthStencilState> no_depth_;
  ComPtr<ID3D11BlendState> no_blend_;
  // The triangle fans' indices, made at the first fan drawn (Draw).
  static constexpr UINT kFanIndexBytes = 4u << 20;
  ComPtr<ID3D11Buffer> fan_indices_;
  uint32_t fan_index_at_ = 0;
  bool warned_fan_buffer_ = false;
  std::unique_ptr<ImageObject> resolve_temp_;
  std::unordered_set<uint32_t> log_swizzles_;
  static bool CoversWhole(const ImageObject& image, const Rect& area);
  void ClearPart(ImageObject& image, ID3D11RenderTargetView* target, const float value[4],
                 const Rect& area);
  bool warned_clear_ = false;
  bool warned_storage_ = false;  // a storage view asked for below 11_0
  bool warned_indexed_fan_ = false, warned_swizzle_ = false, warned_copy_ = false;
};

}  // namespace gpu::d3d11
