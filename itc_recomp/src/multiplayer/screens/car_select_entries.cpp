// The car select's entries (car_select.h): its commit page, called through
// the lifted page table, and its machine's last handler.

#include "base/flags.h"
#include "hooks/native_entry.h"
#include "lifted/entries.h"
#include "multiplayer/screens/car_select.h"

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

// The handlers answer nothing: r3 stays as it came.
ITC_NATIVE_ENTRY_ALWAYS(82272B80) {
  GuestCalls guest(ctx);
  multiplayer::car_select::Commit(ctx.r3.u32, ctx.r1.u32, guest.calls());
}
ITC_NATIVE_ENTRY_ALWAYS(822726C8) {
  multiplayer::car_select::Unloaded(ctx.r3.u32, ctx.r4.u32);
}
