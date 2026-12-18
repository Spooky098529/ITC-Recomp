// The render queue's methods (docs/functions/device-shaders.md): see
// render_queue.h.

#include "graphics/render_queue.h"
#include "debug/render_phases.h"

#include "guest.h"
#include "schema/device_shaders.h"
#include "schema/model_animation.h"

#include "base/log.h"
#include "graphics/device_shaders.h"
#include "graphics/resources.h"
#include "draws/draws.h"
#include "render/state.h"
#include "models/texture_provider.h"

#include <bit>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace graphics::render_queue {

namespace {

using G = schema::DeviceShadersGlobals;
using schema::PassList;
using schema::PtrVector;
using schema::PtrVectorSlot;
using schema::RenderQueueEntry;
using schema::RenderQueueState;

constexpr uint32_t kOperatorDelete = 0x825A70E8;       // sub_825A70E8
constexpr uint32_t kOperatorDeleteArray = 0x825A71C0;  // sub_825A71C0
constexpr uint32_t kRecordingSlot = 28;  // slot 7
constexpr uint32_t kRecordingFunction = 0x8258E5F8;

RenderQueueState State(uint32_t queue) {
  return schema::RenderQueue(queue).state();
}

// A frame of `bytes` below `sp`, with its back chain.
uint32_t Frame(uint32_t sp, uint32_t bytes) {
  const uint32_t frame = sp - bytes;
  guest::StoreU32(frame, sp);
  return frame;
}

// The queue's slot at `slot` (bytes into its vtable) with r3 = the queue:
// its plain C++ when it's the queue's own `function`, else a guest call.
uint32_t QueueSlot(uint32_t queue, uint32_t slot, uint32_t function,
                   uint32_t (*own)(uint32_t), uint32_t frame, uint32_t return_address,
                   const GuestCall& call) {
  const uint32_t target =
      guest::LoadU32(schema::RenderQueue(queue).vtable().address + slot);
  if (target == function) {
    return own(queue);
  }
  return uint32_t(call(target, frame, return_address, 1, queue, 0, 0).r3);
}

}  // namespace

void Flip(uint32_t queue) {
  ITC_NATIVE_RUNNING("sub_8258E5E0 RenderQueue::Flip");
  const RenderQueueState state = State(queue);
  state.set_replay_index(state.replay_index() == 0 ? 1 : 0);
}

uint32_t Recording(uint32_t queue) {
  ITC_NATIVE_RUNNING("sub_8258E5F8 RenderQueue::Recording");
  const uint32_t index = State(queue).replay_index() == 0 ? 1 : 0;
  const schema::RenderQueue q(queue);
  return (index != 0 ? q.list_0() : q.list_1()).address;
}

uint32_t Replaying(uint32_t queue) {
  ITC_NATIVE_RUNNING("sub_8258E618 RenderQueue::Replaying");
  const uint32_t index = State(queue).replay_index();
  const schema::RenderQueue q(queue);
  return (index != 0 ? q.list_0() : q.list_1()).address;
}

float Sequence(uint32_t entry) {
  ITC_NATIVE_RUNNING("sub_8258E5C0 QueueEntry::Sequence");
  return RenderQueueEntry(entry).sequence();
}

uint32_t ClearRecording(uint32_t queue, uint32_t sp, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8258ED78 RenderQueue::ClearRecording");
  // No guest frame (E5 step 6): the original's 96 bytes held only the back
  // chain; its guest calls are made from `sp`.
  const uint32_t list = QueueSlot(queue, kRecordingSlot, kRecordingFunction, Recording,
                                  sp, 0x8258ED9C, call);
  draws::ClearPlaces(queue);
  // lfs, then stfs: the float through a double, as the original.
  const double zero = G::zero();
  State(queue).set_sequence(float(zero));
  return list;
}

uint32_t PassListDestroy(uint32_t list, uint32_t flags, uint32_t sp, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_82590C48 PassList::~PassList");
  const uint32_t frame = Frame(sp, 112);
  const PassList l(list);
  // The items' word read before the vtable's store, as the original.
  const uint32_t items = l.items_bits();
  l.set_vtable(PassList::kVtable);
  call(kOperatorDeleteArray, frame, 0x82590C78, 1, items, 0, 0);
  call(kOperatorDeleteArray, frame, 0x82590C80, 1, l.buckets_bits(), 0, 0);
  if ((flags & 1) != 0) {
    call(kOperatorDelete, frame, 0x82590C94, 1, list, 0, 0);
  }
  return list;
}

uint64_t Destroy(uint32_t queue, uint32_t sp, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_82590DE0 RenderQueue::~RenderQueue");
  const uint32_t frame = Frame(sp, 112);
  const schema::RenderQueue q(queue);
  // r3 as the original leaves it: each list's word, or what its destructor
  // left, then the frees' answers.
  uint64_t r3 = q.list_1().address;
  q.set_vtable(kVtable);
  if (uint32_t(r3) != 0) {
    const uint32_t list = uint32_t(r3);
    r3 = call(PassList(list).vtable().destructor(), frame, 0x82590E24, 2, list, 1, 0).r3;
  }
  r3 = q.list_0().address;
  if (uint32_t(r3) != 0) {
    const uint32_t list = uint32_t(r3);
    r3 = call(PassList(list).vtable().destructor(), frame, 0x82590E44, 2, list, 1, 0).r3;
  }
  const uint32_t state = q.state().address;
  if (state != 0) {
    const RenderQueueState s(state);
    r3 = s.release_first();
    if (uint32_t(r3) != 0) {
      r3 = call(kOperatorDelete, frame, 0x82590E64, 1, uint32_t(r3), 0, 0).r3;
    }
    s.set_release_first(0);
    s.set_release_last(0);
    s.set_release_end(0);
    // sub_825A13C0 on the drawer (state + 4), probably its destructor.
    call(0x825A13C0, frame, 0x82590E7C, 1, state + 4, 0, 0);
    r3 = call(kOperatorDelete, frame, 0x82590E84, 1, state, 0, 0).r3;
  }
  return r3;
}

uint32_t Init(uint32_t queue, uint32_t device, uint32_t sp, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8258ED00 RenderQueue::Init");
  // No guest frame (E5 step 6): the original's 128 bytes held only the back
  // chain; its guest calls are made from `sp`.
  const uint32_t drawer = State(queue).drawer_address();
  call(guest::LoadU32(schema::PrimitiveDrawer(drawer).vtable()), sp, 0x8258ED2C, 2,
       drawer, device, 0);
  for (uint32_t i = 0, offset = 0; offset < 16; i++, offset += 4) {
    const uint32_t at = offset + State(queue).render_target_0_address();
    guest::StoreU32(at, GetRenderTarget(device, i));
  }
  const RenderQueueState state = State(queue);
  const uint32_t depth = GetDepthStencilSurface(device);
  state.set_depth_surface(depth);
  return depth;
}

uint64_t Add(uint32_t queue, uint32_t chunk, uint32_t bucket, double key, uint32_t sp,
             const DebugPrintfCall& print) {
  ITC_NATIVE_RUNNING("sub_8258EDC8 RenderQueue::Add");
  uint64_t r3 = queue;
  if (bucket > 2056 || key > double(G::key_max()) || key < double(G::key_min())) {
    // The warning (never seen in play), from the original's frame: the key
    // stored as a double at +40 and read back as r6 for the format's
    // arguments (the chunk, the bucket, the key).
    constexpr uint32_t kFormat = 0x8206CB38;
    const uint32_t frame = Frame(sp, 144);
    const uint64_t key_bits = std::bit_cast<uint64_t>(key);
    guest::StoreU64(frame + 40, key_bits);
    r3 = print(frame, 0x8258EE30, kFormat, chunk, bucket, key_bits, key).r3;
  }
  if (chunk == 0) {
    return r3;
  }
  // The chunk's place in the frame's packet, refused where PassList::Add
  // refused its item: a bucket not below the game's lists' bucket count, or
  // the queue's places reaching their item count.
  constexpr uint32_t kBuckets = 1024, kItems = 4096;
  const double sequence = State(queue).sequence();
  uint32_t added = 0;
  if (bucket < kBuckets &&
      draws::AddPlace({queue, bucket, float(key), float(sequence), chunk}, kItems)) {
    added = 1;
  }
  const RenderQueueState now = State(queue);
  const double before = now.sequence();
  const double step = G::sequence_step();
  now.set_sequence(float(double(float(before + step))));
  return added;
}

namespace {

// A vector's size or capacity from two of its pointers: the byte difference
// shifted right as a signed word (srawi), as the original.
uint32_t Count(uint32_t from, uint32_t to) { return uint32_t(int32_t(to - from) >> 2); }

}  // namespace

std::optional<uint32_t> PtrVectorInsert(uint32_t answer, uint32_t vector,
                                        uint32_t where, uint32_t value) {
  const PtrVector v(vector);
  const uint32_t first = v.first().address;
  uint32_t index = 0;
  if (first != 0 && Count(first, v.last().address) != 0) {
    index = Count(first, where);
  }
  if (!models::PointersInsertN(vector, where, 1, PtrVectorSlot(value).value())) {
    return std::nullopt;
  }
  ITC_NATIVE_RUNNING("sub_825911C8 PtrVector::Insert");
  guest::StoreU32(answer, (index << 2) + v.first().address);
  return answer;
}

std::optional<uint32_t> PushBack(uint32_t vector, uint32_t value, uint32_t sp,
                                 bool may_allocate) {
  const PtrVector v(vector);
  const uint32_t first = v.first().address;
  const uint32_t size = first == 0 ? 0 : Count(first, v.last().address);
  if (first != 0 && size < Count(first, v.end().address)) {
    ITC_NATIVE_RUNNING("sub_82591540 PtrVector::PushBack");
    const PtrVectorSlot last = v.last();
    last.set_value(PtrVectorSlot(value).value());
    v.set_last(last.address + 4);
    return vector;
  }
  if (!may_allocate) {
    return std::nullopt;
  }
  const uint32_t frame = Frame(sp, 96);
  const uint32_t last = v.last().address;
  guest::StoreU32(frame + 80, last);
  const auto r3 = PtrVectorInsert(frame + 80, vector, last, value);
  if (r3) {
    ITC_NATIVE_RUNNING("sub_82591540 PtrVector::PushBack");
  }
  return r3;
}

void Replay(uint32_t queue, uint32_t device, uint32_t video_output, uint32_t sp,
            const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_82591238 RenderQueue::Replay");
  debug::phases::Scope phase(debug::phases::kRenderReplay);
  const uint32_t frame = Frame(sp, 192);
  G::set_replay_device(device);
  State(queue).set_video_output(video_output);
  State(queue).set_cleared_24(0);
  State(queue).set_cleared_28(0);
  State(queue).set_cleared_32(0);
  State(queue).set_cleared_36(0);
  const RenderQueueState state = State(queue);
  G::set_replay_drawer(state.drawer_address());
  G::set_release_list(state.release_list_address());
  G::set_replay_drawer_state(state.drawer_state_address());
  G::set_replay_render_targets(state.render_target_0_address());
  models::PointersClear(state.release_list_address());
  // The chunks the game handed to the queue, in the queue's order: our
  // lists (draws/draws.h, the packet's places), drawn by the renderer.
  render::DrawQueue(queue);
  // The release list: each object's slot 0 with r4 = 1, the element then 0.
  PtrVector vector = G::release_list();
  const uint32_t first = vector.first().address;
  const uint32_t size = first == 0 ? 0 : Count(first, vector.last().address);
  for (uint32_t i = 0, offset = 0; i < size; i++, offset += 4) {
    // The original keeps the address of the first word it read: `vector`
    // read again below isn't used for it.
    const PtrVector at_first = vector;
    const uint32_t now = at_first.first().address;
    if (now == 0 || !(Count(now, at_first.last().address) > i)) {
      call(0x825944B0, frame, 0x825914EC, 0, 0, 0, 0);  // std::_Xran, never seen in play
      vector = G::release_list();
    }
    const uint32_t elements = at_first.first().address;
    const PtrVectorSlot element(offset + elements);
    const uint32_t object = element.value();
    if (object != 0) {
      call(guest::LoadU32(guest::VtableWord(object)), frame, 0x82591514, 2, object, 1,
           0);
      vector = G::release_list();
      element.set_value(0);
    }
  }
  G::set_replay_device(0);
}

}  // namespace graphics::render_queue
