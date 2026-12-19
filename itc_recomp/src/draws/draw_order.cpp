// See draw_order.h.

#include "draws/draw_order.h"

#include "draws/draws.h"

#include "base/log.h"
#include "debug/render_phases.h"
#include "graphics/resources.h"
#include "guest.h"
#include "render/state.h"

#include <algorithm>
#include <cmath>

namespace draws {

DrawOrder& DrawOrder::Get() {
  static DrawOrder order;
  return order;
}

void DrawOrder::Construct(uint32_t queue) {
  ITC_NATIVE_RUNNING("sub_825915E0 RenderQueue::RenderQueue (DrawOrder)");
  guest::StoreU32(queue, kVtable);
}

bool DrawOrder::Add(uint32_t chunk, uint32_t bucket, float key) {
  ITC_NATIVE_RUNNING("sub_8258EDC8 RenderQueue::Add (DrawOrder)");
  if (bucket > 2056 || key > 10000.0f || key < -10000.0f) {
    // The game's queue printed a warning here (DebugPrintf); never seen.
    static uint32_t warned = 0;
    if (warned++ < 10) {
      ITC_LOG_WARN("draw order: chunk {} with bucket {} or key {} out of range", chunk, bucket,
                   key);
    }
  }
  if (chunk == 0) {
    return false;
  }
  adds_++;
  if (bucket >= kBuckets) {
    return false;
  }
  if (std::isnan(key)) {
    // The game's queue looped for good on a NaN key; drawn as 0 instead.
    static bool logged = false;
    if (!logged) {
      logged = true;
      ITC_LOG_WARN("draw order: chunk {} in bucket {} given a NaN key: drawn with key 0 (only "
                   "the first is logged)",
                   chunk, bucket);
    }
    key = 0.0f;
  }
  AddPlace({bucket, key, chunk});
  return true;
}

void DrawOrder::Clear() {
  ITC_NATIVE_RUNNING("sub_8258ED78 RenderQueue::ClearRecording (DrawOrder)");
  ClearPlaces();
  adds_++;
}

void DrawOrder::SaveDefaultTargets(uint32_t device) {
  ITC_NATIVE_RUNNING("sub_8258ED00 RenderQueue::Init (DrawOrder)");
  for (uint32_t i = 0; i < 4; i++) {
    targets_[i] = graphics::GetRenderTarget(device, i);
  }
  depth_ = graphics::GetDepthStencilSurface(device);
}

void DrawOrder::Draw() {
  ITC_NATIVE_RUNNING("sub_82591238 RenderQueue::Replay (DrawOrder)");
  debug::phases::Scope phase(debug::phases::kRenderReplay);
  render::DrawQueue();
}

void DrawOrder::Sort(const Packet& packet, std::vector<const Place*>& order) {
  order.clear();
  order.reserve(packet.places.size());
  for (const Place& place : packet.places) {
    order.push_back(&place);
  }
  // Stable: equal buckets and keys keep the order they were added in (the
  // game's queue told them apart by its count of adds). Keys are never NaN
  // (Add), so the order is strict.
  std::stable_sort(order.begin(), order.end(), [](const Place* a, const Place* b) {
    if (a->bucket != b->bucket) {
      return a->bucket < b->bucket;
    }
    return a->key < b->key;
  });
}

}  // namespace draws
