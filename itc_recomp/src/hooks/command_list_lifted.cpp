// Lifted functions that recorded into the 360 command list (gone,
// docs/archived_docs/shader-rework.md, step 5), made native over their dispatch entries:
// Movie::OnTick (seen in play: it draws the playing movie's frame through a
// pass list of ours), and named stops for those never seen in play
// (Accessory::RecordEntry, sub_821356B0, DebugText's draw).
//
// For these entries to run, the lifted functions must leave the batches'
// registration tables (the registration lines taken out of the batch,
// `tools/lift.py reemit`, then `tools/entry_list.py` after a build): until
// then a batch registers the same address, and lifted::RegisterEntry keeps
// the first.

#include "hooks/native_entry.h"

#include "base/log.h"
#include "base/unreached.h"
#include "draws/frame/frame.h"
#include "guest.h"
#include "lifted/entries.h"
#include "lifted/lifted.h"
#include "lifted/names.h"
#include "lifted/regs.h"
#include "lifted/sdk.h"
#include "schema/movies.h"

#include <cstdint>

namespace {

// The lifted bodies' call arguments (LIFTED_ARGS in src/lifted/batch_*.cpp):
// every argument register, the return address and r31.
#define CL_LIFTED_ARGS(lr, r31)                                                    \
  lifted::Args {                                                                   \
    r1, r13, {r3, r4, r5, r6, r7, r8, r9, r10},                                    \
        {f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12, f13}, {}, uint32_t(lr), \
        uint32_t(r31)                                                              \
  }

// The 360-order float at a guest address, as a lifted lfs loads it.
double LoadSingle(uint32_t address) {
  lifted::ScalarFloatMode();
  lifted::Temp temp{};
  temp.u32 = guest::LoadU32(address);
  return double(temp.f32);
}

// sub_820AE688 Movie::OnTick (r3 = the movie): while the movie is in state 2
// or 3, records its frame (the original: command 28 [28, the movie] in a
// chunk of singles; now a pass list's op, draws/frame/frame.h), handed to
// the queue the framework's interface gives (slot 4, key 168, f1 =
// [0x82000A34]).
lifted::Result MovieOnTick(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5,
                           uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10,
                           double f1) {
  ITC_NATIVE_RUNNING("sub_820AE688 Movie::OnTick");
  uint64_t r11 = 0, r28 = 0, r29 = 0, r31 = 0, ctr = 0;
  const double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0,
               f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  // stwu r1,-128(r1)
  const uint32_t ea = uint32_t(r1) - 128;
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | ea;
  r29 = r3;
  r11 = schema::Movie(uint32_t(r29)).state_bits();
  if (int32_t(r11) == 2 || int32_t(r11) == 3) {
    // The framework's interface's slot 3, its slot 2 (the queue). (Its slot
    // 1, the command list the original recorded into, is no longer asked
    // for: the list is gone.)
    r3 = schema::Movie(uint32_t(r29)).framework_interface_bits();
    r11 = guest::LoadU32(lifted::VtableWord(uint32_t(r3)) + 12);
    ctr = r11;
    { const lifted::Result o = lifted::Call(uint32_t(ctr), CL_LIFTED_ARGS(0x820AE6C0, r31)); r3 = o.r3; f1 = o.f1; }
    r31 = r3;
    r11 = lifted::VtableWord(uint32_t(r31));
    r3 = r31;
    r11 = guest::LoadU32(uint32_t(r11) + 8);
    ctr = r11;
    { const lifted::Result o = lifted::Call(uint32_t(ctr), CL_LIFTED_ARGS(0x820AE6EC, r31)); r3 = o.r3; f1 = o.f1; }
    r28 = r3;
    // The frame's draw (Movie::RenderFrame, which the original's command
    // 28 called from a chunk of singles) is an op of a pass list of ours
    // (draws/frame/frame.h), its marker chunk handed to the queue in the
    // chunk's place. The op draws through our player
    // (movies::movie::RenderFrame); with --play_movies_with_ffmpeg off no
    // player was opened, and the movie ends at once.
    draws::frame::Chain chain;
    chain.MovieFrame(uint32_t(r29));
    r31 = chain.Marker();
    r10 = uint64_t(int64_t(-2113929216));  // lis r10,-32256
    r5 = 168;
    r4 = r31;
    r3 = r28;
    f1 = LoadSingle(uint32_t(r10) + 2612);
    r11 = guest::LoadU32(lifted::VtableWord(uint32_t(r28)) + 16);
    ctr = r11;
    { const lifted::Result o = lifted::Call(uint32_t(ctr), CL_LIFTED_ARGS(0x820AE778, r31)); r3 = o.r3; f1 = o.f1; }
  }
  return {r3, f1};
}

#undef CL_LIFTED_ARGS

}  // namespace

// The entries over the lifted functions' dispatch addresses (see the top:
// the batches must stop registering them).
ITC_NATIVE_ENTRY_ALWAYS(820AE688) {
  const lifted::Args a = ctx.ToArgs();
  ctx.Apply(MovieOnTick(a.r1, a.r13, a.r[0], a.r[1], a.r[2], a.r[3], a.r[4], a.r[5], a.r[6],
                        a.r[7], a.f[0]));
}

// sub_820EF4E8 Accessory::RecordEntry (three chunk heads into the command
// list; its only caller Accessory::DrawShape, never seen in play) and
// sub_821356B0 (a post effect's record, a slot of a vtable in the image's
// .rdata; never ran): stops, named.
ITC_NATIVE_ENTRY_ALWAYS(820EF4E8) { base::Unreached("sub_820EF4E8 Accessory::RecordEntry"); }
ITC_NATIVE_ENTRY_ALWAYS(821356B0) { base::Unreached("sub_821356B0 (a post effect's record)"); }

// sub_8258C3A8, DebugText's draw (from DebugText's vtable slot 1,
// sub_82090F88, a printf drawn with the debug font when its job's state is
// 3: never ran): it recorded its text's quads into the command list
// through the lifted sub_8258BFA0 and sub_8258C0B8. Not ported: the
// program stops, named. sub_82090F88 (lifted) calls it
// directly, so this takes over only once lift.py emits that call to this
// entry (entries.h lists it after tools/entry_list.py).
ITC_NATIVE_ENTRY_ALWAYS(8258C3A8) {
  base::Unreached("DebugText's draw (sub_8258C3A8, lifted, never seen in play)");
}
