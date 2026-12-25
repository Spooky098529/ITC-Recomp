// What rays see (docs/ray-tracing.md, step C), kept from our draws, with a
// backend that traces rays (--renderer=vulkan-rt): the course's shapes, each
// made once from the triangles the main view draws of it and kept while it's
// loaded, and the cars' rigid parts, placed by this frame's matrices. Render
// thread; made by SceneDraws.

#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "game_state/game_state.h"
#include "gpu/backend.h"
#include "draws/camera_relative.h"
#include "draws/draws.h"
#include "native/main_view.h"

namespace native {

class RtScene : public MainView {
 public:
  // Null with a backend that traces no rays.
  static std::unique_ptr<RtScene> Make(gpu::Backend& backend);

  // A kept mesh of SceneDraws'.
  struct MeshBuffers {
    gpu::Buffer* vertices = nullptr;
    gpu::Buffer* indices = nullptr;
    uint32_t stride = 0, vertex_count = 0;
    uint32_t split = 0;  // the second region's start (draws::MeshData::vertex_split)
    bool index_32bit = true;
  };

  // The packet's parts, in this order, then Build once its uploads are asked
  // for, before the frame's first pass.
  void Block(uint32_t block, const uint8_t* bytes, uint32_t size);
  // The packet the next blocks are of, before them.
  void BeginPacket(const draws::Packet& packet) {
    // (Once a frame, so that nothing changes halfway through a picture.)
    const game_state::Mode mode = game_state::g_state.mode;
    parking_area_ = mode == game_state::Mode::kParkingArea ? uint32_t(game_state::g_state.parking_area) : 0;
    // (Time Attack's and Free Run's menus are the garage's stage: GarageStage::Draw.)
    garage_ = mode == game_state::Mode::kGarage || mode == game_state::Mode::kTimeAttack ||
              mode == game_state::Mode::kFreeRun;
    traced_ = mode == game_state::Mode::kRace || parking_area_ != 0 || garage_;
    view_color_ = game_state::g_state.view_color;
    view_depth_ = game_state::g_state.view_depth;
    mirror_picture_ = packet.mirror_picture;
  }
  // A kept mesh made: left out for good if a position isn't finite.
  // (One with no indices whose vertices are lights is a light file's: its lamps.)
  void MeshMade(uint32_t mesh, const uint8_t* vertices, uint32_t bytes, uint32_t stride,
                const uint8_t* indices, uint32_t index_bytes, bool index_32bit);
  // Its indices changed (its merged groups made again), or it's gone.
  void MeshChanged(uint32_t mesh);
  // The new ones (32-bit, `offset` in bytes), for the signs among them.
  void IndicesChanged(uint32_t mesh, uint32_t offset, const uint8_t* bytes, uint32_t size);
  void MeshDropped(uint32_t mesh);
  // `find`: a mesh number's MeshBuffers (no vertices: none). `resolve`: a
  // draw's texture at a stage as this frame binds it (no view: none).
  using Find = std::function<MeshBuffers(uint32_t mesh)>;
  using Resolve = std::function<gpu::TraceTexture(const draws::Texture& texture, uint32_t stage)>;
  void Build(const draws::Packet& packet, const Find& find, const Resolve& resolve);
  // A course draw made in another view that size: the rear-view camera's block kept.
  void OtherCourseDrawn(const draws::Draw& draw, uint32_t width, uint32_t height);
  // Whether the 3D view is copied to a texture that's then drawn into the frame (the menus').
  bool ViewIsCopied() const override { return parking_area_ != 0 || garage_; }
  // A draw in the main view that isn't made: the garage's car upside down.
  bool LeftOut(const draws::Draw& draw) const;
  // Whether a surface the game draws to (its address) is this frame's ray traced 3D view's.
  bool IsMainView(uint32_t surface) const override {
    return traced_ && surface && (surface == view_color_ || surface == view_depth_);
  }
  // The main view's size, as it's drawn: the next frame's denoiser's.
  void MainView(uint32_t width, uint32_t height) { main_size_ = {width, height}; }
  // Before Build, with an upscaler: how far this frame's main view is moved, in its pixels (y
  // down). Upscaling() after it: the view is moved so, and `run` has what the upscaler asks.
  void Jitter(float x, float y) override { jitter_[0] = x, jitter_[1] = y, upscale_ = true; }
  // The upscaler turned off: the view stays where it is again.
  void StopUpscaling() override { jitter_[0] = jitter_[1] = 0.0f, upscale_ = false; }
  bool Upscaling() const override { return motion_first_ != 0; }
  void DescribeCamera(gpu::Backend::UpscaleRun& run) const override;
  // A course draw made in the main view.
  void CourseDrawn(const draws::Draw& draw);
  // --rt_car_reflections, --rt_lamps: the pixel shader that draws `draw` (in the main
  // view) with its reflection and the street lamps traced, null for one drawn as it is. `like`: the draw's own
  // shader's textures and samplers, which it shares.
  gpu::Shader* RayShader(const draws::Draw& draw, const std::vector<gpu::ImageType>& textures,
                         uint32_t samplers);
  // --rt_course_lamps: the same for a course draw: the shaders that light it by the
  // street lamps instead of its vertices' color. False for one drawn as it is.
  bool RayCourse(const draws::Draw& draw, const std::vector<gpu::ImageType>& textures,
                 uint32_t samplers, gpu::Shader*& vertex, gpu::Shader*& pixel,
                 bool* no_holes = nullptr);
  // Its constants, once its pipeline is bound.
  void SetRayConstants(const draws::Draw& draw);
  // A block's bytes without what the game projects on the course and rays do
  // instead (DrawLampShadows): its ground shadows (--rt_lamp_shadows) and the
  // neon's picture (--rt_neon); and without the game's headlights (--rt_car_lights,
  // the cars' lights' too, and on those its two nearest lamps with --rt_lamps).
  // Null for any other block.
  const uint8_t* WithoutProjections(const uint8_t* bytes, uint32_t size);
  // In the main view's pass, before a draw: the shadows and the neon's light, once a frame, before
  // the first car. True if drawn: the pass's bindings are to be set again.
  bool DrawLampShadows(const draws::Draw& next, gpu::Format color, bool depth, uint32_t samples,
                       uint32_t width, uint32_t height);
  // --rt_debug: the view over the finished frame; whether it's wanted.
  bool DebugWanted() const { return debug_ != 0; }
  void DrawDebug(gpu::Image* target, const gpu::Rect& area);

 private:
  explicit RtScene(gpu::Backend& backend);
  struct Range {
    uint32_t first, count;
    int32_t base;
    auto operator<=>(const Range&) const = default;
  };
  struct Material {
    bool opaque, both_sides;
    draws::Draw draw;  // the last that drew the range: its textures and blocks
  };
  struct Sign {
    Range range;           // it's in
    uint32_t vertex;       // one of its own
    float middle[3], right[3], up[3];  // the last two half its size; right x up faces out
    float uv[2], uv_right[2], uv_up[2];
    float area;
    bool wall = false;     // its lit windows, not a sign: the second texture over them
    float covered = 1.0f;  // how much of it
    float uv1[2] = {}, uv1_right[2] = {}, uv1_up[2] = {};
  };
  struct Mesh {
    bool course = false;
    bool sky = false;              // a dome around the camera, in a space of its own
    std::map<Range, Material> ranges;  // a geometry each, in this order
    bool wanted = false;           // its ranges changed since it was made
    uint64_t changed = 0;          // the frame they last did
    // Its ranges whose back faces are hidden, and the ones seen from both
    // sides (few): a ray culls them by the structure.
    gpu::TraceMesh* traced[2] = {};
    std::vector<Sign> signs;
  };
  struct Instance {
    uint32_t mesh;
    uint32_t scene_block;  // its car's lights
    uint32_t object_block; // its own
    std::array<float, 16> world;
    uint8_t mask = 0;      // its car's bit (GroupCars)
    uint32_t car = 0;      // in car_places_
  };
  void BeginBuild(const draws::Packet& packet);
  // The parts put into cars, and each car given a bit of the instances' mask,
  // so a car's rays can leave the car itself out.
  void GroupCars();
  struct Lamp;
  // Where the camera is (x, y, z), null when its pass block isn't there.
  const float* CameraEye() const;
  // What's handed over is measured from the packet's `from` (docs/camera-relative.md), and so is
  // what the rays meet; the lists made once (lamps, signs, the course's shapes) stay in the world.
  // The last frame's places moved to be measured from this frame's.
  void MeasureFrom(const draws::camera_relative::Camera& from);
  // A place measured so in the world, to compare with those lists.
  std::array<float, 3> InWorld(const float at[3]) const;
  // And one of theirs measured so.
  std::array<float, 3> Measured(const float at[3]) const {
    return draws::camera_relative::Relative(at, from_);
  }
  draws::camera_relative::Camera from_;
  // --rt_light_distance: how much of a lamp's light is left that far from the camera, 0 to 1.
  static float LampShown(const Lamp& lamp, const float* eye);
  // --rt_lamps: each car's nearest street lamps in the frame's table.
  void AddLamps();
  // --rt_course_lamps: every street lamp there is, for the course.
  void AddCourseLamps();
  // --rt_signs: the course's signs and billboards: the flat upright pieces of its
  // meshes whose vertices are all white. Found in a mesh's ranges as it's made
  // (FindSigns, from what KeepCourse kept of it), and put in the frame's table. With
  // --rt_windows the walls whose material leaves its first texture unshaded too, in
  // sections: their lit windows.
  void KeepCourse(uint32_t mesh, const uint8_t* vertices, uint32_t bytes, const uint8_t* indices,
                 uint32_t index_bytes, bool index_32bit);
  void AddSigns();
  // The grid's corner on the lights' table; `reach[i]`: x, z and how far of the i-th
  // light. A light list a square, in lights_: its first slot.
  struct Reach { float x, z, reach; };
  uint32_t AddGrid(const std::vector<Reach>& reaches);
  void Destroy(Mesh& mesh);
  void Make(uint32_t id, Mesh& mesh, const MeshBuffers& buffers);
  void EndBuild(const draws::Packet& packet, const Find& find, const Resolve& resolve);
  // `mesh`'s geometries put in the frame's table (glsl/rt/scene.glsl), the
  // first's number; `scene_block`: a car's lights.
  // (Its signs' geometries' numbers go in signs_.)
  uint32_t AddGeometries(const Mesh& mesh, bool both_sides, const MeshBuffers& buffers,
                         uint32_t scene_block, const Resolve& resolve);
  // A draw's texture's number in the frame's table, none if it can't be had.
  std::optional<uint32_t> AddTexture(const draws::Texture& texture, uint32_t stage,
                                     const Resolve& resolve);
  // A lights block's lights in the frame's table, their first slot.
  uint32_t AddLights(uint32_t block, bool car);
  void AddRange(uint32_t mesh, bool course, const draws::Draw& draw);
  bool IsSky(const draws::Draw& draw) const;
  // The block 0 most of the frame's course draws in the main view took: the
  // camera's (others are models drawn in a space of their own).
  uint32_t Camera() const;
  // Its clip space to the world, and its eye; false with no course in view.
  bool CameraView(gpu::TraceView& view) const;

  gpu::Backend& backend_;
  int debug_ = 0;
  bool debug_shaded_ = false;
  using BlockBytes = std::vector<float>;
  std::unordered_map<uint32_t, BlockBytes> blocks_;
  std::unordered_map<uint32_t, Mesh> meshes_;
  std::unordered_set<uint32_t> not_finite_;
  struct CourseDraw {
    uint32_t pass_block;
    draws::Draw draw;
  };
  std::vector<CourseDraw> course_draws_;  // the frame's, taken by the next Build
  std::unordered_map<uint32_t, uint32_t> pass_blocks_;  // block -> its draws
  std::vector<Instance> parts_;
  std::unordered_map<uint32_t, uint32_t> part_of_block_;  // object block -> in parts_
  std::unordered_map<uint32_t, gpu::Shader*> ray_shaders_;  // by the program's number << 1 | opaque
  uint32_t traced_draws_ = 0;
  gpu::Shader* course_vertex_ = nullptr;
  std::unordered_map<uint32_t, gpu::Shader*> course_shaders_;  // by kind, variant and opaque
  uint32_t camera_ = 0;         // the last frame's Camera(): its number stays
  uint32_t course_lamps_ = 0;   // in lights_: 0, the course keeps its vertices' light
  struct Lamp {
    float position[3], color[3];  // the color 0 to 1
    bool tunnel = false;          // one of a tunnel's rows: weaker, a shorter reach
    float reach() const;
  };
  std::unordered_map<uint32_t, std::vector<Lamp>> lamps_;  // by the light file's mesh
  struct CarPlace {
    float at[3];
    uint32_t lamps_first = 0, lamp_count = 0;  // in lights_ (AddLamps)
  };
  std::vector<CarPlace> car_places_;
  std::vector<const Lamp*> taken_;
  std::vector<Lamp> all_lamps_;  // the lamps of every file, one a place
  bool lamps_changed_ = false;
  // A course mesh's vertices and indices, for FindSigns.
  struct Kept {
    struct Vertex {
      float position[3], uv[2][2], alpha;
      bool white;
    };
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
  };
  std::unordered_map<uint32_t, Kept> kept_;
  void FindSigns(uint32_t id, Mesh& mesh);
  // A parking area's own lights (rt_parking_areas.cpp): its lamps the light files
  // don't have, and times how much those it has shine (1 elsewhere).
  void AddParkingAreaLamps(uint32_t id, const Mesh& mesh);
  float ParkingAreaFileLamps() const;
  // The garage (rt_garage.cpp): its lamps and its camera's block, each frame before the rest;
  // its floor's numbers in lights_, and the floor drawn, before the first car.
  static constexpr uint32_t kGarageCamera = 0xFFFFFFFFu;  // a block's number
  void BeginGarage(const draws::Packet& packet);
  // The game has its garage's lights off: a rival not met yet, shown black (GarageStage::SetDark).
  bool GarageDark() const { return garage_ && garage_dark_; }
  bool GarageLightsOff(const draws::Packet& packet) const;
  void AddGarageFloor();
  bool DrawGarageFloor(const draws::Draw& next, gpu::Format color, bool depth, uint32_t samples,
                       uint32_t width, uint32_t height);
  // The world to clip space a car's part is drawn with.
  bool GarageProjection(const draws::Draw& draw, double out[16]) const;
  double garage_projection_[16] = {};
  uint32_t garage_floor_ = 0;
  bool garage_dark_ = false;
  std::vector<std::pair<const Sign*, uint32_t>> signs_;  // the frame's, and their geometry
  float corner_[2] = {};  // the grid's, in the world
  uint32_t signs_lit_ = 0, walls_lit_ = 0;
  std::vector<uint32_t> sky_images_;  // the frame's, in textures_
  std::vector<std::vector<uint32_t>> lamp_squares_;  // the grid's: the lamps that reach each
  // A neon shape's strips (flat on the road under the car, one a tube).
  struct Strip {
    float a[3], b[3];       // its ends, the car's space
    float middle[2], end[2];  // the texture's coordinates there
  };
  std::unordered_map<uint32_t, std::vector<Strip>> strips_;  // by mesh
  struct Neon {
    uint32_t mesh;
    std::array<float, 16> world;
    draws::Draw draw;
  };
  std::vector<Neon> neons_;  // the frame's
  void FindStrips(uint32_t mesh, const uint8_t* vertices, uint32_t bytes, const uint8_t* indices,
                  uint32_t index_bytes, bool index_32bit);
  uint32_t AddNeon(const Resolve& resolve);  // the tubes put in lights_, how many
  void AddCarLights(const draws::Packet& packet);
  // The wing mirrors' glass shows the rear-view camera's picture in the game.
  bool IsMirror(const draws::Draw& draw) const;
  uint32_t mirror_picture_ = 0;  // its texture
  uint32_t mirror_pass_ = 0;     // its course draws' block 0
  void AddMirror(const draws::Packet& packet, const Resolve& resolve);
  // --rt_denoise: the denoiser's numbers put in lights_ (glsl/rt/scene.glsl), the cars' parts
  // from `first` on in instances_. Whether it's to run.
  bool AddDenoiser(uint32_t first);
  gpu::Extent2D main_size_{};
  // The last frame it ran: its number, camera and the parts' places then.
  uint64_t denoised_ = 0;
  float last_projection_[16] = {}, last_to_world_[16] = {}, last_eye_[4] = {};
  std::vector<Instance> last_parts_;
  // The upscaler's (AddMotion): this frame's shift, its numbers' first slot in lights_ (0 for
  // none), and the last frame's camera.
  bool upscale_ = false;
  float jitter_[2] = {};
  uint32_t motion_first_ = 0;
  uint64_t motion_frame_ = 0;
  bool motion_kept_ = false;
  float motion_projection_[16] = {}, motion_eye_[4] = {};
  float camera_near_ = 0.1f, camera_far_ = 10000.0f, camera_fov_ = 1.0f;
  void AddMotion(uint32_t cars_first);
  // Each placed part's move from its place now to the last frame's, on the end of lights_.
  void AddMoves();
  // A main view's world to clip space with this frame's shift in it.
  void Shift(float projection[16]) const;
  std::vector<const Instance*> placed_parts_;  // instances_' from the cars' first on
  uint32_t parts_unknown_ = 0;  // with no place in the last frame
  // The frame's game state (game_state.h): whether its scene is ray traced, which parking area
  // it is, and the 3D view's surfaces.
  bool traced_ = false, garage_ = false;
  uint32_t parking_area_ = 0, view_color_ = 0, view_depth_ = 0;
  uint32_t car_lights_ = 0;     // the frame's, in lights_
  int beam_picture_ = -1;       // the course's lights' mask, in textures_
  uint32_t cars_first_ = 0;  // the cars' own slots in lights_
  uint64_t shadows_drawn_ = 0;  // the frame they last were
  std::vector<uint8_t> patched_;
  std::vector<gpu::TraceInstance> instances_;
  // The frame's tables (gpu::TraceTables).
  std::vector<uint8_t> geometries_;
  std::vector<float> lights_;
  std::unordered_map<uint32_t, uint32_t> light_slots_;  // block -> first slot
  std::vector<gpu::TraceTexture> textures_;
  struct TextureHash {
    size_t operator()(const gpu::TraceTexture& t) const {
      return std::hash<const void*>()(t.view) * 31 + std::hash<const void*>()(t.sampler);
    }
  };
  std::unordered_map<gpu::TraceTexture, uint32_t, TextureHash> texture_numbers_;
  uint32_t missing_textures_ = 0;
  uint64_t frame_ = 0;
  uint32_t remade_ = 0;
  std::chrono::steady_clock::time_point last_log_ = std::chrono::steady_clock::now();
};

}  // namespace native
