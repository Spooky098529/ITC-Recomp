// The app's second camera class natively (start_up.h,
// docs/functions/cameras.md: the object at the app's +120, made by App::App,
// with the camera it owns over Camera::Camera).

#include "app_start_up/start_up.h"

#include "base/flags.h"
#include "base/log.h"
#include "guest.h"
#include "lifted/lifted.h"
#include "lifted/regs.h"
#include "memory/c_runtime_heap.h"
#include "schema/cameras.h"
#include "schema/screen_objects.h"
#include "schema/video_output.h"

#include <cstring>

ITC_FLAG_DECLARE(bool, native_app_start_up);

namespace app_start_up {

namespace {

uint32_t Load(uint32_t address) { return guest::LoadU32(address); }
void Store(uint32_t address, uint32_t value) {
  guest::StoreU32(address, value);
}
void StoreVector(uint32_t to, uint32_t x, uint32_t y, uint32_t z, uint32_t w) {
  Store(to + 0, x);
  Store(to + 4, y);
  Store(to + 8, z);
  Store(to + 12, w);
}

// The objects are host (E5 step 4): their words through the view, at the
// field's address (`at`, an interior handle) less the object's.
template <typename V>
uint32_t LoadIn(const V& v, uint32_t at) {
  return uint32_t(v.load_at(at - v.address, 4));
}
template <typename V>
void StoreIn(const V& v, uint32_t at, uint32_t value) {
  v.store_at(at - v.address, 4, value);
}
// Four words (a vector) from `from` to `to`, as the originals' ld/std pairs:
// from guest memory (the frame) into a host object.
template <typename V>
void Copy16In(const V& v, uint32_t to, uint32_t from) {
  uint32_t words[4];
  for (int i = 0; i < 4; i++) {
    words[i] = Load(from + 4 * i);
  }
  for (int i = 0; i < 4; i++) {
    StoreIn(v, to + 4 * i, words[i]);
  }
}
// The same within a host object.
template <typename V>
void Copy16Within(const V& v, uint32_t to, uint32_t from) {
  uint32_t words[4];
  for (int i = 0; i < 4; i++) {
    words[i] = LoadIn(v, from + 4 * i);
  }
  for (int i = 0; i < 4; i++) {
    StoreIn(v, to + 4 * i, words[i]);
  }
}

// The floats the constructors load (lfs) and store (stfs), as their bits.
constexpr uint32_t kOne = 0x3F800000;         // [0x82000A30]
constexpr uint32_t kZero = 0x00000000;        // [0x82000A34]
constexpr uint32_t kFortyFive = 0x42340000;   // [0x8200267C], [0x82002564]
constexpr uint32_t kMinusTen = 0xC1200000;    // [0x8200277C]
constexpr uint32_t kMinusFortyFive = 0xC2340000;  // [0x820027A0]
constexpr uint32_t kMinusEightyNine = 0xC2B20000;  // [0x8200279C]
constexpr uint32_t kEightyNine = 0x42B20000;  // [0x82002798]
constexpr uint32_t kPointZeroNine = 0x3DB851EC;  // [0x820027AC]
constexpr uint32_t kOnePointFive = 0x3FC00000;  // [0x820027A8]
constexpr uint32_t kThirty = 0x41F00000;      // [0x82000D44]
constexpr uint32_t kTwoHundred = 0x43480000;  // [0x820027A4]
constexpr uint32_t kTen = 0x41200000;         // [0x82001FD8]

constexpr uint32_t kCameraConstruct = 0x82593908;  // Camera::Camera
constexpr uint32_t kMemberDelegateVtable = 0x8200833C;

}  // namespace

uint32_t AppCameraEntryConstruct(uint32_t entry) {
  ITC_NATIVE_RUNNING("sub_820A75E8 AppCameraEntry::AppCameraEntry");
  const schema::AppCameraEntry e(entry);
  e.set_vtable(0x82002580);
  e.set_unknown_4(0);
  e.set_unknown_8(0);
  e.set_unknown_12(0);
  return entry;
}

std::optional<uint32_t> AppCameraListConstruct(uint32_t list) {
  const schema::AppCameraList l(list);
  l.set_vtable(0x82002780);
  // A blob in PC memory (E5 step 5): the vector's words by address.
  const auto block =
      std::optional<uint32_t>(schema::NewAny_MessageVector_Allocate::New(16).address);
  if (!block) {
    return std::nullopt;
  }
  ITC_NATIVE_RUNNING("sub_820A98C0 AppCameraList::AppCameraList");
  // A std::vector (16 bytes: +4 the first, +8 the last, +12 the end; +0 not
  // written), cleared (sub_820A9198: erase(begin, end), sub_820A8F80, its
  // iterator checks never failing on one vector).
  const schema::NewAny_MessageVector_Allocate vector(*block);
  if (*block != 0) {
    vector.set_first(0);
    vector.set_last(0);
    vector.set_end(0);
  }
  l.set_vector(*block);
  if (*block != 0) {
    const uint32_t first = vector.first();
    const uint32_t last = vector.last();
    if (first != last) {
      vector.set_last(first);
    }
  }
  return list;
}

uint32_t AppCameraCameraConstruct(uint32_t camera, uint32_t frame,
                                  const AppCameraCalls& calls) {
  ITC_NATIVE_RUNNING("sub_820A9E28 AppCamera::Camera::Camera");
  calls.call(kCameraConstruct, frame, camera, 0x820A9E40);
  const schema::AppCameraCamera c(camera);
  c.set_vtable(0x820027B0);
  // Each vector's fourth word.
  for (const uint32_t at :
       {c.unknown_400_address(), c.unknown_416_address(), c.unknown_432_address(),
        c.unknown_448_address(), c.unknown_464_address(), c.unknown_480_address(),
        c.unknown_496_address(), c.unknown_512_address(), c.unknown_560_address(),
        c.unknown_576_address(), c.unknown_592_address(), c.unknown_608_address(),
        c.unknown_624_address(), c.unknown_640_address()}) {
    StoreIn(c, at + 12, kOne);
  }
  StoreVector(frame + 80, kZero, kZero, kZero, kOne);
  StoreVector(frame + 96, kZero, kZero, kZero, kOne);
  StoreIn(c, c.unknown_656_address() + 12, kOne);
  StoreIn(c, c.unknown_812_address(), kMinusFortyFive);
  StoreIn(c, c.unknown_816_address(), kFortyFive);
  StoreIn(c, c.unknown_804_address(), kMinusEightyNine);
  StoreIn(c, c.unknown_808_address(), kEightyNine);
  StoreIn(c, c.unknown_672_address(), kFortyFive);
  StoreIn(c, c.unknown_676_address(), kPointZeroNine);
  StoreIn(c, c.unknown_680_address(), kOnePointFive);
  StoreIn(c, c.unknown_684_address(), kZero);
  StoreIn(c, c.unknown_688_address(), kThirty);
  StoreIn(c, c.unknown_692_address(), kTwoHundred);
  Copy16In(c, c.unknown_624_address(), frame + 80);
  Copy16In(c, c.unknown_640_address(), frame + 96);
  StoreVector(frame + 80, kZero, kZero, kZero, kOne);
  StoreVector(frame + 96, kZero, kZero, kZero, kOne);
  StoreVector(frame + 112, kZero, kZero, kTen, kOne);
  Copy16In(c, c.unknown_656_address(), frame + 96);
  Copy16In(c, c.unknown_400_address(), frame + 80);
  Copy16In(c, c.unknown_416_address(), frame + 112);
  Copy16Within(c, c.unknown_432_address(), c.position_x_address());  // Camera::Camera's position
  Copy16Within(c, c.unknown_448_address(), c.unknown_416_address());
  Copy16Within(c, c.unknown_464_address(), c.unknown_416_address());
  return camera;
}

std::optional<uint32_t> AppCameraConstruct(uint32_t object, uint32_t block,
                                           uint32_t frame, const AppCameraCalls& calls) {
  const schema::AppCamera a(object);
  const schema::AppCameraBlock b(block);
  a.set_unknown_4(0);
  a.set_vtable_8(0x82002680);
  a.set_vtable_12(0x82002690);
  a.set_vtable(0x820026B8);
  a.set_vtable_8(0x820026A8);
  a.set_vtable_12(0x8200269C);
  a.set_service(b.service());
  // The fourth word of each vector: the two at +48, the matrices' rows.
  for (const uint32_t at :
       {a.unknown_48_address(), a.unknown_48_address() + 16, a.unknown_96_address(),
        a.unknown_96_address() + 16, a.unknown_96_address() + 32, a.unknown_96_address() + 48,
        a.unknown_160_address(), a.unknown_160_address() + 16, a.unknown_160_address() + 32,
        a.unknown_160_address() + 48, a.unknown_240_address(), a.unknown_240_address() + 16,
        a.unknown_240_address() + 32, a.unknown_240_address() + 48}) {
    StoreIn(a, at + 12, kOne);
  }
  // The camera, the list and the entry in host memory (E5 step 4; operator
  // new's blocks before: 0x820A8C34, 0x820A8C58 and 0x820A8C7C).
  static_assert(schema::AppCameraCamera::kSize == kAppCameraCameraBytes);
  const uint32_t camera_block = schema::AppCameraCamera::New().address;
  ITC_NATIVE_RUNNING("sub_820A8B88 AppCamera::AppCamera");
  a.set_camera(calls.camera(camera_block));
  const uint32_t list = calls.list(schema::AppCameraList::New().address);
  a.set_list(list);
  const uint32_t entry = AppCameraEntryConstruct(schema::AppCameraEntry::New().address);
  // The list's slot 1 with the entry; the camera's slot 1 (45.0).
  calls.virtual_call(a.list().address, 4, frame, entry, {}, {}, 0x820A8CAC);
  calls.virtual_call(a.camera().address, 4, frame, {}, {}, kFortyFive, 0x820A8CC8);
  a.set_unknown_316(0);
  a.set_unknown_320(0);
  a.set_unknown_340(0);
  a.set_unknown_324(1);
  a.set_unknown_328(1);
  a.set_unknown_332(10);
  a.set_unknown_336(10);
  a.set_unknown_344(2);
  // The block's +4 interface: its slot 1's object's slot 3 (the screen: the
  // video output, video-output.toml's).
  const uint32_t service = calls.virtual_call(b.service().address, 4, frame, {}, {}, {}, 0x820A8D08);
  const uint32_t screen = calls.virtual_call(service, 12, frame, {}, {}, {}, 0x820A8D18);
  Store(frame + 92, kOne);
  Store(frame + 108, kOne);
  Store(frame + 80, kZero);
  Store(frame + 96, kZero);
  Store(frame + 100, kZero);
  Store(frame + 104, kZero);
  Store(frame + 84, kMinusTen);
  Store(frame + 88, kMinusTen);
  const auto camera = a.camera();
  Copy16In(camera, camera.position_x_address(), frame + 80);
  Copy16In(a.camera(), a.camera().angles_x_address(), frame + 96);
  // The camera's slot 0 (the screen's size), then slot 1 again (45.0).
  calls.virtual_call(a.camera().address, 0, frame, schema::VideoOutput(screen).display_width(),
                     schema::VideoOutput(screen).display_height(), kZero, 0x820A8D98);
  calls.virtual_call(a.camera().address, 4, frame, {}, {}, kFortyFive, 0x820A8DB0);
  // Three handlers (key 0 each) on the block's +0 interface: slots 4, 3 and
  // 1 with member delegates on the frame (+112, +128, +144), the word before
  // the second and third left 0x82000ABC.
  struct Handler {
    uint32_t function, delegate, slot, ret;
  };
  const Handler handlers[] = {
      {0x820A8860, frame + 112, 16, 0x820A8DF8},
      {0x820A8840, frame + 128, 12, 0x820A8E44},
      {0x820A8850, frame + 144, 4, 0x820A8E90},
  };
  for (int i = 0; i < 3; i++) {
    const Handler& h = handlers[i];
    Store(frame + 84, 0);
    Store(frame + 80, h.function);
    Store(h.delegate + 0, kMemberDelegateVtable);
    Store(h.delegate + 4, object);
    Store(h.delegate + 8, h.function);
    Store(h.delegate + 12, 0);
    if (i > 0) {
      Store(handlers[i - 1].delegate, 0x82000ABC);
    }
    Store(frame + 80, 0);
    calls.virtual_call(b.handlers().address, h.slot, frame, frame + 80, h.delegate, {}, h.ret);
  }
  return object;
}

// --- The per-tick handlers (the member delegates AppCamera::AppCamera adds) ---
//
// sub_820A8860, sub_820A8840 and sub_820A8850 are thunks to the AppCamera's
// vtable slots 45, 46 and 47 (+180, +184, +188); in play (vtable 0x820026B8)
// the first two are sub_820A86B0 and the third sub_820A8708. sub_820A86B0
// takes the list's last entry (slot 15, sub_820A8408: the list's slot 3,
// sub_820A96D0: the vector's last word, through sub_820A9330's checked
// element address) and, when there is one, runs slot 43 (sub_820A8508) on
// it: the entry's and the camera's slots, most of them empty in play.
//
// Ported below as the lifted bodies (lift.py's) do it, with each virtual
// call made directly where its vtable word is the function seen in play and
// by address (lifted::Call, the same registers) otherwise: the same writes
// (the frames' saved words and back chains included), calls, r3 and f1.
// The known leaves: sub_820A8408, sub_820A96D0 (and sub_820A9330),
// sub_820A8508, sub_820A8708 (lifted, no entry of their own), sub_820A8960
// (r3 = [this + 324] != 0), sub_820A70A8 (stw r4,4(r3)), the empty
// sub_82106540 (registers left) and sub_825C8388 (r3 = 0), each leaving f1.

namespace {

constexpr uint32_t kSlot15LastEntry = 0x820A8408;
constexpr uint32_t kListLast = 0x820A96D0;
constexpr uint32_t kSlot43EntryUpdate = 0x820A8508;
constexpr uint32_t kTickHandler = 0x820A86B0;   // slots 45 and 46
constexpr uint32_t kMessageHandler = 0x820A8708;  // slot 47
constexpr uint32_t kHasCamera = 0x820A8960;     // slot 33
constexpr uint32_t kStoreR4At4 = 0x820A70A8;    // the entry's slot 16
constexpr uint32_t kEmpty = 0x82106540;         // the entry's slots 3 to 7
constexpr uint32_t kReturnZero = 0x825C8388;    // the entry's slots 13 and 14

// The registers a lifted body hands a call (LIFTED_ARGS): r3 to r10, f1
// (f2 to f13 are 0 in these bodies), the return address and r31.
lifted::Args MakeArgs(uint64_t r1, uint64_t r13, const uint64_t (&r)[8], double f1,
                      uint32_t lr, uint32_t r31) {
  lifted::Args a;
  a.r1 = r1;
  a.r13 = r13;
  for (int i = 0; i < 8; i++) {
    a.r[i] = r[i];
  }
  a.f[0] = f1;
  a.lr = lr;
  a.r31 = r31;
  return a;
}

// The function in `object`'s vtable at byte `offset`.
uint32_t SlotOf(uint32_t object, uint32_t offset) {
  return guest::LoadU32(lifted::VtableWord(object) + offset);
}

// The AppCamera's own fields (a host type since E5 step 4; its lone members
// in the host's order, as its handle's loads give them) read in place, the
// object found inline at each read (calls by address run between reads);
// through the handle where `self` isn't one.
const schema::AppCameraData* Own(uint32_t self) { return schema::AppCamera(self).direct(); }
uint32_t SelfSlot(uint32_t self, uint32_t offset) {
  const schema::AppCameraData* d = Own(self);
  return d ? guest::LoadU32(d->vtable + offset) : SlotOf(self, offset);
}

// stwu r1,-bytes(r1): the back chain written, r1's high word kept.
uint64_t PushFrame(uint64_t r1, uint32_t bytes) {
  const uint32_t ea = uint32_t(r1) - bytes;
  guest::StoreU32(ea, uint32_t(r1));
  return (r1 & 0xFFFFFFFF00000000ull) | ea;
}

// sub_820A96D0 (the list's slot 3: its vector's last word, or 0 when it is
// empty or has no block) with sub_820A9330 (the vector's element address,
// its range checks) for `list`; f1 the caller's. nullopt, with nothing
// done, where a range check would fail (the original's error paths: the
// caller calls it by address instead).
std::optional<lifted::Result> ListLast(uint64_t r1, uint32_t list, double f1) {
  // The list (an AppCameraList, host) and its vector (12 bytes, a blob or
  // the heap: the guest's order) each found once, rather than each word
  // through its handle; through the handle where they aren't.
  const schema::AppCameraListData* own = schema::AppCameraList(list).direct();
  const uint32_t vector =
      own ? own->vector : guest::LoadU32(schema::StdWordVectorOwner(list).vector_address());
  const schema::StdWordVector v(vector);
  const uint8_t* plain = guest::PlainRange(vector, schema::StdWordVector::kSize);
  const auto word = [&](uint32_t address) {
    if (plain) {
      uint32_t w;
      std::memcpy(&w, plain + (address - vector), 4);
      return __builtin_bswap32(w);
    }
    return guest::LoadU32(address);
  };
  const uint32_t first = word(v.first_address());
  const uint32_t last = first == 0 ? 0 : word(v.last_address());
  const int32_t count = first == 0 ? 0 : int32_t(last - first) >> 2;
  if (count < 0 || first > last) {
    return std::nullopt;
  }
  // sub_820A96D0's frame: its saved return address (0 as lifted) and back
  // chain.
  guest::StoreU32(uint32_t(r1) - 8, 0);
  r1 = PushFrame(r1, 96);
  if (count == 0) {
    return lifted::Result{0, f1};
  }
  // sub_820A9330 for the last index: its frame (the return address, r30
  // and r31 saved as 0, as lifted), the vector and its first word written
  // at +80 and +84 (and stored back as a doubleword).
  const uint32_t index = uint32_t(count - 1);
  guest::StoreU32(uint32_t(r1) - 8, 0);
  guest::StoreU64(uint32_t(r1) - 24, 0);
  guest::StoreU64(uint32_t(r1) - 16, 0);
  r1 = PushFrame(r1, 112);
  guest::StoreU32(uint32_t(r1) + 80, vector);
  guest::StoreU32(uint32_t(r1) + 84, first);
  guest::StoreU64(uint32_t(r1) + 80, uint64_t(vector) << 32 | first);
  const uint32_t element = first + (index << 2);
  // Its checks (first <= last, first <= element < last) hold: the element
  // is the last whole word before `last`.
  return lifted::Result{guest::LoadU32(schema::StdWordVectorElement(element).value_address()),
                        f1};
}

// sub_820A8508 (AppCamera slot 43): r[0] = the AppCamera, r[1] = the entry.
lifted::Result EntryUpdate(uint64_t r1, uint64_t r13, const uint64_t (&in)[8]) {
  ITC_NATIVE_RUNNING("sub_820A8508 AppCamera::UpdateEntry");
  r1 = PushFrame(r1, 112);
  const uint32_t self = uint32_t(in[0]);
  const uint64_t entry = in[1];
  const schema::AppCameraData* own = Own(self);
  const uint32_t camera = own ? own->camera : guest::LoadU32(self + 28);
  uint64_t r[8];
  for (int i = 0; i < 8; i++) {
    r[i] = in[i];
  }
  double f1 = 0.0;
  // The entry's vtable word, read again after any call by address (which
  // could change it; the known leaves don't).
  uint32_t entry_vtable = 0;
  // A call by address with the registers as they are (r31 the entry).
  const auto call = [&](uint32_t function, uint32_t lr) {
    const lifted::Result o =
        lifted::Call(function, MakeArgs(r1, r13, r, f1, lr, uint32_t(entry)));
    r[0] = o.r3;
    f1 = o.f1;
    entry_vtable = 0;
  };
  // The entry's slots, each made directly when it is the one seen in play.
  const auto entry_slot = [&](uint32_t offset, uint32_t lr) {
    r[0] = entry;
    if (entry_vtable == 0) {
      entry_vtable = lifted::VtableWord(uint32_t(entry));
    }
    const uint32_t function = guest::LoadU32(entry_vtable + offset);
    if (function == kEmpty) {
      return;
    }
    if (function == kStoreR4At4) {
      guest::StoreU32(uint32_t(entry) + 4, uint32_t(r[1]));
      return;
    }
    if (function == kReturnZero) {
      r[0] = 0;
      return;
    }
    call(function, lr);
  };
  bool update = uint32_t(entry) != 0;
  if (update) {
    const uint32_t has_camera = SelfSlot(self, 132);
    if (has_camera == kHasCamera) {
      const schema::AppCameraData* d = Own(self);
      r[0] = (d ? d->unknown_324 : guest::LoadU32(self + 324)) != 0 ? 1 : 0;
    } else {
      call(has_camera, 0x820A8538);
    }
    update = (r[0] & 0xFF) != 0;
  }
  if (update) {
    const schema::AppCameraData* d = Own(self);
    const uint32_t service = d ? d->service : guest::LoadU32(self + 16);
    r[0] = service;
    call(SlotOf(service, 8), 0x820A8554);
    r[1] = r[0];
    entry_slot(64, 0x820A856C);
    r[1] = camera;
    entry_slot(12, 0x820A8584);
    entry_slot(16, 0x820A859C);
    entry_slot(20, 0x820A85B4);
    entry_slot(24, 0x820A85CC);
    entry_slot(28, 0x820A85E4);
    entry_slot(52, 0x820A85F8);
    if ((r[0] & 0xFF) != 0) {
      r[0] = camera;
      call(SlotOf(camera, 68), 0x820A8614);
    }
    r[1] = 0;
    entry_slot(64, 0x820A862C);
    entry_slot(56, 0x820A8640);
    if ((r[0] & 0xFF) != 0) {
      r[0] = self;
      call(SelfSlot(self, 56), 0x820A865C);
    }
  }
  // The camera's slots 2 (Camera::Update, sub_82593568) and 5.
  r[0] = camera;
  call(SlotOf(camera, 8), 0x820A8670);
  r[0] = camera;
  call(SlotOf(camera, 20), 0x820A8684);
  return {r[0], f1};
}

// sub_820A86B0 (AppCamera slots 45 and 46): r[0] = the AppCamera.
lifted::Result TickHandler(uint64_t r1, uint64_t r13, const uint64_t (&in)[8]) {
  ITC_NATIVE_RUNNING("sub_820A86B0 AppCamera::Tick");
  // Its frame: the return address and r31 saved (0, as lifted), the back
  // chain.
  guest::StoreU32(uint32_t(r1) - 8, 0);
  guest::StoreU64(uint32_t(r1) - 16, 0);
  r1 = PushFrame(r1, 96);
  const uint32_t self = uint32_t(in[0]);
  uint64_t r[8];
  for (int i = 0; i < 8; i++) {
    r[i] = in[i];
  }
  // Slot 15: the list's last entry.
  lifted::Result o;
  bool done = false;
  const uint32_t last_entry = SelfSlot(self, 60);
  if (last_entry == kSlot15LastEntry) {
    // sub_820A8408: the list's (+32) slot 3, by tail call (its return
    // address 0x820A86D4, r31 0, f1 0).
    const schema::AppCameraData* d = Own(self);
    const uint32_t list = d ? d->list : guest::LoadU32(self + 32);
    const schema::AppCameraListData* list_own = schema::AppCameraList(list).direct();
    const uint32_t list_last =
        list_own ? guest::LoadU32(list_own->vtable + 12) : SlotOf(list, 12);
    if (list_last == kListLast) {
      if (const auto last = ListLast(r1, list, 0.0)) {
        o = *last;
        done = true;
      }
    }
    if (!done) {
      uint64_t lr8[8];
      for (int i = 0; i < 8; i++) {
        lr8[i] = r[i];
      }
      lr8[0] = list;
      o = lifted::Call(list_last, MakeArgs(r1, r13, lr8, 0.0, 0x820A86D4, 0));
      done = true;
    }
  } else {
    o = lifted::Call(last_entry, MakeArgs(r1, r13, r, 0.0, 0x820A86D4, self));
  }
  if (int32_t(o.r3) == 0) {
    return o;
  }
  // Slot 43 with the entry.
  r[0] = self;
  r[1] = o.r3;
  const uint32_t update = SelfSlot(self, 172);
  if (update == kSlot43EntryUpdate) {
    return EntryUpdate(r1, r13, r);
  }
  return lifted::Call(update, MakeArgs(r1, r13, r, o.f1, 0x820A86F0, self));
}

// sub_820A8708 (AppCamera slot 47): r[1] = an object, r[2] = the message;
// message 6 calls the object's slots 8, 7 and 5 with a zeroed word at the
// frame's +80. f1 the caller's.
lifted::Result MessageHandler(uint64_t r1, uint64_t r13, const uint64_t (&in)[8], double f1) {
  ITC_NATIVE_RUNNING("sub_820A8708 AppCamera::OnMessage");
  guest::StoreU32(uint32_t(r1) - 8, 0);
  guest::StoreU64(uint32_t(r1) - 24, 0);
  guest::StoreU64(uint32_t(r1) - 16, 0);
  r1 = PushFrame(r1, 112);
  uint64_t r[8];
  for (int i = 0; i < 8; i++) {
    r[i] = in[i];
  }
  const uint32_t object = uint32_t(in[1]);
  if (int32_t(guest::LoadU32(uint32_t(in[2]))) != 6) {
    return {r[0], f1};
  }
  struct Step {
    uint32_t offset, lr;
  };
  for (const Step step : {Step{32, 0x820A874C}, Step{28, 0x820A8768}, Step{20, 0x820A8784}}) {
    const uint32_t function = SlotOf(object, step.offset);
    guest::StoreU32(uint32_t(r1) + 80, 0);
    r[0] = in[1];
    r[1] = uint64_t(int64_t(r1) + 80);
    const lifted::Result o = lifted::Call(function, MakeArgs(r1, r13, r, f1, step.lr, object));
    r[0] = o.r3;
    f1 = o.f1;
  }
  return {r[0], f1};
}

// The thunks: the AppCamera's slot at `offset` by tail call (the caller's
// return address, r31 0, f1 to f13 0), the port above where it is the one
// seen in play.
template <uint32_t kOffset>
lifted::Result Thunk(const lifted::Args& a) {
  const uint32_t function = SelfSlot(uint32_t(a.r[0]), kOffset);
  if (ITC_FLAG(native_app_start_up)) {
    if (kOffset != 188 && function == kTickHandler) {
      return TickHandler(a.r1, a.r13, a.r);
    }
    if (kOffset == 188 && function == kMessageHandler) {
      return MessageHandler(a.r1, a.r13, a.r, 0.0);
    }
  }
  return lifted::Call(function, MakeArgs(a.r1, a.r13, a.r, 0.0, a.lr, 0));
}

[[maybe_unused]] const bool kRegistered =
    lifted::RegisterEntry(0x820A8860, &Thunk<180>, &ITC_FLAG(native_app_start_up)) &&
    lifted::RegisterEntry(0x820A8840, &Thunk<184>, &ITC_FLAG(native_app_start_up)) &&
    lifted::RegisterEntry(0x820A8850, &Thunk<188>, &ITC_FLAG(native_app_start_up));

}  // namespace

}  // namespace app_start_up
