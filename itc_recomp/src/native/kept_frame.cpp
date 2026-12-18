// The tick replay's kept frames (kept_frame.h, docs/tick-replay.md).

#include "native/kept_frame.h"

#include "base/flat_map.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <format>
#include <map>
#include <type_traits>

#include "base/int_hash.h"
#include "base/log.h"
#include "debug/constant_churn.h"
#include "debug/render_phases.h"
#include "interpolation/blend_state.h"
#include "native/passes.h"

namespace native {

namespace {

enum class Op : uint8_t {
  kUse,
  kInlineUpload,
  kBindResources,
  kBeginPass,
  kEndPass,
  kViewport,
  kScissor,
  kDepthBias,
  kBlendConstants,
  kBindPipeline,
  kBindVertexBuffers,
  kBindIndexBuffer,
  kDraw,
  kDrawIndexed,
  kClearColor,
  kClearDepthStencil,
  kCopyImage,
  kBlitImage,
  kResolveImage,
  kDrawResolve,
  kApplyGamma,
  kSetDrawId,
  kEndFrame,
  kBindBlocks,
  kCount,
};

constexpr const char* kOpNames[] = {
    "use",       "inline upload", "bind resources", "begin pass",    "end pass",
    "viewport",  "scissor",       "depth bias",     "blend constants", "bind pipeline",
    "vertex buffers", "index buffer", "draw",       "draw indexed",  "clear color",
    "clear depth", "copy image",  "blit image",     "resolve image", "draw resolve",
    "apply gamma", "set draw id", "end frame", "bind blocks",
};
static_assert(std::size(kOpNames) == size_t(Op::kCount));

struct UseArgs {
  gpu::Image* image;
  gpu::Usage usage;
};
struct InlineUploadArgs {
  gpu::Buffer* staging;  // the tick's (diagnostics)
  uint64_t offset;       // from the slot's part of the region
  uint32_t size, bytes_at;
};
constexpr uint32_t kNoSet = UINT32_MAX;
struct BindResourcesArgs {
  gpu::Pipeline* pipeline;
  uint32_t sets[2];
  uint32_t blocks[4];
  uint32_t sizes[4];
  bool has_sizes, has_sources;
};
struct BindBlocksArgs {
  gpu::Pipeline* pipeline;
  uint32_t sets[2];
  gpu::Block* blocks[4];
};
struct BeginPassArgs {
  gpu::PassTarget color, depth;
  gpu::Rect area;
};
struct DepthBiasArgs {
  float constant, slope;
};
struct BlendConstantsArgs {
  float constants[4];
};
struct BindPipelineArgs {
  gpu::Pipeline* pipeline;
};
struct BindVertexBuffersArgs {
  gpu::Buffer* buffer;
  uint32_t count;
  uint64_t offsets[16];
};
struct BindIndexBufferArgs {
  gpu::Buffer* buffer;
  uint64_t offset;
  bool index_32bit;
};
struct DrawArgs {
  uint32_t vertices, instances, first_vertex, first_instance;
};
struct DrawIndexedArgs {
  uint32_t indices, instances, first_index;
  int32_t base_vertex;
  uint32_t first_instance;
};
struct ClearColorArgs {
  gpu::Image* image;
  uint32_t bits[4];
};
struct ClearDepthStencilArgs {
  gpu::Image* image;
  float depth;
  uint32_t stencil;
  bool clear_depth, clear_stencil;
};
struct CopyImageArgs {
  gpu::Image *source, *dest;
  uint32_t width, height;
};
struct BlitImageArgs {
  gpu::Image* source;
  gpu::Rect from;
  gpu::Image* dest;
  gpu::Rect to;
  gpu::Filter filter;
};
struct ApplyGammaArgs {
  gpu::Image* image;
  gpu::Extent2D size;
  uint16_t table[256];
};
struct SetDrawIdArgs {
  uint32_t id;
};
struct EndFrameArgs {
  gpu::Image* shown;
  gpu::Extent2D size;
};

struct BlockKey {
  const gpu::Buffer* buffer;
  uint32_t offset;
  bool operator==(const BlockKey&) const = default;
};
// Mixed down to the low bits: MSVC's unordered_map picks a bucket by the
// hash's low bits (a power-of-two count), and the blocks' offsets are
// multiples of the constants' alignment (256 on D3D11). Unmixed, a frame's
// ~7,000 blocks in the one ring shared 1/256 of the buckets (chains of
// ~230; ~17% of the Athlon's render thread, docs/windows.md).
struct BlockKeyHash {
  size_t operator()(const BlockKey& key) const {
    return size_t(base::MixBits(reinterpret_cast<uintptr_t>(key.buffer) * 0x9E3779B97F4A7C15ull ^
                                key.offset));
  }
};

// A pending patch list's place in the frame's pool (NotePatches, taken by
// the block's BindResources).
struct PatchRange {
  uint32_t first = 0, count = 0;
};

// An allocator whose resize leaves new bytes as they are: the kept frame's
// byte buffers are written over at once (std::vector's zeroing cost a call
// to memset per command recorded).
template <typename T>
struct NoInitAllocator : std::allocator<T> {
  template <typename U>
  struct rebind {
    using other = NoInitAllocator<U>;
  };
  NoInitAllocator() = default;
  template <typename U>
  NoInitAllocator(const NoInitAllocator<U>&) noexcept {}
  template <typename U>
  void construct(U* p) noexcept {
    ::new (static_cast<void*>(p)) U;
  }
  template <typename U, typename... Args>
  void construct(U* p, Args&&... args) {
    ::new (static_cast<void*>(p)) U(std::forward<Args>(args)...);
  }
};
using ByteBuffer = std::vector<uint8_t, NoInitAllocator<uint8_t>>;

}  // namespace

struct KeptFrame {
  struct Entry {
    Op op;
    uint32_t at;  // into args
  };
  struct Block {
    const gpu::Buffer* buffer;
    uint32_t offset, size, bytes_at;
    uint32_t patch_first, patch_count;
  };
  struct Set {
    gpu::Shader* shader;
    gpu::ShaderStage stage;
    uint32_t views_at, view_count, samplers_at, sampler_count;
  };
  std::vector<Entry> entries;
  ByteBuffer args;
  ByteBuffer bytes;
  std::vector<Block> blocks;
  std::vector<KeptPatch> patches;
  std::vector<Set> sets;
  std::vector<gpu::View*> views;
  std::vector<gpu::Sampler*> samplers;
  // Flat maps and a pool (cleared each frame, keeping their memory): a tick
  // frame's thousands of blocks and sets allocated a node each, and each
  // patched block a vector, freed again at the next (the Athlon's render
  // thread waits on memory: docs/windows.md, round sixteen).
  base::FlatMap<const gpu::TextureSet*, uint32_t, base::IntHash> set_index;
  base::FlatMap<BlockKey, uint32_t, BlockKeyHash> block_index;
  base::FlatMap<BlockKey, PatchRange, BlockKeyHash> pending_patches;
  std::vector<KeptPatch> pending_pool;
  std::shared_ptr<const interpolation::KeptSources> sources;
  // World sprites' corners in the inline vertices (bytes offset, into the
  // sources' sprite corners), found by value once the frame is done.
  struct SpritePatch {
    uint32_t byte, corner;
  };
  std::vector<SpritePatch> sprite_patches;
  uint32_t sprite_corners = 0;
  // Our own draws' blocks to rewrite patched (NoteOwnBlock).
  struct OwnBlock {
    gpu::Block* block;
    uint32_t bytes_at, size, patch_first, patch_count;
  };
  std::vector<OwnBlock> own_blocks;
  uint32_t slot = 0;
  float amount = 1;
  uint64_t tick = 0;
  uint64_t serial = 0;  // a new number for each recording
  const char* not_kept = nullptr;
  uint32_t draws = 0, lasting_uploads = 0, destroys = 0;

  void Clear() {
    own_blocks.clear();
    sprite_patches.clear();
    sprite_corners = 0;
    entries.clear();
    args.clear();
    bytes.clear();
    blocks.clear();
    patches.clear();
    sets.clear();
    views.clear();
    samplers.clear();
    set_index.clear();
    block_index.clear();
    pending_patches.clear();
    pending_pool.clear();
    sources.reset();
    not_kept = nullptr;
    draws = lasting_uploads = destroys = 0;
  }

  template <typename T>
  T& Put(Op op) {
    static_assert(std::is_trivially_copyable_v<T>);
    const uint32_t at = uint32_t((args.size() + 7) & ~size_t(7));
    args.resize(at + sizeof(T));
    entries.push_back({op, at});
    // Zeroed first (a constant size, inlined), so padding compares equal
    // (Compare's memcmp).
    std::memset(args.data() + at, 0, sizeof(T));
    return *new (args.data() + at) T{};
  }
  template <typename T>
  const T& Get(const Entry& entry) const {
    return *reinterpret_cast<const T*>(args.data() + entry.at);
  }
  uint32_t Bytes(const void* data, uint32_t size) {
    const uint32_t at = uint32_t((bytes.size() + 15) & ~size_t(15));
    // Whole 16-byte units: a block's bytes may be read as such (the D3D11
    // backend copies a block's size rounded up to 16 at bind).
    bytes.resize(at + ((size + 15) & ~15u));
    if (size) {
      std::memcpy(bytes.data() + at, data, size);
    }
    return at;
  }
  // The size in bytes of an op's args, for the plain comparison.
  static size_t ArgsSize(Op op) {
    switch (op) {
      case Op::kUse: return sizeof(UseArgs);
      case Op::kBeginPass: return sizeof(BeginPassArgs);
      case Op::kEndPass: return 0;
      case Op::kViewport: return sizeof(gpu::Viewport);
      case Op::kScissor: return sizeof(gpu::Rect);
      case Op::kDepthBias: return sizeof(DepthBiasArgs);
      case Op::kBlendConstants: return sizeof(BlendConstantsArgs);
      case Op::kBindPipeline: return sizeof(BindPipelineArgs);
      case Op::kDraw: return sizeof(DrawArgs);
      case Op::kDrawIndexed: return sizeof(DrawIndexedArgs);
      case Op::kClearColor: return sizeof(ClearColorArgs);
      case Op::kClearDepthStencil: return sizeof(ClearDepthStencilArgs);
      case Op::kCopyImage: return sizeof(CopyImageArgs);
      case Op::kBlitImage: return sizeof(BlitImageArgs);
      case Op::kResolveImage: return sizeof(CopyImageArgs);
      case Op::kDrawResolve: return sizeof(gpu::ResolveDraw);
      case Op::kApplyGamma: return sizeof(ApplyGammaArgs);
      case Op::kSetDrawId: return sizeof(SetDrawIdArgs);
      case Op::kEndFrame: return sizeof(EndFrameArgs);
      default: return 0;
    }
  }
};

// --tick_replay=check's counts, logged every 5 s.
struct KeepingBackend::Check {
  std::chrono::steady_clock::time_point last_log = std::chrono::steady_clock::now();
  uint64_t frames = 0, ticks_kept = 0, ticks_not_kept = 0, no_tick = 0, tick_mismatch = 0;
  std::map<std::string, uint64_t> not_kept;
  uint64_t same_op_count = 0, ops_compared = 0, ops_differing_kind = 0;
  uint64_t draws = 0, draws_same_structure = 0, draws_same_everything = 0;
  std::map<std::string, uint64_t> structure_by_op;  // the first differing op of a draw
  // Constant blocks, by block (system, vertex floats, pixel floats, bool/loop).
  struct BlockCounts {
    uint64_t compared = 0, equal = 0, size_differs = 0;
    uint64_t registers_patched_equal = 0, registers_patched_differ = 0;
    uint64_t registers_unpatched_differ = 0;
    uint64_t leftover_equal = 0, leftover_differ = 0;
    float max_patched = 0, max_unpatched = 0;
    std::map<uint32_t, uint64_t> unpatched_by_register;  // by register in the block
  } blocks[4];
  // Where the frames' ops first differ in kind.
  std::map<std::string, uint64_t> divergences;
  uint64_t divergence_at = 0, divergence_of = 0;
  uint64_t bind_pipeline = 0, bind_sets = 0, bind_sizes = 0;
  int samples = 0;
  // Patched registers by source kind: equal, differing, and the largest
  // difference.
  struct KindCounts {
    uint64_t equal = 0, differ = 0;
    float max = 0;
  } kinds[5];
  uint64_t inline_uploads = 0, inline_equal = 0, inline_size_differs = 0;
  // The kept frames' sizes and the cost of their constants.
  uint64_t kept_ops = 0, kept_blocks = 0, kept_bytes = 0, kept_sets = 0, kept_patches = 0,
           kept_sources = 0, kept_draws = 0, kept_frames = 0;
  double evaluate_us = 0, patch_us = 0;
  uint64_t evaluations = 0;
};

KeepingBackend::KeepingBackend(std::unique_ptr<gpu::Backend> inner)
    : inner_(std::move(inner)),
      tick_(std::make_unique<KeptFrame>()),
      candidate_(std::make_unique<KeptFrame>()),
      check_(std::make_unique<Check>()) {}

KeepingBackend::~KeepingBackend() = default;

void KeepingBackend::PrepareFrame(Keep keep, float amount, uint64_t tick) {
  next_ = keep;
  next_amount_ = amount;
  next_tick_ = tick;
}

void KeepingBackend::SetInlineRegion(gpu::Buffer* arena, uint64_t start, uint64_t slot_bytes) {
  arena_ = arena;
  inline_start_ = start;
  inline_slot_bytes_ = slot_bytes;
}

void KeepingBackend::NotKept(const char* why) {
  if (recording_ && !recording_->not_kept) {
    recording_->not_kept = why;
  }
}

uint64_t KeepingBackend::recording_serial() const {
  return recording_ ? recording_->serial : 0;
}

namespace {
bool g_drawing_kept = false;  // --log_constant_churn: DrawKept's frame
}  // namespace

uint32_t KeepingBackend::BeginFrame() {
  const uint32_t slot = inner_->BeginFrame();
  debug::ConstantChurn_BeginFrame(g_drawing_kept);
  recording_ = nullptr;
  if (next_ == Keep::kTick) {
    recording_ = tick_.get();
  } else if (next_ == Keep::kCandidate) {
    recording_ = candidate_.get();
  }
  next_ = Keep::kNone;
  if (recording_) {
    recording_->Clear();
    recording_->serial = ++recordings_;
    recording_->slot = slot;
    recording_->amount = next_amount_;
    recording_->tick = next_tick_;
  }
  return slot;
}

bool KeepingBackend::EndFrame(gpu::Image* shown, gpu::Extent2D size) {
  if (recording_) {
    recording_->Put<EndFrameArgs>(Op::kEndFrame) = {shown, size};
  }
  return inner_->EndFrame(shown, size);
}

namespace {
struct DrawKeptStats {
  uint64_t ticks = 0, ticks_without_sources = 0, ticks_not_kept = 0, sprite_corners = 0,
           sprite_patches = 0;
  const char* not_kept = nullptr;  // the last reason
  uint64_t frames = 0, binds = 0, left_out = 0, patched = 0, skipped = 0, product_sources = 0;
  uint64_t blocks_placed = 0, blocks_with_patches = 0;  // placed in in-between frames
  std::chrono::steady_clock::time_point last{};
} g_draw_kept;
}  // namespace

// --tick_replay=on: the world sprites' corners the logic pass noted, found in
// the kept inline vertices by their bits (x, y and z in a row, host order).
static void FindSpriteCorners(KeptFrame& frame) {
  frame.sprite_patches.clear();
  const std::span<const interpolation::KeptSpriteCorner> corners =
      frame.sources ? interpolation::BlendState_KeptSpriteCorners(*frame.sources)
                    : std::span<const interpolation::KeptSpriteCorner>{};
  frame.sprite_corners = uint32_t(corners.size());
  if (corners.empty()) {
    return;
  }
  // By x: the first corner, then the next with the same x.
  static std::unordered_map<uint32_t, uint32_t> first;
  static std::vector<uint32_t> next;
  first.clear();
  next.assign(corners.size(), UINT32_MAX);
  for (uint32_t i = uint32_t(corners.size()); i-- > 0;) {
    auto [it, added] = first.try_emplace(corners[i].at[0], i);
    if (!added) {
      next[i] = it->second;
      it->second = i;
    }
  }
  for (const KeptFrame::Entry& e : frame.entries) {
    if (e.op != Op::kInlineUpload) {
      continue;
    }
    const auto& a = frame.Get<InlineUploadArgs>(e);
    const uint8_t* bytes = frame.bytes.data() + a.bytes_at;
    for (uint32_t at = 0; at + 12 <= a.size; at += 4) {
      uint32_t w[3];
      std::memcpy(w, bytes + at, 12);
      if (w[0] == 0) {
        continue;
      }
      auto it = first.find(w[0]);
      if (it == first.end()) {
        continue;
      }
      for (uint32_t i = it->second; i != UINT32_MAX; i = next[i]) {
        if (corners[i].at[1] == w[1] && corners[i].at[2] == w[2]) {
          frame.sprite_patches.push_back({a.bytes_at + at, i});
          at += 8;
          break;
        }
      }
    }
  }
}

void KeepingBackend::FinishFrame(std::shared_ptr<const interpolation::KeptSources> sources) {
  KeptFrame* frame = recording_;
  recording_ = nullptr;
  have_block_bytes_ = false;
  if (!frame) {
    return;
  }
  if (frame == tick_.get()) {
    frame->sources = std::move(sources);
    g_draw_kept.ticks++;
    if (frame->not_kept) {
      g_draw_kept.ticks_not_kept++;
      g_draw_kept.not_kept = frame->not_kept;
    }
    g_draw_kept.ticks_without_sources +=
        !frame->sources || interpolation::BlendState_KeptSourceCount(*frame->sources) == 0;
    FindSpriteCorners(*frame);
    g_draw_kept.sprite_corners += frame->sprite_corners;
    g_draw_kept.sprite_patches += frame->sprite_patches.size();
    Check& c = *check_;
    c.kept_frames++;
    c.kept_ops += frame->entries.size();
    c.kept_blocks += frame->blocks.size();
    c.kept_bytes += frame->bytes.size();
    c.kept_sets += frame->sets.size();
    c.kept_patches += frame->patches.size();
    c.kept_draws += frame->draws;
    c.kept_sources +=
        frame->sources ? interpolation::BlendState_KeptSourceCount(*frame->sources) : 0;
    if (frame->not_kept) {
      c.ticks_not_kept++;
      c.not_kept[frame->not_kept]++;
    } else {
      c.ticks_kept++;
    }
  } else {
    Compare(*tick_, *frame);
  }
}

void KeepingBackend::NotePatches(gpu::Buffer* buffer, uint32_t offset,
                                 std::span<const KeptPatch> patches) {
  if (!recording_) {
    return;
  }
  KeptFrame& f = *recording_;
  f.pending_patches[{buffer, offset}] = {uint32_t(f.pending_pool.size()),
                                         uint32_t(patches.size())};
  f.pending_pool.insert(f.pending_pool.end(), patches.begin(), patches.end());
}

void KeepingBackend::NoteOwnBlock(gpu::Block* block, const void* bytes, uint32_t size,
                                  std::span<const KeptPatch> patches) {
  if (!recording_ || !block) {
    return;
  }
  KeptFrame& f = *recording_;
  for (const KeptFrame::OwnBlock& o : f.own_blocks) {
    if (o.block == block) {
      return;
    }
  }
  const uint32_t at = uint32_t(f.bytes.size());
  f.bytes.resize(at + size);
  std::memcpy(f.bytes.data() + at, bytes, size);
  f.own_blocks.push_back({block, at, size, uint32_t(f.patches.size()), uint32_t(patches.size())});
  f.patches.insert(f.patches.end(), patches.begin(), patches.end());
}

void KeepingBackend::NoteBlockBytes(const uint8_t* const bytes[4]) {
  std::copy(bytes, bytes + 4, block_bytes_);
  have_block_bytes_ = true;
}

void KeepingBackend::DestroyImage(gpu::Image* image) {
  if (recording_) {
    recording_->destroys++;
  }
  inner_->DestroyImage(image);
}

void KeepingBackend::DestroyBuffer(gpu::Buffer* buffer) {
  if (recording_) {
    recording_->destroys++;
  }
  inner_->DestroyBuffer(buffer);
}

void KeepingBackend::DestroyView(gpu::View* view) {
  if (recording_) {
    recording_->destroys++;
  }
  inner_->DestroyView(view);
}

void KeepingBackend::Use(gpu::Image* image, gpu::Usage usage) {
  if (recording_) {
    recording_->Put<UseArgs>(Op::kUse) = {image, usage};
  }
  inner_->Use(image, usage);
}

void KeepingBackend::UploadImage(gpu::Buffer* staging, gpu::Image* image,
                                 const gpu::ImageUpload* regions, uint32_t count) {
  if (recording_) {
    recording_->lasting_uploads++;  // the image keeps it
  }
  inner_->UploadImage(staging, image, regions, count);
}

void KeepingBackend::UploadBuffer(gpu::Buffer* staging, gpu::Buffer* buffer,
                                  const gpu::BufferUpload& region) {
  if (recording_) {
    const uint64_t slot_start = inline_start_ + uint64_t(recording_->slot) * inline_slot_bytes_;
    if (buffer == arena_ && inline_slot_bytes_ && region.dest_offset >= slot_start &&
        region.dest_offset + region.size <= slot_start + inline_slot_bytes_) {
      const uint8_t* data = inner_->Mapped(staging);
      if (!data) {
        NotKept("inline upload not readable");
      } else {
        // Read back from staging memory: slow where it's write-combined, but
        // only the inline vertices (~60 KB a frame) and only while keeping.
        const uint32_t at =
            recording_->Bytes(data + region.source_offset, uint32_t(region.size));
        recording_->Put<InlineUploadArgs>(Op::kInlineUpload) = {
            staging, region.dest_offset - slot_start, uint32_t(region.size), at};
      }
    } else {
      recording_->lasting_uploads++;
    }
  }
  inner_->UploadBuffer(staging, buffer, region);
}

gpu::TextureSet* KeepingBackend::MakeTextureSet(gpu::Shader* shader, gpu::ShaderStage stage,
                                                gpu::View* const* views, uint32_t view_count,
                                                gpu::Sampler* const* samplers,
                                                uint32_t sampler_count, bool* found) {
  gpu::TextureSet* set =
      inner_->MakeTextureSet(shader, stage, views, view_count, samplers, sampler_count, found);
  NoteTextureSet(set, shader, stage, views, view_count, samplers, sampler_count);
  return set;
}

void KeepingBackend::NoteTextureSet(gpu::TextureSet* set, gpu::Shader* shader,
                                    gpu::ShaderStage stage, gpu::View* const* views,
                                    uint32_t view_count, gpu::Sampler* const* samplers,
                                    uint32_t sampler_count) {
  if (recording_ && set && !recording_->set_index.count(set)) {
    KeptFrame& f = *recording_;
    KeptFrame::Set kept{shader, stage, uint32_t(f.views.size()), view_count,
                        uint32_t(f.samplers.size()), sampler_count};
    f.views.insert(f.views.end(), views, views + view_count);
    f.samplers.insert(f.samplers.end(), samplers, samplers + sampler_count);
    f.set_index[set] = uint32_t(f.sets.size());
    f.sets.push_back(kept);
  }
}

bool KeepingBackend::DescribeConstants(gpu::Buffer* buffer, const uint32_t ranges[4]) {
  std::array<uint32_t, 4>& kept = constant_ranges_[buffer];
  std::copy(ranges, ranges + 4, kept.begin());
  return inner_->DescribeConstants(buffer, ranges);
}

void KeepingBackend::BindResources(gpu::Pipeline* pipeline, gpu::TextureSet* vertex,
                                   gpu::TextureSet* pixel, gpu::Buffer* constants,
                                   const uint32_t offsets[4], const uint32_t sizes[4],
                                   const uint8_t* const sources[4]) {
  if (recording_) {
    KeptFrame& f = *recording_;
    BindResourcesArgs a{};
    a.pipeline = pipeline;
    gpu::TextureSet* sets[2] = {vertex, pixel};
    // The last bind's sets and blocks first (many draws repeat them): the
    // same keys give the same indices within a recording.
    LastBind& last = last_bind_;
    if (last.serial != f.serial) {
      last = {};
      last.serial = f.serial;
    }
    for (int i = 0; i < 2; i++) {
      a.sets[i] = kNoSet;
      if (sets[i] && sets[i] == last.sets[i]) {
        a.sets[i] = last.set_indices[i];
      } else if (sets[i]) {
        auto it = f.set_index.find(sets[i]);
        if (it == f.set_index.end()) {
          NotKept("texture set not made this frame");
        } else {
          a.sets[i] = it->second;
          last.sets[i] = sets[i];
          last.set_indices[i] = it->second;
        }
      }
    }
    auto range = constant_ranges_.find(constants);
    for (int b = 0; b < 4; b++) {
      const uint32_t size = sizes ? sizes[b] : range != constant_ranges_.end() ? range->second[b] : 0;
      a.sizes[b] = sizes ? sizes[b] : 0;
      if (last.blocks[b] == constants && last.block_offsets[b] == offsets[b] && constants) {
        a.blocks[b] = last.block_indices[b];
        continue;
      }
      BlockKey key{constants, offsets[b]};
      const size_t known = f.block_index.size();
      uint32_t& index = f.block_index[key];
      if (f.block_index.size() != known) {
        index = uint32_t(f.blocks.size());
        const uint8_t* bytes = sources            ? sources[b]
                               : have_block_bytes_ ? block_bytes_[b]
                                                   : nullptr;
        if (!bytes && size) {
          bytes = inner_->Mapped(constants);
          bytes = bytes ? bytes + offsets[b] : nullptr;
        }
        KeptFrame::Block block{constants, offsets[b], size, 0, uint32_t(f.patches.size()), 0};
        if (bytes || !size) {
          block.bytes_at = f.Bytes(bytes, bytes ? size : 0);
        } else {
          NotKept("constant block not readable");
        }
        if (auto p = f.pending_patches.find(key);
            p != f.pending_patches.end() && p->second.count) {
          const auto from = f.pending_pool.begin() + p->second.first;
          f.patches.insert(f.patches.end(), from, from + p->second.count);
          block.patch_count = p->second.count;
          p->second.count = 0;  // taken (FlatMap has no erase)
        }
        f.blocks.push_back(block);
      }
      a.blocks[b] = index;
      last.blocks[b] = constants;
      last.block_offsets[b] = offsets[b];
      last.block_indices[b] = index;
    }
    a.has_sizes = sizes != nullptr;
    a.has_sources = sources != nullptr;
    f.Put<BindResourcesArgs>(Op::kBindResources) = a;
  }
  if (debug::ConstantChurn_On()) {
    auto range = constant_ranges_.find(constants);
    const uint8_t* bytes[4] = {};
    uint32_t block_sizes[4] = {};
    for (int b = 0; b < 4; b++) {
      block_sizes[b] = sizes ? sizes[b] : range != constant_ranges_.end() ? range->second[b] : 0;
      bytes[b] = sources ? sources[b] : have_block_bytes_ ? block_bytes_[b] : nullptr;
      if (!bytes[b] && block_sizes[b] && constants) {
        const uint8_t* mapped = inner_->Mapped(constants);
        bytes[b] = mapped ? mapped + offsets[b] : nullptr;
      }
    }
    debug::ConstantChurn_Bind(pipeline, bytes, block_sizes);
  }
  have_block_bytes_ = false;
  inner_->BindResources(pipeline, vertex, pixel, constants, offsets, sizes, sources);
}

void KeepingBackend::BindBlocks(gpu::Pipeline* pipeline, gpu::TextureSet* vertex,
                                gpu::TextureSet* pixel, gpu::Block* const blocks[4]) {
  if (recording_) {
    KeptFrame& f = *recording_;
    BindBlocksArgs a{};
    a.pipeline = pipeline;
    gpu::TextureSet* sets[2] = {vertex, pixel};
    for (int i = 0; i < 2; i++) {
      a.sets[i] = kNoSet;
      if (sets[i]) {
        auto it = f.set_index.find(sets[i]);
        if (it == f.set_index.end()) {
          NotKept("texture set not made this frame");
        } else {
          a.sets[i] = it->second;
        }
      }
    }
    std::copy(blocks, blocks + 4, a.blocks);
    f.Put<BindBlocksArgs>(Op::kBindBlocks) = a;
  }
  inner_->BindBlocks(pipeline, vertex, pixel, blocks);
}

void KeepingBackend::BeginPass(const gpu::PassTarget& color, const gpu::PassTarget& depth,
                               const gpu::Rect& area) {
  if (recording_) {
    recording_->Put<BeginPassArgs>(Op::kBeginPass) = {color, depth, area};
  }
  inner_->BeginPass(color, depth, area);
}

void KeepingBackend::EndPass() {
  if (recording_) {
    recording_->Put<UseArgs>(Op::kEndPass);
  }
  inner_->EndPass();
}

void KeepingBackend::SetViewport(const gpu::Viewport& viewport) {
  if (recording_) {
    recording_->Put<gpu::Viewport>(Op::kViewport) = viewport;
  }
  inner_->SetViewport(viewport);
}

void KeepingBackend::SetScissor(const gpu::Rect& scissor) {
  if (recording_) {
    recording_->Put<gpu::Rect>(Op::kScissor) = scissor;
  }
  inner_->SetScissor(scissor);
}

void KeepingBackend::SetDepthBias(float constant, float slope) {
  if (recording_) {
    recording_->Put<DepthBiasArgs>(Op::kDepthBias) = {constant, slope};
  }
  inner_->SetDepthBias(constant, slope);
}

void KeepingBackend::SetBlendConstants(const float constants[4]) {
  if (recording_) {
    BlendConstantsArgs& a = recording_->Put<BlendConstantsArgs>(Op::kBlendConstants);
    std::copy(constants, constants + 4, a.constants);
  }
  inner_->SetBlendConstants(constants);
}

void KeepingBackend::BindPipeline(gpu::Pipeline* pipeline) {
  if (recording_) {
    recording_->Put<BindPipelineArgs>(Op::kBindPipeline) = {pipeline};
  }
  inner_->BindPipeline(pipeline);
}

void KeepingBackend::BindVertexBuffers(gpu::Buffer* buffer, uint32_t count,
                                       const uint64_t* offsets) {
  if (recording_) {
    if (count > 16) {
      NotKept("more than 16 vertex buffers");
    } else {
      BindVertexBuffersArgs& a = recording_->Put<BindVertexBuffersArgs>(Op::kBindVertexBuffers);
      a.buffer = buffer;
      a.count = count;
      std::copy(offsets, offsets + count, a.offsets);
    }
  }
  inner_->BindVertexBuffers(buffer, count, offsets);
}

void KeepingBackend::BindIndexBuffer(gpu::Buffer* buffer, uint64_t offset, bool index_32bit) {
  if (recording_) {
    recording_->Put<BindIndexBufferArgs>(Op::kBindIndexBuffer) = {buffer, offset, index_32bit};
  }
  inner_->BindIndexBuffer(buffer, offset, index_32bit);
}

void KeepingBackend::Draw(uint32_t vertices, uint32_t instances, uint32_t first_vertex,
                          uint32_t first_instance) {
  if (recording_) {
    recording_->Put<DrawArgs>(Op::kDraw) = {vertices, instances, first_vertex, first_instance};
    recording_->draws++;
  }
  inner_->Draw(vertices, instances, first_vertex, first_instance);
}

void KeepingBackend::DrawIndexed(uint32_t indices, uint32_t instances, uint32_t first_index,
                                 int32_t base_vertex, uint32_t first_instance) {
  if (recording_) {
    recording_->Put<DrawIndexedArgs>(Op::kDrawIndexed) = {indices, instances, first_index,
                                                          base_vertex, first_instance};
    recording_->draws++;
  }
  inner_->DrawIndexed(indices, instances, first_index, base_vertex, first_instance);
}

void KeepingBackend::ClearColor(gpu::Image* image, const uint32_t bits[4]) {
  if (recording_) {
    ClearColorArgs& a = recording_->Put<ClearColorArgs>(Op::kClearColor);
    a.image = image;
    std::copy(bits, bits + 4, a.bits);
  }
  inner_->ClearColor(image, bits);
}

void KeepingBackend::ClearDepthStencil(gpu::Image* image, float depth, uint32_t stencil,
                                       bool clear_depth, bool clear_stencil) {
  if (recording_) {
    recording_->Put<ClearDepthStencilArgs>(Op::kClearDepthStencil) = {image, depth, stencil,
                                                                      clear_depth, clear_stencil};
  }
  inner_->ClearDepthStencil(image, depth, stencil, clear_depth, clear_stencil);
}

void KeepingBackend::CopyImage(gpu::Image* source, gpu::Image* dest, uint32_t width,
                               uint32_t height) {
  if (recording_) {
    recording_->Put<CopyImageArgs>(Op::kCopyImage) = {source, dest, width, height};
  }
  inner_->CopyImage(source, dest, width, height);
}

// Not kept: what it writes stays (a texture array's layer, filled once).
void KeepingBackend::CopyImageLayer(gpu::Image* source, uint32_t source_layer,
                                    gpu::Image* dest, uint32_t dest_layer, uint32_t levels) {
  inner_->CopyImageLayer(source, source_layer, dest, dest_layer, levels);
}

void KeepingBackend::BlitImage(gpu::Image* source, const gpu::Rect& from, gpu::Image* dest,
                               const gpu::Rect& to, gpu::Filter filter) {
  if (recording_) {
    recording_->Put<BlitImageArgs>(Op::kBlitImage) = {source, from, dest, to, filter};
  }
  inner_->BlitImage(source, from, dest, to, filter);
}

void KeepingBackend::ResolveImage(gpu::Image* source, gpu::Image* dest, uint32_t width,
                                  uint32_t height) {
  if (recording_) {
    recording_->Put<CopyImageArgs>(Op::kResolveImage) = {source, dest, width, height};
  }
  inner_->ResolveImage(source, dest, width, height);
}

void KeepingBackend::CopyBufferToImage(gpu::Buffer* buffer, gpu::Image* image,
                                       const gpu::ImageUpload* regions, uint32_t count) {
  NotKept("copy from a buffer (a movie)");
  inner_->CopyBufferToImage(buffer, image, regions, count);
}

void KeepingBackend::CopyImageToBuffer(gpu::Image* image, gpu::Buffer* buffer, uint64_t offset,
                                       uint32_t width, uint32_t height) {
  NotKept("read back (a dump)");
  inner_->CopyImageToBuffer(image, buffer, offset, width, height);
}

bool KeepingBackend::DrawResolve(const gpu::ResolveDraw& draw) {
  if (recording_) {
    recording_->Put<gpu::ResolveDraw>(Op::kDrawResolve) = draw;
  }
  return inner_->DrawResolve(draw);
}

bool KeepingBackend::DrawMovie(gpu::Image* const planes[3], gpu::Image* target,
                               const gpu::Rect& area) {
  NotKept("a movie");
  return inner_->DrawMovie(planes, target, area);
}

bool KeepingBackend::ApplyGamma(gpu::Image* image, gpu::Extent2D size,
                                const uint16_t table[256]) {
  if (recording_) {
    ApplyGammaArgs& a = recording_->Put<ApplyGammaArgs>(Op::kApplyGamma);
    a.image = image;
    a.size = size;
    std::copy(table, table + 256, a.table);
  }
  return inner_->ApplyGamma(image, size, table);
}

void KeepingBackend::SetDrawId(uint32_t id) {
  if (recording_) {
    recording_->Put<SetDrawIdArgs>(Op::kSetDrawId) = {id};
  }
  inner_->SetDrawId(id);
}

bool KeepingBackend::CanDrawKept() const {
  return !recording_ && !tick_->entries.empty() && !tick_->not_kept && tick_->sources &&
         tick_->entries.back().op == Op::kEndFrame;
}

float KeepingBackend::kept_amount() const { return tick_->amount; }
uint64_t KeepingBackend::kept_tick() const { return tick_->tick; }


bool KeepingBackend::DrawKept(Passes& passes, float amount, const std::string& dump) {
  debug::phases::Scope phase(debug::phases::kRenderInBetween);
  KeptFrame& k = *tick_;
  g_draw_kept.frames++;
  next_ = Keep::kNone;
  g_drawing_kept = true;
  const uint32_t slot = BeginFrame();
  g_drawing_kept = false;
  passes.BeginKeptFrame(slot);
  static std::vector<interpolation::KeptSourceValue> values;
  interpolation::BlendState_EvaluateKeptSources(*k.sources, amount, values);
  if (auto now = std::chrono::steady_clock::now(); now - g_draw_kept.last >= std::chrono::seconds(5)) {
    // Diagnostics: the first product source here and at the kept amount.
    std::string sample;
    static std::vector<interpolation::KeptSourceValue> at_kept;
    interpolation::BlendState_EvaluateKeptSources(*k.sources, k.amount, at_kept);
    for (size_t i = 0; i < values.size(); i++) {
      if (values[i].kind == interpolation::kKeptProduct) {
        sample = std::format("source {}: {:.4f} {:.4f} {:.4f} {:.4f} at {:.3f}, {:.4f} {:.4f} "
                             "{:.4f} {:.4f} at the kept {:.3f}", i + 1, values[i].v[0],
                             values[i].v[1], values[i].v[2], values[i].v[3], amount,
                             at_kept[i].v[0], at_kept[i].v[1], at_kept[i].v[2], at_kept[i].v[3],
                             k.amount);
        break;
      }
    }
    // How much the product sources move from the kept amount to this one.
    size_t moving = 0, products = 0;
    float most = 0;
    for (size_t i = 0; i < values.size(); i++) {
      if (values[i].kind != interpolation::kKeptProduct) {
        continue;
      }
      products++;
      float d = 0;
      for (int c = 0; c < 4; c++) {
        d = std::max(d, std::abs(values[i].v[c] - at_kept[i].v[c]));
      }
      moving += d > 1e-3f;
      most = std::max(most, d);
    }
    sample += std::format("; product sources {}, {} moving, most {:.4f}", products, moving, most);
    sample += std::format("; sprite corners {}, found {}; ticks not kept {}{}{}",
                          g_draw_kept.sprite_corners, g_draw_kept.sprite_patches,
                          g_draw_kept.ticks_not_kept, g_draw_kept.not_kept ? ", last: " : "",
                          g_draw_kept.not_kept ? g_draw_kept.not_kept : "");
    ITC_LOG_INFO("tick replay: {} ticks kept ({} without sources), {} in-between frames: {} "
                 "binds ({} left out), {} patches written, {} skipped; {} sources, {} patches "
                 "kept; {}",
                 g_draw_kept.ticks, g_draw_kept.ticks_without_sources, g_draw_kept.frames, g_draw_kept.binds, g_draw_kept.left_out, g_draw_kept.patched,
                 g_draw_kept.skipped, values.size(), k.patches.size(), sample);
    ITC_LOG_INFO("tick replay: in-between frames place {:.0f} constant blocks a frame, {:.0f} "
                 "of them patched",
                 double(g_draw_kept.blocks_placed) / std::max<uint64_t>(g_draw_kept.frames, 1),
                 double(g_draw_kept.blocks_with_patches) /
                     std::max<uint64_t>(g_draw_kept.frames, 1));
    g_draw_kept = {};
    g_draw_kept.last = now;
  }
  // The world sprites' corners at this amount, into the kept inline vertices.
  if (!k.sprite_patches.empty()) {
    const auto corners = interpolation::BlendState_KeptSpriteCorners(*k.sources);
    for (const KeptFrame::SpritePatch& p : k.sprite_patches) {
      const interpolation::KeptSpriteCorner& c = corners[p.corner];
      float v[3];
      for (int i = 0; i < 3; i++) {
        v[i] = c.before[i] + (c.now[i] - c.before[i]) * amount;
      }
      std::memcpy(k.bytes.data() + p.byte, v, 12);
    }
  }
  // The sets made for this kept frame in this frame slot's last in-between
  // frame, again while the backend keeps them (TextureSetGeneration).
  if (slot >= made_sets_.size()) {
    made_sets_.resize(slot + 1);
  }
  MadeSets& made = made_sets_[slot];
  if (const uint64_t generation = inner_->TextureSetGeneration();
      !generation || made.serial != k.serial || made.generation != generation) {
    made.sets.assign(k.sets.size(), nullptr);
    made.serial = k.serial;
    made.generation = generation;
  }
  placed_.assign(k.blocks.size(), Placed{nullptr, 0, nullptr, nullptr, UINT32_MAX});
  patched_.clear();
  // The blocks given by their bytes at bind (D3D11 without offsets: the
  // backend copies them then and never reads the ring): the ring's offsets
  // still taken, so each block keeps its own place as the backend tells
  // blocks apart, but nothing written there. An unpatched block's bytes
  // are the kept frame's; a patched one's are patched in patched_.
  const bool by_bytes = inner_->CopiesConstantsAtBind();
  const uint64_t old_start = inline_start_ + uint64_t(k.slot) * inline_slot_bytes_;
  const uint64_t new_start = inline_start_ + uint64_t(slot) * inline_slot_bytes_;
  auto rebase = [&](const gpu::Buffer* buffer, uint64_t offset) {
    if (buffer == arena_ && inline_slot_bytes_ && offset >= old_start &&
        offset < old_start + inline_slot_bytes_) {
      return offset - old_start + new_start;
    }
    return offset;
  };
  auto set = [&](uint32_t index) -> gpu::TextureSet* {
    if (index == kNoSet) {
      return nullptr;
    }
    if (!made.sets[index]) {
      const KeptFrame::Set& s = k.sets[index];
      made.sets[index] = inner_->MakeTextureSet(s.shader, s.stage, k.views.data() + s.views_at,
                                                 s.view_count, k.samplers.data() + s.samplers_at,
                                                 s.sampler_count);
    }
    return made.sets[index];
  };
  // A block written into the ring with its patches at this amount.
  gpu::Buffer* ring = nullptr;  // where the last block went
  auto place = [&](uint32_t index, uint32_t b) -> bool {
    const KeptFrame::Block& block = k.blocks[index];
    auto range = constant_ranges_.find(block.buffer);
    const uint32_t reserve = range != constant_ranges_.end() ? range->second[b] : block.size;
    Placed placed{};
    if (!passes.ReserveKeptConstants(std::max(reserve, block.size), placed.buffer, placed.offset,
                                     placed.data)) {
      return false;
    }
    uint8_t* to_patch = placed.data;
    if (by_bytes) {
      placed.data = nullptr;
      placed.scratch_at = UINT32_MAX;
      placed.kept = k.bytes.data() + block.bytes_at;
      if (block.patch_count) {
        placed.kept = nullptr;
        placed.scratch_at = uint32_t(patched_.size());
        patched_.resize(patched_.size() + ((block.size + 15) & ~15u));
        to_patch = patched_.data() + placed.scratch_at;
        std::memcpy(to_patch, k.bytes.data() + block.bytes_at, (block.size + 15) & ~15u);
      }
    } else if (block.size) {
      std::memcpy(placed.data, k.bytes.data() + block.bytes_at, block.size);
    }
    for (uint32_t p = 0; p < block.patch_count; p++) {
      const KeptPatch& patch = k.patches[block.patch_first + p];
      if (patch.source == 0 || patch.source > values.size() || patch.offset + 16 > block.size) {
        g_draw_kept.skipped++;
        continue;
      }
      g_draw_kept.patched++;
      const interpolation::KeptSourceValue& v = values[patch.source - 1];
      float* to = reinterpret_cast<float*>(to_patch + patch.offset);
      for (int c = 0; c < 4; c++) {
        if ((v.mask >> c) & 1) {
          to[c] = v.v[c];
        }
      }
    }
    placed_[index] = placed;
    ring = placed.buffer;
    g_draw_kept.blocks_placed++;
    g_draw_kept.blocks_with_patches += block.patch_count != 0;
    return true;
  };
  // Our own draws' blocks, patched at this amount (once a frame each, before
  // any draw).
  for (const KeptFrame::OwnBlock& o : k.own_blocks) {
    static std::vector<uint8_t> patched;
    patched.assign(k.bytes.data() + o.bytes_at, k.bytes.data() + o.bytes_at + o.size);
    for (uint32_t p = 0; p < o.patch_count; p++) {
      const KeptPatch& patch = k.patches[o.patch_first + p];
      if (patch.source == 0 || patch.source > values.size() || patch.offset + 16 > o.size) {
        continue;
      }
      const interpolation::KeptSourceValue& v = values[patch.source - 1];
      float* to = reinterpret_cast<float*>(patched.data() + patch.offset);
      for (int c = 0; c < 4; c++) {
        if ((v.mask >> c) & 1) {
          to[c] = v.v[c];
        }
      }
    }
    inner_->UpdateBlock(o.block, patched.data(), o.size);
  }
  for (const KeptFrame::Entry& e : k.entries) {
    switch (e.op) {
      case Op::kUse: {
        const auto& a = k.Get<UseArgs>(e);
        inner_->Use(a.image, a.usage);
        break;
      }
      case Op::kInlineUpload: {
        const auto& a = k.Get<InlineUploadArgs>(e);
        passes.PlaceKeptInline(k.bytes.data() + a.bytes_at, a.size, a.offset);
        break;
      }
      case Op::kBindResources: {
        const auto& a = k.Get<BindResourcesArgs>(e);
        // The four blocks in one ring buffer: placed again where an earlier
        // bind's went to another.
        bool ok = false;
        for (int attempt = 0; attempt < 3 && !ok; attempt++) {
          ok = true;
          gpu::Buffer* target = ring;
          for (uint32_t b = 0; b < 4 && ok; b++) {
            const Placed& p = placed_[a.blocks[b]];
            if (p.buffer && p.buffer == target) {
              continue;
            }
            if (!place(a.blocks[b], b)) {
              ok = false;
              attempt = 3;
              break;
            }
            if (target && ring != target) {
              ok = false;  // the ring moved on: the others again, there
              break;
            }
            target = ring;
          }
        }
        g_draw_kept.binds++;
        if (!ok) {
          g_draw_kept.left_out++;
          break;  // left out
        }
        uint32_t offsets[4];
        const uint8_t* sources[4];
        for (int b = 0; b < 4; b++) {
          const Placed& p = placed_[a.blocks[b]];
          offsets[b] = p.offset;
          sources[b] = p.data                       ? p.data
                       : p.scratch_at != UINT32_MAX ? patched_.data() + p.scratch_at
                                                    : p.kept;
        }
        if (debug::ConstantChurn_On()) {
          uint32_t block_sizes[4];
          for (int b = 0; b < 4; b++) {
            block_sizes[b] = k.blocks[a.blocks[b]].size;
          }
          debug::ConstantChurn_Bind(a.pipeline, sources, block_sizes);
        }
        inner_->BindResources(a.pipeline, set(a.sets[0]), set(a.sets[1]), ring, offsets,
                              a.has_sizes ? a.sizes : nullptr,
                              a.has_sources || by_bytes ? sources : nullptr);
        break;
      }
      case Op::kBindBlocks: {
        const auto& a = k.Get<BindBlocksArgs>(e);
        inner_->BindBlocks(a.pipeline, set(a.sets[0]), set(a.sets[1]), a.blocks);
        break;
      }
      case Op::kBeginPass: {
        const auto& a = k.Get<BeginPassArgs>(e);
        inner_->BeginPass(a.color, a.depth, a.area);
        break;
      }
      case Op::kEndPass: inner_->EndPass(); break;
      case Op::kViewport: inner_->SetViewport(k.Get<gpu::Viewport>(e)); break;
      case Op::kScissor: inner_->SetScissor(k.Get<gpu::Rect>(e)); break;
      case Op::kDepthBias: {
        const auto& a = k.Get<DepthBiasArgs>(e);
        inner_->SetDepthBias(a.constant, a.slope);
        break;
      }
      case Op::kBlendConstants: inner_->SetBlendConstants(k.Get<BlendConstantsArgs>(e).constants); break;
      case Op::kBindPipeline: inner_->BindPipeline(k.Get<BindPipelineArgs>(e).pipeline); break;
      case Op::kBindVertexBuffers: {
        const auto& a = k.Get<BindVertexBuffersArgs>(e);
        uint64_t offsets[16];
        for (uint32_t i = 0; i < a.count; i++) {
          offsets[i] = rebase(a.buffer, a.offsets[i]);
        }
        inner_->BindVertexBuffers(a.buffer, a.count, offsets);
        break;
      }
      case Op::kBindIndexBuffer: {
        const auto& a = k.Get<BindIndexBufferArgs>(e);
        inner_->BindIndexBuffer(a.buffer, rebase(a.buffer, a.offset), a.index_32bit);
        break;
      }
      case Op::kDraw: {
        const auto& a = k.Get<DrawArgs>(e);
        inner_->Draw(a.vertices, a.instances, a.first_vertex, a.first_instance);
        break;
      }
      case Op::kDrawIndexed: {
        const auto& a = k.Get<DrawIndexedArgs>(e);
        inner_->DrawIndexed(a.indices, a.instances, a.first_index, a.base_vertex, a.first_instance);
        break;
      }
      case Op::kClearColor: {
        const auto& a = k.Get<ClearColorArgs>(e);
        inner_->ClearColor(a.image, a.bits);
        break;
      }
      case Op::kClearDepthStencil: {
        const auto& a = k.Get<ClearDepthStencilArgs>(e);
        inner_->ClearDepthStencil(a.image, a.depth, a.stencil, a.clear_depth, a.clear_stencil);
        break;
      }
      case Op::kCopyImage: {
        const auto& a = k.Get<CopyImageArgs>(e);
        inner_->CopyImage(a.source, a.dest, a.width, a.height);
        break;
      }
      case Op::kBlitImage: {
        const auto& a = k.Get<BlitImageArgs>(e);
        inner_->BlitImage(a.source, a.from, a.dest, a.to, a.filter);
        break;
      }
      case Op::kResolveImage: {
        const auto& a = k.Get<CopyImageArgs>(e);
        inner_->ResolveImage(a.source, a.dest, a.width, a.height);
        break;
      }
      case Op::kDrawResolve: inner_->DrawResolve(k.Get<gpu::ResolveDraw>(e)); break;
      case Op::kApplyGamma: {
        const auto& a = k.Get<ApplyGammaArgs>(e);
        inner_->ApplyGamma(a.image, a.size, a.table);
        break;
      }
      case Op::kSetDrawId: inner_->SetDrawId(k.Get<SetDrawIdArgs>(e).id); break;
      case Op::kEndFrame: {
        const auto& a = k.Get<EndFrameArgs>(e);
        if (!dump.empty()) {
          passes.DumpShown(a.size, dump);
          ITC_LOG_INFO("tick replay: dumped {} at {:.3f}: kept amount {:.3f}, tick {}, {} "
                       "patches written so far ({} skipped, {} binds), {} kept, {} blocks, {} values", dump, amount,
                       k.amount, k.tick, g_draw_kept.patched, g_draw_kept.skipped,
                       g_draw_kept.binds, k.patches.size(), k.blocks.size(), values.size());
        }
        passes.EndUploads();
        return inner_->EndFrame(a.shown, a.size);
      }
      case Op::kCount: break;
    }
  }
  return false;
}

// --tick_replay=check: a render-only frame against the tick's kept frame,
// given the kept frame's blends at the render-only frame's amount.
void KeepingBackend::Compare(const KeptFrame& tick, const KeptFrame& frame) {
  Check& c = *check_;
  c.frames++;
  auto log = [&] {
    auto now = std::chrono::steady_clock::now();
    if (now - c.last_log < std::chrono::seconds(5)) {
      return;
    }
    const double frames = double(std::max<uint64_t>(c.frames, 1));
    const double kept = double(std::max<uint64_t>(c.kept_frames, 1));
    std::string not_kept;
    for (const auto& [why, n] : c.not_kept) {
      not_kept += std::format(" {}: {};", why, n);
    }
    std::string structure;
    for (const auto& [op, n] : c.structure_by_op) {
      structure += std::format(" {}: {:.1f};", op, n / frames);
    }
    auto pct = [](uint64_t a, uint64_t b) { return b ? 100.0 * double(a) / double(b) : 0.0; };
    static constexpr const char* kBlockNames[] = {"system", "vertex floats", "pixel floats",
                                                  "bool/loop"};
    std::string blocks;
    for (int b = 0; b < 4; b++) {
      const Check::BlockCounts& k = c.blocks[b];
      // The registers (in the block) most often differing unpatched.
      std::vector<std::pair<uint64_t, uint32_t>> top;
      for (const auto& [r, n] : k.unpatched_by_register) {
        top.push_back({n, r});
      }
      std::sort(top.rbegin(), top.rend());
      std::string regs;
      for (size_t i = 0; i < std::min<size_t>(top.size(), 8); i++) {
        regs += std::format(" +{}:{}", top[i].second, top[i].first);
      }
      blocks += std::format(
          " {}: {:.1f}% of {} equal ({} sizes differ), registers patched {} equal / {} differ "
          "(max {:.3g}), left from an earlier frame {} equal / {} differ, unpatched {} differ "
          "(max {:.3g}; most:{});",
          kBlockNames[b], pct(k.equal, k.compared), k.compared, k.size_differs,
          k.registers_patched_equal, k.registers_patched_differ, k.max_patched, k.leftover_equal,
          k.leftover_differ, k.registers_unpatched_differ, k.max_unpatched, regs);
    }
    static constexpr const char* kKindNames[] = {"products", "world matrices", "eyes",
                                                 "pixel registers", "light slots"};
    std::string kinds;
    for (int k = 0; k < 5; k++) {
      kinds += std::format(" {} {} equal / {} differ (max {:.3g});", kKindNames[k],
                           c.kinds[k].equal, c.kinds[k].differ, c.kinds[k].max);
    }
    std::string divergences;
    for (const auto& [what, n] : c.divergences) {
      divergences += std::format(" {}: {};", what, n);
    }
    ITC_LOG_INFO(
        "tick replay check: other ops (passes, clears, copies, resolves) first differing at "
        "{:.0f}% of the frame:{} draws differing by pipeline {}, texture sets {}, constant "
        "sizes {}",
        c.divergence_of ? 100.0 * double(c.divergence_at) / double(c.divergence_of) : 0.0,
        divergences, c.bind_pipeline, c.bind_sets, c.bind_sizes);
    ITC_LOG_INFO(
        "tick replay check: {} render-only frames ({} without a kept tick, {} of another tick); "
        "ticks kept {}, not kept {} ({}); same draw count {:.1f}%, other ops differing {:.1f} a "
        "frame; draws {:.0f} a frame, same structure {:.2f}%, same in everything {:.2f}%; what "
        "differs first in a draw, a frame:{} blocks:{} patched registers by source:{} inline "
        "uploads {:.1f}% of {} equal ({} sizes differ); kept frame: {:.0f} ops, {:.0f} draws, "
        "{:.0f} blocks, {:.0f} KB, {:.0f} texture sets, {:.0f} patches, {:.0f} sources; its "
        "constants at another amount {:.0f} us (sources {:.0f} us, blocks {:.0f} us)",
        c.frames, c.no_tick, c.tick_mismatch, c.ticks_kept, c.ticks_not_kept, not_kept,
        pct(c.same_op_count, c.frames), c.ops_differing_kind / frames, c.draws / frames,
        pct(c.draws_same_structure, c.draws), pct(c.draws_same_everything, c.draws), structure,
        blocks, kinds, pct(c.inline_equal, c.inline_uploads), c.inline_uploads,
        c.inline_size_differs, c.kept_ops / kept, c.kept_draws / kept, c.kept_blocks / kept,
        c.kept_bytes / kept / 1024.0, c.kept_sets / kept, c.kept_patches / kept,
        c.kept_sources / kept,
        (c.evaluate_us + c.patch_us) / double(std::max<uint64_t>(c.evaluations, 1)),
        c.evaluate_us / double(std::max<uint64_t>(c.evaluations, 1)),
        c.patch_us / double(std::max<uint64_t>(c.evaluations, 1)));
    *check_ = Check{};
    check_->last_log = now;
  };
  if (tick.entries.empty() || !tick.sources) {
    c.no_tick++;
    log();
    return;
  }
  if (tick.tick != frame.tick) {
    c.tick_mismatch++;
    log();
    return;
  }
  if (tick.not_kept || frame.not_kept) {
    log();
    return;
  }
  // The kept frame's blends at this frame's amount, and its blocks patched
  // (all of them, as an in-between frame would).
  using Clock = std::chrono::steady_clock;
  auto t0 = Clock::now();
  static std::vector<interpolation::KeptSourceValue> values;
  interpolation::BlendState_EvaluateKeptSources(*tick.sources, frame.amount, values);
  auto t1 = Clock::now();
  static std::vector<uint8_t> patched;
  patched.assign(tick.bytes.begin(), tick.bytes.end());
  for (const KeptFrame::Block& block : tick.blocks) {
    for (uint32_t p = 0; p < block.patch_count; p++) {
      const KeptPatch& patch = tick.patches[block.patch_first + p];
      if (patch.source == 0 || patch.source > values.size() || patch.offset + 16 > block.size) {
        continue;
      }
      const interpolation::KeptSourceValue& v = values[patch.source - 1];
      float* to = reinterpret_cast<float*>(patched.data() + block.bytes_at + patch.offset);
      for (int k = 0; k < 4; k++) {
        if ((v.mask >> k) & 1) {
          to[k] = v.v[k];
        }
      }
    }
  }
  auto t2 = Clock::now();
  c.evaluate_us += std::chrono::duration<double, std::micro>(t1 - t0).count();
  c.patch_us += std::chrono::duration<double, std::micro>(t2 - t1).count();
  c.evaluations++;

  // Each pair of blocks compared once.
  std::unordered_map<uint64_t, bool> compared;
  auto compare_block = [&](int b, uint32_t ti, uint32_t fi) -> bool {
    const uint64_t key = uint64_t(ti) << 32 | fi;
    if (auto it = compared.find(key); it != compared.end()) {
      return it->second;
    }
    const KeptFrame::Block& tb = tick.blocks[ti];
    const KeptFrame::Block& fb = frame.blocks[fi];
    Check::BlockCounts& k = c.blocks[b];
    k.compared++;
    bool equal = true;
    if (tb.size != fb.size) {
      k.size_differs++;
      equal = false;
    } else {
      const uint8_t* a = patched.data() + tb.bytes_at;
      const uint8_t* f = frame.bytes.data() + fb.bytes_at;
      equal = std::memcmp(a, f, tb.size) == 0;
      // By register: patched or not, and how far apart.
      uint32_t p = 0;
      for (uint32_t at = 0; at + 16 <= tb.size; at += 16) {
        while (p < tb.patch_count && tick.patches[tb.patch_first + p].offset < at) {
          p++;
        }
        const KeptPatch* patch = p < tb.patch_count && tick.patches[tb.patch_first + p].offset == at
                                     ? &tick.patches[tb.patch_first + p]
                                     : nullptr;
        const float* x = reinterpret_cast<const float*>(a + at);
        const float* y = reinterpret_cast<const float*>(f + at);
        const bool same = std::memcmp(x, y, 16) == 0;
        float diff = 0;
        if (!same) {
          for (int i = 0; i < 4; i++) {
            float d = std::abs(x[i] - y[i]);
            diff = std::max(diff, std::isfinite(d) ? d : 1e30f);
          }
        }
        if (patch && patch->source == kKeptLeftover) {
          (same ? k.leftover_equal : k.leftover_differ)++;
        } else if (patch) {
          (same ? k.registers_patched_equal : k.registers_patched_differ)++;
          k.max_patched = std::max(k.max_patched, diff);
          if (patch->source && patch->source <= values.size()) {
            Check::KindCounts& kind = c.kinds[values[patch->source - 1].kind];
            (same ? kind.equal : kind.differ)++;
            kind.max = std::max(kind.max, diff);
          }
        } else if (!same) {
          k.registers_unpatched_differ++;
          k.max_unpatched = std::max(k.max_unpatched, diff);
          k.unpatched_by_register[at / 16]++;
          if (c.samples < 12 && b == 1 && at >= 16 * 9 && at < 16 * 13) {
            c.samples++;
            ITC_LOG_INFO(
                "tick replay check: vertex block +{} (of {} registers, block {} of the tick's) "
                "tick ({:.6g} {:.6g} {:.6g} {:.6g}) frame ({:.6g} {:.6g} {:.6g} {:.6g}) amount "
                "{:.3f}",
                at / 16, tb.size / 16, ti, x[0], x[1], x[2], x[3], y[0], y[1], y[2], y[3],
                frame.amount);
          }
        }
      }
    }
    k.equal += equal;
    compared[key] = equal;
    return equal;
  };
  auto set_equal = [&](uint32_t ts, uint32_t fs) {
    if (ts == kNoSet || fs == kNoSet) {
      return ts == fs;
    }
    const KeptFrame::Set& a = tick.sets[ts];
    const KeptFrame::Set& b = frame.sets[fs];
    return a.shader == b.shader && a.stage == b.stage && a.view_count == b.view_count &&
           a.sampler_count == b.sampler_count &&
           std::equal(tick.views.begin() + a.views_at,
                      tick.views.begin() + a.views_at + a.view_count,
                      frame.views.begin() + b.views_at) &&
           std::equal(tick.samplers.begin() + a.samplers_at,
                      tick.samplers.begin() + a.samplers_at + a.sampler_count,
                      frame.samplers.begin() + b.samplers_at);
  };
  // An arena offset as an in-between frame would have it: inline vertices
  // from the start of their frame's part.
  auto relative = [&](const KeptFrame& f, const gpu::Buffer* buffer, uint64_t offset) {
    const uint64_t start = inline_start_ + uint64_t(f.slot) * inline_slot_bytes_;
    if (buffer == arena_ && inline_slot_bytes_ && offset >= start &&
        offset < start + inline_slot_bytes_) {
      return (offset - start) | (uint64_t(1) << 63);
    }
    return offset;
  };

  // Each draw's state as the ops leave it (an op one frame repeats and the
  // other skips leaves the same state), the other ops (passes, clears,
  // copies, resolves) in order, and the inline uploads in order.
  struct DrawState {
    gpu::Pipeline* pipeline = nullptr;
    uint32_t sets[2] = {kNoSet, kNoSet};
    uint32_t blocks[4] = {UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX};
    uint32_t sizes[4] = {};
    gpu::Buffer* vertex_buffer = nullptr;
    uint32_t vertex_count = 0;
    uint64_t vertex_offsets[16] = {};
    gpu::Buffer* index_buffer = nullptr;
    uint64_t index_offset = 0;
    bool index_32bit = false;
    gpu::Viewport viewport;
    gpu::Rect scissor;
    float bias[2] = {}, blend[4] = {};
    uint32_t pass = 0;
    const KeptFrame::Entry* draw = nullptr;
  };
  struct Walk {
    std::vector<DrawState> draws;
    std::vector<const KeptFrame::Entry*> others, inlines;
  };
  auto walk = [&](const KeptFrame& f, Walk& w) {
    DrawState state;
    for (const KeptFrame::Entry& e : f.entries) {
      switch (e.op) {
        case Op::kBindResources: {
          const auto& a = f.Get<BindResourcesArgs>(e);
          state.pipeline = a.pipeline;
          std::copy(a.sets, a.sets + 2, state.sets);
          std::copy(a.blocks, a.blocks + 4, state.blocks);
          std::copy(a.sizes, a.sizes + 4, state.sizes);
          break;
        }
        case Op::kBindPipeline: state.pipeline = f.Get<BindPipelineArgs>(e).pipeline; break;
        case Op::kBindVertexBuffers: {
          const auto& a = f.Get<BindVertexBuffersArgs>(e);
          state.vertex_buffer = a.buffer;
          state.vertex_count = a.count;
          for (uint32_t k = 0; k < 16; k++) {
            state.vertex_offsets[k] = k < a.count ? relative(f, a.buffer, a.offsets[k]) : 0;
          }
          break;
        }
        case Op::kBindIndexBuffer: {
          const auto& a = f.Get<BindIndexBufferArgs>(e);
          state.index_buffer = a.buffer;
          state.index_offset = relative(f, a.buffer, a.offset);
          state.index_32bit = a.index_32bit;
          break;
        }
        case Op::kViewport: state.viewport = f.Get<gpu::Viewport>(e); break;
        case Op::kScissor: state.scissor = f.Get<gpu::Rect>(e); break;
        case Op::kDepthBias: {
          const auto& a = f.Get<DepthBiasArgs>(e);
          state.bias[0] = a.constant;
          state.bias[1] = a.slope;
          break;
        }
        case Op::kBlendConstants: {
          const auto& a = f.Get<BlendConstantsArgs>(e);
          std::copy(a.constants, a.constants + 4, state.blend);
          break;
        }
        case Op::kDraw:
        case Op::kDrawIndexed:
          state.draw = &e;
          w.draws.push_back(state);
          break;
        case Op::kInlineUpload: w.inlines.push_back(&e); break;
        case Op::kUse: case Op::kSetDrawId: break;
        case Op::kBeginPass: state.pass++; [[fallthrough]];
        default: w.others.push_back(&e); break;
      }
    }
  };
  static Walk tw, fw;
  tw.draws.clear(); tw.others.clear(); tw.inlines.clear();
  fw.draws.clear(); fw.others.clear(); fw.inlines.clear();
  walk(tick, tw);
  walk(frame, fw);
  c.same_op_count += tw.draws.size() == fw.draws.size();
  // The other ops, in order: the first of another kind or with other args.
  const size_t others = std::min(tw.others.size(), fw.others.size());
  for (size_t i = 0; i < others; i++) {
    const KeptFrame::Entry& te = *tw.others[i];
    const KeptFrame::Entry& fe = *fw.others[i];
    c.ops_compared++;
    const size_t size = KeptFrame::ArgsSize(te.op);
    if (te.op != fe.op ||
        (size && std::memcmp(tick.args.data() + te.at, frame.args.data() + fe.at, size) != 0)) {
      c.ops_differing_kind++;
      c.divergences[std::format("{} -> {}", kOpNames[size_t(te.op)], kOpNames[size_t(fe.op)])]++;
      c.divergence_at += i;
      c.divergence_of += tw.others.size();
      break;
    }
  }
  if (tw.others.size() != fw.others.size()) {
    c.divergences["other ops' count"]++;
  }
  // Inline uploads, in order.
  const size_t inlines = std::min(tw.inlines.size(), fw.inlines.size());
  for (size_t i = 0; i < inlines; i++) {
    const auto& a = tick.Get<InlineUploadArgs>(*tw.inlines[i]);
    const auto& b = frame.Get<InlineUploadArgs>(*fw.inlines[i]);
    c.inline_uploads++;
    if (a.size != b.size || a.offset != b.offset) {
      c.inline_size_differs++;
    } else if (std::memcmp(tick.bytes.data() + a.bytes_at, frame.bytes.data() + b.bytes_at,
                           a.size) == 0) {
      c.inline_equal++;
    }
  }
  // The draws, by place.
  const size_t n = std::min(tw.draws.size(), fw.draws.size());
  for (size_t i = 0; i < n; i++) {
    const DrawState& a = tw.draws[i];
    const DrawState& b = fw.draws[i];
    const char* differs = nullptr;
    const size_t draw_size = KeptFrame::ArgsSize(a.draw->op);
    if (a.draw->op != b.draw->op ||
        std::memcmp(tick.args.data() + a.draw->at, frame.args.data() + b.draw->at, draw_size)) {
      differs = "draw";
    } else if (a.pipeline != b.pipeline) {
      differs = "pipeline";
      c.bind_pipeline++;
    } else if (!set_equal(a.sets[0], b.sets[0]) || !set_equal(a.sets[1], b.sets[1])) {
      differs = "texture sets";
      c.bind_sets++;
    } else if (!std::equal(a.sizes, a.sizes + 4, b.sizes)) {
      differs = "constant sizes";
      c.bind_sizes++;
    } else if (a.vertex_buffer != b.vertex_buffer || a.vertex_count != b.vertex_count ||
               !std::equal(a.vertex_offsets, a.vertex_offsets + 16, b.vertex_offsets)) {
      differs = "vertex buffers";
    } else if (a.index_buffer != b.index_buffer || a.index_offset != b.index_offset ||
               a.index_32bit != b.index_32bit) {
      differs = "index buffer";
    } else if (std::memcmp(&a.viewport, &b.viewport, sizeof(a.viewport)) ||
               std::memcmp(&a.scissor, &b.scissor, sizeof(a.scissor)) ||
               std::memcmp(a.bias, b.bias, sizeof(a.bias)) ||
               std::memcmp(a.blend, b.blend, sizeof(a.blend))) {
      differs = "viewport, scissor, bias or blend";
    } else if (a.pass != b.pass) {
      differs = "pass";
    }
    bool constants = true;
    for (int k = 0; k < 4; k++) {
      if (a.blocks[k] != UINT32_MAX && b.blocks[k] != UINT32_MAX &&
          !compare_block(k, a.blocks[k], b.blocks[k])) {
        constants = false;
      }
    }
    c.draws++;
    c.draws_same_structure += !differs;
    c.draws_same_everything += !differs && constants;
    if (differs) {
      c.structure_by_op[differs]++;
    }
  }
  log();
}

}  // namespace native
