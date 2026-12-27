// UI through our renderer (docs/archived_docs/shader-rework.md, steps 4 and 5;
// docs/archived_docs/shader-rework-step4-hud.md): the HUD's and UI movies' quads (the quad
// recorders' callers: pictures and primitives, the mirror quad, the rival
// logo), the font's glyphs (Font::DrawPass) and the screen fades' color
// rectangles (ColorRect::RecordFlat) drawn by our own programs, our lists'
// marker chunks handed to the render queue.
//
// This system's slot: its game thread code lives in draws/ui/ (any .cpp
// there is built: CMakeLists.txt's glob), its shaders in
// native/glsl/scene/ui/ (listed by native/glsl/scene/systems/ui.py,
// compiled by compile_scene.py into native/generated_scene_ui*.h), its
// programs described on the render thread by native/scene/ui.cpp. Its
// draws name draws::Program::kUi and their program in Draw::variant.
//
// How it draws: the recorders (hooks/ui_movies.cpp's quad recorder,
// hooks/strings_and_font.cpp's DrawPass, hooks/mode_tick.cpp's color
// rectangle) hand their vertices here instead of recording a chunk; each run of them in one render queue bucket becomes
// one list of ours, its marker a chunk of its own handed to the render queue
// at that bucket and key where the first of them would have gone (the
// replay reaches it in the queue's order). The vertices are the game's,
// built on the CPU every frame in the 1280x720 screen's pixels: one frame
// mesh a packet. One block, the screen's (its size), bound as block 0.

#pragma once

#include <cstdint>
#include <optional>
#include <span>

namespace draws::ui {

// --- the contract (native/glsl/scene/systems/ui.py reads it) ---

// The screen the vertices are in (pixels; the game's 1280x720 frame).
constexpr uint32_t kScreenWidth = 1280, kScreenHeight = 720;

// Block 0, the screen (16 bytes, made once): xy 2 / kScreenWidth and
// 2 / kScreenHeight, z the pixels' offset (0.5: the game's UI shaders take
// half a pixel off positions), w 0.
namespace screen {
constexpr uint32_t kSlots = 1;
constexpr uint32_t kScaleOffset = 0;
}  // namespace screen

// The vertex (24 bytes, the game's own UI vertex): position (pixels, and z),
// the color as a D3DCOLOR word (ARGB: memory bytes B, G, R, A), the texture
// coordinates.
namespace vertex {
constexpr uint32_t kStride = 24;
constexpr uint32_t kPosition = 0;  // float3, location 0
constexpr uint32_t kColor = 12;    // 4 x unorm8 (B, G, R, A), location 1
constexpr uint32_t kUv = 16;       // float2, location 2
}  // namespace vertex

// The programs (Draw::variant).
enum Variant : uint32_t {
  kColored = 0,   // the vertex color (the drawer's pixel shader 0)
  kTextured = 1,  // the texture times the vertex color (pixel shader 2)
  // The font: the vertex color, its alpha times one channel of the font's
  // texture (its four pages packed in the channels): kFont + the channel.
  kFont = 2,
  // kTextured drawn with --ui_sprite_filter's sharp_bilinear or bicubic.
  kTexturedSharp = 6,
  kTexturedBicubic = 7,
  kVariantCount = 8,
};

// --- game thread ---

// The quad recorder's vertices: `quad` (a schema::UiMovieQuad) drawn as the
// replay would draw its chunk (its strip as triangles, its texture, filter,
// blend mode and clip). Its list: the run open for (`queue`, `bucket`) when
// nothing else was added to the queue since, else a new one whose marker
// the caller hands to the queue (MarkerFor gives it).
void AddQuad(uint32_t queue, uint32_t bucket, uint32_t quad);
// The font's vertices of one pass: `vertices` (24 bytes each, host order,
// channel c's from `counts[c]`... in order) drawn with the font texture
// `texture`, its channels' runs as Font::DrawPass's DrawPrimitiveUP calls,
// clipped to `clip` (left, top, right, bottom; all 0: not clipped).
void AddText(uint32_t queue, uint32_t bucket, uint32_t texture, const uint32_t counts[4],
             std::span<const uint8_t> vertices, const uint16_t clip[4]);

// A color rectangle (a schema::ColorRect: ColorRect::RecordFlat's, the
// screen fades') drawn as the replay drew its chunk: the drawer's untextured
// strip of four corners at z 1.0 in the rectangle's color, blended (src
// alpha, 1 - src alpha) when its alpha is above 0, else opaque.
void AddColorRect(uint32_t queue, uint32_t bucket, uint32_t rect);

// After AddQuad, AddText or AddColorRect: the chunk to hand to the render queue at its
// bucket (key 0), a chunk of ours holding only the list, when a new list
// was opened; none when the draws went into
// the run already open. Then MarkerHanded once it's in the queue.
std::optional<uint32_t> MarkerFor();
// The marker (or one of the replay's chunks this system hands on, as the
// clip and state resets) added to `queue`: the run stays open while the
// draw order has nothing added since (DrawOrder::Adds).
void NoteAdded(uint32_t queue);

#if defined(ITC_ENHANCED_RENDERING)
// While one lives, what's added is the race's HUD (Draw::hud), which the VR renderer can leave out.
struct HudScope {
  HudScope();
  ~HudScope();
};
#endif
// The window's edge a part of the screen goes to when the frame isn't 16:9: -1 left or top, 1
// right or bottom, 0 the middle.
struct Side {
  int8_t x = 0, y = 0;
};
// While one lives, the SideScopes count (--hud_position=edges): the race's HUD.
struct EdgeScope {
  EdgeScope();
  ~EdgeScope();
};
bool ToEdges();
// While one lives inside an EdgeScope, what's added goes to `side`.
struct SideScope {
  explicit SideScope(Side side);
  ~SideScope();
  Side before;
};
Side CurrentSide();

// At the frame's hand-over (draws::HandOver, main thread), before the
// packet goes: the frame's vertices made into one frame mesh, the lists'
// draws added.
void HandOver();

}  // namespace draws::ui
