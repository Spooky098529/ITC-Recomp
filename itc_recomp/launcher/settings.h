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
// Linux's list: ray tracing isn't built for Windows yet (docs/ray-tracing.md).
inline constexpr ChoiceSpec kLinuxRendererChoices[] = {
    {"vulkan", "Vulkan"}, {"vulkan-rt", "Vulkan RT"},
};
inline constexpr char kRayTracingRenderer[] = "vulkan-rt";

// A slider for a whole number: the ray tracing renderer's settings, shown only with it.
// The defaults are the flags' own (src/native/rt_scene.cpp), and itc.toml's.
struct SliderSpec {
  const char* key;
  const char* label;
  int fallback, least, most, step;
  const char* unit;  // after the number
  const char* tip;
  bool most_is_all = false;  // its right end is "All", 0 in the file
};
inline constexpr char kDenoiserTip[] =
    "Cleans up the sky's light, the bounced light and the road's reflections, so a ray or two a "
    "pixel do.";
// The faster, less exact ways: off unless asked for.
struct CheckSpec {
  const char* key;
  const char* label;
  const char* tip;
};
inline constexpr CheckSpec kRayCheapChecks[] = {
    {"rt_cheap_bounce", "Cheaper bounced light",
     "One shadow ray for all the lamps where a bounce lands, instead of one for each."},
    {"rt_cheap_reflections", "Cheaper light in road reflections",
     "The same for what the road reflects, and without the light the signs throw on it."},
};
inline constexpr SliderSpec kRayCountSliders[] = {
    {"rt_bounces", "Light bounces", 1, 0, 8, 1, "",
     "How many times light bounces from one thing to the next. 0: none, only the sky's light."},
    {"rt_bounce_resolution", "Bounced light resolution", 100, 25, 100, 25, "%",
     "Lower: fewer pixels trace the bounced light and the sky's each frame, by turns. Needs the denoiser."},
    {"rt_around_rays", "Sky and bounced light, road", 1, 0, 64, 1, "",
     "Rays a pixel on the road and the buildings. 0: a flat light. Without the denoiser: 6 or more."},
    {"rt_car_around_rays", "Sky and bounced light, cars", 2, 0, 64, 1, "",
     "Rays a pixel on the cars. 0: a flat light. Without the denoiser: 8 or more."},
    {"rt_reflection_rays", "Road reflections", 1, 0, 64, 1, "",
     "Rays a pixel. 0: only the lamps' and the cars' lights are reflected. Without the denoiser: 6 or more."},
    {"rt_reflection_resolution", "Road reflection resolution", 100, 0, 100, 25, "%",
     "Lower: fewer pixels trace one each frame, by turns (with the denoiser). 0: no road reflections."},
    {"rt_lamp_limit", "Lamps checked for shadows", 0, 5, 35, 5, "",
     "At each place, the brightest first; the rest share their average. Fewer: faster, less exact, "
     "in tunnels most of all.", true},
    {"rt_shadow_rays", "Soft shadows", 4, 1, 64, 1, "",
     "Rays a pixel for each lamp, near cars. 1: hard edges."},
    {"rt_distance", "Car reflection distance", 150, 25, 500, 25, " m",
     "Past it the cars reflect the game's own picture."},
};
// The ray tracing renderer's upscaler (docs/ray-tracing.md, step 17). Each side's share is of the
// window's.
inline constexpr ChoiceSpec kUpscalerChoices[] = {{"off", "Off"}, {"fsr", "AMD FSR 3.1"}};
inline constexpr ChoiceSpec kUpscalerQualityChoices[] = {
    {"native", "Native (100%, smoother edges only)"}, {"quality", "Quality (67%)"},
    {"balanced", "Balanced (59%)"}, {"performance", "Performance (50%)"},
    {"ultra_performance", "Ultra performance (33%)"},
};
inline constexpr char kUpscalerTip[] =
    "Draws the 3D view in races smaller and upscales it: much faster, a little softer. "
    "It smooths edges itself, so Anti-aliasing isn't used with it.";
inline constexpr CheckSpec kRayLookChecks[] = {
    {"rt_reflect_scenery", "Cars reflect scenery",
     "The paint and the windows show the real sky and far buildings, not the game's own picture. "
     "Car reflection distance then only counts for the wing mirrors."},
};
inline constexpr SliderSpec kRayLightSliders[] = {
    {"rt_bounce", "Bounced light", 100, 0, 300, 5, "%", "0 also saves its rays."},
    {"rt_ambient", "Sky and city light", 100, 0, 300, 5, "%", ""},
    {"rt_ambient_shadows", "Ambient shadow strength", 100, 0, 300, 5, "%",
     "How dark corners and the road under cars get. 0: no such shadows."},
    {"rt_road_reflections", "Road reflections", 100, 0, 300, 5, "%", ""},
    {"rt_lamp_brightness", "Street lamps", 100, 0, 300, 5, "%", "The tunnels' lamps too."},
    {"rt_tunnel_brightness", "Tunnel lamps", 100, 0, 300, 5, "%", "On top of the street lamps'."},
    {"rt_sign_brightness", "Signs", 100, 0, 300, 5, "%", "The light they throw, not how they look."},
    {"rt_headlight_brightness", "Headlights", 100, 0, 300, 5, "%", ""},
    {"rt_brake_light_brightness", "Tail and brake lights", 100, 0, 300, 5, "%", ""},
    {"rt_neon_brightness", "Neon", 100, 0, 300, 5, "%", ""},
};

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

}  // namespace launcher
