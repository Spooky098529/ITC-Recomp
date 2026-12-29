// The course scenery's collection of what a view sees and the course set's
// draws (course_scenery.h; docs/functions/course-scenery.md). Built with
// strict floats (CMakeLists.txt): the distances are the originals' single
// precision steps, each rounded as theirs.

#include "course_scenery/course_scenery.h"
#include "base/fmadds.h"

#include "guest.h"

#include "base/flags.h"
#include "base/log.h"
#include "c_runtime/strings.h"
#include "cameras/cameras.h"
#include "draws/course_frame.h"
#include "game_data/data_file.h"
#include "matrix_math/matrix_math.h"
#include "scenery_lists/scenery_lists.h"
#include "schema/camera_modes.h"
#include "schema/cameras.h"
#include "schema/course_scenery.h"
#include "schema/race_states.h"
#include "schema/scenery_lists.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#include <initializer_list>

ITC_FLAG_BOOL(log_course_models, false, "ITC",
              "Log the course's streaming every 5 s: the models in the far distance, those kept "
              "(--scenery_draw_distance) and loaded, and how far away the last kept one is");

namespace course_scenery {

namespace {

uint32_t Load(uint32_t address) {
  return guest::LoadU32(address);
}

// A doubleword as std stores it.
void StoreDoubleword(uint32_t address, uint64_t value) {
  guest::StoreU32(address, uint32_t(value >> 32));
  guest::StoreU32(address + 4, uint32_t(value));
}

// A float as lfs loads it.
double Lfs(uint32_t address) {
  return double(guest::LoadFloat(address));
}

using Manager = schema::Scenery;
using Viewport = schema::SceneryViewport;
using FileEntry = schema::SceneryFileEntry;
using Item = list_items::Item;  // host order but the key (course_scenery.h)
using List = schema::SceneryItemList;
using VisibleArea = schema::SceneryVisibleArea;
using PassDesc = schema::SceneryPassDesc;
using G = schema::CourseSceneryGlobals;

constexpr uint32_t kHalf = 0x82001BE4;        // the far distance's share the eye is moved by
constexpr uint32_t kAreaMargin = 0x82002A20;  // 70.0, past the far distance
constexpr uint32_t kModelMargin = 0x8200257C;
constexpr uint32_t kNoDistance = 0x82002A90;  // the nearest corner's start

// The camera pass `index` (592 bytes each from 0x826BAC00).
schema::CameraPass PassAt(uint32_t index) {
  return schema::CameraPass(index * schema::CameraPass::kSize + schema::CamerasGlobals::passes_address());
}
// The views' masks' record `i` (14 of 16 bytes, G::view_masks).
schema::SceneryViewMask ViewMaskAt(uint32_t i) {
  return schema::SceneryViewMask(schema::CourseSceneryGlobals::view_masks_address() +
                                           schema::SceneryViewMask::kSize * i);
}
// The viewport of player `view` ([[0x826C2CE8] + 4 x view]).
uint32_t ViewportOf(uint32_t view) {
  return Load(schema::CamerasGlobals::viewports().first_address() + 4 * view);
}

// The OR of the bits of `view`'s records whose camera pass is enabled.
uint32_t ViewMask(uint32_t view) {
  uint32_t mask = 0;
  for (uint32_t i = 0; i < 14; i++) {
    const schema::SceneryViewMask record = ViewMaskAt(i);
    if (record.view() != view) {
      continue;
    }
    if (PassAt(record.camera_pass()).enabled() != 0) {
      mask |= record.bits();
    }
  }
  return mask;
}

// A corner's distance from the eye in x and z, as the originals' fsubs,
// fmuls, fmadds and fsqrts round it.
double CornerDistance(double x, double z, double eye_x, double eye_z) {
  const double dx = float(x - eye_x);
  const double dz = float(z - eye_z);
  double sum = float(dx * dx);
  // float(base::Fma(dz, dz, sum)) as base::Fmadds gives it: dz is a float,
  // so dz x dz is exact in a double and one add rounds as the fma does (no
  // call to the fma's emulation on CPUs without FMA; anything else, such as
  // a NaN, takes Fmadds's own call to base::Fma).
  sum = base::Fmadds(dz, dz, sum);
  return float(std::sqrt(sum));
}

// Whether (x, z) is inside the rectangle of corners 0 and 2 (16-byte points
// at `corners`), as the originals' four compares (a NaN is inside).
bool Inside(uint32_t corners, double x, double z) {
  return !(x < Lfs(corners + 0)) && !(x > Lfs(corners + 32)) &&
         !(z < Lfs(corners + 8)) && !(z > Lfs(corners + 40));
}

// The same reads from host bytes in the guest's order (a range translated
// once): a word, a float as lfs loads it.
uint32_t WordAt(const uint8_t* p) {
  uint32_t v;
  std::memcpy(&v, p, 4);
  return __builtin_bswap32(v);
}
double LfsAt(const uint8_t* p) {
  return double(std::bit_cast<float>(WordAt(p)));
}
bool InsideAt(const uint8_t* corners, double x, double z) {
  return !(x < LfsAt(corners + 0)) && !(x > LfsAt(corners + 32)) &&
         !(z < LfsAt(corners + 8)) && !(z > LfsAt(corners + 40));
}
// ViewMask over the records' bytes (`records`, the 14 records translated
// once): the same words, each read again on every call. `in_image` (when
// given) is cleared when a camera pass's enabled word read isn't in the
// image's data (a read that may not be a plain one).
uint32_t ViewMaskAt(const uint8_t* records, uint32_t view, bool* in_image = nullptr) {
  uint32_t mask = 0;
  for (uint32_t i = 0; i < 14; i++) {
    const uint8_t* record = records + schema::SceneryViewMask::kSize * i;
    if (WordAt(record + 0) != view) {  // view
      continue;
    }
    const schema::CameraPass pass = PassAt(WordAt(record + 8));  // camera_pass
    if (in_image && uint64_t(pass.enabled_address() - memory::kImageStart) + 4 >
                        memory::kImageBytes) {
      *in_image = false;
    }
    if (pass.enabled() != 0) {
      mask |= WordAt(record + 12);  // bits
    }
  }
  return mask;
}

}  // namespace

// --log_course_models, once the lists are cut and their loads asked for.
void LogModels(const List& models, uint32_t in_range) {
  static std::chrono::steady_clock::time_point last;
  const auto now = std::chrono::steady_clock::now();
  if (now - last < std::chrono::seconds(5)) {
    return;
  }
  last = now;
  uint32_t loaded = 0;
  double farthest = 0;
  for (uint32_t i = 0; i < models.count(); i++) {
    const Item item(list_items::Slot(models.pointers() + 4 * i));
    farthest = std::max(farthest, double(item.distance()));
    const uint32_t object = item.object();
    loaded += object != 0 && IsLoaded(object) != 0;
  }
  ITC_LOG_INFO("course models: {} in range, {} kept, {} loaded, the last {:.0f} away", in_range,
               models.count(), loaded, farthest);
}

uint32_t CollectAreas(uint32_t stack, uint32_t manager, uint32_t view,
                      uint32_t viewport, uint32_t r3) {
  ITC_NATIVE_RUNNING("sub_820F3098 Scenery::CollectAreas");
  // memcpy's r3: the corners' copy in the original's frame.
  const uint32_t copy = stack - 288 + 80;
  const Manager m(manager);
  const Viewport v(viewport);
  const schema::CourseSet set = m.course_set();
  const double far = v.far_distance();
  const uint32_t file = set.area_file().address;
  const double far_plus = float(far + Lfs(kAreaMargin));
  const uint32_t count = std::byteswap(schema::SceneryDataFile(file).count());  // little-endian
  if (count == 0) {
    return r3;
  }
  const double half = Lfs(kHalf);
  const double zero = double(G::zero());
  const double none = Lfs(kNoDistance);
  for (uint32_t area = 0; area < count; area++) {
    const uint32_t entry = game_data::GetEntry(file, area, false);
    const uint32_t corners = FileEntry(entry).corners_address();
    r3 = copy;
    const double eye_x = v.eye_x();
    const double eye_z = v.eye_z();
    double nearest = none;
    if (Inside(corners, eye_x, eye_z)) {
      nearest = zero;
    } else {
      // The eye moved by half the far distance each way in x and z: inside
      // the rectangle, that's the distance; else the corners' nearest so far.
      const double shift = float(far * half);
      for (uint32_t i = 0; i < 4; i++) {
        const double x = float(eye_x + ((i & 1) != 0 ? shift : -shift));
        const double z = float(eye_z + ((i & 2) != 0 ? shift : -shift));
        if (Inside(corners, x, z)) {
          nearest = shift;
          break;
        }
        const double distance = CornerDistance(Lfs(corners + 16 * i),
                                               Lfs(corners + 16 * i + 8), eye_x, eye_z);
        if (!(distance > nearest)) {
          nearest = distance;
        }
      }
    }
    if (far_plus < nearest) {
      continue;
    }
    r3 = ListAdd(m.list_a_pool_address(), nearest, area, 0, ViewMask(view), manager);
  }
  return r3;
}

uint32_t CollectModels(uint32_t stack, uint32_t manager, uint32_t view,
                       uint32_t viewport, uint32_t r3) {
  ITC_NATIVE_RUNNING("sub_820F32D0 Scenery::CollectModels");
  const uint32_t copy = stack - 320 + 80;
  const Manager m(manager);
  const Viewport v(viewport);
  const List list_a(m.list_a_pool_address());
  const schema::CourseSet set = m.course_set();
  const double far_plus = float(v.far_distance() + Lfs(kModelMargin));
  const uint32_t file = set.area_file().address;
  if (list_a.count() == 0) {
    return r3;
  }
  const double zero = double(G::zero());
  const double none = Lfs(kNoDistance);
  // Per model of every area seen, each frame: the view masks' records, the
  // viewport and the area's model records translated once each (the image,
  // the heap or a file's blob) and read again from those bytes wherever the
  // original reads them (ListAdd's stores between models are seen); any of
  // them not in plain memory by address, as before.
  const uint8_t* const masks = guest::PlainRange(G::view_masks_address(),
                                                 14 * schema::SceneryViewMask::kSize);
  const uint8_t* const eye = guest::PlainRange(v.eye_x_address(), 12);  // +1600 to +1611
  for (uint32_t i = 0; i < list_a.count(); i++) {
    const Item item(list_items::Slot(list_a.pointers() + 4 * i));
    const uint32_t area = item.area();
    const uint32_t entry = game_data::GetEntry(file, area, false);
    r3 = entry;
    // The area's models: a big-endian count at +0, 96-byte records from +96
    // (+0 the model's number, +32 its four corners).
    const uint32_t models = FileEntry(entry).count();
    uint32_t record = FileEntry(entry).model_number_address();
    const uint32_t first_record = record;
    const uint8_t* bytes =
        models != 0 && models <= 0x02AAAAAAu ? guest::PlainRange(record, models * 96) : nullptr;
    // The view's mask, read again for each model past the distance checks:
    // its records and camera passes are the image's data, read as plain
    // bytes, so it's kept from the area's first read while no store reaches
    // the image (ListAdd's, the only ones between; noted by
    // ListAddNoting). Read anew for each area (after GetEntry).
    bool mask_known = false;
    uint32_t known_mask = 0;
    for (uint32_t k = models; k != 0; k--, record += 96) {
      if (bytes) [[likely]] {
        const uint8_t* const at = bytes + (record - first_record);
        const uint32_t number = WordAt(at);
        const uint8_t* const corners = at + 32;
        r3 = copy;
        const double eye_x = eye ? LfsAt(eye) : double(v.eye_x());
        const double eye_z = eye ? LfsAt(eye + 8) : double(v.eye_z());
        double nearest = none;
        for (uint32_t c = 0; c < 4; c++) {
          const double distance = CornerDistance(LfsAt(corners + 16 * c),
                                                 LfsAt(corners + 16 * c + 8), eye_x, eye_z);
          if (!(distance > nearest)) {
            nearest = distance;
          }
        }
        if (far_plus < nearest) {
          continue;
        }
        if (InsideAt(corners, eye_x, eye_z)) {
          nearest = zero;
        }
        uint32_t mask;
        if (mask_known) {
          mask = known_mask;
        } else if (masks) {
          bool in_image = true;
          mask = ViewMaskAt(masks, view, &in_image);
          // Kept only where every word read was the image's (the records
          // are, `masks` being its bytes; the passes checked).
          mask_known = in_image && masks >= memory::g_image &&
                       masks + 14 * schema::SceneryViewMask::kSize <=
                           memory::g_image + memory::kImageBytes;
          known_mask = mask;
        } else {
          mask = ViewMask(view);
        }
        if (mask == 0) {
          continue;
        }
        bool reached_image = false;
        r3 = ListAddNoting(m.list_b_pool_address(), nearest, area, number, mask, manager,
                           &reached_image);
        if (reached_image) {
          mask_known = false;
        }
        continue;
      }
      const uint32_t number = Load(record);
      const uint32_t corners = record + 32;
      r3 = copy;
      const double eye_x = v.eye_x();
      const double eye_z = v.eye_z();
      double nearest = none;
      for (uint32_t c = 0; c < 4; c++) {
        const double distance = CornerDistance(Lfs(corners + 16 * c),
                                               Lfs(corners + 16 * c + 8), eye_x, eye_z);
        if (!(distance > nearest)) {
          nearest = distance;
        }
      }
      if (far_plus < nearest) {
        continue;
      }
      if (Inside(corners, eye_x, eye_z)) {
        nearest = zero;
      }
      const uint32_t mask = ViewMask(view);
      if (mask == 0) {
        continue;
      }
      r3 = ListAdd(m.list_b_pool_address(), nearest, area, number, mask, manager);
    }
  }
  return r3;
}

uint32_t RefreshCameraPasses(const Calls& calls, uint32_t frame) {
  constexpr uint32_t kCameraPassUpdate = 0x820A3978;
  uint32_t set = 0;
  // The camera passes the table names, set from their viewports when enabled.
  for (uint32_t i = 0; i < 14; i++) {
    const schema::SceneryViewMask record = ViewMaskAt(i);
    const uint32_t pass = PassAt(record.camera_pass()).address;
    if (schema::CameraPass(pass).enabled() == 0) {
      continue;
    }
    cameras::FromViewport(pass, record.view(), record.viewport_entry());
    const uint32_t from_viewport = frame - 112;
    guest::StoreU32(from_viewport, frame);
    const uint32_t args[1] = {pass};
    calls.call(calls.user, kCameraPassUpdate, args, 1, from_viewport, 0x820AA534);
    set |= 1u << (record.camera_pass() & 31);
  }
  return set;
}

uint32_t Update(const Calls& calls, uint32_t stack, uint32_t manager,
                const UpdateRegisters& registers, bool native_queue) {
  ITC_NATIVE_RUNNING("sub_820F4558 Scenery::Update");
  const uint32_t frame = stack - 208;
  guest::StoreU32(frame, stack);
  const Manager m(manager);
  const uint32_t list_a = m.list_a_pool_address(), list_b = m.list_b_pool_address();
  const double far = Viewport(ViewportOf(0)).far_distance();
  RefreshCameraPasses(calls, frame);
  ListClear(list_a);
  ListClear(list_b);
  // A list sorted and cut to its cap when above 1 item; `limit` before the
  // cut (list B's LimitLargeModels).
  auto sort_and_cut = [&](uint32_t list, uint32_t cap_at, const auto& limit) {
    const List l(list);
    const uint32_t count = l.count();
    if (count <= 1) {
      return;
    }
    ListSort(list, 0, int32_t(count - 1));
    limit();
    const uint32_t sorted = l.count();
    const uint32_t cap = Load(cap_at);
    l.set_count(sorted > cap ? cap : sorted);
  };
  for (int32_t view = 0; view < int32_t(m.view_count_minus_1() + 1); view++) {
    CollectAreas(frame, manager, uint32_t(view),
                 ViewportOf(uint32_t(view)), manager);
  }
  sort_and_cut(list_a, m.area_count_streamed_address(), [] {});
  uint32_t views = 0;
  for (; int32_t(views) < int32_t(m.view_count_minus_1() + 1); views++) {
    CollectModels(frame, manager, views,
                  ViewportOf(views), manager);
  }
  const uint32_t in_range = List(list_b).count();
  sort_and_cut(list_b, m.model_cap_address(), [&] {
    // What the original's stack holds where LimitLargeModels' table reads
    // past its five words: CollectModels' saves of r25 and r26, then
    // LimitLargeModels' own __savegprlr_27 (r27 to r31, the link register).
    StoreDoubleword(frame - 64, registers.r25);
    StoreDoubleword(frame - 56, registers.r26);
    StoreDoubleword(frame - 48, 0xFFFFFFFF826C0000ull);
    StoreDoubleword(frame - 40, 0xFFFFFFFF826BAC00ull);
    StoreDoubleword(frame - 32, uint64_t(4) * views);
    StoreDoubleword(frame - 24, views);
    StoreDoubleword(frame - 16, registers.r3);
    guest::StoreU32(frame - 8, 0x820F46D0);
    LimitLargeModels(manager, frame);
  });
  uint32_t r3;
  if (m.mode() == 0) {
    ListLoadAll(calls, frame, manager, list_a, native_queue);
    r3 = ListLoadAll(calls, frame, manager, list_b, native_queue);
  } else {
    ListStream(calls, frame, manager, list_a, native_queue);
    r3 = ListStream(calls, frame, manager, list_b, native_queue);
  }
  if (ITC_FLAG(log_course_models)) {
    LogModels(List(list_b), in_range);
  }
  // The visible areas: list A's loaded items with a mask, with list B's
  // loaded models of the same area within the far distance.
  const List a(list_a), b(list_b);
  m.set_visible_count(0);
  for (uint32_t i = 0; i < a.count(); i++) {
    const Item item(list_items::Slot(a.pointers() + 4 * i));
    const VisibleArea entry(m.visible_count() * VisibleArea::kSize + m.visible_areas().address);
    r3 = item.object();
    if (r3 == 0) {
      continue;
    }
    r3 = IsLoaded(r3);
    if (r3 == 0) {
      continue;
    }
    const uint32_t mask = item.mask();
    if (mask == 0) {
      continue;
    }
    entry.set_mask(mask);
    entry.set_model_count(0);
    entry.set_lights(item.object());
    const uint32_t models = b.count();
    for (uint32_t n = 0; n < models; n++) {
      const Item model(list_items::Slot(b.pointers() + 4 * n));
      if (model.mask() == 0) {
        continue;
      }
      if (far < model.distance()) {
        break;
      }
      if (model.area() != item.area()) {
        continue;
      }
      r3 = model.object();
      if (r3 == 0) {
        continue;
      }
      r3 = IsLoaded(r3);
      if (r3 == 0) {
        continue;
      }
      r3 = model.object();
      SetVisible(r3, 1);
      const uint32_t count = entry.model_count();
      guest::StoreU32(entry.models_address() + 4 * count, model.object());
      entry.set_model_count(entry.model_count() + 1);
    }
    if (entry.model_count() != 0) {
      r3 = item.object();
      SetVisible(r3, 1);
      m.set_visible_count(m.visible_count() + 1);
    }
  }
  if (m.mode() != 0) {
    ReleaseUnused(calls, frame, manager, list_a);
    r3 = ReleaseUnused(calls, frame, manager, list_b);
  }
  return r3;
}

namespace {

using ListGlobals = schema::SceneryListsGlobals;
constexpr uint32_t kViewCopy = ListGlobals::view_address();  // the camera pass's view
constexpr uint32_t kTextureProviderSet = 0x82594718;
constexpr uint32_t kMemcpy = 0x825A7410;
constexpr uint32_t kDrawShape = 0x82147D88;
constexpr uint32_t kPointListDraw = 0x82148058;
constexpr uint32_t kFrameBytes = 384;

uint32_t GuestCall(const scenery_lists::DrawCalls& calls, uint32_t frame, uint32_t lr,
                   uint32_t function, std::initializer_list<uint32_t> args) {
  return calls.call(calls.user, function, args.begin(), int(args.size()), frame, lr);
}

}  // namespace

uint32_t ListModel(uint32_t nodes, uint32_t index) {
  auto node_at = [&](uint32_t at) {
    return (uint32_t(int32_t(int16_t(guest::LoadU16(at)))) << 2) + nodes;
  };
  uint32_t node = node_at(nodes + 260);
  for (uint32_t k = index; k != 0; k--) {
    node = node_at(node);
  }
  const int32_t slot = int16_t(guest::LoadU16(node + 2));
  return Load((uint32_t(slot + 67) << 2) + nodes);
}

uint32_t DrawSetListsViewProjection(uint32_t pass) {
  return PassAt(PassDesc(pass).camera_pass()).view_projection_address();
}

uint32_t DrawSetLists(const scenery_lists::DrawCalls& calls, uint32_t stack,
                      uint32_t manager, uint32_t pass) {
  ITC_NATIVE_RUNNING("sub_820F52A8 Scenery::DrawSetLists");
  const uint32_t frame = stack - kFrameBytes;
  guest::StoreU32(frame, stack);  // the back chain, as stwu
  const Manager m(manager);
  const PassDesc p(pass);
  const schema::CourseSet s = m.course_set();
  const schema::CameraPass camera_pass = PassAt(p.camera_pass());
  const uint32_t camera = camera_pass.address;
  const uint32_t provider = m.texture_provider_address();
  const uint32_t textures = s.texture_animations().address;
  // The set's ModelLists drawn here (its entries 4, 5 and 6).
  const uint32_t list_a = s.list_c_count_address(), list_b = s.list_d_count_address(),
                 list_c = s.list_e_count_address();
  const uint32_t points = s.points_address();
  // The provider's slot 1 = the set's XPR.
  const uint32_t set_slot = m.texture_provider().set();
  if (set_slot != kTextureProviderSet ||
      !scenery_lists::TextureProviderSet(provider, 1, s.xpr_address())) {
    GuestCall(calls, frame, 0x820F5340, set_slot, {provider, 1, s.xpr_address()});
  }
  G::set_key_a(p.key_a());
  G::set_key_b(p.key_b());
  matrix_math::Copy(kViewCopy, camera_pass.view_address());
  uint32_t r3 = kViewCopy;
  const uint32_t view_projection = camera_pass.view_projection_address();  // the original's r24
  const uint32_t world = frame + 80;
  const uint32_t copy = frame + 192;
  // Before each list: the identity at +80 and the view-projection's copy at
  // +192 (memcpy natively where it can, else its original).
  auto prepare = [&](uint32_t lr) {
    for (uint32_t row = 0; row < 4; row++) {
      for (uint32_t i = 0; i < 4; i++) {
        guest::StoreU32(world + 16 * row + 4 * i, row == i ? 0x3F800000u : 0u);
      }
    }
    if (c_runtime::Memcpy(copy, view_projection, 64)) {
      r3 = copy;
    } else {
      r3 = GuestCall(calls, frame, lr, kMemcpy, {copy, view_projection, 64});
    }
  };
  const double zero = double(G::zero());
  const double far = double(ListGlobals::point_range_far());
  const double near = double(ListGlobals::point_range_near());
  // A model's shape 0 with the range at `range`: natively, else (nothing
  // done) through its adapter.
  auto draw = [&](uint32_t model, uint32_t range, uint32_t lr) {
    guest::StoreFloat(range + 0, float(near));
    guest::StoreFloat(range + 4, float(far));
    guest::StoreFloat(range + 8, float(zero));
    guest::StoreFloat(range + 12, float(zero));
    const uint32_t draw_frame = frame - scenery_lists::kSceneryDrawShapeFrame;
    guest::StoreU32(draw_frame, frame);
    const auto drawn = scenery_lists::SceneryDrawShape(calls, draw_frame, model,
                                                       copy, world, 0, 0, 0, range, 0,
                                                       view_projection);
    if (drawn) {
      r3 = drawn->r3;
    } else {
      r3 = GuestCall(calls, frame, lr, kDrawShape, {model, copy, world, 0, 0, 0, range, 0});
    }
  };
  prepare(0x820F53B4);
  // Our course draws' blocks for the pass (its view-projection's copy).
  draws::course_frame::OnPass(pass, copy);
  for (uint32_t i = 0; int32_t(i) < int32_t(schema::ModelList(list_a).count()); i++) {
    const uint32_t model = ListModel(list_a + 4, i);
    schema::SceneryModel(model).set_texture_provider(provider);
    schema::SceneryModel(model).set_animations(textures);
    draw(model, frame + 176, 0x820F5454);
  }
  prepare(0x820F54A8);
  for (uint32_t i = 0; int32_t(i) < int32_t(schema::ModelList(list_b).count()); i++) {
    r3 = scenery_lists::IsBEntryOn(int32_t(i));
    if (r3 == 0) {
      continue;
    }
    const uint32_t model = ListModel(list_b + 4, i);
    scenery_lists::ResetDrawState(model);
    schema::SceneryModel(model).set_texture_provider(provider);
    schema::SceneryModel(model).set_animations(textures);
    draw(model, frame + 160, 0x820F5550);
  }
  if (int32_t(schema::ModelList(list_c).count()) > 0) {
    prepare(0x820F55B0);
    for (uint32_t i = 0; int32_t(i) < int32_t(schema::ModelList(list_c).count()); i++) {
      r3 = scenery_lists::IsCEntryOn(i);
      if (r3 == 0) {
        continue;
      }
      const uint32_t model = ListModel(list_c + 4, i);
      scenery_lists::ResetDrawState(model);
      schema::SceneryModel(model).set_texture_provider(provider);
      schema::SceneryModel(model).set_animations(textures);
      draw(model, frame + 144, 0x820F5658);
    }
  }
  if (int32_t(s.points_count()) > 0) {
    prepare(0x820F56B8);
    for (uint32_t i = 0; int32_t(i) < int32_t(s.points_count()); i++) {
      r3 = scenery_lists::PointListIsEntryOn(int32_t(i));
      if (r3 == 0) {
        continue;
      }
      const schema::RaceProgress race = schema::RaceStatesGlobals::progress();
      s.set_points_provider(provider);
      s.set_points_animations(textures);
      // Entry 0's lap record's lap time count (76 bytes a record).
      s.set_points_race_word(
          Load(race.e0_lap_record() * 76u + race.e0_lap_time_count_address()));
      const uint32_t draw_frame = frame - scenery_lists::kPointListDrawFrame;
      guest::StoreU32(draw_frame, frame);
      const auto drawn = scenery_lists::PointListDraw(calls, draw_frame, points, i, camera,
                                                      view_projection, points);
      if (drawn) {
        r3 = *drawn;
      } else {
        r3 = GuestCall(calls, frame, 0x820F5714, kPointListDraw, {points, i, camera});
      }
    }
  }
  return r3;
}

}  // namespace course_scenery
