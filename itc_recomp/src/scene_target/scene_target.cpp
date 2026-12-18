// The scene target's passes (scene_target.h,
// docs/functions/scene-target.md): step for step as the recompiled
// functions, the command list as plain C++ (src/command_list/), the guest
// calls through the adapter's callbacks.

#include "scene_target/scene_target.h"

#include "guest.h"

#include "base/log.h"
#include "command_list/command_list.h"
#include "draws/frame/frame.h"
#include "draws/post/post.h"
#include "schema/app_start_up.h"
#include "schema/command_list.h"
#include "schema/scene_target.h"

#include <algorithm>
#include <bit>
#include <initializer_list>

namespace scene_target {

namespace {

using G = schema::SceneTargetGlobals;
using Rect = schema::TexturedRect;
using Surface = schema::View;  // the surfaces' addresses only

uint32_t Load(uint32_t address) { return guest::LoadU32(address); }
void Store(uint32_t address, uint32_t value) {
  guest::StoreU32(address, value);
}
// std: the high word, then the low.
void Store64(uint32_t address, uint64_t value) {
  Store(address, uint32_t(value >> 32));
  Store(address + 4, uint32_t(value));
}

// Whether the list has room for `slots` more (a record inside a chunk
// already open: only the room).
bool Room(uint32_t list_address, uint64_t slots) {
  const schema::CommandList list(list_address);
  return uint64_t(list.used()) + slots < list.capacity();
}
// Whether a record opening its own chunk may go on: no chunk open (on this
// list or another), and room for `slots`.
bool Ready(uint32_t list, uint64_t slots) {
  return schema::CommandList(list).chunk_open() == 0 &&
         schema::CommandListGlobals::open_chunks() == 0 && Room(list, slots);
}

// --- The passes' ops (draws/frame/frame.h): what the chunks set, as pass
// lists of ours; nothing but markers is recorded into the list ---

// Render targets 0-3 all the scene target's color surface, then its depth
// surface (the 1024 x 576 pair, or with `tile` the tile-sized pair).
void Targets(draws::frame::Chain& chain, uint32_t scene_address, bool tile) {
  const schema::SceneTarget scene(scene_address);
  const uint32_t color =
      tile ? scene.tile_color<Surface>().address : scene.color<Surface>().address;
  for (uint32_t target = 0; target < 4; target++) {
    chain.RenderTarget(target, color);
  }
  chain.DepthTarget(tile ? scene.tile_depth<Surface>().address : scene.depth<Surface>().address);
}

}  // namespace

// The targets inside a chunk open on `list` (Glow::Record's): ops of its
// pending chain (draws/frame/frame.h), its marker put in by the chunk's
// next draw or end. Declined where the original's 7 slots wouldn't fit;
// answers the list (r3, which no caller reads).
std::optional<uint32_t> RecordTargets(uint32_t scene, uint32_t list) {
  ITC_NATIVE_RUNNING("sub_8209AE48 SceneTarget::RecordTargets");
  if (!Room(list, 7)) {
    return std::nullopt;
  }
  Targets(draws::frame::Pending(), scene, false);
  return list;
}

std::optional<uint32_t> RecordTileTargets(uint32_t scene, uint32_t list) {
  ITC_NATIVE_RUNNING("sub_8209AF40 SceneTarget::RecordTileTargets");
  if (!Room(list, 7)) {
    return std::nullopt;
  }
  Targets(draws::frame::Pending(), scene, true);
  return list;
}

std::optional<uint32_t> RecordBoundTargets(uint32_t list) {
  ITC_NATIVE_RUNNING("sub_8209B058 SceneTarget::RecordBoundTargets");
  return RecordTargets(G::scene_target<schema::View>().address, list);
}

std::optional<uint32_t> TexturedRectRecordFlat(uint32_t rect_address,
                                               uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_8217AA98 TexturedRect::RecordFlat");
  const Rect rect(rect_address);
  const uint32_t list = G::rect_list();
  // The header, the texture (2), the render states (6), the samplers (3),
  // 13 and its item, 5, the vertices (6), 15, a slot left as it is and 36.
  if (!Ready(list, 24)) {
    return std::nullopt;
  }
  // Drawn by our renderer (draws/post/post.h); the render and sampler
  // states the chunk set (the replay's later draws inherit them) pass lists
  // around it; the markers in a chunk of their own.
  const bool blend = rect.blend() != 0;

  // 1.0 four times in the frame (never read), as the original's loop.
  const float one = G::one();
  for (uint32_t i = 0; i < 4; i++) {
    guest::StoreFloat(frame + 124 + 16 * i, one);
  }
  const uint32_t x = uint32_t(rect.x()), y = uint32_t(rect.y());
  const int64_t left = int32_t(x), top = int32_t(y);
  const int64_t right = int32_t(x + rect.width());
  const int64_t bottom = int32_t(y + rect.height());
  // The integers' conversions, through the frame as the original's.
  Store64(frame + 80, uint64_t(left));
  Store64(frame + 88, uint64_t(top));
  Store64(frame + 96, uint64_t(right));
  Store64(frame + 104, uint64_t(bottom));
  const float fx[2] = {float(double(left)), float(double(right))};
  const float fy[2] = {float(double(top)), float(double(bottom))};
  // Texture coordinates copied as floats (lfs, stfs).
  auto coordinate = [](float value) { return float(double(value)); };
  {
    // The drawer's [triangle strip, VS 1, PS 2] over the rectangle: its
    // first three corners as a rectangle list's, white, z 1; the viewport
    // transform off for it as the drawer's draw sets it (render state 304),
    // the sampler as the chunk sets it (linear; the mip filter and address
    // modes as the frame leaves them: none, clamped).
    float corners[3][10] = {};
    for (uint32_t corner = 0; corner < 3; corner++) {
      const uint32_t right_side = corner & 1, bottom_side = corner >> 1;
      float* v = corners[corner];
      v[0] = fx[right_side];
      v[1] = fy[bottom_side];
      v[2] = one;
      v[3] = 1.0f;
      v[4] = v[5] = v[6] = v[7] = 1.0f;  // 0xFFFFFFFF
      v[8] = coordinate(right_side ? rect.u1() : rect.u0());
      v[9] = coordinate(bottom_side ? rect.v1() : rect.v0());
    }
    draws::post::Quad q;
    q.kind = draws::post::RectKind();
    q.corners = reinterpret_cast<const uint8_t*>(corners);
    q.state = draws::post::StateFrom(blend, blend ? 0x07060706u : 0x00010001u);
    q.texture_count = 1;
    q.textures[0] = draws::post::GameTexture(rect.texture(), 1, 1, 2);
    const uint32_t ours_list = draws::post::OpenList();
    draws::post::Add(ours_list, 0, q);
    // The chunk's states before the draw (cull 6, alpha test off, the
    // blend, sampler 0 linear, the viewport transform off: our draw's
    // positions are the target's pixels, read at its marker), and the
    // viewport transform back on after it.
    draws::frame::Chain before;
    before.RenderStates({{56, 6},
                         {96, 0},
                         {60, blend ? 1u : 0u},
                         {72, blend ? 6u : 1u},
                         {76, blend ? 7u : 0u}});
    before.SamplerState(0, 20, 1);
    before.SamplerState(0, 16, 1);
    before.RenderState(304, 0);
    draws::frame::Chain after;
    after.RenderState(304, 1);
    return draws::frame::Markers(list, {before.list(), ours_list, after.list()});
  }
}

namespace {

// The clear: render target 0, Z and stencil (49), black (0xFF000000), Z
// `zero` (its bits), stencil 0.
void Clear(draws::frame::Chain& chain, uint32_t zero) {
  chain.Clear(49, 0xFF000000u, std::bit_cast<float>(zero), 0);
}

// The render targets and depth back from the saved set (mask 143).
void RestoreTargets(draws::frame::Chain& chain) { chain.RestoreTargets(143); }

// Render state 40 (Z enable) off.
void ZOff(draws::frame::Chain& chain) { chain.RenderState(40, 0); }

// The resolve into the texture `texture`, flags 0, level and slice 0, clear
// Z `zero`, stencil 0 (the clear color and parameters not passed); with
// `rect`, of the rectangle 0, 0 to 1024, 576.
void Resolve(draws::frame::Chain& chain, bool rect, uint32_t texture, uint32_t zero) {
  const float no_color[4] = {};
  if (rect) {
    const int32_t r[4] = {0, 0, 1024, 576};
    chain.ResolveRect(0, r, texture, false, no_color, std::bit_cast<float>(zero), 0);
  } else {
    chain.Resolve(0, texture, false, no_color, std::bit_cast<float>(zero), 0);
  }
}

// A screen rectangle in the frame at `rect`, as the original builds it: an
// identity matrix at +0 (from its vector unit; the 1.0s it stores first at
// +12, +28, +44 and +60 overwritten by it), +64 = +68 = 0, +72 = 2, the
// position 0, 0 and the size, the texture coordinates 0.0, 0.0 to `u1`,
// `v1` (words), the texture, +116 = 0 (blending off); +76 not written.
void ScreenRect(uint32_t rect_address, uint32_t width, uint32_t height,
                uint32_t u1, uint32_t v1, uint32_t texture, uint32_t zero) {
  const Rect rect(rect_address);
  for (uint32_t row = 0; row < 4; row++) {
    for (uint32_t column = 0; column < 4; column++) {
      Store(rect.matrix_address() + 16 * row + 4 * column, row == column ? 0x3F800000u : 0);
    }
  }
  rect.set_kind(0);
  rect.set_unknown_68(0);
  rect.set_unknown_72(2);
  rect.set_x(0);
  rect.set_y(0);
  rect.set_width(width);
  rect.set_height(height);
  // The texture coordinates stored as words (stw), as the original's.
  Store(rect.u0_address(), zero);
  Store(rect.v0_address(), zero);
  Store(rect.u1_address(), u1);
  Store(rect.v1_address(), v1);
  rect.set_texture(texture);
  rect.set_blend(0);
}

}  // namespace

bool RecordPasses(uint32_t frame, uint32_t scene_address, uint32_t list,
                  uint32_t bucket5, uint32_t bucket6, uint32_t bucket7, const PassCalls& calls) {
  ITC_NATIVE_RUNNING("sub_8209B3D0 SceneTarget::RecordPasses");
  const schema::SceneTarget scene(scene_address);
  // The mode's passes.
  const uint32_t mode = scene.mode();
  const uint32_t bits = mode == 0 ? 7 : mode == 1 ? 4 : mode == 3 ? 1 : mode == 4 ? 8 : 0;
  // Every slot the scene's list takes, and the rectangles' (24 each, which
  // may be on the same list): declined when they wouldn't all fit.
  uint64_t slots = 0, rects = 0;
  if (bits & 8) {
    slots += 36;
    rects++;
  }
  if (bits & 1) {
    slots += 23;
  }
  if (bits & 6) {
    slots += (bits & 2) ? 36 : 30;
    rects += (bits & 2) ? 1 : 0;
  }
  if (bits & 4) {
    slots += 12;
    rects++;
  }
  if (!Ready(list, slots + 24 * rects)) {
    return false;
  }
  // r5 and r6 in the caller's frame, the bits at +80.
  Store(frame + kRecordPassesFrame + 36, bucket5);
  Store(frame + kRecordPassesFrame + 44, bucket6);
  Store(frame + 80, bits);
  const uint32_t one = Load(G::one_address()), zero = Load(G::zero_address());

  // Each chunk the original recorded is a pass list of ours, its marker
  // chunk handed to the queue in its place (Ready checked the room).
  if (bits & 8) {
    // The menus' predicated tiling: the tile-sized targets, the tiles'
    // extent (the tiling block's rectangles, 360 order: left, top, right,
    // bottom) and the clear; then the tiled target resolved into the
    // texture and the saved targets back.
    const uint32_t tiles = G::display_tiling().tile_count();
    const uint32_t rects = G::display_tiling().tiles_address();
    uint32_t width = 0, height = 0;
    for (uint32_t t = 0; rects && t < tiles && t < 16; t++) {
      width = std::max(width, uint32_t(std::max(int32_t(Load(rects + 16 * t + 8)), 0)));
      height = std::max(height, uint32_t(std::max(int32_t(Load(rects + 16 * t + 12)), 0)));
    }
    const float clear = std::bit_cast<float>(zero);
    draws::frame::Chain begin;
    Targets(begin, scene_address, true);
    begin.BeginTiling(width, height, clear);
    Clear(begin, zero);
    draws::frame::Chain end;
    end.EndTiling(771, scene.texture(), clear);
    RestoreTargets(end);
    const uint32_t chunk = begin.Marker(list).value_or(0);
    const uint32_t second = end.Marker(list).value_or(0);
    calls.submit(chunk, 108, 0x8209B634, 0x8209B644, 0x8209B660);
    calls.submit(second, 594, 0x8209B674, 0x8209B684, 0x8209B6A0);
    const uint32_t rect = frame + 96;
    ScreenRect(rect, 1280, 720, one, one, scene.texture(), zero);
    calls.rect(rect, 594, 0x8209B738);
  }
  if (bits & 1) {
    draws::frame::Chain chain;
    RestoreTargets(chain);
    Clear(chain, zero);
    calls.submit(chain.Marker(list).value_or(0), bucket7, 0x8209B810, 0x8209B820, 0x8209B83C);
  }
  if (bits & 6) {
    // The race: the frame drawn so far resolved into the texture, the
    // 1024 x 576 targets bound and cleared, the texture drawn into them.
    draws::frame::Chain chain;
    if (bits & 2) {
      Resolve(chain, false, scene.texture(), zero);
    }
    Targets(chain, scene_address, false);
    Clear(chain, zero);
    ZOff(chain);
    calls.submit(chain.Marker(list).value_or(0), bucket5, 0x8209B9B0, 0x8209B9C0, 0x8209B9E0);
    if (bits & 2) {
      const uint32_t rect = frame + 224;
      ScreenRect(rect, 1024, 576, one, one, scene.texture(), zero);
      calls.rect(rect, bucket5, 0x8209BA80);
    }
  }
  if (bits & 4) {
    // The upscale draw: the race's 1024 x 576 view resolved and drawn over
    // the screen.
    draws::frame::Chain chain;
    Resolve(chain, true, scene.texture(), zero);
    RestoreTargets(chain);
    ZOff(chain);
    calls.submit(chain.Marker(list).value_or(0), bucket6, 0x8209BBD4, 0x8209BBE4, 0x8209BC04);
    const uint32_t rect = frame + 352;
    const uint32_t scale = Load(G::four_fifths_address());  // 0.8
    ScreenRect(rect, 1280, 720, scale, scale, scene.texture(), zero);
    calls.rect(rect, bucket6, 0x8209BCA4);
  }
  return true;
}

}  // namespace scene_target
