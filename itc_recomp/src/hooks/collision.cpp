// The collision world's narrow phase and its shapes natively: adapters in
// front of src/collision/ (docs/functions/collision.md). Each passes the
// original's stack frame (its r1 after the stwu) where the plain C++ keeps
// temporaries there, and leaves r3 (and f1 where the original leaves a
// value there) as the original does. Functions given a shape that isn't a
// box run the original.

#include "guest.h"
#include "hooks/native_entry.h"
#include "lifted/originals.h"

#include "base/flags.h"
#include "base/log.h"
#include "collision/collision.h"
#include "hooks/car_physics.h"
#include "hooks/heap.h"
#include "schema/collision.h"

ITC_FLAG_BOOL(native_collision, true, "ITC",
              "Run the collision world's narrow phase and its shapes "
              "(docs/functions/collision.md: the box's methods and accessors, sub_820B9EC8 to "
              "sub_820BAA50 and sub_822BE2C8; their constructors and placement, sub_820BB020, "
              "sub_820BAB48, sub_820BB688, sub_820B99D0, sub_820BB188, sub_820B9C40; the shape record's accessors, bounds, motion, "
              "placement and translation, sub_820BAB20, sub_820BAB30, sub_820BACB8, sub_820BADF8, "
              "sub_820BAE38, sub_820BAC00, sub_820BAE78, sub_820BB758, sub_820BACD0; the shapes' "
              "lifetime, sub_820BB140, sub_820BB218, sub_820BAAA0, sub_820BB580 (only while "
              "--native_heap routes the game's heap to the allocation layer); the box-box separation "
              "tests, sub_820BA408, sub_820BA5D8, sub_820BD0C8, sub_820BC978, sub_820BCCE8, "
              "sub_820BB300, sub_820BD280, sub_820BD578, sub_820BD508, sub_820BD6E0; the pair's "
              "next check time, sub_820BBB20; the impacts, sub_820BE490, sub_820BEBF0, "
              "sub_820BECA0, sub_820BF038, sub_820BCE80; the push-outs, sub_820BF080, "
              "sub_820BF320, sub_820BE150, sub_820BFB28, sub_820BCDD0; the pair's solving and "
              "response, sub_820BBE30, sub_820BB868; the query and its contact, sub_820BD1C8, sub_820BC848, sub_820BC908, sub_820BC858) natively "
              "instead of through the translated code (the same words, bit for bit; checked by "
              "--run_harnesses=collision). Those reached only from native callers have no "
              "adapters, and the flag switches their callers: sub_820BA3B0, sub_820BB020, "
              "sub_820BAB48, sub_820BB688, sub_820B99D0, sub_820BAB20, sub_820BAE78, "
              "sub_820BA408, sub_820BA5D8, sub_820BD0C8, sub_820BC978, sub_820BCCE8, "
              "sub_820BB300, sub_820BD280, sub_820BD578, sub_820BE490, sub_820BECA0, "
              "sub_820BC858, sub_820BACD0, sub_820BF080, sub_820BF320, sub_820BE150, sub_820BACB8, "
              "sub_820B9FC8, sub_820B9FE0, sub_820BC908, sub_820BEBF0, sub_820BB868, sub_820BAB30, "
              "sub_820BD1C8, sub_820BC848, sub_820BD508, sub_820BD6E0, sub_820BCE80, "
              "sub_820BCDD0, sub_820BAAA0");

// Defines an adapter: `body` uses `ctx` and `base`.
#define ITC_COLLISION(address, body)   \
  ITC_NATIVE_ENTRY(address, ITC_FLAG(native_collision)) { \
    ctx.fpscr.disableFlushMode();      \
    body;                              \
  }
// The same for one handed a shape record: `call(&value)` false (not a box)
// runs the original; else r3 = the value.
#define ITC_COLLISION_RECORD(address, call) \
  ITC_NATIVE_ENTRY_ALWAYS(address) {      \
    \
    uint32_t value = 0;                     \
    if (!ITC_FLAG(native_collision) || !call) { \
      lifted::original::c##address(ctx); \
      return;                               \
    }                                       \
    ctx.r3.u64 = value;                     \
  }

using namespace collision;

// --- The box's methods (reached through its vtable) and accessors ---

ITC_COLLISION(820B9EC8, ctx.r3.u64 = BoxCornerCount())
ITC_COLLISION(820B9EE0, ctx.r3.u64 = BoxFaceCount())
ITC_COLLISION(820B9EF8, ctx.r3.u64 = BoxEdgeCount())
ITC_COLLISION(820B9ED0, ctx.r3.u64 = BoxCorner(ctx.r3.u32, ctx.r4.u32))
ITC_COLLISION(820B9EE8, ctx.r3.u64 = BoxFace(ctx.r3.u32, ctx.r4.u32))
ITC_COLLISION(820B9F98, ctx.r3.u64 = BoxEdgeStart(ctx.r4.u32))
ITC_COLLISION(820B9FB0, ctx.r3.u64 = BoxEdgeEnd(ctx.r4.u32))
// BoxEdges::Start and End (sub_820B9FC8, sub_820B9FE0) have no adapters:
// their caller in play, BoxBox::EdgesCrossing, is native.
ITC_COLLISION(820BA668, BoxSetCacheWord(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32))
ITC_COLLISION(820BA678, ctx.r3.u64 = BoxCacheWord(ctx.r3.u32, ctx.r4.u32))
ITC_COLLISION(820BAA50, BoxCopyCache(ctx.r3.u32, ctx.r4.u32))
ITC_COLLISION(820BAB40, ctx.f1.f64 = ShapeRadius(ctx.r3.u32))
ITC_COLLISION(820BA368, ctx.r3.u64 = BoxLowerCorner(ctx.r3.u32, ctx.r4.u32))
// BoxShape::FaceDistance (sub_820BA3B0) has no adapter: its caller in play
// is native.
ITC_COLLISION(820B9F00,
              ctx.r3.u64 = BoxFaceDirection(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32 - 208))
// r4 = the offset; r3 comes back as the box + 48.
ITC_COLLISION(820BA2F0, ctx.f1.f64 = BoxTranslate(ctx.r3.u32, ctx.r4.u32);
              ctx.r3.u64 = schema::BoxShape(ctx.r3.u32).center_x_address())
ITC_COLLISION(822BE2C8, ctx.r3.u64 = WordAt8(ctx.r3.u32))

// --- The constructors and the placement ---

// Shape::Shape, its copy, BoxShape's copy and SetCorners (sub_820BB020,
// sub_820BAB48, sub_820BB688, sub_820B99D0) and BoxShape::BoxShape
// (sub_820BB188) have no adapters: their callers in play are native
// (BoxShape::BoxShape's: the vehicle's physics set-up and reset).
// CollisionShape::SetUp (sub_820BB580) has none either: its caller in play,
// CollisionObject::Init, is native.
// Slot 9: r4 = the matrix, r5 = the template; r3 comes back as the box +
// 96. A template that isn't a box: the original.
ITC_NATIVE_ENTRY(820B9C40, ITC_FLAG(native_collision)) {
  ctx.fpscr.disableFlushMode();
  if (!BoxPlace(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r1.u32 - 288)) {
    lifted::original::c820B9C40(ctx);
    return;
  }
  ctx.r3.u64 = schema::BoxShape(ctx.r3.u32).axis2_x_address();
}

// --- The shape record ---

// CollisionShape::CurrentCenter, PreviousCenter and UpdateMotion
// (sub_820BAB20, sub_820BAB30, sub_820BAE78) have no adapters: their
// callers in play are native.
// CollisionShape::Type (sub_820BACB8) has no adapter: its callers in play,
// the query's tests, are native.
ITC_COLLISION_RECORD(820BADF8, CollisionShapePrevious(ctx.r3.u32, &value))
ITC_COLLISION_RECORD(820BAE38, CollisionShapeCurrent(ctx.r3.u32, &value))

ITC_COLLISION(820BAC00, CollisionShapeUpdateBounds(ctx.r3.u32))
// r4 = the matrix. Copies or a template that aren't boxes: the original.
ITC_NATIVE_ENTRY_ALWAYS(820BB758) {
  
  if (!ITC_FLAG(native_collision)) {
    lifted::original::c820BB758(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  if (!CollisionShapePlace(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32 - 608)) {
    lifted::original::c820BB758(ctx);
  }
}
// CollisionShape::Translate (sub_820BACD0) has no adapter: its caller in
// play, CollisionObject::Translate, is native.

// --- The box-box separation tests and the pair's next check time ---

// BoxShape::RelativePlacement and RelativeCenter, BoxBox::Outcode,
// BlockCorners, MoveCorners, FaceSeparates, Separated and
// SeparatedAfterMove (sub_820BA408, sub_820BA5D8, sub_820BD0C8,
// sub_820BC978, sub_820BCCE8, sub_820BB300, sub_820BD280, sub_820BD578)
// have no adapters: their callers in play are native.
// The query's tests: shapes that aren't boxes run the original.
#define ITC_COLLISION_TEST(address, call)    \
  ITC_NATIVE_ENTRY_ALWAYS(address) {      \
    \
    uint32_t result = 0;                    \
    if (!ITC_FLAG(native_collision)) {      \
      lifted::original::c##address(ctx); \
      return;                               \
    }                                       \
    ctx.fpscr.disableFlushMode();           \
    if (!call) {                            \
      lifted::original::c##address(ctx); \
      return;                               \
    }                                       \
    ctx.r3.u64 = result;                    \
  }
// Query::Separated and SeparatedAfterMove (sub_820BD508, sub_820BD6E0)
// have no adapters: their caller in play, CollisionPair::Solve, is native.
// f1 = the time.
ITC_COLLISION(820BBB20, uint32_t r3 = 0;
              ctx.f1.f64 = CollisionPairNextCheckTime(ctx.r3.u32, ctx.r1.u32 - 160, &r3);
              ctx.r3.u64 = r3)

// --- The impacts ---

// BoxBox::SwapForImpact, CornerImpacts and SwapForPushOut (sub_820BE490,
// sub_820BECA0, sub_820BEBF0) have no adapters: their callers in play are
// native.
// Reached through the table 0x82600EB4 (box-box); r3 comes back as the
// query + 64.
ITC_NATIVE_ENTRY(820BF038, ITC_FLAG(native_collision)) {
  ctx.fpscr.disableFlushMode();
  if (!BoxBoxFindImpact(ctx.r3.u32)) {
    lifted::original::c820BF038(ctx);
    return;
  }
  ctx.r3.u64 = schema::CollisionQuery(ctx.r3.u32).contact_push_x_address();
}
// Query::FindImpact (sub_820BCE80) has no adapter: its caller in play,
// CollisionPair::Solve, is native.

// --- The push-outs ---

// BoxBox::EdgesCrossing, PushOutEdges and PushOutCorners (sub_820BF080,
// sub_820BF320, sub_820BE150) have no adapters: their caller in play is
// native.
// Reached through the table 0x82600E90 (box-box).
ITC_NATIVE_ENTRY(820BFB28, ITC_FLAG(native_collision)) {
  ctx.fpscr.disableFlushMode();
  uint32_t r3 = 0;
  if (!BoxBoxFindPushOut(ctx.r3.u32, ctx.r1.u32 - 96, &r3)) {
    lifted::original::c820BFB28(ctx);
    return;
  }
  ctx.r3.u64 = r3;
}
// Query::FindPushOut (sub_820BCDD0) has no adapter: its caller in play,
// CollisionPair::Solve, is native.

// --- The pair ---

// CollisionPair::Respond (sub_820BB868) has no adapter: its caller in
// play, CollisionPair::Solve, is native.
ITC_COLLISION_TEST(820BBE30, CollisionPairSolve(ctx.r3.u32, ctx.r1.u32 - 1632, &result,
                                                hooks::CollisionWorldUpdateCalls(ctx)))

// --- The tests for shapes other than two boxes (the impact and push-out
// tables' other entries; never seen in play) ---

// r3 = the shape (r3 and f1 left as they came).
ITC_COLLISION(820B9C30, ShapeDestruct(ctx.r3.u32))
// Slot 8: r3 = the box, r4 = the point; r3 the answer, f1 the last dot
// product.
ITC_COLLISION(820BA1D0, double f1 = ctx.f1.f64;
              ctx.r3.u64 = BoxContains(ctx.r3.u32, ctx.r4.u32, &f1); ctx.f1.f64 = f1)
// r4 = the hit record, r5 = the shape (r3, the surface's static, isn't
// read).
ITC_COLLISION(820BC560, const lifted::Result o =
                            ShapeSurfaceDepth(ctx.r4.u32, ctx.r5.u32, ctx.r1.u32 - 336,
                                              ctx.r13.u64);
              ctx.r3.u64 = o.r3; ctx.f1.f64 = o.f1)
// r3 = the query; r3 and f1 as the originals leave them.
ITC_COLLISION(820BDA48, const lifted::Result o =
                            ShapesPushOutEdges(ctx.r3.u32, ctx.r1.u32 - 448, ctx.r13.u64);
              ctx.r3.u64 = o.r3; ctx.f1.f64 = o.f1)
ITC_COLLISION(820BDE40, const lifted::Result o =
                            ShapesPushOutCorners(ctx.r3.u32, ctx.r1.u32 - 272, ctx.r13.u64);
              ctx.r3.u64 = o.r3; ctx.f1.f64 = o.f1)
ITC_COLLISION(820BE4F0, const lifted::Result o =
                            ShapesCornerImpacts(ctx.r3.u32, ctx.r1.u32 - 1072, ctx.r13.u64);
              ctx.r3.u64 = o.r3; ctx.f1.f64 = o.f1)
ITC_COLLISION(820BE8A8, const lifted::Result o =
                            ShapesCenterImpacts(ctx.r3.u32, ctx.r1.u32 - 1040, ctx.r13.u64);
              ctx.r3.u64 = o.r3; ctx.f1.f64 = o.f1)

// --- The query and its contact ---

// Query::Query, Query::SetShapes, Contact::Set and Contact::Flip
// (sub_820BD1C8, sub_820BC848, sub_820BC908, sub_820BC858) have no
// adapters: their callers in play are native.

// --- The shapes' lifetime: only while the game's heap is the allocation
// layer's (operator new and delete called natively). ---

namespace {

bool NativeLifetime() {
  return ITC_FLAG(native_collision) && hooks::NativeHeapActive();
}

}  // namespace

// Slot 0: r4 = the flags; r3 comes back as the shape.
ITC_NATIVE_ENTRY_ALWAYS(820BB140) {
  
  if (!NativeLifetime() || !ShapeDeletingDestructor(ctx.r3.u32, ctx.r4.u32)) {
    lifted::original::c820BB140(ctx);
  }
}
// Slot 5: r4 = memory or 0; r3 comes back as the copy (or 0).
ITC_NATIVE_ENTRY_ALWAYS(820BB218) {
  
  uint32_t copy = 0;
  if (!NativeLifetime()) {
    lifted::original::c820BB218(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  if (!BoxClone(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32 - 96, &copy)) {
    lifted::original::c820BB218(ctx);
    return;
  }
  ctx.r3.u64 = copy;
}

// For the fallback originals (docs/archived_docs/missing-functions.md): the box-box
// tests and the shape record's set-up, called by address. r3 as the
// originals leave it (the deleted adapters' and harness steps' mappings).
// BoxShape::RelativePlacement: r3 = box A, r4 = the block, r5 = box B.
ITC_DIRECT_ENTRY(820BA408) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = BoxRelativePlacement(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
}
// BoxShape::RelativeCenter: as RelativePlacement, the center only.
ITC_DIRECT_ENTRY(820BA5D8) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = BoxRelativeCenter(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
}
// BoxBox::FaceSeparates: r3, r4 = the faces, r5, r6 = box B's copies.
ITC_DIRECT_ENTRY(820BB300) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = BoxBoxFaceSeparates(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32);
}
// CollisionShape::SetUp: r3 = the record, r4 = the template, r5 = the
// matrix, r6 = memory for the clones or 0; its 128-byte frame; r3 comes
// back as the record (left). The original where the port declines.
ITC_DIRECT_ENTRY(820BB580) {
  if (!NativeLifetime()) {
    lifted::original::c820BB580(ctx);
    return;
  }
  ctx.fpscr.disableFlushMode();
  if (!CollisionShapeSetUp(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32,
                           ctx.r1.u32 - 128)) {
    lifted::original::c820BB580(ctx);
  }
}
// BoxBox::BlockCorners: r3 = the block, its 320-byte frame; r3 comes back
// as the block + 304.
ITC_DIRECT_ENTRY(820BC978) {
  ctx.fpscr.disableFlushMode();
  BoxBoxBlockCorners(ctx.r3.u32, ctx.r1.u32 - 320);
  ctx.r3.u64 = ctx.r3.u32 + 304;
}
// BoxBox::MoveCorners: r3 = the block's corners (its +80; the port takes
// the block), r4 = the offset; r3 comes back as the last corner.
ITC_DIRECT_ENTRY(820BCCE8) {
  ctx.fpscr.disableFlushMode();
  BoxBoxMoveCorners(ctx.r3.u32 - 80, ctx.r4.u32);
  ctx.r3.u64 = ctx.r3.u32 + 224;
}
// BoxBox::Outcode: r3 = the block; returns the bits.
ITC_DIRECT_ENTRY(820BD0C8) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = BoxBoxOutcode(ctx.r3.u32);
}

// For the fallback originals (docs/archived_docs/missing-functions.md): the shape record,
// the box's constructor, the query and its tests, the impacts, push-outs
// and the pair's response, called by address from lifted code. The
// registers as the deleted harness steps mapped them (each frame the
// original's r1 after its stwu); shapes that aren't boxes run the original.
// CollisionShape::PreviousCenter: r3 = the record; r3 the center.
ITC_DIRECT_ENTRY(820BAB30) {
  ctx.fpscr.disableFlushMode();
  ctx.r3.u64 = CollisionShapePreviousCenter(ctx.r3.u32);
}
// CollisionShape::UpdateMotion: r3 = the record, its 240-byte frame; r3
// comes back as the record + 96.
ITC_DIRECT_ENTRY(820BAE78) {
  ctx.fpscr.disableFlushMode();
  CollisionShapeUpdateMotion(ctx.r3.u32, ctx.r1.u32 - 240);
  ctx.r3.u64 = ctx.r3.u32 + 96;
}
// BoxShape::BoxShape: r3 = the box, r4 and r5 = the corners, its 112-byte
// frame.
ITC_DIRECT_ENTRY(820BB188) {
  ctx.fpscr.disableFlushMode();
  BoxConstruct(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r1.u32 - 112);
}
// CollisionPair::Respond: r3, r4 = objects A and B, r5 = the contact, its
// 240-byte frame.
ITC_DIRECT_ENTRY(820BB868) {
  ctx.fpscr.disableFlushMode();
  uint32_t r3 = 0;
  CollisionPairRespond(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r1.u32 - 240, &r3,
                       hooks::CollisionWorldUpdateCalls(ctx));
  ctx.r3.u64 = r3;
}
// Query::SetShapes: r3 = the query, r4 and r5 = the shape records.
ITC_DIRECT_ENTRY(820BC848) {
  ctx.fpscr.disableFlushMode();
  QuerySetShapes(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
}
// Query::FindPushOut: r3 = the query, r4 = the direction, its 112-byte
// frame.
ITC_DIRECT_ENTRY(820BCDD0) {
  ctx.fpscr.disableFlushMode();
  uint32_t result = 0;
  if (!QueryFindPushOut(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32 - 112, &result)) {
    lifted::original::c820BCDD0(ctx);
    return;
  }
  ctx.r3.u64 = result;
}
// Query::FindImpact: r3 = the query.
ITC_DIRECT_ENTRY(820BCE80) {
  ctx.fpscr.disableFlushMode();
  uint32_t result = 0;
  if (!QueryFindImpact(ctx.r3.u32, &result)) {
    lifted::original::c820BCE80(ctx);
    return;
  }
  ctx.r3.u64 = result;
}
// Query::Query: r3 = the query.
ITC_DIRECT_ENTRY(820BD1C8) {
  ctx.fpscr.disableFlushMode();
  QueryConstruct(ctx.r3.u32);
}
// Query::Separated: r3 = the query, r4 = the cache, its 112-byte frame.
ITC_DIRECT_ENTRY(820BD508) {
  ctx.fpscr.disableFlushMode();
  uint32_t result = 0;
  if (!QuerySeparated(ctx.r3.u32, ctx.r4.u32, ctx.r1.u32 - 112, &result)) {
    lifted::original::c820BD508(ctx);
    return;
  }
  ctx.r3.u64 = result;
}
// Query::SeparatedAfterMove: r3 = the query, its 96-byte frame.
ITC_DIRECT_ENTRY(820BD6E0) {
  ctx.fpscr.disableFlushMode();
  uint32_t result = 0;
  if (!QuerySeparatedAfterMove(ctx.r3.u32, ctx.r1.u32 - 96, &result)) {
    lifted::original::c820BD6E0(ctx);
    return;
  }
  ctx.r3.u64 = result;
}
// BoxBox::PushOutCorners: r3 = the query, its 304-byte frame.
ITC_DIRECT_ENTRY(820BE150) {
  ctx.fpscr.disableFlushMode();
  uint32_t r3 = 0;
  if (!BoxBoxPushOutCorners(ctx.r3.u32, ctx.r1.u32 - 304, &r3)) {
    lifted::original::c820BE150(ctx);
    return;
  }
  ctx.r3.u64 = r3;
}
// BoxBox::CornerImpacts: r3 = the query.
ITC_DIRECT_ENTRY(820BECA0) {
  ctx.fpscr.disableFlushMode();
  uint32_t r3 = 0;
  if (!BoxBoxCornerImpacts(ctx.r3.u32, &r3)) {
    lifted::original::c820BECA0(ctx);
    return;
  }
  ctx.r3.u64 = r3;
}
// BoxBox::PushOutEdges: r3 = the query, its 544-byte frame.
ITC_DIRECT_ENTRY(820BF320) {
  ctx.fpscr.disableFlushMode();
  uint32_t r3 = 0;
  if (!BoxBoxPushOutEdges(ctx.r3.u32, ctx.r1.u32 - 544, &r3)) {
    lifted::original::c820BF320(ctx);
    return;
  }
  ctx.r3.u64 = r3;
}
