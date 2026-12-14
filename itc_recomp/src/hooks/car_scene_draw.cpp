// The car scene's draw natively: adapters in front of src/car_scene_draw/
// (docs/functions/car-scene-draw.md), with the register steps the harness
// shares (hooks/car_scene_draw.h).

#include "hooks/car_scene_draw.h"
#include "hooks/native_entry.h"
#include "lifted/originals.h"

#include "base/flags.h"
#include "car_scene_draw/car_scene_draw.h"
#include "command_list/command_list.h"
#include "hooks/car_draw.h"
#include "lifted/sdk.h"

ITC_FLAG_DECLARE(bool, native_car_draw);
ITC_FLAG_DECLARE(bool, native_models);
ITC_FLAG_DECLARE(bool, native_matrix_math);
ITC_FLAG_DECLARE(bool, native_vehicle_accessors);

ITC_FLAG_BOOL(native_car_scene_draw, true, "ITC",
              "Run the car scene's draw (docs/functions/car-scene-draw.md): so far "
              "TextureProjection::Fit's geometry library, Frustum::FromMatrix sub_82597878 with "
              "Plane::Intersect3 sub_825976C8, Plane::SegmentCrossing sub_82597E58, "
              "Box::FromPoints sub_82597210 with Box::Extend sub_82597150 and Vector16::Size "
              "sub_825971E8, and Vector16::PushBack sub_825986B8 with Insert sub_82598648, "
              "InsertN sub_82598288 and Allocate sub_82598158 (operator new and delete as plain "
              "C++; _Xlen and bad_alloc's paths left to the originals), Matrix::LookAt "
              "sub_82597378, Matrix::Perspective sub_825972A8, Projector::Build sub_82597610 and "
              "BuildOrtho sub_82597518, ScenePass::SetLight sub_820C4EB8, SceneModel::BeamColor "
              "sub_820DAA38, Beam sub_820DAAC8 and BeamShape sub_820DAB10, "
              "CarScene::PlayerModel sub_820C4FB8, TextureProjection::Fit sub_82598768 and the "
              "root CarScene::Draw sub_820C5DE8 (the wrapped ones inside their "
              "--find_per_frame_state wraps; the root with --native_models, "
              "--native_matrix_math and --native_vehicle_accessors, else the program stops: "
              "its original would write the host-order slots), natively instead of "
              "through the translated code (the same writes; checked by "
              "--run_harnesses=car_scene_draw)");

namespace hooks {

namespace csd = car_scene_draw;

ITC_REGS_STEP(CarSceneDrawFrustumFromMatrix) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = csd::FrustumFromMatrix(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32);
}

ITC_REGS_STEP(CarSceneDrawPlaneIntersect3) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 =
      csd::PlaneIntersect3(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r1.u32);
}

ITC_REGS_STEP(CarSceneDrawPlaneSegmentCrossing) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = csd::PlaneSegmentCrossing(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32,
                                         ctx.r1.u32);
}

ITC_REGS_STEP(CarSceneDrawBoxFromPoints) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = csd::BoxFromPoints(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32);
}

ITC_REGS_STEP(CarSceneDrawBoxExtend) {
  ctx.fpscr.disableFlushMode();
  csd::BoxExtend(ctx.r3.u32, ctx.r4.u32);
}

ITC_REGS_STEP(CarSceneDrawVector16Size) {
  ctx.r3.u64 = csd::Vector16Size(ctx.r3.u32);
}

ITC_REGS_STEP(CarSceneDrawVector16PushBack) {
  const auto r3 = csd::Vector16PushBack(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32);
  if (!r3) {
    lifted::original::c825986B8(ctx);
    return;
  }
  ctx.r3.u64 = *r3;
}

ITC_REGS_STEP(CarSceneDrawVector16Insert) {
  const auto r3 =
      csd::Vector16Insert(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r1.u32);
  if (!r3) {
    lifted::original::c82598648(ctx);
    return;
  }
  ctx.r3.u64 = *r3;
}

ITC_REGS_STEP(CarSceneDrawVector16InsertN) {
  const auto r3 =
      csd::Vector16InsertN(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r1.u32);
  if (!r3) {
    lifted::original::c82598288(ctx);
    return;
  }
  ctx.r3.u64 = *r3;
}

ITC_REGS_STEP(CarSceneDrawVector16Allocate) {
  const auto r3 = csd::Vector16Allocate(ctx.r4.u32, ctx.r1.u32);
  if (!r3) {
    lifted::original::c82598158(ctx);
    return;
  }
  ctx.r3.u64 = *r3;
}

ITC_REGS_STEP(CarSceneDrawLookAt) {
  ctx.fpscr.disableFlushMode();
  csd::LookAt(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r1.u32);
}

ITC_REGS_STEP(CarSceneDrawPerspective) {
  ctx.fpscr.disableFlushMode();
  if (!csd::Perspective(ctx.r3.u32, ctx.f1.f64, ctx.f2.f64, ctx.f3.f64, ctx.f4.f64,
                        ctx.r1.u32)) {
    lifted::original::c825972A8(ctx);
  }
}

ITC_REGS_STEP(CarSceneDrawProjectorBuild) {
  ctx.fpscr.disableFlushMode();
  if (!csd::ProjectorBuild(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.f1.f64,
                           ctx.f2.f64, ctx.f3.f64, ctx.f4.f64, ctx.r1.u32)) {
    lifted::original::c82597610(ctx);
    return;
  }
  ctx.fpscr.enableFlushMode();
}

ITC_REGS_STEP(CarSceneDrawProjectorBuildOrtho) {
  ctx.fpscr.disableFlushMode();
  csd::ProjectorBuildOrtho(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.f1.f64,
                           ctx.f2.f64, ctx.f3.f64, ctx.f4.f64, ctx.r1.u32);
  ctx.fpscr.enableFlushMode();
}

ITC_REGS_STEP(CarSceneDrawSetLight) {
  ctx.fpscr.disableFlushMode();
  const auto memcpy = [&](uint32_t to, uint32_t from, uint32_t bytes, uint32_t sp,
                          uint32_t lr) {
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
  ctx.r3.u64 = csd::ScenePassSetLight(ctx.r3.u32, ctx.r4.u32, ctx.f1.f64, ctx.r1.u32,
                                      memcpy);
}

ITC_REGS_STEP(CarSceneDrawBeamColor) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = csd::SceneModelBeamColor(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32);
}

ITC_REGS_STEP(CarSceneDrawBeam) {
  csd::SceneModelBeam(ctx.r3.u32, ctx.r4.u32);
}

ITC_REGS_STEP(CarSceneDrawBeamShape) {
  csd::SceneModelBeamShape(ctx.r3.u32, ctx.r4.u32);
}

ITC_REGS_STEP(CarSceneDrawPlayerModel) {
  ctx.r3.u64 = csd::CarScenePlayerModel(ctx.r3.u32);
}

ITC_REGS_STEP(CarSceneDrawTextureProjectionFit) {
  ctx.fpscr.disableFlushMode();
  const auto push_back = [&](uint32_t vector, uint32_t value, uint32_t sp, uint32_t lr) {
    const uint64_t stack = ctx.r1.u64;
    ctx.r1.u64 = sp;
    ctx.lr = lr;
    ctx.r3.u64 = vector;
    ctx.r4.u64 = value;
    lifted::original::c825986B8(ctx);
    ctx.r1.u64 = stack;
    ctx.fpscr.disableFlushMode();
  };
  uint32_t r3 = 0;
  if (!csd::TextureProjectionFit(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.f1.f64,
                                 ctx.f2.f64, ctx.f3.f64, ctx.f4.f64, ctx.f5.f64, ctx.r1.u32,
                                 push_back, &r3)) {
    lifted::original::c82598768(ctx);
    return;
  }
  ctx.r3.u64 = r3;
  ctx.fpscr.enableFlushMode();
}

car_scene_draw::SceneDrawCalls CarSceneDrawRootCalls(lifted::Regs& ctx) {
  car_scene_draw::SceneDrawCalls calls;
  calls.call = [&ctx](uint32_t function, const uint64_t* regs, int count,
                            const double* fregs, int fcount, uint32_t sp,
                            uint32_t lr) -> uint64_t {
    const uint64_t stack = ctx.r1.u64;
    lifted::Temp* gprs[8] = {&ctx.r3, &ctx.r4, &ctx.r5, &ctx.r6,
                            &ctx.r7, &ctx.r8, &ctx.r9, &ctx.r10};
    ctx.r1.u64 = sp;
    ctx.lr = lr;
    for (int i = 0; i < count; i++) {
      gprs[i]->u64 = regs[i];
    }
    if (fcount > 0) {
      ctx.fpscr.disableFlushMode();
    }
    lifted::Temp* fprs_out[5] = {&ctx.f1, &ctx.f2, &ctx.f3, &ctx.f4, &ctx.f5};
    for (int i = 0; i < fcount; i++) {
      fprs_out[i]->f64 = fregs[i];
    }
    ctx.ctr.u64 = function;
    // A hand port taken straight from the registers (lifted::TryDirect),
    // where they hold every argument (f1 to f5 at most).
    if (fcount <= 5 && lifted::TryDirect(ctx, function)) {
      ctx.r1.u64 = stack;
      ctx.fpscr.disableFlushMode();
      return ctx.r3.u64;
    }
    // The call's arguments are built here from the values themselves, not
    // read back from ctx as CallFromContext's ToArgs would: reading the
    // registers just stored, 16 bytes at a time, stalled on the stores (no
    // store-to-load forwarding across two 8-byte stores). The same Args
    // reach the same Call, and ctx is left as before.
    lifted::Args args;
    args.r1 = sp;
    args.r13 = ctx.r13.u64;
    for (int i = 0; i < 8; i++) {
      args.r[i] = i < count ? regs[i] : gprs[i]->u64;
    }
    const lifted::Temp* fprs = &ctx.f1;
    for (int i = 0; i < 13; i++) {
      args.f[i] = i < fcount ? fregs[i] : fprs[i].f64;
    }
    args.lr = uint32_t(lr);
    args.r31 = ctx.caller_r31;
    ctx.Apply(lifted::Call(function, args));
    ctx.r1.u64 = stack;
    ctx.fpscr.disableFlushMode();
    return ctx.r3.u64;
  };
  calls.memcpy = [&ctx](uint32_t to, uint32_t from, uint32_t bytes, uint32_t sp,
                              uint32_t lr) {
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
  calls.push_back = [&ctx](uint32_t vector, uint32_t value, uint32_t sp, uint32_t lr) {
    const uint64_t stack = ctx.r1.u64;
    ctx.r1.u64 = sp;
    ctx.lr = lr;
    ctx.r3.u64 = vector;
    ctx.r4.u64 = value;
    lifted::original::c825986B8(ctx);
    ctx.r1.u64 = stack;
    ctx.fpscr.disableFlushMode();
  };
  // Car::DrawUpdate's body as its wrap in src/debug/frame_state_diff.cpp
  // runs it (the root makes the wrap's checks).
  // The r24 the original hands it (only its recorder's context's
  // diagnostic word reads it) isn't carried (the rewiring, stage 3).
  calls.car_draw_update = [&ctx](uint64_t model, uint64_t, uint32_t sp, uint32_t lr) {
    const uint64_t stack = ctx.r1.u64;
    ctx.r1.u64 = sp;
    ctx.lr = lr;
    ctx.r3.u64 = model;
    ctx.fpscr.disableFlushMode();
    if (ITC_FLAG(native_car_draw)) {
      CarDrawUpdate(ctx);
    } else {
      // The original records into the list's slots in 360 order (they're
      // host order since 2026-12-14).
      command_list::HostOrderStop("Car::DrawUpdate's original (sub_820DAC68, "
                                  "--native_car_draw off)");
    }
    ctx.r1.u64 = stack;
    ctx.fpscr.disableFlushMode();
  };
  return calls;
}

ITC_REGS_STEP(CarSceneDrawRoot) {
  // The callees' fallbacks the car draw also declines on (its
  // CarDraw*CalleesNative). The original records into the list's slots in
  // 360 order (they're host order since 2026-12-14): the program stops
  // instead. With the command list's diagnostics on, the plain C++ runs
  // (its slots then aren't attributed to the root's call sites).
  if (!ITC_FLAG(native_models) || !ITC_FLAG(native_matrix_math) ||
      !ITC_FLAG(native_vehicle_accessors)) {
    command_list::HostOrderStop("CarScene::Draw's original (sub_820C5DE8: --native_models, "
                                "--native_matrix_math or --native_vehicle_accessors off)");
  }
  ctx.fpscr.disableFlushMode();
  const uint64_t lr = ctx.lr;
  const car_scene_draw::SceneDrawCalls calls = CarSceneDrawRootCalls(ctx);
  const uint32_t r3 =
      car_scene_draw::CarSceneDraw(calls, ctx.r1.u32, ctx.r3.u32, ctx.r4.u32);
  ctx.lr = lr;
  ctx.r3.u64 = r3;
  ctx.fpscr.disableFlushMode();
}

}  // namespace hooks

// No REX_FUNC adapters are left here (all removed 2026-11-04 once their
// callers in play were native: Frustum::FromMatrix, Plane::SegmentCrossing,
// Box::FromPoints, Vector16::PushBack and Matrix::Perspective are called by
// TextureProjection::Fit's and Projector::Build's plain C++, Plane::Intersect3,
// Box::Extend, Vector16::Size, Insert, InsertN and Allocate by their callees'
// and Matrix::LookAt by the projectors'). The register steps above stay for
// the harness and the wraps: the wrapped functions' are called by their wraps
// in src/debug/frame_state_diff.cpp (ITC_FRAME_STATE_WRAP_CAR_SCENE_DRAW).

// For the fallback originals (docs/missing-functions.md).
ITC_DIRECT_ENTRY(82597150) { hooks::CarSceneDrawBoxExtend(ctx); }
ITC_DIRECT_ENTRY(825971E8) { hooks::CarSceneDrawVector16Size(ctx); }
ITC_DIRECT_ENTRY(825976C8) { hooks::CarSceneDrawPlaneIntersect3(ctx); }
// For the fallback originals (docs/missing-functions.md): the stale
// originals round (2026-11-28), so lifted code runs the ports.
ITC_DIRECT_ENTRY(82597210) { hooks::CarSceneDrawBoxFromPoints(ctx); }
ITC_DIRECT_ENTRY(825972A8) { hooks::CarSceneDrawPerspective(ctx); }
ITC_DIRECT_ENTRY(82597378) { hooks::CarSceneDrawLookAt(ctx); }
ITC_DIRECT_ENTRY(82597878) { hooks::CarSceneDrawFrustumFromMatrix(ctx); }
ITC_DIRECT_ENTRY(82597E58) { hooks::CarSceneDrawPlaneSegmentCrossing(ctx); }
ITC_DIRECT_ENTRY(82598158) { hooks::CarSceneDrawVector16Allocate(ctx); }
ITC_DIRECT_ENTRY(82598288) { hooks::CarSceneDrawVector16InsertN(ctx); }
ITC_DIRECT_ENTRY(82598648) { hooks::CarSceneDrawVector16Insert(ctx); }
ITC_DIRECT_ENTRY(825986B8) { hooks::CarSceneDrawVector16PushBack(ctx); }
