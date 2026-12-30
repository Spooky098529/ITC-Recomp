// The leaderboard's entries (leaderboard.h): its machine's handlers, which the
// type 12 mode's dispatcher calls by address. Messages 39 and 40
// (sub_822609D0 and sub_822609E0) stay: nothing reads their answer here.

#include "hooks/native_entry.h"
#include "multiplayer/screens/leaderboard.h"

namespace {

// The game's functions through the dispatch table, from the caller's
// registers.
struct GuestCalls {
  explicit GuestCalls(const lifted::Regs& ctx) : regs(ctx) {}
  network_mode::Calls calls() { return {this, &GuestCalls::Call}; }
  static uint64_t Call(void* user, uint32_t function, const uint64_t args[8], const double* f1,
                       uint32_t r1, uint32_t lr) {
    lifted::Regs ctx = static_cast<GuestCalls*>(user)->regs;
    ctx.r1.u64 = r1;
    ctx.r3.u64 = args[0];
    ctx.r4.u64 = args[1];
    ctx.r5.u64 = args[2];
    ctx.r6.u64 = args[3];
    ctx.r7.u64 = args[4];
    ctx.r8.u64 = args[5];
    ctx.r9.u64 = args[6];
    ctx.r10.u64 = args[7];
    if (f1 != nullptr) {
      ctx.f1.f64 = *f1;
    }
    if (lr != 0) {
      ctx.lr = lr;
    }
    lifted::CallFromContext(ctx, function);
    ctx.fpscr.disableFlushMode();
    return ctx.r3.u64;
  }
  lifted::Regs regs;
};

}  // namespace

namespace leaderboard = multiplayer::leaderboard;

// The handlers answer nothing: r3 stays as it came.
ITC_NATIVE_ENTRY_ALWAYS(822609F0) { leaderboard::Resume(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82261250) { leaderboard::Open(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(822612A0) {
  GuestCalls guest(ctx);
  leaderboard::Unload(ctx.r1.u32, guest.calls());
}
ITC_NATIVE_ENTRY_ALWAYS(822612E0) { leaderboard::Unloaded(ctx.r3.u32, ctx.r4.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82261CE8) {
  GuestCalls guest(ctx);
  leaderboard::Start(ctx.r3.u32, ctx.r1.u32, guest.calls());
}
ITC_NATIVE_ENTRY_ALWAYS(82261E38) { leaderboard::DialogClosed(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82262E10) {
  GuestCalls guest(ctx);
  leaderboard::Draw(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32, guest.calls());
}
ITC_NATIVE_ENTRY_ALWAYS(82262F20) {
  GuestCalls guest(ctx);
  leaderboard::Update(ctx.r1.u32, guest.calls());
}
