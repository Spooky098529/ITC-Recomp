#include "gpu/vulkan-vr/panel.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

#include <imgui.h>
#include <backends/imgui_impl_vulkan.h>

#include "base/flags.h"
#include "base/log.h"
#include "launcher/config_file.h"
#include "launcher/settings.h"
#include "vr/vr.h"

ITC_FLAG_BOOL(vr_panel, false, "ITC",
              "With --renderer=vulkan-vr: its settings open from the start (else hotkeys.rt_panel, F1, "
              "opens them)");

namespace gpu::vulkan_vr {
namespace {

using Clock = std::chrono::steady_clock;
using base::flags::Type;
using launcher::SliderSpec;

constexpr float kScale = 1.25f;  // of ImGui's sizes, to be read in a headset

// (The flags are vr.cpp's.)
constexpr SliderSpec kSeatSliders[] = {
    {"vr_seat_height", "Up", 8, -50, 50, 1, " cm"},
    {"vr_seat_forward", "Forward", 27, -50, 80, 1, " cm"},
    {"vr_seat_right", "Right", 0, -50, 50, 1, " cm"},
};
constexpr SliderSpec kScreenSliders[] = {
    {"vr_screen_distance", "Distance", 200, 50, 500, 5, " cm"},
    {"vr_screen_width", "Width", 260, 50, 600, 5, " cm"},
    {"vr_screen_height", "Up", 0, -100, 100, 1, " cm"},
};

constexpr SliderSpec kReflectionSlider{"vr_reflection_strength", "Reflection strength", 25, 0, 200, 5, "%"};

PanelDevice g_device{};
std::atomic<bool> g_available{false}, g_open{false}, g_just_opened{false};
bool g_made = false, g_failed = false;

// The mouse, from the thread SDL's events come on to the render thread; where the window has the panel.
std::mutex g_mutex;
std::vector<SDL_Event> g_events;
float g_density = 1.0f;  // the window's pixels to a unit of the mouse's
VkRect2D g_place{{0, 0}, kPanelImage};

bool SDLCALL OnEvent(void*, SDL_Event* event) {
  if (!g_open) {
    return true;
  }
  switch (event->type) {
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_MOUSE_WHEEL: {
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
  auto at = [&](float x, float y) {
    // (Kept on the panel, so the pointer isn't lost in a headset.)
    const float across = float(kPanelImage.width) / float(std::max(g_place.extent.width, 1u));
    const float along = float(kPanelImage.height) / float(std::max(g_place.extent.height, 1u));
    io.AddMousePosEvent(std::clamp((x * g_density - float(g_place.offset.x)) * across, 0.0f,
                                   float(kPanelImage.width - 1)),
                        std::clamp((y * g_density - float(g_place.offset.y)) * along, 0.0f,
                                   float(kPanelImage.height - 1)));
  };
  for (const SDL_Event& e : g_events) {
    if (e.type == SDL_EVENT_MOUSE_MOTION) {
      at(e.motion.x, e.motion.y);
    } else if (e.type == SDL_EVENT_MOUSE_WHEEL) {
      io.AddMouseWheelEvent(e.wheel.x, e.wheel.y);
    } else if (e.button.button == SDL_BUTTON_LEFT) {
      at(e.button.x, e.button.y);
      io.AddMouseButtonEvent(0, e.button.down);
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

int32_t* Int(const char* name) { return static_cast<int32_t*>(base::flags::Find(name, Type::kInt32)); }
bool* Bool(const char* name) { return static_cast<bool*>(base::flags::Find(name, Type::kBool)); }

constexpr launcher::CheckSpec kHudCheck{"vr_hud", "Race HUD"};  // on by default

// This renderer has no reflections of the screen (native/renderer.cpp turns them off).
bool Has(const launcher::CheckSpec& spec) {
  return std::strcmp(spec.key, "car_screen_reflections") != 0;
}

void Slider(const SliderSpec& spec) {
  int32_t* value = Int(spec.key);
  if (!value) {
    return;
  }
  ImGui::PushID(spec.key);  // (two of the same label are one to ImGui)
  int at = *value / spec.step;
  std::string text = std::to_string(*value) + spec.unit;
  if (text.ends_with('%')) {
    text += '%';  // (a printf format)
  }
  if (ImGui::SliderInt("##slider", &at, spec.least / spec.step, spec.most / spec.step, text.c_str(),
                       ImGuiSliderFlags_NoInput | ImGuiSliderFlags_AlwaysClamp)) {
    *value = at * spec.step;
  }
  // A step at a time: a slider is hard to set exactly with a headset on.
  ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat, true);
  ImGui::SameLine(0.0f, 4.0f);
  if (ImGui::Button("-")) {
    *value = std::max(*value - spec.step, spec.least);
  }
  ImGui::SameLine(0.0f, 4.0f);
  if (ImGui::Button("+")) {
    *value = std::min(*value + spec.step, spec.most);
  }
  ImGui::PopItemFlag();
  ImGui::SameLine();
  ImGui::TextUnformatted(spec.label);
  ImGui::PopID();
}

template <typename SliderF, typename CheckF>
void EachSetting(SliderF slider, CheckF check) {
  for (const auto& spec : kSeatSliders) slider(spec);
  check(kHudCheck);
  check(launcher::kFullInteriorCheck);
  check(launcher::kSteeringWheelCheck);
  check(launcher::kPreciseCheck);
  for (const auto& spec : kScreenSliders) slider(spec);
  for (const auto& spec : launcher::kLightingChecks) {
    if (Has(spec)) check(spec);
  }
  for (const auto& spec : launcher::kLightingSliders) slider(spec);
  slider(kReflectionSlider);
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
      [&](const SliderSpec& spec) {
        if (const int32_t* value = Int(spec.key)) file.SetInt("", spec.key, *value);
      },
      [&](const launcher::CheckSpec& spec) {
        if (const bool* value = Bool(spec.key)) file.SetBool("", spec.key, *value);
      });
  if (!file.Save(path, &error)) {
    return error;
  }
  ITC_LOG_INFO("vr panel: the settings saved to itc.toml");
  return {};
}

void Window() {
  static std::string said;
  ImGui::SetNextWindowPos({0.0f, 0.0f});
  ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
  if (ImGui::Begin("VR", nullptr,
                   ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                       ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav)) {
    ImGui::Text("%.0f fps    GPU %.1f ms a frame", g_counts.shown_fps, g_counts.shown_gpu_ms);
    if (ImGui::Button("Save")) {
      const std::string error = Save();
      said = error.empty() ? "Saved to itc.toml." : "Not saved: " + error;
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset to defaults")) {
      EachSetting(
          [](const SliderSpec& spec) {
            if (int32_t* value = Int(spec.key)) *value = spec.fallback;
          },
          [](const launcher::CheckSpec& spec) {
            if (bool* value = Bool(spec.key)) *value = &spec == &kHudCheck || &spec == &launcher::kSteeringWheelCheck ||
                                                              &spec == &launcher::kPreciseCheck;
          });
      said = "Reset, not saved.";
    }
    ImGui::SameLine();
    ImGui::TextUnformatted(said.c_str());
    ImGui::PushItemWidth(260.0f);
    ImGui::SeparatorText("Seat");
    for (const auto& spec : kSeatSliders) Slider(spec);
    if (ImGui::Button("Reset")) {
      vr::LookAhead();
    }
    ImGui::SeparatorText("HUD and menu screen");
    if (bool* value = Bool(kHudCheck.key)) {
      ImGui::Checkbox(kHudCheck.label, value);
    }
    for (const auto& spec : kScreenSliders) Slider(spec);
    ImGui::SeparatorText("Car");
    for (const auto* spec : {&launcher::kFullInteriorCheck, &launcher::kSteeringWheelCheck}) {
      if (bool* value = Bool(spec->key)) {
        ImGui::Checkbox(spec->label, value);
      }
    }
    Slider(kReflectionSlider);
    ImGui::SeparatorText("Tweaks");
    if (bool* value = Bool(launcher::kPreciseCheck.key)) {
      ImGui::Checkbox(launcher::kPreciseCheck.label, value);
    }
    ImGui::SeparatorText("Lighting");
    for (const auto& spec : launcher::kLightingChecks) {
      bool* value = Has(spec) ? Bool(spec.key) : nullptr;
      if (value) {
        ImGui::Checkbox(spec.label, value);
      }
    }
    for (const auto& spec : launcher::kLightingSliders) Slider(spec);
    ImGui::PopItemWidth();
  }
  ImGui::End();
}

bool Make() {
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.LogFilename = nullptr;
  io.MouseDrawCursor = true;  // (a headset doesn't show the desktop's)
  ImGui::StyleColorsDark();
  ImGuiStyle& style = ImGui::GetStyle();
  style.ScaleAllSizes(kScale);
  style.FontScaleMain = kScale;
  style.Colors[ImGuiCol_WindowBg].w = 1.0f;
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
  static const VkFormat color = kPanelFormat;
  rendering.pColorAttachmentFormats = &color;
  info.CheckVkResultFn = [](VkResult result) {
    if (result < 0) {
      ITC_LOG_ERROR("vr panel: Vulkan: {}", int(result));
    }
  };
  const bool loaded = ImGui_ImplVulkan_LoadFunctions(
      VK_API_VERSION_1_3,
      [](const char* name, void*) { return g_device.get_instance_proc_addr(g_device.instance, name); });
  if (!loaded || !ImGui_ImplVulkan_Init(&info)) {
    ITC_LOG_ERROR("vr panel: ImGui couldn't be set up");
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
  ITC_LOG_INFO("vr panel: {}", open ? "open" : "closed");
}

void Panel_Start(const PanelDevice& device) {
  g_device = device;
  SDL_AddEventWatch(OnEvent, nullptr);
  g_open = ITC_FLAG(vr_panel);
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

bool Panel_Open() {
  if (g_open && !g_made && !g_failed) {
    g_made = Make();
    g_failed = !g_made;
  }
  return g_open && g_made;
}

void Panel_Draw(VkCommandBuffer commands) {
  static Clock::time_point last = Clock::now();
  ImGuiIO& io = ImGui::GetIO();
  const Clock::time_point now = Clock::now();
  io.DeltaTime = std::clamp(std::chrono::duration<float>(now - last).count(), 0.0001f, 0.25f);
  last = now;
  io.DisplaySize = {float(kPanelImage.width), float(kPanelImage.height)};
  if (g_just_opened.exchange(false)) {
    io.ClearInputMouse();  // (a button let go of while it was closed)
  }
  TakeEvents(io);
  ImGui_ImplVulkan_NewFrame();
  ImGui::NewFrame();
  Window();
  ImGui::Render();
  ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), commands);
}

VkRect2D Panel_Place(VkExtent2D window) {
  // In the window's left top corner, as large as it is where that fits.
  const uint32_t edge = std::min({12u, window.width / 4, window.height / 4});
  const float scale = std::min({std::max(1.0f, float(window.height) / 1080.0f),
                                float(window.width - 2 * edge) / float(kPanelImage.width),
                                float(window.height - 2 * edge) / float(kPanelImage.height)});
  const VkRect2D place{{int32_t(edge), int32_t(edge)},
                       {std::max(uint32_t(float(kPanelImage.width) * scale), 1u),
                        std::max(uint32_t(float(kPanelImage.height) * scale), 1u)}};
  std::lock_guard lock(g_mutex);
  g_place = place;
  return place;
}

}  // namespace gpu::vulkan_vr
