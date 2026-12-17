// Our own draws on the render thread (docs/shader-rework.md, "Step 2's
// design"; the game thread's side is draws/draws.h): the frame's packet
// applied (blocks updated on the GPU, meshes uploaded), and a list drawn at
// its marker in the pass the replay has open. Owned by Passes.

#pragma once

#include <array>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "gpu/backend.h"
#include "draws/draws.h"

namespace native {

class SceneDraws {
 public:
  explicit SceneDraws(gpu::Backend& backend) : backend_(backend) {}
  // At the replay's start, outside a pass: the frame's packet (null: none).
  void BeginPacket(const draws::Packet* packet);
  // The pass a list is drawn in: its target's format and samples, whether
  // it has depth, whether it's the main view.
  struct PassInfo {
    gpu::Format color_format = gpu::Format::kUndefined;
    bool depth = false;
    uint32_t samples = 1;
    bool main_view = false;
  };
  // Whether `list` draws in this pass (its target), before Passes opens it.
  bool Wants(uint32_t list, const PassInfo& pass) const;
  // Inside the pass, its viewport and scissor set: the list's draws.
  void DrawList(uint32_t list, const PassInfo& pass);

 private:
  struct Mesh {
    gpu::Buffer* vertices = nullptr;
    gpu::Buffer* indices = nullptr;
    uint32_t stride = 0;
  };
  struct Program {
    gpu::Shader* vertex = nullptr;
    gpu::Shader* pixel = nullptr;
  };
  const Program* GetProgram(draws::Program program);
  gpu::Buffer* Upload(const uint8_t* bytes, uint32_t size, uint32_t usage);

  gpu::Backend& backend_;
  const draws::Packet* packet_ = nullptr;
  std::unordered_map<uint32_t, gpu::Block*> blocks_;
  std::unordered_map<uint32_t, Mesh> meshes_;
  std::array<Program, size_t(draws::Program::kCount)> programs_{};
  std::array<bool, size_t(draws::Program::kCount)> programs_made_{};
  // Staging buffers, destroyed a few frames after their uploads.
  struct Staging {
    gpu::Buffer* buffer;
    uint64_t frame;
  };
  std::vector<Staging> staging_;
  uint64_t frame_ = 0;
  // Lists drawn this frame (a marker recorded more than once draws its
  // list once).
  std::vector<bool> drawn_;
  uint32_t lists_logged_ = 0, skipped_logged_ = 0;
};

}  // namespace native
