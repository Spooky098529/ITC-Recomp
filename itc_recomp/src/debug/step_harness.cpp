// The step harness: see step_harness.h and docs/archived_docs/delta-time.md, "The step
// harness".

#include "debug/step_harness.h"

#include "base/flags.h"
#include "base/hash.h"
#include "base/log.h"
#include "car_physics/car_physics.h"
#include "car_physics/float_ops.h"
#include "car_physics/host_body.h"
#include "car_physics/step_scale.h"
#include "car_physics/vehicle_host.h"
#include "debug/state_digest.h"
#include "frame_pacing/time_step.h"
#include "guest.h"
#include "image/image.h"
#include "memory/handles.h"
#include "schema/ai_drivers.h"
#include "schema/car_physics.h"
#include "schema/race_world.h"
#include "track_collision/track_collision.h"
#include "track_zones/track_zones.h"
#include "vehicle_accessors/vehicle_accessors.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <numbers>
#include <cstdint>
#include <cstring>
#include <format>
#include <map>
#include <set>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

ITC_FLAG_STRING(step_harness, "", "ITC",
                "The step harness (docs/archived_docs/delta-time.md): a list of vehicle, function, world, "
                "audit; empty = off. Needs --delta_time=false");
ITC_FLAG_STRING(step_harness_ticks, "120:90",
                "ITC", "The step harness' race ticks: first:every[:count]");
ITC_FLAG_STRING(step_harness_k, "1,30", "ITC", "The step harness' spans in ticks");
ITC_FLAG_STRING(step_harness_steps, "60,120,144,240,1000", "ITC",
                "The step harness' delta-time step rates (steps a second)");
ITC_FLAG_STRING(step_harness_sets, "held,left,brake,throttle", "ITC",
                "The step harness' input sets: held, left, left_ai, brake, throttle");
ITC_FLAG_STRING(step_harness_order, "tick", "ITC",
                "The step harness' delta runs: tick (status and flags after all of a tick's "
                "steps) or game (after its first step, as the game does)");
ITC_FLAG_STRING(step_harness_racers, "player", "ITC",
                "The step harness' function comparison: player (and the first AI) or all");
ITC_FLAG_BOOL(step_harness_uneven, false, "ITC",
              "The step harness also runs 1/144 steps with a shorter last step a tick");
ITC_FLAG_BOOL(step_harness_trace, false, "ITC",
              "The step harness logs the player's state after every tick of every run");

namespace debug {

bool StepHarnessWanted() {
  return !ITC_FLAG(step_harness).empty();
}

namespace {

namespace cp = car_physics;
using schema::VehicleData;

// --- Addresses (state_digest.cpp's, the schema's) ---

constexpr uint32_t kRacersManager = 0x826D82F4;
constexpr uint32_t kManagerRacers = 2308;      // 7 pointers to MinimapRacerEntry
constexpr uint32_t kManagerRacerCount = 2364;
constexpr uint32_t kEntryVehicleIndex = 20;
constexpr uint32_t kVehicleStride = 6272;
constexpr uint32_t kVehicleCount = 7;
constexpr uint32_t kInputRecords = 0x826C5B30;  // 7 pointers to CarInput
constexpr uint32_t kCarInputSize = 20;
constexpr uint32_t kPairClock = 0x826C2D80;     // and last_step at +4
constexpr uint32_t kLastStep = 0x826C2D84;
constexpr uint32_t kWorldPointer = 0x826C2D88;
constexpr uint32_t kLinkedTried = 0x826C5B04;   // 14 bytes, TrackPosition::SearchLinked's
constexpr uint32_t kSlipLatch = 0x826C2E38;     // and its flag at +4 (Vehicle::SlipWheelValue)
constexpr uint32_t kTickStep = 0x8260327C;      // 1/30
constexpr uint32_t kStepSeconds = 0x82601838;   // 1/60
constexpr uint32_t kTickSeconds = 0x820029EC;   // 1/30
constexpr uint32_t kEdges = 0x1u | 0x2u | 0x10000u;
constexpr uint32_t kWorldTicking = 7;

// The vehicle's fields (car-physics.toml's Vehicle).
namespace vo {
constexpr uint32_t kRow0 = 0, kRow1 = 16, kRow2 = 32, kSpeed = 48, k80 = 80, k84 = 84;
constexpr uint32_t kSteeringInput = 280, kThrottle = 284, kReverseThrottle = 288;
constexpr uint32_t kSteering = 304, kFrontLeft = 308, kFrontRight = 312, kLimitLeft = 316,
                   kLimitRight = 320, kSmoothed = 324;
constexpr uint32_t kBody = 336, kCollisionObject = 340, kBox = 344, kWheelsOnGround = 348;
constexpr uint32_t kWheelForcesGround = 368, kWheels = 416, kWheelSize = 368;
constexpr uint32_t kDrivenAxleSpin = 2192, kEngineSpin = 2196, kEngineSpinPrevious = 2200,
                   kEngineMomentum = 2208, k2212 = 2212, k2220 = 2220, k2224 = 2224,
                   kRpm = 2228, kTorque2236 = 2236, kEngineTorque = 2240, kRevLimiter = 2244,
                   k2248 = 2248, kGear = 2252, kGearPrevious = 2256, kClutch = 2264,
                   kShiftTimer = 2268, kShiftUp = 2284, kShiftDown = 2285, kCvt = 2288,
                   kTotalRatio = 2304, kGearValue = 2308, kEngineShake = 2340,
                   kShakeCount = 2344, kDt = 2352, kSubstepDt = 2364;
constexpr uint32_t kTractionCounter = 2392, kTractionActive = 2400, kAbsActive = 2401,
                   kNitrousValue = 2420, kNitrousOn = 2424, kOil = 2428, kBrakeEfficiency = 2432,
                   kSpeedSquared = 2440;
constexpr uint32_t kBodyForce = 2464, kBodyTorque = 2480, kBackfireCharge = 2500,
                   kBackfire = 2504, kBackfireStrength = 2508, kThrottleUsed = 2516,
                   kThrottleUsedPrevious = 2520, kAccumulators = 2544, kAccumulatorsEnd = 2624;
constexpr uint32_t kAtRest = 2928, kBoost = 2944, kWastegateOpen = 2948, kWastegate = 2952,
                   kTurboFactor = 2956, kBlowOffOpen = 2960, kBlowOff = 2964;
constexpr uint32_t kSteerRecord = 2988, kSteeringResult = 3108, k3116 = 3116,
                   kBrakeFade = 3232, kBrakeFadeCopy = 3236, kBackfireLatch = 3240,
                   kTipped = 3241;
constexpr uint32_t kCollisionFlags = 6152, kStatus = 6160;
// The status (VehicleStatus).
constexpr uint32_t kRouteSection = kStatus + 4, kRouteSlice = kStatus + 6,
                   kLandingTicks = kStatus + 72, k76 = kStatus + 76, kStatus80 = kStatus + 80;
// A wheel's (VehicleWheel), from the wheel's start.
constexpr uint32_t wTravel = 0, wOnGround = 17, wAngle = 28, wBrake = 200, wBrakeForce = 212,
                   wBrakeHeat = 220, wGrip = 236, wSpin = 248, wSpinMomentum = 252,
                   wSlipAngle = 260, wSlipSide = 264, wSlipLong = 268, wLoad = 280,
                   wForceIntegral = 284, wForceIntegral2 = 288, wTireWear = 292,
                   wBrakeTorque = 300, wLateral = 304, wLongitudinal = 308,
                   wLongitudinal2 = 332, wSlipSpeed = 356, wContactPoint = 160;
constexpr uint32_t Wheel(uint32_t w, uint32_t field) {
  return kWheels + kWheelSize * w + field;
}
}  // namespace vo

template <typename T>
T Raw(const void* base, uint32_t offset) {
  T v;
  std::memcpy(&v, static_cast<const uint8_t*>(base) + offset, sizeof(T));
  return v;
}

double Wrap(double angle) {
  angle = std::remainder(angle, 2.0 * std::numbers::pi);
  return angle <= -std::numbers::pi ? angle + 2.0 * std::numbers::pi : angle;
}

double StepSeconds() {
  return double(guest::LoadFloat(kStepSeconds));
}

// --- The options ---

std::vector<std::string> Split(const std::string& text, char by) {
  std::vector<std::string> out;
  size_t start = 0;
  while (start <= text.size()) {
    const size_t end = text.find(by, start);
    const std::string part = text.substr(start, end == std::string::npos ? std::string::npos
                                                                          : end - start);
    if (!part.empty()) {
      out.push_back(part);
    }
    if (end == std::string::npos) {
      break;
    }
    start = end + 1;
  }
  return out;
}

struct Options {
  bool vehicle = false, function = false, world = false, audit = false;
  uint64_t first = 120, every = 90, count = 0;  // count 0: no limit
  std::vector<int> ks;
  std::vector<double> rates;
  std::vector<std::string> sets;
  bool game_order = false;
  bool all_racers = false;
};

Options ParseOptions() {
  Options o;
  for (const std::string& part : Split(ITC_FLAG(step_harness), ',')) {
    if (part == "vehicle") {
      o.vehicle = true;
    } else if (part == "function") {
      o.function = true;
    } else if (part == "world") {
      o.world = true;
    } else if (part == "audit") {
      o.audit = true;
    } else if (part == "all") {
      o.vehicle = o.function = o.world = true;
    } else {
      ITC_LOG_WARN("step harness: unknown part '{}'", part);
    }
  }
  const std::vector<std::string> ticks = Split(ITC_FLAG(step_harness_ticks), ':');
  if (ticks.size() >= 1) o.first = std::stoull(ticks[0]);
  if (ticks.size() >= 2) o.every = std::max<uint64_t>(1, std::stoull(ticks[1]));
  if (ticks.size() >= 3) o.count = std::stoull(ticks[2]);
  for (const std::string& k : Split(ITC_FLAG(step_harness_k), ',')) {
    o.ks.push_back(std::max(1, std::stoi(k)));
  }
  for (const std::string& r : Split(ITC_FLAG(step_harness_steps), ',')) {
    o.rates.push_back(std::stod(r));
  }
  o.sets = Split(ITC_FLAG(step_harness_sets), ',');
  o.game_order = ITC_FLAG(step_harness_order) == "game";
  o.all_racers = ITC_FLAG(step_harness_racers) == "all";
  return o;
}

// --- The state: regions copied raw ---

struct Region {
  std::string name;
  uint32_t address = 0;
  uint32_t size = 0;
  uint8_t* host = nullptr;
  void* object = nullptr;  // a handle's object (checked at restore), else null
  uint32_t object_size = 0;
};

std::vector<Region> g_regions;

const Region* FindRegion(uint32_t address) {
  for (const Region& r : g_regions) {
    if (r.address == address) {
      return &r;
    }
  }
  return nullptr;
}

// `size` 0: the rest of the handle's object from `address`.
bool AddRegion(const std::string& name, uint32_t address, uint32_t size) {
  if (address == 0) {
    return false;
  }
  if (const Region* r = FindRegion(address); r && (size == 0 || r->size == size)) {
    return true;
  }
  Region r;
  r.name = name;
  r.address = address;
  if (memory::IsHandle(address)) {
    memory::HandleInfo info;
    if (!memory::DescribeHandle(address, &info)) {
      ITC_LOG_WARN("step harness: region {} 0x{:08X}: no live handle", name, address);
      return false;
    }
    if (size == 0) {
      size = info.size - info.offset;
    }
    if (info.offset + uint64_t(size) > info.size) {
      ITC_LOG_WARN("step harness: region {} 0x{:08X} +{} past its object ({} bytes)", name,
                   address, size, info.size);
      return false;
    }
    r.host = static_cast<uint8_t*>(info.object) + info.offset;
    r.object = info.object;
    r.object_size = info.size;
  } else {
    if (size == 0) {
      ITC_LOG_WARN("step harness: region {} 0x{:08X}: no size", name, address);
      return false;
    }
    r.host = guest::PlainRange(address, size);
    if (!r.host) {
      ITC_LOG_WARN("step harness: region {} 0x{:08X} +{} not plain memory", name, address,
                   size);
      return false;
    }
  }
  r.size = size;
  g_regions.push_back(r);
  return true;
}

struct Snapshot {
  std::vector<std::vector<uint8_t>> bytes;
  std::unordered_map<const VehicleData*, cp::DeltaStepState> states;
  double world_share = 1.0;
  std::shared_ptr<const cp::CollisionWorldWindow> pairs_window;  // delta time's pairs
};

void Take(Snapshot& s) {
  s.bytes.resize(g_regions.size());
  for (size_t i = 0; i < g_regions.size(); i++) {
    s.bytes[i].assign(g_regions[i].host, g_regions[i].host + g_regions[i].size);
  }
  s.states = cp::DeltaStepStates();
  s.world_share = cp::g_world_share;
  s.pairs_window = cp::CollisionWorldSaveWindow();
}

bool g_moved = false;  // a region's object moved: the run is abandoned

bool Restore(const Snapshot& s) {
  for (size_t i = 0; i < g_regions.size(); i++) {
    const Region& r = g_regions[i];
    if (r.object) {
      memory::HandleInfo info;
      if (!memory::DescribeHandle(r.address, &info) ||
          static_cast<uint8_t*>(info.object) + info.offset != r.host ||
          info.size != r.object_size) {
        ITC_LOG_WARN("step harness: self region {} moved", r.name);
        g_moved = true;
        return false;
      }
    }
    std::memcpy(r.host, s.bytes[i].data(), r.size);
  }
  cp::DeltaStepStates() = s.states;
  cp::g_world_share = s.world_share;
  vehicle::VehicleClearInputEdges();
  track_collision::TrackCollisionClearTickContacts();
  if (s.pairs_window) {
    cp::CollisionWorldRestoreWindow(*s.pairs_window);  // after the clear's reset
  }
  return true;
}

uint64_t HashRegions() {
  uint64_t hash = g_regions.size();
  for (const Region& r : g_regions) {
    hash = base::Hash64(r.host, r.size, hash);
  }
  return hash;
}

// --- The racers ---

struct Racer {
  uint32_t index = 0;
  uint32_t vehicle = 0;
  VehicleData* h = nullptr;
  uint32_t body = 0;
  uint32_t input = 0;
  int input_region = -1;
  bool player = false;
  bool contact = false;  // set per comparison: a collision flag in the REF run
};

std::vector<Racer> g_racers;
const StepHarnessCalls* g_calls = nullptr;
Options g_options;
Snapshot g_s0;
uint64_t g_tick = 0;

uint32_t U32(const VehicleData* h, uint32_t offset) {
  return Raw<uint32_t>(h, offset);
}
double F(const VehicleData* h, uint32_t offset) {
  return double(Raw<float>(h, offset));
}

std::string Tag(const Racer& r) {
  return std::format("v{}{}", r.index, r.player ? "*" : "");
}
std::string TagContact(const Racer& r) {
  return Tag(r) + (r.contact ? "/contact" : "/free");
}

// The racers in the manager's order (ForEachRacerVehicle's walk). False with
// the reason logged when one can't be harnessed.
bool FindRacers() {
  g_racers.clear();
  const uint32_t manager = guest::LoadU32(kRacersManager);
  const uint32_t vehicles = schema::VehicleGlobals::vehicles();
  if (manager == 0 || vehicles == 0) {
    ITC_LOG_INFO("step harness: skip no racers");
    return false;
  }
  const uint32_t count = guest::LoadU32(manager + kManagerRacerCount);
  if (count == 0 || count > kVehicleCount) {
    ITC_LOG_INFO("step harness: skip racer count {}", count);
    return false;
  }
  const uint32_t followed = track_zones::RacersVehicle(0);
  for (uint32_t i = 0; i < count; i++) {
    const uint32_t entry = guest::LoadU32(manager + kManagerRacers + 4 * i);
    if (entry == 0) {
      ITC_LOG_INFO("step harness: skip racer {} without an entry", i);
      return false;
    }
    Racer r;
    r.index = guest::LoadU32(entry + kEntryVehicleIndex);
    if (r.index >= kVehicleCount) {
      ITC_LOG_INFO("step harness: skip racer {} vehicle index {}", i, r.index);
      return false;
    }
    r.vehicle = vehicles + kVehicleStride * r.index;
    r.h = cp::HVehicle(r.vehicle);
    r.body = U32(r.h, vo::kBody);
    if (r.body == 0 || U32(r.h, vo::kCollisionObject) == 0) {
      ITC_LOG_INFO("step harness: skip v{} without a body or collision object", r.index);
      return false;
    }
    r.input = guest::LoadU32(kInputRecords + 4 * r.index);
    if (r.input == 0) {
      ITC_LOG_INFO("step harness: skip v{} without an input record", r.index);
      return false;
    }
    r.player = r.vehicle == followed;
    g_racers.push_back(r);
  }
  return true;
}

// The regions (docs/archived_docs/delta-time.md, "The step harness"; the design's 2.1).
bool BuildRegions() {
  g_regions.clear();
  const uint32_t vehicles = schema::VehicleGlobals::vehicles();
  bool ok = AddRegion("vehicles", vehicles, kVehicleCount * kVehicleStride);
  for (uint32_t i = 0; i < kVehicleCount; i++) {
    const VehicleData* h = cp::HVehicle(vehicles + kVehicleStride * i);
    const uint32_t body = U32(h, vo::kBody);
    if (body != 0) {
      ok &= AddRegion(std::format("body v{}", i), body,
                      memory::IsHandle(body) ? 0 : uint32_t(sizeof(schema::RigidBodyData)));
    }
    const uint32_t box = U32(h, vo::kBox);
    if (box != 0) {
      ok &= AddRegion(std::format("box v{}", i), box, 0);
    }
  }
  const uint32_t world = guest::LoadU32(kWorldPointer);
  if (world == 0) {
    ITC_LOG_INFO("step harness: skip no collision world");
    return false;
  }
  const schema::CollisionWorld w(world);
  ok &= AddRegion("world", world, schema::CollisionWorld::kSize);
  const uint32_t block = w.objects_bits() - 16;
  ok &= AddRegion("objects", block, schema::CollisionObjectBlock::kSize);
  ok &= AddRegion("pairs", w.pairs_bits(), w.pair_capacity() * 32);
  ok &= AddRegion("contacts", w.contacts_bits(), w.contact_capacity() * 80);
  ok &= AddRegion("hits", w.hits_bits(), w.query_count() * 2 * 80);
  // The active objects' boxes (their shape records' template, previous and
  // current, words +0, +4 and +8 at the object's +32, in the guest's order
  // inside the host block).
  const Region* objects = FindRegion(block);
  if (objects) {
    uint32_t object = w.active_bits();
    for (int n = 0; object != 0 && n < 64; n++) {
      const uint32_t at = object - block;
      if (at + 320 > objects->size) {
        ITC_LOG_WARN("step harness: active object 0x{:08X} outside the block", object);
        return false;
      }
      for (uint32_t k = 0; k < 3; k++) {
        const uint32_t box = __builtin_bswap32(Raw<uint32_t>(objects->host, at + 32 + 4 * k));
        if (box != 0) {
          ok &= AddRegion(std::format("box of 0x{:08X} +{}", object, 4 * k), box, 0);
        }
      }
      object = schema::CollisionWorldObject(object).next_bits();
    }
  }
  ok &= AddRegion("input records", kInputRecords, 4 * kVehicleCount);
  for (uint32_t i = 0; i < kVehicleCount; i++) {
    const uint32_t input = guest::LoadU32(kInputRecords + 4 * i);
    if (input != 0) {
      ok &= AddRegion(std::format("input v{}", i), input, kCarInputSize);
    }
  }
  ok &= AddRegion("pair clock", kPairClock, 8);
  ok &= AddRegion("linked tried", kLinkedTried, 14);
  ok &= AddRegion("slip latch", kSlipLatch, 8);
  for (Racer& r : g_racers) {
    for (size_t i = 0; i < g_regions.size(); i++) {
      if (g_regions[i].address == r.input) {
        r.input_region = int(i);
      }
    }
  }
  if (!ok) {
    ITC_LOG_INFO("step harness: skip a region couldn't be taken");
  }
  return ok;
}

// --- The vehicle comparison's quantities ---

enum class Kind { kPos, kVel, kRpm, kAngle, kInt, kFloat, kHidden, kDist, kOri, kYaw };

struct Quantity {
  std::string name;
  Kind kind;
  double floor;  // kFloat's
  bool key;      // logged for every racer, summarized
  std::function<double(const Racer&)> get;
  bool world = false;  // the collision world's, the same for every racer
};

std::vector<Quantity> g_quantities;

vector_library::Vector BodyVec(const Racer& r, uint32_t at) {
  return cp::LoadBodyVector(r.body, at);
}

double Heading(const VehicleData* h) {
  return std::atan2(-F(h, vo::kRow0 + 0), -F(h, vo::kRow0 + 8));
}

void BuildQuantities() {
  if (!g_quantities.empty()) {
    return;
  }
  auto q = [](std::string name, Kind kind, double floor, bool key,
              std::function<double(const Racer&)> get) {
    g_quantities.push_back({std::move(name), kind, floor, key, std::move(get)});
  };
  auto field = [&](std::string name, Kind kind, double floor, bool key, uint32_t offset) {
    q(std::move(name), kind, floor, key, [offset](const Racer& r) { return F(r.h, offset); });
  };
  auto word = [&](std::string name, bool key, uint32_t offset, int bytes, bool is_signed) {
    q(std::move(name), Kind::kInt, 0.0, key, [=](const Racer& r) -> double {
      if (bytes == 1) return double(Raw<uint8_t>(r.h, offset));
      if (bytes == 2) return double(Raw<uint16_t>(r.h, offset));
      return is_signed ? double(Raw<int32_t>(r.h, offset)) : double(Raw<uint32_t>(r.h, offset));
    });
  };
  const uint32_t pos = cp::kBodyMatrix + 48;
  q("pos.x", Kind::kPos, 0, false, [=](const Racer& r) { return double(BodyVec(r, pos).x); });
  q("pos.y", Kind::kPos, 0, false, [=](const Racer& r) { return double(BodyVec(r, pos).y); });
  q("pos.z", Kind::kPos, 0, false, [=](const Racer& r) { return double(BodyVec(r, pos).z); });
  q("dist", Kind::kDist, 0, true, [](const Racer&) { return 0.0; });
  const uint32_t vel = cp::kBodyVelocity;
  q("vel.x", Kind::kVel, 0, false, [=](const Racer& r) { return double(BodyVec(r, vel).x); });
  q("vel.y", Kind::kVel, 0, false, [=](const Racer& r) { return double(BodyVec(r, vel).y); });
  q("vel.z", Kind::kVel, 0, false, [=](const Racer& r) { return double(BodyVec(r, vel).z); });
  q("vel.len", Kind::kVel, 0, true, [=](const Racer& r) {
    const auto v = BodyVec(r, vel);
    return std::sqrt(double(v.x) * v.x + double(v.y) * v.y + double(v.z) * v.z);
  });
  const uint32_t av = cp::kBodyAngularVelocity;
  q("angvel.x", Kind::kFloat, 0.1, false, [=](const Racer& r) { return double(BodyVec(r, av).x); });
  q("angvel.y", Kind::kFloat, 0.1, true, [=](const Racer& r) { return double(BodyVec(r, av).y); });
  q("angvel.z", Kind::kFloat, 0.1, false, [=](const Racer& r) { return double(BodyVec(r, av).z); });
  const uint32_t ori = cp::kBodyOrientation;
  q("q.x", Kind::kHidden, 0, false, [=](const Racer& r) { return double(BodyVec(r, ori).x); });
  q("q.y", Kind::kHidden, 0, false, [=](const Racer& r) { return double(BodyVec(r, ori).y); });
  q("q.z", Kind::kHidden, 0, false, [=](const Racer& r) { return double(BodyVec(r, ori).z); });
  q("q.w", Kind::kHidden, 0, false, [=](const Racer& r) { return double(BodyVec(r, ori).w); });
  q("ori.angle", Kind::kOri, 0, true, [](const Racer&) { return 0.0; });
  q("heading", Kind::kAngle, 0, true, [](const Racer& r) { return Heading(r.h); });
  q("pitch", Kind::kAngle, 0, false, [](const Racer& r) {
    return std::asin(std::clamp(-F(r.h, vo::kRow0 + 4), -1.0, 1.0));
  });
  q("roll", Kind::kAngle, 0, false, [](const Racer& r) {
    return std::atan2(F(r.h, vo::kRow2 + 4), F(r.h, vo::kRow1 + 4));
  });
  q("yaw.mean", Kind::kYaw, 0.01, true, [](const Racer&) { return 0.0; });
  field("steering_input", Kind::kFloat, 0.01, false, vo::kSteeringInput);
  field("steering", Kind::kFloat, 0.01, true, vo::kSteering);
  field("front_right_angle", Kind::kAngle, 0, false, vo::kFrontRight);
  field("front_left_angle", Kind::kAngle, 0, false, vo::kFrontLeft);
  field("steering_smoothed", Kind::kFloat, 0.01, false, vo::kSmoothed);
  for (uint32_t w = 0; w < 4; w++) {
    const std::string p = std::format("w{}.", w);
    field(p + "spin", Kind::kFloat, 1.0, false, vo::Wheel(w, vo::wSpin));
    field(p + "travel", Kind::kFloat, 0.01, false, vo::Wheel(w, vo::wTravel));
    field(p + "slip_long", Kind::kFloat, 0.01, false, vo::Wheel(w, vo::wSlipLong));
    field(p + "slip_side", Kind::kFloat, 0.01, false, vo::Wheel(w, vo::wSlipSide));
    field(p + "slip_angle", Kind::kAngle, 0, false, vo::Wheel(w, vo::wSlipAngle));
    field(p + "load", Kind::kFloat, 100.0, false, vo::Wheel(w, vo::wLoad));
    word(p + "on_ground", false, vo::Wheel(w, vo::wOnGround), 1, false);
    field(p + "angle", Kind::kAngle, 0, false, vo::Wheel(w, vo::wAngle));
    field(p + "tire_wear", Kind::kFloat, 0.001, false, vo::Wheel(w, vo::wTireWear));
  }
  field("rpm", Kind::kRpm, 0, true, vo::kRpm);
  field("unknown_2224", Kind::kRpm, 0, false, vo::k2224);
  word("gear", true, vo::kGear, 4, true);
  field("clutch", Kind::kFloat, 0.01, false, vo::kClutch);
  field("shift_timer", Kind::kFloat, 0.01, false, vo::kShiftTimer);
  field("cvt_ratio", Kind::kFloat, 0.01, false, vo::kCvt);
  field("boost", Kind::kFloat, 0.01, true, vo::kBoost);
  field("blow_off", Kind::kFloat, 0.01, false, vo::kBlowOff);
  field("nitrous_value", Kind::kFloat, 0.01, false, vo::kNitrousValue);
  word("nitrous_on", false, vo::kNitrousOn, 1, false);
  word("traction_counter", false, vo::kTractionCounter, 4, false);
  q("traction", Kind::kFloat, 0.1, false, [](const Racer& r) {
    const auto& states = cp::DeltaStepStates();
    const auto it = states.find(r.h);
    return it == states.end() ? 0.0 : double(it->second.traction);
  });
  field("throttle", Kind::kFloat, 0.01, false, vo::kThrottle);
  field("throttle_used", Kind::kFloat, 0.01, true, vo::kThrottleUsed);
  field("rev_limiter", Kind::kFloat, 0.01, false, vo::kRevLimiter);
  field("engine_torque", Kind::kFloat, 10.0, false, vo::kEngineTorque);
  field("speed", Kind::kVel, 0, true, vo::kSpeed);
  field("speed_squared", Kind::kFloat, 1.0, false, vo::kSpeedSquared);
  word("at_rest", true, vo::kAtRest, 1, false);
  word("tipped", false, vo::kTipped, 1, false);
  word("wheels_on_ground", false, vo::kWheelsOnGround, 4, false);
  field("brake_efficiency", Kind::kFloat, 0.001, false, vo::kBrakeEfficiency);
  field("oil_factor", Kind::kFloat, 0.001, false, vo::kOil);
  word("collision_flags", true, vo::kCollisionFlags, 4, false);
  field("status.unknown_76", Kind::kFloat, 0.1, false, vo::k76);
  word("status.unknown_80", false, vo::kStatus80, 4, false);
  word("route_section", false, vo::kRouteSection, 2, false);
  word("route_slice", false, vo::kRouteSlice, 2, false);
  q("pair_clock", Kind::kFloat, 0.01, false,
    [](const Racer&) { return double(guest::LoadFloat(kPairClock)); });
  q("contacts_used", Kind::kInt, 0, false, [](const Racer&) {
    return double(schema::CollisionWorld(guest::LoadU32(kWorldPointer)).contacts_used());
  });
  g_quantities[g_quantities.size() - 2].world = true;
  g_quantities[g_quantities.size() - 1].world = true;
}

size_t QuantityIndex(const char* name) {
  for (size_t i = 0; i < g_quantities.size(); i++) {
    if (g_quantities[i].name == name) {
      return i;
    }
  }
  return 0;
}

using Values = std::vector<double>;

Values Record(const Racer& r, double yaw_mean) {
  Values v(g_quantities.size());
  for (size_t i = 0; i < g_quantities.size(); i++) {
    v[i] = g_quantities[i].kind == Kind::kYaw ? yaw_mean : g_quantities[i].get(r);
  }
  return v;
}

struct Measure {
  double diff = 0.0;  // signed (kDist, kOri: the magnitude)
  double rel = 0.0;
  double ref = 0.0, cand = 0.0;
  double floor = 0.0;  // the absolute floor growth verdicts use
};

Measure Compare(size_t qi, const Values& ref, const Values& cand, const Values& s0) {
  const Quantity& q = g_quantities[qi];
  Measure m;
  m.ref = ref[qi];
  m.cand = cand[qi];
  const size_t px = QuantityIndex("pos.x");
  auto moved = [&] {
    double d2 = 0.0;
    for (size_t k = 0; k < 3; k++) {
      d2 += (ref[px + k] - s0[px + k]) * (ref[px + k] - s0[px + k]);
    }
    return std::max(std::sqrt(d2), 0.01);
  };
  switch (q.kind) {
    case Kind::kDist: {
      double d2 = 0.0;
      for (size_t k = 0; k < 3; k++) {
        d2 += (cand[px + k] - ref[px + k]) * (cand[px + k] - ref[px + k]);
      }
      m.diff = std::sqrt(d2);
      m.rel = m.diff / moved();
      m.floor = 0.01;
      return m;
    }
    case Kind::kOri: {
      // The rotation between them: conj(q_ref) x q_cand's angle, from its
      // vector part and w (acos of a dot product loses ~1e-3 rad to float
      // quaternions' rounding).
      const size_t qx = QuantityIndex("q.x");
      if (std::equal(&ref[qx], &ref[qx] + 4, &cand[qx])) {
        m.floor = 0.01;
        return m;  // (fused multiply-adds leave ~1e-17 from equal ones)
      }
      const double ax = -ref[qx], ay = -ref[qx + 1], az = -ref[qx + 2], aw = ref[qx + 3];
      const double bx = cand[qx], by = cand[qx + 1], bz = cand[qx + 2], bw = cand[qx + 3];
      const double x = aw * bx + ax * bw + ay * bz - az * by;
      const double y = aw * by - ax * bz + ay * bw + az * bx;
      const double z = aw * bz + ax * by - ay * bx + az * bw;
      const double w = aw * bw - ax * bx - ay * by - az * bz;
      m.diff = 2.0 * std::atan2(std::sqrt(x * x + y * y + z * z), std::fabs(w));
      m.rel = m.diff / std::numbers::pi;
      m.floor = 0.01;
      return m;
    }
    case Kind::kAngle:
      m.diff = Wrap(m.cand - m.ref);
      m.rel = std::fabs(m.diff) / std::numbers::pi;
      m.floor = 0.01;
      return m;
    case Kind::kInt:
      m.diff = m.cand - m.ref;
      m.rel = m.diff != 0.0 ? 1.0 : 0.0;
      m.floor = 0.5;
      return m;
    case Kind::kPos:
      m.diff = m.cand - m.ref;
      m.rel = std::fabs(m.diff) / moved();
      m.floor = 0.01;
      return m;
    case Kind::kVel:
      m.floor = 0.1;
      break;
    case Kind::kRpm:
      m.floor = 10.0;
      break;
    default:
      m.floor = q.floor;
      break;
  }
  m.diff = m.cand - m.ref;
  m.rel = std::fabs(m.diff) / std::max(std::fabs(m.ref), m.floor);
  if (std::isnan(m.ref) != std::isnan(m.cand)) {
    m.rel = INFINITY;
  }
  return m;
}

// --- The summaries (cumulative over the race) ---

struct Summary {
  uint64_t n = 0;
  double max_abs = 0.0, max_rel = 0.0;
  std::string worst;
  uint64_t tick = 0;
};
std::map<std::string, Summary> g_summaries;

void Summarize(const std::string& kind, const std::string& quantity, const std::string& step,
               const Measure& m, const std::string& racer) {
  Summary& s = g_summaries[kind + " " + quantity + " step " + step];
  s.n++;
  if (std::fabs(m.diff) > s.max_abs) {
    s.max_abs = std::fabs(m.diff);
  }
  if (m.rel > s.max_rel) {
    s.max_rel = m.rel;
    s.worst = racer;
    s.tick = g_tick;
  }
}

void LogSummaries() {
  for (const auto& [key, s] : g_summaries) {
    if (s.max_abs == 0.0 && s.max_rel == 0.0) {
      continue;  // nothing differed so far
    }
    ITC_LOG_INFO("step harness: summary {} n {} max_abs {:.9g} max_rel {:.9g} worst {} tick {}",
                 key, s.n, s.max_abs, s.max_rel, s.worst, s.tick);
  }
}

// --- The vehicle comparison's runs ---

enum class Schedule { kRef, kIdent, kDelta, kUneven };

struct RunOut {
  std::vector<Values> values;      // by racer
  std::vector<uint32_t> flags_or;  // the collision flags over its ticks
  uint64_t hash = 0;
  bool ok = true;
};

void WriteInputs(int tick, const std::string& set) {
  for (const Racer& r : g_racers) {
    if (r.input_region < 0) {
      continue;
    }
    const schema::CarInput in(r.input);
    if (tick > 0) {
      std::memcpy(g_regions[r.input_region].host, g_s0.bytes[r.input_region].data(),
                  kCarInputSize);
      in.set_flags(in.flags() & ~kEdges);
    }
    if (!r.player || set == "held") {
      continue;
    }
    // The player's record: analog flags (the automatic gearbox's 0x2000
    // kept as the record had it), the rate bytes as they were.
    const schema::CarInput s0(r.input);
    in.set_flags(in.flags() & 0x2000u);
    in.set_kind(set == "left_ai" ? 2 : 0);
    in.set_handbrake(0);
    if (set == "left" || set == "left_ai") {
      in.set_steering(uint16_t(int16_t(-32767)));
      in.set_throttle(32767);
      in.set_brake(0);
    } else if (set == "brake") {
      in.set_steering(0);
      in.set_throttle(0);
      in.set_brake(32767);
    } else if (set == "throttle") {
      in.set_steering(0);
      in.set_throttle(32767);
      in.set_brake(0);
    }
  }
}

std::vector<std::vector<double>> StepsByTick(Schedule s, double rate, int k) {
  std::vector<std::vector<double>> out(static_cast<size_t>(k));
  const double tick = 1.0 / 30.0;
  if (s == Schedule::kDelta) {
    const double span = k * tick;
    const long n = std::max(1L, std::lround(span * rate));
    double h = span / double(n);
    if (std::fabs(h - StepSeconds()) < 1e-9) {
      h = StepSeconds();  // the fixed step's float, as C0's
    }
    for (long j = 0; j < n; j++) {
      int t = int(std::floor(double(j) * double(k) / double(n) + 1e-9));
      out[size_t(std::clamp(t, 0, k - 1))].push_back(h);
    }
  } else if (s == Schedule::kUneven) {
    const double step = 1.0 / 144.0;
    for (int t = 0; t < k; t++) {
      double left = tick;
      while (left > step + 1e-12) {
        out[size_t(t)].push_back(step);
        left -= step;
      }
      if (left > 1e-9) {
        out[size_t(t)].push_back(left);
      }
    }
  }
  return out;
}

RunOut Run(Schedule s, double rate, int k, const std::string& set, bool game_order,
           const std::string& label) {
  RunOut out;
  if (!Restore(g_s0)) {
    out.ok = false;
    return out;
  }
  const StepHarnessCalls& c = *g_calls;
  const double step = StepSeconds();
  const size_t n = g_racers.size();
  std::vector<double> heading(n), turned(n, 0.0);
  for (size_t i = 0; i < n; i++) {
    heading[i] = Heading(g_racers[i].h);
  }
  out.flags_or.assign(n, 0);
  const auto steps = StepsByTick(s, rate, k);
  auto one_step = [&](double dt) {
    c.vehicles_sim_step(dt);
    c.world_step(dt);
    c.refresh();
  };
  auto end_tick = [&] {
    c.vehicles_status();
    track_collision::TrackCollisionFlags();
  };
  for (int t = 0; t < k; t++) {
    WriteInputs(t, set);
    switch (s) {
      case Schedule::kRef:
        c.vehicles_tick();
        c.world_tick();
        c.refresh();
        break;
      case Schedule::kIdent:
        c.vehicles_snapshot();
        c.vehicles_sim_step(step);
        c.vehicles_sim_step(step);
        c.vehicles_status();
        c.world_tick();
        c.refresh();
        break;
      default: {
        c.vehicles_snapshot();
        bool ended = false;
        for (const double dt : steps[size_t(t)]) {
          one_step(dt);
          if (game_order && !ended) {
            end_tick();
            ended = true;
          }
        }
        if (!ended) {
          end_tick();
        }
        break;
      }
    }
    for (size_t i = 0; i < n; i++) {
      const Racer& r = g_racers[i];
      out.flags_or[i] |= U32(r.h, vo::kCollisionFlags);
      const double now = Heading(r.h);
      turned[i] += Wrap(now - heading[i]);
      heading[i] = now;
      if (ITC_FLAG(step_harness_trace) && r.player) {
        const auto p = BodyVec(r, cp::kBodyMatrix + 48);
        ITC_LOG_INFO(
            "step harness: {} trace {} t {} pos {:.9g} {:.9g} {:.9g} heading {:.9g} speed "
            "{:.9g} rpm {:.9g} steering {:.9g} flags {}",
            label, Tag(r), t + 1, p.x, p.y, p.z, now, F(r.h, vo::kSpeed), F(r.h, vo::kRpm),
            F(r.h, vo::kSteering), U32(r.h, vo::kCollisionFlags));
      }
    }
  }
  const double span = k / 30.0;
  out.values.resize(n);
  for (size_t i = 0; i < n; i++) {
    out.values[i] = Record(g_racers[i], turned[i] / span);
  }
  out.hash = HashRegions();
  return out;
}

std::string StepLabel(double h) {
  return std::format("{:.9g}", h);
}

// Logs cand against ref; returns whether anything differed. `all_lines`:
// every differing quantity of every racer (else the key ones and the
// player's).
bool LogComparison(const std::string& kind, const std::string& step, const RunOut& ref,
                   const RunOut& cand, const std::vector<Values>& s0, bool all_lines,
                   double suspect_rel, const char* suspect_reason, bool free_only) {
  bool any = false;
  for (size_t i = 0; i < g_racers.size(); i++) {
    const Racer& r = g_racers[i];
    for (size_t qi = 0; qi < g_quantities.size(); qi++) {
      const Quantity& q = g_quantities[qi];
      if (q.kind == Kind::kHidden) {
        continue;
      }
      const Measure m = Compare(qi, ref.values[i], cand.values[i], s0[i]);
      if (q.key) {
        Summarize(kind, q.name, step, m, Tag(r));
      }
      if (m.diff == 0.0 && m.rel == 0.0) {
        continue;
      }
      any = true;
      if (all_lines || q.key || r.player) {
        ITC_LOG_INFO("step harness: {} {} {} step {} ref {:.9g} cand {:.9g} diff {:.9g} rel {:.9g}",
                     kind, q.name, TagContact(r), step, m.ref, m.cand, m.diff, m.rel);
      }
      if (suspect_reason && m.rel > suspect_rel && (!free_only || (!r.contact && !q.world))) {
        const bool at_rest_coupling = kind.ends_with("/C0") && q.name == "at_rest";
        ITC_LOG_INFO("step harness: suspect {} {} {} step {} {}{}", kind, q.name, TagContact(r),
                     step, suspect_reason,
                     at_rest_coupling ? " (expected for slow cars: UpdateAtRest's strength / "
                                        "(dt x 30) against a 1/30 world)"
                                      : "");
      }
    }
  }
  return any;
}

void VehicleBlock(int k, const std::string& set) {
  const std::string base = std::format("vehicle/K{}/{}", k, set);
  ITC_LOG_INFO("step harness: begin tick {} racers {} player {} k {} set {}", g_tick,
               g_racers.size(),
               [] {
                 for (const Racer& r : g_racers) {
                   if (r.player) return std::format("v{}", r.index);
                 }
                 return std::string("none");
               }(),
               k, set);
  std::vector<Values> s0(g_racers.size());
  for (size_t i = 0; i < g_racers.size(); i++) {
    s0[i] = Record(g_racers[i], 0.0);
  }
  const RunOut ref = Run(Schedule::kRef, 0, k, set, false, base + "/REF");
  const RunOut ref2 = Run(Schedule::kRef, 0, k, set, false, base + "/REF2");
  if (!ref.ok || !ref2.ok) {
    return;
  }
  if (ref.hash != ref2.hash || ref.values != ref2.values) {
    ITC_LOG_INFO("step harness: self determinism FAIL {} (hash {:016x} against {:016x})", base,
                 ref.hash, ref2.hash);
    return;
  }
  ITC_LOG_INFO("step harness: self determinism ok {}", base);
  for (size_t i = 0; i < g_racers.size(); i++) {
    g_racers[i].contact = ref.flags_or[i] != 0;
  }
  const std::string fixed = StepLabel(StepSeconds());
  const RunOut c0 = Run(Schedule::kIdent, 0, k, set, false, base + "/C0");
  if (!c0.ok) {
    return;
  }
  // Over more than a tick an ulp's difference grows with the racers' own
  // sensitivity: there only a clear departure is a suspect.
  LogComparison(base + "/C0", fixed, ref, c0, s0, true, k == 1 ? 1e-6 : 1e-2,
                "C0 differs from REF (a conversion at scale 1)", false);
  const std::string delta = base + (g_options.game_order ? "/delta_game" : "/delta");
  std::map<double, RunOut> runs;  // by rate
  std::map<double, double> steps;
  for (const double rate : g_options.rates) {
    const auto schedule = StepsByTick(Schedule::kDelta, rate, k);
    const double h = schedule.empty() || schedule[0].empty() ? 0.0 : schedule[0][0];
    steps[rate] = h;
    RunOut run = Run(Schedule::kDelta, rate, k, set, g_options.game_order,
                     delta + "/" + StepLabel(h));
    if (!run.ok) {
      return;
    }
    LogComparison(delta, StepLabel(h), ref, run, s0, false, 0, nullptr, false);
    runs[rate] = std::move(run);
  }
  // C(1/60) against C0: only the schedule differs (the world, the refresh
  // and the kept contacts every step); free racers must match exactly.
  // (Game order moves the status and the flags to the first step: no rule.)
  if (const auto it = runs.find(60.0); it != runs.end()) {
    LogComparison(delta + "_vs_C0", fixed, c0, it->second, s0, false, 0.0,
                  g_options.game_order
                      ? nullptr
                      : "C(1/60) differs from C0 for a free racer (the schedule alone)",
                  true);
  }
  if (ITC_FLAG(step_harness_uneven)) {
    const RunOut run = Run(Schedule::kUneven, 0, k, set, g_options.game_order, base + "/uneven");
    if (run.ok) {
      LogComparison(base + "/uneven", "1/144+", ref, run, s0, false, 0, nullptr, false);
    }
  }
  // The growth lines: d(h) = C(h) - REF over the rates; e(h) = C(h) -
  // C(h/2); d0 = 2 d(1/240) - d(1/120) (Richardson).
  auto d_of = [&](double rate, size_t i, size_t qi) -> std::pair<bool, Measure> {
    const auto it = runs.find(rate);
    if (it == runs.end()) return {false, {}};
    return {true, Compare(qi, ref.values[i], it->second.values[i], s0[i])};
  };
  auto between = [&](double a, double b, size_t i, size_t qi) -> std::pair<bool, double> {
    const auto ia = runs.find(a), ib = runs.find(b);
    if (ia == runs.end() || ib == runs.end()) return {false, 0.0};
    return {true, std::fabs(Compare(qi, ia->second.values[i], ib->second.values[i], s0[i]).diff)};
  };
  for (size_t i = 0; i < g_racers.size(); i++) {
    const Racer& r = g_racers[i];
    for (size_t qi = 0; qi < g_quantities.size(); qi++) {
      const Quantity& q = g_quantities[qi];
      if (q.kind == Kind::kHidden || !(q.key || r.player)) {
        continue;
      }
      std::string ds;
      bool any = false;
      double floor = 0.0;
      for (const double rate : g_options.rates) {
        const auto [has, m] = d_of(rate, i, qi);
        if (!has) continue;
        ds += std::format(" d{} {:.9g}", rate, m.diff);
        any |= m.diff != 0.0;
        floor = m.floor;
      }
      if (!any) {
        continue;
      }
      const auto [h60, d60] = d_of(60, i, qi);
      const auto [h120, d120] = d_of(120, i, qi);
      const auto [h240, d240] = d_of(240, i, qi);
      const auto [h1000, d1000] = d_of(1000, i, qi);
      std::string verdict = "ok";
      double conv = NAN, d0 = NAN;
      const auto [has_e480, e240] = between(240, 480, i, qi);
      const auto [has_e240, e120] = between(120, 240, i, qi);
      const auto [has_e120, e60] = between(60, 120, i, qi);
      if (has_e480 && has_e240) {
        conv = e240 > 0 ? e120 / e240 : (e120 > 0 ? INFINITY : 1.0);
      } else if (has_e240 && has_e120) {
        conv = e120 > 0 ? e60 / e120 : (e60 > 0 ? INFINITY : 1.0);
      }
      if (h120 && h240) {
        d0 = 2.0 * d240.diff - d120.diff;
      }
      if (h1000 && h120 && std::fabs(d1000.diff) > 2.0 * std::fabs(d120.diff) + floor) {
        verdict = "grows";
      } else if (!std::isnan(d0) && h60 && std::fabs(d0) > 2.0 * std::fabs(d60.diff) + floor) {
        verdict = "bias";
      } else if (!std::isnan(conv) && conv < 1.3 && e60 > floor) {
        verdict = "nonconv";
      }
      ITC_LOG_INFO("step harness: growth {} {} {}{} conv {:.9g} d0 {:.9g} verdict {}", delta,
                   q.name, TagContact(r), ds, conv, d0, verdict);
      if (verdict != "ok") {
        ITC_LOG_INFO("step harness: suspect {} {} {} step all {}", delta, q.name, TagContact(r),
                     verdict);
      }
    }
  }
}

// --- The function comparison ---

// VehiclePhysicsStep's callees in order (car_physics/vehicle_physics.cpp).
enum Slot {
  kBeginStep, kSync1, kProbe1, kSuspension, kTraction, kShift, kSteering, kAxes1,
  kSuspensionTorques, kLoads, kGrip, kSplit, kEngine, kTurbo, kAtRest,
  kAntiLock, kBrakeTorques, kTireForces, kAccumulate, kRolling, kDrivetrain,  // substeps
  kAero, kApplyForces, kSync2, kProbe2, kAxes2, kBrakeHeat, kBackfire, kTireWear,
  kTurnWheels, kUnflip, kSlotCount
};

// A replica of VehiclePhysicsStep that runs the callees before `stop` (a
// substep's callee: substep 0's before it). False where a callee refused
// (the lifted original runs: the comparison can't use that state).
bool Replica(VehicleData* h, double dt, uint32_t f, int stop,
             base::FunctionRef<void(uint32_t address)> original) {
  using namespace cp::ops;
  bool ok = true;
  double f1 = 0.0;
  if (stop <= kBeginStep) return ok;
  cp::VehicleBeginStep(h, dt);
  h->unknown_2456 = uint8_t(1);
  if (stop <= kSync1) return ok;
  cp::VehicleSyncFromBody(h, f - 368);
  if (stop <= kProbe1) return ok;
  cp::VehicleProbeGround(h, f - 304, &f1);
  if (stop <= kSuspension) return ok;
  cp::VehicleUpdateSuspension(h, f - 144, &f1);
  double travel = double(std::bit_cast<float>(0x447A0000u));  // 1000.0
  for (uint32_t w = 0; w < 4; w++) {
    const double wheel_travel = double(cp::HWheelOf(h, w)->travel);
    if (travel > wheel_travel) {
      travel = wheel_travel;
    }
  }
  Stfs(h->collision_object + 144, Fneg(travel));
  if (stop <= kTraction) return ok;
  cp::VehicleTractionControl(h, f);
  if (stop <= kShift) return ok;
  cp::VehicleShiftGears(h, f - 96);
  if (stop <= kSteering) return ok;
  const float smoothed_before = h->steering_smoothed;
  if (!cp::VehicleUpdateSteering(h, f - 160)) {
    ok = false;
    original(0x820B18B8);
    if (cp::DeltaStep()) {
      const double clamped = 2.0 * double(h->steering_smoothed) - double(smoothed_before);
      const double kept = cp::PerStep(0.5, cp::StepScale(h));
      h->steering_smoothed = float(double(smoothed_before) * kept + clamped * (1.0 - kept));
    }
  }
  if (stop <= kAxes1) return ok;
  cp::VehicleUpdateWheelAxes(h, f - 256);
  if (stop <= kSuspensionTorques) return ok;
  cp::VehicleSuspensionTorques(h, f - 256);
  if (stop <= kLoads) return ok;
  cp::VehicleWheelLoads(h);
  if (stop <= kGrip) return ok;
  cp::VehicleUpdateTireGrip(h);
  if (stop <= kSplit) return ok;
  if (!cp::VehicleUpdateTorqueSplit(h, f)) {
    ok = false;
    original(0x820B2100);
  }
  if (stop <= kEngine) return ok;
  cp::VehicleUpdateEngineTorque(h);
  if (stop <= kTurbo) return ok;
  cp::VehicleUpdateTurbo(h);
  if (stop <= kAtRest) return ok;
  cp::VehicleUpdateAtRest(h, f - 192);
  for (uint32_t w = 0; w < 4; w++) {
    cp::SetHBits(cp::HWheelOf(h, w)->force_integral, kZeroBits);
    cp::SetHBits(cp::HWheelOf(h, w)->force_integral_2, kZeroBits);
  }
  for (uint32_t w = 0; w < 4; w++) {
    cp::HWheelOf(h, w)->abs_count = uint32_t(0);
  }
  const schema::CarDataData* cd = cp::HCarData(h->car_data);
  cp::SetHBits(cp::HFrontAxleOf(h)->abs_threshold, cp::HBits(cd->abs_front));
  cp::SetHBits(cp::HRearAxleOf(h)->abs_threshold, cp::HBits(cd->abs_rear));
  for (uint32_t i = 0; i < h->substep_count; i++) {
    const bool last = i == 0 && stop <= kDrivetrain;  // P inside substep 0
    if (last && stop <= kAntiLock) return ok;
    cp::VehicleAntiLock(h);
    if (last && stop <= kBrakeTorques) return ok;
    cp::VehicleBrakeTorques(h);
    if (last && stop <= kTireForces) return ok;
    cp::VehicleUpdateTireForces(h, f - 272);
    if (last && stop <= kAccumulate) return ok;
    cp::VehicleAccumulateTireForces(h, f - 192);
    if (last && stop <= kRolling) return ok;
    cp::VehicleRollingResistance(h);
    if (last && stop <= kDrivetrain) return ok;
    cp::VehicleUpdateDrivetrain(h, f - 176);
  }
  if (stop <= kAero) return ok;
  cp::VehicleUpdateAero(h);
  if (stop <= kApplyForces) return ok;
  cp::VehicleApplyForces(h, f - 352);
  if (stop <= kSync2) return ok;
  cp::VehicleSyncFromBody(h, f - 368);
  if (stop <= kProbe2) return ok;
  cp::VehicleProbeGround(h, f - 304, &f1);
  if (stop <= kAxes2) return ok;
  cp::VehicleUpdateWheelAxes(h, f - 256);
  if (stop <= kBrakeHeat) return ok;
  cp::VehicleUpdateBrakeHeat(h);
  if (stop <= kBackfire) return ok;
  cp::VehicleUpdateBackfire(h, f);
  if (stop <= kTireWear) return ok;
  cp::VehicleUpdateTireWear(h, f - 112);
  if (stop <= kTurnWheels) return ok;
  cp::VehicleTurnWheels(h, f);
  if (stop <= kUnflip) return ok;
  uint32_t r3 = 0;
  cp::VehicleUnflip(h, f - 384, &r3);
  cp::SetHBits(h->throttle_used_previous, cp::HBits(h->throttle_used));
  h->unknown_2444 = uint8_t(0);
  h->unknown_2445 = uint8_t(0);
  return ok;
}

// The frames: RaceWorld::Tick's frame - 128 (TickVehicles) - 144
// (Vehicle::Tick) - 112 (the physics step), and ApplyInput's Vehicle::Tick's
// - 176.
uint32_t StepFrame() {
  return g_calls->frame - 128 - 144 - 112;
}
uint32_t InputFrame() {
  return g_calls->frame - 128 - 144 - 176;
}

void Original(const Racer& r, uint32_t address) {
  vehicle::GuestRegisters regs;
  regs.r3 = r.vehicle;
  g_calls->tick_call(address, StepFrame(), regs);
}

// Vehicle::Tick's ApplyInput (the fixed step's form) and the edges' clear.
void ApplyInput(const Racer& r) {
  const uint32_t input_frame = InputFrame();
  auto steer = [&](double target, double dt, double f3, uint32_t left, uint32_t right) {
    vehicle::GuestRegisters regs;
    regs.r3 = r.vehicle;
    regs.r4 = left;
    regs.r5 = right;
    regs.f1 = target;
    regs.f2 = dt;
    regs.f3 = f3;
    g_calls->tick_call(0x820B5FD8, input_frame, regs);
  };
  vehicle::VehicleApplyInput(r.vehicle, r.input, input_frame, steer);
  const schema::CarInput in(r.input);
  in.set_flags(in.flags() & ~kEdges);
}

enum class Base : uint8_t { kVehicle, kBody, kDelta };
struct Field {
  Base base;
  uint32_t offset;
  uint32_t size;
};
enum class Type : uint8_t { kF32, kU8, kU32, kS32, kAngle };
enum class Mode : uint8_t { kState, kImpulse, kStateless };
struct Output {
  std::string name;
  Base base;
  uint32_t offset;
  Type type;
  Mode mode;
};

struct Ctx {
  const Racer* r;
  VehicleData* h;
  uint32_t f;
  double dt;  // the call's step (a substep's for substep callees)
  const uint8_t* p_body = nullptr;  // P's body bytes
};

struct Spec {
  std::string name;
  int slot;
  bool substep;
  bool exact;
  bool whole_state;  // stateless: the vehicle and body after each call against REF's
  std::function<bool(Ctx&)> call;
  std::vector<Field> carried;
  std::vector<Field> zeroed;
  std::vector<Output> outputs;
  std::function<void(Ctx&, int)> before;  // not for REF
  std::function<void(Ctx&, int)> after;
};

uint8_t* BodyHost(const Racer& r) {
  memory::HandleInfo info;
  if (memory::DescribeHandle(r.body, &info)) {
    return static_cast<uint8_t*>(info.object) + info.offset;
  }
  return guest::PlainRange(r.body, sizeof(schema::RigidBodyData));
}

uint8_t* FieldPointer(const Racer& r, Base base, uint32_t offset) {
  switch (base) {
    case Base::kVehicle:
      return reinterpret_cast<uint8_t*>(r.h) + offset;
    case Base::kBody:
      return BodyHost(r) + offset;
    case Base::kDelta:
      return reinterpret_cast<uint8_t*>(&cp::DeltaStepStateOf(r.h)) + offset;
  }
  return nullptr;
}

double ReadOutput(const Racer& r, const Output& o) {
  const uint8_t* p = FieldPointer(r, o.base, o.offset);
  switch (o.type) {
    case Type::kU8:
      return double(*p);
    case Type::kU32:
      return double(Raw<uint32_t>(p, 0));
    case Type::kS32:
      return double(Raw<int32_t>(p, 0));
    default:
      return double(Raw<float>(p, 0));
  }
}

// Fields of all four wheels.
std::vector<Field> Wheels(uint32_t field, uint32_t size = 4) {
  std::vector<Field> out;
  for (uint32_t w = 0; w < 4; w++) {
    out.push_back({Base::kVehicle, vo::Wheel(w, field), size});
  }
  return out;
}
void Append(std::vector<Field>& to, const std::vector<Field>& from) {
  to.insert(to.end(), from.begin(), from.end());
}
Field V(uint32_t offset, uint32_t size = 4) {
  return {Base::kVehicle, offset, size};
}
Output Out(std::string name, uint32_t offset, Type type = Type::kF32, Mode mode = Mode::kState) {
  return {std::move(name), Base::kVehicle, offset, type, mode};
}
void WheelOutputs(std::vector<Output>& to, const char* name, uint32_t field,
                  Type type = Type::kF32, Mode mode = Mode::kState) {
  for (uint32_t w = 0; w < 4; w++) {
    to.push_back({std::format("w{}.{}", w, name), Base::kVehicle, vo::Wheel(w, field), type, mode});
  }
}
void BodyOutputs(std::vector<Output>& to, const char* name, uint32_t at, int count = 3) {
  static const char* kAxes[] = {"x", "y", "z", "w"};
  for (int i = 0; i < count; i++) {
    to.push_back({std::format("{}.{}", name, kAxes[i]), Base::kBody, at + 4 * uint32_t(i),
                  Type::kF32, Mode::kState});
  }
}

std::vector<Spec> BuildSpecs() {
  std::vector<Spec> specs;
  using Fn = std::function<bool(Ctx&)>;
  auto spec = [&](std::string name, int slot, bool substep, bool exact, Fn call) -> Spec& {
    Spec s;
    s.name = std::move(name);
    s.slot = slot;
    s.substep = substep;
    s.exact = exact;
    s.whole_state = false;
    s.call = std::move(call);
    specs.push_back(std::move(s));
    return specs.back();
  };
  // Converted.
  {
    Spec& s = spec("TractionControl", kTraction, false, true, [](Ctx& c) {
      cp::VehicleTractionControl(c.h, c.f);
      return true;
    });
    s.carried = {V(vo::kTractionCounter), V(vo::kTractionActive, 1), {Base::kDelta, 0, 4}};
    s.outputs = {Out("throttle", vo::kThrottle), Out("traction_counter", vo::kTractionCounter, Type::kU32),
                 {"traction", Base::kDelta, 0, Type::kF32, Mode::kState},
                 Out("traction_active", vo::kTractionActive, Type::kU8)};
  }
  {
    Spec& s = spec("UpdateEngineTorque", kEngine, false, true, [](Ctx& c) {
      cp::VehicleUpdateEngineTorque(c.h);
      return true;
    });
    s.carried = {V(vo::kRevLimiter), V(vo::k2248, 1), V(vo::kNitrousValue), V(vo::kNitrousOn, 1)};
    s.outputs = {Out("throttle_used", vo::kThrottleUsed), Out("engine_torque", vo::kEngineTorque),
                 Out("engine_torque_2236", vo::kTorque2236), Out("rev_limiter", vo::kRevLimiter),
                 Out("unknown_2248", vo::k2248, Type::kU8),
                 Out("nitrous_value", vo::kNitrousValue), Out("nitrous_on", vo::kNitrousOn, Type::kU8)};
  }
  {
    Spec& s = spec("UpdateTurbo", kTurbo, false, true, [](Ctx& c) {
      cp::VehicleUpdateTurbo(c.h);
      return true;
    });
    s.carried = {V(vo::kBoost), V(vo::kBlowOff)};
    s.outputs = {Out("boost", vo::kBoost), Out("blow_off", vo::kBlowOff),
                 Out("blow_off_open", vo::kBlowOffOpen, Type::kU8), Out("wastegate", vo::kWastegate),
                 Out("wastegate_open", vo::kWastegateOpen, Type::kU8),
                 Out("turbo_torque_factor", vo::kTurboFactor)};
  }
  {
    Spec& s = spec("UpdateSteering", kSteering, false, true,
                   [](Ctx& c) { return cp::VehicleUpdateSteering(c.h, c.f - 160); });
    s.carried = {V(vo::kSmoothed)};
    s.outputs = {Out("steering_smoothed", vo::kSmoothed), Out("steering", vo::kSteering),
                 Out("front_left_angle", vo::kFrontLeft), Out("front_right_angle", vo::kFrontRight),
                 Out("steering_limit_left", vo::kLimitLeft),
                 Out("steering_limit_right", vo::kLimitRight), Out("unknown_3116", vo::k3116)};
  }
  {
    Spec& s = spec("ShiftGears", kShift, false, true, [](Ctx& c) {
      cp::VehicleShiftGears(c.h, c.f - 96);
      return true;
    });
    s.carried = {V(vo::kClutch), V(vo::kGear), V(vo::kGearPrevious), V(vo::kShiftTimer), V(vo::kCvt)};
    s.before = [](Ctx& c, int k) {
      if (k > 0) {  // the edges act on the first call only
        reinterpret_cast<uint8_t*>(c.h)[vo::kShiftUp] = 0;
        reinterpret_cast<uint8_t*>(c.h)[vo::kShiftDown] = 0;
      }
    };
    s.outputs = {Out("clutch", vo::kClutch), Out("gear", vo::kGear, Type::kS32),
                 Out("gear_previous", vo::kGearPrevious, Type::kS32),
                 Out("shift_timer", vo::kShiftTimer), Out("cvt_ratio", vo::kCvt),
                 Out("total_ratio", vo::kTotalRatio), Out("gear_value", vo::kGearValue)};
  }
  {
    Spec& s = spec("UpdateDrivetrain", kDrivetrain, true, false, [](Ctx& c) {
      cp::VehicleUpdateDrivetrain(c.h, c.f - 176);
      return true;
    });
    s.carried = {V(vo::kEngineSpin), V(vo::kEngineSpinPrevious), V(vo::kEngineMomentum),
                 V(vo::kRpm), V(vo::k2220), V(vo::k2212), V(vo::k2224), V(vo::kDrivenAxleSpin)};
    Append(s.carried, Wheels(vo::wSpin));
    Append(s.carried, Wheels(vo::wSpinMomentum));
    Append(s.carried, Wheels(vo::wBrakeForce));
    s.outputs = {Out("rpm", vo::kRpm), Out("unknown_2224", vo::k2224),
                 Out("unknown_2220", vo::k2220), Out("engine_spin", vo::kEngineSpin),
                 Out("driven_axle_spin", vo::kDrivenAxleSpin)};
    WheelOutputs(s.outputs, "spin", vo::wSpin);
  }
  {
    Spec& s = spec("UpdateTireWear", kTireWear, false, true, [](Ctx& c) {
      cp::VehicleUpdateTireWear(c.h, c.f - 112);
      return true;
    });
    s.carried = Wheels(vo::wTireWear);
    WheelOutputs(s.outputs, "tire_wear", vo::wTireWear);
  }
  {
    Spec& s = spec("UpdateAero", kAero, false, true, [](Ctx& c) {
      cp::VehicleUpdateAero(c.h);
      return true;
    });
    s.carried = {V(vo::kEngineShake), V(vo::kShakeCount), {Base::kDelta, 4, 4}, {Base::kDelta, 8, 4}};
    s.zeroed = {V(vo::kAccumulators, vo::kAccumulatorsEnd - vo::kAccumulators)};
    static const char* kAxes[] = {"x", "y", "z"};
    for (uint32_t a = 0; a < 5; a++) {
      for (uint32_t i = 0; i < 3; i++) {
        s.outputs.push_back(Out(a < 4 ? std::format("wheel_acc{}.{}", a, kAxes[i])
                                      : std::format("body_acc.{}", kAxes[i]),
                                vo::kAccumulators + 16 * a + 4 * i, Type::kF32, Mode::kImpulse));
      }
    }
    s.outputs.push_back(Out("engine_shake", vo::kEngineShake));
    s.outputs.push_back(Out("engine_shake_count", vo::kShakeCount, Type::kS32));
  }
  {
    Spec& s = spec("TurnWheels", kTurnWheels, false, true, [](Ctx& c) {
      cp::VehicleTurnWheels(c.h, c.f);
      return true;
    });
    s.carried = Wheels(vo::wAngle);
    WheelOutputs(s.outputs, "angle", vo::wAngle, Type::kAngle);
  }
  {
    Spec& s = spec("UpdateTireForces", kTireForces, true, true, [](Ctx& c) {
      cp::VehicleUpdateTireForces(c.h, c.f - 272);
      return true;
    });
    s.whole_state = true;
    for (const auto& [name, field] :
         std::vector<std::pair<const char*, uint32_t>>{{"slip_speed", vo::wSlipSpeed},
                                                      {"slip_long", vo::wSlipLong},
                                                      {"slip_side", vo::wSlipSide},
                                                      {"slip_angle", vo::wSlipAngle},
                                                      {"lateral_force", vo::wLateral},
                                                      {"longitudinal_force", vo::wLongitudinal},
                                                      {"longitudinal_force_2", vo::wLongitudinal2}}) {
      WheelOutputs(s.outputs, name, field, Type::kF32, Mode::kStateless);
    }
  }
  {
    Spec& s = spec("ApplyForces", kApplyForces, false, false, [](Ctx& c) {
      cp::VehicleApplyForces(c.h, c.f - 352);
      return true;
    });
    const uint32_t body = sizeof(schema::RigidBodyData);
    s.carried = {{Base::kBody, 0, cp::kBodyForce},
                 {Base::kBody, cp::kBodyForce + 16, cp::kBodyTorque - (cp::kBodyForce + 16)},
                 {Base::kBody, cp::kBodyTorque + 16, body - (cp::kBodyTorque + 16)},
                 V(vo::kTipped, 1)};
    BodyOutputs(s.outputs, "pos", cp::kBodyMatrix + 48);
    BodyOutputs(s.outputs, "vel", cp::kBodyVelocity);
    BodyOutputs(s.outputs, "angvel", cp::kBodyAngularVelocity);
    BodyOutputs(s.outputs, "q", cp::kBodyOrientation, 4);
    s.outputs.push_back(Out("unknown_80", vo::k80));
    s.outputs.push_back(Out("unknown_84", vo::k84));
    for (uint32_t i = 0; i < 3; i++) {
      static const char* kAxes[] = {"x", "y", "z"};
      s.outputs.push_back(Out(std::format("wheel_forces_ground.{}", kAxes[i]),
                              vo::kWheelForcesGround + 4 * i));
      s.outputs.push_back(Out(std::format("body_force.{}", kAxes[i]), vo::kBodyForce + 4 * i));
      s.outputs.push_back(Out(std::format("body_torque.{}", kAxes[i]), vo::kBodyTorque + 4 * i));
    }
    s.outputs.push_back(Out("tipped", vo::kTipped, Type::kU8));
    // The wheels' contact points (world space, held from P) moved with the
    // body since P: held still, their lever arms would grow by the body's
    // travel (the real step probes the ground again after each step).
    s.before = [](Ctx& c, int k) {
      if (k == 0) {
        return;
      }
      const uint8_t* body = BodyHost(*c.r);
      for (uint32_t axis = 0; axis < 3; axis++) {
        const uint32_t at = cp::kBodyMatrix + 48 + 4 * axis;
        const double moved = double(Raw<float>(body, at)) - double(Raw<float>(c.p_body, at));
        for (uint32_t w = 0; w < 4; w++) {
          float& point = cp::HFloat(c.h, vo::Wheel(w, vo::wContactPoint) + 4 * axis);
          point = float(double(point) + moved);
        }
      }
    };
  }
  {
    Spec& s = spec("UpdateAtRest", kAtRest, false, false, [](Ctx& c) {
      cp::VehicleUpdateAtRest(c.h, c.f - 192);
      return true;
    });
    s.carried = {V(vo::kAtRest, 1), V(vo::kGear), V(vo::kGearPrevious),
                 {Base::kBody, cp::kBodyVelocity, 16},
                 {Base::kBody, cp::kBodyAngularMomentum, 16},
                 {Base::kBody, cp::kBodyAngularVelocity, 16}};
    Append(s.carried, Wheels(vo::wSpin));
    // The contact's strength scaled to the call's world step (P's is a 1/30
    // update's impulse; UpdateAtRest divides by dt x 30 under DeltaStep()).
    s.before = [](Ctx& c, int) {
      const uint32_t contact = vehicle_accessors::CollisionObjectFirstContact(
          U32(c.h, vo::kCollisionObject), 0x03000000);
      if (contact != 0) {
        const schema::CollisionContact ct(contact);
        ct.set_strength(float(double(ct.strength()) * 30.0 * c.dt));
      }
    };
    s.outputs = {Out("at_rest", vo::kAtRest, Type::kU8), Out("gear", vo::kGear, Type::kS32)};
    WheelOutputs(s.outputs, "spin", vo::wSpin);
    BodyOutputs(s.outputs, "vel", cp::kBodyVelocity);
    BodyOutputs(s.outputs, "angvel", cp::kBodyAngularVelocity);
  }
  {
    Spec& s = spec("UpdateBrakeHeat", kBrakeHeat, false, true, [](Ctx& c) {
      cp::VehicleUpdateBrakeHeat(c.h);
      return true;
    });
    s.carried = {V(vo::kBrakeFade), V(vo::kBrakeFadeCopy)};
    Append(s.carried, Wheels(vo::wBrakeHeat));
    WheelOutputs(s.outputs, "brake_heat", vo::wBrakeHeat);
    s.outputs.push_back(Out("brake_fade", vo::kBrakeFade));
    s.outputs.push_back(Out("brake_fade_copy", vo::kBrakeFadeCopy));
  }
  {
    Spec& s = spec("UpdateBackfire", kBackfire, false, false, [](Ctx& c) {
      cp::VehicleUpdateBackfire(c.h, c.f);
      return true;
    });
    s.carried = {V(vo::kBackfireCharge), V(vo::kBackfire, 1), V(vo::kBackfireStrength),
                 V(vo::kBackfireLatch, 1), V(vo::kThrottleUsedPrevious)};
    s.after = [](Ctx& c, int) {  // as the step sets it after each call
      std::memcpy(reinterpret_cast<uint8_t*>(c.h) + vo::kThrottleUsedPrevious,
                  reinterpret_cast<uint8_t*>(c.h) + vo::kThrottleUsed, 4);
    };
    s.outputs = {Out("backfire_charge", vo::kBackfireCharge), Out("backfire", vo::kBackfire, Type::kU8),
                 Out("backfire_strength", vo::kBackfireStrength),
                 Out("backfire_latch", vo::kBackfireLatch, Type::kU8)};
  }
  {
    Spec& s = spec("RampThrottle", kBeginStep, false, true, [](Ctx& c) {
      cp::VehicleRampThrottle(c.h, 1, c.dt);
      return true;
    });
    s.carried = {V(vo::kThrottle)};
    s.outputs = {Out("throttle", vo::kThrottle)};
  }
  {
    Spec& s = spec("RampReverseThrottle", kBeginStep, false, true, [](Ctx& c) {
      cp::VehicleRampReverseThrottle(c.h, 1, c.dt);
      return true;
    });
    s.carried = {V(vo::kReverseThrottle)};
    s.outputs = {Out("reverse_throttle", vo::kReverseThrottle)};
  }
  {
    Spec& s = spec("SteerTowards", kBeginStep, false, true, [](Ctx& c) {
      double f1 = 0.0;
      return cp::VehicleSteerTowards(c.h, -1.0, c.dt, 1.0, 0, 0, &f1);
    });
    s.carried = {V(vo::kSteeringInput), V(vo::kSteerRecord, vo::kSteeringResult + 4 - vo::kSteerRecord)};
    s.outputs = {Out("steering_input", vo::kSteeringInput), Out("steering_result", vo::kSteeringResult)};
  }
  // Unconverted (no dt in them: any difference is a missed timer).
  {
    Spec& s = spec("AccumulateTireForces", kAccumulate, true, true, [](Ctx& c) {
      cp::VehicleAccumulateTireForces(c.h, c.f - 192);
      return true;
    });
    s.carried = Wheels(vo::wForceIntegral);
    Append(s.carried, Wheels(vo::wForceIntegral2));
    WheelOutputs(s.outputs, "force_integral", vo::wForceIntegral);
    WheelOutputs(s.outputs, "force_integral_2", vo::wForceIntegral2);
  }
  {
    Spec& s = spec("RollingResistance", kRolling, true, true, [](Ctx& c) {
      cp::VehicleRollingResistance(c.h);
      return true;
    });
    s.carried = Wheels(vo::wSpin);
    WheelOutputs(s.outputs, "spin", vo::wSpin);
  }
  auto stateless = [&](std::string name, int slot, bool substep, Fn call) {
    Spec& s = spec(std::move(name), slot, substep, true, std::move(call));
    s.whole_state = true;
  };
  stateless("AntiLock", kAntiLock, true, [](Ctx& c) {
    cp::VehicleAntiLock(c.h);
    return true;
  });
  stateless("BrakeTorques", kBrakeTorques, true, [](Ctx& c) {
    cp::VehicleBrakeTorques(c.h);
    return true;
  });
  stateless("WheelLoads", kLoads, false, [](Ctx& c) {
    cp::VehicleWheelLoads(c.h);
    return true;
  });
  stateless("UpdateTireGrip", kGrip, false, [](Ctx& c) {
    cp::VehicleUpdateTireGrip(c.h);
    return true;
  });
  stateless("UpdateTorqueSplit", kSplit, false,
            [](Ctx& c) { return cp::VehicleUpdateTorqueSplit(c.h, c.f); });
  stateless("SuspensionTorques", kSuspensionTorques, false, [](Ctx& c) {
    cp::VehicleSuspensionTorques(c.h, c.f - 256);
    return true;
  });
  stateless("UpdateWheelAxes", kAxes1, false, [](Ctx& c) {
    cp::VehicleUpdateWheelAxes(c.h, c.f - 256);
    return true;
  });
  stateless("SyncFromBody", kSync1, false, [](Ctx& c) {
    cp::VehicleSyncFromBody(c.h, c.f - 368);
    return true;
  });
  stateless("ProbeGround", kProbe1, false, [](Ctx& c) {
    double f1 = 0.0;
    cp::VehicleProbeGround(c.h, c.f - 304, &f1);
    return true;
  });
  return specs;
}

// The vehicle's and body's bytes after a call (the step fields BeginStep's
// dt, inverse_dt and substep_dt left out: the harness sets them).
std::vector<uint8_t> WholeState(const Racer& r) {
  std::vector<uint8_t> out(reinterpret_cast<uint8_t*>(r.h),
                           reinterpret_cast<uint8_t*>(r.h) + kVehicleStride);
  std::memset(out.data() + vo::kDt, 0, vo::kSubstepDt + 4 - vo::kDt);
  const uint8_t* body = BodyHost(r);
  out.insert(out.end(), body, body + sizeof(schema::RigidBodyData));
  return out;
}

void LogWholeState(const std::string& kind, const Racer& r, double dt,
                   const std::vector<uint8_t>& ref, const std::vector<uint8_t>& cand) {
  uint32_t differ = 0;
  std::string first;
  int listed = 0;
  for (uint32_t at = 0; at + 4 <= ref.size(); at += 4) {
    if (std::memcmp(ref.data() + at, cand.data() + at, 4) == 0) {
      continue;
    }
    differ++;
    if (listed < 6) {
      const bool body = at >= kVehicleStride;
      first += std::format(" {}+{} ref {:.9g} cand {:.9g}", body ? "body" : "vehicle",
                           body ? at - kVehicleStride : at, Raw<float>(ref.data(), at),
                           Raw<float>(cand.data(), at));
      listed++;
    }
  }
  if (differ != 0) {
    ITC_LOG_INFO("step harness: {} whole_state {} step {:.9g} words {}{}", kind, Tag(r), dt,
                 differ, first);
  }
}

// Builds the function's pre-call state P from S0: ApplyInput and the
// replica up to the callee.
bool BuildP(const Racer& r, int slot) {
  if (!Restore(g_s0)) {
    return false;
  }
  ApplyInput(r);
  return Replica(r.h, StepSeconds(), StepFrame(), slot,
                 [&](uint32_t address) { Original(r, address); });
}

void SaveFields(const Racer& r, const std::vector<Field>& fields, std::vector<uint8_t>& out) {
  out.clear();
  for (const Field& f : fields) {
    const uint8_t* p = FieldPointer(r, f.base, f.offset);
    out.insert(out.end(), p, p + f.size);
  }
}
void LoadFields(const Racer& r, const std::vector<Field>& fields, const std::vector<uint8_t>& in) {
  size_t at = 0;
  for (const Field& f : fields) {
    std::memcpy(FieldPointer(r, f.base, f.offset), in.data() + at, f.size);
    at += f.size;
  }
}
void ZeroFields(const Racer& r, const std::vector<Field>& fields) {
  for (const Field& f : fields) {
    std::memset(FieldPointer(r, f.base, f.offset), 0, f.size);
  }
}

double OutputDiff(const Output& o, double ref, double cand) {
  return o.type == Type::kAngle ? Wrap(cand - ref) : cand - ref;
}
double OutputRel(const Output& o, double ref, double diff) {
  if (diff == 0.0) return 0.0;
  if (o.type == Type::kU8 || o.type == Type::kU32 || o.type == Type::kS32) return 1.0;
  if (o.type == Type::kAngle) return std::fabs(diff) / std::numbers::pi;
  return std::fabs(diff) / std::max(std::fabs(ref), 1e-6);
}

void RunFunction(const Spec& s, const Racer& r) {
  if (!BuildP(r, s.slot)) {
    ITC_LOG_INFO("step harness: skip {} fallback {}", s.name, Tag(r));
    return;
  }
  Snapshot p;
  Take(p);
  VehicleData* h = r.h;
  const double big = s.substep ? double(h->substep_dt) : double(h->dt);
  Ctx c{&r, h, StepFrame(), big};
  // REF.
  Restore(p);
  ZeroFields(r, s.zeroed);
  if (!s.call(c)) {
    ITC_LOG_INFO("step harness: skip {} fallback {}", s.name, Tag(r));
    return;
  }
  std::vector<double> ref(s.outputs.size());
  for (size_t i = 0; i < s.outputs.size(); i++) {
    ref[i] = ReadOutput(r, s.outputs[i]);
  }
  const std::vector<uint8_t> ref_state = s.whole_state ? WholeState(r) : std::vector<uint8_t>();
  // P's body (ApplyForces' expected position difference, its contact
  // points' move).
  std::vector<uint8_t> p_body;
  {
    Restore(p);
    p_body.assign(BodyHost(r), BodyHost(r) + sizeof(schema::RigidBodyData));
  }
  c.p_body = p_body.data();
  struct Variant {
    std::string label;
    std::vector<double> dts;
    bool ident;
  };
  std::vector<Variant> variants;
  variants.push_back({"ident", {big}, true});
  for (const int m : {2, 4, 8}) {
    variants.push_back({std::to_string(m), std::vector<double>(size_t(m), big / m), false});
  }
  const double first = big * 60.0 / 144.0;
  variants.push_back({"uneven", {first, big - first}, false});
  for (const Variant& v : variants) {
    const std::string kind = std::format("function/{}/{}", s.name, v.label);
    if (!Restore(p)) {
      return;
    }
    std::vector<double> impulse(s.outputs.size(), 0.0), worst(s.outputs.size(), 0.0),
        worst_cand(s.outputs.size(), 0.0);
    std::vector<uint8_t> carried;
    bool refused = false;
    for (size_t k = 0; k < v.dts.size(); k++) {
      const double dt = v.dts[k];
      if (k > 0) {
        SaveFields(r, s.carried, carried);
        Restore(p);
        LoadFields(r, s.carried, carried);
      }
      ZeroFields(r, s.zeroed);
      if (!v.ident) {
        if (s.substep) {
          h->substep_dt = float(dt);
        } else {
          h->dt = float(dt);
          h->inverse_dt = float(1.0 / dt);
          h->substep_dt = float(dt / double(h->substep_count));
        }
      }
      c.dt = dt;
      if (s.before) {
        s.before(c, int(k));
      }
      bool ok;
      {
        const cp::DeltaStepScope scaled;
        ok = s.call(c);
      }
      if (!ok) {
        refused = true;
        break;
      }
      if (s.after) {
        s.after(c, int(k));
      }
      for (size_t i = 0; i < s.outputs.size(); i++) {
        const double value = ReadOutput(r, s.outputs[i]);
        if (s.outputs[i].mode == Mode::kImpulse) {
          impulse[i] += value * dt;
        } else if (s.outputs[i].mode == Mode::kStateless) {
          const double d = OutputDiff(s.outputs[i], ref[i], value);
          if (std::fabs(d) >= std::fabs(worst[i])) {
            worst[i] = d;
            worst_cand[i] = value;
          }
        }
      }
      if (s.whole_state) {
        LogWholeState(kind, r, dt, ref_state, WholeState(r));
      }
    }
    if (refused) {
      ITC_LOG_INFO("step harness: skip {} fallback {}", kind, Tag(r));
      continue;
    }
    uint32_t differ = 0;
    double max_rel = 0.0;
    for (size_t i = 0; i < s.outputs.size(); i++) {
      const Output& o = s.outputs[i];
      double ref_value = ref[i], cand = 0.0;
      if (o.mode == Mode::kImpulse) {
        ref_value = ref[i] * big;
        cand = impulse[i];
      } else if (o.mode == Mode::kStateless) {
        cand = worst_cand[i];
        if (worst[i] == 0.0) cand = ref[i];
      } else {
        cand = ReadOutput(r, o);
      }
      const double diff = OutputDiff(o, ref_value, cand);
      const double rel = OutputRel(o, ref_value, diff);
      if (diff == 0.0) {
        continue;
      }
      differ++;
      max_rel = std::max(max_rel, rel);
      std::string expect;
      if (s.name == "ApplyForces" && o.base == Base::kBody && !v.ident &&
          o.offset >= cp::kBodyMatrix + 48 && o.offset < cp::kBodyMatrix + 60) {
        // A semi-implicit step's position with the acceleration held:
        // a x (sum dt_k T_k - H^2), a from REF's velocity change.
        const uint32_t axis = o.offset - (cp::kBodyMatrix + 48);
        const double v0 = double(Raw<float>(p_body.data(), cp::kBodyVelocity + axis));
        double v_ref = 0.0;
        for (size_t j = 0; j < s.outputs.size(); j++) {
          if (s.outputs[j].base == Base::kBody &&
              s.outputs[j].offset == cp::kBodyVelocity + axis) {
            v_ref = ref[j];
          }
        }
        const double a = (v_ref - v0) / big;
        double t = 0.0, sum = 0.0;
        for (const double dt : v.dts) {
          t += dt;
          sum += dt * t;
        }
        expect = std::format(" expect {:.9g}", a * (sum - big * big));
      }
      ITC_LOG_INFO(
          "step harness: {} {} {} step {:.9g} ref {:.9g} cand {:.9g} diff {:.9g} rel {:.9g}{}",
          kind, o.name, Tag(r), v.dts[0], ref_value, cand, diff, rel, expect);
      Measure m;
      m.diff = diff;
      m.rel = rel;
      Summarize("function/" + s.name + "/" + v.label, o.name, StepLabel(v.dts[0]), m, Tag(r));
    }
    ITC_LOG_INFO("step harness: {} {} outputs {} differ {} max_rel {:.9g}", kind, Tag(r),
                 s.outputs.size(), differ, max_rel);
    const double tolerance = v.ident ? 1e-6 : 1e-4;
    if (s.exact && max_rel > tolerance) {
      ITC_LOG_INFO("step harness: suspect {} {} step {:.9g} expected exact (max_rel {:.9g})",
                   kind, Tag(r), v.dts[0], max_rel);
    } else if (!s.exact && v.ident && max_rel > tolerance) {
      ITC_LOG_INFO("step harness: suspect {} {} step {:.9g} IDENT differs from REF (max_rel "
                   "{:.9g})",
                   kind, Tag(r), v.dts[0], max_rel);
    }
  }
}

void FunctionBlock() {
  ITC_LOG_INFO("step harness: begin tick {} racers {} function", g_tick, g_racers.size());
  // Self check: ApplyInput and the replica against ApplyInput and the real
  // step, byte for byte.
  for (const Racer& r : g_racers) {
    if (!r.player) {
      continue;
    }
    Snapshot replica;
    const bool ok = BuildP(r, kSlotCount);
    Take(replica);
    Restore(g_s0);
    ApplyInput(r);
    cp::VehiclePhysicsStep(r.h, StepSeconds(), StepFrame(),
                           [&](uint32_t address) { Original(r, address); });
    Snapshot real;
    Take(real);
    size_t differ = 0;
    std::string where;
    for (size_t i = 0; i < g_regions.size(); i++) {
      if (replica.bytes[i] != real.bytes[i]) {
        differ++;
        where += " " + g_regions[i].name;
      }
    }
    ITC_LOG_INFO("step harness: self replica {} {}{}{}", differ == 0 ? "ok" : "FAIL", Tag(r),
                 ok ? "" : " (a callee's fallback ran)", where);
    if (differ != 0) {
      Restore(g_s0);
      return;
    }
  }
  static const std::vector<Spec> specs = BuildSpecs();
  bool ai_taken = false;
  for (const Racer& r : g_racers) {
    if (!g_options.all_racers && !r.player) {
      if (ai_taken) continue;
      ai_taken = true;
    }
    for (const Spec& s : specs) {
      RunFunction(s, r);
      if (g_moved) return;
    }
  }
  Restore(g_s0);
}

// --- The world comparison ---

struct WorldValues {
  std::vector<std::vector<double>> racers;  // by racer
  double clock = 0.0, last = 0.0;
};

const char* const kWorldNames[] = {"vel.x", "vel.y", "vel.z", "angvel.x", "angvel.y",
                                   "angvel.z", "pos.x", "pos.y", "pos.z", "collision_flags",
                                   "status.unknown_76", "landing_ticks"};

WorldValues RecordWorld() {
  WorldValues w;
  for (const Racer& r : g_racers) {
    const auto v = BodyVec(r, cp::kBodyVelocity);
    const auto a = BodyVec(r, cp::kBodyAngularVelocity);
    const auto p = BodyVec(r, cp::kBodyMatrix + 48);
    w.racers.push_back({v.x, v.y, v.z, a.x, a.y, a.z, p.x, p.y, p.z,
                        double(U32(r.h, vo::kCollisionFlags)), F(r.h, vo::k76),
                        double(U32(r.h, vo::kLandingTicks))});
  }
  w.clock = double(guest::LoadFloat(kPairClock));
  w.last = double(guest::LoadFloat(kLastStep));
  return w;
}

void WorldBlock() {
  ITC_LOG_INFO("step harness: begin tick {} racers {} world", g_tick, g_racers.size());
  const StepHarnessCalls& c = *g_calls;
  if (!Restore(g_s0)) return;
  c.vehicles_tick();
  Snapshot pw;
  Take(pw);
  for (size_t i = 0; i < g_racers.size(); i++) {
    g_racers[i].contact = false;
  }
  Restore(pw);
  c.world_tick();
  const WorldValues ref = RecordWorld();
  for (size_t i = 0; i < g_racers.size(); i++) {
    g_racers[i].contact = ref.racers[i][9] != 0.0;
  }
  const double tick = double(guest::LoadFloat(kTickStep));
  for (const int m : {2, 4, 8, 33}) {
    if (!Restore(pw)) return;
    for (int k = 0; k < m; k++) {
      c.world_step(tick / m);
    }
    track_collision::TrackCollisionFlags();
    const WorldValues cand = RecordWorld();
    const std::string kind = std::format("world/{}", m);
    const std::string step = StepLabel(tick / m);
    uint32_t differ = 0;
    for (size_t i = 0; i < g_racers.size(); i++) {
      for (size_t q = 0; q < std::size(kWorldNames); q++) {
        const double d = cand.racers[i][q] - ref.racers[i][q];
        if (d == 0.0) continue;
        differ++;
        const double floor = q < 3 ? 0.1 : q < 6 ? 0.1 : q < 9 ? 0.01 : q == 10 ? 0.1 : 0.5;
        const double rel = q == 9 || q == 11 ? 1.0
                                             : std::fabs(d) / std::max(std::fabs(ref.racers[i][q]),
                                                                       floor);
        ITC_LOG_INFO("step harness: {} {} {} step {} ref {:.9g} cand {:.9g} diff {:.9g} rel {:.9g}",
                     kind, kWorldNames[q], TagContact(g_racers[i]), step, ref.racers[i][q],
                     cand.racers[i][q], d, rel);
        Measure mm;
        mm.diff = d;
        mm.rel = rel;
        Summarize(kind, kWorldNames[q], step, mm, Tag(g_racers[i]));
      }
    }
    if (cand.clock != ref.clock || cand.last != ref.last) {
      ITC_LOG_INFO("step harness: {} pair_clock step {} ref {:.9g} cand {:.9g} last_step ref "
                   "{:.9g} cand {:.9g}",
                   kind, step, ref.clock, cand.clock, ref.last, cand.last);
    }
    ITC_LOG_INFO("step harness: {} differ {}", kind, differ);
  }
  Restore(g_s0);
}

// --- The audit: memory the reference run writes outside the regions ---

struct MemoryImage {
  std::vector<uint8_t> data;                        // the image's .data, bss included
  std::unordered_map<uint32_t, uint64_t> objects;   // host objects by handle: their hash
  std::unordered_map<uint32_t, const char*> types;
  std::unordered_map<uint32_t, uint32_t> sizes;
  std::vector<uint64_t> pages;                      // the heap by 4 KB page
};

uint32_t DataStart() {
  uint32_t start = image::kLoadAddress + image::kSize;
  for (size_t i = 0; i < image::kDataChunkCount; i++) {
    start = std::min(start, image::kDataChunks[i].address);
  }
  return start;
}

void TakeImage(MemoryImage& m) {
  const uint32_t start = DataStart();
  const uint32_t size = image::kLoadAddress + image::kSize - start;
  const uint8_t* data = guest::PlainRange(start, size);
  m.data.assign(data, data + size);
  m.objects.clear();
  if (memory::g_handle_entries) {
    const uint32_t granules = (memory::kHandlesEnd - memory::kHandlesStart) / memory::kHandleGranule;
    uint32_t last = 0;
    for (uint32_t g = 0; g < granules; g++) {
      const memory::HandleEntry& e = memory::g_handle_entries[g];
      if (!e.object || e.start == last || m.objects.count(e.start)) {
        continue;
      }
      last = e.start;
      m.objects[e.start] = base::Hash64(e.object, e.size);
      m.types[e.start] = e.type;
      m.sizes[e.start] = e.size;
    }
  }
  const uint32_t pages = memory::kHeapBytes / 4096;
  m.pages.resize(pages);
  const uint8_t* heap = guest::PlainRange(memory::kHeapStart, memory::kHeapBytes);
  for (uint32_t p = 0; p < pages; p++) {
    m.pages[p] = base::Hash64(heap + uint64_t(p) * 4096, 4096);
  }
}

struct Changes {
  std::set<uint32_t> data;     // byte offsets from DataStart()
  std::set<uint32_t> objects;  // handles
  std::set<uint32_t> pages;
};

Changes Diff(const MemoryImage& a, const MemoryImage& b) {
  Changes c;
  for (size_t i = 0; i < a.data.size() && i < b.data.size(); i++) {
    if (a.data[i] != b.data[i]) c.data.insert(uint32_t(i));
  }
  for (const auto& [handle, hash] : b.objects) {
    const auto it = a.objects.find(handle);
    if (it == a.objects.end() || it->second != hash) c.objects.insert(handle);
  }
  for (size_t p = 0; p < a.pages.size(); p++) {
    if (a.pages[p] != b.pages[p]) c.pages.insert(uint32_t(p));
  }
  return c;
}

bool Covered(uint32_t address, uint32_t size) {
  for (const Region& r : g_regions) {
    if (address < r.address + r.size && r.address < address + size) {
      return true;
    }
  }
  return false;
}

void Audit() {
  ITC_LOG_INFO("step harness: begin tick {} audit", g_tick);
  // The reference's duration, for the noise pass.
  const auto t0 = std::chrono::steady_clock::now();
  RunOut ref = Run(Schedule::kRef, 0, 1, "held", false, "audit/REF");
  const auto took = std::chrono::steady_clock::now() - t0;
  if (!ref.ok || !Restore(g_s0)) return;
  MemoryImage a, b;
  TakeImage(a);
  std::this_thread::sleep_for(std::max<std::chrono::steady_clock::duration>(
      took * 2, std::chrono::milliseconds(50)));
  TakeImage(b);
  const Changes noise = Diff(a, b);
  if (!Restore(g_s0)) return;
  TakeImage(a);
  ref = Run(Schedule::kRef, 0, 1, "held", false, "audit/REF");
  TakeImage(b);
  const Changes changed = Diff(a, b);
  const uint32_t start = DataStart();
  const memory::StackSpan stack = memory::t_stack;
  uint32_t logged = 0;
  // .data: runs of changed bytes (gaps of up to 4 merged).
  std::vector<uint32_t> bytes;
  for (const uint32_t at : changed.data) {
    if (!noise.data.count(at) && !Covered(start + at, 1)) bytes.push_back(at);
  }
  for (size_t i = 0; i < bytes.size();) {
    size_t j = i;
    while (j + 1 < bytes.size() && bytes[j + 1] - bytes[j] <= 4) j++;
    ITC_LOG_INFO("step harness: audit data 0x{:08X} +{}", start + bytes[i],
                 bytes[j] - bytes[i] + 1);
    logged++;
    i = j + 1;
  }
  for (const uint32_t handle : changed.objects) {
    if (noise.objects.count(handle) || Covered(handle, std::max<uint32_t>(1, b.sizes.at(handle)))) {
      continue;
    }
    ITC_LOG_INFO("step harness: audit object {} 0x{:08X} size {}",
                 b.types.at(handle) ? b.types.at(handle) : "?", handle, b.sizes.at(handle));
    logged++;
  }
  std::vector<uint32_t> pages;
  for (const uint32_t page : changed.pages) {
    const uint32_t address = memory::kHeapStart + page * 4096;
    if (noise.pages.count(page) || Covered(address, 4096)) continue;
    if (stack.size != 0 && address < stack.start + stack.size && stack.start < address + 4096) {
      continue;  // the main thread's stack (scratch below the frame)
    }
    pages.push_back(address);
  }
  // The pages' bytes before and after a second run, for the changed ranges
  // (a page another thread wrote in the first window shows nothing here).
  if (!pages.empty() && Restore(g_s0)) {
    std::vector<std::vector<uint8_t>> before;
    for (const uint32_t address : pages) {
      const uint8_t* p = guest::PlainRange(address, 4096);
      before.emplace_back(p, p + 4096);
    }
    Run(Schedule::kRef, 0, 1, "held", false, "audit/REF");
    for (size_t i = 0; i < pages.size(); i++) {
      const uint8_t* p = guest::PlainRange(pages[i], 4096);
      uint32_t first = 4096, last = 0;
      for (uint32_t at = 0; at < 4096; at++) {
        if (p[at] != before[i][at]) {
          first = std::min(first, at);
          last = at;
        }
      }
      if (first == 4096) {
        ITC_LOG_INFO("step harness: audit heap 0x{:08X} +4096 (not again: another thread's)",
                     pages[i]);
        continue;
      }
      ITC_LOG_INFO("step harness: audit heap 0x{:08X} +{}", pages[i] + first, last - first + 1);
      logged++;
    }
  }
  ITC_LOG_INFO("step harness: audit frame 0x{:08X} stack 0x{:08X} +{}", g_calls->frame,
               stack.start, stack.size);
  ITC_LOG_INFO("step harness: audit done: {} ranges outside the regions (noise: {} data bytes, "
               "{} objects, {} heap pages)",
               logged, noise.data.size(), noise.objects.size(), noise.pages.size());
  Restore(g_s0);
}

}  // namespace

void StepHarness_OnWorldTick(const StepHarnessCalls& calls) {
  static bool parsed = false;
  static uint64_t blocks = 0;
  if (!parsed) {
    g_options = ParseOptions();
    parsed = true;
  }
  if (frame_pacing::DeltaTimeOn()) {
    static bool said = false;
    if (!said) {
      ITC_LOG_INFO("step harness: needs --delta_time=false");
      said = true;
    }
    return;
  }
  const uint64_t tick = RaceTicks();
  if (tick < g_options.first || (tick - g_options.first) % g_options.every != 0) {
    return;
  }
  if (g_options.count != 0 && blocks >= g_options.count) {
    return;
  }
  g_tick = tick;
  const schema::RaceWorld world(calls.world);
  if (world.state() != kWorldTicking) {
    ITC_LOG_INFO("step harness: skip world state {}", world.state());
    return;
  }
  if (world.two_humans() != 0) {
    ITC_LOG_INFO("step harness: skip two players");
    return;
  }
  if (!cp::CollisionWorldCallbackKnown()) {
    ITC_LOG_INFO("step harness: skip the collision world's callback isn't the ground's");
    return;
  }
  if (cp::g_delta_step) {
    ITC_LOG_WARN("step harness: skip inside a delta step scope");
    return;
  }
  if (!FindRacers() || !BuildRegions()) {
    return;
  }
  blocks++;
  g_calls = &calls;
  g_moved = false;
  BuildQuantities();
  const uint32_t tick_step = guest::LoadU32(kTickStep);
  const uint32_t step_seconds = guest::LoadU32(kStepSeconds);
  const uint32_t tick_seconds = guest::LoadU32(kTickSeconds);
  Take(g_s0);
  const uint64_t h0 = HashRegions();
  size_t bytes = 0;
  for (const Region& r : g_regions) bytes += r.size;
  ITC_LOG_INFO("step harness: tick {} regions {} bytes {} hash {:016x}", tick, g_regions.size(),
               bytes, h0);
  const auto t0 = std::chrono::steady_clock::now();
  if (g_options.audit && !g_moved) {
    Audit();
  }
  if (g_options.vehicle) {
    for (const int k : g_options.ks) {
      for (const std::string& set : g_options.sets) {
        if (!g_moved) VehicleBlock(k, set);
      }
    }
  }
  if (g_options.function && !g_moved) {
    FunctionBlock();
  }
  if (g_options.world && !g_moved) {
    WorldBlock();
  }
  // The race put back as it was.
  if (g_moved) {
    ITC_LOG_WARN("step harness: self restore FAIL (a region moved): the race may have changed");
    g_calls = nullptr;
    return;
  }
  Restore(g_s0);
  const uint64_t h1 = HashRegions();
  const bool constants = guest::LoadU32(kTickStep) == tick_step &&
                         guest::LoadU32(kStepSeconds) == step_seconds &&
                         guest::LoadU32(kTickSeconds) == tick_seconds && !cp::g_delta_step;
  ITC_LOG_INFO("step harness: self restore {} hash {:016x}{} ({:.3f} s)",
               h1 == h0 && constants ? "ok" : "FAIL", h1, constants ? "" : " constants changed",
               std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
  LogSummaries();
  g_calls = nullptr;
}

}  // namespace debug
