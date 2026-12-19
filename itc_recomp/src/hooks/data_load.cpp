// The data load at boot natively: adapters in front of src/data_load/
// (docs/functions/data-load.md).

#include "base/flags.h"
#include "lifted/names.h"
#include "lifted/entries.h"
#include "lifted/originals.h"
#include "hooks/native_entry.h"
#include "data_load/data_load.h"
#include "guest.h"
#include "hooks/app_start_up.h"
#include "hooks/archive.h"
#include "hooks/c_runtime.h"
#include "hooks/data_load.h"
#include "hooks/direct_slots.h"
#include "hooks/guest_call.h"
#include "hooks/heap.h"
#include "schema/data_load.h"
#include "ui_movies/game.h"
#include "lifted/sdk.h"

ITC_FLAG_BOOL(native_data_load, true, "ITC",
              "Run the data load at boot (docs/functions/data-load.md: Defaults::Init "
              "sub_820CCDC0 with Bits224::Fill sub_820CCD10 and Bits480::Fill sub_820CCD68; "
              "Record5232::Record5232 sub_82104C20 with Member1136::Member1136 sub_82102888, "
              "Member4080::Member4080 sub_82104690 and Part464::Part464 sub_821042A0; with "
              "--native_heap, RaceData::Create sub_82102208, InputRecordings::Create "
              "sub_82105508 with InputRecordings::InputRecordings sub_821054A8 and "
              "Replay::Create sub_82105560; with native atexit, the static replays' set-ups "
              "Replay826D8520::StaticInit sub_825D9E60 and Replay82816E50::StaticInit sub_825D9F68; with them and the archive's queue native, "
              "BootData::Load sub_82106618 and BootData::CreateObjects sub_82105868 (their callees "
              "through their adapters), LoadingScreen::Load sub_82247B98 with "
              "LoadingScreen::AddMovie sub_82247AA0, and sub_82291328 with sub_822912A0 (the "
              "renderer's objects through [0x826BABA0]'s slots, as the original); no adapters for the fills, the records and their members "
              "InputRecordings::InputRecordings, LoadingScreen::AddMovie and sub_822912A0: only their callers' plain C++ calls them) "
              "natively instead of through the translated code (the same writes; checked by "
              "--run_harnesses=data_load)");

namespace dl = data_load;

ITC_NATIVE_ENTRY_ALWAYS(820CCDC0) {
  
  if (hooks::StartUpRecorded(ctx, 0x820CCDC0)) {
    return;
  }
  if (!ITC_FLAG(native_data_load)) {
    lifted::original::c820CCDC0(ctx);
    return;
  }
  // r3 as lis and addi leave the address: sign-extended.
  ctx.r3.s64 = int32_t(dl::DefaultsInit(ctx.r1.u32 - 128));
}

ITC_NATIVE_ENTRY_ALWAYS(82102208) {
  
  if (hooks::StartUpRecorded(ctx, 0x82102208)) {
    return;
  }
  if (ITC_FLAG(native_data_load) && hooks::NativeHeapActive()) {
    ctx.fpscr.disableFlushMode();
    if (const auto data = dl::RaceDataCreate()) {
      ctx.r3.u64 = *data;
      return;
    }
  }
  lifted::original::c82102208(ctx);
}

ITC_NATIVE_ENTRY_ALWAYS(82105508) {
  
  if (hooks::StartUpRecorded(ctx, 0x82105508)) {
    return;
  }
  if (ITC_FLAG(native_data_load) && hooks::NativeHeapActive()) {
    ctx.fpscr.disableFlushMode();
    if (const auto block = dl::InputRecordingsCreate()) {
      ctx.r3.u64 = *block;
      return;
    }
  }
  lifted::original::c82105508(ctx);
}

ITC_NATIVE_ENTRY_ALWAYS(82105560) {
  
  if (hooks::StartUpRecorded(ctx, 0x82105560)) {
    return;
  }
  if (ITC_FLAG(native_data_load) && hooks::NativeHeapActive()) {
    ctx.fpscr.disableFlushMode();
    if (const auto r3 = dl::ReplayCreate()) {
      ctx.r3.u64 = *r3;
      return;
    }
  }
  lifted::original::c82105560(ctx);
}

// The static replays' set-ups (no direct callers: _cinit's initializer
// tables, so the adapters stay): no arguments; r3 atexit's.
ITC_NATIVE_ENTRY_ALWAYS(825D9E60) {
  
  if (!ITC_FLAG(native_data_load) || !hooks::NativeAtexit()) {
    lifted::original::c825D9E60(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  hooks::GuestAtexit guest{ctx};
  ctx.r3.s64 = dl::StaticReplayAInit(guest.Call());
}

ITC_NATIVE_ENTRY_ALWAYS(825D9F68) {
  
  if (!ITC_FLAG(native_data_load) || !hooks::NativeAtexit()) {
    lifted::original::c825D9F68(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  hooks::GuestAtexit guest{ctx};
  ctx.r3.s64 = dl::StaticReplayBInit(guest.Call());
}

// --- The movie sets and the load ---

ITC_FLAG_DECLARE(bool, native_ui_movies_game);
ITC_FLAG_DECLARE(bool, native_c_runtime_heap);

namespace {

bool BootNative() {
  return ITC_FLAG(native_data_load) && hooks::NativeHeapActive() && hooks::NativeArchiveQueue();
}

// A call through slot `slot` of r3's vtable, with the original's return
// address.
// (The render manager's slot 8 by its plain C++ where it's the game's,
// hooks::DirectSlotCall.)
void SlotCall(lifted::Regs& ctx, uint32_t slot, uint32_t return_address) {
  ctx.ctr.u64 = guest::LoadU32(guest::LoadU32(ctx.r3.u32) + 4 * slot);
  ctx.lr = return_address;
  if (hooks::DirectSlotCall(ctx, ctx.ctr.u32)) {
    return;
  }
  lifted::CallFromContext(ctx, ctx.ctr.u32);
}

// The movie sets' calls, from the adder's frame (112 bytes, `construct_at`
// the original's return address after UiMovie::UiMovie) or the load's.
dl::MovieCalls MovieCalls(lifted::Regs& ctx, uint32_t construct_at) {
  dl::MovieCalls calls;
  calls.construct = [&ctx, construct_at](uint32_t movie) {
    if (ITC_FLAG(native_ui_movies_game) && ITC_FLAG(native_c_runtime_heap)) {
      if (const auto made = ui_movies::ConstructMovie(movie)) {
        return *made;
      }
    }
    guest_call::InFrame(ctx, 112, construct_at, [&](uint32_t) {
      ctx.r3.u64 = movie;
      lifted::Enter(ctx, game::UiMovie::Ctor);  // UiMovie::UiMovie
    });
    return ctx.r3.u32;
  };
  calls.load = hooks::NativeArchiveLoad();
  calls.render_object = [&ctx](int which) {
    guest_call::InFrame(ctx, 112, 0, [&](uint32_t) {
      ctx.r3.u64 = schema::DataLoadGlobals::render_manager().address;
      SlotCall(ctx, 8, which == 0 ? 0x822913AC : 0x822913D8);
      SlotCall(ctx, which == 0 ? 1 : 2, which == 0 ? 0x822913BC : 0x822913E8);
    });
    return ctx.r3.u32;
  };
  return calls;
}

}  // namespace

void hooks::LoadingScreenLoadSteps(lifted::Regs& ctx) {
  const uint64_t lr = ctx.lr;
  const int64_t r3 = dl::LoadingScreenLoad([&](uint32_t id) -> int64_t {
    const uint32_t at = id == 22575 ? 0x82247BC8 : id == 22574 ? 0x82247BD0 : 0x82247BD8;
    if (const auto serial = dl::LoadingScreenAddMovie(id, MovieCalls(ctx, 0x82247AD0))) {
      return *serial;
    }
    guest_call::InFrame(ctx, 96, at, [&](uint32_t) {
      ctx.r3.u64 = id;
      lifted::original::c82247AA0(ctx);  // LoadingScreen::AddMovie
    });
    return ctx.r3.s32 < 0 ? -1 : int64_t(ctx.r3.u32);
  });
  ctx.lr = lr;
  hooks::SetArchiveSerial(ctx, r3);
}

void hooks::OtherMoviesLoadSteps(lifted::Regs& ctx) {
  const uint64_t lr = ctx.lr;
  const dl::MovieCalls calls = MovieCalls(ctx, 0x822912D0);
  const uint32_t r3 = dl::OtherMoviesLoad([&](uint32_t id) -> int64_t {
        if (const auto serial = dl::OtherMoviesAdd(id, calls)) {
          return *serial;
        }
        guest_call::InFrame(ctx, 112, 0x82291350, [&](uint32_t) {
          ctx.r3.u64 = id;
          lifted::original::c822912A0(ctx);
        });
        return ctx.r3.s32 < 0 ? -1 : int64_t(ctx.r3.u32);
      },
      calls.render_object);
  ctx.lr = lr;
  ctx.r3.u64 = r3;
}

// LoadingScreen::Load: no arguments; r3 the last serial.
ITC_NATIVE_ENTRY_ALWAYS(82247B98) {
  
  if (hooks::StartUpRecorded(ctx, 0x82247B98)) {
    return;
  }
  if (!BootNative()) {
    lifted::original::c82247B98(ctx);
    return;
  }
  hooks::LoadingScreenLoadSteps(ctx);
}

// sub_82291328: no arguments; r3 the renderer.
ITC_NATIVE_ENTRY_ALWAYS(82291328) {
  
  if (hooks::StartUpRecorded(ctx, 0x82291328)) {
    return;
  }
  if (!BootNative()) {
    lifted::original::c82291328(ctx);
    return;
  }
  hooks::OtherMoviesLoadSteps(ctx);
}

namespace {

// The callees through their adapters, from a frame of `frame_bytes` as the
// original's (its link register kept above it, as its prologue does).
template <typename Body>
void InBootFrame(lifted::Regs& ctx, uint32_t frame_bytes, Body body) {
  const uint64_t lr = ctx.lr;
  guest::StoreU32(ctx.r1.u32 - 8, uint32_t(lr));
  guest_call::InFrame(ctx, frame_bytes, 0, [&](uint32_t frame) {
    const dl::BootCall call = [&](uint32_t target, std::optional<uint32_t> r3,
                                  uint32_t return_address) {
      if (r3) {
        ctx.r3.u64 = *r3;
      }
      ctx.lr = return_address;
      lifted::CallFromContext(ctx, target);
      return ctx.r3.u32;
    };
    body(frame, call);
  });
  ctx.lr = lr;
}

}  // namespace

void hooks::CreateObjectsSteps(lifted::Regs& ctx) {
  uint32_t r3 = 0;
  InBootFrame(ctx, 96, [&](uint32_t, const dl::BootCall& call) {
    r3 = dl::CreateObjects(call);
  });
  ctx.r3.u64 = r3;
}

void hooks::BootDataLoadSteps(lifted::Regs& ctx) {
  std::optional<uint32_t> r3;
  InBootFrame(ctx, 128, [&](uint32_t frame, const dl::BootCall& call) {
    r3 = dl::BootDataLoad(frame, call);
  });
  if (r3) {
    ctx.r3.u64 = *r3;
  }
}

// BootData::CreateObjects: no arguments; r3 DataTables::Load's.
ITC_NATIVE_ENTRY_ALWAYS(82105868) {
  
  if (hooks::StartUpRecorded(ctx, 0x82105868)) {
    return;
  }
  if (!BootNative()) {
    lifted::original::c82105868(ctx);
    return;
  }
  hooks::CreateObjectsSteps(ctx);
}

// BootData::Load: r3 not read; r3 as the original leaves it.
ITC_NATIVE_ENTRY_ALWAYS(82106618) {
  
  if (hooks::StartUpRecorded(ctx, 0x82106618)) {  // the title screen's harness
    return;
  }
  if (!BootNative()) {
    lifted::original::c82106618(ctx);
    return;
  }
  hooks::BootDataLoadSteps(ctx);
}

// For the fallback originals (docs/archived_docs/missing-functions.md): the stale
// originals' round. LoadingScreen::AddMovie and sub_822912A0: r3 = the asset
// id; r3 the serial (UiMovie::Load's). The movie calls from the adder's own
// 112-byte frame (below the caller's r1), with the original's return address
// after UiMovie::UiMovie. Where operator new's plain C++ hands back, the
// original.
ITC_DIRECT_ENTRY(82247AA0) {
  const uint64_t lr = ctx.lr;
  const auto serial = dl::LoadingScreenAddMovie(ctx.r3.u32, MovieCalls(ctx, 0x82247AD0));
  ctx.lr = lr;
  if (!serial) {
    lifted::original::c82247AA0(ctx);
    return;
  }
  hooks::SetArchiveSerial(ctx, *serial);
}
ITC_DIRECT_ENTRY(822912A0) {
  const uint64_t lr = ctx.lr;
  const auto serial = dl::OtherMoviesAdd(ctx.r3.u32, MovieCalls(ctx, 0x822912D0));
  ctx.lr = lr;
  if (!serial) {
    lifted::original::c822912A0(ctx);
    return;
  }
  hooks::SetArchiveSerial(ctx, *serial);
}
