// The mode manager's tick services natively: adapters in front of
// src/mode_tick/ (docs/functions/mode-tick.md). Each leaves r3 as the
// original does. Functions reached only from native callers have no
// adapters (the flag switches their callers): SignInWatch::CheckIdle
// (sub_8209ED58), from SignInWatch::Update.

#include "guest.h"
#include "lifted/originals.h"
#include "hooks/native_entry.h"

#include "base/flags.h"
#include "command_list/command_list.h"
#include "hooks/app_start_up.h"
#include "hooks/c_runtime.h"
#include "hooks/direct_slots.h"
#include "hooks/guest_call.h"
#include "hooks/lifted_call.h"
#include "hooks/mode_tick.h"
#include "mode_tick/mode_tick.h"
#include "mode_tick/modes_tick.h"
#include "schema/app_states.h"
#include "lifted/sdk.h"
#include "schema/mode_tick.h"

ITC_FLAG_BOOL(native_modes_tick, true, "ITC",
              "Run the mode manager's tick itself (Modes::Tick sub_82107910, "
              "docs/functions/game-modes.md) natively inside its play time wrap instead of "
              "through the translated code (its callees through their overrides or the "
              "recompiled code; checked by --run_harnesses=mode_tick)");
ITC_FLAG_BOOL(native_mode_tick, true, "ITC",
              "Run the mode manager's tick services (docs/functions/mode-tick.md: "
              "Billboards::FlipRing sub_8209BD18, ScreenFades::Init sub_8209CDE8, FadeIn "
              "sub_8209D038 and FadeOut sub_8209D0C8, Players::SignedInSlot sub_8209F658 and "
              "ActionMappers::SetBlocked sub_8209F318, Modes::SetChecks sub_82106868 (Stages::Copy's "
              "plain C++ called directly), Modes::SetSceneTargetMode sub_82106740 (with "
              "sub_82106778 merged into it), SignInWatch::CheckIdle sub_8209ED58 (no adapter: only "
              "SignInWatch::Update calls it), and "
              "SignInWatch::Update sub_8209EEC8 (with sub_8209F040 merged; wcscpy's and wcscmp's plain "
              "C++ called directly; the prompts' states 1 to 9 the original's), "
              "ScreenFades::Update sub_8209D130 (with ColorRect::Record sub_8217C348 merged; "
              "ScreenFades::RecordScissor sub_8209CE68 and ColorRect::RecordFlat sub_8217A370, no "
              "adapters: only it calls them; their scene getters and render queue submits guest "
              "calls), Music::Play sub_821063B0 (with lstrcmpA sub_82296130 and CompareStringA "
              "sub_82297100, XAPI's, no adapters: only it calls them in play; its player's "
              "slot 4 a guest call), Presence::SetForMode sub_822934B8 Dropped (presence isn't ported: only the "
              "last error its dropped XUserSetContextEx wrapper clears; sub_82293504 merged), "
              "SignInWatch::StaticInit sub_825D9518 (with native atexit)) natively instead of through the "
              "translated code (the same writes; checked by --run_harnesses=mode_tick)");

// Defines an adapter: the body (the arguments after the address) uses `ctx`
// and `base`.
#define ITC_MODE_TICK(address, ...)     \
  ITC_NATIVE_ENTRY(address, ITC_FLAG(native_mode_tick)) { \
    __VA_ARGS__;                        \
  }

using namespace mode_tick;

// Billboards::FlipRing: no arguments.
ITC_MODE_TICK(8209BD18, BillboardsFlipRing())

// ScreenFades::Init: no arguments.
ITC_MODE_TICK(8209CDE8, if (hooks::StartUpRecorded(ctx, 0x8209CDE8)) return; ScreenFadesInit())

// ScreenFades::FadeIn and FadeOut: r3 = the passes, r4, r5, r6 = the color,
// r7 = the layer (r3 left).
ITC_MODE_TICK(8209D038, ScreenFadesFadeIn(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32,
                                          ctx.r6.u32, ctx.r7.u32))
ITC_MODE_TICK(8209D0C8, ScreenFadesFadeOut(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32,
                                           ctx.r6.u32, ctx.r7.u32))

// Players::SignedInSlot: r3 = a player; r3 = the slot or -1 (sign-extended,
// as the original's li).
ITC_MODE_TICK(8209F658, ctx.r3.s64 = PlayersSignedInSlot(ctx.r3.u32))

// ActionMappers::SetBlocked: r3 = the value (left).
ITC_MODE_TICK(8209F318, ActionMappersSetBlocked(ctx.r3.u32))

// Modes::SetChecks: r3 = the holder (not read), r4 = the type; r3 left, but
// for type 1, Stages::Copy's out (the frame's +80, from the original's r1,
// whose high word its stwu leaves). Where Stages::Copy's plain C++ declines,
// the original from the start.
ITC_NATIVE_ENTRY_ALWAYS(82106868) {
  
  const uint32_t frame = ctx.r1.u32 - kSetChecksFrame;
  if (!ITC_FLAG(native_mode_tick) || !ModesSetChecks(ctx.r4.u32, frame)) {
    lifted::original::c82106868(ctx);
    return;
  }
  if (ctx.r4.s32 == 1) {
    ctx.r3.u64 = ((ctx.r1.u64 & 0xFFFFFFFF00000000ull) | frame) + 80;
  }
}

// Modes::SetSceneTargetMode: r3 = the holder (not read), r4 = the type (r3
// left).
ITC_MODE_TICK(82106740, ModesSetSceneTargetMode(ctx.r4.u32))

// Presence::SetForMode: r3 = the type; r3 = 0 where the original's last
// XUserSetContextEx call answers it, else left.
ITC_MODE_TICK(822934B8, if (PresenceSetForMode(ctx.r13.u32, ctx.r3.u32)) ctx.r3.u64 = 0)

// SignInWatch::Update: r3 = 0x826C5B9C, r4 = the mode (both only for the
// prompts' handlers); r3 = the last name's address as wcscpy and memset
// leave it (sign-extended, as the original's addi). Where the plain C++
// says so (the prompts' states, CheckIdle's traps), the original.
ITC_NATIVE_ENTRY_ALWAYS(8209EEC8) {
  
  if (!ITC_FLAG(native_mode_tick) ||
      !SignInWatchUpdate(ctx.r1.u32 - kSignInWatchUpdateFrame)) {
    lifted::original::c8209EEC8(ctx);
    return;
  }
  ctx.r3.s64 = int32_t(schema::ModeTickGlobals::last_name_address());
}

// --- ScreenFades::Update and its recording ---

// The command list's diagnostics (blend_state.cpp) see who allocates slots:
// with any of them on, the original would run; it writes 360 order, the
// slots are host order (command_list.h), so the program stops instead.
ITC_FLAG_DECLARE(bool, log_overlay_uploads);
ITC_FLAG_DECLARE(bool, log_slot_callers);
ITC_FLAG_DECLARE(bool, log_recording_by_pass);

namespace {

// A call through slot `slot` of r3's vtable, returning to `return_address`.
// (The render manager's slot 8 by its plain C++ where it's the game's,
// hooks::DirectSlotCall.)
void VtableCall(lifted::Regs& ctx, uint32_t slot, uint32_t return_address) {
  ctx.lr = return_address;
  // The App's interface at +16 (r3 for the scene getters, ~24,000 calls a
  // second): its vtable word read from the host App's field directly rather
  // than through the handle's raw load.
  uint32_t vtable;
  if (const auto* app = memory::IsHandle(ctx.r3.u32)
                            ? static_cast<const schema::AppData*>(
                                  memory::HandleOwn(ctx.r3.u32 - 16, &schema::kAppLayout))
                            : nullptr) {
    vtable = app->vtable_16;
  } else {
    vtable = guest::LoadU32(ctx.r3.u32);
  }
  const uint32_t function = guest::LoadU32(vtable + 4 * slot);
  if (!hooks::DirectSlotCall(ctx, function)) {
    lifted::CallFromContext(ctx, function);
  }
}

// A chunk handed to the render queue `queue` (its slot 4, sub_8258EDC8 in
// play, which adds it to the queue's entries: r4 = the chunk, r5 = the key,
// f1 = the depth's float at `depth`).
void Submit(lifted::Regs& ctx, uint32_t queue, uint32_t chunk, uint32_t key,
            uint32_t depth, uint32_t return_address) {
  ctx.r3.u64 = queue;
  ctx.r4.u64 = chunk;
  ctx.r5.u64 = key;
  ctx.fpscr.disableFlushMode();
  ctx.f1.f64 = double(guest::LoadFloat(depth));
  VtableCall(ctx, 4, return_address);
}

// ScreenFades::RecordScissor (r3 = the key, f1 = -10,000.0, not read) from
// a 160-byte frame like the original's: the scene's command list and render
// queue (four getters), then the two chunks natively, each handed on; where
// they wouldn't fit, the program stops (the original would write the
// host-order slots in 360 order; never seen in play).
void RecordScissor(lifted::Regs& ctx, uint32_t key) {
  bool fit = false;
  guest_call::InFrame(ctx, 160, 0x8209CE90, [&](uint32_t) {
    ctx.r3.u64 = schema::ModeTickGlobals::app_interface();
    VtableCall(ctx, 8, 0x8209CE90);
    VtableCall(ctx, 1, 0x8209CEA0);
    const uint32_t list = ctx.r3.u32;
    ctx.r3.u64 = schema::ModeTickGlobals::app_interface();
    VtableCall(ctx, 8, 0x8209CEBC);
    VtableCall(ctx, 2, 0x8209CECC);
    const uint32_t queue = ctx.r3.u32;
    if (!mode_tick::ScissorChunksFit(list)) {
      return;
    }
    fit = true;
    Submit(ctx, queue, mode_tick::RecordScissorChunk(list), key,
           schema::ModeTickGlobals::scissor_depth_0_address(), 0x8209CF90);
    Submit(ctx, queue, mode_tick::RecordScissorEndChunk(list), key,
           schema::ModeTickGlobals::scissor_depth_1_address(), 0x8209D030);
  });
  if (!fit) {
    // The original would record its chunks in 360 order into the host-order
    // slots (command_list.h): never seen in play (a chunk open, the list
    // full).
    command_list::HostOrderStop("ScreenFades::RecordScissor's original (sub_8209CE68)");
  }
}

// ColorRect::RecordFlat (r3 = the rectangle, r4 = the camera pass, r5 = the
// key) natively, its chunk handed to the render queue at [0x826D83D0] from a
// 368-byte frame like the original's; where the plain C++ declines, the
// program stops (the original writes 360 order; never seen in play).
void RecordColorRect(lifted::Regs& ctx, uint32_t rect, uint32_t key) {
  const auto chunk = mode_tick::ColorRectRecordFlat(rect);
  if (!chunk) {
    // The original would record in 360 order into the host-order slots
    // (command_list.h): never seen in play (a chunk open, the list full).
    command_list::HostOrderStop("ColorRect::RecordFlat's original (sub_8217A370)");
  }
  guest_call::InFrame(ctx, 368, 0x8217A74C, [&](uint32_t) {
    Submit(ctx, schema::ModeTickGlobals::color_rect_queue(), *chunk, key,
           schema::ModeTickGlobals::float_zero_address(),
           0x8217A74C);
  });
}

}  // namespace

void hooks::ModeTickScreenFadesUpdate(lifted::Regs& ctx) {
  if (ITC_FLAG(log_overlay_uploads) || ITC_FLAG(log_slot_callers) ||
      ITC_FLAG(log_recording_by_pass)) {
    // The original records its chunks in 360 order: the slots are host
    // order (command_list.h).
    command_list::HostOrderStop("ScreenFades::Update's original (sub_8209D130) with the slot diagnostics");
  }
  const uint64_t lr = ctx.lr;
  uint32_t r3 = 0;
  guest_call::InFrame(ctx, kScreenFadesUpdateFrame, 0x8209D348, [&](uint32_t frame) {
    r3 = ScreenFadesUpdate(frame, [&](uint32_t key, uint32_t rect) {
      RecordScissor(ctx, key);
      RecordColorRect(ctx, rect, key + 1);
    });
  });
  ctx.lr = lr;
  ctx.r3.u64 = r3;
}

// ScreenFades::Update: r3 not read; r3 = 1 while any count isn't 0, else 0.
ITC_MODE_TICK(8209D130, hooks::ModeTickScreenFadesUpdate(ctx))

// Music::Play: r3, r5 = two pointers passed on, r4 = the music's name; r3 as
// the call through [0x826C5C80]'s slot 4 leaves it, made from a 288-byte
// frame like the original's (the ids its r7 and r8 point at in it).
void hooks::ModesTickSteps(lifted::Regs& ctx) {
  lifted::Enter(ctx, [](const lifted::Args& a) -> lifted::Result {
    return {mode_tick::ModesTick(uint32_t(a.r1), a.r13, uint32_t(a.r[0]),
                                 uint32_t(a.r[1])),
            a.f[0]};
  });
}

void hooks::ModeTickMusicPlay(lifted::Regs& ctx) {
  const uint32_t name = ctx.r4.u32;
  const uint64_t a = ctx.r3.u64, name64 = ctx.r4.u64, b = ctx.r5.u64;
  const uint64_t lr = ctx.lr;
  guest_call::InFrame(ctx, kMusicPlayFrame, 0x82106538, [&](uint32_t frame) {
    const MusicIds ids = MusicPlay(ctx.r13.u32, frame, name);
    ctx.r3.u64 = schema::ModeTickGlobals::music_player();
    ctx.r4.u64 = a;
    ctx.r5.u64 = name64;
    ctx.r6.u64 = b;
    // The frame's addresses as the original's addi from r1 (InFrame's r1).
    ctx.r7.u64 = ctx.r1.u64 + (ids.r7 - frame);
    ctx.r8.u64 = ctx.r1.u64 + (ids.r8 - frame);
    VtableCall(ctx, 4, 0x82106538);
  });
  ctx.lr = lr;
}

ITC_MODE_TICK(821063B0, hooks::ModeTickMusicPlay(ctx))

// SignInWatch::StaticInit: no arguments; r3 = atexit's.
ITC_NATIVE_ENTRY_ALWAYS(825D9518) {
  
  if (!ITC_FLAG(native_mode_tick) || !hooks::NativeAtexit()) {
    lifted::original::c825D9518(ctx);
    return;
  }
  hooks::GuestAtexit guest{ctx};
  ctx.r3.s64 = SignInWatchStaticInit(guest.Call());
}

// For the fallback originals (docs/missing-functions.md): ScreenFades::
// RecordScissor (r3 = the key; r3 as the render queue's last call leaves
// it) and ColorRect::RecordFlat (r3 = the rectangle, r4 = the camera pass,
// not read, r5 = the key), as ScreenFades::Update's native body runs them;
// lr put back. With the command list's diagnostics on, or where the plain
// C++ declines, the program stops: the originals would write the host-order
// slots in 360 order (command_list.h).
ITC_DIRECT_ENTRY(8209CE68) {
  if (ITC_FLAG(log_overlay_uploads) || ITC_FLAG(log_slot_callers) ||
      ITC_FLAG(log_recording_by_pass)) {
    command_list::HostOrderStop("ScreenFades::RecordScissor's original (sub_8209CE68) with the slot diagnostics");
  }
  const uint64_t lr = ctx.lr;
  RecordScissor(ctx, ctx.r3.u32);
  ctx.lr = lr;
}
ITC_DIRECT_ENTRY(8217A370) {
  if (ITC_FLAG(log_overlay_uploads) || ITC_FLAG(log_slot_callers) ||
      ITC_FLAG(log_recording_by_pass)) {
    command_list::HostOrderStop("ColorRect::RecordFlat's original (sub_8217A370) with the slot diagnostics");
  }
  const uint64_t lr = ctx.lr;
  const auto chunk = mode_tick::ColorRectRecordFlat(ctx.r3.u32);
  if (!chunk) {
    command_list::HostOrderStop("ColorRect::RecordFlat's original (sub_8217A370)");
  }
  const uint32_t key = ctx.r5.u32;
  guest_call::InFrame(ctx, 368, 0x8217A74C, [&](uint32_t) {
    Submit(ctx, schema::ModeTickGlobals::color_rect_queue(), *chunk, key,
           schema::ModeTickGlobals::float_zero_address(), 0x8217A74C);
  });
  ctx.lr = lr;
}
// SignInWatch::CheckIdle: no arguments (r3 left, as the original). Where
// the plain C++ declines (the original's traps), the original.
ITC_DIRECT_ENTRY(8209ED58) {
  if (!SignInWatchCheckIdle()) {
    lifted::original::c8209ED58(ctx);
  }
}
