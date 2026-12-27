// How many times the game's size a target is drawn at, across and down. The two are the same but
// for what has the frame's shape (16:9 in the game's pixels) while --fill_screen fits the frame to a
// window of another one: the game's coordinates stay 1280x720 (docs/renderer.md, "Resolution").

#pragma once

#include <algorithm>
#include <format>
#include <string>

namespace native {

struct Scale {
  float x = 1.0f, y = 1.0f;
  bool operator==(const Scale&) const = default;
  // The scale of what keeps its shape: the pictures in the frame's middle 16:9.
  float Even() const { return std::min(x, y); }
  std::string Text() const { return x == y ? std::format("{}", x) : std::format("{} x {}", x, y); }
};

}  // namespace native
