// The race's screen objects (see screen_objects.h), store for store as the
// recompiled functions. The float steps are the PowerPC code's: std::fma
// where it has fmadd, each frsp as a float conversion, no other contraction
// (this file builds with -ffp-model=strict and -ffp-contract=off:
// CMakeLists.txt); the constants are read from the image, as the originals
// do.

#include "screen_objects/screen_objects.h"
#include "base/fmadds.h"

#include "base/log.h"
#include "c_runtime/math.h"
#include "graphics/video_output.h"
#include "guest.h"
#include "lifted/entries.h"
#include "lifted/functions.h"
#include "lifted/names.h"
#include "schema/screen_objects.h"
#include "screen_objects/uv_trees.h"

#include <bit>
#include <cstring>
#include <cmath>
#include <cstdlib>

namespace screen_objects {

namespace {

uint32_t Load(uint32_t address) { return guest::LoadU32(address); }
void Store(uint32_t address, uint32_t value) {
  guest::StoreU32(address, value);
}
void StoreDouble(uint32_t address, double value) {
  const uint64_t bits = std::bit_cast<uint64_t>(value);
  Store(address, uint32_t(bits >> 32));
  Store(address + 4, uint32_t(bits));
}
double LoadDouble(uint32_t address) {
  return std::bit_cast<double>((uint64_t(Load(address)) << 32) | Load(address + 4));
}
double LoadSingle(uint32_t address) {
  return double(std::bit_cast<float>(Load(address)));
}
uint32_t SingleBits(double value) { return std::bit_cast<uint32_t>(float(value)); }
double Round(double value) { return double(float(value)); }

using G = schema::ScreenObjectsGlobals;

// AddRingPoint's frame (272 bytes) and its temporaries in it.
constexpr uint32_t kAddFrame = 272;
constexpr uint32_t kValue = 96;       // {y key, u, v}
constexpr uint32_t kColumnA = 128;    // the new column
constexpr uint32_t kPairA = 144;      // {x key, a copy of the column}
constexpr uint32_t kPairB = 176;      // {x key, a copy of that one}
constexpr uint32_t kRingsFrame = 272;

}  // namespace

std::optional<uint32_t> AddRingPoint(uint32_t object, double x, double y,
                                     double u, double v, uint32_t stack) {
  ITC_NATIVE_RUNNING("sub_82132778 ScreenObject::AddRingPoint");
  const uint32_t map = schema::ScreenObject(object).uv_map_address();
  const schema::ScreenObjectUvMap m(map);
  if (!CanAllocate() || m.size() >= kMapMaxSize) {
    return std::nullopt;
  }
  const double thousand = LoadDouble(G::thousand_address());
  const double half = LoadDouble(G::half_double_address());
  const double thousandth = LoadDouble(G::thousandth_address());
  const double key_x = c_runtime::Floor(base::Fma(x, thousand, half)) * thousandth;
  const double key_y = c_runtime::Floor(base::Fma(y, thousand, half)) * thousandth;
  const auto found = MapFind(map, key_x);
  if (!found) {
    return std::nullopt;
  }
  const uint32_t frame = stack - kAddFrame;
  const uint32_t value = frame + kValue;
  const auto store_value = [&] {
    StoreDouble(value, key_y);
    Store(value + 8, SingleBits(u));
    Store(value + 12, SingleBits(v));
  };
  if (found->node == m.head().address) {
    // x's column isn't there: one holding (y, u, v), copied twice into the
    // pair the map copies again, the three destroyed after.
    const uint32_t column_a = frame + kColumnA;
    const uint32_t pair_a = frame + kPairA;
    const uint32_t pair_b = frame + kPairB;
    ColumnConstruct(column_a);
    store_value();
    if (!ColumnInsertUnique(column_a, value)) {
      ITC_LOG_ERROR("ScreenObject::AddRingPoint: a new column refused its point");
      std::abort();
    }
    StoreDouble(pair_a, key_x);
    ColumnConstruct(pair_a + 8);
    ColumnCopy(pair_a + 8, column_a);
    StoreDouble(pair_b, LoadDouble(pair_a));
    ColumnConstruct(pair_b + 8);
    ColumnCopy(pair_b + 8, pair_a + 8);
    if (!MapInsertUnique(map, pair_b)) {
      ITC_LOG_ERROR("ScreenObject::AddRingPoint: the map refused a column (a broken tree)");
      std::abort();
    }
    uint32_t r3 = 0;
    for (const uint32_t column : {pair_b + 8, pair_a + 8, column_a}) {
      const auto head = ColumnDestroy(column);
      if (!head) {
        ITC_LOG_ERROR("ScreenObject::AddRingPoint: a temporary column not destroyed");
        std::abort();
      }
      r3 = *head;
    }
    return r3;
  }
  // x's column: (y, u, v) added unless y is there.
  const uint32_t column = schema::ScreenObjectUvMapNode(found->node).column().address;
  const schema::ScreenObjectUvColumn c(column);
  const auto at = ColumnFind(column, key_y);
  if (!at || c.size() >= kColumnMaxSize) {
    return std::nullopt;
  }
  if (at->node != c.head().address) {
    return frame + 80;  // Find's iterator out
  }
  store_value();
  // Nothing is changed before a refusal here (the decrement's trap).
  if (!ColumnInsertUnique(column, value)) {
    return std::nullopt;
  }
  return frame + 112;  // InsertUnique's result out
}

std::optional<uint32_t> BuildRings(uint32_t object, uint32_t stack) {
  ITC_NATIVE_RUNNING("sub_821329B8 ScreenObject::BuildRings");
  const schema::ScreenObject obj(object);
  if (!CanAllocate() || schema::ScreenObjectUvMap(obj.uv_map_address()).size() != 0) {
    return std::nullopt;
  }
  uint32_t r3 = 0;
  const uint32_t frame = stack - kRingsFrame;
  const double half = LoadSingle(G::half_address());
  const double degree = LoadSingle(G::degree_address());
  const double step = LoadSingle(G::ring_step_address());
  // One point: its vertex appended, then AddRingPoint.
  const auto point = [&](double angle, double radius) {
    const double u = Round(base::Fma(Round(c_runtime::Cos(angle)), radius, half));
    const double v = Round(base::Fma(Round(c_runtime::Sin(angle)), radius, half));
    const double width = Round(double(int64_t(obj.width())));
    const double height = Round(double(int64_t(obj.height())));
    const double px = Round(width * u);
    const double py = Round(height * v);
    const uint32_t count = obj.ring_vertex_count();
    const uint32_t vertex = obj.ring_vertices_address() + count * 20;
    // The ring's vertices are host order (vertex_arrays.cpp): their only reader
    // besides UpdateRingCoordinates is the renderer's inline draw.
    const uint32_t words[5] = {SingleBits(px), SingleBits(py), 0xFFFFFFFF, SingleBits(u),
                               SingleBits(v)};
    std::memcpy(guest::Pointer(vertex), words, sizeof(words));
    obj.set_ring_vertex_count(count + 1);
    const auto added = AddRingPoint(object, px, py, u, v, frame);
    if (!added) {
      ITC_LOG_ERROR("ScreenObject::BuildRings: AddRingPoint refused a point after its checks");
      std::abort();
    }
    r3 = *added;
  };
  for (uint32_t ring = 0; ring < 20; ring++) {
    const double inner = Round(Round(double(int64_t(ring))) * step);
    const double outer = Round(Round(double(int64_t(ring + 1))) * step);
    for (uint32_t degrees = 0; degrees < 360; degrees += 10) {
      const double angle = Round(Round(double(int64_t(degrees))) * degree);
      point(angle, inner);
      point(angle, outer);
    }
  }
  return r3;
}

bool SetSpeed(uint32_t object, double strength) {
  ITC_NATIVE_RUNNING("sub_8212FCC8 ScreenObject::SetSpeed");
  const schema::ScreenObject obj(object);
  if (obj.running() != 0) {
    return false;
  }
  const double low = LoadSingle(G::zero_address());
  const double high = LoadSingle(G::one_address());
  obj.set_speed_set(1);
  if (strength > high) {
    strength = high;
  } else if (strength < low) {
    strength = low;
  }
  Store(obj.strength_address(), SingleBits(strength));
  return true;
}

uint32_t Release(uint32_t object, uint32_t frame, const ReleaseCalls& calls) {
  ITC_NATIVE_RUNNING("sub_8212F0B8 ScreenObject::Release");
  namespace vo = graphics::video_output;
  const uint32_t local = frame + 80;
  Store(local, vo::LockDevice(calls.video_output(0)));
  const schema::ScreenObject obj(object);
  calls.release(obj.vertex_declaration());
  obj.set_vertex_declaration(0);
  calls.release(obj.texture());
  obj.set_texture(0);
  const uint32_t video_output = calls.video_output(1);
  vo::UnlockDevice(video_output, local);
  return video_output;
}

uint32_t Destroy(uint32_t object, uint32_t frame, const ReleaseCalls& calls) {
  ITC_NATIVE_RUNNING("sub_82132FC8 ScreenObject::~ScreenObject");
  Release(object, frame - 128, calls);
  const uint32_t map = schema::ScreenObject(object).uv_map_address();
  const auto head = MapDestroy(map);
  if (!head) {
    ITC_LOG_ERROR("ScreenObject::~ScreenObject: the map at {:08X} not destroyed", map);
    std::abort();
  }
  return *head;
}

lifted::Result Construct(uint64_t r1, uint64_t r13, uint32_t object, uint32_t width,
                         uint32_t height, uint32_t x, uint32_t y, uint32_t pass, uint32_t key,
                         double f1) {
  ITC_NATIVE_RUNNING("sub_82133000 ScreenObject::ScreenObject");
  // RaceScene::SetUp gives the rectangle in the 360's 1024x576 view (1024 by
  // 576, or 1024 by 288 at y 0 and 288 in split screen). Our 3D view is
  // 1280x720 (app_start_up/scene_target.cpp, no upscale), so the rectangle
  // is mapped onto it: else the nitrous's frame copy, fan and rings covered
  // only the view's top-left 1024x576, centered off the screen's center.
  constexpr uint32_t kGameWidth = 1024, kGameHeight = 576;
  constexpr uint32_t kViewWidth = 1280, kViewHeight = 720;
  width = width * kViewWidth / kGameWidth;
  x = x * kViewWidth / kGameWidth;
  height = height * kViewHeight / kGameHeight;
  y = y * kViewHeight / kGameHeight;
  // The original's 144-byte frame (its back chain stored, as its stwu): the
  // stack pointer the two calls get.
  const uint32_t frame = uint32_t(r1) - 144;
  Store(frame, uint32_t(r1));
  const uint64_t stack = (r1 & 0xFFFFFFFF00000000ull) | frame;
  const schema::ScreenObject view(object);
  Store(view.glow_address(), 0);
  Store(view.second_effect_address(), 0);
  // UvMap::UvMap on the map (its entry: it falls back to the original off
  // the allocation layer), with the original's return address.
  lifted::Args args{stack, r13, {view.uv_map_address(), width, height, x, y, pass, key, 0},
                    {f1}, {}, 0x82133040, object};
  f1 = game::UvMap::Ctor(args).f1;
  const lifted::Result init =
      game::ScreenObject::Init(stack, r13, object, width, height, x, y, pass, key, f1);
  return {object, init.f1};
}

}  // namespace screen_objects
