// The race's update natively: adapters in front of src/race_update/
// (docs/functions/race-update.md), with the register steps the harness
// shares (hooks/race_update.h).

#include "hooks/race_update.h"
#include "lifted/names.h"
#include "lifted/entries.h"
#include "lifted/originals.h"
#include "hooks/native_entry.h"

#include "base/flags.h"
#include "frame_pacing/sim_step.h"
#include "frame_pacing/time_step.h"
#include "hooks/course_scenery.h"
#include "race_update/race_update.h"
#include "schema/race_update.h"
#include "lifted/sdk.h"

ITC_FLAG_BOOL(native_race_update, true, "ITC",
              "Run the race's update (docs/functions/race-update.md: RaceScene::VaryCar "
              "sub_8215B330 and RaceLights::Update sub_8215D008 with RaceLights::UploadDirectional "
              "sub_8215C698, no adapters: only the plain C++ below calls them; RaceScene::LoadScenery "
              "sub_8215B790, over the course scenery's plain C++ where it may run; RaceScene::RemakeCarModel "
              "sub_8215C0D8, its callees through their adapters; RaceScene::Update sub_8215D2B0 with "
              "Car::TickUpdate sub_8215C780 (no adapter: only Update's plain C++ calls it), Scenery::Update, the glows' slot 24, ScreenObject::Start "
              "and Stop through the guest) natively instead of "
              "through the translated code (the same words, bit for bit; checked by "
              "--run_harnesses=race_update)");

namespace hooks {

namespace ru = race_update;

ITC_REGS_STEP(RaceUpdateVaryCar) {
  ctx.fpscr.disableFlushMode();
  ru::VaryCar(ctx.r3.u32, ctx.r4.s32, ctx.r5.s32, ctx.r6.s32);
}

ITC_REGS_STEP(RaceUpdateLights) {
  ctx.fpscr.disableFlushMode();
  ctx.r4.u64 = ru::LightsUpdate(ctx.r3.u32, ctx.r1.u32 - ru::kLightsFrame);
  ctx.r3.u64 = ctx.r3.u64 + 16 + 96 * 11;
}

ITC_REGS_STEP(RaceUpdateLoadScenery) {
  CourseSceneryGuest guest{&ctx};
  const course_scenery::Calls calls = CourseSceneryCalls(&guest);
  const uint64_t lr = ctx.lr;
  ctx.fpscr.disableFlushMode();
  const uint32_t r3 = race_update::LoadScenery(calls, ctx.r1.u32, ctx.r3.u32);
  ctx.lr = lr;
  ctx.r3.u64 = r3;
}

race_update::GuestCall RaceUpdateGuestCall(lifted::Regs& ctx) {
  return [&ctx](uint32_t function, std::initializer_list<uint64_t> args, uint32_t frame,
                      uint32_t lr) {
    const uint64_t stack = ctx.r1.u64;
    lifted::Temp* registers[5] = {&ctx.r3, &ctx.r4, &ctx.r5, &ctx.r6, &ctx.r7};
    int i = 0;
    for (const uint64_t arg : args) {
      registers[i++]->u64 = arg;
    }
    ctx.r1.u64 = frame;
    ctx.lr = lr;
    lifted::CallFromContext(ctx, function);
    ctx.r1.u64 = stack;
    ctx.fpscr.disableFlushMode();
    return ctx.r3.u64;
  };
}

ITC_REGS_STEP(RaceUpdateRemakeCarModel) {
  const uint64_t lr = ctx.lr;
  ctx.fpscr.disableFlushMode();
  const race_update::GuestCall call = RaceUpdateGuestCall(ctx);
  const uint32_t r3 = race_update::RemakeCarModel(call, ctx.r1.u32, ctx.r4.u32, ctx.r5.u32,
                                                  ctx.r6.u32, ctx.r7.u64);
  ctx.lr = lr;
  ctx.r3.u64 = r3;
}

ITC_REGS_STEP(RaceUpdateTickUpdate) {
  const uint64_t lr = ctx.lr;
  ctx.fpscr.disableFlushMode();
  const race_update::GuestCall call = RaceUpdateGuestCall(ctx);
  const uint64_t r3 = race_update::TickUpdate(call, ctx.r1.u32, ctx.r3.u32);
  ctx.lr = lr;
  ctx.r3.u64 = r3;
}

ITC_REGS_STEP(RaceUpdateUpdate) {
  const uint64_t lr = ctx.lr;
  ctx.fpscr.disableFlushMode();
  race_update::UpdateCalls calls;
  calls.call = RaceUpdateGuestCall(ctx);
  calls.call_f1 = [&ctx](uint32_t function, uint32_t r3, double f1, uint32_t frame,
                         uint32_t return_address) {
    const uint64_t stack = ctx.r1.u64;
    ctx.r3.u64 = r3;
    ctx.f1.f64 = f1;
    ctx.r1.u64 = frame;
    ctx.lr = return_address;
    lifted::CallFromContext(ctx, function);
    ctx.r1.u64 = stack;
    ctx.fpscr.disableFlushMode();
    return ctx.r3.u64;
  };
  // Scenery::Update. The original has r28 = the scene there, only for its
  // register saves (r18 to r31): not carried by the view.
  calls.scenery_update = [&ctx](uint32_t manager, uint32_t /*scene*/, uint32_t frame) {
    const uint64_t stack = ctx.r1.u64;
    ctx.r3.u64 = manager;
    ctx.r1.u64 = frame;
    ctx.lr = 0x8215D2D8;
    lifted::Enter(ctx, game::Scenery::Update);
    ctx.r1.u64 = stack;
    ctx.fpscr.disableFlushMode();
    return ctx.r3.u64;
  };
  if (frame_pacing::DeltaTimeOn()) {
    frame_pacing::SimStep_NoteScene(ctx.r3.u32);
  }
  const uint64_t r3 = race_update::Update(calls, ctx.r1.u32, ctx.r3.u32);
  ctx.lr = lr;
  ctx.r3.u64 = r3;
}

void RaceUpdateSimTickUpdate(lifted::Regs& ctx, uint32_t scene) {
  const uint64_t lr = ctx.lr;
  ctx.fpscr.disableFlushMode();
  const race_update::GuestCall call = RaceUpdateGuestCall(ctx);
  race_update::TickUpdate(call, ctx.r1.u32 - 144,
                          schema::RaceScene(scene).car_slot_count_address(), false);
  ctx.lr = lr;
}

}  // namespace hooks

// Defines an adapter: the flag, else the original.
#define ITC_RACE_UPDATE(address, step)    \
  ITC_NATIVE_ENTRY(address, ITC_FLAG(native_race_update)) { \
    hooks::step(ctx);               \
  }

// RaceScene::VaryCar (sub_8215B330), RaceLights::Update (sub_8215D008) and
// Car::TickUpdate (sub_8215C780) have no adapters: their only callers in
// play, Car::TickUpdate's and RaceScene::Update's plain C++, call theirs;
// --native_race_update switches those (the register steps above stay for
// the harness).
// RaceScene::RemakeCarModel: r3 = the car slots (not read), r4 = the scene,
// r5 = a slot, r6 = a car, r7 = the paint pick; r3 = 0 or 1. Also from
// RaceScene::SetUpCars (recompiled).
ITC_RACE_UPDATE(8215C0D8, RaceUpdateRemakeCarModel)
// RaceScene::Update: r3 = the race scene; from RaceSceneMachine::OnUpdate
// (recompiled, a tail call).
ITC_RACE_UPDATE(8215D2B0, RaceUpdateUpdate)
// RaceLights::UploadDirectional (sub_8215C698) has no adapter: its only
// caller, RaceLights::Update, is native; --native_race_update switches it.

// RaceScene::LoadScenery: r3 = the race scene; from RaceSceneMachine::OnStart
// (recompiled). The original where the course scenery's set-up can't run
// natively.
ITC_NATIVE_ENTRY_ALWAYS(8215B790) {
  
  if (!ITC_FLAG(native_race_update) || !hooks::CourseScenerySetUpNative()) {
    lifted::original::c8215B790(ctx);
    return;
  }
  hooks::RaceUpdateLoadScenery(ctx);
}
