// The merged objects' texture arrays (layer_arrays.h).

#include "native/layer_arrays.h"

#include <algorithm>
#include <bit>
#include <format>
#include <vector>

#include "base/log.h"
#include "gpu/backend.h"
#include "gpu_memory.h"
#include "native/texture_layers.h"
#include "render/state.h"
#include "textures.h"

namespace native {

namespace {

// Frames (BeginFrame) a replaced array lives on: the frames in flight and
// the tick replay's in-between frames drawn from a kept frame.
constexpr uint64_t kRetireFrames = 8;
// Frames after an array's Grow failed before it's tried again (the class
// capped at its old capacity meanwhile).
constexpr uint64_t kGrowRetryFrames = 300;

}  // namespace

struct LayerArrays::State {
  gpu::Backend* backend = nullptr;
  TextureCache* textures = nullptr;
  uint64_t frame = 1;
  uint32_t max_layers = 0;  // the backend's MaxArrayLayers (0: no cap)

  struct Source {
    gpu::Image* image = nullptr;  // what the layer holds (the texture's image and serial)
    uint64_t serial = 0;
  };
  struct Array {
    bool keyed = false;
    gpu::Format format = gpu::Format::kUndefined;
    uint32_t width = 0, height = 0, levels = 0;
    gpu::Swizzle components[4] = {};
    gpu::Image* image = nullptr;
    gpu::View* view = nullptr;
    uint32_t capacity = 0;
    std::vector<Source> sources;  // by layer
    uint64_t generation = 0;      // TextureLayers_Class's
    std::vector<uint32_t> objects;
    uint64_t checked = 0;  // the frame it was last checked in
    bool failed = false;   // logged
    // Layers at or past it get no copy (the capacity a Grow failed at);
    // TextureLayers_Acquire gives none out past it. Lifted again at
    // retry_frame, when the Grow is tried again (a failure may be passing,
    // as memory short during a course's load).
    uint32_t limit = UINT32_MAX;
    uint64_t retry_frame = 0;
    bool limit_logged = false;
  };
  std::vector<Array> arrays;  // by class id - 1

  struct Retired {
    gpu::Image* image;
    gpu::View* view;
    uint64_t frame;
  };
  std::vector<Retired> retired;
  uint64_t copies = 0, mismatched = 0, missing = 0, over = 0;

  void Retire(gpu::Image* image, gpu::View* view) { retired.push_back({image, view, frame}); }
  void Destroy(const Retired& r) {
    if (r.view) {
      backend->DestroyView(r.view);
    }
    if (r.image) {
      gpu_memory::Freed(gpu_memory::Kind::kImage, backend->MemorySize(r.image));
      backend->DestroyImage(r.image);
    }
  }

  // The array grown to `count` layers, the old ones copied over.
  bool Grow(Array& a, uint32_t count) {
    gpu::ImageDesc desc;
    desc.type = gpu::ImageType::k2DArray;
    desc.format = a.format;
    desc.width = a.width;
    desc.height = a.height;
    desc.layers = count;
    desc.levels = a.levels;
    desc.usage = gpu::kImageSampled | gpu::kImageCopyDest | gpu::kImageCopySource;
    gpu::Image* image = backend->CreateImage(desc);
    if (!image) {
      return false;
    }
    gpu_memory::Allocated(gpu_memory::Kind::kImage, backend->MemorySize(image));
    gpu::ViewDesc view_desc;
    view_desc.type = gpu::ImageType::k2DArray;
    std::copy(std::begin(a.components), std::end(a.components), view_desc.swizzle);
    gpu::View* view = backend->CreateView(image, view_desc);
    if (!view) {
      Destroy({image, nullptr, 0});
      return false;
    }
    backend->Use(image, gpu::Usage::kUndefined);
    backend->Use(image, gpu::Usage::kCopyDest);
    if (a.image) {
      backend->Use(a.image, gpu::Usage::kCopySource);
      for (uint32_t i = 0; i < a.capacity && i < a.sources.size(); i++) {
        if (a.sources[i].image) {
          backend->CopyImageLayer(a.image, i, image, i, a.levels);
        }
      }
      Retire(a.image, a.view);
    }
    backend->Use(image, gpu::Usage::kSampled);
    a.image = image;
    a.view = view;
    a.capacity = count;
    return true;
  }
};

LayerArrays::LayerArrays() : state_(std::make_unique<State>()) {}

LayerArrays::~LayerArrays() {
  State& s = *state_;
  if (!s.backend) {
    return;
  }
  for (const State::Retired& r : s.retired) {
    s.Destroy(r);
  }
  for (State::Array& a : s.arrays) {
    s.Destroy({a.image, a.view, 0});
  }
}

void LayerArrays::Init(gpu::Backend* backend, TextureCache* textures) {
  state_->backend = backend;
  state_->textures = textures;
  // An array's layers capped at the backend's (512 at D3D11's feature level
  // 10): textures past it aren't merged (texture_layers.h).
  state_->max_layers = backend ? backend->MaxArrayLayers() : 0;
  TextureLayers_SetMaxLayers(state_->max_layers);
  if (state_->max_layers) {
    ITC_LOG_INFO("merged objects: texture arrays capped at {} layers", state_->max_layers);
  }
}

void LayerArrays::BeginFrame() {
  State& s = *state_;
  s.frame++;
  std::erase_if(s.retired, [&](const State::Retired& r) {
    if (r.frame + kRetireFrames > s.frame) {
      return false;
    }
    s.Destroy(r);
    return true;
  });
}

gpu::View* LayerArrays::View(uint32_t id, uint32_t stage, const std::function<void()>& end_pass) {
  State& s = *state_;
  if (id == 0 || !s.backend) {
    return nullptr;
  }
  if (s.arrays.size() < id) {
    s.arrays.resize(id);
  }
  State::Array& a = s.arrays[id - 1];
  if (a.checked == s.frame) {
    return a.view;
  }
  a.checked = s.frame;
  if (a.limit != UINT32_MAX && s.frame >= a.retry_frame) {
    a.limit = UINT32_MAX;
    a.limit_logged = false;
    TextureLayers_LimitClass(id, UINT32_MAX);
  }
  if (!TextureLayers_Class(id, a.generation, a.objects)) {
    return a.view;
  }
  if (a.sources.size() < a.objects.size()) {
    a.sources.resize(a.objects.size());
  }
  bool ended = false;
  for (uint32_t layer = 0; layer < a.objects.size(); layer++) {
    const uint32_t object = a.objects[layer];
    if (object == 0) {
      continue;
    }
    if (layer >= a.limit || (s.max_layers && layer >= s.max_layers)) {
      // Past the cap (given out before it was set, or past a failed Grow):
      // not copied; the layer's draws sample another layer of the array.
      s.over++;
      if (!a.limit_logged) {
        a.limit_logged = true;
        ITC_LOG_WARN("merged objects: class {}'s layer {} is past its array's cap ({})", id,
                     layer, std::min(a.limit, s.max_layers ? s.max_layers : UINT32_MAX));
      }
      continue;
    }
    uint32_t fetch[6];
    render::TextureFetchWords(stage, object, fetch);
    TextureCache::ImageInfo info;
    if (!s.textures->GetImage(fetch, stage, info) || info.levels == 0) {
      s.missing++;
      continue;
    }
    if (!a.keyed) {
      a.keyed = true;
      a.format = info.format;
      a.width = info.width;
      a.height = info.height;
      a.levels = info.levels;
      std::copy(std::begin(info.components), std::end(info.components), a.components);
    }
    if (info.format != a.format || info.width != a.width || info.height != a.height ||
        info.levels != a.levels ||
        !std::equal(std::begin(info.components), std::end(info.components), a.components)) {
      s.mismatched++;
      if (!a.failed) {
        a.failed = true;
        ITC_LOG_ERROR("merged objects: class {}'s texture {:08X} isn't the array's "
                      "({} {}x{} {} levels against {} {}x{} {})",
                      id, object, int(info.format), info.width, info.height, info.levels,
                      int(a.format), a.width, a.height, a.levels);
      }
      continue;
    }
    State::Source& source = a.sources[layer];
    if (source.image == info.image && source.serial == info.serial && layer < a.capacity) {
      continue;
    }
    if (!ended) {
      end_pass();
      ended = true;
    }
    if (layer >= a.capacity) {
      // Powers of two, never past the cap (layer is below it, so the size
      // still holds it).
      uint32_t count = std::max<uint32_t>(8, std::bit_ceil(uint32_t(a.objects.size())));
      count = std::min(count, a.limit);
      if (s.max_layers) {
        count = std::min(count, s.max_layers);
      }
      if (!s.Grow(a, count)) {
        // The old array kept: its layers still drawn, the class capped at
        // them for a while so no new texture is given a layer past them
        // (those given one already sample another layer until the retry).
        ITC_LOG_ERROR("merged objects: class {}'s array couldn't grow from {} to {} layers "
                      "({}x{}, {} levels); capped at {}, tried again in {} frames",
                      id, a.capacity, count, a.width, a.height, a.levels, a.capacity,
                      kGrowRetryFrames);
        a.limit = a.capacity;
        a.retry_frame = s.frame + kGrowRetryFrames;
        a.limit_logged = true;
        TextureLayers_LimitClass(id, a.capacity);
        s.over++;
        continue;
      }
    }
    s.backend->Use(info.image, gpu::Usage::kCopySource);
    s.backend->Use(a.image, gpu::Usage::kCopyDest);
    s.backend->CopyImageLayer(info.image, 0, a.image, layer, a.levels);
    s.backend->Use(info.image, gpu::Usage::kSampled);
    s.backend->Use(a.image, gpu::Usage::kSampled);
    source = {info.image, info.serial};
    s.copies++;
  }
  return a.view;
}

std::string LayerArrays::TakeStats() {
  State& s = *state_;
  uint32_t arrays = 0, layers = 0;
  for (const State::Array& a : s.arrays) {
    arrays += a.image != nullptr;
    layers += a.capacity;
  }
  std::string text =
      std::format("arrays {}, {} layers, {} copies, {} missing, {} mismatched, {} over the cap",
                  arrays, layers, s.copies, s.missing, s.mismatched, s.over);
  s.copies = s.missing = s.mismatched = s.over = 0;
  return text;
}

}  // namespace native
