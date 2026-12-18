// The frame passes object (frame_passes.h, docs/functions/frame-passes.md):
// step for step as the recompiled functions, the command list as plain C++
// (src/command_list/), the guest calls through the adapter.

#include "frame_passes/frame_passes.h"

#include "guest.h"

#include "base/log.h"
#include "command_list/command_list.h"
#include "draws/frame/frame.h"
#include "graphics/video_output.h"
#include "schema/command_list.h"
#include "schema/frame_passes.h"
#include "schema/morph_jobs.h"

namespace frame_passes {

namespace {

using G = schema::FramePassesGlobals;

void Store(uint32_t address, uint32_t value) {
  guest::StoreU32(address, value);
}

// Whether the list has room for `slots` more (a record inside a chunk
// already open: only the room).
bool Room(uint32_t list, uint64_t slots) {
  const schema::CommandList l(list);
  return uint64_t(l.used()) + slots < l.capacity();
}
uint32_t Slot(uint32_t list) { return command_list::AllocateSlots(list, 1); }
// The slots hold host-order words (command_list.h); Store above is for the
// guest's 360-order globals and frames.
// A slot with [a, b, c] (+12 left as it was).
uint32_t Slot3(uint32_t list, uint32_t a, uint32_t b, uint32_t c) {
  const uint32_t s = Slot(list);
  command_list::Store(s + 0, a);
  command_list::Store(s + 4, b);
  command_list::Store(s + 8, c);
  return s;
}
// A slot with [a, b] (+8, +12 left as they were).
uint32_t Slot2(uint32_t list, uint32_t a, uint32_t b) {
  const uint32_t s = Slot(list);
  command_list::Store(s + 0, a);
  command_list::Store(s + 4, b);
  return s;
}
// A slot with the 16 bytes at `from` (the original's two doubleword copies;
// a 360-order global, swapped into the host-order slot word by word).
uint32_t Slot16(uint32_t list, uint32_t from) {
  const uint32_t s = Slot(list);
  command_list::CopyFromGuest(s, from, 4);
  return s;
}

}  // namespace

void WorkMemFlip() {
  ITC_NATIVE_RUNNING("sub_82589A78 WorkMem::Flip");
  const uint32_t current = G::work_mem_current() ^ 1;
  G::set_work_mem_current(current);
  const uint32_t at = current << 2;
  Store(G::work_mem_bytes_used_address() + at, 0);
  Store(G::work_mem_headers_used_address() + at, 0);
  Store(G::work_mem_buffer_words_address() + at, 0);
}

void FlipWorkMem() {
  ITC_NATIVE_RUNNING("sub_82096218 FramePasses::FlipWorkMem");
  WorkMemFlip();
}

uint32_t DelegateSlot2Target(uint32_t object) {
  ITC_NATIVE_RUNNING("sub_82096350 Delegate slot 2 thunk");
  return schema::FramePassesDelegateObject(object).vtable().slot_2();
}

std::optional<uint32_t> RecordConstants(uint32_t list) {
  ITC_NATIVE_RUNNING("sub_82096360 FramePasses::RecordConstants");
  if (!Room(list, 4)) {
    return std::nullopt;
  }
  Slot3(list, 7, 1, 0x00015601u);  // vertex, float, c86, 1
  Slot16(list, G::vertex_c86_address());
  Slot3(list, 7, 1, 0x01014C01u);  // pixel, float, c76, 1
  return Slot16(list, G::pixel_c76_address());
}

std::optional<uint32_t> RecordSamplers(uint32_t list) {
  ITC_NATIVE_RUNNING("sub_82096030 FramePasses::RecordSamplers");
  if (!Room(list, 24)) {
    return std::nullopt;
  }
  // Samplers 0-3: address U (0) and V (4) = 2.
  Slot3(list, 2, 8, 0);
  for (uint32_t sampler = 0; sampler < 4; sampler++) {
    Slot3(list, sampler, 0, 2);
    Slot3(list, sampler, 4, 2);
  }
  // Their min (20) and mag (16) filters = 0, mip filter (24) = 2.
  Slot3(list, 2, 12, 0);
  for (uint32_t sampler = 0; sampler < 4; sampler++) {
    Slot3(list, sampler, 20, 0);
    Slot3(list, sampler, 16, 0);
    Slot3(list, sampler, 24, 2);
  }
  // Render state 324 = 0.
  Slot3(list, 1, 1, 0);
  return Slot2(list, 324, 0);
}

void RecordConstantsInto(draws::frame::Chain& chain) {
  // Vertex c86 and pixel c76, each from its 16 bytes (360 order).
  uint32_t words[4];
  for (uint32_t i = 0; i < 4; i++) {
    words[i] = guest::LoadU32(G::vertex_c86_address() + 4 * i);
  }
  chain.Constants(0, 1, 86, 1, words);
  for (uint32_t i = 0; i < 4; i++) {
    words[i] = guest::LoadU32(G::pixel_c76_address() + 4 * i);
  }
  chain.Constants(1, 1, 76, 1, words);
}

void RecordSamplersInto(draws::frame::Chain& chain) {
  // As RecordSamplers, in its order.
  for (uint32_t sampler = 0; sampler < 4; sampler++) {
    chain.SamplerState(sampler, 0, 2);
    chain.SamplerState(sampler, 4, 2);
  }
  for (uint32_t sampler = 0; sampler < 4; sampler++) {
    chain.SamplerState(sampler, 20, 0);
    chain.SamplerState(sampler, 16, 0);
    chain.SamplerState(sampler, 24, 2);
  }
  chain.RenderState(324, 0);
}

std::optional<uint32_t> RecordPrimitiveReset() {
  ITC_NATIVE_RUNNING("sub_82589990 FramePasses::RecordPrimitiveReset");
  const uint32_t list = G::command_list().address;
  if (!draws::frame::MarkersFit(list, 1)) {
    return std::nullopt;
  }
  draws::frame::Chain chain;
  chain.RenderState(328, 1);       // primitive reset enable
  chain.RenderState(332, 0xFFFF);  // the reset index
  return chain.Marker(list);
}

bool JobWait(uint32_t job, const std::function<void(uint32_t object)>& wait) {
  ITC_NATIVE_RUNNING("sub_82094B10 Job::Wait");
  const schema::WorkItem item(job);
  if (item.posted() == 0) {
    return false;
  }
  wait(item.waiter().address);
  item.set_posted(0);
  return true;
}

uint32_t Boot(uint32_t passes, uint32_t frame, const BootCalls& calls) {
  ITC_NATIVE_RUNNING("sub_820962B8 FramePasses::Boot");
  namespace vo = graphics::video_output;
  const uint32_t video_output =
      calls.video_output(schema::FramePasses(passes).services().address);
  const uint32_t device = vo::LockDevice(video_output);
  const uint32_t local = frame + 80;
  Store(local, device);
  calls.init_boot(device);
  vo::UnlockDevice(video_output, local);
  return video_output;
}

uint32_t Construct(uint32_t passes, uint32_t block, uint32_t frame,
                   uint32_t stack_word, const ConstructCalls& calls) {
  ITC_NATIVE_RUNNING("sub_82098630 FramePasses::FramePasses");
  constexpr uint32_t kDelegateVtable = 0x82002850;
  constexpr uint32_t kFunctorBase = 0x82000ABC;
  const schema::FramePasses p(passes);
  const schema::FramePassesBlock b(block);
  const uint32_t job = p.job_vtable_address();
  p.set_vtable(schema::FramePasses::kVtable);
  const uint32_t interface = b.services().address;
  p.set_services(interface);
  // The job, as the original leaves it (its +4 0x82000AB4, then the job's
  // vtable 0x82002908; the fields stored twice once).
  p.set_job_vtable(0x820066DC);
  p.set_job_interface(0x82002908);
  p.set_job_worker_value(0);
  p.set_job_state(0);
  p.set_job_skip(0);
  p.set_job_post_arg(1);
  p.set_job_posted(0);
  p.set_job_waiter(stack_word);
  p.set_job_delegate_vtable(kDelegateVtable);
  p.set_job_delegate_object(passes);
  p.set_job_delegate_target(0x82096330);  // slot 0, FramePasses::Boot
  calls.post(p.services().address, job);
  calls.wait(job);

  const uint32_t key = frame + 80;
  // Tick handler 3: slot 1 (FramePasses::Record) through sub_82096340.
  Store(frame + 92, passes);
  Store(frame + 88, kDelegateVtable);
  Store(frame + 96, 0x82096340);
  Store(key, 3);
  calls.add(b.run_loop().address, 8, key, frame + 88, 0x82098750);
  // Tick handler 20: slot 2 (FramePasses::FlipWorkMem) through sub_82096350;
  // the first delegate destroyed.
  Store(frame + 104, kDelegateVtable);
  Store(frame + 108, passes);
  Store(frame + 88, kFunctorBase);
  Store(frame + 112, 0x82096350);
  Store(key, 20);
  calls.add(b.run_loop().address, 8, key, frame + 104, 0x82098794);
  // The listener for event 8: slot 3 (FramePasses::OnEvent) through
  // sub_82096320; the second delegate destroyed (the third isn't).
  Store(frame + 104, kFunctorBase);
  Store(frame + 124, passes);
  Store(frame + 120, kDelegateVtable);
  Store(frame + 128, 0x82096320);
  Store(key, 8);
  calls.add(b.run_loop().address, 4, key, frame + 120, 0x820987D8);
  return passes;
}

}  // namespace frame_passes
