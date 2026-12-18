// The render queue's methods (docs/functions/device-shaders.md): see
// render_queue.h.

#include "graphics/render_queue.h"
#include "debug/nan_key_log.h"
#include "debug/render_phases.h"
#include "debug/replay_stats.h"

#include "guest.h"
#include "schema/device_shaders.h"
#include "schema/model_animation.h"

#include "base/log.h"
#include "graphics/device_shaders.h"
#include "graphics/resources.h"
#include "models/texture_provider.h"

#include <bit>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace graphics::render_queue {

namespace {

using G = schema::DeviceShadersGlobals;
using schema::PassList;
using schema::PassListBucket;
using schema::PassListItem;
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

// An array a host pass list's items or buckets point at (one NewArray block,
// PassList::PassList's): its host elements and the span of its handles.
template <typename Data>
struct HostArray {
  Data* elements = nullptr;
  uint32_t start = 0;  // the array's handle
  uint32_t bytes = 0;  // 0 when not a host array of Data

  void Resolve(uint32_t at, const memory::Layout* layout) {
    memory::HandleInfo info;
    if (memory::DescribeHandle(at, &info) && info.offset == 0 && info.layout == layout &&
        info.element == sizeof(Data)) [[likely]] {
      elements = static_cast<Data*>(info.object);
      start = at;
      bytes = info.size;
    }
  }
  // The element at `at` (an element's own address, inside the array), else
  // nullptr (0, a guest address, a value inside an element).
  Data* At(uint32_t at) const {
    const uint32_t offset = at - start;
    if (offset < bytes && offset % sizeof(Data) == 0) [[likely]] {
      return elements + offset / sizeof(Data);
    }
    return nullptr;
  }
};

// A pass list's header, items and buckets, reached once: the host structs
// (every pass list is a host object: RenderQueue::RenderQueue's plain C++
// makes them, graphics/device_shaders.cpp, with no fallback original since
// the host-order plan's last pass), each field read and written there
// without a swap or a lookup. An item or bucket address outside its host
// array goes through its view by address, as before. Every access is the
// original's, in its order.
class ListAccess {
 public:
  explicit ListAccess(uint32_t list) : host_(PassList(list).direct()) {
    if (!host_) [[unlikely]] {
      ITC_LOG_ERROR("render queue: the pass list {:08X} isn't a host list", list);
      std::abort();
    }
    items_.Resolve(host_->items, &schema::kPassListItemLayout);
    buckets_.Resolve(host_->buckets, &schema::kPassListBucketLayout);
  }

  uint32_t bucket_count() const { return host_->bucket_count; }
  uint32_t item_count() const { return host_->item_count; }
  uint32_t items_used() const { return host_->items_used; }
  void set_items_used(uint32_t v) const { host_->items_used = v; }
  uint32_t items() const { return host_->items; }
  uint32_t buckets() const { return host_->buckets; }
  void set_cleared_28(uint32_t v) const { host_->cleared_28 = v; }
  uint32_t current_item() const { return host_->current_item; }
  void set_current_item(uint32_t v) const { host_->current_item = v; }
  uint8_t bucket_done() const { return host_->bucket_done; }
  void set_bucket_done(uint8_t v) const { host_->bucket_done = v; }

  // An item's or a bucket's host struct (nullptr: through its view).
  schema::PassListItemData* Item(uint32_t at) const { return items_.At(at); }
  schema::PassListBucketData* Bucket(uint32_t at) const { return buckets_.At(at); }

  uint32_t ItemNext(uint32_t item) const {
    if (const auto* p = Item(item)) [[likely]] return p->next;
    return PassListItem(item).next().address;
  }
  void SetItemNext(uint32_t item, uint32_t v) const {
    if (auto* p = Item(item)) [[likely]] { p->next = v; return; }
    PassListItem(item).set_next(v);
  }
  uint32_t BucketFirst(uint32_t bucket) const {
    if (const auto* p = Bucket(bucket)) [[likely]] return p->first;
    return PassListBucket(bucket).first().address;
  }

  // A sort entry's (an item's +4, RenderQueueEntry) chunk, key and
  // sequence: the item's +4, +8 and +12.
  uint32_t EntryChunk(uint32_t entry) const {
    if (const auto* p = Item(entry - 4)) [[likely]] return p->chunk;
    return RenderQueueEntry(entry).chunk().address;
  }
  float EntryKey(uint32_t entry) const {
    if (const auto* p = Item(entry - 4)) [[likely]] return p->key;
    return RenderQueueEntry(entry).key();
  }
  float EntrySequence(uint32_t entry) const {
    if (const auto* p = Item(entry - 4)) [[likely]] return p->sequence;
    return RenderQueueEntry(entry).sequence();
  }

 private:
  schema::PassListData* host_;
  HostArray<schema::PassListItemData> items_;
  HostArray<schema::PassListBucketData> buckets_;
};

}  // namespace

CommandWords ReadCommandSlow(uint32_t at) { return ReadCommand(at); }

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
  device_shaders::PassListClear(list);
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

uint32_t PassListAdd(uint32_t list, uint64_t chunk_key, uint64_t sequence,
                     uint32_t bucket, uint32_t sp) {
  ITC_NATIVE_RUNNING("sub_8258EB88 PassList::Add");
  // The original spills r4 and r5 to its caller's +32 and +40 and reads
  // them back as words and floats; C++ values since E5 step 6 (no one else
  // reads them): the chunk the high word of r4, the key its low word, the
  // sequence r5's high word.
  (void)sp;
  // The list's header, the bucket and the new item on their host structs
  // (once per draw recorded: no swaps, one lookup each for the header and
  // its two arrays); the same loads and stores, in the original's order
  // (re-reading +16 last, as it does).
  const ListAccess a(list);
  if (bucket >= a.bucket_count()) {
    return 0;
  }
  const uint32_t items = a.item_count();
  const uint32_t used = a.items_used();
  if (used >= items) {
    return 0;
  }
  const uint32_t buckets = a.buckets();
  const uint32_t item_block = a.items();
  if ((uint32_t(chunk_key) & 0x7FFFFFFFu) > 0x7F800000u) [[unlikely]] {
    debug::NanKeyAdded(list, uint32_t(chunk_key >> 32), bucket, uint32_t(chunk_key));
  }
  // lfs, then stfs: each float through a double, as the original.
  const double key = std::bit_cast<float>(uint32_t(chunk_key));
  const double seq = std::bit_cast<float>(uint32_t(sequence >> 32));
  const uint32_t at = (bucket << 4) + buckets;
  const uint32_t item = ((used + (used << 2)) << 2) + item_block;
  const uint32_t chunk = uint32_t(chunk_key >> 32);
  if (schema::PassListItemData* pi = a.Item(item)) [[likely]] {
    pi->next = 0;
    pi->key = float(key);
    pi->sequence = float(seq);
    pi->chunk = chunk;
  } else {
    const PassListItem view(item);
    view.set_next(0);
    view.set_key(float(key));
    view.set_sequence(float(seq));
    view.set_chunk(chunk);
  }
  if (schema::PassListBucketData* pb = a.Bucket(at)) [[likely]] {
    if (!pb->first) {
      pb->first = item;
    } else {
      a.SetItemNext(pb->last, item);
    }
    pb->last = item;
    pb->count = pb->count + 1;
  } else {
    const PassListBucket view(at);
    if (!view.first()) {
      view.set_first(item);
    } else {
      a.SetItemNext(view.last().address, item);
    }
    view.set_last(item);
    view.set_count(view.count() + 1);
  }
  a.set_items_used(a.items_used() + 1);
  return 1;
}

uint64_t Add(uint32_t queue, uint32_t chunk, uint32_t bucket, double key, uint32_t sp,
             const GuestCall& call, const DebugPrintfCall& print) {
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
  // No guest frame (E5 step 6): the original's 144 bytes held the back chain
  // and, at +80, the chunk, the key and the sequence, read back as two
  // doublewords for PassList::Add: C++ values (the low word of the second,
  // +92, was never written, and PassList::Add doesn't read it: 0 here). The
  // queue's slot is called from `sp`.
  const RenderQueueState state = State(queue);
  const uint64_t chunk_key = (uint64_t(chunk) << 32) | std::bit_cast<uint32_t>(float(key));
  const double sequence = state.sequence();
  const uint64_t sequence_word = uint64_t(std::bit_cast<uint32_t>(float(sequence))) << 32;
  const uint32_t list = QueueSlot(queue, kRecordingSlot, kRecordingFunction, Recording,
                                  sp, 0x8258EE60, call);
  const uint32_t added = PassListAdd(list, chunk_key, sequence_word, bucket, sp);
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

namespace {

constexpr uint32_t kReplayingSlot = 32;  // slot 8
constexpr uint32_t kReplayingFunction = 0x8258E618;

constexpr uint32_t kMassGetter = 0x820B6708;      // RigidBody::Mass: the float at +4
constexpr uint32_t kSequenceGetter = 0x8258E5C0;  // QueueEntry::Sequence: at +8

constexpr uint32_t kSingleCommands = G::single_commands_address();
static_assert(G::commands_address() == kCommandTable);

// The replay's sort array: the original's is the 5,000 words at 0x8296BD98
// (RenderQueueEntry pointers), which nothing but the replay reads (the
// sort's getters are read natively below): one host array instead, shared
// as the original's is, the same values in the same order, with no swaps or
// lookups. A list holds at most item_count (4,096) items.
constexpr uint32_t kEntryCapacity = 8192;
uint32_t g_entries[kEntryCapacity];

// A sort key: the getter's f1. RigidBody::Mass (the float at +4: the
// entry's key, the same read) and QueueEntry::Sequence (+8) read from the
// list's items directly, any other getter as a guest call.
double Key(uint32_t getter, uint32_t element, const ListAccess& keys, uint32_t frame,
           uint32_t return_address, const GuestCall& call) {
  if (getter == kMassGetter) {
    return double(keys.EntryKey(element));
  }
  if (getter == kSequenceGetter) {
    return double(keys.EntrySequence(element));
  }
  return call(getter, frame, return_address, 1, element, 0, 0).f1;
}

// The commands from `command` through the table 0x8265EDE0, until id 36:
// runs of them through the direct path where it takes them (it reads them
// as below), the others through `call`.
void RunCommands(uint32_t command, uint32_t frame, uint32_t return_address,
                 const GuestCall& call) {
  const CommandHandlers handler_of;
  CommandWords c = ReadCommand(command);
  const DirectReplay direct = t_direct_replay;
  // The scalar float mode is set after each command (a direct one leaves it
  // as its step set it; the replay's call, hooks::RenderQueueCall, puts it
  // back), so only the first command here sets it (reads MXCSR).
  bool scalar = false;
  while (int32_t(c.id) != int32_t(kEndCommand)) {
    if (direct.commands &&
        direct.commands(direct.context, &command, frame, return_address, scalar)) {
      scalar = true;
      c = ReadCommand(command);
      continue;
    }
    const uint32_t handler = handler_of(c.id);
    const uint64_t r3 = call(handler, frame, return_address, 3, command + 16, c.arg0, c.arg1).r3;
    scalar = true;
    command += uint32_t(r3 + 1) << 4;
    c = ReadCommand(command);
  }
}

// ChunkChain::RunSingles (sub_8258E630, kind 0), in its 128-byte frame.
uint32_t RunSingles(uint32_t item, uint32_t sp, const GuestCall& call,
                    const SingleCommand& single) {
  ITC_NATIVE_RUNNING("sub_8258E630 ChunkChain::RunSingles");
  const uint32_t frame = Frame(sp, 128);
  // The chunk's words host order (command_list.h).
  const uint32_t count = command_list::Load(item + 8);  // single_count
  if (count != 0) {
    uint32_t i = 0;
    do {
      const uint32_t slot = ((i + 1) << 4) + item;
      const uint32_t handler =
          guest::LoadU32((command_list::Load(slot) << 2) + kSingleCommands);
      if (debug::RecordedCommands_On()) [[unlikely]] {
        debug::RecordedCommands_OnSingle(command_list::Load(slot));
      }
      const std::optional<uint32_t> native = single(handler, slot, frame);
      // The others' originals read the slot in the 360's order: only
      // DrawerDraw's (15, which reads no slot) and the table's do-nothing
      // handler (0, 36, 37) may run as guest calls.
      if (!native && handler != 0x8258F5C0 && handler != 0x82304258) [[unlikely]] {
        ITC_LOG_ERROR("render queue: single command id {} handler {:08X} slot {:08X} has no native answer",
                      command_list::Load(slot), handler, slot);
        command_list::HostOrderStop("a single command's original (the table 0x8265ED48)");
      }
      const uint64_t r3 = native ? *native : call(handler, frame, 0x8258E678, 1, slot, 0, 0).r3;
      i = uint32_t(r3 + i) + 1;
    } while (i < count);
  }
  return 0;
}

// ChunkChain::RunOutOfLine (sub_8258E780, kind 3), in its 112-byte frame.
uint32_t RunOutOfLine(uint32_t item, uint32_t sp, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8258E780 ChunkChain::RunOutOfLine");
  RunCommands(command_list::Load(item + 4), Frame(sp, 112), 0x8258E7C4, call);  // link
  return item + 16;
}

// ChunkChain::RunOutOfLineLast (sub_8258E7E8, kind 4).
uint32_t RunOutOfLineLast(uint32_t item, uint32_t sp, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8258E7E8 ChunkChain::RunOutOfLineLast");
  RunCommands(command_list::Load(item + 4), Frame(sp, 112), 0x8258E830, call);  // link
  return 0;
}

// ChunkChain::RunInlineLast (sub_8258E868, kind 5).
uint32_t RunInlineLast(uint32_t item, uint32_t sp, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8258E868 ChunkChain::RunInlineLast");
  RunCommands(item + 16, Frame(sp, 112), 0x8258E8B0,
              call);
  return 0;
}

}  // namespace

namespace {

// RenderQueue::Partition (sub_8258EC38), quicksort's partition over the
// entries from `lo` to `hi` with `getter` (r3 = an element, returns f1) as
// the key, in its 160-byte frame below `sp`: the pivot a[hi]; i up from
// lo - 1 while key(a[i]) < the pivot's key, j down from hi while j > i and
// the pivot's key < key(a[j]); a[i] and a[j] swapped and both go on (the
// pivot's key asked again); at the end a[i] and a[hi] swapped; returns i.
int32_t Partition(uint32_t* array, int32_t lo, int32_t hi, uint32_t getter,
                  const ListAccess& keys, uint32_t sp, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_8258EC38 RenderQueue::Partition");
  const uint32_t frame = Frame(sp, 160);
  const uint32_t pivot = array[hi];
  int32_t i = lo - 1;
  int32_t j = hi;
  for (;;) {
    const double pivot_key = Key(getter, pivot, keys, frame, 0x8258EC70, call);
    do {
      i++;
    } while (Key(getter, array[i], keys, frame, 0x8258EC90, call) < pivot_key);
    for (;;) {
      j--;
      if (!(i < j)) {
        const uint32_t high = array[hi];
        const uint32_t low = array[i];
        array[i] = high;
        array[hi] = low;
        return i;
      }
      if (!(pivot_key < Key(getter, array[j], keys, frame, 0x8258ECB8, call))) {
        break;
      }
    }
    const uint32_t high = array[j];
    const uint32_t low = array[i];
    array[i] = high;
    array[j] = low;
  }
}

// RenderQueue::QuickSort (sub_82590CB0), in its 128-byte frame: while lo <
// hi, p = Partition, QuickSort(lo, p - 1), lo = p + 1.
void QuickSort(uint32_t* array, int32_t lo, int32_t hi, uint32_t getter,
               const ListAccess& keys, uint32_t sp, const GuestCall& call) {
  ITC_NATIVE_RUNNING("sub_82590CB0 RenderQueue::QuickSort");
  const uint32_t frame = Frame(sp, 128);
  while (lo < hi) {
    const int32_t p = Partition(array, lo, hi, getter, keys, frame, call);
    QuickSort(array, lo, p - 1, getter, keys, frame, call);
    lo = p + 1;
  }
}

}  // namespace

void ChunkChainRun(uint32_t queue, uint32_t item, uint32_t sp,
                   const GuestCall& call, const SingleCommand& single) {
  ITC_NATIVE_RUNNING("sub_8258EE98 ChunkChain::Run");
  (void)queue;  // the never-seen kinds 1 and 2's (stopped below)
  const uint32_t frame = Frame(sp, 96);
  while (item != 0) {
    // The kind: the first word's low halfword (the 360's +2; host order).
    const uint32_t kind = uint32_t(int32_t(int16_t(command_list::Load(item) & 0xFFFF)));
    switch (kind) {
      case 0:
        item = RunSingles(item, frame, call, single);
        break;
      case 1:  // ChunkChain::RunInline, never seen in play: lifted, 360 order
        command_list::HostOrderStop("ChunkChain::RunInline (sub_8258E698, chunk kind 1)");
      case 2:  // ChunkChain::RunInlineLinked, never seen in play: lifted, 360 order
        command_list::HostOrderStop("ChunkChain::RunInlineLinked (sub_8258E718, chunk kind 2)");
      case 3:
        item = RunOutOfLine(item, frame, call);
        break;
      case 4:
        item = RunOutOfLineLast(item, frame, call);
        break;
      case 5:
        item = RunInlineLast(item, frame, call);
        break;
      case 6:
        return;
      default:
        break;  // the same item again, as the original (it never ends)
    }
  }
}

void Replay(uint32_t queue, uint32_t device, uint32_t video_output, uint32_t sp,
            const GuestCall& call, const SingleCommand& single) {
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
  const ListAccess list(QueueSlot(queue, kReplayingSlot, kReplayingFunction, Replaying,
                                  frame, 0x825912BC, call));
  uint32_t* const entries = g_entries;
  uint32_t buckets_left = list.bucket_count();
  if (buckets_left != 0) {
    uint32_t bucket = list.buckets();
    do {
      const uint32_t first = list.BucketFirst(bucket);
      uint32_t n = 0;
      list.set_cleared_28(0);
      list.set_current_item(0);
      list.set_bucket_done(1);
      if (first != 0) {
        list.set_current_item(first);
        list.set_bucket_done(0);
      }
      if (list.bucket_done() == 0) {
        uint32_t item = list.current_item();
        do {
          if (n == kEntryCapacity) [[unlikely]] {
            // Past the original's array too (never: a list holds 4,096).
            ITC_LOG_ERROR("RenderQueue::Replay: more than {} items in a bucket", kEntryCapacity);
            list.set_bucket_done(1);
            break;
          }
          entries[n] = item + 4;  // the item's chunk word: its RenderQueueEntry
          n++;
          item = list.ItemNext(item);
          list.set_current_item(item);
          if (item == 0) {
            list.set_bucket_done(1);
          }
        } while (list.bucket_done() == 0);
        if (n != 0) {
          const int32_t last = int32_t(n - 1);
          if (last > 0) {
            const int32_t p = Partition(entries, 0, last, kMassGetter, list, frame, call);
            QuickSort(entries, 0, p - 1, kMassGetter, list, frame, call);
            QuickSort(entries, p + 1, last, kMassGetter, list, frame, call);
          }
          // Each run of equal keys (compared as the original's fcmpu: a NaN
          // key ends a run of none, and the original then loops for good).
          uint32_t start = 0;
          do {
            uint32_t* const run = entries + start;
            const double key = list.EntryKey(run[0]);
            uint32_t equal = 0;
            if (start < n) {
              uint32_t k = start;
              const uint32_t* at_k = run;
              do {
                const double other = list.EntryKey(*at_k);
                if (!(key == other)) break;
                k++;
                equal++;
                at_k++;
              } while (k < n);
            }
            const int32_t run_last = int32_t(equal - 1);
            if (run_last > 0) {
              const int32_t p = Partition(run, 0, run_last, kSequenceGetter, list, frame, call);
              QuickSort(run, 0, p - 1, kSequenceGetter, list, frame, call);
              QuickSort(run, p + 1, run_last, kSequenceGetter, list, frame, call);
            }
            start += equal;
          } while (start < n);
          uint32_t left = n;
          const uint32_t* at_entry = entries;
          do {
            if (debug::RecordedCommands_On()) [[unlikely]] {
              debug::RecordedCommands_OnChunk((bucket - list.buckets()) / 16,
                                              list.EntryKey(*at_entry));
            }
            ChunkChainRun(queue, list.EntryChunk(*at_entry), frame, call, single);
            left--;
            at_entry++;
          } while (left != 0);
        }
      }
      buckets_left--;
      bucket += 16;
    } while (buckets_left != 0);
  }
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
