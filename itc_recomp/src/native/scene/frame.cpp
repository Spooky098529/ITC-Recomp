// See frame.h.

#include "native/scene/frame.h"

#include "graphics/replay_commands.h"
#include "hooks/title_screen.h"
#include "movies/movie.h"
#include "render/state.h"

#include <bit>

namespace native::scene_frame {

namespace {

float Float(uint32_t bits) { return std::bit_cast<float>(bits); }

}  // namespace

void Apply(std::span<const draws::PassOp> ops) {
  using K = draws::PassOpKind;
  for (const draws::PassOp& op : ops) {
    switch (op.kind) {
      case K::kRenderState:  // command 1
        render::SetRenderState(op.a, op.b);
        break;
      case K::kSamplerState:  // command 2
        render::SetSamplerState(op.a, op.b, op.c);
        break;
      case K::kVertexShader:
        // Command 8's binding for our renderer. The device's own
        // SetVertexShader (its reference and register patches) isn't made:
        // these are the shared pair's shader, which lives as long as the
        // game, so the references the replay's next binding takes and drops
        // come out the same, and nothing reads the register shadow.
        render::SetVertexShader(op.a);
        break;
      case K::kPixelShader:  // command 9
        render::SetPixelShader(op.a);
        break;
      case K::kConstants:  // command 7
        render::SetConstantsFromHost(op.a == 0, op.b, op.c, op.d, op.words);
        break;
      case K::kRenderTarget:  // command 23
        render::SetRenderTarget(op.a, op.b);
        break;
      case K::kDepthTarget:  // command 24
        render::SetDepthTarget(op.a);
        break;
      case K::kRestoreTargets:  // command 29
        graphics::replay_commands::RestoreSurfaceSet(op.a);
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
        graphics::replay_commands::SaveBoundSurfaces();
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
