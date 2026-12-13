// The box shape's methods and accessors, the shape record's and the
// query's small functions (docs/functions/collision.md): see collision.h.

#include "collision/collision.h"

#include "car_physics/float_ops.h"

#include "base/log.h"
#include "guest.h"
#include "schema/car_physics.h"
#include "schema/collision.h"
#include "vehicle_accessors/vectors.h"

#include <cstddef>

namespace collision {

using namespace car_physics::ops;
namespace vl = vector_library;

using G = schema::CollisionGlobals;
using Box = schema::BoxShape;
using Query = schema::CollisionQuery;
using Contact = schema::QueryContact;

bool IsBox(uint32_t shape) {
  return Box(shape).vtable() == kBoxVtable;
}

uint32_t BoxCornerCount() {
  ITC_NATIVE_RUNNING("sub_820B9EC8 BoxShape::CornerCount");
  return 8;
}
uint32_t BoxFaceCount() {
  ITC_NATIVE_RUNNING("sub_820B9EE0 BoxShape::FaceCount");
  return 6;
}
uint32_t BoxEdgeCount() {
  ITC_NATIVE_RUNNING("sub_820B9EF8 BoxShape::EdgeCount");
  return 12;
}
uint32_t BoxCorner(uint32_t box, uint32_t i) {
  ITC_NATIVE_RUNNING("sub_820B9ED0 BoxShape::Corner");
  return Box(box).corner_x_address() + (i << 4);
}
uint32_t BoxFace(uint32_t box, uint32_t i) {
  ITC_NATIVE_RUNNING("sub_820B9EE8 BoxShape::Face");
  return Box(box).face_px_distance_address() + (i << 5);
}
uint32_t BoxEdgeStart(uint32_t edge) {
  ITC_NATIVE_RUNNING("sub_820B9F98 BoxShape::EdgeStart");
  return guest::LoadU32(G::edge_starts_address() + (edge << 2));
}
uint32_t BoxEdgeEnd(uint32_t edge) {
  ITC_NATIVE_RUNNING("sub_820B9FB0 BoxShape::EdgeEnd");
  return guest::LoadU32(G::edge_ends_address() + (edge << 2));
}
uint32_t BoxEdgesStart(uint32_t edge) {
  ITC_NATIVE_RUNNING("sub_820B9FC8 BoxEdges::Start");
  return guest::LoadU32(G::edge_starts_address() + (edge << 2));
}
uint32_t BoxEdgesEnd(uint32_t edge) {
  ITC_NATIVE_RUNNING("sub_820B9FE0 BoxEdges::End");
  return guest::LoadU32(G::edge_ends_address() + (edge << 2));
}

// The four cache words are consecutive host-order members of a host box
// (+160..+172, lone 4-byte fields: what the handle's raw access reads and
// writes there), so a host box's are reached in place instead of through the
// overlay per call; any other box, or a word past the four, goes through
// guest.h as before.
static uint32_t* HostCacheWord(uint32_t box, uint32_t i) {
  static_assert(offsetof(schema::BoxShapeData, lower_corner_position_1) ==
                    offsetof(schema::BoxShapeData, lower_corner_position_0) + 4 &&
                offsetof(schema::BoxShapeData, lower_corner_position_3) ==
                    offsetof(schema::BoxShapeData, lower_corner_position_0) + 12);
  if (i < 4) {
    if (schema::BoxShapeData* d = Box(box).direct()) {
      return reinterpret_cast<uint32_t*>(reinterpret_cast<uint8_t*>(d) +
                                         offsetof(schema::BoxShapeData,
                                                  lower_corner_position_0)) +
             i;
    }
  }
  return nullptr;
}

void BoxSetCacheWord(uint32_t box, uint32_t i, uint32_t value) {
  ITC_NATIVE_RUNNING("sub_820BA668 BoxShape::SetCacheWord");
  if (uint32_t* w = HostCacheWord(box, i)) {
    *w = value;
    return;
  }
  guest::StoreU32(Box(box).lower_corner_position_0_address() + (i << 2), value);
}
uint32_t BoxCacheWord(uint32_t box, uint32_t i) {
  ITC_NATIVE_RUNNING("sub_820BA678 BoxShape::CacheWord");
  if (const uint32_t* w = HostCacheWord(box, i)) {
    return *w;
  }
  return guest::LoadU32(Box(box).lower_corner_position_0_address() + (i << 2));
}
void BoxCopyCache(uint32_t box, uint32_t from) {
  ITC_NATIVE_RUNNING("sub_820BAA50 BoxShape::CopyCache");
  const Box to(box), source(from);
  to.set_lower_corner_position_0(source.lower_corner_position_0());
  to.set_lower_corner_position_1(source.lower_corner_position_1());
  to.set_lower_corner_position_2(source.lower_corner_position_2());
  to.set_lower_corner_position_3(source.lower_corner_position_3());
}

double ShapeRadius(uint32_t shape) {
  ITC_NATIVE_RUNNING("sub_820BAB40 Shape::Radius");
  return double(Box(shape).radius());
}

uint32_t BoxLowerCorner(uint32_t box, uint32_t i) {
  ITC_NATIVE_RUNNING("sub_820BA368 BoxShape::LowerCorner");
  const Box b(box);
  const uint32_t k = guest::LoadU32(G::lower_corners_address() + (i << 2));
  const uint32_t partner = k ^ 2;
  const double y = Lfs(b.corner_y_address() + (k << 4));
  const double partner_y = Lfs(b.corner_y_address() + (partner << 4));
  // blt: k only when its y is less (equal or NaN takes the partner).
  const uint32_t pick = y < partner_y ? k : partner;
  return b.corner_x_address() + (pick << 4);
}

double BoxFaceDistance(uint32_t box, uint32_t i, uint32_t point, uint32_t* r3) {
  ITC_NATIVE_RUNNING("sub_820BA3B0 BoxShape::FaceDistance");
  const Box b(box);
  const uint32_t normal = b.face_px_normal_x_address() + (i << 5);
  const double dot = double(vl::Vec3DotOf(normal, point));
  *r3 = normal;
  return Fsubs(dot, Lfs(b.face_px_distance_address() + (i << 5)));
}

uint32_t BoxFaceDirection(uint32_t box, uint32_t i, uint32_t frame) {
  ITC_NATIVE_RUNNING("sub_820B9F00 BoxShape::FaceDirection");
  const Box b(box);
  const uint32_t factors = (i << 4) + G::face_direction_factors_address();
  vl::Vec4Scaled(frame + 80, b.face_pz_normal_x_address(), Lfs(factors + 8));
  vl::Vec4Scaled(frame + 96, b.face_py_normal_x_address(), Lfs(factors + 4));
  vl::Vec4Scaled(frame + 112, b.face_px_normal_x_address(), Lfs(factors + 0));
  vl::Vec3Sum(frame + 128, frame + 112, frame + 96);
  vl::Vec3Sum(frame + 144, frame + 128, frame + 80);
  vl::Vec4Copy(G::face_direction_address(), frame + 144);
  return G::face_direction_address();
}

double BoxTranslate(uint32_t box, uint32_t offset) {
  ITC_NATIVE_RUNNING("sub_820BA2F0 BoxShape::Translate");
  const Box b(box);
  for (uint32_t k = 0; k < 8; k++) {
    vl::Vec3AddTo(b.corner_x_address() + 16 * k, offset);
  }
  double dot = 0.0;
  for (uint32_t k = 0; k < 6; k++) {
    const schema::BoxShapeFace face(b.face_px_distance_address() + 32 * k);
    dot = double(vl::Vec3DotOf(face.normal_x_address(), offset));
    face.set_distance(float(Fadds(dot, double(face.distance()))));
  }
  vl::Vec3AddTo(b.center_x_address(), offset);
  return dot;
}

uint32_t WordAt8(uint32_t object) {
  ITC_NATIVE_RUNNING("sub_822BE2C8 WordAt8");
  return schema::WordAt8Object(object).word_8();
}

namespace {

// The shape record's words: +0 the template, +4 the previous copy, +8 the
// current one.
constexpr uint32_t kRecordTemplate = 0, kRecordPrevious = 1, kRecordCurrent = 2;

// The host bytes of the shape record at `record` when it's a collision
// object's +32 in the collision world's host block (CollisionObjectBlock:
// the objects' shape_record bytes, kept in the guest's byte order), so its
// three words are read with one handle lookup; nullptr for any other record
// (a guest one), read as before.
const uint8_t* WorldRecordBytes(uint32_t record) {
  if (!memory::IsHandle(record)) {
    return nullptr;
  }
  memory::HandleInfo info;
  if (!memory::DescribeHandle(record, &info) ||
      info.layout != &schema::kCollisionObjectBlockLayout) {
    return nullptr;
  }
  constexpr uint32_t kObjects = offsetof(schema::CollisionObjectBlockData, objects);
  constexpr uint32_t kRecord = offsetof(schema::CollisionWorldObjectData, shape_record);
  constexpr uint32_t kRecordBytes = sizeof(schema::CollisionWorldObjectData::shape_record);
  const uint32_t in_block = info.offset % info.element;
  if (in_block < kObjects) {
    return nullptr;
  }
  const uint32_t in_object = (in_block - kObjects) % schema::CollisionWorldObject::kSize;
  if (in_object < kRecord || in_object + 12 > kRecord + kRecordBytes) {
    return nullptr;
  }
  return static_cast<const uint8_t*>(info.object) + info.offset;
}

// The record's word `i` (kRecordTemplate, kRecordPrevious, kRecordCurrent):
// the same word schema::CollisionShape's accessor gives.
uint32_t RecordWord(uint32_t record, uint32_t i) {
  if (const uint8_t* p = WorldRecordBytes(record)) {
    return schema::host::LoadU32(p + 4 * i);
  }
  return guest::LoadU32(record + 4 * i);
}

// The template's word and word `i`, the record looked up once.
void RecordWords(uint32_t record, uint32_t i, uint32_t* shape, uint32_t* copy) {
  if (const uint8_t* p = WorldRecordBytes(record)) {
    *shape = schema::host::LoadU32(p);
    *copy = schema::host::LoadU32(p + 4 * i);
    return;
  }
  *shape = guest::LoadU32(record);
  *copy = guest::LoadU32(record + 4 * i);
}

}  // namespace

uint32_t CollisionShapeCurrentCenter(uint32_t record) {
  ITC_NATIVE_RUNNING("sub_820BAB20 CollisionShape::CurrentCenter");
  return Box(RecordWord(record, kRecordCurrent)).center_x_address();
}
uint32_t CollisionShapePreviousCenter(uint32_t record) {
  ITC_NATIVE_RUNNING("sub_820BAB30 CollisionShape::PreviousCenter");
  return Box(RecordWord(record, kRecordPrevious)).center_x_address();
}

// The box's slot 4 (its type) is a leaf answering 2.
bool CollisionShapeType(uint32_t record, uint32_t* type) {
  ITC_NATIVE_RUNNING("sub_820BACB8 CollisionShape::Type");
  if (!IsBox(RecordWord(record, kRecordTemplate))) {
    return false;
  }
  *type = 2;
  return true;
}
bool CollisionShapePrevious(uint32_t record, uint32_t* copy) {
  ITC_NATIVE_RUNNING("sub_820BADF8 CollisionShape::Previous");
  // The template's type asked for, then the copy (the record's words
  // read before the template's vtable: plain loads, the same values).
  uint32_t shape = 0, placed = 0;
  RecordWords(record, kRecordPrevious, &shape, &placed);
  if (!IsBox(shape)) {
    return false;
  }
  *copy = placed;
  return true;
}
bool CollisionShapeCurrent(uint32_t record, uint32_t* copy) {
  ITC_NATIVE_RUNNING("sub_820BAE38 CollisionShape::Current");
  // The template's type asked for, then the copy (the record's words
  // read before the template's vtable: plain loads, the same values).
  uint32_t shape = 0, placed = 0;
  RecordWords(record, kRecordCurrent, &shape, &placed);
  if (!IsBox(shape)) {
    return false;
  }
  *copy = placed;
  return true;
}

uint32_t ShapeSlot(uint32_t shape, uint32_t offset) {
  return guest::LoadU32(guest::VtableWord(shape) + offset);
}

namespace {

// `shape`'s slot at `offset` by `call` (r3 = the shape, r4, r5), from `sp`.
uint32_t CallSlot(uint32_t shape, uint32_t offset, uint32_t r4, uint32_t r5,
                  const SlotCall& call, uint32_t sp) {
  return call(ShapeSlot(shape, offset), shape, r4, r5, 0, sp, 0);
}

}  // namespace

uint32_t ShapeCornerCount(uint32_t shape, const SlotCall& call, uint32_t sp) {
  return IsBox(shape) ? BoxCornerCount() : CallSlot(shape, kSlotCornerCount, 0, 0, call, sp);
}
uint32_t ShapeCorner(uint32_t shape, uint32_t i, const SlotCall& call, uint32_t sp) {
  return IsBox(shape) ? BoxCorner(shape, i) : CallSlot(shape, kSlotCorner, i, 0, call, sp);
}
uint32_t ShapeFaceCount(uint32_t shape, const SlotCall& call, uint32_t sp) {
  return IsBox(shape) ? BoxFaceCount() : CallSlot(shape, kSlotFaceCount, 0, 0, call, sp);
}
uint32_t ShapeFace(uint32_t shape, uint32_t i, const SlotCall& call, uint32_t sp) {
  return IsBox(shape) ? BoxFace(shape, i) : CallSlot(shape, kSlotFace, i, 0, call, sp);
}
uint32_t ShapeEdgeCount(uint32_t shape, const SlotCall& call, uint32_t sp) {
  return IsBox(shape) ? BoxEdgeCount() : CallSlot(shape, kSlotEdgeCount, 0, 0, call, sp);
}
uint32_t ShapeEdgeStart(uint32_t shape, uint32_t edge, const SlotCall& call, uint32_t sp) {
  return IsBox(shape) ? BoxEdgeStart(edge) : CallSlot(shape, kSlotEdgeStart, edge, 0, call, sp);
}
uint32_t ShapeEdgeEnd(uint32_t shape, uint32_t edge, const SlotCall& call, uint32_t sp) {
  return IsBox(shape) ? BoxEdgeEnd(edge) : CallSlot(shape, kSlotEdgeEnd, edge, 0, call, sp);
}
uint32_t ShapeCacheWord(uint32_t shape, uint32_t i, const SlotCall& call, uint32_t sp) {
  return IsBox(shape) ? BoxCacheWord(shape, i) : CallSlot(shape, kSlotCacheWord, i, 0, call, sp);
}

uint32_t CollisionShapePreviousOf(uint32_t record, const SlotCall& call, uint32_t sp) {
  uint32_t copy = 0;
  if (CollisionShapePrevious(record, &copy)) {
    return copy;
  }
  ITC_NATIVE_RUNNING("sub_820BADF8 CollisionShape::Previous (any shape)");
  CallSlot(RecordWord(record, kRecordTemplate), kSlotType, 0, 0, call, sp);
  return RecordWord(record, kRecordPrevious);
}
uint32_t CollisionShapeCurrentOf(uint32_t record, const SlotCall& call, uint32_t sp) {
  uint32_t copy = 0;
  if (CollisionShapeCurrent(record, &copy)) {
    return copy;
  }
  ITC_NATIVE_RUNNING("sub_820BAE38 CollisionShape::Current (any shape)");
  CallSlot(RecordWord(record, kRecordTemplate), kSlotType, 0, 0, call, sp);
  return RecordWord(record, kRecordCurrent);
}

void ShapeDestruct(uint32_t shape) {
  ITC_NATIVE_RUNNING("sub_820B9C30 Shape::~Shape");
  Box(shape).set_vtable(kShapeVtable);
}

uint32_t BoxContains(uint32_t box, uint32_t point, double* f1) {
  ITC_NATIVE_RUNNING("sub_820BA1D0 BoxShape::Contains");
  const Box b(box);
  for (uint32_t i = 0; i < 6; i++) {
    const schema::BoxShapeFace face(b.face_px_distance_address() + 32 * i);
    const double dot = double(vl::Vec3DotOf(point, face.normal_x_address()));
    *f1 = dot;
    // fcmpu then bgt: a NaN isn't beyond.
    if (dot > double(face.distance())) {
      return 0;
    }
  }
  return 1;
}

void QueryConstruct(uint32_t query) {
  ITC_NATIVE_RUNNING("sub_820BD1C8 Query::Query");
  const Query q(query);
  for (uint32_t at : {q.contact_point_w_address(), q.contact_normal_w_address(),
                      q.contact_push_w_address(), q.direction_w_address()}) {
    CopyWord(kZero, at);
  }
  for (uint32_t block : {q.b_in_a_previous_block_address(), q.b_in_a_current_block_address(),
                         q.a_in_b_previous_block_address(), q.a_in_b_current_block_address()}) {
    for (uint32_t k = 0; k < 8; k++) {
      CopyWord(kZero, schema::CollisionBlock(block).corner_w_address() + 32 * k);
    }
  }
  q.set_shape_a(0);
  q.set_shape_b(0);
  q.set_b_in_a_previous(q.b_in_a_previous_block_address());
  q.set_b_in_a_current(q.b_in_a_current_block_address());
  q.set_a_in_b_previous(q.a_in_b_previous_block_address());
  q.set_a_in_b_current(q.a_in_b_current_block_address());
}

void QuerySetShapes(uint32_t query, uint32_t a, uint32_t b) {
  ITC_NATIVE_RUNNING("sub_820BC848 Query::SetShapes");
  const Query q(query);
  q.set_shape_a(a);
  q.set_shape_b(b);
}

void ContactSet(uint32_t contact, uint32_t point, uint32_t normal, double depth,
                double time) {
  ITC_NATIVE_RUNNING("sub_820BC908 Contact::Set");
  const Contact c(contact);
  vl::Vec4Copy(c.point_x_address(), point);
  vl::Vec4Copy(c.normal_x_address(), normal);
  vl::Vec4Copy(c.push_x_address(), normal);
  c.set_depth(float(depth));
  c.set_time(float(time));
}

double ContactFlip(uint32_t contact) {
  ITC_NATIVE_RUNNING("sub_820BC858 Contact::Flip");
  const Contact c(contact);
  const double minus_one = double(G::minus_one());
  vl::Vec4ScaleBy(c.normal_x_address(), minus_one);
  vl::Vec4ScaleBy(c.push_x_address(), minus_one);
  return minus_one;
}

}  // namespace collision
