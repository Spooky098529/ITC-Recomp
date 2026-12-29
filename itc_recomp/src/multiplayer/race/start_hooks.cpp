// sub_82269018's entry in the dispatch table: the lobby's page 18 calls it.

#include "hooks/native_entry.h"
#include "multiplayer/race/start.h"

namespace {

uint64_t CallGuest(void* user, uint32_t function, const uint64_t args[8], const double* f1,
                   uint32_t r1, uint32_t lr) {
  lifted::Regs& ctx = *static_cast<lifted::Regs*>(user);
  const uint64_t stack = ctx.r1.u64;
  ctx.r1.u64 = r1;
  lifted::Temp* const registers[8] = {&ctx.r3, &ctx.r4, &ctx.r5, &ctx.r6,
                                      &ctx.r7, &ctx.r8, &ctx.r9, &ctx.r10};
  for (int i = 0; i < 8; i++) {
    registers[i]->u64 = args[i];
  }
  if (f1 != nullptr) {
    ctx.f1.f64 = *f1;
  }
  ctx.lr = lr;
  lifted::CallFromContext(ctx, function);
  ctx.r1.u64 = stack;
  ctx.fpscr.disableFlushMode();
  return ctx.r3.u64;
}

}  // namespace

ITC_NATIVE_ENTRY_ALWAYS(82269018) {
  ctx.fpscr.disableFlushMode();
  multiplayer::race::SetUp(ctx.r1.u32, {&ctx, &CallGuest});
}
