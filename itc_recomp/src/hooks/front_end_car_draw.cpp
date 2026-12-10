// The front end's car draw natively: adapters in front of
// src/front_end_car_draw/ (docs/functions/front-end-car-draw.md), with the
// register steps the harness shares (hooks/front_end_car_draw.h).

#include "hooks/front_end_car_draw.h"
#include "lifted/originals.h"
#include "hooks/native_entry.h"

#include "base/flags.h"
#include "car_makers/car_makers.h"
#include "hooks/load_poll.h"
#include "hooks/stand_models.h"
#include "hooks/scenery_lists.h"
#include "load_poll/load_poll.h"
#include "native/buffers.h"
#include "lifted/sdk.h"

ITC_FLAG_DECLARE(bool, native_vehicle_accessors);
ITC_FLAG_DECLARE(bool, native_math);
ITC_FLAG_DECLARE(bool, native_menu_sounds);
ITC_FLAG_DECLARE(bool, native_load_poll);
ITC_FLAG_DECLARE(bool, native_scenery_lists);
ITC_FLAG_DECLARE(bool, native_matrix_math);
ITC_FLAG_DECLARE(bool, native_accessories);

ITC_FLAG_BOOL(native_front_end_car_draw, true, "ITC",
              "Run the front end's car draw (docs/functions/front-end-car-draw.md): so far "
              "Plates::Hide sub_820DF190 and Show sub_820DF180, GarageStage::IsBusy "
              "sub_82179BE0, SyncPlates sub_8217AFE8, SetDrawWord sub_82178B40, StepAngles "
              "sub_82179C88, ApplyPreset sub_8217D2B0 and Command sub_82180108, and "
              "GarageAnims::Add sub_8217F9E0, Run sub_8217D120, Turn sub_82179D78, Open "
              "sub_82179DF0 and Close sub_82179EA8 (the doors' runners left to their "
              "originals), GarageStage::SetLightKit sub_82179678 with "
              "SceneModel::ApplyLightKit sub_820D9D10 (no adapter: its native callers call it), and Floor::Draw sub_820C8480 (with "
              "--native_scenery_lists and the command list's diagnostics off), "
              "GarageStage::SetLights sub_8217BA20, and GarageStage::PoseCar sub_8217CAB8 (with "
              "--native_matrix_math, --native_accessories and --native_memcpy), and "
              "GarageStage::Draw sub_8217FE60 (GarageCamera::Update, CarScene::Update and Draw "
              "through their overrides, inside their diagnostics' wraps), natively instead "
              "of through the translated code, "
              "with --native_vehicle_accessors, --native_math, --native_menu_sounds and "
              "--native_load_poll with its callees (else the originals; the same writes; "
              "checked by --run_harnesses=front_end_car_draw)");

namespace hooks {

namespace fe = front_end_car_draw;

bool FrontEndCarDrawCalleesNative() {
  return ITC_FLAG(native_vehicle_accessors) && ITC_FLAG(native_math) &&
         ITC_FLAG(native_menu_sounds) && ITC_FLAG(native_load_poll) && LoadPollCalleesNative();
}

fe::Calls FrontEndCarDrawCalls(lifted::Regs& ctx) {
  fe::Calls calls;
  calls.call = [&ctx](uint32_t function, const uint64_t* regs, int count,
                            const double* fregs, int fcount, uint32_t sp, uint32_t lr,
                            double* f1) -> uint64_t {
    const uint64_t stack = ctx.r1.u64;
    const uint64_t link = ctx.lr;
    ctx.r1.u64 = sp;
    ctx.lr = lr;
    lifted::Temp* gprs[8] = {&ctx.r3, &ctx.r4, &ctx.r5, &ctx.r6,
                            &ctx.r7, &ctx.r8, &ctx.r9, &ctx.r10};
    for (int i = 0; i < count; i++) {
      gprs[i]->u64 = regs[i];
    }
    ctx.fpscr.disableFlushMode();
    lifted::Temp* fprs[4] = {&ctx.f1, &ctx.f2, &ctx.f3, &ctx.f4};
    for (int i = 0; i < fcount; i++) {
      fprs[i]->f64 = fregs[i];
    }
    lifted::CallFromContext(ctx, function);
    ctx.r1.u64 = stack;
    ctx.lr = link;
    ctx.fpscr.disableFlushMode();
    if (f1 != nullptr) {
      *f1 = ctx.f1.f64;
    }
    return ctx.r3.u64;
  };
  return calls;
}

// The original unless the callees are native; else flush-to-zero off.
#define ITC_FRONT_END_ORIGINAL(address)  \
  if (!FrontEndCarDrawCalleesNative()) { \
    lifted::original::c##address(ctx);     \
    return;                              \
  }                                      \
  ctx.fpscr.disableFlushMode();

ITC_REGS_STEP(FrontEndCarDrawPlatesHide) {
  fe::PlatesHide(ctx.r3.u32);
}

ITC_REGS_STEP(FrontEndCarDrawPlatesShow) {
  fe::PlatesShow(ctx.r3.u32);
}

ITC_REGS_STEP(FrontEndCarDrawIsBusy) {
  ITC_FRONT_END_ORIGINAL(82179BE0)
  load_poll::Calls poll = LoadPollCalls(ctx);
  fe::Calls calls = FrontEndCarDrawCalls(ctx);
  calls.poll = &poll;
  ctx.r3.u64 = fe::GarageStageIsBusy(calls, ctx.r3.u32, ctx.r1.u32);
  ctx.fpscr.disableFlushMode();
}

ITC_REGS_STEP(FrontEndCarDrawSyncPlates) {
  ITC_FRONT_END_ORIGINAL(8217AFE8)
  load_poll::Calls poll = LoadPollCalls(ctx);
  fe::Calls calls = FrontEndCarDrawCalls(ctx);
  calls.poll = &poll;
  ctx.r3.u64 = fe::GarageStageSyncPlates(calls, ctx.r3.u32, ctx.r1.u32);
  ctx.fpscr.disableFlushMode();
}

ITC_REGS_STEP(FrontEndCarDrawSetDrawWord) {
  ITC_FRONT_END_ORIGINAL(82178B40)
  ctx.r3.u64 = fe::GarageStageSetDrawWord(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32);
}

ITC_REGS_STEP(FrontEndCarDrawStepAngles) {
  ctx.fpscr.disableFlushMode();
  fe::GarageStageStepAngles(ctx.r4.u32, ctx.r5.u32);
}

ITC_REGS_STEP(FrontEndCarDrawAnimsAdd) {
  ITC_FRONT_END_ORIGINAL(8217F9E0)
  const fe::Calls calls = FrontEndCarDrawCalls(ctx);
  ctx.r3.u64 = fe::GarageAnimsAdd(calls, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32,
                                  ctx.r7.u32, ctx.f1.f64, ctx.r1.u32);
  ctx.fpscr.disableFlushMode();
}

ITC_REGS_STEP(FrontEndCarDrawApplyPreset) {
  ITC_FRONT_END_ORIGINAL(8217D2B0)
  const fe::Calls calls = FrontEndCarDrawCalls(ctx);
  ctx.r3.u64 = fe::GarageStageApplyPreset(calls, ctx.r3.u64, ctx.r4.u32, ctx.r5.u32,
                                          ctx.r6.u32, ctx.r1.u32);
  ctx.fpscr.disableFlushMode();
}

ITC_REGS_STEP(FrontEndCarDrawCommand) {
  ITC_FRONT_END_ORIGINAL(82180108)
  const fe::Calls calls = FrontEndCarDrawCalls(ctx);
  ctx.r3.u64 = fe::GarageStageCommand(calls, ctx.r3.u64, ctx.r4.u32, ctx.r1.u32);
  ctx.fpscr.disableFlushMode();
}

ITC_REGS_STEP(FrontEndCarDrawAnimsTurn) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = fe::GarageAnimsTurn(ctx.r4.u32);
}

ITC_REGS_STEP(FrontEndCarDrawAnimsOpen) {
  ITC_FRONT_END_ORIGINAL(82179DF0)
  const fe::Calls calls = FrontEndCarDrawCalls(ctx);
  ctx.r3.u64 = fe::GarageAnimsOpen(calls, ctx.r4.u32, ctx.r1.u32);
  ctx.fpscr.disableFlushMode();
}

ITC_REGS_STEP(FrontEndCarDrawAnimsClose) {
  ITC_FRONT_END_ORIGINAL(82179EA8)
  const fe::Calls calls = FrontEndCarDrawCalls(ctx);
  ctx.r3.u64 = fe::GarageAnimsClose(calls, ctx.r4.u32, ctx.r1.u32);
  ctx.fpscr.disableFlushMode();
}

ITC_REGS_STEP(FrontEndCarDrawAnimsRun) {
  ITC_FRONT_END_ORIGINAL(8217D120)
  const fe::Calls calls = FrontEndCarDrawCalls(ctx);
  ctx.r3.u64 = fe::GarageAnimsRun(calls, ctx.r3.u32, ctx.r1.u32);
  ctx.fpscr.disableFlushMode();
}

ITC_REGS_STEP(FrontEndCarDrawApplyLightKit) {
  ITC_FRONT_END_ORIGINAL(820D9D10)
  load_poll::Calls poll = LoadPollCalls(ctx);
  fe::Calls calls = FrontEndCarDrawCalls(ctx);
  calls.poll = &poll;
  ctx.r3.u64 = fe::SceneModelApplyLightKit(calls, ctx.r3.u32, ctx.r1.u32);
  ctx.fpscr.disableFlushMode();
}

ITC_REGS_STEP(FrontEndCarDrawSetLightKit) {
  ITC_FRONT_END_ORIGINAL(82179678)
  load_poll::Calls poll = LoadPollCalls(ctx);
  fe::Calls calls = FrontEndCarDrawCalls(ctx);
  calls.poll = &poll;
  ctx.r3.u64 = fe::GarageStageSetLightKit(calls, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32,
                                          ctx.r6.u32, ctx.f1.f64, ctx.f2.f64, ctx.f3.f64,
                                          ctx.r1.u32);
  ctx.fpscr.disableFlushMode();
}

ITC_REGS_STEP(FrontEndCarDrawClearLightKit) {
  ITC_FRONT_END_ORIGINAL(821795E0)
  load_poll::Calls poll = LoadPollCalls(ctx);
  fe::Calls calls = FrontEndCarDrawCalls(ctx);
  calls.poll = &poll;
  ctx.r3.u64 = fe::GarageStageClearLightKit(calls, ctx.r3.u32, ctx.r4.u32, ctx.r1.u32);
  ctx.fpscr.disableFlushMode();
}

// `caller_r24`, handed to Model::DrawShape's recorder's context (a
// diagnostic word), isn't carried (the rewiring, stage 3): 0.
void FrontEndCarDrawFloorDraw(lifted::Regs& ctx) {
  // (the caller's r24: diagnostic only, not carried)
  FrontEndCarDrawFloorDraw(ctx, 0);
}
void FrontEndCarDrawFloorDraw(lifted::Regs& ctx, uint32_t caller_r24) {
  // Model::DrawShape's plain C++ only with its flag and without the command
  // list's diagnostics (as its adapter).
  if (!FrontEndCarDrawCalleesNative() || !ITC_FLAG(native_scenery_lists) ||
      SceneryListsSlotDiagnostics()) {
    lifted::original::c820C8480(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  SceneryDrawGuest guest{ctx};
  fe::Calls calls = FrontEndCarDrawCalls(ctx);
  calls.draw = SceneryListsDrawCalls(&guest);
  ctx.r3.u64 = fe::FloorDraw(calls, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, caller_r24,
                             ctx.r1.u32);
  ctx.fpscr.disableFlushMode();
}

ITC_REGS_STEP(FrontEndCarDrawSetLights) {
  ITC_FRONT_END_ORIGINAL(8217BA20)
  ctx.r3.u64 = fe::GarageStageSetLights(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32);
  ctx.fpscr.disableFlushMode();
}

ITC_REGS_STEP(FrontEndCarDrawPoseCar) {
  // The matrix math's and Matrix::FromScaleRotationTranslation's plain C++
  // only where their adapters would run it.
  if (!FrontEndCarDrawCalleesNative() || !ITC_FLAG(native_matrix_math) ||
      !ITC_FLAG(native_accessories) || !native::Buffers_NativeMemcpy()) {
    lifted::original::c8217CAB8(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  const fe::Calls calls = FrontEndCarDrawCalls(ctx);
  ctx.r3.u64 = fe::GarageStagePoseCar(calls, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32,
                                      ctx.r1.u32);
  ctx.fpscr.disableFlushMode();
}

bool FrontEndCarDrawDrawNative() {
  return ITC_FLAG(native_front_end_car_draw) && FrontEndCarDrawCalleesNative();
}

fe::DrawCallees FrontEndCarDrawDrawCallees(uint32_t caller_r24) {
  fe::DrawCallees callees;
  // PoseCar's and Floor::Draw's plain C++ where their adapters would run
  // them.
  callees.pose_native = ITC_FLAG(native_matrix_math) && ITC_FLAG(native_accessories) &&
                        native::Buffers_NativeMemcpy();
  callees.floor_native = ITC_FLAG(native_scenery_lists) && !SceneryListsSlotDiagnostics();
  callees.caller_r24 = caller_r24;
  return callees;
}

// `caller_r24`, handed to Floor::Draw (a diagnostic word of its draws'
// recorder's context), isn't carried (the rewiring, stage 3): 0.
void FrontEndCarDrawDraw(lifted::Regs& ctx) {
  // (the caller's r24: diagnostic only, not carried)
  FrontEndCarDrawDraw(ctx, 0);
}
void FrontEndCarDrawDraw(lifted::Regs& ctx, uint32_t caller_r24) {
  ITC_FRONT_END_ORIGINAL(8217FE60)
  const uint64_t lr = ctx.lr;
  load_poll::Calls poll = LoadPollCalls(ctx);
  SceneryDrawGuest guest{ctx};
  fe::Calls calls = FrontEndCarDrawCalls(ctx);
  calls.poll = &poll;
  calls.draw = SceneryListsDrawCalls(&guest);
  const fe::DrawCallees callees = FrontEndCarDrawDrawCallees(caller_r24);
  // Draw's arguments read first: the pending decals' reload goes through
  // ctx's registers (its last call leaves r3 = 1).
  const uint64_t holder = ctx.r3.u64;
  const uint32_t turn = ctx.r5.u32, sp = ctx.r1.u32;
  car_makers::GarageStageReloadPendingDecals(StandModelsGuestCall(ctx), uint32_t(holder), sp);
  ctx.r1.u64 = sp;
  ctx.r3.u64 = fe::GarageStageDraw(calls, holder, turn, callees, sp);
  ctx.lr = lr;
  ctx.fpscr.disableFlushMode();
}

#undef ITC_FRONT_END_ORIGINAL

}  // namespace hooks

#define ITC_FRONT_END_CAR_DRAW(address, step)    \
  ITC_NATIVE_ENTRY(address, ITC_FLAG(native_front_end_car_draw)) { \
    hooks::step(ctx);                      \
  }

ITC_FRONT_END_CAR_DRAW(82179BE0, FrontEndCarDrawIsBusy)
ITC_FRONT_END_CAR_DRAW(82178B40, FrontEndCarDrawSetDrawWord)
ITC_FRONT_END_CAR_DRAW(82180108, FrontEndCarDrawCommand)

// GarageStage::Draw.
ITC_NATIVE_ENTRY(8217FE60, ITC_FLAG(native_front_end_car_draw)) {
  // (the caller's r24: diagnostic only, not carried)
  hooks::FrontEndCarDrawDraw(ctx, 0);
}

// SceneModel::ApplyLightKit sub_820D9D10 has no adapter (removed, B7 loop,
// 2026-11-06): its callers in play, GarageStage::SetLightKit and the
// garage stage's re-applies (car_makers), are native and call its plain C++
// (its register step above is the harness's).
// No adapters (removed, B7 loop, 2026-11-07: their callers in play are
// native and call their plain C++; the register steps above are the
// harness's): GarageStage::SyncPlates sub_8217AFE8, GarageAnims::Run
// sub_8217D120, GarageStage::SetLights sub_8217BA20, PoseCar sub_8217CAB8
// and Floor::Draw sub_820C8480 (GarageStage::Draw), GarageStage::ApplyPreset
// sub_8217D2B0 (GarageStage::Draw and Command), GarageStage::SetLightKit
// sub_82179678 (GarageStage::Draw and TuningScreen::RestoreStand).
// No adapters (2026-11-04: their callers in play are native, which call
// their plain C++; the steps above are the harness's): Plates::Hide
// sub_820DF190 and Show sub_820DF180 (GarageStage::SyncPlates),
// GarageStage::StepAngles sub_82179C88 and GarageAnims::Add sub_8217F9E0
// (GarageStage::Command), GarageAnims::Turn sub_82179D78, Open sub_82179DF0
// and Close sub_82179EA8 (GarageAnims::Run).

// For the fallback originals (docs/missing-functions.md): the ports above
// with no adapter, called by address from lifted code, through their
// register steps (the originals where the steps fall back).
ITC_DIRECT_ENTRY(820C8480) {
  // Floor::Draw (the caller's r24: diagnostic only, not carried: 0).
  hooks::FrontEndCarDrawFloorDraw(ctx);
}
ITC_DIRECT_ENTRY(820D9D10) { hooks::FrontEndCarDrawApplyLightKit(ctx); }
ITC_DIRECT_ENTRY(820DF180) { hooks::FrontEndCarDrawPlatesShow(ctx); }
ITC_DIRECT_ENTRY(820DF190) { hooks::FrontEndCarDrawPlatesHide(ctx); }
ITC_DIRECT_ENTRY(82179678) { hooks::FrontEndCarDrawSetLightKit(ctx); }
ITC_DIRECT_ENTRY(82179C88) { hooks::FrontEndCarDrawStepAngles(ctx); }
ITC_DIRECT_ENTRY(82179D78) { hooks::FrontEndCarDrawAnimsTurn(ctx); }
ITC_DIRECT_ENTRY(82179DF0) { hooks::FrontEndCarDrawAnimsOpen(ctx); }
ITC_DIRECT_ENTRY(82179EA8) { hooks::FrontEndCarDrawAnimsClose(ctx); }
ITC_DIRECT_ENTRY(8217AFE8) { hooks::FrontEndCarDrawSyncPlates(ctx); }
ITC_DIRECT_ENTRY(8217BA20) { hooks::FrontEndCarDrawSetLights(ctx); }
ITC_DIRECT_ENTRY(8217CAB8) { hooks::FrontEndCarDrawPoseCar(ctx); }
ITC_DIRECT_ENTRY(8217D120) { hooks::FrontEndCarDrawAnimsRun(ctx); }
ITC_DIRECT_ENTRY(8217D2B0) { hooks::FrontEndCarDrawApplyPreset(ctx); }
ITC_DIRECT_ENTRY(8217F9E0) { hooks::FrontEndCarDrawAnimsAdd(ctx); }
