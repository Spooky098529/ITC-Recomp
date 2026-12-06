// The car draw natively: adapters in front of src/car_draw/
// (docs/functions/car-draw.md), with the register steps the harness shares
// (hooks/car_draw.h). SceneModel::IsNearPlayerHeight's adapter is in the
// diagnostics' wrap (src/debug/frame_state_diff.cpp) and
// BlinkTimers::Advance's in its render-only skip
// (src/frame_pacing/per_frame_logic.cpp), each calling these steps under the
// flag.

#include "hooks/car_draw.h"
#include "hooks/native_entry.h"
#include "lifted/originals.h"

#include "base/flags.h"
#include "frame_pacing/game_messages.h"
#include "hooks/load_poll.h"
#include "hooks/morph_jobs.h"
#include "hooks/second_set.h"
#include "lifted/sdk.h"

ITC_FLAG_DECLARE(bool, native_scenery_lists);
ITC_FLAG_DECLARE(bool, native_models);
ITC_FLAG_DECLARE(bool, native_matrix_math);
ITC_FLAG_DECLARE(bool, native_math);
ITC_FLAG_DECLARE(bool, native_nearest_lights);
ITC_FLAG_DECLARE(bool, native_vehicle_accessors);
ITC_FLAG_DECLARE(bool, native_track_zones);
ITC_FLAG_DECLARE(bool, per_tick_blink_timers);
ITC_FLAG_DECLARE(bool, native_second_set);
ITC_FLAG_DECLARE(bool, native_c_runtime);
ITC_FLAG_DECLARE(bool, native_material_passes);
ITC_FLAG_DECLARE(bool, native_accessories);
ITC_FLAG_DECLARE(bool, native_scene_models);
ITC_FLAG_DECLARE(bool, native_load_poll);

ITC_FLAG_BOOL(native_car_draw, true, "ITC",
              "Run the car draw (docs/functions/car-draw.md: Model::Draw sub_820D04E8 and "
              "CarPart::Draw sub_820D06F0 (the recorders, Model::RecordMaterials and "
              "Model::DrawShapeDepth as plain C++, the render queue's slot 4 a guest call), "
              "Matrix::Shadow sub_82597FE0 (no adapter: Gather's plain C++ calls it), CarLighting::Gather sub_820C9170 (with "
              "Lights::FindNearest, Vec4::Transform and cos as plain C++), "
              "LightKit::BlinkLevel sub_820DC4B0 (no adapter: the neons call it), BlinkTimers::Advance sub_820DC958 (inside "
              "its render-only skip, --per_tick_blink_timers), "
              "SceneModel::IsNearPlayerHeight sub_820DAB58 (inside the diagnostics' wrap), "
              "the morph Model::MorphShape sub_82595110 (no adapter: the wheels' draws call it; the job "
              "maker PoolMaker2::MakeMorphJob's plain C++ with --native_morph_jobs, else a guest "
              "call), "
              "WorkMem::AllocVertexBuffer sub_8258A9E8 (no adapter: MorphShape calls it), Model::QueueJobRelease sub_82594E88 (no adapter: MorphShape calls it) and "
              "XGSetVertexBufferHeader sub_8235A688 (no adapter: its caller calls it), the light "
              "kit SceneLights::Draw sub_820DDE58 (inside the diagnostics' wrap; it skips "
              "BlinkTimers::Advance as --per_tick_blink_timers says) with LightPoints::DrawFront "
              "sub_820DDAE8, DrawSides sub_820DDB98, DrawRear sub_820DDC48 and their neons "
              "sub_820DCC10, sub_820DD0B0 and sub_820DD5C0 (no adapters: only it calls them; the "
              "LEDs and spots guest calls), the parts' small draws "
              "(PartsPoints::DrawFrontBumperLights sub_820DE1C8, DrawRearBumperLights "
              "sub_820DE3C0, DrawLeftDoorPanel sub_820DE6E0, DrawDoorWindows02 sub_820DE760, "
              "DrawRightDoorPanel sub_820DE8C8, DrawDoorWindows01 sub_820DE948, DrawDoorsBody "
              "sub_820DEA88, DrawDoorsWindows sub_820DEAF0, DrawFendersBody sub_820DED88, "
              "DrawFenderLights sub_820DEDD8, DrawCabinWindow02 sub_820DEF38, DrawCabinWindow01 "
              "sub_820DEFA8, DrawEngine sub_820DF070, DrawFrontBumper sub_820DF308, "
              "DrawRearBumper sub_820DF458, DrawBonnet sub_820E0998, DrawLeftDoor sub_820E0B40 and "
              "DrawRightDoor sub_820E0E38 (the doors' matrices), DrawHeadlightBody sub_820E13E0 "
              "(the pop-up's matrix), DrawMirror sub_820E1138 "
              "and DrawWithShadow sub_820E1260, no adapters: the parts' top calls them; PartModel::SetPair1002Alpha, XPR::GetTexture "
              "and the matrix functions as plain C++), the head and tail lights with their "
              "camera-facing glows (PartsPoints::DrawTailLights sub_820DF8B0 and "
              "DrawHeadlights sub_820E1690, no adapters: the parts' top calls them; the material passes, Projector::Matrices and "
              "Model::Draw as plain C++), the shadows PartsPoints::DrawShadows sub_820E1D88 "
              "(no adapter: the parts' top calls it; CarLighting::Gather and Model::DrawShapeDepth "
              "as plain C++), and the parts' top "
              "SceneParts::Draw sub_820E2EE8 (inside the diagnostics' wrap) with "
              "PartsPoints::DrawFrontEnd sub_820E2448 and DrawRace sub_820E2760 (no adapters: "
              "only it calls them; the parts' draws above as plain C++), the interior's "
              "draws InteriorDials::DrawFaces sub_820E3170, InteriorPoints::DrawRollCage "
              "sub_820E3548, InteriorDials::DrawDigitalSpeed sub_820E39F8, DrawReadouts "
              "sub_820E51D0 (the cockpit dials' Dash::PoseTachometer a guest call), "
              "InteriorMeters::DrawFaces sub_820E3AD8 and InteriorPoints::DrawSeats "
              "sub_820E3CF0 (no adapters: the interior's lists call them; PartModel::SetTexture, "
              "Model::Draw and the matrix functions as plain C++), and the interior's top SceneInterior::Draw sub_820E53F0 (inside the "
              "diagnostics' wrap; Accessory::SetTexture and the accessories' set as plain C++ "
              "with --native_accessories and --native_scene_models, Accessory::Draw a guest "
              "call) with InteriorPoints::DrawFrontEnd sub_820E4078 and DrawRace sub_820E5220 "
              "(no adapters: only it calls them; Dash::PoseDials a guest call)), and the cockpit's "
              "top SceneCockpit::Draw sub_820DC498 (inside the diagnostics' wrap) with "
              "SceneCockpit::DrawBody sub_820DC350 (CarLighting::Gather and SceneInterior::Draw "
              "as plain C++), CockpitPoints::Draw sub_820DBD38, DrawFenders sub_820DB8C8, "
              "DrawCabinWindow sub_820DB980, DrawDoorWindow sub_820DBA38 and DrawHeadlights "
              "sub_820DBB88 (no adapters: only the cockpit's top reaches them), and the traffic "
              "body's top SceneTraffic::Draw sub_820E6A40 (inside the diagnostics' wrap; "
              "CarLighting::Gather and Model::DrawShapeDepth as plain C++) with "
              "TrafficPoints::Draw sub_820E6820, DrawBody sub_820E55A0, DrawWindow "
              "sub_820E5668, DrawTailLights sub_820E5B08 and DrawHeadlights sub_820E61D8 (no "
              "adapters: only it reaches them; their glows as the parts' lamps'), and the wheels' "
              "tires WheelPoints::DrawTire sub_820E8AE8 and DrawTireMorphed sub_820E9318 and set "
              "a's rims DrawRimA sub_820E9A28 and DrawRimAMorphed sub_820EA148 and set b's "
              "DrawRimB sub_820EA950 and the brakes DrawBrakes sub_820EB388 and "
              "DrawBrakesMorphed sub_820EBEB8 (no adapters: the wheels' lists call them), and the wheels' top SceneWheels::Draw "
              "sub_820ECE28 (inside the diagnostics' wrap) with WheelPoints::Draw sub_820ECA30 "
              "and DrawMorphed sub_820ECB68 (no adapters: only it calls them), and the root "
              "Car::DrawUpdate sub_820DAC68 (inside the diagnostics' wrap; the scene models' "
              "finishers and apply steps, ScenePools::ReleaseB, Vec4::Transform and the draws "
              "above as plain C++, each inside its wrap's checks, with --native_load_poll) (the matrix "
              "functions, memcpy, CarPart::Draw, PartModel::FlipCulling and SetAlpha, the "
              "tire's weights, "
              "Morph::SetUp and Model::MorphShape as plain C++) "
              "natively instead of through the translated code, with --native_scenery_lists, "
              "--native_models, --native_matrix_math, --native_math, --native_nearest_lights, "
              "--native_vehicle_accessors, --native_track_zones, --native_second_set, "
              "--native_c_runtime and --native_material_passes (else the originals; the "
              "same writes; checked by --run_harnesses=car_draw)");

namespace hooks {

bool CarDrawModelCalleesNative() {
  return ITC_FLAG(native_scenery_lists) && ITC_FLAG(native_models) &&
         !SceneryListsSlotDiagnostics();
}

bool CarDrawLightingCalleesNative() {
  return ITC_FLAG(native_matrix_math) && ITC_FLAG(native_math) &&
         ITC_FLAG(native_nearest_lights);
}

bool CarDrawHeightCalleesNative() {
  return ITC_FLAG(native_vehicle_accessors) && ITC_FLAG(native_track_zones) &&
         ITC_FLAG(native_matrix_math);
}

bool CarDrawMorphCalleesNative() {
  return !SceneryListsSlotDiagnostics() && ITC_FLAG(native_second_set) &&
         ITC_FLAG(native_models) && ITC_FLAG(native_c_runtime);
}

bool CarDrawLightKitCalleesNative() {
  return CarDrawModelCalleesNative() && ITC_FLAG(native_material_passes) &&
         ITC_FLAG(native_second_set) && ITC_FLAG(native_matrix_math);
}

bool CarDrawPartsCalleesNative() {
  return CarDrawModelCalleesNative() && ITC_FLAG(native_material_passes) &&
         ITC_FLAG(native_matrix_math);
}

bool CarDrawCalleesNative() {
  return CarDrawModelCalleesNative() && CarDrawLightingCalleesNative() &&
         CarDrawHeightCalleesNative();
}

namespace {

// Calls::call's body: any guest function by address from the frame at `sp`
// with `lr`, r3 on from `regs`; its r3.
uint64_t CarDrawGuestCall(SceneryDrawGuest* guest, uint32_t function, const uint64_t* regs,
                          int count, uint32_t sp, uint32_t lr) {
  lifted::Regs& ctx = guest->ctx;
  const uint64_t stack = ctx.r1.u64;
  ctx.r1.u64 = sp;
  ctx.lr = lr;
  lifted::Temp* registers[8] = {&ctx.r3, &ctx.r4, &ctx.r5, &ctx.r6,
                               &ctx.r7, &ctx.r8, &ctx.r9, &ctx.r10};
  for (int i = 0; i < count; i++) {
    registers[i]->u64 = regs[i];
  }
  ctx.fpscr.disableFlushMode();
  lifted::CallFromContext(ctx, function);
  ctx.r1.u64 = stack;
  ctx.fpscr.disableFlushMode();
  return ctx.r3.u64;
}

}  // namespace

car_draw::Calls CarDrawCalls(SceneryDrawGuest* guest) {
  car_draw::Calls calls;
  calls.draw = SceneryListsDrawCalls(guest);
  calls.memcpy = [guest](uint32_t to, uint32_t from, uint32_t bytes, uint32_t sp, uint32_t lr) {
    lifted::Regs& ctx = guest->ctx;
    const uint64_t stack = ctx.r1.u64;
    ctx.r1.u64 = sp;
    ctx.lr = lr;
    ctx.r3.u64 = to;
    ctx.r4.u64 = from;
    ctx.r5.u64 = bytes;
    lifted::original::c825A7410(ctx);
    ctx.r1.u64 = stack;
    ctx.fpscr.disableFlushMode();
  };
  calls.find_nearest = [guest](const uint64_t regs[7], double f1, double f2, double f3,
                               uint32_t sp, uint32_t lr) {
    lifted::Regs& ctx = guest->ctx;
    const uint64_t stack = ctx.r1.u64;
    ctx.r1.u64 = sp;
    ctx.lr = lr;
    lifted::Temp* registers[7] = {&ctx.r3, &ctx.r4, &ctx.r5, &ctx.r6, &ctx.r7, &ctx.r8, &ctx.r9};
    for (int i = 0; i < 7; i++) {
      registers[i]->u64 = regs[i];
    }
    ctx.f1.f64 = f1;
    ctx.f2.f64 = f2;
    ctx.f3.f64 = f3;
    ctx.fpscr.disableFlushMode();
    lifted::original::c820F4128(ctx);
    ctx.r1.u64 = stack;
    ctx.fpscr.disableFlushMode();
    return ctx.r3.u64;
  };
  if (MorphJobsMakersNative()) {
    calls.make_morph_job = [guest](uint32_t maker, uint32_t morph,
                                   uint32_t sp) -> std::optional<uint32_t> {
      lifted::Regs& ctx = guest->ctx;
      const auto job = morph_jobs::MakeJob(morph_jobs::Kind::kMorph, maker, morph, sp,
                                           MorphJobsConstructCalls(ctx));
      ctx.fpscr.disableFlushMode();
      return job;
    };
  }
  calls.call = [guest](uint32_t function, const uint64_t* regs, int count, uint32_t sp,
                       uint32_t lr) { return CarDrawGuestCall(guest, function, regs, count, sp, lr); };
  // r24 and r28 aren't carried (the rewiring, stage 3): the callees only
  // put them in their recorder's context's diagnostic words, so these are
  // `call`. Each captures `guest` alone, as `call` does (a captured copy of
  // `call` itself would outgrow std::function's inline buffer and be
  // allocated on every CarDrawCalls).
  calls.call_r28 = [guest](uint32_t function, const uint64_t* regs, int count, uint32_t sp,
                           uint32_t lr, uint64_t) {
    return CarDrawGuestCall(guest, function, regs, count, sp, lr);
  };
  calls.call_r24 = [guest](uint32_t function, const uint64_t* regs, int count, uint32_t sp,
                           uint32_t lr, uint64_t) {
    return CarDrawGuestCall(guest, function, regs, count, sp, lr);
  };
  calls.call_r24_r28 = [guest](uint32_t function, const uint64_t* regs, int count, uint32_t sp,
                               uint32_t lr, uint64_t, uint64_t) {
    return CarDrawGuestCall(guest, function, regs, count, sp, lr);
  };
  return calls;
}

bool CarDrawBlinkTimersHeld() {
  return frame_pacing::GameMessages_IsRenderOnlyPass() && ITC_FLAG(per_tick_blink_timers);
}

namespace {

// r3 as a draw leaves it: the last queue call's (left in ctx by the guest
// call), else the draw's (r3 as it came, all 64 bits, when that's the
// draw's: Model::Draw's model when its +28 is 0).
void LeaveDraw(lifted::Regs& ctx, const car_draw::Draw& draw) {
  if (!draw.queued && draw.r3 != ctx.r3.u32) {
    ctx.r3.u64 = draw.r3;
  }
  ctx.fpscr.disableFlushMode();
}

}  // namespace

ITC_REGS_STEP(CarDrawCarPartDraw) {
  if (!CarDrawModelCalleesNative()) {
    lifted::original::c820D06F0(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  const uint64_t lr = ctx.lr;
  SceneryDrawGuest guest{ctx};
  const car_draw::Calls calls = CarDrawCalls(&guest);
  // (the caller's r24 and r28: diagnostic only, not carried)
  const auto draw = car_draw::CarPartDraw(calls, ctx.r1.u32, ctx.r3.u32, ctx.r4.u32,
                                          ctx.r5.u32, ctx.r6.u32, ctx.r7.u32, 0, 0);
  if (!draw) {
    lifted::original::c820D06F0(ctx);
    return;
  }
  ctx.lr = lr;
  LeaveDraw(ctx, *draw);
}

ITC_REGS_STEP(CarDrawBlinkTimersAdvance) {
  ctx.fpscr.disableFlushMode();
  car_draw::BlinkTimersAdvance(ctx.r3.u32, ctx.r1.u32);
}

ITC_REGS_STEP(CarDrawIsNearPlayerHeight) {
  if (!CarDrawHeightCalleesNative()) {
    lifted::original::c820DAB58(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  const uint64_t lr = ctx.lr;
  SceneryDrawGuest guest{ctx};
  const car_draw::Calls calls = CarDrawCalls(&guest);
  ctx.r3.u64 =
      car_draw::SceneModelIsNearPlayerHeight(calls, ctx.r1.u32, ctx.r3.u32, ctx.r4.u32);
  ctx.lr = lr;
  ctx.fpscr.disableFlushMode();
}

namespace {

void LeaveLeft(lifted::Regs& ctx, const car_draw::Left& left) {
  if (!left.in_ctx) {
    ctx.r3.u64 = left.r3;
  }
  ctx.fpscr.disableFlushMode();
}

}  // namespace

ITC_REGS_STEP(CarDrawSceneLightsDraw) {
  if (!CarDrawLightKitCalleesNative()) {
    lifted::original::c820DDE58(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  const uint64_t lr = ctx.lr;
  SceneryDrawGuest guest{ctx};
  const car_draw::Calls calls = CarDrawCalls(&guest);
  // (the caller's r24 and r28: diagnostic only, not carried)
  const auto left = car_draw::SceneLightsDraw(calls, ctx.r1.u32, ctx.r3.u32, ctx.r4.u32,
                                              !CarDrawBlinkTimersHeld(), 0, 0);
  ctx.lr = lr;
  LeaveLeft(ctx, left);
}

bool CarDrawShadowsCalleesNative() {
  return CarDrawPartsCalleesNative() && CarDrawLightingCalleesNative();
}

ITC_REGS_STEP(CarDrawSceneParts) {
  if (!CarDrawShadowsCalleesNative()) {
    lifted::original::c820E2EE8(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  const uint64_t lr = ctx.lr;
  SceneryDrawGuest guest{ctx};
  const car_draw::Calls calls = CarDrawCalls(&guest);
  // (the caller's r24: diagnostic only, not carried)
  const car_draw::Left left =
      car_draw::ScenePartsDraw(calls, ctx.r1.u32, ctx.r3.u64, ctx.r4.u32, 0);
  ctx.lr = lr;
  LeaveLeft(ctx, left);
}


// --- The interior ---

bool CarDrawInteriorCalleesNative() {
  return CarDrawPartsCalleesNative();
}

ITC_REGS_STEP(CarDrawSceneInterior) {
  if (!CarDrawInteriorCalleesNative() || !ITC_FLAG(native_accessories) ||
      !ITC_FLAG(native_scene_models)) {
    lifted::original::c820E53F0(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  const uint64_t lr = ctx.lr;
  SceneryDrawGuest guest{ctx};
  const car_draw::Calls calls = CarDrawCalls(&guest);
  // (the caller's r24 and r28: diagnostic only, not carried)
  const car_draw::Left left =
      car_draw::SceneInteriorDraw(calls, ctx.r1.u32, ctx.r3.u64, ctx.r4.u32, 0, 0);
  ctx.lr = lr;
  LeaveLeft(ctx, left);
}

// --- The cockpit ---

bool CarDrawCockpitCalleesNative() {
  return CarDrawInteriorCalleesNative() && ITC_FLAG(native_accessories) &&
         ITC_FLAG(native_scene_models) && CarDrawLightingCalleesNative();
}

ITC_REGS_STEP(CarDrawSceneCockpit) {
  if (!CarDrawCockpitCalleesNative()) {
    lifted::original::c820DC498(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  const uint64_t lr = ctx.lr;
  SceneryDrawGuest guest{ctx};
  const car_draw::Calls calls = CarDrawCalls(&guest);
  // (the caller's r24 and r28: diagnostic only, not carried)
  const car_draw::Left left =
      car_draw::SceneCockpitDraw(calls, ctx.r1.u32, ctx.r3.u64, ctx.r4.u32, 0, 0);
  ctx.lr = lr;
  LeaveLeft(ctx, left);
}

// --- The traffic body ---

ITC_REGS_STEP(CarDrawSceneTraffic) {
  if (!CarDrawShadowsCalleesNative()) {
    lifted::original::c820E6A40(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  const uint64_t lr = ctx.lr;
  SceneryDrawGuest guest{ctx};
  const car_draw::Calls calls = CarDrawCalls(&guest);
  // (the caller's r24: diagnostic only, not carried)
  const car_draw::Left left =
      car_draw::SceneTrafficDraw(calls, ctx.r1.u32, ctx.r3.u32, ctx.r4.u32, 0);
  ctx.lr = lr;
  LeaveLeft(ctx, left);
}

// --- The wheels ---

bool CarDrawWheelsCalleesNative() {
  return CarDrawPartsCalleesNative() && CarDrawMorphCalleesNative();
}

ITC_REGS_STEP(CarDrawSceneWheels) {
  if (!CarDrawWheelsCalleesNative()) {
    lifted::original::c820ECE28(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  const uint64_t lr = ctx.lr;
  SceneryDrawGuest guest{ctx};
  const car_draw::Calls calls = CarDrawCalls(&guest);
  // (the caller's r24: diagnostic only, not carried)
  const car_draw::Left left =
      car_draw::SceneWheelsDraw(calls, ctx.r1.u32, ctx.r3.u32, ctx.r4.u32, 0);
  ctx.lr = lr;
  LeaveLeft(ctx, left);
}

// --- The root ---

bool CarDrawUpdateCalleesNative() {
  return CarDrawHeightCalleesNative() && CarDrawLightKitCalleesNative() &&
         CarDrawShadowsCalleesNative() && CarDrawCockpitCalleesNative() &&
         CarDrawWheelsCalleesNative() && ITC_FLAG(native_load_poll) && LoadPollCalleesNative() &&
         ITC_FLAG(native_second_set);
}

ITC_REGS_STEP(CarDrawUpdate) {
  if (!CarDrawUpdateCalleesNative()) {
    lifted::original::c820DAC68(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  const uint64_t lr = ctx.lr;
  SceneryDrawGuest guest{ctx};
  const car_draw::Calls calls = CarDrawCalls(&guest);
  load_poll::Calls poll = LoadPollCalls(ctx);
  const second_set::ReleaseCalls release = SecondSetReleaseCalls(ctx);
  // (the caller's r24: diagnostic only, not carried)
  const car_draw::Left left = car_draw::CarDrawUpdate(calls, poll, release, ctx.r1.u32,
                                                      ctx.r3.u64, 0, !CarDrawBlinkTimersHeld());
  ctx.lr = lr;
  LeaveLeft(ctx, left);
}

// A direct entry's draw (docs/missing-functions.md): the plain C++ with the
// area's calls from the register view, r3 as the original leaves it. No
// callees check: there's no original to fall back to, and the native
// callers call these the same way.
template <typename Draw>
void CarDrawDirect(lifted::Regs& ctx, Draw draw) {
  ctx.fpscr.disableFlushMode();
  const uint64_t lr = ctx.lr;
  SceneryDrawGuest guest{ctx};
  const car_draw::Calls calls = CarDrawCalls(&guest);
  const car_draw::Left left = draw(calls);
  ctx.lr = lr;
  LeaveLeft(ctx, left);
}

}  // namespace hooks

#define ITC_CAR_DRAW(address, step)                         \
  ITC_NATIVE_ENTRY(address, ITC_FLAG(native_car_draw)) {    \
    hooks::step(ctx);                                 \
  }

// CarPart::Draw's adapter is also what the native cockpit dials call
// (src/hooks/cockpit_dials.cpp). No adapter: Matrix::Shadow sub_82597FE0
// (2026-11-01; its only caller, CarLighting::Gather, calls the plain C++),
// WorkMem::AllocVertexBuffer sub_8258A9E8 and Model::QueueJobRelease
// sub_82594E88 (2026-11-03; their caller in play, Model::MorphShape, calls
// the plain C++), LightKit::BlinkLevel sub_820DC4B0 (2026-11-03; its
// callers, the neons, are plain C++), the parts' small draws
// PartsPoints::DrawFrontBumperLights sub_820DE1C8 to DrawWithShadow
// sub_820E1260, the head and tail lights PartsPoints::DrawHeadlights
// sub_820E1690 and DrawTailLights sub_820DF8B0 and the shadows
// PartsPoints::DrawShadows sub_820E1D88 (2026-11-03; their callers, the
// parts' top, are plain C++), and the interior's leaves
// InteriorDials::DrawFaces sub_820E3170, DrawDigitalSpeed sub_820E39F8 and
// DrawReadouts sub_820E51D0, InteriorMeters::DrawFaces sub_820E3AD8,
// InteriorPoints::DrawSeats sub_820E3CF0 and DrawRollCage sub_820E3548
// (2026-11-04; their callers, the interior's lists, are plain C++), and the
// traffic body's TrafficPoints::DrawBody sub_820E55A0, DrawWindow
// sub_820E5668, DrawTailLights sub_820E5B08 and DrawHeadlights sub_820E61D8
// and TrafficPoints::Draw sub_820E6820 (2026-11-04; their callers,
// TrafficPoints::Draw and SceneTraffic::Draw, are plain C++), Model::Draw
// sub_820D04E8 and CarLighting::Gather sub_820C9170 (2026-11-04; their
// callers in play, CarPart::Draw, the lamps, the seats, the shadows, the
// cockpit's body and SceneTraffic::Draw, are plain C++), and
// Model::MorphShape sub_82595110 (2026-11-04; its callers, the morphed wheel
// draws and WheelPoints::DrawBrakes, are plain C++), and the wheels' tires,
// rims and brakes WheelPoints::DrawTire sub_820E8AE8, DrawTireMorphed
// sub_820E9318, DrawRimA sub_820E9A28, DrawRimAMorphed sub_820EA148, DrawRimB
// sub_820EA950, DrawBrakes sub_820EB388 and DrawBrakesMorphed sub_820EBEB8
// (2026-11-04; their callers, WheelPoints::Draw and DrawMorphed, are plain
// C++).
ITC_CAR_DRAW(820D06F0, CarDrawCarPartDraw)
#undef ITC_CAR_DRAW

// For the fallback originals (docs/missing-functions.md): the hand ports
// with no adapter that lifted/originals.cpp calls by address. r1 is the
// stack; the callers' r24 and r28 aren't carried (diagnostic only), so 0.
#define ITC_CAR_DRAW_DIRECT(address, ...)                                    \
  ITC_DIRECT_ENTRY(address) {                                                \
    hooks::CarDrawDirect(ctx, [&](const car_draw::Calls& calls) {            \
      [[maybe_unused]] const uint32_t r1 = ctx.r1.u32, r3 = ctx.r3.u32;       \
      [[maybe_unused]] const uint32_t r4 = ctx.r4.u32, r5 = ctx.r5.u32;       \
      [[maybe_unused]] const uint32_t r6 = ctx.r6.u32;                        \
      return car_draw::__VA_ARGS__;                                          \
    });                                                                      \
  }

// The cockpit and the light kit's neons (never had adapters).
ITC_CAR_DRAW_DIRECT(820DBD38, CockpitPointsDraw(calls, r1, r3, r4, 0))
ITC_CAR_DRAW_DIRECT(820DCC10, LightPointsDrawNeon(calls, car_draw::LightGroup::kFront, r1, r3,
                                                  ctx.r4.u64, r5, r6, 0, 0))
ITC_CAR_DRAW_DIRECT(820DD0B0, LightPointsDrawNeon(calls, car_draw::LightGroup::kSides, r1, r3,
                                                  ctx.r4.u64, r5, r6, 0, 0))
ITC_CAR_DRAW_DIRECT(820DD5C0, LightPointsDrawNeon(calls, car_draw::LightGroup::kRear, r1, r3,
                                                  ctx.r4.u64, r5, r6, 0, 0))
// The parts' small draws, the lamps and the shadows.
ITC_CAR_DRAW_DIRECT(820DE1C8, PartsDrawFrontBumperLights(calls, r1, r3, r4, r5, r6, 0))
ITC_CAR_DRAW_DIRECT(820DE3C0, PartsDrawRearBumperLights(calls, r1, r3, r4, r5, 0))
ITC_CAR_DRAW_DIRECT(820DE6E0, PartsDrawDoorPanel(calls, false, r1, r3, r4, r5, 0))
ITC_CAR_DRAW_DIRECT(820DE760, PartsDrawDoorWindows(calls, false, r1, r3, r4, r5, 0))
ITC_CAR_DRAW_DIRECT(820DE8C8, PartsDrawDoorPanel(calls, true, r1, r3, r4, r5, 0))
ITC_CAR_DRAW_DIRECT(820DE948, PartsDrawDoorWindows(calls, true, r1, r3, r4, r5, 0))
ITC_CAR_DRAW_DIRECT(820DEA88, PartsDrawDoorsBody(calls, r1, r3, r4, r5, 0))
ITC_CAR_DRAW_DIRECT(820DEAF0, PartsDrawDoorsWindows(calls, r1, r3, r4, r5, 0))
ITC_CAR_DRAW_DIRECT(820DED88, PartsDrawFendersBody(calls, r1, r3, r4, r5, 0))
ITC_CAR_DRAW_DIRECT(820DEDD8, PartsDrawFenderLights(calls, r1, r3, r4, r5, r6, 0))
ITC_CAR_DRAW_DIRECT(820DEF38, PartsDrawCabinWindow02(calls, r1, r3, r4, r5, 0))
ITC_CAR_DRAW_DIRECT(820DEFA8, PartsDrawCabinWindow01(calls, r1, r3, r4, r5, 0))
ITC_CAR_DRAW_DIRECT(820DF070, PartsDrawEngine(calls, r1, r3, r4, r5, 0))
ITC_CAR_DRAW_DIRECT(820DF308, PartsDrawFrontBumper(calls, r1, r3, r4, r5, 0))
ITC_CAR_DRAW_DIRECT(820DF458, PartsDrawRearBumper(calls, r1, r3, r4, r5, 0))
ITC_CAR_DRAW_DIRECT(820DF8B0, PartsDrawTailLights(calls, r1, r3, r4, r5, 0, 0))
ITC_CAR_DRAW_DIRECT(820E0998, PartsDrawBonnet(calls, r1, r3, r4, r5, 0))
ITC_CAR_DRAW_DIRECT(820E0B40, PartsDrawDoor(calls, false, r1, r3, r4, r5, 0))
ITC_CAR_DRAW_DIRECT(820E0E38, PartsDrawDoor(calls, true, r1, r3, r4, r5, 0))
ITC_CAR_DRAW_DIRECT(820E1138, PartsDrawShadowed(calls, true, r1, r3, r5, r6, 0))
ITC_CAR_DRAW_DIRECT(820E1260, PartsDrawShadowed(calls, false, r1, r3, r5, r4 + 16, 0))
ITC_CAR_DRAW_DIRECT(820E13E0, PartsDrawHeadlightBody(calls, r1, r3, r4, r5, 0))
ITC_CAR_DRAW_DIRECT(820E1690, PartsDrawHeadlights(calls, r1, r3, r4, r5, ctx.r6.u64, ctx.r7.u64,
                                                  0))
ITC_CAR_DRAW_DIRECT(820E1D88, PartsDrawShadows(calls, r1, r3, r4))
// The interior's leaves.
ITC_CAR_DRAW_DIRECT(820E3170, InteriorDrawDialFaces(calls, r1, r3, r4, r5, 0, 0))
ITC_CAR_DRAW_DIRECT(820E3548, InteriorDrawRollCage(calls, r1, r3, r4, r5, 0, 0))
ITC_CAR_DRAW_DIRECT(820E3AD8, InteriorDrawMeterFaces(calls, r1, ctx.r3.u64, r4, r5, 0))
ITC_CAR_DRAW_DIRECT(820E3CF0, InteriorDrawSeats(calls, r1, r3, r4, r5, 0, 0))
ITC_CAR_DRAW_DIRECT(820E51D0, InteriorDrawReadouts(calls, r1, ctx.r3.u64, r4, r5, 0, 0))
// The traffic body's leaves.
ITC_CAR_DRAW_DIRECT(820E55A0, TrafficDrawBody(calls, r1, r3, r4, r5, 0))
ITC_CAR_DRAW_DIRECT(820E5668, TrafficDrawWindow(calls, r1, r3, r4, r5, 0))
ITC_CAR_DRAW_DIRECT(820E5B08, TrafficDrawTailLights(calls, r1, r3, r4, r5, 0, 0))
ITC_CAR_DRAW_DIRECT(820E61D8, TrafficDrawHeadlights(calls, r1, r3, r4, r5, 0, 0))
// The wheels' tires, rims and brakes (r4 the camera pass, r5 the block).
ITC_CAR_DRAW_DIRECT(820E8AE8, WheelsDrawTire(calls, r1, r3, r4, r5))
ITC_CAR_DRAW_DIRECT(820E9318, WheelsDrawTireMorphed(calls, r1, r3, r4, r5, 0))
ITC_CAR_DRAW_DIRECT(820E9A28, WheelsDrawRimA(calls, r1, r3, r4, r5, 0))
ITC_CAR_DRAW_DIRECT(820EA148, WheelsDrawRimAMorphed(calls, r1, r3, r4, r5, 0))
ITC_CAR_DRAW_DIRECT(820EA950, WheelsDrawRimB(calls, r1, r3, r4, r5))
ITC_CAR_DRAW_DIRECT(820EB388, WheelsDrawBrakes(calls, r1, r3, r4, r5, 0))
ITC_CAR_DRAW_DIRECT(820EBEB8, WheelsDrawBrakesMorphed(calls, r1, r3, r4, r5, 0))
#undef ITC_CAR_DRAW_DIRECT

// XGSetVertexBufferHeader: r3 = the length, r4 = the usage, r5 = the pool
// (not read), r6 = the offset, r7 = the header; returns the header.
ITC_DIRECT_ENTRY(8235A688) {
  ctx.r3.u64 = car_draw::XgSetVertexBufferHeader(ctx.r3.u32, ctx.r4.u32, ctx.r6.u32,
                                                 ctx.r7.u32, ctx.r1.u32);
}

// Matrix::Shadow (a leaf): r3 = out, r4 = the light, r5 = a point, r6 = the
// normal; r3 left as it came, as the original's.
ITC_DIRECT_ENTRY(82597FE0) {
  ctx.fpscr.disableFlushMode();
  car_draw::MatrixShadow(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r1.u32);
}

// For the fallback originals (docs/missing-functions.md), called by the
// lift.py batches by address.
// WorkMem::AllocVertexBuffer: r3 = &the header out, r4 = the bytes; r3 the
// memory. The original where the plain C++ declines (a debug message).
ITC_DIRECT_ENTRY(8258A9E8) {
  ctx.fpscr.disableFlushMode();
  const auto memory = car_draw::WorkMemAllocVertexBuffer(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32);
  if (!memory) {
    lifted::original::c8258A9E8(ctx);
    return;
  }
  ctx.r3.u64 = *memory;
}
// Model::QueueJobRelease: r4 = the job (r3 not read); r3 the render queue
// call's. The original where the plain C++ declines (no room on the list:
// nothing done).
ITC_DIRECT_ENTRY(82594E88) {
  ctx.fpscr.disableFlushMode();
  const uint64_t lr = ctx.lr;
  std::optional<car_draw::Left> left;
  {
    hooks::SceneryDrawGuest guest{ctx};
    const car_draw::Calls calls = hooks::CarDrawCalls(&guest);
    left = car_draw::ModelQueueJobRelease(calls, ctx.r4.u32, ctx.r1.u32);
  }
  if (!left) {
    lifted::original::c82594E88(ctx);
    return;
  }
  ctx.lr = lr;
  hooks::LeaveLeft(ctx, *left);
}

// For the fallback originals (docs/missing-functions.md): the stale
// originals' round. r1 is the stack; the callers' r24 and r28 aren't carried
// (diagnostic only), so 0.
#define ITC_CAR_DRAW_DIRECT(address, ...)                                    \
  ITC_DIRECT_ENTRY(address) {                                                \
    hooks::CarDrawDirect(ctx, [&](const car_draw::Calls& calls) {            \
      [[maybe_unused]] const uint32_t r1 = ctx.r1.u32, r3 = ctx.r3.u32;       \
      [[maybe_unused]] const uint32_t r4 = ctx.r4.u32, r5 = ctx.r5.u32;       \
      [[maybe_unused]] const uint32_t r6 = ctx.r6.u32;                        \
      return car_draw::__VA_ARGS__;                                          \
    });                                                                      \
  }

// CarLighting::Gather: r3 = the out record (64 bits), r4 = the world, r5 =
// the flag; r3 as the original leaves it.
ITC_CAR_DRAW_DIRECT(820C9170,
                    Left{false, car_draw::CarLightingGather(calls, r1, ctx.r3.u64, r4, r5)})
// SceneCockpit::DrawBody: r3 = the cockpit, r4 = the block.
ITC_CAR_DRAW_DIRECT(820DC350, SceneCockpitDrawBody(calls, r1, r3, r4, 0, 0))
// LightPoints::DrawFront, DrawSides, DrawRear: r3 = the group, r4 = its
// counter, r5 = the block, r6 = the view-projection.
ITC_CAR_DRAW_DIRECT(820DDAE8, LightPointsDraw(calls, car_draw::LightGroup::kFront, r1, r3,
                                              ctx.r4.u64, r5, r6, 0, 0))
ITC_CAR_DRAW_DIRECT(820DDB98, LightPointsDraw(calls, car_draw::LightGroup::kSides, r1, r3,
                                              ctx.r4.u64, r5, r6, 0, 0))
ITC_CAR_DRAW_DIRECT(820DDC48, LightPointsDraw(calls, car_draw::LightGroup::kRear, r1, r3,
                                              ctx.r4.u64, r5, r6, 0, 0))
// The parts', interior's, traffic body's and wheels' point draws: r3 = the
// point block, r4 = the block.
ITC_CAR_DRAW_DIRECT(820E2448, PartsDrawFrontEnd(calls, r1, r3, r4, 0))
ITC_CAR_DRAW_DIRECT(820E2760, PartsDrawRace(calls, r1, r3, r4, 0))
ITC_CAR_DRAW_DIRECT(820E4078, InteriorDrawFrontEnd(calls, r1, r3, r4, 0))
ITC_CAR_DRAW_DIRECT(820E5220, InteriorDrawRace(calls, r1, r3, r4, 0))
ITC_CAR_DRAW_DIRECT(820E6820, TrafficPointsDraw(calls, r1, r3, r4, 0))
ITC_CAR_DRAW_DIRECT(820ECA30, WheelsPointsDraw(calls, r1, r3, r4, 0))
ITC_CAR_DRAW_DIRECT(820ECB68, WheelsPointsDrawMorphed(calls, r1, r3, r4, 0))
#undef ITC_CAR_DRAW_DIRECT

// Model::Draw: r3 = the model, r4 = the view-projection, r5 = the world, r6
// = the shape, r7 = draw the depth entry too; r3 as the original leaves it.
// The original where the plain C++ declines (a recorder would).
ITC_DIRECT_ENTRY(820D04E8) {
  ctx.fpscr.disableFlushMode();
  const uint64_t lr = ctx.lr;
  std::optional<car_draw::Draw> draw;
  {
    hooks::SceneryDrawGuest guest{ctx};
    const car_draw::Calls calls = hooks::CarDrawCalls(&guest);
    draw = car_draw::ModelDraw(calls, ctx.r1.u32, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32,
                               ctx.r6.u32, ctx.r7.u32, 0);
  }
  if (!draw) {
    lifted::original::c820D04E8(ctx);
    return;
  }
  ctx.lr = lr;
  hooks::LeaveDraw(ctx, *draw);
}
