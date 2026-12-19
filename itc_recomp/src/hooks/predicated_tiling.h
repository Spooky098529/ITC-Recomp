// Predicated tiling's adapters' register steps (src/hooks/predicated_tiling.cpp),
// shared with the entries in src/hooks/predicated_tiling.cpp and the harness
// (src/harnesses/predicated_tiling.cpp).

#pragma once

#include "guest.h"
#include "hooks/native_entry.h"

#include "graphics/predicated_tiling.h"

namespace hooks {

// The worker threads' guest calls through `ctx` (the kernel's imports).
graphics::predicated_tiling::WorkerCalls PredicatedTilingWorkerCalls(lifted::Regs& ctx);

// Device::CreateWorkers (sub_822B6D70) without the flag: r3 as the original's.
void NativeCreateWorkers(lifted::Regs& ctx);

// The worker thread's guest calls through `ctx`.
graphics::predicated_tiling::WorkerLoopCalls PredicatedTilingWorkerLoopCalls(lifted::Regs& ctx);

// Device::WorkerThread (sub_822B69A8) without the flag: r3 as the original's.
void NativeWorkerThread(lifted::Regs& ctx);

}  // namespace hooks
