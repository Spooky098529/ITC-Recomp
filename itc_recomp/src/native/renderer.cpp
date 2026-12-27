#include <format>
#include "renderer.h"
#include "draws/camera_relative.h"
#include "draws/draws.h"
#include "debug/render_phases.h"
#include "debug/slow_frames.h"
#include <optional>
#include "render/state.h"
#include "frame_costs.h"
#if defined(ITC_MODDING_ENABLED)
#include "mods/overlay.h"
#endif
#include "base/log.h"

#include "buffers.h"
#include "gpu_memory.h"
#include "app_window.h"
#include "display/display.h"
#include "state.h"

#include "passes.h"
#include "frame_pacing/game_messages.h"
#if !defined(ITC_WIN_X86)
#include "gpu/vulkan/backend.h"  // the backend made (Init)
#if defined(ITC_ENHANCED_RENDERING)
#include "gpu/vulkan-enhanced/backend.h"
#include "gpu/vulkan-vr/backend.h"
#include "gpu/vulkan-rt/backend.h"
#include "vr/openxr.h"
#include "vr/vr.h"
#endif
#endif
#if defined(_WIN32)
#if !defined(ITC_WIN_X86)
#include "gpu/d3d11/backend.h"
#include "gpu/d3d11/submit_thread.h"
#endif
#include "gpu/d3d9/backend.h"
#include "native/scene_programs.h"
#endif

#include "guest.h"
#include "debug/state_digest.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <deque>
#include <mutex>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <future>
#include <memory>
#include <string>
#include <vector>
#include "base/log.h"
#include "base/flags.h"
#include "memory/mapping.h"

#if defined(ITC_ENHANCED_RENDERING)
ITC_FLAG_BOOL(force_precise_vertices, false, "Debug",
              "Hand over places measured from the camera whatever the renderer answers (a test of "
              "the game's side: what isn't switched yet is drawn wrong)");
#endif
ITC_FLAG_BOOL(log_gpu_memory, false, "ITC",
              "Log every 5 s the GPU memory the native renderer holds, by what it's for, "
              "and its counts of views, samplers, descriptor pools and pipelines (to find "
              "what grows from race to race)");
ITC_FLAG_BOOL(log_memory_use, false, "ITC",
              "Log every 5 s the resident memory by block (the heap, the image, the "
              "physical memory: touched pages) and the process's resident set, with the "
              "renderer's GPU memory (docs/archived_docs/pc-renderer.md, step 0)");
ITC_FLAG_BOOL(native_renderer_validation, false, "ITC",
              "Enable the Vulkan validation layer for the native renderer, if installed");
ITC_FLAG_BOOL(d3d11_as_windows_7, false, "ITC",
              "D3D11: leave out what Windows 7 lacks even where it's there (Direct3D 11.1: "
              "ClearView and constant buffer offsets; the flip model swap chain), to test "
              "those paths");
ITC_FLAG_STRING(d3d11_feature_level, "", "ITC",
                "D3D11: make the device at this feature level alone (11_0, 10_1 or 10_0), to "
                "test the Direct3D 10-class paths; empty: the highest the GPU has");
ITC_FLAG_BOOL(d3d11_warp, false, "ITC",
              "D3D11: make the device on WARP, Microsoft's software rasterizer (strict about "
              "feature level rules), rather than the GPU");
ITC_FLAG_BOOL(d3d11_sized_constant_blocks, true, "ITC",
              "D3D11 without constant buffer offsets (Windows 7): each draw's constant blocks "
              "in a buffer sized to what it wrote (256 bytes to 64 KB) rather than one as big "
              "as the largest block, so each discard renames less of the driver's memory");
ITC_FLAG_BOOL(d3d11_wait_without_flush, true, "ITC",
              "D3D11: wait for a frame (timestamps and WaitIdle only) polling the GPU without "
              "flushing after the first poll, "
              "sleeping after a millisecond, rather than flushing and yielding on every poll");
ITC_FLAG_BOOL(vsync, false, "ITC",
              "Each frame waits for its own screen refresh, none replaced by the next before "
              "it was shown (Direct3D 11: a sync interval of 1; Vulkan: FIFO presents)");
ITC_FLAG_BOOL(log_present_timing, false, "ITC",
              "Direct3D 11 with Aero: log once a second where presents landed against the "
              "screen's refreshes, frames never shown and refreshes with no new frame (needs "
              "--log_level=info)");
ITC_FLAG_BOOL(d3d11_submit_thread, true, "ITC",
              "D3D11: make the context's calls (state, draws, uploads, the present) on a "
              "thread of their own, recorded by the render thread (frees about a quarter of "
              "the render thread on old CPUs; the GPU's work starts up to a frame later)");
ITC_FLAG_INT32(native_renderer_show_resolve, -1, "ITC",
               "Show the frame's nth resolve destination in the native renderer's window "
               "instead of the main view (a debugging aid; -1 for the main view)");

ITC_FLAG_BOOL(native_renderer_serialize, false, "ITC",
              "Wait for the GPU to finish each frame before recording the next (a "
              "debugging aid: rules out frames in flight sharing data)");
ITC_FLAG_BOOL(native_renderer_hand_over_resolves, true, "ITC",
              "Hand a pass's image to its resolve's destination texture when the resolve is a "
              "whole-image copy from a single-sample target, instead of copying "
              "(docs/archived_docs/pc-renderer.md, step 4)");
ITC_FLAG_BOOL(light_trails, true, "ITC",
              "Draw the trails behind lights (the glow's afterimage); false skips it "
              "(post_effects/record.cpp)");
ITC_FLAG_BOOL(car_light_trails, true, "ITC",
              "Draw the red trails behind the cars' lights (particle effect C); false "
              "skips their emit, update and draw (race_overlays.cpp)");
ITC_FLAG_BOOL(light_bloom, true, "ITC",
              "Draw the glow around lights (its halo and star streaks); false skips it "
              "(post_effects/record.cpp)");
ITC_FLAG_BOOL(motion_blur, true, "ITC",
              "Draw the game's velocity-based motion blur; false leaves the frame unblurred "
              "(post_effects/record.cpp)");
ITC_FLAG_BOOL(native_renderer_base_level_only, false, "ITC",
              "Sample only each texture's first level (a debugging aid)");
ITC_FLAG_BOOL(native_renderer_verify_textures, false, "ITC",
              "Hash every texture used each frame, logging and reloading those whose "
              "memory changed with no memcpy write recorded (a debugging aid)");
ITC_FLAG_INT32(native_renderer_dump_at_tick, 0, "ITC",
               "With native_renderer_dump: dump at this race tick (counted from the race's "
               "start, as --state_digest counts) instead of 10 s into the race, so runs of "
               "different builds or backends dump the same moment (a debugging aid)");
ITC_FLAG_INT32(native_renderer_dump_every, 0, "ITC",
               "With native_renderer_dump: dump only the frame itself (the shown image) every "
               "this many seconds of a race (a debugging aid)");
ITC_FLAG_STRING(native_renderer_dump, "", "ITC",
                "Directory to dump frames into, as PFM files (the shown image, the frame's "
                "resolves, then the frame with textures hidden): once 600 frames into a race, "
                "and again whenever a file named 'now' appears in it (a debugging aid; see "
                "docs/renderer.md)");
ITC_FLAG_INT32(tick_replay_dump_frames, 0, "ITC",
               "With native_renderer_dump: instead of the timed dump, the shown image of this "
               "many consecutive frames into its sequence/ folder (a debugging aid: frames "
               "compared between builds)");
#if defined(ITC_ENHANCED_RENDERING)
// (Turned off for vulkan-vr: Renderer::Init. In passes.cpp.)
ITC_FLAG_DECLARE(bool, ao);
ITC_FLAG_DECLARE(bool, car_screen_reflections);
ITC_FLAG_DECLARE(std::string, upscaler);
#define ENHANCED_RENDERERS                                                                     \
  "vulkan-rt (Vulkan with ray tracing; docs/ray-tracing.md), vulkan-enhanced (Vulkan with "    \
  "upscaling and better lighting; docs/vulkan-enhanced.md), vulkan-vr (races in a VR "      \
  "headset; docs/vulkan-vr.md), "
#else
#define ENHANCED_RENDERERS ""
#endif
ITC_FLAG_STRING(renderer, "vulkan", "ITC",
                "The graphics API: vulkan, "
                ENHANCED_RENDERERS
                "d3d11 (Windows only; "
                "docs/d3d11-backend.md) or d3d9 "
                "(Windows only, an experiment for shader model 3 GPUs; docs/d3d9-backend.md)");
ITC_FLAG_INT32(width, 0, "ITC",
               "Window width in pixels (in fullscreen, the drawing width); 0: 1280, or "
               "from height at 16:9");
ITC_FLAG_INT32(height, 0, "ITC",
               "Window height in pixels (in fullscreen, the drawing height); 0: 720, or "
               "from width at 16:9");
// The SDK's (it also makes the SDK's own window, hidden in exclusive mode,
// fullscreen); ours follows it.
// The SDK's until A4, same name and default (itc.toml sets it false).
ITC_FLAG_BOOL(fullscreen, true, "UI/Window", "Start the window in fullscreen mode");
ITC_FLAG_BOOL(fill_screen, true, "UI/Window",
              "Draw the game in the window's shape, 5:4 to 21:9, instead of 16:9 with black bars: a "
              "wider one shows more at the sides, a narrower one more above and below (the HUD, menus and "
              "movies stay 16:9, in the middle; not in VR)");
ITC_FLAG_BOOL(exclusive_fullscreen, false, "UI/Window",
              "Fullscreen switches the display mode: --width/--height's resolution, or the screen's own, at its "
              "highest refresh rate; otherwise borderless at the desktop's mode");
ITC_FLAG_BOOL(capture_mouse, false, "UI/Window",
              "Hide the mouse cursor and keep it inside the window while it has focus (the "
              "game doesn't use the mouse)");

namespace native {

// Render thread: the frame's packet of our own draws (draws/draws.h), from
// the replay's start to the frame's BeginFrame.
const draws::Packet* g_scene_packet = nullptr;

namespace {

using Clock = std::chrono::steady_clock;

constexpr uint32_t kFramesInFlight = 2;
constexpr uint32_t kDefaultWidth = 1280, kDefaultHeight = 720;
// The widest or tallest of the game's surfaces (its frame's width).
constexpr uint32_t kLargestGuestSide = 1280;

// The window's size from --width and --height (one alone keeps 16:9).
gpu::Extent2D WindowSize() {
  int32_t width = ITC_FLAG(width), height = ITC_FLAG(height);
  if (width <= 0 && height <= 0) {
    return {kDefaultWidth, kDefaultHeight};
  }
  if (width <= 0) {
    width = (height * 16 + 8) / 9;
  } else if (height <= 0) {
    height = (width * 9 + 8) / 16;
  }
  return {uint32_t(width), uint32_t(height)};
}

// How many times the game's own resolution (1280x720 frame, 1024x576 3D
// view) is drawn (see "Resolution" in docs/archived_docs/native-renderer.md): in
// fullscreen with --width or --height, the largest that fits them;
// otherwise the largest that fits the window's pixels (`pixels`, the
// swapchain's size).
// The display mode the backend sets itself (gpu::Backend::TakeDisplayMode),
// in pixels: the window is at the desktop's size until it does.
gpu::Extent2D g_backend_display_mode{};

// With --fill_screen its two parts differ where the shape isn't 16:9, between 5:4 and 21:9
// (43:18, the widest screens sold as that); past those there are bars.
Scale ResolutionScale(gpu::Extent2D pixels) {
  bool sized = ITC_FLAG(width) > 0 || ITC_FLAG(height) > 0;
  gpu::Extent2D size = (ITC_FLAG(fullscreen) && !ITC_FLAG(exclusive_fullscreen) && sized) ||
                                !pixels.width || !pixels.height
                        ? WindowSize()
                        : pixels;
  if (ITC_FLAG(fullscreen) && g_backend_display_mode.width && g_backend_display_mode.height) {
    size = g_backend_display_mode;
  }
  Scale scale{float(size.width) / kDefaultWidth, float(size.height) / kDefaultHeight};
  constexpr float kWidest = 43.0f / 18.0f / (16.0f / 9.0f), kNarrowest = 5.0f / 4.0f / (16.0f / 9.0f);
  // (Within a pixel or so of 16:9, as 1366x768 is: 16:9.)
  const bool even = std::abs(scale.x / scale.y - 1.0f) < 0.003f;
  if (!ITC_FLAG(fill_screen) || even) {
    return {scale.Even(), scale.Even()};
  }
  scale.x = std::min(scale.x, scale.y * kWidest);
  scale.y = std::min(scale.y, scale.x / kNarrowest);
  return scale;
}

// Set (from the main thread's event loop) when our window's size in pixels
// changes: the swapchain is made again (Wayland never reports it out of
// date).
std::atomic<bool> g_window_resized{false};
SDL_WindowID g_window_id = 0;
bool SDLCALL WatchWindowEvents(void*, SDL_Event* event) {
  if (event->type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED &&
      event->window.windowID == g_window_id) {
    g_window_resized = true;
  }
  return true;
}

// --exclusive_fullscreen: the display mode of `display` at `size` in pixels
// (the closest SDL finds if none matches), the highest refresh rate first.
const SDL_DisplayMode* ExclusiveMode(SDL_DisplayID display, gpu::Extent2D size) {
  int count = 0;
  SDL_DisplayMode** modes = SDL_GetFullscreenDisplayModes(display, &count);
  const SDL_DisplayMode* best = nullptr;
  for (int i = 0; i < count; i++) {
    const SDL_DisplayMode* mode = modes[i];
    if (uint32_t(std::lround(mode->w * mode->pixel_density)) == size.width &&
        uint32_t(std::lround(mode->h * mode->pixel_density)) == size.height &&
        (!best || mode->refresh_rate > best->refresh_rate)) {
      best = mode;  // SDL's own, valid after the list is freed
    }
  }
  SDL_free(modes);
  if (best) {
    return best;
  }
  static SDL_DisplayMode closest;
  if (SDL_GetClosestFullscreenDisplayMode(display, int(size.width), int(size.height), 0.0f,
                                          true, &closest)) {
    return &closest;
  }
  return nullptr;
}

// The window, created on the main thread (SDL's window calls belong there;
// the main thread runs SDL's event loop), with what the backend makes there.
struct WindowSetup {
  gpu::Backend* backend = nullptr;
  SDL_Window* window = nullptr;
  gpu::Extent2D display{};  // its screen's size in pixels
  float density = 1.0f;  // pixels per unit of the desktop's
  std::string error;
  std::promise<void> done;
};

void SDLCALL CreateWindowOnMainThread(void* data) {
  auto& setup = *static_cast<std::shared_ptr<WindowSetup>*>(data);
  auto finish = [&](std::string error) {
    setup->error = std::move(error);
    setup->done.set_value();
    delete static_cast<std::shared_ptr<WindowSetup>*>(data);
  };
  gpu::Extent2D size = WindowSize();
  // Fullscreen: borderless, at the desktop's resolution (no mode change),
  // or with --exclusive_fullscreen in a display mode set on the window
  // below (so the window is made windowed, then made fullscreen).
  // High pixel density: real pixels under the desktop's scaling, not a
  // smaller surface the compositor stretches (2648x1490 for a 3840x2160
  // screen at 145%).
  const bool exclusive = ITC_FLAG(fullscreen) && ITC_FLAG(exclusive_fullscreen);
  SDL_WindowFlags flags = setup->backend->WindowFlags() | SDL_WINDOW_RESIZABLE |
                          SDL_WINDOW_HIGH_PIXEL_DENSITY |
                          (ITC_FLAG(fullscreen) && !exclusive ? SDL_WINDOW_FULLSCREEN : 0);
  setup->window =
      SDL_CreateWindow("ITC native renderer", int(size.width), int(size.height), flags);
  if (!setup->window) {
    return finish(std::format("SDL_CreateWindow: {}", SDL_GetError()));
  }
  if (const SDL_DisplayMode* mode =
          SDL_GetDesktopDisplayMode(SDL_GetDisplayForWindow(setup->window))) {
    setup->display = {uint32_t(std::lround(mode->w * mode->pixel_density)),
                      uint32_t(std::lround(mode->h * mode->pixel_density))};
  }
  // The window's size is given in pixels: in the desktop's (scaled) units,
  // it's that over the pixel density.
  if (float density = SDL_GetWindowPixelDensity(setup->window);
      density > 0.0f && density != 1.0f && !(flags & SDL_WINDOW_FULLSCREEN)) {
    SDL_SetWindowSize(setup->window, int(std::lround(size.width / density)),
                      int(std::lround(size.height / density)));
    SDL_SyncWindow(setup->window);
  }
  if (exclusive) {
    const bool sized = ITC_FLAG(width) > 0 || ITC_FLAG(height) > 0;
    const SDL_DisplayMode* mode = ExclusiveMode(SDL_GetDisplayForWindow(setup->window),
                                                sized || !setup->display.width ? size
                                                                               : setup->display);
    // D3D11 and D3D9 set it themselves (their exclusive state): SDL keeps the window
    // borderless at the desktop's mode, so the two never both change it.
    if (mode && setup->backend->TakeDisplayMode(
                    uint32_t(std::lround(mode->w * mode->pixel_density)),
                    uint32_t(std::lround(mode->h * mode->pixel_density)),
                    uint32_t(mode->refresh_rate_numerator),
                    uint32_t(mode->refresh_rate_denominator))) {
      g_backend_display_mode = {uint32_t(std::lround(mode->w * mode->pixel_density)),
                                uint32_t(std::lround(mode->h * mode->pixel_density))};
      ITC_LOG_INFO("native renderer: exclusive fullscreen mode {}x{} at {} Hz, set by the "
                   "backend",
                   g_backend_display_mode.width, g_backend_display_mode.height,
                   mode->refresh_rate);
    } else if (!mode || !SDL_SetWindowFullscreenMode(setup->window, mode)) {
      ITC_LOG_WARN("native renderer: no exclusive fullscreen mode ({}); borderless instead",
                   SDL_GetError());
    } else {
      ITC_LOG_INFO("native renderer: exclusive fullscreen mode {}x{} at {} Hz, density {}",
                   mode->w, mode->h, mode->refresh_rate, mode->pixel_density);
    }
    SDL_SetWindowFullscreen(setup->window, true);
    SDL_SyncWindow(setup->window);
  }
  // SDL's relative mode: no cursor, kept in the window, let go on focus loss.
  if (ITC_FLAG(capture_mouse) && !SDL_SetWindowRelativeMouseMode(setup->window, true)) {
    ITC_LOG_WARN("native renderer: capture_mouse: {}", SDL_GetError());
  }
  setup->density = SDL_GetWindowPixelDensity(setup->window);
  g_window_id = SDL_GetWindowID(setup->window);
  SDL_AddEventWatch(WatchWindowEvents, nullptr);
  AppWindow_AdoptOurWindow(setup->window);
  finish(setup->backend->AttachWindow(setup->window));
}

class Renderer {
 public:
  // Render thread. Returns false if the renderer can't run.
  bool Init();
  // The passes, in a frame being recorded (begun if it isn't).
  Passes& passes() {
    BeginFrame();
    return passes_;
  }
  void FrontBufferResolve(uint32_t front_buffer) {
    passes().FrontBufferResolve(front_buffer);
  }
  void DrawMovie(const Passes::MoviePlanes& planes) {
    passes().DrawMovie(planes);
  }
  void EndFrame();
  SDL_Window* Window() const { return window_; }

 private:
  bool OpenWindow();
  // Begins this frame's recording (once its slot's previous frame is
  // done), if it isn't begun.
  void BeginFrame();
  void LogStats();

  SDL_Window* window_ = nullptr;
  gpu::Extent2D display_{};  // the window's screen, in pixels
  std::unique_ptr<gpu::Backend> backend_;
  uint32_t frame_index_ = 0;  // the frame's slot
  Passes passes_;
  bool recording_ = false;  // this frame's command buffer is open
  // The dump's frames after the first: what each hides.
  struct DumpStep {
    std::string name;
    TextureCache::Hide hide;
    uint32_t value;
  };
  bool dumping_ = false;
  uint32_t dumps_ = 0;
  // --tick_replay_dump_frames: frames left to dump, the next's number, where.
  int32_t sequence_left_ = 0;
  uint32_t sequence_index_ = 0;
  std::string sequence_directory_;
  std::string SequenceName(const char* kind) {
    return std::format("frame_{:03}_{}", sequence_index_++, kind);
  }
  std::string dump_directory_;
  std::vector<DumpStep> dump_steps_;
  uint32_t dump_step_ = 0;
  uint32_t race_frames_ = 0;
  Clock::time_point last_dump_ = Clock::now();

  // Logged every 5 s.
  uint64_t frames_presented_ = 0, frames_skipped_ = 0;
  // Texture loading and hashing (frame_costs.h) since the last stats: total
  // and the frame that spent the most.
  int64_t texture_ns_ = 0, texture_ns_max_ = 0, mark_ns_ = 0;
  Clock::time_point start_ = Clock::now(), last_log_ = Clock::now();
  Clock::time_point last_present_ = Clock::now();
};

bool Renderer::OpenWindow() {
  static Uint32 wakeup_event = SDL_RegisterEvents(1);
  auto setup = std::make_shared<WindowSetup>();
  setup->backend = backend_.get();
  auto future = setup->done.get_future();
  // Queued for the main thread, which runs it as it pumps events; an event
  // of our own wakes it (the SDK's loop ignores event types it doesn't know).
  if (!SDL_RunOnMainThread(CreateWindowOnMainThread, new std::shared_ptr<WindowSetup>(setup),
                           false)) {
    ITC_LOG_ERROR("native renderer: SDL_RunOnMainThread: {}", SDL_GetError());
    return false;
  }
  SDL_Event wake{};
  wake.type = wakeup_event;
  SDL_PushEvent(&wake);
  if (future.wait_for(std::chrono::seconds(10)) != std::future_status::ready) {
    ITC_LOG_ERROR("native renderer: the main thread didn't create the window");
    return false;
  }
  if (!setup->error.empty()) {
    ITC_LOG_ERROR("native renderer: {}", setup->error);
    return false;
  }
  window_ = setup->window;
  display_ = setup->display;
  ITC_LOG_INFO("native renderer: window {}x{}{}, screen {}x{}, pixel density {}",
               WindowSize().width, WindowSize().height,
               ITC_FLAG(fullscreen) ? " (fullscreen)" : "", display_.width, display_.height,
               setup->density);
  return true;
}

bool Renderer::Init() {
  const std::string api = ITC_FLAG(renderer);
#if defined(_WIN32)
#if !defined(ITC_WIN_X86)  // no D3D11 in the 32-bit (Windows XP) build
  if (api == "d3d11") {
    gpu::d3d11::Backend::Options options;
    options.frames_in_flight = kFramesInFlight;
    options.debug = ITC_FLAG(native_renderer_validation);
    options.as_windows_7 = ITC_FLAG(d3d11_as_windows_7);
    const std::string& level = ITC_FLAG(d3d11_feature_level);
    if (level == "11_0") {
      options.feature_level = D3D_FEATURE_LEVEL_11_0;
    } else if (level == "10_1") {
      options.feature_level = D3D_FEATURE_LEVEL_10_1;
    } else if (level == "10_0") {
      options.feature_level = D3D_FEATURE_LEVEL_10_0;
    } else if (!level.empty()) {
      ITC_LOG_WARN("native renderer: --d3d11_feature_level={}: not 11_0, 10_1 or 10_0; the "
                   "highest there is",
                   level);
    }
    options.warp = ITC_FLAG(d3d11_warp);
    options.sized_constant_blocks = ITC_FLAG(d3d11_sized_constant_blocks);
    options.wait_without_flush = ITC_FLAG(d3d11_wait_without_flush);
    options.vsync = ITC_FLAG(vsync);
    options.log_present_timing = ITC_FLAG(log_present_timing);
    options.exclusive_fullscreen = ITC_FLAG(exclusive_fullscreen);
    auto d3d11 = std::make_unique<gpu::d3d11::Backend>(options);
    if (ITC_FLAG(d3d11_submit_thread)) {
      backend_ = std::make_unique<gpu::d3d11::SubmitThread>(std::move(d3d11));
    } else {
      backend_ = std::move(d3d11);
    }
  } else
#endif
  if (api == "d3d9") {
    gpu::d3d9::Backend::Options options;
    options.frames_in_flight = kFramesInFlight;
    options.vsync = ITC_FLAG(vsync);
    // Its shaders are the shader model 3 set (docs/d3d9-shaders.md).
    scene_programs::SetShaderModel3(true);
    options.eight_shadow_taps = EightShadowTaps();
    backend_ = std::make_unique<gpu::d3d9::Backend>(options);
  }
#endif
#if defined(ITC_WIN_X86)
  // The 32-bit build is for Windows XP: no Vulkan backend (its handles are
  // kept in pointers) and no Direct3D 11, so Direct3D 9 for anything else.
  if (!backend_) {
    ITC_LOG_WARN("native renderer: --renderer={} isn't in the 32-bit build; d3d9 instead", api);
    gpu::d3d9::Backend::Options options;
    options.frames_in_flight = kFramesInFlight;
    options.vsync = ITC_FLAG(vsync);
    scene_programs::SetShaderModel3(true);
    options.eight_shadow_taps = EightShadowTaps();
    backend_ = std::make_unique<gpu::d3d9::Backend>(options);
  }
#else
#if defined(ITC_ENHANCED_RENDERING)
  if (api == "vulkan-rt") {
    gpu::vulkan_rt::Backend::Options options;
    options.frames_in_flight = kFramesInFlight;
    options.validation = ITC_FLAG(native_renderer_validation);
    options.requested_size = {WindowSize().width, WindowSize().height};
    options.vsync = ITC_FLAG(vsync);
#ifdef _WIN32
    options.exclusive_fullscreen = ITC_FLAG(exclusive_fullscreen);
#endif
    backend_ = std::make_unique<gpu::vulkan_rt::Backend>(options);
  }
  if (api == "vulkan-enhanced") {
    gpu::vulkan_enhanced::Backend::Options options;
    options.frames_in_flight = kFramesInFlight;
    options.validation = ITC_FLAG(native_renderer_validation);
    options.requested_size = {WindowSize().width, WindowSize().height};
    options.vsync = ITC_FLAG(vsync);
#ifdef _WIN32
    options.exclusive_fullscreen = ITC_FLAG(exclusive_fullscreen);
#endif
    backend_ = std::make_unique<gpu::vulkan_enhanced::Backend>(options);
  }
  if (api == "vulkan-vr") {
    vr::Start();
    gpu::vulkan_vr::Backend::Options options;
    options.frames_in_flight = kFramesInFlight;
    options.validation = ITC_FLAG(native_renderer_validation);
    options.requested_size = {WindowSize().width, WindowSize().height};
    options.vsync = ITC_FLAG(vsync) && !vr::Headset();  // (the headset has its own)
#ifdef _WIN32
    options.exclusive_fullscreen = ITC_FLAG(exclusive_fullscreen);
#endif
    backend_ = std::make_unique<gpu::vulkan_vr::Backend>(options);
    // What it doesn't have, whatever itc.toml says for the other renderers; and no motion blur,
    // the game's own neither, which is unpleasant in a headset.
    ITC_FLAG(motion_blur) = false;
    ITC_FLAG(ao) = false;
    ITC_FLAG(car_screen_reflections) = false;
    ITC_FLAG(upscaler) = "off";
  }
#endif
  if (!backend_) {
    if (api != "vulkan") {
      ITC_LOG_WARN("native renderer: --renderer={} isn't available here; Vulkan instead", api);
    }
    gpu::vulkan::Backend::Options options;
    options.frames_in_flight = kFramesInFlight;
    options.validation = ITC_FLAG(native_renderer_validation);
    options.requested_size = {WindowSize().width, WindowSize().height};
    options.vsync = ITC_FLAG(vsync);
#ifdef _WIN32
    options.exclusive_fullscreen = ITC_FLAG(exclusive_fullscreen);
#endif
    backend_ = std::make_unique<gpu::vulkan::Backend>(options);
  }
#endif
  if (!OpenWindow() || !backend_->Init()) {
    return false;
  }
#if defined(ITC_ENHANCED_RENDERING)
  draws::camera_relative::SetSupported(backend_->SupportsPreciseVertices() ||
                                       ITC_FLAG(force_precise_vertices));
#endif
  // The driver's own count of the GPU memory in use and its budget, once
  // at start (always: one line), then with each memory line (LogStats).
  if (std::string budget = backend_->DescribeMemoryBudget(); !budget.empty()) {
    ITC_LOG_INFO("native renderer: driver memory at start: {}", budget);
  }
  gpu::Extent2D output = backend_->OutputSize();
  if (!output.width || !output.height) {
    // No swapchain yet (a window not shown yet): the window's own pixels.
    int width = 0, height = 0;
    SDL_GetWindowSizeInPixels(window_, &width, &height);
    output = {uint32_t(std::max(width, 0)), uint32_t(std::max(height, 0))};
    ITC_LOG_INFO("native renderer: sized by the window's {}x{} pixels (no swapchain yet)", width,
                 height);
  }
  // The scale no larger than lets the widest of the game's surfaces (1280,
  // wider than its 1024x1024 maps) fit the device's largest image (8192 at
  // D3D11's feature level 10_x).
  Scale scale = ResolutionScale({output.width, output.height});
#if defined(ITC_ENHANCED_RENDERING)
  if (const VkExtent2D picture = vr::xr::PictureSize(); picture.height) {
    scale.x = scale.y = float(picture.height) / float(kDefaultHeight);
  } else if (vr::Active()) {
    scale.x = scale.y = scale.Even();
  }
#endif
  const float max_scale = float(backend_->MaxImageSize()) / float(kLargestGuestSide);
  if (const float most = std::max(scale.x, scale.y); most > max_scale) {
    ITC_LOG_WARN("native renderer: resolution scale {} capped at {}: the device's images are "
                 "at most {} wide",
                 scale.Text(), max_scale, backend_->MaxImageSize());
    scale = {scale.x * max_scale / most, scale.y * max_scale / most};
  }
  display::g_frame_stretch = scale.x / scale.y;
  if (!passes_.Init(*backend_, kFramesInFlight, scale)) {
    return false;
  }
  return true;
}

void Renderer::BeginFrame() {
  if (!recording_) {
    {
      debug::phases::Scope phase(debug::phases::kRenderBeginFrame);
      frame_index_ = backend_->BeginFrame();
      if (ITC_FLAG(native_renderer_serialize)) {
        backend_->WaitIdle();
      }
      passes_.BeginFrame(frame_index_);
      // Our own draws' packet, taken at the replay's start (blocks updated
      // after the backend's wait for the frame slot).
      passes_.BeginScenePacket(g_scene_packet);
      g_scene_packet = nullptr;
    }
    // A dump starts 10 s into a race, or when asked for.
    const std::string& dump_root = ITC_FLAG(native_renderer_dump);
    if (!dump_root.empty() && !dumping_) {
      std::error_code error;
      bool asked = std::filesystem::remove(dump_root + "/now", error);
      // With dump_every: a frame every that many seconds of a race.
      int32_t every = ITC_FLAG(native_renderer_dump_every);
      bool in_race = passes_.frame_resolve_count() >= 20;
      bool periodic = every > 0 && in_race && Clock::now() - last_dump_ >= std::chrono::seconds(every);
      const int32_t at_tick = ITC_FLAG(native_renderer_dump_at_tick);
      const bool timed =
          at_tick > 0 ? dumps_ == 0 && debug::RaceTicks() >= uint64_t(at_tick)
                      : every <= 0 && dumps_ == 0 && in_race && ++race_frames_ >= 600;
      if (asked || periodic || timed) {
        last_dump_ = Clock::now();
        dumping_ = true;
        dump_step_ = 0;
        dump_steps_.clear();
        dump_directory_ = std::format("{}/{}", dump_root, dumps_++);
        std::filesystem::create_directories(dump_directory_, error);
        if (ITC_FLAG(tick_replay_dump_frames) > 0 && timed) {
          // Only the sequence (the full dump's steps would come first).
          dumping_ = false;
          sequence_left_ = ITC_FLAG(tick_replay_dump_frames);
          sequence_index_ = 0;
          sequence_directory_ = dump_directory_ + "/sequence";
          std::filesystem::create_directories(sequence_directory_, error);
        }
        ITC_LOG_INFO("native renderer: dumping into {}", dump_directory_);
      }
    }
    passes_.set_hand_over_resolves(ITC_FLAG(native_renderer_hand_over_resolves));
    passes_.set_base_level_only(ITC_FLAG(native_renderer_base_level_only));
    passes_.set_verify_textures(ITC_FLAG(native_renderer_verify_textures));
    recording_ = true;
  }
}

void Renderer::EndFrame() {

  BeginFrame();
  // A dump: the frame as is (with the resolves), then frames with something
  // left out (see dump_steps_).
  bool dump = dumping_;
  const bool sequence = !dumping_ && sequence_left_ > 0;
  std::optional<debug::phases::Scope> end_phase(std::in_place, debug::phases::kRenderEndPasses);
  gpu::Extent2D source =
      dump ? passes_.EndFrame(ITC_FLAG(native_renderer_show_resolve), true,
                              dump_step_ ? dump_steps_[dump_step_ - 1].name : "shown",
                              dump_step_ == 0 && ITC_FLAG(native_renderer_dump_every) <= 0)
      : sequence ? passes_.EndFrame(ITC_FLAG(native_renderer_show_resolve), true,
                                    SequenceName(std::format("tick_{}", debug::RaceTicks()).c_str()),
                                    false)
      : passes_.EndFrame(ITC_FLAG(native_renderer_show_resolve), false);
#if defined(ITC_MODDING_ENABLED)
  mods::overlay::SetFrameSize(source.width, source.height);
#endif
  // Shown, after the frame's uploads.
  if (g_window_resized.exchange(false)) {
    backend_->WindowResized();
  }
  recording_ = false;
  end_phase.emplace(debug::phases::kRenderPresent);
  const auto present_start = Clock::now();
  const bool presented = backend_->EndFrame(passes_.shown(), {source.width, source.height});
  const auto present_end = Clock::now();
  end_phase.reset();
  if (presented) {
    frames_presented_++;
    // A frame much longer than usual (a hitch the per-second fps hides),
    // with what it spent on work that comes and goes (frame_costs.h).
    auto now = Clock::now();
    if (auto ms = std::chrono::duration<double, std::milli>(now - last_present_).count();
        ms >= 40 && frames_presented_ > 1) {
      const FrameCosts& c = g_frame_costs;
      ITC_LOG_INFO(
          "native renderer: long frame: {:.0f} ms since the last present: "
          "{} textures loaded ({:.1f} MB) in {:.1f} ms (hashing {:.1f} ms), {} shaders "
          "made in {:.1f} ms, {} pipelines made in {:.1f} ms",
          ms, c.textures, c.texture_bytes / 1048576.0, c.texture_ns / 1e6,
          c.hash_ns / 1e6,
          c.shaders, c.shader_ns / 1e6, c.pipelines, c.pipeline_ns / 1e6);
    }
    if (debug::SlowFrames_On()) {
      debug::SlowFrames_OnPresent(
          &g_frame_costs,
          std::chrono::duration_cast<std::chrono::nanoseconds>(present_end - present_start)
              .count());
    }
    texture_ns_ += g_frame_costs.texture_ns + g_frame_costs.hash_ns;
    mark_ns_ += g_frame_costs.mark_ns;
    texture_ns_max_ =
        std::max(texture_ns_max_, g_frame_costs.texture_ns + g_frame_costs.hash_ns);
    g_frame_costs = {};
    last_present_ = now;
  } else {
    frames_skipped_++;
  }
  if (sequence) {
    backend_->WaitIdle();
    passes_.WriteDump(sequence_directory_);
    sequence_left_--;
  }
  if (dump) {
    backend_->WaitIdle();
    passes_.WriteDump(dump_directory_);
    if (dump_step_ == 0 && ITC_FLAG(native_renderer_dump_every) <= 0) {
      // All textures from memory, then all resolve destinations, hidden.
      using Hide = TextureCache::Hide;
      dump_steps_.push_back({"hide_memory", Hide::kMemory, 0});
      dump_steps_.push_back({"hide_resolved", Hide::kResolved, 0});
    }
    dump_step_++;
    if (dump_step_ <= dump_steps_.size()) {
      const DumpStep& step = dump_steps_[dump_step_ - 1];
      passes_.set_debug_hide(step.hide, step.value);
    } else {
      passes_.set_debug_hide(TextureCache::Hide::kNone);
      dumping_ = false;
    }
  }
  LogStats();
}

void Renderer::LogStats() {
  auto now = Clock::now();
  if (now - last_log_ < std::chrono::seconds(5)) {
    return;
  }
  if (!base::InfoLogEnabled()) {
    // Nothing would be printed: leave the counters to run on.
    last_log_ = now;
    return;
  }
  double seconds = std::chrono::duration<double>(now - last_log_).count();
  uint64_t frames = std::max<uint64_t>(frames_presented_ + frames_skipped_, 1);
  Passes::Stats view = passes_.TakeStats();
  ITC_LOG_INFO("native renderer: {:.0f} frames/s presented, {} skipped; {:.1f} movie frames a "
               "frame",
               frames_presented_ / seconds, frames_skipped_, double(view.movie_draws) / frames);
  if (ITC_FLAG(log_gpu_memory) || ITC_FLAG(log_memory_use)) {
    ITC_LOG_INFO("native renderer: GPU memory: {}", gpu_memory::Describe());
    if (std::string budget = backend_->DescribeMemoryBudget(); !budget.empty()) {
      ITC_LOG_INFO("native renderer: driver memory: {}", budget);
    }
  }
  if (ITC_FLAG(log_memory_use)) {
    ITC_LOG_INFO("memory use: {}", memory::DescribeResident());
  }
  ITC_LOG_INFO("native renderer: {} targets; per frame {:.1f} clears ({:.1f} with rects), {:.1f} "
               "resolves ({:.1f} handed over, {:.1f} targets copied back, {:.1f} copy-backs "
               "left out, {:.1f} straight into a target), {:.1f} skipped; {:.1f} "
               "clears of targets 1-3; {} resolves with unknown flags (e.g. {:08X}); {} tilings, "
               "{} tiled resolves; {} frames shown from their target, {} through the shown image",
               view.targets, double(view.clears) / frames, double(view.clear_rects) / frames,
               double(view.resolves) / frames, double(view.resolves_handed) / frames,
               double(view.resolves_copied_back) / frames,
               double(view.copy_backs_discarded) / frames,
               double(view.resolves_into_target) / frames, double(view.resolves_skipped) / frames,
               double(view.extra_targets) / frames, view.resolve_unknown_flags,
               view.resolve_flags_sample, view.tilings, view.tiled_resolves,
               view.frames_shown_direct, view.frames_shown_copied);
  frames_presented_ = frames_skipped_ = 0;
  const TextureCache::Stats& t = view.textures;
  ITC_LOG_INFO("native renderer: textures: {} ({} samplers); {} loaded, {} reloaded, {:.1f} MB "
               "(loading and hashing {:.1f} ms, at most {:.1f} ms a frame); "
               "{} deferred (staging full), {} unsupported (e.g. format {} dimension {}), {} "
               "of another dimension than declared; {:.0f} lookups a frame got a resolve "
               "destination ({:.0f} of another size or format)",
               t.textures, t.samplers, t.loaded, t.reloaded, t.loaded_bytes / 1048576.0,
               texture_ns_ / 1e6, texture_ns_max_ / 1e6,
               t.deferred, t.unsupported,
               t.unsupported_sample == UINT32_MAX ? -1 : int(t.unsupported_sample >> 8),
               t.unsupported_sample == UINT32_MAX ? -1 : int(t.unsupported_sample & 0xFF),
               t.mismatched, double(t.resolved_hits) / frames,
               double(t.resolved_mismatched) / frames);
  texture_ns_ = texture_ns_max_ = 0;
  ITC_LOG_INFO("native renderer: textures: {} memcpy writes, {} textures marked written ({:.1f} "
               "ms marking)",
               t.writes, t.marked, mark_ns_ / 1e6);
  mark_ns_ = 0;
  if (t.unrecorded) {
    ITC_LOG_INFO("native renderer: {} textures changed in memory with no write recorded, e.g. "
                 "{:08X}, {} frames after it was first loaded",
                 t.unrecorded, t.unrecorded_sample, t.unrecorded_frames);
  }
  if (t.mismatched_sample != UINT32_MAX) {
    ITC_LOG_INFO("native renderer: e.g. a texture of format {}, dimension {}, {}x{} where the "
                 "shader declares view type {}",
                 (t.mismatched_sample >> 8) & 0xFF, t.mismatched_sample & 0xFF, t.mismatched_width,
                 t.mismatched_height, t.mismatched_sample >> 16);
  }
  last_log_ = now;
}

// Render thread only. Null until the first frame, and if it can't run.
Renderer* g_renderer = nullptr;
bool g_failed = false;

// Set by the renderer's entry points (the render queue's draws, the front
// buffer's resolve, a movie's frame): the renderer starts after the first of
// them (Renderer_EndFrame does nothing before).
bool g_commands_seen = false;

// Kept out of line: inlined, Init's stack frame was set up on every call to
// GetRenderer.
[[gnu::noinline]] void StartRenderer() {
  g_renderer = new Renderer();
  if (!g_commands_seen || !g_renderer->Init()) {
    ITC_LOG_ERROR("native renderer: couldn't start; continuing without it");
    g_failed = true;
    g_renderer = nullptr;  // leaked: may hold objects already made
  }
}

Renderer* GetRenderer() {
  if (!g_renderer && !g_failed) {
    StartRenderer();
  }
  return g_renderer;
}

}  // namespace

}  // namespace native

void render::DrawQueue() {
  native::g_commands_seen = true;
  if (native::Renderer* renderer = native::GetRenderer()) {
    renderer->passes().DrawQueue();
  }
}

void render::Clear(uint32_t flags, uint32_t color, float z, uint32_t stencil, bool rects) {
  if (native::Renderer* renderer = native::GetRenderer()) {
    renderer->passes().Clear(flags, color, z, stencil, rects);
  }
}

void render::Resolve(uint32_t flags, const int32_t* rect, uint32_t destination,
                     const int32_t* point, bool level_or_slice, const float clear_color[4],
                     float clear_z, uint32_t clear_stencil) {
  if (native::Renderer* renderer = native::GetRenderer()) {
    renderer->passes().Resolve(flags, rect, destination, point,
                               level_or_slice, clear_color, clear_z, clear_stencil);
  }
}

void render::TilingBegun(uint32_t width, uint32_t height, float clear) {
  if (native::Renderer* renderer = native::GetRenderer()) {
    renderer->passes().BeginTiling(width, height, clear);
  }
}

void render::TilingEnded(uint32_t flags, uint32_t destination, float clear) {
  if (native::Renderer* renderer = native::GetRenderer()) {
    renderer->passes().EndTiling(flags, destination, clear);
  }
}

namespace native {

void Renderer_FrontBufferResolve(uint32_t front_buffer) {
  g_commands_seen = true;
  if (Renderer* renderer = GetRenderer()) {
    renderer->FrontBufferResolve(front_buffer);
  }
}

void Renderer_DrawMovie(uint32_t width, uint32_t height, const uint8_t* y, const uint8_t* u,
                        const uint8_t* v) {
  g_commands_seen = true;
  if (Renderer* renderer = GetRenderer()) {
    renderer->DrawMovie({width, height, y, u, v});
  }
}

namespace {
// Lists handed over and not yet replayed: whether a logic pass recorded
// each (any thread, under g_lists_mutex); and the one being replayed
// (render thread).
std::mutex g_lists_mutex;
std::deque<bool> g_lists;
uint64_t g_lists_missing = 0, g_lists_queued_most = 0;
}  // namespace

void Renderer_OnListHandedOver(bool logic_pass) {
  std::lock_guard lock(g_lists_mutex);
  g_lists.push_back(logic_pass);
}

void Renderer_OnReplayStart() {
  g_scene_packet = nullptr;
  {
    std::lock_guard lock(g_lists_mutex);
    g_lists_queued_most = std::max<uint64_t>(g_lists_queued_most, g_lists.size());
    if (g_lists.empty()) {
      // Not handed over by WaitForFrame: taken as a logic pass's.
      g_lists_missing++;
    } else {
      g_lists.pop_front();
      // Our draws' packet handed over with this list (draws::HandOver runs
      // just before Renderer_OnListHandedOver: one each, in order). A list
      // replayed without one being handed over takes none, so the packets
      // stay paired with their lists.
      g_scene_packet = draws::Take();
    }
  }
}

void Renderer_TakeListStats(uint64_t& missing, uint64_t& most) {
  std::lock_guard lock(g_lists_mutex);
  missing = g_lists_missing;
  most = g_lists_queued_most;
  g_lists_missing = g_lists_queued_most = 0;
}

void Renderer_EndFrame() {
  if (!g_commands_seen) {
    return;
  }
  if (Renderer* renderer = GetRenderer()) {
    renderer->EndFrame();
  }
}

}  // namespace native

namespace native::gpu_memory {

std::string Describe() {
  static constexpr const char* kKinds[] = {
      "textures",       "resolved",  "images",       "layer arrays", "mesh vertices",
      "mesh indices",   "frame meshes", "swapchain", "other",        "texture staging",
      "block arena"};
  static constexpr const char* kObjects[] = {"views", "samplers", "descriptor pools",
                                             "pipelines"};
  static_assert(std::size(kKinds) == size_t(Kind::kCount));
  static_assert(std::size(kObjects) == size_t(Object::kCount));
  Totals& totals = Get();
  int64_t gpu_total = 0, host_total = 0;
  std::string gpu, host;
  for (size_t i = 0; i < size_t(Kind::kCount); i++) {
    const int64_t bytes = totals.bytes[i].load(std::memory_order_relaxed);
    const bool host_visible = HostVisible(Kind(i));
    (host_visible ? host_total : gpu_total) += bytes;
    std::string& out = host_visible ? host : gpu;
    out += std::format("{}{} {:.1f} MB ({})", out.empty() ? "" : ", ", kKinds[i],
                       bytes / 1048576.0, totals.allocations[i].load(std::memory_order_relaxed));
    if (Kind(i) == Kind::kBlockArena && bytes) {
      out += std::format(" with {:.1f} MB in use, {:.1f} MB at most",
                         totals.block_arena_live.load(std::memory_order_relaxed) / 1048576.0,
                         totals.block_arena_most.load(std::memory_order_relaxed) / 1048576.0);
    }
  }
  std::string out = std::format("GPU {:.1f} MB: {}; host-visible (GTT or system memory) {:.1f} "
                                "MB: {}; ",
                                gpu_total / 1048576.0, gpu, host_total / 1048576.0, host);
  for (size_t i = 0; i < size_t(Object::kCount); i++) {
    out += std::format("{}{} {}", i ? ", " : "", kObjects[i],
                       totals.objects[i].load(std::memory_order_relaxed));
  }
  return out;
}

}  // namespace native::gpu_memory
