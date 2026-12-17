// See scene_draws.h.

#include "native/scene_draws.h"

#include <cstring>

#include "base/log.h"
#include "native/layer_arrays.h"
#include "native/texture_layers.h"
#include "native/textures.h"
#include "native/generated_scene_test_frag.h"
#include "native/generated_scene_test_frag_hlsl.h"
#include "native/generated_scene_test_vert.h"
#include "native/generated_scene_test_vert_hlsl.h"

namespace native {

namespace {
constexpr uint64_t kStagingFrames = 4;  // more than the frames in flight

// The game's address modes (D3D's on the 360) as the renderer's, as
// render/state.cpp maps a stage's.
gpu::AddressMode AddressMode(uint32_t mode) {
  using A = gpu::AddressMode;
  switch (mode & 7) {
    case 0: return A::kRepeat;
    case 1: return A::kMirroredRepeat;
    case 6: return A::kClampToBorder;
    case 3: case 5: case 7: return A::kMirrorClampToEdge;
    default: return A::kClampToEdge;  // 2, 4: to the edge, halfway
  }
}

// A draw texture's sampler states as a stage's sampler (render/state.cpp's
// ApplySamplerState and MapSampler): a filter is linear when it's linear or
// anisotropic (4). The Texture carries no MaxAnisotropy, so anisotropic
// filters are plain linear here.
render::SamplerState SamplerFrom(const draws::Texture& t) {
  render::SamplerState m;
  m.address[0] = AddressMode(t.address_u);
  m.address[1] = AddressMode(t.address_v);
  m.address[2] = AddressMode(t.address_w);
  auto linear = [](uint32_t filter) {
    return ((filter | filter >> 2) & 3) == 1 || (filter >> 2) != 0;
  };
  m.mag_filter = linear(t.mag_filter) ? gpu::Filter::kLinear : gpu::Filter::kNearest;
  m.min_filter = linear(t.min_filter) ? gpu::Filter::kLinear : gpu::Filter::kNearest;
  m.mip_mode = (t.mip_filter & 3) == 1 ? gpu::MipMode::kLinear : gpu::MipMode::kNearest;
  m.base_level_only = (t.mip_filter & 3) == 2;
  return m;
}
}  // namespace

void SceneDraws::SetTextureSources(TextureCache* textures, LayerArrays* layer_arrays,
                                   std::function<void()> end_pass) {
  textures_ = textures;
  layer_arrays_ = layer_arrays;
  end_pass_ = std::move(end_pass);
}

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
  // Meshes' parts given new bytes (the course's layer words and group
  // indices, draws/course_meshes.h), through a staging buffer each.
  for (const draws::MeshUpdate& u : packet->mesh_updates) {
    auto it = meshes_.find(u.mesh);
    gpu::Buffer* buffer = it == meshes_.end()
                              ? nullptr
                              : (u.indices ? it->second.indices : it->second.vertices);
    if (!buffer || u.offset + uint64_t(u.size) > backend_.MemorySize(buffer)) {
      ITC_LOG_ERROR("native renderer: scene mesh {}'s update ({} bytes at {}) has no buffer",
                    u.mesh, u.size, u.offset);
      continue;
    }
    gpu::Buffer* staging = backend_.CreateBuffer({u.size, gpu::kBufferCopySource, true});
    if (!staging) {
      continue;
    }
    std::memcpy(backend_.Mapped(staging), packet->bytes.data() + u.bytes_at, u.size);
    backend_.UploadBuffer(staging, buffer, {0, u.offset, u.size});
    staging_.push_back({staging, frame_});
  }
  // Meshes dropped: their buffers destroyed with the staging buffers, after
  // the frames that may still draw them.
  for (uint32_t mesh : packet->destroyed_meshes) {
    auto it = meshes_.find(mesh);
    if (it == meshes_.end()) {
      continue;
    }
    for (gpu::Buffer* buffer : {it->second.vertices, it->second.indices}) {
      if (buffer) {
        staging_.push_back({buffer, frame_});
      }
    }
    meshes_.erase(it);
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
        p.textures = ps.textures;
        p.samplers = ps.samplers;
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

uint32_t SceneDraws::ClassObject(uint32_t id) {
  if (id == 0) {
    return 0;
  }
  if (classes_.size() < id) {
    classes_.resize(id);
  }
  ClassObjects& c = classes_[id - 1];
  if (c.checked != frame_) {
    c.checked = frame_;
    if (TextureLayers_Class(id, c.generation, c.objects)) {
      c.first = 0;
      for (uint32_t object : c.objects) {
        if (object) {
          c.first = object;
          break;
        }
      }
    }
  }
  return c.first;
}

gpu::View* SceneDraws::ResolveView(const draws::Texture& texture, uint32_t binding,
                                   gpu::ImageType type) {
  switch (texture.kind) {
    case draws::TextureKind::kLayerClass: {
      // The class's array, its layers made up to date (outside a pass: the
      // open one is ended before the first copy). Its samplers read the
      // level range of the class's first object.
      const uint32_t object = ClassObject(texture.value);
      if (!object) {
        return nullptr;
      }
      render::TextureFetchWords(binding, object, fetch_[binding]);
      return layer_arrays_->View(texture.value, binding, end_pass_);
    }
    case draws::TextureKind::kGameTexture:
      // The object's fetch words as SetTexture would give a stage, looked up
      // as the replay's binds are (a resolve destination's address gives
      // its image).
      if (!texture.value) {
        return nullptr;
      }
      render::TextureFetchWords(binding, texture.value, fetch_[binding]);
      return textures_->GetView(fetch_[binding], type, binding);
    default:
      return nullptr;
  }
}

gpu::Sampler* SceneDraws::ResolveSampler(const draws::Texture& texture, uint32_t binding) {
  // fetch_[binding] was set by ResolveView for the binding's texture (its
  // level range; a cube clamps to the edge).
  render::SamplerState& state = sampler_states_[binding];
  state = SamplerFrom(texture);
  return textures_->GetSampler(state, fetch_[binding]);
}

bool SceneDraws::MakeTextureSet(const Program& program, const draws::Draw& draw,
                                gpu::TextureSet*& set) {
  set = nullptr;
  const size_t texture_count = program.textures.size();
  const size_t sampler_count = program.samplers;
  if (!texture_count && !sampler_count) {
    return true;
  }
  if (!textures_ || !layer_arrays_ || texture_count > draws::kMaxTextures ||
      sampler_count > draws::kMaxTextures) {
    return false;
  }
  // The bindings in the program's order: texture i is draw.textures[i], and
  // sampler i samples it with its states.
  views_.resize(texture_count);
  samplers_.resize(sampler_count);
  for (uint32_t i = 0; i < texture_count; i++) {
    views_[i] = ResolveView(draw.textures[i], i, program.textures[i]);
    if (!views_[i]) {
      if (texture_skips_logged_++ < 5) {
        ITC_LOG_WARN("native renderer: our draw's texture {} (kind {}, {:08X}) wasn't had",
                     i, uint32_t(draw.textures[i].kind), draw.textures[i].value);
      }
      return false;
    }
  }
  for (uint32_t i = 0; i < sampler_count; i++) {
    if (i >= texture_count) {
      // A sampler with no texture of its own: its fetch words unset.
      std::fill(std::begin(fetch_[i]), std::end(fetch_[i]), 0u);
    }
    samplers_[i] = ResolveSampler(draw.textures[i], i);
    if (!samplers_[i]) {
      return false;
    }
  }
  // The previous draw's set again when it binds the same (sets last their
  // frame).
  LastSet& last = last_set_;
  if (last.set && last.frame == frame_ && last.shader == program.pixel && last.views == views_ &&
      last.samplers == samplers_) {
    set = last.set;
    return true;
  }
  set = backend_.MakeTextureSet(program.pixel, gpu::ShaderStage::kPixel, views_.data(),
                                uint32_t(texture_count), samplers_.data(),
                                uint32_t(sampler_count));
  if (!set) {
    return false;
  }
  last.shader = program.pixel;
  last.frame = frame_;
  last.views = views_;
  last.samplers = samplers_;
  last.set = set;
  return true;
}

void SceneDraws::PrepareList(uint32_t list) {
  if (!packet_ || list >= packet_->lists.size()) {
    return;
  }
  const std::vector<draws::Draw>& list_draws = packet_->lists[list].draws;
  prepared_list_ = list;
  prepared_frame_ = frame_;
  sets_.assign(list_draws.size(), nullptr);
  resolved_.assign(list_draws.size(), false);
  for (size_t i = 0; i < list_draws.size(); i++) {
    const Program* program = GetProgram(list_draws[i].program);
    if (program) {
      resolved_[i] = MakeTextureSet(*program, list_draws[i], sets_[i]);
    }
  }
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
  if (prepared_list_ != list || prepared_frame_ != frame_) {
    // Not prepared before the pass: textures can't be had inside it (an
    // array's copies end it), so only draws binding none are drawn.
    resolved_.assign(packet_->lists[list].draws.size(), false);
    sets_.assign(resolved_.size(), nullptr);
    for (size_t i = 0; i < resolved_.size(); i++) {
      const Program* program = GetProgram(packet_->lists[list].draws[i].program);
      resolved_[i] = program && program->textures.empty() && !program->samplers;
    }
    prepared_list_ = list;
    prepared_frame_ = frame_;
  }
  // Counted for the log: draws drawn, skipped for their textures, and the
  // textures bound.
  uint32_t drawn = 0, texture_skipped = 0, textures_bound = 0;
  const std::vector<draws::Draw>& list_draws = packet_->lists[list].draws;
  for (size_t n = 0; n < list_draws.size(); n++) {
    const draws::Draw& d = list_draws[n];
    if (!resolved_[n]) {
      texture_skipped++;
      continue;
    }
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
    backend_.BindBlocks(pipeline, nullptr, sets_[n], blocks);
    const uint64_t offset = 0;
    backend_.BindVertexBuffers(mesh->second.vertices, 1, &offset);
    backend_.BindIndexBuffer(mesh->second.indices, 0, true);
    backend_.DrawIndexed(d.index_count, 1, d.first_index, d.base_vertex, 0);
    drawn++;
    textures_bound += uint32_t(program->textures.size());
  }
  if (lists_logged_ < 3) {
    lists_logged_++;
    ITC_LOG_INFO("native renderer: our draws: list {} ({} draws: {} drawn, {} skipped for their "
                 "textures, {} textures bound) in a pass (color format {}, depth {}, main view {})",
                 list, list_draws.size(), drawn, texture_skipped, textures_bound,
                 uint32_t(pass.color_format), pass.depth, pass.main_view);
  }
}

}  // namespace native
