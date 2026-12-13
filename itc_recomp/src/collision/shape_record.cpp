// The shape record's bounds, motion, placement and translation
// (docs/functions/collision.md): see collision.h.

#include "collision/collision.h"

#include "car_physics/float_ops.h"

#include "base/log.h"
#include "guest.h"
#include "matrix_math/matrix_math.h"
#include "memory/c_runtime_heap.h"
#include "schema/collision.h"
#include "vehicle_accessors/vectors.h"

#include <bit>
#include <cstddef>
#include <cstring>

namespace collision {

using namespace car_physics::ops;
namespace vl = vector_library;

using Record = schema::CollisionShape;

namespace {

// fneg between an lfs and an stfs: the word's sign bit flipped (a host
// box's center read in place: vector_library::LoadWord).
void NegateWord(uint32_t from, uint32_t to) {
  vl::StoreWord(to, vl::LoadWord(from) ^ 0x80000000u);
}

// The record's words (+0 to +111: the copies, the bounds, the motion) found
// once: a collision object's record lies in the collision world's host
// block, in the guest's byte order (its shape_record bytes), so each word
// read through the view was a raw host-object access.
constexpr uint32_t kRecordWords = 112;
// Its fields' offsets (schema::CollisionShape's: the copies, the bounds'
// min and max, the motion's first row).
constexpr uint32_t kPrevious = 4, kCurrent = 8, kMin = 16, kMax = 32, kMotionRow0 = 48;

// A host box's float at `offset` (its named host-order floats: the center
// +48 to +63, the axes +64 to +111), as a word read by address gives it.
float BoxFloat(const schema::BoxShapeData* d, uint32_t offset) {
  float v;
  std::memcpy(&v, reinterpret_cast<const uint8_t*>(d) + offset, 4);
  return v;
}
constexpr uint32_t kBoxCenter = 48, kBoxAxes = 64;
static_assert(offsetof(schema::BoxShapeData, center_x) == kBoxCenter &&
              offsetof(schema::BoxShapeData, center_w) == kBoxCenter + 12 &&
              offsetof(schema::BoxShapeData, axis0_x) == kBoxAxes);
// A host box's center as a host vector (its four floats).
vl::Vector BoxCenter(const schema::BoxShapeData* d) {
  vl::Vector v;
  std::memcpy(&v, reinterpret_cast<const uint8_t*>(d) + kBoxCenter, sizeof(v));
  return v;
}

// MotionRow with both copies host boxes (every one in play): the centers
// read as members and the library's host overloads on them, the stack
// frame's words (`frame` + 80 to + 159) and the record's translation row
// written with the same final words as the address steps below write (each
// of those writes all four words of its output; no stack word or record
// word written here is one of the boxes', so the reads see the same
// values), in the same order for the record's row.
void MotionRowHost(const vl::GuestWords& r, uint32_t frame,
                   const schema::BoxShapeData* previous,
                   const schema::BoxShapeData* current) {
  constexpr uint32_t kMotionTranslation = 96;
  const vl::Vector current_center = BoxCenter(current);
  vl::Vector difference;
  vl::Vec3Difference(difference, current_center, BoxCenter(previous));
  vl::StoreVector(frame + 144, difference);
  CopyWord(frame + 144 + 0, frame + 80);
  CopyWord(frame + 144 + 8, frame + 88);
  CopyWord(frame + 144 + 4, frame + 84);
  CopyWord(kOne, frame + 92);
  // Vec4::Copy into the record's row: each word read, then written.
  for (uint32_t i = 0; i < 16; i += 4) {
    r.SetU(kMotionTranslation + i, guest::LoadU32(frame + 80 + i));
  }
  auto negated = [current](uint32_t at) {
    return std::bit_cast<uint32_t>(BoxFloat(current, kBoxCenter + at)) ^ 0x80000000u;
  };
  vl::StoreWord(frame + 96, negated(0));
  vl::StoreWord(frame + 104, negated(8));
  vl::StoreWord(frame + 100, negated(4));
  CopyWord(kZero, frame + 108);
  // The rotation (+48, the translation row +96 just written among its rows).
  vl::Mat4 m;
  for (uint32_t i = 0; i < 64; i += 4) {
    const uint32_t word = r.U(kMotionRow0 + i);
    std::memcpy(reinterpret_cast<uint8_t*>(&m) + i, &word, 4);
  }
  vl::Vector turned;
  vl::MatrixTransformPoint(turned, m, vl::LoadVector(frame + 96));
  vl::StoreVector(frame + 128, turned);
  vl::Vector sum;
  vl::Vec3Sum(sum, vl::LoadVector(frame + 128), current_center);
  vl::StoreVector(frame + 144, sum);
  CopyWord(frame + 144 + 0, frame + 112);
  CopyWord(kOne, frame + 124);
  CopyWord(frame + 144 + 8, frame + 120);
  CopyWord(frame + 144 + 4, frame + 116);
  for (uint32_t i = 0; i < 16; i += 4) {
    r.SetU(kMotionTranslation + i, guest::LoadU32(frame + 112 + i));
  }
}

// The motion's translation row (+96), as UpdateMotion and Translate work it
// out: first the change of the center (w 1.0), then the rotation +48 applied
// to minus the current center, plus the current center (w 1.0); through
// `frame` + 80 to + 159.
void MotionRow(uint32_t record, uint32_t frame) {
  // The record's words found once; its copies' words read where the view
  // read them.
  const vl::GuestWords r(record, kRecordWords);
  constexpr uint32_t kMotionTranslation = 96;
  {
    const schema::BoxShapeData* previous = schema::BoxShape(r.U(kPrevious)).direct();
    const schema::BoxShapeData* current = schema::BoxShape(r.U(kCurrent)).direct();
    if (previous && current) [[likely]] {
      MotionRowHost(r, frame, previous, current);
      return;
    }
  }
  auto center = [&r](uint32_t at) { return schema::BoxShape(r.U(at)).center_x_address(); };
  const uint32_t previous = center(kPrevious);
  const uint32_t current = center(kCurrent);
  vl::Vec3Difference(frame + 144, current, previous);
  CopyWord(frame + 144 + 0, frame + 80);
  CopyWord(frame + 144 + 8, frame + 88);
  CopyWord(frame + 144 + 4, frame + 84);
  CopyWord(kOne, frame + 92);
  vl::Vec4Copy(record + kMotionTranslation, frame + 80);
  const uint32_t now = center(kCurrent);
  NegateWord(now + 0, frame + 96);
  NegateWord(now + 8, frame + 104);
  NegateWord(now + 4, frame + 100);
  CopyWord(kZero, frame + 108);
  vl::MatrixTransformPoint(frame + 128, record + kMotionRow0, frame + 96);
  vl::Vec3Sum(frame + 144, frame + 128, center(kCurrent));
  CopyWord(frame + 144 + 0, frame + 112);
  CopyWord(kOne, frame + 124);
  CopyWord(frame + 144 + 8, frame + 120);
  CopyWord(frame + 144 + 4, frame + 116);
  vl::Vec4Copy(record + kMotionTranslation, frame + 112);
}

}  // namespace

void CollisionShapeUpdateBounds(uint32_t record) {
  ITC_NATIVE_RUNNING("sub_820BAC00 CollisionShape::UpdateBounds");
  // The record's words and the two centers each found once (the same loads
  // and stores in the same order; each center read again after the store,
  // as before).
  const vl::GuestWords r(record, kRecordWords);
  const uint32_t previous_box = r.U(kPrevious);
  const uint32_t current_box = r.U(kCurrent);
  // Both copies host boxes (every one in play): their centers read as
  // members (the words their GuestWords gave: lone host-order floats).
  const schema::BoxShapeData* pd = schema::BoxShape(previous_box).direct();
  const schema::BoxShapeData* cd = schema::BoxShape(current_box).direct();
  if (pd && cd) [[likely]] {
    const double radius = double(schema::BoxShape(r.U(0)).radius());
    for (uint32_t axis = 0; axis < 12; axis += 4) {
      const double a = double(BoxFloat(pd, kBoxCenter + axis));
      const double b = double(BoxFloat(cd, kBoxCenter + axis));
      double high;
      if (a < b) {
        r.SetF(kMin + axis, float(Fsubs(a, radius)));
        high = double(BoxFloat(cd, kBoxCenter + axis));
      } else {
        r.SetF(kMin + axis, float(Fsubs(b, radius)));
        high = double(BoxFloat(pd, kBoxCenter + axis));
      }
      r.SetF(kMax + axis, float(Fadds(high, radius)));
    }
    return;
  }
  const vl::GuestWords previous(schema::BoxShape(previous_box).center_x_address(), 12);
  const vl::GuestWords current(schema::BoxShape(current_box).center_x_address(), 12);
  const double radius = double(schema::BoxShape(r.U(0)).radius());
  for (uint32_t axis = 0; axis < 12; axis += 4) {
    const double a = double(previous.F(axis));
    const double b = double(current.F(axis));
    double high;
    if (a < b) {
      r.SetF(kMin + axis, float(Fsubs(a, radius)));
      high = double(current.F(axis));
    } else {
      r.SetF(kMin + axis, float(Fsubs(b, radius)));
      high = double(previous.F(axis));
    }
    r.SetF(kMax + axis, float(Fadds(high, radius)));
  }
}

void CollisionShapeUpdateMotion(uint32_t record, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820BAE78 CollisionShape::UpdateMotion");
  // The record's words found once (its motion rows written in place).
  const vl::GuestWords words(record, kRecordWords);
  const uint32_t previous = schema::BoxShape(words.U(kPrevious)).axis0_x_address();
  const uint32_t current = schema::BoxShape(words.U(kCurrent)).axis0_x_address();
  // The two boxes' axes (48 bytes each) found and read once, and the nine
  // Vec3::DotOf done in one flush-to-zero window (vl::Dots: each as
  // Vec3::Dot gives it), when the motion rows written don't overlap either
  // box's axes: the axes then read the same before or after the stores,
  // which stay in the original's order.
  const uint32_t rows = record + kMotionRow0;
  auto apart = [rows](uint32_t axes) { return rows - axes >= 48 && axes - rows >= 48; };
  if (apart(previous) && apart(current)) [[likely]] {
    // The axes of a host box (every copy in play) read as members (the
    // words its GuestWords gave: lone host-order floats), else word by word
    // as vector_library::LoadWord gives them (the same words).
    const schema::BoxShapeData* cd = schema::BoxShape(words.U(kCurrent)).direct();
    const schema::BoxShapeData* pd = schema::BoxShape(words.U(kPrevious)).direct();
    auto axis = [](const schema::BoxShapeData* d, uint32_t axes, uint32_t at) {
      if (d) [[likely]] {
        return vl::Vector{BoxFloat(d, kBoxAxes + at), BoxFloat(d, kBoxAxes + at + 4),
                          BoxFloat(d, kBoxAxes + at + 8), BoxFloat(d, kBoxAxes + at + 12)};
      }
      auto f = [axes](uint32_t o) { return std::bit_cast<float>(vl::LoadWord(axes + o)); };
      return vl::Vector{f(at), f(at + 4), f(at + 8), f(at + 12)};
    };
    vl::Vector a[9], b[9];
    for (uint32_t row = 0; row < 3; row++) {
      const vl::Vector c = axis(cd, current, 16 * row);
      for (uint32_t column = 0; column < 3; column++) {
        a[3 * row + column] = c;
      }
    }
    for (uint32_t column = 0; column < 3; column++) {
      const vl::Vector p = axis(pd, previous, 16 * column);
      for (uint32_t row = 0; row < 3; row++) {
        b[3 * row + column] = p;
      }
    }
    vl::RunningVec3DotOf();
    vl::RunningVec3Dot();
    float dots[9];
    vl::Dots(a, b, dots, 9);
    for (uint32_t row = 0; row < 3; row++) {
      for (uint32_t column = 0; column < 3; column++) {
        words.SetF(kMotionRow0 + 16 * row + 4 * column, dots[3 * row + column]);
      }
    }
    MotionRow(record, frame);
    return;
  }
  for (uint32_t row = 0; row < 3; row++) {
    for (uint32_t column = 0; column < 3; column++) {
      words.SetF(kMotionRow0 + 16 * row + 4 * column,
                 vl::Vec3DotOf(current + 16 * row, previous + 16 * column));
    }
  }
  MotionRow(record, frame);
}

bool CollisionShapePlace(uint32_t record, uint32_t matrix, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820BB758 CollisionShape::Place");
  // The record's words found once, each still read where the view read it.
  const vl::GuestWords r(record, kRecordWords);
  constexpr uint32_t kTemplate = 0;
  const uint32_t previous = r.U(kPrevious);
  const uint32_t current = r.U(kCurrent);
  const uint32_t source = r.U(kTemplate);
  // The copy to place (the previous one) answers 2 to its type when it's a
  // box; with +112 not 0.0 (fcmpu: NaN isn't equal) the template is copied
  // onto the stack (+80) and lowered.
  const uint32_t copy = frame + 80;
  if (!IsBox(previous) || !IsBox(source)) {
    return false;
  }
  // +112 (the collision object's lowest travel, a host field past the
  // record's guest-order words) read once: until its second use only the
  // stack copy and the record's +4 and +8 are written.
  const double bottom_lowering =
      double(std::bit_cast<float>(vl::LoadWord(Record(record).bottom_lowering_address())));
  const bool lowered = bottom_lowering != Lfs(kZero);
  if (lowered && !BoxCopyFits(copy, source)) {
    return false;
  }
  r.SetU(kPrevious, current);
  r.SetU(kCurrent, previous);
  if (lowered) {
    // The stack copy (a box at `copy`): its min corner (corner 7)'s y
    // lowered, then its corners set again from the min and the max.
    const schema::BoxShape stack_copy(copy);
    BoxCopyConstruct(copy, r.U(kTemplate));
    const uint32_t min_corner = stack_copy.corner_x_address() + 7 * 16;
    Stfs(min_corner + 4, Fsubs(Lfs(min_corner + 4), bottom_lowering));
    BoxSetCorners(copy, min_corner, stack_copy.corner_x_address(), frame - 224);
    BoxPlace(r.U(kCurrent), matrix, copy, frame - 288);
    stack_copy.set_vtable(kShapeVtable);
  } else {
    BoxPlace(r.U(kCurrent), matrix, r.U(kTemplate), frame - 288);
  }
  BoxCopyCache(r.U(kCurrent), r.U(kPrevious));
  CollisionShapeUpdateMotion(record, frame - 240);
  CollisionShapeUpdateBounds(record);
  return true;
}

bool CollisionShapeTranslate(uint32_t record, uint32_t offset, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820BACD0 CollisionShape::Translate");
  const Record r(record);
  if (!IsBox(r.current().address)) {
    return false;
  }
  BoxTranslate(r.current().address, offset);
  MotionRow(record, frame);
  CollisionShapeUpdateBounds(record);
  return true;
}

void CollisionShapeTranslateOf(uint32_t record, uint32_t offset, uint32_t frame,
                               const SlotCall& call) {
  if (CollisionShapeTranslate(record, offset, frame)) {
    return;
  }
  ITC_NATIVE_RUNNING("sub_820BACD0 CollisionShape::Translate (any shape)");
  const uint32_t current = Record(record).current().address;
  call(ShapeSlot(current, kSlotTranslate), current, offset, 0, 0, frame, 0x820BAD00);
  MotionRow(record, frame);
  CollisionShapeUpdateBounds(record);
}

namespace {

// Whether the record's placed copies (+4, +8) can be deleted natively
// through their slot 0: each 0, or a box (slot 0 Shape::DeletingDestructor)
// the layer gave, the two not the same block.
bool CopiesDeletable(uint32_t record) {
  const Record r(record);
  const uint32_t previous = r.previous().address;
  const uint32_t current = r.current().address;
  for (uint32_t copy : {previous, current}) {
    if (copy != 0 && (!IsBox(copy) || !Deletable(copy))) {
      return false;
    }
  }
  return previous == 0 || previous != current;
}

// The copies deleted through slot 0 (r4 = 1) and zeroed, as the destructor
// and SetUp do.
void DeleteCopies(uint32_t record) {
  const Record r(record);
  for (uint32_t at : {r.previous_address(), r.current_address()}) {
    const uint32_t copy = guest::LoadU32(at);
    if (copy != 0) {
      ShapeDeletingDestructor(copy, 1);
      guest::StoreU32(at, 0);
    }
  }
}

}  // namespace

bool CollisionShapeDestroyable(uint32_t record) {
  return CopiesDeletable(record);
}

bool CollisionShapeDestroy(uint32_t record, uint32_t* r3) {
  ITC_NATIVE_RUNNING("sub_820BAAA0 CollisionShape::~CollisionShape");
  if (!CopiesDeletable(record)) {
    return false;
  }
  // r3: the last copy loaded (+8), or what its slot 0 returned (the same).
  *r3 = Record(record).current().address;
  DeleteCopies(record);
  return true;
}

bool CollisionShapeSetUp(uint32_t record, uint32_t shape, uint32_t matrix,
                         uint32_t memory, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820BB580 CollisionShape::SetUp");
  // The template's slots 5 (BoxShape::Clone) and 9 (BoxShape::Place) are
  // made natively only for a box; the copies' deletion and the clones'
  // allocation are checked before anything is written (malloc gives 0 with
  // no process heap, and the clones would take operator new's error path).
  if (!IsBox(shape) || !CopiesDeletable(record) ||
      (memory == 0 && memory::crt::GetProcessHeap() == 0)) {
    return false;
  }
  const uint32_t f = frame;
  DeleteCopies(record);
  uint32_t copy = 0;
  BoxClone(shape, memory, f - 96, &copy);
  const Record r(record);
  r.set_previous(copy);
  BoxClone(shape, memory, f - 96, &copy);
  r.set_current(copy);
  // Each placed by the matrix through its slot 9: a clone is a box (or 0,
  // which the original would call through too: not with a process heap).
  BoxPlace(r.previous().address, matrix, shape, f - 288);
  BoxPlace(r.current().address, matrix, shape, f - 288);
  r.set_template_shape(shape);
  matrix_math::SetIdentity(r.motion_row0_x_address());
  CopyWord(kZero, r.bottom_lowering_address());
  CollisionShapeUpdateBounds(record);
  return true;
}

}  // namespace collision
