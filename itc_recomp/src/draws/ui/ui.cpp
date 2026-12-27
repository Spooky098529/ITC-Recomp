// See ui.h.

#include "draws/ui/ui.h"

#include <bit>
#include <chrono>
#include <algorithm>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "base/flags.h"
#include "base/log.h"
#include "draws/draws.h"
#include "draws/draw_order.h"
#include "gpu/types.h"
#include "guest.h"
#include "render/state.h"
#include "schema/mode_tick.h"
#include "schema/ui_movies.h"
#include "schema/ui_movies_game.h"
#include "ui_movies/ui_movies.h"

ITC_FLAG_BOOL(scene_ui_draws_black, false, "ITC",
              "A debugging aid for the UI's draws (docs/archived_docs/shader-rework-step4-hud.md): their "
              "vertex colors made black (their alpha kept)");
ITC_FLAG_BOOL(filter_ui_sprites, true, "ITC",
              "the HUD's and menus' 2D quads sampled with linear filtering where the game asks "
              "for point (made for 1:1 pixels at 1280x720, blocky above it)");
ITC_FLAG_STRING(ui_sprite_filter, "bilinear", "ITC",
                "how the HUD's and menus' filtered 2D quads are drawn: bilinear (the game's), "
                "sharp_bilinear (each texel flat, its edges blended over one screen pixel: close "
                "to unfiltered, without the jagged edges) or bicubic (Catmull-Rom: sharper than "
                "bilinear when scaled up)");

ITC_FLAG_STRING(hud_position, "edges", "ITC",
                "Where the race's HUD goes in a window that isn't 16:9 (--fill_screen): edges, the window's "
                "edges, or center, where it is at 16:9, in the middle");
ITC_FLAG_BOOL(log_hud_layout, false, "ITC",
              "Log once every 5 seconds where every UI quad and text of a frame is, in the game's 1280x720");

namespace draws::ui {

namespace {

// The frame's vertices (one frame mesh at the hand-over) and the draws into
// them, by list.
std::vector<uint8_t> g_vertices;
struct Pending {
  uint32_t list;
  Draw draw;
};
std::vector<Pending> g_draws;

// The run open: our list for a render queue's bucket, while nothing else
// was added to the draw order (DrawOrder::Adds) since our last Add.
struct Run {
  bool open = false;
  uint32_t queue = 0, bucket = 0, list = 0;
  uint64_t sequence = 0;  // DrawOrder::Adds after our last Add
};
Run g_run;
// A list opened by the last AddQuad or AddText, its marker not yet handed.
std::optional<uint32_t> g_marker_list;

uint64_t Adds() { return DrawOrder::Get().Adds(); }

uint32_t ListFor(uint32_t queue, uint32_t bucket) {
  if (g_run.open && g_run.queue == queue && g_run.bucket == bucket &&
      Adds() == g_run.sequence) {
    return g_run.list;
  }
  g_run.open = true;
  g_run.queue = queue;
  g_run.bucket = bucket;
  g_run.list = OpenList(Target::kAny);
  g_run.sequence = ~Adds();  // not open again until NoteAdded
  g_marker_list = g_run.list;
  return g_run.list;
}

// The blend modes of a quad's +68 as the recorders set them
// (ui_movies/recording.cpp's kBlendModes: the 360's factors and ops, alpha
// as color: separate alpha is never on at the UI's draws).
struct Blend {
  bool on;
  uint32_t src, dst, op;
};
constexpr Blend kBlends[5] = {
    {true, 6, 7, 0},  // 0: src alpha, 1 - src alpha
    {true, 0, 4, 0},  // 1: the destination times the source color
    {true, 6, 1, 0},  // 2: added, times src alpha
    {true, 6, 1, 4},  // 3: taken away (reverse subtract), times src alpha
    {false, 1, 0, 0}, // 4: opaque (and no depth test, as every UI draw)
};

RenderState StateOf(uint32_t mode) {
  RenderState s;
  s.cull = uint8_t(gpu::CullMode::kNone);  // render state 56 = 0
  s.front_clockwise = 0;
  s.z_enable = s.z_write = 0;  // depth off at every UI draw (logged)
  const Blend& b = kBlends[mode < 5 ? mode : 0];
  s.blend = b.on;
  if (b.on) {
    s.src_color = s.src_alpha = uint8_t(render::BlendFactor(b.src));
    s.dst_color = s.dst_alpha = uint8_t(render::BlendFactor(b.dst));
    s.color_op = s.alpha_op = uint8_t(render::BlendOp(b.op));
  }
  return s;
}

// A texture on stage 0 as the UI's draws find it: its filters as set
// (point 0, linear 1), no mip levels (mip filter none), clamped in u and v
// (the stage's state at every UI draw, logged).
Texture StageTexture(uint32_t object, uint32_t filter) {
  Texture t;
  t.kind = TextureKind::kGameTexture;
  t.value = object;
  t.min_filter = t.mag_filter = filter;
  t.mip_filter = 2;
  t.address_u = t.address_v = 2;
  t.address_w = 0;
  return t;
}

bool SameTexture(const Texture& a, const Texture& b) {
  return a.kind == b.kind && a.value == b.value && a.min_filter == b.min_filter &&
         a.mag_filter == b.mag_filter && a.mip_filter == b.mip_filter &&
         a.address_u == b.address_u && a.address_v == b.address_v && a.address_w == b.address_w;
}

// The textured program for a linearly sampled quad: --ui_sprite_filter's.
uint32_t FilteredVariant() {
  static const uint32_t variant = [] {
    const std::string& name = ITC_FLAG(ui_sprite_filter);
    return name == "sharp_bilinear" ? kTexturedSharp
           : name == "bicubic"      ? kTexturedBicubic
                                    : kTextured;
  }();
  return variant;
}

// Draws `count` vertices from the frame's `first` into `list`: onto its last
// draw when that ends where these start and draws the same.
void Put(uint32_t list, const Draw& d, uint32_t first, uint32_t count) {
  if (!g_draws.empty()) {
    Pending& last = g_draws.back();
    if (last.list == list && last.draw.variant == d.variant &&
        uint32_t(last.draw.base_vertex) + last.draw.vertex_count == first &&
        last.draw.state == d.state && last.draw.scissor == d.scissor &&
        last.draw.centered == d.centered && last.draw.side_x == d.side_x &&
        last.draw.side_y == d.side_y &&
#if defined(ITC_ENHANCED_RENDERING)
        last.draw.hud == d.hud && last.draw.whole_screen == d.whole_screen &&
#endif
        SameTexture(last.draw.textures[0], d.textures[0])) {
      last.draw.vertex_count += count;
      return;
    }
  }
  Draw draw = d;
  draw.base_vertex = int32_t(first);
  draw.vertex_count = count;
  g_draws.push_back({list, draw});
}

uint32_t VertexCount() { return uint32_t(g_vertices.size() / vertex::kStride); }

// A clip rectangle (left, top, right, bottom) as a scissor; false when it
// holds no pixel (the replay draws nothing then).
// The edges are signed 16-bit (the Course In screen's time zone list is
// clipped from x = -144): past the screen's left or top edge, the scissor
// starts at 0.
bool ScissorOf(uint32_t left_bits, uint32_t top_bits, uint32_t right_bits, uint32_t bottom_bits,
               Scissor& s) {
  const int32_t left = std::max<int32_t>(int16_t(left_bits), 0);
  const int32_t top = std::max<int32_t>(int16_t(top_bits), 0);
  const int32_t right = int16_t(right_bits);
  const int32_t bottom = int16_t(bottom_bits);
  if (right <= left || bottom <= top) {
    return false;
  }
  s = {uint16_t(left), uint16_t(top), uint16_t(right - left), uint16_t(bottom - top)};
  return true;
}

#if defined(ITC_ENHANCED_RENDERING)
bool g_hud = false;  // HudScope
#endif

Draw NewDraw(uint32_t variant, uint32_t mode) {
  Draw d;
#if defined(ITC_ENHANCED_RENDERING)
  d.hud = g_hud;
#endif
  d.program = Program::kUi;
  d.centered = true;
  d.variant = variant;
  d.state = StateOf(mode);
  d.topology = uint8_t(gpu::Topology::kTriangleList);
  return d;
}

// A strip's vertices (the drawer's vertex, 24 bytes) to the frame's as a
// triangle list, drawn into `list` with `d`.
struct V {
  float x, y, z;
  uint32_t color;
  float u, v;
};
static_assert(sizeof(V) == vertex::kStride);

struct Box {
  float left = 1e9f, top = 1e9f, right = -1e9f, bottom = -1e9f;
};
Box BoxOf(const uint8_t* vertices, size_t count) {
  Box b;
  for (size_t i = 0; i < count; i++) {
    float at[2];
    std::memcpy(at, vertices + i * vertex::kStride, sizeof(at));
    b.left = std::min(b.left, at[0]);
    b.right = std::max(b.right, at[0]);
    b.top = std::min(b.top, at[1]);
    b.bottom = std::max(b.bottom, at[1]);
  }
  return b;
}

// EdgeScope: the edges a piece of the HUD goes to, by its place (--log_hud_layout shows them). Left:
// the map, the place's name and the player's bar, all left of 420. Right: the speed, the gear, the
// rev counter and what's beside them, and the rival's bar, all right of 750; but the road signs
// (three across, 320 to 980, at 170 to 275) stay in the middle, as the mirror does. The bars, the
// map, the mirror and the signs are at the top, the gauges at the bottom.
bool g_edges = false;
void SetSide(Draw& d, const uint8_t* vertices, size_t count) {
  static const bool to_edges = ITC_FLAG(hud_position) != "center";
  if (!g_edges || !to_edges || !d.centered) {
    return;
  }
  const Box b = BoxOf(vertices, count);
  const bool sign = b.top >= 170.0f && b.bottom <= 275.0f && b.left >= 300.0f && b.right <= 980.0f;
  d.side_x = sign ? 0 : b.right <= 420.0f ? -1 : b.left >= 750.0f ? 1 : 0;
  d.side_y = b.bottom <= 440.0f ? -1 : b.top >= 460.0f ? 1 : 0;
}

// A quad's place: a plain one over the whole screen covers all of the window.
void PlaceQuad(Draw& d, const V* strip, uint32_t n) {
  const uint8_t* vertices = reinterpret_cast<const uint8_t*>(strip);
  const Box b = BoxOf(vertices, n);
  d.centered = d.textures[0].value || b.left > 0.0f || b.top > 0.0f ||
               b.right < float(kScreenWidth) || b.bottom < float(kScreenHeight);
  SetSide(d, vertices, n);
}

// --log_hud_layout: a piece of this frame's UI.
bool g_log_layout = false;
void LogPiece(const char* what, const uint8_t* vertices, size_t count, const Draw& d) {
  const Box b = BoxOf(vertices, count);
  uint32_t color = 0;
  std::memcpy(&color, vertices + vertex::kColor, sizeof(color));
  ITC_LOG_INFO("hud layout: {} {:.0f},{:.0f}-{:.0f},{:.0f} texture {:08X} color {:08X}", what,
               b.left, b.top, b.right, b.bottom, d.textures[0].value, color);
}

void PutStrip(uint32_t list, const Draw& d, V* strip, uint32_t n) {
  if (n < 3) {
    return;
  }
  if (ITC_FLAG(scene_ui_draws_black)) [[unlikely]] {
    for (uint32_t i = 0; i < n; i++) {
      strip[i].color &= 0xFF000000u;
    }
  }
  if (g_log_layout) [[unlikely]] {
    LogPiece("quad", reinterpret_cast<const uint8_t*>(strip), n, d);
  }
  const uint32_t first = VertexCount();
  const size_t at = g_vertices.size();
  g_vertices.resize(at + size_t(n - 2) * 3 * vertex::kStride);
  uint8_t* out = g_vertices.data() + at;
  for (uint32_t i = 0; i + 2 < n; i++) {
    for (uint32_t k = 0; k < 3; k++, out += vertex::kStride) {
      std::memcpy(out, &strip[i + k], vertex::kStride);
    }
  }
  Put(list, d, first, (n - 2) * 3);
}

uint32_t g_unknown_modes_logged = 0;

// The screen block (made with the first draws).
uint32_t g_screen_block = 0;
uint32_t ScreenBlock() {
  if (!g_screen_block) {
    g_screen_block = NewBlock();
    const float slots[4 * screen::kSlots] = {2.0f / float(kScreenWidth),
                                             2.0f / float(kScreenHeight), 0.0f, 0.0f};
    UpdateBlock(g_screen_block, slots, sizeof(slots), false);
  }
  return g_screen_block;
}

}  // namespace

EdgeScope::EdgeScope() { g_edges = true; }
EdgeScope::~EdgeScope() { g_edges = false; }
#if defined(ITC_ENHANCED_RENDERING)
HudScope::HudScope() { g_hud = true; }
HudScope::~HudScope() { g_hud = false; }
#endif

void AddQuad(uint32_t queue, uint32_t bucket, uint32_t quad) {
  const schema::UiMovieQuad q(quad);
  const uint32_t mode = q.blend_mode();
  const uint32_t count = q.vertex_count();
  const uint32_t texture = q.texture();
  const uint32_t list = ListFor(queue, bucket);
  if (mode >= 5 && g_unknown_modes_logged++ < 5) {
    // No blend states recorded: the replay keeps the last draw's.
    ITC_LOG_WARN("draws::ui: a quad of blend mode {} (none recorded), drawn as mode 0", mode);
  }
  Draw d = NewDraw(texture ? kTextured : kColored, mode);
  if (q.clipped() != 0 && !ScissorOf(q.clip_0(), q.clip_1(), q.clip_2(), q.clip_3(), d.scissor)) {
    return;
  }
  if (texture) {
    // --filter_ui_sprites: point-sampled quads sampled linearly too.
    const bool linear = q.texture_stage() != 0 || ITC_FLAG(filter_ui_sprites);
    d.textures[0] = StageTexture(texture, linear ? 1 : 0);
    if (linear) {
      d.variant = FilteredVariant();
    }
  }
  if (count < 3) {
    return;
  }
  // The strip's vertices as the recorder copies them (the color's bytes from
  // the quad's +92, the texture coordinates only when textured), then its
  // triangles as a list.
  V strip[16];
  const uint32_t n = count < 16 ? count : 16;
  const uint32_t positions = q.positions();
  const uint32_t colors = q.colors();
  const uint32_t coords = texture ? q.coords() : 0;
  // Each array in plain memory (as it is in play): translated once, the
  // positions' three floats swapped by one 16-byte load (its fourth word
  // lands in the color, written after), the color's low bytes and the
  // texture coordinates read from the pointers, the same bits as the views'
  // LoadU32s below.
  const uint8_t* pp = guest::PlainRange(positions, 16 * n);
  const uint8_t* pc = guest::PlainRange(colors, 16 * n);
  const uint8_t* pt = texture ? guest::PlainRange(coords, 16 * (n - 1) + 8) : nullptr;
  if (pp && pc && (!texture || pt)) [[likely]] {
    for (uint32_t i = 0; i < n; i++) {
      V& v = strip[i];
      const uint8_t* p = pp + 16 * size_t(i);
#if defined(__SSE2__)
      _mm_storeu_si128(reinterpret_cast<__m128i*>(&v.x),
                       guest::SwapVector(_mm_loadu_si128(reinterpret_cast<const __m128i*>(p))));
#elif defined(__aarch64__)
      vst1q_u8(reinterpret_cast<uint8_t*>(&v.x), vrev32q_u8(vld1q_u8(p)));
#else
      uint32_t w[3];
      std::memcpy(w, p, 12);
      v.x = std::bit_cast<float>(__builtin_bswap32(w[0]));
      v.y = std::bit_cast<float>(__builtin_bswap32(w[1]));
      v.z = std::bit_cast<float>(__builtin_bswap32(w[2]));
#endif
      const uint8_t* c = pc + 16 * size_t(i);
      v.color = (uint32_t(c[15]) << 24) | (uint32_t(c[3]) << 16) | (uint32_t(c[7]) << 8) | c[11];
      v.u = v.v = 0.0f;
      if (texture) {
        uint32_t uv[2];
        std::memcpy(uv, pt + 16 * size_t(i), 8);
        v.u = std::bit_cast<float>(__builtin_bswap32(uv[0]));
        v.v = std::bit_cast<float>(__builtin_bswap32(uv[1]));
      }
    }
    PlaceQuad(d, strip, n);
    PutStrip(list, d, strip, n);
    return;
  }
  for (uint32_t i = 0; i < n; i++) {
    const schema::UiMovieQuadPosition position(positions + 16 * i);
    const schema::UiMovieQuadColor color(colors + 16 * i);
    V& v = strip[i];
    v.x = position.x();
    v.y = position.y();
    v.z = position.z();
    v.color = (uint32_t(color.alpha()) << 24) | (uint32_t(color.red_low()) << 16) |
              (uint32_t(color.green_low()) << 8) | color.blue_low();
    v.u = v.v = 0.0f;
    if (texture) {
      const schema::UiMovieQuadCoord uv(coords + 16 * i);
      v.u = uv.u();
      v.v = uv.v();
    }
  }
  PlaceQuad(d, strip, n);
  PutStrip(list, d, strip, n);
}

void AddColorRect(uint32_t queue, uint32_t bucket, uint32_t rect_address) {
  const schema::ColorRect rect(rect_address);
  const uint32_t list = ListFor(queue, bucket);
  // ColorRect::RecordFlat's chunk: cull mode 6 and alpha test off (no culling
  // here: the strip faces the screen, so both draw it), blended or opaque by
  // the alpha, the drawer's strip with vertex shader 1 and pixel shader 0.
  Draw d = NewDraw(kColored, rect.alpha() > 0 ? 0 : 4);
  const float z = std::bit_cast<float>(schema::ModeTickGlobals::float_one());
  const int32_t x = rect.x();
  const int32_t y = rect.y();
  const int32_t right = int32_t(rect.width() + uint32_t(x));
  const int32_t bottom = int32_t(rect.height() + uint32_t(y));
  d.centered = !(x <= 0 && y <= 0 && right >= 1280 && bottom >= 720);
#if defined(ITC_ENHANCED_RENDERING)
  d.whole_screen = x <= 0 && y <= 0 && right >= 1280 && bottom >= 720;
#endif
  const uint32_t color = (uint32_t(rect.alpha()) << 24) | (uint32_t(rect.red_byte()) << 16) |
                         (uint32_t(rect.green_byte()) << 8) | rect.blue_byte();
  V strip[4] = {{float(x), float(y), z, color, 0.0f, 0.0f},
                {float(right), float(y), z, color, 0.0f, 0.0f},
                {float(x), float(bottom), z, color, 0.0f, 0.0f},
                {float(right), float(bottom), z, color, 0.0f, 0.0f}};
  PutStrip(list, d, strip, 4);
}

void AddText(uint32_t queue, uint32_t bucket, uint32_t texture, const uint32_t counts[4],
             std::span<const uint8_t> vertices, const uint16_t clip[4]) {
  const uint32_t list = ListFor(queue, bucket);
  Scissor scissor;
  if ((clip[0] | clip[1] | clip[2] | clip[3]) != 0 &&
      !ScissorOf(clip[0], clip[1], clip[2], clip[3], scissor)) {
    return;
  }
  size_t from = 0;
  for (uint32_t c = 0; c < 4; c++) {
    const size_t bytes = size_t(counts[c]) * vertex::kStride;
    if (!counts[c] || from + bytes > vertices.size()) {
      from += bytes;
      continue;
    }
    // Font::DrawPass's state: blended (src alpha, 1 - src alpha), no
    // culling, the page linear with no mip levels.
    Draw d = NewDraw(kFont + c, 0);
    d.scissor = scissor;
    SetSide(d, vertices.data() + from, counts[c]);
    d.textures[0] = StageTexture(texture, 1);
    if (g_log_layout) [[unlikely]] {
      LogPiece("text", vertices.data() + from, counts[c], d);
    }
    const uint32_t first = VertexCount();
    g_vertices.insert(g_vertices.end(), vertices.begin() + from, vertices.begin() + from + bytes);
    if (ITC_FLAG(scene_ui_draws_black)) [[unlikely]] {
      for (size_t at = g_vertices.size() - bytes + vertex::kColor; at < g_vertices.size();
           at += vertex::kStride) {
        g_vertices[at] = g_vertices[at + 1] = g_vertices[at + 2] = 0;  // B, G, R
      }
    }
    Put(list, d, first, counts[c]);
    from += bytes;
  }
}

std::optional<uint32_t> MarkerFor() {
  if (!g_marker_list) {
    return std::nullopt;
  }
  const uint32_t our_list = *g_marker_list;
  g_marker_list.reset();
  return NewChunk({our_list});
}

void NoteAdded(uint32_t queue) {
  if (g_run.open && g_run.queue == queue) {
    g_run.sequence = Adds();
  }
}

void HandOver() {
  g_run.open = false;
  g_marker_list.reset();
  if (ITC_FLAG(log_hud_layout)) [[unlikely]] {
    static auto last = std::chrono::steady_clock::now();
    g_log_layout = std::chrono::steady_clock::now() - last > std::chrono::seconds(5);
    if (g_log_layout) {
      last = std::chrono::steady_clock::now();
      ITC_LOG_INFO("hud layout: a frame");
    }
  }
  if (!g_draws.empty() && !g_vertices.empty()) {
    const uint32_t mesh = FrameMesh(g_vertices, vertex::kStride);
    const uint32_t block = ScreenBlock();
    for (Pending& p : g_draws) {
      p.draw.mesh = mesh;
      p.draw.blocks[0] = block;
      Add(p.list, p.draw);
    }
  }
  g_draws.clear();
  g_vertices.clear();
}

}  // namespace draws::ui
