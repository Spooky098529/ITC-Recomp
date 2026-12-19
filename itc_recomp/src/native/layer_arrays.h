// The merged objects' texture arrays (docs/archived_docs/scenery-batches.md, "Merged
// objects"): an array a texture class (native/texture_layers.h), each layer
// a copy of the texture the class gives it, made when the class or the
// texture changes (the texture cache's serial). Render thread.
//
// An array is sized to its class's highest used layer plus about a quarter
// (no power-of-two rounding), trimmed when its top layers have been free for
// a while, and destroyed when its class has had no texture for a while (its
// course left): BeginFrame's sweep, run at once after a race ends.

#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace gpu {
class Backend;
struct View;
}  // namespace gpu

namespace native {

class TextureCache;

class LayerArrays {
 public:
  LayerArrays();
  ~LayerArrays();

  void Init(gpu::Backend* backend, TextureCache* textures);
  // A frame's recording starts (outside a render pass): arrays replaced a
  // while ago destroyed; every so often (and after a race ends) arrays
  // trimmed or freed; with --log_memory_use, the arrays logged.
  void BeginFrame();
  // Class `id`'s array with its layers up to date (checked once a frame),
  // its textures loaded through `stage`'s fetch words; null if it can't be
  // had. end_pass: called before the first copy (copies are made outside a
  // render pass).
  gpu::View* View(uint32_t id, uint32_t stage, const std::function<void()>& end_pass);
  // "arrays 12, 340 layers (301 used), 85.1 MB, 5 copies, ..." for the log,
  // the counts reset. BeginFrame logs it every 5 s with --log_memory_use.
  std::string TakeStats();

 private:
  struct State;
  std::unique_ptr<State> state_;
};

// The game left a race (frame_pacing/game_messages.cpp, beside
// TextureCache_RaceLeft): the arrays are swept and logged at the render
// thread's next frame start. Main thread.
void LayerArrays_RaceLeft();

}  // namespace native
