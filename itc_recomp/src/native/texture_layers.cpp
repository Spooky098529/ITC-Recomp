// The texture arrays' classes and layers (texture_layers.h).

#include "native/texture_layers.h"

#include "base/flags.h"
#include "base/log.h"
#include "guest.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <map>
#include <mutex>
#include <unordered_map>

ITC_FLAG_DECLARE(std::string, renderer);

namespace native {

namespace {

// A class: the texture object's fetch words (+28 to +48, as
// render::ApplyTexture reads them) without its addresses (+32's bits 12-31
// the base, +48 the mips') and the sampler's bits the stage keeps.
using ClassKey = std::array<uint32_t, 5>;

struct Class {
  std::vector<uint32_t> textures;  // by layer (0: free)
  uint64_t generation = 1;
  uint32_t limit = UINT32_MAX;  // TextureLayers_LimitClass's (UINT32_MAX: none)
  bool full_logged = false;
};
struct Use {
  uint32_t id, layer, count;
};

std::mutex g_mutex;
std::map<ClassKey, uint32_t> g_ids;  // a class's id - 1
std::vector<Class> g_classes;
std::unordered_map<uint32_t, Use> g_uses;  // by texture object
std::atomic<uint32_t> g_max_layers{0};      // 0: no cap

}  // namespace

bool TextureLayers_Merging() {
#if defined(ITC_WIN_X86)
  return false;  // the 32-bit build has only Direct3D 9
#elif defined(_WIN32)
  static const bool merging = ITC_FLAG(renderer) != "d3d9" && ITC_FLAG(renderer) != "dx9_ff";
  return merging;
#else
  return true;
#endif
}

uint32_t TextureLayers_Acquire(uint32_t texture, uint32_t& layer) {
  if (texture == 0) {
    return 0;
  }
  std::lock_guard lock(g_mutex);
  if (auto it = g_uses.find(texture); it != g_uses.end()) {
    it->second.count++;
    layer = it->second.layer;
    return it->second.id;
  }
  uint32_t t[6];
  guest::LoadWords(texture + 28, 6, t);
  // A 2D texture only (fetch word 5 bits 9-10, the dimension: 1).
  if (((t[5] >> 9) & 3) != 1) {
    return 0;
  }
  const ClassKey key = {t[0] & ~0x3FFC00u, t[1] & 0xFFF, t[2], t[3] & ~0x7FF80000u,
                        t[4] & 0x3FC};
  auto [at, added] = g_ids.try_emplace(key, uint32_t(g_classes.size()));
  if (added) {
    g_classes.emplace_back();
  }
  const uint32_t id = at->second + 1;
  Class& c = g_classes[at->second];
  uint32_t free = 0;
  while (free < c.textures.size() && c.textures[free] != 0) {
    free++;
  }
  const uint32_t max = g_max_layers.load(std::memory_order_relaxed);
  const uint32_t limit = std::min(c.limit, max ? max : UINT32_MAX);
  if (free >= limit) {
    // The array is full: the texture's material draws alone.
    if (!c.full_logged) {
      c.full_logged = true;
      ITC_LOG_WARN("merged objects: class {}'s array is full at {} layers; its further "
                   "textures draw unmerged",
                   id, limit);
    }
    return 0;
  }
  if (free == c.textures.size()) {
    c.textures.push_back(0);
  }
  c.textures[free] = texture;
  c.generation++;
  g_uses[texture] = {id, free, 1};
  layer = free;
  return id;
}

void TextureLayers_Release(uint32_t texture) {
  std::lock_guard lock(g_mutex);
  auto it = g_uses.find(texture);
  if (it == g_uses.end() || --it->second.count != 0) {
    return;
  }
  Class& c = g_classes[it->second.id - 1];
  c.textures[it->second.layer] = 0;
  c.generation++;
  g_uses.erase(it);
}

void TextureLayers_SetMaxLayers(uint32_t layers) {
  g_max_layers.store(layers, std::memory_order_relaxed);
}

void TextureLayers_LimitClass(uint32_t id, uint32_t layers) {
  std::lock_guard lock(g_mutex);
  if (id == 0 || id > g_classes.size()) {
    return;
  }
  Class& c = g_classes[id - 1];
  c.limit = layers;
  c.full_logged = false;
}

bool TextureLayers_Class(uint32_t id, uint64_t& generation, std::vector<uint32_t>& textures) {
  std::lock_guard lock(g_mutex);
  if (id == 0 || id > g_classes.size()) {
    return false;
  }
  const Class& c = g_classes[id - 1];
  if (c.generation != generation) {
    generation = c.generation;
    textures = c.textures;
  }
  return true;
}

}  // namespace native
