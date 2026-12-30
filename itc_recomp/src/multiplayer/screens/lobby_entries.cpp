// The dispatch table's entries of the battle's session screen and its join
// question.

#include "hooks/native_entry.h"
#include "multiplayer/screens/lobby.h"

// Both: r3 the machine, r4 the mode's dispatcher; nothing reads their answer.
ITC_NATIVE_ENTRY_ALWAYS(822702C0) {
  multiplayer::screens::SessionScreenDraw(ctx.r3.u32, ctx.r4.u32, ctx.ToArgs());
}
ITC_NATIVE_ENTRY_ALWAYS(82277928) {
  multiplayer::screens::JoinDialogShowRecord();
  multiplayer::screens::JoinDialogDraw(ctx.r3.u32, ctx.r4.u32, ctx.ToArgs());
}
