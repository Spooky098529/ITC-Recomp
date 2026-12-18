// The light glows' billboards natively: adapters in front of
// src/sprites/billboards.cpp (docs/functions/sprites.md).

#include "guest.h"
#include "hooks/native_entry.h"
#include "lifted/sdk.h"

#include "base/flags.h"
#include "car_scene_draw/car_scene_draw.h"
#include "hooks/billboards.h"
#include "hooks/car_scene_draw.h"
#include "hooks/guest_call.h"
#include "lifted/entries.h"
#include "lifted/names.h"
#include "hooks/scenery_lists.h"
#include "sprites/billboards.h"

ITC_FLAG_DECLARE(bool, native_course_scenery);
ITC_FLAG_DECLARE(bool, native_matrix_math);
ITC_FLAG_DECLARE(bool, native_models);
ITC_FLAG_DECLARE(bool, native_scenery_lists);

ITC_FLAG_BOOL(native_billboards, true, "ITC",
              "Run the light glows' billboard functions (the material's set-up, "
              "sub_8209F5A0 and sub_8209F5C8; the vertices, sub_8209C6E0; the recording, "
              "Billboards::RecordState sub_8209C1A0 (no adapter), Record sub_8209CC38 (in its "
              "wrap) and Draw sub_8209CDB0 (no adapter); the light groups' draw sub_82148658 (no adapter)) natively instead of through the "
              "translated code (same results; checked by --run_harnesses=billboards)");

// BillboardMaterial::Init: r3 = the material.
ITC_NATIVE_ENTRY(8209F5A0, ITC_FLAG(native_billboards)) {
  sprites::InitBillboardMaterial(ctx.r3.u32);
}

// BillboardMaterial::SetLights: r3 = the material, r4 = light count, r5 =
// the lights.
ITC_NATIVE_ENTRY(8209F5C8, ITC_FLAG(native_billboards)) {
  sprites::SetBillboardLights(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
}

// Billboards::BuildVertices: r3 = billboard set (its +0 is the camera pass it
// faces), r4 = command list, r5 = the sprites. Writes each light's quad,
// turned to face that camera; returns the vertices counted. Always natively:
// the lights are host order since the host-order plan's wave C, which the
// original can't read.
namespace {
struct BillboardSlots {
  lifted::Regs& ctx;
  uint32_t list;
};

// CommandList::AllocateSlots (ours, with its diagnostics) from a frame made
// as the original's (304 bytes), with its return address.
uint32_t AllocateBillboardSlots(void* user, uint32_t count, uint32_t return_address) {
  auto& s = *static_cast<BillboardSlots*>(user);
  uint32_t first = 0;
  guest_call::InFrame(s.ctx, 304, return_address, [&](uint32_t) {
    s.ctx.r3.u64 = s.list;
    s.ctx.r4.u64 = count;
    lifted::Enter(s.ctx, game::CommandList::AllocateSlots);
    first = s.ctx.r3.u32;
  });
  return first;
}
}  // namespace

ITC_NATIVE_ENTRY_ALWAYS(8209C6E0) {
  const uint32_t set = ctx.r3.u32, material = ctx.r5.u32;
  const uint64_t lr = ctx.lr;
  BillboardSlots user{ctx, ctx.r4.u32};
  ctx.fpscr.disableFlushMode();
  const uint32_t counted =
      sprites::BuildBillboardVertices(set, material, {AllocateBillboardSlots, &user});
  ctx.lr = lr;
  ctx.r3.u64 = counted;
}

// --- The recording (src/sprites/billboard_record.cpp) ---

bool hooks::BillboardsNative() {
  return ITC_FLAG(native_billboards) && ITC_FLAG(native_matrix_math) &&
         !hooks::SceneryListsSlotDiagnostics();
}

void hooks::BillboardsRecord(lifted::Regs& ctx) {
  ctx.fpscr.disableFlushMode();
  const uint64_t lr = ctx.lr;
  const car_scene_draw::SceneDrawCalls calls = hooks::CarSceneDrawRootCalls(ctx);
  const uint64_t r3 = sprites::RecordBillboards(calls, ctx.r1.u32, ctx.r3.u32, ctx.r4.u32);
  ctx.lr = lr;
  ctx.r3.u64 = r3;
  ctx.fpscr.disableFlushMode();
}

void hooks::BillboardsDraw(lifted::Regs& ctx) {
  ctx.fpscr.disableFlushMode();
  const uint64_t lr = ctx.lr;
  const car_scene_draw::SceneDrawCalls calls = hooks::CarSceneDrawRootCalls(ctx);
  const uint64_t r3 = sprites::DrawBillboards(calls, ctx.r1.u32, ctx.r3.u32, ctx.r4.u32);
  ctx.lr = lr;
  ctx.r3.u64 = r3;
  ctx.fpscr.disableFlushMode();
}

// Billboards::Draw (sub_8209CDB0) has no adapter (removed 2026-11-13, B7
// loop): its only caller in play, the light groups' draw, calls its plain C++.

bool hooks::LightGroupsNative() {
  return hooks::BillboardsNative() && ITC_FLAG(native_models) &&
         ITC_FLAG(native_course_scenery) && ITC_FLAG(native_scenery_lists);
}

void hooks::LightGroupsDraw(lifted::Regs& ctx) {
  ctx.fpscr.disableFlushMode();
  const uint64_t lr = ctx.lr;
  const car_scene_draw::SceneDrawCalls calls = hooks::CarSceneDrawRootCalls(ctx);
  const uint64_t r3 = sprites::DrawLightGroups(calls, ctx.r1.u32, ctx.r3.u32, ctx.r4.u32,
                                               ctx.r5.u32, ctx.r6.u32);
  ctx.lr = lr;
  ctx.r3.u64 = r3;
  ctx.fpscr.disableFlushMode();
}

// LightGroups::Draw (sub_82148658) has no adapter (removed 2026-11-13, B7
// loop): its callers in play, Scenery::DrawArea and Scenery::Draw, call its
// plain C++; LightGroupsDraw stays as the harness's steps.
