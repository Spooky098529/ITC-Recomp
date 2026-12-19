// The game's render queue's entries (the vtable 0x8206CB8C at Scene + 64),
// forwarding to draws::DrawOrder (src/draws/draw_order.h). The game's own
// calls through the vtable's slots (lifted code, the native adapters'
// guest calls, lifted::TryDirect for Add) land here; Scene::Scene,
// Scene::Update and Scene::Draw call DrawOrder directly
// (src/frame_driver/). The slots nothing calls any more are named stops.

#include "hooks/draw_order.h"

#include "hooks/native_entry.h"
#include "lifted/entries.h"

#include "base/log.h"
#include "base/unreached.h"
#include "debug/menu_selection_scan.h"
#include "draws/draw_order.h"

uint64_t hooks::DrawOrderAdd(uint32_t queue, uint32_t chunk, uint32_t bucket, double key) {
  const bool placed = draws::DrawOrder::Get().Add(chunk, bucket, float(key));
  if (chunk == 0) {
    return queue;
  }
  return placed ? 1 : 0;
}

// RenderQueue::RenderQueue: r3 = the queue (Scene + 64), as given.
ITC_NATIVE_ENTRY_ALWAYS(825915E0) { draws::DrawOrder::Construct(ctx.r3.u32); }

// Init (slot 0): r3 = the queue, r4 = the device; r3 = the depth surface.
ITC_NATIVE_ENTRY_ALWAYS(8258ED00) {
  draws::DrawOrder& order = draws::DrawOrder::Get();
  order.SaveDefaultTargets(ctx.r4.u32);
  ctx.r3.u64 = order.DefaultDepth();
}

// ClearRecording (slot 2): r3 = the queue, as given. Inside
// --find_menu_selection's wrap.
ITC_NATIVE_ENTRY_ALWAYS(8258ED78) {
  debug::MenuSelectionScan_Before();
  draws::DrawOrder::Get().Clear();
  debug::MenuSelectionScan_After("call", 0x8258ED78);
}

// Add (slot 4): r3 = the queue, r4 = the chunk, r5 = the bucket, f1 = the
// key (lifted::TryDirect calls hooks::DrawOrderAdd likewise).
ITC_NATIVE_ENTRY_ALWAYS(8258EDC8) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = hooks::DrawOrderAdd(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.f1.f64);
}

// Replay (slot 5): r3 = the queue, r4 = the device, r5 = the video output.
ITC_NATIVE_ENTRY_ALWAYS(82591238) { draws::DrawOrder::Draw(); }

// Flip (slot 6): toggled a word nothing read; nothing to do.
ITC_NATIVE_ENTRY_ALWAYS(8258E5E0) {}

// ~RenderQueue: the queue is only its vtable word; nothing to free. r3 as
// given.
ITC_NATIVE_ENTRY_ALWAYS(82590DE0) {}

// What only the old queue's own code called (its pass lists, their entries,
// the slots for them): gone with it.
ITC_NATIVE_ENTRY_ALWAYS(8258E5F8) { base::Unreached("sub_8258E5F8 RenderQueue::Recording"); }
ITC_NATIVE_ENTRY_ALWAYS(8258E618) { base::Unreached("sub_8258E618 RenderQueue::Replaying"); }
ITC_NATIVE_ENTRY_ALWAYS(8258E5C0) { base::Unreached("sub_8258E5C0 QueueEntry::Sequence"); }
ITC_NATIVE_ENTRY_ALWAYS(82590C48) { base::Unreached("sub_82590C48 PassList::~PassList"); }
ITC_NATIVE_ENTRY_ALWAYS(8258EB88) { base::Unreached("sub_8258EB88 PassList::Add"); }
ITC_DIRECT_ENTRY(8258EB38) { base::Unreached("sub_8258EB38 PassList::Clear"); }
ITC_DIRECT_ENTRY(82590B38) { base::Unreached("sub_82590B38 PassList::PassList"); }

// Accessory::DrawShape (sub_820EF790): recorded its groups into the 360
// command list (Model::RecordShape, Accessory::RecordEntry) for the render
// queue, from the constants its caller had recorded (r5 to r7: chunks of the
// list, gone). Its only caller, Accessory::DrawShapes, is ours and draws each
// shape through our lists itself (scenery_lists::AccessoryDrawShape, from the
// matrices those constants were made of), so nothing calls this entry: a
// stop, named.
ITC_NATIVE_ENTRY_ALWAYS(820EF790) { base::Unreached("sub_820EF790 Accessory::DrawShape"); }
