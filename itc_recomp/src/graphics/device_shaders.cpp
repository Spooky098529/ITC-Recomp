// The render queue's pass lists and constructor
// (docs/functions/device-shaders.md): see device_shaders.h.

#include "graphics/device_shaders.h"

#include "guest.h"
#include "schema/device_shaders.h"
#include "schema/device_state.h"
#include "schema/shader_objects.h"

#include "base/log.h"
#include "native/buffers.h"
#include "memory/c_runtime_heap.h"
#include "model_animation/model_animation.h"
#include "native/refcount.h"

#include <cstdint>
#include <cstdlib>

#include "base/flags.h"

namespace graphics::device_shaders {

namespace {

constexpr uint32_t kPassListVtable = 0x8206CB88;
constexpr uint32_t kRenderQueueVtable = 0x8206CB8C;
using schema::PassList;
using schema::PassListBucket;
using schema::RenderQueue;
using schema::RenderQueueState;

}  // namespace

void PassListClear(uint32_t list) {
  ITC_NATIVE_RUNNING("sub_8258EB38 PassList::Clear");
  const PassList l(list);
  // A host list (RenderQueueConstruct's, every one in play): its header and
  // its buckets' array reached once, the same stores in the same order.
  if (schema::PassListData* h = l.direct()) [[likely]] {
    memory::HandleInfo info{};
    if (h->bucket_count == 0 ||
        (memory::DescribeHandle(h->buckets, &info) && info.offset == 0 &&
         info.layout == &schema::kPassListBucketLayout &&
         info.size / sizeof(schema::PassListBucketData) >= h->bucket_count)) {
      auto* buckets = static_cast<schema::PassListBucketData*>(info.object);
      for (uint32_t i = 0; i < h->bucket_count; i++) {
        buckets[i].first = 0;
        buckets[i].last = 0;
      }
      h->items_used = 0;
      h->cleared_28 = 0;
      h->current_item = 0;
      return;
    }
  }
  for (uint32_t i = 0, offset = 0; i < l.bucket_count(); i++, offset += 16) {
    PassListBucket(l.buckets().address + offset).set_first(0);
    PassListBucket(l.buckets().address + offset).set_last(0);
  }
  l.set_items_used(0);
  l.set_cleared_28(0);
  l.set_current_item(0);
}

bool PassListConstruct(uint32_t list, uint32_t items, uint32_t buckets) {
  ITC_NATIVE_RUNNING("sub_82590B38 PassList::PassList");
  const PassList l(list);
  l.set_item_count(items);
  l.set_vtable(kPassListVtable);
  l.set_items_used(0);
  l.set_bucket_done(1);
  l.set_bucket_count(buckets);
  // The items and buckets as host arrays (hot-path host order, wave B; the
  // original's operator new[] of items x 20 and count x 16 bytes, which
  // fails for the counts past 4 GB).
  if (items > 0x0CCCCCCCu) {
    return false;
  }
  l.set_items(schema::PassListItem::NewArray(items));
  const uint32_t count = l.bucket_count();
  if (count > 0x0FFFFFFFu) {
    return false;
  }
  l.set_buckets(schema::PassListBucket::NewArray(count));
  PassListClear(list);
  if (l.bucket_count() - 1 != 0) {
    uint32_t i = 0, offset = 0;
    do {
      const PassListBucket bucket(l.buckets().address + offset);
      i++;
      bucket.set_next(bucket.address + 16);
      PassListBucket(l.buckets().address + offset).set_count(0);
      offset += 16;
    } while (i < l.bucket_count() - 1);
  }
  // The last bucket's +8 and +12 (the bucket before the end's).
  PassListBucket((l.bucket_count() << 4) + l.buckets().address - 16).set_next(0);
  PassListBucket((l.bucket_count() << 4) + l.buckets().address - 16).set_count(0);
  return true;
}

void RenderQueueConstruct(uint32_t queue) {
  ITC_NATIVE_RUNNING("sub_825915E0 RenderQueue::RenderQueue");
  const RenderQueue q(queue);
  q.set_vtable(kRenderQueueVtable);
  const auto state_block = memory::crt::OperatorNew(88);
  if (!state_block) {
    ITC_LOG_ERROR("RenderQueue::RenderQueue: operator new refused the queue's state");
    std::abort();
  }
  const RenderQueueState state(*state_block);
  if (state) {
    if (!model_animation::PrimitiveDrawerConstruct(state.drawer_address())) {
      ITC_LOG_ERROR("RenderQueue::RenderQueue: operator new refused the drawer's block");
      std::abort();
    }
    state.set_release_first(0);
    state.set_release_last(0);
    state.set_release_end(0);
  }
  q.set_state(state);
  for (uint32_t field : {q.list_1_address(), q.list_0_address()}) {
    // A host list (the original's operator new(36)).
    const PassList list = PassList::New();
    PassListConstruct(list.address, 4096, 1024);  // (counts it always takes)
    guest::StoreU32(field, list.address);  // list_1, then list_0
  }
  PassListClear(q.list_1().address);
  PassListClear(q.list_0().address);
  q.state().set_replay_index(0);
  // lfs, then stfs: the float through a double, as the original.
  const double zero = schema::DeviceShadersGlobals::zero();
  q.state().set_sequence(float(zero));
  q.state().set_render_target_0(0);
  q.state().set_render_target_1(0);
  q.state().set_render_target_2(0);
  q.state().set_render_target_3(0);
  q.state().set_depth_surface(0);
}

}  // namespace graphics::device_shaders
