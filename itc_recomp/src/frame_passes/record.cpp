// FramePasses::Record (record.h, frame_passes.h,
// docs/functions/frame-passes.md): the getters and the render queue as
// guest calls through the adapter, the heads' pass lists made by the three
// parts and their markers recorded, then the render queue's 58 adds, the
// scene target's passes and the primitive reset.

#include "frame_passes/record.h"

#include "base/log.h"
#include "schema/command_list.h"
#include "schema/frame_passes.h"

namespace frame_passes {

namespace {

constexpr uint32_t kRecordConstants = 0x82096360;
constexpr uint32_t kRecordSamplers = 0x82096030;

// The render queue's adds: the head (its number, 1 to 17), the bucket, the
// call's return address. Head 0 (the original's first chunk) isn't added.
struct Add {
  uint32_t head;
  uint32_t bucket;
  uint32_t lr;
};
constexpr Add kAdds[] = {
    {16, 157, 0x82097EB0}, {3, 162, 0x82097ED4}, {4, 162, 0x82097EF8}, {1, 50, 0x82097F1C},
    {1, 56, 0x82097F3C}, {1, 62, 0x82097F5C}, {1, 68, 0x82097F7C}, {1, 74, 0x82097F9C},
    {1, 80, 0x82097FBC}, {1, 86, 0x82097FDC}, {1, 92, 0x82097FFC}, {1, 98, 0x8209801C},
    {17, 103, 0x8209803C}, {1, 161, 0x8209805C}, {1, 167, 0x8209807C}, {1, 151, 0x8209809C},
    {2, 153, 0x820980BC}, {6, 155, 0x820980E0}, {2, 52, 0x82098100}, {2, 58, 0x82098120},
    {2, 64, 0x82098140}, {2, 70, 0x82098160}, {2, 76, 0x82098180}, {2, 82, 0x820981A0},
    {2, 88, 0x820981C0}, {2, 94, 0x820981E0}, {2, 100, 0x82098200}, {2, 269, 0x82098220},
    {5, 597, 0x82098244}, {5, 123, 0x82098264}, {5, 603, 0x82098284}, {7, 16, 0x820982A8},
    {8, 20, 0x820982CC}, {9, 21, 0x820982F0}, {10, 4, 0x82098314}, {11, 6, 0x82098338},
    {12, 8, 0x8209835C}, {13, 10, 0x82098380}, {14, 12, 0x820983A4}, {15, 13, 0x820983C4},
    {7, 41, 0x820983E4}, {8, 45, 0x82098404}, {9, 46, 0x82098424}, {10, 29, 0x82098444},
    {11, 31, 0x82098464}, {12, 33, 0x82098484}, {13, 35, 0x820984A4}, {14, 37, 0x820984C4},
    {15, 38, 0x820984E4}, {16, 378, 0x82098504}, {3, 383, 0x82098524}, {4, 385, 0x82098544},
    {1, 382, 0x82098564}, {1, 388, 0x82098584}, {1, 372, 0x820985A4}, {2, 374, 0x820985C4},
    {6, 376, 0x820985E4}, {2, 490, 0x82098604},
};

}  // namespace

bool Record(uint32_t passes, uint32_t frame, const RecordCalls& calls) {
  ITC_NATIVE_RUNNING("sub_82096418 FramePasses::Record");
  (void)frame;  // the original kept the heads and passed floats in it
  const schema::FramePasses p(passes);
  const uint32_t scene = calls.vcall(p.services().address, 12, 0x82096440);
  const uint32_t list = calls.vcall(scene, 4, 0x82096454);
  const uint32_t queue = calls.vcall(scene, 8, 0x8209646C);
  // Declined where a chunk is open, the list hasn't room for the markers,
  // or this's slots 5 and 6 aren't the recorders.
  const auto vtable = p.vtable();
  if (!draws::frame::MarkersFit(list, record::kHeads) ||
      vtable.slot_5_record_constants() != kRecordConstants ||
      vtable.slot_6_record_samplers() != kRecordSamplers) {
    return false;
  }
  // The render queue's sort keys.
  using G = schema::FramePassesGlobals;
  G::set_sort_key_group0(168);
  G::set_sort_key_group1(270);
  G::set_sort_key_depth(163);
  record::Recorder r;
  r.heads.reserve(record::kHeads);
  record::RecordPart1(r);
  record::RecordPart2(r);
  record::RecordPart3(r);
  // Each head's marker chunk on the list (room checked above).
  uint32_t markers[record::kHeads + 1] = {};
  for (uint32_t h = 0; h < r.heads.size() && h < record::kHeads; h++) {
    markers[h + 1] = r.heads[h].Marker(list).value_or(0);
  }
  for (const Add& add : kAdds) {
    calls.add(queue, add.head <= record::kHeads ? markers[add.head] : 0, add.bucket, add.lr);
  }
  calls.record_passes(list);
  calls.primitive_reset();
  return true;
}

}  // namespace frame_passes
