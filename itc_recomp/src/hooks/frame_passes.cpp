// The frame passes natively: adapters in front of src/frame_passes/
// (docs/functions/frame-passes.md). Each leaves r3 as the original does.
// WorkMem::Flip (sub_82589A78) has no adapter: only FramePasses::FlipWorkMem
// calls it; nor RecordPrimitiveReset (sub_82589990): only Record's adapter
// calls its work (hooks::FramePassesRecordPrimitiveReset), and the flag
// switches that. The recorders' originals (the flag off, the command list's
// diagnostics on, or ours declining) would store the command list's slots
// in 360 order, which are host order since 2026-12-14 (command_list.h): the
// program stops there instead (command_list::HostOrderStop).

#include "guest.h"
#include "lifted/names.h"
#include "lifted/entries.h"
#include "lifted/originals.h"
#include "hooks/native_entry.h"

#include "base/flags.h"
#include "command_list/command_list.h"
#include "frame_passes/frame_passes.h"
#include "hooks/frame_passes.h"
#include "hooks/guest_call.h"
#include "hooks/post_effects.h"
#include "hooks/scene_target.h"
#include "lifted/sdk.h"
#include "schema/device_shaders.h"
#include "schema/frame_passes.h"

ITC_FLAG_DECLARE(bool, log_overlay_uploads);
ITC_FLAG_DECLARE(bool, log_slot_callers);
ITC_FLAG_DECLARE(bool, log_recording_by_pass);
ITC_FLAG_DECLARE(bool, native_video_output);

ITC_FLAG_BOOL(native_frame_passes, true, "ITC",
              "Run the frame passes object (docs/functions/frame-passes.md: "
              "FramePasses::FlipWorkMem sub_82096218 with WorkMem::Flip sub_82589A78 (no adapter: "
              "only FlipWorkMem calls it), the delegate thunk sub_82096350 (its target a tail "
              "call), FramePasses::RecordConstants sub_82096360, RecordSamplers sub_82096030 and "
              "RecordPrimitiveReset sub_82589990 (no adapter: only Record's adapter calls its work; the render queue's Add a guest call), Job::Wait "
              "sub_82094B10 (inside --find_menu_selection's wrap; the job's object a guest call) "
              "FramePasses::Boot sub_820962B8 (with --native_video_output; the getters and "
              "PostEffects::InitBoot guest calls) and FramePasses::FramePasses sub_82098630 (the "
              "pool's post, Job::Wait's wrap and the run loop's adds guest calls) and "
              "FramePasses::Record sub_82096418 (the getters and the render queue's adds guest "
              "calls; SceneTarget::RecordPasses and RecordPrimitiveReset through their adapters)) natively "
              "instead of through the translated code (the same writes, the slots in host order; "
              "off, with the command list's diagnostics on or where ours declines, the program "
              "stops, as the recorders' originals would write the slots in 360 order)");

namespace fp = frame_passes;

bool hooks::NativeFramePasses() {
  return ITC_FLAG(native_frame_passes) && !ITC_FLAG(log_overlay_uploads) &&
         !ITC_FLAG(log_slot_callers) && !ITC_FLAG(log_recording_by_pass);
}

#define ITC_FRAME_PASSES_FALLBACK(address) \
  REX_FUNC_PROLOGUE();                     \
  if (!hooks::NativeFramePasses()) {       \
    lifted::original::c##address(ctx); \
    return;                                \
  }

// FramePasses::FlipWorkMem: r3 not read, left as it came.
ITC_NATIVE_ENTRY_ALWAYS(82096218) {
  ITC_FRAME_PASSES_FALLBACK(82096218)
  fp::FlipWorkMem();
}

// The delegate thunk: r3 = the object; its slot 2 as a tail call (r12 the
// vtable and r11 the target, as the original leaves them, aren't carried:
// none reads them).
ITC_NATIVE_ENTRY_ALWAYS(82096350) {
  ITC_FRAME_PASSES_FALLBACK(82096350)
  const uint32_t target = fp::DelegateSlot2Target(ctx.r3.u32);
  ctx.ctr.u64 = target;
  lifted::CallFromContext(ctx, ctx.ctr.u32);
}

// FramePasses::RecordConstants and RecordSamplers: r4 = the command list;
// r3 the last slot, r4 = 1 (the count of the original's last AllocateSlots).
// Their originals would write the host-order slots in 360 order: they stop.
ITC_NATIVE_ENTRY_ALWAYS(82096360) {
  REX_FUNC_PROLOGUE();
  if (!hooks::NativeFramePasses()) {
    command_list::HostOrderStop("FramePasses::RecordConstants' original (sub_82096360)");
  }
  const auto last = fp::RecordConstants(ctx.r4.u32);
  if (!last) {
    command_list::HostOrderStop(
        "FramePasses::RecordConstants' original (sub_82096360, the list without room)");
  }
  ctx.r3.u64 = *last;
  ctx.r4.u64 = 1;
}

ITC_NATIVE_ENTRY_ALWAYS(82096030) {
  REX_FUNC_PROLOGUE();
  if (!hooks::NativeFramePasses()) {
    command_list::HostOrderStop("FramePasses::RecordSamplers' original (sub_82096030)");
  }
  const auto last = fp::RecordSamplers(ctx.r4.u32);
  if (!last) {
    command_list::HostOrderStop(
        "FramePasses::RecordSamplers' original (sub_82096030, the list without room)");
  }
  ctx.r3.u64 = *last;
  ctx.r4.u64 = 1;
}

void hooks::FramePassesRecordPrimitiveReset(lifted::Regs& ctx) {
  const uint64_t lr = ctx.lr;
  bool done = false;
  guest_call::InFrame(ctx, fp::kRecordPrimitiveResetFrame, 0x82589A6C, [&](uint32_t) {
    const auto chunk = fp::RecordPrimitiveReset();
    if (!chunk) {
      return;
    }
    done = true;
    // The render queue's slot 4: r4 = the chunk, r5 = 0, f1 = 0.0.
    ctx.r3.u64 = schema::FramePassesGlobals::render_queue();
    ctx.r4.u64 = *chunk;
    ctx.r5.u64 = 0;
    ctx.fpscr.disableFlushMode();
    ctx.f1.f64 = double(schema::FramePassesGlobals::zero());
    const uint32_t function = schema::RenderQueue(ctx.r3.u32).vtable().add();
    ctx.ctr.u64 = function;
    ctx.lr = 0x82589A6C;
    lifted::CallFromContext(ctx, function);
  });
  ctx.lr = lr;
  if (!done) {
    // The original would write the host-order slots in 360 order.
    command_list::HostOrderStop(
        "FramePasses::RecordPrimitiveReset's original (sub_82589990, a chunk open or the "
        "list without room)");
  }
}


void hooks::FramePassesJobWait(lifted::Regs& ctx) {
  if (!ITC_FLAG(native_frame_passes)) {
    lifted::original::c82094B10(ctx);
    return;
  }
  const uint32_t job = ctx.r3.u32;
  const uint64_t lr = ctx.lr;
  guest_call::InFrame(ctx, 96, 0x82094B48, [&](uint32_t) {
    const bool waited = fp::JobWait(job, [&](uint32_t object) {
      // The object's slot 1 with r4 = the job.
      ctx.r3.u64 = object;
      ctx.r4.u64 = job;
      const uint32_t function =
          schema::FramePassesJobWaiter(object).vtable().slot_1_wait();
      ctx.ctr.u64 = function;  // (r11, also the target there: none reads it)
      ctx.lr = 0x82094B48;
      lifted::CallFromContext(ctx, function);
    });
    // (r11 = 0, as the original leaves it, was a leftover for recompiled
    // callers: none now)
    if (!waited) {
      ctx.r3.u64 = job;
    }
  });
  ctx.lr = lr;
}

// FramePasses::Boot: r3 = it; the guest calls from a 112-byte frame like the
// original's (the interface's and the renderer's getters, PostEffects::InitBoot
// through its adapter's work); the device lock over the native video output
// (the original without --native_video_output). r3 the video output.
void hooks::FramePassesBoot(lifted::Regs& ctx) {
  if (!ITC_FLAG(native_frame_passes) || !ITC_FLAG(native_video_output)) {
    lifted::original::c820962B8(ctx);
    return;
  }
  const uint32_t passes = ctx.r3.u32;
  const uint64_t lr = ctx.lr;
  uint32_t r3 = 0;
  guest_call::InFrame(ctx, fp::kBootFrame, 0x820962DC, [&](uint32_t frame) {
    auto vtable_call = [&](uint32_t object, uint32_t byte, uint32_t return_address) {
      ctx.r3.u64 = object;
      const uint32_t function = guest::LoadU32(guest::VtableWord(object) + byte);
      ctx.ctr.u64 = function;  // (r11, also the target there: none reads it)
      ctx.lr = return_address;
      lifted::CallFromContext(ctx, function);
      return ctx.r3.u32;
    };
    const fp::BootCalls calls{
        [&](uint32_t interface) {
          const uint32_t renderer = vtable_call(interface, 8, 0x820962DC);
          return vtable_call(renderer, 12, 0x820962EC);
        },
        [&](uint32_t device) {
          ctx.r3.u64 = device;
          ctx.lr = 0x820962FC;
          hooks::PostEffectsInitBoot(ctx);
        }};
    r3 = fp::Boot(passes, frame, calls);
  });
  ctx.lr = lr;
  ctx.r3.u64 = r3;
}

ITC_NATIVE_ENTRY_ALWAYS(820962B8) {
  
  hooks::FramePassesBoot(ctx);
}

// FramePasses::FramePasses: r3 = it, r4 = the block; the guest calls from a
// 224-byte frame like the original's (the delegates and the key there, the
// word it reads at its +164 read there); r3 it.
void hooks::FramePassesConstruct(lifted::Regs& ctx) {
  if (!ITC_FLAG(native_frame_passes)) {
    lifted::original::c82098630(ctx);
    return;
  }
  const uint32_t passes = ctx.r3.u32;
  const uint32_t block = ctx.r4.u32;
  const uint64_t lr = ctx.lr;
  guest_call::InFrame(ctx, fp::kConstructFrame, 0x820986F0, [&](uint32_t frame) {
    auto vtable_call = [&](uint32_t object, uint32_t byte, uint32_t return_address) {
      ctx.r3.u64 = object;
      const uint32_t function = guest::LoadU32(guest::VtableWord(object) + byte);
      ctx.ctr.u64 = function;  // (r11, also the target there: none reads it)
      ctx.lr = return_address;
      lifted::CallFromContext(ctx, function);
      return ctx.r3.u32;
    };
    const fp::ConstructCalls calls{
        [&](uint32_t interface, uint32_t job) {
          const uint32_t pool = vtable_call(interface, 4, 0x820986F0);
          ctx.r5.u64 = 1;
          ctx.r4.u64 = job;
          vtable_call(pool, 4, 0x82098708);
        },
        [&](uint32_t job) {
          ctx.r3.u64 = job;
          ctx.lr = 0x82098710;
          lifted::Enter(ctx, game::Job::Wait);  // --find_menu_selection's wrap
        },
        [&](uint32_t loop, uint32_t offset, uint32_t key, uint32_t delegate, uint32_t lr) {
          ctx.r5.u64 = delegate;
          ctx.r4.u64 = key;
          vtable_call(loop, offset, lr);
        }};
    fp::Construct(passes, block, frame, guest::LoadU32(frame + 164), calls);
  });
  ctx.lr = lr;
  ctx.r3.u64 = passes;
}

ITC_NATIVE_ENTRY_ALWAYS(82098630) {
  
  hooks::FramePassesConstruct(ctx);
}

// FramePasses::Record: r3 = it; the guest calls from a 320-byte frame like
// the original's (the getters, the render queue's adds with f1 = 0.0, the
// original's f31); SceneTarget::RecordPasses and RecordPrimitiveReset
// through their adapters' work. r3 as the last leaves it. Where the plain
// C++ declines, or with the flag off or the command list's diagnostics on,
// the program stops: the original would write the host-order slots in 360
// order.
void hooks::FramePassesRecord(lifted::Regs& ctx) {
  if (!hooks::NativeFramePasses()) {
    // The original would write the host-order slots in 360 order.
    command_list::HostOrderStop("FramePasses::Record's original (sub_82096418)");
  }
  const uint32_t passes = ctx.r3.u32;
  const uint64_t lr = ctx.lr;
  bool done = false;
  guest_call::InFrame(ctx, fp::kRecordFrame, 0x82096440, [&](uint32_t frame) {
    auto vcall = [&](uint32_t object, uint32_t byte, uint32_t return_address) {
      ctx.r3.u64 = object;
      const uint32_t function = guest::LoadU32(guest::VtableWord(object) + byte);
      ctx.ctr.u64 = function;  // (r11, also the target there: none reads it)
      ctx.lr = return_address;
      lifted::CallFromContext(ctx, function);
      return ctx.r3.u32;
    };
    // Named, as the calls hold them by reference.
    auto add = [&](uint32_t queue, uint32_t chunk, uint32_t bucket, uint32_t return_address) {
      ctx.fpscr.disableFlushMode();
      ctx.f1.f64 = double(schema::FramePassesGlobals::zero());
      ctx.r5.u64 = bucket;
      ctx.r4.u64 = chunk;
      vcall(queue, 16, return_address);
    };
    auto record_passes = [&](uint32_t list) {
      ctx.r7.u64 = 121;
      ctx.r6.u64 = 602;
      ctx.r5.u64 = 150;
      ctx.r4.u64 = list;
      ctx.r3.u64 = schema::FramePassesGlobals::scene_target();
      ctx.lr = 0x82098620;
      hooks::SceneTargetRecordPassesOrOriginal(ctx);
    };
    auto primitive_reset = [&]() {
      ctx.lr = 0x82098624;
      hooks::FramePassesRecordPrimitiveReset(ctx);
    };
    const fp::RecordCalls calls{vcall, add, record_passes, primitive_reset};
    done = fp::Record(passes, frame, calls);
  });
  ctx.lr = lr;
  if (!done) {
    // The original (a chunk open, the list without room, or this's slots 5
    // and 6 not the recorders) would write the host-order slots in 360
    // order.
    command_list::HostOrderStop(
        "FramePasses::Record's original (sub_82096418, declined: a chunk open, the list "
        "without room or other recorders)");
  }
}

ITC_NATIVE_ENTRY_ALWAYS(82096418) {
  
  hooks::FramePassesRecord(ctx);
}
