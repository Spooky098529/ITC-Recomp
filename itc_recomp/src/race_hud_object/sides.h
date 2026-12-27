// Where each part of the race's HUD goes when the frame isn't 16:9 (--hud_position=edges,
// docs/renderer.md "Filling the screen"): the window's edge by the part's node in its UI movie.

#pragma once

#include <cstdint>
#include <span>

#include "draws/ui/ui.h"

namespace race_hud_object {

// A node of a movie's scene and its side; the nodes inside a group have the group's unless they
// have their own.
struct NodeSide {
  uint32_t node;
  draws::ui::Side side;
};

// The sides of the HUD movie whose live scene is `scene`; empty for any other movie.
std::span<const NodeSide> SidesOf(uint32_t scene);

}  // namespace race_hud_object
