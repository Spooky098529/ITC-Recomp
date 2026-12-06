// Hand ports called straight from a caller's registers (lifted::TryDirect,
// src/lifted/regs.h): the hottest calls by address on the logic thread,
// whose targets are hand ports with entries of their own. Each case runs
// what its entry runs, with the same flags, and leaves r3 and f1 as the
// entry leaves them; a case it can't answer the same way returns false and
// the call goes through the dispatch table as before.

#include "lifted/regs.h"
#include "lifted/originals.h"

#include "base/flags.h"
#include "frame_pacing/game_messages.h"
#include "graphics/render_queue.h"
#include "hooks/render_queue.h"

ITC_FLAG_DECLARE(bool, native_input);
ITC_FLAG_DECLARE(bool, native_vehicle_accessors);
ITC_FLAG_DECLARE(bool, native_render_queue);

namespace {

namespace rq = graphics::render_queue;

// RenderQueue::Add (sub_8258EDC8, the queue's slot 4), as its entry
// (src/hooks/render_queue.cpp). The entry's own registers, a copy of the
// caller's, are made only where the port calls out (the queue's Recording
// slot not the game's, never seen in play) or falls back to the original.
bool RenderQueueAdd(lifted::Regs& regs) {
  if (!ITC_FLAG(native_render_queue)) {
    return false;
  }
  lifted::ScalarFloatMode();
  lifted::Regs callee;
  bool made = false;
  auto callee_regs = [&]() -> lifted::Regs& {
    if (!made) {
      callee = regs;
      callee.ctr.u64 = 0;  // as Regs(Args) leaves it
      made = true;
    }
    return callee;
  };
  const rq::GuestCall call = [&](uint32_t function, uint32_t sp, uint32_t return_address,
                                 int count, uint64_t r3, uint64_t r4, uint64_t r5) {
    return hooks::RenderQueueCall(callee_regs())(function, sp, return_address, count, r3, r4,
                                                 r5);
  };
  const auto r3 = rq::Add(regs.r3.u32, regs.r4.u32, regs.r5.u32, regs.f1.f64, regs.r1.u32, call);
  if (!r3) {
    lifted::Regs& c = callee_regs();
    lifted::original::c8258EDC8(c);
    regs.Apply(c.result());
    return true;
  }
  if (made) {
    regs.f1.f64 = callee.f1.f64;
  }
  regs.r3.u64 = *r3;
  return true;
}

}  // namespace

bool lifted::TryDirect(Regs& regs, uint32_t address) {
  switch (address) {
    case 0x820988B8:
      // PhysicalPad::Values, folded with the scene's slot 1 (its command
      // list): r3 + 8. Its entry (src/hooks/input_manager.cpp) notes the
      // read for --log_input_reads: that case goes through it.
      if (!ITC_FLAG(native_input) || frame_pacing::GameMessages_LogInputReads()) {
        return false;
      }
      regs.r3.u64 = uint32_t(regs.r3.u32 + 8);
      return true;
    case 0x820988C0:
      // RigidBody::Force, folded with the scene's slot 2 (its render
      // queue): r3 + 64 (src/hooks/vehicle_accessors.cpp).
      if (!ITC_FLAG(native_vehicle_accessors)) {
        return false;
      }
      regs.r3.u64 = uint32_t(regs.r3.u32 + 64);
      return true;
    case 0x8258EDC8:
      return RenderQueueAdd(regs);
    default:
      return false;
  }
}
