// The graphics library's command list natively: adapters in front of
// src/command_list/command_list.cpp (docs/functions/command-list.md).
// Where the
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
#include "base/log.h"
#include "command_list/command_list.h"
#include "frame_pacing/game_messages.h"

#include <chrono>
#include <map>
#include <mutex>
#include <tuple>

ITC_FLAG_BOOL(native_command_list, true, "ITC",
              "Run the graphics library's command list functions (CommandList's constructor "
              "sub_8258C960, Flip sub_8258C9C0, BeginTick sub_8258C998, OpenChunk "
              "sub_8258C9D0, CloseChunk sub_8258CA50, ChunkSlots sub_8258CA88, "
              "AllocateVertices sub_8258CB08, AllocateBytes sub_8258CB98, AllocateResolve "
              "sub_8258CC30) natively instead of through the translated code (same results; "
              "checked by --run_harnesses=command_list)");

// AllocateSlots's diagnostics (below) see the header slots the originals
// allocate through it: with any of them on, the originals' steps run
// (AllocateAsOriginal below: the header stored in host order, as the slots
// are; command_list.h).
ITC_FLAG_BOOL(log_recording_by_pass, false, "ITC",
              "Log, for each code allocating command slots, its allocations per logic "
              "pass and per render-only pass (in races), every 2 s");
ITC_FLAG_BOOL(native_allocate_slots, true, "ITC",
              "Allocate command list slots natively instead of through the translated "
              "CommandList::AllocateSlots (same results, without its guest stack frame)");
ITC_FLAG_BOOL(log_slot_callers, false, "ITC",
              "Log which code allocates command list slots for constants, once a second");

namespace {
bool SlotDiagnostics() {
  return ITC_FLAG(log_slot_callers) || ITC_FLAG(log_recording_by_pass);
}

std::mutex g_slot_callers_mutex;
std::map<std::tuple<uint32_t, uint32_t, bool>, int> g_slot_callers;
std::chrono::steady_clock::time_point g_slot_callers_logged{};

// AllocateSlots' diagnostics, kept out of the entry so its fast path needs
// no stack frame.
[[gnu::noinline]] void AllocateSlots_Diagnostics(uint32_t count, uint32_t caller) {
  if (ITC_FLAG(log_recording_by_pass) && frame_pacing::GameMessages_InRace()) {
    static std::map<uint32_t, std::pair<uint64_t, uint64_t>> by_caller;  // logic, render-only
    static uint64_t logic_start = 0, render_start = 0;
    static auto last = std::chrono::steady_clock::now();
    auto& entry = by_caller[caller];
    (frame_pacing::GameMessages_IsRenderOnlyPass() ? entry.second : entry.first)++;
    auto now = std::chrono::steady_clock::now();
    if (now - last >= std::chrono::seconds(2)) {
      last = now;
      uint64_t logic, render;
      frame_pacing::GameMessages_PassCounts(logic, render);
      double logic_passes = double(std::max<uint64_t>(logic - logic_start, 1));
      double render_passes = double(std::max<uint64_t>(render - render_start, 1));
      for (const auto& [who, n] : by_caller) {
        double per_logic = n.first / logic_passes, per_render = n.second / render_passes;
        if (per_logic > per_render + 0.5) {
          ITC_LOG_INFO("recording by pass: {:08X}: {:.1f} per logic pass, {:.1f} per render-only pass",
                       who, per_logic, per_render);
        }
      }
      ITC_LOG_INFO("recording by pass: {} logic, {} render-only passes", logic - logic_start,
                   render - render_start);
      by_caller.clear();
      logic_start = logic;
      render_start = render;
    }
  }
  if (!ITC_FLAG(log_slot_callers) || (count != 4 && count != 9)) {
    return;
  }
  std::lock_guard lock(g_slot_callers_mutex);
  g_slot_callers[{caller, count, frame_pacing::GameMessages_IsRenderOnlyPass()}]++;
  auto now = std::chrono::steady_clock::now();
  if (now - g_slot_callers_logged >= std::chrono::seconds(1)) {
    for (const auto& [key, n] : g_slot_callers) {
      ITC_LOG_INFO("slot callers: {:08X} x{} {} pass: {} calls", std::get<0>(key), std::get<1>(key),
                   std::get<2>(key) ? "render-only" : "logic", n);
    }
    g_slot_callers.clear();
    g_slot_callers_logged = now;
  }
}
}  // namespace

// CommandList::AllocateSlots: r3 = list, r4 = slot count; returns r3 = the
// first slot (16 bytes each), or 0 if the list is full. Done without the
// original's stack frame, leaving the registers it changes as it would; a
// full list goes to the original (it prints a message and returns 0). The
// allocation is plain C++ (src/command_list/command_list.h), which the other
// allocators call directly.
ITC_NATIVE_ENTRY_ALWAYS(8258CAA0) {
  const uint32_t count = ctx.r4.u32;
  uint32_t first = 0;
  if (ITC_FLAG(native_allocate_slots)) {
    first = command_list::AllocateSlots(ctx.r3.u32, count);
  }
  if (first != 0) {
    // (cr6, r11 and r12 as the original leaves them: leftovers for
    // recompiled callers, none now)
    ctx.r10.u64 = uint64_t(count << 4) + first;
    ctx.r9.u64 = count << 4;
    ctx.r3.u64 = first;
  } else {
    lifted::original::c8258CAA0(ctx);
  }
  if (SlotDiagnostics()) [[unlikely]] {
    AllocateSlots_Diagnostics(count, uint32_t(ctx.lr));
  }
}

// CommandList::CommandList: r3 = list.
ITC_NATIVE_ENTRY(8258C960, ITC_FLAG(native_command_list)) {
  command_list::Construct(ctx.r3.u32);
}

// CommandList::Flip: r3 = list.
ITC_NATIVE_ENTRY(8258C9C0, ITC_FLAG(native_command_list)) {
  command_list::Flip(ctx.r3.u32);
}

// CommandList::BeginTick: r3 = list.
ITC_NATIVE_ENTRY(8258C998, ITC_FLAG(native_command_list)) {
  command_list::BeginTick(ctx.r3.u32);
}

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

// CommandList::AllocateSlots through its entry (the adapter above, with its
// diagnostics and the original's message on a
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
