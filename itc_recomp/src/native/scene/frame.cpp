// See frame.h.

#include "native/scene/frame.h"

#include "guest.h"
#include "hooks/title_screen.h"
#include "movies/movie.h"
#include "native/refcount.h"
#include "render/state.h"

#include <bit>

namespace native::scene_frame {

namespace {

constexpr uint32_t kSavedSurfaces = 0x8296BD60;  // the game's saved set (its command 34's)
constexpr uint32_t kRestoreSet = 0x82970BC0;     // the render targets its command 29 restores

float Float(uint32_t bits) { return std::bit_cast<float>(bits); }

// The game's command 29's work: by the mask's bits 0-3 the render targets
// 0-3 set from the saved set at [0x82970BC0] (+0 to +12), and by bit 7 the
// depth surface from its +16.
void RestoreSurfaceSet(uint32_t mask) {
  for (uint32_t target = 0; target < 4; target++) {
    if (mask & (1u << target)) {
      const uint32_t set = guest::LoadU32(kRestoreSet);
      render::SetRenderTarget(target, guest::LoadU32(set + 4 * target));
    }
  }
  if (mask & 0x80) {
    const uint32_t set = guest::LoadU32(kRestoreSet);
    render::SetDepthTarget(guest::LoadU32(set + 16));
  }
}

// The game's command 34's work: the bound targets kept in the saved set at
// 0x8296BD60 (+24 to +36 the render targets, +40 the depth surface), each
// with a reference taken as Device::GetRenderTarget and
// GetDepthStencilSurface take them, and the renderer's bound targets and
// viewport saved (render::SaveTargets).
void SaveBoundSurfaces() {
  const render::Targets& bound = render::BoundTargets();
  for (uint32_t target = 0; target < 4; target++) {
    const uint32_t surface = bound.color[target];
    if (surface != 0) {
      refcount::AddRef(surface);
    }
    guest::StoreU32(kSavedSurfaces + 24 + 4 * target, surface);
  }
  if (bound.depth != 0) {
    refcount::AddRef(bound.depth);
  }
  guest::StoreU32(kSavedSurfaces + 40, bound.depth);
  render::SaveTargets();
}

}  // namespace

void Apply(std::span<const draws::PassOp> ops) {
  using K = draws::PassOpKind;
  for (const draws::PassOp& op : ops) {
    switch (op.kind) {
      case K::kRenderState:  // command 1
        render::SetRenderState(op.a, op.b);
        break;
      case K::kSamplerState:  // command 2: the stages' fetch words our draws' textures take
        render::SetSamplerState(op.a, op.b, op.c);
        break;
      case K::kVertexShader:
      case K::kPixelShader:
      case K::kConstants:
        // The shaders and constants the replay's draws read: nothing reads
        // them since it's gone (our draws carry their own).
        break;
      case K::kRenderTarget:  // command 23
        render::SetRenderTarget(op.a, op.b);
        break;
      case K::kDepthTarget:  // command 24
        render::SetDepthTarget(op.a);
        break;
      case K::kRestoreTargets:  // command 29
        RestoreSurfaceSet(op.a);
        break;
      case K::kViewport:  // command 30
        render::SetViewport(op.a, op.b, op.c, op.d, Float(op.words[0]), Float(op.words[1]));
        break;
      case K::kScissor:  // command 31: the scissor on, then its rectangle
        render::SetRenderState(200, 1);
        render::SetScissorRect(int32_t(op.a), int32_t(op.b), int32_t(op.c), int32_t(op.d));
        break;
      case K::kClear:  // command 26
        render::Clear(op.a, op.b, Float(op.words[0]), op.c, false);
        break;
      case K::kResolve: {  // command 25
        const int32_t rect[4] = {int32_t(op.words[0]), int32_t(op.words[1]),
                                 int32_t(op.words[2]), int32_t(op.words[3])};
        const int32_t point[2] = {int32_t(op.words[4]), int32_t(op.words[5])};
        const float color[4] = {Float(op.words[6]), Float(op.words[7]), Float(op.words[8]),
                                Float(op.words[9])};
        render::Resolve(op.a, (op.c & 1) ? rect : nullptr, op.b, (op.c & 4) ? point : nullptr,
                        (op.c & 8) != 0, color, Float(op.words[10]), op.d);
        break;
      }
      case K::kSaveBound:  // command 34
        SaveBoundSurfaces();
        break;
      case K::kRestoreBound:  // command 35
        render::RestoreTargets();
        break;
      case K::kBlendControl:  // command 3
        render::SetBlendControl(op.a, op.b);
        break;
      case K::kBeginTiling:  // command 32
        render::BeginTiling(op.a, op.b, Float(op.words[0]));
        break;
      case K::kEndTiling:  // command 33
        render::EndTiling(op.a, op.b, Float(op.words[0]));
        break;
      case K::kMovieFrame:  // single command 28's Movie::RenderFrame
        movies::movie::RenderFrame(op.a);
        hooks::TitleScreen_MovieRendered();
        break;
    }
  }
}

}  // namespace native::scene_frame
