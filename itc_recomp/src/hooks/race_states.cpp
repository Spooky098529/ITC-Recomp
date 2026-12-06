// The race's states and the race's progress natively: adapters in front of
// src/race_states/ (docs/functions/race-states.md), with the register steps
// the harness shares (hooks/race_states.h).

#include "hooks/race_states.h"
#include "lifted/originals.h"
#include "hooks/native_entry.h"

#include "base/flags.h"
#include "base/log.h"
#include "hooks/heap.h"
#include "hooks/race_world.h"
#include "native/buffers.h"
#include "race_states/race_states.h"
#include "schema/race_states.h"
#include "lifted/sdk.h"
#include "lifted/entries.h"
#include "action_mappers/action_mappers.h"
#include "debug/pause_menu_log.h"

ITC_FLAG_BOOL(native_race_states, true, "ITC",
              "Run the race's states and the race's progress (docs/functions/race-states.md: "
              "RaceProgress::Create sub_821698B0, Reset sub_821648E0, SetChecks sub_821649B8, "
              "ReleaseRacers sub_82163440, CountTime sub_82162E08, TickFraction sub_82163140 and "
              "Rank sub_82162D80; RouteSections::Beside sub_82162F78 and Before sub_82162E70, "
              "RoutePosition::NotAfter sub_821622A8; RaceProgress::CountHits sub_82164F08, Damage "
              "sub_82164228, DrainSp sub_821650A0, CheckLap sub_82164090 (with Time::Sub "
              "sub_82162230; the original where memcpy's copies of the course route aren't "
              "native) and CheckFinish sub_82164E18, RoutePosition::MapToSection sub_82163930; RaceStates::Begin sub_82164DC0, "
              "RaceProgress::FollowRoute sub_82163C50 with sub_82163000, RaceTick sub_82167610, OnGo sub_82164458; "
              "RaceProgress::StartRoute sub_821635D0 with RouteDistance sub_82162330, the "
              "original where memcpy's copies of the course route aren't native; RaceStates::Init "
              "sub_82169920; RaceStates::OnRaceEnd sub_821644D8 with the course record, "
              "CourseEntry::Clear sub_82105BC8, CourseRecord::Place sub_82105EA0, Link "
              "sub_82105D60, Unlink sub_82105DC8, Insert sub_82105E30, Add sub_82105F50 and "
              "CourseRecords::Save sub_82105C18, never seen in play, and Time::Add "
              "sub_820FF458) natively instead of through the translated "
              "code (the same words, bit for bit; checked by --run_harnesses=race_states)");

namespace hooks {

namespace rs = race_states;

ITC_REGS_STEP(RaceStatesProgressCreate) {
  ctx.fpscr.disableFlushMode();
  const auto r3 = NativeHeapActive() ? rs::ProgressCreate() : std::nullopt;
  if (!r3) {
    lifted::original::c821698B0(ctx);
    return;
  }
  ctx.r3.u64 = *r3;
}

ITC_REGS_STEP(RaceStatesProgressReset) {
  ctx.fpscr.disableFlushMode();
  const uint32_t frame = ctx.r1.u32 - 96;
  if (!rs::ProgressResetNative(frame)) {
    lifted::original::c821648E0(ctx);
    return;
  }
  rs::ProgressReset(ctx.r3.u32, frame);
}

ITC_REGS_STEP(RaceStatesSetChecks) {
  ctx.fpscr.disableFlushMode();
  rs::SetChecks(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32);
}

ITC_REGS_STEP(RaceStatesReleaseRacers) {
  ctx.fpscr.disableFlushMode();
  rs::ReleaseRacers(ctx.r3.u32, ctx.r1.u32, NativeHeapActive(),
                    RaceWorldOpponentsCall(ctx));
}

ITC_REGS_STEP(RaceStatesCountTime) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = rs::CountTime(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
}

ITC_REGS_STEP(RaceStatesTickFraction) {
  ctx.fpscr.disableFlushMode();
  rs::TickFraction(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r1.u32 - 112);
}

ITC_REGS_STEP(RaceStatesRank) {
  ctx.fpscr.disableFlushMode();
  rs::Rank(ctx.r3.u32, ctx.r1.u32 - 1728);
}

ITC_REGS_STEP(RaceStatesSectionsBeside) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = rs::SectionsBeside(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32);
}

ITC_REGS_STEP(RaceStatesSectionsBefore) {
  ctx.fpscr.disableFlushMode();
  bool same = false;
  const int64_t r3 = rs::SectionsBefore(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32, &same);
  if (!same) {
    ctx.r3.s64 = r3;
  }
}

ITC_REGS_STEP(RaceStatesPositionNotAfter) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = rs::PositionNotAfter(ctx.r3.u32, ctx.r4.u32);
}

ITC_REGS_STEP(RaceStatesCountHits) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = rs::CountHits(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
}

ITC_REGS_STEP(RaceStatesDamage) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = rs::Damage(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r1.u32 - 160);
}

ITC_REGS_STEP(RaceStatesDrainSp) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = rs::DrainSp(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32 - 224);
}

ITC_REGS_STEP(RaceStatesCheckLap) {
  ctx.fpscr.disableFlushMode();
  const uint32_t frame = ctx.r1.u32 - 544;
  if (!rs::CheckLapNative(ctx.r4.u32, frame)) {
    lifted::original::c82164090(ctx);
    return;
  }
  ctx.r3.u64 = rs::CheckLap(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, frame);
}

ITC_REGS_STEP(RaceStatesCheckFinish) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = rs::CheckFinish(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r1.u32 - 144);
}

ITC_REGS_STEP(RaceStatesMapToSection) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = rs::MapToSection(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32);
}

ITC_REGS_STEP(RaceStatesFadeInFree) {
  ctx.fpscr.disableFlushMode();
  rs::FadeInFree(ctx.r3.u32);
}

ITC_REGS_STEP(RaceStatesFadeOut) {
  ctx.fpscr.disableFlushMode();
  rs::FadeOut();
}

ITC_REGS_STEP(RaceStatesEndWhenFaded) {
  ctx.fpscr.disableFlushMode();
  rs::EndWhenFaded(ctx.r4.u32);
}

ITC_REGS_STEP(RaceStatesUnload) {
  ctx.fpscr.disableFlushMode();
  if (!NativeHeapActive() || !rs::Unload()) {
    lifted::original::c82163920(ctx);
  }
}

ITC_REGS_STEP(RaceStatesOnRollingStart) {
  ctx.fpscr.disableFlushMode();
  rs::OnRollingStart(ctx.r3.u32);
}

ITC_REGS_STEP(RaceStatesOnStandingStart) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = rs::OnStandingStart(ctx.r3.u32, ctx.r1.u32);
}

ITC_REGS_STEP(RaceStatesClearStep) {
  ctx.fpscr.disableFlushMode();
  rs::ClearStep(ctx.r3.u32);
}

ITC_REGS_STEP(RaceStatesOnQuit) {
  ctx.fpscr.disableFlushMode();
  rs::OnQuit(ctx.r3.u32);
}

ITC_REGS_STEP(RaceStatesOnReplay) {
  ctx.fpscr.disableFlushMode();
  rs::OnReplay(ctx.r3.u32);
}

ITC_REGS_STEP(RaceStatesFreeStartTick) {
  ctx.fpscr.disableFlushMode();
  rs::FreeStartTick(ctx.r3.u32, ctx.r4.u32);
}

ITC_REGS_STEP(RaceStatesQuitTick) {
  ctx.fpscr.disableFlushMode();
  rs::QuitTick(ctx.r3.u32, ctx.r4.u32);
}

ITC_REGS_STEP(RaceStatesAfterRaceTick) {
  ctx.fpscr.disableFlushMode();
  rs::AfterRaceTick(ctx.r3.u32, ctx.r4.u32);
}

ITC_REGS_STEP(RaceStatesRollingStartTick) {
  ctx.fpscr.disableFlushMode();
  const uint32_t frame = ctx.r1.u32 - 112;
  rs::RollingStartTick(ctx.r3.u32, ctx.r4.u32, frame, NativeHeapActive(),
                       RaceWorldOpponentsCall(ctx),
                       RaceWorldStartCalls(ctx, frame - 272 - 224));
}

ITC_REGS_STEP(RaceStatesRacersNear) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = rs::RacersNear(ctx.r1.u32 - 208);
}

ITC_REGS_STEP(RaceStatesRacersClose) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = rs::RacersClose(ctx.r1.u32 - 208);
}

ITC_REGS_STEP(RaceStatesRacersStill) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = rs::RacersStill(ctx.r3.u32);
}

ITC_REGS_STEP(RaceStatesCountdownTick) {
  ctx.fpscr.disableFlushMode();
  rs::CountdownTick(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32 - 112);
}

ITC_REGS_STEP(RaceStatesStandingStartTick) {
  ctx.fpscr.disableFlushMode();
  if (!rs::StandingStartTickNative(ctx.r3.u32)) {
    lifted::original::c821692C8(ctx);
    return;
  }
  const uint32_t frame = ctx.r1.u32 - 2816;
  rs::StandingCalls calls;
  calls.refresh = RaceWorldOpponentsCall(ctx);
  calls.start = RaceWorldStartCalls(ctx, frame - 400 - 224);
  calls.list = RaceWorldListRacersOriginal(ctx);
  calls.all_settled = [&ctx](uint32_t sp) {
    const uint64_t r1 = ctx.r1.u64;
    ctx.r1.u64 = sp;
    lifted::original::c8213ADF8(ctx);
    ctx.r1.u64 = r1;
    ctx.fpscr.disableFlushMode();
    return ctx.r3.u32;
  };
  rs::StandingStartTick(ctx.r3.u32, ctx.r4.u32, frame, NativeHeapActive(), calls);
}

ITC_REGS_STEP(RaceStatesBegin) {
  ctx.fpscr.disableFlushMode();
  const uint32_t frame = ctx.r1.u32 - 112;
  if (!rs::ProgressResetNative(frame - 96)) {
    lifted::original::c82164DC0(ctx);
    return;
  }
  rs::Begin(ctx.r3.u32, frame);
}

ITC_REGS_STEP(RaceStatesFollowRoute) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = rs::FollowRoute(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r1.u32 - 240);
}

ITC_REGS_STEP(RaceStatesSectionsJoin) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = rs::SectionsJoin(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r1.u32);
}

ITC_REGS_STEP(RaceStatesStartRoute) {
  ctx.fpscr.disableFlushMode();
  const uint32_t frame = ctx.r1.u32 - 496;
  if (!rs::StartRouteNative(ctx.r3.u32, frame)) {
    lifted::original::c821635D0(ctx);
    return;
  }
  rs::StartRoute(ctx.r3.u32, frame);
}

ITC_REGS_STEP(RaceStatesRouteDistance) {
  ctx.fpscr.disableFlushMode();
  const uint32_t frame = ctx.r1.u32 - 656;
  if (!rs::RouteDistanceNative(ctx.r4.u32, frame)) {
    lifted::original::c82162330(ctx);
    return;
  }
  rs::RouteDistance(ctx.r3.u32, ctx.r4.u32, frame);
}

ITC_REGS_STEP(RaceStatesRaceTick) {
  ctx.fpscr.disableFlushMode();
  const uint32_t frame = ctx.r1.u32 - 208;
  if (!rs::RaceTickNative(ctx.r3.u32, frame)) {
    lifted::original::c82167610(ctx);
    return;
  }
  rs::RaceTick(ctx.r3.u32, ctx.r4.u32, frame);
}

ITC_REGS_STEP(RaceStatesOnGo) {
  ctx.fpscr.disableFlushMode();
  const uint32_t frame = ctx.r1.u32 - 112;
  if (!rs::OnGoNative(ctx.r3.u32, frame)) {
    lifted::original::c82164458(ctx);
    return;
  }
  rs::OnGo(ctx.r3.u32, frame);
}

ITC_REGS_STEP(RaceStatesInit) {
  ctx.fpscr.disableFlushMode();
  const uint64_t machine_r3 = ctx.r3.u64;
  const uint32_t machine = ctx.r3.u32;
  bool replaced = false;
  const auto r3 = NativeHeapActive()
                      ? rs::Init(machine, ctx.r1.u32 - 5824, &replaced)
                      : std::nullopt;
  if (!r3) {
    lifted::original::c82169920(ctx);
    return;
  }
  // StateMachine::Add's adapter's r3 (src/hooks/game_modes.cpp): a new
  // transition's address from the machine's 64-bit r3.
  ctx.r3.u64 = replaced ? *r3 : machine_r3 + (*r3 - machine);
}

ITC_REGS_STEP(RaceStatesOnRaceEnd) {
  ctx.fpscr.disableFlushMode();
  const uint64_t lr = ctx.lr;
  const rs::GuestCall call = [&ctx](uint32_t function, uint32_t sp, uint32_t back,
                                          uint64_t r3, uint64_t r4, uint64_t r5, uint64_t r6,
                                          uint64_t r7) {
    const uint64_t r1 = ctx.r1.u64;
    ctx.r1.u64 = sp;
    ctx.r3.u64 = r3;
    ctx.r4.u64 = r4;
    ctx.r5.u64 = r5;
    ctx.r6.u64 = r6;
    ctx.r7.u64 = r7;
    ctx.lr = back;
    lifted::CallFromContext(ctx, function);
    ctx.r1.u64 = r1;
    ctx.fpscr.disableFlushMode();
    return ctx.r3.u64;
  };
  ctx.r3.u64 = rs::OnRaceEnd(ctx.r3.u64, ctx.r1.u32 - 272, call,
                             native::Buffers_NativeMemcpy());
  ctx.lr = lr;
}

ITC_REGS_STEP(RaceStatesTimeAdd) {
  ctx.r3.u64 = rs::TimeAdd(schema::PackedTime(ctx.r3.u32).packed(),
                           schema::PackedTime(ctx.r4.u32).packed());
}

}  // namespace hooks

ITC_FLAG_DECLARE(bool, native_action_mappers);

bool race_states::DemoTickDirect(lifted::Regs& regs) {
  ITC_NATIVE_RUNNING("sub_82169030 RaceStates::DemoTick");
  const uint64_t states = regs.r3.u64;
  const uint64_t owner = regs.r4.u64;
  // The lifted body's registers its calls pass (LIFTED_ARGS): r5 to r7 as
  // they came, r8 to r10 the table's offsets, f2 to f13 0, r31 the first
  // object's entry.
  const uint64_t r1 = (regs.r1.u64 & 0xFFFFFFFF00000000ull) | uint32_t(regs.r1.u32 - 144);
  guest::StoreU32(uint32_t(r1), regs.r1.u32);
  uint64_t r3 = regs.r3.u64;
  double f1 = regs.f1.f64;
  const auto done = [&]() {
    regs.r3.u64 = r3;
    regs.f1.f64 = f1;
    return true;
  };
  if ((guest::LoadU32(0x826A50E4) | guest::LoadU32(0x826A50DC)) != 0) {
    return done();
  }
  constexpr uint64_t kObjects = uint64_t(int64_t(int32_t(0x826BAB80)));  // as lis/addi leave it
  constexpr uint32_t kIndexes = 0x826BABA4;
  const auto offset = [](uint32_t word) { return uint64_t(uint32_t(word << 3)); };
  const uint64_t entries[4] = {
      offset(guest::LoadU32(kIndexes + 0)) + kObjects,
      offset(guest::LoadU32(kIndexes + 4)) + kObjects,
      offset(guest::LoadU32(kIndexes + 8)) + kObjects,
      offset(guest::LoadU32(kIndexes + 12)) + kObjects,
  };
  const uint64_t r8 = offset(guest::LoadU32(kIndexes + 4));
  const uint64_t r9 = offset(guest::LoadU32(kIndexes + 8));
  const uint64_t r10 = offset(guest::LoadU32(kIndexes + 12));
  const auto args = [&](uint64_t a3, uint64_t a4, uint64_t a5, uint64_t a6, uint64_t a7,
                        uint32_t lr) {
    return lifted::Args{r1, regs.r13.u64, {a3, a4, a5, a6, a7, r8, r9, r10},
                        {f1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, {}, lr,
                        uint32_t(entries[0])};
  };
  // Each object's two buttons, with the lifted body's return addresses.
  static constexpr uint32_t kReturns[8] = {0x821690C0, 0x821690EC, 0x82169118, 0x82169144,
                                           0x82169170, 0x8216919C, 0x821691C8, 0x821691F4};
  bool end = false;
  for (int i = 0; i < 8 && !end; i++) {
    const uint32_t entry = uint32_t(entries[i / 2]);
    if (int32_t(guest::LoadU32(entry + 4)) == 1) {
      continue;
    }
    const uint32_t object = guest::LoadU32(entry);
    const uint32_t id = (i & 1) == 0 ? 152 : 159;
    const uint32_t function = guest::LoadU32(lifted::VtableWord(object) + 40);
    if (function == 0x8210BF40 && ITC_FLAG(native_action_mappers)) {
      // ActionMapper::Pressed's entry (src/hooks/action_mappers.cpp).
      r3 = action_mappers::Pressed(object, id);
      debug::PauseMenuLog_NoteSlotRead(10, object, id, kReturns[i], double(uint32_t(r3)));
    } else {
      const lifted::Result o = lifted::Call(
          function, args(object, id, regs.r5.u64, regs.r6.u64, regs.r7.u64, kReturns[i]));
      r3 = o.r3;
      f1 = o.f1;
    }
    end = (uint32_t(r3) & 0xFF) != 0;
  }
  const uint32_t ticks_at = uint32_t(states) + 9616;
  if (!end) {
    const uint32_t ticks = guest::LoadU32(ticks_at);
    if (ticks < 1800) {
      guest::StoreU32(ticks_at, ticks + 1);
      return done();
    }
  }
  guest::StoreU32(ticks_at, 0);
  {
    // ScreenFades::FadeOut (sub_8209D0C8), through its entry.
    const lifted::Result o =
        lifted::entry::e8209D0C8(args(guest::LoadU32(0x82001BF0), 0, 0, 0, 0, 0x82169238));
    r3 = o.r3;
    f1 = o.f1;
  }
  // Message 48 at the ring's end.
  const uint64_t ring = owner + 204;
  const uint64_t count = uint64_t(guest::LoadU32(uint32_t(ring) + 600)) + 1;
  const uint64_t last = uint64_t(guest::LoadU32(uint32_t(ring) + 604)) + count - 1;
  guest::StoreU32(uint32_t(ring) + 600, uint32_t(count));
  const uint64_t slot = last - uint64_t(uint32_t(last) / 50u) * 50;
  const uint32_t message = uint32_t(slot * 12 + ring);
  guest::StoreU32(message + 0, 48);
  guest::StoreU32(message + 4, 0);
  guest::StoreU32(message + 8, 0);
  return done();
}

// Defines an adapter: the flag, else the original.
#define ITC_RACE_STATES(address, step)    \
  ITC_NATIVE_ENTRY(address, ITC_FLAG(native_race_states)) { \
    hooks::step(ctx);               \
  }

// RaceProgress::Create (sub_821698B0) has no adapter: its only caller,
// RaceStates::Init, is native; --native_race_states switches it. Its register
// step stays for the harness.
ITC_RACE_STATES(821648E0, RaceStatesProgressReset)
ITC_RACE_STATES(821649B8, RaceStatesSetChecks)
ITC_RACE_STATES(82163440, RaceStatesReleaseRacers)
// Time::Sub (sub_82162230, never seen in play) has no adapter: its only
// caller, RaceProgress::CheckLap, is native; --native_race_states switches
// it.
ITC_RACE_STATES(82163398, RaceStatesFadeInFree)
ITC_RACE_STATES(82162310, RaceStatesFadeOut)
ITC_RACE_STATES(82168F50, RaceStatesEndWhenFaded)
ITC_RACE_STATES(82163920, RaceStatesUnload)
ITC_RACE_STATES(821632C8, RaceStatesOnRollingStart)
ITC_RACE_STATES(821643B0, RaceStatesOnStandingStart)
ITC_RACE_STATES(82163348, RaceStatesClearStep)
ITC_RACE_STATES(82163378, RaceStatesOnQuit)
ITC_RACE_STATES(821647B0, RaceStatesOnReplay)
ITC_RACE_STATES(82168B80, RaceStatesFreeStartTick)
ITC_RACE_STATES(82168500, RaceStatesQuitTick)
ITC_RACE_STATES(82167970, RaceStatesAfterRaceTick)
ITC_RACE_STATES(82166E50, RaceStatesRollingStartTick)
ITC_RACE_STATES(821674A0, RaceStatesCountdownTick)
ITC_RACE_STATES(821692C8, RaceStatesStandingStartTick)
ITC_RACE_STATES(82164DC0, RaceStatesBegin)
ITC_RACE_STATES(82167610, RaceStatesRaceTick)
ITC_RACE_STATES(82164458, RaceStatesOnGo)
ITC_RACE_STATES(821635D0, RaceStatesStartRoute)
ITC_RACE_STATES(82169920, RaceStatesInit)
ITC_RACE_STATES(821644D8, RaceStatesOnRaceEnd)
// Time::Add (sub_820FF458) keeps an adapter: the race HUD's splits
// (sub_82214BA8, sub_82214E78) and sub_820FF4D0, sub_820FF628 are recompiled.
ITC_RACE_STATES(820FF458, RaceStatesTimeAdd)
// The course record's CourseEntry::Clear (sub_82105BC8), Place
// (sub_82105EA0), Link (sub_82105D60), Unlink (sub_82105DC8), Insert
// (sub_82105E30), Add (sub_82105F50) and CourseRecords::Save (sub_82105C18)
// have no adapters: their only callers are OnRaceEnd and each other, native;
// --native_race_states switches OnRaceEnd.
// RaceProgress::RouteDistance (sub_82162330) has no adapter: its only
// caller, RaceProgress::StartRoute, is native; --native_race_states switches
// it. Its register step stays for the harness.
// sub_82163000 (never seen in play) has no adapter: its only caller,
// RaceProgress::FollowRoute, is native; --native_race_states switches it.
// RaceProgress::TickFraction (sub_82163140) and RoutePosition::NotAfter
// (sub_821622A8) have no adapters: their callers, RaceProgress::CheckLap and
// CheckFinish, are native; --native_race_states switches those callers.
// Their register steps stay for the harness.
// RaceStates::RacersNear (sub_82165AB0), RacersClose (sub_82165C78) and
// RacersStill (sub_82164A90) have no adapters: their callers,
// RaceStates::CountdownTick and StandingStartTick, are native;
// --native_race_states switches those callers. Their register steps stay
// for the harness.
// RouteSections::Before (sub_82162E70) and RoutePosition::MapToSection
// (sub_82163930) have no adapters: their callers, RaceProgress::FollowRoute,
// CheckLap and CheckFinish, are native. RaceProgress::CountTime
// (sub_82162E08), CheckLap (sub_82164090), CheckFinish (sub_82164E18),
// CountHits (sub_82164F08), Damage (sub_82164228), DrainSp (sub_821650A0)
// and Rank (sub_82162D80) have none either: their only caller,
// RaceStates::RaceTick, is native. --native_race_states switches those
// callers; the register steps stay for the harness.
// RouteSections::Beside (sub_82162F78) and RaceProgress::FollowRoute
// (sub_82163C50) have no adapters: their callers (StartRoute, FollowRoute,
// CheckLap and CheckFinish; OnGo and RaceTick) are native;
// --native_race_states switches those callers. The register steps stay for
// the harness.

// For the fallback originals (docs/missing-functions.md)
ITC_DIRECT_ENTRY(821622A8) { hooks::RaceStatesPositionNotAfter(ctx); }
ITC_DIRECT_ENTRY(82162330) { hooks::RaceStatesRouteDistance(ctx); }
ITC_DIRECT_ENTRY(82162D80) { hooks::RaceStatesRank(ctx); }
ITC_DIRECT_ENTRY(82162E08) { hooks::RaceStatesCountTime(ctx); }
ITC_DIRECT_ENTRY(82162F78) { hooks::RaceStatesSectionsBeside(ctx); }
ITC_DIRECT_ENTRY(82163140) { hooks::RaceStatesTickFraction(ctx); }
ITC_DIRECT_ENTRY(82163930) { hooks::RaceStatesMapToSection(ctx); }
ITC_DIRECT_ENTRY(82163C50) { hooks::RaceStatesFollowRoute(ctx); }
ITC_DIRECT_ENTRY(82164090) { hooks::RaceStatesCheckLap(ctx); }
ITC_DIRECT_ENTRY(82164228) { hooks::RaceStatesDamage(ctx); }
ITC_DIRECT_ENTRY(82164A90) { hooks::RaceStatesRacersStill(ctx); }
ITC_DIRECT_ENTRY(82164E18) { hooks::RaceStatesCheckFinish(ctx); }
ITC_DIRECT_ENTRY(82164F08) { hooks::RaceStatesCountHits(ctx); }
ITC_DIRECT_ENTRY(821650A0) { hooks::RaceStatesDrainSp(ctx); }
ITC_DIRECT_ENTRY(82165AB0) { hooks::RaceStatesRacersNear(ctx); }
ITC_DIRECT_ENTRY(82165C78) { hooks::RaceStatesRacersClose(ctx); }
ITC_DIRECT_ENTRY(821698B0) { hooks::RaceStatesProgressCreate(ctx); }
