// The merged objects' texture arrays (docs/archived_docs/scenery-batches.md, "Merged
// objects"): an array a texture class (native/texture_layers.h), each layer
// a copy of the texture the class gives it, made when the class or the
// texture changes (the texture cache's serial). Render thread.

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
  // A frame's recording starts: arrays replaced a while ago destroyed.
  void BeginFrame();
  // Class `id`'s array with its layers up to date (checked once a frame),
  // its textures loaded through `stage`'s fetch words; null if it can't be
  // had. end_pass: called before the first copy (copies are made outside a
  // render pass).
  gpu::View* View(uint32_t id, uint32_t stage, const std::function<void()>& end_pass);
  // "arrays 12, 340 layers, 5 copies" for the log, the copies' count reset.
  std::string TakeStats();

 private:
  struct State;
  std::unique_ptr<State> state_;
};

}  // namespace native
