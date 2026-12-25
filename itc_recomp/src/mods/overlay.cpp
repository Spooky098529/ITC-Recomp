#include "mods/overlay.h"

#include <SDL3/SDL.h>
#include <imgui.h>

#include <algorithm>
#include <atomic>
#include <cfloat>
#include <chrono>
#include <mutex>

#include "base/flags.h"
#include "base/log.h"
#include "mods/api_functions.h"

ITC_FLAG_BOOL(mod_options, false, "ITC",
              "The mods' options open from the start (else hotkeys.mod_options, F2, opens them)");

namespace mods::overlay {
namespace {

using Clock = std::chrono::steady_clock;

std::vector<Mod*> g_mods;  // set before the threads start
std::atomic<bool> g_open{false}, g_just_opened{false}, g_typing{false};
std::atomic<uint64_t> g_frame_size{0};  // width << 32 | height

// The mouse, from SDL's thread: places as parts of the window's size.
struct Mouse {
  enum class Kind : uint8_t { kMove, kButton, kWheel, kLeave } kind;
  float x = 0.0f, y = 0.0f;          // the window's pixels, or the wheel's steps
  float width = 1.0f, height = 1.0f;  // the window's, in pixels
  int button = 0;
  bool down = false;
};
std::mutex g_mouse_mutex;
std::vector<Mouse> g_mouse;
// The keys for a number's field, under the mouse's lock.
struct Key {
  ImGuiKey key = ImGuiKey_None;  // one that edits, else
  char letter = 0;               // one that's typed
  bool down = false;
};
std::vector<Key> g_keys;

bool ToKey(const SDL_KeyboardEvent& event, Key* key) {
  key->down = event.down;
  switch (event.scancode) {
    case SDL_SCANCODE_BACKSPACE: key->key = ImGuiKey_Backspace; return true;
    case SDL_SCANCODE_DELETE: key->key = ImGuiKey_Delete; return true;
    case SDL_SCANCODE_LEFT: key->key = ImGuiKey_LeftArrow; return true;
    case SDL_SCANCODE_RIGHT: key->key = ImGuiKey_RightArrow; return true;
    case SDL_SCANCODE_HOME: key->key = ImGuiKey_Home; return true;
    case SDL_SCANCODE_END: key->key = ImGuiKey_End; return true;
    case SDL_SCANCODE_RETURN: key->key = ImGuiKey_Enter; return true;
    case SDL_SCANCODE_KP_ENTER: key->key = ImGuiKey_KeypadEnter; return true;
    case SDL_SCANCODE_ESCAPE: key->key = ImGuiKey_Escape; return true;
    case SDL_SCANCODE_KP_0: key->letter = '0'; return event.down;
    case SDL_SCANCODE_KP_MINUS: key->letter = '-'; return event.down;
    default: break;
  }
  if (event.scancode >= SDL_SCANCODE_KP_1 && event.scancode <= SDL_SCANCODE_KP_9) {
    key->letter = char('1' + (event.scancode - SDL_SCANCODE_KP_1));
    return event.down;
  }
  // By the player's layout, with Shift (digits need it on some).
  const SDL_Keycode code = SDL_GetKeyFromScancode(event.scancode, event.mod, false);
  if (!event.down || !((code >= '0' && code <= '9') || code == '-')) {
    return false;
  }
  key->letter = char(code);
  return true;
}

std::mutex g_picture_mutex;
std::shared_ptr<const Picture> g_picture;
Texture g_texture;  // made before the first picture

bool SDLCALL OnEvent(void*, SDL_Event* event) {
  if (!g_open) {
    return true;
  }
  if (event->type == SDL_EVENT_KEY_DOWN || event->type == SDL_EVENT_KEY_UP) {
    // (Let go of, it's always taken: a key held as the typing ended.)
    Key key;
    if ((g_typing || !event->key.down) && ToKey(event->key, &key)) {
      std::lock_guard lock(g_mouse_mutex);
      g_keys.push_back(key);
    }
    return true;
  }
  Mouse m{};
  SDL_WindowID id = 0;
  switch (event->type) {
    case SDL_EVENT_MOUSE_MOTION:
      id = event->motion.windowID;
      m = {Mouse::Kind::kMove, event->motion.x, event->motion.y};
      break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
      if (event->button.button != SDL_BUTTON_LEFT) {
        return true;
      }
      id = event->button.windowID;
      m = {Mouse::Kind::kButton, event->button.x, event->button.y};
      m.down = event->button.down;
      break;
    case SDL_EVENT_MOUSE_WHEEL:
      m = {Mouse::Kind::kWheel, event->wheel.x, event->wheel.y};
      break;
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
      m.kind = Mouse::Kind::kLeave;
      break;
    default:
      return true;
  }
  if (m.kind == Mouse::Kind::kMove || m.kind == Mouse::Kind::kButton) {
    int width = 0, height = 0;
    SDL_Window* window = SDL_GetWindowFromID(id);
    if (!window || !SDL_GetWindowSize(window, &width, &height) || width <= 0 || height <= 0) {
      return true;
    }
    m.width = float(width);
    m.height = float(height);
  }
  std::lock_guard lock(g_mouse_mutex);
  g_mouse.push_back(m);
  return true;
}

// The events into ImGui's, from the window's places to the frame's: the frame is
// fitted to the window, with black bars.
void TakeMouse(ImGuiIO& io) {
  std::lock_guard lock(g_mouse_mutex);
  for (const Mouse& m : g_mouse) {
    if (m.kind == Mouse::Kind::kWheel) {
      io.AddMouseWheelEvent(m.x, m.y);
      continue;
    }
    if (m.kind == Mouse::Kind::kLeave) {
      io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
      continue;
    }
    const float fit = std::min(m.width / io.DisplaySize.x, m.height / io.DisplaySize.y);
    io.AddMousePosEvent((m.x - (m.width - io.DisplaySize.x * fit) * 0.5f) / fit,
                        (m.y - (m.height - io.DisplaySize.y * fit) * 0.5f) / fit);
    if (m.kind == Mouse::Kind::kButton) {
      io.AddMouseButtonEvent(0, m.down);
    }
  }
  g_mouse.clear();
}

void TakeKeys(ImGuiIO& io) {
  std::lock_guard lock(g_mouse_mutex);
  for (const Key& k : g_keys) {
    if (k.letter) {
      io.AddInputCharacter(static_cast<unsigned char>(k.letter));
    } else {
      io.AddKeyEvent(k.key, k.down);
    }
  }
  g_keys.clear();
}

void Make(float scale) {
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.LogFilename = nullptr;
  ImGui::StyleColorsDark();
  ImGuiStyle& style = ImGui::GetStyle();
  style.ScaleAllSizes(scale);
  style.Colors[ImGuiCol_WindowBg].w = 0.85f;
  // One texture, made here for good (no ImGuiBackendFlags_RendererHasTextures), with the
  // letters at the size they're shown.
  ImFontConfig font;
  font.SizePixels = float(int(13.0f * scale + 0.5f));
  io.Fonts->AddFontDefault(&font);
  unsigned char* texels = nullptr;
  int width = 0, height = 0;
  io.Fonts->GetTexDataAsRGBA32(&texels, &width, &height);
  g_texture.texels.assign(texels, texels + size_t(width) * height * 4);
  g_texture.width = uint32_t(width);
  g_texture.height = uint32_t(height);
  io.Fonts->SetTexID(ImTextureID(1));
}

// One option's control. True once the player is done changing it.
bool Control(Option& o) {
  constexpr ImGuiSliderFlags kSlider = ImGuiSliderFlags_NoInput | ImGuiSliderFlags_AlwaysClamp;
  switch (o.kind) {
    case Option::Kind::kCheckbox: {
      bool on = *o.whole != 0;
      if (ImGui::Checkbox(o.label.c_str(), &on)) {
        *o.whole = on;
        return true;
      }
      return false;
    }
    case Option::Kind::kSlider:
      ImGui::SliderFloat(o.label.c_str(), o.number, o.least, o.most, "%.2f", kSlider);
      return ImGui::IsItemDeactivatedAfterEdit();
    case Option::Kind::kWholeSlider:
      ImGui::SliderInt(o.label.c_str(), o.whole, int(o.least), int(o.most), "%d", kSlider);
      return ImGui::IsItemDeactivatedAfterEdit();
    case Option::Kind::kNumber: {
      ImGui::InputInt(o.label.c_str(), &o.typed, 0, 0, ImGuiInputTextFlags_AutoSelectAll);
      const bool done = ImGui::IsItemDeactivatedAfterEdit();
      if (done) {
        o.Set(float(o.typed));
      }
      if (!ImGui::IsItemActive()) {
        o.typed = *o.whole;
      }
      return done;
    }
    case Option::Kind::kChoice: {
      bool changed = false;
      const size_t at = size_t(std::clamp(*o.whole, 0, int32_t(o.choices.size()) - 1));
      if (ImGui::BeginCombo(o.label.c_str(), o.choices[at].c_str())) {
        for (size_t i = 0; i < o.choices.size(); i++) {
          ImGui::PushID(int(i));
          if (ImGui::Selectable(o.choices[i].c_str(), i == at)) {
            *o.whole = int32_t(i);
            changed = true;
          }
          ImGui::PopID();
        }
        ImGui::EndCombo();
      }
      return changed;
    }
    case Option::Kind::kButton:
      if (ImGui::Button(o.label.c_str())) {
        o.pressed();
      }
      return false;
  }
  return false;
}

void Window(float scale) {
  const ImVec2 screen = ImGui::GetIO().DisplaySize;
  const float edge = 12.0f * scale;
  // (On the right: the F1 panel is on the left.)
  ImGui::SetNextWindowPos({screen.x - edge, edge}, ImGuiCond_FirstUseEver, {1.0f, 0.0f});
  ImGui::SetNextWindowSizeConstraints({380.0f * scale, 0.0f},
                                      {screen.x - 2.0f * edge, screen.y - 2.0f * edge});
  if (ImGui::Begin("Mods", nullptr,
                   ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoNav |
                       ImGuiWindowFlags_AlwaysAutoResize)) {
    ImGui::PushItemWidth(190.0f * scale);
    for (Mod* mod : g_mods) {
      ImGui::PushID(mod);
      if (ImGui::CollapsingHeader(mod->name.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
        bool save = false, kept = false;
        for (Option& o : mod->options) {
          save |= Control(o);
          kept |= o.kind != Option::Kind::kButton;
        }
        if (mod->options.empty()) {
          ImGui::TextDisabled("No options");
        }
        if (kept && ImGui::Button("Reset to defaults##mods")) {
          for (Option& o : mod->options) {
            o.Set(o.fallback);
          }
          save = true;
        }
        if (save) {
          SaveOptions(*mod);
        }
      }
      ImGui::PopID();
    }
    ImGui::PopItemWidth();
  }
  ImGui::End();
}

std::shared_ptr<const Picture> Copy(const ImDrawData& data) {
  auto picture = std::make_shared<Picture>();
  picture->width = uint32_t(data.DisplaySize.x);
  picture->height = uint32_t(data.DisplaySize.y);
  for (const ImDrawList* list : data.CmdLists) {
    const size_t base = picture->vertices.size();
    if (base + size_t(list->VtxBuffer.Size) > 0xFFFF) {
      static bool said = false;
      if (!said) {
        said = true;
        ITC_LOG_WARN("mods: too many options shown at once: some aren't drawn");
      }
      break;
    }
    for (const ImDrawVert& v : list->VtxBuffer) {
      // R, G, B, A bytes to B, G, R, A.
      const uint32_t c = v.col;
      const uint32_t color = (c & 0xFF00FF00u) | (c & 0xFFu) << 16 | (c >> 16 & 0xFFu);
      picture->vertices.push_back({v.pos.x, v.pos.y, 0.0f, color, v.uv.x, v.uv.y});
    }
    for (const ImDrawCmd& cmd : list->CmdBuffer) {
      const auto pixel = [](float v, uint32_t most) {
        return int32_t(std::clamp(v, 0.0f, float(most)));
      };
      const Picture::Run run{uint32_t(picture->indices.size()), cmd.ElemCount,
                             pixel(cmd.ClipRect.x, picture->width),
                             pixel(cmd.ClipRect.y, picture->height),
                             pixel(cmd.ClipRect.z, picture->width),
                             pixel(cmd.ClipRect.w, picture->height)};
      if (cmd.UserCallback || !cmd.ElemCount || run.left >= run.right || run.top >= run.bottom) {
        continue;
      }
      for (uint32_t i = 0; i < cmd.ElemCount; i++) {
        picture->indices.push_back(
            uint16_t(base + cmd.VtxOffset + list->IdxBuffer[int(cmd.IdxOffset + i)]));
      }
      picture->runs.push_back(run);
    }
  }
  return picture;
}

void Show(std::shared_ptr<const Picture> picture) {
  std::lock_guard lock(g_picture_mutex);
  g_picture = std::move(picture);
}

}  // namespace

void AddMod(Mod* mod) {
  if (g_mods.empty()) {
    g_open = ITC_FLAG(mod_options);
    SDL_AddEventWatch(OnEvent, nullptr);
  }
  g_mods.push_back(mod);
}

bool Available() { return !g_mods.empty(); }

void Toggle() {
  // (--capture_mouse holds the mouse in the window, with no pointer.)
  static SDL_Window* captured = nullptr;
  const bool open = !g_open;
  if (open) {
    g_just_opened = true;
    int count = 0;
    SDL_Window** windows = SDL_GetWindows(&count);
    for (int i = 0; i < count; i++) {
      if (SDL_GetWindowRelativeMouseMode(windows[i])) {
        captured = windows[i];
        SDL_SetWindowRelativeMouseMode(captured, false);
      }
    }
    SDL_free(windows);
  } else if (captured) {
    SDL_SetWindowRelativeMouseMode(captured, true);
    captured = nullptr;
  }
  g_open = open;
  ITC_LOG_INFO("mods: options {}", open ? "open" : "closed");
}

bool Typing() { return g_open && g_typing; }

void Update() {
  static bool showing = false;
  static float scale = 0.0f;
  if (!g_open) {
    if (showing) {
      showing = false;
      // Once more unseen, with nothing held: a number being typed is done with.
      ImGui::NewFrame();
      ImGui::SetWindowFocus(nullptr);
      Window(scale);
      ImGui::EndFrame();
      g_typing = false;
      Show(nullptr);
    }
    return;
  }
  const uint64_t size = g_frame_size;
  const uint32_t width = uint32_t(size >> 32), height = uint32_t(size);
  if (!width || !height) {
    return;  // nothing shown yet
  }
  static Clock::time_point last = Clock::now();
  if (scale == 0.0f) {
    scale = std::clamp(float(height) / 900.0f, 1.0f, 3.0f);
    Make(scale);
  }
  ImGuiIO& io = ImGui::GetIO();
  const Clock::time_point now = Clock::now();
  io.DeltaTime = std::clamp(std::chrono::duration<float>(now - last).count(), 0.0001f, 0.25f);
  last = now;
  io.DisplaySize = {float(width), float(height)};
  if (g_just_opened.exchange(false)) {
    io.ClearInputMouse();  // (a button let go of while it was closed)
    io.ClearInputKeys();
  }
  TakeMouse(io);
  TakeKeys(io);
  ImGui::NewFrame();
  Window(scale);
  ImGui::Render();
  g_typing = io.WantTextInput;
  Show(Copy(*ImGui::GetDrawData()));
  showing = true;
}

std::shared_ptr<const Picture> Shown() {
  std::lock_guard lock(g_picture_mutex);
  return g_picture;
}

const Texture& FontTexture() { return g_texture; }

void SetFrameSize(uint32_t width, uint32_t height) {
  g_frame_size.store(uint64_t(width) << 32 | height, std::memory_order_relaxed);
}

}  // namespace mods::overlay
