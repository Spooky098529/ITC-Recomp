// The app's update and its state stack natively: adapters in front of
// src/app_states/ (docs/functions/app-states.md), with the register steps the
// harness shares (hooks/app_states.h).

#include "hooks/app_states.h"
#include "hooks/native_entry.h"
#include "lifted/originals.h"

#include "app_states/app.h"
#include "app_states/containers.h"
#include "app_states/layers.h"
#include "base/flags.h"
#include "base/log.h"
#include "debug/menu_selection_scan.h"
#include "framework/delegate_call.h"
#include "framework/run_loop.h"
#include "hooks/app_start_up.h"
#include "hooks/guest_call.h"

#include <format>

#include <string>
#include "hooks/heap.h"
#include "memory/c_runtime_heap.h"
#include "schema/app_states.h"
#include "std_list/ptr_list.h"
#include "lifted/sdk.h"

ITC_FLAG_BOOL(native_app_states, true, "ITC",
              "Run the app's update and its state stack (docs/functions/app-states.md): the "
              "message vector's Clear sub_82092F98 (with Erase sub_82092E70; no adapters: only "
              "App::Update's plain C++ calls them in play) and Allocate sub_82092B78, the operation list's AllocateNodes "
              "sub_820ACF10 and IncSize sub_820AD768 (no adapters: only the plain C++ below "
              "calls them in play), List::Clear sub_820ACF88 (no adapter: only ApplyOps's plain C++ calls "
              "it in play), PtrList::Erase "
              "sub_82098E80, Delegate::Clone sub_820ACA48 (those that allocate or free only "
              "while --native_heap routes the game's heap to the allocation layer) and "
              "StateLayer::IsEmpty sub_820ACE50; with --native_heap, OpList::OpList sub_820AD0B8 (no adapter: "
              "only the layers' constructors' plain C++ call it in play), "
              "OpList::BuyNode sub_820ACFF8 (no adapter: only Push's plain C++ calls it in play), "
              "StateLayer::Push sub_820ADAD0 (no adapter: only StateLayer::StateLayer(state)'s plain C++ "
              "calls it in play) and App::SendMessage "
              "sub_82094AB0 (with MessageVector::PushBack sub_820944E0, Insert sub_82094110 and "
              "InsertN sub_820938C0, no adapters: only SendMessage reaches them); "
              "AppStates::IsEmpty sub_820AE1A0 and App::IsRunning sub_82092928, their virtual "
              "calls guest calls where the target isn't ours; HandlerMap::ForEach sub_82092BF0, "
              "App::ForEachMessage sub_82092CD0 (no adapter: only App::Update's plain C++ calls it "
              "in play) and ForEachRequest sub_82091C48, "
              "App::RunHandler sub_82092968 and RunListener sub_820929B0, App::DeliverMessage "
              "sub_82092D50, their functors and slots guest calls; with --native_heap "
              "App::ApplyRequest sub_82093BE0 (its split-off type 0 piece sub_82093C2C merged) "
              "and the +20 interface's add slots sub_82094830, sub_820948D0, sub_82094970 and "
              "sub_82094A10; App::Update sub_82093DC0, the run loop's tick handler 8, its virtual "
              "calls, button tests and functors guest calls; with --native_heap the state stack's "
              "set-up: AppStates::Create sub_820AE498, AppStates::AppStates sub_820AE348 (no adapter: only "
              "Create's plain C++ calls it in play), StateLayer::StateLayer sub_820AD118 (no adapter: "
              "only AppStates::AppStates's plain C++ calls it in play) and sub_820ADBD8, StateLayer::AddChild "
              "sub_820ADA08 (no adapters: only AddLayer's and ApplyOp's plain C++ call them in play), AppStates::AddLayer sub_820AE130 and App::Start sub_82092878, their "
              "virtual calls guest calls; PtrList::ForEach sub_820AD3A0 (no adapter: only the layers' "
              "plain C++ calls it in play) and OpList::ForEach "
              "sub_820AD440 (no adapter: only ApplyOps's plain C++ calls it in play), the layers' child functors sub_820ACD80, sub_820ACDE8 and "
              "sub_820ACD60, and with --native_heap StateLayer::ApplyOps sub_820ADE68 (no adapter: only the "
              "layers' updates' plain C++ call it in play), their "
              "slots and StateLayer::ApplyOp guest calls; StateLayer::Update sub_820ADF00 and "
              "UpdateToggled sub_820AE010 (no adapters: only the plain C++ below calls them in play), the layer's state slots 8 and 9 sub_820AE120 and "
              "sub_820AE128, AppStates::OnUpdate sub_820AE1B8 and OnUpdateToggled sub_820AE1C0, "
              "the top state's slots guest calls, a child layer's update its plain C++; "
              "StateLayer::ApplyOp sub_820ADC60 (adds and pushes, with --native_heap; the pop and the "
              "replace, never seen in play, the original), OnToggleOn sub_820AD4E0 and OnToggleOff "
              "sub_820AD680 (no adapters: only the plain C++ of their callers calls them in play), their functor sub_820ACD38 and the state slot 5 sub_820AD760, and "
              "AppStates::OnMessage sub_820AE1C8 (every message), and StateLayer's destructor "
              "sub_820AD190, OnStep sub_820AD5B0, OnExit sub_820AD8D0 with the reverse walk "
              "sub_820AD808, Pop sub_820ADA70, Replace sub_820ADB28 and AddLayer sub_820ADB80, "
              "and the list removes sub_82118850 and sub_82118790) natively instead of through the translated code "
              "(the same results; checked by --run_harnesses=app_states)");

namespace hooks {

namespace as = app_states;

namespace {

// The functions that allocate or free: only over the allocation layer.
bool Heap() { return hooks::NativeHeapActive(); }

uint32_t High(uint64_t value) { return uint32_t(value >> 32); }

}  // namespace

ITC_REGS_STEP(AppMessagesErase) {
  if (!as::MessagesErase(ctx.r4.u32, High(ctx.r5.u64), ctx.r5.u32, High(ctx.r6.u64),
                         ctx.r6.u32)) {
    lifted::original::c82092E70(ctx);
    return;
  }
  guest::StoreU64(ctx.r1.u32 + 32, ctx.r5.u64);
  guest::StoreU64(ctx.r1.u32 + 40, ctx.r6.u64);
  guest::StoreU64(ctx.r3.u32, ctx.r5.u64);
}

ITC_REGS_STEP(AppMessagesClear) {
  if (!as::MessagesClear(ctx.r3.u32)) {
    lifted::original::c82092F98(ctx);
    return;
  }
  ctx.r3.u64 = ctx.r1.u32 - 16;
}

ITC_REGS_STEP(AppMessagesAllocate) {
  if (Heap()) {
    if (const auto block = as::MessagesAllocate(ctx.r3.u32)) {
      ctx.r3.u64 = *block;
      return;
    }
  }
  lifted::original::c82092B78(ctx);
}

ITC_REGS_STEP(AppOpAllocateNodes) {
  if (Heap()) {
    if (const auto block = as::OpAllocateNodes(ctx.r3.u32)) {
      ctx.r3.u64 = *block;
      return;
    }
  }
  lifted::original::c820ACF10(ctx);
}

ITC_REGS_STEP(AppOpIncSize) {
  if (!as::OpIncSize(ctx.r3.u32, ctx.r4.u32)) {
    lifted::original::c820AD768(ctx);
  }
}

ITC_REGS_STEP(AppListClear) {
  if (!Heap()) {
    lifted::original::c820ACF88(ctx);
    return;
  }
  ctx.r3.u64 = as::ListClear(ctx.r3.u32);
}

ITC_REGS_STEP(AppPtrListErase) {
  std::optional<uint32_t> next;
  if (Heap()) {
    next = std_list::Erase(ctx.r4.u32, High(ctx.r5.u64), ctx.r5.u32);
  }
  if (!next) {
    lifted::original::c82098E80(ctx);
    return;
  }
  const uint64_t result = (ctx.r5.u64 & 0xFFFFFFFF00000000ull) | *next;
  guest::StoreU64(ctx.r1.u32 + 32, result);
  guest::StoreU64(ctx.r3.u32, result);
}

ITC_REGS_STEP(AppDelegateClone) {
  if (Heap()) {
    if (const auto copy = as::DelegateClone(ctx.r3.u32)) {
      ctx.r3.u64 = *copy;
      return;
    }
  }
  lifted::original::c820ACA48(ctx);
}

ITC_REGS_STEP(AppLayerIsEmpty) {
  ctx.r3.u64 = as::LayerIsEmpty(ctx.r3.u32);
}

as::AppCalls AppStatesCalls(lifted::Regs& ctx) {
  as::AppCalls calls;
  calls.call = [&ctx](uint32_t target, uint32_t r3, std::optional<uint64_t> r4,
                            std::optional<uint64_t> r5, uint32_t return_address) {
    ctx.r3.u64 = r3;
    if (r4) {
      ctx.r4.u64 = *r4;
    }
    if (r5) {
      ctx.r5.u64 = *r5;
    }
    if (return_address != 0) {
      ctx.lr = return_address;
    }
    // A delegate's Invoke thunk (App::RunHandler's slot 1 call) done there,
    // its function called directly (framework/delegate_call.h).
    framework::CallFromContextThroughDelegates(ctx, target);
    return ctx.r3.u32;
  };
  calls.in_frame = [&ctx](uint32_t bytes, uint32_t return_address,
                                const std::function<void(uint32_t)>& body) {
    // (r14 to r31 were kept and put back around the body: nothing to keep
    // without a context)
    guest_call::InFrame(ctx, bytes, return_address, body);
  };
  // The registers set (r11, r22 to r31) are the original's nonvolatile and
  // scratch values, which reached callees only as the bytes they save: not
  // carried by the view.
  calls.set_register = [](int, uint64_t) {};
  calls.increment = [&ctx](uint32_t iterator, uint32_t return_address) {
    ctx.r3.u64 = iterator;
    ctx.lr = return_address;
    lifted::original::c82099B18(ctx);
  };
  calls.clone = [&ctx](uint32_t delegate, uint32_t return_address) {
    const uint32_t target = as::VirtualTarget(delegate, 8);
    if (target == 0x820ACA48 && ITC_FLAG(native_app_states) && Heap()) {
      if (const auto copy = as::DelegateClone(delegate)) {
        ctx.r3.u64 = *copy;
        return *copy;
      }
    }
    ctx.r3.u64 = delegate;
    ctx.ctr.u64 = target;
    ctx.lr = return_address;
    lifted::CallFromContext(ctx, ctx.ctr.u32);
    return ctx.r3.u32;
  };
  calls.native_heap = Heap();
  return calls;
}

ITC_REGS_STEP(AppHandlerMapForEach) {
  const uint32_t result = ctx.r3.u32;
  const uint64_t first = ctx.r4.u64, last = ctx.r5.u64, functor = ctx.r6.u64,
                 adjust = ctx.r7.u64;
  const as::AppCalls calls = AppStatesCalls(ctx);
  calls.in_frame(112, uint32_t(ctx.lr), [&](uint32_t frame) {
    as::HandlerMapForEach(result, first, last, functor, adjust, frame, calls);
  });
  ctx.r3.u64 = result;
}

ITC_REGS_STEP(AppForEachMessage) {
  const uint32_t result = ctx.r3.u32;
  const uint64_t first = ctx.r4.u64, last = ctx.r5.u64, functor = ctx.r6.u64,
                 adjust = ctx.r7.u64;
  const as::AppCalls calls = AppStatesCalls(ctx);
  calls.in_frame(128, uint32_t(ctx.lr), [&](uint32_t frame) {
    as::ForEachMessage(result, first, last, functor, adjust, frame, calls);
  });
  ctx.r3.u64 = result;
}

ITC_REGS_STEP(AppForEachRequest) {
  const uint32_t result = ctx.r3.u32;
  const uint64_t first = ctx.r4.u64, last = ctx.r5.u64, functor = ctx.r6.u64,
                 adjust = ctx.r7.u64;
  const as::AppCalls calls = AppStatesCalls(ctx);
  calls.in_frame(128, uint32_t(ctx.lr), [&](uint32_t frame) {
    as::ForEachRequest(result, first, last, functor, adjust, frame, calls);
  });
  ctx.r3.u64 = result;
}

namespace {

void RunHandlerStep(lifted::Regs& ctx, bool listener) {
  const uint32_t app = ctx.r3.u32;
  const uint64_t entry = ctx.r4.u64;
  const as::AppCalls calls = AppStatesCalls(ctx);
  uint32_t answer = 0;
  guest_call::InFrame(ctx, 96, uint32_t(ctx.lr), [&](uint32_t frame) {
    answer = as::RunHandler(app, entry, listener, frame, calls);
  });
  ctx.r3.u64 = answer;
}

}  // namespace

ITC_REGS_STEP(AppRunHandler) { RunHandlerStep(ctx, false); }
ITC_REGS_STEP(AppRunListener) { RunHandlerStep(ctx, true); }

ITC_REGS_STEP(AppDeliverMessage) {
  const uint32_t app = ctx.r3.u32;
  const uint32_t message = ctx.r4.u32;
  const as::AppCalls calls = AppStatesCalls(ctx);
  calls.in_frame(128, uint32_t(ctx.lr), [&](uint32_t frame) {
    as::DeliverMessage(app, message, frame, calls);
  });
  ctx.r3.u64 = ctx.r1.u32 - 32;
}

ITC_REGS_STEP(AppApplyRequest) {
  std::optional<bool> inserted;
  const uint32_t type = High(ctx.r4.u64);
  if (Heap() && (type > 7 || framework::CanAllocate())) {
    inserted = as::AppApplyRequest(ctx.r3.u32, type, ctx.r4.u32, High(ctx.r5.u64));
  }
  if (!inserted) {
    lifted::original::c82093BE0(ctx);
    return;
  }
  guest::StoreU64(ctx.r1.u32 + 32, ctx.r4.u64);
  guest::StoreU64(ctx.r1.u32 + 40, ctx.r5.u64);
  if (*inserted) {
    ctx.r3.u64 = ctx.r1.u32 - 32;
  }
}

ITC_REGS_STEP(AppUpdate) {
  const uint32_t app = ctx.r3.u32;
  const as::AppCalls calls = AppStatesCalls(ctx);
  calls.in_frame(144, uint32_t(ctx.lr), [&](uint32_t frame) {
    if (as::AppUpdate(app, frame, calls)) {
      ctx.r3.u64 = frame - 16;
    }
  });
}

namespace {

// The +20 interface's add slots: r3 = the interface, r4 = the key's
// address, r5 = the delegate; the copy made with its slot 2 and the request
// pushed, from a 112-byte frame like the original's (the request at r1 + 80
// there). r3 as PushBack leaves it.
void AddRequestStep(lifted::Regs& ctx, uint32_t type, uint32_t clone_return,
                    uint32_t push_return) {
  const uint32_t interface = ctx.r3.u32;
  const uint32_t key = ctx.r4.u32;
  const uint32_t delegate = ctx.r5.u32;
  const as::AppCalls calls = AppStatesCalls(ctx);
  guest_call::InFrame(ctx, 112, clone_return, [&](uint32_t frame) {
    const uint32_t request = frame + 80;
    const auto inserted =
        as::AppAddRequest(interface, type, key, delegate, request, clone_return, calls);
    const uint32_t vector = schema::AppInterface(interface).requests_vector().address;
    if (!inserted) {
      framework::RequestsPushBackRefused(vector);
    }
    ctx.r3.u64 = *inserted ? frame - 16 : vector;
  });
}

}  // namespace

ITC_REGS_STEP(AppAddHandler) {
  AddRequestStep(ctx, 0, 0x82094868, 0x82094878);
}
ITC_REGS_STEP(AppAddToggledHandler) {
  AddRequestStep(ctx, 2, 0x82094908, 0x82094918);
}
ITC_REGS_STEP(AppAddAlwaysHandler) {
  AddRequestStep(ctx, 4, 0x820949A8, 0x820949B8);
}
ITC_REGS_STEP(AppAddListener) {
  AddRequestStep(ctx, 6, 0x82094A48, 0x82094A58);
}

ITC_REGS_STEP(AppOpConstruct) {
  if (!Heap() || !as::OpConstruct(ctx.r3.u32)) {
    lifted::original::c820AD0B8(ctx);
  }
}

ITC_REGS_STEP(AppOpBuyNode) {
  std::optional<uint32_t> node;
  if (Heap()) {
    const schema::AppStateOp op(ctx.r6.u32);
    node = as::OpBuyNode(ctx.r4.u32, ctx.r5.u32, op.type(), op.state());
  }
  if (!node) {
    lifted::original::c820ACFF8(ctx);
    return;
  }
  ctx.r3.u64 = *node;
}

ITC_REGS_STEP(AppLayerPush) {
  if (!Heap() || !as::LayerPush(ctx.r3.u32, ctx.r4.u32)) {
    lifted::original::c820ADAD0(ctx);
    return;
  }
  ctx.r3.u64 = schema::StateLayer(ctx.r3.u32).ops_list().address;
}

ITC_REGS_STEP(AppMessagesInsertN) {
  if (!Heap() || !as::MessagesInsertN(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32,
                                      schema::AppMessageWord(ctx.r6.u32).value())) {
    lifted::original::c820938C0(ctx);
    return;
  }
  guest::StoreU64(ctx.r1.u32 + 24, ctx.r4.u64);
}

ITC_REGS_STEP(AppMessagesInsert) {
  std::optional<uint32_t> where;
  if (Heap()) {
    where = as::MessagesInsert(ctx.r4.u32, High(ctx.r5.u64), ctx.r5.u32, ctx.r6.u32);
  }
  if (!where) {
    lifted::original::c82094110(ctx);
    return;
  }
  guest::StoreU64(ctx.r1.u32 + 32, ctx.r5.u64);
  guest::StoreU32(ctx.r3.u32 + 0, ctx.r4.u32);
  guest::StoreU32(ctx.r3.u32 + 4, *where);
}

ITC_REGS_STEP(AppMessagesPushBack) {
  std::optional<bool> inserted;
  if (Heap()) {
    inserted = as::MessagesPushBack(ctx.r3.u32, ctx.r4.u32);
  }
  if (!inserted) {
    lifted::original::c820944E0(ctx);
    return;
  }
  if (*inserted) {
    ctx.r3.u64 = ctx.r1.u32 - 16;
  }
}

ITC_REGS_STEP(AppSendMessage) {
  std::optional<bool> inserted;
  if (Heap()) {
    inserted = as::AppSendMessage(ctx.r3.u32, ctx.r4.u32);
  }
  if (!inserted) {
    lifted::original::c82094AB0(ctx);
    return;
  }
  ctx.r3.u64 = *inserted ? ctx.r1.u32 - 16
                          : schema::AppInterface(ctx.r3.u32).messages_vector().address;
}

ITC_REGS_STEP(AppStatesIsEmpty) {
  ctx.r3.u64 = as::StatesIsEmpty(ctx.r3.u32, AppStatesCalls(ctx));
}

ITC_REGS_STEP(AppIsRunning) {
  ctx.r3.u64 = as::AppIsRunning(ctx.r3.u32, AppStatesCalls(ctx));
  // (r11 = r3 was a leftover for recompiled callers: none now)
}

namespace {

// A step over the allocation layer from the original's frame of `bytes`:
// `body(frame)` gives false where the original must run (nothing done).
template <typename Body>
bool InOwnFrame(lifted::Regs& ctx, uint32_t bytes, const as::AppCalls& calls,
                Body body) {
  if (!Heap()) {
    return false;
  }
  bool ours = false;
  calls.in_frame(bytes, uint32_t(ctx.lr), [&](uint32_t frame) { ours = body(frame); });
  return ours;
}

void LayerConstructStep(lifted::Regs& ctx, bool with_state,
                        lifted::RegsFunction* original) {
  const uint32_t layer = ctx.r3.u32, owner = ctx.r4.u32;
  const std::optional<uint32_t> state =
      with_state ? std::optional<uint32_t>(ctx.r5.u32) : std::nullopt;
  const as::AppCalls calls = AppStatesCalls(ctx);
  // The lists' constructors hand back without the process heap.
  if (!Heap() || memory::crt::GetProcessHeap() == 0) {
    lifted::Sdk(ctx, original);
    return;
  }
  calls.in_frame(with_state ? 112 : 96, uint32_t(ctx.lr), [&](uint32_t frame) {
    as::LayerConstruct(layer, owner, state, frame, calls);
  });
  ctx.r3.u64 = layer;
}

}  // namespace

ITC_REGS_STEP(AppLayerConstruct) {
  LayerConstructStep(ctx, false, lifted::original::c820AD118);
}
ITC_REGS_STEP(AppLayerConstructWithState) {
  LayerConstructStep(ctx, true, lifted::original::c820ADBD8);
}

ITC_REGS_STEP(AppLayerAddChild) {
  const uint32_t layer = ctx.r3.u32, child = ctx.r4.u32;
  const as::AppCalls calls = AppStatesCalls(ctx);
  if (!InOwnFrame(ctx, 112, calls, [&](uint32_t frame) {
        as::LayerAddChild(layer, child, frame, calls);
        return true;
      })) {
    lifted::original::c820ADA08(ctx);
    return;
  }
  ctx.r3.u64 = schema::StateLayer(layer).children_list().address;
}

ITC_REGS_STEP(AppStatesAddLayer) {
  const uint32_t states = ctx.r3.u32, state = ctx.r4.u32;
  const as::AppCalls calls = AppStatesCalls(ctx);
  if (!InOwnFrame(ctx, 112, calls, [&](uint32_t frame) {
        return as::StatesAddLayer(states, state, frame, calls);
      })) {
    lifted::original::c820AE130(ctx);
    return;
  }
  ctx.r3.u64 = schema::AppStates(states).root().children_list().address;
}

ITC_REGS_STEP(AppStatesConstruct) {
  const uint32_t states = ctx.r3.u32, setup = ctx.r4.u32;
  const as::AppCalls calls = AppStatesCalls(ctx);
  if (!InOwnFrame(ctx, 176, calls, [&](uint32_t frame) {
        return as::StatesConstruct(states, setup, frame, calls);
      })) {
    lifted::original::c820AE348(ctx);
    return;
  }
  ctx.r3.u64 = states;
}

ITC_REGS_STEP(AppStatesCreate) {
  const uint32_t setup = ctx.r3.u32;
  const as::AppCalls calls = AppStatesCalls(ctx);
  std::optional<uint32_t> states;
  if (!InOwnFrame(ctx, 96, calls, [&](uint32_t frame) {
        states = as::StatesCreate(setup, frame, calls);
        return states.has_value();
      })) {
    lifted::original::c820AE498(ctx);
    return;
  }
  ctx.r3.u64 = *states;
}

ITC_REGS_STEP(AppStart) {
  const uint32_t interface = ctx.r3.u32;
  const as::AppCalls calls = AppStatesCalls(ctx);
  std::optional<uint32_t> r3;
  if (!InOwnFrame(ctx, 96, calls, [&](uint32_t frame) {
        r3 = as::AppStart(interface, frame, calls);
        return r3.has_value();
      })) {
    lifted::original::c82092878(ctx);
    return;
  }
  ctx.r3.u64 = *r3;
}

namespace {

void ListForEachStep(lifted::Regs& ctx, bool ops) {
  const uint32_t result = ctx.r3.u32;
  const uint64_t first = ctx.r4.u64, last = ctx.r5.u64, functor = ctx.r6.u64,
                 adjust = ctx.r7.u64;
  const as::AppCalls calls = AppStatesCalls(ctx);
  calls.in_frame(112, uint32_t(ctx.lr), [&](uint32_t frame) {
    as::ListForEach(result, first, last, functor, adjust, ops, frame, calls);
  });
  ctx.r3.u64 = result;
}

void UpdateChildStep(lifted::Regs& ctx, bool toggled) {
  const uint32_t layer = ctx.r3.u32, child = ctx.r4.u32;
  const as::AppCalls calls = AppStatesCalls(ctx);
  uint32_t answer = 0;
  calls.in_frame(112, uint32_t(ctx.lr), [&](uint32_t frame) {
    answer = as::UpdateChild(layer, child, toggled, frame, calls);
  });
  ctx.r3.u64 = answer;
}

}  // namespace

ITC_REGS_STEP(AppPtrListForEach) { ListForEachStep(ctx, false); }
ITC_REGS_STEP(AppOpListForEach) { ListForEachStep(ctx, true); }
ITC_REGS_STEP(AppUpdateChild) { UpdateChildStep(ctx, false); }
ITC_REGS_STEP(AppUpdateChildToggled) { UpdateChildStep(ctx, true); }

ITC_REGS_STEP(AppToggleOffChild) {
  const uint32_t layer = ctx.r3.u32, child = ctx.r4.u32;
  ctx.r3.u64 =
      as::ToggleOffChild(layer, child, uint32_t(ctx.lr), AppStatesCalls(ctx));
}

ITC_REGS_STEP(AppLayerApplyOps) {
  if (!Heap()) {
    lifted::original::c820ADE68(ctx);
    return;
  }
  const uint32_t layer = ctx.r3.u32;
  const as::AppCalls calls = AppStatesCalls(ctx);
  uint32_t answer = 0;
  calls.in_frame(128, uint32_t(ctx.lr), [&](uint32_t frame) {
    answer = as::LayerApplyOps(layer, frame, calls);
  });
  ctx.r3.u64 = answer;
}

namespace {

// The updates, from a 144-byte frame (the layer's own, or the one the slot
// thunks and the stack's targets tail-call into).
template <typename Update>
void UpdateStep(lifted::Regs& ctx, Update update) {
  const uint32_t r3 = ctx.r3.u32;
  const as::AppCalls calls = AppStatesCalls(ctx);
  uint32_t answer = 0;
  calls.in_frame(144, uint32_t(ctx.lr), [&](uint32_t frame) { answer = update(r3, frame, calls); });
  ctx.r3.u64 = answer;
}

}  // namespace

ITC_REGS_STEP(AppLayerUpdate) {
  UpdateStep(ctx, [&](uint32_t layer, uint32_t frame, const as::AppCalls& calls) {
    return as::LayerUpdate(layer, false, frame, calls);
  });
}
ITC_REGS_STEP(AppLayerUpdateToggled) {
  UpdateStep(ctx, [&](uint32_t layer, uint32_t frame, const as::AppCalls& calls) {
    return as::LayerUpdate(layer, true, frame, calls);
  });
}
ITC_REGS_STEP(AppLayerStateUpdate) {
  UpdateStep(ctx, [&](uint32_t state, uint32_t frame, const as::AppCalls& calls) {
    return as::LayerStateUpdate(state, false, frame, calls);
  });
}
ITC_REGS_STEP(AppLayerStateUpdateToggled) {
  UpdateStep(ctx, [&](uint32_t state, uint32_t frame, const as::AppCalls& calls) {
    return as::LayerStateUpdate(state, true, frame, calls);
  });
}
ITC_REGS_STEP(AppStatesOnUpdate) {
  UpdateStep(ctx, [&](uint32_t states, uint32_t frame, const as::AppCalls& calls) {
    return as::StatesOnUpdate(states, false, frame, calls);
  });
}
ITC_REGS_STEP(AppStatesOnUpdateToggled) {
  UpdateStep(ctx, [&](uint32_t states, uint32_t frame, const as::AppCalls& calls) {
    return as::StatesOnUpdate(states, true, frame, calls);
  });
}

ITC_REGS_STEP(AppLayerApplyOp) {
  const uint32_t layer = ctx.r3.u32;
  const uint64_t op = ctx.r4.u64;
  const as::AppCalls calls = AppStatesCalls(ctx);
  std::optional<uint32_t> answer;
  calls.in_frame(128, uint32_t(ctx.lr),
                 [&](uint32_t frame) { answer = as::LayerApplyOp(layer, op, frame, calls); });
  if (!answer) {
    ctx.r4.u64 = op;
    lifted::original::c820ADC60(ctx);
    return;
  }
  ctx.r3.u64 = *answer;
}

namespace {

void ToggleStep(lifted::Regs& ctx, bool off) {
  const uint32_t layer = ctx.r3.u32;
  const as::AppCalls calls = AppStatesCalls(ctx);
  uint32_t answer = 0;
  calls.in_frame(128, uint32_t(ctx.lr),
                 [&](uint32_t frame) { answer = as::LayerToggle(layer, off, frame, calls); });
  ctx.r3.u64 = answer;
}

}  // namespace

ITC_REGS_STEP(AppLayerToggleOn) { ToggleStep(ctx, false); }
ITC_REGS_STEP(AppLayerToggleOff) { ToggleStep(ctx, true); }

ITC_REGS_STEP(AppToggleOnChild) {
  const uint32_t child = ctx.r4.u32;
  ctx.r3.u64 = as::ToggleOnChild(child, uint32_t(ctx.lr), AppStatesCalls(ctx));
}

ITC_REGS_STEP(AppLayerStateToggleOff) {
  const uint32_t state = ctx.r3.u32;
  ctx.r3.u64 = as::LayerStateToggleOff(state, uint32_t(ctx.lr), AppStatesCalls(ctx));
}

ITC_REGS_STEP(AppStatesOnMessage) {
  const uint32_t states = ctx.r3.u32, interface = ctx.r4.u32, message = ctx.r5.u32;
  const as::AppCalls calls = AppStatesCalls(ctx);
  uint32_t answer = 0;
  calls.in_frame(112, uint32_t(ctx.lr), [&](uint32_t frame) {
    answer = as::StatesOnMessage(states, interface, message, frame, calls);
  });
  ctx.r3.u64 = answer;
}

namespace {

// A layer's step from the original's frame of `bytes`: r3 = the layer, r3
// its answer.
template <typename Step>
void LayerFrameStep(lifted::Regs& ctx, uint32_t bytes, Step step) {
  const uint32_t layer = ctx.r3.u32;
  const as::AppCalls calls = AppStatesCalls(ctx);
  uint32_t answer = 0;
  calls.in_frame(bytes, uint32_t(ctx.lr),
                 [&](uint32_t frame) { answer = step(layer, frame, calls); });
  ctx.r3.u64 = answer;
}

}  // namespace

ITC_REGS_STEP(AppLayerDestruct) {
  LayerFrameStep(ctx, 128, [](uint32_t layer, uint32_t, const as::AppCalls& calls) {
    return as::LayerDestruct(layer, calls);
  });
}

ITC_REGS_STEP(AppLayerStep) {
  LayerFrameStep(ctx, 128, [](uint32_t layer, uint32_t frame, const as::AppCalls& calls) {
    return as::LayerStep(layer, frame, calls);
  });
}

ITC_REGS_STEP(AppLayerExit) {
  LayerFrameStep(ctx, 176, [](uint32_t layer, uint32_t frame, const as::AppCalls& calls) {
    return as::LayerExit(layer, frame, calls);
  });
}

ITC_REGS_STEP(AppListForEachReverse) {
  const uint32_t result = ctx.r3.u32;
  const uint64_t r4 = ctx.r4.u64, r5 = ctx.r5.u64, r6 = ctx.r6.u64, r7 = ctx.r7.u64,
                 r8 = ctx.r8.u64, r9 = ctx.r9.u64;
  const as::AppCalls calls = AppStatesCalls(ctx);
  calls.in_frame(128, uint32_t(ctx.lr), [&](uint32_t frame) {
    as::ListForEachReverse(result, r4, r5, r6, r7, r8, r9, frame, calls);
  });
  ctx.r3.u64 = result;
}

ITC_REGS_STEP(AppLayerPop) {
  ctx.r3.u64 = as::LayerQueueOp(ctx.r3.u32, 1, 0, ctx.r1.u32 - 128, ctx.r13.u64, Heap());
}
ITC_REGS_STEP(AppLayerReplace) {
  ctx.r3.u64 =
      as::LayerQueueOp(ctx.r3.u32, 3, ctx.r4.u32, ctx.r1.u32 - 128, ctx.r13.u64, Heap());
}
ITC_REGS_STEP(AppLayerAddLayer) {
  ctx.r3.u64 =
      as::LayerQueueOp(ctx.r3.u32, 0, ctx.r4.u32, ctx.r1.u32 - 128, ctx.r13.u64, Heap());
}

ITC_REGS_STEP(AppListRemoveIf) {
  ctx.r3.u64 = as::ListRemoveIf(ctx.r3.u32, ctx.r4.u64, ctx.r5.u64, ctx.r1.u32, ctx.r13.u64,
                                Heap());
}
ITC_REGS_STEP(AppListRemoveValue) {
  ctx.r3.u64 =
      as::ListRemoveValue(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32, ctx.r13.u64, Heap());
}

}  // namespace hooks

// The adapters: the register steps above, or the originals with the flag
// off. MessageVector::Erase has none: in play only Clear calls it, and
// Clear's plain C++ calls its plain C++; nor have MessageVector::PushBack,
// Insert and InsertN, reached only from App::SendMessage's plain C++, nor
// OpList::AllocateNodes, BuyNode and IncSize (removed 2026-10-27: in play
// only OpList::OpList's and StateLayer::Push's plain C++ call them; the
// flag switches those), nor MessageVector::Clear and App::ForEachMessage
// (removed 2026-10-27: in play only App::Update's plain C++ calls them),
// nor OpList::OpList, StateLayer::Push, StateLayer::StateLayer and
// AppStates::AppStates (removed 2026-10-27: in play only the layers'
// constructors', StateLayer::StateLayer(state)'s and AppStates::Create's
// plain C++ call them), nor List::Clear and OpList::ForEach (removed
// 2026-10-27: in play only StateLayer::ApplyOps's plain C++ calls them),
// nor StateLayer::ApplyOps, Update and UpdateToggled (removed 2026-10-27:
// in play only the layers' updates' and their callers' plain C++ call
// them), nor StateLayer::StateLayer(state), AddChild, OnToggleOn,
// OnToggleOff and PtrList::ForEach (removed 2026-10-27: in play only
// AppStates::AddLayer's, ApplyOp's, the toggles' callers' and the layers'
// walks' plain C++ call them).

#define ITC_APP_STATES_ADAPTER(address, step) \
  ITC_NATIVE_ENTRY(address, ITC_FLAG(native_app_states)) { \
    hooks::step(ctx);                   \
  }

ITC_APP_STATES_ADAPTER(82092B78, AppMessagesAllocate)
ITC_APP_STATES_ADAPTER(82098E80, AppPtrListErase)
ITC_APP_STATES_ADAPTER(820ACA48, AppDelegateClone)
ITC_APP_STATES_ADAPTER(820ACE50, AppLayerIsEmpty)
ITC_APP_STATES_ADAPTER(82094AB0, AppSendMessage)
ITC_APP_STATES_ADAPTER(820AE1A0, AppStatesIsEmpty)
ITC_APP_STATES_ADAPTER(82092928, AppIsRunning)
ITC_APP_STATES_ADAPTER(82092BF0, AppHandlerMapForEach)
ITC_APP_STATES_ADAPTER(82091C48, AppForEachRequest)
ITC_APP_STATES_ADAPTER(820929B0, AppRunListener)
ITC_APP_STATES_ADAPTER(82092D50, AppDeliverMessage)
ITC_APP_STATES_ADAPTER(82093BE0, AppApplyRequest)
ITC_APP_STATES_ADAPTER(82094830, AppAddHandler)
ITC_APP_STATES_ADAPTER(820948D0, AppAddToggledHandler)
ITC_APP_STATES_ADAPTER(82094970, AppAddAlwaysHandler)
ITC_APP_STATES_ADAPTER(82094A10, AppAddListener)
ITC_APP_STATES_ADAPTER(82093DC0, AppUpdate)
ITC_APP_STATES_ADAPTER(820AE130, AppStatesAddLayer)
// AppStates::Create: the app's start-up harness's recorder first
// (hooks/app_start_up.h: App::App's callees).
ITC_NATIVE_ENTRY_ALWAYS(820AE498) {
  
  if (hooks::StartUpRecorded(ctx, 0x820AE498)) {
    return;
  }
  if (!ITC_FLAG(native_app_states)) {
    lifted::original::c820AE498(ctx);
    return;
  }
  hooks::AppStatesCreate(ctx);
}
ITC_APP_STATES_ADAPTER(82092878, AppStart)
ITC_APP_STATES_ADAPTER(820ACD80, AppUpdateChild)
ITC_APP_STATES_ADAPTER(820ACDE8, AppUpdateChildToggled)
ITC_APP_STATES_ADAPTER(820ACD60, AppToggleOffChild)
ITC_APP_STATES_ADAPTER(820AE120, AppLayerStateUpdate)
ITC_APP_STATES_ADAPTER(820AE128, AppLayerStateUpdateToggled)
ITC_APP_STATES_ADAPTER(820AE1B8, AppStatesOnUpdate)
ITC_APP_STATES_ADAPTER(820AE1C0, AppStatesOnUpdateToggled)
ITC_APP_STATES_ADAPTER(820ADC60, AppLayerApplyOp)
ITC_APP_STATES_ADAPTER(820ACD38, AppToggleOnChild)
ITC_APP_STATES_ADAPTER(820AD760, AppLayerStateToggleOff)
ITC_APP_STATES_ADAPTER(820AE1C8, AppStatesOnMessage)
// Wave B (docs/archived_docs/hot-path-host-order.md): the layer's destructor, step, exit
// and queue slots, the reverse walk, and the two list removes, in place of
// their lifted copies.
ITC_APP_STATES_ADAPTER(820AD190, AppLayerDestruct)
ITC_APP_STATES_ADAPTER(820AD5B0, AppLayerStep)
ITC_APP_STATES_ADAPTER(820AD808, AppListForEachReverse)
ITC_APP_STATES_ADAPTER(820AD8D0, AppLayerExit)
ITC_APP_STATES_ADAPTER(820ADA70, AppLayerPop)
ITC_APP_STATES_ADAPTER(820ADB28, AppLayerReplace)
ITC_APP_STATES_ADAPTER(820ADB80, AppLayerAddLayer)
ITC_APP_STATES_ADAPTER(82118790, AppListRemoveValue)
ITC_APP_STATES_ADAPTER(82118850, AppListRemoveIf)

// App::RunHandler, with --find_menu_selection's wrap (moved here from
// src/debug/menu_selection_scan.cpp, as one override per function can
// exist): r4's low word is a component (a delegate), whose vtable slot 1
// it calls; logged as "component <address>" with that slot's target (a
// delegate's, sub_8223A3F0 or sub_82233460, is at +8).
ITC_NATIVE_ENTRY_ALWAYS(82092968) {
  
  const auto run = [&] {
    if (!ITC_FLAG(native_app_states)) {
      lifted::original::c82092968(ctx);
      return;
    }
    hooks::AppRunHandler(ctx);
  };
  if (!debug::MenuSelectionScan_Active()) {
    run();
    return;
  }
  const uint32_t component = ctx.r4.u32;
  const schema::AppDelegate delegate(component);
  uint32_t update = component ? delegate.vtable().invoke() : 0;
  if (update == 0x8223A3F0 || update == 0x82233460) {
    update = delegate.function();
  }
  debug::MenuSelectionScan_Before();
  run();
  static thread_local std::string kind;
  kind = std::format("component {:08X}", component);
  debug::MenuSelectionScan_After(kind.c_str(), update);
}

// For the fallback originals (docs/archived_docs/missing-functions.md): the message
// vector's, the operation list's and the layers' functions through their
// register steps (each maps r3 to r7 and r1 as its original, builds the
// AppCalls over ctx, and leaves r3 as the original; the original where the
// step declines or without the native heap).
ITC_DIRECT_ENTRY(82092E70) { hooks::AppMessagesErase(ctx); }
ITC_DIRECT_ENTRY(820938C0) { hooks::AppMessagesInsertN(ctx); }
ITC_DIRECT_ENTRY(82094110) { hooks::AppMessagesInsert(ctx); }
ITC_DIRECT_ENTRY(820944E0) { hooks::AppMessagesPushBack(ctx); }
ITC_DIRECT_ENTRY(820ACF10) { hooks::AppOpAllocateNodes(ctx); }
ITC_DIRECT_ENTRY(820AD0B8) { hooks::AppOpConstruct(ctx); }
ITC_DIRECT_ENTRY(820AD118) { hooks::AppLayerConstruct(ctx); }
ITC_DIRECT_ENTRY(820AD440) { hooks::AppOpListForEach(ctx); }
ITC_DIRECT_ENTRY(820AD680) { hooks::AppLayerToggleOff(ctx); }
ITC_DIRECT_ENTRY(820ADA08) { hooks::AppLayerAddChild(ctx); }
ITC_DIRECT_ENTRY(820ADAD0) { hooks::AppLayerPush(ctx); }
ITC_DIRECT_ENTRY(820ADBD8) { hooks::AppLayerConstructWithState(ctx); }
ITC_DIRECT_ENTRY(820AE348) { hooks::AppStatesConstruct(ctx); }

// --- The layers' state counts and their state interface's slots 6 and 7
// (never seen in play; the host-order plan's last pass) ---

// sub_820AD228: r3 = the layer; r3 its states with its children's.
ITC_NATIVE_ENTRY_ALWAYS(820AD228) { ctx.r3.u64 = app_states::LayerStateCount(ctx.r3.u32); }

// sub_820AE198 (AppStates' slot 2): r3 = the app's states; r3 the root
// layer's count.
ITC_NATIVE_ENTRY_ALWAYS(820AE198) {
  ctx.r3.u64 = app_states::AppStatesStateCount(ctx.r3.u32);
}

namespace {

// sub_820AD2B0 and sub_820AD300 (the layer's state interface, its +4: slots
// 6 and 7): r3 = the interface. With a state, the top state's slot at `byte`
// (24 or 28 into its vtable) with r3 = the state and r4 = the layer, a tail
// call (lr, r5 to r8 and f1 as they came; r9 the states' head, r10 the
// state's vtable, f2 to f13 and r31 0, as the original passes them); else r3
// left.
void LayerStateSlot(lifted::Regs& ctx, uint32_t byte) {
  const auto top = app_states::LayerTopState(ctx.r3.u32 - 4);
  if (!top) {
    return;
  }
  const uint32_t vtable = lifted::VtableWord(top->state);
  const uint32_t target = guest::LoadU32(vtable + byte);
  ctx.r4.u64 = ctx.r3.u64 - 4;
  ctx.r3.u64 = top->state;
  ctx.r9.u64 = top->head;
  ctx.r10.u64 = vtable;
  lifted::Temp* f = &ctx.f2;
  for (int i = 0; i < 12; i++) {
    f[i].f64 = 0.0;
  }
  ctx.caller_r31 = 0;
  ctx.ctr.u64 = target;
  lifted::CallFromContext(ctx, target);
}

}  // namespace

ITC_NATIVE_ENTRY_ALWAYS(820AD2B0) { LayerStateSlot(ctx, 24); }
ITC_NATIVE_ENTRY_ALWAYS(820AD300) { LayerStateSlot(ctx, 28); }
