// The graphics library's predicated tiling
// (docs/functions/predicated-tiling.md): see predicated_tiling.h.

#include "graphics/predicated_tiling.h"

#include "guest.h"

#include "base/log.h"
#include "schema/command_buffer.h"
#include "schema/device_state.h"
#include "schema/predicated_tiling.h"

#include <mutex>

namespace graphics::predicated_tiling {

namespace {

// Ends the segment when the write position has passed its soft end, as
// every packet writer does before writing.
void EndSegmentIfFull(uint32_t device,
                      const std::function<void(uint32_t)>& end_segment) {
  const schema::Device d(device);
  if (d.write_position() > d.soft_end()) {
    end_segment(device);
  }
}

// A notification event's header written in place: type 0, not signaled, its
// wait list empty (pointing at itself).
void EventHeader(uint32_t event) {
  guest::StoreU8(event, 0);
  guest::StoreU32(event + 4, 0);
  guest::StoreU32(event + 8, event + 8);
  guest::StoreU32(event + 12, event + 8);
}

}  // namespace

uint32_t CreateWorkers(uint32_t device, const WorkerCalls& calls) {
  ITC_NATIVE_RUNNING("sub_822B6D70 Device::CreateWorkers");
  const schema::Device d(device);
  if (d.options() & 0x100) {
    return 1;
  }
  const uint32_t state = d.worker_lock_address();  // the shared state (+10812)
  d.set_worker_ring(d.ring());
  d.set_worker_ring_mask(d.ring_mask());
  d.set_worker_lock2(0);
  d.set_worker_c0000000(0xC0000000u);
  d.set_worker_l2_area(kL2Area);
  EventHeader(d.worker_event_address());
  uint32_t slices = 0;
  for (uint32_t cpu = 0; cpu < 6; cpu++) {
    if (!(d.options() & (0x01000000u << cpu))) {
      continue;
    }
    // The CPU's 56-byte block (no type of its own: the measure meets it as
    // the device; see the schema file's header).
    const uint32_t block = d.workers_address() + kWorkerBytes * cpu;
    const uint32_t signal = kWorkerSignals + 128 * cpu;
    d.set_last_worker_cpu(cpu);
    guest::StoreU32(block + 4, cpu);
    guest::StoreU32(block, state);
    guest::StoreU32(block + 16, d.worker_l2_area() + slices);
    slices += kWorkerSlice;
    guest::StoreU32(block + 24, (signal + 0x41000000u) | 2);
    guest::StoreU32(block + 28, signal);
    guest::StoreU32(block + 8, guest::LoadU32(block + 16));
    guest::StoreU32(block + 20, d.worker_l2_area() + slices);
    EndSegmentIfFull(device, calls.end_segment);
    EventHeader(block + 32);
    const uint32_t made = calls.create_thread(block + 48, kWorkerSlice, block + 52, 0,
                                              kWorkerThread, block, 0x80u | ((1u << cpu) << 24));
    if (int32_t(made) < 0) {
      return 0;
    }
    calls.set_priority(guest::LoadU32(block + 48), 17);
  }
  return 1;
}

namespace {

// The device's lock (+13548): only the workers take it.
std::mutex g_device_lock;

}  // namespace

uint32_t WorkerThread(uint32_t block, uint32_t timeout,
                      const WorkerLoopCalls& calls) {
  ITC_NATIVE_RUNNING("sub_822B69A8 Device::WorkerThread");
  const uint32_t event = block + 32;
  for (;;) {
    const uint32_t state = guest::LoadU32(block);
    guest::StoreU32(timeout, 0xFFFFFFFFu);
    guest::StoreU32(timeout + 4, uint32_t(int32_t(-300000)));
    const uint32_t wait_timeout =
        guest::LoadU32(block + 4) == schema::TilingWorkerState(state).last_worker_cpu()
            ? timeout
            : 0;
    while (calls.wait(event, 3, 1, 0, wait_timeout) == 258) {
      const uint32_t device = guest::LoadU32(guest::LoadU32(kVdGlobalDeviceImport));
      std::lock_guard lock(g_device_lock);
      if (schema::Device(device).flags2() & 0x4) {
        calls.present(device);
      }
    }
    const uint32_t r3 = calls.reset_event(event);
    if (schema::TilingWorkerState(state).ring() == 0) {
      return r3;
    }
    calls.job(block);
  }
}

}  // namespace graphics::predicated_tiling
