// What the display tells the game: the answers the kernel's video functions
// (Vd*) gave, now ours. The values are the ones the SDK answered with
// (rexglue-sdk/src/kernel/xboxkrnl/xboxkrnl_video.cpp). See B3 in
// docs/archived_docs/rexglue-removal.md.

#pragma once

#include <atomic>
#include <cstdint>

namespace display {

// The display mode's size (VdQueryVideoMode): the game's own resolution,
// what the SDK answered with its video_mode_* settings at their defaults.
// Our --width and --height don't change it: every pass is drawn scaled.
constexpr uint32_t kWidth = 1280;
constexpr uint32_t kHeight = 720;

// How much wider than 16:9 the frame is shown (--fill_screen: 1.33 at 21:9, 0.75 at 4:3; 1 without
// it). The game's coordinates stay 1280x720 whatever size it's drawn at; the renderer scales them by
// more across than down (or less), and the main camera's projection makes up for that.
// Set by the renderer as it starts.
inline std::atomic<float> g_frame_stretch{1.0f};

// Whether the display is widescreen (XGetVideoMode's is_widescreen, as the
// SDK worked it out from the size).
constexpr bool kWidescreen = kWidth * 3 >= kHeight * 4;

// The display's gamma (VdGetCurrentDisplayGamma): its type (1 sRGB, 2
// BT.709, 3 a power; anything else is taken as BT.709 by the game's ramp
// functions) and, for type 3, the power.
struct Gamma {
  uint32_t type;
  float power;
};

constexpr Gamma kGamma{2, float(2.22222233)};

}  // namespace display
