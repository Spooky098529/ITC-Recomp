// The course's sections drawn a vertex shader at a time (merged_draws.h).

#include "merged_draws.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cstring>
#include <map>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

#include "base/flags.h"
#include "base/hash.h"
#include "base/log.h"
#include "generated_merged_shaders.h"
#include "gpu/backend.h"
#include "gpu_memory.h"
#include "guest.h"
#include "render/state.h"
#include "shader_ports.h"
#include "shaders.h"
#include "state.h"
#include "textures.h"

ITC_FLAG_INT32(merged_driver_probe, 0, "ITC",
               "A debugging aid: cycle the merged draws through six changes, this many "
               "seconds each, logged (MergedDraws::ProbePhase), to find what the driver's "
               "work follows; 0: off");

ITC_FLAG_BOOL(merged_anisotropy, true, "ITC",
              "The merged draws' samplers keep their materials' anisotropic filtering; "
              "false samples them trilinear instead (a test for the GTX 550 Ti's signs, "
              "which read wrong through an anisotropic sampler from the texture arrays)");

ITC_FLAG_BOOL(log_merged_samplers, false, "ITC",
              "A debugging aid: each run's sampler states (the material table's sampler "
              "index) logged with the materials' base textures, the first 40 runs with more "
              "than one sampler");

ITC_FLAG_INT32(merged_debug_view, 0, "ITC",
               "A debugging aid: the merged course shader draws a part of its color "
               "instead (course_merged.frag): 1 base texture, 2 vertex color, 3 diffuse "
               "light, 4 specular light, 5 projected light and shade, 6 base texture's array, "
               "layer and sampler, 7 base texture's level 0, 8 material number (r) and "
               "primitive ID's low and high bytes (g, b), each / 255, 9 view 8 without the "
               "shader's discards (cull and alpha test); 0: off");

namespace native {

int MergedDraws::DebugView() { return ITC_FLAG(merged_debug_view); }

int MergedDraws::ProbePhase() {
  const int seconds = ITC_FLAG(merged_driver_probe);
  if (seconds <= 0) {
    return -1;
  }
  static const auto start = std::chrono::steady_clock::now();
  static std::atomic<int> logged{-1};
  const auto elapsed =
      std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - start)
          .count();
  const int phase = int((elapsed / seconds) % 6);
  if (logged.exchange(phase) != phase) {
    static const char* const kNames[] = {"as usual", "no material table writes",
                                         "one array view in all slots",
                                         "later runs with the first run's bindings",
                                         "merged draws not drawn",
                                         "merged draws one triangle a run"};
    ITC_LOG_INFO("merged driver probe: phase {} ({})", phase, kNames[phase]);
  }
  return phase;
}

namespace {

// course_merged.frag's feature bits beside the shader's own
// (kMergedPixelShaders): the material's states.
constexpr uint32_t kAlphaTest = 1u << 12;
constexpr uint32_t kCullBack = 1u << 13;
constexpr uint32_t kCullFront = 1u << 14;
constexpr uint32_t kTx1 = 1u << 4;
constexpr uint32_t kBtx0 = 1u << 11;
constexpr uint32_t kTexelsPerMaterial = 6;
// car_merged.frag's (the variants' defines from compile_game.py's
// CAR_FEATURES; the states here).
constexpr uint32_t kCarTx0 = 1u << 2;
constexpr uint32_t kCarTx1 = 1u << 3;
constexpr uint32_t kCarEnvSphere = 1u << 17;
constexpr uint32_t kCarAlphaTest = 1u << 26;
constexpr uint32_t kCarCullBack = 1u << 27;
constexpr uint32_t kCarCullFront = 1u << 28;
constexpr uint32_t kCarTexelsPerMaterial = 9;
constexpr uint32_t kPrimitiveRow = 4096;
constexpr uint32_t kNoTexture = 0xFF;  // sample_array's default: 0
// Frames an image no longer drawn with is kept (frames in flight, and the
// tick replay's kept frames drawing from what a tick recorded).
constexpr uint64_t kRetireFrames = 16;
constexpr uint64_t kStagingBytes = 4u << 20;
// The frame's material tables: one RGBA32F 2D array a frame in flight, made
// at start-up, a layer a merged draw's table (its materials in a row; at most
// 256 materials of 9 texels). A frame needing more layers falls back to a
// table image of its own (GetTable).
constexpr uint32_t kTableWidth = 256 * kCarTexelsPerMaterial;
constexpr uint32_t kTableLayers = 384;

std::atomic<bool> g_supported{false};
std::mutex g_vertex_mutex;
std::unordered_set<uint32_t> g_vertex_objects;

}  // namespace

bool MergedDrawsSupported() { return g_supported.load(std::memory_order_relaxed); }
void SetMergedDrawsSupported(bool supported) { g_supported.store(supported); }

struct MergedDraws::State {
  gpu::Backend* backend = nullptr;
  TextureCache* textures = nullptr;
  uint64_t frame_number = 0;
  uint32_t frame_slot = 0;

  struct Material {
    uint32_t end = 0;
    bool car = false;  // a car part's (car_merged.frag), else the course's
    uint64_t pixel_hash = 0;
    // tx0, tx1, btx0 (their stages' descriptors); a car's tx0, tx1 and
    // spheretx0 (stages 0, 1, 6)
    uint32_t fetch[3][6] = {};
    render::SamplerState sampler[3];
    float vertex[3][4] = {};  // c9, c10, c13
    float pixel[3][4] = {};   // c64, c66, c67
    float car_pixel[5][4] = {};  // a car's c63-c67
    bool alpha_test = false;
    gpu::CompareOp alpha_func = gpu::CompareOp::kAlways;
    float alpha_ref = 0.0f;
    gpu::CullMode cull = gpu::CullMode::kNone;
    bool front_clockwise = true;  // its winding (CullMode's bit 2)
  };
  std::vector<Material> materials;
  // A car draw's parts (TakePart): each part's c0-c7 and their sources (the
  // kept frame's patches), by its number in the segment.
  float car_parts[kCarParts][8][4] = {};
  uint32_t car_part_sources[kCarParts][8] = {};
  uint32_t car_parts_taken = 0;  // a bit a part, since the last draw
  uint32_t car_parts_drawn = 0;  // the bits the draw being made took (Clear)

  // The pixel shaders' hashes by what the draw reads from the object.
  struct PixelKey {
    uint32_t object, address, size;
    bool operator==(const PixelKey&) const = default;
  };
  struct PixelKeyHash {
    size_t operator()(const PixelKey& k) const {
      return size_t(base::Hash64(&k, sizeof(k)));
    }
  };
  std::unordered_map<PixelKey, uint64_t, PixelKeyHash> pixel_hashes;
  std::unordered_map<uint64_t, const MergedPixelShader*> pixel_rows;
  std::map<uint64_t, std::unique_ptr<TranslatedShader>> pixel_shaders;

  // A texture array: a format, size, levels and view swizzle.
  struct ArrayKey {
    gpu::Format format;
    uint32_t width, height, levels;
    gpu::Swizzle components[4];
    bool operator==(const ArrayKey&) const = default;
  };
  struct Layer {
    gpu::Image* source = nullptr;  // what it holds (by its image and serial)
    uint64_t serial = 0;
    uint64_t used = 0;  // the frame it was last drawn with
  };
  struct Array {
    ArrayKey key{};
    gpu::Image* image = nullptr;
    gpu::View* view = nullptr;
    std::vector<Layer> layers;  // its capacity
    uint64_t used = 0;
  };
  std::vector<std::unique_ptr<Array>> arrays;
  struct SourceKey {
    gpu::Image* image;
    uint64_t serial;
    bool operator==(const SourceKey&) const = default;
  };
  struct SourceKeyHash {
    size_t operator()(const SourceKey& k) const {
      return size_t(base::Hash64(&k, sizeof(k)));
    }
  };
  std::unordered_map<SourceKey, std::pair<Array*, uint32_t>, SourceKeyHash> placed;

  // Tables, by their contents' hash.
  struct Table {
    gpu::Image* image = nullptr;
    gpu::View* view = nullptr;
    uint64_t used = 0;
  };
  std::unordered_map<uint64_t, Table> material_tables, primitive_tables;

  struct Retired {
    gpu::Image* image;
    gpu::View* view;
    uint64_t frame;
  };
  std::vector<Retired> retired;

  struct Staging {
    gpu::Buffer* buffer = nullptr;
    uint8_t* mapped = nullptr;
    uint64_t used = 0;
  };
  std::vector<Staging> staging;

  // The frames' material tables (kTableWidth, kTableLayers), by frame slot,
  // and the layers this frame wrote, by their rows' hash.
  struct FrameTable {
    gpu::Image* image = nullptr;
    gpu::View* view = nullptr;
    uint32_t next = 0;
    std::unordered_map<uint64_t, uint32_t> written;
  };
  std::vector<FrameTable> frame_tables;
  // The prepared draw's material rows when in the registers (RegisterRows).
  std::vector<float> register_rows;
  // The prepared draw's cull (PreparedCull) and alpha test.
  bool prepared_common_cull = false, prepared_front_clockwise = true, prepared_alpha = false;
  gpu::CullMode prepared_cull = gpu::CullMode::kNone;

  // A material table's rows written into this frame's table: its view, and
  // the layer in `layer`; null when the frame's table is full.
  gpu::View* PutMaterialTable(uint64_t hash, uint32_t texels, const void* data, uint32_t& layer) {
    FrameTable& f = frame_tables[frame_slot];
    if (!f.view || texels > kTableWidth) {
      return nullptr;
    }
    if (auto it = f.written.find(hash); it != f.written.end()) {
      layer = it->second;
      return f.view;
    }
    if (f.next > 0 && MergedDraws::ProbePhase() == 1) [[unlikely]] {
      layer = 0;
      return f.view;
    }
    const uint64_t bytes = uint64_t(texels) * 16;
    Staging& st = staging[frame_slot];
    if (f.next >= kTableLayers || st.used + bytes > kStagingBytes) {
      return nullptr;
    }
    std::memcpy(st.mapped + st.used, data, size_t(bytes));
    gpu::ImageUpload upload;
    upload.offset = st.used;
    upload.width = texels;
    upload.height = 1;
    upload.layer = f.next;
    backend->UploadImage(st.buffer, f.image, &upload, 1);
    st.used += (bytes + 255) & ~uint64_t(255);
    layer = f.next++;
    f.written.emplace(hash, layer);
    return f.view;
  }

  struct Stats {
    uint64_t draws = 0, runs = 0, materials = 0, copies = 0, unknown_pixel = 0,
             missing_texture = 0, failed = 0, unread = 0, alpha_func = 0, sphere_differs = 0,
             own_tables = 0, tables_made = 0, in_registers = 0, culled = 0, no_discard = 0;
  } stats;
  // The last car draw's sphere map (Prepare).
  uint32_t car_sphere[6] = {};
  render::SamplerState car_sphere_sampler;
  bool car_sphere_valid = false;
  uint64_t logged_frame = 0;

  void Retire(gpu::Image* image, gpu::View* view) {
    retired.push_back({image, view, frame_number});
  }
  void DestroyRetired(bool all) {
    std::erase_if(retired, [&](const Retired& r) {
      if (!all && r.frame + kRetireFrames > frame_number) {
        return false;
      }
      if (r.view) {
        backend->DestroyView(r.view);
      }
      if (r.image) {
        gpu_memory::Freed(gpu_memory::Kind::kImage, backend->MemorySize(r.image));
        backend->DestroyImage(r.image);
      }
      return true;
    });
  }
  gpu::Image* NewImage(const gpu::ImageDesc& desc) {
    gpu::Image* image = backend->CreateImage(desc);
    if (image) {
      gpu_memory::Allocated(gpu_memory::Kind::kImage, backend->MemorySize(image));
    }
    return image;
  }

  uint64_t PixelHash(uint32_t object) {
    if (!object) {
      return 0;
    }
    const uint32_t address = guest::LoadU32(object + 24);
    const uint32_t size = guest::LoadU32(object + 64);
    const PixelKey key{object, address, size};
    auto it = pixel_hashes.find(key);
    if (it != pixel_hashes.end()) {
      return it->second;
    }
    const uint64_t hash =
        MicrocodeHash(PhysicalHostAddress(GpuPhysicalAddress(address)), size);
    pixel_hashes.emplace(key, hash);
    return hash;
  }
  std::unordered_map<uint64_t, const MergedPixelShader*> car_rows;
  const MergedPixelShader* PixelRow(uint64_t hash, bool car = false) {
    auto& rows = car ? car_rows : pixel_rows;
    if (rows.empty()) {
      if (car) {
        for (const MergedPixelShader& row : kCarMergedPixelShaders) {
          rows[row.hash] = &row;
        }
      } else {
        for (const MergedPixelShader& row : kMergedPixelShaders) {
          rows[row.hash] = &row;
        }
      }
    }
    auto it = rows.find(hash);
    return it == rows.end() ? nullptr : it->second;
  }

  // The texture's place in an array, copied there first if new; false if
  // it can't be had.
  bool Place(const uint32_t fetch[6], uint32_t stage, const std::function<void()>& end_pass,
             Array*& array, uint32_t& layer) {
    TextureCache::ImageInfo info;
    if (!textures->GetImage(fetch, stage, info) || info.levels == 0 || info.levels > 16) {
      return false;
    }
    if (auto it = placed.find({info.image, info.serial}); it != placed.end()) {
      array = it->second.first;
      layer = it->second.second;
      Layer& l = array->layers[layer];
      if (l.source == info.image && l.serial == info.serial) {
        l.used = frame_number;
        array->used = frame_number;
        return true;
      }
      placed.erase(it);  // its layer was taken since
    }
    ArrayKey key{info.format, info.width, info.height, info.levels, {}};
    std::copy(std::begin(info.components), std::end(info.components), key.components);
    Array* found = nullptr;
    for (auto& a : arrays) {
      if (a->key == key) {
        found = a.get();
        break;
      }
    }
    if (!found) {
      arrays.push_back(std::make_unique<Array>());
      found = arrays.back().get();
      found->key = key;
    }
    // A free layer: never used, or not drawn with for a while.
    uint32_t free_layer = UINT32_MAX;
    for (uint32_t i = 0; i < found->layers.size(); i++) {
      const Layer& l = found->layers[i];
      if (!l.source || l.used + kRetireFrames <= frame_number) {
        free_layer = i;
        break;
      }
    }
    end_pass();
    if (free_layer == UINT32_MAX) {
      // Grown (doubled), the old layers copied over.
      const uint32_t old_count = uint32_t(found->layers.size());
      const uint32_t count = std::max(old_count * 2, 8u);
      gpu::ImageDesc desc;
      desc.type = gpu::ImageType::k2DArray;
      desc.format = key.format;
      desc.width = key.width;
      desc.height = key.height;
      desc.layers = count;
      desc.levels = key.levels;
      desc.usage = gpu::kImageSampled | gpu::kImageCopyDest | gpu::kImageCopySource;
      gpu::Image* image = NewImage(desc);
      if (!image) {
        return false;
      }
      gpu::ViewDesc view_desc;
      view_desc.type = gpu::ImageType::k2DArray;
      std::copy(std::begin(key.components), std::end(key.components), view_desc.swizzle);
      gpu::View* view = backend->CreateView(image, view_desc);
      if (!view) {
        backend->DestroyImage(image);
        return false;
      }
      backend->Use(image, gpu::Usage::kUndefined);
      backend->Use(image, gpu::Usage::kCopyDest);
      if (found->image) {
        backend->Use(found->image, gpu::Usage::kCopySource);
        for (uint32_t i = 0; i < old_count; i++) {
          if (found->layers[i].source) {
            backend->CopyImageLayer(found->image, i, image, i, key.levels);
          }
        }
        Retire(found->image, found->view);
      }
      found->image = image;
      found->view = view;
      found->layers.resize(count);
      free_layer = old_count;
    }
    Layer& l = found->layers[free_layer];
    if (l.source) {
      placed.erase({l.source, l.serial});
    }
    backend->Use(info.image, gpu::Usage::kCopySource);
    backend->Use(found->image, gpu::Usage::kCopyDest);
    backend->CopyImageLayer(info.image, 0, found->image, free_layer, key.levels);
    backend->Use(info.image, gpu::Usage::kSampled);
    backend->Use(found->image, gpu::Usage::kSampled);
    stats.copies++;
    l = {info.image, info.serial, frame_number};
    found->used = frame_number;
    placed[{info.image, info.serial}] = {found, free_layer};
    array = found;
    layer = free_layer;
    return true;
  }

  // A table image of `texels` (RGBA32F: 4 floats each, else R32F) uploaded
  // from `data`, kept by `hash`.
  gpu::View* GetTable(std::unordered_map<uint64_t, Table>& tables, uint64_t hash, bool rgba,
                      uint32_t width, uint32_t height, const void* data) {
    Table& t = tables[hash];
    if (t.view) {
      t.used = frame_number;
      return t.view;
    }
    const uint64_t bytes = uint64_t(width) * height * (rgba ? 16 : 4);
    Staging& st = staging[frame_slot];
    if (st.used + bytes > kStagingBytes) {
      tables.erase(hash);
      return nullptr;
    }
    gpu::ImageDesc desc;
    desc.type = gpu::ImageType::k2DArray;
    desc.format = rgba ? gpu::Format::kR32G32B32A32Float : gpu::Format::kR32Float;
    desc.width = width;
    desc.height = height;
    desc.usage = gpu::kImageSampled | gpu::kImageCopyDest;
    stats.tables_made++;
    t.image = NewImage(desc);
    if (!t.image) {
      tables.erase(hash);
      return nullptr;
    }
    gpu::ViewDesc view_desc;
    view_desc.type = gpu::ImageType::k2DArray;
    t.view = backend->CreateView(t.image, view_desc);
    if (!t.view) {
      backend->DestroyImage(t.image);
      tables.erase(hash);
      return nullptr;
    }
    std::memcpy(st.mapped + st.used, data, size_t(bytes));
    gpu::ImageUpload upload;
    upload.offset = st.used;
    upload.width = width;
    upload.height = height;
    backend->UploadImage(st.buffer, t.image, &upload, 1);
    st.used += (bytes + 255) & ~uint64_t(255);
    t.used = frame_number;
    return t.view;
  }

  void RetireUnused(std::unordered_map<uint64_t, Table>& tables) {
    std::erase_if(tables, [&](auto& entry) {
      Table& t = entry.second;
      if (t.used + kRetireFrames > frame_number) {
        return false;
      }
      Retire(t.image, t.view);
      return true;
    });
  }
};

MergedDraws::MergedDraws() : state_(std::make_unique<State>()) {}
MergedDraws::~MergedDraws() {
  if (state_->backend) {
    for (auto& a : state_->arrays) {
      state_->Retire(a->image, a->view);
    }
    for (auto* tables : {&state_->material_tables, &state_->primitive_tables}) {
      for (auto& [hash, t] : *tables) {
        state_->Retire(t.image, t.view);
      }
    }
    state_->DestroyRetired(true);
    for (State::Staging& st : state_->staging) {
      state_->backend->DestroyBuffer(st.buffer);
    }
    for (State::FrameTable& f : state_->frame_tables) {
      if (f.view) {
        state_->backend->DestroyView(f.view);
      }
      if (f.image) {
        gpu_memory::Freed(gpu_memory::Kind::kImage, state_->backend->MemorySize(f.image));
        state_->backend->DestroyImage(f.image);
      }
    }
  }
}

bool MergedDraws::Init(gpu::Backend& backend, TextureCache& textures, uint32_t frames_in_flight) {
  State& s = *state_;
  s.backend = &backend;
  s.textures = &textures;
  s.staging.resize(frames_in_flight);
  for (State::Staging& st : s.staging) {
    st.buffer = backend.CreateBuffer({kStagingBytes, gpu::kBufferCopySource, true});
    if (!st.buffer) {
      return false;
    }
    st.mapped = backend.Mapped(st.buffer);
    gpu_memory::Allocated(gpu_memory::Kind::kStaging, backend.MemorySize(st.buffer));
  }
  s.frame_tables.resize(frames_in_flight);
  for (State::FrameTable& f : s.frame_tables) {
    gpu::ImageDesc desc;
    desc.type = gpu::ImageType::k2DArray;
    desc.format = gpu::Format::kR32G32B32A32Float;
    desc.width = kTableWidth;
    desc.height = 1;
    desc.layers = kTableLayers;
    desc.usage = gpu::kImageSampled | gpu::kImageCopyDest;
    f.image = s.NewImage(desc);
    if (f.image) {
      gpu::ViewDesc view_desc;
      view_desc.type = gpu::ImageType::k2DArray;
      f.view = backend.CreateView(f.image, view_desc);
    }
    if (!f.view) {
      ITC_LOG_WARN("merged draws: no frame material table; each draw makes its own");
    }
  }
  return true;
}

void MergedDraws::BeginFrame(uint32_t frame_index) {
  std::memset(state_->car_part_sources, 0, sizeof(state_->car_part_sources));
  state_->car_parts_taken = 0;
  State& s = *state_;
  s.frame_number++;
  s.frame_slot = frame_index % uint32_t(s.staging.size());
  s.staging[s.frame_slot].used = 0;
  s.frame_tables[s.frame_slot].next = 0;
  s.frame_tables[s.frame_slot].written.clear();
  s.RetireUnused(s.material_tables);
  s.RetireUnused(s.primitive_tables);
  s.DestroyRetired(false);
  if ((s.stats.draws || s.stats.failed) && s.frame_number >= s.logged_frame + 300) {
    s.logged_frame = s.frame_number;
    size_t layers = 0;
    for (auto& a : s.arrays) {
      layers += a->layers.size();
    }
    ITC_LOG_INFO("merged draws: {} draws in {} runs of {} materials; {} arrays of {} layers, {} "
                 "copies; {} unknown pixel shaders, {} textures missing, {} reads the vertex "
                 "shader lacks, {} other alpha tests, {} car sphere maps not the draw's, {} "
                 "failed, {} tables outside the frame's, {} table images made, {} frames, {} "
                 "with their rows in registers, {} culled by the pipeline, {} without discards",
                 s.stats.draws, s.stats.runs, s.stats.materials, s.arrays.size(), layers,
                 s.stats.copies, s.stats.unknown_pixel, s.stats.missing_texture, s.stats.unread,
                 s.stats.alpha_func, s.stats.sphere_differs, s.stats.failed,
                 s.stats.own_tables, s.stats.tables_made, s.frame_number,
                 s.stats.in_registers, s.stats.culled, s.stats.no_discard);
  }
}

void MergedDraws::TakePart(uint32_t number) {
  if (number >= kCarParts) {
    return;
  }
  State& s = *state_;
  const render::Constants& c = render::ShaderConstants();
  std::memcpy(s.car_parts[number], c.floats[0][0], sizeof(s.car_parts[number]));
  for (uint32_t r = 0; r < 8; r++) {
    s.car_part_sources[number][r] = render::ConstantSource(0, r);
  }
  s.car_parts_taken |= 1u << number;
}

bool MergedDraws::CarPart(uint32_t number, const float (*&registers)[4],
                          const uint32_t*& sources) const {
  registers = state_->car_parts[number % kCarParts];
  sources = state_->car_part_sources[number % kCarParts];
  return (state_->car_parts_drawn >> (number % kCarParts) & 1) != 0;
}

void MergedDraws::Take(uint32_t number, uint32_t end, bool car) {
  State& s = *state_;
  if (number == 0) {
    s.materials.clear();
  }
  if (number != s.materials.size() || (number != 0 && s.materials[0].car != car)) {
    s.materials.clear();  // a marker out of order: the draw isn't merged
    return;
  }
  State::Material& m = s.materials.emplace_back();
  m.end = end;
  m.car = car;
  m.pixel_hash = s.PixelHash(render::BoundResources().pixel_shader);
  if (car) {
    // tx0, tx1 and the sphere map at their stages; c9, c10, c13 and c63-c67.
    const uint32_t car_stages[3] = {0, 1, 6};
    for (uint32_t t = 0; t < 3; t++) {
      std::memcpy(m.fetch[t], render::TextureDescriptor(car_stages[t]), 24);
      m.sampler[t] = render::StageSampler(car_stages[t]);
    }
    const render::Constants& c = render::ShaderConstants();
    std::memcpy(m.vertex[0], c.floats[0][9], 16);
    std::memcpy(m.vertex[1], c.floats[0][10], 16);
    std::memcpy(m.vertex[2], c.floats[0][13], 16);
    for (uint32_t k = 0; k < 5; k++) {
      std::memcpy(m.car_pixel[k], c.floats[1][63 + k], 16);
    }
    const render::RenderStates& states = render::States();
    m.alpha_test = states.alpha_test;
    m.alpha_func = states.alpha_func;
    m.alpha_ref = states.alpha_ref;
    m.cull = states.cull;
    m.front_clockwise = states.front_clockwise;
    return;
  }
  const MergedPixelShader* row = s.PixelRow(m.pixel_hash);
  const uint32_t features = row ? row->features : 0;
  // tx0 at stage 0; tx1 at 1; btx0 at 2 with tx1, else at 1.
  const uint32_t stages[3] = {0, 1, (features & kTx1) ? 2u : 1u};
  for (uint32_t t = 0; t < 3; t++) {
    std::memcpy(m.fetch[t], render::TextureDescriptor(stages[t]), 24);
    m.sampler[t] = render::StageSampler(stages[t]);
  }
  const render::Constants& c = render::ShaderConstants();
  std::memcpy(m.vertex[0], c.floats[0][9], 16);
  std::memcpy(m.vertex[1], c.floats[0][10], 16);
  std::memcpy(m.vertex[2], c.floats[0][13], 16);
  std::memcpy(m.pixel[0], c.floats[1][64], 16);
  std::memcpy(m.pixel[1], c.floats[1][66], 16);
  std::memcpy(m.pixel[2], c.floats[1][67], 16);
  const render::RenderStates& states = render::States();
  m.alpha_test = states.alpha_test;
  m.alpha_func = states.alpha_func;
  m.alpha_ref = states.alpha_ref;
  m.cull = states.cull;
  m.front_clockwise = states.front_clockwise;
}

bool MergedDraws::pending() const { return !state_->materials.empty(); }

bool MergedDraws::CarSphere(const uint32_t*& fetch, render::SamplerState& sampler) const {
  if (!state_->car_sphere_valid) {
    return false;
  }
  fetch = state_->car_sphere;
  sampler = state_->car_sphere_sampler;
  return true;
}
bool MergedDraws::car() const {
  return !state_->materials.empty() && state_->materials[0].car;
}

void MergedDraws::NoteVertexShader(uint32_t object) {
  std::lock_guard lock(g_vertex_mutex);
  g_vertex_objects.insert(object);
}

bool MergedDraws::KnownVertexShader(uint32_t object) {
  std::lock_guard lock(g_vertex_mutex);
  return g_vertex_objects.contains(object);
}

const std::vector<float>& MergedDraws::RegisterRows() const { return state_->register_rows; }
bool MergedDraws::PreparedCull(gpu::CullMode& cull, bool& front_clockwise) const {
  cull = state_->prepared_cull;
  front_clockwise = state_->prepared_front_clockwise;
  return state_->prepared_common_cull;
}
bool MergedDraws::PreparedAlphaTest() const { return state_->prepared_alpha; }

const CarPartVertexShader* MergedDraws::FindCarPart(uint64_t port_hash) {
  for (const CarPartVertexShader& row : kCarPartVertexShaders) {
    if (row.hash == port_hash) {
      return &row;
    }
  }
  return nullptr;
}

namespace {
// A shader object's microcode hash, 0 if its address and size (a pixel
// shader's +24 and +64, a vertex shader's +48 and +600, as Passes::Draw reads
// them) don't lie in the physical memory.
uint64_t ObjectMicrocodeHash(uint32_t object, uint32_t address_at, uint32_t size_at) {
  if (!object) {
    return 0;
  }
  const uint32_t physical = GpuPhysicalAddress(guest::LoadU32(object + address_at));
  const uint32_t size = guest::LoadU32(object + size_at);
  if (size == 0 || size > kPhysicalMemorySize || physical > kPhysicalMemorySize - size) {
    static int logged = 0;
    if (logged++ < 8) {
      ITC_LOG_WARN("merged draws: shader object {:08X}: microcode {:08X} of {} bytes outside "
                      "the physical memory, not hashed",
                      object, physical, size);
    }
    return 0;
  }
  return MicrocodeHash(PhysicalHostAddress(physical), size);
}
}  // namespace

uint64_t MergedDraws::ShaderHash(uint32_t object) { return ObjectMicrocodeHash(object, 24, 64); }

uint64_t MergedDraws::VertexShaderHash(uint32_t object) {
  return ObjectMicrocodeHash(object, 48, 600);
}

bool MergedDraws::CarPixelShader(uint32_t object) {
  const uint64_t hash = ObjectMicrocodeHash(object, 24, 64);
  if (!hash) {
    return false;
  }
  for (const MergedPixelShader& row : kCarMergedPixelShaders) {
    if (row.hash == hash) {
      return true;
    }
  }
  return false;
}

std::string MergedDraws::Describe() const {
  std::string out;
  uint32_t n = 0;
  for (const State::Material& m : state_->materials) {
    const MergedPixelShader* row = state_->PixelRow(m.pixel_hash, m.car);
    out += std::format(
        "[{} end {} ps {:016X} features {:X} tex {:08X} {:08X} {:08X} c9 {} {} {} {} c10 {} {} "
        "{} {} c13 {} {} {} {} c64 {} {} {} {} c66 {} {} {} {} c67 {} {} {} {} alpha {} {} {} "
        "cull {}] ",
        n++, m.end, m.pixel_hash, row ? row->features : 0, m.fetch[0][1], m.fetch[1][1],
        m.fetch[2][1], m.vertex[0][0], m.vertex[0][1], m.vertex[0][2], m.vertex[0][3],
        m.vertex[1][0], m.vertex[1][1], m.vertex[1][2], m.vertex[1][3], m.vertex[2][0],
        m.vertex[2][1], m.vertex[2][2], m.vertex[2][3], m.pixel[0][0], m.pixel[0][1],
        m.pixel[0][2], m.pixel[0][3], m.pixel[1][0], m.pixel[1][1], m.pixel[1][2],
        m.pixel[1][3], m.pixel[2][0], m.pixel[2][1], m.pixel[2][2], m.pixel[2][3],
        m.alpha_test, uint32_t(m.alpha_func), m.alpha_ref,
        uint32_t(m.cull) | (m.front_clockwise ? 4u : 0u));
    if (m.car) {
      out += "car";
      for (const auto& c : m.car_pixel) {
        out += std::format(" ({} {} {} {})", c[0], c[1], c[2], c[3]);
      }
      out += " ";
    }
  }
  return out;
}
void MergedDraws::Clear() {
  state_->materials.clear();
  state_->car_parts_drawn = state_->car_parts_taken;  // its constants come after
  state_->car_parts_taken = 0;
}

const MergedVertexShader* MergedDraws::FindVertex(uint64_t port_hash) {
  for (const MergedVertexShader& row : kMergedVertexShaders) {
    if (row.hash == port_hash) {
      return &row;
    }
  }
  return nullptr;
}

TranslatedShader* MergedDraws::Pixel(uint32_t layout, uint32_t interpolator_mask, bool car,
                                     bool discard) {
  State& s = *state_;
  auto& shader = s.pixel_shaders[uint64_t(layout) << 32 | uint64_t(car) << 31 |
                                 uint64_t(!discard) << 30 | interpolator_mask];
  if (!shader) {
    auto made = std::make_unique<TranslatedShader>();
    if (!MakeMergedPixel(layout, interpolator_mask, *made, car, discard)) {
      ITC_LOG_ERROR("merged draws: the merged pixel shader for layout {} couldn't be made",
                    layout);
      return nullptr;
    }
    // "MERGE", the layout's byte, the mask (the layout once ORed into the
    // "D" of "MERGED": layouts 0 and 4, 1 and 5... shared a hash, and so a
    // pipeline, one drawing with the other's interpolators: black).
    // The car's: "MERGC"; without discards "MERGF" and "MERGD".
    made->hash = made->port_hash = (car ? 0x4D45524743000000ull : 0x4D45524745000000ull) +
                                   (discard ? 0 : 0x1000000ull) |
                                   uint64_t(layout & 0xFF) << 16 | (interpolator_mask & 0xFFFF);
    shader = std::move(made);
  }
  return shader.get();
}

bool MergedDraws::Prepare(uint32_t primitives, uint32_t outputs, gpu::View* dummy,
                          const std::function<void()>& end_pass, std::vector<Run>& runs) {
  State& s = *state_;
  runs.clear();
  const std::vector<State::Material>& materials = s.materials;
  if (materials.empty() || materials.back().end != primitives) {
    s.stats.failed++;
    if (s.stats.failed <= 5) {
      ITC_LOG_ERROR("merged draws: {} materials ending at {}, for a draw of {} primitives",
                    materials.size(), materials.empty() ? 0 : materials.back().end, primitives);
    }
    return false;
  }
  s.stats.draws++;
  s.stats.materials += materials.size();
  const uint32_t count = uint32_t(materials.size());
  // Each material's textures placed, and its sampler states.
  struct Placed {
    State::Array* array[3] = {};
    uint32_t layer[3] = {};
    bool used[3] = {};
  };
  std::vector<Placed> placed(count);
  std::vector<uint32_t> features(count);
  const bool car = materials[0].car;
  s.car_sphere_valid = false;
  const uint32_t alpha_test_bit = car ? kCarAlphaTest : kAlphaTest;
  const uint32_t cull_back_bit = car ? kCarCullBack : kCullBack;
  const uint32_t cull_front_bit = car ? kCarCullFront : kCullFront;
  // The faces each material culls with the merged draw's front clockwise
  // (passes.cpp): a material whose front is counter-clockwise (mirrored
  // pieces) culls the other side. One for them all is the pipeline's.
  auto clockwise_cull = [](const State::Material& mat) {
    if (mat.cull == gpu::CullMode::kBack || mat.cull == gpu::CullMode::kFront) {
      const bool back = (mat.cull == gpu::CullMode::kBack) == mat.front_clockwise;
      return back ? gpu::CullMode::kBack : gpu::CullMode::kFront;
    }
    return mat.cull;
  };
  s.prepared_common_cull = true;
  s.prepared_alpha = false;
  s.prepared_cull = clockwise_cull(materials[0]);
  s.prepared_front_clockwise = true;
  for (uint32_t m = 0; m < count; m++) {
    s.prepared_alpha |= materials[m].alpha_test;
    if (clockwise_cull(materials[m]) != s.prepared_cull) {
      s.prepared_common_cull = false;
    }
  }
  s.stats.culled += s.prepared_common_cull;
  s.stats.no_discard += s.prepared_common_cull && !s.prepared_alpha;
  for (uint32_t m = 0; m < count; m++) {
    const State::Material& mat = materials[m];
    const MergedPixelShader* row = s.PixelRow(mat.pixel_hash, car);
    if (!row) {
      s.stats.unknown_pixel++;
      if (s.stats.unknown_pixel <= 5) {
        ITC_LOG_ERROR("merged draws: pixel shader {:016X} isn't a {} shader", mat.pixel_hash,
                      car ? "car part" : "course");
      }
    } else if ((row->reads & ~outputs) != 0) {
      s.stats.unread++;
      if (s.stats.unread <= 5) {
        ITC_LOG_INFO("merged draws: pixel shader {:016X} ({}) reads {:X}, the vertex shader "
                     "writes {:X}",
                     mat.pixel_hash, car ? "car" : "course", row->reads, outputs);
      }
    }
    uint32_t f = row ? row->features : 0;
    if (mat.alpha_test) {
      f |= alpha_test_bit;
      if (mat.alpha_func != gpu::CompareOp::kGreater) {
        s.stats.alpha_func++;
      }
    }
    // The faces it culls, as gl_FrontFacing sees them: the merged draw's
    // front is clockwise (passes.cpp), so a material whose front is
    // counter-clockwise (mirrored pieces) culls the other side (else all of
    // it was discarded, the sky showing through).
    const bool cull_back = mat.front_clockwise ? mat.cull == gpu::CullMode::kBack
                                               : mat.cull == gpu::CullMode::kFront;
    const bool cull_front = mat.front_clockwise ? mat.cull == gpu::CullMode::kFront
                                                : mat.cull == gpu::CullMode::kBack;
    if (cull_back) {
      f |= cull_back_bit;
    } else if (cull_front) {
      f |= cull_front_bit;
    }
    features[m] = f;
    // A car's sphere map is bound at its stage (CarSphere), the same for
    // every material (counted where it isn't).
    if (car && (f & kCarEnvSphere) != 0) {
      if (!s.car_sphere_valid) {
        std::memcpy(s.car_sphere, mat.fetch[2], 24);
        s.car_sphere_sampler = mat.sampler[2];
        s.car_sphere_valid = true;
      } else if (std::memcmp(s.car_sphere, mat.fetch[2], 24) != 0) {
        s.stats.sphere_differs++;
      }
    }
    const bool wanted[3] = {car ? (f & kCarTx0) != 0 : true,
                            car ? (f & kCarTx1) != 0 : (f & kTx1) != 0,
                            car ? false : (f & kBtx0) != 0};
    for (uint32_t t = 0; t < 3; t++) {
      if (!wanted[t]) {
        continue;
      }
      const uint32_t stage = car ? (t == 2 ? 6 : t) : t == 2 ? ((f & kTx1) ? 2 : 1) : t;
      if (s.Place(mat.fetch[t], stage, end_pass, placed[m].array[t], placed[m].layer[t])) {
        placed[m].used[t] = true;
      } else {
        s.stats.missing_texture++;
        if (car && s.stats.missing_texture <= 400 && (s.stats.missing_texture % 20) == 0) {
          ITC_LOG_INFO("merged draws: car pixel shader {:016X} texture {} (stage {}) missing: "
                       "fetch {:08X} {:08X} {:08X}",
                       mat.pixel_hash, t, stage, mat.fetch[t][0], mat.fetch[t][1],
                       mat.fetch[t][2]);
        }
      }
    }
  }
  // Runs: materials one after another while their arrays fit 12 and their
  // sampler states 3.
  struct RunPlan {
    uint32_t first_material, end_material;
    std::vector<State::Array*> arrays;
    std::vector<render::SamplerState> samplers;
  };
  std::vector<RunPlan> plans;
  std::vector<uint32_t> texture_words(count * 3, kNoTexture);
  for (uint32_t m = 0; m < count; m++) {
    for (int attempt = 0; attempt < 2; attempt++) {
      if (plans.empty() || attempt == 1) {
        plans.push_back({m, m, {}, {}});
      }
      RunPlan& p = plans.back();
      std::vector<State::Array*> arrays = p.arrays;
      std::vector<render::SamplerState> samplers = p.samplers;
      uint32_t words[3] = {kNoTexture, kNoTexture, kNoTexture};
      for (uint32_t t = 0; t < 3; t++) {
        if (!placed[m].used[t]) {
          continue;
        }
        auto a = std::find(arrays.begin(), arrays.end(), placed[m].array[t]);
        if (a == arrays.end()) {
          arrays.push_back(placed[m].array[t]);
          a = arrays.end() - 1;
        }
        // The address modes and filters (the level range is the array's).
        render::SamplerState state = materials[m].sampler[t];
        auto sm = std::find(samplers.begin(), samplers.end(), state);
        if (sm == samplers.end()) {
          samplers.push_back(state);
          sm = samplers.end() - 1;
        }
        words[t] = uint32_t(a - arrays.begin()) | uint32_t(sm - samplers.begin()) << 8;
      }
      if (arrays.size() <= kArrays && samplers.size() <= kArraySamplers) {
        p.arrays = std::move(arrays);
        p.samplers = std::move(samplers);
        p.end_material = m + 1;
        std::copy(words, words + 3, texture_words.begin() + 3 * m);
        break;
      }
      if (attempt == 1) {
        s.stats.failed++;  // one material alone over the limits: can't be
        return false;
      }
    }
  }
  // The material table: 6 texels a material (course_merged.frag's
  // material_at), 9 a car's (car_merged.frag's).
  const uint32_t texels = car ? kCarTexelsPerMaterial : kTexelsPerMaterial;
  std::vector<float> table(size_t(count) * texels * 4);
  for (uint32_t m = 0; m < count && car; m++) {
    const State::Material& mat = materials[m];
    float* t = table.data() + size_t(m) * texels * 4;
    std::memcpy(t + 0, mat.car_pixel[0], 16);   // BaseColor
    std::memcpy(t + 4, mat.car_pixel[1], 16);   // MatParam
    std::memcpy(t + 8, mat.car_pixel[2], 16);   // MatAmbientDiffuse
    std::memcpy(t + 12, mat.car_pixel[3], 12);  // MatSpecularColor
    // Words as whole numbers, not float bit patterns: those are denormals,
    // which NVIDIA's D3D11 driver flushes to 0 (the GTX 550 Ti's wrong
    // textures and lost alpha tests). The features' bits from 16 at t[31].
    t[15] = float(features[m] & 0xFFFF);
    std::memcpy(t + 16, mat.car_pixel[4], 16);  // ModTexAlpha
    t[20] = mat.vertex[0][0];  // TexOffsetVS: uv0's, uv1's
    t[21] = mat.vertex[0][1];
    t[22] = mat.vertex[1][0];
    t[23] = mat.vertex[1][1];
    std::memcpy(t + 24, mat.vertex[2], 16);  // MatColorVS
    for (uint32_t k = 0; k < 3; k++) {
      t[28 + k] = float(texture_words[3 * m + k]);
      t[32 + k] = float(placed[m].layer[k]);
    }
    t[31] = float(features[m] >> 16);
    t[35] = mat.alpha_ref;
  }
  for (uint32_t m = 0; m < count && !car; m++) {
    const State::Material& mat = materials[m];
    float* t = table.data() + size_t(m) * kTexelsPerMaterial * 4;
    t[0] = mat.pixel[2][0];  // ModTexAlpha.xy
    t[1] = mat.pixel[2][1];
    t[2] = mat.pixel[0][0];  // MatParam.xy
    t[3] = mat.pixel[0][1];
    t[4] = mat.pixel[1][0];  // MatSpecularColor
    t[5] = mat.pixel[1][1];
    t[6] = mat.pixel[1][2];
    t[7] = float(features[m]);  // whole numbers (see the car's)
    t[8] = mat.vertex[0][0];  // TexOffsetVS: uv0's, uv1's
    t[9] = mat.vertex[0][1];
    t[10] = mat.vertex[1][0];
    t[11] = mat.vertex[1][1];
    std::memcpy(t + 12, mat.vertex[2], 16);  // MatColorVS
    for (uint32_t k = 0; k < 3; k++) {
      t[16 + k] = float(texture_words[3 * m + k]);
      t[20 + k] = float(placed[m].layer[k]);
    }
    t[19] = 0.0f;
    t[23] = mat.alpha_ref;
  }
  // In the pixel shader's registers when they fit (kRowRegister on), else
  // in the frame's table.
  int32_t material_layer = 0;
  gpu::View* material_view = nullptr;
  s.register_rows.clear();
  if (count * texels <= 256 - kRowRegister) {
    s.register_rows = std::move(table);
    material_layer = -1;
    material_view = dummy;
    s.stats.in_registers++;
  }
  const uint64_t table_hash =
      material_view ? 0 : base::Hash64(table.data(), table.size() * 4);
  uint32_t frame_layer = 0;
  if (!material_view) {
    material_view = s.PutMaterialTable(table_hash, count * texels, table.data(), frame_layer);
    material_layer = int32_t(frame_layer);
  }
  if (!material_view) {
    s.stats.own_tables++;
    material_view =
        s.GetTable(s.material_tables, table_hash, true, count * texels, 1, table.data());
  }
  // The primitive table: each primitive's material.
  uint32_t ends_hash_words[256 + 1];
  ends_hash_words[0] = primitives;
  for (uint32_t m = 0; m < count; m++) {
    ends_hash_words[1 + m] = materials[m].end;
  }
  const uint64_t primitive_hash = base::Hash64(ends_hash_words, 4 * (count + 1));
  gpu::View* primitive_view = nullptr;
  {
    auto it = s.primitive_tables.find(primitive_hash);
    if (it != s.primitive_tables.end()) {
      it->second.used = s.frame_number;
      primitive_view = it->second.view;
    } else {
      const uint32_t width = std::min(primitives, kPrimitiveRow);
      const uint32_t height = (primitives + kPrimitiveRow - 1) / kPrimitiveRow;
      std::vector<float> rows(size_t(width) * height, 0.0f);
      uint32_t p = 0;
      for (uint32_t m = 0; m < count; m++) {
        for (; p < materials[m].end && p < rows.size(); p++) {
          rows[p] = float(m);
        }
      }
      primitive_view =
          s.GetTable(s.primitive_tables, primitive_hash, false, width, height, rows.data());
    }
  }
  if (!material_view || !primitive_view) {
    s.stats.failed++;
    return false;
  }
  // The runs' views and samplers.
  for (const RunPlan& p : plans) {
    Run& run = runs.emplace_back();
    run.first = p.first_material ? materials[p.first_material - 1].end : 0;
    run.count = materials[p.end_material - 1].end - run.first;
    for (uint32_t i = 0; i < kArrays; i++) {
      run.views[i] = i < p.arrays.size() ? p.arrays[i]->view : dummy;
    }
    if (ProbePhase() == 2) [[unlikely]] {
      for (uint32_t i = 1; i < kArrays; i++) {
        run.views[i] = run.views[0];
      }
    }
    run.views[kMaterialTableView] = material_view;
    run.table_layer = material_layer;
    run.views[kPrimitiveTableView] = primitive_view;
    for (uint32_t i = 0; i < kArraySamplers && !p.samplers.empty(); i++) {
      const render::SamplerState& state = i < p.samplers.size() ? p.samplers[i] : p.samplers[0];
      // The level range from the first texture with it (a sampler keeps
      // every level the array has: its fetch's).
      const uint32_t* fetch = nullptr;
      for (uint32_t m = p.first_material; m < p.end_material && !fetch; m++) {
        for (uint32_t t = 0; t < 3 && !fetch; t++) {
          if (placed[m].used[t] && materials[m].sampler[t] == state) {
            fetch = materials[m].fetch[t];
          }
        }
      }
      render::SamplerState used = state;
      if (!ITC_FLAG(merged_anisotropy)) {
        used.max_anisotropy = 0.0f;
      }
      run.samplers[i] = fetch ? s.textures->GetSampler(used, fetch) : nullptr;
    }
    if (ITC_FLAG(log_merged_samplers) && p.samplers.size() > 1) [[unlikely]] {
      static int logged = 0;
      if (logged++ < 40) {
        std::string line = std::format("merged samplers: run of materials {}-{}:",
                                       p.first_material, p.end_material);
        for (size_t i = 0; i < p.samplers.size(); i++) {
          const render::SamplerState& st = p.samplers[i];
          line += std::format(" [{}: mag {} min {} mip {} base_only {} address {} {} {} aniso {} "
                              "bias {} border {} sampler {} materials",
                              i, int(st.mag_filter), int(st.min_filter), int(st.mip_mode),
                              st.base_level_only, int(st.address[0]), int(st.address[1]),
                              int(st.address[2]), st.max_anisotropy, st.mip_lod_bias,
                              int(st.border), static_cast<const void*>(run.samplers[i]));
          for (uint32_t m = p.first_material; m < p.end_material; m++) {
            if (placed[m].used[0] && materials[m].sampler[0] == st) {
              line += std::format(" {}:{:08X}", m, materials[m].fetch[0][1]);
            }
          }
          line += "]";
        }
        ITC_LOG_INFO("{}", line);
      }
    }
    render::SamplerState point;
    point.address[0] = point.address[1] = point.address[2] = gpu::AddressMode::kClampToEdge;
    point.base_level_only = true;
    run.samplers[kPointSampler] = s.textures->GetSampler(point, materials[0].fetch[0]);
  }
  s.stats.runs += runs.size();
  return true;
}

}  // namespace native
