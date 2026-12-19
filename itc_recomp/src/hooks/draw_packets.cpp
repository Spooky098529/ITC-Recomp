// The graphics library's draws: their GPU packets' writers dropped
// (docs/archived_docs/pc-renderer.md, step 3: no GPU runs the command buffer), and the
// draws themselves stopped (below): only the replay of 360 commands made
// them.

#include "hooks/native_entry.h"
#include "guest.h"

#include "base/log.h"
#include "hooks/command_buffer.h"

#include <cstdlib>

// The draw's packet writers, r3 the device: shader constants (sub_822AE1D0),
// register blocks from the shadow (sub_822ADE30, sub_822ADEF0), fetch
// constants (sub_822AE070), and the HiZ / surface set-up (sub_822ADC08).
// Dropped: r3 left as the device (their callers don't read it);
// sub_822ADC08's is its mask (r4) with bit 8 cleared, as the original's.
ITC_NATIVE_ENTRY_ALWAYS(822AE1D0) { ITC_NATIVE_RUNNING("sub_822AE1D0 (dropped)"); }
ITC_NATIVE_ENTRY_ALWAYS(822ADE30) { ITC_NATIVE_RUNNING("sub_822ADE30 (dropped)"); }
ITC_NATIVE_ENTRY_ALWAYS(822ADEF0) { ITC_NATIVE_RUNNING("sub_822ADEF0 (dropped)"); }
ITC_NATIVE_ENTRY_ALWAYS(822AE070) { ITC_NATIVE_RUNNING("sub_822AE070 (dropped)"); }
ITC_NATIVE_ENTRY_ALWAYS(822ADC08) {
  ITC_NATIVE_RUNNING("sub_822ADC08 (dropped)");
  ctx.r3.u64 = ctx.r4.u64 & ~0x100ull;
}

// Ends the command segment when the buffer is full: the command buffer's
// plain C++ (src/hooks/command_buffer.cpp).
ITC_NATIVE_ENTRY_ALWAYS(8229EF48) {
  hooks::EndCommandSegment(ctx);
}

// The library's draws (DrawIndexedVertices sub_825BE708, DrawVertices
// sub_825BE300, BeginVertices sub_825BD8F0 with EndVertices sub_825BDDA0,
// BeginIndexedVertices sub_825BDDC0): their callers are the render
// commands' handlers (the tables 0x8265EDE0 and 0x8265ED48) and the
// primitive drawer, which only the replay of 360 commands ran; the game
// records none since docs/archived_docs/shader-rework.md's step 5, and the replay is
// gone. Every draw is ours (draws/draws.h): one reaching these would draw
// nothing, so the program stops, named.
namespace {
[[noreturn]] void LibraryDraw(const char* name, uint32_t caller) {
  ITC_LOG_ERROR("native renderer: the library's {} called from {:08X}: only the replay of 360 "
                "commands drew this way, and it's gone (docs/archived_docs/shader-rework.md)",
                name, caller);
  std::abort();
}
}  // namespace

ITC_NATIVE_ENTRY_ALWAYS(825BE708) { LibraryDraw("DrawIndexedVertices", uint32_t(ctx.lr)); }
ITC_NATIVE_ENTRY_ALWAYS(825BE300) { LibraryDraw("DrawVertices", uint32_t(ctx.lr)); }
ITC_NATIVE_ENTRY_ALWAYS(825BD8F0) { LibraryDraw("BeginVertices", uint32_t(ctx.lr)); }
ITC_NATIVE_ENTRY_ALWAYS(825BDDA0) { LibraryDraw("EndVertices", uint32_t(ctx.lr)); }
ITC_NATIVE_ENTRY_ALWAYS(825BDDC0) { LibraryDraw("BeginIndexedVertices", uint32_t(ctx.lr)); }
