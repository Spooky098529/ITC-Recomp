#include <format>
#if defined(ITC_MODDING_ENABLED)
#include "mods/overlay.h"
#include "native/overlay_draw.h"
#endif
#include "passes.h"
#include "native/scene/frame.h"
#include "base/round.h"
#include "debug/render_phases.h"
#include "render/state.h"
#include "gpu/backend.h"
#include "base/log.h"
#include "disk_cache.h"

#include "xbox_gamma_table.h"

#include "buffers.h"
#include "gpu_memory.h"
#include "guest.h"
#include "layer_arrays.h"
#include "model_pages.h"
#include "state.h"
#include "draw_registers.h"
#include "draws/draws.h"
#include "draws/draw_order.h"
#include "draws/post/post.h"
#if defined(ITC_ENHANCED_RENDERING)
#include "native/rt_scene.h"
#include "native/upscale_scene.h"
#endif
#include "native/scene_draws.h"
#include "native/scene_programs.h"
#include "native/surface_classes.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <span>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#include "xenos_types.h"
#include "base/flags.h"
#if defined(ITC_ENHANCED_RENDERING)
#include "vr/vr.h"
#endif

ITC_FLAG_STRING(msaa, "game", "ITC",
                "Multisampling for the targets the game draws with MSAA: game (its own: 2x "
                "for the 3D view, 4x for the mirror, reflections, minimap and menus), off, 2x, "
                "4x or 8x (as far as the GPU goes); targets without MSAA stay as they are");
#if defined(ITC_ENHANCED_RENDERING)
ITC_FLAG_STRING(upscaler, "off", "ITC",
                "With --renderer=vulkan-enhanced or vulkan-rt: draw the 3D view smaller and "
                "upscale it: off, or fsr (AMD's FSR 3.1, which also smooths edges: --msaa is off for the view then)");
ITC_FLAG_STRING(upscaler_quality, "quality", "ITC",
                "With --upscaler: the size the 3D view is drawn at: native (all of it, smoother "
                "edges alone), quality (67% of each side), balanced (59%), performance (50%), ultra_performance (33%)");
ITC_FLAG_INT32(upscaler_sharpness, 0, "ITC",
               "With --upscaler: how much the upscaled picture is sharpened, in percent (0, not at all, to 100)");
ITC_FLAG_BOOL(upscaler_debug, false, "ITC",
              "With --upscaler: show how far each pixel moved since the last frame, red across and "
              "green up and down");
ITC_FLAG_BOOL(ao, false, "ITC",
              "With --renderer=vulkan-enhanced: ambient occlusion, soft shadows in corners and under "
              "cars");
ITC_FLAG_INT32(ao_strength, 100, "ITC", "With --ao: how dark it is, in percent (0 to 200)");
ITC_FLAG_INT32(ao_radius, 400, "ITC",
               "With --ao: how far apart things darken each other, in centimeters (25 to 1000)");
ITC_FLAG_BOOL(ao_debug, false, "ITC", "With --ao: show it alone, white where nothing is darkened");
ITC_FLAG_BOOL(lamp_light, false, "ITC",
              "With --renderer=vulkan-enhanced: the course's lamps light the course and the cars, in "
              "place of the light stored in the course (races)");
ITC_FLAG_BOOL(lamp_shadows, true, "ITC",
              "With --lamp_light or --lamp_beams: the course and the cars throw shadows in the street "
              "lamps' light");
ITC_FLAG_BOOL(headlights, true, "ITC",
              "With --lamp_light: every car's headlights light the course and the other cars, with "
              "shadows (--lamp_shadows), in place of the game's one light a car");
ITC_FLAG_BOOL(headlight_beams, false, "ITC",
              "With --renderer=vulkan-enhanced: cones of light from the cars' headlights");
ITC_FLAG_BOOL(car_screen_reflections, false, "ITC",
              "With --renderer=vulkan-enhanced: the cars' paint and windows reflect what's on the "
              "screen, and the game's own picture of the rest is drawn sharper (races)");
ITC_FLAG_BOOL(lamp_beams, false, "ITC",
              "With --renderer=vulkan-enhanced: the street lamps light the air under them, in place "
              "of most of their flat glow (races)");
ITC_FLAG_INT32(lamp_beams_strength, 100, "ITC",
               "With --lamp_beams: how bright the beams are, in percent (0 to 300)");
ITC_FLAG_DECLARE(bool, motion_blur);
#if defined(ITC_ENHANCED_RENDERING)
ITC_FLAG_DECLARE(bool, rt_vrs);
ITC_FLAG_DECLARE(int32_t, rt_vrs_strength);
ITC_FLAG_DECLARE(bool, rt_vrs_debug);
#endif
ITC_FLAG_STRING(motion_blur_style, "original", "ITC",
                "With --motion_blur and --renderer=vulkan-enhanced: original (the game's), or "
                "per_object (each thing blurred by its own motion, wheels included)");
ITC_FLAG_INT32(motion_blur_strength, 100, "ITC",
               "With --motion_blur_style=per_object: how long the blur is, in percent (0 to 200; "
               "100: half a 30 fps frame's motion)");
ITC_FLAG_BOOL(motion_blur_debug, false, "ITC",
              "With --motion_blur_style=per_object: show how long each pixel's blur is, red across "
              "and green up and down");
ITC_FLAG_BOOL(upscaler_test, false, "ITC",
              "Another --upscaler and --upscaler_quality every 3 seconds, to test changing them in play");
#endif
ITC_FLAG_STRING(xbox_gamma, "off", "ITC",
                "Show the frame through the display gamma table the game sets for a kind "
                "of display, as the Xbox 360's video output does (native renderer): off "
                "(a PC monitor, sRGB: no change), hdtv (darker mid-tones and shadows), "
                "power (lighter shadows)");
ITC_FLAG_STRING(shadow_resolution, "default", "ITC",
                "Resolution of the shadow maps and the ground shadows (native renderer): "
                "default (the frame's resolution scale), or a scale of the game's sizes such as "
                "0.5x, 1x (the Xbox 360's), 1.5x, 2x, 3x or 4x (any positive number); with "
                "Direct3D 9, 0.75x is 1x with half the shadow samples; read at start-up");
ITC_FLAG_STRING(reflection_resolution, "default", "ITC",
                "Resolution of the car reflections and the rear-view mirror (native "
                "renderer): default (the frame's resolution scale), or a scale of the game's "
                "sizes such as 0.5x, 1x (the Xbox 360's), 1.5x, 2x, 3x or 4x (any positive "
                "number); read at start-up");

namespace native {

namespace {
// The surfaces SetSurfaceClass marked (surface_classes.h), read when a
// surface's target is made (GetTarget). A surface freed and its address
// reused keeps its mark until marked again; a target is kept by surface,
// size, samples and format, and no surface of another class has the same.
std::mutex g_surface_classes_mutex;
std::unordered_map<uint32_t, SurfaceClass> g_surface_classes;

SurfaceClass ClassOf(uint32_t surface) {
  std::lock_guard lock(g_surface_classes_mutex);
  auto it = g_surface_classes.find(surface);
  return it == g_surface_classes.end() ? SurfaceClass::kFrame : it->second;
}

// --shadow_resolution and --reflection_resolution: 0 for default (the
// frame's scale), else the scale ("2x", "1.5", "0.5x").
float TargetScaleFlag(const char* name, const std::string& value) {
  if (value.empty() || value == "default") {
    return 0.0f;
  }
  std::string number = value;
  if (number.back() == 'x' || number.back() == 'X') {
    number.pop_back();
  }
  char* end = nullptr;
  const float scale = std::strtof(number.c_str(), &end);
  if (number.empty() || end != number.c_str() + number.size() || !(scale > 0.0f) ||
      !std::isfinite(scale)) {
    ITC_LOG_WARN("--{}={}: not default or a positive scale (e.g. 2x); default", name, value);
    return 0.0f;
  }
  return scale;
}
}  // namespace

bool EightShadowTaps() {
  return scene_programs::ShaderModel3() &&
         TargetScaleFlag("shadow_resolution", ITC_FLAG(shadow_resolution)) == 0.75f;
}

void SetSurfaceClass(uint32_t surface, SurfaceClass surface_class) {
  std::lock_guard lock(g_surface_classes_mutex);
  if (surface_class == SurfaceClass::kFrame) {
    g_surface_classes.erase(surface);
  } else {
    g_surface_classes[surface] = surface_class;
  }
}

namespace {

// Every depth surface (24_8 and 24_8_FLOAT) is drawn as this: depth alone,
// 32-bit float. Nothing tests or writes stencil (no pipeline enables it, no
// shader reads it), so it has none: 4 bytes a sample instead of 5 to 8.
constexpr gpu::Format kDepthFormat = gpu::Format::kD32Float;

using Clock = std::chrono::steady_clock;
// The menus' tiled targets (a 4x MSAA color and depth pair as large as the
// screen) are freed once no tiling has begun for this long, and made again
// at the next (a menu's entry).
constexpr auto kTiledTargetsIdle = std::chrono::seconds(5);
// The movies' planes and staging buffers are freed once no movie frame has
// been drawn for this long.
constexpr auto kMovieIdle = std::chrono::seconds(2);
// The shown image (Passes::EndFrame) is freed once no frame has needed it
// for this long.
constexpr auto kShownIdle = std::chrono::seconds(5);

// The main view, which is shown: its surface (the scene target's, at the
// screen's 1280 x 720: pitch 1280, 2x MSAA, 7e3 color drawn as RGBA16F, or
// 8-bit color with --hdr=false).
constexpr uint32_t kMainViewPitch = 1280;
// What's shown is copied into an image of this size.
constexpr uint32_t kShownWidth = 1280, kShownHeight = 720;
constexpr gpu::Format kShownFormat = gpu::Format::kR16G16B16A16Float;

// A surface object's words (see "Resources" in docs/archived_docs/gpu-functions.md):
// +24 RB_SURFACE_INFO (pitch in bits 0-13, MSAA in bits 16-17), +28
// RB_COLOR_INFO or RB_DEPTH_INFO (EDRAM base in bits 0-11, format in bits
// 16-19).
// A render target as the game made it (graphics::CreateSurface): +24 the
// pitch and samples, +28 the format (and its EDRAM base, which we don't
// use: docs/archived_docs/pc-renderer.md, step 4), +36 the size (width - 1 from bit 18,
// height - 1 from bit 3).
struct Surface {
  uint32_t pitch, msaa, edram_base, format, width, height;
};
Surface ReadSurface(uint32_t object) {
  uint32_t surface_info = guest::LoadU32(object + 24);
  uint32_t info = guest::LoadU32(object + 28);
  uint32_t size = guest::LoadU32(object + 36);
  return {surface_info & 0x3FFF, (surface_info >> 16) & 3, info & 0xFFF, (info >> 16) & 0xF,
          (size >> 18) + 1, ((size >> 3) & 0x7FFF) + 1};
}

// How a color format is drawn. 7e3 and its high-precision blending
// variant (which draws switch between, see render states 308-320) share
// one; the fixed-point -32..32 formats are drawn as floats.
gpu::Format ColorFormat(uint32_t format) {
  switch (xenos::ColorRenderTargetFormat(format)) {
    case xenos::ColorRenderTargetFormat::k_8_8_8_8:
    case xenos::ColorRenderTargetFormat::k_8_8_8_8_GAMMA:
      return gpu::Format::kR8G8B8A8Unorm;
    case xenos::ColorRenderTargetFormat::k_2_10_10_10:
    case xenos::ColorRenderTargetFormat::k_2_10_10_10_AS_10_10_10_10:
      return gpu::Format::kA2B10G10R10Unorm;
    case xenos::ColorRenderTargetFormat::k_2_10_10_10_FLOAT:
    case xenos::ColorRenderTargetFormat::k_2_10_10_10_FLOAT_AS_16_16_16_16:
    case xenos::ColorRenderTargetFormat::k_16_16_16_16:
    case xenos::ColorRenderTargetFormat::k_16_16_16_16_FLOAT:
      return gpu::Format::kR16G16B16A16Float;
    case xenos::ColorRenderTargetFormat::k_16_16:
    case xenos::ColorRenderTargetFormat::k_16_16_FLOAT:
      return gpu::Format::kR16G16Float;
    case xenos::ColorRenderTargetFormat::k_32_FLOAT:
      return gpu::Format::kR32Float;
    case xenos::ColorRenderTargetFormat::k_32_32_FLOAT:
      return gpu::Format::kR32G32Float;
    default:
      return gpu::Format::kUndefined;
  }
}

// The components a color format has (0 for others).
uint32_t FormatComponents(gpu::Format format) {
  switch (format) {
    case gpu::Format::kR8Unorm:
    case gpu::Format::kR16Unorm:
    case gpu::Format::kR16Float:
    case gpu::Format::kR32Float:
      return 1;
    case gpu::Format::kR8G8Unorm:
    case gpu::Format::kR16G16Unorm:
    case gpu::Format::kR16G16Float:
    case gpu::Format::kR32G32Float:
      return 2;
    case gpu::Format::kR8G8B8A8Unorm:
    case gpu::Format::kA2B10G10R10Unorm:
    case gpu::Format::kR16G16B16A16Unorm:
    case gpu::Format::kR16G16B16A16Float:
    case gpu::Format::kR32G32B32A32Float:
      return 4;
    default:
      return 0;
  }
}

bool IsUnorm(gpu::Format format) {
  switch (format) {
    case gpu::Format::kR8Unorm:
    case gpu::Format::kR16Unorm:
    case gpu::Format::kR8G8Unorm:
    case gpu::Format::kR16G16Unorm:
    case gpu::Format::kR8G8B8A8Unorm:
    case gpu::Format::kA2B10G10R10Unorm:
    case gpu::Format::kR16G16B16A16Unorm:
      return true;
    default:
      return false;
  }
}

uint32_t SampleCount(uint32_t msaa) {
  return msaa == 2 ? 4 : msaa == 1 ? 2 : 1;
}

// --msaa's samples for a surface the game draws with MSAA (`msaa` its
// RB_SURFACE_INFO value, not 0): the game's own, or the player's choice;
// 0 for a value the flag doesn't know (then the game's).
uint32_t PlayerSamples(uint32_t msaa) {
  const std::string& setting = ITC_FLAG(msaa);
  if (setting == "off") return 1;
  if (setting == "2x") return 2;
  if (setting == "4x") return 4;
  if (setting == "8x") return 8;
  return SampleCount(msaa);
}

// What of a target a clear takes (bits).
enum : uint32_t { kAspectColor = 1, kAspectDepth = 2, kAspectStencil = 4 };

// A clear's values: a color target's, or a depth target's depth and
// stencil.
struct ClearValue {
  float color[4] = {};
  float depth = 0.0f;
  uint32_t stencil = 0;
};
// A surface's image: what's drawn while it's bound, and resolved from.
struct Target {
#if defined(ITC_ENHANCED_RENDERING)
  uint32_t object = 0;      // the surface's address, as the game binds it
#endif
  bool depth;
  Surface surface;
  gpu::Format format;
  uint32_t samples;
  gpu::Extent2D guest_extent;  // the surface's, in the guest's pixels
  gpu::Extent2D extent;        // the image's: guest_extent times scale
  Scale scale;              // the resolution scale it's drawn at
#if defined(ITC_ENHANCED_RENDERING)
  bool view = false;        // the 3D view's, for the upscaler to make the frame's size
#else
  static constexpr bool view = false;
#endif
  // Drawn into (a depth image's depth and stencil); its view for drawing,
  // and for resolving and sampling (a depth image's depth alone).
  gpu::Image* image = nullptr;
  // Its image was handed to a resolve destination (HandOver) and it hasn't
  // been cleared since: what it held is in that image, copied back before
  // it's drawn into or read (RestoreContents) while the destination holds
  // it.
  gpu::Image* handed_image = nullptr;
  uint32_t handed_fetch[6] = {};
  Scale handed_scale;
  // (A depth target has no stencil: kDepthFormat.)
  uint32_t aspects() const { return depth ? kAspectDepth : kAspectColor; }
};

}  // namespace

struct Passes::State {
  // DrawQueue's order of the packet's places (kept for its capacity).
  std::vector<const draws::Place*> queue_order;
  std::vector<uint32_t> queue_lists;  // its lists in turn, and the one being drawn
  size_t queue_at = 0;
#if defined(ITC_ENHANCED_RENDERING)
  std::vector<SceneDraws::LaterList> later_lists;
  void FindLaterLists();
#endif
  gpu::Backend* backend = nullptr;
  std::unique_ptr<SceneDraws> scene;  // our own draws (scene_draws.h)
  uint32_t frames_in_flight = 0;
#if defined(ITC_MODDING_ENABLED)
  OverlayDraw options;  // the mods', over the frame
#endif

  // Resolution scaling (see "Resolution" in docs/archived_docs/native-renderer.md): every
  // target and resolve destination is this many times its guest size, and
  // positions in the guest's pixels (viewports, resolve rectangles) are
  // scaled and rounded to whole pixels. `frame_scale` is that of what has the frame's shape
  // (16:9), `scale` the rest's (the smaller part).
  float scale = 1.0f;
  Scale frame_scale;
  bool Filled() const { return frame_scale.x != frame_scale.y; }
  // --shadow_resolution and --reflection_resolution (0: the frame's scale),
  // the scales of the targets of surfaces marked SurfaceClass::kShadow and
  // kReflection; the device's largest image side caps a target's.
  float shadow_scale = 0.0f, reflection_scale = 0.0f;
  uint32_t max_image_size = 8192;
  static int32_t ScaledBy(int32_t guest, float by) { return int32_t(base::LRound(guest * by)); }
  static uint32_t ScaledBy(uint32_t guest, float by) {
    return uint32_t(base::LRound(guest * by));
  }
  static gpu::Extent2D ScaledBy(gpu::Extent2D guest, Scale by) {
    return {std::max(ScaledBy(guest.width, by.x), 1u), std::max(ScaledBy(guest.height, by.y), 1u)};
  }
  gpu::Extent2D Scaled(gpu::Extent2D guest) const { return ScaledBy(guest, frame_scale); }
#if defined(ITC_ENHANCED_RENDERING)
  // --upscaler: the 3D view's own scale (0: no upscaler, the frame's), the
  // shifts' pattern's length and place in it, and when the last was upscaled.
  Scale view_scale{0.0f, 0.0f};
  uint32_t jitter_count = 0, jitter_index = 0;
  float jitter[2] = {};
  Clock::time_point last_upscale{};
  // The settings it was set up with (--upscaler, --upscaler_quality), looked at
  // every frame: another choice drops the 3D view's targets, made again at
  // its new size when next drawn into.
  std::string upscaler_kind, upscaler_quality;
  bool upscaler_reset = false;  // the next upscale has no history
  void SetUpUpscaler();
  void FollowUpscalerSettings();
  void NextJitter();
  bool UpscaleInto(Target& source, Target& dest, uint32_t width, uint32_t height, float exposure);
  // --rt_vrs: from this frame's 3D view (`color`, one sample), how coarsely the next one's is
  // shaded. --rt_vrs_debug shows it in a corner of `dest`.
  void MakeShadingRates(gpu::Image* color, gpu::Extent2D size, float exposure, gpu::Image* motion,
                        bool reset, Target& dest);
#endif
  // What's shown, scaled.
  gpu::Extent2D shown_extent{kShownWidth, kShownHeight};

  // A resolve that is a whole-image copy from a single-sample color target
  // hands the target's image to the destination texture instead
  // (docs/archived_docs/pc-renderer.md, step 4; --native_renderer_hand_over_resolves).
  bool hand_over_resolves = true;
  // The depth format can be sampled with linear filtering (the depth
  // resolves' readers' samplers may ask for it).
  bool depth_filterable = false;
  uint32_t logged_new_target_images = 0;
  std::unordered_set<uint64_t> logged_copy_backs;
  bool CreateTargetImage(Target& t);
  // A target's samples: 1 without MSAA, else --msaa's as far as the GPU
  // goes (TargetSamples' answers kept by format and wanted count).
  uint32_t TargetSamples(uint32_t msaa, gpu::Format format);
  struct MaxSamplesEntry {
    gpu::Format format;
    uint32_t wanted, samples;
  };
  std::vector<MaxSamplesEntry> max_samples;
  void RestoreContents(Target& t);

  // Targets by surface (color or depth, the surface object, its size,
  // samples, the format they're drawn in, tiled), and the ones being drawn
  // into now.
  std::map<std::array<uint32_t, 7>, Target> targets;
  // The last targets GetTarget found, by their keys: checked before the
  // map, whose 7-word keys cost more to compare along its path. Entries are
  // removed only at a frame's start (FreeIdleTargets), which clears these.
  struct RecentTarget {
    std::array<uint32_t, 7> key{};
    Target* target = nullptr;
  };
  std::array<RecentTarget, 4> recent_targets{};
  uint32_t recent_target_next = 0;
  Target* bound_color = nullptr;
  Target* bound_depth = nullptr;
  gpu::Extent2D render_extent{};
  bool rendering = false;
  // The target resolved to the front buffer this frame, and the front
  // buffer's size.
  Target* front = nullptr;
  gpu::Extent2D front_extent{};
  bool logged_front = false;
  std::unordered_set<uint64_t> logged_tilings, logged_tiled_resolves;

  // What's shown, and this frame's resolve destinations (for showing one).
  // `shown` is the shown image (kShownFormat), made at its first use
  // (EnsureShownImage): only --xbox_gamma, dumps, show_resolve, a
  // multisampled frame or a frame with no front buffer resolve need it;
  // otherwise the frame's target is shown as it is. `presented` is this
  // frame's pick.
  gpu::Image* shown = nullptr;
  gpu::Image* presented = nullptr;
  bool shown_failed = false;
  Clock::time_point last_shown_use{};
  int logged_presented = -1;  // the last way logged: 1 direct, 0 copied
  uint32_t presented_switches = 0;  // logged at most 10 times
  bool EnsureShownImage();
  // --xbox_gamma: a gamma table (xbox_gamma_table.h) applied to `shown` in
  // place (gamma.comp).
  const uint16_t* gamma_values = nullptr;
  bool logged_gamma_failure = false;
  struct Resolved {
    gpu::Image* object;
    gpu::Extent2D extent;
    uint32_t address, format, flags;
    gpu::Format host_format;
    uint32_t fetch[6];  // the destination's fetch constant, addresses physical
    // A target's image handed over (at the target's scale): held by the
    // destination only until a later hand-over gives it back to a target.
    bool handed = false;
    Scale scale;
    bool depth = false;  // a depth target's image handed over
  };
  std::vector<Resolved> frame_resolves;
  // The resolve's image still in SHADER_READ_ONLY_OPTIMAL as its texture's.
  bool Held(const Resolved& r) const {
    return !r.handed || textures.HoldsHanded(r.fetch, r.scale, r.object);
  }
  uint64_t frames = 0;  // for logging the resolve list now and then
  size_t last_frame_resolves = 0;

  // A dump being read back: the images' data, one after another.
  struct Dumped {
    std::string name;
    gpu::Format format;
    gpu::Extent2D extent;
    uint64_t offset;
  };
  std::vector<Dumped> dumped;
  gpu::Buffer* dump_object = nullptr;
  void RecordDump(gpu::Extent2D shown_extent, const std::string& prefix,
                  bool with_resolves);

  // Resolves drawn (the backend's DrawResolve): source and destination
  // pairs logged so far.
  std::unordered_set<uint64_t> logged_resolves;

  // Movies' frames (DrawMovie, drawn by the backend): per frame in
  // flight, the three planes and the buffer they're uploaded through. Made
  // at the first frame, for its size.
  struct MovieUpload {
    gpu::Image* planes[3] = {};
    gpu::Buffer* staging = nullptr;
    uint8_t* mapped = nullptr;
  };
  std::vector<MovieUpload> movie_uploads;
  gpu::Extent2D movie_extent{};
  bool movie_failed = false;

  uint32_t frame = 0;

  // Textures, and white and zero 1x1 placeholders of each type for what
  // can't be had yet (our draws' texture sets, scene_draws.h).
  TextureCache textures;
  // The merged objects' texture arrays (layer_arrays.h).
  LayerArrays layer_arrays;
  gpu::Image* dummy_2d_array = nullptr;
  gpu::Image* dummy_3d = nullptr;
  gpu::Image* dummy_cube = nullptr;
  gpu::Image* zero_2d_array = nullptr;
  gpu::Image* zero_3d = nullptr;
  gpu::Image* zero_cube = nullptr;
  gpu::View* dummy_views[3] = {};  // 2D array, 3D, cube
  gpu::View* zero_views[3] = {};

  Stats stats;

  // An image from the backend, its memory counted (gpu_memory.h).
  gpu::Image* NewImage(const gpu::ImageDesc& desc, const void* initial = nullptr) {
    gpu::Image* image = backend->CreateImage(desc, initial);
    if (image) {
      gpu_memory::Allocated(gpu_memory::Kind::kImage, backend->MemorySize(image));
    }
    return image;
  }
  // The bound surface's target, made (and cleared) on first use; null if
  // its format isn't drawn.
  // `upscaled`: the full-size picture an upscaled 3D view's surface gets.
  Target* GetTarget(uint32_t object, bool depth, bool upscaled = false);
  // Clears the whole target (aspects: all if 0).
  void ClearTarget(Target& target, const ClearValue& value, uint32_t aspects = 0);
  // Draws the source's rectangle (left, top, right, bottom; the whole
  // destination if null) into the resolve's destination texture at the
  // point (x, y; 0, 0 if null).
  bool ResolveInto(Target& source, uint32_t destination,
                   const int32_t* rect, const int32_t* point, uint32_t flags);
  // kResolveIntoFrame: the source drawn whole into `dest` (one sample, the
  // same scale) at the same place, as ResolveInto's resolve draw would
  // draw it into a texture.
  bool ResolveIntoTarget(Target& source, Target& dest, uint32_t flags);
  std::unordered_set<uint64_t> logged_target_resolves;
  // A resolve as the library's Resolve (sub_822AFA58) takes it: flags as
  // the XDK's D3DRESOLVE, from the bound surfaces; then the clears its flags
  // ask for (0x100 color, 0x200 depth and stencil).
  void Resolve(uint32_t flags, const int32_t* rect, uint32_t destination, const int32_t* point,
               bool level_or_slice, const float* clear_color, float clear_z,
               uint32_t clear_stencil);
  // Predicated tiling (see "Predicated tiling" in docs/archived_docs/gpu-functions.md):
  // the surfaces are drawn whole, not tile by tile, so targets made while
  // tiling are as large as the tiles together.
  bool tiling = false;
  gpu::Extent2D tiling_extent{};
  // The tiled targets alive (key word 6 set), and when a tiling last began:
  // they're freed after kTiledTargetsIdle without one (FreeIdleTargets).
  // Every tiling clears them first (BeginTiling), so nothing in them is
  // lost.
  uint32_t tiled_targets = 0;
  Clock::time_point last_tiling{};
  void FreeIdleTargets(Clock::time_point now);
  // Frames begun (BeginFrame), and buffers waiting for the frames that may
  // still use them (a frame's start waits for its slot's last use, so one
  // retired at frame N is unused once frame N + frames in flight starts).
  uint64_t frame_number = 0;
  struct RetiredBuffer {
    uint64_t frame_number;
    gpu::Buffer* buffer;
    uint64_t memory_size;
  };
  std::vector<RetiredBuffer> retired_buffers;
  void DestroyRetiredBuffers();
  bool CreateMovieResources(gpu::Extent2D extent);
  // The movies' planes and buffers retired (the images through the texture
  // cache's RetirePassImage, which waits for the frames in flight too).
  void ReleaseMovieResources();
  Clock::time_point last_movie{};
  void EndRendering();
  // Begins a pass drawing into the targets (either may be null), if it
  // isn't the one begun.
  void BeginRendering(Target* color, Target* depth);
#if defined(ITC_ENHANCED_RENDERING)
  // Before the 3D view's first see-through draw, `list`'s: ambient occlusion (--ao) over the
  // solid ones, then the street lamps' beams (--lamp_beams) added to them, once a frame.
  void DrawBeforeSeeThrough(uint32_t list, Target* color, Target* depth);
  uint64_t occlusion_frame = 0;  // frame_number + 1 of the last with them
  // The per-object motion blur (--motion_blur_style): the 3D view's motion had before it's
  // resolved into the frame (true if it was), and the frame blurred by it after, upscaled or not
  // and before the HUD.
  bool PrepareObjectBlur(Target& source, gpu::Extent2D output);
  void DrawObjectBlur(Target& frame);
  float BlurOpen() const;
  // The 3D view as it's in the frame, for the next one's cars (--car_screen_reflections).
  void KeepCarMirror(Target& source, Target& frame, gpu::Extent2D size, float exposure);
  // In VR (vr/vr.h): this frame is seen by each eye, and their matrices.
  bool in_vr = false;
  float world_eyes[2][16], panel_eyes[2][16];
  float around[vr::kFaces][16];
  bool around_kept = false;  // the reflections' picture was last drawn all around
  // The cars' round reflection picture drawn larger with it, from a frame's start on.
  void FollowSharpReflections();
  static bool IsCarReflections(const Target& t) {  // camera pass 4's
    return ClassOf(t.object) == SurfaceClass::kReflection && t.guest_extent.width == 256 &&
           t.guest_extent.height == 256;
  }
  bool sharp_reflections = false;
  bool blur_failed = false;
#endif
  bool CreateDummyTextures();
};

bool Passes::State::CreateDummyTextures() {
  // White or zero, ready to sample.
  const uint8_t white[6][4] = {{255, 255, 255, 255}, {255, 255, 255, 255}, {255, 255, 255, 255},
                               {255, 255, 255, 255}, {255, 255, 255, 255}, {255, 255, 255, 255}};
  const uint8_t zero[6][4] = {};
  for (bool is_white : {true, false}) {
    const void* texels = is_white ? &white : &zero;
    gpu::ImageDesc desc;
    desc.format = gpu::Format::kR8G8B8A8Unorm;
    desc.usage = gpu::kImageSampled | gpu::kImageCopyDest;
    desc.type = gpu::ImageType::k2DArray;
    gpu::Image* array = NewImage(desc, texels);
    desc.type = gpu::ImageType::k3D;
    gpu::Image* volume = NewImage(desc, texels);
    desc.type = gpu::ImageType::kCube;
    desc.layers = 6;
    gpu::Image* cube = NewImage(desc, texels);
    if (!array || !volume || !cube) {
      return false;
    }
    (is_white ? dummy_2d_array : zero_2d_array) = array;
    (is_white ? dummy_3d : zero_3d) = volume;
    (is_white ? dummy_cube : zero_cube) = cube;
    gpu::View** views = is_white ? dummy_views : zero_views;
    const gpu::ImageType types[3] = {gpu::ImageType::k2DArray, gpu::ImageType::k3D,
                                     gpu::ImageType::kCube};
    gpu::Image* images[3] = {array, volume, cube};
    for (uint32_t i = 0; i < 3; i++) {
      gpu::ViewDesc view;
      view.type = types[i];
      views[i] = backend->CreateView(images[i], view);
      if (!views[i]) {
        return false;
      }
    }
  }
  return true;
}

void Passes::State::EndRendering() {
  if (rendering) {
    debug::phases::Scope phase(debug::phases::kRenderBackendPasses);
    backend->EndPass();
    rendering = false;
  }
}

#if defined(ITC_ENHANCED_RENDERING)
void Passes::State::DrawBeforeSeeThrough(uint32_t list, Target* color, Target* depth) {
  UpscaleScene* view = scene->upscale_scene();
  if ((!ITC_FLAG(ao) && !ITC_FLAG(lamp_beams) && !ITC_FLAG(headlight_beams)) || !view || !color || !depth || occlusion_frame == frame_number + 1 ||
      !view->IsMainView(color->object)) {
    return;
  }
  // (All solid draws come first, in races, the parking areas and the garage alike. What's drawn
  // without the depth is the backdrop.)
  const std::span<const draws::Draw> draws = scene->Draws(list);
  if (draws.empty() || !draws.front().state.blend || !draws.front().state.z_enable) {
    return;
  }
  occlusion_frame = frame_number + 1;
  gpu::Backend::OcclusionRun run;
  if (!view->DescribeOcclusion(run)) {
    return;
  }
  EndRendering();
  RestoreContents(*color);
  RestoreContents(*depth);
  run.color = color->image;
  run.depth = depth->image;
  run.size = {std::min(color->extent.width, depth->extent.width),
              std::min(color->extent.height, depth->extent.height)};
  run.reach = float(std::clamp(ITC_FLAG(ao_radius), 25, 1000)) / 100.0f;
  run.strength = float(std::clamp(ITC_FLAG(ao_strength), 0, 200)) / 100.0f;
  run.show = ITC_FLAG(ao_debug);
  if (ITC_FLAG(ao)) {
    backend->DrawOcclusion(run);
  }
  for (uint32_t eye = 0; eye < (in_vr ? 2u : 1u); eye++) {
    if (in_vr) {
      view->SeeFrom(world_eyes[eye]);
    }
    gpu::Backend::BeamRun beams;
    if (view->DescribeBeams(beams)) {
      beams.view.color = run.color;
      beams.view.depth = run.depth;
      beams.view.size = run.size;
      beams.view.eye = eye;
      beams.view.eyes = in_vr ? 2 : 1;
      beams.strength = float(std::clamp(ITC_FLAG(lamp_beams_strength), 0, 300)) / 100.0f;
      if (beams.lamp_count || beams.head_count) {
        backend->DrawBeams(beams);
      }
    }
    if (in_vr) {
      view->SeeFrom(nullptr);
    }
  }
}

// Half the time the shutter is open, in frames: at 100% it's open half a tick (1/60 s), whatever
// the frame rate.
float Passes::State::BlurOpen() const {
  const draws::Packet* packet = scene->packet();
  if (!packet || !packet->object_blur || packet->step_seconds <= 0.0f) {
    return 0.0f;
  }
  const float strength = float(std::clamp(ITC_FLAG(motion_blur_strength), 0, 200)) / 100.0f;
  return strength * 0.5f / 60.0f / std::max(packet->step_seconds, 0.0005f);
}

void Passes::State::KeepCarMirror(Target& source, Target& frame, gpu::Extent2D size,
                                  float exposure) {
  UpscaleScene* view = scene->upscale_scene();
  gpu::Backend::CarMirrorRun run;
  if (!view || !view->IsMainView(source.object) || !view->DescribeMirror(run)) {
    return;
  }
  const uint32_t depth_object = render::BoundTargets().depth;
  Target* depth = depth_object ? GetTarget(depth_object, true) : nullptr;
  if (!depth || depth->extent.width != source.extent.width ||
      depth->extent.height != source.extent.height) {
    return;
  }
  RestoreContents(*depth);
  run.picture = frame.image;
  run.picture_size = size;
  run.depth = depth->image;
  run.depth_size = depth->extent;
  run.scale = 1.0f / exposure;
  if (backend->KeepCarMirror(run)) {
    view->MirrorKept();
  }
}

void Passes::State::FollowSharpReflections() {
  const bool wanted = ITC_FLAG(car_screen_reflections) && scene->upscale_scene();
  if (wanted == sharp_reflections) {
    return;
  }
  sharp_reflections = wanted;
  for (auto it = targets.begin(); it != targets.end();) {
    const Target& t = it->second;
    if (ClassOf(t.object) != SurfaceClass::kReflection || t.guest_extent.width != 256 ||
        t.guest_extent.height != 256) {
      ++it;
      continue;
    }
    textures.RetirePassImage(it->second.image);
    it = targets.erase(it);
  }
  recent_targets.fill({});
  recent_target_next = 0;
}

bool Passes::State::PrepareObjectBlur(Target& source, gpu::Extent2D output) {
  UpscaleScene* view = scene->upscale_scene();
  const float open = view ? BlurOpen() : 0.0f;
  if (open <= 0.0f || !view->IsMainView(source.object)) {
    return false;
  }
  const uint32_t depth_object = render::BoundTargets().depth;
  Target* depth = depth_object ? GetTarget(depth_object, true) : nullptr;
  gpu::Backend::UpscaleRun run;
  if (!depth || depth->extent.width != source.extent.width ||
      depth->extent.height != source.extent.height || !view->DescribeBlur(run, open)) {
    return false;
  }
  RestoreContents(*depth);
  run.depth = depth->image;
  run.color_size = source.extent;
  run.output = output;
  if (!backend->PrepareMotionBlur(run)) {
    blur_failed = true;  // the game's own from the next frame on
    return false;
  }
  return true;
}

void Passes::State::DrawObjectBlur(Target& frame) {
  gpu::Backend::MotionBlurRun run;
  run.frame = frame.image;
  run.size = frame.extent;
  run.open = BlurOpen();
  run.show = ITC_FLAG(motion_blur_debug);
  backend->DrawMotionBlur(run);
}
#endif

void Passes::State::BeginRendering(Target* color, Target* depth) {
  if (rendering && bound_color == color && bound_depth == depth) {
    return;
  }
  debug::phases::Scope phase(debug::phases::kRenderBackendPasses);
  EndRendering();
  if (color) {
    RestoreContents(*color);
  }
  if (depth) {
    RestoreContents(*depth);
  }
  gpu::PassTarget color_target, depth_target;
  gpu::Extent2D extent{UINT32_MAX, UINT32_MAX};
  if (color) {
    backend->Use(color->image, gpu::Usage::kColorTarget);
    color_target.image = color->image;
    extent = color->extent;
  }
  if (depth) {
    backend->Use(depth->image, gpu::Usage::kDepthTarget);
    depth_target.image = depth->image;
    extent = {std::min(extent.width, depth->extent.width),
              std::min(extent.height, depth->extent.height)};
  }
  backend->BeginPass(color_target, depth_target, {0, 0, extent.width, extent.height});
  bound_color = color;
  bound_depth = depth;
  render_extent = extent;
  rendering = true;
}

Target* Passes::State::GetTarget(uint32_t object,
                                 bool depth, bool upscaled) {
  Surface surface = ReadSurface(object);
  gpu::Format format = depth ? kDepthFormat : ColorFormat(surface.format);
  if (format == gpu::Format::kUndefined || !surface.pitch) {
    return nullptr;
  }
#if defined(ITC_ENHANCED_RENDERING)
  // The 3D view with an upscaler, and its upscaled picture.
  const MainView* rays = view_scale.x > 0.0f ? scene->main_view() : nullptr;
  const bool view = rays && !upscaled && rays->IsMainView(object);
#else
  constexpr bool view = false;
#endif
  // A target an image, by the surface object the game made it as, its size,
  // samples and format. Surfaces drawn while tiling get targets of their
  // own, as large as the tiles together.
  const uint32_t k0 = uint32_t(depth), k1 = object, k2 = surface.width, k3 = surface.height,
                 k4 = surface.msaa, k5 = uint32_t(format),
                 k6 = (tiling ? 1u : 0u) | (view ? 2u : 0u) | (upscaled ? 4u : 0u);
  // Compared word by word with the values in registers (a key built in the
  // stack and read back in vectors stalls: the loads wider than the stores).
  for (const RecentTarget& r : recent_targets) {
    const uint32_t* k = r.key.data();
    if (r.target && ((k[0] ^ k0) | (k[1] ^ k1) | (k[2] ^ k2) | (k[3] ^ k3) | (k[4] ^ k4) |
                     (k[5] ^ k5) | (k[6] ^ k6)) == 0) {
      return r.target->image ? r.target : nullptr;
    }
  }
  const std::array<uint32_t, 7> key{k0, k1, k2, k3, k4, k5, k6};
  auto [it, added] = targets.try_emplace(key);
  Target& t = it->second;
  recent_targets[recent_target_next] = {key, &t};
  recent_target_next = (recent_target_next + 1) % recent_targets.size();
  if (!added) {
    return t.image ? &t : nullptr;
  }
  if (tiling) {
    tiled_targets++;
  }
#if defined(ITC_ENHANCED_RENDERING)
  t.object = object;
#endif
  t.depth = depth;
  t.surface = surface;
  t.format = format;
#if defined(ITC_ENHANCED_RENDERING)
  t.view = view;
#endif
  t.samples = view || upscaled ? 1 : TargetSamples(surface.msaa, format);
  t.guest_extent = {std::clamp(surface.width, 1u, 8192u), std::clamp(surface.height, 1u, 8192u)};
  if (tiling) {
    t.guest_extent = {std::max(t.guest_extent.width, tiling_extent.width),
                      std::max(t.guest_extent.height, tiling_extent.height)};
  }
  const SurfaceClass surface_class = ClassOf(object);
  // (The frame, the 3D view and the post effects' smaller copies of them are 16:9.)
  t.scale = surface_class != SurfaceClass::kShadow && surface_class != SurfaceClass::kReflection &&
                    t.guest_extent.width * 9 == t.guest_extent.height * 16
                ? frame_scale
                : Scale{scale, scale};
  const Scale usual = t.scale;
  if (surface_class == SurfaceClass::kShadow && shadow_scale > 0.0f) {
    t.scale = {shadow_scale, shadow_scale};
#if defined(ITC_ENHANCED_RENDERING)
  } else if (vr::Active() && IsCarReflections(t)) {
    t.scale = {6.0f, 6.0f};  // (1536x1536: six faces of 512x768)
#endif
  } else if (surface_class == SurfaceClass::kReflection && reflection_scale > 0.0f) {
    t.scale = {reflection_scale, reflection_scale};
#if defined(ITC_ENHANCED_RENDERING)
  } else if (surface_class == SurfaceClass::kReflection && sharp_reflections &&
             t.guest_extent.width == 256 && t.guest_extent.height == 256) {
    t.scale = {std::max(scale, 4.0f), std::max(scale, 4.0f)};
  } else if (t.view) {
    t.scale = view_scale;
#endif
  }
  const uint32_t largest = std::max(t.guest_extent.width, t.guest_extent.height);
  if (t.scale != usual && float(largest) * std::max(t.scale.x, t.scale.y) > float(max_image_size)) {
    const float capped = float(max_image_size) / float(largest);
    ITC_LOG_WARN("native renderer: a {}x{} target's scale {} capped at {}: the device's images "
                 "are at most {} wide",
                 t.guest_extent.width, t.guest_extent.height, t.scale.Text(), capped, max_image_size);
    t.scale = {capped, capped};
  }
  t.extent = ScaledBy(t.guest_extent, t.scale);
  if (!CreateTargetImage(t)) {
    ITC_LOG_ERROR("native renderer: couldn't create a {}x{} target", t.extent.width,
                  t.extent.height);
    t.image = nullptr;
    return nullptr;
  }
  ITC_LOG_INFO("native renderer: {} target: surface {:08X}, pitch {}, MSAA {}, format {}; {}x{}{} "
               "({}x{} drawn, {} samples{})",
               depth ? "depth" : "color", object, surface.pitch, surface.msaa,
               surface.format, t.guest_extent.width, t.guest_extent.height,
               tiling ? " (tiled)" : "", t.extent.width, t.extent.height, t.samples,
               surface_class == SurfaceClass::kShadow       ? ", a shadow target"
               : surface_class == SurfaceClass::kReflection ? ", a reflection target"
                                                            : "");
  stats.targets++;
  ClearValue initial;
  initial.depth = 1.0f;
  ClearTarget(t, initial);
  return &t;
}

uint32_t Passes::State::TargetSamples(uint32_t msaa, gpu::Format format) {
  if (msaa == 0) {
    return 1;
  }
  const uint32_t wanted = PlayerSamples(msaa);
  // What the GPU takes for this format and for depth alike (a target's
  // color and depth must match), by format, once.
  for (const auto& [f, w, samples] : max_samples) {
    if (f == format && w == wanted) {
      return samples;
    }
  }
  const uint32_t samples =
      std::min(backend->MaxSamples(format, wanted), backend->MaxSamples(kDepthFormat, wanted));
  if (samples != wanted) {
    ITC_LOG_WARN("native renderer: {}x MSAA isn't available for format {}; {}x instead",
                    wanted, uint32_t(format), samples);
  }
  max_samples.push_back({format, wanted, samples});
  return samples;
}

bool Passes::State::CreateTargetImage(Target& t) {
  gpu::ImageDesc desc;
  desc.format = t.format;
  desc.width = t.extent.width;
  desc.height = t.extent.height;
  desc.samples = t.samples;
  desc.usage = gpu::kImageSampled | gpu::kImageCopySource | gpu::kImageCopyDest |
               (t.depth ? gpu::kImageDepthTarget : gpu::kImageColorTarget);
  t.image = NewImage(desc);
  return t.image != nullptr;
}

void Passes::State::RestoreContents(Target& t) {
  if (!t.handed_image) {
    return;
  }
  gpu::Image* handed = t.handed_image;
  t.handed_image = nullptr;
  if (!textures.HoldsHanded(t.handed_fetch, t.handed_scale, handed)) {
    return;  // gone (a race's end): as after a clear
  }
  EndRendering();
  // The destination keeps its image ready to sample.
  backend->Use(handed, gpu::Usage::kCopySource);
  backend->Use(t.image, gpu::Usage::kCopyDest);
  backend->CopyImage(handed, t.image, t.extent.width, t.extent.height);
  backend->Use(handed, gpu::Usage::kSampled);
  stats.resolves_copied_back++;
  if (logged_copy_backs.insert(uint64_t(t.surface.pitch) << 32 | t.handed_fetch[1]).second) {
    ITC_LOG_INFO("native renderer: target (pitch {}, format {}) drawn or read again without a "
                 "clear after handing its image to {:08X}: copied back",
                 t.surface.pitch, t.surface.format, t.handed_fetch[1] & 0xFFFFF000u);
  }
}

void Passes::State::ClearTarget(Target& target, const ClearValue& value, uint32_t aspects) {
  // (A stencil clear alone clears nothing: the depth format has none.)
  const uint32_t cleared = (aspects ? aspects : target.aspects()) & target.aspects();
  if (!cleared) {
    return;
  }
  EndRendering();
  if (cleared == target.aspects()) {
    target.handed_image = nullptr;  // all of it cleared
  }
  backend->Use(target.image, gpu::Usage::kCopyDest);
  if (target.depth) {
    backend->ClearDepthStencil(target.image, value.depth, value.stencil,
                               (cleared & kAspectDepth) != 0, (cleared & kAspectStencil) != 0);
  } else {
    uint32_t bits[4];
    std::memcpy(bits, value.color, sizeof(bits));
    backend->ClearColor(target.image, bits);
  }
}

bool Passes::State::ResolveInto(Target& source,
                                uint32_t destination, const int32_t* rect,
                                const int32_t* point, uint32_t flags) {
  // The destination texture's fetch constant (+28..+48), its addresses
  // made physical as SetTexture makes them.
  uint32_t fetch[6];
  for (uint32_t k = 0; k < 6; k++) {
    fetch[k] = guest::LoadU32(destination + 28 + 4 * k);
  }
  fetch[1] = (fetch[1] & 0xFFFu) | GpuPhysicalAddress(fetch[1] & 0xFFFFF000u);
  fetch[5] = (fetch[5] & 0xFFFu) | GpuPhysicalAddress(fetch[5] & 0xFFFFF000u);
  RestoreContents(source);
  TextureCache::ResolveDestination dest;
  if (!textures.GetResolveDestination(fetch, source.scale, dest)) {
    return false;
  }
  // Source rectangle (left, top, right, bottom) and destination point.
  int32_t left = 0, top = 0, right = int32_t(dest.width), bottom = int32_t(dest.height);
  if (rect) {
    left = rect[0];
    top = rect[1];
    right = rect[2];
    bottom = rect[3];
  }
  int32_t x = point ? point[0] : 0, y = point ? point[1] : 0;
  left = std::max(left, 0);
  top = std::max(top, 0);
  right = std::min(right, int32_t(source.guest_extent.width));
  bottom = std::min(bottom, int32_t(source.guest_extent.height));
  int32_t width = std::min(right - left, int32_t(dest.width) - x);
  int32_t height = std::min(bottom - top, int32_t(dest.height) - y);
  uint64_t log_key = uint64_t(reinterpret_cast<uintptr_t>(&source)) * 31 + (fetch[1] >> 12);
  if (logged_resolves.insert(log_key).second) {
    ITC_LOG_INFO("native renderer: resolve from {} target (EDRAM base {}, pitch {}, MSAA {}, "
                 "format {}) rect {},{}-{},{} to {:08X} at {},{}, flags {:08X}",
                 source.depth ? "depth" : "color", source.surface.edram_base,
                 source.surface.pitch, source.surface.msaa, source.surface.format, left, top, right,
                 bottom, fetch[1] & 0xFFFFF000u, x, y, flags);
  }
  if (width <= 0 || height <= 0 || x < 0 || y < 0) {
    return false;
  }
  // In the images' pixels: each edge scaled and rounded, the same in the
  // source and the destination (made at the source's scale), so the copy
  // stays one to one.
  const Scale source_scale = source.scale, dest_scale = dest.scale;
  int32_t host_x = ScaledBy(x, dest_scale.x), host_y = ScaledBy(y, dest_scale.y);
  int32_t host_left = ScaledBy(left, source_scale.x), host_top = ScaledBy(top, source_scale.y);
  int32_t host_width =
      std::min({ScaledBy(x + width, dest_scale.x) - host_x,
                ScaledBy(left + width, source_scale.x) - host_left,
                int32_t(dest.host_width) - host_x, int32_t(source.extent.width) - host_left});
  int32_t host_height =
      std::min({ScaledBy(y + height, dest_scale.y) - host_y,
                ScaledBy(top + height, source_scale.y) - host_top,
                int32_t(dest.host_height) - host_y, int32_t(source.extent.height) - host_top});
  if (host_width <= 0 || host_height <= 0) {
    return false;
  }
  // Red and blue swapped as the library's Resolve sets RB_COPY_DEST_INFO's
  // copy_dest_swap: when the destination's swizzle takes X from another
  // component than the first (bits 1-3 of fetch word 3), so sampling it
  // through the swizzle swaps them back.
  bool swap = !source.depth && ((fetch[3] >> 1) & 7) != 0;
  // The exponent bias: flags bits 26-31, signed (likely; 0xF4000000 is -3
  // on the main view's HDR copies).
  int32_t bias = int32_t(flags) >> 26;
  // A whole-image copy from a single-sample color target: the pass has drawn
  // into its texture. The target's image is handed to the destination, and
  // what the copy did is left to the readers (the views' swizzle, the
  // reader scale); the target draws next into the image the destination
  // held (or a new one).
  bool whole = host_x == 0 && host_y == 0 && host_left == 0 && host_top == 0 &&
               uint32_t(host_width) == dest.host_width &&
               uint32_t(host_height) == dest.host_height &&
               dest.host_width == source.extent.width && dest.host_height == source.extent.height;
  // A depth target's image is sampled as depth (the copy is the depth as
  // is, into an R32F texture), where its format can be filtered.
  bool color_hand_over = !source.depth &&
                         FormatComponents(source.format) == FormatComponents(dest.native_format) &&
                         FormatComponents(source.format) != 0;
  bool depth_hand_over = source.depth && dest.native_format == gpu::Format::kR32Float &&
                         bias == 0 && depth_filterable;
  if (hand_over_resolves && whole && !dest.copied && source.samples == 1 &&
      (color_hand_over || depth_hand_over)) {
    float reader_scale = 0.0f;
    float factor = std::ldexp(1.0f, bias);
    if (dest.normalized) {
      // What the normalized format kept: 0-1 (nothing to do for a
      // normalized target and no bias).
      if (bias != 0 || !IsUnorm(source.format)) {
        reader_scale = factor;
      }
    } else if (bias != 0) {
      reader_scale = -factor;
    }
    EndRendering();
    backend->Use(source.image, gpu::Usage::kSampled);
    TextureCache::HandedImage handed{source.image, source.format, source.depth};
    TextureCache::HandedImage back =
        textures.HandOver(fetch, source.scale, handed, swap, reader_scale);
    if (back.object) {
      source.image = back.object;  // ready to sample, as handed
    } else {
      if (logged_new_target_images < 40) {
        logged_new_target_images++;
        ITC_LOG_INFO("native renderer: hand-over to {:08X} ({}x{}, held its own {} format {}) "
                     "from target {:08X} format {}: a new target image",
                     fetch[1] & 0xFFFFF000u, dest.host_width, dest.host_height,
                     dest.handed ? "no:" : "yes:", int(dest.format), source.surface.pitch,
                     int(source.format));
      }
      source.image = nullptr;
      if (!CreateTargetImage(source)) {
        ITC_LOG_ERROR("native renderer: couldn't create a {}x{} target", source.extent.width,
                      source.extent.height);
      }
      stats.targets++;
    }
    // What the target held is in the handed image now: copied back before
    // the target is drawn into or read again (RestoreContents), unless its
    // next use draws over all of it (kResolveDiscardSource).
    if (flags & kResolveDiscardSource) {
      source.handed_image = nullptr;
      stats.copy_backs_discarded++;
    } else {
      source.handed_image = handed.object;
    }
    std::copy(fetch, fetch + 6, source.handed_fetch);
    source.handed_scale = source.scale;
    stats.resolves_handed++;
    Resolved& resolved = frame_resolves.emplace_back();
    resolved = {handed.object, {dest.host_width, dest.host_height}, fetch[1] & 0xFFFFF000u,
                fetch[1] & 0x3F, flags,
                source.depth ? gpu::Format::kR32Float : source.format};
    std::copy(fetch, fetch + 6, resolved.fetch);
    resolved.handed = true;
    resolved.scale = source.scale;
    resolved.depth = source.depth;
    return true;
  }
  if (!dest.copied && !textures.RestoreResolveDestination(fetch, source.scale, dest)) {
    return false;
  }
  EndRendering();
  backend->Use(source.image, source.depth ? gpu::Usage::kDepthSampled : gpu::Usage::kSampled);
  backend->Use(dest.object, gpu::Usage::kColorTarget);
  gpu::ResolveDraw draw;
  draw.source = source.image;
  draw.dest = dest.object;
  draw.area = {host_x, host_y, uint32_t(host_width), uint32_t(host_height)};
  draw.offset[0] = host_left - host_x;
  draw.offset[1] = host_top - host_y;
  draw.samples = source.depth ? 1 : int32_t(source.samples);
  draw.scale = std::ldexp(1.0f, bias);
  draw.swap_red_blue = swap;
  // A normalized destination kept as floats (TextureCache's
  // GetResolveDestination): clamped as the normalized format would.
  draw.clamp_unit = dest.normalized && !IsUnorm(dest.format);
  if (!backend->DrawResolve(draw)) {
    return false;
  }
  backend->Use(dest.object, gpu::Usage::kSampled);
  Resolved& resolved = frame_resolves.emplace_back();
  resolved = {dest.object, {dest.host_width, dest.host_height}, fetch[1] & 0xFFFFF000u,
              fetch[1] & 0x3F, flags, dest.format};
  std::copy(fetch, fetch + 6, resolved.fetch);
  return true;
}

bool Passes::State::ResolveIntoTarget(Target& source, Target& dest, uint32_t flags) {
  if (source.depth || dest.depth || &source == &dest || dest.samples != 1 ||
      (source.scale != dest.scale && !source.view)) {
    if (logged_target_resolves.insert(1).second) {
      ITC_LOG_WARN("native renderer: a resolve into the frame's target (pitch {}, {} samples, "
                   "scale {}) from target pitch {} (scale {}) can't be drawn: skipped",
                   dest.surface.pitch, dest.samples, dest.scale.Text(), source.surface.pitch,
                   source.scale.Text());
    }
    return false;
  }
  const uint32_t width = source.view ? dest.extent.width : std::min(source.extent.width, dest.extent.width);
  const uint32_t height = source.view ? dest.extent.height : std::min(source.extent.height, dest.extent.height);
  if (!width || !height) {
    return false;
  }
  RestoreContents(source);
  // All of the destination drawn over: what it held (or a handed image's
  // copy-back) isn't needed.
  if (width == dest.extent.width && height == dest.extent.height) {
    dest.handed_image = nullptr;
  } else {
    RestoreContents(dest);
  }
  if (logged_target_resolves.insert(uint64_t(source.surface.pitch) << 32 | dest.surface.pitch)
          .second) {
    ITC_LOG_INFO("native renderer: target (pitch {}, MSAA {}, format {}) resolved straight into "
                 "the frame's target (pitch {}, format {}): {}x{}",
                 source.surface.pitch, source.surface.msaa, source.surface.format,
                 dest.surface.pitch, dest.surface.format, width, height);
  }
  EndRendering();
  const float exposure = std::ldexp(1.0f, int32_t(flags) >> 26);
#if defined(ITC_ENHANCED_RENDERING)
  const bool blurred = width == dest.extent.width && height == dest.extent.height &&
                       PrepareObjectBlur(source, dest.extent);
  if (source.view) {
    const bool drawn = UpscaleInto(source, dest, width, height, exposure);
    if (drawn) {
      KeepCarMirror(source, dest, {width, height}, exposure);
    }
    if (drawn && blurred) {
      DrawObjectBlur(dest);
    }
    return drawn;
  }
#endif
  backend->Use(source.image, gpu::Usage::kSampled);
  backend->Use(dest.image, gpu::Usage::kColorTarget);
  gpu::ResolveDraw draw;
  draw.source = source.image;
  draw.dest = dest.image;
  draw.area = {0, 0, width, height};
  draw.samples = int32_t(source.samples);
  draw.scale = exposure;
  // (A normalized target clamps as it's written; a float one keeps what the
  // source has, as a resolve between the two formats would.)
  const bool drawn = backend->DrawResolve(draw);
#if defined(ITC_ENHANCED_RENDERING)
  if (drawn && scene->rt_scene() && scene->rt_scene()->IsMainView(source.object) &&
      source.extent.width == dest.extent.width && source.extent.height == dest.extent.height) {
    MakeShadingRates(dest.image, dest.extent, 1.0f, nullptr, false, dest);
  }
  if (drawn) {
    KeepCarMirror(source, dest, {width, height}, exposure);
  }
  if (drawn && blurred) {
    DrawObjectBlur(dest);
  }
#endif
  return drawn;
}

#if defined(ITC_ENHANCED_RENDERING)
void Passes::State::SetUpUpscaler() {
  const std::string& kind = upscaler_kind = ITC_FLAG(upscaler);
  view_scale = {0.0f, 0.0f};
  upscaler_quality = ITC_FLAG(upscaler_quality);
  if (kind == "off" || !backend->CanUpscale()) {
    if (kind != "off") {
      ITC_LOG_WARN("native renderer: --upscaler={}: this renderer or GPU has none (it's for "
                   "--renderer=vulkan-enhanced and vulkan-rt); off", kind);
    }
    return;
  }
  if (kind != "fsr") {
    ITC_LOG_WARN("native renderer: --upscaler={}: not off or fsr; off", kind);
    return;
  }
  const std::string& quality = upscaler_quality;
  float ratio = 1.5f;
  if (quality == "native") {
    ratio = 1.0f;
  } else if (quality == "balanced") {
    ratio = 1.7f;
  } else if (quality == "performance") {
    ratio = 2.0f;
  } else if (quality == "ultra_performance") {
    ratio = 3.0f;
  } else if (quality != "quality") {
    ITC_LOG_WARN("native renderer: --upscaler_quality={}: not native, quality, balanced, "
                 "performance or ultra_performance; quality", quality);
  }
  // (A whole number of 16 x 9 pixels, so both sides are whole and the rays' camera and the
  // draws' agree.)
  const float full = float(kMainViewPitch) * frame_scale.x;
  if (ratio == 1.0f) {
    view_scale = frame_scale;
  } else if (Filled()) {  // (another shape: whole pixels each way)
    view_scale = {std::max(std::round(full / ratio), 16.0f) / float(kMainViewPitch),
                  std::max(std::round(720.0f * frame_scale.y / ratio), 9.0f) / 720.0f};
  } else {
    const float even = std::max(std::round(full / ratio / 16.0f), 1.0f) * 16.0f / float(kMainViewPitch);
    view_scale = {even, even};
  }
  const float each = full / (view_scale.x * float(kMainViewPitch));
  jitter_count = std::max(uint32_t(std::lround(8.0f * each * each)), 8u);
  const gpu::Extent2D size = ScaledBy(gpu::Extent2D{kMainViewPitch, 720}, view_scale);
  ITC_LOG_INFO("native renderer: --upscaler={} ({}): the 3D view drawn at {}x{}, {} shifts", kind,
               quality, size.width, size.height, jitter_count);
}

// At a frame's start: no target is bound, begun or the front.
void Passes::State::FollowUpscalerSettings() {
  if (ITC_FLAG(upscaler_test)) [[unlikely]] {
    static constexpr const char* kSteps[][2] = {
        {"off", "quality"},     {"fsr", "quality"},           {"fsr", "native"}, {"fsr", "balanced"},
        {"fsr", "performance"}, {"fsr", "ultra_performance"}, {"off", "quality"}};
    static const Clock::time_point start = Clock::now();
    const auto& step = kSteps[std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - start)
                                  .count() / 3 % int64_t(std::size(kSteps))];
    ITC_FLAG(upscaler) = step[0];
    ITC_FLAG(upscaler_quality) = step[1];
  }
  if (upscaler_kind == ITC_FLAG(upscaler) && upscaler_quality == ITC_FLAG(upscaler_quality)) {
    return;
  }
  const Scale before = view_scale;
  SetUpUpscaler();
  MainView* rays = scene->main_view();
  if (view_scale == before || !rays) {
    return;
  }
  if (view_scale.x <= 0.0f) {
    ITC_LOG_INFO("native renderer: the upscaler is off: the 3D view drawn at the frame's size");
    rays->StopUpscaling();
  }
  upscaler_reset = true;
  // (Their images are destroyed once no frame in flight uses them, as
  // FreeIdleTargets' are.)
  for (auto it = targets.begin(); it != targets.end();) {
    if (!(it->first[6] & 6) && !rays->IsMainView(it->second.object)) {
      ++it;
      continue;
    }
    textures.RetirePassImage(it->second.image);
    it = targets.erase(it);
  }
  recent_targets.fill({});
  recent_target_next = 0;
}

void Passes::State::NextJitter() {
  MainView* rays = scene->main_view();
  if (view_scale.x <= 0.0f || !rays) {
    return;
  }
  jitter_index = jitter_index % jitter_count + 1;
  // Halton's sequence, from the pixel's middle.
  auto halton = [](uint32_t index, uint32_t base) {
    float result = 0.0f, part = 1.0f;
    for (; index; index /= base) {
      part /= float(base);
      result += part * float(index % base);
    }
    return result;
  };
  jitter[0] = halton(jitter_index, 2) - 0.5f;
  jitter[1] = halton(jitter_index, 3) - 0.5f;
  rays->Jitter(jitter[0], jitter[1]);
}

void Passes::State::MakeShadingRates(gpu::Image* color, gpu::Extent2D size, float exposure,
                                     gpu::Image* motion, bool reset, Target& dest) {
  if (!ITC_FLAG(rt_vrs) || !scene->rt_scene()) {
    return;
  }
  gpu::Backend::RatesRun run;
  run.color = color;
  run.motion = motion;
  run.size = size;
  run.scale = exposure;
  // (100%: AMD's sample's numbers, the backend's defaults.)
  const float strength = float(std::clamp(ITC_FLAG(rt_vrs_strength), 50, 1000)) / 100.0f;
  run.cutoff *= strength;
  run.motion_factor *= strength;
  run.reset = reset;
  run.show = ITC_FLAG(rt_vrs_debug);
  gpu::Extent2D tiles;
  gpu::Image* shown = backend->MakeShadingRates(run, &tiles);
  if (!shown) {
    return;
  }
  backend->Use(shown, gpu::Usage::kCopySource);
  backend->Use(dest.image, gpu::Usage::kCopyDest);
  backend->BlitImage(shown, {0, 0, tiles.width, tiles.height}, dest.image,
                     {0, 0, dest.extent.width / 2, dest.extent.height / 2}, gpu::Filter::kNearest);
}

// The 3D view into the frame, upscaled; stretched where it can't be (no race, or a failure).
bool Passes::State::UpscaleInto(Target& source, Target& dest, uint32_t width, uint32_t height,
                                float exposure) {
  const MainView* rays = scene->main_view();
  const uint32_t depth_object = render::BoundTargets().depth;
  Target* depth = depth_object ? GetTarget(depth_object, true) : nullptr;
  gpu::Image* picture = nullptr;
  const bool debug = ITC_FLAG(upscaler_debug);
  bool cut = false;
  if (rays && rays->Upscaling() && depth && depth->view) {
    const Clock::time_point now = Clock::now();
    gpu::Backend::UpscaleRun run;
    run.color = source.image;
    run.depth = depth->image;
    run.color_size = source.extent;
    run.output = {width, height};
    run.frame_ms =
        std::clamp(std::chrono::duration<float, std::milli>(now - last_upscale).count(), 1.0f, 200.0f);
    run.show_motion = debug;
    run.sharpness = float(std::clamp(ITC_FLAG(upscaler_sharpness), 0, 100)) / 100.0f;
    last_upscale = now;
    rays->DescribeCamera(run);
    run.reset |= std::exchange(upscaler_reset, false);
    cut = run.reset;
    picture = backend->Upscale(run);
  }
  if (picture && !debug) {
    backend->Use(dest.image, gpu::Usage::kColorTarget);
    gpu::ResolveDraw draw;
    draw.source = picture;
    draw.dest = dest.image;
    draw.area = {0, 0, width, height};
    draw.scale = exposure;
    const bool drawn = backend->DrawResolve(draw);
    MakeShadingRates(source.image, source.extent, exposure, backend->UpscaleMotion(), cut, dest);
    return drawn;
  }
  gpu::Image* from = picture ? picture : source.image;
  backend->Use(from, gpu::Usage::kCopySource);
  backend->Use(dest.image, gpu::Usage::kCopyDest);
  backend->BlitImage(from, {0, 0, source.extent.width, source.extent.height}, dest.image,
                     {0, 0, width, height}, gpu::Filter::kLinear);
  return true;
}
#endif

void Passes::State::ReleaseMovieResources() {
  for (MovieUpload& upload : movie_uploads) {
    for (gpu::Image*& plane : upload.planes) {
      textures.RetirePassImage(plane);
      plane = nullptr;
    }
    if (upload.staging) {
      retired_buffers.push_back(
          {frame_number, upload.staging, backend->MemorySize(upload.staging)});
      upload.staging = nullptr;
      upload.mapped = nullptr;
    }
  }
  movie_uploads.clear();
  movie_extent = {};
}

void Passes::State::DestroyRetiredBuffers() {
  auto due = std::partition_point(
      retired_buffers.begin(), retired_buffers.end(),
      [&](const RetiredBuffer& r) { return frame_number >= r.frame_number + frames_in_flight; });
  for (const RetiredBuffer& r : std::span(retired_buffers.begin(), due)) {
    backend->DestroyBuffer(r.buffer);
    gpu_memory::Freed(gpu_memory::Kind::kOther, r.memory_size);
  }
  retired_buffers.erase(retired_buffers.begin(), due);
}

void Passes::State::FreeIdleTargets(Clock::time_point now) {
  if (!tiled_targets || tiling || now - last_tiling < kTiledTargetsIdle) {
    return;
  }
  // Their images retired through the texture cache, which destroys them
  // (with any views it kept for one handed over and given back) once no
  // frame in flight uses them. A target's handed image is the destination's.
  uint32_t freed = 0;
  uint64_t bytes = 0;
  for (auto it = targets.begin(); it != targets.end();) {
    if (it->first[6] == 0) {
      ++it;
      continue;
    }
    if (gpu::Image* image = it->second.image) {
      bytes += backend->MemorySize(image);
      textures.RetirePassImage(image);
    }
    it = targets.erase(it);
    freed++;
  }
  // (Called at a frame's start: no target is bound, begun or the front.)
  recent_targets.fill({});
  recent_target_next = 0;
  tiled_targets = 0;
  ITC_LOG_INFO("native renderer: {} tiled targets unused for {} s freed ({:.1f} MiB)", freed,
               std::chrono::duration_cast<std::chrono::seconds>(kTiledTargetsIdle).count(),
               double(bytes) / (1024.0 * 1024.0));
}

bool Passes::State::CreateMovieResources(gpu::Extent2D extent) {
  // Another size than the last movie's (none in the game: all are
  // 1280x720): the old planes are retired first.
  ReleaseMovieResources();
  movie_uploads.assign(frames_in_flight, {});
  movie_extent = extent;
  const gpu::Extent2D sizes[3] = {extent,
                               {extent.width / 2, extent.height / 2},
                               {extent.width / 2, extent.height / 2}};
  const uint64_t staging_size = uint64_t(extent.width) * extent.height * 3 / 2;
  for (MovieUpload& upload : movie_uploads) {
    for (uint32_t i = 0; i < 3; i++) {
      gpu::ImageDesc desc;
      desc.format = gpu::Format::kR8Unorm;
      desc.width = sizes[i].width;
      desc.height = sizes[i].height;
      desc.usage = gpu::kImageSampled | gpu::kImageCopyDest;
      upload.planes[i] = NewImage(desc);
      if (!upload.planes[i]) {
        return false;
      }
    }
    upload.staging = backend->CreateBuffer({staging_size, gpu::kBufferCopySource, true});
    if (!upload.staging) {
      return false;
    }
    upload.mapped = backend->Mapped(upload.staging);
    gpu_memory::Allocated(gpu_memory::Kind::kOther, backend->MemorySize(upload.staging));
  }
  return true;
}

void Passes::DrawMovie(const MoviePlanes& planes) {
  State& s = *state_;
  if (s.movie_failed || !planes.width || !planes.height) {
    return;
  }
  s.last_movie = Clock::now();
  if (planes.width != s.movie_extent.width || planes.height != s.movie_extent.height) {
    if (!s.CreateMovieResources({planes.width, planes.height})) {
      ITC_LOG_ERROR("native renderer: couldn't make the movies' resources; movies aren't drawn");
      s.movie_failed = true;
      return;
    }
    ITC_LOG_INFO("native renderer: movies drawn from {}x{} planes", planes.width, planes.height);
  }
  uint32_t object = render::BoundTargets().color[0];
  Target* target = object ? s.GetTarget(object, false) : nullptr;
  if (!target) {
    return;
  }
  State::MovieUpload& upload = s.movie_uploads[s.frame];
  // The planes into this frame's buffer, then into its images.
  const gpu::Extent2D sizes[3] = {{planes.width, planes.height},
                               {planes.width / 2, planes.height / 2},
                               {planes.width / 2, planes.height / 2}};
  const uint8_t* sources[3] = {planes.y, planes.u, planes.v};
  uint64_t offsets[3];
  uint64_t offset = 0;
  for (uint32_t i = 0; i < 3; i++) {
    offsets[i] = offset;
    uint64_t bytes = uint64_t(sizes[i].width) * sizes[i].height;
    std::memcpy(upload.mapped + offset, sources[i], bytes);
    offset += bytes;
  }
  s.EndRendering();
  for (uint32_t i = 0; i < 3; i++) {
    s.backend->Use(upload.planes[i], gpu::Usage::kCopyDest);
    gpu::ImageUpload copy;
    copy.offset = offsets[i];
    copy.width = sizes[i].width;
    copy.height = sizes[i].height;
    s.backend->CopyBufferToImage(upload.staging, upload.planes[i], &copy, 1);
    s.backend->Use(upload.planes[i], gpu::Usage::kSampled);
  }
  // The library's rectangle: the target's top-left 1280x720 guest pixels.
  // (In the middle of a frame of another shape, black around it.)
  const float even = target->scale.Even();
  int32_t width = std::min(State::ScaledBy(1280, even), int32_t(target->extent.width));
  int32_t height = std::min(State::ScaledBy(720, even), int32_t(target->extent.height));
  const bool filled = target->scale.x != target->scale.y;
  const int32_t left = filled ? (int32_t(target->extent.width) - width) / 2 : 0;
  const int32_t top = filled ? (int32_t(target->extent.height) - height) / 2 : 0;
  if (width <= 0 || height <= 0) {
    return;
  }
  s.RestoreContents(*target);
  if (filled) {
    s.ClearTarget(*target, ClearValue{});
  }
  s.backend->Use(target->image, gpu::Usage::kColorTarget);
  if (!s.backend->DrawMovie(upload.planes, target->image,
                           {left, top, uint32_t(width), uint32_t(height)})) {
    return;
  }
  s.stats.movie_draws++;
}

Passes::Passes() : state_(std::make_unique<State>()) {}
Passes::~Passes() = default;

bool Passes::Init(gpu::Backend& backend, uint32_t frames_in_flight, Scale resolution_scale) {
  State& s = *state_;
  s.backend = &backend;
  s.scene = std::make_unique<SceneDraws>(backend);
  s.frame_scale = resolution_scale.Even() > 0.0f ? resolution_scale : Scale{};
  s.scale = s.frame_scale.Even();
  s.shown_extent = s.Scaled(gpu::Extent2D{kShownWidth, kShownHeight});
  ITC_LOG_INFO("native renderer: resolution scale {}: frame and 3D view {}x{}", s.frame_scale.Text(),
               s.shown_extent.width, s.shown_extent.height);
  s.max_image_size = backend.MaxImageSize();
#if defined(ITC_ENHANCED_RENDERING)
  s.SetUpUpscaler();
#endif
  s.shadow_scale = TargetScaleFlag("shadow_resolution", ITC_FLAG(shadow_resolution));
  if (EightShadowTaps()) {
    s.shadow_scale = 1.0f;
    ITC_LOG_INFO("native renderer: shadow_resolution 0.75x with Direct3D 9: 1x, with 8 taps "
                 "rather than 16");
  }
  s.reflection_scale = TargetScaleFlag("reflection_resolution", ITC_FLAG(reflection_resolution));
  auto describe = [&](float scale) {
    return scale > 0.0f ? std::format("{}", scale) : std::format("default ({})", s.scale);
  };
  ITC_LOG_INFO("native renderer: shadow targets at scale {}, reflection targets at {}",
               describe(s.shadow_scale), describe(s.reflection_scale));
  s.frames_in_flight = frames_in_flight;
  const std::string& gamma = ITC_FLAG(xbox_gamma);
  if (gamma == "hdtv") {
    s.gamma_values = kXboxGammaHdtv;
  } else if (gamma == "power") {
    s.gamma_values = kXboxGammaPower;
  } else if (gamma != "off") {
    ITC_LOG_WARN("native renderer: --xbox_gamma={}: not off, hdtv or power; off", gamma);
  }
  if (s.gamma_values) {
    ITC_LOG_INFO("native renderer: --xbox_gamma={}: the Xbox 360's gamma table for that display "
                 "is applied to the frame",
                 gamma);
  }
  // (The shown image is made at its first use: EnsureShownImage.)
  if (!s.CreateDummyTextures() ||
      !s.textures.Init(backend, frames_in_flight)) {
    ITC_LOG_ERROR("native renderer: couldn't create the passes' resources");
    return false;
  }
  s.layer_arrays.Init(&backend, &s.textures);
  s.scene->SetTextureSources(&s.textures, &s.layer_arrays, [&s] { s.EndRendering(); },
                             s.dummy_views, s.zero_views);
  s.depth_filterable = backend.CanFilter(kDepthFormat);
  ITC_LOG_INFO("native renderer: depth targets {} handed to their resolves' textures (linear "
               "filtering of the depth format {})",
               s.depth_filterable ? "can be" : "can't be",
               s.depth_filterable ? "supported" : "not supported");
  backend.OpenDiskCache(DiskCacheDirectory());
  return true;
}

void Passes::BeginFrame(uint32_t frame_index) {
  State& s = *state_;
  s.layer_arrays.BeginFrame();
  s.frame = frame_index;
  s.rendering = false;
  s.bound_color = s.bound_depth = nullptr;
  s.front = nullptr;
  s.frame_resolves.clear();
  Buffers_KeepSegments(false);
  ModelPages_BeginFrame();
  if (Buffers_LogPhysicalWrites()) {
    Buffers_OnFrameStart([&s](uint32_t start, uint32_t end) { return s.textures.Holds(start, end); });
  }
  s.textures.BeginFrame(frame_index);
  // Render targets and movie resources nothing has used for a while (after
  // the texture cache's frame start, so what's retired here counts this
  // frame as its last possible use).
  s.frame_number++;
#if defined(ITC_ENHANCED_RENDERING)
  s.FollowUpscalerSettings();
  s.FollowSharpReflections();
  s.NextJitter();
#endif
  s.DestroyRetiredBuffers();
  const Clock::time_point now = Clock::now();
  s.FreeIdleTargets(now);
  if (!s.movie_uploads.empty() && now - s.last_movie >= kMovieIdle) {
    s.ReleaseMovieResources();
    ITC_LOG_INFO("native renderer: no movie for {} s: its planes freed",
                 std::chrono::duration_cast<std::chrono::seconds>(kMovieIdle).count());
  }
}

void Passes::Clear(uint32_t flags, uint32_t color, float z,
                   uint32_t stencil, bool rects) {
  debug::phases::Scope phase(debug::phases::kRenderClearsResolves);
  State& s = *state_;
  // Flags: bits 0-3 render targets 0-3, 0x10 Z, 0x20 stencil; color a
  // D3DCOLOR. Rects aren't kept: the whole target is cleared.
  s.stats.clears++;
  if (rects) {
    s.stats.clear_rects++;
  }
  if (flags & 0xF) {
    ClearValue value;
    value.color[0] = float((color >> 16) & 0xFF) / 255.0f;
    value.color[1] = float((color >> 8) & 0xFF) / 255.0f;
    value.color[2] = float(color & 0xFF) / 255.0f;
    value.color[3] = float(color >> 24) / 255.0f;
    if (flags & 0xE) {
      s.stats.extra_targets++;
    }
    if (uint32_t object = render::BoundTargets().color[0]; object && (flags & 1)) {
      if (Target* target = s.GetTarget(object, false)) {
        s.ClearTarget(*target, value);
      }
    }
  }
  if (flags & 0x30) {
    uint32_t object = render::BoundTargets().depth;
    Target* target = object ? s.GetTarget(object, true) : nullptr;
    if (target) {
      ClearValue value;
      value.depth = z;
      value.stencil = stencil & 0xFF;
      s.ClearTarget(*target, value,
                    ((flags & 0x10) ? kAspectDepth : 0) | ((flags & 0x20) ? kAspectStencil : 0));
    }
  }
}

void Passes::Resolve(uint32_t flags, const int32_t* rect,
                     uint32_t destination, const int32_t* point, bool level_or_slice,
                     const float* clear_color, float clear_z, uint32_t clear_stencil) {
  debug::phases::Scope phase(debug::phases::kRenderClearsResolves);
  State& s = *state_;
  s.Resolve(flags, rect, destination, point, level_or_slice, clear_color, clear_z,
            clear_stencil);
}

void Passes::State::Resolve(uint32_t flags, const int32_t* rect, uint32_t destination,
                            const int32_t* point, bool level_or_slice, const float* clear_color,
                            float clear_z, uint32_t clear_stencil) {
  // Flags as the XDK's D3DRESOLVE ones, likely: bits 0-1 render target, 0x4
  // depth instead, 0x100 then clear the render target, 0x200 clear depth
  // and stencil, bits 26-31 exponent bias.
  constexpr uint32_t kKnownFlags =
      0xFC000000u | 0x300 | 0x7 | kResolveDiscardSource | kResolveIntoFrame;
  if (flags & ~kKnownFlags) {
    stats.resolve_unknown_flags++;
    stats.resolve_flags_sample = flags;
  }
  bool from_depth = flags & 4;
  uint32_t color_object = render::BoundTargets().color[flags & 3];
  uint32_t depth_object = render::BoundTargets().depth;
  uint32_t source_object = from_depth ? depth_object : color_object;
  Target* source = source_object ? GetTarget(source_object, from_depth) : nullptr;
#if defined(ITC_ENHANCED_RENDERING)
  Target* upscaled = nullptr;
#endif
  if (flags & kResolveIntoFrame) {
    // Into the device's render target 0, the frame (ours, kResolveIntoFrame).
    const uint32_t dest_object = draws::DrawOrder::Get().DefaultTarget(0);
    Target* dest = dest_object && !from_depth ? GetTarget(dest_object, false) : nullptr;
    if (source && dest && ResolveIntoTarget(*source, *dest, flags)) {
      stats.resolves++;
      stats.resolves_into_target++;
    } else {
      stats.resolves_skipped++;
    }
#if defined(ITC_ENHANCED_RENDERING)
  } else if (source && source->view && scene->main_view() && scene->main_view()->ViewIsCopied() &&
             !from_depth && destination && !level_or_slice &&
             (upscaled = GetTarget(source_object, false, true))) {
    // A parking area's or the garage's 3D view, copied to a texture that's then drawn into the frame:
    // upscaled first. (A race's is at ResolveIntoTarget, once a frame: what it copies to
    // textures before that isn't upscaled.)
    EndRendering();
    RestoreContents(*source);
    upscaled->handed_image = nullptr;  // all drawn over: not the last frame's, handed over
    if (UpscaleInto(*source, *upscaled, upscaled->extent.width, upscaled->extent.height, 1.0f) &&
        ResolveInto(*upscaled, destination, rect, point, flags)) {
      stats.resolves++;
    } else {
      stats.resolves_skipped++;
    }
#endif
  } else if (source && destination && !level_or_slice &&
             ResolveInto(*source, destination, rect, point, flags)) {
    stats.resolves++;
  } else {
    stats.resolves_skipped++;
  }
  if ((flags & 0x100) && color_object) {
    if (Target* target = GetTarget(color_object, false)) {
      ClearValue value;
      for (uint32_t c = 0; clear_color && c < 4; c++) {
        value.color[c] = clear_color[c];
      }
      ClearTarget(*target, value);
    }
  }
  if ((flags & 0x200) && depth_object) {
    if (Target* target = GetTarget(depth_object, true)) {
      ClearValue value;
      value.depth = clear_z;
      value.stencil = clear_stencil & 0xFF;
      ClearTarget(*target, value);
    }
  }
}

void Passes::BeginTiling(uint32_t width, uint32_t height,
                         float clear) {
  debug::phases::Scope phase(debug::phases::kRenderClearsResolves);
  State& s = *state_;
  if (s.logged_tilings.insert(uint64_t(width) << 32 | height).second) {
    ITC_LOG_INFO("native renderer: begin tiling: {}x{}; clear color and Z {}", width, height,
                 clear);
  }
  s.EndRendering();
  s.tiling = true;
  s.last_tiling = Clock::now();
  s.tiling_extent = {std::min(width, 8192u), std::min(height, 8192u)};
  s.stats.tilings++;
  // Each tile starts cleared to these.
  if (uint32_t object = render::BoundTargets().color[0]) {
    if (Target* target = s.GetTarget(object, false)) {
      ClearValue value;
      std::fill(std::begin(value.color), std::end(value.color), clear);
      s.ClearTarget(*target, value);
    }
  }
  if (uint32_t object = render::BoundTargets().depth) {
    if (Target* target = s.GetTarget(object, true)) {
      ClearValue value;
      value.depth = clear;
      s.ClearTarget(*target, value);
    }
  }
}

void Passes::EndTiling(uint32_t flags, uint32_t destination,
                       float clear) {
  debug::phases::Scope phase(debug::phases::kRenderClearsResolves);
  State& s = *state_;
  // The tiled target drawn whole: one resolve of all of it (the library's
  // EndTiling resolves each tile to its place, the same rectangle in all),
  // then the clears its flags ask for (the library's last tile's: it
  // clears the target after each tile for the next).
  const int32_t rect[4] = {0, 0, int32_t(s.tiling_extent.width),
                           int32_t(s.tiling_extent.height)};
  const int32_t point[2] = {0, 0};
  const float color[4] = {clear, clear, clear, clear};
  if (s.logged_tiled_resolves.insert(uint64_t(destination) << 32 | flags).second) {
    ITC_LOG_INFO("native renderer: end tiling: flags {:08X}, {}x{} to {:08X}", flags,
                 rect[2], rect[3], destination);
  }
  s.Resolve(flags, rect, destination, point, false, color, clear, 0);
  s.stats.tiled_resolves++;
  s.tiling = false;
}

void Passes::FrontBufferResolve(uint32_t front_buffer) {
  debug::phases::Scope phase(debug::phases::kRenderClearsResolves);
  State& s = *state_;
  uint32_t object = render::BoundTargets().color[0];
  Target* target = object ? s.GetTarget(object, false) : nullptr;
  // The front buffer's size, from its fetch constant's word 2 (2D: width - 1
  // in bits 0-12, height - 1 in bits 13-25).
  uint32_t size = front_buffer ? guest::LoadU32(front_buffer + 28 + 8) : 0;
  s.front_extent = {(size & 0x1FFF) + 1, ((size >> 13) & 0x1FFF) + 1};
  s.front = target;
  if (!s.logged_front) {
    s.logged_front = true;
    Surface surface = object ? ReadSurface(object) : Surface{};
    uint32_t format = front_buffer ? guest::LoadU32(front_buffer + 28 + 4) & 0x3F : 0;
    ITC_LOG_INFO("native renderer: front buffer resolve: render target 0 {:08X} (pitch {}, "
                 "MSAA {}, format {}, EDRAM base {}), into {:08X}: {}x{} format {}",
                 object, surface.pitch, surface.msaa, surface.format, surface.edram_base,
                 front_buffer, s.front_extent.width, s.front_extent.height, format);
  }
}

void Passes::set_verify_textures(bool every_frame) {
  state_->textures.set_verify_every_frame(every_frame);
}

void Passes::set_base_level_only(bool base_only) {
  state_->textures.set_base_level_only(base_only);
}

void Passes::set_hand_over_resolves(bool hand_over) {
  state_->hand_over_resolves = hand_over;
}

void Passes::set_debug_hide(TextureCache::Hide hide, uint32_t value) {
  state_->textures.set_debug_hide(hide, value);
}

gpu::Extent2D Passes::EndFrame(int32_t show_resolve, bool dump,
                            const std::string& dump_prefix, bool dump_resolves) {
  State& s = *state_;
  s.EndRendering();
  if (Buffers_LogPhysicalWrites()) {
    Buffers_OnFrameEnd();
  }
  s.last_frame_resolves = s.frame_resolves.size();
  // The frame's resolves, now and then, to pick one to show.
  if (s.frames++ % 1200 == 600 && !s.frame_resolves.empty()) {
    std::string list;
    for (size_t i = 0; i < s.frame_resolves.size(); i++) {
      const State::Resolved& r = s.frame_resolves[i];
      list += std::format("{}{}: {:08X} format {} {}x{} flags {:X}", i ? "; " : "", i, r.address,
                          r.format, r.extent.width, r.extent.height, r.flags);
    }
    ITC_LOG_INFO("native renderer: this frame's resolves: {}", list);
  }
  gpu::Extent2D extent = s.shown_extent;
  const bool show_resolved = show_resolve >= 0 && size_t(show_resolve) < s.frame_resolves.size() &&
                             s.Held(s.frame_resolves[show_resolve]) &&
                             !s.frame_resolves[show_resolve].depth;
  Target* const front = s.front;
#if defined(ITC_ENHANCED_RENDERING)
  if (RtScene* rays = s.scene->rt_scene(); rays && rays->DebugWanted() && front) [[unlikely]] {
    s.RestoreContents(*front);
    const gpu::Extent2D size = s.Scaled(s.front_extent);
    rays->DrawDebug(front->image, {0, 0, std::min(size.width, front->extent.width),
                                   std::min(size.height, front->extent.height)});
  }
#endif
  // The mods' options go over a copy of the frame: the game may read its own again.
#if defined(ITC_MODDING_ENABLED)
  std::shared_ptr<const mods::overlay::Picture> options = mods::overlay::Shown();
#if defined(ITC_ENHANCED_RENDERING)
  if (s.in_vr) {
    options = nullptr;  // (the frame is both eyes' pictures)
  }
#endif
#else
  constexpr bool options = false;
#endif
  if (!show_resolved && front && front->samples == 1 && !s.gamma_values && !dump && !options) {
    // The frame's target shown as it is (the backend fits it into the
    // window): nothing needs a copy of it.
    s.RestoreContents(*front);
    gpu::Extent2D front_extent = s.Scaled(s.front_extent);
    extent = {std::min({front_extent.width, front->extent.width, s.shown_extent.width}),
              std::min({front_extent.height, front->extent.height, s.shown_extent.height})};
    s.backend->Use(front->image, gpu::Usage::kCopySource);
    s.presented = front->image;
    s.stats.frames_shown_direct++;
    // A shown image unused for a while (made for the frames before the
    // first front buffer resolve, a dump, ...) freed, made again if needed.
    if (s.shown && Clock::now() - s.last_shown_use >= kShownIdle) {
      s.textures.RetirePassImage(s.shown);
      s.shown = nullptr;
      ITC_LOG_INFO("native renderer: the shown image unused for {} s: freed",
                   std::chrono::duration_cast<std::chrono::seconds>(kShownIdle).count());
    }
    if (s.logged_presented != 1 && s.presented_switches < 10) {
      s.logged_presented = 1;
      s.presented_switches++;
      ITC_LOG_INFO("native renderer: the frame is shown straight from its target ({}x{}, "
                   "format {})",
                   extent.width, extent.height, int(front->format));
    }
    return extent;
  }
  if (!s.EnsureShownImage()) {
    s.presented = nullptr;
    return {};
  }
  if (s.logged_presented != 0 && s.presented_switches < 10) {
    s.logged_presented = 0;
    s.presented_switches++;
    std::string why;
    auto add = [&why](const char* reason) { why += why.empty() ? reason : std::string(", ") + reason; };
    if (show_resolved) add("show_resolve");
    if (!front) add("no front buffer resolve");
    if (front && front->samples != 1) add("a multisampled frame");
    if (s.gamma_values) add("--xbox_gamma");
    if (dump) add("a dump");
    if (options) add("the mods' options");
    ITC_LOG_INFO("native renderer: the frame is shown through the shown image ({})", why);
  }
  s.stats.frames_shown_copied++;
  s.presented = s.shown;
  s.last_shown_use = Clock::now();
  s.backend->Use(s.shown, gpu::Usage::kCopyDest);
  if (show_resolved) {
    // A resolve destination, as is.
    const State::Resolved& resolved = s.frame_resolves[show_resolve];
    extent = {std::min(resolved.extent.width, s.shown_extent.width),
              std::min(resolved.extent.height, s.shown_extent.height)};
    // (Its texture's: sampled again after.)
    s.backend->Use(resolved.object, gpu::Usage::kCopySource);
    const gpu::Rect all{0, 0, extent.width, extent.height};
    s.backend->BlitImage(resolved.object, all, s.shown, all, gpu::Filter::kNearest);
    s.backend->Use(resolved.object, gpu::Usage::kSampled);
  } else if (front) {
    // The frame as the game resolves it to the front buffer.
    s.RestoreContents(*front);
    s.backend->Use(front->image, gpu::Usage::kCopySource);
    gpu::Extent2D front_extent = s.Scaled(s.front_extent);
    extent = {std::min({front_extent.width, front->extent.width, s.shown_extent.width}),
              std::min({front_extent.height, front->extent.height, s.shown_extent.height})};
    if (front->samples == 1) {
      const gpu::Rect all{0, 0, extent.width, extent.height};
      s.backend->BlitImage(front->image, all, s.shown, all, gpu::Filter::kNearest);
    } else if (front->format == kShownFormat) {  // a resolve doesn't convert
      s.backend->ResolveImage(front->image, s.shown, extent.width, extent.height);
    }
  } else {
    // No front buffer resolve this frame: dark blue.
    const float color[4] = {0.0f, 0.05f, 0.15f, 1.0f};
    uint32_t bits[4];
    std::memcpy(bits, color, sizeof(bits));
    s.backend->ClearColor(s.shown, bits);
  }
  if (s.gamma_values) {
    s.backend->Use(s.shown, gpu::Usage::kStorage);
    if (!s.backend->ApplyGamma(s.shown, {s.shown_extent.width, s.shown_extent.height},
                               s.gamma_values) &&
        !s.logged_gamma_failure) {
      s.logged_gamma_failure = true;
      ITC_LOG_ERROR("native renderer: --xbox_gamma: couldn't make the gamma pass");
    }
  }
#if defined(ITC_MODDING_ENABLED)
  if (options) {
    s.options.Draw(*s.backend, s.shown, kShownFormat, extent, s.frame, s.frames_in_flight, *options);
  }
#endif
  s.backend->Use(s.shown, gpu::Usage::kCopySource);
  if (dump) {
    s.RecordDump(extent, dump_prefix, dump_resolves);
  }
  return extent;
}

size_t Passes::frame_resolve_count() const {
  return state_->last_frame_resolves;
}

namespace {

uint32_t BytesPerPixel(gpu::Format format) {
  switch (format) {
    case gpu::Format::kR16G16B16A16Unorm:
    case gpu::Format::kR16G16B16A16Float:
    case gpu::Format::kR32G32Float:
      return 8;
    case gpu::Format::kR32G32B32A32Float:
      return 16;
    case gpu::Format::kR8Unorm:
      return 1;
    case gpu::Format::kR8G8Unorm:
    case gpu::Format::kR16Unorm:
    case gpu::Format::kR16Float:
      return 2;
    default:
      return 4;
  }
}

float HalfToFloat(uint16_t h) {
  uint32_t sign = uint32_t(h >> 15) << 31, exponent = (h >> 10) & 0x1F, mantissa = h & 0x3FF;
  float value;
  if (exponent == 0) {
    value = std::ldexp(float(mantissa), -24);
  } else if (exponent == 31) {
    value = mantissa ? NAN : INFINITY;
  } else {
    value = std::ldexp(float(mantissa | 0x400), int(exponent) - 25);
  }
  return sign ? -value : value;
}

// A pixel as RGB floats (missing components 0).
void ToRgb(gpu::Format format, const uint8_t* p, float out[3]) {
  out[0] = out[1] = out[2] = 0.0f;
  uint16_t h[4];
  uint32_t w;
  float f;
  switch (format) {
    case gpu::Format::kR8G8B8A8Unorm:
      for (int c = 0; c < 3; c++) out[c] = p[c] / 255.0f;
      break;
    case gpu::Format::kA2B10G10R10Unorm:
      std::memcpy(&w, p, 4);
      for (int c = 0; c < 3; c++) out[c] = float((w >> (10 * c)) & 0x3FF) / 1023.0f;
      break;
    case gpu::Format::kR16G16B16A16Unorm:
      std::memcpy(h, p, 8);
      for (int c = 0; c < 3; c++) out[c] = h[c] / 65535.0f;
      break;
    case gpu::Format::kR16G16Unorm:
      std::memcpy(h, p, 4);
      for (int c = 0; c < 2; c++) out[c] = h[c] / 65535.0f;
      break;
    case gpu::Format::kR16G16B16A16Float:
      std::memcpy(h, p, 8);
      for (int c = 0; c < 3; c++) out[c] = HalfToFloat(h[c]);
      break;
    case gpu::Format::kR16G16Float:
      std::memcpy(h, p, 4);
      for (int c = 0; c < 2; c++) out[c] = HalfToFloat(h[c]);
      break;
    case gpu::Format::kR32Uint:
      std::memcpy(&w, p, 4);
      out[0] = out[1] = out[2] = w == UINT32_MAX ? -1.0f : float(w);
      break;
    case gpu::Format::kR32Float:
      std::memcpy(&f, p, 4);
      out[0] = out[1] = out[2] = f;
      break;
    default:
      break;
  }
}

}  // namespace

void Passes::State::RecordDump(gpu::Extent2D shown_extent,
                               const std::string& prefix, bool with_resolves) {
  dumped.clear();
  uint64_t size = 0;
  auto add = [&](std::string name, gpu::Format format, gpu::Extent2D extent) {
    dumped.push_back({std::move(name), format, extent, size});
    size += (uint64_t(extent.width) * extent.height * BytesPerPixel(format) + 15) & ~15ull;
  };
  add(prefix, kShownFormat, shown_extent);
  std::vector<gpu::Image*> images = {shown};
  for (size_t i = 0; with_resolves && i < frame_resolves.size(); i++) {
    const Resolved& r = frame_resolves[i];
    if (!Held(r)) {
      continue;  // a handed image back with its target since
    }
    add(std::format("resolve_{:02}_{:08X}_format{}", i, r.address, r.format), r.host_format,
        r.extent);
    images.push_back(r.object);
  }
  size_t resolve_end = images.size();
  dump_object = backend->CreateBuffer({size, gpu::kBufferCopyDest, true});
  if (!dump_object) {
    dumped.clear();
    return;
  }
  for (size_t i = 0; i < dumped.size(); i++) {
    // The resolves' images are their textures' (sampled again after); the
    // shown image is a copy source already.
    const bool resolve = i && i < resolve_end;
    if (resolve) {
      backend->Use(images[i], gpu::Usage::kCopySource);
    }
    backend->CopyImageToBuffer(images[i], dump_object, dumped[i].offset, dumped[i].extent.width,
                               dumped[i].extent.height);
    if (resolve) {
      backend->Use(images[i], gpu::Usage::kSampled);
    }
  }
}

void Passes::WriteDump(const std::string& directory) {
  State& s = *state_;
  if (s.dumped.empty()) {
    return;
  }
  uint8_t* data = s.backend->Mapped(s.dump_object);
  for (const State::Dumped& d : s.dumped) {
    std::string path = directory + "/" + d.name + ".pfm";
    FILE* file = std::fopen(path.c_str(), "wb");
    if (!file) {
      ITC_LOG_ERROR("native renderer: couldn't write {}", path);
      continue;
    }
    // PFM: rows bottom to top, little-endian floats.
    std::fprintf(file, "PF\n%u %u\n-1.0\n", d.extent.width, d.extent.height);
    uint32_t bpp = BytesPerPixel(d.format);
    std::vector<float> row(size_t(d.extent.width) * 3);
    const uint8_t* source = data + d.offset;
    for (uint32_t y = d.extent.height; y-- > 0;) {
      for (uint32_t x = 0; x < d.extent.width; x++) {
        ToRgb(d.format, source + (size_t(y) * d.extent.width + x) * bpp, &row[3 * x]);
      }
      std::fwrite(row.data(), sizeof(float), row.size(), file);
    }
    std::fclose(file);
  }
  ITC_LOG_INFO("native renderer: dumped {} images into {}", s.dumped.size(), directory);
  s.backend->DestroyBuffer(s.dump_object);
  s.dump_object = nullptr;
  s.dumped.clear();
}

gpu::Image* Passes::shown() const {
  return state_->presented;
}

bool Passes::State::EnsureShownImage() {
  if (shown) {
    return true;
  }
  if (shown_failed) {
    return false;
  }
  EndRendering();
  gpu::ImageDesc desc;
  desc.format = kShownFormat;
  desc.width = shown_extent.width;
  desc.height = shown_extent.height;
  desc.usage = gpu::kImageCopySource | gpu::kImageCopyDest | (gamma_values ? gpu::kImageStorage : 0);
#if defined(ITC_MODDING_ENABLED)
  desc.usage |= mods::overlay::Available() ? gpu::kImageColorTarget : 0;
#endif
  shown = NewImage(desc);
  if (!shown) {
    shown_failed = true;
    ITC_LOG_ERROR("native renderer: couldn't create the {}x{} shown image", desc.width,
                  desc.height);
    return false;
  }
  ITC_LOG_INFO("native renderer: the shown image made ({}x{}, RGBA16F)", desc.width, desc.height);
  return true;
}

void Passes::BeginScenePacket(const draws::Packet* packet) {
#if defined(ITC_ENHANCED_RENDERING)
  if (UpscaleScene* view = state_->scene->upscale_scene()) {
    view->WantCamera(ITC_FLAG(ao));
    view->WantBeams(ITC_FLAG(lamp_beams));
    view->WantLight(ITC_FLAG(lamp_light));
    view->WantShadows(ITC_FLAG(lamp_shadows));
    view->WantMirror(ITC_FLAG(car_screen_reflections));
    view->WantHeadlights(ITC_FLAG(headlights), ITC_FLAG(headlight_beams));
    const bool blur = ITC_FLAG(motion_blur) && ITC_FLAG(motion_blur_style) == "per_object" &&
                      !state_->blur_failed;
    draws::SetWantObjectBlur(blur);
    view->WantMotion(blur);
  }
  if (vr::Active()) {
    State& s = *state_;
    s.in_vr = packet && packet->vr.on;
    float flat[2][4];
    for (int eye = 0; eye < 2; eye++) {
      if (s.in_vr) {
        vr::EyeMatrix(packet->vr, eye, s.world_eyes[eye]);
        vr::PanelMatrix(packet->vr, eye, s.panel_eyes[eye]);
      }
      vr::FlatRect(eye, flat[eye]);
    }
    for (int face = 0; face < vr::kFaces && s.in_vr && packet->vr.around && !packet->vr.bare; face++) {
      vr::AroundMatrix(packet->vr, face, s.around[face]);
    }
    vr::Show(s.in_vr ? packet->vr : vr::View{});
    // (With a headset the window has the picture as it is.)
    s.backend->ShowFlat(s.in_vr || vr::Headset() ? nullptr : flat);
  }
#endif
  state_->scene->BeginPacket(packet);
}

// A list's marker: its draws in the pass of the bound targets, over the
// viewport the game set (its scissor too, when on), as the replay's draws.
void Passes::DrawSceneList(uint32_t list) {
  State& s = *state_;
  // A pass list (the frame's structure): its ops applied here, every time
  // (native/scene/frame.h).
  if (const std::span<const draws::PassOp> ops = s.scene->Ops(list); !ops.empty()) {
    scene_frame::Apply(ops);
    return;
  }
  const uint32_t color_object = render::BoundTargets().color[0];
  const uint32_t depth_object = render::BoundTargets().depth;
  Target* color = color_object ? s.GetTarget(color_object, false) : nullptr;
  Target* depth = depth_object ? s.GetTarget(depth_object, true) : nullptr;
  if ((!color && !depth) || (color && depth && color->samples != depth->samples)) {
    return;
  }
  SceneDraws::PassInfo pass;
  pass.color_format = color ? color->format : gpu::Format::kUndefined;
  pass.depth = depth != nullptr;
  pass.samples = color ? color->samples : depth->samples;
  // (Its color float, or 8-bit with --hdr=false.)
  pass.main_view = color && color->surface.pitch == kMainViewPitch && color->surface.msaa == 1;
#if defined(ITC_ENHANCED_RENDERING)
  const RtScene* rt_scene = s.scene->rt_scene();
  if (rt_scene) {
    pass.main_view = color && rt_scene->IsMainView(color->object);
  }
  // (The parking areas' and the garage's views too, whose targets aren't like the races'.)
  const UpscaleScene* upscale_scene = s.scene->upscale_scene();
  if (upscale_scene && color && upscale_scene->IsMainView(color->object)) {
    pass.main_view = true;
  }
#endif
#if defined(ITC_ENHANCED_RENDERING)
  if (s.scene->packet() && s.scene->packet()->object_blur) {
    const std::span<const draws::Draw> draws = s.scene->Draws(list);
    if (!draws.empty() && draws.front().program == draws::Program::kPost &&
        draws.front().variant == draws::post::kMotionBlur) {
      return;  // (ours is drawn as the view goes into the frame: DrawObjectBlur)
    }
  }
#endif
  if (!s.scene->Wants(list, pass)) {
    return;
  }
  gpu::Extent2D guest_extent = color ? color->guest_extent : depth->guest_extent;
  gpu::Extent2D extent = color ? color->extent : depth->extent;
  if (color && depth) {
    guest_extent = {std::min(color->guest_extent.width, depth->guest_extent.width),
                    std::min(color->guest_extent.height, depth->guest_extent.height)};
    extent = {std::min(color->extent.width, depth->extent.width),
              std::min(color->extent.height, depth->extent.height)};
  }
  // The viewport as the replay works it out (clamped to the target, the
  // ViewportEnable and HalfPixelOffset states). The replay's shaders add
  // ndc_offset * w to the (host, y down) clip position; ours don't, so the
  // viewport moves by the same amount (half the extent per unit of clip
  // space, in pixels, y down in both).
  render::Viewport v = render::BoundTargets().viewport;
  const uint64_t right = std::min<uint64_t>(uint64_t(v.x) + v.width, guest_extent.width);
  const uint64_t bottom = std::min<uint64_t>(uint64_t(v.y) + v.height, guest_extent.height);
  v.width = right > v.x ? uint32_t(right - v.x) : 0;
  v.height = bottom > v.y ? uint32_t(bottom - v.y) : 0;
  const render::RenderStates& states = render::States();
  const HostViewportInfo vi =
      HostViewport(v, states.viewport_enable, states.half_pixel_offset);
  if (!vi.extent[0] || !vi.extent[1]) {
    return;
  }
#if defined(ITC_ENHANCED_RENDERING)
  s.DrawBeforeSeeThrough(list, color, depth);
#endif
  // Its textures had and their sets made first, outside the pass (as the
  // replay's draws make theirs before BeginRendering).
  s.scene->PrepareList(list);
  s.BeginRendering(color, depth);
  const Scale scale = color ? color->scale : depth->scale;
  pass.width = extent.width;
  pass.height = extent.height;
  pass.scale = scale;
  // With the viewport transform on, the shift is the game's half pixel
  // (HalfPixelOffset off): left out, since Vulkan clips to the viewport and,
  // scaled above 1280x720, a shifted viewport's edge passes the target's
  // first column and row, which then nothing draws (black, and pulled
  // inward by the motion blur's clamped reads). The 3D views move by half a
  // game pixel; the UI's screen block leaves out its matching half pixel.
  const float half_pixel = states.viewport_enable && !states.half_pixel_offset ? 0.5f : 0.0f;
  const float shift_x = vi.ndc_offset[0] * 0.5f * float(vi.extent[0]) - half_pixel;
  const float shift_y = vi.ndc_offset[1] * 0.5f * float(vi.extent[1]) - half_pixel;
  float x = (float(vi.offset[0]) + shift_x) * scale.x;
  float y = (float(vi.offset[1]) + shift_y) * scale.y;
#if defined(ITC_ENHANCED_RENDERING)
  // The upscaler's shift of the 3D view, a part of a pixel.
  if (UpscaleScene* upscaled = s.scene->upscale_scene(); upscaled && color && upscaled->IsMainView(color->object)) {
    upscaled->ViewSize(extent.width, extent.height);
  }
  const MainView* view = s.scene->main_view();
  if (s.view_scale.x > 0.0f && pass.main_view && color->view && view && view->Upscaling()) {
    x += s.jitter[0];
    y += s.jitter[1];
  }
#endif
  const gpu::Viewport viewport{x, y, float(vi.extent[0]) * scale.x, float(vi.extent[1]) * scale.y,
                               vi.z_min, vi.z_max};
  s.backend->SetViewport(viewport);
  pass.whole = viewport;
  pass.filled = scale.x != scale.y && guest_extent.width == kShownWidth && guest_extent.height == kShownHeight;
#if defined(ITC_ENHANCED_RENDERING)
  // In VR the 3D view and the frame it goes into hold both eyes' pictures.
  if (s.in_vr && (pass.main_view || (color_object && color_object == draws::DrawOrder::Get().DefaultTarget(0)))) {
    pass.viewport = viewport;
    pass.world_eyes = pass.main_view ? s.world_eyes : nullptr;
    pass.panel_eyes = s.panel_eyes;
    pass.hud = vr::ShowHud();
  }
  // The cars' reflections from the cockpit: what's all around.
  if (vr::Active() && color && s.IsCarReflections(*color)) {
    s.around_kept = s.in_vr && vr::Shown().around && !vr::Shown().bare;
    if (s.around_kept) {
      pass.viewport = viewport;
      pass.around = s.around;
    }
  } else {
    pass.around_kept = s.around_kept || (s.in_vr && vr::Shown().bare);
  }
#endif
  s.backend->SetScissor({0, 0, extent.width, extent.height});
  // The depth bias as the replay's draw would set it from the game's
  // states at the marker (the course's decals, signs and panels lie on
  // other surfaces); dynamic state, so not setting it left the previous
  // draw's.
  {
    float slope = 0.0f, constant = 0.0f;
    if (depth) {
      if ((states.depth_bias_slope != 0.0f || states.depth_bias_constant != 0.0f) &&
          states.cull != gpu::CullMode::kFrontAndBack) {
        slope = states.depth_bias_slope;
        constant = states.depth_bias_constant;
      }
      constant *= depth->surface.format == 0 ? float((1u << 24) - 1) : float(1u << 24);
      slope *= xenos::kPolygonOffsetScaleSubpixelUnit * std::max(scale.Even(), 1.0f);
      // A draw's own bias (draws::Draw::depth_bias) by the same factors, its
      // slope a render state's (times 16, as render::SetRenderState takes it).
      pass.bias_constant_scale =
          depth->surface.format == 0 ? float((1u << 24) - 1) : float(1u << 24);
      pass.bias_slope_scale =
          16.0f * xenos::kPolygonOffsetScaleSubpixelUnit * std::max(scale.Even(), 1.0f);
    }
    s.backend->SetDepthBias(constant, slope);
    pass.bias_constant = constant;
    pass.bias_slope = slope;
  }
#if defined(ITC_ENHANCED_RENDERING)
  if (s.scene->WantsCourseDepth(list, pass)) {
    s.FindLaterLists();
    s.scene->DrawCourseDepth(s.later_lists, pass);
  }
#endif
  s.scene->DrawList(list, pass);
}

#if defined(ITC_ENHANCED_RENDERING)
// --rt_depth_first: the lists from the one being drawn on, until the targets change or the depth is
// cleared, each with the depth bias the pass lists before it set.
void Passes::State::FindLaterLists() {
  using K = draws::PassOpKind;
  constexpr uint32_t kCullMode = 56, kSlopeScaleDepthBias = 204, kDepthBias = 208, kClearsDepth = 0x10;
  later_lists.clear();
  const render::RenderStates& states = render::States();
  float constant = states.depth_bias_constant, slope = states.depth_bias_slope / 16.0f;
  bool none = states.cull == gpu::CullMode::kFrontAndBack;
  for (size_t n = queue_at; n < queue_lists.size(); n++) {
    const uint32_t list = queue_lists[n];
    for (const draws::PassOp& op : scene->Ops(list)) {
      if (op.kind == K::kRenderState) {
        if (op.a == kDepthBias) {
          constant = std::bit_cast<float>(op.b);
        } else if (op.a == kSlopeScaleDepthBias) {
          slope = std::bit_cast<float>(op.b);
        } else if (op.a == kCullMode) {
          none = (op.b & 3) == 3;
        }
      } else if (op.kind == K::kRenderTarget || op.kind == K::kDepthTarget ||
                 op.kind == K::kRestoreTargets || op.kind == K::kRestoreBound ||
                 op.kind == K::kViewport || (op.kind == K::kClear && (op.a & kClearsDepth))) {
        return;
      }
    }
    if (!scene->Draws(list).empty()) {
      later_lists.push_back({list, none ? 0.0f : constant, none ? 0.0f : slope});
    }
  }
}
#endif

void Passes::DrawQueue() {
  State& s = *state_;
  const draws::Packet* packet = s.scene->packet();
  if (!packet) {
    return;
  }
  std::vector<const draws::Place*>& order = s.queue_order;
  draws::DrawOrder::Sort(*packet, order);
  s.queue_lists.clear();
  for (const draws::Place* place : order) {
    const auto& chunk = packet->chunks[place->chunk - 1];
    s.queue_lists.insert(s.queue_lists.end(), chunk.begin(), chunk.end());
  }
  for (s.queue_at = 0; s.queue_at < s.queue_lists.size(); s.queue_at++) {
    DrawSceneList(s.queue_lists[s.queue_at]);
  }
  s.queue_lists.clear();
}

Passes::Stats Passes::TakeStats() {
  Stats stats = state_->stats;
  stats.textures = state_->textures.TakeStats();
  const uint32_t targets = state_->stats.targets;
  state_->stats = {};
  state_->stats.targets = targets;
  return stats;
}

}  // namespace native
