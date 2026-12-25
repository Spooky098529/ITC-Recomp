// PC hotkeys (see hotkeys.h).
//
// The event watch runs where SDL pumps events (the main thread here); the
// actions are queued on the main thread's loop rather than run inside it.

#include "app/hotkeys.h"

#include "app/app.h"
#include "base/flags.h"
#include "base/log.h"
#if defined(ITC_MODDING_ENABLED)
#include "mods/overlay.h"
#endif
#if defined(ITC_ENHANCED_RENDERING)
#include "gpu/vulkan-rt/panel.h"
#include "gpu/vulkan-vr/panel.h"
#endif

#include <atomic>
#include <cctype>
#include <string>
#include <string_view>
#include <vector>

namespace app {
namespace {

// The modifiers a binding names (either side's key).
enum Modifier : uint8_t { kCtrl = 1, kAlt = 2, kShift = 4 };

struct Binding {
  SDL_Scancode key;
  uint8_t modifiers;
};

struct Hotkey {
  const char* name;
  const char* keys;  // the default
  void (*run)();
  bool (*active)() = nullptr;  // when it's a hotkey at all; null: always
};

void Quit() {
  ITC_LOG_INFO("hotkeys: quit");
  RequestQuit();
}

#if defined(ITC_ENHANCED_RENDERING)
// The running renderer's settings (the VR one has its own).
void TogglePanel() {
  gpu::vulkan_vr::Panel_Available() ? gpu::vulkan_vr::Panel_Toggle() : gpu::vulkan_rt::Panel_Toggle();
}
bool HasPanel() { return gpu::vulkan_vr::Panel_Available() || gpu::vulkan_rt::Panel_Available(); }
#endif

constexpr Hotkey kHotkeys[] = {
#if defined(ITC_MODDING_ENABLED)
    {"mod_options", "F2", mods::overlay::Toggle, mods::overlay::Available},
#endif
    {"quit", "Ctrl+Q", Quit},
#if defined(ITC_ENHANCED_RENDERING)
    {"rt_panel", "F1", TogglePanel, HasPanel},
#endif
};
constexpr int kCount = int(std::size(kHotkeys));

// The bindings' text, as flags named "hotkeys.<name>" (itc.toml's table).
std::string& Text(int i) {
  static std::string text[kCount];
  static const bool set = [] {
    for (int j = 0; j < kCount; j++) {
      text[j] = kHotkeys[j].keys;
    }
    return true;
  }();
  (void)set;
  return text[i];
}

[[maybe_unused]] const bool g_registered = [] {
  for (int i = 0; i < kCount; i++) {
    const std::string name = std::string("hotkeys.") + kHotkeys[i].name;
    base::flags::Register(name.c_str(), base::flags::Type::kString, &Text(i),
                          "Keys for this PC hotkey (itc.toml)");
  }
  return true;
}();

std::vector<Binding> g_bindings[kCount];
std::atomic<bool> g_started{false};

std::string_view Trim(std::string_view text) {
  while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) {
    text.remove_prefix(1);
  }
  while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) {
    text.remove_suffix(1);
  }
  return text;
}

bool EqualsNoCase(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) {
    return false;
  }
  for (size_t i = 0; i < a.size(); i++) {
    if (std::tolower(static_cast<unsigned char>(a[i])) !=
        std::tolower(static_cast<unsigned char>(b[i]))) {
      return false;
    }
  }
  return true;
}

// "Ctrl+Alt+Return": modifiers peeled off the front, the rest a key's name
// (so "Keypad +" still names its key).
bool Parse(std::string_view text, Binding& binding) {
  binding.modifiers = 0;
  for (;;) {
    const size_t plus = text.find('+');
    if (plus == std::string_view::npos || plus == 0) {
      break;
    }
    const std::string_view word = Trim(text.substr(0, plus));
    uint8_t modifier = 0;
    if (EqualsNoCase(word, "ctrl") || EqualsNoCase(word, "control")) {
      modifier = kCtrl;
    } else if (EqualsNoCase(word, "alt")) {
      modifier = kAlt;
    } else if (EqualsNoCase(word, "shift")) {
      modifier = kShift;
    } else {
      break;
    }
    binding.modifiers |= modifier;
    text = Trim(text.substr(plus + 1));
  }
  const std::string name(Trim(text));
  binding.key = SDL_GetScancodeFromName(name.c_str());
  return binding.key != SDL_SCANCODE_UNKNOWN;
}

uint8_t Modifiers(SDL_Keymod mod) {
  return ((mod & SDL_KMOD_CTRL) ? kCtrl : 0) | ((mod & SDL_KMOD_ALT) ? kAlt : 0) |
         ((mod & SDL_KMOD_SHIFT) ? kShift : 0);
}

int Find(const SDL_KeyboardEvent& key) {
  const uint8_t held = Modifiers(key.mod);
  for (int i = 0; i < kCount; i++) {
    if (kHotkeys[i].active && !kHotkeys[i].active()) {
      continue;
    }
    for (const Binding& b : g_bindings[i]) {
      if (b.key == key.scancode && b.modifiers == held) {
        return i;
      }
    }
  }
  return -1;
}

bool OnEvent(void*, SDL_Event* event) {
  if (event->type != SDL_EVENT_KEY_DOWN || event->key.repeat) {
    return true;
  }
  const int i = Find(event->key);
  if (i >= 0) {
    RunOnMainThread(kHotkeys[i].run);
  }
  return true;
}

}  // namespace

void Hotkeys_Start() {
  for (int i = 0; i < kCount; i++) {
    std::string_view rest = Text(i);
    while (!rest.empty()) {
      const size_t comma = rest.find(',');
      const std::string_view item = Trim(rest.substr(0, comma));
      rest = comma == std::string_view::npos ? std::string_view() : rest.substr(comma + 1);
      if (item.empty()) {
        continue;
      }
      Binding binding;
      if (!Parse(item, binding)) {
        ITC_LOG_WARN("hotkeys: hotkeys.{}: no key \"{}\"", kHotkeys[i].name, item);
        continue;
      }
      g_bindings[i].push_back(binding);
    }
  }
  SDL_AddEventWatch(OnEvent, nullptr);
  g_started = true;
}

bool Hotkeys_Match(const SDL_KeyboardEvent& key) {
  return g_started && Find(key) >= 0;
}

}  // namespace app
