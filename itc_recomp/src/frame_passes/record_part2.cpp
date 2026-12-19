// FramePasses::Record's part 2 (record.h): heads 6 to 10, in the order of
// the recompiled code from the AllocateSlots call returning to 0x82096EA0 to
// the one returning to 0x82097654 (where part 3 starts), as pass list ops
// (draws/frame/frame.h) where the original recorded commands
// (docs/archived_docs/gpu-functions.md): 1 render states, 2 sampler states, 8/9 shaders,
// 23 targets, 34/35 save/restore.

#include "frame_passes/record.h"

#include "models/model.h"
#include "schema/frame_passes.h"

#include <bit>

namespace frame_passes::record {

namespace {

using G = schema::FramePassesGlobals;
using draws::frame::Chain;

uint32_t Bits(float value) { return std::bit_cast<uint32_t>(value); }

}  // namespace

void RecordPart2(Recorder& r) {
  // Head 6: as head 5 without the viewport: alpha blend on, alpha test, Z
  // enable, Z write and fill mode 0, Z function 6, the high-precision blend
  // on; samplers 0-3's filters 0 and mip filter 2, sampler 6's address U
  // and V 2, the samplers recorder.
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
  }

  // Head 7: the bound targets saved (34), render targets 0-3 = 0 (23), the
  // shared shader pair 0 (the pixel shader's command 9 with 2 items, the
  // second 0: pixel shader 0 is what stays bound), then alpha blend 1, alpha
  // test 1, alpha reference 0, alpha function 6, Z enable and Z write 1,
  // fill mode 0, Z function 6, depth bias -0.0001 (208) and slope-scaled
  // depth bias -8.0 (204).
  {
    Chain& c = r.Head();
    c.SaveBound();
    for (uint32_t target = 0; target < 4; target++) {
      c.RenderTarget(target, 0);
    }
    c.VertexShader(models::SharedVertexShader(0));
    c.PixelShader(models::SharedPixelShader(0));
    c.PixelShader(0);
    c.RenderStates({{60, 1},
                    {96, 1},
                    {100, 0},
                    {104, 6},
                    {40, 1},
                    {48, 1},
                    {52, 0},
                    {44, 6},
                    {208, Bits(LoadConverted(G::depth_bias_address()))},
                    {204, Bits(LoadConverted(G::slope_bias_address()))}});
  }

  // Head 8: the depth biases back to 0.0 (the original's f31).
  {
    Chain& c = r.Head();
    const uint32_t zero = Bits(LoadConverted(G::zero_address()));
    c.RenderStates({{208, zero}, {204, zero}});
  }

  // Head 9: the saved targets back (35).
  r.Head().RestoreBound();

  // Head 10: the shared shader pair 0, then alpha blend 0, alpha test 1,
  // alpha reference 0, alpha function 6, Z enable 0, Z write 1, fill mode 0,
  // Z function 6, color write mask 1 (212).
  {
    Chain& c = r.Head();
    c.VertexShader(models::SharedVertexShader(0));
    c.PixelShader(models::SharedPixelShader(0));
    c.RenderStates({{60, 0},
                    {96, 1},
                    {100, 0},
                    {104, 6},
                    {40, 0},
                    {48, 1},
                    {52, 0},
                    {44, 6},
                    {212, 1}});
  }
}

}  // namespace frame_passes::record
