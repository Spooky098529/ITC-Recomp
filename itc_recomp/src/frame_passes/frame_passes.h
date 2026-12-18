// The frame passes object as plain C++ (B7 in docs/rexglue-removal.md; the
// functions are in docs/functions/frame-passes.md, the fields in
// docs/known-data.md, "frame passes" and "work memory"): the 44-byte object
// the framework keeps at its +108 (vtable 0x82000F20), whose tick handlers
// record the frame's shared pass chunks every pass and flip the graphics
// library's work memory. They record into guest command lists that the
// renderer replays, so they work on guest memory with the originals' loads
// and stores. Their guest calls (the render queue's Add, the scene's and the
// interface's getters) are the adapter's (src/hooks/frame_passes.cpp). Each
// recorder declines (nothing done) where the original's command list calls
// would print a message (the list without room, a chunk open): the original
// runs then.

#pragma once

#include "base/function_ref.h"

#include <cstdint>
#include <functional>
#include <optional>

namespace draws::frame {
class Chain;
}

namespace frame_passes {

// sub_82589A78 WorkMem::Flip: the work memory's current buffer
// [0x8296B780] ^= 1, then the new one's (i) [0x8296B784 + 4i], headers used
// [0x8296B798 + 4i] and bytes used [0x8296B7A0 + 4i] = 0.
void WorkMemFlip();
// sub_82096218 FramePasses::FlipWorkMem (slot 2, tick handler 20): a tail
// call to WorkMem::Flip.
void FlipWorkMem();

// sub_82096350: a delegate's target, the object's vtable slot 2 (a tail
// call): the target.
uint32_t DelegateSlot2Target(uint32_t object);

// sub_82096360 FramePasses::RecordConstants (slot 5): on `list`, command 7
// with vertex constant c86 (0x00015601) from the 16 bytes at 0x8265ED20,
// command 7 with pixel constant c76 (0x01014C01) from 0x8265ED30. Returns
// the last slot (the original's r3); nullopt where the list hasn't room for
// the 4 slots.
std::optional<uint32_t> RecordConstants(uint32_t list);

// sub_82096030 FramePasses::RecordSamplers (slot 6): on `list`, command 2
// with samplers 0-3's address U and V = 2, command 2 with their min and mag
// filters = 0 and mip filter = 2, command 1 with render state 324 = 0 (24
// slots, the words the original doesn't write left as they were). Returns
// the last slot (the original's r3); nullopt where the list hasn't room.
std::optional<uint32_t> RecordSamplers(uint32_t list);

// The same two as ops of a pass list of ours (draws/frame/frame.h): what
// Record's chains take since step 5 of the shader rework
// (docs/shader-rework-step5-frame.md). The two above stay for FramePasses'
// vtable slots 5 and 6, which nothing calls but the original Record.
void RecordConstantsInto(draws::frame::Chain& chain);
void RecordSamplersInto(draws::frame::Chain& chain);

// RecordPrimitiveReset's frame (its r1 less this, below its caller's).
constexpr uint32_t kRecordPrimitiveResetFrame = 128;

// sub_82589990 FramePasses::RecordPrimitiveReset: render state 328 = 1
// (primitive reset on) and 332 = 0xFFFF (its index), the original's chunk
// on the list at [0x8296B918], now a pass list of ours (draws/frame/frame.h)
// whose marker chunk is recorded there instead. Returns the chunk, which the
// adapter hands to the render queue at [0x8296B91C] (its slot 4, bucket 0,
// f1 = 0.0); nullopt, with nothing done, where a chunk is open or the list
// hasn't room.
std::optional<uint32_t> RecordPrimitiveReset();

// sub_82094B10 Job::Wait: when the job's byte +18 is set (posted,
// probably), `wait(object)` with the object at its +20 (the original calls
// that object's slot 1 with r4 = the job: the pool's wait, probably), then
// +18 = 0. Whether it waited.
bool JobWait(uint32_t job, const std::function<void(uint32_t object)>& wait);

// Boot's frame (its r1 less this, below its caller's).
constexpr uint32_t kBootFrame = 112;

// FramePasses::Boot's guest calls, made by the adapter from its frame.
struct BootCalls {
  // The interface's slot 2 (the renderer), that one's slot 3 (the video
  // output), with the original's return addresses.
  std::function<uint32_t(uint32_t interface)> video_output;
  // PostEffects::InitBoot with r3 = `device`.
  std::function<void(uint32_t device)> init_boot;
};

// sub_820962B8 FramePasses::Boot (slot 0, the boot job): the +4
// interface's video output, its device locked (VideoOutput::LockDevice,
// into the frame's +80), PostEffects::InitBoot with the device, the device
// unlocked with the frame's word. Returns the video output (r3 as the
// native UnlockDevice leaves it).
uint32_t Boot(uint32_t passes, uint32_t frame, const BootCalls& calls);

// The constructor's frame (its r1 less this, below its caller's).
constexpr uint32_t kConstructFrame = 224;

// FramePasses::FramePasses's guest calls, made by the adapter from its
// frame.
struct ConstructCalls {
  // The interface's slot 1 (the first worker pool), that pool's slot 1
  // with r4 = `job`, r5 = 1 (the post, probably).
  std::function<void(uint32_t interface, uint32_t job)> post;
  // Job::Wait on `job` (through --find_menu_selection's wrap).
  std::function<void(uint32_t job)> wait;
  // The run loop's slot at `offset` (8 AddTickHandler, 4 AddListener) with
  // r4 = `key`, r5 = `delegate`, returning to `lr`.
  std::function<void(uint32_t loop, uint32_t offset, uint32_t key, uint32_t delegate, uint32_t lr)>
      add;
};

// sub_82098630 FramePasses::FramePasses: `passes` (44 bytes), `block` (+0
// the run loop, +4 the framework's +52 interface), its frame at `frame`;
// `stack_word` the word the original reads from its own frame at +164,
// never set there (the boot job's +20). The vtable, the interface, the boot
// job (posted and waited for), then tick handlers 3 and 20 and the listener
// for event 8, each a member delegate built in the frame as the original
// builds them (+80 the key, +88, +104 and +120 the delegates). Returns
// `passes`.
uint32_t Construct(uint32_t passes, uint32_t block, uint32_t frame,
                   uint32_t stack_word, const ConstructCalls& calls);

// Record's frame (its r1 less this, below its caller's).
constexpr uint32_t kRecordFrame = 320;

// FramePasses::Record's guest calls, made by the adapter from its frame.
struct RecordCalls {
  // (Callables by reference, base::FunctionRef: Record runs them before it
  // returns, and the adapter's lambdas outlive it.)
  // `object`'s vtable slot at `byte` (r3 = the object), returning to `lr`;
  // its r3.
  base::FunctionRef<uint32_t(uint32_t object, uint32_t byte, uint32_t lr)> vcall;
  // The render queue's slot 4 (r3 = `queue`, r4 = `chunk`, r5 = `bucket`,
  // f1 = 0.0), returning to `lr`.
  base::FunctionRef<void(uint32_t queue, uint32_t chunk, uint32_t bucket, uint32_t lr)> add;
  // SceneTarget::RecordPasses (r3 = [0x8266D08C], r4 = `list`, r5 to r7 150,
  // 602, 121), returning to 0x82098620.
  base::FunctionRef<void(uint32_t list)> record_passes;
  // FramePasses::RecordPrimitiveReset, returning to 0x82098624.
  base::FunctionRef<void()> primitive_reset;
};

// sub_82096418 FramePasses::Record (slot 1, tick handler 3): r3 = it, its
// frame at `frame`. The +4 interface's slot 3 (the scene), the scene's
// slots 1 (its command list) and 2 (its render queue); the render queue's
// sort keys [0x8296B90C] = 168, [0x8296B900] = 270, [0x8296B908] = 163;
// the frame's pass chains (record.h: where the original recorded 18 chunks
// in one chunk of the list, 17 pass lists of ours, each with a marker chunk
// on the list; the first, never handed on, isn't made); 58 render queue
// adds of the markers; the scene target's passes and the primitive reset.
// False (nothing done but the three getters: the program stops then) where
// a chunk is open, the list hasn't room for the 17 markers, or this's slots
// 5 and 6 aren't RecordConstants and RecordSamplers.
bool Record(uint32_t passes, uint32_t frame, const RecordCalls& calls);

}  // namespace frame_passes
