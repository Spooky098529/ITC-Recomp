// What itcconfig's windows show (docs/archived_docs/launcher.md), shared by the Qt one
// (main_qt.cpp, Linux) and the Win32 one (main_win32.cpp): the bindings'
// actions with the game's defaults (src/input/keyboard.cpp,
// src/app/hotkeys.cpp), the choices' values and labels, the resolutions.

#pragma once

#include <array>
#include <span>
#include <string>
#include <vector>

#include "multiplayer/player_flags.h"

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
#if defined(ITC_ENHANCED_RENDERING)
    {"rt_panel", "Graphics settings over the game", "F1"},
#endif
#if defined(ITC_MODDING_ENABLED)
    {"mod_options", "Mods' options over the game", "F2"},
#endif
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
inline constexpr ChoiceSpec kHudPositionChoices[] = {
    {"edges", "Screen edges"}, {"center", "Centered"},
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
    {"vulkan", "Vulkan"},
#if defined(ITC_ENHANCED_RENDERING)
    {"vulkan-enhanced", "Vulkan Enhanced"},
    {"vulkan-rt", "Vulkan RT"},
    {"vulkan-vr", "Vulkan VR"},
#endif
    {"d3d11", "Direct3D 11"},
};
inline constexpr char kDefaultRenderer[] = "vulkan";
#endif
// A slider for a whole number.
struct SliderSpec {
  const char* key;
  const char* label;
  int fallback, least, most, step;
  const char* unit;  // after the number
  bool most_is_all = false;  // its right end is "All", 0 in the file
};
// How much of the course is loaded at once (src/course_scenery/course_scenery.cpp).
inline constexpr SliderSpec kSceneryDistanceSlider = {
    "scenery_draw_distance", "Scenery draw distance", 100, 100, 400, 50, "%"};
#if defined(ITC_ENHANCED_RENDERING)
// Linux's list: no Direct3D.
inline constexpr ChoiceSpec kLinuxRendererChoices[] = {
    {"vulkan", "Vulkan"}, {"vulkan-enhanced", "Vulkan Enhanced"}, {"vulkan-rt", "Vulkan RT"},
    {"vulkan-vr", "Vulkan VR"},
};
inline constexpr char kRayTracingRenderer[] = "vulkan-rt";
// The game's own graphics with an upscaler and ambient occlusion: of the ray tracing tab, the
// upscaling alone, and the ambient occlusion.
inline constexpr char kEnhancedRenderer[] = "vulkan-enhanced";
inline constexpr char kVrRenderer[] = "vulkan-vr";

// The ray tracing renderer's sliders are shown only with it.
// The defaults are the flags' own (src/native/rt_scene.cpp), and itc.toml's.
// The VR renderer's picture, each side in percent of what the headset asks for (src/vr/openxr.cpp).
// Read at start-up, so it's here and not on the renderer's panel.
inline constexpr SliderSpec kHeadsetScaleSlider = {
    "vr_scale", "Headset resolution", 100, 25, 300, 5, "%"};
// rt_car_reflections, rt_wing_mirrors: what the cars' paint and windows reflect, and their mirrors.
inline constexpr ChoiceSpec kCarReflectionChoices[] = {{"original", "Original"}, {"rt", "Ray traced"}};
// The faster, less exact ways: off unless asked for.
struct CheckSpec {
  const char* key;
  const char* label;
};
// The enhanced and ray tracing renderers', on their panel in the game too (and on the VR one's), changing at once: places measured from the
// camera (src/draws/camera_relative.h). On by default.
inline constexpr CheckSpec kPreciseCheck = {"precise_vertices", "Enhanced vertex precision"};
// The ray tracing renderer's, under it (src/gpu/vulkan-rt/rates.cpp). It needs the upscaler on.
inline constexpr CheckSpec kRateCheck = {"rt_vrs", "Variable rate shading (needs FSR on)"};
inline constexpr SliderSpec kRateSlider = {"rt_vrs_strength", "Shading strength", 100, 50, 1000, 50, "%"};
// The VR renderer's, on its panel in the game too: the steering wheel, which the game leaves out of the
// cockpit (on by default), and the garage's car around the cockpit's (src/vr/garage_cabin.h).
inline constexpr CheckSpec kSteeringWheelCheck = {"vr_steering_wheel", "Steering wheel"};
inline constexpr CheckSpec kFullInteriorCheck = {"vr_garage_interior", "Full car interior"};
inline constexpr CheckSpec kRayCheapChecks[] = {
    {"rt_random_lamp", "One random lamp per bounce"},
    {"rt_cheap_bounce", "Cheaper bounced light"},
    {"rt_cheap_reflections", "Cheaper light in road reflections"},
};
inline constexpr SliderSpec kRayCountSliders[] = {
    {"rt_bounces", "Light bounces", 1, 0, 8, 1, ""},
    {"rt_bounce_resolution", "Bounced light resolution", 100, 25, 100, 25, "%"},
    {"rt_around_rays", "Sky and bounced light, road", 1, 0, 64, 1, ""},
    {"rt_car_around_rays", "Sky and bounced light, cars", 2, 0, 64, 1, ""},
    {"rt_car_rays", "Car extra rays", 100, 25, 100, 25, "%"},
    {"rt_reflection_rays", "Road reflection rays", 1, 0, 64, 1, ""},
    {"rt_reflection_resolution", "Road reflection resolution", 100, 0, 100, 25, "%"},
    {"rt_lamp_limit", "Lamps checked for shadows", 0, 5, 35, 5, "", true},
    {"rt_light_distance", "Lamp distance from camera", 0, 50, 1050, 50, " m", true},
    {"rt_shadow_rays", "Soft shadows", 4, 1, 64, 1, ""},
    {"rt_distance", "Car reflection distance", 150, 25, 500, 25, " m"},
};
// The ray tracing and enhanced renderers' upscaler (docs/ray-tracing.md, step 17). Each side's share is of the
// window's.
inline constexpr ChoiceSpec kUpscalerChoices[] = {{"off", "Off"}, {"fsr", "AMD FSR 3.1"}};
inline constexpr ChoiceSpec kUpscalerQualityChoices[] = {
    {"native", "Native (100%, smoother edges only)"}, {"quality", "Quality (67%)"},
    {"balanced", "Balanced (59%)"}, {"performance", "Performance (50%)"},
    {"ultra_performance", "Ultra performance (33%)"},
};
inline constexpr CheckSpec kRayLookChecks[] = {
    {"rt_reflect_scenery", "Cars reflect scenery"},
};
// With either renderer's upscaler.
inline constexpr SliderSpec kSharpnessSlider = {"upscaler_sharpness", "Sharpening", 0, 0, 100, 5, "%"};
// The enhanced renderer's lights (docs/vulkan-enhanced.md): off, the game's own light and glows.
inline constexpr CheckSpec kLightingChecks[] = {
    {"lamp_light", "Enhanced dynamic lighting"},
    {"lamp_beams", "Street lamp cones"},
    {"headlight_beams", "Headlight cones"},
    {"car_screen_reflections", "Enhanced car reflections"},
};
inline constexpr SliderSpec kLightingSliders[] = {
    {"lamp_light_brightness", "Lamp brightness", 100, 0, 200, 5, "%"},
    {"headlight_brightness", "Headlight brightness", 100, 0, 300, 5, "%"},
    {"headlight_distance", "Headlight distance", 30, 20, 200, 5, " m"},
    {"headlight_width", "Headlight width", 100, 25, 300, 5, "%"},
    {"headlight_height", "Headlight height", 100, 25, 300, 5, "%"},
    {"tail_light_brightness", "Tail light brightness", 40, 0, 300, 5, "%"},
};
// The enhanced renderer's motion blur, with "motion_blur" on.
inline constexpr ChoiceSpec kMotionBlurChoices[] = {{"original", "Original"},
                                                    {"per_object", "Per-object"}};
// The launchers' one list for both settings, in the motion blur checkbox's place.
inline constexpr ChoiceSpec kMotionBlurModes[] = {
    {"off", "Off"}, {"original", "Original"}, {"per_object", "Per-object"}};
inline constexpr SliderSpec kMotionBlurSlider = {
    "motion_blur_strength", "Per-object strength", 100, 0, 200, 5, "%"};
// The enhanced renderer's ambient occlusion (docs/vulkan-enhanced.md), with "ao" to turn it on.
inline constexpr SliderSpec kOcclusionSliders[] = {
    {"ao_strength", "Strength", 100, 0, 200, 5, "%"},
    {"ao_radius", "Reach", 400, 25, 1000, 25, " cm"},
};
inline constexpr SliderSpec kRayLightSliders[] = {
    {"rt_bounce", "Bounced light", 100, 0, 300, 5, "%"},
    {"rt_ambient", "Sky and city light", 100, 0, 300, 5, "%"},
    {"rt_ambient_shadows", "Ambient shadow strength", 100, 0, 300, 5, "%"},
    {"rt_road_reflections", "Road reflectiveness", 100, 0, 300, 5, "%"},
    {"rt_glass_reflections", "Building glass reflectiveness", 100, 0, 300, 5, "%"},
    {"rt_lamp_brightness", "Street lamps", 100, 0, 300, 5, "%"},
    {"rt_tunnel_brightness", "Tunnel lamps", 100, 0, 300, 5, "%"},
    {"rt_sign_brightness", "Signs", 100, 0, 300, 5, "%"},
    {"rt_headlight_brightness", "Headlights", 100, 0, 300, 5, "%"},
    {"rt_headlight_distance", "Headlight distance", 30, 20, 200, 5, " m"},
    {"rt_brake_light_brightness", "Tail and brake lights", 40, 0, 300, 5, "%"},
    {"rt_neon_brightness", "Neon", 100, 0, 300, 5, "%"},
};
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

// Multiplayer's settings (src/multiplayer/available.cpp).
struct TextSpec {
  const char* key;
  const char* label;
  const char* hint;  // shown while it's empty
  int most;          // characters, plain ASCII only
};
inline constexpr TextSpec kServerText = {"multiplayer_server", "Server address",
                                         "host:port (21006 if left out)", 255};
inline constexpr TextSpec kPlayerNameText = {"player_name", "Player name", "up to 15 characters",
                                             15};
// player_flag: the flags the game has.
inline constexpr auto kPlayerFlagChoices = [] {
  std::array<ChoiceSpec, std::size(multiplayer::kPlayerFlags)> choices{};
  for (size_t i = 0; i < choices.size(); i++) {
    choices[i] = {multiplayer::kPlayerFlags[i].code, multiplayer::kPlayerFlags[i].name};
  }
  return choices;
}();
inline constexpr const char* kMultiplayerNote =
    "The main menu's Multiplayer needs a server and a name, and no mods enabled.";

}  // namespace launcher
