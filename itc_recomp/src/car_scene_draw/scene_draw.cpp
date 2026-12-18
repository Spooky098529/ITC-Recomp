// CarScene::Draw (sub_820C5DE8, docs/functions/car-scene-draw.md), the car
// scene's draw, step for step as the translated code (see car_scene_draw.h):
// its 1,696-byte frame with the original's temporaries at their offsets
// (frame interpolation pairs the matrices it builds by guest address), its
// callees' plain C++ inside the checks their diagnostics' wraps put around
// the originals, and the command list chunks recorded with the original's
// calls (the render manager's getters before every command list call, as
// the original makes them).
//
// Part 4a: the set-up and both paths' records. Part 4b: the pass loop and
// the end (marked below).

#include "car_scene_draw/car_scene_draw.h"

#include "car_draw/noted_matrices.h"
#include "car_scene_draw/ops.h"
#include "guest.h"

#include "app_start_up/start_up.h"
#include "base/log.h"
#include "cameras/cameras.h"
#include "command_list/command_list.h"
#include "debug/frame_state_diff.h"
#include "draws/cars/cars.h"
#include "draws/course_frame.h"
#include "interpolation/blend_state.h"
#include "matrix_math/matrix_math.h"
#include "models/texture_provider.h"
#include "models/xpr.h"
#include "native/buffers.h"
#include "schema/camera_modes.h"
#include "schema/cameras.h"
#include "schema/car_draw.h"
#include "schema/car_scene_draw.h"
#include "schema/device_shaders.h"
#include "schema/race_states.h"
#include "schema/scene_models.h"
#include "vehicle_accessors/vehicle_accessors.h"

#include <cstring>
#include <initializer_list>

namespace car_scene_draw {

namespace {

using namespace ops;

constexpr uint32_t kCameraPasses = 0x826BAC00;
constexpr uint32_t kPassSize = 592;

using G = schema::CarSceneDrawGlobals;
using Record = schema::CarSceneDrawRecord;
using Description = schema::ScenePass;
using CameraPass = schema::CameraPass;
using SceneModel = schema::SceneModel;

// Record r of the three at 0x82002D40.
Record RecordAt(uint32_t r) {
  return Record(G::records_address() + r * Record::kSize);
}

// The originals' wrapped callees (src/debug/frame_state_diff.cpp).
constexpr uint32_t kXprGetTexture = 0x82597118;
constexpr uint32_t kDisable = 0x820A0958;
constexpr uint32_t kEnableForView = 0x820AA1A8;
constexpr uint32_t kRecordBegins = 0x8209F8A0;
constexpr uint32_t kRecordEnds = 0x8209F900;
constexpr uint32_t kRenderTarget = 0x8209F7A8;
constexpr uint32_t kPlayerModel = 0x820C4FB8;
constexpr uint32_t kListAt = 0x82593FC0;
constexpr uint32_t kSetLight = 0x820C4EB8;
constexpr uint32_t kBeam = 0x820DAAC8;
constexpr uint32_t kBuildOrtho = 0x82597518;
constexpr uint32_t kBuild = 0x82597610;
constexpr uint32_t kFit = 0x82598768;
constexpr uint32_t kBeamShape = 0x820DAB10;
constexpr uint32_t kBeamColor = 0x820DAA38;
constexpr uint32_t kStagesCopy = 0x820FFD88;  // its adapter's wrap does the same checks
constexpr uint32_t kCarDrawUpdate = 0x820DAC68;
// The command list's (their adapters run the originals where the plain C++
// declines).
constexpr uint32_t kOpenChunk = 0x8258C9D0;
constexpr uint32_t kAllocateSlots = 0x8258CAA0;

int32_t LoadS(uint32_t address) { return int32_t(Load(address)); }

// Flush-to-zero off, as the callees' plain C++ expects at entry.
void FlushOff() { Fpscr::setcsr(Fpscr::getcsr() & ~uint32_t(Fpscr::FlushMask)); }

// The doubleword at `from` to `to` (an ld/std pair).
void CopyDoubleword(uint32_t to, uint32_t from) {
  uint64_t word;
  std::memcpy(&word, guest::Pointer(from), 8);
  std::memcpy(guest::Pointer(to), &word, 8);
}

// std of a 64-bit value (big-endian, high word first).
void StoreDoubleword(uint32_t address, uint64_t value) {
  Store(address, uint32_t(value >> 32));
  Store(address + 4, uint32_t(value));
}

uint32_t Pass(uint32_t index) { return kCameraPasses + index * kPassSize; }

// A wrapped callee's call: nothing when --debug_hide names it (r3 then
// `r3`, the argument the original set), else `body` between
// FrameStateDiff_Before and After, flush-to-zero off around it. Returns r3.
template <typename Body>
uint64_t Wrapped(uint32_t function, uint64_t r3, Body body) {
  if (debug::IsHidden(function)) {
    return r3;
  }
  debug::FrameStateDiff_Before();
  FlushOff();
  const uint64_t left = body();
  FlushOff();
  debug::FrameStateDiff_After("draw step part", function);
  return left;
}

// The root's work, with its frame and calls.
class SceneDraw {
 public:
  SceneDraw(const SceneDrawCalls& calls, uint32_t f, uint32_t scene)
      : calls_(calls), f_(f), scene_(scene) {}

  void SetUp(uint32_t matrix);
  // Each returns the original's r24 at loc_820C7C50 (Car::DrawUpdate's
  // callees get it): the last record's chunk where it was drawn, else its
  // scene model (first path) or its camera pass (second path).
  uint64_t FirstPath();
  uint64_t SecondPath();
  // Part 4b: the pass descriptions' loop (loc_820C7C50) and the end.
  void PassLoop(bool second_path, uint64_t r24);
  void End();
  // The other cars' headlights for model i (the second path with the
  // scene's +5052 0): the original's r24 after (the last model looked at).
  uint64_t OtherHeadlights(uint32_t i, uint32_t lights);
  // The description's keys and mask around Car::DrawUpdate(model).
  void DrawModel(uint32_t i, uint32_t p, uint32_t model, uint64_t r24);
  uint32_t list_at_(uint32_t n) {
    const uint32_t list = Scene().scene_models_first_address();
    return uint32_t(Wrapped(kListAt, list, [&] {
      return uint64_t(vehicle_accessors::ListAt(list, n));
    }));
  }

 private:
  // --- Guest calls ---
  uint64_t Call(uint32_t function, std::initializer_list<uint64_t> regs, uint32_t lr,
                std::initializer_list<double> fregs = {}) {
    const uint64_t r3 = calls_.call(function, regs.begin(), int(regs.size()), fregs.begin(),
                                    int(fregs.size()), f_, lr);
    FlushOff();
    return r3;
  }
  // A call through slot `slot` of `object`'s vtable (r3 = object).
  uint32_t VtableCall(uint32_t object, uint32_t slot, uint32_t lr,
                      std::initializer_list<uint64_t> more = {}) {
    uint64_t regs[4] = {object, 0, 0, 0};
    int count = 1;
    for (const uint64_t r : more) {
      regs[count++] = r;
    }
    const uint32_t function = Load(Load(object) + 4 * slot);
    const uint64_t r3 = calls_.call(function, regs, count, nullptr, 0, f_, lr);
    FlushOff();
    return uint32_t(r3);
  }
  // The render manager's getters (slot 8, then `slot` of its answer) with
  // the return addresses x and x + 16: the command list (1) or the render
  // queue (2).
  // Slot 8's plain C++ called directly where it's the game's
  // (app_start_up::RenderManagerScene).
  uint32_t Get(uint32_t slot, uint32_t x) {
    const uint32_t manager = G::render_manager().address;
    const auto scene = app_start_up::RenderManagerScene(manager);
    const uint32_t object = scene ? *scene : VtableCall(manager, 8, x);
    return VtableCall(object, slot, x + 16);
  }
  // The texture provider's slot 3 (r4 = 0), its plain C++ called directly
  // where it's the game's (models::CallGet).
  uint32_t ProviderGet(uint32_t provider, uint32_t lr) {
    const auto got = models::CallGet(provider, 0);
    return got ? *got : VtableCall(provider, 3, lr, {0});
  }
  // The same through the provider's copy `p` (models::ProviderAt of
  // `provider`, looked up since the last guest call), else as above.
  uint32_t ProviderGet(const models::Provider* p, uint32_t provider, uint32_t lr) {
    return p ? p->Get(0) : ProviderGet(provider, lr);
  }

  // --- The command list (each step's getters at x, x + 16; the call at
  // x + 0x14, or x + 0x18 after AllocateSlots's li r4) ---
  void Open(uint32_t x) {
    const uint32_t list = Get(1, x);
    if (command_list::OpenChunk(list) == command_list::OpenResult::kNested) {
      Call(kOpenChunk, {list}, x + 0x14);
    }
  }
  uint32_t Allocate(uint32_t count, uint32_t x) {
    const uint32_t list = Get(1, x);
    const uint32_t first = command_list::AllocateSlots(list, count);
    if (first != 0) {
      return first;
    }
    // A full list: the original prints its message and returns 0 (the
    // root then writes at 0, as the original does).
    return uint32_t(Call(kAllocateSlots, {list, count}, x + 0x18));
  }
  void Close(uint32_t x) { command_list::CloseChunk(Get(1, x)); }
  // The chunk to the render queue (its slot 4: r4 = the chunk, r5 = the
  // key, f1 = 0.0), the getters at x and x + 16, the call at x + 0x2C.
  void Submit(uint32_t chunk, uint32_t key, uint32_t x) {
    const uint32_t queue = Get(2, x);
    const uint32_t function = Load(schema::RenderQueue(queue).vtable().add_address());
    Call(function, {queue, chunk, key}, x + 0x2C, {zero_});
  }
  // One slot's three words (the list's slots are host order:
  // command_list's helpers, never guest stores or schema views).
  void Command(uint32_t x, uint32_t w0, uint32_t w1, uint32_t w2) {
    const uint32_t slot = Allocate(1, x);
    command_list::Store(slot + 0, w0);
    command_list::Store(slot + 4, w1);
    command_list::Store(slot + 8, w2);
  }

  // --- Callees ---
  void Memcpy(uint32_t to, uint32_t from, uint32_t bytes, uint32_t lr) {
    if (!native::Buffers_Memcpy(to, from, bytes, lr)) {
      calls_.memcpy(to, from, bytes, f_, lr);
    }
    FlushOff();
  }
  void CopyMatrix(uint32_t to, uint32_t from, uint32_t lr) {
    car_draw::CopyNoted(to, from, lr);
    FlushOff();
  }
  // Matrix::Copy into slots of the list (host order) from the 360-order
  // matrix at `from` (a frame's, a pass's): its 16 words swapped at the
  // copy, then noted as CopyNoted notes it (the destination's floats are
  // the source's: the copy's).
  void CopyMatrixToSlots(uint32_t to, uint32_t from, uint32_t lr) {
    command_list::CopyFromGuest(to, from, 16);
    // The copy's value (the slot's host floats) handed over for both.
    float fs[16];
    command_list::LoadWords(to, fs, 16);
    interpolation::BlendState_OnCopy({to, fs}, {from, fs}, lr);
    FlushOff();
  }
  void Transform(uint32_t out, uint32_t m, uint32_t v) {
    debug::Vec4Transform(out, m, v);
    FlushOff();
  }
  uint32_t RenderTarget(uint32_t id) {
    return uint32_t(Wrapped(kRenderTarget, id,
                            [&] { return uint64_t(cameras::RenderTarget(id)); }));
  }
  uint64_t XprTexture(uint32_t xpr) {
    return Wrapped(kXprGetTexture, xpr,
                   [&] { return models::XprGetTexture(xpr, 0); });
  }
  // The same for `xpr` just read from slot 0 of the provider whose copy is
  // `p` (no guest call since): XPR::GetTexture(xpr, 0) from the XPR's
  // host-order table through the copy (the same answer, no byte swaps),
  // inside the same wrap. A null `p` or a null `xpr` (the original reads
  // address 0 there) take the words' path.
  uint64_t XprTexture(const models::Provider* p, uint32_t xpr) {
    if (p == nullptr || xpr == 0) {
      return XprTexture(xpr);
    }
    return Wrapped(kXprGetTexture, xpr, [&] { return p->GetXprTexture(0, 0); });
  }
  // The record's scene model: List::At(scene + 5028, PlayerModel(w9)).
  uint32_t RecordModel(uint32_t index) {
    const uint64_t player = Wrapped(kPlayerModel, index, [&] {
      return uint64_t(CarScenePlayerModel(index));
    });
    const uint32_t list = Scene().scene_models_first_address();
    return uint32_t(Wrapped(kListAt, list, [&] {
      return uint64_t(vehicle_accessors::ListAt(list, uint32_t(player)));
    }));
  }
  void SetLight(uint32_t direction, double distance) {
    const uint32_t pass = schema::CarScene(Load(f_ + 1716)).pass_camera_address();
    Wrapped(kSetLight, pass, [&] {
      return uint64_t(ScenePassSetLight(pass, direction, distance, f_, calls_.memcpy));
    });
  }
  // The direction at `at` scaled to length 1 in place (lvx, the normalize,
  // stvx).
  void NormalizeInPlace(uint32_t at) {
    const simde__m128 v = Lvx(at);
    FlushToZero flush;
    Stvx(at, Normalized(v, Dot3(v, v)));
  }
  void Fit(uint32_t out, uint32_t pass, uint32_t direction, double high, double low,
           double far_cut, double min_distance, double distance_scale, uint32_t lr);

  // --- The projected texture chunks ---
  struct ChunkSteps {
    uint32_t open, header, matrix_command, matrix, states, state20, state16, state24, texture,
        sampler;
    uint32_t pixel_command, pixel;  // 0: no pixel constant
    uint32_t end, close, submit;
    uint32_t copy_lr, render_target_lr;
    uint32_t sampler_spill;  // the frame word the sampler slot is kept in (0: none)
  };
  // A header, command 7 vertex c<reg> x4 = the matrix, command 2 with the
  // sampler's states 20, 16 = `state` and 24 = 2, command 4 with the sampler
  // = RenderTarget(`target`), then `pixel(slot)` after command 7 pixel
  // c<pixel_reg> when steps.pixel isn't 0, command 36; closed and handed to
  // the queue with `key`. Returns the chunk (the original's r24 after it).
  template <typename Pixel>
  uint32_t ProjectionChunk(const ChunkSteps& steps, uint32_t reg, uint32_t matrix, uint32_t sampler,
                       uint32_t state, uint32_t target, uint32_t pixel_reg, Pixel pixel,
                       uint32_t key);
  // The pass's size (+504, +508) as floats, 0.0, 0.0 (through `temp` and
  // the frame's +240 and +256, as fcfid's), copied to the slot.
  void SizeConstant(uint32_t slot, uint32_t pass, uint32_t temp);
  // The direction at +304 (0, 1, 0) with w = the height at `height`.
  void HeightConstant(uint32_t slot, uint32_t height);

  // --- The second path's records ---
  void HeadlightProjector(uint32_t record, uint32_t model);
  void SharedTextures(uint32_t record);
  uint32_t Projections(uint32_t record, uint32_t model, uint32_t pass);
  void LightArrays();

  schema::CarScene Scene() const { return schema::CarScene(scene_); }

  const SceneDrawCalls& calls_;
  uint32_t f_;
  uint32_t scene_;
  double one_ = 0;
  double zero_ = 0;
};

void SceneDraw::Fit(uint32_t out, uint32_t pass, uint32_t direction, double high, double low,
                    double far_cut, double min_distance, double distance_scale, uint32_t lr) {
  if (TextureProjectionFitDeclines(pass)) {
    // The original, through its wrap.
    Call(kFit, {out, pass, direction}, lr, {high, low, far_cut, min_distance, distance_scale});
    return;
  }
  Wrapped(kFit, out, [&] {
    uint32_t r3 = 0;
    if (!TextureProjectionFit(out, pass, direction, high, low, far_cut, min_distance,
                              distance_scale, f_, calls_.push_back, &r3)) {
      ITC_LOG_ERROR("car_scene_draw: TextureProjection::Fit declined after its check");
    }
    return uint64_t(r3);
  });
}

template <typename Pixel>
uint32_t SceneDraw::ProjectionChunk(const ChunkSteps& s, uint32_t reg, uint32_t matrix,
                                uint32_t sampler, uint32_t state, uint32_t target,
                                uint32_t pixel_reg, Pixel pixel, uint32_t key) {
  Open(s.open);
  const uint32_t chunk = Allocate(1, s.header);
  command_list::StoreU16(chunk + 2, 5);
  command_list::Store(chunk + 4, 0);
  Command(s.matrix_command, 7, 4, 0x10004u | (reg << 8));
  const uint32_t matrix_slots = Allocate(4, s.matrix);
  CopyMatrixToSlots(matrix_slots, matrix, s.copy_lr);
  Command(s.states, 2, 3, 0);
  Command(s.state20, sampler, 20, state);
  Command(s.state16, sampler, 16, state);
  Command(s.state24, sampler, 24, 2);
  Command(s.texture, 4, 1, 0);
  uint32_t texture = 0;
  {
    const uint32_t slot = Allocate(1, s.sampler);
    if (s.sampler_spill != 0) {
      Store(f_ + s.sampler_spill, slot);
    }
    command_list::Store(slot + 0, sampler);
    texture = RenderTarget(target);
    command_list::Store(slot + 4, texture);
  }
  uint32_t pixel_slot = 0;
  if (s.pixel != 0) {
    Command(s.pixel_command, 7, 1, 0x01010001u | (pixel_reg << 8));
    pixel_slot = Allocate(1, s.pixel);
    pixel(pixel_slot);
  }
  Command(s.end, 36, 0, 0);
  Close(s.close);
  Submit(chunk, key, s.submit);
  // Our draws' copy of the chunk's values at its key (draws/course_frame.h).
  draws::course_frame::OnProjectionChunk(key, reg, matrix_slots, pixel_reg, pixel_slot, sampler,
                                         state, texture);
  draws::cars::OnProjectionChunk(key, reg, matrix_slots, pixel_reg, pixel_slot, sampler, state,
                                 texture);
  return chunk;
}

void SceneDraw::SizeConstant(uint32_t slot, uint32_t pass, uint32_t temp) {
  Stfs(temp + 8, zero_);
  Stfs(temp + 12, zero_);
  const int32_t width = LoadS(CameraPass(pass).viewport_width_address());
  const int32_t height = LoadS(CameraPass(pass).viewport_height_address());
  StoreDoubleword(f_ + 240, uint64_t(int64_t(width)));
  StoreDoubleword(f_ + 256, uint64_t(int64_t(height)));
  Stfs(temp + 0, Frsp(double(int64_t(width))));
  Stfs(temp + 4, Frsp(double(int64_t(height))));
  // Copy16 into the slot (host order).
  uint32_t w[4];
  Load4(temp, w);
  command_list::StoreWords(slot, w, 4);
}

void SceneDraw::HeightConstant(uint32_t slot, uint32_t height) {
  // Copy16Interleaved into the slot (host order), then the stfs.
  for (uint32_t half = 0; half < 16; half += 8) {
    const uint32_t a = Load(f_ + 304 + half);
    const uint32_t b = Load(f_ + 304 + half + 4);
    command_list::Store(slot + half, a);
    command_list::Store(slot + half + 4, b);
  }
  command_list::StoreFloat(slot + 12, float(Lfs(height)));
}

// --- The set-up ---

void SceneDraw::SetUp(uint32_t matrix) {
  // Pass 0's view-projection kept (put back at the end), then with a matrix
  // the matrix times it for the draw.
  const uint32_t pass0 = CameraPass(kCameraPasses).view_projection_address();
  for (uint32_t i = 0; i < 64; i += 8) {
    CopyDoubleword(f_ + 1328 + i, pass0 + i);
  }
  Store(f_ + 88, kCameraPasses);
  one_ = double(G::one());
  if (matrix != 0) {
    Stfs(f_ + 1020, one_);
    Stfs(f_ + 1036, one_);
    Stfs(f_ + 1052, one_);
    Stfs(f_ + 1068, one_);
    car_draw::MultiplyNoted(f_ + 1008, matrix, pass0, 0x820C5E7C);
    FlushOff();
    CopyMatrix(pass0, f_ + 1008, 0x820C5E88);
  }
  Store(f_ + 192, 0);
  Store(f_ + 228, G::headlight_colors_b_address());
  Store(f_ + 224, G::headlight_colors_a_address());
}

// --- Path +4 = 0 ---

uint64_t SceneDraw::FirstPath() {
  // The shared assets' texture when slot 0 is done.
  uint32_t texture = 0;
  if (LoadS(Scene().asset141_state_address()) == 3) {
    texture = uint32_t(XprTexture(scene_ + 88));
  }
  G::set_shared_texture(texture);
  // The camera passes: all 21 disabled, then the view's, the begins and
  // ends recorded.
  for (uint32_t i = 0; i < 21; i++) {
    const uint32_t pass = Pass(i);
    Wrapped(kDisable, pass, [&] {
      cameras::Disable(pass);
      return uint64_t(pass);
    });
  }
  const uint64_t enabled = Wrapped(kEnableForView, kCameraPasses + 20 * kPassSize, [&] {
    return uint64_t(cameras::EnableForView());
  });
  const uint64_t begins = Call(kRecordBegins, {enabled}, 0x820C5F04);
  Call(kRecordEnds, {begins}, 0x820C5F08);

  // The light's direction: 0x8296B950's first vector, normalized, at +128.
  Stfs(f_ + 140, one_);
  Copy16(f_ + 128, G::light_direction_address());
  Store(f_ + 80, 3);
  const double far_plane = double(G::light_far_plane());
  const double size = double(G::fit_height_band());
  const double distance = double(G::light_eye_distance());
  const double light_distance = double(G::light_distance());
  NormalizeInPlace(f_ + 128);
  zero_ = double(G::zero());

  static constexpr ChunkSteps kSteps = {
      0x820C611C, 0x820C6144, 0x820C617C, 0x820C61BC, 0x820C61F0, 0x820C6228,
      0x820C6260, 0x820C6298, 0x820C62D0, 0x820C6308, 0x820C6348, 0x820C6388,
      0x820C6410, 0x820C6448, 0x820C6470, 0x820C61DC, 0x820C6330, 0};
  uint64_t r24 = 0;
  for (uint32_t r = 0; r < 3; r++) {
    const Record record = RecordAt(r);
    const uint32_t pass = Pass(record.car_pass());
    const uint32_t model = RecordModel(record.model_index());
    r24 = model;
    if (LoadS(CameraPass(pass).enabled_address()) != 0 && model != 0) {
      SetLight(f_ + 128, light_distance);
      // The model's position (its matrix's (0, 0, 0, 1)) at +272.
      Stfs(f_ + 272, zero_);
      Stfs(f_ + 276, zero_);
      Stfs(f_ + 280, zero_);
      Stfs(f_ + 284, one_);
      Memcpy(f_ + 528, SceneModel(model).matrix_address(), 64, 0x820C6040);
      Transform(f_ + 272, f_ + 528, f_ + 272);
      // The eye (+592): the position plus the direction times `distance`;
      // up (0, 1, 0) at +496.
      const double dx = Fmuls(Lfs(f_ + 128), distance);
      const double dy = Fmuls(Lfs(f_ + 132), distance);
      const double dz = Fmuls(Lfs(f_ + 136), distance);
      const double px = Lfs(f_ + 272);
      Stfs(f_ + 124, one_);
      Stfs(f_ + 604, one_);
      Stfs(f_ + 700, one_);
      Stfs(f_ + 716, one_);
      Stfs(f_ + 732, one_);
      Stfs(f_ + 748, one_);
      Stfs(f_ + 496, zero_);
      Stfs(f_ + 112, Fadds(dx, px));
      Stfs(f_ + 116, Fadds(dy, Lfs(f_ + 276)));
      Stfs(f_ + 120, Fadds(dz, Lfs(f_ + 280)));
      {
        uint32_t w[4];
        for (int i = 0; i < 4; i++) {
          w[i] = Load(f_ + 112 + 4 * i);
        }
        Stfs(f_ + 500, one_);
        Stfs(f_ + 504, zero_);
        Stfs(f_ + 508, one_);
        for (int i = 0; i < 4; i++) {
          Store(f_ + 592 + 4 * i, w[i]);
        }
      }
      const uint32_t out = f_ + 688, eye = f_ + 592, target = f_ + 272, up = f_ + 496;
      Wrapped(kBuildOrtho, out, [&] {
        ProjectorBuildOrtho(out, eye, target, up, size, size, zero_, far_plane, f_);
        return uint64_t(out);
      });
      const uint32_t light_pass = Pass(record.light_pass());  // w4
      CopyMatrix(CameraPass(light_pass).view_projection_address(), out, 0x820C6108);
      r24 = ProjectionChunk(
          kSteps, 14, out, 7, 0, record.light_target(), 77,
          [&](uint32_t slot) { SizeConstant(slot, light_pass, f_ + 144); },
          record.light_key());
    }
    Store(f_ + 80, 2 - r);
  }
  return r24;
}

// --- Path +4 != 0 ---

void SceneDraw::LightArrays() {
  const uint32_t a = f_ + 144, b = f_ + 112;
  auto clear = [&] {
    for (uint32_t i = 0; i < 16; i += 4) {
      Stfs(a + i, zero_);
    }
    for (uint32_t i = 0; i < 16; i += 4) {
      Stfs(b + i, zero_);
    }
  };
  // The headlight projector slots (8 at 0x8296BAE0 and 8 at 0x8296BB60),
  // then the three vectors at 0x8296B980 and 0x8296B9B0, cleared.
  auto fill = [&](uint32_t to_a, uint32_t to_b, uint32_t bytes) {
    for (uint32_t i = 0; i < bytes; i += 16) {
      CopyDoubleword(to_a + i, a);
      CopyDoubleword(to_b + i, b);
      CopyDoubleword(to_a + i + 8, a + 8);
      CopyDoubleword(to_b + i + 8, b + 8);
    }
  };
  clear();
  fill(G::headlight_colors_a_address(), G::headlight_colors_b_address(), 128);
  clear();
  fill(G::light_vectors_a_address(), G::light_vectors_b_address(), 48);

  // The scene lights: 0x8296B950 = the direction, 0x8296B980 = ([0x82001BE4]
  // x3, 1.0), 0x8296B9B0 = ([0x8200296C] x3, 1.0), 0x8296B990, 0x8296B9A0,
  // 0x8296B9C0 and 0x8296B9D0 = (0, 0, 0, 1); 0x8265ED00 = the scene's +5280.
  Stfs(f_ + 156, one_);
  Stfs(f_ + 124, one_);
  Stfs(f_ + 128, zero_);
  Stfs(f_ + 132, zero_);
  Stfs(f_ + 136, zero_);
  Stfs(f_ + 140, one_);
  const double ambient = double(G::half());
  Stfs(f_ + 144, ambient);
  Stfs(f_ + 148, ambient);
  Stfs(f_ + 152, ambient);
  const double diffuse = double(G::diffuse());
  {
    uint32_t w[4];
    for (int i = 0; i < 4; i++) {
      w[i] = Load(f_ + 144 + 4 * i);
    }
    Stfs(f_ + 112, diffuse);
    Stfs(f_ + 116, diffuse);
    Stfs(f_ + 120, diffuse);
    for (int i = 0; i < 4; i++) {
      Store(G::light_vectors_a_address() + 4 * i, w[i]);
    }
  }
  // The (0, 0, 0, 1)s at +240, +256 and +208 (the light's direction at +176
  // read first).
  uint32_t direction[4], specular[4], position[4];
  for (int i = 0; i < 4; i++) {
    direction[i] = Load(f_ + 176 + 4 * i);
    specular[i] = Load(f_ + 112 + 4 * i);
    position[i] = Load(f_ + 128 + 4 * i);
  }
  for (const uint32_t at : {f_ + 240u, f_ + 256u}) {
    Stfs(at + 0, zero_);
    Stfs(at + 4, zero_);
    Stfs(at + 8, zero_);
    Stfs(at + 12, one_);
  }
  for (int i = 0; i < 4; i++) {
    Store(G::light_direction_address() + 4 * i, direction[i]);
  }
  uint32_t w240[4], w256[4];
  for (int i = 0; i < 4; i++) {
    w240[i] = Load(f_ + 240 + 4 * i);
    w256[i] = Load(f_ + 256 + 4 * i);
  }
  Stfs(f_ + 208, zero_);
  Stfs(f_ + 212, zero_);
  for (int i = 0; i < 4; i++) {
    Store(G::light_vectors_b_address() + 4 * i, specular[i]);
    Store(G::light_vectors_a_address() + 16 + 4 * i, position[i]);
    Store(G::light_vectors_b_address() + 16 + 4 * i, w240[i]);
    Store(G::light_vectors_a_address() + 32 + 4 * i, w256[i]);
  }
  Stfs(f_ + 216, zero_);
  Stfs(f_ + 220, one_);
  for (uint32_t i = 0; i < 16; i += 8) {
    CopyDoubleword(G::light_vectors_b_address() + 32 + i, f_ + 208 + i);
  }
  for (uint32_t i = 0; i < 16; i += 8) {
    CopyDoubleword(G::light_vector_address() + i, Scene().light_vector_lo_address() + i);
  }
}

void SceneDraw::HeadlightProjector(uint32_t record, uint32_t model) {
  const uint32_t beam = f_ + 400;
  Wrapped(kBeam, beam, [&] {
    SceneModelBeam(beam, model);
    return uint64_t(beam);
  });
  const uint32_t scene = Load(f_ + 1716);
  Stfs(f_ + 444, one_);
  Stfs(f_ + 476, one_);
  Copy16(f_ + 480, schema::CarScene(scene).headlight_position_lo_address());
  // The model's matrix at +528; the eye (+432) = the scene's +5376 through
  // it, then its last row cleared: the beam (+464) and up (+384, (0, 1, 0))
  // turned by it.
  Memcpy(f_ + 528, SceneModel(model).matrix_address(), 64, 0x820C690C);
  Stfs(f_ + 384, zero_);
  Stfs(f_ + 388, one_);
  Stfs(f_ + 392, zero_);
  Stfs(f_ + 396, zero_);
  Transform(f_ + 432, f_ + 528, f_ + 480);
  Stfs(f_ + 588, zero_);
  Stfs(f_ + 584, zero_);
  Stfs(f_ + 580, zero_);
  Stfs(f_ + 576, zero_);
  Transform(f_ + 464, f_ + 528, beam);
  Transform(f_ + 384, f_ + 528, f_ + 384);
  // Minus the beam (+128), normalized (+112); the target (+512) = the eye
  // less it.
  for (uint32_t i = 0; i < 16; i += 4) {
    Stfs(f_ + 128 + i, Fneg(Lfs(f_ + 464 + i)));
  }
  const double fov = Lfs(schema::CarScene(scene).projector_fov_address());
  Stfs(f_ + 828, one_);
  Stfs(f_ + 844, one_);
  Stfs(f_ + 860, one_);
  {
    const simde__m128 v = Lvx(f_ + 128);
    Stfs(f_ + 876, one_);
    Stfs(f_ + 524, one_);
    FlushToZero flush;
    Stvx(f_ + 112, Normalized(v, Dot3(v, v)));
  }
  for (uint32_t i = 0; i < 12; i += 4) {
    Stfs(f_ + 512 + i, Fsubs(Lfs(f_ + 432 + i), Lfs(f_ + 112 + i)));
  }
  const uint32_t out = f_ + 816, eye = f_ + 432, target = f_ + 512, up = f_ + 384;
  const double far_plane = double(G::headlight_far_plane());
  if (PerspectiveDeclines(fov)) {
    Call(kBuild, {out, eye, target, up}, 0x820C6A2C, {fov, one_, one_, far_plane});
  } else {
    Wrapped(kBuild, out, [&] {
      if (!ProjectorBuild(out, eye, target, up, fov, one_, one_, far_plane, f_)) {
        ITC_LOG_ERROR("car_scene_draw: Projector::Build declined after its check");
      }
      return uint64_t(out);
    });
  }
  const Record rec(record);
  const uint32_t pass = Pass(rec.headlight_pass());  // w1
  CopyMatrix(CameraPass(pass).view_projection_address(), out, 0x820C6A48);
  static constexpr ChunkSteps kSteps = {
      0x820C6A5C, 0x820C6A84, 0x820C6ABC, 0x820C6AFC, 0x820C6B30, 0x820C6B68,
      0x820C6BA4, 0x820C6BE0, 0x820C6C1C, 0x820C6C54, 0x820C6C9C, 0x820C6CDC,
      0x820C6D68, 0x820C6DA0, 0x820C6DC8, 0x820C6B1C, 0x820C6C80, 96};
  ProjectionChunk(
      kSteps, 87, out, 8, 0, rec.headlight_target(), 77,
      [&](uint32_t slot) { SizeConstant(slot, pass, f_ + 208); }, rec.headlight_key());
}

void SceneDraw::SharedTextures(uint32_t record) {
  Open(0x820C6E08);
  const uint32_t chunk = Allocate(1, 0x820C6E30);
  const uint32_t provider =
      schema::CarScene(Load(f_ + 1716)).texture_provider_145_address();
  Store(f_ + 96, 5);
  command_list::StoreU16(chunk + 2, 5);
  Store(f_ + 80, provider);
  command_list::Store(chunk + 4, 0);
  Store(f_ + 84, 11);
  uint32_t mask = 0;  // sampler 11's texture, for our course draws (plmask00)
  // Samplers 11 to 15 (the frame's +84; the count left at +96): states 20,
  // 16 and 24 = 1, and the provider's texture where there is one.
  uint32_t left;
  do {
    const uint32_t sampler = Load(f_ + 84);
    Command(0x820C6E80, 2, 3, 0);
    Command(0x820C6EB8, sampler, 20, 1);
    Command(0x820C6EF4, sampler, 16, 1);
    Command(0x820C6F30, sampler, 24, 1);
    const uint32_t textures = Load(f_ + 80);
    // The provider's copy, looked up once here (the Commands above make
    // guest calls) and used up to the next one; null keeps the slot's guest
    // call (which then leaves it null).
    const models::Provider* p = textures != 0 ? models::ProviderAt(textures) : nullptr;
    if (textures != 0 && ProviderGet(p, textures, 0x820C6F7C) != 0) {
      const uint32_t xpr = ProviderGet(p, Load(f_ + 80), 0x820C6F9C);
      if (uint32_t(XprTexture(p, xpr)) != 0) {
        Command(0x820C6FC0, 4, 1, 0);
        const uint32_t slot = Allocate(1, 0x820C6FF8);
        Store(f_ + 92, slot);
        command_list::Store(slot + 0, Load(f_ + 84));
        // Looked up again after the Command's and Allocate's guest calls.
        const uint32_t provider_again = Load(f_ + 80);
        const models::Provider* q =
            provider_again != 0 ? models::ProviderAt(provider_again) : nullptr;
        const uint32_t again = ProviderGet(q, provider_again, 0x820C7038);
        const uint32_t texture = uint32_t(XprTexture(q, again));
        command_list::Store(Load(f_ + 92) + 4, texture);
        if (sampler == 11) {
          mask = texture;
        }
      }
    }
    left = Load(f_ + 96) - 1;
    Store(f_ + 96, left);
    Store(f_ + 84, Load(f_ + 84) + 1);
  } while (left != 0);
  Command(0x820C7078, 36, 0, 0);
  Close(0x820C70B0);
  const uint32_t key = Record(record).shared_textures_key();
  Submit(chunk, key, 0x820C70D8);
  if (mask != 0) {
    draws::course_frame::OnTextureChunk(key, 11, mask, 1, 1);
  }
}

uint32_t SceneDraw::Projections(uint32_t record, uint32_t model, uint32_t pass) {
  const Record rec(record);
  const double scale = double(G::fit_ratio_scale());
  const double band = double(G::fit_height_band());
  const double raise = double(G::fit_down_raise());
  const double cut1 = double(G::fit_down_cut());
  const double far1 = double(G::fit_down_scale());
  const double cut2 = double(G::fit_band_cut());
  const double least2 = double(G::fit_band_least());
  const double far2 = double(G::fit_band_scale());
  const double cut3 = double(G::fit_light_cut());
  const double least3 = double(G::fit_light_least());
  const double far3 = double(G::fit_light_scale());
  // The model's position (its matrix's (0, 0, 0, 1)) at `at`, through its
  // matrix copied to `matrix`.
  auto position = [&](uint32_t at, uint32_t matrix, uint32_t lr) {
    Stfs(at + 0, zero_);
    Stfs(at + 4, zero_);
    Stfs(at + 8, zero_);
    Stfs(at + 12, one_);
    Memcpy(matrix, SceneModel(model).matrix_address(), 64, lr);
    Transform(at, matrix, at);
  };
  auto ones = [&](uint32_t out) {
    for (uint32_t i = 12; i < 64; i += 16) {
      Stfs(out + i, one_);
    }
  };
  // (3) Straight down between the height + [0x82001FD8] and the height -
  // [0x820021F4] into pass w2.
  {
    position(f_ + 352, f_ + 1200, 0x820C7124);
    const double ratio = Fdivs(scale, Lfs(CameraPass(pass).field_of_view_address()));
    const double height = Lfs(f_ + 356);
    ones(f_ + 752);
    const double low = Fsubs(height, band);
    const double high = Fadds(height, raise);
    const double least = Fmuls(ratio, band);
    const double cut = Fmuls(ratio, cut1);
    Fit(f_ + 752, pass, f_ + 304, high, low, cut, least, far1, 0x820C7174);
    CopyMatrix(CameraPass(Pass(rec.fit_down_pass())).view_projection_address(),
               f_ + 752, 0x820C7190);
    static constexpr ChunkSteps kSteps = {
        0x820C71A4, 0x820C71CC, 0x820C7204, 0x820C7244, 0x820C7278, 0x820C72B0,
        0x820C72E8, 0x820C7320, 0x820C7358, 0x820C7390, 0x820C73D4, 0x820C7414,
        0x820C745C, 0x820C7494, 0x820C74BC, 0x820C7264, 0x820C73B8, 92};
    ProjectionChunk(
        kSteps, 70, f_ + 752, 9, 1, rec.fit_down_target(), 68,
        [&](uint32_t slot) { HeightConstant(slot, f_ + 356); }, rec.fit_down_key());
  }
  // (4) Between the height ± [0x820021F4] into pass w3.
  {
    position(f_ + 320, f_ + 1264, 0x820C7508);
    const double ratio = Fdivs(scale, Lfs(CameraPass(pass).field_of_view_address()));
    ones(f_ + 944);
    const double least = Fmuls(ratio, least2);
    const double cut = Fmuls(ratio, cut2);
    const double height = Lfs(f_ + 324);
    const double low = Fsubs(height, band);
    const double high = Fadds(height, band);
    Fit(f_ + 944, pass, f_ + 304, high, low, cut, least, far2, 0x820C7558);
    CopyMatrix(CameraPass(Pass(rec.fit_band_pass())).view_projection_address(),
               f_ + 944, 0x820C7574);
    static constexpr ChunkSteps kSteps = {
        0x820C7588, 0x820C75B0, 0x820C75E8, 0x820C7628, 0x820C765C, 0x820C7694,
        0x820C76CC, 0x820C7704, 0x820C773C, 0x820C7774, 0x820C77B8, 0x820C77F8,
        0x820C7840, 0x820C7878, 0x820C78A0, 0x820C7648, 0x820C779C, 92};
    ProjectionChunk(
        kSteps, 74, f_ + 944, 10, 1, rec.fit_band_target(), 69,
        [&](uint32_t slot) { HeightConstant(slot, f_ + 324); }, rec.fit_band_key());
  }
  // (5) Along the light (+176) into pass w4, the description's light set
  // first.
  {
    SetLight(f_ + 176, far1);
    position(f_ + 416, f_ + 1120, 0x820C7900);
    const double ratio = Fdivs(scale, Lfs(CameraPass(pass).field_of_view_address()));
    ones(f_ + 880);
    const double least = Fmuls(ratio, least3);
    const double cut = Fmuls(ratio, cut3);
    const double height = Lfs(f_ + 420);
    const double low = Fsubs(height, band);
    const double high = Fadds(height, band);
    Fit(f_ + 880, pass, f_ + 176, high, low, cut, least, far3, 0x820C7950);
    CopyMatrix(CameraPass(Pass(rec.light_pass())).view_projection_address(),
               f_ + 880, 0x820C796C);
    static constexpr ChunkSteps kSteps = {
        0x820C7980, 0x820C79A8, 0x820C79E0, 0x820C7A20, 0x820C7A54, 0x820C7A8C,
        0x820C7AC4, 0x820C7AFC, 0x820C7B34, 0x820C7B6C, 0,          0,
        0x820C7BAC, 0x820C7BE4, 0x820C7C0C, 0x820C7A40, 0x820C7B94, 0};
    return ProjectionChunk(
        kSteps, 14, f_ + 880, 7, 0, rec.light_target(), 0, [](uint32_t) {},
        rec.light_key());
  }
}

uint64_t SceneDraw::SecondPath() {
  Store(f_ + 192, 1);
  // [0x8296B8F0]: the shared assets' texture when the scene's +5044 is set,
  // else render target 1.
  uint32_t texture;
  if (LoadS(Scene().set_up_r5_address()) != 0) {
    texture = uint32_t(XprTexture(scene_ + 88));
  } else {
    texture = RenderTarget(1);
  }
  Stfs(f_ + 180, one_);
  Stfs(f_ + 308, one_);
  G::set_shared_texture(texture);
  // The light's direction at +176: ([0x82001BE8], 1.0, 0.0, 0.0) normalized,
  // or with the scene's +5052 set 0x8296B950's first vector normalized; the
  // fits' direction (0, 1, 0, 0) at +304.
  Stfs(f_ + 176, double(G::light_x()));
  zero_ = double(G::zero());
  const bool parking = LoadS(Scene().lighting_fixed_address()) != 0;
  Stfs(f_ + 184, zero_);
  Stfs(f_ + 188, zero_);
  Stfs(f_ + 304, zero_);
  Stfs(f_ + 312, zero_);
  Stfs(f_ + 316, zero_);
  NormalizeInPlace(f_ + 176);
  if (parking) {
    Copy16(f_ + 176, G::light_direction_address());
    NormalizeInPlace(f_ + 176);
  } else {
    LightArrays();
  }

  Store(f_ + 160, 3);
  uint64_t r24 = 0;
  for (uint32_t r = 0; r < 3; r++) {
    const Record record = RecordAt(r);
    const uint32_t pass = Load(f_ + 88) + record.car_pass() * kPassSize;
    r24 = pass;
    const uint32_t model = RecordModel(record.model_index());
    if (LoadS(CameraPass(pass).enabled_address()) != 0 && model != 0) {
      HeadlightProjector(record.address, model);
      SharedTextures(record.address);
      r24 = Projections(record.address, model, pass);
    }
    Store(f_ + 160, 2 - r);
  }
  return r24;
}


// --- Both paths: the pass descriptions (loc_820C7C50) ---


void SceneDraw::PassLoop(bool second_path, uint64_t r24) {
  const uint32_t count = Load(Scene().scene_models_count_address());
  Store(f_ + 96, count);
  G::set_queue_key_group0(G::queue_key_a_start());
  G::set_queue_key_group1(G::queue_key_b_start());
  uint32_t descriptions = second_path ? 4 : 1;  // r26
  // The player's model p (CarScene::PlayerModel(0) inlined).
  uint32_t p = 0;
  Store(f_ + 160, p);
  {
    const schema::RaceData race = G::race_data();
    const int32_t kind = LoadS(race.kind_address());
    const uint32_t word = race.added_count();
    if (kind == 6 && word == 2) {
      p = G::second_human() == 0 ? 1 : 0;
      Store(f_ + 160, p);
    }
  }
  // The frame's words the original keeps its addresses in (left there).
  uint32_t offset = 0;  // r14
  Store(f_ + 80, descriptions);
  Store(f_ + 84, offset);
  Store(f_ + 240, G::headlight_shapes_address());
  Store(f_ + 256, G::headlight_vectors_address());
  Store(f_ + 288, G::headlight_positions_address());
  Store(f_ + 336, G::headlight_directions_address());
  Store(f_ + 340, G::view_matrix_address());
  Store(f_ + 344, G::view_eye_address());
  Store(f_ + 368, G::front_end_description_address());
  Store(f_ + 348, G::mode8_description_address());
  Store(f_ + 92, G::pass_descriptions_address());
  const Description description(Scene().pass_camera_address());  // r20
  const uint32_t lights = Scene().car_light_factor_a_address();  // r22

  // The description's camera pass, or 0 when it isn't active (the
  // original's add. and +588 checks, made again at each use).
  auto active_pass = [&]() -> uint32_t {
    const uint32_t pass = description.camera_pass() * kPassSize + Load(f_ + 88);
    if (pass == 0 || LoadS(CameraPass(pass).enabled_address()) == 0) {
      return 0;
    }
    return pass;
  };
  auto list_at = [&](uint32_t n) { return list_at_(n); };
  // Viewport v's view mode is 2 (probably the cockpit).
  auto cockpit_view = [&](uint32_t v) {
    const uint32_t viewport = Load(G::viewports().address + 4 * v);
    return viewport != 0 &&
           LoadS(schema::Viewport(viewport).view_mode_address()) == 2;
  };
  // List::At(n)'s +4296 = value when it exists (two List::At calls, as the
  // original).
  auto show = [&](uint32_t n, uint32_t value) {
    if (list_at(n) != 0) {
      SceneModel(list_at(n)).set_draw_enabled(value);
    }
  };

  do {
    uint32_t table;
    if (second_path) {
      table = Load(f_ + 92);
    } else {
      table = int32_t(G::mode_type()) == 8 ? Load(f_ + 348) : Load(f_ + 368);
    }
    Memcpy(description.address, offset + table, 64, 0x820C7D9C);
    if (active_pass() != 0) {
      // The pass's eye to 0x8265ECE0 and its view to 0x8265ECA0.
      Copy16(Load(f_ + 344),
             CameraPass(active_pass()).eye_xy_address());
      CopyMatrix(Load(f_ + 340), CameraPass(active_pass()).view_address(),
                 0x820C7E28);
      if (second_path) {
        // The player's and model 1's +4296 by the pass's type.
        const uint32_t type = Load(CameraPass(active_pass()).type_address());
        if (type == 0) {
          const uint32_t stage = f_ + 1120;
          const uint32_t stages = G::race_data().stages_address();
          if (!debug::IsHidden(kStagesCopy)) {
            debug::FrameStateDiff_Before();
            FlushOff();
            const bool copied = vehicle_accessors::StagesCopy(stage, stages, 0xFFFFFFFF);
            FlushOff();
            debug::FrameStateDiff_After("draw step part", kStagesCopy);
            if (!copied) {
              // The original through its adapter (never in play: the copy
              // goes to the frame).
              Call(kStagesCopy, {stage, stages, 0xFFFFFFFFFFFFFFFFull}, 0x820C7F54);
            }
          }
          const schema::RaceData race = G::race_data();
          if ((LoadS(race.kind_address()) != 6 || LoadS(stage) == 1) &&
              (race.flags() & 0x80) == 0 && list_at(p) != 0) {
            const uint32_t value = cockpit_view(0) ? 0 : 1;
            SceneModel(list_at(p)).set_draw_enabled(value);
          }
        } else if (type == 1) {
          show(1, 1);
          if (cockpit_view(0)) {
            show(p, 0);
          }
        } else if (type == 2) {
          show(p, 1);
          if (cockpit_view(1)) {
            show(1, 0);
          }
        } else if (type == 3) {
          show(p, 0);
        }
      }
      const int32_t models = LoadS(f_ + 96);  // r28
      for (uint32_t i = 0; int32_t(i) < models; i++) {
        const uint32_t model = list_at(i);  // r18
        // Its members through the view (the host object's own fields).
        const SceneModel m(model);
        if (int32_t(m.state()) != 3 || m.car_model_bits() == 0) {
          continue;
        }
        if (second_path && LoadS(Scene().lighting_fixed_address()) == 0) {
          r24 = OtherHeadlights(i, lights);
        }
        DrawModel(i, p, model, r24);
      }
    }
    descriptions--;
    offset += 64;
    Store(f_ + 80, descriptions);
    Store(f_ + 84, offset);
  } while (descriptions != 0);
}

uint64_t SceneDraw::OtherHeadlights(uint32_t i, uint32_t lights) {
  // Slots 0 to 7 of 0x8296BAE0 and 0x8296BB60 cleared (from the frame's
  // +208 and +144).
  for (const uint32_t at : {f_ + 208u, f_ + 212u, f_ + 216u, f_ + 220u, f_ + 144u, f_ + 148u,
                            f_ + 152u, f_ + 156u}) {
    Stfs(at, zero_);
  }
  for (uint32_t k = 0; k < 128; k += 16) {
    const uint32_t a = Load(f_ + 224) + k, b = Load(f_ + 228) + k;
    CopyDoubleword(a, f_ + 208);
    CopyDoubleword(b, f_ + 144);
    CopyDoubleword(a + 8, f_ + 216);
    CopyDoubleword(b + 8, f_ + 152);
  }
  Stfs(f_ + 620, one_);
  Stfs(f_ + 460, one_);
  Copy16(f_ + 672, lights + 128);  // the scene's +5376
  uint32_t slot = 2;  // r23 (the root's r25)
  uint32_t j = 0;     // r24
  const int32_t models = LoadS(f_ + 96);  // r28 (at least 1 here)
  for (; int32_t(j) < models; j++) {
    const uint32_t other = list_at_(j);
    const uint32_t beam = f_ + 624;
    Wrapped(kBeam, beam, [&] {
      SceneModelBeam(beam, other);
      return uint64_t(beam);
    });
    const SceneModel o(other);
    if (j == i || other == 0 || int32_t(o.state()) != 3 || o.car_model_bits() == 0 ||
        int32_t(o.kind()) == 3) {
      continue;
    }
    const uint32_t at = slot << 4;
    if (int32_t(slot++) >= 8) {
      return j;
    }
    // Its position (the scene's +5376 through its matrix) at +608, its beam
    // through it at +448, the beam's minus (+128) normalized at +480.
    Memcpy(f_ + 528, SceneModel(other).matrix_address(), 64, 0x820C8134);
    Transform(f_ + 608, f_ + 528, f_ + 672);
    Stfs(f_ + 588, zero_);
    Stfs(f_ + 584, zero_);
    Stfs(f_ + 580, zero_);
    Stfs(f_ + 576, zero_);
    Transform(f_ + 448, f_ + 528, beam);
    for (uint32_t k = 0; k < 16; k += 4) {
      Stfs(f_ + 128 + k, Fneg(Lfs(f_ + 448 + k)));
    }
    Copy16(f_ + 656, lights + 192);  // the scene's +5440
    {
      const simde__m128 v = Lvx(f_ + 128);
      FlushToZero flush;
      Stvx(f_ + 480, Normalized(v, Dot3(v, v)));
    }
    // BeamShape's vector at +640.
    const uint32_t shape = uint32_t(Wrapped(kBeamShape, f_ + 1088, [&] {
      SceneModelBeamShape(f_ + 1088, other);
      return uint64_t(f_ + 1088);
    }));
    Copy16Interleaved(f_ + 640, shape);
    // The two colors times the scene's +5248 to +5256 (+112) and +5264 to
    // +5272 (+400).
    const uint32_t color1 = uint32_t(Wrapped(kBeamColor, f_ + 1072, [&] {
      return uint64_t(SceneModelBeamColor(f_ + 1072, other, f_));
    }));
    {
      const double s0 = Lfs(lights + 0);
      const double s1 = Lfs(lights + 4);
      const double s2 = Lfs(lights + 8);
      Stfs(f_ + 124, one_);
      Stfs(f_ + 112, Fmuls(s0, Lfs(color1 + 0)));
      const double c1 = Lfs(color1 + 4);
      const double c2 = Lfs(color1 + 8);
      const double y = Fmuls(c1, s1);
      const double z = Fmuls(c2, s2);
      Stfs(f_ + 116, y);
      Stfs(f_ + 120, z);
    }
    const uint32_t color2 = uint32_t(Wrapped(kBeamColor, f_ + 1104, [&] {
      return uint64_t(SceneModelBeamColor(f_ + 1104, other, f_));
    }));
    {
      Stfs(f_ + 412, one_);
      const double c0 = Lfs(color2 + 0);
      Stfs(f_ + 400, Fmuls(c0, Lfs(lights + 16)));
      const double c1 = Lfs(color2 + 4);
      const double s1 = Lfs(lights + 20);
      const double c2 = Lfs(color2 + 8);
      Stfs(f_ + 404, Fmuls(c1, s1));
      Stfs(f_ + 408, Fmuls(c2, Lfs(lights + 24)));
    }
    // Slot `slot` of the six arrays: 0x8296BBE0 the direction, 0x8296B9E0
    // the position, 0x8296BAE0 the first color, 0x8296BB60 the second,
    // 0x8296BC60 the scene's +5440, 0x8296BA60 the shape.
    Copy16(at + Load(f_ + 336), f_ + 480);
    Copy16(at + Load(f_ + 288), f_ + 608);
    Copy16(at + Load(f_ + 224), f_ + 112);
    Copy16(at + Load(f_ + 228), f_ + 400);
    Copy16(at + Load(f_ + 256), f_ + 656);
    Copy16(at + Load(f_ + 240), f_ + 640);
  }
  return j;
}

void SceneDraw::DrawModel(uint32_t i, uint32_t p, uint32_t model, uint64_t r24) {
  const Description description(Scene().pass_camera_address());
  // The render queue's keys: the description's +64 to +72 keep them, they
  // take its +20 to +28.
  const uint32_t key_b = description.group1_key();
  const uint32_t key_a = description.group0_key();
  description.set_saved_group0_key(G::queue_key_group0());
  description.set_saved_group1_key(G::queue_key_group1());
  const uint32_t key_c = G::queue_key_depth();
  G::set_queue_key_group1(key_b);
  G::set_queue_key_group0(key_a);
  description.set_saved_depth_key(key_c);
  G::set_queue_key_depth(description.depth_key());
  // The mask (+5132, the description's +60) for the call, by the pass's
  // type (pass 0's address, 584, read when the pass isn't active, as the
  // original).
  uint32_t pass = description.camera_pass() * kPassSize + Load(f_ + 88);
  const uint32_t saved = Load(Scene().pass_mask_address());
  uint32_t mask = saved;
  if (pass == 0 || LoadS(CameraPass(pass).enabled_address()) == 0) {
    pass = 0;
  }
  const uint32_t type = Load(CameraPass(pass).type_address());
  if (type == 0) {
    if (p == i) {
      mask &= ~0x4u;
    }
    if (LoadS(Scene().lighting_fixed_address()) != 0) {
      mask &= ~0x8u;
      mask &= ~0xE0u;
    }
  } else if (type == 1) {
    if (p == i) {
      mask &= ~0x4u;
    }
  } else if (type == 2) {
    if (i == 1) {
      mask &= ~0x4u;
    }
  }
  Store(Scene().pass_mask_address(), mask);
  Wrapped(kCarDrawUpdate, model, [&] {
    calls_.car_draw_update(model, r24, f_, 0x820C840C);
    return uint64_t(0);
  });
  const uint32_t key = Load(Scene().pass_saved_key_depth_address());
  Store(Scene().pass_mask_address(), saved);
  G::set_queue_key_depth(key);
  const uint32_t b = description.saved_group1_key();
  const uint32_t a = description.saved_group0_key();
  G::set_queue_key_group1(b);
  G::set_queue_key_group0(a);
}

void SceneDraw::End() {
  CopyMatrix(Load(f_ + 88) + 144, f_ + 1328, 0x820C8460);
}

}  // namespace

uint32_t CarSceneDraw(const SceneDrawCalls& calls, uint32_t stack, uint32_t scene,
                      uint32_t matrix) {
  ITC_NATIVE_RUNNING("sub_820C5DE8 CarScene::Draw");
  const uint32_t f = stack - kSceneDrawFrame;
  Store(f, stack);  // the back chain, as stwu
  const int32_t state = LoadS(schema::CarScene(scene).state_address());
  Store(f + 1716, scene);
  if (state == 4) {
    return scene;  // r3 as it came
  }
  SceneDraw draw(calls, f, scene);
  draw.SetUp(matrix);
  SceneDrawFrame frame;
  frame.f = f;
  frame.scene = scene;
  frame.second_path = LoadS(schema::CarScene(scene).model_set_address()) != 0;
  const uint64_t r24 = frame.second_path ? draw.SecondPath() : draw.FirstPath();
  // Both paths: the pass descriptions, then pass 0's view-projection put
  // back.
  draw.PassLoop(frame.second_path, r24);
  draw.End();
  FlushOff();
  // r3 as Matrix::Copy leaves it: its destination, pass 0's view-projection.
  return Load(f + 88) + 144;
}

}  // namespace car_scene_draw
