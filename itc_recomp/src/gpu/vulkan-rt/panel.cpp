// The ray tracing settings over the game (panel.h). The settings are the launcher's Ray tracing tab's
// own lists (launcher/settings.h); each is a flag the renderer reads again every frame.

#include "gpu/vulkan-rt/panel.h"

#include <cstring>
#include <algorithm>
#include <atomic>
#include <cfloat>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

#include <imgui.h>
#include <backends/imgui_impl_vulkan.h>

#include "base/flags.h"
#include "base/log.h"
#include "gpu/vulkan-rt/panel_draw.h"
#include "launcher/config_file.h"
#include "launcher/settings.h"

ITC_FLAG_BOOL(rt_panel, false, "ITC",
              "With --renderer=vulkan-rt or vulkan-enhanced: the settings panel open from the start (else "
              "hotkeys.rt_panel, F1, opens it)");

namespace gpu::vulkan_rt {
namespace {

using Clock = std::chrono::steady_clock;
using base::flags::Type;

PanelDevice g_device{};
std::atomic<bool> g_available{false}, g_open{false}, g_just_opened{false};
bool g_made = false, g_failed = false;
uint32_t g_compiling = 0;  // shaders left, as shown

// The mouse, from the thread SDL's events come on to the render thread.
std::mutex g_mutex;
std::vector<SDL_Event> g_events;
float g_density = 1.0f;  // the window's pixels to a unit of the mouse's

bool SDLCALL OnEvent(void*, SDL_Event* event) {
  if (!g_open) {
    return true;
  }
  switch (event->type) {
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_MOUSE_WHEEL:
    case SDL_EVENT_WINDOW_MOUSE_LEAVE: {
      const float density = SDL_GetWindowPixelDensity(g_device.window);
      std::lock_guard lock(g_mutex);
      g_density = density > 0.0f ? density : 1.0f;
      g_events.push_back(*event);
      break;
    }
    default:
      break;
  }
  return true;
}

void TakeEvents(ImGuiIO& io) {
  std::lock_guard lock(g_mutex);
  for (const SDL_Event& e : g_events) {
    switch (e.type) {
      case SDL_EVENT_MOUSE_MOTION:
        io.AddMousePosEvent(e.motion.x * g_density, e.motion.y * g_density);
        break;
      case SDL_EVENT_MOUSE_BUTTON_DOWN:
      case SDL_EVENT_MOUSE_BUTTON_UP:
        if (e.button.button == SDL_BUTTON_LEFT || e.button.button == SDL_BUTTON_RIGHT) {
          io.AddMousePosEvent(e.button.x * g_density, e.button.y * g_density);
          io.AddMouseButtonEvent(e.button.button == SDL_BUTTON_LEFT ? 0 : 1, e.button.down);
        }
        break;
      case SDL_EVENT_MOUSE_WHEEL:
        io.AddMouseWheelEvent(e.wheel.x, e.wheel.y);
        break;
      default:
        io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
        break;
    }
  }
  g_events.clear();
}

// The frames' numbers, as means of half a second.
struct Counts {
  Clock::time_point since = Clock::now();
  int frames = 0, gpu_frames = 0;
  double gpu_ms = 0.0;
  float shown_fps = 0.0f, shown_gpu_ms = 0.0f;
} g_counts;

int32_t* Int(const char* name) {
  return static_cast<int32_t*>(base::flags::Find(name, Type::kInt32));
}
bool* Bool(const char* name) { return static_cast<bool*>(base::flags::Find(name, Type::kBool)); }
std::string* Text(const char* name) {
  return static_cast<std::string*>(base::flags::Find(name, Type::kString));
}

// (Each control's ID is its setting's name too: ImGui takes two of the same label, a section's
// header among them, for one, and only the first gets the clicks.)
struct IdScope {
  explicit IdScope(const char* key) { ImGui::PushID(key); }
  ~IdScope() { ImGui::PopID(); }
};

void Slider(const launcher::SliderSpec& spec) {
  const IdScope id(spec.key);
  int32_t* value = Int(spec.key);
  if (!value) {
    return;
  }
  // In steps, as the launcher's: a value between them stays until the slider is moved.
  const bool all = spec.most_is_all && *value <= 0;
  int at = all ? spec.most / spec.step : *value / spec.step;
  std::string text = all ? "All" : std::to_string(*value) + spec.unit;
  if (text.ends_with('%')) {
    text += '%';  // (a printf format)
  }
  if (ImGui::SliderInt(spec.label, &at, spec.least / spec.step, spec.most / spec.step, text.c_str(),
                       ImGuiSliderFlags_NoInput | ImGuiSliderFlags_AlwaysClamp)) {
    *value = spec.most_is_all && at * spec.step >= spec.most ? 0 : at * spec.step;
  }
}

void Check(const char* key, const char* label) {
  const IdScope id(key);
  if (bool* value = Bool(key)) {
    ImGui::Checkbox(label, value);
  }
}

template <size_t N>
void Choice(const char* key, const char* label, const launcher::ChoiceSpec (&choices)[N]) {
  const IdScope id(key);
  std::string* value = Text(key);
  if (!value) {
    return;
  }
  const char* shown = value->c_str();
  for (const launcher::ChoiceSpec& choice : choices) {
    if (*value == choice.value) {
      shown = choice.label;
    }
  }
  if (ImGui::BeginCombo(label, shown)) {
    for (const launcher::ChoiceSpec& choice : choices) {
      if (ImGui::Selectable(choice.label, *value == choice.value)) {
        *value = choice.value;
      }
    }
    ImGui::EndCombo();
  }
}

// The VR backend turns this off at its start (native/renderer.cpp), so it's neither shown nor saved.
bool LightingShown(const launcher::CheckSpec& spec) {
  return !g_device.vr || std::strcmp(spec.key, "car_screen_reflections") != 0;
}

// What the launcher's tab has, each to `slider`, `check` or `choice`.
template <typename SliderF, typename CheckF, typename ChoiceF>
void EachSetting(SliderF slider, CheckF check, ChoiceF choice) {
  if (g_device.vr) {
    for (const auto& spec : launcher::kLightingChecks) {
      if (LightingShown(spec)) check(spec.key, false);
    }
    for (const auto& spec : launcher::kLightingSliders) slider(spec);
    return;
  }
  choice("upscaler", "off");
  choice("upscaler_quality", "quality");
  slider(launcher::kSharpnessSlider);
  if (!g_device.rays) {
    check("motion_blur", true);
    choice("motion_blur_style", "original");
    slider(launcher::kMotionBlurSlider);
    check("ao", false);
    for (const auto& spec : launcher::kOcclusionSliders) slider(spec);
    for (const auto& spec : launcher::kLightingChecks) check(spec.key, false);
    for (const auto& spec : launcher::kLightingSliders) slider(spec);
    return;
  }
  check("rt_denoise", true);
  choice("rt_car_reflections", "rt");
  choice("rt_wing_mirrors", "rt");
  for (const auto& spec : launcher::kRayCountSliders) slider(spec);
  for (const auto& spec : launcher::kRayCheapChecks) check(spec.key, false);
  for (const auto& spec : launcher::kRayLightSliders) slider(spec);
  for (const auto& spec : launcher::kRayLookChecks) check(spec.key, false);
}

void Reset() {
  EachSetting(
      [](const launcher::SliderSpec& spec) {
        if (int32_t* value = Int(spec.key)) *value = spec.fallback;
      },
      [](const char* key, bool fallback) {
        if (bool* value = Bool(key)) *value = fallback;
      },
      [](const char* key, const char* fallback) {
        if (std::string* value = Text(key)) *value = fallback;
      });
}

// Into itc.toml, as the launcher writes it; what went wrong, or empty.
std::string Save() {
  const char* base = SDL_GetBasePath();
  if (!base) {
    return SDL_GetError();
  }
  const std::filesystem::path path =
      std::filesystem::path(reinterpret_cast<const char8_t*>(base)) / "itc.toml";
  launcher::ConfigFile file;
  std::string error;
  if (!file.Load(path, &error)) {
    return error;
  }
  EachSetting(
      [&](const launcher::SliderSpec& spec) {
        if (const int32_t* value = Int(spec.key)) file.SetInt("", spec.key, *value);
      },
      [&](const char* key, bool) {
        if (const bool* value = Bool(key)) file.SetBool("", key, *value);
      },
      [&](const char* key, const char*) {
        if (const std::string* value = Text(key)) file.SetString("", key, *value);
      });
  if (!file.Save(path, &error)) {
    return error;
  }
  ITC_LOG_INFO("rt panel: the settings saved to itc.toml");
  return {};
}

void Window(float scale) {
  static std::string said;
  const ImVec2 screen = ImGui::GetIO().DisplaySize;
  ImGui::SetNextWindowPos({12.0f * scale, 12.0f * scale}, ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowSize({460.0f * scale, g_device.rays ? screen.y * 0.8f : 720.0f * scale},
                           ImGuiCond_FirstUseEver);
  if (ImGui::Begin(g_device.rays ? "Ray tracing" : "Enhancements", nullptr,
                   ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoNav)) {
    ImGui::Text("%.0f fps    GPU %.1f ms a frame", g_counts.shown_fps, g_counts.shown_gpu_ms);
    if (g_compiling) {
      ImGui::Text("Compiling shaders: %u left", g_compiling);
    }
    if (ImGui::Button("Save")) {
      const std::string error = Save();
      said = error.empty() ? "Saved to itc.toml." : "Not saved: " + error;
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset to defaults")) {
      Reset();
      said = "Reset, not saved.";
    }
    ImGui::SameLine();
    ImGui::TextUnformatted(said.c_str());
    ImGui::PushItemWidth(190.0f * scale);
    if (!g_device.vr && ImGui::CollapsingHeader("Upscaling", ImGuiTreeNodeFlags_DefaultOpen)) {
      Choice("upscaler", "Upscaler", launcher::kUpscalerChoices);
      Choice("upscaler_quality", "Quality", launcher::kUpscalerQualityChoices);
      Slider(launcher::kSharpnessSlider);
    }
    if (!g_device.rays && !g_device.vr &&
        ImGui::CollapsingHeader("Motion blur", ImGuiTreeNodeFlags_DefaultOpen)) {
      Check("motion_blur", "Motion blur");
      Choice("motion_blur_style", "Style", launcher::kMotionBlurChoices);
      Slider(launcher::kMotionBlurSlider);
    }
    if (!g_device.rays && !g_device.vr &&
        ImGui::CollapsingHeader("Ambient occlusion", ImGuiTreeNodeFlags_DefaultOpen)) {
      Check("ao", "Enabled");
      for (const auto& spec : launcher::kOcclusionSliders) Slider(spec);
    }
    if (!g_device.rays && ImGui::CollapsingHeader("Lighting", ImGuiTreeNodeFlags_DefaultOpen)) {
      for (const auto& spec : launcher::kLightingChecks) {
        if (LightingShown(spec)) Check(spec.key, spec.label);
      }
      for (const auto& spec : launcher::kLightingSliders) Slider(spec);
    }
    if (g_device.rays &&
        ImGui::CollapsingHeader("Rays (more: smoother, and slower)", ImGuiTreeNodeFlags_DefaultOpen)) {
      Check("rt_denoise", "Denoiser");
      Choice("rt_car_reflections", "Car reflections", launcher::kCarReflectionChoices);
      Choice("rt_wing_mirrors", "Wing mirrors", launcher::kCarReflectionChoices);
      for (const auto& spec : launcher::kRayCountSliders) Slider(spec);
      for (const auto& spec : launcher::kRayCheapChecks) Check(spec.key, spec.label);
    }
    if (g_device.rays && ImGui::CollapsingHeader("Light", ImGuiTreeNodeFlags_DefaultOpen)) {
      for (const auto& spec : launcher::kRayLightSliders) Slider(spec);
      for (const auto& spec : launcher::kRayLookChecks) Check(spec.key, spec.label);
    }
    // (Those the renderer reads every frame. Never saved.)
    if (!g_device.vr && ImGui::CollapsingHeader("Debugging (not saved)")) {
      if (g_device.rays) {
        Check("rt_lamps", "Street lamps on cars");
        Check("rt_lamp_shadows", "Cars' shadows from the lamps");
        Check("rt_neon", "Neon's light");
        Check("rt_signs", "Signs' light");
      }
      Check("upscaler_debug", "Show motion (with an upscaler)");
      if (!g_device.rays) {
        Check("ao_debug", "Show ambient occlusion alone");
        Check("motion_blur_debug", "Show per-object blur lengths");
      }
    }
    ImGui::PopItemWidth();
  }
  ImGui::End();
}

// What's missing from the picture meanwhile, and why.
void CompilingNote(float scale) {
  ImGui::SetNextWindowPos({12.0f * scale, 12.0f * scale});
  if (ImGui::Begin("Compiling", nullptr,
                   ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                       ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav |
                       ImGuiWindowFlags_NoFocusOnAppearing)) {
    ImGui::Text("Compiling shaders: %u left", g_compiling);
  }
  ImGui::End();
}

bool Make(VkFormat format, float scale) {
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.LogFilename = nullptr;
  ImGui::StyleColorsDark();
  ImGuiStyle& style = ImGui::GetStyle();
  style.ScaleAllSizes(scale);
  style.FontScaleMain = scale;
  style.Colors[ImGuiCol_WindowBg].w = 0.85f;
  ImGui_ImplVulkan_InitInfo info{};
  info.ApiVersion = VK_API_VERSION_1_3;
  info.Instance = g_device.instance;
  info.PhysicalDevice = g_device.physical_device;
  info.Device = g_device.device;
  info.QueueFamily = g_device.queue_family;
  info.Queue = g_device.queue;
  info.DescriptorPoolSize = 16;
  // (Its vertex buffers go round by this: one a frame in flight, and one more.)
  info.MinImageCount = info.ImageCount = g_device.frames + 1;
  info.UseDynamicRendering = true;
  info.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
  VkPipelineRenderingCreateInfo& rendering = info.PipelineInfoMain.PipelineRenderingCreateInfo;
  rendering.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
  rendering.colorAttachmentCount = 1;
  static VkFormat color;
  color = format;
  rendering.pColorAttachmentFormats = &color;
  info.CheckVkResultFn = [](VkResult result) {
    if (result < 0) {
      ITC_LOG_ERROR("rt panel: Vulkan: {}", int(result));
    }
  };
  const bool loaded = ImGui_ImplVulkan_LoadFunctions(
      VK_API_VERSION_1_3,
      [](const char* name, void*) { return g_device.get_instance_proc_addr(g_device.instance, name); });
  if (!loaded || !ImGui_ImplVulkan_Init(&info)) {
    ITC_LOG_ERROR("rt panel: ImGui couldn't be set up");
    ImGui::DestroyContext();
    return false;
  }
  return true;
}

}  // namespace

bool Panel_Available() { return g_available; }

void Panel_Toggle() {
  if (!g_available) {
    return;
  }
  // (--capture_mouse holds the mouse in the window, with no pointer.)
  static bool captured = false;
  const bool open = !g_open;
  if (open) {
    g_just_opened = true;
    captured = SDL_GetWindowRelativeMouseMode(g_device.window);
    if (captured) {
      SDL_SetWindowRelativeMouseMode(g_device.window, false);
    }
  } else if (captured) {
    SDL_SetWindowRelativeMouseMode(g_device.window, true);
  }
  g_open = open;
  ITC_LOG_INFO("rt panel: {}", open ? "open" : "closed");
}

void Panel_Start(const PanelDevice& device) {
  g_device = device;
  SDL_AddEventWatch(OnEvent, nullptr);
  g_open = ITC_FLAG(rt_panel);
  g_available = true;
}

void Panel_CountGpu(double ms) {
  g_counts.gpu_ms += ms;
  g_counts.gpu_frames++;
}

void Panel_CountFrame() {
  Counts& c = g_counts;
  c.frames++;
  const Clock::time_point now = Clock::now();
  const float seconds = std::chrono::duration<float>(now - c.since).count();
  if (seconds >= 0.5f) {
    c.shown_fps = float(c.frames) / seconds;
    c.shown_gpu_ms = c.gpu_frames ? float(c.gpu_ms / c.gpu_frames) : 0.0f;
    c.frames = c.gpu_frames = 0;
    c.gpu_ms = 0.0;
    c.since = now;
  }
}

bool Panel_Wanted(uint32_t compiling) {
  static Clock::time_point since;
  const Clock::time_point now = Clock::now();
  if (!compiling) {
    since = now;
  }
  g_compiling = now - since >= std::chrono::milliseconds(300) ? compiling : 0;
  return (g_open || g_compiling) && !g_failed;
}

void Panel_Draw(VkCommandBuffer commands, VkFormat format, VkExtent2D size) {
  static Clock::time_point last = Clock::now();
  static float scale = 1.0f;
  if (!g_made) {
    scale = std::clamp(float(size.height) / 900.0f, 1.0f, 3.0f);
    g_made = Make(format, scale);
    g_failed = !g_made;
    if (g_failed) {
      return;
    }
  }
  ImGuiIO& io = ImGui::GetIO();
  const Clock::time_point now = Clock::now();
  io.DeltaTime = std::clamp(std::chrono::duration<float>(now - last).count(), 0.0001f, 0.25f);
  last = now;
  io.DisplaySize = {float(size.width), float(size.height)};
  if (g_just_opened.exchange(false)) {
    io.ClearInputMouse();  // (a button let go of while it was closed)
  }
  TakeEvents(io);
  ImGui_ImplVulkan_NewFrame();
  ImGui::NewFrame();
  if (g_open) {
    Window(scale);
  } else {
    CompilingNote(scale);
  }
  ImGui::Render();
  ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), commands);
}

}  // namespace gpu::vulkan_rt
