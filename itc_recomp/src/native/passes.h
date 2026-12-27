// The native renderer's passes (docs/archived_docs/native-renderer.md,
// docs/archived_docs/shader-rework.md): a target of our own per bound surface, cleared,
// drawn into by our own draws' lists (draws/draws.h, native/scene_draws.h)
// in the order the frame's packet gives, and resolved into the destination
// textures' images, which later draws sample. The 360 commands' replay
// that drew here before is gone.

#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "gpu/types.h"
#include "state.h"
#include "textures.h"

namespace draws {
struct Packet;
}

namespace native {

// Resolve flags of ours, beside the game's (the XDK's D3DRESOLVE layout:
// bits 0-2, the fragments in 4-6, 0x100, 0x200, the exponent bias in
// 26-31; bits 16 and 17 are free there). Our own recorders set them on the
// resolves they record (draws::frame::Chain::Resolve); the game's never do.
// - kResolveDiscardSource: what the source holds after the resolve isn't
//   needed: its next use draws over all of it opaquely. A hand-over then
//   leaves nothing to copy back (Passes::State::RestoreContents).
// - kResolveIntoFrame: the source (render target `flags & 3`) is resolved
//   whole into the device's render target 0 (the frame: the one
//   kRestoreTargets puts back; one sample), at the same place, instead of
//   into the destination texture, which is left as it was. The scene
//   target's race view uses it in place of a resolve into its texture and a
//   quad copying that over the frame.
inline constexpr uint32_t kResolveDiscardSource = 0x00010000u;
inline constexpr uint32_t kResolveIntoFrame = 0x00020000u;

// Direct3D 9 with --shadow_resolution=0.75x: the shadows at 1x (the 360's
// size) read with 8 taps rather than 16, for slow GPUs. Not with the other
// renderers, where 0.75x is a scale like any other. Read at start-up, after
// scene_programs::SetShaderModel3.
bool EightShadowTaps();

class Passes {
 public:
  Passes();
  ~Passes();

  // resolution_scale: every target and resolve destination is drawn this
  // many times its guest size (docs/renderer.md, "Resolution"): those of the frame's shape by both
  // its parts, the others by the smaller.
  bool Init(gpu::Backend& backend, uint32_t frames_in_flight,
            Scale resolution_scale);

  // Render thread. Before a frame's first pass.
  void BeginFrame(uint32_t frame_index);
  // Our own draws (docs/archived_docs/shader-rework.md, draws/draws.h): the frame's
  // packet (blocks updated, meshes made), and a list: a pass list's ops
  // applied, or its draws in the pass the bound targets give.
  void BeginScenePacket(const draws::Packet* packet);
  void DrawSceneList(uint32_t list);
  // The packet's chunks from its places, in the draw order's order
  // (render::DrawQueue, draws::DrawOrder::Sort).
  void DrawQueue();
  // A clear (render::Clear: flags, a D3DCOLOR, Z, stencil) and a resolve
  // (render::Resolve).
  void Clear(uint32_t flags, uint32_t color, float z,
             uint32_t stencil, bool rects);
  void Resolve(uint32_t flags, const int32_t* rect,
               uint32_t destination, const int32_t* point, bool level_or_slice,
               const float* clear_color, float clear_z, uint32_t clear_stencil);
  // Predicated tiling (see "Predicated tiling" in docs/archived_docs/gpu-functions.md):
  // begun, then ended with one resolve of the whole tiled target.
  void BeginTiling(uint32_t width, uint32_t height, float clear);
  void EndTiling(uint32_t flags, uint32_t destination, float clear);
  // A movie's frame (docs/archived_docs/native-movies.md), drawn over render target 0 of
  // `device`: the Y plane (width x height) and the half-size U and V, rows
  // with no padding, stretched over the target's top-left 1280x720 guest
  // pixels, as the movie library drew them.
  struct MoviePlanes {
    uint32_t width = 0, height = 0;
    const uint8_t* y = nullptr;
    const uint8_t* u = nullptr;
    const uint8_t* v = nullptr;
  };
  void DrawMovie(const MoviePlanes& planes);
  // The frame's end (sub_8258D998): the game resolves render target 0
  // whole into a front buffer texture (`front_buffer`, its fetch constant
  // at +28). That target is then shown.
  void FrontBufferResolve(uint32_t front_buffer);
  // Ends the frame's drawing and picks the image `shown()` returns (in its
  // copy source usage), of which the returned size is shown: the frame's
  // target itself when it can be shown as it is (one sample, no
  // --xbox_gamma, no dump, no show_resolve), else the shown image (RGBA16F,
  // made at its first use) with the frame copied into it, or with
  // show_resolve >= 0 that resolve of the frame's destination (a debugging
  // aid).
  // dump: also copy what's shown (dump_prefix: its file name) and, with
  // dump_resolves, the frame's resolve destinations into memory, for
  // WriteDump once the frame is done (a debugging aid).
  gpu::Extent2D EndFrame(int32_t show_resolve, bool dump,
                         const std::string& dump_prefix = "shown", bool dump_resolves = true);
  // Hand a pass's image to its resolve's destination texture when the
  // resolve is a whole-image copy (on by default; docs/archived_docs/pc-renderer.md,
  // step 4).
  void set_hand_over_resolves(bool hand_over);
  // A debugging aid: the dump's frames with the textures from memory, or
  // the resolve destinations, hidden (TextureCache::set_debug_hide).
  void set_debug_hide(TextureCache::Hide hide, uint32_t value = 0);
  void set_base_level_only(bool base_only);
  // A debugging aid: the texture cache's set_verify_every_frame.
  void set_verify_textures(bool every_frame);
  // After a frame that dumped has finished on the GPU: writes each image as
  // a PFM file into the directory (tools/pfm_to_png.py makes PNGs of them).
  void WriteDump(const std::string& directory);
  // How many resolves the last frame made (a race frame makes about 25).
  size_t frame_resolve_count() const;
  gpu::Image* shown() const;

  // Logged by the renderer.
  struct Stats {
    uint32_t targets = 0;
    // Movie frames drawn (DrawMovie).
    uint64_t movie_draws = 0;
    uint64_t clears = 0, clear_rects = 0, extra_targets = 0;
    // Resolves done; skipped (no source or destination, a level or slice
    // other than 0, a destination format we can't draw into); flags with
    // bits we don't know, and an example.
    uint64_t resolves = 0, resolves_skipped = 0, resolve_unknown_flags = 0;
    // Of the resolves done, those that handed the target's image over, and
    // targets whose contents were copied back from a handed image (drawn
    // into or read again without a clear).
    uint64_t resolves_handed = 0, resolves_copied_back = 0;
    // Hand-overs whose copy-back was left out (kResolveDiscardSource), and
    // resolves drawn straight into the frame's target (kResolveIntoFrame).
    uint64_t copy_backs_discarded = 0, resolves_into_target = 0;
    // Frames shown from the frame's target itself, and through the shown
    // image.
    uint64_t frames_shown_direct = 0, frames_shown_copied = 0;
    // Predicated tilings begun, and the resolves their ends made.
    uint64_t tilings = 0, tiled_resolves = 0;
    uint32_t resolve_flags_sample = 0;
    TextureCache::Stats textures;
  };
  Stats TakeStats();

 private:
  struct State;
  std::unique_ptr<State> state_;
};

}  // namespace native
