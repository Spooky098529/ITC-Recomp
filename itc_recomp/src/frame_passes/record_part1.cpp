// FramePasses::Record's part 1 (record.h): heads 1 to 5, in the order of the
// recompiled code from the AllocateSlots call returning to 0x820964A8 to the
// one returning to 0x82096EA0 (where part 2 starts), as pass list ops
// (draws/frame/frame.h) where the original recorded commands
// (docs/archived_docs/gpu-functions.md): 1 render states, 2 sampler states, 8/9 shaders,
// 23 targets, 30 viewport, 34/35 save/restore. Head 0 (command 29 with
// mask 0x8F and a Clear: flags 49, color 0xFF000000, Z 0.0, stencil 0) was
// recorded but never handed to the render queue: it isn't made.

#include "frame_passes/record.h"

#include "models/model.h"
#include "schema/frame_passes.h"

#include <bit>

namespace frame_passes::record {

namespace {

using G = schema::FramePassesGlobals;
using draws::frame::Chain;

// The state resets of heads 1 and 2: alpha blend (60), alpha test (96),
// alpha reference (100) 0, alpha function (104) 4, Z enable (40) and Z
// write (48) 1, fill mode (52) 0, Z function (44) 6, the high-precision
// blend per target (308-320).
void StateResets(Chain& c, uint32_t blend, uint32_t test, uint32_t high_precision) {
  c.RenderStates({{60, blend},
                  {96, test},
                  {100, 0},
                  {104, 4},
                  {40, 1},
                  {48, 1},
                  {52, 0},
                  {44, 6},
                  {308, high_precision},
                  {312, high_precision},
                  {316, high_precision},
                  {320, high_precision}});
}

}  // namespace

void RecordPart1(Recorder& r) {
  const float zero = LoadConverted(G::zero_address());  // the original's f31
  const uint32_t lod_bias = std::bit_cast<uint32_t>(LoadConverted(G::lod_bias_address()));

  // Head 1: the state resets, samplers 0-3's LOD bias (28), min, mag and
  // mip filters (20, 16, 24) 1, sampler 6's filters and address U and V
  // (0, 4), the constants.
  {
    Chain& c = r.Head();
    StateResets(c, 0, 0, 0);
    for (uint32_t sampler = 0; sampler < 4; sampler++) {
      c.SamplerState(sampler, 28, lod_bias);
      c.SamplerState(sampler, 20, 1);
      c.SamplerState(sampler, 16, 1);
      c.SamplerState(sampler, 24, 1);
    }
    c.SamplerState(6, 20, 1);
    c.SamplerState(6, 16, 1);
    c.SamplerState(6, 24, 2);
    c.SamplerState(6, 0, 2);
    c.SamplerState(6, 4, 2);
    Recorder::Constants(c);
  }

  // Head 2: the state resets with alpha blend and test on, the
  // high-precision blend on, the constants.
  {
    Chain& c = r.Head();
    StateResets(c, 1, 1, 1);
    Recorder::Constants(c);
  }

  // Head 3: the bound targets saved (34), render targets 0-3 = 0 (23), the
  // shared shader pair 0's vertex shader (8) and pixel shader 0 (9).
  {
    Chain& c = r.Head();
    c.SaveBound();
    for (uint32_t target = 0; target < 4; target++) {
      c.RenderTarget(target, 0);
    }
    c.VertexShader(models::SharedVertexShader(0));
    c.PixelShader(0);
  }

  // Head 4: the saved targets back (35).
  r.Head().RestoreBound();

  // Head 5: alpha blend on, alpha test, Z enable, Z write and fill mode 0, Z
  // function 6, the high-precision blend on; samplers 0-3's filters 0 and
  // mip filter 2, sampler 6's address U and V 2, the samplers recorder, the
  // viewport (0, 0, 1280 x 720, Z 0.0 to 1.0).
  {
    Chain& c = r.Head();
    c.RenderStates({{60, 1},
                    {96, 0},
                    {40, 0},
                    {48, 0},
                    {52, 0},
                    {44, 6},
                    {308, 1},
                    {312, 1},
                    {316, 1},
                    {320, 1}});
    for (uint32_t sampler = 0; sampler < 4; sampler++) {
      c.SamplerState(sampler, 20, 0);
      c.SamplerState(sampler, 16, 0);
      c.SamplerState(sampler, 24, 2);
    }
    c.SamplerState(6, 0, 2);
    c.SamplerState(6, 4, 2);
    Recorder::Samplers(c);
    c.Viewport(0, 0, 1280, 720, zero, LoadConverted(G::one_address()));
  }
}

}  // namespace frame_passes::record
