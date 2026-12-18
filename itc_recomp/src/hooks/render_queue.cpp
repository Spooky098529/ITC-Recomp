// The render queue's methods natively: adapters in front of
// src/graphics/render_queue.h (docs/functions/device-shaders.md). Each
// leaves r3 as the original does. RenderQueue::Flip and ClearRecording keep
// --find_menu_selection's wrapper (src/debug/menu_selection_scan.cpp
// wrapped them before), around both paths.

#include "hooks/render_queue.h"
#include "lifted/originals.h"
#include "lifted/names.h"
#include "lifted/entries.h"
#include "lifted/functions.h"
#include "hooks/native_entry.h"

#include "guest.h"

#include "base/flags.h"
#include "base/log.h"
#include "base/unreached.h"
#include "debug/menu_selection_scan.h"
#include "graphics/render_queue.h"
#include "hooks/models.h"
#include "lifted/sdk.h"
#include "schema/accessories.h"
#include "schema/device_shaders.h"

#if defined(__SSE2__)
#include <cstdlib>
#include <emmintrin.h>
#endif

ITC_FLAG_BOOL(native_render_queue, true, "ITC",
              "Run the render queue's methods (docs/functions/device-shaders.md: "
              "RenderQueue::Init sub_8258ED00, ClearRecording sub_8258ED78, Flip sub_8258E5E0, "
              "Recording sub_8258E5F8, Replaying sub_8258E618, QueueEntry::Sequence "
              "sub_8258E5C0, PtrVector::PushBack sub_82591540 with Insert sub_825911C8, which "
              "allocates only with --native_models and the native heap) natively instead of "
              "through the lifted code (guest calls for the drawer's Init and vtable slots that "
              "aren't the queue's own). Add sub_8258EDC8 (its chunk placed in the frame's "
              "packet) and Replay sub_82591238 (the renderer drawing the chunks handed to the "
              "queue in its order) are always ours");

namespace rq = graphics::render_queue;

rq::GuestCall hooks::RenderQueueCall(lifted::Regs& ctx) {
  // The call's arguments are built from values in registers, each 16-byte
  // pair of r3..r10 written as one store (setting ctx.r3..r5 one by one and
  // then copying the registers out with ToArgs stalled when the replay made
  // ~17,500 calls a frame). The same values as ToArgs would give, and `ctx`
  // updated as before.
  return [&ctx](uint32_t function, uint32_t sp, uint32_t return_address, int count,
                      uint64_t r3, uint64_t r4, uint64_t r5) {
    const uint64_t stack = ctx.r1.u64;
    const uint64_t a3 = count > 0 ? r3 : ctx.r3.u64;
    const uint64_t a4 = count > 1 ? r4 : ctx.r4.u64;
    const uint64_t a5 = count > 2 ? r5 : ctx.r5.u64;
    lifted::Args args;
    args.r1 = sp;
    args.r13 = ctx.r13.u64;
    auto pair = [](uint64_t* to, uint64_t low, uint64_t high) {
#if defined(__SSE2__)
      _mm_storeu_si128(reinterpret_cast<__m128i*>(to),
                       _mm_set_epi64x(int64_t(high), int64_t(low)));
#else
      to[0] = low;
      to[1] = high;
#endif
    };
    pair(&args.r[0], a3, a4);
    pair(&args.r[2], a5, ctx.r6.u64);
    pair(&args.r[4], ctx.r7.u64, ctx.r8.u64);
    pair(&args.r[6], ctx.r9.u64, ctx.r10.u64);
    // f1 (and f2 with it) read 8 bytes at a time: the last call's Apply has
    // just stored f1 alone. f3..f12 in 16-byte pairs, f13 alone.
    const lifted::Temp* f = &ctx.f1;
#if defined(__SSE2__)
    __m128d f1;  // an 8-byte load the compiler can't widen into f1 and f2's
    __asm__("movsd %1, %0" : "=x"(f1) : "m"(ctx.f1.f64));
    _mm_storeu_pd(&args.f[0], _mm_loadh_pd(f1, &ctx.f2.f64));
    for (int i = 2; i < 12; i += 2) {
      _mm_storeu_pd(&args.f[i], _mm_loadu_pd(&f[i].f64));
    }
    args.f[12] = f[12].f64;
#else
    args.f[0] = ctx.f1.f64;
    args.f[1] = ctx.f2.f64;
    for (int i = 2; i < 13; i++) {
      args.f[i] = f[i].f64;
    }
#endif
    args.lr = return_address;
    args.r31 = ctx.caller_r31;
    ctx.r1.u64 = sp;
    ctx.r3.u64 = a3;
    ctx.r4.u64 = a4;
    ctx.r5.u64 = a5;
    ctx.lr = return_address;
    ctx.ctr.u64 = function;
    ctx.Apply(lifted::Call(function, args));
    ctx.r1.u64 = stack;
    ctx.fpscr.disableFlushMode();
    return rq::CallResult{ctx.r3.u64, ctx.f1.f64};
  };
}

void hooks::NativeRenderQueueClearRecording(lifted::Regs& ctx) {
  ctx.r3.u64 = rq::ClearRecording(ctx.r3.u32, ctx.r1.u32, RenderQueueCall(ctx));
}

void hooks::NativeRenderQueueInit(lifted::Regs& ctx) {
  ctx.r3.u64 = rq::Init(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32, RenderQueueCall(ctx));
}

rq::DebugPrintfCall hooks::RenderQueuePrintf(lifted::Regs& ctx) {
  return [&ctx](uint32_t frame, uint32_t return_address, uint64_t r3, uint64_t r4, uint64_t r5,
                uint64_t r6, double f1) {
    // As the original calls it: the float mode set, r7 to r10 and the other
    // floats as they are; after it, r4 to r6 as set and f1 its answer for
    // what follows.
    lifted::ScalarFloatMode();
    lifted::Args args = ctx.ToArgs();
    args.r1 = frame;
    args.r[0] = r3;
    args.r[1] = r4;
    args.r[2] = r5;
    args.r[3] = r6;
    args.f[0] = f1;
    args.lr = return_address;
    const lifted::Result result = lifted::Call(0x825A1318, args);  // DebugPrintf
    ctx.r4.u64 = r4;
    ctx.r5.u64 = r5;
    ctx.r6.u64 = r6;
    ctx.f1.f64 = result.f1;
    lifted::ScalarFloatMode();
    ctx.fpscr.disableFlushMode();
    return rq::CallResult{result.r3, result.f1};
  };
}

void hooks::NativeRenderQueueAdd(lifted::Regs& ctx) {
  ctx.r3.u64 = rq::Add(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.f1.f64, ctx.r1.u32,
                       RenderQueuePrintf(ctx));
}

// Add: r3 = the queue, r4 = the chunk, r5 = the bucket, f1 = the key.
// Always ours: the original adds to its pass list for the replay of 360
// commands, which is gone.
ITC_NATIVE_ENTRY_ALWAYS(8258EDC8) {
  ctx.fpscr.disableFlushMode();
  hooks::NativeRenderQueueAdd(ctx);
}

// PtrVector::PushBack: r3 = the vector, r4 = the value's address. Insert
// (sub_825911C8) has no adapter: only PushBack calls it.
ITC_NATIVE_ENTRY_ALWAYS(82591540) {
  
  if (ITC_FLAG(native_render_queue)) {
    if (const auto r3 = rq::PushBack(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32,
                                     hooks::ModelsNativeLifetime())) {
      ctx.r3.u64 = *r3;
      return;
    }
  }
  lifted::original::c82591540(ctx);
}

void hooks::NativeRenderQueueReplay(lifted::Regs& ctx) {
  rq::Replay(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r1.u32, RenderQueueCall(ctx));
}

// Replay: r3 = the queue, r4 = the device, r5 = the video output. Always
// ours: the original walks the chunks' 360 commands, whose handlers are
// gone.
ITC_NATIVE_ENTRY_ALWAYS(82591238) {
  ctx.fpscr.disableFlushMode();
  hooks::NativeRenderQueueReplay(ctx);
}

// Init: r3 = the queue, r4 = the device.
ITC_NATIVE_ENTRY(8258ED00, ITC_FLAG(native_render_queue)) {
  hooks::NativeRenderQueueInit(ctx);
}

// ClearRecording: r3 = the queue.
ITC_NATIVE_ENTRY_ALWAYS(8258ED78) {
  
  debug::MenuSelectionScan_Before();
  if (ITC_FLAG(native_render_queue)) {
    ctx.fpscr.disableFlushMode();
    hooks::NativeRenderQueueClearRecording(ctx);
  } else {
    lifted::original::c8258ED78(ctx);
  }
  debug::MenuSelectionScan_After("call", 0x8258ED78);
}

// Flip: r3 = the queue, left as given.
ITC_NATIVE_ENTRY_ALWAYS(8258E5E0) {
  
  debug::MenuSelectionScan_Before();
  if (ITC_FLAG(native_render_queue)) {
    rq::Flip(ctx.r3.u32);
  } else {
    lifted::original::c8258E5E0(ctx);
  }
  debug::MenuSelectionScan_After("call", 0x8258E5E0);
}

// Recording and Replaying: r3 = the queue; r3 = the list.
ITC_NATIVE_ENTRY(8258E5F8, ITC_FLAG(native_render_queue)) {
  ctx.r3.u64 = rq::Recording(ctx.r3.u32);
}

ITC_NATIVE_ENTRY(8258E618, ITC_FLAG(native_render_queue)) {
  ctx.r3.u64 = rq::Replaying(ctx.r3.u32);
}

// QueueEntry::Sequence: r3 = the entry; f1 = the float at +8.
ITC_NATIVE_ENTRY(8258E5C0, ITC_FLAG(native_render_queue)) {
  ctx.fpscr.disableFlushMode();
  ctx.f1.f64 = double(rq::Sequence(ctx.r3.u32));
}

// PassList::~PassList (the deleting destructor, vtable 0x8206CB88 slot 0):
// r3 = the list, r4 = the flags; r3 the list as given.
ITC_NATIVE_ENTRY_ALWAYS(82590C48) {
  const uint64_t list = ctx.r3.u64;
  rq::PassListDestroy(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32, hooks::RenderQueueCall(ctx));
  ctx.r3.u64 = list;
}

// RenderQueue::~RenderQueue: r3 = the queue; r3 as the original leaves it.
ITC_NATIVE_ENTRY_ALWAYS(82590DE0) {
  ctx.r3.u64 = rq::Destroy(ctx.r3.u32, ctx.r1.u32, hooks::RenderQueueCall(ctx));
}

// Accessory::DrawShape (sub_820EF790): recorded its groups into the 360
// command list (Model::RecordShape, Accessory::RecordEntry) for the render
// queue, from the constants its caller had recorded (r5 to r7: chunks of the
// list, gone). Its only caller, Accessory::DrawShapes, is ours and draws each
// shape through our lists itself (scenery_lists::AccessoryDrawShape, from the
// matrices those constants were made of), so nothing calls this entry: a
// stop, named.
ITC_NATIVE_ENTRY_ALWAYS(820EF790) { base::Unreached("sub_820EF790 Accessory::DrawShape"); }

// PassList::Add (sub_8258EB88): only RenderQueue::Add's original called it,
// which no longer runs (Add is always ours, above); the pass lists' items
// fed the replay of 360 commands, which is gone. Reaching it stops the
// program, named.
ITC_NATIVE_ENTRY_ALWAYS(8258EB88) {
  ITC_LOG_ERROR("PassList::Add (sub_8258EB88) called from {:08X}: only the replay of 360 "
                "commands read the pass lists, and it's gone",
                uint32_t(ctx.lr));
  std::abort();
}
