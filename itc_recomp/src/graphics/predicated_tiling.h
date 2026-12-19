// The graphics library's predicated tiling (docs/functions/predicated-tiling.md):
// the menus' 3D views recorded once and replayed per tile. Plain C++ over
// the device in guest memory, which the recompiled tiling's start and end
// (Device::BeginTiling, Device::EndTiling) share; the adapters are in
// src/hooks/predicated_tiling.cpp (--native_predicated_tiling).
//
// Our renderer draws the tiles from the render command replay and the
// device's register shadow, not from packets, and no GPU runs the command
// buffer (nothing is kicked since docs/archived_docs/pc-renderer.md's step 3), so the
// end's callback never wakes the library's worker. So, by the graphics rule (the user's, 2026-10-24;
// as the device state's and the command buffer's): the device fields, the
// chains the segment flow and the draws append to, the tiling's limit +12960
// the segment flow reads and the kicks are kept; the packets nothing reads
// (SET_BIN_MASK) and the segment chain's header (read only by the worker's
// job, which never runs) are left out.

#pragma once

#include <cstdint>
#include <functional>


namespace graphics::predicated_tiling {

// The segment's end (sub_8229EF48) through `ctx`.
using EndSegment = std::function<void(uint32_t device)>;

// --- The library's worker threads ---
//
// One a CPU, made at Device::Init; each waits on its event for the tiling's
// callback (sub_822B6A78, which our kick skips), the one on the CPU at +11208
// with a 30 ms timeout. Their threads, events and waits go through the
// kernel's imports as the original's (the user's call for XAudio's,
// 2026-10-29: host objects once every user is native).

constexpr uint32_t kWorkerBytes = 56;  // a CPU's block (device +11212 + 56 x CPU)
constexpr uint32_t kWorkerThread = 0x822B69A8;
constexpr uint32_t kL2Area = 0x7F100000;    // the L2-locked area the workers' slices are in
constexpr uint32_t kWorkerSlice = 0x8000;
constexpr uint32_t kWorkerSignals = 0x7F000000;  // 128 bytes a CPU

struct WorkerCalls {
  EndSegment end_segment;
  // ExCreateThread(handle out, stack size, id out, XAPI start-up, entry,
  // parameter, flags): its r3.
  std::function<uint32_t(uint32_t handle, uint32_t stack, uint32_t id, uint32_t startup,
                         uint32_t entry, uint32_t parameter, uint32_t flags)>
      create_thread;
  // KeSetBasePriorityThread(thread, priority).
  std::function<void(uint32_t thread, uint32_t priority)> set_priority;
};

// Device::CreateWorkers (sub_822B6D70): nothing with +20440 bit 8. Else the
// shared state at +10812: +10816 and +10824 from the primary ring's +13496
// and +13500, +10872 0, +10904 0xC0000000, +10920 kL2Area, a notification
// event's header at +10876 (type 0, not signaled, its wait list empty);
// then for each CPU 0-5 with its bit (0x01000000 << CPU) in +20440: +11208
// the CPU, its block at +11212 + 56 x CPU (+0 the shared state, +4 the CPU,
// +16 and +8 its 32 KB slice of the L2 area (a slice for each worker made
// before it), +20 the slice's end, +24 0xC0000002 + 128 x CPU, +28
// kWorkerSignals + 128 x CPU, +32 its event's header, as the shared one's),
// the segment ended when past its soft end, ExCreateThread (+48 the
// handle, a 32 KB stack, +52 the id, kWorkerThread with the block, on the
// CPU: flags 0x80 | the CPU's bit << 24) and KeSetBasePriorityThread(17).
// The original's EVENT_WRITE_SHD for each (event 3, writing the block's +8
// with +12's low bits to +24's address, which only WaitForWorkers
// sub_822B64A0 reads, never run) isn't written: the graphics rule. Returns
// 1, or 0 when a thread wasn't made (ExCreateThread's r3 negative).
uint32_t CreateWorkers(uint32_t device, const WorkerCalls& calls);

constexpr uint32_t kVdGlobalDeviceImport = 0x820007B0;  // [[it]]: the device

struct WorkerLoopCalls {
  // KeWaitForSingleObject(object, reason, mode, alertable, timeout address
  // or 0): its r3 (258 on a timeout).
  std::function<uint32_t(uint32_t object, uint32_t reason, uint32_t mode, uint32_t alertable,
                         uint32_t timeout)>
      wait;
  // KeResetEvent(event): its r3.
  std::function<uint32_t(uint32_t event)> reset_event;
  // The worker's job (sub_822B6780, its entry in src/hooks/predicated_tiling.cpp).
  std::function<void(uint32_t block)> job;
  // The present callback (sub_822A0718) and Device::Swap's present
  // (sub_822A08A0, overridden) with the header at +13444: the last frame
  // shown again.
  std::function<void(uint32_t device)> present;
};

// Device::WorkerThread (sub_822B69A8), r3 its block (CreateWorkers'):
// waits on its event (block +32; reason 3, mode 1, not alertable; a 30 ms
// timeout, -300,000 as 8 bytes written at `timeout`, only for the worker of the CPU at the
// shared state's +396, +11208). On a timeout: under the device's lock (the
// original's critical section at [VdGlobalDevice] +13548, which no other
// code takes after Device::Init makes it: a host std::mutex, the user's call
// for Edram::Alloc's lock, 2026-10-24), when +10810 bit 2 is set (no code
// sets it) the present; then the wait again. Woken: KeResetEvent; the
// shared state's +4 (+10816) 0 ends the thread, else the job and the wait
// again. Returns the last KeResetEvent's r3 (the original's r3 at its end).
uint32_t WorkerThread(uint32_t block, uint32_t timeout,
                      const WorkerLoopCalls& calls);

}  // namespace graphics::predicated_tiling
