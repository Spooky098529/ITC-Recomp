// The graphics API under the renderer (docs/d3d11-backend.md, "The design"):
// what the renderer's logic asks of Vulkan or Direct3D 11. The renderer
// (src/native/) holds only this and gpu:: types.
// Render thread only, but where a call says otherwise.

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

#include <SDL3/SDL.h>

#include "gpu/types.h"

namespace gpu {

class Backend {
 public:
  virtual ~Backend() = default;

  // The window's flags this API needs (SDL_WINDOW_VULKAN).
  virtual SDL_WindowFlags WindowFlags() const = 0;
  // On the main thread, once the window is made: what must be made there
  // (Vulkan's instance and surface). Returns an error, or empty.
  virtual std::string AttachWindow(SDL_Window* window) = 0;
  // The device and swapchain. False if the backend can't run.
  virtual bool Init() = 0;
  // On the main thread, before AttachWindow: --exclusive_fullscreen's display
  // mode in pixels and its refresh rate (a fraction). True if the backend sets
  // it itself (D3D11: DXGI's exclusive state; D3D9: the device's), and SDL
  // leaves the display mode alone; false: SDL sets it on the window.
  virtual bool TakeDisplayMode(uint32_t width, uint32_t height, uint32_t refresh_numerator,
                               uint32_t refresh_denominator) {
    return false;
  }
  // Where it keeps what it makes once for this device and driver (Vulkan's
  // pipeline cache; empty: nowhere): read now, written as it grows.
  virtual void OpenDiskCache(const std::filesystem::path& directory) = 0;

  // The swapchain's size (the window's, in pixels).
  virtual Extent2D OutputSize() const = 0;
  // The window's size changed (any thread): the swapchain is made again
  // before the next present.
  virtual void WindowResized() = 0;

  // A frame's recording begins once its slot's earlier frame is done on the
  // GPU. Returns the slot (0 to frames in flight - 1).
  virtual uint32_t BeginFrame() = 0;
  // Ends the frame: shows `size` of `shown` (in its copy source usage),
  // fitted to the window with black bars, and submits. False if nothing
  // could be shown (no swapchain image now).
  virtual bool EndFrame(Image* shown, Extent2D size) = 0;
  // Waits for all submitted work.
  virtual void WaitIdle() = 0;

  // What the device allows: the alignment of a constant block's offset in
  // its buffer (BindResources), and whether a format's images can be
  // sampled with linear filtering.
  virtual uint32_t ConstantsAlignment() const = 0;
  // Whether BindResources copies the constant blocks out where they are
  // (`sources`) rather than the shaders reading the buffer: then the buffer's
  // bytes needn't be written for it (D3D11 without constant buffer offsets).
  virtual bool CopiesConstantsAtBind() const { return false; }
  // A region of `buffer` written anew every frame: `slots` slots of
  // `slot_bytes` from `start`, one a frame in flight (the slot of the frame
  // BeginFrame began), bound as vertices and indices only. A backend may keep
  // it in memory of its own for such uploads (D3D11: a dynamic buffer).
  virtual void SetStreamRegion(Buffer* buffer, uint64_t start, uint64_t slot_bytes,
                               uint32_t slots) {}
  virtual bool CanFilter(Format format) const = 0;
  // The most samples, up to `wanted` (a power of 2), an image of `format`
  // can have as a target that is sampled and copied (1 at least).
  virtual uint32_t MaxSamples(Format format, uint32_t wanted) const = 0;
  // The largest width or height a 2D image can have, and the most layers an
  // image array can have (D3D11 at feature level 10_x: 8192 and 512).
  virtual uint32_t MaxImageSize() const = 0;
  virtual uint32_t MaxArrayLayers() const = 0;
  // The driver's own count of this process's GPU memory and its budget, for
  // the log (Vulkan's VK_EXT_memory_budget, DXGI's QueryVideoMemoryInfo on
  // Windows 10 and later); empty where the driver can't say.
  virtual std::string DescribeMemoryBudget() { return {}; }

#if defined(ITC_ENHANCED_RENDERING)
  // Ray tracing (docs/ray-tracing.md): whether this backend traces rays, and
  // the memory a bottom level structure of `count` geometries would take
  // (asked of the driver; nothing is made). Nothing on the others.
  virtual bool TracesRays() const { return false; }
  virtual TraceSizes SizeTriangles(const TraceTriangles* geometries, uint32_t count) const {
    (void)geometries;
    (void)count;
    return {};
  }

  // A mesh for rays: its structure is built in a later SetTraceInstances (its
  // buffers uploaded by then), from buffers that stay until it's built.
  virtual TraceMesh* CreateTraceMesh(const TraceTriangles* geometries, uint32_t count) {
    (void)geometries;
    (void)count;
    return nullptr;
  }
  // After the frames in flight are done with it.
  virtual void DestroyTraceMesh(TraceMesh* mesh) { (void)mesh; }
  virtual bool TraceMeshReady(const TraceMesh* mesh) const {
    (void)mesh;
    return false;
  }
  // A buffer's address for the shaders (TraceTables), 0 with no rays.
  virtual uint64_t BufferAddress(Buffer* buffer) const {
    (void)buffer;
    return 0;
  }
  virtual uint32_t MaxTraceTextures() const { return 0; }
  // Before SetTraceInstances: what the frame's hits are shaded from.
  virtual void SetTraceTables(const TraceTables& tables) { (void)tables; }
  // Once a frame, before its first pass: what the frame's rays see (meshes
  // not built yet are left out).
  virtual void SetTraceInstances(const TraceInstance* instances, uint32_t count) {
    (void)instances;
    (void)count;
  }
  // The rays' scene seen from a camera, over `area` of `target` (a color
  // target). False if there's none this frame.
  virtual bool DrawTraceView(Image* target, const Rect& area, const TraceView& view) {
    (void)target;
    (void)area;
    (void)view;
    return false;
  }
  // The cars' shadows from the street lamps (glsl/rt/lamp_shadows.frag) over the
  // open pass, whose color target has these; its state is to be set again
  // after. False if they weren't drawn.
  virtual bool DrawLampShadows(const TraceView& view, Format color, bool depth, uint32_t samples,
                               const Rect& area) {
    (void)view;
    (void)color;
    (void)depth;
    (void)samples;
    (void)area;
    return false;
  }
  // The denoiser of the light from around (glsl/rt/denoise.comp), for a main view that size.
  // Before SetTraceTables: false for none; `kept`, whether the last Denoise's light is still there.
  virtual bool PrepareDenoiser(Extent2D size, bool* kept) {
    (void)size, (void)kept;
    return false;
  }
  virtual uint32_t DenoisedTexture() const { return 0; }  // its result's number in the textures
  // After SetTraceInstances, outside a pass, with RaysReady.
  struct DenoiseRun {
    int32_t light = 16;       // how many pixels of each 4 x 4 trace the light from around
    int32_t reflections = 0;  // and the road's reflections, 0 for none
    bool shadows = false;     // how open each place is too, for --rt_ambient_shadows
  };
  virtual void Denoise(const DenoiseRun& run) { (void)run; }
#if defined(ITC_ENHANCED_RENDERING)
  // Whether it draws from places measured from the main camera (docs/camera-relative.md): the game
  // then hands those over in place of the world's. The answer doesn't change while it runs.
  virtual bool SupportsPreciseVertices() const { return false; }
#endif
  // The 3D view drawn smaller, made the frame's size (docs/ray-tracing.md, step 17). Outside a
  // pass, after the view's draws: its picture upscaled (a float image in its sampled use, the
  // backend's own), null if it can't be.
  virtual bool CanUpscale() const { return false; }
  // Whether the 3D view's camera is worked out from the frame's draws (native/upscale_scene.h), for
  // the lamps' light and shadows as well as an upscaler. Not asked of one that TracesRays.
  virtual bool KnowsView() const { return CanUpscale(); }
  // What a backend without rays has in place of `numbers`: the cameras (glsl/enhanced/motion.glsl's
  // Numbers, columns), and the cars' parts that moved, to be drawn again for their own motion.
  struct UpscaleCamera {
    float to_last[16], last_from_world[16], to_world[16];
    float eye[4], last_eye[4], size_shift[4], turned[4];
  };
  struct UpscalePart {
    Buffer* vertices = nullptr;  // positions first, three floats
    Buffer* indices = nullptr;
    uint64_t vertex_offset = 0, index_offset = 0;
    uint32_t stride = 0;
    bool index_32bit = true;
    uint32_t first_index = 0, index_count = 0;
    int32_t base_vertex = 0;
    float to_clip[16] = {};  // columns
    float change[12] = {};   // its place then minus now, rows
  };
  struct UpscaleRun {
    Image* color = nullptr;  // the view's, one sample, and its depth
    Image* depth = nullptr;
    Extent2D color_size{}, output{};
    float jitter[2] = {};  // how far the view's draws were moved, in its pixels, y down
    uint32_t numbers = 0;  // motion.comp's in the frame's `lights`
    const UpscaleCamera* camera = nullptr;
    const UpscalePart* parts = nullptr;
    uint32_t part_count = 0;
    bool reset = false;    // nothing to do with the last frame's
    bool show_motion = false;
    float sharpness = 0.0f;  // 0 (not sharpened) to 1
    float camera_near = 0.1f, camera_far = 10000.0f, camera_fov = 1.0f;  // fov: up and down, radians
    float frame_ms = 16.7f;
  };
  virtual Image* Upscale(const UpscaleRun& run) {
    (void)run;
    return nullptr;
  }
  // Variable rate shading (docs/ray-tracing.md, step 22): outside a pass, after the 3D view's draws
  // and Upscale, how coarsely the next frame's ray tracing shaders run in each part of it. The
  // rates as a picture with `show` (to copy from, `shown` its size), else null.
  struct RatesRun {
    Image* color = nullptr;   // the view's, one sample
    Image* motion = nullptr;  // UpscaleMotion's, or null
    Extent2D size{};
    float scale = 1.0f;          // its brightness for the screen's
    float cutoff = 0.015f;       // how much pixels shaded as one may differ
    float motion_factor = 0.01f; // how much more for each pixel moved in a frame
    bool reset = false;          // the last frame says nothing of the next: all at full rate
    bool show = false;
  };
  virtual Image* MakeShadingRates(const RatesRun& run, Extent2D* shown) {
    (void)run, (void)shown;
    return nullptr;
  }
  // The last Upscale's motion, null for none.
  virtual Image* UpscaleMotion() const { return nullptr; }
  // Ambient occlusion (docs/vulkan-enhanced.md): outside a pass, the view's color darkened by how
  // closed in each place is, from its depth. False if it couldn't be.
  struct OcclusionRun {
    Image* color = nullptr;  // the view's and its depth, of the same samples
    Image* depth = nullptr;
    Extent2D size{};
    // A place from the eye: (x * right + y * up + ahead) * its distance ahead, x and y the clip
    // space's, the distance 1 / (the depth * right[3] + up[3]).
    float right[4] = {}, up[4] = {}, ahead[3] = {};
    bool turned = false;     // far is 0 in the depth and near 1
    float jitter[2] = {};    // as UpscaleRun's
    bool turning = false;    // other places looked at each frame (an upscaler takes their mean)
    float reach = 1.0f;      // meters
    float strength = 1.0f;
    bool show = false;       // it alone
    uint32_t eye = 0, eyes = 1;  // two: in this eye's half of the images alone (the VR backend's DrawBeams)
  };
  virtual bool DrawOcclusion(const OcclusionRun& run) {
    (void)run;
    return false;
  }
  // What this frame's shaders with ShaderDesc::reads_lamps read, before its first pass. False: none
  // of them can be drawn with.
  virtual bool SetLamps(const void* data, uint32_t bytes) {
    (void)data;
    (void)bytes;
    return false;
  }
  // Shadow maps of the street lamps (docs/vulkan-enhanced.md), outside a pass and before SetLamps:
  // what's under each, straight down. The course's maps are kept until drawn again, the cars' are
  // all this frame's. False: there are none.
  static constexpr uint32_t kCourseMaps = 128, kCarMaps = 48, kCourseMapsAFrame = 8;
  struct ShadowMap {
    float lamp[3];
    uint32_t layer;
    const UpscalePart* parts;  // `to_clip` is to the world here; the cars' maps share the first's
    uint32_t part_count;
  };
  virtual bool DrawLampShadows(const ShadowMap* course, uint32_t course_count, const ShadowMap* cars,
                               uint32_t car_count) {
    (void)course, (void)course_count, (void)cars, (void)car_count;
    return false;
  }
  // The cars' headlights and tail lights (docs/vulkan-enhanced.md), as headlights.glsl has them.
  static constexpr uint32_t kMostHeads = 112, kHeadMaps = 32, kHeadBeams = 16;
  struct Headlight {
    float place[4], ahead[4], right[4], top[4], color[4], wide[4], shape[4];
  };
  // Their shadow maps, all this frame's, outside a pass and before SetLamps: `lights[i]` into
  // layer i. False: there are none.
  struct HeadlightMap {
    const UpscalePart* course = nullptr;  // `to_clip` is to the world here
    uint32_t course_count = 0;
    const UpscalePart* cars = nullptr;
    uint32_t car_count = 0;
  };
  virtual bool DrawHeadlightMaps(const Headlight* lights, const HeadlightMap* maps, uint32_t count) {
    (void)lights, (void)maps, (void)count;
    return false;
  }
  // In VR (docs/vulkan-vr.md): the draws after it, their positions times this (columns; null: as they
  // are), until it's given another. In a pass.
  virtual void SetEye(const float matrix[16]) { (void)matrix; }
  // The frame shown on a flat panel before each eye (left, top, right, bottom of each, 0 to 1 of the
  // eye's half); null: it's both eyes' pictures already.
  virtual void ShowFlat(const float rects[2][4]) { (void)rects; }
  // The street lamps' beams (docs/vulkan-enhanced.md), outside a pass: added to the view's color,
  // up to what its depth has. False if they couldn't be.
  struct BeamLamp {
    float place[4];  // from the eye, in meters, and how much of it shows
    float color[4] = {};
  };
  static constexpr uint32_t kMostBeams = 256;
  struct BeamRun {
    OcclusionRun view;        // its images, size and camera
    float to_clip[16] = {};   // from a place from the eye, columns
    const BeamLamp* lamps = nullptr;
    uint32_t lamp_count = 0;
    float strength = 1.0f;
    const Headlight* heads = nullptr;  // their places from the eye; at most kHeadBeams
    uint32_t head_count = 0;
  };
  virtual bool DrawBeams(const BeamRun& run) {
    (void)run;
    return false;
  }
  // The frame's 3D picture and its depth kept for the next frame's cars to reflect
  // (docs/vulkan-enhanced.md), outside a pass: ShaderDesc::reads_lamps' shaders read them.
  struct CarMirrorRun {
    Image* picture = nullptr;
    Image* depth = nullptr;
    Extent2D picture_size{}, depth_size{};
    float scale = 1.0f;               // the picture's brightness for the shaders'
    float slope = 0.0f, add = 0.0f;   // a distance is 1 / (the depth * slope + add)
    bool turned = false;              // as OcclusionRun's
  };
  virtual bool KeepCarMirror(const CarMirrorRun& run) {
    (void)run;
    return false;
  }
  // The per-object motion blur (docs/vulkan-enhanced.md), outside a pass: first how the 3D view
  // moved, while its depth is there (`run`'s color and output unused), then the frame blurred by
  // it. False if it couldn't be.
  virtual bool PrepareMotionBlur(const UpscaleRun& run) {
    (void)run;
    return false;
  }
  struct MotionBlurRun {
    Image* frame = nullptr;  // one sample
    Extent2D size{};
    float open = 0.25f;      // half the time the shutter is open, in frames
    bool show = false;       // the blur's length alone
  };
  virtual bool DrawMotionBlur(const MotionBlurRun& run) {
    (void)run;
    return false;
  }
  // Whether this frame's scene can be traced (SetTraceInstances made it).
  virtual bool RaysReady() const { return false; }
  // After BindPipeline of one whose pixel shader traces_rays: its push
  // constants (16 bytes at most).
  virtual void SetRayConstants(const void* data, uint32_t bytes) {
    (void)data;
    (void)bytes;
  }
  virtual std::string DescribeTrace() const { return {}; }
  // --rt_count_pixels, in a pass: the pixel shader runs of the draws between the two are
  // counted, and logged.
  virtual void CountPixels(bool count) { (void)count; }
#endif

  // A sampler, kept for the backend's life (null if it can't be made).
  virtual Sampler* CreateSampler(const SamplerDesc& desc) = 0;

  // An image (null if it can't be made). `initial`: its texels to start
  // with, every layer's first level tightly packed one after another (then
  // ready to sample); without, its contents are undefined.
  virtual Image* CreateImage(const ImageDesc& desc, const void* initial = nullptr) = 0;
  // At once: the caller keeps it until the GPU is done with it.
  virtual void DestroyImage(Image* image) = 0;
  virtual const ImageDesc& Describe(const Image* image) const = 0;
  // Whether an image just made holds what ImageDesc::contents names already:
  // nothing is to be uploaded into it then.
  virtual bool HasContents(const Image* image) const {
    (void)image;
    return false;
  }
  // Before uploading anything but what ImageDesc::contents names into an image
  // made with it; all of its data is to be uploaded again.
  virtual void ForgetContents(Image* image) { (void)image; }
  // The device memory it holds, in bytes.
  virtual uint64_t MemorySize(const Image* image) const = 0;
  // Recorded in the frame: the image is next used for `usage`.
  virtual void Use(Image* image, Usage usage) = 0;
  // A buffer (null if it can't be made), destroyed at once.
  virtual Buffer* CreateBuffer(const BufferDesc& desc) = 0;
  // Whether a buffer just made holds what BufferDesc::contents names already:
  // nothing is to be uploaded into it then.
  virtual bool HasContents(const Buffer* buffer) const {
    (void)buffer;
    return false;
  }
  virtual void DestroyBuffer(Buffer* buffer) = 0;
  // A host-visible buffer's memory (null for the GPU's own).
  virtual uint8_t* Mapped(Buffer* buffer) = 0;
  virtual uint64_t MemorySize(const Buffer* buffer) const = 0;

  // Uploads from a host-visible staging buffer the caller keeps until the
  // frame is done, run before the frame's commands (whenever in the frame
  // they're asked for, in the order asked). An image is ready to sample
  // after (all of it, its contents before kept unless it was never
  // uploaded); a buffer's ranges are ready to draw from.
  virtual void UploadImage(Buffer* staging, Image* image, const ImageUpload* regions,
                           uint32_t count) = 0;
  virtual void UploadBuffer(Buffer* staging, Buffer* buffer, const BufferUpload& region) = 0;

  // A shader (null if it can't be made), kept for the backend's life.
  virtual Shader* CreateShader(const ShaderDesc& desc) = 0;
  // An image whose data is all uploaded, sent to the GPU now where the
  // driver would wait for its first draw (Direct3D 9's managed textures).
  virtual void SendImage(Image* image) { (void)image; }
  // Called in a frame, outside passes: the driver's put-off work for the two
  // shaders done now, by a draw of nothing with them (Direct3D 9; the others
  // do theirs with the pipeline).
  virtual void WarmShaders(Shader* vertex, Shader* pixel) {
    (void)vertex;
    (void)pixel;
  }
  // The pipeline for `desc`, made the first time (`made` set then) and
  // kept; null if it can't be made.
  virtual Pipeline* GetPipeline(const PipelineDesc& desc, bool* made = nullptr) = 0;

  // A stage's texture set for this frame: `shader`'s views (in its
  // textures' order) and samplers (null shader: none). The same contents
  // give the same set within a frame (`found` set then).
  virtual TextureSet* MakeTextureSet(Shader* shader, ShaderStage stage, View* const* views,
                                     uint32_t view_count, Sampler* const* samplers,
                                     uint32_t sampler_count, bool* found = nullptr) = 0;
  // Sets MakeTextureSet returned in an earlier frame of the frame slot being
  // recorded (BeginFrame's) may be bound again while this is the same as
  // when they were made: it changes when the slot's sets are let go. 0:
  // sets last only their frame.
  virtual uint64_t TextureSetGeneration() const { return 0; }

  // `buffer` (a host-visible uniform buffer) as the draws' four constant
  // blocks (system, vertex floats, pixel floats, bool/loop), each
  // `ranges[i]` bytes at the offsets BindResources gives. Once a buffer.
  virtual bool DescribeConstants(Buffer* buffer, const uint32_t ranges[4]) = 0;
  // Pipelines with the same value keep the resources bound for one
  // (BindResources) bound for the other.
  virtual const void* ResourceLayout(Pipeline* pipeline) const = 0;
  // In a pass: the draw's texture sets and constant blocks, for `pipeline`.
  // `sizes` (or null: their whole ranges) are the bytes written at each
  // offset, the most a shader reads there. `sources` (or null: the buffer at
  // the offsets) are where those bytes are, for a backend that
  // CopiesConstantsAtBind; others read the buffer.
  virtual void BindResources(Pipeline* pipeline, TextureSet* vertex, TextureSet* pixel,
                             Buffer* constants, const uint32_t offsets[4],
                             const uint32_t sizes[4], const uint8_t* const sources[4]) = 0;

  // Uniform blocks kept on the GPU (docs/archived_docs/shader-rework.md, "Step 2's
  // design"), for the draws that don't come from the replay: made once (with
  // `initial` bytes, or zeros), rewritten only when their owner changes them.
  // `changes`: UpdateBlock may be called (at most once a frame, after
  // BeginFrame); else the block is set once. At most kMaxBlockSize bytes.
  static constexpr uint32_t kMaxBlockSize = 16384;
  virtual Block* CreateBlock(uint32_t size, const void* initial, bool changes) = 0;
  // From this frame's draws on, `size` bytes of new contents.
  virtual void UpdateBlock(Block* block, const void* data, uint32_t size) = 0;
  // After the frames in flight are done with it.
  virtual void DestroyBlock(Block* block) = 0;
  // In a pass: the draw's texture sets and its four blocks (bindings 0-3,
  // the same slots as BindResources' blocks; null: nothing the shaders
  // read), for `pipeline`.
  virtual void BindBlocks(Pipeline* pipeline, TextureSet* vertex, TextureSet* pixel,
                          Block* const blocks[4]) = 0;

  // A pass drawing into `color` and `depth` (either may have no image)
  // within `area`, until EndPass. Copies, clears, uploads and Use aren't
  // made inside one.
  virtual void BeginPass(const PassTarget& color, const PassTarget& depth, const Rect& area) = 0;
  virtual void EndPass() = 0;

  // In a pass: the draw's dynamic state, pipeline, vertex and index
  // buffers, and the draws.
  virtual void SetViewport(const Viewport& viewport) = 0;
  virtual void SetScissor(const Rect& scissor) = 0;
  virtual void SetDepthBias(float constant, float slope) = 0;
  virtual void SetBlendConstants(const float constants[4]) = 0;
  virtual void BindPipeline(Pipeline* pipeline) = 0;
  // Bindings 0 to count - 1, all from `buffer`, at `offsets`.
  virtual void BindVertexBuffers(Buffer* buffer, uint32_t count, const uint64_t* offsets) = 0;
  virtual void BindIndexBuffer(Buffer* buffer, uint64_t offset, bool index_32bit) = 0;
  virtual void Draw(uint32_t vertices, uint32_t instances, uint32_t first_vertex,
                    uint32_t first_instance) = 0;
  virtual void DrawIndexed(uint32_t indices, uint32_t instances, uint32_t first_index,
                           int32_t base_vertex, uint32_t first_instance) = 0;

  // In the frame, outside passes, the images in their copy usages (the
  // cleared one copy destination). Level 0, layer 0.
  // A color image cleared to `bits` (four floats or integers).
  virtual void ClearColor(Image* image, const uint32_t bits[4]) = 0;
  // A depth image's depth and/or stencil cleared.
  virtual void ClearDepthStencil(Image* image, float depth, uint32_t stencil, bool clear_depth,
                                 bool clear_stencil) = 0;
  // The top-left `width` x `height` copied as is (all aspects).
  virtual void CopyImage(Image* source, Image* dest, uint32_t width, uint32_t height) = 0;
  // `levels` levels of `source`'s layer `source_layer` into `dest`'s layer
  // `dest_layer` (the same format and size): source in kCopySource, dest
  // kCopyDest.
  virtual void CopyImageLayer(Image* source, uint32_t source_layer, Image* dest,
                              uint32_t dest_layer, uint32_t levels) = 0;
  // `from` scaled into `to` with `filter` (color).
  virtual void BlitImage(Image* source, const Rect& from, Image* dest, const Rect& to,
                         Filter filter) = 0;
  // A multisampled image's top-left `width` x `height` averaged into `dest`.
  virtual void ResolveImage(Image* source, Image* dest, uint32_t width, uint32_t height) = 0;
  // As UploadImage, but here in the frame (the image a copy destination).
  virtual void CopyBufferToImage(Buffer* buffer, Image* image, const ImageUpload* regions,
                                 uint32_t count) = 0;
  // The top-left `width` x `height` (a depth image's depth) into `buffer`
  // at `offset`, rows tightly packed: read once the frame is done (a
  // host-visible buffer).
  virtual void CopyImageToBuffer(Image* image, Buffer* buffer, uint64_t offset, uint32_t width,
                                 uint32_t height) = 0;

  // A view for sampling (null if it can't be made), destroyed at once.
  virtual View* CreateView(Image* image, const ViewDesc& desc) = 0;
  virtual void DestroyView(View* view) = 0;

  // The renderer's own passes, each backend with its own shaders (made
  // from the same GLSL). In the frame, outside passes (each its own).
  // A resolve, the source in its sampled usage (depth sampled for a depth
  // image), the destination a color target. False if it couldn't be drawn.
  virtual bool DrawResolve(const ResolveDraw& draw) = 0;
  // A movie's frame from its three planes (Y, half-size U and V; R8,
  // sampled) over `area` of `target` (a color target), as BT.709.
  virtual bool DrawMovie(Image* const planes[3], Image* target, const Rect& area) = 0;
  // `image`'s top-left `size` (RGBA16F, in its storage usage) through the
  // display's gamma table (256 entries out of 1023, the same for R, G and
  // B), in place. The table is read once: the same every call.
  virtual bool ApplyGamma(Image* image, Extent2D size, const uint16_t table[256]) = 0;
  // The draw ID pass's pipeline for a draw's: its vertex shader, geometry
  // and depth state, writing a number (SetDrawId) into an R32Uint target
  // over a D32Float one, one sample; bound with the draw's vertex
  // textures and constants (BindResources, no pixel textures).
  virtual Pipeline* GetIdPipeline(const PipelineDesc& desc) = 0;
  // In a pass, with an ID pipeline bound: the number its draws write.
  virtual void SetDrawId(uint32_t id) = 0;
};

}  // namespace gpu
