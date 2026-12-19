// Harnesses: run a native function and the recompiled one it replaces
// (`__imp__sub_XXXXXXXX`) on the same inputs, compare what they leave in
// guest memory and r3 byte for byte, and log the differences. Off unless
// `--run_harnesses` names them ("all", or a comma-separated list such as
// "time,strings"); they run once, from the first Input::Update, and the
// game carries on. See "Checking with a harness" in
// docs/archived_docs/rexglue-removal.md.
//
// Inputs and outputs go in a scratch area of guest memory below the stack
// pointer (kScratchBytes at `data`), and each call runs with its stack below
// that, so nothing the game holds is touched.

#pragma once

#include "guest.h"
#include "lifted/regs.h"
#include "lifted/sdk.h"

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace harness {

// Runs `f` (taking a `lifted::Regs&`) on a view of `ctx`, for native code
// that runs on a register view since the rewiring (stage 3): the view's
// registers go back in ctx when it returns. Returns what `f` returns.
template <typename F>
auto OnView(PPCContext& ctx, F&& f) {
  lifted::RegsScope scope(ctx);
  return f(scope.regs);
}

constexpr uint32_t kScratchBytes = 4096;

// A xorshift generator: the same cases on every run. Each harness starts its
// own, seeded from its name, so adding cases to one harness doesn't change
// another's inputs.
class Random {
 public:
  Random() = default;
  explicit Random(uint64_t seed) : state_(seed != 0 ? seed : kDefault) {}
  uint64_t Next();
  uint32_t Below(uint32_t n) { return uint32_t(Next() % n); }

 private:
  static constexpr uint64_t kDefault = 0x9E3779B97F4A7C15ull;
  uint64_t state_ = kDefault;
};

struct Context {
  PPCContext& ctx;
  uint8_t* base;
  uint32_t data;  // the scratch area
  Random random;
};

// A case's outputs with what each part is, for Results::Check: bytes and
// words compare exactly; floats and doubles also match when both are NaNs
// (any sign or payload), counted as NaN-only. Infinities and every other
// value must match exactly. Mark a value as a float only when it's shown to
// be one (f1, a vector's lanes, a field the code loads and stores as a
// float); when unsure, compare it exactly. See "Comparing floats" in
// docs/archived_docs/loops/b7-loop.md.
class Outputs {
 public:
  void Bytes(const std::vector<uint8_t>& bytes);
  void Word(uint32_t value);
  void Float(uint32_t bits);
  void Floats(uint8_t* base, uint32_t address, uint32_t count);  // guest words
  void Double(uint64_t bits);

 private:
  friend class Results;
  enum class Kind : uint8_t { kExact, kFloat, kDouble };
  struct Entry {
    Kind kind;
    uint32_t offset;
    uint32_t size;
  };
  void Add(Kind kind, const uint8_t* data, uint32_t size);
  std::vector<uint8_t> bytes_;
  std::vector<Entry> entries_;
};

// Our version of the function at `address`, on the context: its dispatch
// table entry (the recompiled original when its flag is off). What calling
// its override `sub_X` did before the rewiring's stage 4 removed the
// overrides (`sub_X` is the recompiled original's thunk since).
template <uint32_t address>
void Ours(PPCContext& ctx, uint8_t* base) {
  lifted::CallFromContext(ctx, base, address);
}

// Whether a group is one the rewiring's stage 3 made differ
// (rewiring_expected.cpp).
bool RewiringExpected(const std::string& name);

// Counts a harness's cases and differences; logs the first ten.
class Results {
 public:
  explicit Results(std::string name) : name_(std::move(name)) {
    if (RewiringExpected(name_)) {
      name_ += " (expected to differ: the rewiring)";
    }
  }
  void Check(const std::vector<uint8_t>& recompiled, const std::vector<uint8_t>& native,
             const std::string& what);
  void Check(const Outputs& recompiled, const Outputs& native, const std::string& what);
  void Report() const;

 private:
  std::string name_;
  int cases_ = 0;
  int differ_ = 0;
  int nan_only_ = 0;
  bool typed_ = false;  // a case went through the Outputs check
};

using GuestFunction = void (*)(PPCContext&, uint8_t*);

// Guest memory helpers.
void Fill(uint8_t* base, uint32_t address, uint32_t bytes, uint8_t value = 0xCD);
std::vector<uint8_t> Read(uint8_t* base, uint32_t address, uint32_t bytes);
void Write(uint8_t* base, uint32_t address, const void* data, uint32_t bytes);
void StoreU64(uint8_t* base, uint32_t address, uint64_t value);
std::string Hex(const std::vector<uint8_t>& bytes);

// A context for a call: the harness's, with the stack below the scratch area.
PPCContext CallContext(const Context& h);

// Runs one case through both versions: for each, the scratch area is filled
// with 0xCD, `setup()` writes the inputs, `args(t)` sets the registers, the
// function runs, and `out_bytes` at `out` plus r3 are kept; then compared.
template <typename Setup, typename Args>
void Both(Context& h, Results& results, Setup setup, Args args, GuestFunction recompiled,
          GuestFunction native, uint32_t out, uint32_t out_bytes, const std::string& what) {
  std::vector<uint8_t> result[2];
  for (int v = 0; v < 2; v++) {
    Fill(h.base, h.data, kScratchBytes);
    setup();
    PPCContext t = CallContext(h);
    args(t);
    (v == 0 ? recompiled : native)(t, h.base);
    result[v] = Read(h.base, out, out_bytes);
    for (int i = 0; i < 4; i++) {
      result[v].push_back(uint8_t(t.r3.u32 >> (24 - 8 * i)));
    }
  }
  results.Check(result[0], result[1], what);
}

// Archive::Load's calls recorded instead of queued, for harnesses of its
// callers: while alive, Archive::Load's adapter hands the recompiled
// version's calls here (through hooks::g_start_up_recorder), and Native()
// gives the plain C++'s LoadCall that records the same way. Each call's
// r3 to r8 (the plain C++'s r7 and r8 0) are kept, and each is answered with
// the next of `serials` (0 once they run out).
class ArchiveLoads {
 public:
  explicit ArchiveLoads(std::vector<int64_t> serials);
  ~ArchiveLoads();
  ArchiveLoads(const ArchiveLoads&) = delete;
  ArchiveLoads& operator=(const ArchiveLoads&) = delete;
  std::function<int64_t(uint32_t, uint32_t, uint32_t, uint32_t)> Native();
  const std::vector<uint32_t>& calls() const { return calls_; }
  int64_t Answer(uint32_t id, uint32_t destination, uint32_t callback, uint32_t context,
                 uint32_t r7, uint32_t r8);

 private:
  std::vector<int64_t> serials_;
  size_t next_ = 0;
  std::vector<uint32_t> calls_;
  void* saved_recorder_;
};

// Runs the harnesses `--run_harnesses` asks for, the first time it's called.
void RunRequested(PPCContext& ctx, uint8_t* base);

// The harnesses, one per area (src/harnesses/<area>.cpp).
void ObjectAttributes(Context& h);
void Time(Context& h);
void Clock(Context& h);
void Strings(Context& h);
void LastError(Context& h);
void Gamma(Context& h);
void StartUp(Context& h);
void User(Context& h);
void Xmp(Context& h);
void Network(Context& h);
void Notify(Context& h);
void Profile(Context& h);
void Saves(Context& h);
void FileClass(Context& h);
void DataFile(Context& h);
void MovieFiles(Context& h);
void Xma(Context& h);
void Sprites(Context& h);
void Billboards(Context& h);
void CommandList(Context& h);
void CRuntime(Context& h);
void Math(Context& h);
void UiMovies(Context& h);
void UiMoviesGame(Context& h);
void RaceOverlays(Context& h);
void VehicleAccessors(Context& h);
void MatrixMath(Context& h);
void CarPhysics(Context& h);
void Collision(Context& h);
void CollisionWorld(Context& h);
void Heap(Context& h);
void CRuntimeHeap(Context& h);
void SoundCues(Context& h);
void Xact(Context& h);
void ActionMappers(Context& h);
void DataTables(Context& h);
void ModelAnimation(Context& h);
void CarSpecs(Context& h);
void Cameras(Context& h);
void StringsAndFont(Context& h);
void StdString(Context& h);
void TrackRoute(Context& h);
void AiDrivers(Context& h);
void RacerControllers(Context& h);
void TrackZones(Context& h);
void GraphicsResources(Context& h);
void DeviceShaders(Context& h);
// The render queue's methods (src/harnesses/render_queue.cpp).
void RenderQueue(Context& h);
void VideoOutput(Context& h);
void DeviceState(Context& h);
void CourseScenery(Context& h);
// The course scenery's manager after Scenery::Setup (or Create and Setup):
// what can be seen of it without its blocks' addresses (the manager's and
// its pool records' words with the blocks' addresses as tags and offsets,
// the tables, the visible areas, the bytes held), and its blocks freed
// (src/harnesses/course_scenery.cpp; also used by the race's update).
void SceneryOutputs(Context& h, Outputs& out, uint32_t manager, bool created);
void SceneryFree(Context& h, uint32_t manager, bool created);
void PostEffects(Context& h);
void Input(Context& h);
void ActionMappersBinding(Context& h);
void ScreenObjects(Context& h);
void HardcodedShaders(Context& h);
void Framework(Context& h);
void GameModes(Context& h);
void ModeTick(Context& h);
void Minimap(Context& h);
void CRuntimeExit(Context& h);
void CRuntimeCore(Context& h);
void Models(Context& h);
void SceneModels(Context& h);
void RaceHud(Context& h);
void UiMovieObjects(Context& h);
void SceneryLists(Context& h);
void ShaderObjects(Context& h);
void RaceSetup(Context& h);
void Vehicle(Context& h);
void AppStates(Context& h);
void SceneLoaders(Context& h);
void CarModels(Context& h);
void SaveData(Context& h);
void Archive(Context& h);
void FileLayer(Context& h);
void CRuntimeFormat(Context& h);
void RaceWorld(Context& h);
void RaceStates(Context& h);
void TextureCompression(Context& h);
void SaveInterface(Context& h);
void SaveHandlers(Context& h);
void CarSounds(Context& h);
void X3DAudioMath(Context& h);
void XAudio(Context& h);
void XAudioEngine(Context& h);
void XactWaves(Context& h);
void XactTracks(Context& h);
void XAudioObjects(Context& h);
void AppStartUp(Context& h);
void DataLoad(Context& h);
void Career(Context& h);
void RaceEvent(Context& h);
void CameraModes(Context& h);
void LocationScreen(Context& h);
void MaterialPasses(Context& h);
void RaceHudObject(Context& h);
// The alternate HUD (src/harnesses/alt_hud.cpp).
void AltHud(Context& h);
// The race scene (src/harnesses/race_scene.cpp).
void RaceScene(Context& h);
// The menu sounds (src/harnesses/menu_sounds.cpp).
void MenuSounds(Context& h);
// The race's sounds (src/harnesses/race_sounds.cpp).
void RaceSounds(Context& h);
// The interior accessories (src/harnesses/accessories.cpp).
void Accessories(Context& h);
// The race HUD machine (src/harnesses/race_hud_machine.cpp).
void RaceHudMachine(Context& h);
void RaceScreens(Context& h);
// The in-race screens never seen in play (src/harnesses/race_screens.cpp).
void RaceScreensUnseen(Context& h);
void Scene(Context& h);
// The second set's objects (src/harnesses/second_set.cpp).
void SecondSet(Context& h);
void LoadPoll(Context& h);
void BootMode(Context& h);
// The car draw (src/harnesses/car_draw.cpp).
void CarDraw(Context& h);
// The race flow (src/harnesses/race_flow.cpp).
void RaceFlow(Context& h);
// The car scene's draw (src/harnesses/car_scene_draw.cpp).
void CarSceneDraw(Context& h);
// The front end's car draw (src/harnesses/front_end_car_draw.cpp).
void FrontEndCarDraw(Context& h);
// The replay's snapshots (src/harnesses/replay_snapshots.cpp).
void ReplaySnapshots(Context& h);
// The race's loading (src/harnesses/race_loading.cpp).
void RaceLoading(Context& h);
void SceneTarget(Context& h);
void FramePasses(Context& h);
void FrameDriver(Context& h);
void CommandBuffer(Context& h);
// The render command replay's single commands (src/harnesses/single_commands.cpp).
void SingleCommands(Context& h);
void PredicatedTiling(Context& h);
// The front end's power graph (src/harnesses/power_graph.cpp).
void PowerGraph(Context& h);
// The front end's menu helpers (src/harnesses/menu_helpers.cpp).
void MenuHelpers(Context& h);
void RaceUpdate(Context& h);
// The car objects' makers (src/harnesses/car_makers.cpp).
void CarMakers(Context& h);
// The stand's scene model holders (src/harnesses/stand_models.cpp).
void StandModels(Context& h);
void BuildScreen(Context& h);
void TuningScreen(Context& h);
void TuningPages(Context& h);
void ScreenConstructors(Context& h);
void Type67Modes(Context& h);
void OptionsScreen(Context& h);
void OptionsLoadSave(Context& h);
void Type67Screens(Context& h);
void CarList(Context& h);
void FrontEndScreenHelpers(Context& h);
void CarDealer(Context& h);
void SaveScreen(Context& h);
void Type2Screens(Context& h);
void Type2Dialog(Context& h);
void GarageScreen(Context& h);
void TuningMachine(Context& h);
void RaceMenu(Context& h);
void CarSettings(Context& h);
void UserInfo(Context& h);
void Type2Mode(Context& h);
void TitleScreen(Context& h);
void Type10Mode(Context& h);
void Type5Mode(Context& h);
void TodaysResult(Context& h);
void NetworkMode(Context& h);
// The race's end (src/harnesses/race_end.cpp).
void RaceEnd(Context& h);
void PowerGraphScreen(Context& h);
void Achievements(Context& h);
// The morph jobs and the work item (src/harnesses/morph_jobs.cpp).
void MorphJobs(Context& h);
// The type 8 mode's panel screen (src/harnesses/type8_screens.cpp).
void Type8Screens(Context& h);
void Type8Mode(Context& h);
void Lifted(Context& h);
// The audio functions native inside their wraps (src/harnesses/audio_wraps.cpp).
void AudioWraps(Context& h);
// The game's CreateFile (src/harnesses/create_file.cpp).
void CreateFile(Context& h);

}  // namespace harness
