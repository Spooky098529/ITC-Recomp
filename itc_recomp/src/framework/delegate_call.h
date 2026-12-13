// Calls by address from our register view (lifted::Regs) on the main
// loop's tick handler and message paths. The delegates' Invoke thunks
// (sub_8223A3F0, sub_82233460; framework/framework.h) have their work done
// here and the delegate's function called directly, instead of the thunk's
// lifted body through the dispatch table; and the hand ports those paths
// reach in play are called through their entries directly (CallKnown), not
// looked up in the table. The function gets the registers the lifted thunk passes it (its
// LIFTED_ARGS: r4 to r8 and lr the caller's, r9 and r10 the caller's or the
// member delegate's, the floats and the caller's r31 zero), and r3 and f1
// come back as the thunk returns them; ctr holds the thunk's address, as
// lifted::CallFromContext leaves it. Included only by the message and tick
// dispatchers' files (src/frame_pacing/game_messages.cpp,
// src/hooks/framework.cpp, src/hooks/app_states.cpp).

#pragma once

#include "framework/framework.h"
#include "guest.h"
#include "lifted/entries.h"
#include "lifted/lifted.h"
#include "lifted/regs.h"
#include "memory/object_words.h"
#include "schema/app_states.h"

#include <cstdint>

namespace framework {

// lifted::Call(address, args), the entry the dispatch table holds for each
// of these addresses (every one registered, none a fallback) called
// directly: the same entry, without the table's lookup.
inline lifted::Result CallKnown(uint32_t address, const lifted::Args& args) {
  switch (address) {
    case 0x82099A98:  // TickHandler::Invoke (frame_pacing/game_messages.cpp)
      return lifted::entry::e82099A98(args);
    case 0x820902C8:  // Framework::OnTick (hooks/framework.cpp)
      return lifted::entry::e820902C8(args);
    case 0x82096330:  // the delegate slot 0 thunk (hooks/framework.cpp)
      return lifted::entry::e82096330(args);
    case 0x82096340:  // the delegate slot 1 thunk (debug/frame_state_diff.cpp's wrap)
      return lifted::entry::e82096340(args);
    case 0x8215FC38:  // a racer controller's state 34 (hooks/racer_controllers.cpp)
      return lifted::entry::e8215FC38(args);
    // App::Update's (app_states/app.cpp) and Scene::Update's calls through
    // AppStatesCalls (hooks/app_states.cpp):
    case 0x82094350:  // the app's input source (hooks/framework.cpp)
      return lifted::entry::e82094350(args);
    case 0x820944C8:  // the same from app + 16 (hooks/framework.cpp)
      return lifted::entry::e820944C8(args);
    case 0x8258CEB0:  // InputProcessor::TestPressed's wrapper (hooks/input_manager.cpp)
      return lifted::entry::e8258CEB0(args);
    case 0x8258CEE0:  // InputProcessor::TestRepeat's wrapper (hooks/input_manager.cpp)
      return lifted::entry::e8258CEE0(args);
    case 0x8258E5E0:  // the render queue's slot 6 (hooks/render_queue.cpp)
      return lifted::entry::e8258E5E0(args);
    case 0x8258ED78:  // the render queue's slot 2 (hooks/render_queue.cpp)
      return lifted::entry::e8258ED78(args);
    default:
      return lifted::Call(address, args);
  }
}

// Whether `address` is one of the two thunks.
inline bool IsDelegateInvoke(uint32_t address) {
  return address == kDelegateInvoke || address == kMemberDelegateInvoke;
}

// A delegate copy Delegate::Clone made (app-states.toml's AppDelegate, in
// host memory: the handler maps' and requests' delegates), its three words
// in the host's order, read straight; nullptr for anything else (a delegate
// in guest memory or the stack, or one inside a host owner of another type),
// read as before.
inline const schema::AppDelegateData* HostDelegate(uint32_t delegate) {
  return schema::AppDelegate(delegate).direct();
}

namespace detail {

// The thunk's registers, but r3, r9 and r10 (the function's r3 and the
// thunk's r9 and r10), from ctx.
inline lifted::Args DelegateArgs(const lifted::Regs& ctx) {
  lifted::Args args;
  args.r1 = ctx.r1.u64;
  args.r13 = ctx.r13.u64;
  args.r[1] = ctx.r4.u64;
  args.r[2] = ctx.r5.u64;
  args.r[3] = ctx.r6.u64;
  args.r[4] = ctx.r7.u64;
  args.r[5] = ctx.r8.u64;
  args.lr = uint32_t(ctx.lr);
  args.r31 = 0;
  return args;
}

// InvokeDelegate's work, the delegate's words read through `words` (its +`at`
// the delegate, found once by the caller) or, null, by address.
inline void InvokeDelegateWith(lifted::Regs& ctx, uint32_t method, uint32_t function,
                               const memory::ObjectWords* words, uint32_t at) {
  ctx.ctr.u64 = method;
  const uint32_t delegate = ctx.r3.u32;
  lifted::Args args = DelegateArgs(ctx);
  if (method == kMemberDelegateInvoke) {
    const MemberDelegateCall call =
        words ? MemberDelegateInvokeCall(*words, at) : MemberDelegateInvokeCall(delegate);
    args.r[0] = call.r3;
    args.r[6] = call.function;
    args.r[7] = call.object;
  } else {
    args.r[0] = words ? DelegateInvokeObject(*words, at) : DelegateInvokeObject(delegate);
    args.r[6] = ctx.r9.u64;
    args.r[7] = ctx.r10.u64;
  }
  ctx.Apply(CallKnown(function, args));
}

}  // namespace detail

// The thunk `method` on ctx (r3 = the delegate), its function `function`
// (the delegate's +8, read by the caller) called.
inline void InvokeDelegate(lifted::Regs& ctx, uint32_t method, uint32_t function) {
  detail::InvokeDelegateWith(ctx, method, function, nullptr, 0);
}

// The same with the delegate's words found once by the caller (`words`, the
// delegate at their +`at`: 12 bytes for kDelegateInvoke, 16 for
// kMemberDelegateInvoke): each word read where it was, from that one lookup
// (a delegate in a host owner had each word go through its handle).
inline void InvokeDelegate(lifted::Regs& ctx, uint32_t method, uint32_t function,
                           const memory::ObjectWords& words, uint32_t at) {
  detail::InvokeDelegateWith(ctx, method, function, &words, at);
}

// The plain delegate's thunk (kDelegateInvoke) on ctx (r3 = the delegate),
// its function `function` (the delegate's +8, read by the caller) called,
// the delegate a copy in host memory (HostDelegate): its object read from
// there.
inline void InvokeHostDelegate(lifted::Regs& ctx, uint32_t function,
                               const schema::AppDelegateData& delegate) {
  ctx.ctr.u64 = kDelegateInvoke;
  lifted::Args args = detail::DelegateArgs(ctx);
  args.r[0] = DelegateInvokeObject(delegate);
  args.r[6] = ctx.r9.u64;
  args.r[7] = ctx.r10.u64;
  ctx.Apply(CallKnown(function, args));
}

// The delegate's bytes the thunk `method` reads (+4 and +8, and the member
// delegate's +12).
inline uint32_t DelegateBytes(uint32_t method) {
  return method == kMemberDelegateInvoke ? 16 : 12;
}

// lifted::CallFromContext(ctx, address), the thunks done as above and the
// known entries called directly.
inline void CallFromContextThroughDelegates(lifted::Regs& ctx, uint32_t address) {
  if (IsDelegateInvoke(address)) {
    if (address == kDelegateInvoke) {
      if (const schema::AppDelegateData* host = HostDelegate(ctx.r3.u32)) {
        InvokeHostDelegate(ctx, host->function, *host);
        return;
      }
    }
    // The delegate found once for its function (+8, read first, as before)
    // and the thunk's words.
    const memory::ObjectWords delegate(ctx.r3.u32, DelegateBytes(address));
    InvokeDelegate(ctx, address, delegate.U32(8), delegate, 0);
    return;
  }
  ctx.ctr.u64 = address;
  if (lifted::TryDirect(ctx, address)) {
    return;
  }
  ctx.Apply(CallKnown(address, ctx.ToArgs()));
}

}  // namespace framework
