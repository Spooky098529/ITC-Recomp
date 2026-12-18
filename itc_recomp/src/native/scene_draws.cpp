// See scene_draws.h.

#include "native/scene_draws.h"

#include <algorithm>
#include <cstring>
#include <unordered_map>
#include <string>
#include <format>
#include <cmath>

#include "base/flags.h"
#include "base/log.h"
#include "draws/course.h"
#include "native/layer_arrays.h"
#include "render/state.h"
#include "native/scene_programs.h"
#include "native/texture_layers.h"
#include "native/textures.h"
#include "native/generated_scene_test_frag.h"
#include "native/generated_scene_test_frag_hlsl.h"
#include "native/generated_scene_test_vert.h"
#include "native/generated_scene_test_vert_hlsl.h"

ITC_FLAG_BOOL(scene_check_blocks, false, "ITC",
              "A debugging aid for --scene_course_draws: each course draw's blocks compared "
              "with the replay's constants at its marker, differences logged");
ITC_FLAG_BOOL(scene_layer_samplers_from_replay, false, "ITC",
              "An experiment for --scene_course_draws: stages 0 and 1 sampled with the "
              "replay's stage state and texture words");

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
                                   std::function<void()> end_pass,
                                   gpu::View* const* placeholders) {
  placeholders_ = placeholders;
  textures_ = textures;
  layer_arrays_ = layer_arrays;
  end_pass_ = std::move(end_pass);
}

void SceneDraws::BeginPacket(const draws::Packet* packet) {
  if (packet_ && !drawn_.empty() && (frame_ % 300) == 0) {
    // How the last packet's lists went (a debugging aid for step 3).
    size_t drawn = 0;
    for (bool d : drawn_) {
      drawn += d;
    }
    ITC_LOG_INFO("native renderer: our draws: frame {}: {} of {} lists drawn at their marker; "
                 "draws skipped so far: {} for textures, {} for program or mesh",
                 frame_, drawn, drawn_.size(), texture_skips_total_, other_skips_total_);
  }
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
    {
      // Kept for the replay's blends (LiveBlock) and --scene_check_blocks.
      std::vector<float>& copy = block_copies_[u.block];
      copy.resize(u.size / 4);
      std::memcpy(copy.data(), bytes, u.size & ~3u);
    }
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
  // Meshes made, and parts of meshes given new bytes (the course's layer
  // words and group indices, draws/course_meshes.h), uploaded from one
  // staging buffer in copies that never overlap within a buffer: Vulkan
  // doesn't order copies among themselves. A mesh made in this packet takes
  // the packet's updates before its upload; updates to one buffer that
  // overlap are merged into one copy, applied in order (later bytes win).
  struct Piece {
    gpu::Buffer* buffer;
    uint64_t offset;
    std::vector<uint8_t> bytes;
  };
  std::vector<Piece> pieces;
  std::unordered_map<uint64_t, size_t> made;  // mesh << 1 | indices -> its piece
  auto make_buffer = [&](uint32_t size, uint32_t usage) -> gpu::Buffer* {
    if (!size) {
      return nullptr;
    }
    gpu::Buffer* buffer = backend_.CreateBuffer({size, usage | gpu::kBufferCopyDest, false});
    if (!buffer) {
      ITC_LOG_ERROR("native renderer: a scene mesh's buffer ({} bytes) wasn't made", size);
    }
    return buffer;
  };
  for (const draws::MeshData& m : packet->meshes) {
    Mesh mesh;
    mesh.stride = m.vertex_stride;
    mesh.vertices = make_buffer(m.vertex_bytes, gpu::kBufferVertex);
    mesh.indices = make_buffer(m.index_bytes, gpu::kBufferIndex);
    const uint8_t* bytes = packet->bytes.data();
    if (mesh.vertices) {
      made[uint64_t(m.mesh) << 1] = pieces.size();
      pieces.push_back({mesh.vertices, 0,
                        {bytes + m.vertices_at, bytes + m.vertices_at + m.vertex_bytes}});
    }
    if (mesh.indices) {
      made[uint64_t(m.mesh) << 1 | 1] = pieces.size();
      pieces.push_back({mesh.indices, 0,
                        {bytes + m.indices_at, bytes + m.indices_at + m.index_bytes}});
    }
    meshes_[m.mesh] = mesh;
  }
  std::unordered_map<gpu::Buffer*, std::vector<const draws::MeshUpdate*>> updates;
  for (const draws::MeshUpdate& u : packet->mesh_updates) {
    const uint8_t* bytes = packet->bytes.data() + u.bytes_at;
    if (auto m = made.find(uint64_t(u.mesh) << 1 | uint64_t(u.indices)); m != made.end()) {
      std::vector<uint8_t>& to = pieces[m->second].bytes;
      if (u.offset + uint64_t(u.size) <= to.size()) {
        std::memcpy(to.data() + u.offset, bytes, u.size);
      }
      continue;
    }
    auto it = meshes_.find(u.mesh);
    gpu::Buffer* buffer = it == meshes_.end()
                              ? nullptr
                              : (u.indices ? it->second.indices : it->second.vertices);
    if (!buffer || u.offset + uint64_t(u.size) > backend_.MemorySize(buffer)) {
      ITC_LOG_ERROR("native renderer: scene mesh {}'s update ({} bytes at {}) has no buffer",
                    u.mesh, u.size, u.offset);
      continue;
    }
    updates[buffer].push_back(&u);
  }
  for (auto& [buffer, list] : updates) {
    // Runs of overlapping or touching updates, by where they start; each run
    // one piece, its updates applied in the packet's order.
    std::vector<const draws::MeshUpdate*> by_start = list;
    std::stable_sort(by_start.begin(), by_start.end(),
                     [](const draws::MeshUpdate* a, const draws::MeshUpdate* b) {
                       return a->offset < b->offset;
                     });
    for (size_t i = 0; i < by_start.size();) {
      uint64_t start = by_start[i]->offset, end = start + by_start[i]->size;
      size_t j = i + 1;
      while (j < by_start.size() && by_start[j]->offset <= end) {
        end = std::max<uint64_t>(end, by_start[j]->offset + uint64_t(by_start[j]->size));
        j++;
      }
      Piece piece{buffer, start, std::vector<uint8_t>(end - start)};
      for (const draws::MeshUpdate* u : list) {  // the packet's order
        if (u->offset >= start && u->offset + uint64_t(u->size) <= end) {
          std::memcpy(piece.bytes.data() + (u->offset - start),
                      packet->bytes.data() + u->bytes_at, u->size);
        }
      }
      pieces.push_back(std::move(piece));
      i = j;
    }
  }
  if (!pieces.empty()) {
    uint64_t total = 0;
    for (const Piece& p : pieces) {
      total += (p.bytes.size() + 15) & ~uint64_t(15);
    }
    gpu::Buffer* staging = backend_.CreateBuffer({total, gpu::kBufferCopySource, true});
    if (staging) {
      uint8_t* to = backend_.Mapped(staging);
      uint64_t at = 0;
      for (const Piece& p : pieces) {
        std::memcpy(to + at, p.bytes.data(), p.bytes.size());
        backend_.UploadBuffer(staging, p.buffer, {at, p.offset, p.bytes.size()});
        at += (p.bytes.size() + 15) & ~uint64_t(15);
      }
      staging_.push_back({staging, frame_});
    } else {
      ITC_LOG_ERROR("native renderer: the scene's staging buffer ({} bytes) wasn't made", total);
    }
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
        for (uint32_t i = 0; i < draws::kMaxTextures; i++) {
          p.stages[i] = uint8_t(i);
        }
        break;
      }
      default: {
        gpu::ShaderDesc vs, ps;
        if (scene_programs::Describe(program, vs, ps)) {
          p.vertex = backend_.CreateShader(vs);
          p.pixel = backend_.CreateShader(ps);
          p.textures = ps.textures;
          p.samplers = ps.samplers;
          const scene_programs::Textures t = scene_programs::TexturesOf(program);
          for (uint32_t i = 0; i < draws::kMaxTextures; i++) {
            p.stages[i] = i < t.count ? t.stages[i] : uint8_t(i);
          }
        }
        break;
      }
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
                                   uint32_t stage, gpu::ImageType type) {
  switch (texture.kind) {
    case draws::TextureKind::kLayerClass: {
      // The class's array, its layers made up to date (outside a pass: the
      // open one is ended before the first copy). Its samplers read the
      // level range of the class's first object.
      const uint32_t object = ClassObject(texture.value);
      if (!object) {
        return nullptr;
      }
      if (ITC_FLAG(scene_layer_samplers_from_replay)) {
        const uint32_t* words = render::TextureDescriptor(stage);
        std::copy(words, words + 6, fetch_[binding]);
      } else {
        render::TextureFetchWords(stage, object, fetch_[binding]);
      }
      return layer_arrays_->View(texture.value, stage, end_pass_);
    }
    case draws::TextureKind::kReplayStage: {
      // The replay's stage as it is now (the bridge): its descriptor, looked
      // up as the replay's own bind would.
      if (texture.value >= 26) {
        return nullptr;
      }
      const uint32_t* words = render::TextureDescriptor(texture.value);
      std::copy(words, words + 6, fetch_[binding]);
      return textures_->GetView(fetch_[binding], type, texture.value);
    }
    case draws::TextureKind::kGameTexture:
      // The object's fetch words as SetTexture would give a stage, looked up
      // as the replay's binds are (a resolve destination's address gives
      // its image).
      if (!texture.value) {
        return nullptr;
      }
      render::TextureFetchWords(stage, texture.value, fetch_[binding]);
      return textures_->GetView(fetch_[binding], type, stage);
    default:
      return nullptr;
  }
}

gpu::Sampler* SceneDraws::ResolveSampler(const draws::Texture& texture, uint32_t binding) {
  // fetch_[binding] was set by ResolveView for the binding's texture (its
  // level range; a cube clamps to the edge).
  render::SamplerState& state = sampler_states_[binding];
  state = texture.kind == draws::TextureKind::kReplayStage && texture.value < 26
              ? render::StageSampler(texture.value)
              : SamplerFrom(texture);
  if (texture.kind == draws::TextureKind::kLayerClass &&
      ITC_FLAG(scene_layer_samplers_from_replay)) {
    state = render::StageSampler(binding);  // an experiment: stages 0, 1 bind 0, 1
  }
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
    views_[i] = ResolveView(draw.textures[i], i, program.stages[i], program.textures[i]);
    if (!views_[i] && placeholders_ && draw.textures[i].kind != draws::TextureKind::kNone &&
        draw.textures[i].kind != draws::TextureKind::kLayerClass) {
      // A game texture or the replay's stage that can't be had: the
      // replay's placeholder (white), as its own draws bind.
      const gpu::ImageType type = program.textures[i];
      views_[i] = placeholders_[type == gpu::ImageType::k3D     ? 1
                                : type == gpu::ImageType::kCube ? 2
                                                                : 0];
    }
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

namespace {
// The course blocks' slots the replay's constants fill (the same ones as at
// the marker when nothing is blended: --scene_check_blocks found no
// differences with interpolation off).
struct ReplayPart {
  const char* name;
  uint32_t block;     // d.blocks index
  uint32_t slot;      // first slot in the block
  uint32_t stage;     // 0 vertex, 1 pixel
  uint32_t constant;  // first constant
  uint32_t count;     // slots
};
constexpr ReplayPart kReplayParts[] = {
    {"matWVPVS", 0, draws::course::pass::kViewProjection, 0, 0, 4},
    {"view", 0, draws::course::pass::kView, 1, 0, 4},
    {"EyePos", 0, draws::course::pass::kEye, 1, 4, 1},
    {"lights c5-c62", 2, draws::course::lights::kPixelFirst, 1, 5, 58},
    {"matTXVPVS", 2, draws::course::lights::kTextureProjection, 0, 70, 8},
    {"matPLVPVS", 2, draws::course::lights::kProjector, 0, 87, 4},
    {"matPLMVPVS", 2, draws::course::lights::kProjectorMasks, 0, 119, 16},
    {"ProjectionPos", 2, draws::course::lights::kProjectionPos, 1, 68, 2},
};
}  // namespace

gpu::Block* SceneDraws::LiveBlock(uint32_t id, uint32_t index) {
  // Interpolation blends the replay's constants (the camera, the lights'
  // positions) to each frame, and our blocks hold the tick's: a copy of the
  // block a frame with the replay's values at the marker, and with
  // --tick_replay their sources noted, for in-between frames to patch.
  auto copy = block_copies_.find(id);
  if (copy == block_copies_.end() || copy->second.empty()) {
    return nullptr;
  }
  Live& live = live_[id];
  if (live.frame == frame_ && live.block) {
    return live.block;
  }
  const render::Constants& k = render::ShaderConstants();
  live.bytes = copy->second;
  live_patches_.clear();
  for (const ReplayPart& p : kReplayParts) {
    if (p.block != index) {
      continue;
    }
    for (uint32_t r = 0; r < p.count; r++) {
      const size_t at = size_t(p.slot + r) * 4;
      if (at + 4 > live.bytes.size()) {
        break;
      }
      std::memcpy(live.bytes.data() + at, k.floats[p.stage][p.constant + r], 16);
      if (const uint32_t source = render::ConstantSource(p.stage, p.constant + r)) {
        live_patches_.push_back({uint32_t(at * 4), source});
      }
    }
  }
  const uint32_t size = uint32_t(live.bytes.size() * 4);
  if (!live.block || live.size != size) {
    if (live.block) {
      backend_.DestroyBlock(live.block);
    }
    live.block = backend_.CreateBlock(size, live.bytes.data(), true);
    live.size = size;
  } else {
    backend_.UpdateBlock(live.block, live.bytes.data(), size);
  }
  live.frame = frame_;
  if (keeper_ && keeper_->keeping() && live.block) {
    keeper_->NoteOwnBlock(live.block, live.bytes.data(), size, live_patches_);
  }
  return live.block;
}

void SceneDraws::CheckBlocks(const draws::Draw& d) {
  // Each of the course blocks' slots against the replay's constants at the
  // marker (what its own draw would have read): which parts differ.
  namespace c = draws::course;
  const render::Constants& k = render::ShaderConstants();
  struct Part {
    const char* name;
    uint32_t block;      // d.blocks index
    uint32_t slot;       // first slot in the block
    uint32_t stage;      // 0 vertex, 1 pixel
    uint32_t constant;   // first constant
    uint32_t count;      // slots
  };
  static constexpr Part kParts[] = {
      {"matWVPVS", 0, c::pass::kViewProjection, 0, 0, 4},
      {"EyePos", 0, c::pass::kEye, 1, 4, 1},
      {"lights c5-c62", 2, c::lights::kPixelFirst, 1, 5, 58},
      {"matTXVPVS", 2, c::lights::kTextureProjection, 0, 70, 8},
      {"matPLVPVS", 2, c::lights::kProjector, 0, 87, 4},
      {"matPLMVPVS", 2, c::lights::kProjectorMasks, 0, 119, 16},
      {"ProjectionPos", 2, c::lights::kProjectionPos, 1, 68, 2},
      {"shadowMapSize", 2, c::lights::kShadowMapSize, 1, 77, 1},
      {"MatColorVS", 3, c::material::kMatColorVS, 0, 13, 1},
      {"PS c63-c67", 3, c::material::kBaseColor, 1, 63, 5},
  };
  check_draws_++;
  for (size_t i = 0; i < std::size(kParts); i++) {
    const Part& p = kParts[i];
    auto it = block_copies_.find(d.blocks[p.block]);
    if (it == block_copies_.end()) {
      continue;
    }
    bool same = true;
    float ours = 0, theirs = 0;
    uint32_t at = 0;
    for (uint32_t n = 0; n < p.count * 4 && same; n++) {
      const size_t o = size_t(p.slot) * 4 + n;
      ours = o < it->second.size() ? it->second[o] : 0.0f;
      theirs = k.floats[p.stage][p.constant + n / 4][n % 4];
      if (std::abs(ours - theirs) > 1e-4f * std::max(1.0f, std::abs(theirs))) {
        same = false;
        at = n;
      }
    }
    if (!same) {
      check_differs_[i]++;
      if (check_logged_[i]++ < 4) {
        ITC_LOG_INFO("native renderer: our draws' check: {} differs ({} {}: component {}: ours "
                     "{}, the replay's {})",
                     p.name, p.stage ? "PS c" : "VS c", p.constant + at / 4, at, ours, theirs);
      }
    }
  }
  // UseProjTex (PS b0) against the pass block's flag.
  if (auto it = block_copies_.find(d.blocks[0]); it != block_copies_.end()) {
    const bool ours = it->second.size() > c::pass::kFlags * 4 &&
                      it->second[c::pass::kFlags * 4] != 0.0f;
    const bool theirs = (k.bool_loop.bools[1][0] & 1u) != 0;
    if (ours != theirs) {
      check_differs_[14]++;
      if (check_logged_[14]++ < 4) {
        ITC_LOG_INFO("native renderer: our draws' check: UseProjTex ours {}, the replay's {}",
                     ours, theirs);
      }
    }
  }
  // Each binding's texture words against the replay stage's (stages other
  // than the layer classes').
  {
    const Program* program = GetProgram(d.program);
    for (uint32_t i = 0; program && i < program->textures.size(); i++) {
      const uint32_t stage = program->stages[i];
      if (d.textures[i].kind == draws::TextureKind::kLayerClass) {
        continue;
      }
      uint32_t ours[6];
      if (d.textures[i].kind == draws::TextureKind::kGameTexture) {
        render::TextureFetchWords(stage, d.textures[i].value, ours);
      } else {
        std::copy(render::TextureDescriptor(stage), render::TextureDescriptor(stage) + 6, ours);
      }
      const uint32_t* theirs = render::TextureDescriptor(stage);
      if (std::memcmp(ours, theirs, sizeof(ours)) != 0) {
        check_differs_[15]++;
        if (check_logged_[15]++ < 6) {
          ITC_LOG_INFO("native renderer: our draws' check: stage {}'s texture (kind {}) words "
                       "{:08X} {:08X}, the replay's {:08X} {:08X}",
                       stage, uint32_t(d.textures[i].kind), ours[0], ours[1], theirs[0], theirs[1]);
        }
      }
    }
  }
  if (check_draws_ % 20000 == 0) {
    std::string line;
    for (size_t i = 0; i < std::size(kParts); i++) {
      line += std::format(" {} {}", kParts[i].name, check_differs_[i]);
    }
    line += std::format(" UseProjTex {} textures {}", check_differs_[14], check_differs_[15]);
    ITC_LOG_INFO("native renderer: our draws' check: {} draws; differing:{}", check_draws_, line);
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
      texture_skips_total_++;
      continue;
    }
    const Program* program = GetProgram(d.program);
    auto mesh = meshes_.find(d.mesh);
    if (!program || mesh == meshes_.end() || !mesh->second.vertices || !mesh->second.indices) {
      other_skips_total_++;
      if (skipped_logged_++ < 3) {
        ITC_LOG_WARN("native renderer: our draw skipped (program {}, mesh {} {})",
                     program != nullptr, d.mesh, mesh != meshes_.end());
      }
      continue;
    }
    gpu::PipelineDesc desc{};
    std::memset(&desc, 0, sizeof(desc));  // compared and hashed as bytes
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
    if (d.state.from_replay) {
      // The bridge: the replay's state at the marker, as its own draws map
      // it (Passes' pipeline key).
      const render::RenderStates& states = render::States();
      desc.cull_mode = uint32_t(states.cull);
      desc.front_clockwise = states.front_clockwise;
      bool z_enable = pass.depth && states.z_enable;
      const bool z_write = pass.depth && states.z_write;
      if (z_enable && !z_write && states.z_func == gpu::CompareOp::kAlways) {
        z_enable = false;
      }
      desc.z_enable = z_enable;
      desc.z_write = z_write;
      desc.z_func = pass.depth ? uint32_t(states.z_func) : 0;
      const render::BlendState& blend = states.blend[0];
      desc.src_color = uint32_t(blend.src_color);
      desc.dst_color = uint32_t(blend.dst_color);
      desc.color_op = uint32_t(blend.color_op);
      desc.src_alpha = uint32_t(blend.src_alpha);
      desc.dst_alpha = uint32_t(blend.dst_alpha);
      desc.alpha_op = uint32_t(blend.alpha_op);
      desc.blend_enable =
          !(blend.src_color == gpu::BlendFactor::kOne && blend.dst_color == gpu::BlendFactor::kZero &&
            blend.color_op == gpu::BlendOp::kAdd && blend.src_alpha == gpu::BlendFactor::kOne &&
            blend.dst_alpha == gpu::BlendFactor::kZero && blend.alpha_op == gpu::BlendOp::kAdd);
      desc.write_mask = states.color_write[0] & 0xF;
      if (alpha_logged_ < 8 && (states.alpha_test != last_alpha_.test ||
                                states.alpha_func != last_alpha_.func ||
                                states.alpha_ref != last_alpha_.ref)) {
        // What the material block's alpha test should agree with (step 3:
        // the game thread writes it from the record; its function assumed).
        alpha_logged_++;
        last_alpha_ = {states.alpha_test, states.alpha_func, states.alpha_ref};
        ITC_LOG_INFO("native renderer: our draws: the replay's alpha test at a marker: {} "
                     "(function {}, reference {})",
                     states.alpha_test, uint32_t(states.alpha_func), states.alpha_ref);
      }
    }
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
    if (ITC_FLAG(scene_check_blocks) && d.state.from_replay) [[unlikely]] {
      CheckBlocks(d);
    }
    if (d.state.from_replay) {
      // The pass and lights blocks as the replay has them at the marker
      // (interpolation's blends; patched again in in-between frames).
      for (int b : {0, 2}) {
        if (blocks[b]) {
          if (gpu::Block* live = LiveBlock(d.blocks[b], uint32_t(b))) {
            blocks[b] = live;
          }
        }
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
