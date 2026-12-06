// The action mappers as plain C++ (B7 in docs/rexglue-removal.md; the
// functions are in docs/functions/action-mappers.md): one mapper per player
// (2,896 bytes, vtable 0x82007F78) turning a logical pad's sticks and
// triggers and its listener's buttons into 30 actions (ids 151-180), the
// client list they're kept in, and their repeat and curve objects. The
// mappers are in host memory (E5 step 4; the menus, the pause menu and the
// car read them through the vtable, and lifted code by their handles), their
// arrays embedded objects read through interior handles, with the originals'
// float steps (single rounding after each
// operation, as the translated code does; built with -ffp-model=strict and
// -ffp-contract=off, flush-to-zero off: the adapters' job). Adapters:
// src/hooks/action_mappers.cpp.
//
// The calls the originals make through a repeat or curve object's vtable
// (slot 1) are made natively only for the functions seen in play
// (ActionRepeat::Update, sub_8210B568, and ActionCurve::Apply,
// sub_8210B5B8): the functions that make them check every object first
// (MapperCallsKnown) and the adapter runs the original when one isn't.

#pragma once

#include "guest.h"
#include "memory/handles.h"
#include "memory/host_copy.h"

#include <bit>
#include <cstdint>
#include <cstring>
#include <vector>

// --- One object's fields with its memory found once ---
//
// The mappers, the input manager's pads and processors and the car sounds
// are host objects (E5 step 4) whose embedded parts (a processor in the
// manager, a mapper's thresholds, repeats and curves) are reached by
// address: each field read or written that way went out of line through
// memory::OwnerLoad or OwnerStore (the handle's table, the owner's layout,
// LoadOverlay), several hundred times a tick on the main thread. Fields
// translates a range once and classes each access inline the way
// LoadOverlay does, so every access gives the bytes the old one did:
// - a plain block (guest memory, a blob, a stack): the guest's order, as
//   guest::Load* and Store* read and write it;
// - a host owner (an object or an array's element, the range inside it):
//   by the owner's layout, a field alone in the host's order, bytes no field
//   covers in the guest's order, anything else through LoadOverlay or
//   StoreOverlay themselves;
// - an address outside the range, or a range in neither: the views' own
//   path (memory::OwnerLoad for a handle, guest::Load* otherwise).
// Kept here for this unit's files (input, the mappers, the car sounds, the
// voices); a header of its own would suit it.
namespace owner_fields {

// A layout's bytes classed as memory/host_copy.cpp's ExactTable classes them
// (and built the same way): 0, a byte in no field (the guest's order); 1 to
// 8, the first byte of a field of that width no other field overlaps (the
// host's order); kInside, a later byte of one; kMixed, anything else.
constexpr uint8_t kInside = 0x80;
constexpr uint8_t kMixed = 0xFF;
struct Classes {
  const memory::Layout* layout = nullptr;
  std::vector<uint8_t> at;
  uint8_t At(uint32_t offset) const { return offset < at.size() ? at[offset] : 0; }
};
// Built once per layout (action_mappers.cpp).
const Classes& ClassesFor(const memory::Layout& layout);

inline uint64_t LoadBig(const uint8_t* p, uint32_t width) {
  uint64_t v = 0;
  for (uint32_t i = 0; i < width; i++) {
    v = v << 8 | p[i];
  }
  return v;
}
inline void StoreBig(uint8_t* p, uint32_t width, uint64_t value) {
  for (uint32_t i = 0; i < width; i++) {
    p[width - 1 - i] = uint8_t(value >> (8 * i));
  }
}

class Fields {
 public:
  // [start, start + size): the bytes reached fast. Translated here: keep a
  // Fields only while nothing that may run game code (a guest call) runs.
  Fields(uint32_t start, uint32_t size) : start_(start), size_(size) {
    if (memory::IsHandle(start)) {
      // A blob (a stack among them) inline, as guest.h's loads find it; a
      // typed host object's handle without PlainRange's out-of-line search
      // (it gives none for one).
      if (uint8_t* p = memory::BlobBytes(start, size)) {
        plain_ = p;
        return;
      }
      Resolve();
      return;
    }
    if (uint8_t* p = guest::PlainRange(start, size)) [[likely]] {
      plain_ = p;
      return;
    }
  }

  // `width` (1, 2, 4 or 8) bytes at `address` as the guest's bytes give them.
  [[gnu::always_inline]] uint64_t Load(uint32_t address, uint32_t width) const {
    const uint32_t offset = address - start_;
    if (offset < size_ && width <= size_ - offset) [[likely]] {
      if (plain_) {
        return LoadBig(plain_ + offset, width);
      }
      if (element_) {
        const uint32_t o = inside_ + offset;
        if (classes_->At(o) == width) {
          uint64_t v = 0;
          std::memcpy(&v, element_ + o, width);  // the host's order
          return v;
        }
        if (GuestBytes(o, width)) {
          return LoadBig(element_ + o, width);
        }
        return memory::LoadOverlay(element_, *classes_->layout, o, width);
      }
    }
    return Slow(address, width);
  }

  [[gnu::always_inline]] void Store(uint32_t address, uint32_t width, uint64_t value) const {
    const uint32_t offset = address - start_;
    if (offset < size_ && width <= size_ - offset) [[likely]] {
      if (plain_) {
        StoreBig(plain_ + offset, width, value);
        return;
      }
      if (element_) {
        const uint32_t o = inside_ + offset;
        if (classes_->At(o) == width) {
          std::memcpy(element_ + o, &value, width);
          return;
        }
        if (GuestBytes(o, width)) {
          StoreBig(element_ + o, width, value);
          return;
        }
        memory::StoreOverlay(element_, *classes_->layout, o, width, value);
        return;
      }
    }
    SlowStore(address, width, value);
  }

  // Inlined into their callers (Input::Update reads and writes ~600 words
  // a tick through them; out of line, the calls cost more than the reads).
  [[gnu::always_inline]] uint8_t U8(uint32_t a) const { return uint8_t(Load(a, 1)); }
  [[gnu::always_inline]] uint16_t U16(uint32_t a) const { return uint16_t(Load(a, 2)); }
  [[gnu::always_inline]] uint32_t U32(uint32_t a) const { return uint32_t(Load(a, 4)); }
  [[gnu::always_inline]] float F32(uint32_t a) const { return std::bit_cast<float>(U32(a)); }
  [[gnu::always_inline]] void SetU8(uint32_t a, uint8_t v) const { Store(a, 1, v); }
  [[gnu::always_inline]] void SetU16(uint32_t a, uint16_t v) const { Store(a, 2, v); }
  [[gnu::always_inline]] void SetU32(uint32_t a, uint32_t v) const { Store(a, 4, v); }
  [[gnu::always_inline]] void SetF32(uint32_t a, float v) const {
    Store(a, 4, std::bit_cast<uint32_t>(v));
  }

 private:
  bool GuestBytes(uint32_t o, uint32_t width) const {
    for (uint32_t i = 0; i < width; i++) {
      if (classes_->At(o + i) != 0) {
        return false;
      }
    }
    return true;
  }

  [[gnu::noinline]] void Resolve() {
    memory::HandleInfo info;
    if (!memory::DescribeHandle(start_, &info) || !info.layout ||
        uint64_t(info.offset) + size_ > info.size) {
      return;  // every access the views' own way
    }
    // As memory::OwnerLoad finds the owner: the array element holding it.
    const uint32_t inside = info.offset < info.element ? info.offset : info.offset % info.element;
    if (uint64_t(inside) + size_ > info.element) {
      return;
    }
    element_ = static_cast<uint8_t*>(info.object) + (info.offset - inside);
    inside_ = inside;
    classes_ = &ClassesFor(*info.layout);
  }

  // The views' path for an address not in a host type's own object.
  [[gnu::noinline]] static uint64_t Slow(uint32_t address, uint32_t width) {
    if (memory::IsHandle(address)) {
      return memory::OwnerLoad(address, width);
    }
    switch (width) {
      case 1: return guest::LoadU8(address);
      case 2: return guest::LoadU16(address);
      case 4: return guest::LoadU32(address);
      default: return guest::LoadU64(address);
    }
  }
  [[gnu::noinline]] static void SlowStore(uint32_t address, uint32_t width, uint64_t value) {
    if (memory::IsHandle(address)) {
      memory::OwnerStore(address, width, value);
      return;
    }
    switch (width) {
      case 1: guest::StoreU8(address, uint8_t(value)); return;
      case 2: guest::StoreU16(address, uint16_t(value)); return;
      case 4: guest::StoreU32(address, uint32_t(value)); return;
      default: guest::StoreU64(address, value); return;
    }
  }

  uint32_t start_;
  uint32_t size_;
  uint8_t* plain_ = nullptr;
  uint8_t* element_ = nullptr;
  uint32_t inside_ = 0;
  const Classes* classes_ = nullptr;
};

}  // namespace owner_fields

namespace action_mappers {

// The functions the objects' vtable slot 1 points at in play.
constexpr uint32_t kRepeatUpdateFunction = 0x8210B568;
constexpr uint32_t kCurveApplyFunction = 0x8210B5B8;

// The mapper's actions (its fields: schema::ActionMapper,
// itc_recomp/schema/action-mappers.toml).
constexpr uint32_t kActions = 30;

// --- The leaves ---

// ActionCurve::Apply (sub_8210B5B8): the curve objects' slot 1, on `x` (the
// double in f1); returns f1.
double CurveApply(uint32_t curve, double x);
// ActionRepeat::Update (sub_8210B568): the repeat objects' slot 1; `held`
// is r4's low byte. Returns whether it fires (r3).
uint32_t RepeatUpdate(uint32_t repeat, uint32_t held);
// ActionMapper::IndexOf (sub_8210B140, its case 0 sub_8210B174 merged in):
// id - 151 for ids 151-180, else 30.
uint32_t IndexOf(uint32_t id);
// sub_825924E0: 1 when every bit of `mask` is set in the listener's held
// word (+272), else 0.
uint32_t ListenerHeld(uint32_t listener, uint32_t mask);
// sub_8258CF10: the same with the mask read from `mask_address`.
uint32_t ListenerTest(uint32_t listener, uint32_t mask_address);

// sub_8258CF10's work on a mask already read (what the mappers' update
// calls).
uint32_t ListenerTestValue(uint32_t listener, uint32_t mask);

// Diagnostics (--log_input_reads): counts a held test made from `caller`
// (the original's call to sub_8258CF10, from its return address) as the
// originals' wrappers did: sub_825924E0 from sub_8258CF10, then
// sub_8258CF10 itself. Nothing when the flag is off.
void NoteListenerTest(uint32_t caller, uint32_t listener, uint32_t mask, uint32_t result);

// --- The client list (one, at [0x82970C14]) and its nodes ---

// ClientNode::ClientNode (sub_8259C6D0): vtable 0x82071380, +4 the type, +8
// the next node (0).
void ClientNodeConstruct(uint32_t node, uint32_t type);
// ClientList::ClientList (sub_8259C7B8): vtable 0x820713C0, the first and
// last nodes and six counts 0; kept at [0x82970C14].
void ClientListConstruct(uint32_t list);
// ClientList::Add (sub_8259C960): `node` appended to the list at
// [0x82970C14], its type's count up by one; nothing when there's no list.
void ClientListAdd(uint32_t node);
// ClientList::Count and BoundCount (sub_8259C868, sub_8259C898): the count
// for `type` at +12 or +24 (+ 4 × type), up by one first when `bump`'s low
// byte is nonzero.
uint32_t ClientListCount(uint32_t list, uint32_t type, uint32_t bump);
uint32_t ClientListBoundCount(uint32_t list, uint32_t type, uint32_t bump);
// ClientList::Find (sub_8259C818): the n-th node of `type` (compared as
// signed words) in the list at [0x82970C14], or 0.
uint32_t ClientListFind(uint32_t type, uint32_t n);

// --- The update ---
//
// `stack_word` is what the original finds in the uninitialized stack word it
// builds the new held word in (sub_8210BBA0's +80): bits 30 and 31 are never
// set or cleared there, so they're that word's. Called from
// sub_8210C0E0 it's always the high half of r25 as sub_8210B7D0 saved it
// (its __savegprlr_24 at the same address), so the adapters pass that.

// Whether every repeat object's and curve object's slot 1 is the function
// seen in play (and the mapper isn't 0): the native update calls them
// directly, so the adapters run the original otherwise.
bool RepeatsKnown(uint32_t mapper);
bool CurvesKnown(uint32_t mapper);
bool MapperCallsKnown(uint32_t mapper);

// ActionMapper::CurveUnsigned and CurveCentered (sub_8210B4A8,
// sub_8210B500): `analog` is mapper + 1072, `raw` the u16 in r5; the curve
// object's slot 1 on raw × [0x82002BD4], or (raw - [0x82007F64]) ×
// [0x82007F60]. Returns f1 (r3 is left as the curve object, as the
// original's).
double CurveUnsigned(uint32_t analog, uint32_t index, uint32_t raw);
double CurveCentered(uint32_t analog, uint32_t index, uint32_t raw);
// ActionMapper::Analog (sub_8210B7D0): `analog` = mapper + 1072, `config` =
// the config's +8 (analog kinds, links), `raw` the raw values. Returns the
// original's r3: the last curve object called, or `analog` when none was;
// `f1` gets the last curve's result (unchanged when none was called).
uint32_t Analog(uint32_t analog, uint32_t config, uint32_t raw, double* f1);
// ActionMapper::Hysteresis (sub_8210B718): `words` = mapper + 448; returns
// the threshold entry's state byte.
uint32_t Hysteresis(uint32_t words, uint32_t index, double value,
                    uint32_t config);
// ActionMapper::Words (sub_8210BBA0): `words` = mapper + 448, `states` the
// address of the hysteresis states' word. Returns what the last repeat
// update returned (the original's r3).
uint32_t Words(uint32_t words, uint32_t config, uint32_t states,
               uint32_t stack_word);
// ActionMapper::Rebuild (sub_8210C0E0): `words` = mapper + 448, `config` =
// mapper + 372, `raw` = mapper + 388. Returns the original's r3; `f1` gets
// the original's f1.
uint32_t Rebuild(uint32_t words, uint32_t config, uint32_t raw,
                 uint32_t stack_word, double* f1);
// ActionMapper::Update (sub_8210C370): the raw values from the logical pad
// and the listener, the axes, then Rebuild. Returns the original's r3.
uint32_t MapperUpdate(uint32_t mapper, uint32_t stack_word, double* f1);

// ActionMappers::Update (sub_8210B018): every bound mapper of the client
// list `list` updated. UpdateAllKnown: every one passes MapperCallsKnown.
bool UpdateAllKnown(uint32_t list);
// Returns the original's r3 (the bound count); `f1` gets the original's f1
// (the last mapper's, or unchanged when there's none).
uint32_t UpdateAll(uint32_t list, uint32_t stack_word, double* f1);

// --- The read slots and the setters (vtable 0x82007F78; r4 an action id) ---
//
// Each returns the original's r3: the bit or value, 0 for an id out of
// range (the setters: IndexOf's result).

// Slots 8, 10 and 12 (sub_8210BE70, sub_8210BF40, sub_8210C010): bit i of
// held (+448), pressed (+456) or fired (+464).
uint32_t Held(uint32_t mapper, uint32_t id);
uint32_t Pressed(uint32_t mapper, uint32_t id);
uint32_t Fired(uint32_t mapper, uint32_t id);
// Slots 9 and 11 (sub_8210BED8, sub_8210BFA8): bit i of held before
// (+452) or released (+460).
uint32_t HeldBefore(uint32_t mapper, uint32_t id);
uint32_t Released(uint32_t mapper, uint32_t id);
// Slot 5 (sub_8210BA68): the float at +1132 + 4i into `f1` (the float at
// 0x82000A34 for an id out of range); returns the original's r3, IndexOf's
// result.
uint32_t AnalogValue(uint32_t mapper, uint32_t id, double* f1);
// Slot 14 (sub_8210BA28): the u16 at +1072 + 2i.
uint32_t AnalogRaw(uint32_t mapper, uint32_t id);
// Slot 2 (sub_8210B698): the threshold entry's on (f1), off (f2) and
// suppress ticks (r7); its counter and state cleared.
uint32_t SetThreshold(uint32_t mapper, uint32_t id, double on, double off,
                      uint32_t ticks);
// Slot 4 (sub_8210BDF0): the repeat object's delay and period.
uint32_t SetRepeat(uint32_t mapper, uint32_t id, uint32_t delay,
                   uint32_t period);
// Slot 7 (sub_8210BE30): the curve object's center, dead zone and maximum.
uint32_t SetCurve(uint32_t mapper, uint32_t id, double center, double dead,
                  double maximum);

// ActionMappers::Configure (sub_8209F228): the settings' index kept at
// [0x82600B84], then for the four mappers ([0x826BAB80] + 8j) and each
// action, slots 2, 4 and 7 with the entry at 0x82600B88 + 32 × index.
// ConfigureKnown: the four mappers are there and their slots are the
// three above. `f` gets the original's f1-f3; returns its r3.
bool ConfigureKnown();
uint32_t Configure(uint32_t index, double f[3]);

// --- The set-up ---
//
// The repeat and curve objects' slot 0 (their reset) in play:
// sub_8243DC88 (the count, +4, set to 0) and sub_82106540 (nothing), both
// shared with other classes; their work is done here where the slot is
// those, and the adapters run the original otherwise (the *Known checks).
constexpr uint32_t kRepeatResetFunction = 0x8243DC88;
constexpr uint32_t kCurveResetFunction = 0x82106540;

// Whether the 30 objects at `first` + 4i (pointers) or `first` + 16i
// (objects) have that slot 0.
bool RepeatResetsKnown(uint32_t pointers);
bool CurveResetsKnown(uint32_t pointers);
bool RepeatObjectsResetKnown(uint32_t objects);
bool CurveObjectsResetKnown(uint32_t objects);

// ActionMapper::ResetWords (sub_8210B8A8): `words` = mapper + 448; each
// repeat object reset, the six words 0. Returns the original's r3 (the
// last repeat object).
uint32_t ResetWords(uint32_t words);
// ActionMapper::ResetAnalog (sub_8210B438): `analog` = mapper + 1072; each
// curve object reset, the 30 u16s 0 and the 30 floats [0x82000A34].
// Returns the original's r3 (the last curve object).
uint32_t ResetAnalog(uint32_t analog);
// ActionMapper::InitRepeats (sub_8210BB38): `words` = mapper + 448; each
// pointer at +24 + 4i set to its object (+144 + 16i), reset, delay 20 and
// period 10; then ResetWords.
uint32_t InitRepeats(uint32_t words);
// ActionMapper::InitCurves (sub_8210BAB0): `analog` = mapper + 1072; each
// pointer at +180 + 4i set to its object (+300 + 16i), reset, center and
// dead zone [0x82000A34], maximum [0x82000A30]; then ResetAnalog.
uint32_t InitCurves(uint32_t analog);
// ActionMapper::ResetStages (sub_8210C078): `words` = mapper + 448;
// InitRepeats, InitCurves, and the 30 threshold entries (on and off
// [0x82000A34], the rest 0).
uint32_t ResetStages(uint32_t words);

// InputClientList::InputClientList (sub_8210AEB0): the client list, +36 the
// input manager, vtable 0x82007F18.
void InputClientListConstruct(uint32_t list, uint32_t manager);
// InputClient::InputClient (sub_8210AE60): the node of `type`, vtable
// 0x82007ED8.
void InputClientConstruct(uint32_t node, uint32_t type);
// InputClientList::Add (sub_8210AF00): ClientList::Add on `node`.
void InputClientListAdd(uint32_t node);

// ActionMapper::ActionMapper (sub_8210C180): the mapper (2,896 bytes) for
// `player` (+2888): its node (InputClient, type 2), vtable 0x82007F78, the
// repeat and curve objects' vtables (0x82007F68 at +592 + 16i, 0x82007F70 at
// +1372 + 16i), its listener (an input processor, +2464), not bound (+2884),
// ResetStages; the config tables (+12 the kinds, all 1; +132 the analog
// kinds, 2 for actions 24-29, else 1; +252 the links, each direction's
// opposite for actions 2-23, else 30), each action's threshold (on
// [0x82002A10], off [0x8200296C], the rest 0), repeat (delay 20, period 3)
// and curve (center and dead zone [0x82000A34], maximum [0x82000A30]); the
// four config pointers (+372); then ResetWords and ResetAnalog.
// MapperConstructKnown: the two vtables' slot 0 are the resets seen in play
// (the plain C++ does their work), else its adapter runs the original.
bool MapperConstructKnown();
void MapperConstruct(uint32_t mapper, uint32_t player);

// ActionMapper::Bind (sub_8210B270): `object` (the input manager, from
// InputClientList::BindAll) kept at +2892; for players (+2888) 0-3, the
// listener (+2464) added to that pad's listeners (the object's slot 3,
// InputManager::AddListener) and the logical pad's values (its slot 2,
// then the pad's slot 1) kept at +2880; then +2884 = 1 (bound). Returns 1.
// MapperBindKnown: the player isn't 0-3, or the object's slots 2 and 3 and
// the pad's slot 1 are the functions seen in play and AddListener runs
// natively (the list empty, a node operator new gives: the caller also
// needs --native_heap); otherwise the adapter runs the original.
bool MapperBindKnown(uint32_t mapper, uint32_t object);
uint32_t MapperBind(uint32_t mapper, uint32_t object);

// ActionMappers::Init (sub_8209F430), its own work before the binding: the
// manager (r3; the app object, whose slot +36 gives the input manager) kept
// at [0x826BAB78]; the client list (52 bytes from operator new,
// InputClientList with the manager) at [0x826BAB7C]; four mappers (2,896
// bytes each, the constructor with players 0-3) into the table at
// [0x826BAB80] + 8j; each added to the list. `list` gets the list. False
// (nothing kept, nothing changed) when operator new doesn't give every
// block: the adapter runs the original. The rest (InputClientList::BindAll,
// a guest call, then ActionMappers::Configure) is the adapter's.
bool InitCreate(uint32_t manager, uint32_t* list);

}  // namespace action_mappers
