// The graphics library's command list natively: adapters in front of
// src/command_list/command_list.cpp (docs/functions/command-list.md).
// AllocateSlots's adapter is in src/interpolation/blend_state.cpp. Where the
// original would print its debug message (a nested chunk, a full list),
// the adapters run the original instead (never seen in play); the
// allocators' header slots, host order since 2026-12-14, are stored by the
// adapters themselves (AllocateAsOriginal).

#include "guest.h"
#include "lifted/entries.h"
#include "lifted/names.h"
#include "lifted/originals.h"
#include "lifted/regs.h"
#include "hooks/native_entry.h"

#include "base/flags.h"
#include "command_list/command_list.h"

ITC_FLAG_BOOL(native_command_list, true, "ITC",
              "Run the graphics library's command list functions (CommandList's constructor "
              "sub_8258C960, Flip sub_8258C9C0, BeginTick sub_8258C998, OpenChunk "
              "sub_8258C9D0, CloseChunk sub_8258CA50, ChunkSlots sub_8258CA88, "
              "AllocateVertices sub_8258CB08, AllocateBytes sub_8258CB98, AllocateResolve "
              "sub_8258CC30) natively instead of through the translated code (same results; "
              "checked by --run_harnesses=command_list)");

// AllocateSlots's diagnostics (blend_state.cpp) see the header slots the
// originals allocate through it: with any of them on, the originals' steps
// run (AllocateAsOriginal below: the header stored in host order, as the
// slots are; command_list.h).
ITC_FLAG_DECLARE(bool, log_overlay_uploads);
ITC_FLAG_DECLARE(bool, log_slot_callers);
ITC_FLAG_DECLARE(bool, log_recording_by_pass);

namespace {
bool SlotDiagnostics() {
  return ITC_FLAG(log_overlay_uploads) || ITC_FLAG(log_slot_callers) ||
         ITC_FLAG(log_recording_by_pass);
}
}  // namespace

// CommandList::CommandList: r3 = list.
ITC_NATIVE_ENTRY(8258C960, ITC_FLAG(native_command_list)) {
  command_list::Construct(ctx.r3.u32);
}

// CommandList::Flip: r3 = list.
ITC_NATIVE_ENTRY(8258C9C0, ITC_FLAG(native_command_list)) {
  command_list::Flip(ctx.r3.u32);
}

// CommandList::BeginTick: r3 = list. Always ours (the flag aside: the same
// stores as the original's), to note the slot memory's range for
// command_list::Contains.
ITC_NATIVE_ENTRY_ALWAYS(8258C998) { command_list::BeginTick(ctx.r3.u32); }

// CommandList::OpenChunk: r3 = list.
ITC_NATIVE_ENTRY_ALWAYS(8258C9D0) {
  
  if (!ITC_FLAG(native_command_list) ||
      command_list::OpenChunk(ctx.r3.u32) == command_list::OpenResult::kNested) {
    lifted::original::c8258C9D0(ctx);
  }
}

// CommandList::CloseChunk: r3 = list.
ITC_NATIVE_ENTRY(8258CA50, ITC_FLAG(native_command_list)) {
  command_list::CloseChunk(ctx.r3.u32);
}

// CommandList::ChunkSlots: r3 = list; returns the last chunk's slots.
ITC_NATIVE_ENTRY(8258CA88, ITC_FLAG(native_command_list)) {
  ctx.r3.s64 = command_list::ChunkSlots(ctx.r3.u32);
}

namespace {

// CommandList::AllocateSlots through its entry (the adapter in
// blend_state.cpp, with its diagnostics and the original's message on a
// full list).
uint32_t AllocateThroughEntry(lifted::Regs& ctx, uint32_t list, uint32_t count) {
  ctx.r3.u64 = list;
  ctx.r4.u64 = count;
  lifted::Enter(ctx, game::CommandList::AllocateSlots);
  return ctx.r3.u32;
}

// The originals' steps where ours declines (the flag off, a full list, the
// slot diagnostics): the header slot through AllocateSlots' entry, [id,
// arg1] stored in host order (the original's stw would store them in the
// 360's: the slots are host order; at 0 for a full header as the original,
// which stops the program), then the payload's slots through the entry.
// Returns the payload's first slot.
uint32_t AllocateAsOriginal(lifted::Regs& ctx, uint32_t list, uint32_t slots, bool header,
                            uint32_t id, uint32_t arg1) {
  if (header) {
    const uint32_t slot = AllocateThroughEntry(ctx, list, 1);
    command_list::Store(slot + 4, arg1);
    command_list::Store(slot + 0, id);
  }
  return AllocateThroughEntry(ctx, list, slots);
}

}  // namespace

// CommandList::AllocateVertices: r3 = list, r4 = vertex count, r5 (byte) =
// with a header; returns the vertices' first slot.
ITC_NATIVE_ENTRY_ALWAYS(8258CB08) {
  const uint32_t list = ctx.r3.u32, count = ctx.r4.u32;
  const bool header = (ctx.r5.u32 & 0xFF) != 0;
  uint32_t first = 0;
  if (ITC_FLAG(native_command_list) && !(header && SlotDiagnostics())) {
    first = command_list::AllocateVertices(list, count, header);
  }
  if (first == 0) {
    first = AllocateAsOriginal(ctx, list, (count * 24 + 15) >> 4, header, 5, count);
  }
  ctx.r3.u64 = first;
}

// CommandList::AllocateBytes: r3 = list, r4 = bytes, r5 (byte) = with a
// header; returns the first slot.
ITC_NATIVE_ENTRY_ALWAYS(8258CB98) {
  const uint32_t list = ctx.r3.u32, bytes = ctx.r4.u32;
  const bool header = (ctx.r5.u32 & 0xFF) != 0;
  uint32_t first = 0;
  if (ITC_FLAG(native_command_list) && !(header && SlotDiagnostics())) {
    first = command_list::AllocateBytes(list, bytes, header);
  }
  if (first == 0) {
    const uint32_t slots = (bytes + 15) >> 4;
    first = AllocateAsOriginal(ctx, list, slots, header, 21, slots);
  }
  ctx.r3.u64 = first;
}

// CommandList::AllocateResolve: r3 = list, r4 (byte) = with a header; returns
// the resolve item's first slot.
ITC_NATIVE_ENTRY_ALWAYS(8258CC30) {
  const uint32_t list = ctx.r3.u32;
  const bool header = (ctx.r4.u32 & 0xFF) != 0;
  uint32_t first = 0;
  if (ITC_FLAG(native_command_list) && !(header && SlotDiagnostics())) {
    first = command_list::AllocateResolve(list, header);
  }
  if (first == 0) {
    first = AllocateAsOriginal(ctx, list, 5, header, 25, 5);
  }
  ctx.r3.u64 = first;
}
