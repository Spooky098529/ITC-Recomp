// What src/frame_pacing/per_frame_logic.cpp's entries do, for callers that
// reach them without a call by address.
#pragma once

#include "lifted/regs.h"

namespace frame_pacing {

// UiMovie::Update's entry (sub_8211D2F8: r3 = the movie, r4 = 0 to advance,
// else draw only) on the caller's registers: the frame pacing's replay and
// track bookkeeping around the update, r3 and f1 left as the entry leaves
// them. For UiMovie::Run (sub_8211E1B8), a jump to it: its registers are
// the update's (lr kept), and nothing of them but r3 and f1 is read after.
void UiMovieUpdate(lifted::Regs& ctx);

}  // namespace frame_pacing
