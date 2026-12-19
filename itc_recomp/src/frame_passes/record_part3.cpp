// FramePasses::Record's part 3 (record.h): heads 11 to 17, in the order of
// the recompiled code from the AllocateSlots call returning to 0x82097654 to
// the CloseChunk returning to 0x82097E8C, as pass list ops
// (draws/frame/frame.h) where the original recorded commands
// (docs/archived_docs/gpu-functions.md): 1 render states, 2 sampler states; the constants
// recorder (this's +20) after each of the last two heads' samplers.

#include "frame_passes/record.h"

#include "schema/frame_passes.h"

#include <bit>

namespace frame_passes::record {

namespace {

using G = schema::FramePassesGlobals;
using draws::frame::Chain;

// Heads 16 and 17: alpha blend, alpha test, alpha reference 0, alpha
// function 6, Z enable, Z write and fill mode 0, Z function 6, the
// high-precision blend off; then samplers 0-3's LOD bias, min, mag and mip
// filters 1, sampler 6's min and mag filters 1, mip filter 2, address U and
// V 2; the constants recorder.
void SamplerPass(Chain& c) {
  c.RenderStates({{60, 0},
                  {96, 0},
                  {100, 0},
                  {104, 6},
                  {40, 0},
                  {48, 0},
                  {52, 0},
                  {44, 6},
                  {308, 0},
                  {312, 0},
                  {316, 0},
                  {320, 0}});
  // The LOD bias the original reads at 0x82970000 - 18188.
  const uint32_t lod_bias = std::bit_cast<uint32_t>(LoadConverted(G::lod_bias_address()));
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

}  // namespace

void RecordPart3(Recorder& r) {
  // Heads 11 to 13: color write mask 2, 4, 8.
  r.Head().RenderState(212, 2);
  r.Head().RenderState(212, 4);
  r.Head().RenderState(212, 8);
  // Head 14: color write mask 15, Z enable 1.
  r.Head().RenderStates({{212, 15}, {40, 1}});
  // Head 15: Z enable 0.
  r.Head().RenderState(40, 0);
  // Heads 16 and 17.
  SamplerPass(r.Head());
  SamplerPass(r.Head());
}

}  // namespace frame_passes::record
