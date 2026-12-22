// What itcconfig's windows show (docs/archived_docs/launcher.md), shared by the Qt one
// (main_qt.cpp, Linux) and the Win32 one (main_win32.cpp): the bindings'
// actions with the game's defaults (src/input/keyboard.cpp,
// src/app/hotkeys.cpp), the choices' values and labels, the resolutions.

#pragma once

#include <span>
#include <string>
#include <vector>

namespace launcher {

// A key binding setting: [table] key, its label and its default.
struct BindingSpec {
  const char* key;
  const char* label;
  const char* keys;
};

inline constexpr BindingSpec kMenuBindings[] = {
    {"up", "Up", "Up, W"},
    {"down", "Down", "Down, S"},
    {"left", "Left", "Left, A"},
    {"right", "Right", "Right, D"},
    {"confirm", "Confirm (A)", "Return, Space"},
    {"back", "Back (B)", "Escape, Backspace"},
    {"option_1", "Option 1 (X)", "X"},
    {"option_2", "Option 2 (Y)", "Y"},
    {"previous_page", "Previous page (LB)", "Q"},
    {"next_page", "Next page (RB)", "E"},
    {"jump_first", "Jump to first (LT)", "Home, Z"},
    {"jump_last", "Jump to last (RT)", "End, C"},
    {"pause", "Pause (Start)", "Tab"},
    {"move_up", "Move up", "I"},
    {"move_down", "Move down", "K"},
    {"move_left", "Move left", "J"},
    {"move_right", "Move right", "L"},
};

inline constexpr BindingSpec kRaceBindings[] = {
    {"steer_left", "Steer left", "A, Left"},
    {"steer_right", "Steer right", "D, Right"},
    {"accel", "Accelerate", "W, Up"},
    {"brake", "Brake", "S, Down"},
    {"hand_brake", "Hand brake", "Space"},
    {"nitro", "Nitro", "Left Shift"},
    {"shift_up", "Shift up", "E"},
    {"shift_down", "Shift down", "Q"},
    {"view_change", "Change view", "V"},
    {"back_view", "Look back", "B"},
    {"swing_left", "Look left", "Z"},
    {"swing_right", "Look right", "X"},
    {"horn", "Horn", "H"},
    {"passing", "Flash headlights", "F"},
    {"pause", "Pause", "Escape, P"},
};

inline constexpr BindingSpec kHotkeyBindings[] = {
    {"quit", "Quit", "Ctrl+Q"},
};

// Each binding shows this many keys (the file may list more: kept).
inline constexpr int kSlots = 2;

struct Resolution {
  int width;
  int height;
};
inline constexpr Resolution kResolutions[] = {
    {1280, 720}, {1600, 900}, {1920, 1080}, {2560, 1440}, {3840, 2160},
};

// A choice for a string setting: the value written, the label shown.
struct ChoiceSpec {
  const char* value;
  const char* label;
};

inline constexpr ChoiceSpec kMsaaChoices[] = {
    {"game", "Game default"}, {"off", "Off"}, {"2x", "2x"}, {"4x", "4x"}, {"8x", "8x"},
};
inline constexpr ChoiceSpec kTextureFilteringChoices[] = {
    {"game", "Game default"}, {"bilinear", "Bilinear"}, {"trilinear", "Trilinear"},
    {"2x", "Anisotropic 2x"}, {"4x", "Anisotropic 4x"}, {"8x", "Anisotropic 8x"},
    {"16x", "Anisotropic 16x"},
};
// texture_quality: top mip levels dropped from the course's and the cars'
// textures at load (src/native/textures.cpp); read when the game starts.
inline constexpr ChoiceSpec kTextureQualityChoices[] = {
    {"high", "High"}, {"medium", "Medium (less video memory)"},
    {"low", "Low (least video memory)"},
};
// shadow_resolution and reflection_resolution: their targets' scale of the
// game's sizes (src/native/passes.cpp); read when the game starts.
inline constexpr ChoiceSpec kTargetResolutionChoices[] = {
    {"default", "Match the screen"}, {"0.5x", "0.5x"}, {"1x", "1x (Xbox 360)"},
    {"1.5x", "1.5x"}, {"2x", "2x"}, {"3x", "3x"}, {"4x", "4x"},
};
// shadow_resolution's: 0.75x as well, which with Direct3D 9 is 1x with half
// the shadow samples (native::EightShadowTaps).
inline constexpr ChoiceSpec kShadowResolutionChoices[] = {
    {"default", "Match the screen"}, {"0.5x", "0.5x"}, {"0.75x", "0.75x"},
    {"1x", "1x (Xbox 360)"}, {"1.5x", "1.5x"}, {"2x", "2x"}, {"3x", "3x"}, {"4x", "4x"},
};
// reflection_rate: the car reflections drawn every frame (full) or only on
// frames that run a game tick, 30 a second (reduced); only differs with
// Unlock FPS.
inline constexpr ChoiceSpec kReflectionRateChoices[] = {
    {"full", "Full"}, {"reduced", "Reduced"},
};
inline constexpr ChoiceSpec kLogLevelChoices[] = {
    {"off", "Off"}, {"warn", "Warnings"}, {"info", "Info (for reporting problems)"},
    {"debug", "Debug"},
};
inline constexpr ChoiceSpec kGammaChoices[] = {
    {"off", "Off"}, {"hdtv", "HDTV"}, {"power", "Power"},
};
inline constexpr ChoiceSpec kUiSpriteFilterChoices[] = {
    {"bilinear", "Bilinear"}, {"sharp_bilinear", "Sharp bilinear"}, {"bicubic", "Bicubic"},
};
#if defined(ITC_WIN_X86)
// The 32-bit build is for Windows XP: Direct3D 9 alone (no Vulkan or D3D11
// backend in it).
inline constexpr ChoiceSpec kRendererChoices[] = {
    {"d3d9", "Direct3D 9"},
};
inline constexpr char kDefaultRenderer[] = "d3d9";
#else
inline constexpr ChoiceSpec kRendererChoices[] = {
    {"vulkan", "Vulkan"}, {"d3d11", "Direct3D 11"},
};
inline constexpr char kDefaultRenderer[] = "vulkan";
#endif
inline constexpr ChoiceSpec kInputChoices[] = {
    {"gamepad", "Gamepad"}, {"keyboard", "Keyboard"},
};

// A binding's keys: "Up, W" to {"Up", "W"}, and back (empty ones dropped).
inline std::vector<std::string> SplitKeys(const std::string& text) {
  std::vector<std::string> keys;
  size_t begin = 0;
  while (begin <= text.size()) {
    size_t end = text.find(',', begin);
    if (end == std::string::npos) {
      end = text.size();
    }
    size_t a = begin, b = end;
    while (a < b && text[a] == ' ') a++;
    while (b > a && text[b - 1] == ' ') b--;
    if (b > a) {
      keys.push_back(text.substr(a, b - a));
    }
    begin = end + 1;
  }
  return keys;
}

inline std::string JoinKeys(const std::vector<std::string>& keys) {
  std::string text;
  for (const std::string& key : keys) {
    if (key.empty()) {
      continue;
    }
    if (!text.empty()) {
      text += ", ";
    }
    text += key;
  }
  return text;
}

// asset_cache's checkbox: itc makes the cache at its next start
// (docs/asset-cache.md).
inline constexpr const char* kAssetCacheLabel = "Cache assets";
// throttle_streaming's, Windows only (Direct3D 9; docs/d3d9-backend.md).
inline constexpr const char* kThrottleStreamingLabel = "Throttle Streaming";

}  // namespace launcher
