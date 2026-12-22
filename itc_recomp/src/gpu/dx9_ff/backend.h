// The dx9_ff backend (docs/dx9-ff-backend.md): gpu::Backend over Direct3D 9 for
// GPUs of DirectX 8's class (vs_1_1, ps_1_1: GeForce 3 and 4 Ti, Radeon 8500, and
// shader model 2's), Windows only (--renderer=dx9_ff). A copy of gpu/d3d9 cut to
// what those have; the two are kept apart on purpose.
//
// Its shaders are native/dx9_ff_shaders/, compiled ahead of time
// (tools/ff_shaders.py) and handed over by name in ShaderDesc::hlsl. Against
// gpu/d3d9's: the alpha test is a render state; at most four textures, picked by
// the shader's table; 8-bit targets; no instancing (Expanded); no gamma or
// draw ID pass.

#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <iterator>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX  // windows.h's min and max macros off
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <d3d9.h>
#include <wrl/client.h>

#include "gpu/backend.h"

namespace gpu::dx9_ff {

using Microsoft::WRL::ComPtr;

// How an image's texels are kept, against the renderer's format.
enum class Convert : uint8_t {
  kNone,       // as they come
  kRgbaToBgra,  // RGBA8 kept as A8R8G8B8 (red and blue exchanged)
  kRgToBgra,    // RG8 kept as A8R8G8B8 (blue 0, alpha 1)
  kDecodeBc,    // BC1-3 (a top level not a multiple of 4) or BC5 decoded into A8R8G8B8
  kUintToFloat,  // R32Uint kept as R32F (the id target): the values as floats
  kR8ToBgra,     // R8 kept as A8R8G8B8 (a target where L8 can't be one)
  kA2b10ToBgra,  // A2B10G10R10 kept as A8R8G8B8 (sampled, where D3D9's can't be)
  // A target kept in a wider format than its own (R16F as A16B16G16R16F):
  // drawn into alike; texel uploads and readbacks aren't converted (logged).
  kWidened,
};

// The textures by their contents (ImageDesc::contents): images made with the
// same share one D3D9 texture, since making one is what costs a slow PC the most
// (docs/d3d9-backend.md, "Hitches while the course loads"). Kept once no image
// uses it, up to --d3d9_unused_textures_mb of them, the longest unused going
// first (Backend::DropUnusedTextures).
using ContentsKey = std::array<uint64_t, 3>;  // the hash; size and layers; levels, type, format
struct SharedTexture {
  ContentsKey key{};
  ComPtr<IDirect3DTexture9> texture;
  ComPtr<IDirect3DCubeTexture9> cube;
  D3DFORMAT format = D3DFMT_UNKNOWN;
  Convert convert = Convert::kNone;
  uint64_t memory_size = 0;
  uint32_t users = 0;
  uint64_t unused_since = 0;     // DestroyImage's count when the last one left
  std::vector<bool> uploaded;    // each level's faces, by the image that made it
  uint32_t left = 0;             // of them, still to come; 0: it holds its contents
  bool sent = false;             // SendImage
  bool drawn = false;            // as ImageObject's
};

struct ImageObject {
  ImageDesc desc;
  SharedTexture* shared = nullptr;  // whose texture it has, null for its own
  D3DFORMAT format = D3DFMT_UNKNOWN;  // D3D9's
  Convert convert = Convert::kNone;
  // Sampled: one of these (none for a target that can't be sampled: a
  // multisampled surface, a depth surface without INTZ).
  ComPtr<IDirect3DTexture9> texture;
  ComPtr<IDirect3DCubeTexture9> cube;
  ComPtr<IDirect3DVolumeTexture9> volume;
  IDirect3DBaseTexture9* base = nullptr;  // whichever of them
  bool filterable = false;  // the GPU can filter `format` (kept: asked at every draw)
  // Level 0 as a target (a render target texture's, a depth texture's or a
  // surface of its own).
  ComPtr<IDirect3DSurface9> surface;
  // A multisampled color target's one-sample copy, made when it's first read
  // as a texture (Backend::Readable).
  ComPtr<IDirect3DTexture9> resolved;
  ComPtr<IDirect3DSurface9> resolved_surface;
  bool target = false;  // in the default pool, drawn into (color or depth)
  bool depth = false;
  uint64_t memory_size = 0;
  // Counts writes: swizzled copies are drawn again when it moves.
  uint64_t generation = 1;
  bool drawn = false;  // --log_slow_frames: a draw bound it
};

// ShaderObject::stages' values for the backend's own textures
// (tools/ff_shaders.py's): the headlights' beam, with the game's mask (the draw's
// last texture), and its reach.
enum OwnStage : int8_t { kBeam = 0x40, kBeamMasked = 0x41, kReach = 0x42 };

struct ViewObject {
  ImageObject* image = nullptr;
  ViewDesc desc;
  bool swizzled = false;  // through `copy`, drawn again when the image changes
  std::unique_ptr<ImageObject> copy;
  uint64_t copied = 0;  // the image's generation copied
  ImageObject* Bound() const { return swizzled && copy ? copy.get() : image; }
};

struct BufferObject {
  BufferDesc desc;
  // The buffer's bytes, ours: host-visible memory is what Mapped gives;
  // a GPU buffer's are copied into its D3D9 buffers, made at their first use
  // as vertices or as 16- or 32-bit indices (D3D9 types an index buffer at
  // creation), and freed then unless it's a constant buffer (KeepsOwnCopy;
  // a later D3D9 buffer is filled from an earlier one).
  std::unique_ptr<uint8_t[]> memory;
  uint32_t ranges[4] = {};  // DescribeConstants
  // BufferDesc::contents (--d3d9_share_meshes): the one buffer with them, how
  // many use it, and whether all of it was uploaded. With no users it's kept,
  // up to --d3d9_unused_meshes_mb of them, the longest unused going first.
  uint32_t users = 0;
  bool filled = false;
  ComPtr<IDirect3DVertexBuffer9> vertices;
  ComPtr<IDirect3DIndexBuffer9> indices16, indices32;
  ComPtr<IDirect3DVertexBuffer9> expanded;  // Backend::Expanded
  uint32_t expanded_offset = 0, expanded_count = 0;
  uint64_t uploads = 0;  // counted for Backend::RemixMeshOf
};

// What a vertex shader draws, for --remix.
enum class Family : uint8_t { kOther, kCourse, kCars, kSprites, kBillboards, kUi };

// Part of a constant block (b0-b3) a shader reads: `count` slots from `first`, at
// the constants from `base`.
struct ConstantRange {
  uint8_t block;
  uint32_t first, base, count;
};

struct ShaderObject {
  ShaderStage stage = ShaderStage::kVertex;
  ComPtr<IDirect3DVertexShader9> vertex;
  ComPtr<IDirect3DPixelShader9> pixel;
  std::vector<VertexBinding> bindings;
  std::vector<VertexAttribute> attributes;
  std::vector<ConstantRange> constants;
  int8_t stages[4] = {-1, -1, -1, -1};  // the texture binding each stage reads
  int8_t alpha_test_slot = -1;          // of block 3
  Family family = Family::kOther;
  int8_t first_uv = 0;                  // ff_bytecode.h's
  std::vector<VertexAttribute> all_attributes;  // as given, for --remix
  bool factors_as_one = false;          // ff_bytecode.h's
  bool UsesBeam() const {
    return std::any_of(std::begin(stages), std::end(stages), [](int8_t s) { return s >= kBeam; });
  }
  uint32_t textures = 0, samplers = 0;
  bool drawn = false;  // CountDraw's: a draw used it
  const char* name = nullptr;  // for logs
};

struct PipelineObject {
  PipelineDesc desc;
  ShaderObject* vertex = nullptr;
  ShaderObject* pixel = nullptr;  // null: depth only
  ComPtr<IDirect3DVertexDeclaration9> declaration;
  // --remix: the draw in fixed function (Backend::BindFixedFunction), its elements by
  // their usages. Null: drawn with its shaders.
  ComPtr<IDirect3DVertexDeclaration9> fixed_declaration;
  D3DPRIMITIVETYPE primitive = D3DPT_TRIANGLELIST;
  bool culls_all = false;
  // Instanced (a per-instance binding): drawn from Expanded.
  bool instanced = false;
  uint32_t strides[16] = {};
  bool per_instance[16] = {};
  // Render states (D3DRENDERSTATETYPE, value), set where they differ.
  std::vector<std::pair<D3DRENDERSTATETYPE, DWORD>> states;
  const void* resource_layout = nullptr;
};

struct SamplerObject {
  SamplerDesc desc;
  DWORD states[14] = {};  // D3DSAMP_* 1-13 as set (by D3DSAMPLERSTATETYPE)
};

struct TextureSetObject {
  static constexpr uint32_t kMaxViews = 16;
  ShaderStage stage = ShaderStage::kPixel;
  uint8_t view_count = 0, sampler_count = 0;
  bool swizzled_views = false;
  ViewObject* views[kMaxViews] = {};
  SamplerObject* samplers[kMaxViews] = {};
};

class Backend final : public gpu::Backend {
 public:
  struct Options {
    uint32_t frames_in_flight = 2;
    bool vsync = false;
    bool remix = false;  // for RTX Remix (docs/remix.md)
  };
  explicit Backend(const Options& options);
  ~Backend() override;

  SDL_WindowFlags WindowFlags() const override { return 0; }
  std::string AttachWindow(SDL_Window* window) override;
  bool TakeDisplayMode(uint32_t width, uint32_t height, uint32_t refresh_numerator,
                       uint32_t refresh_denominator) override;
  bool Init() override;
  void OpenDiskCache(const std::filesystem::path& directory) override;
  Extent2D OutputSize() const override { return shared_output_size_.load(); }
  void WindowResized() override { window_resized_ = true; }
  uint32_t BeginFrame() override;
  bool EndFrame(Image* shown, Extent2D size) override;
  void WaitIdle() override;
  uint32_t ConstantsAlignment() const override { return 256; }
  bool CanFilter(Format format) const override;
  uint32_t MaxSamples(Format format, uint32_t wanted) const override;
  uint32_t MaxImageSize() const override;
  // No texture arrays: one layer, so the renderer merges only materials of
  // the same texture and draws the rest alone (docs/d3d9-backend.md).
  uint32_t MaxArrayLayers() const override { return 1; }
  Sampler* CreateSampler(const SamplerDesc& desc) override;
  Image* CreateImage(const ImageDesc& desc, const void* initial = nullptr) override;
  void DestroyImage(Image* image) override;
  const ImageDesc& Describe(const Image* image) const override { return Object(image).desc; }
  bool HasContents(const Image* image) const override {
    return Object(image).shared && !Object(image).shared->left;
  }
  void ForgetContents(Image* image) override;
  uint64_t MemorySize(const Image* image) const override { return Object(image).memory_size; }
  void Use(Image*, Usage) override {}
  Buffer* CreateBuffer(const BufferDesc& desc) override;
  void DestroyBuffer(Buffer* buffer) override;
  bool HasContents(const Buffer* buffer) const override {
    const BufferObject& b = *reinterpret_cast<const BufferObject*>(buffer);
    return b.users && b.filled;
  }
  uint8_t* Mapped(Buffer* buffer) override;
  uint64_t MemorySize(const Buffer* buffer) const override {
    return reinterpret_cast<const BufferObject*>(buffer)->desc.size;
  }
  // --log_memory_use: what D3D9 keeps in system memory beside the GPU's
  // copy (managed textures and buffers) and the buffers' own copies.
  std::string DescribeMemoryBudget() override;
  void UploadImage(Buffer* staging, Image* image, const ImageUpload* regions,
                   uint32_t count) override;
  void UploadBuffer(Buffer* staging, Buffer* buffer, const BufferUpload& region) override;
  Shader* CreateShader(const ShaderDesc& desc) override;
  void SendImage(Image* image) override;
  void WarmShaders(Shader* vertex, Shader* pixel) override;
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
  struct Readback {
    ComPtr<IDirect3DSurface9> staging;  // system memory, the source's size and format
    BufferObject* buffer = nullptr;
    uint64_t offset = 0;
    uint32_t width = 0, height = 0;
    Format format = Format::kUndefined;  // the renderer's
    Convert convert = Convert::kNone;
  };
  struct Frame {
    ComPtr<IDirect3DQuery9> done;  // an event at the frame's end
    bool submitted = false;
    std::vector<std::unique_ptr<TextureSetObject>> sets;
    size_t sets_used = 0;
    std::unordered_map<uint64_t, std::vector<TextureSetObject*>> set_index;
    std::vector<Readback> readbacks;
  };
  // A device format's answers, asked once.
  struct FormatSupport {
    bool texture = false, target = false, filter = false;
  };

  bool CreateDevice(HWND window);
  bool PresentExclusive(HWND window);
  void LogCaps();
  bool CreateOwnResources();
  bool MakePixelShader(const char* name, ComPtr<IDirect3DPixelShader9>& out);
  FormatSupport Support(D3DFORMAT format) const;
  // The D3D9 format an image of `format` is kept in, and how its texels are
  // converted (for a target: one it can be drawn into).
  bool ChooseFormat(const ImageDesc& desc, bool target, D3DFORMAT& out, Convert& convert);
  bool MakeImage(ImageObject& o);
  // The image's D3D9 texture: the one held with its contents, or a new one.
  bool MakeSharedImage(ImageObject& o);
  // One image fewer uses it.
  void LeaveShared(SharedTexture& shared);
  void DropUnusedTextures();
  // Texels converted from the renderer's layout into the image's D3D9
  // format: `width` x `height` (texels, or a level's for a compressed one)
  // from rows of `row_pitch` bytes into rows of `out_pitch`.
  void ConvertTexels(const ImageObject& o, const uint8_t* in, uint32_t row_pitch, uint32_t width,
                     uint32_t height, uint8_t* out, uint32_t out_pitch);
  void CountDraw(uint64_t ticks);
  // A level (of a layer: a cube's face) written from the renderer's texels.
  void WriteLevel(ImageObject& o, uint32_t level, uint32_t layer, const uint8_t* texels,
                  uint32_t row_pitch, uint32_t layer_pitch, uint32_t x, uint32_t y,
                  uint32_t width, uint32_t height);
  IDirect3DSurface9* LevelSurface(ImageObject& o, uint32_t level, ComPtr<IDirect3DSurface9>& hold);
  void Written(ImageObject& o) { o.generation++; }
  // The most samples up to `wanted` the GPU takes for a surface of `format`.
  uint32_t SamplesOf(D3DFORMAT format, uint32_t wanted) const;
  // The texture to read `o` through: its own, or for a multisampled color
  // target its samples averaged into `o.resolved` now. Null if it has none.
  IDirect3DBaseTexture9* Readable(ImageObject& o);
  // In or out of BeginScene (StretchRect, GetRenderTargetData and Present
  // outside).
  void EnterScene();
  void LeaveScene();
  // Render and sampler states set where they differ from what's known.
  void SetState(D3DRENDERSTATETYPE state, DWORD value);
  void SetSamplerState(DWORD stage, D3DSAMPLERSTATETYPE state, DWORD value);
  void SetTexture(DWORD stage, IDirect3DBaseTexture9* texture);
  void SetStream(UINT stream, IDirect3DVertexBuffer9* buffer, UINT offset, UINT stride);
  void SetIndexBuffer(IDirect3DIndexBuffer9* buffer);
  void SetDeviceViewport(const D3DVIEWPORT9& viewport);
  void SetDeviceScissor(const RECT& scissor);
  // SetRenderTarget, which also puts the device's viewport and scissor at
  // the whole target (their shadows forgotten).
  void SetColorTarget(IDirect3DSurface9* surface);
  void ForgetState();
  void ApplyTargets();
  void ApplyViewportAndScissor();
  // The draw's pipeline, streams and textures applied; false if it can't be
  // drawn.
  bool FlushDraw();
  void ApplyTextureSet(const TextureSetObject* set, bool vertex_stage, const ShaderObject* shader);
  void UploadConstants(const ShaderObject* shader, int slot, const uint8_t* data, uint32_t bytes);
  void ReadBeam(const float (*lights)[4]);
  void MakeBeam(int which, const ViewObject* mask);
  void MakeReach();
  ComPtr<IDirect3DTexture9> MakeTexture(uint32_t width, uint32_t height,
                                        const std::vector<uint32_t>& texels);
  void SetProjected(uint32_t stage, bool projected);
  void UploadRange(ShaderStage stage, uint32_t base, uint32_t registers, const uint8_t* data,
                   uint32_t bytes);
  IDirect3DVertexBuffer9* Expanded(BufferObject& b, uint32_t offset, uint32_t stride,
                                   uint32_t instances);
  static bool KeepsOwnCopy(const BufferObject& b);
  void DropOwnCopy(BufferObject& b);
  bool FillFrom(BufferObject& b, void* out);
  IDirect3DVertexBuffer9* VertexBufferOf(BufferObject& b, const uint8_t* bytes = nullptr);
  IDirect3DIndexBuffer9* IndexBufferOf(BufferObject& b, bool index_32bit);
  void RefreshSwizzles(TextureSet* vertex, TextureSet* pixel);
  void RefreshSwizzle(ViewObject& view);
  // An own pass into `target` (a surface) over `area`: viewport, scissor,
  // states, the full-screen triangle and `pass`'s pixel shader set, the
  // pixel constants c0 onward `constants` (`count` float4s). EndOwnPass puts
  // the renderer's targets and viewport back.
  void BeginOwnPass(IDirect3DSurface9* target, const Rect& area, IDirect3DPixelShader9* pixel,
                    const float* constants, uint32_t count, const float* source = nullptr);
  void DrawOwnTriangle();
  void EndOwnPass();
  void SetOwnSampler(DWORD stage, IDirect3DBaseTexture9* texture, bool linear);
  // A copy of `from` (level 0) over `to`'s area of `dest`'s surface, as a
  // draw (blit_frag), for sources StretchRect can't read.
  bool DrawCopy(ImageObject& source, const Rect& from, IDirect3DSurface9* dest, Extent2D dest_size,
                const Rect& to, bool linear);
  // An image's level copied on the CPU (managed to managed, the same format).
  bool CpuCopyLevel(ImageObject& from, uint32_t from_layer, ImageObject& to, uint32_t to_layer,
                    uint32_t level, uint32_t width, uint32_t height);
  void LogCounts();
  // Device lost and reset, window resize (docs/d3d9-backend.md, "Device lost
  // and reset"): every default-pool object released, Reset with present_,
  // then the back buffer, each live target image (behind its ImageObject,
  // which the renderer holds), the queries and the known state made again.
  // Returns once Reset has succeeded, trying again while it fails.
  void ResetDevice(const char* reason);
  // Runs `call` on the window's thread, which made the device, and waits for
  // it: Windows' D3D9 fails Reset on any other thread (Wine doesn't). The
  // window's thread must never wait for the render thread.
  HRESULT OnWindowThread(const std::function<HRESULT()>& call);
  // The debug flags' periodic resets and window resizes (a test aid).
  void TestResets();

  Options options_;
  SDL_Window* window_ = nullptr;
  HWND hwnd_ = nullptr;
  DWORD window_thread_ = 0;  // the thread that made the device
  std::string init_error_;
  ComPtr<IDirect3D9> d3d_;
  ComPtr<IDirect3DDevice9> device_;
  D3DCAPS9 caps_{};
  D3DPRESENT_PARAMETERS present_{};
  // TakeDisplayMode's (--exclusive_fullscreen; zeros: none): the device is
  // made exclusive in it, and stays so through resets.
  D3DDISPLAYMODE exclusive_mode_{};
  D3DFORMAT adapter_format_ = D3DFMT_X8R8G8B8;
  bool intz_ = false;  // depth textures sampled as INTZ
  bool float16_ = false;
  mutable std::unordered_map<uint32_t, FormatSupport> format_support_;
  ComPtr<IDirect3DSurface9> back_buffer_;
  Extent2D output_size_;
  std::atomic<Extent2D> shared_output_size_{};
  std::atomic<bool> window_resized_{false};
  // Present said the device was lost: nothing is drawn or presented until
  // TestCooperativeLevel says it can be reset.
  bool device_lost_ = false;
  bool reset_wanted_ = false;  // a test reset asked (--d3d9_test_reset_every_s)
  uint32_t resets_ = 0;
  // Every live image (CreateImage, DestroyImage): the default-pool ones are
  // made again after a reset.
  std::unordered_set<ImageObject*> images_;
  std::map<ContentsKey, SharedTexture> shared_;
  std::deque<std::pair<uint64_t, ContentsKey>> unused_;  // by unused_since; some used again
  uint64_t unused_bytes_ = 0, unused_count_ = 0;
  // The buffers with contents, by them and their size and usage; those nothing
  // uses, the longest unused first.
  using BufferKey = std::array<uint64_t, 3>;
  static BufferKey KeyOf(const BufferDesc& d) { return {d.contents, d.size, d.usage}; }
  std::map<BufferKey, BufferObject*> shared_buffers_;
  std::list<BufferObject*> unused_buffers_;
  uint64_t unused_buffer_bytes_ = 0;
  void DeleteBuffer(BufferObject* b);
  void DropUnusedBuffers();
  // The debug flags' clocks (seconds counted by frames' steady clock).
  double next_test_reset_ = 0.0, next_test_resize_ = 0.0;
  bool test_resized_ = false;  // the back buffer at 960x540 (--d3d9_test_resize_every_s)
  std::vector<Frame> frames_;
  uint32_t frame_index_ = 0;
  bool in_scene_ = false;

  std::unordered_map<PipelineDesc, std::unique_ptr<PipelineObject>, DescHash> pipelines_;
  std::unordered_map<std::string, std::unique_ptr<char>> resource_layouts_;
  std::vector<std::unique_ptr<SamplerObject>> samplers_;
  std::vector<std::unique_ptr<ShaderObject>> shaders_;
  // The device's shaders by their HLSL (the programs share many): a slow
  // PC's driver takes about 10 ms to make one.
  std::unordered_map<const char*, ComPtr<IDirect3DVertexShader9>> vertex_shaders_;
  std::unordered_map<const char*, ComPtr<IDirect3DPixelShader9>> pixel_shaders_;

  // What's bound.
  PipelineObject* pipeline_ = nullptr;
  bool pipeline_dirty_ = true, streams_dirty_ = true;
  ImageObject* color_image_ = nullptr;
  ImageObject* depth_image_ = nullptr;
  bool in_pass_ = false;
  // The renderer's viewport (any size or place), and the one D3D9 is given:
  // whole pixels within the target. Vertex c95 makes up the difference and
  // D3D9's half pixel (docs/d3d9-shaders.md, "Position fix").
  Viewport wanted_viewport_{};
  D3DVIEWPORT9 viewport_{};
  float position_fix_[4] = {};  // as last set (zeros: never yet)
  RECT scissor_{};
  Extent2D target_size_{};  // the bound color target's
  float bias_constant_ = 0.0f, bias_slope_ = 0.0f;
  float blend_constants_[4] = {1.0f, 1.0f, 1.0f, 1.0f};
  BufferObject* vertex_buffer_ = nullptr;
  uint32_t vertex_buffer_count_ = 0;
  uint64_t vertex_offsets_[16] = {};
  BufferObject* index_buffer_ = nullptr;
  uint64_t index_offset_ = 0;
  bool index_32bit_ = false;
  const TextureSetObject* stage_sets_[2] = {};
  bool textures_dirty_ = true;
  // The device's states as set (unknown: kUnknown).
  static constexpr DWORD kUnknown = 0xDEADBEEF;
  DWORD render_states_[256];
  DWORD sampler_states_[16][14];
  IDirect3DBaseTexture9* textures_[16];
  IDirect3DVertexShader9* bound_vertex_shader_ = nullptr;
  IDirect3DPixelShader9* bound_pixel_shader_ = nullptr;
  IDirect3DVertexDeclaration9* bound_declaration_ = nullptr;
  IDirect3DSurface9* bound_color_ = nullptr;
  IDirect3DSurface9* bound_depth_ = nullptr;
  // Streams, indices, viewport and scissor as last set, so a set that
  // repeats them is skipped (a call through the runtime each otherwise).
  struct StreamBinding {
    IDirect3DVertexBuffer9* buffer = nullptr;
    UINT offset = 0, stride = 0;
  };
  StreamBinding bound_streams_[16];
  IDirect3DIndexBuffer9* bound_indices_ = nullptr;
  D3DVIEWPORT9 bound_viewport_{};
  RECT bound_scissor_{};
  bool viewport_known_ = false, scissor_known_ = false;
  // The bound material's alpha test (gpu::CompareOp, 7: none).
  uint32_t alpha_function_ = 7;
  float alpha_reference_ = 0.0f;

  // --remix (docs/remix.md). The 3D view's draws, and the UI's after them, go
  // into the back buffer with this depth, not into the pass's targets.
  void NoteBlock(const PipelineObject& p, int slot, const uint8_t* data, uint32_t bytes);
  bool Redirect(const PipelineObject& p);
  void SetRemixTransforms(Family family);
  void EndRemixScene();
  void DumpBackBuffer(const std::string& path);
  void BindFixedFunction(const PipelineObject& p);
  ComPtr<IDirect3DTexture9> white_;
  // An indexed world draw's own mesh: only its vertices, as position, normal and
  // texture coordinates. (Remix goes through all from a draw's least index to its
  // greatest, and the course's draws share large buffers.) Made once.
  struct RemixMesh {
    ComPtr<IDirect3DVertexBuffer9> vertices;
    ComPtr<IDirect3DIndexBuffer9> indices;
    UINT vertex_count = 0;
    float center[3]{}, radius = 0.0f;  // as its positions are
  };
  // The buffers, their uploads' counts, and the draw's numbers.
  using RemixMeshKey = std::tuple<const BufferObject*, uint64_t, uint64_t, const BufferObject*,
                                  uint64_t, UINT, UINT, int32_t, const ShaderObject*>;
  const RemixMesh* RemixMeshOf(UINT start, UINT count, int32_t base_vertex);
  void LogRemixDraw(const RemixMesh& mesh, UINT primitives);
  uint32_t remix_draw_ = 0;  // the frame's mesh draws so far
  std::map<RemixMeshKey, RemixMesh> remix_meshes_;
  ComPtr<IDirect3DVertexDeclaration9> remix_mesh_declaration_;
  uint64_t remix_mesh_vertices_ = 0, remix_range_vertices_ = 0;
  // The bound material's: texture offsets, color, and a car's paint.
  float remix_offset_[2][2]{}, remix_color_[2][4]{};
  ComPtr<IDirect3DSurface9> remix_depth_;
  D3DMATRIX remix_view_{}, remix_projection_{}, remix_world_{};
  float remix_light_[4][4]{};  // the headlights: position, falloff, direction, color
  bool remix_camera_ = false, remix_world_drawn_ = false, remix_ui_begun_ = false, redirected_ = false;
  std::string remix_window_;  // its state, as last logged
  uint32_t remix_frames_ = 0, remix_draws_[6] = {};

  // The player's headlights on the course (dx9_ff_shaders/course.hlsl): the
  // beam without and with the game's mask, and its reach. Made again when the
  // light's shape, or the mask, isn't what they were made for.
  struct BeamShape {
    float falloff[3];
    float cone[2];          // the cosine it ends at, 1 / (its width in cosines)
    float half_extent[2];   // the projection's, at distance 1
    bool operator==(const BeamShape&) const = default;
  };
  BeamShape beam_shape_{};
  ComPtr<IDirect3DTexture9> beams_[2], reach_;
  const ImageObject* beam_mask_ = nullptr;
  bool projected_[4] = {};

  // The backend's own.
  ComPtr<IDirect3DVertexShader9> fullscreen_vertex_;
  ComPtr<IDirect3DVertexDeclaration9> fullscreen_declaration_;
  ComPtr<IDirect3DVertexBuffer9> fullscreen_corners_;
  ComPtr<IDirect3DPixelShader9> copy_, matrix_, channel_, from_alpha_, movie_, clear_;
  std::vector<uint8_t> constant_scratch_;
  // What each stage's float constants hold on the device (the shadows):
  // uploads send only the registers that differ. The own passes overwrite
  // pixel c0 onward and put them back after.
  float vertex_constants_[256][4] = {};
  float pixel_constants_[256][4] = {};
  uint32_t own_constants_used_ = 0;  // pixel registers an own pass overwrote
  // A color target for depth-only passes and depth clears (D3D9 needs one
  // bound): the 'NULL' format where the driver has it, by size.
  D3DFORMAT null_format_ = D3DFMT_X8R8G8B8;
  std::unordered_map<uint64_t, ComPtr<IDirect3DSurface9>> dummy_targets_;
  IDirect3DSurface9* DummyTarget(const ImageObject& depth);

  struct Counts {
    uint64_t draws = 0, own_draws = 0, constant_uploads = 0, constant_registers = 0;
    uint64_t swizzle_refreshes = 0;
    uint64_t texture_sets = 0;
    uint32_t frames = 0;
  } counts_;
  // --log_memory_use (DescribeMemoryBudget): buffers' bytes, ours (buffers,
  // buffer_bytes: those that still have their own copy) and D3D9's.
  struct MemoryCounts {
    uint64_t buffers = 0, buffer_bytes = 0, host_visible_bytes = 0;
    uint64_t vertex_buffers = 0, vertex_bytes = 0, index_buffers = 0, index_bytes = 0;
  } memory_;
  std::unordered_set<std::string> warned_;
  // Logs `message` once (a warning).
  void WarnOnce(const std::string& message);
};

}  // namespace gpu::dx9_ff
