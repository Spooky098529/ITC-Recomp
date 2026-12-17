// See scene_draws.h.

#include "native/scene_draws.h"

#include <cstring>

#include "base/log.h"
#include "native/generated_scene_test_frag.h"
#include "native/generated_scene_test_frag_hlsl.h"
#include "native/generated_scene_test_vert.h"
#include "native/generated_scene_test_vert_hlsl.h"

namespace native {

namespace {
constexpr uint64_t kStagingFrames = 4;  // more than the frames in flight
}  // namespace

gpu::Buffer* SceneDraws::Upload(const uint8_t* bytes, uint32_t size, uint32_t usage) {
  if (!size) {
    return nullptr;
  }
  gpu::Buffer* staging = backend_.CreateBuffer({size, gpu::kBufferCopySource, true});
  gpu::Buffer* buffer = backend_.CreateBuffer({size, usage | gpu::kBufferCopyDest, false});
  if (!staging || !buffer) {
    ITC_LOG_ERROR("native renderer: a scene mesh's buffers ({} bytes) weren't made", size);
    return nullptr;
  }
  std::memcpy(backend_.Mapped(staging), bytes, size);
  backend_.UploadBuffer(staging, buffer, {0, 0, size});
  staging_.push_back({staging, frame_});
  return buffer;
}

void SceneDraws::BeginPacket(const draws::Packet* packet) {
  frame_++;
  for (size_t i = 0; i < staging_.size();) {
    if (staging_[i].frame + kStagingFrames < frame_) {
      backend_.DestroyBuffer(staging_[i].buffer);
      staging_[i] = staging_.back();
      staging_.pop_back();
    } else {
      i++;
    }
  }
  packet_ = packet;
  drawn_.assign(packet ? packet->lists.size() : 0, false);
  if (!packet) {
    return;
  }
  for (const draws::BlockUpdate& u : packet->updates) {
    const uint8_t* bytes = packet->bytes.data() + u.bytes_at;
    auto it = blocks_.find(u.block);
    if (it == blocks_.end()) {
      gpu::Block* block = backend_.CreateBlock(u.size, bytes, u.changes);
      if (!block) {
        ITC_LOG_ERROR("native renderer: scene block {} ({} bytes) wasn't made", u.block, u.size);
      }
      blocks_[u.block] = block;
    } else {
      backend_.UpdateBlock(it->second, bytes, u.size);
    }
  }
  for (const draws::MeshData& m : packet->meshes) {
    Mesh mesh;
    mesh.stride = m.vertex_stride;
    mesh.vertices = Upload(packet->bytes.data() + m.vertices_at, m.vertex_bytes, gpu::kBufferVertex);
    mesh.indices = Upload(packet->bytes.data() + m.indices_at, m.index_bytes, gpu::kBufferIndex);
    meshes_[m.mesh] = mesh;
  }
}

const SceneDraws::Program* SceneDraws::GetProgram(draws::Program program) {
  const size_t n = size_t(program);
  if (n >= programs_.size()) {
    return nullptr;
  }
  if (!programs_made_[n]) {
    programs_made_[n] = true;
    Program& p = programs_[n];
    switch (program) {
      case draws::Program::kTest: {
        gpu::ShaderDesc vs;
        vs.stage = gpu::ShaderStage::kVertex;
        vs.spirv = k_scene_test_vert;
        vs.spirv_words = std::size(k_scene_test_vert);
        vs.hlsl = k_hlsl_scene_test_vert;
        vs.bindings = {{0, 16, false}};
        vs.attributes = {{0, 0, gpu::Format::kR32G32B32A32Float, 0}};
        gpu::ShaderDesc ps;
        ps.stage = gpu::ShaderStage::kPixel;
        ps.spirv = k_scene_test_frag;
        ps.spirv_words = std::size(k_scene_test_frag);
        ps.hlsl = k_hlsl_scene_test_frag;
        p.vertex = backend_.CreateShader(vs);
        p.pixel = backend_.CreateShader(ps);
        break;
      }
      default:
        break;
    }
    if (!p.vertex || !p.pixel) {
      ITC_LOG_ERROR("native renderer: scene program {} wasn't made", n);
    }
  }
  const Program& p = programs_[n];
  return p.vertex && p.pixel ? &p : nullptr;
}

bool SceneDraws::Wants(uint32_t list, const PassInfo& pass) const {
  if (!packet_ || list >= packet_->lists.size() || drawn_[list]) {
    return false;
  }
  switch (packet_->lists[list].target) {
    case draws::Target::kMainView: return pass.main_view;
    default: return true;
  }
}

void SceneDraws::DrawList(uint32_t list, const PassInfo& pass) {
  if (!Wants(list, pass)) {
    return;
  }
  drawn_[list] = true;
  if (lists_logged_ < 3) {
    lists_logged_++;
    ITC_LOG_INFO("native renderer: our draws: list {} ({} draws) in a pass (color format {}, "
                 "depth {}, main view {})",
                 list, packet_->lists[list].draws.size(), uint32_t(pass.color_format), pass.depth,
                 pass.main_view);
  }
  for (const draws::Draw& d : packet_->lists[list].draws) {
    const Program* program = GetProgram(d.program);
    auto mesh = meshes_.find(d.mesh);
    if (!program || mesh == meshes_.end() || !mesh->second.vertices || !mesh->second.indices) {
      if (skipped_logged_++ < 3) {
        ITC_LOG_WARN("native renderer: our draw skipped (program {}, mesh {} {})",
                     program != nullptr, d.mesh, mesh != meshes_.end());
      }
      continue;
    }
    gpu::PipelineDesc desc{};
    desc.vertex = program->vertex;
    desc.pixel = program->pixel;
    desc.topology = uint32_t(gpu::Topology::kTriangleList);
    desc.cull_mode = d.state.cull;
    desc.front_clockwise = 1;
    desc.z_enable = pass.depth && d.state.z_enable;
    desc.z_write = pass.depth && d.state.z_write;
    desc.z_func = d.state.z_func;
    desc.blend_enable = d.state.blend;
    desc.src_color = uint32_t(d.state.blend ? gpu::BlendFactor::kSrcAlpha : gpu::BlendFactor::kOne);
    desc.dst_color =
        uint32_t(d.state.blend ? gpu::BlendFactor::kOneMinusSrcAlpha : gpu::BlendFactor::kZero);
    desc.color_op = uint32_t(gpu::BlendOp::kAdd);
    desc.src_alpha = uint32_t(gpu::BlendFactor::kOne);
    desc.dst_alpha = uint32_t(gpu::BlendFactor::kZero);
    desc.alpha_op = uint32_t(gpu::BlendOp::kAdd);
    desc.write_mask = 0xF;
    desc.color_format = uint32_t(pass.color_format);
    desc.depth = pass.depth;
    desc.samples = pass.samples;
    gpu::Pipeline* pipeline = backend_.GetPipeline(desc);
    if (!pipeline) {
      continue;
    }
    gpu::Block* blocks[4] = {};
    for (int b = 0; b < 4; b++) {
      if (d.blocks[b]) {
        auto it = blocks_.find(d.blocks[b]);
        blocks[b] = it != blocks_.end() ? it->second : nullptr;
      }
    }
    backend_.BindPipeline(pipeline);
    backend_.BindBlocks(pipeline, nullptr, nullptr, blocks);
    const uint64_t offset = 0;
    backend_.BindVertexBuffers(mesh->second.vertices, 1, &offset);
    backend_.BindIndexBuffer(mesh->second.indices, 0, true);
    backend_.DrawIndexed(d.index_count, 1, d.first_index, d.base_vertex, 0);
  }
}

}  // namespace native
