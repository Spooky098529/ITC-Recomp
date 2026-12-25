// The mods' options over the game: a Dear ImGui window hotkeys.mod_options (F2)
// opens and closes, with a section a mod. Apart from the enhanced renderers' own
// panel (F1): this one is part of the frame, drawn the same way by every backend
// (native/overlay_draw.h). It's used with the mouse; the keyboard is its own only
// while a number is typed in it, and the pad stays the game's.
//
// Threads: SDL's gives it the mouse and keys, the game's main thread makes the window
// between ticks (so a mod's values never change in the middle of one), and the
// render thread draws the last one made.

#pragma once

#include <cstdint>
#include <memory>
#include <vector>

namespace mods {
struct Mod;
}

namespace mods::overlay {

// What there is to draw, in the frame's pixels: triangles of draws/ui/ui.h's
// vertices, all with the one texture.
struct Picture {
  struct Vertex {
    float x, y, z;
    uint32_t color;  // a D3DCOLOR
    float u, v;
  };
  struct Run {
    uint32_t first_index, index_count;
    int32_t left, top, right, bottom;  // clipped to these
  };
  std::vector<Vertex> vertices;
  std::vector<uint16_t> indices;
  std::vector<Run> runs;
  uint32_t width = 0, height = 0;  // the frame's size it was made for
};
// The texture (R, G, B, A bytes): the same from the first picture on.
struct Texture {
  std::vector<uint8_t> texels;
  uint32_t width = 0, height = 0;
};

// Start-up: a loaded mod (kept for good).
void AddMod(Mod* mod);
// Any thread: whether there's a mod loaded, so a window to open.
bool Available();
// SDL's thread: opens or closes it.
void Toggle();
// Any thread: whether the player is typing in it, so the keys aren't the game's.
bool Typing();

// The main thread, once a pass, between ticks.
void Update();

// The render thread: the picture to draw over the frame, null for none.
std::shared_ptr<const Picture> Shown();
const Texture& FontTexture();  // (once there's been a picture)
// The size of the frame it's drawn over.
void SetFrameSize(uint32_t width, uint32_t height);

}  // namespace mods::overlay
