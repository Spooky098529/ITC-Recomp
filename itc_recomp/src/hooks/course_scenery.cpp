// The course scenery natively: adapters in front of src/course_scenery/
// (docs/functions/course-scenery.md). Each leaves r3 as the original does.
// Functions reached only from native callers have no adapters (the flag
// switches their callers): AnimationSet::Advance (sub_82146B20) and
// Animation::Advance (sub_82146AC0), from TextureAnimations::Advance
// (sub_820F11A8), whose override is the per-frame logic's wrap
// (src/frame_pacing/per_frame_logic.cpp: skipped on render-only passes);
// PoolObject::SetKey (sub_820FBA00), from ObjectPools::Acquire;
// PoolObject::KeyEquals (sub_820FBA60), from ObjectPools::Find; and
// PoolObject::IsVisible (sub_820FB908), IsExpiring (sub_820FB920),
// ObjectPools::Pool (sub_820FBB10) and Release (sub_820FC038), from
// SceneryList::ReleaseUnused; and, since every caller seen in play became
// native, SceneryList::Add (sub_820F1888, from Scenery::StartLoad,
// CollectAreas and CollectModels), PoolObject::PoolObject (sub_820FBB20,
// from the pools' objects' constructors) and ModelList::Init (sub_820F1A20,
// from CourseSet::CourseSet and InitParts); and, since Scenery::Update
// became native, SceneryList::Clear (sub_820F1588), Sort (sub_820F1930),
// Stream (sub_820F16C0), ReleaseUnused (sub_820F17C0), Scenery::
// LimitLargeModels (sub_820F2B80), CollectAreas (sub_820F3098),
// CollectModels (sub_820F32D0) and PoolObject::SetVisible (sub_820FB938);
// and, since Scenery::IsLoaded, Update and SetupPools are native (B7 loop,
// 2026-11-12), PoolObject::InUse (sub_820FB8E0), IsLoaded (sub_820FB8F0) and
// SetExpiring (sub_820FB968), ObjectPools::Object (sub_820FC0E8), Acquire
// (sub_820FBF08), Find (sub_820FBE80), Load (sub_820FBFD0) and Init
// (sub_820FBBE8), SceneryConfig::ModelAsset (sub_820F1530), Scenery::
// PoolSizes (sub_820F2030) and Init (sub_820F1360) and SceneryList::LoadAll
// (sub_820F1598); and, since Scenery::Unload and Destroy are native (B7
// loop, 2026-11-12), ObjectPools::Shutdown (sub_820FBDC8) and Scenery::
// ClearGlobal (sub_820F1480); and, since the pools' loads and CourseSet::
// OnLoaded are native (B7 loop, 2026-11-12), PoolObject::AllocData
// (sub_820FB8B8), ClearLoadFlags (sub_820FB998) and MarkLoaded
// (sub_820FB9A8), Scenery::AllocPhysical (sub_820F1490) and FreePhysical
// (sub_820F14E8) and CourseSet::Parse (sub_820F1A70).

#include "guest.h"
#include "lifted/names.h"
#include "lifted/entries.h"
#include "lifted/originals.h"
#include "hooks/native_entry.h"

#include "base/flags.h"
#include "base/unreached.h"
#include "hooks/archive.h"
#include "hooks/billboards.h"
#include "hooks/cameras.h"
#include "hooks/car_scene_draw.h"
#include "hooks/course_scenery.h"
#include "hooks/heap.h"
#include "hooks/models.h"
#include "hooks/scenery_lists.h"
#include "native/buffers.h"
#include "course_scenery/course_scenery.h"
#include "game_data/data_file.h"
#include "schema/course_scenery.h"
#include "lifted/sdk.h"

ITC_FLAG_DECLARE(bool, native_cameras);
ITC_FLAG_DECLARE(bool, native_data_files);
ITC_FLAG_DECLARE(bool, native_post_effects);
ITC_FLAG_DECLARE(bool, native_matrix_math);
ITC_FLAG_DECLARE(bool, native_model_animation);
ITC_FLAG_DECLARE(bool, native_vehicle_accessors);

ITC_FLAG_BOOL(native_course_scenery, true, "ITC",
              "Run the course scenery (docs/functions/course-scenery.md: PoolObject::AllocData "
              "sub_820FB8B8 (no adapter), InUse sub_820FB8E0 (no adapter), IsLoaded sub_820FB8F0 (no adapter), IsVisible sub_820FB908, "
              "IsExpiring sub_820FB920, SetVisible sub_820FB938 (no adapter), SetExpiring sub_820FB968 (no adapter), "
              "ClearLoadFlags sub_820FB998 (no adapter), MarkLoaded sub_820FB9A8 (no adapter), Reset sub_820FB9D8, Key "
              "sub_820FB9F0, PoolObject sub_820FBB20 (no adapter), SetKey sub_820FBA00, KeyEquals "
              "sub_820FBA60, AreaLights::Key sub_820F1C20, AreaModel::Key sub_820F1CD8, "
              "ObjectPools::Pool sub_820FBB10, Object sub_820FC0E8 (no adapter), Acquire sub_820FBF08 (no adapter), Find "
              "sub_820FBE80 (no adapter), Load sub_820FBFD0 (no adapter), Release sub_820FC038, Init sub_820FBBE8 (no adapter), "
              "Shutdown sub_820FBDC8 (no adapter), SceneryConfig::ModelAsset sub_820F1530 (no adapter), Scenery::PoolSizes "
              "sub_820F2030 (no adapter) (Archive::AssetSize's plain C++), SceneryList::Clear "
              "sub_820F1588 (no adapter), Add sub_820F1888 (no adapter), Sort sub_820F1930 (no adapter), "
              "Scenery::LimitLargeModels sub_820F2B80 (no adapter), ModelList::Init sub_820F1A20 (no adapter), Scenery::ClearGlobal sub_820F1480 (no adapter), "
              "Scenery::AllocPhysical sub_820F1490 and FreePhysical sub_820F14E8 (no adapters; with the native "
              "heap; XPhysicalSize answered by the layer), Scenery::Create sub_820F2F88 and Setup "
              "sub_820F3020 with SetupPools sub_820F2720 (no adapter: only Setup calls it; with "
              "--native_models' lifetime and memcpy native), Scenery::Init sub_820F1360 (no adapter), "
              "SceneryList::ReleaseUnused sub_820F17C0 (no adapter), SceneryList::LoadAll sub_820F1598 (no adapter) and Stream "
              "sub_820F16C0 (no adapter) (Archive::QueueLength's plain C++ with the archive's native queue), "
              "Scenery::StartLoad sub_820F1E00, Scenery::IsLoaded sub_820F1F68 (no adapter), "
              "CourseSet::Load sub_820F2520, AreaLights::Load sub_820F22F8 and AreaModel::Load "
              "sub_820F23C0 (with the archive's native queue and the native heap; called "
              "directly by ObjectPools::Load), CourseSet::OnLoaded sub_820F22B8 (as the "
              "parses, with the native heap), "
              "Scenery::Unload sub_820F2B38 with UnloadPools sub_820F1D20 (no adapter) and Destroy sub_820F2AF8 "
              "(with the native heap), "
              "Scenery::CollectAreas sub_820F3098 (no adapter), Scenery::CollectModels sub_820F32D0 (no adapter), "
              "Scenery::Update sub_820F4558 (CameraPass::FromViewport's plain C++, CameraPass::Update "
              "a guest call), "
              "Scenery::DrawSetLists sub_820F52A8 (no adapter; the scenery lists' draws' plain C++ called "
              "directly, their adapters where it declines), "
              "Scenery::RecordHeadlightProjectors sub_820F34C8 (no adapter; the headlight slots and "
              "projectors' chunks, its callees' plain C++ called directly inside their wraps' "
              "checks, the render manager's getters and queue guest calls; with --native_cameras, "
              "--native_matrix_math and --native_vehicle_accessors, else its original), "
              "Scenery::DrawArea sub_820F3B70 (no adapter; the headlights', the scenery models' draws', the "
              "light groups' and their callees' plain C++; with those flags, --native_billboards, "
              "--native_post_effects and --native_data_files, else its original), "
              "Scenery::Draw sub_820F6068 (in its frame-state wrap; its callees' plain C++ "
              "called directly, TextureAnimations::Advance and Minimap::Draw through their "
              "per-frame wraps, RecordClear through its adapter's work; as DrawArea's flags), "
              "TextureAnimations::Advance sub_820F11A8 (in the per-frame logic's wrap), "
              "AnimationSet::Advance sub_82146B20, Animation::Advance sub_82146AC0, AnimationSet::FindByTexture sub_82146A38 (no adapter), "
              "AreaLights::Parse sub_820F11C0 (no adapter: only its OnLoaded calls it) and OnLoaded "
              "sub_820F1C30; with --native_models CourseSet::Parse sub_820F1A70 (no adapter), AreaModel::Parse "
              "sub_820F1258 (no adapter: only its OnLoaded calls it) and OnLoaded sub_820F1CE8, "
              "Scenery::MakePoolObject sub_820F2638 (with CourseSet::CourseSet sub_820F2478, "
              "CourseSet::InitParts sub_820F2230 and AreaModel::AreaModel sub_820F1C68, no "
              "adapters: only it calls them), CourseSet::Reset sub_820F1138, AreaModel::Reset "
              "sub_820F12F8 and AreaModel::~Model sub_820F1208, the model class's and the model lists' plain C++ called directly, "
              "their originals where it declines guest calls) "
              "natively instead of through the translated code (the same writes; checked by "
              "--run_harnesses=course_scenery). Those reached only from native callers have no "
              "adapters, and the flag switches their callers: sub_82146B20, sub_82146AC0, "
              "sub_820FBA00, sub_820FBA60, sub_820FB908, sub_820FB920, sub_820FBB10, "
              "sub_820FC038, sub_820F1888, sub_820FBB20, sub_820F1A20, sub_820F1588, sub_820F1930, "
              "sub_820F16C0, sub_820F17C0, sub_820F2B80, sub_820F3098, sub_820F32D0, sub_820FB938, "
              "sub_820FB8E0, sub_820FB8F0, sub_820FB968, sub_820FC0E8, sub_820FBF08, sub_820FBE80, "
              "sub_820FBFD0, sub_820FBBE8, sub_820F1530, sub_820F2030, sub_820F1360, sub_820F1598, sub_820F1D20, sub_820FBDC8, sub_820F1480, sub_820FB8B8, sub_820FB998, sub_820FB9A8, sub_820F1490, sub_820F14E8, sub_820F1A70, sub_820F52A8, sub_820F34C8, sub_820F3B70, sub_82146A38");

// Defines an adapter: the body (the arguments after the address) uses `ctx`
// and `base`.
#define ITC_COURSE_SCENERY(address, ...)     \
  ITC_NATIVE_ENTRY(address, ITC_FLAG(native_course_scenery)) { \
    __VA_ARGS__;                             \
  }

using namespace course_scenery;

namespace {

struct GuestCalls {
  lifted::Regs* ctx;
};

uint32_t CallGuest(void* user, uint32_t function, const uint32_t* args, int count,
                   uint32_t frame, uint32_t lr) {
  auto& call = *static_cast<GuestCalls*>(user);
  lifted::Regs& ctx = *call.ctx;
  const uint64_t saved = ctx.r1.u64;
  ctx.r1.u64 = frame;
  ctx.lr = lr;
  lifted::Temp* registers[5] = {&ctx.r3, &ctx.r4, &ctx.r5, &ctx.r6, &ctx.r7};
  for (int i = 0; i < count; i++) {
    registers[i]->u64 = args[i];
  }
  lifted::CallFromContext(ctx, function);
  ctx.r1.u64 = saved;
  return ctx.r3.u32;
}

// Archive::Load for the pools' loads' plain C++ (Calls::load), or null
// where they may not run (the flag off, the archive's queue or the heap not
// native).
const archive::LoadCall* SceneryLoads() {
  if (!ITC_FLAG(native_course_scenery) || !hooks::NativeHeapActive() ||
      !hooks::NativeArchiveQueue()) {
    return nullptr;
  }
  static const archive::LoadCall load = hooks::NativeArchiveLoad();
  return &load;
}

// -1 as the originals' li r3,-1 leaves it (64 bits).
void SetIndex(lifted::Regs& ctx, uint32_t index) {
  if (index == 0xFFFFFFFFu) {
    ctx.r3.s64 = -1;
  } else {
    ctx.r3.u64 = index;
  }
}

}  // namespace

course_scenery::Calls hooks::CourseSceneryCalls(CourseSceneryGuest* guest) {
  static_assert(sizeof(CourseSceneryGuest) == sizeof(GuestCalls));
  return {guest, [](void* user, uint32_t function, const uint32_t* args, int count,
                    uint32_t frame, uint32_t lr) {
            auto* g = static_cast<CourseSceneryGuest*>(user);
            GuestCalls call{g->ctx};
            return CallGuest(&call, function, args, count, frame, lr);
          },
          SceneryLoads()};
}

bool hooks::CourseScenerySetUpNative() {
  return hooks::ModelsNativeLifetime() && native::Buffers_NativeMemcpy();
}

// The calls the plain C++ makes into code that takes the context.
#define ITC_SCENERY_CALLS        \
  GuestCalls call{&ctx};   \
  const Calls calls { &call, CallGuest, SceneryLoads() }

// --- Pool objects: r3 = the object ---

// The vtables' slots stay reached through them: the reset (slot 2 of the
// base and pool 3's) and the keys (slot 0), r4 = &the size.
ITC_COURSE_SCENERY(820FB9D8, ResetObject(ctx.r3.u32))
ITC_COURSE_SCENERY(820FB9F0, uint32_t size = 0;
                   ctx.r3.u64 = PoolObjectKey(ctx.r3.u32, &size);
                   guest::StoreU32(ctx.r4.u32, size))
ITC_COURSE_SCENERY(820F1C20, uint32_t size = 0;
                   ctx.r3.u64 = AreaLightsKey(ctx.r3.u32, &size);
                   guest::StoreU32(ctx.r4.u32, size))
ITC_COURSE_SCENERY(820F1CD8, uint32_t size = 0;
                   ctx.r3.u64 = AreaModelKey(ctx.r3.u32, &size);
                   guest::StoreU32(ctx.r4.u32, size))

// --- The pools: r3 = the pool set, r4 = a pool ---

// --- The scenery's lists ---

// Scenery::Create: no arguments; r3 as Init leaves it. Scenery::Setup: r3 =
// the manager, r4 = the configuration; r3 = the visible areas' block. The
// originals run where their plain C++ may not (CourseScenerySetUpNative).
ITC_NATIVE_ENTRY_ALWAYS(820F2F88) {
  
  if (!ITC_FLAG(native_course_scenery) || !hooks::CourseScenerySetUpNative()) {
    lifted::original::c820F2F88(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = Create();
}
ITC_NATIVE_ENTRY_ALWAYS(820F3020) {
  
  if (!ITC_FLAG(native_course_scenery) || !hooks::CourseScenerySetUpNative()) {
    lifted::original::c820F3020(ctx);
    return;
  }
  ITC_SCENERY_CALLS;
  ctx.r3.u64 = Setup(calls, ctx.r1.u32, ctx.r3.u32, ctx.r4.u32);
}
// Scenery::Unload: r3 = the manager; r3 as the original leaves it (the
// manager + 116). From the race scene's sub_8215AA88 and the front end's
// sub_82229678 (recompiled). UnloadPools (sub_820F1D20) has no adapter:
// only Unload calls it. The original runs when the native heap isn't
// active.
ITC_NATIVE_ENTRY_ALWAYS(820F2B38) {
  
  if (ITC_FLAG(native_course_scenery)) {
    ITC_SCENERY_CALLS;
    uint32_t r3 = 0;
    if (Unload(calls, ctx.r1.u32, ctx.r3.u32, &r3)) {
      ctx.r3.u64 = r3;
      return;
    }
  }
  lifted::original::c820F2B38(ctx);
}
// Scenery::Destroy: no arguments; r3 = 0. From sub_8215AA88 and the front
// end's sub_82228548 (recompiled).
ITC_NATIVE_ENTRY_ALWAYS(820F2AF8) {
  
  if (!ITC_FLAG(native_course_scenery) || !hooks::NativeHeapActive()) {
    lifted::original::c820F2AF8(ctx);
    return;
  }
  ctx.r3.u64 = Destroy();
}
// Scenery::IsLoaded (sub_820F1F68) has no adapter (B7 loop, 2026-11-12):
// its callers in play, the race's loading's handlers (CourseSetup::
// WaitCourse and EndTick, --native_race_loading) and the location screen's
// PollLoad (sub_82229238, --native_location_screen), call its plain C++.
// r3 = the manager.
ITC_COURSE_SCENERY(820F1E00, ITC_SCENERY_CALLS;
                   ctx.r3.u64 = StartLoad(calls, ctx.r1.u32, ctx.r3.u32))

// --- What a view sees ---

// Scenery::Update: r3 = the manager; from RaceScene::Update and the front
// end's camera (recompiled). The original's register saves made first
// (__savegprlr_18, f31 at r1 - 128: its LimitLargeModels' reads past its
// table can reach them), then the plain C++; its guest calls (CameraPass::
// Update) put flush-to-zero back off after, as the originals' next float
// instruction does. r3 as the original leaves it; lr put back.
void hooks::CourseSceneryUpdate(lifted::Regs& ctx) {
  ctx.fpscr.disableFlushMode();
  const uint64_t lr = ctx.lr;
  // __savegprlr_18's stores: lr at r1 - 8, r18 to r31 below it (the
  // caller's: not carried by the view, stored as 0); f31 likewise.
  guest::StoreU32(ctx.r1.u32 - 8, uint32_t(lr));
  for (uint32_t offset = 16; offset <= 120; offset += 8) {
    guest::StoreU32(ctx.r1.u32 - offset, 0);
    guest::StoreU32(ctx.r1.u32 - offset + 4, 0);
  }
  guest::StoreU32(ctx.r1.u32 - 128, 0);
  guest::StoreU32(ctx.r1.u32 - 124, 0);
  GuestCalls call{&ctx};
  const Calls calls{&call, [](void* user, uint32_t function, const uint32_t* args, int count,
                              uint32_t frame, uint32_t back) {
                      const uint32_t r3 = CallGuest(user, function, args, count, frame, back);
                      static_cast<GuestCalls*>(user)->ctx->fpscr.disableFlushMode();
                      return r3;
                    },
                    SceneryLoads()};
  ctx.r3.u64 = Update(calls, ctx.r1.u32, ctx.r3.u32,
                      // (the caller's r25 and r26, saved below by the
                      // callees: not carried by the view)
                      {0, 0, ctx.r3.u64}, hooks::NativeArchiveQueue());
  ctx.lr = lr;
}
ITC_COURSE_SCENERY(820F4558, hooks::CourseSceneryUpdate(ctx))

uint32_t hooks::CourseSceneryRefreshCameraPasses(lifted::Regs& ctx) {
  ctx.fpscr.disableFlushMode();
  const uint64_t lr = ctx.lr;
  const uint32_t stack = ctx.r1.u32;
  const uint32_t frame = stack - 208;
  guest::StoreU32(frame, stack);
  GuestCalls call{&ctx};
  const Calls calls{&call, [](void* user, uint32_t function, const uint32_t* args, int count,
                              uint32_t frame, uint32_t back) {
                      const uint32_t r3 = CallGuest(user, function, args, count, frame, back);
                      static_cast<GuestCalls*>(user)->ctx->fpscr.disableFlushMode();
                      return r3;
                    },
                    SceneryLoads()};
  const uint32_t set = course_scenery::RefreshCameraPasses(calls, frame);
  ctx.lr = lr;
  return set;
}

// AnimationSet::FindByTexture (sub_82146A38) has no adapter (removed
// 2026-11-13, B7 loop): its only caller in play, LightGroups::Draw, calls
// its plain C++.

// --- The course set's draws ---

void hooks::CourseSceneryDrawSetLists(lifted::Regs& ctx) {
  ctx.fpscr.disableFlushMode();
  const uint64_t lr = ctx.lr;
  hooks::SceneryDrawGuest guest{ctx};
  const scenery_lists::DrawCalls calls = hooks::SceneryListsDrawCalls(&guest);
  const uint32_t r3 = DrawSetLists(calls, ctx.r1.u32, ctx.r3.u32, ctx.r4.u32);
  ctx.lr = lr;
  ctx.r3.u64 = r3;
  ctx.fpscr.disableFlushMode();
}

// Scenery::DrawSetLists (sub_820F52A8) has no adapter (removed 2026-11-13, B7
// loop): its only caller in play, Scenery::Draw, calls its plain C++;
// CourseSceneryDrawSetLists stays as the harness's steps.

// Scenery::RecordHeadlightProjectors: r4 = the pass description; r3 as the
// original leaves it, lr put back, flush-to-zero off (the harness's steps:
// its callers in play, Scenery::DrawArea and Scenery::Draw, call its plain
// C++, and its adapter is removed, 2026-11-13). Where its callees' plain
// C++ may not run (their flags), the program stops (the original recorded
// into the 360 command list, gone).
void hooks::CourseSceneryRecordHeadlightProjectors(lifted::Regs& ctx) {
  if (!ITC_FLAG(native_cameras) || !ITC_FLAG(native_matrix_math) ||
      !ITC_FLAG(native_vehicle_accessors)) {
    base::Unreached("sub_820F34C8 Scenery::RecordHeadlightProjectors' original");
  }
  ctx.fpscr.disableFlushMode();
  const uint64_t lr = ctx.lr;
  const car_scene_draw::SceneDrawCalls calls = hooks::CarSceneDrawRootCalls(ctx);
  const uint64_t r3 = RecordHeadlightProjectors(calls, ctx.r1.u32, ctx.r4.u32);
  ctx.lr = lr;
  ctx.r3.u64 = r3;
  ctx.fpscr.disableFlushMode();
}


// Scenery::DrawArea: r3 = the manager, r4 = the pass description, r5 = the
// area; lr put back, flush-to-zero off (r3 isn't read by its caller,
// Scenery::Draw). The original runs where the headlights' or the light
// groups' plain C++ may not, or without --native_post_effects,
// --native_data_files or --native_scenery_lists.
bool hooks::CourseSceneryDrawAreaNative() {
  return ITC_FLAG(native_course_scenery) && ITC_FLAG(native_cameras) &&
         ITC_FLAG(native_matrix_math) && ITC_FLAG(native_vehicle_accessors) &&
         ITC_FLAG(native_post_effects) && ITC_FLAG(native_data_files) &&
         hooks::LightGroupsNative();
}

void hooks::CourseSceneryDrawArea(lifted::Regs& ctx) {
  ctx.fpscr.disableFlushMode();
  const uint64_t lr = ctx.lr;
  hooks::SceneryDrawGuest guest{ctx};
  const scenery_lists::DrawCalls draws = hooks::SceneryListsDrawCalls(&guest);
  const car_scene_draw::SceneDrawCalls calls = hooks::CarSceneDrawRootCalls(ctx);
  // (the caller's r28: diagnostic only, not carried)
  DrawArea(draws, calls, ctx.r1.u32, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, 0);
  ctx.lr = lr;
  ctx.fpscr.disableFlushMode();
}

// Scenery::DrawArea (sub_820F3B70) has no adapter (removed 2026-11-13, B7
// loop): its only caller in play, Scenery::Draw, calls its plain C++;
// CourseSceneryDrawArea stays as the harness's steps.

// Scenery::Draw: r3 = the manager. Its adapter is its frame-state wrap
// (src/debug/frame_state_diff.cpp), which calls this where
// CourseSceneryDrawNative holds.
bool hooks::CourseSceneryDrawNative() {
  return hooks::CourseSceneryDrawAreaNative();
}

void hooks::CourseSceneryDraw(lifted::Regs& ctx) {
  ctx.fpscr.disableFlushMode();
  const uint64_t lr = ctx.lr;
  hooks::SceneryDrawGuest guest{ctx};
  const scenery_lists::DrawCalls draws = hooks::SceneryListsDrawCalls(&guest);
  const car_scene_draw::SceneDrawCalls calls = hooks::CarSceneDrawRootCalls(ctx);
  // A call into our own code from `frame` with the original's return
  // address, r1 put back.
  auto in_frame = [&](uint32_t frame, uint32_t back, auto&& run) {
    const uint64_t stack = ctx.r1.u64;
    ctx.r1.u64 = frame;
    ctx.lr = back;
    run();
    ctx.r1.u64 = stack;
    ctx.fpscr.disableFlushMode();
  };
  DrawSteps steps;
  steps.native_model_animation = ITC_FLAG(native_model_animation);
  // The r24 the original holds for its callees (only their recorder's
  // context's diagnostic word reads it): not carried (the rewiring, stage 3).
  steps.set_r24 = [](uint32_t) {};
  steps.advance = [&](uint32_t frame, uint32_t set) {
    in_frame(frame, 0x820F60B8, [&] {
      ctx.r3.u64 = set;
      lifted::Enter(ctx, game::TextureAnimations::Advance);  // the per-frame logic's wrap
    });
  };
  steps.record_clear = [&](uint32_t frame, uint32_t key, uint32_t flags, uint32_t color,
                           uint32_t depth) {
    in_frame(frame, 0x820F6840, [&] {
      ctx.r3.u64 = 19;
      ctx.r4.u64 = key;
      ctx.r5.u64 = flags;
      ctx.r6.u64 = color;
      ctx.r7.u64 = depth;
      hooks::RecordClear(ctx);
    });
  };
  steps.minimap = [&](uint32_t frame, uint32_t manager, uint32_t description) {
    in_frame(frame, 0x820F6888, [&] {
      ctx.r3.u64 = manager;
      ctx.r4.u64 = description;
      lifted::Enter(ctx, game::Minimap::Draw);  // the per-frame logic's wrap
    });
  };
  Draw(draws, calls, steps, ctx.r1.u32, ctx.r3.u32);
  ctx.lr = lr;
  ctx.fpscr.disableFlushMode();
}

// --- The files' parses ---
//
// CourseSet::Parse and AreaModel::Parse (with its callback) call the model
// class's plain C++, so they run natively only where Model::Load's adapter
// does. Flush-to-zero off, as Model::Load leaves it.

namespace {

bool NativeParses() {
  return ITC_FLAG(native_course_scenery) && hooks::ModelsNativeLifetime();
}

}  // namespace

// AreaLights::OnLoaded (Archive::Load's callback): r6 = the area's lights;
// r3 = them, as PoolObject::MarkLoaded leaves it. Always native: its parse
// makes the light file host order for its readers (all native).
ITC_NATIVE_ENTRY_ALWAYS(820F1C30) {
  guest::StoreU32(ctx.r1.u32 - 96, ctx.r1.u32);
  ctx.r3.u64 = AreaLightsOnLoaded(ctx.r6.u32);
}

// AreaModel::OnLoaded (Archive::Load's callback): r6 = the area's model; r3
// = it, as PoolObject::MarkLoaded leaves it.
ITC_NATIVE_ENTRY_ALWAYS(820F1CE8) {
  
  if (!NativeParses()) {
    lifted::original::c820F1CE8(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  ITC_SCENERY_CALLS;
  ctx.r3.u64 = AreaModelOnLoaded(calls, ctx.r1.u32, ctx.r6.u32);
}

// --- The pools' loads (slot 1; no direct callers: ObjectPools::Load calls
// their plain C++ directly) and the course set's callback ---

// CourseSet::Load: r3 = the course set; r3 as the original leaves it.
ITC_NATIVE_ENTRY_ALWAYS(820F2520) {
  
  const archive::LoadCall* load = SceneryLoads();
  if (load == nullptr) {
    lifted::original::c820F2520(ctx);
    return;
  }
  ctx.r3.u64 = CourseSetLoad(ctx.r3.u32, *load);
}
// AreaLights::Load and AreaModel::Load: r3 = the object; r3 as the
// originals leave it.
ITC_NATIVE_ENTRY_ALWAYS(820F22F8) {
  
  const archive::LoadCall* load = SceneryLoads();
  if (load == nullptr) {
    lifted::original::c820F22F8(ctx);
    return;
  }
  ctx.r3.u64 = AreaLightsLoad(ctx.r3.u32, *load);
}
ITC_NATIVE_ENTRY_ALWAYS(820F23C0) {
  
  const archive::LoadCall* load = SceneryLoads();
  if (load == nullptr) {
    lifted::original::c820F23C0(ctx);
    return;
  }
  ctx.r3.u64 = AreaModelLoad(ctx.r3.u32, *load);
}

// CourseSet::OnLoaded (Archive::Load's callback): r6 = the course set; r3 =
// it. As the parses (Model::Load's native lifetime), with the native heap.
ITC_NATIVE_ENTRY_ALWAYS(820F22B8) {
  
  if (!NativeParses() || !hooks::NativeHeapActive()) {
    lifted::original::c820F22B8(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  ITC_SCENERY_CALLS;
  ctx.r3.u64 = CourseSetOnLoaded(calls, ctx.r1.u32, ctx.r6.u32);
}

// --- The pools' objects: made and reset (as the parses' condition) ---
// CourseSet::CourseSet (sub_820F2478), CourseSet::InitParts (sub_820F2230)
// and AreaModel::AreaModel (sub_820F1C68) have no adapters: only
// MakePoolObject calls them. The others are reached through the pools'
// descriptors and vtables, so their adapters stay.

// Scenery::MakePoolObject: r3 = the pool, r4 = the address, r5 and r6 the
// sizes, r7 the index; r3 = the address.
ITC_NATIVE_ENTRY_ALWAYS(820F2638) {
  
  if (!NativeParses()) {
    lifted::original::c820F2638(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  ITC_SCENERY_CALLS;
  ctx.r3.u64 = MakePoolObject(calls, ctx.r1.u32, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32,
                              ctx.r6.u32, ctx.r7.u32);
}

// CourseSet::Reset and AreaModel::Reset (slot 2): r3 = the object, left.
ITC_NATIVE_ENTRY_ALWAYS(820F1138) {
  
  if (!NativeParses()) {
    lifted::original::c820F1138(ctx);
    return;
  }
  ITC_SCENERY_CALLS;
  ctx.r3.u64 = CourseSetReset(calls, ctx.r1.u32, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(820F12F8) {
  
  if (!NativeParses()) {
    lifted::original::c820F12F8(ctx);
    return;
  }
  ITC_SCENERY_CALLS;
  ctx.r3.u64 = AreaModelReset(calls, ctx.r1.u32, ctx.r3.u32);
}

// AreaModel::~Model (slot 0 of the scenery models' vtable): r3 = the model,
// r4 = the flags; r3 = the model.
ITC_NATIVE_ENTRY_ALWAYS(820F1208) {
  
  if (!NativeParses()) {
    lifted::original::c820F1208(ctx);
    return;
  }
  ITC_SCENERY_CALLS;
  ctx.r3.u64 = SceneryModelDestruct(calls, ctx.r1.u32, ctx.r3.u32, ctx.r4.u32);
}

// For the fallback originals (docs/archived_docs/missing-functions.md): hand ports with
// no adapter that lifted/originals.cpp calls by address.
// SceneryConfig::ModelAsset: r3 = the configuration, r4 = an area, r5 = a
// model; -1 as li r3,-1 leaves it.
ITC_DIRECT_ENTRY(820F1530) {
  SetIndex(ctx, ModelAsset(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32));
}
// SceneryList::LoadAll: r3 = the manager, r4 = a list.
ITC_DIRECT_ENTRY(820F1598) {
  ITC_SCENERY_CALLS;
  ctx.r3.u64 = ListLoadAll(calls, ctx.r1.u32, ctx.r3.u32, ctx.r4.u32,
                           hooks::NativeArchiveQueue());
}
// ModelList::Init: r3 = the list, left in r3.
ITC_DIRECT_ENTRY(820F1A20) { ModelListInit(ctx.r3.u32); }
// Scenery::PoolSizes: r3 = the area counts, r4 = the model counts, r5 = the
// five words out (guest memory: the caller's frame), r6 = the configuration.
ITC_DIRECT_ENTRY(820F2030) {
  uint32_t out[5] = {};
  const uint64_t r3 = PoolSizes(ctx.r3.u32, ctx.r4.u32, out, ctx.r6.u32);
  for (uint32_t i = 0; i < 5; i++) {
    guest::StoreU32(ctx.r5.u32 + 4 * i, out[i]);
  }
  ctx.r3.u64 = r3;
}
// CourseSet::InitParts: r3 = the parts, left in r3 (the original's last
// mr r3,r31).
ITC_DIRECT_ENTRY(820F2230) {
  const uint64_t parts = ctx.r3.u64;
  ITC_SCENERY_CALLS;
  CourseSetInitParts(calls, ctx.r1.u32, ctx.r3.u32);
  ctx.r3.u64 = parts;
}
// PoolObject::InUse and IsLoaded: r3 = the object.
ITC_DIRECT_ENTRY(820FB8E0) { ctx.r3.u64 = InUse(ctx.r3.u32); }
ITC_DIRECT_ENTRY(820FB8F0) { ctx.r3.u64 = IsLoaded(ctx.r3.u32); }
// ObjectPools::Init: r3 = the set, r4 = the pool count, r5 = the
// descriptors. The original where the port declines (the native heap not
// active).
ITC_DIRECT_ENTRY(820FBBE8) {
  ITC_SCENERY_CALLS;
  uint32_t r3 = 0;
  if (Init(calls, ctx.r1.u32, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, &r3)) {
    ctx.r3.u64 = r3;
    return;
  }
  lifted::original::c820FBBE8(ctx);
}
// ObjectPools::Shutdown: r3 = the set; as Init.
ITC_DIRECT_ENTRY(820FBDC8) {
  ITC_SCENERY_CALLS;
  uint32_t r3 = 0;
  if (Shutdown(calls, ctx.r1.u32, ctx.r3.u32, &r3)) {
    ctx.r3.u64 = r3;
    return;
  }
  lifted::original::c820FBDC8(ctx);
}
// ObjectPools::Object: r3 = the set, r4 = a pool, r5 = an index.
ITC_DIRECT_ENTRY(820FC0E8) {
  ctx.r3.u64 = PoolObjectAt(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
}
// AnimationSet::FindByTexture: r3 = the set, r4 = the texture.
ITC_DIRECT_ENTRY(82146A38) { ctx.r3.u64 = FindAnimationByTexture(ctx.r3.u32, ctx.r4.u32); }
// Animation::Advance: r3 = the animation, left in r3.
ITC_DIRECT_ENTRY(82146AC0) { AdvanceAnimation(ctx.r3.u32); }

// For the fallback originals (docs/archived_docs/missing-functions.md): the stale
// originals' round (2026-11-28), lifted code calling these hand ports by
// address.
// AreaModel::Parse: r3 = the model. As AreaModel::OnLoaded's condition.
ITC_DIRECT_ENTRY(820F1258) {
  if (!NativeParses()) {
    lifted::original::c820F1258(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  ITC_SCENERY_CALLS;
  ctx.r3.u64 = AreaModelParse(calls, ctx.r1.u32, ctx.r3.u32);
}
// Scenery::Init: r3 = the manager; r3 as the original's last XMemSet leaves
// it (the manager + 144).
ITC_DIRECT_ENTRY(820F1360) {
  const uint32_t manager = ctx.r3.u32;
  Init(manager);
  ctx.r3.u64 = uint32_t(manager + 144);
}
// Scenery::ClearGlobal: no arguments; r3 left.
ITC_DIRECT_ENTRY(820F1480) { ClearGlobal(); }
// Scenery::AllocPhysical: r3 = the size; r3 = the block.
ITC_DIRECT_ENTRY(820F1490) { ctx.r3.u64 = AllocPhysical(ctx.r3.u32); }
// Scenery::FreePhysical: r3 = the block; r3 = XPhysicalFree's 0.
ITC_DIRECT_ENTRY(820F14E8) {
  FreePhysical(ctx.r3.u32);
  ctx.r3.u64 = 0;
}
// CourseSet::Parse: r3 = the course set. As CourseSet::OnLoaded's parses;
// after the original, the texture animations and the light file it stored
// (entries 1 and 2 of the second file, as it looks them up) made host
// order, as the plain C++ does, for their readers (all native).
ITC_DIRECT_ENTRY(820F1A70) {
  if (!NativeParses()) {
    const uint32_t set = ctx.r3.u32;
    lifted::original::c820F1A70(ctx);
    const uint32_t second = schema::CourseSet(set).second_file();
    AnimationSetToHostOrder(game_data::GetEntry(second, 1, true));
    LightFileToHostOrder(game_data::GetEntry(second, 2, true));
    return;
  }
  ctx.fpscr.disableFlushMode();
  ITC_SCENERY_CALLS;
  ctx.r3.u64 = CourseSetParse(calls, ctx.r1.u32, ctx.r3.u32);
}
// AreaModel::AreaModel: r3 = the model, r4 and r5 the sizes, r6 the index;
// r3 = the model. As MakePoolObject's condition.
ITC_DIRECT_ENTRY(820F1C68) {
  if (!NativeParses()) {
    lifted::original::c820F1C68(ctx);
    return;
  }
  const uint64_t model = ctx.r3.u64;
  ITC_SCENERY_CALLS;
  AreaModelConstruct(calls, ctx.r1.u32, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32);
  ctx.r3.u64 = model;
}
// Scenery::UnloadPools: r3 = the manager; the original where the native
// heap isn't active.
ITC_DIRECT_ENTRY(820F1D20) {
  ITC_SCENERY_CALLS;
  uint32_t r3 = 0;
  if (UnloadPools(calls, ctx.r1.u32, ctx.r3.u32, &r3)) {
    ctx.r3.u64 = r3;
    return;
  }
  lifted::original::c820F1D20(ctx);
}
// Scenery::IsLoaded: r3 = the manager.
ITC_DIRECT_ENTRY(820F1F68) {
  ITC_SCENERY_CALLS;
  ctx.r3.u64 = SceneryIsLoaded(calls, ctx.r1.u32, ctx.r3.u32, hooks::NativeArchiveQueue());
}
// CourseSet::CourseSet: r3 = the set, r4 and r5 the sizes, r6 the index;
// r3 = the set. As MakePoolObject's condition.
ITC_DIRECT_ENTRY(820F2478) {
  if (!NativeParses()) {
    lifted::original::c820F2478(ctx);
    return;
  }
  const uint64_t set = ctx.r3.u64;
  ITC_SCENERY_CALLS;
  CourseSetConstruct(calls, ctx.r1.u32, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32);
  ctx.r3.u64 = set;
}
// Scenery::SetupPools: r3 = the manager, r4 = the configuration. As
// Scenery::Setup's condition.
ITC_DIRECT_ENTRY(820F2720) {
  if (!ITC_FLAG(native_course_scenery) || !hooks::CourseScenerySetUpNative()) {
    lifted::original::c820F2720(ctx);
    return;
  }
  ITC_SCENERY_CALLS;
  ctx.r3.u64 = SetupPools(calls, ctx.r1.u32, ctx.r3.u32, ctx.r4.u32);
}
// Scenery::RecordHeadlightProjectors, DrawArea and DrawSetLists: their
// register steps above (DrawArea's original where its plain C++ may not run).
ITC_DIRECT_ENTRY(820F34C8) { hooks::CourseSceneryRecordHeadlightProjectors(ctx); }
ITC_DIRECT_ENTRY(820F3B70) {
  if (!hooks::CourseSceneryDrawAreaNative()) {
    lifted::original::c820F3B70(ctx);
    return;
  }
  hooks::CourseSceneryDrawArea(ctx);
}
ITC_DIRECT_ENTRY(820F52A8) { hooks::CourseSceneryDrawSetLists(ctx); }
// PoolObject::AllocData: r3 = the object's +4, r4 = the size.
ITC_DIRECT_ENTRY(820FB8B8) { ctx.r3.u64 = AllocData(ctx.r3.u32, ctx.r4.u32); }
// PoolObject::PoolObject: r3 = the object, r4 and r5 the sizes, r6 the
// index; r3 left (the object).
ITC_DIRECT_ENTRY(820FBB20) {
  ConstructObject(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32);
}
// AnimationSet::Advance: r3 = the set.
ITC_DIRECT_ENTRY(82146B20) { ctx.r3.u64 = AdvanceAnimationSet(ctx.r3.u32); }
