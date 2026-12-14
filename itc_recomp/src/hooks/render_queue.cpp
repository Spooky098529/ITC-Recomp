// The render queue's methods natively: adapters in front of
// src/graphics/render_queue.h (docs/functions/device-shaders.md). Each
// leaves r3 as the original does. RenderQueue::Flip and ClearRecording keep
// --find_menu_selection's wrapper (src/debug/menu_selection_scan.cpp
// wrapped them before), around both paths.

#include "hooks/render_queue.h"
#include "hooks/replay_commands.h"
#include "lifted/originals.h"
#include "lifted/names.h"
#include "lifted/entries.h"
#include "lifted/functions.h"
#include "hooks/native_entry.h"

#include "guest.h"

#include "base/flags.h"
#include "debug/menu_selection_scan.h"
#include "graphics/device_shaders.h"
#include "graphics/render_queue.h"
#include "native/refcount.h"
#include "hooks/models.h"
#include "hooks/single_commands.h"
#include "lifted/sdk.h"
#include "schema/accessories.h"
#include "schema/device_shaders.h"

#if defined(__SSE2__)
#include <emmintrin.h>
#endif

ITC_FLAG_BOOL(native_render_queue, true, "ITC",
              "Run the render queue's methods (docs/functions/device-shaders.md: "
              "RenderQueue::Init sub_8258ED00, ClearRecording sub_8258ED78, Flip sub_8258E5E0, "
              "Recording sub_8258E5F8, Replaying sub_8258E618, QueueEntry::Sequence "
              "sub_8258E5C0, Add sub_8258EDC8 with PassList::Add sub_8258EB88; PtrVector::PushBack sub_82591540 with Insert "
              "sub_825911C8, which allocates only with --native_models and the native heap; Replay sub_82591238 "
              "with its sort and the chunk walker, the command handlers called as before, where the "
              "native renderer's wrappers see them) natively instead of through the translated code (the same "
              "writes; guest calls for the drawer's Init and vtable slots that aren't the "
              "queue's own; checked by --run_harnesses=render_queue)");

// Accessory::RecordEntry's entry (src/hooks/command_list_lifted.cpp), until
// tools/entry_list.py lists it in lifted/entries.h.
namespace lifted::entry {
lifted::Result e820EF4E8(const lifted::Args& args);
}

namespace rq = graphics::render_queue;

rq::GuestCall hooks::RenderQueueCall(lifted::Regs& ctx) {
  // The replay calls a command handler ~17,500 times a frame. The call's
  // arguments are built from values in registers, each 16-byte pair of
  // r3..r10 written as one store: setting ctx.r3..r5 one by one and then
  // copying the registers out (ToArgs) read them back 16 bytes at a time,
  // which the store buffer can't forward from two 8-byte stores, a stall on
  // every call (2026-11-29: ~16% of the render thread; the same with f1,
  // which the last call's Apply stores alone). The same values as ToArgs
  // would give, and `ctx` updated as before.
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
                       RenderQueueCall(ctx), RenderQueuePrintf(ctx));
}

// Add: r3 = the queue, r4 = the chunk, r5 = the bucket, f1 = the key.
// PassList::Add (sub_8258EB88) has no adapter: only Add calls it.
ITC_NATIVE_ENTRY(8258EDC8, ITC_FLAG(native_render_queue)) {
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
  const rq::DirectReplay outer = rq::t_direct_replay;
  rq::t_direct_replay = {&hooks::DirectReplayCommands, &ctx};
  graphics::device_shaders::BeginDeferredShaderRefs();
  rq::Replay(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r1.u32, RenderQueueCall(ctx),
             SingleCommands(ctx));
  // The shader references the replay left out, settled: Release's common
  // path lock-free, its path to 0 (never seen) through its entry on a copy
  // of the replay's registers (its frame done).
  graphics::device_shaders::EndDeferredShaderRefs([&ctx](uint32_t resource) -> uint32_t {
    if (const std::optional<uint32_t> count = refcount::TryRelease(resource)) {
      return *count;
    }
    lifted::Regs regs = ctx;
    regs.r3.u64 = resource;
    regs.lr = 0x822A883C;
    lifted::Enter(regs, game::Resource::Release);
    return regs.r3.u32;
  });
  rq::t_direct_replay = outer;
}

// Replay: r3 = the queue, r4 = the device, r5 = the video output. Its
// callees (Partition sub_8258EC38, QuickSort sub_82590CB0, ChunkChain::Run
// sub_8258EE98 and the walkers sub_8258E630, sub_8258E780, sub_8258E7E8,
// sub_8258E868) have no adapters: only Replay calls them.
ITC_NATIVE_ENTRY(82591238, ITC_FLAG(native_render_queue)) {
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

namespace {

// The render queue's sort keys Model::Draw's groups use (course-scenery.md's
// key_a and key_b, car-draw.md's key_group0 and key_group1) and the queue
// the accessories record into.
constexpr uint32_t kKeyGroup0 = 0x8296B90C;
constexpr uint32_t kKeyGroup1 = 0x8296B900;
constexpr uint32_t kDrawQueue = 0x8296B91C;

// Accessory::DrawShape (sub_820EF790, never seen in play; its only caller
// Accessory::DrawShapes, lifted), as Model::DrawShape with its own entries:
// `accessory` (r3), `shape` (r4), `constants` (r5), `lights` (r6),
// `depth_constants` (r7), `depth_pass` (r9), `depth_key0` (r10), the
// caller's stack word at sp + 84 (`depth_key1`) and `depth` (f1). The keys
// at kKeyGroup0 and kKeyGroup1 raised by the shape's +436, each at most 682,
// and put back at the end. For group 0 and then group 1 with materials
// (Model::MaterialCount): Model::RecordShape(accessory, shape, group, 1, 0,
// 0), Accessory::RecordEntry(constants, lights, that) handed to the queue's
// slot 4 (RenderQueue::Add; f1 = -depth for group 0, depth for group 1, the
// group's raised key); with `depth_pass`, also the depth pass's entry
// (group 0 Model::RecordShapeDepth, group 1 Model::RecordShape with r6 = 0;
// RecordEntry(depth_constants, lights, that), f1 = 0.0, key `depth_key0` or
// `depth_key1`). In its 208-byte frame; every call gets the registers the
// original's leaves (the callees read only their own, but the original's
// are passed on as they are), and r3 and f1 are what the last call left.
lifted::Result AccessoryDrawShape(uint64_t sp, uint64_t r13, uint64_t accessory, uint64_t shape,
                                  uint64_t constants, uint64_t lights, uint64_t depth_constants,
                                  uint64_t depth_pass, uint64_t depth_key0, double depth) {
  lifted::ScalarFloatMode();
  const uint32_t frame = uint32_t(sp) - 208;
  guest::StoreU32(frame, uint32_t(sp));
  const uint32_t shapes = guest::LoadU32(schema::Accessory(uint32_t(accessory)).shapes_address());
  const uint32_t raise = guest::LoadU32(uint32_t(shape * 544 + shapes) + 436);
  const uint32_t saved_key0 = guest::LoadU32(kKeyGroup0);
  const uint32_t saved_key1 = guest::LoadU32(kKeyGroup1);
  // cmplwi on the low words; the sums are 64-bit registers (r10 is passed on).
  uint64_t key0 = uint64_t(raise) + saved_key0;
  if (uint32_t(key0) > 682) key0 = 682;
  uint64_t key1 = uint64_t(raise) + saved_key1;
  if (uint32_t(key1) > 682) key1 = 682;

  // The registers the original passes (r3 to r10, f1; f2 to f13 are 0 in
  // it), from its frame, with its r31 (the accessory).
  lifted::Args a;
  a.r1 = frame;
  a.r13 = r13;
  uint64_t* const r = a.r;  // r[0] = r3 ... r[7] = r10
  r[0] = accessory;
  r[1] = shape;
  r[2] = constants;
  r[3] = lights;
  r[4] = depth_constants;
  r[5] = 0;  // r8: not one of the original's arguments, 0 in it
  r[6] = depth_pass;
  r[7] = key1;
  a.f[0] = depth;
  a.r31 = uint32_t(accessory);
  auto apply = [&](const lifted::Result& o) {
    r[0] = o.r3;
    a.f[0] = o.f1;
  };
  auto at = [&](uint32_t return_address) -> const lifted::Args& {
    a.lr = return_address;
    return a;
  };
  // Accessory::RecordEntry (sub_820EF4E8), called with r4 to r9 and f1 as
  // they are: its entry (src/hooks/command_list_lifted.cpp, writing the
  // command list's host-order slots), not the lifted body, which stores
  // them in 360 order. r3 isn't one of its arguments: passed as it is.
  auto record_entry = [&]() {
    lifted::Args e;
    e.r1 = frame;
    e.r13 = r13;
    for (int i = 0; i < 8; i++) {
      e.r[i] = r[i];
    }
    e.f[0] = a.f[0];
    e.lr = 0;
    e.r31 = 0;
    apply(lifted::entry::e820EF4E8(e));
  };
  // The queue's slot 4 (RenderQueue::Add), the queue read again each time.
  auto add = [&](uint32_t return_address) {
    r[0] = guest::LoadU32(kDrawQueue);
    const uint32_t slot =
        schema::RenderQueueVtable(lifted::VtableWord(uint32_t(r[0]))).add();
    apply(lifted::Call(slot, at(return_address)));
  };

  r[2] = 0;
  guest::StoreU32(kKeyGroup0, uint32_t(key0));
  r[1] = shape;
  guest::StoreU32(kKeyGroup1, uint32_t(key1));
  r[0] = accessory;
  apply(lifted::entry::e82594AD8(at(0x820EF81C)));  // Model::MaterialCount
  lifted::ScalarFloatMode();
  const double zero = double(schema::DeviceShadersGlobals::zero());
  if (int32_t(r[0]) > 0) {
    r[5] = 0;
    const uint32_t key = guest::LoadU32(kKeyGroup0);
    r[4] = 0;
    r[3] = 1;
    r[2] = 0;
    r[1] = shape;
    r[0] = accessory;
    apply(lifted::entry::e82595550(at(0x820EF850)));  // Model::RecordShape
    r[3] = r[0];
    r[2] = lights;
    r[1] = constants;
    r[0] = accessory;
    record_entry();
    r[1] = r[0];
    lifted::ScalarFloatMode();
    a.f[0] = std::bit_cast<double>(std::bit_cast<uint64_t>(depth) ^ 0x8000000000000000ull);
    r[2] = key;
    add(0x820EF884);
    if (uint32_t(depth_pass) != 0) {
      r[5] = 0;
      r[4] = 0;
      r[3] = 0;
      r[2] = 0;
      r[1] = shape;
      r[0] = accessory;
      apply(lifted::entry::e825960D0(at(0x820EF8A8)));  // Model::RecordShapeDepth
      r[3] = r[0];
      r[2] = lights;
      r[1] = depth_constants;
      r[0] = accessory;
      record_entry();
      r[1] = r[0];
      lifted::ScalarFloatMode();
      a.f[0] = zero;
      r[2] = depth_key0;
      add(0x820EF8DC);
    }
  }
  r[2] = 1;
  r[1] = shape;
  r[0] = accessory;
  apply(lifted::entry::e82594AD8(at(0x820EF8EC)));  // Model::MaterialCount
  if (int32_t(r[0]) > 0) {
    r[5] = 0;
    const uint32_t key = guest::LoadU32(kKeyGroup1);
    r[4] = 0;
    r[3] = 1;
    r[2] = 1;
    r[1] = shape;
    r[0] = accessory;
    apply(lifted::entry::e82595550(at(0x820EF914)));  // Model::RecordShape
    r[3] = r[0];
    r[2] = lights;
    r[1] = constants;
    r[0] = accessory;
    record_entry();
    r[1] = r[0];
    lifted::ScalarFloatMode();
    a.f[0] = depth;
    r[2] = key;
    add(0x820EF948);
    if (uint32_t(depth_pass) != 0) {
      r[5] = 0;
      r[4] = 0;
      r[3] = 0;
      r[2] = 1;
      r[1] = shape;
      r[0] = accessory;
      apply(lifted::entry::e82595550(at(0x820EF96C)));  // Model::RecordShape
      r[3] = r[0];
      r[2] = lights;
      r[1] = depth_constants;
      r[0] = accessory;
      record_entry();
      r[1] = r[0];
      lifted::ScalarFloatMode();
      a.f[0] = zero;
      r[2] = guest::LoadU32(uint32_t(sp) + 84);  // the caller's stack word
      add(0x820EF9A0);
    }
  }
  guest::StoreU32(kKeyGroup0, saved_key0);
  guest::StoreU32(kKeyGroup1, saved_key1);
  lifted::ScalarFloatMode();
  return {r[0], a.f[0]};
}

}  // namespace

// Accessory::DrawShape: r3 = the accessory, r4 = the shape, r5, r6, r7 the
// constants, r9 the depth pass, r10 its key, f1 the depth (the second key
// a stack word); r3 and f1 as the last call left them.
ITC_NATIVE_ENTRY_ALWAYS(820EF790) {
  ctx.Apply(AccessoryDrawShape(ctx.r1.u64, ctx.r13.u64, ctx.r3.u64, ctx.r4.u64, ctx.r5.u64,
                               ctx.r6.u64, ctx.r7.u64, ctx.r9.u64, ctx.r10.u64, ctx.f1.f64));
}
