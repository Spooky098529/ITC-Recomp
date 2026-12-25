// The parts' small draws as plain C++ (docs/functions/car-draw.md: the
// PartsPoints draws of the bumpers, lights, doors, windows, fenders, cabin,
// engine, bonnet and mirrors); see car_draw.h. Every record goes through
// CarPart::Draw's plain C++ (its original from this frame where it
// declines). Built with -ffp-model=strict (CMakeLists.txt): the floats are
// stored as the translated code's single to double to single; the matrix
// work is matrix_math's, noted for frame interpolation as the wrappers note
// the originals' calls.

#include "car_draw/car_draw.h"
#include "cameras/precise_places.h"

#include "base/log.h"
#include "guest.h"
#include "material_passes/material_passes.h"
#include "memory/owner_fields.h"
#include "matrix_math/matrix_math.h"
#include "models/xpr.h"
#include "native/buffers.h"
#include "schema/cameras.h"
#include "schema/car_draw.h"
#include "schema/load_poll.h"
#include "schema/race_states.h"

namespace car_draw {

namespace {

using G = schema::CarDrawGlobals;
using Points = schema::PartsPoints;
using Block = schema::CarDrawBlock;

constexpr uint32_t kCameraPasses = schema::CamerasGlobals::passes_address();
constexpr uint32_t kOne = 0x82000A30;   // 1.0
constexpr uint32_t kZero = 0x82000A34;  // 0.0
constexpr uint32_t kPi = 0x82002240;
constexpr uint32_t kCarPartDraw = 0x820D06F0;

uint32_t Load(uint32_t address) {
  return guest::LoadU32(address);
}
void Store(uint32_t address, uint32_t value) {
  guest::StoreU32(address, value);
}
double Lfs(uint32_t address) {
  return double(guest::LoadFloat(address));
}
void Stfs(uint32_t address, double value) {
  guest::StoreFloat(address, float(value));
}

// The frame `bytes` below `stack`, its back chain written (stwu's).
uint32_t Frame(uint32_t stack, uint32_t bytes) {
  const uint32_t frame = stack - bytes;
  Store(frame, stack);
  return frame;
}

// The block's flag bits (the low word of its +0 doubleword).
uint32_t Bits(uint32_t block) {
  return BlockWord(block, 4);  // the scene model's bytes, looked up once
}

// memcpy (sub_825A7410) from the frame at `sp` returning to `lr`: natively,
// else its original.
void Memcpy(const Calls& calls, uint32_t to, uint32_t from, uint32_t bytes,
            uint32_t sp, uint32_t lr) {
  if (!native::Buffers_Memcpy(to, from, bytes, lr)) {
    calls.memcpy(to, from, bytes, sp, lr);
  }
}

Left Part(const Calls& calls, uint32_t frame, uint32_t part,
          uint32_t view_projection, uint32_t world, uint32_t depth, uint32_t r24, uint32_t r28,
          uint32_t lr) {
  return PartsDrawRecord(calls, frame, part, view_projection, world, depth, r24, r28, lr);
}

// PartModel::SetPair1002Alpha(record's model, its shape, the float at
// `alpha`) from `frame`.
void WindowAlpha(uint32_t record, uint32_t alpha, uint32_t frame) {
  const schema::CarPart part(record);
  const OwnedWords words(record);  // the record's owner looked up once
  const uint32_t shape = words.Load(part.shape_address());
  const double f1 = Lfs(alpha);
  material_passes::SetPair1002Alpha(words.Load(part.model_address()), shape, f1, frame);
}

constexpr uint32_t Record(uint32_t index) {
  return 240 * index;
}

// The word at `address` of a group or record kept in its owner's bytes, as
// guest::LoadU32 gives it, through OwnedWords: under the parts' OwnerScope
// (PartsDrawFrontEnd, PartsDrawRace) with no lookup, rather than out of line
// through the handle's table and layout per word.
uint32_t Owned(uint32_t address) {
  return OwnedWords(address).Load(address);
}

// The parts record the word at `pointer` points to (a group's or the
// block's; the record is the parts object's +108), read as Owned reads.
schema::PartsRecord OwnedRecord(uint32_t pointer) {
  return schema::PartsRecord(Owned(pointer));
}

// The parts object (SceneParts) holding the point block at `points`, as the
// draws under it read its records' words (OwnedWords): its own handle when
// it is one (its view's direct()), else no scope.
struct PartsScope {
  explicit PartsScope(uint32_t points)
      : owner(points - schema::SceneParts(0).points_address()),
        scope(owner, schema::SceneParts(owner).direct(), sizeof(schema::ScenePartsData),
              schema::kScenePartsLayout) {}
  uint32_t owner;
  OwnerScope scope;
};

// The points' tail words (the scene model record, the car record and the
// parts record, in SceneParts' point block) and the parts record's (in the
// parts object's bytes): each read by address went out of line through
// memory::RawHandleLoad. owner_fields::Fields finds each owner once and
// gives the words as that load did; built afresh after every draw (game
// code may run there).
struct PointsTail {
  explicit PointsTail(const Points& points)
      : points(points), words(points.scene_model_record_address(), 12) {}
  uint32_t scene_model_record() const { return words.U32(points.scene_model_record_address()); }
  uint32_t car_record() const { return words.U32(points.car_record_address()); }
  schema::PartsRecord parts_record() const {
    return schema::PartsRecord(words.U32(points.parts_record_address()));
  }
  // The parts record's word at `field` (its address).
  static uint32_t RecordWord(uint32_t field) { return owner_fields::Fields(field, 4).U32(field); }
  Points points;
  owner_fields::Fields words;
};

}  // namespace

Left PartsDrawRecord(const Calls& calls, uint32_t frame, uint32_t part,
                     uint32_t view_projection, uint32_t world, uint32_t depth, uint64_t r24,
                     uint64_t r28, uint32_t lr) {
  const auto draw = CarPartDraw(calls, frame, part, view_projection, world, 0, depth,
                                uint32_t(r24), uint32_t(r28));
  Left left;
  if (!draw) {
    const uint64_t regs[5] = {part, view_projection, world, 0, depth};
    calls.call_r24_r28(kCarPartDraw, regs, 5, frame, lr, r24, r28);
    left.in_ctx = true;
  } else if (draw->queued) {
    left.in_ctx = true;
  } else {
    left.r3 = draw->r3;
  }
  return left;
}

// --- The lights ---

Left PartsDrawFrontBumperLights(const Calls& calls, uint32_t stack,
                                uint32_t group, uint32_t block, uint32_t pass, uint32_t r6,
                                uint32_t caller_r24) {
  ITC_NATIVE_RUNNING("sub_820DE1C8 PartsPoints::DrawFrontBumperLights");
  const uint32_t frame = Frame(stack, kPartsFrame);
  const uint32_t vp = cameras::precise::ActiveViewProjection(pass), world = ActiveMatrix(block);
  auto draw = [&](uint32_t record, uint32_t lr) {
    return Part(calls, frame, group + record, vp, world, 0, caller_r24, r6, lr);
  };
  draw(Record(0), 0x820DE1FC);
  draw(int32_t(r6) == 0 ? Record(1) : Record(2), 0x820DE220);
  if (Bits(block) & 0x1) {
    draw(Record(3), 0x820DE248);
  }
  if (Bits(block) & 0x2) {
    draw(Record(4), 0x820DE270);
  }
  if (Bits(block) & 0x4) {
    draw(Record(5), 0x820DE298);
  }
  WindowAlpha(group + Record(6), Block(block).lights_alpha_address(), frame);
  return draw(Record(6), 0x820DE2C0);
}

Left PartsDrawRearBumperLights(const Calls& calls, uint32_t stack, uint32_t group,
                               uint32_t block, uint32_t pass, uint32_t caller_r24) {
  ITC_NATIVE_RUNNING("sub_820DE3C0 PartsPoints::DrawRearBumperLights");
  const uint32_t frame = Frame(stack, kPartsFrame);
  const uint32_t vp = cameras::precise::ActiveViewProjection(pass), world = ActiveMatrix(block);
  auto draw = [&](uint32_t record, uint32_t lr) {
    return Part(calls, frame, group + record, vp, world, 0, caller_r24, block, lr);
  };
  Left left = draw(Record(0), 0x820DE3F0);
  if (Bits(block) & 0x1) {
    left = draw(Record(1), 0x820DE418);
  }
  if (Bits(block) & 0x10) {
    left = draw(Record(2), 0x820DE440);
  }
  if (Bits(block) & 0x2) {
    left = draw(Record(3), 0x820DE468);
  }
  if (Bits(block) & 0x4) {
    left = draw(Record(4), 0x820DE490);
  }
  return left;
}

Left PartsDrawFenderLights(const Calls& calls, uint32_t stack, uint32_t group,
                           uint32_t block, uint32_t pass, uint32_t r6, uint32_t caller_r24) {
  ITC_NATIVE_RUNNING("sub_820DEDD8 PartsPoints::DrawFenderLights");
  const uint32_t frame = Frame(stack, kPartsFrame);
  const uint32_t vp = cameras::precise::ActiveViewProjection(pass), world = ActiveMatrix(block);
  auto draw = [&](uint32_t record, uint32_t lr) {
    return Part(calls, frame, group + record, vp, world, 0, caller_r24, r6, lr);
  };
  Left left = draw(Record(0), 0x820DEE0C);
  left = draw(int32_t(r6) == 0 ? Record(1) : Record(2), 0x820DEE30);
  if (Bits(block) & 0x2) {
    left = draw(Record(3), 0x820DEE58);
  }
  if (Bits(block) & 0x4) {
    left = draw(Record(4), 0x820DEE80);
  }
  return left;
}

// --- The doors ---

Left PartsDrawDoorPanel(const Calls& calls, bool right, uint32_t stack,
                        uint32_t group, uint32_t block, uint32_t pass, uint32_t caller_r24) {
  if (right) {
    ITC_NATIVE_RUNNING("sub_820DE8C8 PartsPoints::DrawRightDoorPanel");
  } else {
    ITC_NATIVE_RUNNING("sub_820DE6E0 PartsPoints::DrawLeftDoorPanel");
  }
  const uint32_t frame = Frame(stack, kPartsFrame);
  Left left;
  left.r3 = group;
  const Points points(group);
  if (Owned(points.record0_model_address()) == 0) {
    return left;
  }
  const uint32_t vp = cameras::precise::ActiveViewProjection(pass), world = points.door_matrix_address();
  left = Part(calls, frame, group + Record(6), vp, world, 0, caller_r24, block,
              right ? 0x820DE908 : 0x820DE720);
  if ((Bits(block) & (right ? 0x4u : 0x2u)) == 0) {
    return left;
  }
  const uint32_t k =
      Owned(OwnedRecord(points.door_parts_record_address()).door_panel_kind_address());
  return Part(calls, frame, group + (k + 7) * 240, vp, world, 0, caller_r24, block,
              right ? 0x820DE940 : 0x820DE758);
}

Left PartsDrawDoorWindows(const Calls& calls, bool first, uint32_t stack,
                          uint32_t group, uint32_t block, uint32_t pass, uint32_t caller_r24) {
  if (first) {
    ITC_NATIVE_RUNNING("sub_820DE948 PartsPoints::DrawDoorWindows01");
  } else {
    ITC_NATIVE_RUNNING("sub_820DE760 PartsPoints::DrawDoorWindows02");
  }
  const uint32_t frame = Frame(stack, kPartsSmallFrame);
  Left left;
  left.r3 = group;
  const Points points(group);
  if (Owned(points.record0_model_address()) == 0) {
    return left;
  }
  const uint32_t a = first ? Record(4) : Record(2);
  const uint32_t b = first ? Record(5) : Record(3);
  const uint32_t alpha = first ? Block(block).window_alpha_01_address()
                               : Block(block).window_alpha_02_address();
  WindowAlpha(group + a, alpha, frame);
  WindowAlpha(group + b, alpha, frame);
  const uint32_t vp = cameras::precise::ActiveViewProjection(pass), world = points.door_matrix_address();
  Part(calls, frame, group + a, vp, world, 0, caller_r24, 0,
       first ? 0x820DE9AC : 0x820DE7C4);
  return Part(calls, frame, group + b, vp, world, 0, caller_r24, 0,
              first ? 0x820DE9C4 : 0x820DE7DC);
}

Left PartsDrawDoorsBody(const Calls& calls, uint32_t stack, uint32_t group,
                        uint32_t block, uint32_t pass, uint32_t caller_r24) {
  ITC_NATIVE_RUNNING("sub_820DEA88 PartsPoints::DrawDoorsBody");
  const uint32_t frame = Frame(stack, kPartsSmallFrame);
  const uint32_t vp = cameras::precise::ActiveViewProjection(pass), world = ActiveMatrix(block);
  Left left = Part(calls, frame, group + Record(11), vp, world, 0, caller_r24, 0,
                   0x820DEAB8);
  const uint32_t k =
      Owned(OwnedRecord(Points(group).doors_parts_record_address()).doors_body_kind_address());
  if (int32_t(k) >= 11) {
    return left;
  }
  return Part(calls, frame, group + (k + 12) * 240, vp, world, 0, caller_r24, 0,
              0x820DEAE8);
}

Left PartsDrawDoorsWindows(const Calls& calls, uint32_t stack, uint32_t group,
                           uint32_t block, uint32_t pass, uint32_t caller_r24) {
  ITC_NATIVE_RUNNING("sub_820DEAF0 PartsPoints::DrawDoorsWindows");
  const uint32_t frame = Frame(stack, kPartsFrame);
  WindowAlpha(group + Record(0), Block(block).window_alpha_01_address(), frame);
  WindowAlpha(group + Record(1), Block(block).window_alpha_01_address(), frame);
  const uint32_t vp = cameras::precise::ActiveViewProjection(pass), world = ActiveMatrix(block);
  auto draw = [&](uint32_t record, uint32_t lr) {
    return Part(calls, frame, group + record, vp, world, 0, caller_r24, block, lr);
  };
  Left left = draw(Record(0), 0x820DEB48);
  left = draw(Record(1), 0x820DEB60);
  left = draw(Record(2), 0x820DEB78);
  if (Bits(block) & 0x2) {
    const uint32_t k =
        Owned(OwnedRecord(Points(group).doors_parts_record_address()).door_panel_kind_address());
    left = draw((k + 3) * 240, 0x820DEBB0);
  }
  if (Bits(block) & 0x4) {
    const uint32_t k =
        Owned(OwnedRecord(Points(group).doors_parts_record_address()).door_panel_kind_address());
    left = draw((k + 7) * 240, 0x820DEBE8);
  }
  return left;
}

// --- The body ---

Left PartsDrawFendersBody(const Calls& calls, uint32_t stack, uint32_t group,
                          uint32_t block, uint32_t pass, uint32_t caller_r24) {
  ITC_NATIVE_RUNNING("sub_820DED88 PartsPoints::DrawFendersBody");
  const uint32_t frame = Frame(stack, kPartsSmallFrame);
  const uint32_t vp = cameras::precise::ActiveViewProjection(pass), world = ActiveMatrix(block);
  Part(calls, frame, group + Record(5), vp, world, 0, caller_r24, 0, 0x820DEDB8);
  return Part(calls, frame, group + Record(6), vp, world, 0, caller_r24, 0, 0x820DEDD0);
}

Left PartsDrawCabinWindow02(const Calls& calls, uint32_t stack, uint32_t group,
                            uint32_t block, uint32_t pass, uint32_t caller_r24) {
  ITC_NATIVE_RUNNING("sub_820DEF38 PartsPoints::DrawCabinWindow02");
  const uint32_t frame = Frame(stack, kPartsSmallFrame);
  const uint32_t vp = cameras::precise::ActiveViewProjection(pass), world = ActiveMatrix(block);
  if (Bits(block) & 0x8) {
    Part(calls, frame, group + Record(0), vp, world, 0, caller_r24, 0, 0x820DEF74);
  }
  WindowAlpha(group + Record(3), Block(block).window_alpha_02_address(), frame);
  return Part(calls, frame, group + Record(3), vp, world, 0, caller_r24, 0, 0x820DEF9C);
}

Left PartsDrawCabinWindow01(const Calls& calls, uint32_t stack, uint32_t group,
                            uint32_t block, uint32_t pass, uint32_t caller_r24) {
  ITC_NATIVE_RUNNING("sub_820DEFA8 PartsPoints::DrawCabinWindow01");
  const uint32_t frame = Frame(stack, kPartsFrame);
  WindowAlpha(group + Record(2), Block(block).window_alpha_01_address(), frame);
  const uint32_t vp = cameras::precise::ActiveViewProjection(pass), world = ActiveMatrix(block);
  Left left =
      Part(calls, frame, group + Record(2), vp, world, 0, caller_r24, vp, 0x820DEFF0);
  if (Bits(block) & 0x8) {
    left = Part(calls, frame, group + Record(1), vp, world, 0, caller_r24, vp, 0x820DF018);
  }
  return left;
}

Left PartsDrawEngine(const Calls& calls, uint32_t stack, uint32_t group,
                     uint32_t block, uint32_t pass, uint32_t caller_r24) {
  ITC_NATIVE_RUNNING("sub_820DF070 PartsPoints::DrawEngine");
  const uint32_t frame = Frame(stack, kPartsSmallFrame);
  const uint32_t vp = cameras::precise::ActiveViewProjection(pass), world = ActiveMatrix(block);
  Part(calls, frame, group + Record(0), vp, world, 0, caller_r24, 0, 0x820DF09C);
  return Part(calls, frame, group + Record(1), vp, world, 0, caller_r24, 0, 0x820DF0B4);
}

// --- The bumpers and their plates ---

namespace {

// Whether the plate takes the car model's texture: the group's flag set,
// a plate model, the race mode not 7 or 8; then [0x82816E3C] decides.
bool PlateRace(uint32_t group, bool rear) {
  const Points points(group);
  if (int32_t(Owned(rear ? points.rear_plate_set_address()
                         : points.front_plate_set_address())) == 0 ||
      Owned(rear ? points.record6_model_address() : points.record8_model_address()) == 0) {
    return false;
  }
  const int32_t mode = int32_t(schema::RaceStatesGlobals::race_data().race_mode());
  return mode != 7 && mode != 8;
}

// XPR::GetTexture(the scene's XPR, 0): probably a blank plate. Read from the
// XPR's host-order table (models::XprTable, made by XPR::Create) while it
// holds answers, with no byte swaps; else from the XPR's words. The table
// for an address is kept for the process, so the thread keeps the last one
// it found and takes XprTableFor's lock only when the address changes.
uint32_t BlankPlate() {
  const uint32_t xpr = G::scene().plate_xpr_address();
  thread_local uint32_t kept_xpr = 0;
  thread_local const models::XprTable* kept_table = nullptr;
  if (kept_table == nullptr || kept_xpr != xpr) [[unlikely]] {
    kept_table = models::XprTableFor(xpr);
    kept_xpr = xpr;
  }
  if (const models::XprEntries* entries = kept_table->Entries()) [[likely]] {
    return uint32_t(entries->Texture(0));
  }
  return uint32_t(models::XprGetTexture(xpr, 0));
}

}  // namespace

Left PartsDrawFrontBumper(const Calls& calls, uint32_t stack, uint32_t group,
                          uint32_t block, uint32_t pass, uint32_t caller_r24) {
  ITC_NATIVE_RUNNING("sub_820DF308 PartsPoints::DrawFrontBumper");
  const uint32_t frame = Frame(stack, kPartsSmallFrame);
  const uint32_t vp = cameras::precise::ActiveViewProjection(pass), world = ActiveMatrix(block);
  Left left =
      Part(calls, frame, group + Record(7), vp, world, 0, caller_r24, 0, 0x820DF338);
  const Points points(group);
  bool blank = true;
  if (PlateRace(group, false)) {
    blank = G::plate_blank() != 0;
  } else if (Owned(points.record8_model_address()) == 0) {
    return left;
  }
  if (blank) {
    const uint32_t texture = BlankPlate();
    Store(Owned(points.record8_model_address()) + 456, texture);
  } else {
    const uint32_t texture = Owned(points.front_plate_texture_address());
    Store(Owned(points.record8_model_address()) + 456, texture);
  }
  Store(Owned(points.record8_model_address()) + 432, 1);
  const uint32_t k = Load(Owned(points.front_car_record_address()) + 3684);
  left = Part(calls, frame, group + (k + 8) * 240, vp, world, 0, caller_r24, 0, 0x820DF3FC);
  Store(Owned(points.record8_model_address()) + 432, 0);
  return left;
}

Left PartsDrawRearBumper(const Calls& calls, uint32_t stack, uint32_t group,
                         uint32_t block, uint32_t pass, uint32_t caller_r24) {
  ITC_NATIVE_RUNNING("sub_820DF458 PartsPoints::DrawRearBumper");
  const uint32_t frame = Frame(stack, kPartsSmallFrame);
  const uint32_t vp = cameras::precise::ActiveViewProjection(pass), world = ActiveMatrix(block);
  Part(calls, frame, group + Record(5), vp, world, 0, caller_r24, 0, 0x820DF488);
  // Unlike the front's, with no plate model (+1444 0) this still writes
  // guest words 456 and 432, as the original.
  const Points points(group);
  if (PlateRace(group, true) && G::plate_blank() == 0) {
    const uint32_t texture = Owned(points.rear_plate_texture_address());
    Store(Owned(points.record6_model_address()) + 456, texture);
  } else {
    const uint32_t texture = BlankPlate();
    Store(Owned(points.record6_model_address()) + 456, texture);
  }
  Store(Owned(points.record6_model_address()) + 432, 1);
  const Left left =
      Part(calls, frame, group + Record(6), vp, world, 0, caller_r24, 0, 0x820DF558);
  Store(Owned(points.record6_model_address()) + 432, 0);
  return left;
}

// --- The bonnet ---

Left PartsDrawBonnet(const Calls& calls, uint32_t stack, uint32_t group,
                     uint32_t block, uint32_t pass, uint32_t caller_r24) {
  ITC_NATIVE_RUNNING("sub_820E0998 PartsPoints::DrawBonnet");
  const uint32_t frame = Frame(stack, kPartsBonnetFrame);
  Left left;
  left.r3 = group;
  if (Owned(Points(group).record0_model_address()) == 0) {
    return left;
  }
  uint32_t world = ActiveMatrix(block);
  if (int32_t(G::scene().model_set()) == 0) {
    // The front end: the bonnet opened about its hinge.
    double angle = double(Block(block).bonnet_angle());
    const double low = Lfs(kZero);
    if (angle < low) {
      angle = low;
    }
    const double high = Lfs(kPi);
    if (angle > high) {
      angle = high;
    }
    // The identity (stvx: to the 16-byte boundary), then doubleword by
    // doubleword into +160.
    const uint32_t identity = (frame + 96) & ~0xFu;
    for (uint32_t i = 0; i < 16; i++) {
      Store(identity + 4 * i, i % 5 == 0 ? 0x3F800000u : 0);
    }
    for (uint32_t i = 0; i < 64; i += 8) {
      const uint32_t hi = Load(frame + 96 + i);
      const uint32_t lo = Load(frame + 96 + i + 4);
      Store(frame + 160 + i, hi);
      Store(frame + 160 + i + 4, lo);
    }
    Stfs(frame + 80, angle);
    matrix_math::RotateX(frame + 160, frame + 160, frame + 80, frame - 80);
    Memcpy(calls, frame + 416, group + 16, 64, frame, 0x820E0A80);
    Memcpy(calls, frame + 352, group + 80, 64, frame, 0x820E0A90);
    const double one = Lfs(kOne);
    auto ws = [&](uint32_t m) {
      for (uint32_t at = 12; at < 64; at += 16) {
        Stfs(m + at, one);
      }
    };
    auto multiply = [&](uint32_t out, uint32_t a, uint32_t b, uint32_t lr) {
      matrix_math::Multiply(out, a, b);
    };
    auto copy = [&](uint32_t to, uint32_t from, uint32_t lr) { matrix_math::Copy(to, from); };
    ws(frame + 96);
    multiply(frame + 96, frame + 352, frame + 160, 0x820E0AB8);
    ws(frame + 224);
    multiply(frame + 224, frame + 96, frame + 416, 0x820E0AD8);
    copy(frame + 160, frame + 224, 0x820E0AE4);
    ws(frame + 288);
    multiply(frame + 288, frame + 160, ActiveMatrix(block), 0x820E0B04);
    copy(frame + 160, frame + 288, 0x820E0B10);
    world = frame + 160;
  }
  return Part(calls, frame, group + Record(1), cameras::precise::ActiveViewProjection(pass), world, 0, caller_r24, 0,
              0x820E0B30);
}

// --- The doors and the headlights' pop-up: matrices kept for later draws ---

namespace {

// The identity's four rows (vupkd3d of zeros and its shuffles) stored at
// +96 as stvx stores them, then the 64 bytes from +96 copied doubleword by
// doubleword to `to`.
void IdentityTo(uint32_t frame, uint32_t to) {
  const uint32_t identity = (frame + 96) & ~0xFu;
  for (uint32_t i = 0; i < 16; i++) {
    Store(identity + 4 * i, i % 5 == 0 ? 0x3F800000u : 0);
  }
  for (uint32_t i = 0; i < 64; i += 8) {
    const uint32_t hi = Load(frame + 96 + i);
    const uint32_t lo = Load(frame + 96 + i + 4);
    Store(to + i, hi);
    Store(to + i + 4, lo);
  }
}

// The 1.0 w's (f31) of the matrix at `m`, stored before it's written.
void Ws(uint32_t m, double one) {
  for (uint32_t at = 12; at < 64; at += 16) {
    Stfs(m + at, one);
  }
}

// Matrix::Multiply and Matrix::Copy, noted as their wrappers note the
// originals' calls returning to `lr`.
void NotedMultiply(uint32_t out, uint32_t a, uint32_t b, uint32_t lr) {
  matrix_math::Multiply(out, a, b);
}
void NotedCopy(uint32_t to, uint32_t from, uint32_t lr) {
  matrix_math::Copy(to, from);
}

// The doors' call sites (the right door's code is the left's with an fneg
// more in each path, so its addresses run 0x2F8 or 0x2FC on).
struct DoorSites {
  uint32_t node_memcpy[2], node_multiply[2];  // the normal door's
  uint32_t scissor_memcpy[2], scissor_multiply[2];
  uint32_t copy, multiply, copy_back, draws[3];
};
constexpr DoorSites kLeftDoor{{0x820E0C40, 0x820E0C50}, {0x820E0C7C, 0x820E0C9C},
                              {0x820E0D18, 0x820E0D28}, {0x820E0D54, 0x820E0D74},
                              0x820E0D84,               0x820E0DA4,
                              0x820E0DB0,               {0x820E0DCC, 0x820E0DF8, 0x820E0E28}};
constexpr DoorSites kRightDoor{{0x820E0F3C, 0x820E0F4C}, {0x820E0F78, 0x820E0F98},
                               {0x820E1018, 0x820E1028}, {0x820E1054, 0x820E1074},
                               0x820E1084,               0x820E10A4,
                               0x820E10B0,               {0x820E10CC, 0x820E10F8, 0x820E1128}};

}  // namespace

Left PartsDrawDoor(const Calls& calls, bool right, uint32_t stack,
                   uint32_t group, uint32_t block, uint32_t pass, uint32_t caller_r24) {
  if (right) {
    ITC_NATIVE_RUNNING("sub_820E0E38 PartsPoints::DrawRightDoor");
  } else {
    ITC_NATIVE_RUNNING("sub_820E0B40 PartsPoints::DrawLeftDoor");
  }
  const DoorSites& sites = right ? kRightDoor : kLeftDoor;
  const uint32_t frame = Frame(stack, kPartsDoorFrame);
  Left left;
  left.r3 = group;
  // The angles: the turn (theta) and the scissor door's lift (phi), each
  // into [0.0, pi] (a NaN stays).
  const Block view(block);
  double theta = double(right ? view.right_door_theta() : view.left_door_theta());
  double phi = double(right ? view.right_door_phi() : view.left_door_phi());
  const Points points(group);
  if (Owned(points.record0_model_address()) == 0) {
    return left;
  }
  const double low = Lfs(kZero);
  if (theta < low) {
    theta = low;
  }
  const double high = Lfs(kPi);
  if (theta > high) {
    theta = high;
  }
  if (phi < low) {
    phi = low;
  }
  if (phi > high) {
    phi = high;
  }
  // The right door turns the other way.
  const double turn = right ? -theta : theta;
  const bool scissor = int32_t(Load(Owned(points.door_car_record_address()) + 3688)) != 0;
  uint32_t product;
  if (!scissor) {
    // dl**_rot_00's inverse x the turn about y x its matrix.
    IdentityTo(frame, frame + 480);
    Stfs(frame + 80, turn);
    matrix_math::RotateY(frame + 480, frame + 480, frame + 80, frame - 80);
    Memcpy(calls, frame + 608, group + 16, 64, frame, sites.node_memcpy[0]);
    Memcpy(calls, frame + 544, group + 80, 64, frame, sites.node_memcpy[1]);
    const double one = Lfs(kOne);
    Ws(frame + 96, one);
    NotedMultiply(frame + 96, frame + 544, frame + 480, sites.node_multiply[0]);
    Ws(frame + 416, one);
    NotedMultiply(frame + 416, frame + 96, frame + 608, sites.node_multiply[1]);
    product = frame + 416;
  } else {
    // Probably a scissor door: lifted about x by -phi, then turned, about
    // dl**_rot_01 (record 1's matrices).
    IdentityTo(frame, frame + 288);
    Stfs(frame + 80, -phi);
    matrix_math::RotateX(frame + 288, frame + 288, frame + 80, frame - 80);
    Stfs(frame + 80, turn);
    matrix_math::RotateY(frame + 288, frame + 288, frame + 80, frame - 80);
    Memcpy(calls, frame + 544, group + 256, 64, frame, sites.scissor_memcpy[0]);
    Memcpy(calls, frame + 608, group + 320, 64, frame, sites.scissor_memcpy[1]);
    const double one = Lfs(kOne);
    Ws(frame + 160, one);
    NotedMultiply(frame + 160, frame + 608, frame + 288, sites.scissor_multiply[0]);
    Ws(frame + 352, one);
    NotedMultiply(frame + 352, frame + 160, frame + 544, sites.scissor_multiply[1]);
    product = frame + 352;
  }
  // The door's matrix (+6016, read by the later door draws and the mirror):
  // that times the block's world.
  const uint32_t door = points.door_matrix_address();
  NotedCopy(door, product, sites.copy);
  Ws(frame + 224, Lfs(kOne));
  NotedMultiply(frame + 224, door, ActiveMatrix(block), sites.multiply);
  NotedCopy(door, frame + 224, sites.copy_back);
  // The handle, the normal or scissor door, and the panel's design k (below
  // 11, signed). r28 is the pass here.
  const uint32_t vp = cameras::precise::ActiveViewProjection(pass);
  Part(calls, frame, group + Record(11), vp, door, 0, caller_r24, pass, sites.draws[0]);
  const bool lambo = int32_t(Load(Owned(points.door_car_record_address()) + 3688)) != 0;
  left = Part(calls, frame, group + (lambo ? Record(13) : Record(12)), vp, door, 0,
              caller_r24, pass, sites.draws[1]);
  const uint32_t k =
      Owned(OwnedRecord(points.door_parts_record_address()).doors_body_kind_address());
  if (int32_t(k) >= 11) {
    return left;
  }
  return Part(calls, frame, group + (k + 14) * 240, vp, door, 0, caller_r24, pass,
              sites.draws[2]);
}

Left PartsDrawHeadlightBody(const Calls& calls, uint32_t stack, uint32_t group,
                            uint32_t block, uint32_t pass, uint32_t caller_r24) {
  ITC_NATIVE_RUNNING("sub_820E13E0 PartsPoints::DrawHeadlightBody");
  const uint32_t frame = Frame(stack, kPartsHeadlightBodyFrame);
  Left left;
  left.r3 = group;
  const Points points(group);
  if (Owned(points.record0_model_address()) == 0) {
    return left;
  }
  // The pop-up's matrix (+3120, read by DrawHeadlights later in the pass):
  // hl_**'s inverse x the turn about x by -angle x its matrix x the block's
  // world.
  const uint32_t popup = points.headlights_popup_matrix_address();
  const Block view(block);
  uint32_t product;
  if (int32_t(view.popup_set()) != 0) {
    // The angle the block's +692 into [0.0, the node's own angle +3184].
    IdentityTo(frame, frame + 480);
    double angle = double(view.popup_angle());
    const double low = Lfs(kZero);
    if (angle < low) {
      angle = low;
    }
    const double top = double(points.headlights_popup_max());
    if (top < angle) {
      angle = top;
    }
    Stfs(frame + 80, -angle);
    matrix_math::RotateX(frame + 480, frame + 480, frame + 80, frame - 80);
    Memcpy(calls, frame + 672, group + 16, 64, frame, 0x820E14C0);
    Memcpy(calls, frame + 544, group + 80, 64, frame, 0x820E14D0);
    const double one = Lfs(kOne);
    Ws(frame + 96, one);
    NotedMultiply(frame + 96, frame + 544, frame + 480, 0x820E14F8);
    Ws(frame + 288, one);
    NotedMultiply(frame + 288, frame + 96, frame + 672, 0x820E1518);
    NotedCopy(popup, frame + 288, 0x820E1528);
    Ws(frame + 416, one);
    NotedMultiply(frame + 416, popup, ActiveMatrix(block), 0x820E1548);
    product = frame + 416;
  } else {
    // Up (+3184) while the lights are off, down (0.0) with the low or high
    // beams (bits 0x1, 0x40).
    IdentityTo(frame, frame + 608);
    double angle = double(points.headlights_popup_max());
    const uint32_t bits = Bits(block);
    if ((bits & 0x1) != 0 || (bits & 0x40) != 0) {
      angle = Lfs(kZero);
    }
    Stfs(frame + 80, -angle);
    matrix_math::RotateX(frame + 608, frame + 608, frame + 80, frame - 80);
    Memcpy(calls, frame + 544, group + 16, 64, frame, 0x820E15D8);
    Memcpy(calls, frame + 672, group + 80, 64, frame, 0x820E15E8);
    const double one = Lfs(kOne);
    Ws(frame + 352, one);
    NotedMultiply(frame + 352, frame + 672, frame + 608, 0x820E1610);
    Ws(frame + 160, one);
    NotedMultiply(frame + 160, frame + 352, frame + 544, 0x820E1630);
    NotedCopy(popup, frame + 160, 0x820E1640);
    Ws(frame + 224, one);
    NotedMultiply(frame + 224, popup, ActiveMatrix(block), 0x820E1660);
    product = frame + 224;
  }
  NotedCopy(popup, product, 0x820E166C);
  // hlmg**_shape with it; r28 is the pass here.
  return Part(calls, frame, group + Record(12), cameras::precise::ActiveViewProjection(pass), popup, 0, caller_r24, pass,
              0x820E1684);
}

// --- The mirrors and the spoiler: drawn, then into the shadow's depth ---

Left PartsDrawShadowed(const Calls& calls, bool mirror, uint32_t stack,
                       uint32_t record, uint32_t pass, uint32_t world, uint32_t caller_r24) {
  if (mirror) {
    ITC_NATIVE_RUNNING("sub_820E1138 PartsPoints::DrawMirror");
  } else {
    ITC_NATIVE_RUNNING("sub_820E1260 PartsPoints::DrawWithShadow");
  }
  struct Sites {
    uint32_t draw, memcpy, multiply, copy, depth;
  };
  constexpr Sites kMirror{0x820E1164, 0x820E11D8, 0x820E1200, 0x820E120C, 0x820E1248};
  constexpr Sites kShadow{0x820E1288, 0x820E12FC, 0x820E1324, 0x820E1330, 0x820E136C};
  const Sites& sites = mirror ? kMirror : kShadow;
  const uint32_t frame = Frame(stack, kPartsShadowFrame);
  Left left = Part(calls, frame, record, cameras::precise::ActiveViewProjection(pass), world, 0, caller_r24, world,
                   sites.draw);
  const schema::CarScene scene = G::scene();
  const uint32_t camera = kCameraPasses + scene.pass_parts_shadow_camera() * schema::CameraPass::kSize;
  if (camera == 0 || int32_t(schema::CameraPass(camera).enabled()) == 0) {
    return left;
  }
  if ((scene.pass_mask() & 0x100) == 0) {
    return left;
  }
  Memcpy(calls, frame + 144, cameras::precise::ActiveViewProjection(camera), 64, frame, sites.memcpy);
  const double one = Lfs(kOne);
  for (uint32_t at = 92; at < 144; at += 16) {
    Stfs(frame + at, one);
  }
  const uint32_t light_matrix = scene.pass_light_matrix_address();
  matrix_math::Multiply(frame + 80, light_matrix, frame + 144);
  matrix_math::Copy(frame + 144, frame + 80);
  const uint32_t key = scene.pass_parts_shadow_key();
  scene.set_pass_saved_depth_key(G::depth_key());
  scene.set_pass_saved_other_key(G::other_key());
  G::set_depth_key(key);
  G::set_other_key(key);
  left = Part(calls, frame, record, frame + 144, world, 1, caller_r24, world, sites.depth);
  const uint32_t other = scene.pass_saved_other_key();
  const uint32_t depth = scene.pass_saved_depth_key();
  G::set_other_key(other);
  G::set_depth_key(depth);
  return left;
}

// --- The parts' top ---

namespace {

// The parts' point block's groups (pb + offset; docs/functions/car-draw.md's
// rows of DrawFrontEnd and DrawRace) and its pointers.
constexpr uint32_t kFrontBumper = 0, kCooling = 2656, kRearBumper = 2896, kSkirts = 4592;
constexpr uint32_t kSpoiler = 4832, kSpoilerLight = 5072, kSpoilerLight01 = 5312;
constexpr uint32_t kBonnet = 5552, kLeftDoorGroup = 6032, kRightDoorGroup = 12128, kDoors = 18224;
constexpr uint32_t kLeftMirror = 23760, kRightMirror = 24000, kMirror = 24240;
constexpr uint32_t kHeadlights = 24480, kTailLights = 27680, kTailBody = 31040;
constexpr uint32_t kFenders = 31280, kCabin = 32960, kCabinBody = 33920, kEngine = 34160;
constexpr uint32_t kMuffler = 35856, kShadows = 36096;

}  // namespace

Left PartsDrawFrontEnd(const Calls& calls, uint32_t stack, uint32_t points,
                       uint32_t block, uint32_t caller_r24) {
  ITC_NATIVE_RUNNING("sub_820E2448 PartsPoints::DrawFrontEnd");
  const uint32_t frame = Frame(stack, kPartsFrontEndFrame);
  const PartsScope parts_scope(points);  // the records' owner, found once
  // Camera pass 0, whatever the scene's pass; r28 the block's world.
  const uint32_t pass = kCameraPasses, world = ActiveMatrix(block);
  const Points block_points(points);
  const Block view(block);
  uint32_t r24 = caller_r24;
  auto part = [&](uint32_t at, uint32_t lr) {
    return Part(calls, frame, points + at, cameras::precise::ActiveViewProjection(pass), world, 0, r24, world, lr);
  };
  part(kCooling, 0x820E2480);
  PartsDrawEngine(calls, frame, points + kEngine, block, pass, r24);
  part(kMuffler, 0x820E24B0);
  PartsDrawFrontBumper(calls, frame, points + kFrontBumper, block, pass, r24);
  PartsDrawBonnet(calls, frame, points + kBonnet, block, pass, r24);
  PartsDrawFendersBody(calls, frame, points + kFenders, block, pass, r24);
  part(kCabinBody, 0x820E2500);
  PartsDrawDoor(calls, false, frame, points + kLeftDoorGroup, block, pass, r24);
  PartsDrawDoor(calls, true, frame, points + kRightDoorGroup, block, pass, r24);
  part(kSkirts, 0x820E2540);
  // A compare of the car record's +3688 whose result isn't used.
  (void)Load(Owned(block_points.car_record_address()) + 3688);
  // The mirrors, each with a copy of its door's matrix at +80.
  Memcpy(calls, frame + 80, Points(points + kLeftDoorGroup).door_matrix_address(), 64,
         frame, 0x820E2564);
  PartsDrawShadowed(calls, true, frame, points + kLeftMirror, pass, frame + 80, r24);
  Memcpy(calls, frame + 80, Points(points + kRightDoorGroup).door_matrix_address(),
         64, frame, 0x820E2588);
  PartsDrawShadowed(calls, true, frame, points + kRightMirror, pass, frame + 80, r24);
  // r24 the rear bumper's group from here on (the original keeps it there).
  r24 = points + kRearBumper;
  PartsDrawRearBumper(calls, frame, points + kRearBumper, block, pass, r24);
  PartsDrawShadowed(calls, false, frame, points + kSpoiler, pass, world, r24);
  PartsDrawHeadlightBody(calls, frame, points + kHeadlights, block, pass, r24);
  part(kTailBody, 0x820E25EC);
  if (int32_t(view.word_728()) == 0) {
    PartsDrawDoorWindows(calls, false, frame, points + kLeftDoorGroup, block, pass, r24);
    PartsDrawDoorWindows(calls, false, frame, points + kRightDoorGroup, block, pass, r24);
  }
  if (Bits(block) & 0x8) {
    part(kSpoilerLight01, 0x820E2640);
  }
  PartsDrawCabinWindow02(calls, frame, points + kCabin, block, pass, r24);
  if (int32_t(view.word_728()) == 0) {
    PartsDrawDoorWindows(calls, true, frame, points + kLeftDoorGroup, block, pass, r24);
    PartsDrawDoorWindows(calls, true, frame, points + kRightDoorGroup, block, pass, r24);
  }
  PartsDrawCabinWindow01(calls, frame, points + kCabin, block, pass, r24);
  PartsDrawFenderLights(
      calls, frame, points + kFenders, block, pass,
      Owned(OwnedRecord(block_points.parts_record_address()).unknown_56_address()), r24);
  if (Bits(block) & 0x8) {
    part(kSpoilerLight, 0x820E26DC);
  }
  PartsDrawDoorPanel(calls, false, frame, points + kLeftDoorGroup, block, pass, r24);
  PartsDrawDoorPanel(calls, true, frame, points + kRightDoorGroup, block, pass, r24);
  PartsDrawFrontBumperLights(
      calls, frame, points + kFrontBumper, block, pass,
      Owned(OwnedRecord(block_points.parts_record_address()).unknown_56_address()), r24);
  PartsDrawTailLights(calls, frame, points + kTailLights, block, pass, r24, world);
  PartsDrawRearBumperLights(calls, frame, points + kRearBumper, block, pass, r24);
  // The headlights: r7 the parts record's +32, r6 the car record's +0.
  const schema::PartsRecord parts_record = OwnedRecord(block_points.parts_record_address());
  const uint32_t car_record = Owned(block_points.car_record_address());
  const uint64_t sub = Owned(parts_record.headlight_color_address());
  const uint64_t index = Load(car_record);
  return PartsDrawHeadlights(calls, frame, points + kHeadlights, block, pass, index, sub,
                             r24);
}

Left PartsDrawRace(const Calls& calls, uint32_t stack, uint32_t points,
                   uint32_t block, uint32_t caller_r24) {
  ITC_NATIVE_RUNNING("sub_820E2760 PartsPoints::DrawRace");
  const uint32_t frame = Frame(stack, kPartsRaceFrame);
  const PartsScope parts_scope(points);  // the records' owner, found once
  // The scene's current camera pass (0 when disabled: its view-projection
  // read from address 144, as the original).
  const uint32_t index = G::scene().pass_camera();
  uint32_t pass = kCameraPasses + index * schema::CameraPass::kSize;
  if (pass == 0 || int32_t(schema::CameraPass(pass).enabled()) == 0) {
    pass = 0;
  }
  // r6 for the shadows (1 for kind 2; not read there).
  const Points block_points(points);
  (void)Load(PointsTail(block_points).scene_model_record());
  PartsDrawShadows(calls, frame, points + kShadows, block);
  const uint32_t world = ActiveMatrix(block);
  uint32_t r24 = caller_r24;
  auto part = [&](uint32_t at, uint32_t lr) {
    return Part(calls, frame, points + at, cameras::precise::ActiveViewProjection(pass), world, 0, r24, world, lr);
  };
  part(kCooling, 0x820E27F4);
  PartsDrawEngine(calls, frame, points + kEngine, block, pass, r24);
  part(kMuffler, 0x820E2824);
  PartsDrawFrontBumper(calls, frame, points + kFrontBumper, block, pass, r24);
  PartsDrawBonnet(calls, frame, points + kBonnet, block, pass, r24);
  PartsDrawFendersBody(calls, frame, points + kFenders, block, pass, r24);
  part(kCabinBody, 0x820E2874);
  part(kSkirts, 0x820E288C);
  PartsDrawDoorsBody(calls, frame, points + kDoors, block, pass, r24);
  PartsDrawShadowed(calls, false, frame, points + kMirror, pass, world, r24);
  PartsDrawRearBumper(calls, frame, points + kRearBumper, block, pass, r24);
  PartsDrawShadowed(calls, false, frame, points + kSpoiler, pass, world, r24);
  PartsDrawHeadlightBody(calls, frame, points + kHeadlights, block, pass, r24);
  part(kTailBody, 0x820E2900);
  if (Bits(block) & 0x8) {
    part(kSpoilerLight01, 0x820E2928);
  }
  // r24 the cabin's group from here on (the original keeps it there).
  r24 = points + kCabin;
  PartsDrawCabinWindow02(calls, frame, points + kCabin, block, pass, r24);
  PartsDrawCabinWindow01(calls, frame, points + kCabin, block, pass, r24);
  PartsDrawDoorsWindows(calls, frame, points + kDoors, block, pass, r24);
  PartsDrawFenderLights(
      calls, frame, points + kFenders, block, pass,
      PointsTail::RecordWord(PointsTail(block_points).parts_record().unknown_56_address()), r24);
  if (Bits(block) & 0x8) {
    part(kSpoilerLight, 0x820E29A8);
  }
  // The headlights before the front bumper's lights here: r7 the parts
  // record's +32, r6 the car record's +0.
  uint64_t sub, color;
  {
    const PointsTail tail(block_points);
    sub = PointsTail::RecordWord(tail.parts_record().headlight_color_address());
    color = Load(tail.car_record());
  }
  PartsDrawHeadlights(calls, frame, points + kHeadlights, block, pass, color, sub, r24);
  PartsDrawFrontBumperLights(
      calls, frame, points + kFrontBumper, block, pass,
      PointsTail::RecordWord(PointsTail(block_points).parts_record().unknown_56_address()), r24);
  PartsDrawTailLights(calls, frame, points + kTailLights, block, pass, r24, world);
  return PartsDrawRearBumperLights(calls, frame, points + kRearBumper, block, pass, r24);
}

Left ScenePartsDraw(const Calls& calls, uint32_t stack, uint64_t parts,
                    uint32_t block, uint32_t caller_r24) {
  ITC_NATIVE_RUNNING("sub_820E2EE8 SceneParts::Draw");
  const uint32_t object = uint32_t(parts);
  const uint32_t set = schema::SceneParts(object).scene().model_set();
  if (set == 0) {
    return PartsDrawFrontEnd(calls, stack, schema::SceneParts(object).points_address(), block, caller_r24);
  }
  if (set == 1) {
    return PartsDrawRace(calls, stack, schema::SceneParts(object).points_address(), block, caller_r24);
  }
  Left left;
  left.r3 = parts;
  return left;
}

}  // namespace car_draw
