// The merged objects' texture arrays (layer_arrays.h).

#include "native/layer_arrays.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <format>
#include <vector>

#include "base/flags.h"
#include "base/log.h"
#include "gpu/backend.h"
#include "frame_costs.h"
#include "gpu_memory.h"
#include "native/texture_layers.h"
#include "render/state.h"
#include "textures.h"

ITC_FLAG_DECLARE(bool, log_memory_use);
ITC_FLAG_BOOL(layer_arrays_settled, true, "ITC",
              "Look a texture array's layers up again only when its class's textures or the "
              "texture cache change (docs/textures.md, The layer arrays' copies)");
ITC_FLAG_BOOL(layer_arrays_check, false, "ITC",
              "A debugging aid: the arrays --layer_arrays_settled would skip looked up anyway, "
              "an error logged when one had something to do");

namespace native {

namespace {

// Frames (BeginFrame) a replaced array lives on: more than the frames in
// flight, whose command buffers may still sample it.
constexpr uint64_t kRetireFrames = 8;
// Frames after an array's Grow failed before it's tried again (the class
// capped at its old capacity meanwhile).
constexpr uint64_t kGrowRetryFrames = 300;
// Frames between sweeps (State::Sweep), and how long an array's smaller
// size (or its class's emptiness) must hold before it's trimmed (or freed):
// layers a released texture had may still be drawn by a frame or two, and a
// class being reloaded may fill again.
constexpr uint64_t kSweepFrames = 60;
constexpr uint64_t kSettleFrames = 300;
// Seconds between --log_memory_use's lines.
constexpr auto kLogInterval = std::chrono::seconds(5);

// Races left (LayerArrays_RaceLeft), counted on the main thread.
std::atomic<uint64_t> g_races_left{0};

// The layers an array for `used` layers gets: those and about a quarter more
// (a multiple of 4), so a class that fills a layer at a time while a course
// streams in doesn't grow every frame; at most 4 exactly.
uint32_t CapacityFor(uint32_t used) {
  if (used <= 4) {
    return used;
  }
  return (used + used / 4 + 3) & ~3u;
}

// One past the highest layer holding a texture (0: none).
uint32_t UsedLayers(const std::vector<uint32_t>& objects) {
  uint32_t end = uint32_t(objects.size());
  while (end > 0 && objects[end - 1] == 0) {
    end--;
  }
  return end;
}

uint32_t LiveLayers(const std::vector<uint32_t>& objects) {
  return uint32_t(std::count_if(objects.begin(), objects.end(), [](uint32_t o) { return o != 0; }));
}

const char* FormatName(gpu::Format format) {
  switch (format) {
    case gpu::Format::kBC1:
      return "BC1";
    case gpu::Format::kBC2:
      return "BC2";
    case gpu::Format::kBC3:
      return "BC3";
    case gpu::Format::kBC5:
      return "BC5";
    case gpu::Format::kR8G8B8A8Unorm:
      return "RGBA8";
    case gpu::Format::kR16G16B16A16Float:
      return "RGBA16F";
    case gpu::Format::kR16G16B16A16Unorm:
      return "RGBA16";
    default:
      return nullptr;
  }
}

}  // namespace

struct LayerArrays::State {
  gpu::Backend* backend = nullptr;
  TextureCache* textures = nullptr;
  uint64_t frame = 1;
  uint32_t max_layers = 0;  // the backend's MaxArrayLayers (0: no cap)

  struct Source {
    // What the layer holds: the texture's serial (TextureCache::ImageInfo;
    // every load gets a new one), 0 for nothing. The texture may live in the
    // layer itself (TextureCache::MoveIntoLayer), so its image isn't kept.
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
    // Its last walk (View) found every layer's texture loaded: nothing to do
    // until the class's generation or the texture cache's memory generation
    // moves from what they were as that walk began.
    bool settled = false;
    uint64_t settled_class = 0, settled_memory = 0;
    bool failed = false;   // logged
    // Layers at or past it get no copy (the capacity a Grow failed at);
    // TextureLayers_Acquire gives none out past it. Lifted again at
    // retry_frame, when the Grow is tried again (a failure may be passing,
    // as memory short during a course's load).
    uint32_t limit = UINT32_MAX;
    uint64_t retry_frame = 0;
    bool limit_logged = false;
    uint64_t bytes = 0;  // the image's (MemorySize)
    // The smaller capacity a sweep found (UINT32_MAX: none; 0: the class is
    // empty) and the frame it was first found in: trimmed (or freed) once it
    // has held for kSettleFrames.
    uint32_t trim_target = UINT32_MAX;
    uint64_t trim_frame = 0;
  };
  std::vector<Array> arrays;  // by class id - 1

  struct Retired {
    gpu::Image* image;
    gpu::View* view;
    uint64_t frame;
  };
  std::vector<Retired> retired;
  uint64_t copies = 0, mismatched = 0, missing = 0, over = 0;
  uint64_t walks = 0, skips = 0;  // View's walks, and those left out (settled)
  uint64_t grown = 0, trimmed = 0, freed = 0;  // since the last TakeStats
  uint64_t moved_in = 0;  // textures that came to live in their layer (MoveIntoLayer)
  uint64_t next_sweep = 0;
  uint64_t races_left = 0;  // g_races_left as last seen
  // --log_memory_use: the last line's time, and whether the arrays changed
  // (made, grown, trimmed, freed, a race left) since their last listing.
  std::chrono::steady_clock::time_point last_log{};
  bool list_arrays = false;

  void Retire(gpu::Image* image, gpu::View* view) { retired.push_back({image, view, frame}); }
  void Destroy(const Retired& r) {
    if (r.view) {
      backend->DestroyView(r.view);
    }
    if (r.image) {
      gpu_memory::Freed(gpu_memory::Kind::kLayerArray, backend->MemorySize(r.image));
      backend->DestroyImage(r.image);
    }
  }

  // The array made again with `count` layers (more or fewer), the old ones
  // below `count` copied over.
  bool Resize(Array& a, uint32_t count) {
    a.settled = false;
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
    const uint64_t bytes = backend->MemorySize(image);
    gpu_memory::Allocated(gpu_memory::Kind::kLayerArray, bytes);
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
      // Textures living in layers that go are given their own images first
      // (copies of the layers).
      for (uint32_t i = count; i < a.capacity; i++) {
        textures->LeaveLayer(a.image, i);
      }
      backend->Use(a.image, gpu::Usage::kCopySource);
      for (uint32_t i = 0; i < std::min(a.capacity, count) && i < a.sources.size(); i++) {
        if (a.sources[i].serial) {
          backend->CopyImageLayer(a.image, i, image, i, a.levels);
        }
      }
      // Those in the layers kept live in the new array.
      textures->MoveArray(a.image, image, count);
      Retire(a.image, a.view);
    }
    backend->Use(image, gpu::Usage::kSampled);
    // Layers past the new capacity hold nothing now: copied again if a
    // texture gets them (View also checks the capacity).
    for (uint32_t i = count; i < a.sources.size(); i++) {
      a.sources[i] = {};
    }
    a.image = image;
    a.view = view;
    a.capacity = count;
    a.bytes = bytes;
    list_arrays = true;
    return true;
  }

  // Every array checked against its class: trimmed to CapacityFor its used
  // layers, or freed when the class has no texture, once that has held for
  // kSettleFrames. Only an array's top layers can go: the layers in use are
  // in the course meshes' vertices (draws/course_meshes.h). Outside a
  // render pass (copies).
  void Sweep() {
    for (uint32_t id = 1; id <= arrays.size(); id++) {
      Array& a = arrays[id - 1];
      // Arrays capped after a failed Grow are left until their retry.
      if (!a.image || a.limit != UINT32_MAX) {
        continue;
      }
      if (!TextureLayers_Class(id, a.generation, a.objects)) {
        continue;
      }
      const uint32_t used = UsedLayers(a.objects);
      uint32_t target = std::min(CapacityFor(used), a.capacity);
      if (max_layers) {
        target = std::min(target, max_layers);
      }
      // A trim must save a quarter of the array, so a class that frees and
      // takes layers doesn't make its array again and again.
      // (Small arrays: a quarter rounds down to 0, so the target must also be
      // below the capacity, or an array is made again at its own size.)
      if (target != 0 && (target >= a.capacity || target > a.capacity - a.capacity / 4)) {
        a.trim_target = UINT32_MAX;
        continue;
      }
      if (a.trim_target != target) {
        a.trim_target = target;
        a.trim_frame = frame;
        continue;
      }
      if (frame < a.trim_frame + kSettleFrames) {
        continue;
      }
      const uint32_t old_capacity = a.capacity;
      const uint64_t old_bytes = a.bytes;
      if (target == 0) {
        // Textures still living in its layers (their models released, the
        // textures still held) get their own images back.
        textures->LeaveArray(a.image);
        Retire(a.image, a.view);
        a = Array{};
        freed++;
        list_arrays = true;
        if (ITC_FLAG(log_memory_use)) {
          ITC_LOG_INFO("merged objects: class {}'s array freed ({} layers, {:.1f} MB): its "
                       "class has no texture",
                       id, old_capacity, old_bytes / 1048576.0);
        }
        continue;
      }
      a.trim_target = UINT32_MAX;
      if (!Resize(a, target)) {
        // Kept as it is (memory short): tried again by a later sweep.
        ITC_LOG_WARN("merged objects: class {}'s array couldn't be trimmed from {} to {} "
                     "layers",
                     id, old_capacity, target);
        continue;
      }
      trimmed++;
      if (ITC_FLAG(log_memory_use)) {
        ITC_LOG_INFO("merged objects: class {}'s array trimmed from {} to {} layers ({:.1f} to "
                     "{:.1f} MB)",
                     id, old_capacity, target, old_bytes / 1048576.0, a.bytes / 1048576.0);
      }
    }
  }

  // --log_memory_use: a line per array.
  void ListArrays() {
    for (uint32_t id = 1; id <= arrays.size(); id++) {
      const Array& a = arrays[id - 1];
      if (!a.image) {
        continue;
      }
      const char* name = FormatName(a.format);
      ITC_LOG_INFO("merged objects: class {}: {} {}x{}, {} levels, {} layers, {} in use (up "
                   "to layer {}), {:.1f} MB",
                   id, name ? std::string(name) : std::format("format {}", int(a.format)),
                   a.width, a.height, a.levels, a.capacity, LiveLayers(a.objects),
                   UsedLayers(a.objects), a.bytes / 1048576.0);
    }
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
  {
    ScopedCost cost(g_frame_costs.destroy_ns);
    std::erase_if(s.retired, [&](const State::Retired& r) {
      if (r.frame + kRetireFrames > s.frame) {
        return false;
      }
      s.Destroy(r);
      return true;
    });
  }
  if (!s.backend) {
    return;
  }
  const uint64_t races_left = g_races_left.load(std::memory_order_relaxed);
  if (races_left != s.races_left) {
    // A course leaves: its classes empty as its models are released (now or
    // while the next mode loads); the sweeps from here on free their arrays.
    s.races_left = races_left;
    s.next_sweep = s.frame;
    s.list_arrays = true;
  }
  if (s.frame >= s.next_sweep) {
    s.next_sweep = s.frame + kSweepFrames;
    s.Sweep();
  }
  if (ITC_FLAG(log_memory_use) && base::InfoLogEnabled()) {
    const auto now = std::chrono::steady_clock::now();
    if (now - s.last_log >= kLogInterval) {
      s.last_log = now;
      const bool list = s.list_arrays;
      s.list_arrays = false;
      ITC_LOG_INFO("merged objects: {}", TakeStats());
      if (list) {
        s.ListArrays();
      }
    }
  }
}

void LayerArrays_RaceLeft() {
  g_races_left.fetch_add(1, std::memory_order_relaxed);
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
    a.settled = false;
    TextureLayers_LimitClass(id, UINT32_MAX);
  }
  if (!TextureLayers_Class(id, a.generation, a.objects)) {
    return a.view;
  }
  const uint64_t memory = s.textures->memory_generation();
  const bool settled = a.settled && a.settled_class == a.generation &&
                       a.settled_memory == memory && s.textures->answers_stand();
  if (settled && ITC_FLAG(layer_arrays_settled) && !ITC_FLAG(layer_arrays_check)) [[likely]] {
    s.skips++;
    return a.view;
  }
  s.walks++;
  ScopedCost cost(g_frame_costs.layer_ns);
  const uint32_t costs_textures = g_frame_costs.textures;
  const uint64_t costs_bytes = g_frame_costs.texture_bytes;
  const uint64_t costs_copies = s.copies, costs_grown = s.grown;
  const uint64_t unkept = s.textures->unkept_answers();
  const uint64_t missing = s.missing, work = s.copies + s.moved_in + s.grown;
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
    if (source.serial == info.serial && layer < a.capacity) {
      // Up to date: the texture lives in the layer from now on if it still
      // has an image of its own (stored once).
      if (!info.in_layer && s.textures->MoveIntoLayer(fetch, info.serial, a.image, layer)) {
        s.moved_in++;
      }
      continue;
    }
    if (!ended) {
      end_pass();
      ended = true;
    }
    if (layer >= a.capacity) {
      // Room for the class's used layers and about a quarter more, never past
      // the cap (layer is used and below it, so the size still holds it).
      uint32_t count = CapacityFor(UsedLayers(a.objects));
      count = std::min(count, a.limit);
      if (s.max_layers) {
        count = std::min(count, s.max_layers);
      }
      if (!s.Resize(a, count)) {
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
      s.grown++;
      // Its trim (if one was pending) is looked at again.
      a.trim_target = UINT32_MAX;
      // The texture may have lived in the old array (now moved).
      if (!s.textures->GetImage(fetch, stage, info)) {
        s.missing++;
        continue;
      }
    }
    if (info.in_layer && info.image == a.image) {
      // The same texture in another layer of this array (two objects with
      // the same words): taken out of it first, so a copy doesn't read and
      // write one image.
      s.textures->LeaveLayer(a.image, info.layer);
      if (!s.textures->GetImage(fetch, stage, info) || info.in_layer) {
        s.missing++;
        continue;
      }
    }
    // A texture living in this layer (another object's, released) gets its
    // own image back before the layer is written.
    s.textures->LeaveLayer(a.image, layer);
    s.backend->Use(info.image, gpu::Usage::kCopySource);
    s.backend->Use(a.image, gpu::Usage::kCopyDest);
    s.backend->CopyImageLayer(info.image, info.layer, a.image, layer, a.levels);
    s.backend->Use(info.image, gpu::Usage::kSampled);
    s.backend->Use(a.image, gpu::Usage::kSampled);
    source = {info.serial};
    s.copies++;
    if (!info.in_layer && s.textures->MoveIntoLayer(fetch, info.serial, a.image, layer)) {
      s.moved_in++;
    }
  }
  g_frame_costs.layer_textures += g_frame_costs.textures - costs_textures;
  g_frame_costs.layer_bytes += g_frame_costs.texture_bytes - costs_bytes;
  g_frame_costs.layer_copies += uint32_t(s.copies - costs_copies);
  g_frame_costs.layer_grown += uint32_t(s.grown - costs_grown);
  if (settled && (s.missing != missing || s.copies + s.moved_in + s.grown != work))
      [[unlikely]] {
    static int logged = 0;
    if (logged++ < 40) {
      ITC_LOG_ERROR("layer arrays check: class {} had something to do while settled", id);
    }
  }
  // A texture not loaded (staging full), or one whose reload waits, is
  // looked up again next frame.
  a.settled = s.missing == missing && s.textures->unkept_answers() == unkept;
  a.settled_class = a.generation;
  a.settled_memory = memory;
  return a.view;
}

std::string LayerArrays::TakeStats() {
  State& s = *state_;
  uint32_t arrays = 0, layers = 0, live = 0;
  uint64_t bytes = 0;
  for (const State::Array& a : s.arrays) {
    if (!a.image) {
      continue;
    }
    arrays++;
    layers += a.capacity;
    live += LiveLayers(a.objects);
    bytes += a.bytes;
  }
  std::string text = std::format(
      "arrays {}, {} layers ({} in use), {:.1f} MB; {} textures stored only in their layer ({} "
      "moved in, {} copied back out); {} copies, {} missing, {} mismatched, {} over the cap; {} "
      "grown, {} trimmed, {} freed; {} walks, {} left out",
      arrays, layers, live, bytes / 1048576.0, s.textures ? s.textures->TexturesInLayers() : 0,
      s.moved_in, s.textures ? s.textures->TakeLayerLeaves() : 0, s.copies, s.missing, s.mismatched, s.over, s.grown, s.trimmed, s.freed,
      s.walks, s.skips);
  s.copies = s.missing = s.mismatched = s.over = 0;
  s.grown = s.trimmed = s.freed = s.moved_in = 0;
  s.walks = s.skips = 0;
  return text;
}

}  // namespace native
