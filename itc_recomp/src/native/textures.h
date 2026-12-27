// Milestone 3 of the native renderer (docs/archived_docs/native-renderer.md): textures
// from the texture fetch constants, read from guest memory, untiled and
// byte-swapped into Vulkan images, and samplers. Our own code (layout,
// untiling and format mapping as the 360's GPU stores textures; see
// "Textures" in docs/archived_docs/gpu-functions.md), not the SDK's texture cache.

#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include "gpu/types.h"
#include "native/scale.h"
#include "render/state.h"

namespace gpu {
class Backend;
}

namespace native {

class TextureCache {
 public:
  TextureCache();
  ~TextureCache();

  bool Init(gpu::Backend& backend, uint32_t frames_in_flight);

  // Render thread. After the frame's fence has been waited on.
  void BeginFrame(uint32_t frame_index);

  // The fetch constant's texture as a view of the given type, with the
  // fetch constant's swizzle; loaded as needed, and reloaded after the
  // library's memcpy writes its memory. Null if the texture can't be had (unsupported format or
  // dimension, view type mismatch, staging full): use a placeholder.
  // fetch: the 6 words, in host order. Both answer from a table of earlier
  // answers by the same words while the generation (below) holds
  // (--native_renderer_cache_texture_bindings), so Stats count only the
  // calls that weren't answered from it. Before the table, each fetch
  // constant's last answer (fetch_constant: its index, 0-31).
  gpu::View* GetView(const uint32_t fetch[6], gpu::ImageType view_type, uint32_t fetch_constant);
  // The fetch constant's texture's image, loaded as GetView loads it (the
  // merged course draws copy it into a texture array's layer): its format,
  // size, levels and swizzle, and a number that changes whenever its
  // contents change (a load, a reload). `image` is its own, or (`in_layer`)
  // the texture array whose layer `layer` holds it (MoveIntoLayer). False
  // for a resolve destination, a cube or 3D texture, or one that can't be
  // had.
  struct ImageInfo {
    gpu::Image* image = nullptr;
    uint32_t layer = 0;
    bool in_layer = false;
    gpu::Format format = gpu::Format::kUndefined;
    uint32_t width = 0, height = 0, levels = 0, swizzle = 0;
    gpu::Swizzle components[4] = {};  // its views' (the swizzle applied)
    uint64_t serial = 0;
  };
  bool GetImage(const uint32_t fetch[6], uint32_t fetch_constant, ImageInfo& out);

  // A texture stored once (docs/textures.md, "Textures in layer arrays"):
  // once a texture array's layer holds a copy of a texture (its serial),
  // the texture's own image is let go and the texture is drawn from that
  // layer (its views are views of the layer). The texture arrays (render
  // thread, outside a render pass for the calls that copy) keep the cache
  // told where those layers go:
  // - MoveIntoLayer: `array`'s layer `layer` holds the texture of `fetch`
  //   at `serial`: if it still has its own image, it lives in the layer from
  //   now on. False if it stays as it is (a reload since, a texture that
  //   can't live in a layer, one already in a layer).
  // - LeaveLayer: the layer is about to be overwritten or dropped: a texture
  //   living in it gets its own image again (a copy of the layer).
  // - LeaveArray: the same for every layer of `array` (it's freed).
  // - MoveArray: `array` made again as `to` (grown or trimmed), its layers
  //   below `layers` copied over: the textures in them live in `to` (those
  //   past it must have left first).
  bool MoveIntoLayer(const uint32_t fetch[6], uint64_t serial, gpu::Image* array, uint32_t layer);
  void LeaveLayer(gpu::Image* array, uint32_t layer);
  void LeaveArray(gpu::Image* array);
  void MoveArray(gpu::Image* array, gpu::Image* to, uint32_t layers);
  // How many textures live only in a layer, and how many left one (copied
  // back out, LeaveLayer) since the last call (for the log).
  uint32_t TexturesInLayers() const;
  uint64_t TakeLayerLeaves();
  // A sampler as the stage's state describes it (render::StageSampler), for
  // the texture in `fetch` (its level range; a cube map clamps to the edge).
  gpu::Sampler* GetSampler(const render::SamplerState& state, const uint32_t fetch[6]);
  // Diagnostics (--log_samplers): the sampler GetSampler makes for these, and
  // the texture's size, levels (min_level to max_level) and whether it's a
  // cube. False when the fetch words give no layout (the sampler as for one
  // level).
  bool DescribeSampler(const render::SamplerState& state, const uint32_t fetch[6],
                       gpu::SamplerDesc& desc, uint32_t& width, uint32_t& height,
                       uint32_t& min_level, uint32_t& max_level, bool& cube) const;
  // The post-swizzle signedness of each component, 2 bits each (the
  // translator's swizzled signs byte; the shaders no longer apply them:
  // a texture with signs is logged).
  static uint8_t SwizzledSigns(const uint32_t fetch[6]);

  // A resolve's destination texture (fetch: its fetch constant, addresses
  // physical): an image of its size and format, made on first use at
  // `scale` times its size (the resolution scale of the target first
  // resolved into it; see "Resolution" in docs/archived_docs/native-renderer.md), which
  // draws sampling a texture at its base address then get instead of
  // guest memory (the emulated GPU doesn't write resolves back). Left
  // sampled, or undefined while `fresh`. False if its format can't be a
  // color target.
  struct ResolveDestination {
    gpu::Image* object;  // its image (Use: undefined while fresh)
    gpu::Format format;
    uint32_t width, height;            // the guest's
    uint32_t host_width, host_height;  // the image's (scaled)
    Scale scale;                       // the scale it was made at
    bool fresh;
    // It holds a pass's image handed over (HandOver), not its own.
    bool handed;
    gpu::Format native_format;  // its own image's format
    // The guest's format is normalized (0-1): its own image may be floats
    // all the same (GetResolveDestination), so writes and readers clamp.
    bool normalized;
    // A resolve has copied into it (RestoreResolveDestination): it isn't
    // handed images (a partial copy keeps what's outside its rectangle).
    bool copied;
  };
  bool GetResolveDestination(const uint32_t fetch[6], Scale scale, ResolveDestination& out);

  // A pass's image handed to a resolve destination in place of a copy
  // (docs/archived_docs/pc-renderer.md, step 4): the pass has drawn into its texture.
  // The image (in `format`) becomes the destination's
  // (GetResolveDestination made it first), left sampled by the caller. What the copy did is left to
  // the readers: red and blue exchanged by the views' swizzle
  // (swap_red_blue), and reader_scale (ReaderScale). Returns the image the
  // destination held when it's of `format` (a pass's image handed over
  // before: the target draws into it next), else retires it and returns
  // none.
  struct HandedImage {
    gpu::Image* object = nullptr;
    gpu::Format format = gpu::Format::kUndefined;
    // A depth target's: its depth sampled (as the resolve's 24_8 copy
    // holds), the views taking the depth alone.
    bool depth = false;
  };
  HandedImage HandOver(const uint32_t fetch[6], Scale scale, const HandedImage& image,
                       bool swap_red_blue, float reader_scale);
  // Before a resolve copies into the destination: marked as copied into
  // from now on, and if it holds a handed image, made its own again (a new
  // image of its format); `out` as from GetResolveDestination.
  bool RestoreResolveDestination(const uint32_t fetch[6], Scale scale, ResolveDestination& out);
  // Whether the destination still holds `image` (handed over).
  bool HoldsHanded(const uint32_t fetch[6], Scale scale, const gpu::Image* image) const;
  // An image the passes own and are done with (a target freed, a movie
  // plane): destroyed, with the views the cache keeps for it (a handed
  // image's, given back), once no frame in flight can use it; its memory
  // counted off gpu_memory's kImage then.
  void RetirePassImage(gpu::Image* image);
  // What a draw's sampling of the texture applies (xe_interface.glsl's
  // xe_texture_result): 0 nothing; above 0 times it, clamped to 0-1 (what
  // the resolve's exponent bias and a normalized destination did); below 0
  // times its negation.
  float ReaderScale(const uint32_t fetch[6]) const;

  // Diagnostics: whether [start, end) (physical) overlaps a texture held.
  bool Holds(uint32_t start, uint32_t end) const;
  // A debugging aid: the texture's first level (first layer) decoded from
  // guest memory into the host format's bytes, uncompressed formats only.
  // With --readback_resolve=full, a resolve destination's memory holds what
  // the emulated GPU resolved.
  static bool DecodeGuest(const uint32_t fetch[6], std::vector<uint8_t>& out,
                          gpu::Format& format, uint32_t& width, uint32_t& height);

  // A debugging aid: makes GetView give nothing (so placeholders) for some
  // textures: from guest memory (all, or of one format), or resolve
  // destinations (all, or at one address).
  enum class Hide { kNone, kMemory, kMemoryFormat, kResolved, kResolvedAddress };
  // A debugging aid: samplers use only each texture's first level.
  void set_base_level_only(bool base_only) {
    if (base_only != base_level_only_) {
      sampler_generation_++;
    }
    base_level_only_ = base_only;
  }
  // A debugging aid: hash every texture used each frame, to check that the
  // library's memcpy is how textures' memory changes (a change without a
  // recorded write is counted and reloaded).
  void set_verify_every_frame(bool every) { verify_every_frame_ = every; }
  void set_debug_hide(Hide hide, uint32_t value = 0) {
    if (hide != debug_hide_ || value != debug_hide_value_) {
      generation_++;
      memory_generation_++;
    }
    debug_hide_ = hide;
    debug_hide_value_ = value;
  }

  // Bumped whenever GetView's result for some fetch constant may change
  // without its words changing, or a call may have work to do (a texture
  // marked written, to reload; a resolve changing which image an address
  // samples; the debug hide), so results kept from before must be asked
  // again. Not for first loads or new textures: those happen only on a
  // fetch constant's first use.
  uint64_t generation() const { return generation_; }
  // Moves with generation() except when a resolve destination already drawn
  // from gets its next image: GetView's answers for textures from memory
  // stay good while it holds.
  uint64_t memory_generation() const { return memory_generation_; }
  // Whether an answer stands until memory_generation moves (not with the
  // flags that look every texture up at every call).
  bool answers_stand() const { return cache_bindings_ && !verify_every_frame_; }
  // Whether GetView's last answer was (or may have been) a resolve
  // destination's: kept only while generation() holds, not
  // memory_generation().
  bool last_view_resolved() const { return last_view_resolved_; }
  // The same for samplers (bumped when base_level_only changes).
  uint64_t sampler_generation() const { return sampler_generation_; }
  // GetView answers not kept in the table so far (null, a
  // reload deferred, or the table off): a caller keeping what it built from
  // answers can tell whether all of them would be asked again.
  uint64_t unkept_answers() const { return unkept_answers_; }
  // What bumped it, and textures made, since the last call (a diagnostic).
  struct GenerationEvents {
    uint64_t marked_frames = 0, resolve_changes = 0, created = 0;
  };
  GenerationEvents TakeGenerationEvents();

  // XPR files' events, at the frame's start (TextureCache_XprLoaded).
  void ProcessXprs();

  struct Stats {
    uint64_t loaded = 0, reloaded = 0, loaded_bytes = 0, unsupported = 0, mismatched = 0,
             deferred = 0;
    // Lookups answered with a resolve destination; of those, ones whose
    // fetch constant has another size or format than the resolve made.
    uint64_t resolved_hits = 0, resolved_mismatched = 0;
    // memcpy's writes into the physical views, and textures they marked to be
    // reloaded.
    uint64_t writes = 0, marked = 0;
    // With verify_every_frame: textures whose memory changed with no write
    // recorded, and an example: its address and how many frames after it was
    // first loaded.
    uint64_t unrecorded = 0;
    uint32_t unrecorded_sample = UINT32_MAX, unrecorded_frames = 0;
    uint32_t textures = 0, samplers = 0;
    uint32_t unsupported_sample = UINT32_MAX;  // format << 8 | dimension
    // A texture of another dimension than the shader declares: declared view
    // type << 16 | format << 8 | dimension, and its size.
    uint32_t mismatched_sample = UINT32_MAX, mismatched_width = 0, mismatched_height = 0;
  };
  Stats TakeStats();
  // Lookups so far that found a texture of another dimension than declared
  // (not reset by TakeStats).
  uint64_t mismatched_total() const;

 private:
  struct State;
  // GetView worked out in full; `cacheable`: whether the
  // answer may be kept until the generation changes.
  gpu::View* LookUpView(const uint32_t fetch[6], gpu::ImageType view_type, bool& cacheable);
  // The sampler made from `desc`, kept by its fields.
  gpu::Sampler* SamplerFor(const gpu::SamplerDesc& desc);
  std::unique_ptr<State> state_;
  bool cache_bindings_ = true;
  bool log_writes_ = false;
  uint64_t sampler_generation_ = 0;
  uint64_t unkept_answers_ = 0;
  Hide debug_hide_ = Hide::kNone;
  bool base_level_only_ = false;
  bool verify_every_frame_ = false;
  uint32_t debug_hide_value_ = 0;
  uint64_t generation_ = 0;
  // Moves with generation_ except when a resolve destination already drawn
  // from its page gets its next image (several times a frame): the answers
  // for textures from memory stay good then (GetView), only the resolved
  // ones' views change.
  uint64_t memory_generation_ = 0;
  // Whether LookUpView's last answer was a resolve destination's.
  bool last_lookup_resolved_ = false;
  // last_view_resolved().
  bool last_view_resolved_ = true;
  uint64_t races_seen_ = 0;
  GenerationEvents events_;
};

// The game left a race (main thread): the texture cache frees its loaded
// textures at its next frame.
void TextureCache_RaceLeft();
// An XPR file loaded (its data block, guest address and size, and each
// texture's fetch constant as its header has it), and released: its
// textures are uploaded at a frame's start and its data's pages given back
// (docs/archived_docs/pc-renderer.md, step 2b). Any thread.
// `converted`: ConvertXprFile's, its textures ready to upload, with each one's
// fingerprint (empty otherwise).
void TextureCache_XprLoaded(uint32_t data, uint32_t size,
                            std::vector<std::array<uint32_t, 6>> fetches, bool converted,
                            const std::vector<uint64_t>& contents);

// An XPR file's textures (`file` whole: its header, header block and data)
// untiled and byte swapped in place, for the asset cache: each texture's base
// level where its base address says and its mips from its mip address, layer
// by layer with no padding; every level, 4444 not widened. Its magic word
// becomes kConvertedXprMagic, and a hash of each texture's contents (big-endian,
// 0: none) takes the place of two words of its header the files all have the
// same, which XPR::Create puts back. Returns the textures converted; 0, the file as
// it was, for one that isn't textures only, or has a texture the cache can't
// draw or whose data isn't all in the file. Any thread.
constexpr uint32_t kXpr2Magic = 0x58505232;           // 'XPR2'
constexpr uint32_t kConvertedXprMagic = 0x58505243;  // 'XPRC'
constexpr uint32_t kXprFingerprintAt = 20;             // in a texture's header, 8 bytes
constexpr uint32_t kXprFingerprintWas = 0xFFFF0000;    // both words
uint32_t ConvertXprFile(uint8_t* file, size_t bytes);
void TextureCache_XprReleased(uint32_t data);

}  // namespace native
