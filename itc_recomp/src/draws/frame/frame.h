// The frame's structure through our renderer (docs/shader-rework-step5-frame.md):
// the game's frame passes (frame_passes/), camera passes (cameras/) and
// screen fades (mode_tick/) record their targets, clears, viewports,
// scissors, resolves and state into a pass list of ours (draws::PassOp)
// instead of the 360 command list. Each chain the game handed to the render
// queue becomes one pass list, and its marker a chunk of its own (the 0x44
// marker, draws/draws.h) handed to the queue at the same bucket and key: the
// replay, meeting it, applies the ops in order (native/scene/frame.cpp).
// Part 2 turns the markers' places into the packet's own pass order.
//
// Game thread.

#pragma once

#include <cstdint>
#include <initializer_list>
#include <optional>
#include <span>
#include <utility>

#include "draws/draws.h"

namespace draws::frame {

// One chain's ops, into a new pass list of this frame's packet.
class Chain {
 public:
  Chain();
  uint32_t list() const { return list_; }

  void RenderState(uint32_t state, uint32_t value);
  void RenderStates(std::initializer_list<std::pair<uint32_t, uint32_t>> states);
  void SamplerState(uint32_t stage, uint32_t state, uint32_t value);
  void VertexShader(uint32_t shader);
  void PixelShader(uint32_t shader);
  // `count` registers from `first` of a stage (0 vertex, 1 pixel) and type
  // (0 loops, 1 floats, 2 bools), host words (4 a loop or float register, 1
  // a bool).
  void Constants(uint32_t stage, uint32_t type, uint32_t first, uint32_t count,
                 const uint32_t* words);
  void RenderTarget(uint32_t index, uint32_t surface);
  void DepthTarget(uint32_t surface);
  void RestoreTargets(uint32_t mask);
  void Viewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height, float min_z,
                float max_z);
  void Scissor(int32_t left, int32_t top, int32_t right, int32_t bottom);
  void Clear(uint32_t flags, uint32_t color, float z, uint32_t stencil);
  // A resolve of the bound target (or the depth surface, flags 0x4) into
  // `destination` (whole: no rectangle or point), clearing as the flags ask.
  void Resolve(uint32_t flags, uint32_t destination, bool level_or_slice,
               const float clear_color[4], float clear_z, uint32_t clear_stencil);
  // The same with a rectangle of the bound target (left, top, right,
  // bottom) and no point.
  void ResolveRect(uint32_t flags, const int32_t rect[4], uint32_t destination,
                   bool level_or_slice, const float clear_color[4], float clear_z,
                   uint32_t clear_stencil);
  void SaveBound();
  void RestoreBound();
  void BlendControl(uint32_t target, uint32_t value);
  // Predicated tiling (the menus): the tiled target's extent and clear, then
  // its resolve into `destination` with `flags`.
  void BeginTiling(uint32_t width, uint32_t height, float clear);
  void EndTiling(uint32_t flags, uint32_t destination, float clear);
  // The playing movie's frame drawn (Movie::OnTick's).
  void MovieFrame(uint32_t movie);
  bool empty() const;

  // The marker chunk to hand to the render queue in place of the chain's,
  // recorded in `command_list` (the list the chain's chunk would have gone
  // into); none when it hasn't the room (MarkerFits).
  std::optional<uint32_t> Marker(uint32_t command_list) const;

 private:
  void Put(const PassOp& op);
  uint32_t list_;
  uint32_t ops_ = 0;
};

// Ops recorded inside a chunk the game keeps open (the post effects' and
// the scene target's chunks, which hold our draws' markers too): Pending()
// is the chain they go into, opened on first use; FlushPending writes its
// marker (two slots, draws::post::RecordMarker's) into the open chunk of
// `command_list` and starts a new chain, so ops and draws keep the order
// the game recorded them in. Every chunk with pending ops flushes them
// before a draw's marker and before its end. Main thread.
Chain& Pending();
void FlushPending(uint32_t command_list);
// A marker (two slots) into the open chunk of `command_list`, for `list`.
void InlineMarker(uint32_t command_list, uint32_t list);

// A chunk of markers for `lists` (in order), recorded on `command_list`
// (none when it hasn't the room), to hand to the render queue.
std::optional<uint32_t> Markers(uint32_t command_list, std::initializer_list<uint32_t> lists);

// The slots a marker chunk takes.
constexpr uint32_t kMarkerSlots = 4;
// Whether `markers` marker chunks fit on `command_list` with no message from
// its calls: no other chunk open, and the room.
bool MarkersFit(uint32_t command_list, uint32_t markers);

// A flat rectangle (the screen fades' ColorRect::RecordFlat): its four
// corners in the 1280x720 screen's pixels, z, the color (D3DCOLOR), blended
// with its alpha when `blend` (else opaque), as the drawer's colored quad
// (draws::ui's colored program). The marker chunk recorded in
// `command_list`; none when it hasn't the room.
std::optional<uint32_t> FlatRect(uint32_t command_list, const float corners[4][2], float z,
                                 uint32_t color, bool blend);

}  // namespace draws::frame
