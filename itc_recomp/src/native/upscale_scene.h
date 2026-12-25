// What an upscaler needs to know of the frame, kept from our draws, with a backend that upscales
// and traces no rays (--renderer=vulkan-enhanced, docs/vulkan-enhanced.md): the 3D view's camera
// in this frame and the last, and how far each of the cars' parts moved. What RtScene does for
// the ray tracing renderer. Render thread; made by SceneDraws.

#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>

#include "draws/draws.h"
#include "native/lamp_beams.h"
#include "native/headlights.h"
#include "native/lamp_light.h"
#include "native/lamp_shadows.h"
#include "native/main_view.h"

namespace native {

class UpscaleScene : public MainView {
 public:
  explicit UpscaleScene(gpu::Backend& backend) : beams_(backend), light_(backend), shadows_(backend), heads_(backend) {}
  // Null with a backend that has no use for it (gpu::Backend::KnowsView), or traces rays.
  static std::unique_ptr<UpscaleScene> Make(gpu::Backend& backend);

  // The packet's parts, in this order, then Build before the frame's first pass.
  void BeginPacket();
  void Block(uint32_t block, const uint8_t* bytes, uint32_t size);
  // `find`: a draw's buffers and where in them its mesh is (no vertices: none).
  using Find = std::function<gpu::Backend::UpscalePart(const draws::Draw& draw)>;
  void Build(const draws::Packet& packet, const Find& find);
  // A draw made in the main view, and the view's size as it's drawn.
  void DrawnInView(const draws::Draw& draw);
  void ViewSize(uint32_t width, uint32_t height) { size_ = {width, height}; }

  bool ViewIsCopied() const override { return copied_; }
  bool IsMainView(uint32_t surface) const override {
    return upscaled_ && surface && (surface == view_color_ || surface == view_depth_);
  }
  void Jitter(float x, float y) override { jitter_[0] = x, jitter_[1] = y, upscale_ = true; }
  void StopUpscaling() override { jitter_[0] = jitter_[1] = 0.0f, upscale_ = false; }
  bool Upscaling() const override { return ready_; }
  void DescribeCamera(gpu::Backend::UpscaleRun& run) const override;
  // Before the packet: the camera wanted without an upscaler too, for ambient occlusion.
  void WantCamera(bool wanted) { want_camera_ = wanted; }
  // The street lamps' beams (--lamp_beams), in races: this frame's; false for none. With them on,
  // the shader for a glow's draw in the main view, null for one drawn as it is.
  void WantBeams(bool wanted) { want_beams_ = wanted; }
  bool DescribeBeams(gpu::Backend::BeamRun& run);
  // In VR: what's described until it's null is seen by an eye, its matrix as vr::EyeMatrix's.
  void SeeFrom(const float eye[16]);
  gpu::Shader* GlowShader(const draws::Draw& draw) {
    return want_beams_ && race_ && has_camera_ ? beams_.GlowShader(draw) : nullptr;
  }
  LampBeams& beams() { return beams_; }
  // Their shadows (--lamp_shadows), in the light and the beams.
  void WantShadows(bool wanted) { want_shadows_ = wanted; }
  LampShadows& shadows() { return shadows_; }
  // The cars' headlights (--headlights) with the lamps' light, and their beams (--headlight_beams).
  void WantHeadlights(bool wanted, bool beams);
  // The lamps' light on the course and the cars (--lamp_light), in races: the shaders for a draw
  // in the main view; false for one drawn as it is.
  void WantLight(bool wanted) { want_light_ = wanted; }
  bool LightShaders(const draws::Draw& draw, const std::vector<gpu::ImageType>& textures,
                    uint32_t samplers, gpu::Shader*& vertex, gpu::Shader*& pixel);
  // The cars' paint reflecting the last frame's picture (--car_screen_reflections), in races.
  void WantMirror(bool wanted) { want_mirror_ = wanted; }
  // What of this frame is kept for the next; `run`'s images and sizes are the caller's. False: not
  // this frame.
  // A mesh made or gone: how far the cars' reach.
  void MeshMade(uint32_t mesh, const uint8_t* vertices, uint32_t bytes, uint32_t stride);
  void MeshDropped(uint32_t mesh) { bounds_.erase(mesh); }
  bool DescribeMirror(gpu::Backend::CarMirrorRun& run) const;
  void MirrorKept();  // it was
  // And how everything moved, for the per-object motion blur.
  void WantMotion(bool wanted) { want_motion_ = wanted; }
  // This frame's for the motion blur; `open` is half its shutter's time in frames. False without.
  bool DescribeBlur(gpu::Backend::UpscaleRun& run, float open);
  // This frame's camera and shift; false without one.
  bool DescribeOcclusion(gpu::Backend::OcclusionRun& run) const;

  // In VR, with what's all around drawn: a reflective car draw's shader (LampLight::Around), else null.
  gpu::Shader* AroundShader(const draws::Draw& draw, const std::vector<gpu::ImageType>& textures,
                            uint32_t samplers, bool main_view);

 private:
  LampLight::Mirror EyePlaces() const;
  bool around_ = false;
  // One of a car's parts: `key` its mesh (or its indices', where its vertices are made each frame).
  struct Part {
    uint32_t key, object_block;
    std::array<float, 16> world;
    draws::Draw draw;
  };
  struct Camera {
    float view_projection[16] = {}, eye[4] = {};  // columns
  };
  bool FindCamera(const draws::Packet& packet, Camera& camera);
  bool FindGarageCamera(const draws::Packet& packet, Camera& camera);
  void FindParts(const draws::Packet& packet);
  void AddMoves(const Camera& camera, const Find& find);
  void AddSpin(const Part& now, const Part& then);
  void FindCars();
  // The world to this frame's clip space, from the eye (which it gives), in columns.
  void ClipFromEye(double eye[3], float to_clip[16]) const;
  LampLight::Mirror BuildMirror();
  void SetCamera(const Camera& camera, const double back[16]);
  // This frame's places are measured from `from` (Packet::from), the last one's were from from_:
  // what's kept of it, measured from there too.
  void MeasureFrom(const draws::camera_relative::Camera& from);
  draws::camera_relative::Camera from_;

  std::unordered_map<uint32_t, std::vector<float>> blocks_;
  std::unordered_map<uint32_t, uint32_t> pass_blocks_;  // block -> the last frame's draws with it
  std::vector<Part> parts_, last_parts_;
  std::vector<gpu::Backend::UpscalePart> moved_;
  // The same parts' moves for the blur: `turn` a turn's axis times its angle (then minus now),
  // `shift` the part's middle's, `world` its place now.
  struct Spin {
    double turn[3], shift[3];
    std::array<float, 16> world;
  };
  std::vector<Spin> spins_;
  std::vector<gpu::Backend::UpscalePart> blurred_;
  // The frame's game state (game_state.h): whether its scene is upscaled, and the view's surfaces.
  bool upscaled_ = false, garage_ = false, copied_ = false;
  uint32_t view_color_ = 0, view_depth_ = 0;
  double garage_projection_[16] = {};
  bool upscale_ = false;  // Jitter() asked for
  bool ready_ = false;    // this frame has its numbers
  bool want_camera_ = false, has_camera_ = false;
  LampBeams beams_;
  void BuildShadows(const draws::Packet& packet, const Camera& camera, const Find& find);
  bool Untested(const draws::Draw& draw) const;  // it has no alpha test

  LampLight light_;
  LampShadows shadows_;
  Headlights heads_;
  bool want_heads_ = false, want_head_beams_ = false;
  bool want_shadows_ = false;
  std::vector<gpu::Backend::UpscalePart> casters_;
  bool want_light_ = false, lit_ = false;  // lit_: this frame has its lamps
  uint32_t camera_block_ = 0;
  bool want_beams_ = false, race_ = false;
  float view_projection_[16] = {};  // this frame's, columns
  bool want_mirror_ = false, mirrored_ = false;  // mirrored_: this frame has a picture to reflect
  struct Car {
    float middle[3], ahead[3];     // of its body's box, and the way it points
    float half_length, half_width, top;  // meters; `top` above the middle
    uint32_t block;  // its body's
  };
  struct Bounds {
    float low[3], high[3];
  };
  std::unordered_map<uint32_t, Bounds> bounds_;  // the cars' meshes', in their own space
  std::vector<Car> cars_, kept_cars_;
  LampLight::Mirror kept_mirror_;
  float kept_facing_[3] = {};
  uint64_t mirror_frame_ = 0;  // the last kept
  bool want_motion_ = false, has_motion_ = false;
  double back_[16] = {};  // this frame's clip space to the world
  float middle_[16] = {};       // SeeFrom: view_projection_ and back_ as they were
  double middle_back_[16] = {};
  float jitter_[2] = {};
  gpu::Extent2D size_{};
  uint64_t frame_ = 0, last_frame_ = 0;  // the last with a camera
  bool kept_ = false;                    // the last frame's picture is of the same place
  Camera last_;
  gpu::Backend::UpscaleCamera numbers_{};
  float near_ = 0.1f, far_ = 10000.0f, fov_ = 1.0f;
};

}  // namespace native
