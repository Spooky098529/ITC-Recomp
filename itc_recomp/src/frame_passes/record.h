// FramePasses::Record's chains, split in three parts (record.cpp holds the
// whole; record_part1.cpp to record_part3.cpp the heads). Since step 5 of
// the shader rework (docs/archived_docs/shader-rework-step5-frame.md) each head's chain is
// a pass list of ours (draws/frame/frame.h) instead of slots of the 360
// command list: its ops, in the original's order, and a marker chunk handed
// to the render queue where the head went. Internal to src/frame_passes/.

#pragma once

#include "frame_passes/frame_passes.h"

#include "draws/frame/frame.h"
#include "guest.h"

#include <cstdint>
#include <vector>

namespace frame_passes::record {

// The recording's state, shared by the parts: the heads' chains in the
// order they're made (heads[0] head 1; 17 in all: head 0, the targets back
// and a Clear, was never handed to the render queue, so it isn't made).
struct Recorder {
  std::vector<draws::frame::Chain> heads;

  // A new head's chain.
  draws::frame::Chain& Head() { return heads.emplace_back(); }
  // FramePasses' vtable slots 5 and 6 (in play always RecordConstants and
  // RecordSamplers, which Record checks) on the chain.
  static void Constants(draws::frame::Chain& c) { RecordConstantsInto(c); }
  static void Samplers(draws::frame::Chain& c) { RecordSamplersInto(c); }
};

// A float as the original moves it: loaded to a double, stored as a float
// (the host conversion quiets signaling NaNs as the recompiled code does).
inline float LoadConverted(uint32_t address) {
  const double value = double(guest::LoadFloat(address));
  return float(value);
}

// The three parts, each in the original's order: part 1 heads 1 to 5
// (the recompiled code's slots 0 to 153), part 2 heads 6 to 10, part 3
// heads 11 to 17.
void RecordPart1(Recorder& r);
void RecordPart2(Recorder& r);
void RecordPart3(Recorder& r);

// The heads handed to the render queue.
constexpr uint32_t kHeads = 17;

}  // namespace frame_passes::record
