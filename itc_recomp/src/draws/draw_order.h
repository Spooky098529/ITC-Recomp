// The frame's draw order (docs/draws.md, "Chunks and places"): what is left
// of the game's render queue (the object at Scene + 64, vtable 0x8206CB8C).
// The game hands it chunks of our lists (draws/draws.h) with a bucket and a
// key; the render thread draws them sorted by bucket, then key, then the
// order they were added in, as the game's queue sorted its pass list. Scene
// + 64 keeps only the queue's vtable word, so the game's calls through its
// slots still land here (src/hooks/draw_order.cpp); there is one queue, so
// nothing here is per queue.
//
// The places themselves are in the frame's packet (draws::AddPlace), which
// goes to the render thread at the hand-over: the packet is what's double
// buffered, not this.

#pragma once

#include <cstdint>
#include <vector>

namespace draws {

struct Packet;
struct Place;

class DrawOrder {
 public:
  // The game's render queue's vtable: Scene + 64's only word.
  static constexpr uint32_t kVtable = 0x8206CB8C;
  // Buckets placed (the game's pass lists had 1,024).
  static constexpr uint32_t kBuckets = 1024;

  static DrawOrder& Get();

  // Scene::Scene: the queue's object at `queue` (Scene + 64) made, its
  // vtable word only.
  static void Construct(uint32_t queue);

  // Game thread. `chunk` (draws::NewChunk's number) placed in `bucket` with
  // `key`. Placed only for a bucket below kBuckets: returns whether it was.
  // A chunk of 0 is ignored (false). A NaN key is drawn as 0 (logged once).
  bool Add(uint32_t chunk, uint32_t bucket, float key);
  // Scene::Update, once a tick: the places so far dropped.
  void Clear();
  // A count that changes with every Add of a chunk and every Clear: a UI
  // run (draws/ui/ui.cpp) stays open while nothing else was added.
  uint64_t Adds() const { return adds_; }

  // Once at boot (Scene::Scene): the device's render targets 0-3 and depth
  // surface as they are then, the set PassOpKind::kRestoreTargets restores.
  void SaveDefaultTargets(uint32_t device);
  uint32_t DefaultTarget(uint32_t index) const { return index < 4 ? targets_[index] : 0; }
  uint32_t DefaultDepth() const { return depth_; }

  // Render thread (Scene::Draw): the packet's chunks drawn in order.
  static void Draw();
  // `packet`'s places in drawing order: by bucket, then key, then the order
  // they were added in.
  static void Sort(const Packet& packet, std::vector<const Place*>& order);

 private:
  uint64_t adds_ = 0;
  uint32_t targets_[4] = {};
  uint32_t depth_ = 0;
};

}  // namespace draws
