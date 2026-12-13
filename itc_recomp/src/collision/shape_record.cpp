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

// The motion's translation row (+96), as UpdateMotion and Translate work it
// out: first the change of the center (w 1.0), then the rotation +48 applied
// to minus the current center, plus the current center (w 1.0); through
// `frame` + 80 to + 159.
void MotionRow(uint32_t record, uint32_t frame) {
  // The record's words found once; its copies' words read where the view
  // read them.
  const vl::GuestWords r(record, kRecordWords);
  constexpr uint32_t kMotionTranslation = 96;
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
  const vl::GuestWords previous(schema::BoxShape(r.U(kPrevious)).center_x_address(), 12);
  const vl::GuestWords current(schema::BoxShape(r.U(kCurrent)).center_x_address(), 12);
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
    const vl::GuestWords current_axes(current, 48);
    const vl::GuestWords previous_axes(previous, 48);
    auto axis = [](const vl::GuestWords& g, uint32_t at) {
      return vl::Vector{g.F(at), g.F(at + 4), g.F(at + 8), g.F(at + 12)};
    };
    vl::Vector a[9], b[9];
    for (uint32_t row = 0; row < 3; row++) {
      const vl::Vector c = axis(current_axes, 16 * row);
      for (uint32_t column = 0; column < 3; column++) {
        a[3 * row + column] = c;
      }
    }
    for (uint32_t column = 0; column < 3; column++) {
      const vl::Vector p = axis(previous_axes, 16 * column);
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
