// The game drawing through our renderer (docs/archived_docs/shader-rework.md, "Step 2's
// design"): what a moved system's draw code submits in place of 360 render
// commands, and its hand-off to the render thread.
//
// The game thread (the game's draw code) writes into the frame's packet:
// - block updates: a block (a uniform buffer kept on the GPU, by its number)
//   given new contents, only when its owner changed them; the first update
//   makes it;
// - meshes: vertex and index data made once (by number, uploaded once);
// - draw lists: a list's draws (a program, render state, mesh range, the
//   four blocks), drawn where its marker is in the 360 command list (the
//   bridge while other systems still replay).
// The packet goes to the render thread with the frame's command list
// (HandOver beside Renderer_OnListHandedOver; Take at the replay's start).

#pragma once

#include <cstdint>
#include <initializer_list>
#include <span>
#include <memory>
#include <vector>

#include "draws/camera_relative.h"
#include "draws/course.h"
#if defined(ITC_ENHANCED_RENDERING)
#include "vr/vr.h"
#endif

namespace draws {

// The program families: our hand-written shader pairs (native/scene_draws.cpp).
// A draw names its family here and its program within the family in
// Draw::variant (Draw::course for the course). Step 4's systems
// (docs/archived_docs/shader-rework.md, "Step 4's groundwork") each own one family: its
// game thread code in draws/<system>/, its shaders in
// native/glsl/scene/<system>/ (listed by native/glsl/scene/systems/<system>.py),
// its programs described by native/scene/<system>.cpp.
enum class Program : uint8_t {
  kTest,  // --scene_test_draw: a colored quad (glsl/scene/test.*)
  // The course's hand-written shaders (glsl/scene/course_*), the kind and
  // variant in Draw::course (draws/course.h).
  kCourse,
  kCars,     // draws/cars/: the car parts, wheels, interior, lamps
  kShadows,  // draws/shadows/: the depth, shadow and projection passes
  kSprites,  // draws/sprites/: billboards, race overlays, particles
  kUi,       // draws/ui/: the HUD, UI movies, the font, the minimap's markers
  kPost,     // draws/post/: the post effects and the full-screen passes
  kCount,
};

// A draw's fixed-function state.
struct RenderState {
  uint8_t cull = 0;             // gpu::CullMode
  uint8_t front_clockwise = 1;  // front faces wind clockwise
  uint8_t z_enable = 0, z_write = 0;
  uint8_t z_func = 7;           // gpu::CompareOp (7 always)
  // 0 opaque; 1 blended with the factors below (gpu::BlendFactor, BlendOp;
  // One, Zero, Add for both halves is opaque).
  uint8_t blend = 0;
  uint8_t src_color = 1, dst_color = 0, color_op = 0;
  uint8_t src_alpha = 1, dst_alpha = 0, alpha_op = 0;
  uint8_t write_mask = 0xF;     // the color target's channels
  // A depth bias of the draw's own (else the pass's, as the replay has it
  // at the marker): the game's render states 208 (DepthBias) and 204
  // (SlopeScaleDepthBias, times 16: render::RenderStates' units).
  uint8_t own_depth_bias = 0;
  float depth_bias_constant = 0.0f, depth_bias_slope = 0.0f;
  bool operator==(const RenderState&) const = default;
};

// Which passes a list draws in: its marker is skipped in others.
enum class Target : uint8_t { kAny, kMainView };

// A texture a draw samples, in its program's binding order (the pixel
// stage's set; scene_draws resolves them on the render thread).
enum class TextureKind : uint8_t {
  kNone,
  kLayerClass,   // value: a texture class's array (native/texture_layers.h)
  kGameTexture,  // value: a game texture object's address (a resolve
                 // destination too: the projector and shadow maps)
};
struct Texture {
  TextureKind kind = TextureKind::kNone;
  uint32_t value = 0;
  // The sampler as the game sets it: D3D sampler states (filters,
  // addressing; the texture_layers/replay's own decoding applies).
  uint32_t min_filter = 0, mag_filter = 0, mip_filter = 0;
  uint32_t address_u = 0, address_v = 0, address_w = 0;
  // MaxAnisotropy (the game's table's index; used when a filter is
  // anisotropic, 4) and MipMapLodBias (float bits, in levels).
  uint32_t max_anisotropy = 0;
  uint32_t lod_bias = 0;
};
constexpr uint32_t kMaxTextures = 12;

// A rectangle of the pass's target in the game's pixels (its guest size,
// scaled as the viewport is); width 0: the whole target.
struct Scissor {
  uint16_t x = 0, y = 0, width = 0, height = 0;
  bool operator==(const Scissor&) const = default;
};

struct Draw {
  Program program;
  // Program::kCourse's kind and variant (draws/course.h).
  course::Program course;
  // The other families' program within the family, as the system packs it
  // (its kind and switches; native/scene/<system>.cpp's Describe reads it).
  uint32_t variant = 0;
  RenderState state;
  uint32_t mesh;  // MakeMesh's or FrameMesh's number
  // Indexed: the indices from this made mesh's index buffer instead of
  // `mesh`'s (0: `mesh`'s own). A skinned car shape's frame mesh holds only
  // its vertices; its indices, which don't change, are kept in a mesh made
  // once (draws/cars/cars.cpp).
  uint32_t index_mesh = 0;
  // Indexed (index_count > 0): first_index, index_count, base_vertex.
  // Not indexed (index_count 0): vertex_count vertices from base_vertex.
  uint32_t first_index = 0, index_count = 0;
  int32_t base_vertex = 0;
  uint32_t vertex_count = 0;
  // Instanced: instance_count instances from first_instance (a binding's
  // per-instance attributes start at first_instance times its stride).
  uint32_t instance_count = 1, first_instance = 0;
  uint8_t topology = 3;  // gpu::Topology (3: triangle list)
  Scissor scissor;
  uint32_t blocks[4] = {};  // block numbers (0: none)
  // The depth bias the draw sets, as the game's render states take it
  // (DepthBias, 208; SlopeScaleDepthBias, 204); not set: the pass's at the
  // marker.
  struct DepthBias {
    bool set = false;
    float constant = 0.0f, slope = 0.0f;
  } depth_bias;
  Texture textures[kMaxTextures] = {};
  // A picture in the screen's pixels that keeps its 16:9 place when the frame fills a window of
  // another shape (--fill_screen); not what covers all of the screen.
  bool centered = false;
  // With it: which of the window's edges it goes to instead of the middle (-1 left or top, 1 right
  // or bottom): the race's HUD (--hud_position).
  int8_t side_x = 0, side_y = 0;
#if defined(ITC_ENHANCED_RENDERING)
  // A fade over all of the screen: in VR it covers the view, not just the HUD's panel.
  bool whole_screen = false;
  bool hud = false;  // the race's HUD (draws::ui::HudScope)
#endif
};

// The frame's structure (docs/archived_docs/shader-rework-step5-frame.md): what the game's
// frame passes, camera passes and screen fades set between the systems'
// draws, in the game's order. A list holding ops is a pass list: where its
// marker is met, its ops are applied in order (every time: one chain can be
// handed to the render queue at several buckets), and it has no draws.
// Targets, clears, viewports, scissors and resolves are the passes part 2
// draws from; the render, sampler, shader and constant ops are the state the
// replay's remaining draws read (gone with the replay).
enum class PassOpKind : uint8_t {
  kRenderState,      // a: the game's render state (a byte offset), b: value
  kSamplerState,     // a: stage, b: the game's sampler state, c: value
  kVertexShader,     // a: the game's vertex shader object (0 none)
  kPixelShader,      // a: the game's pixel shader object (0 none)
  kConstants,        // a: stage (0 vertex, 1 pixel), b: type (0 loops, 1
                     // floats, 2 bools), c: first, d: count; words: the
                     // values (4 a loop or float register, 1 a bool)
  kRenderTarget,     // a: index (0-3), b: the surface object (0 none)
  kDepthTarget,      // a: the depth surface object (0 none)
  kRestoreTargets,   // a: mask (bits 0-3 render targets, 7 depth): the
                     // saved set's (the game's 0x82970BC0)
  kViewport,         // a, b, c, d: x, y, width, height (pixels); words[0],
                     // words[1]: min and max Z (float bits)
  kScissor,          // a, b, c, d: left, top, right, bottom (signed); on
  kClear,            // a: flags (bits 0-3 targets, 0x10 Z, 0x20 stencil),
                     // b: color (D3DCOLOR), c: stencil, words[0]: Z bits
  kResolve,          // a: flags, b: destination texture object, c: bits (1
                     // rect, 4 point, 8 level or slice), d: clear stencil;
                     // words[0-3] rect, [4-5] point, [6-9] clear color,
                     // [10] clear Z (float bits)
  kSaveBound,        // the bound targets saved (the game's command 34)
  kRestoreBound,     // and put back (35)
  kBlendControl,     // a: render target (0-3), b: the blend control word
                     // (the game's command 3)
  kBeginTiling,      // a, b: the tiles' extent (width, height), words[0]:
                     // the tiles' clear (float bits) (command 32)
  kEndTiling,        // a: flags, b: destination texture, words[0]: the
                     // clear (float bits) (command 33)
  kMovieFrame,       // a: the movie: its frame drawn (Movie::RenderFrame,
                     // which the game's single command 28 called)
};
struct PassOp {
  PassOpKind kind;
  uint32_t a = 0, b = 0, c = 0, d = 0;
  uint32_t words[16] = {};
};

struct List {
  Target target = Target::kAny;
  std::vector<Draw> draws;
  std::vector<PassOp> ops;  // a pass list's (PassOp)
};

struct BlockUpdate {
  uint32_t block;
  uint32_t size, bytes_at;  // in Packet::bytes
  bool changes;             // a block that's updated again (else set once)
};

// A mesh's bytes kept by someone else, never changed: the indices as they go
// to the GPU (16-bit or 32-bit, FitsSixteenBits' rule). `contents` names them
// (a hash, gpu::BufferDesc::contents), 0 for no name.
struct HeldMesh {
  std::shared_ptr<const std::vector<uint8_t>> keep;
  std::span<const uint8_t> vertices, indices;
  bool index_32bit = false;
  uint64_t contents = 0;
};

struct MeshData {
  uint32_t mesh;
  uint32_t vertex_stride;
  uint32_t vertices_at, vertex_bytes;  // in Packet::bytes
  uint32_t indices_at, index_bytes;    // 32-bit indices
  // Vertices in two regions (the course's, draws/course.h): binding 1's
  // from this byte on, binding 0's (vertex_stride each) before it; 0: one
  // region.
  uint32_t vertex_split = 0;
  // A name for its bytes (a hash, gpu::BufferDesc::contents), 0 for none.
  // UpdateMesh doesn't take a mesh with one.
  uint64_t contents = 0;
  // MakeHeldMesh's: `held` has the bytes, Packet::bytes none of them.
  bool is_held = false;
  HeldMesh held;
};

// A made mesh's vertex or index bytes from `offset` on given new contents
// (applied after the packet's meshes are made, in order).
struct MeshUpdate {
  uint32_t mesh;
  bool indices;
  uint32_t offset;           // in the mesh's vertex or index buffer, bytes
  uint32_t bytes_at, size;   // in Packet::bytes
};

// The frame's order: where the game hands a chunk to its render queue
// (DrawOrder::Add, draws/draw_order.h: a bucket and a key), its place; the
// render thread draws the chunks' lists sorted by bucket, then key, then the
// order they were added in (DrawOrder::Sort). A chunk is a run of lists,
// drawn one after another.
struct Place {
  uint32_t bucket;
  float key;          // never NaN (DrawOrder::Add)
  uint32_t chunk;     // Chunk's number (1-based)
};

#if defined(ITC_ENHANCED_RENDERING)
// A lamp of a car's own (car_scene_draw/car_lights.cpp), in the world: only for
// a renderer that asks for them (WantCarLights).
struct CarLight {
  enum Kind : uint8_t { kHead, kTail, kBrake };
  Kind kind;
  float share;         // of its car's light of this kind (1 over how many lamps)
  float position[3];
  float direction[3];  // the way it shines
  float up[3];
  float color[3];
  float falloff[3], cone[3];  // the game's, a headlight's (PntLightAtten, SpotLightCone)
  float fov;           // its beam's picture's (the course's lights' mask), radians
  float car[3];        // its car's place
};
#endif

struct Packet {
  // Numbered as opened (game thread): a marker carries its packet's number,
  // so the render thread can tell a list drawn from another frame's packet.
  uint32_t serial = 0;
  std::vector<uint8_t> bytes;
  std::vector<BlockUpdate> updates;
  std::vector<MeshData> meshes;
  std::vector<MeshUpdate> mesh_updates;
  std::vector<uint32_t> destroyed_meshes;  // applied last
  // Meshes for this packet's draws only (FrameMesh): CPU-built vertices.
  std::vector<MeshData> frame_meshes;
  std::vector<List> lists;
  // Each chunk's lists (chunk n at n - 1), and the places they were given.
  std::vector<std::vector<uint32_t>> chunks;
  std::vector<Place> places;
#if defined(ITC_ENHANCED_RENDERING)
  std::vector<CarLight> car_lights;
  // The main camera's place, with camera_relative::PreciseVertices: what every
  // place in the packet is measured from (else 0, the map's middle).
  camera_relative::Camera from;
  uint32_t mirror_picture = 0;  // the rear-view camera's (a game texture), with car_lights
  // The motion blur's quad isn't drawn: the renderer has its own (MarkObjectBlur).
  bool object_blur = false;
  float step_seconds = 0.0f;  // the time the race moved on since the packet before
  vr::View vr;                // the camera, where each eye is to see the frame (vr/vr.h)
#endif
  // Lists and chunks of earlier frames, emptied with their memory kept,
  // for OpenList and NewChunk to take again (no allocation a list once
  // the packets have warmed up).
  std::vector<List> spare_lists;
  std::vector<std::vector<uint32_t>> spare_chunks;
  void Clear() {
    // (In reverse, so the next frame's first takes this one's first.)
    for (auto c = chunks.rbegin(); c != chunks.rend(); ++c) {
      c->clear();
      spare_chunks.push_back(std::move(*c));
    }
    chunks.clear();
    places.clear();
#if defined(ITC_ENHANCED_RENDERING)
    car_lights.clear();
#endif
    bytes.clear();
    updates.clear();
    meshes.clear();
    frame_meshes.clear();
    mesh_updates.clear();
    destroyed_meshes.clear();
    for (auto l = lists.rbegin(); l != lists.rend(); ++l) {
      l->draws.clear();
      l->ops.clear();
      spare_lists.push_back(std::move(*l));
    }
    lists.clear();
  }
};

// Game thread.
uint32_t NewBlock();  // a number for a block (made by its first update)
void UpdateBlock(uint32_t block, const void* data, uint32_t size, bool changes = true);
uint32_t MakeHeldMesh(HeldMesh mesh, uint32_t stride);
// `split` (above 0): the vertices in two regions, the second from that byte
// on, drawn as bindings 0 and 1 (MeshData::vertex_split). `contents`:
// MeshData's.
uint32_t MakeMesh(std::span<const uint8_t> vertices, uint32_t stride,
                  std::span<const uint32_t> indices, uint32_t split = 0,
                  uint64_t contents = 0);
// Part of a mesh's vertices (indices false) or indices given new bytes from
// `byte_offset` on; the range must lie inside what MakeMesh gave it.
void UpdateMesh(uint32_t mesh, bool indices, uint32_t byte_offset,
                std::span<const uint8_t> bytes);
// A mesh no longer drawn: its buffers freed once the frames in flight are
// done with them.
void DestroyMesh(uint32_t mesh);
// A mesh for this frame's draws only (vertices the CPU builds every frame:
// sprites, UI quads, glyphs, full-screen quads), gone with the packet.
// Without indices, draw it with Draw::vertex_count.
uint32_t FrameMesh(std::span<const uint8_t> vertices, uint32_t stride,
                   std::span<const uint32_t> indices = {});
// This frame's packet's number, the marker's second word.
uint32_t PacketSerial();
// A list in this frame's packet, its number for the marker.
uint32_t OpenList(Target target);
void Add(uint32_t list, const Draw& draw);
// Draws added at the end of `list` in their order (one packet lookup).
void AddDraws(uint32_t list, std::span<const Draw> draws);
// A new draw at the end of `list` (value-initialized, as `Draw d{}`), to
// fill in place; valid until the list is added to again. An invalid list
// gives a scratch draw that isn't drawn.
Draw& AddDraw(uint32_t list);
// Room for `count` more draws in `list`.
void ReserveDraws(uint32_t list, size_t count);
// A pass list's next op (PassOp; draws/frame/frame.h builds them).
void AddOp(uint32_t list, const PassOp& op);
// A draw already added to this frame's packet, to finish values known only
// at the hand-over (the course's projection textures); null when not there.
Draw* AddedDraw(uint32_t list, uint32_t index);
// A chunk of `lists` (drawn in that order), its number (never 0) to hand
// to the draw order (draws::DrawOrder::Add, the game's RenderQueue::Add) where the game's chunk of render
// commands went.
uint32_t NewChunk(std::initializer_list<uint32_t> lists);
// The chunk the game's record keeps open while it records (the post
// effects' chunks hold several lists): OpenChunk makes it (its number),
// ChunkAdd puts a list at its end, CloseChunk ends it. ChunkAdd with none
// open drops the list, logged.
uint32_t OpenChunk();
void ChunkAdd(uint32_t list);
void CloseChunk();
// DrawOrder::Add's place for `chunk` (draws/draw_order.h): not placed for a
// chunk not this frame's (logged). DrawOrder::Clear's: the places so far
// dropped.
void AddPlace(const Place& place);
void ClearPlaces();
#if defined(ITC_ENHANCED_RENDERING)
// Whether the game's glow around lights is drawn at all (off with rays: vulkan-rt's
// --rt_bloom); --light_bloom is the player's own switch.
void SetWantBloom(bool want);
bool WantBloom();
// The cars' lights (car_scene_draw/car_lights.cpp), for a renderer that asked:
// BeginCarLights drops the frame's so far.
void SetWantCarLights(bool want);  // any thread
bool WantCarLights();
void BeginCarLights(uint32_t mirror_picture);
// Whether the renderer blurs by each object's own motion in place of the game's motion blur
// (--motion_blur_style=per_object with --renderer=vulkan-enhanced). The render thread sets it;
// MotionBlur::Record then marks its packet.
void SetWantObjectBlur(bool want);
bool WantObjectBlur();
void MarkObjectBlur(float step_seconds);
void AddCarLight(const CarLight& light);
#endif
// With the frame's command list (main thread).
void HandOver();

// Render thread: the next frame's packet (null: none handed over), valid
// until the next Take.
const Packet* Take();

}  // namespace draws
