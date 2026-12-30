// The battle menu's entries (battle_menu.h): its machine's handlers, which
// the type 12 mode's dispatcher calls by address. Messages 39 and 40
// (sub_82263058 and sub_82263068, shared with screen 9) stay lifted.

#include "base/flags.h"
#include "hooks/native_entry.h"
#include "lifted/entries.h"
#include "multiplayer/screens/battle_menu.h"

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
    if (function == 0x8217FCB0) {
      // GarageStage::MakeModel: the table has only its lifted original.
      lifted::Enter(ctx, lifted::entry::e8217FCB0);
    } else {
      lifted::CallFromContext(ctx, function);
    }
    ctx.fpscr.disableFlushMode();
    return ctx.r3.u64;
  }
  lifted::Regs regs;
};

}  // namespace

namespace battle_menu = multiplayer::battle_menu;

// The handlers answer nothing: r3 stays as it came.
ITC_NATIVE_ENTRY_ALWAYS(82265C58) { battle_menu::Open(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82265CA8) {
  GuestCalls guest(ctx);
  battle_menu::Unload(ctx.r1.u32, guest.calls());
}
ITC_NATIVE_ENTRY_ALWAYS(82265CE8) { battle_menu::Unloaded(ctx.r3.u32, ctx.r4.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82267A48) {
  GuestCalls guest(ctx);
  battle_menu::Update(ctx.r3.u32, ctx.r1.u32, guest.calls());
}
ITC_NATIVE_ENTRY_ALWAYS(82267CD0) {
  GuestCalls guest(ctx);
  battle_menu::Start(ctx.r3.u32, ctx.r1.u32, guest.calls());
}
ITC_NATIVE_ENTRY_ALWAYS(82267EA0) {
  GuestCalls guest(ctx);
  battle_menu::DialogClosed(ctx.r3.u32, ctx.r1.u32, guest.calls());
}
ITC_NATIVE_ENTRY_ALWAYS(82268720) {
  GuestCalls guest(ctx);
  battle_menu::Draw(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32, guest.calls());
}
