// The cars' meshes in the asset cache (docs/asset-cache.md): each part file's
// shapes converted ahead of time (car.h's layout, their strips made triangle
// lists), kept in cache/assets/meshes.bin, so PartMeshFor (cars.cpp) converts
// nothing. A shape names its mesh by the hash of its contents, kept in two
// words of its vertex buffers' headers that nothing reads. The archive's
// loader thread reads an asset's meshes with the asset; the game thread finds
// them by the hash. A skinned or morphed shape has none, nor a wheel: their
// vertices change after the load.

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace draws::cars::cached {

// A shape's mesh. `keep` holds the bytes the spans point to.
struct Mesh {
  std::shared_ptr<const std::vector<uint8_t>> keep;
  uint64_t hash = 0;  // of everything below: never 0
  uint32_t vertex_count = 0;
  bool index_32bit = false;
  std::span<const uint32_t> record_indices;  // each material record's index count, in order
  std::span<const uint8_t> indices, vertices;
};

// Making the cache: the shapes of the part files in an asset (whole, or in its
// containers) converted, their hashes put into the asset; the asset's bytes of
// meshes.bin, empty for one with none. `shapes` counts them.
std::vector<uint8_t> ConvertPartFiles(std::span<uint8_t> asset, uint32_t& shapes);

// The loader thread: whether an asset's meshes are in memory (then the last to
// be dropped again), and those read for one.
bool Loaded(uint32_t asset);
void Add(uint32_t asset, std::vector<uint8_t> bytes);

// The game thread: the hash in a shape's vertex buffers' headers (0: none),
// and the mesh it names, if it's in memory.
uint64_t HashOf(uint32_t vertex_buffer0, uint32_t vertex_buffer1);
std::optional<Mesh> Find(uint64_t hash);

}  // namespace draws::cars::cached
