// Milestones 2-4 of the native renderer (docs/native-renderer.md): draws
// every pass of a frame (see "A race frame's passes" in
// docs/gpu-functions.md), textured, each into a target of our own per
// bound surface; clears them, and turns resolves into draws into the
// destination textures' images, which later draws sample.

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

class KeepingBackend;

class Passes {
 public:
  Passes();
  ~Passes();

  // base: the guest memory base. resolution_scale: every target and resolve
  // destination is drawn this many times its guest size (see "Resolution"
  // in docs/native-renderer.md).
  bool Init(gpu::Backend& backend, uint32_t frames_in_flight,
            float resolution_scale);

  // The tick replay (native/kept_frame.h): the backend wrapper keeping
  // frames, told the constant blocks' interpolated registers and bytes.
  void SetKeeper(KeepingBackend* keeper);

  // The tick replay's in-between frame (native/kept_frame.h), in slot
  // `frame_index`: its constant ring and inline vertices start empty; room
  // for a constant block of `range` bytes in the ring (its buffer, offset and
  // memory; false if there's none); kept inline vertices copied in (their
  // arena offset, UINT32_MAX if they don't fit).
  void BeginKeptFrame(uint32_t frame_index);
  bool ReserveKeptConstants(uint32_t range, gpu::Buffer*& buffer, uint32_t& offset,
                            uint8_t*& data);
  uint32_t PlaceKeptInline(const void* data, uint32_t size, uint64_t slot_offset);
  // An in-between frame's shown image, for WriteDump once it's done (a
  // debugging aid: --tick_replay_dump_frames).
  void DumpShown(gpu::Extent2D extent, const std::string& name);

  // Render thread. Before a frame's first command.
  void BeginFrame(uint32_t frame_index);
  // A merged objects' group's marker (render::LayerDrawMarker): the next
  // draw is drawn with its shaders' layer versions and the classes' arrays.
  void TakeLayerDraw(uint32_t class0, uint32_t class1, bool parts);
  // Our own draws (docs/shader-rework.md, draws/draws.h): the frame's
  // packet at the replay's start (blocks updated, meshes made), and a
  // list's marker (render::SceneMarker): its draws in the pass the bound
  // targets give.
  void BeginScenePacket(const draws::Packet* packet);
  void DrawSceneList(uint32_t list);
  // Render queue `queue`'s chunks from the packet's places, in the queue's
  // order (render::DrawQueue).
  void DrawQueue(uint32_t queue);
  // A car part's matrices (vertex c0-c7 now) for the car's group draws
  // (render::CarPartMarker).
  void TakeCarPart(uint32_t number);
  // An indexed draw (render::DrawIndexed): command 18's item fields.
  void DrawIndexed(uint32_t type, uint32_t base_start,
                   uint32_t primitive_count);
  // A draw of vertices given inline (render::DrawUP: DrawPrimitiveUP,
  // command 19, and the helper object's draws, command 15): `data` a guest
  // address. type: the primitive type; count: vertices; stride in bytes.
  void InlineDraw(uint32_t type, uint32_t count,
                  uint32_t stride, uint32_t data);
  // A clear (render::Clear, command 26's item fields) and a resolve
  // (render::Resolve, command 25's).
  void Clear(uint32_t flags, uint32_t color, float z,
             uint32_t stencil, bool rects);
  void Resolve(uint32_t flags, const int32_t* rect,
               uint32_t destination, const int32_t* point, bool level_or_slice,
               const float* clear_color, float clear_z, uint32_t clear_stencil);
  // Predicated tiling (see "Predicated tiling" in docs/gpu-functions.md):
  // after command 32 (BeginTiling); each Resolve the library's EndTiling
  // (command 33) makes, tile of tiles, with its arguments (guest addresses
  // of the rectangle, point and clear color, 0 if none); after command 33.
  void BeginTiling(uint32_t width, uint32_t height, float clear);
  void EndTiling(uint32_t flags, uint32_t destination, float clear);
  // A movie's frame (docs/native-movies.md), drawn over render target 0 of
  // `device` at the place of the command that drew it (command 28): the Y
  // plane (width x height) and the half-size U and V, rows with no padding,
  // stretched over the target's top-left 1280x720 guest pixels, as the
  // movie library drew them.
  struct MoviePlanes {
    uint32_t width = 0, height = 0;
    const uint8_t* y = nullptr;
    const uint8_t* u = nullptr;
    const uint8_t* v = nullptr;
  };
  void DrawMovie(uint32_t device,
                 const MoviePlanes& planes);
  // The frame's end (sub_8258D998, outside the command list): the game
  // resolves render target 0 of `device` whole into a front buffer texture
  // (`front_buffer`, its fetch constant at +28). That target is then shown.
  void FrontBufferResolve(uint32_t device,
                          uint32_t front_buffer);
  // Ends the frame's drawing and puts what's to be shown into the image
  // `shown()` returns, in TRANSFER_SRC_OPTIMAL: the frame resolved to the
  // front buffer (else the main view, as in frames without one), or with
  // show_resolve >= 0 that resolve of the frame's destination (a debugging
  // aid). Returns the size of what was put there.
  // dump: also copy the frame's resolve destinations and what's shown
  // into memory, for WriteDump once the frame is done (a debugging aid).
  // dump_prefix: the shown image's file name; dump_resolves: the resolves
  // too.
  gpu::Extent2D EndFrame(int32_t show_resolve, bool dump,
                      const std::string& dump_prefix = "shown", bool dump_resolves = true);
  // For the next frames: the texture cache's debug_hide (see TextureCache).
  void set_debug_hide(TextureCache::Hide hide, uint32_t value = 0);
  // Debugging aids: skip the draws of a pixel shader (0: none); describe
  // each draw of the frames recorded, written with the next dump
  // (draws.txt); the pixel shaders the last frame drew the main view with.
  void set_skip_pixel_shader(uint64_t hash);
  // Leave out the game's motion blur (its pixel shader's draws; --motion_blur).
  void set_skip_motion_blur(bool skip);
  // For set_skip_pixel_shader: skip the draws without a pixel shader.
  static constexpr uint64_t kSkipNoPixelShader = 1;
  void set_record_draws(bool record);
  // A diagnostic (--native_renderer_log_draw_changes): each frame's draws
  // described (as draws.txt's lines, with the viewport and scissor), and the
  // stretch that differs from the last frame's logged when they differ.
  void set_log_draw_changes(bool log);
  // Called once a frame after EndFrame: compares and logs, then clears the
  // frame's recorded draws (unless a dump wants them).
  void LogDrawChanges();
  // A diagnostic: log the glow history's cross-fades and write-backs once a
  // second, by logic and render-only frames.
  void set_log_glow(bool log);
  std::vector<uint64_t> main_view_pixel_shaders() const;
  void set_skip_repeated_state(bool skip);
  void set_reuse_constants(bool reuse);
  // Counts why constants aren't reused (Stats::offset_differs; a
  // diagnostic, off by default).
  void set_log_constant_changes(bool log);
  void set_log_draw_lights(bool log);
  // A diagnostic: how much of texture binding repeats from draw to draw
  // (to judge caching it); TakeTextureBindings describes it since it was
  // last called.
  void set_log_texture_bindings(bool log);
  // --tick_replay=check: note the constant registers not written this frame
  // as patches too (only its counts read them).
  void set_keep_leftover_patches(bool keep);
  // Reuse each stage's last texture set when nothing it was built from
  // changed (on by default).
  void set_reuse_texture_sets(bool reuse);
  // A diagnostic: each texture set held from an earlier frame checked
  // against its views and samplers looked up again (logged every 5 s).
  void set_check_held_texture_sets(bool check);
  std::string TakeTextureBindings();
  // Keep draws' shader lookups by what they read from the shader objects
  // instead of hashing the microcode (on by default).
  void set_cache_shader_lookups(bool cache);
  // A debugging aid: compare each main view draw's inputs with the same
  // draw's in the previous frame; TakeWatchLines gives how many changed (of
  // how many watched) and descriptions of the first since the last call.
  void set_watch_draws(bool watch, uint64_t pixel_shader = 0);
  // A debugging aid: cube maps get the white placeholder.
  void set_hide_cubes(bool hide);
  // Hand a pass's image to its resolve's destination texture when the
  // resolve is a whole-image copy (on by default; docs/pc-renderer.md,
  // step 4).
  void set_hand_over_resolves(bool hand_over);

  // Which pixel shaders got PsParamGen, and with which interpolators.
  std::string TakeInterfaces();
  void set_base_level_only(bool base_only);
  // A debugging aid: the texture cache's set_verify_every_frame.
  void set_verify_textures(bool every_frame);
  std::vector<std::string> TakeWatchLines(uint64_t& changes, uint64_t& draws);
  // The distinct addresses of the last frame's resolve destinations.
  std::vector<uint32_t> resolve_addresses() const;
  // After a frame that dumped has finished on the GPU: writes each image as
  // a PFM file into the directory (tools/pfm_to_png.py makes PNGs of them).
  void WriteDump(const std::string& directory);
  // How many resolves the last frame made (a race frame makes about 25).
  size_t frame_resolve_count() const;
  gpu::Image* shown() const;
  // The frame's uploads are all asked for (the backend submits them before
  // its commands).
  void EndUploads();
  std::string TakeArenaStats();

  // Logged by the renderer.
  struct Stats {
    uint64_t drawn = 0, unsupported = 0, failed = 0, mirrored_bytes = 0;
    // Failed draws by reason (kFailedDrawReasons in renderer.cpp).
    std::array<uint64_t, 8> failed_by{};
    // Ranges not copied (unchanged since this mirror got them); with
    // set_verify_mirror, those whose contents differ from guest memory, and
    // an example.
    uint64_t mirror_skipped_bytes = 0, mirror_checked = 0, mirror_stale = 0,
             mirror_stale_bytes = 0;
    uint32_t mirror_stale_sample_address = 0, mirror_stale_sample_size = 0;
    bool mirror_stale_sample_index = false;
    // With set_check_mirror: ranges used again in a frame with other
    // contents, and an example.
    uint64_t mirror_rewritten = 0, mirror_rewritten_bytes = 0;
    uint32_t mirror_rewritten_sample_address = 0, mirror_rewritten_sample_size = 0;
    uint32_t pipelines = 0, targets = 0, shaders_ported = 0;
    // Draws skipped as having an empty viewport or scissor, and one example:
    // viewport offset and extent, scissor offset and extent (bit 31 of the
    // first word set when filled).
    uint64_t invisible = 0;
    std::array<uint32_t, 8> invisible_sample{};
    // Draws with render targets 1-3 bound to another surface than 0 (only 0
    // is drawn), or color and depth of different sample counts.
    uint64_t extra_targets = 0, mismatched_samples = 0;
    // Movie frames drawn (DrawMovie).
    uint64_t movie_draws = 0;
    // Draws with a depth bias, and with an "equal" depth test.
    uint64_t depth_biased = 0, depth_equal = 0;
    // Draws reading a vertex buffer past the size its fetch constant gives,
    // and an example: address, size, size needed, highest vertex, stride
    // in words.
    uint64_t vertex_overruns = 0;
    uint64_t param_gen_draws = 0;
    // Inline vertex draws drawn (also counted in drawn), and by primitive
    // type (4, 6, 8 rectangle list, 13 quad list).
    uint64_t inline_draws = 0;
    std::array<uint64_t, 16> inline_by_type{};
    // Draws compared with the draw before them (nothing else recorded in
    // between), and how many repeated each of its state calls: viewport,
    // scissor, depth bias, blend constants, pipeline, descriptor sets (their
    // dynamic offsets aside), index buffer binding, the index buffer and
    // type alone (another offset), and descriptor sets with their offsets.
    uint64_t state_compared = 0;
    std::array<uint64_t, 9> state_repeated{};
    // Draws given constants, and how many pointed at the last copy of each
    // block (system, vertex floats, pixel floats, bool/loop) instead of
    // writing it; the bytes of constants written.
    uint64_t constants_draws = 0, constant_bytes = 0;
    std::array<uint64_t, 4> constants_reused{};
    // With log_constant_changes: draws repeating the last draw's
    // descriptor sets but not their offsets: how many had each block's
    // offset differ.
    std::array<uint64_t, 4> offset_differs{};
    uint64_t offsets_differ = 0;
    // With log_constant_changes, the main view's draws: how many follow
    // another main view draw with the same pipeline and textures (could be
    // one draw with it), of those how many with the same constants too, and
    // which blocks differ in the others; and how many draw 50 or fewer
    // primitives.
    uint64_t main_draws = 0, main_same_state = 0, main_same_constants = 0, main_small = 0;
    uint64_t main_same_vertices = 0, main_contiguous = 0;
    std::array<uint64_t, 4> main_differs{};
    std::array<uint32_t, 5> vertex_overrun_sample{};
    uint64_t clears = 0, clear_rects = 0;
    // Resolves done; skipped (no source or destination, a level or slice
    // other than 0, a destination format we can't draw into); flags with
    // bits we don't know, and an example.
    uint64_t resolves = 0, resolves_skipped = 0, resolve_unknown_flags = 0;
    // Of the resolves done, those that handed the target's image over, and
    // targets whose contents were copied back from a handed image (drawn
    // into or read again without a clear).
    uint64_t resolves_handed = 0, resolves_copied_back = 0;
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
