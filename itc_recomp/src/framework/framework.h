// The app framework natively (docs/functions/framework.md): the framework
// object's getters and its interfaces' this-adjusting thunks, the debug
// text's position. Plain C++ over the guest layout; the adapters are in
// src/hooks/framework.cpp.

#pragma once

#include <cstdint>
#include <functional>
#include <optional>

namespace memory {
struct Layout;
class ObjectWords;
}

namespace schema {
struct AppDelegateData;
}

namespace framework {

// The word at `address` when it lies in a live host object of `layout` (an
// array's element too) on a lone 4-byte field: its value in `out`, as the
// views' memory::OwnerLoad gives it for an object embedded in that owner,
// read directly (no overlay). False for anything else (the caller's view
// then reads it as before).
bool HostWord(uint32_t address, const memory::Layout& layout, uint32_t* out,
              const memory::Layout* other = nullptr);

// The framework's flags read by App::Run each pass: the byte at +133
// (sub_82090760) and at +134 (sub_82090768).
uint32_t Flag133(uint32_t object);
uint32_t Flag134(uint32_t object);

// Getters the linker folded (one function for every class with a word at
// that offset): +60 (sub_82090770), +64 (sub_82090778), +88 (sub_82090788),
// +68 (sub_8248F030), +44 (sub_824892F8).
uint32_t Word60(uint32_t object);
uint32_t Word64(uint32_t object);
uint32_t Word88(uint32_t object);
uint32_t Word68(uint32_t object);
uint32_t Word44(uint32_t object);

// The interfaces' thunks: `self` is the interface; each adjusts it to the
// framework's sub-object and calls one of the getters above.
uint32_t InputManagerFrom36(uint32_t self);    // sub_82090830: -12, Word64
uint32_t RendererFrom52(uint32_t self);        // sub_82090828: -44, Word68
uint32_t WorkerPoolFrom52(uint32_t self);      // sub_82090838: -28, Word44
uint32_t RendererOrTextFrom24(uint32_t self);  // sub_82090860: -16, Word68
uint32_t SceneFrom52(uint32_t self);           // sub_82090868: -32, Word60
uint32_t RendererFrom36(uint32_t self);        // sub_820908E0: -28, Word68
uint32_t WorkerPoolFrom36(uint32_t self);      // sub_820908E8: -12, Word44
uint32_t SceneFrom36(uint32_t self);           // sub_82090908: -16, Word60

// The debug font's cursor and line start (0x8296BCE0: +0, +4 and +8, +12;
// FrameworkGlobals' debug_font_*) set to (x, y) (sub_8258BE08,
// DebugFont::SetPosition).
void DebugFontSetPosition(uint32_t x, uint32_t y);

// The debug font's guest calls: `function` (through its override) with r3
// to r5 from the frame `r1`, returning to `lr`; its r3.
using GuestCall = std::function<uint64_t(uint32_t function, uint32_t r1, uint32_t lr,
                                         uint64_t r3, uint64_t r4, uint64_t r5)>;
// sub_8258BD58 DebugFont::Init (probably): from a 112-byte frame below
// `sp`, the byte 0x8265ED40 = 1; the font (0x8296BCE0) +0 to +16 cleared,
// then +8 = 32, +12 = 0, +0 = 32, +4 = 0 and the bytes +16 to +19 = 255;
// +20 = a texture set (operator new(24): its plain C++, or the original
// through `call` where it declines; XPR::XPR's plain C++ when not 0),
// XPR::Create(it, `data`) through `call`, then +32 and +36 = the float at
// 0x82001FAC. XPR::Create's r3.
uint64_t DebugFontInit(uint32_t data, uint32_t sp, const GuestCall& call);
// sub_82090CC0 DebugText::LoadFont (the debug text's load job): from a
// 128-byte frame below `sp`, a GameFile at the frame's +96 (its plain
// C++), the open by name of game:\DATA\DEBUG\DEBFONT.XPR (0x82000BB0,
// the byte at the frame's +80 = 0) through `call`; when it opens, the
// size (File::GetSize's plain C++) at `text` +44, a buffer of that size
// (operator new: its plain C++, or the original through `call`) at +48,
// File::Read (the size at the frame's +84) and Close through `call`,
// DebugFontInit(the buffer) and the font's +40 = 681 (sub_8258BE48's
// store); then GameFile::~GameFile's plain C++. The file object (r3 as
// the destructor leaves it).
uint32_t DebugTextLoadFont(uint32_t text, uint32_t sp, const GuestCall& call);
// DebugText::SetPosition (sub_82091050, vtable slot 2): `x` and `y` point to
// the words.
void DebugTextSetPosition(uint32_t x, uint32_t y);

// The word in `object`'s vtable at `offset`: the target of a virtual call
// (the thunks and dispatchers below make it as a guest call).
uint32_t VirtualTarget(uint32_t object, uint32_t offset);

// sub_82096330 and sub_82096340: a delegate's target, the object's vtable
// slot 0 or 1 (tail calls).
uint32_t DelegateSlot0Target(uint32_t object);
uint32_t DelegateSlot1Target(uint32_t object);
// sub_82099A98 TickHandler::Invoke: the delegate (the map node's low word)
// and its slot 1, called with r3 = the delegate, r4 = the run loop.
uint32_t TickHandlerTarget(uint32_t delegate);
// The same from the delegate's words found once (memory/object_words.h,
// the delegate at their +0), which its caller reads again.
uint32_t TickHandlerTarget(const memory::ObjectWords& delegate);
// The same from a delegate copy in host memory (app-states.toml's
// AppDelegate, made by Delegate::Clone: its words in the host's order).
uint32_t TickHandlerTarget(const schema::AppDelegateData& delegate);
// sub_820902B0 Framework::Start: the app (+120) and its slot +36 (a tail
// call): {object, target}.
struct VirtualCall {
  uint32_t object;
  uint32_t target;
};
VirtualCall FrameworkStartCall(uint32_t framework);

// The delegates' Invoke thunks, tail calls (bctr: lr and r4 to r8 left)
// through the delegate's function at +8, which their callers read too.
// sub_8223A3F0 Delegate::Invoke: r3 = the delegate's object (+4).
inline constexpr uint32_t kDelegateInvoke = 0x8223A3F0;
uint32_t DelegateInvokeObject(uint32_t delegate);
// The same from the delegate's words found once (memory/object_words.h,
// the delegate at their +`at`): the words in the same order.
uint32_t DelegateInvokeObject(const memory::ObjectWords& words, uint32_t at);
// The same from a delegate copy in host memory (AppDelegate).
uint32_t DelegateInvokeObject(const schema::AppDelegateData& delegate);
// sub_82233460 MemberDelegate::Invoke: r3 = the object (+4) plus the
// member's offset (+12), added as 64-bit registers (no wrap at 32 bits);
// it also leaves the function in r9 and the object in r10.
inline constexpr uint32_t kMemberDelegateInvoke = 0x82233460;
struct MemberDelegateCall {
  uint64_t r3;
  uint32_t object;    // r10
  uint32_t function;  // r9 and ctr
};
MemberDelegateCall MemberDelegateInvokeCall(uint32_t delegate);
MemberDelegateCall MemberDelegateInvokeCall(const memory::ObjectWords& words, uint32_t at);
// sub_82094350: the app's input source: the word at self + 20 (the
// framework's +36 interface) and its slot 1 (a tail call; in play
// InputManagerFrom36, sub_82090830).
VirtualCall AppInputSourceCall(uint32_t self);
// sub_820944C8: self - 12, then sub_82094350.
VirtualCall AppInputSourceFrom16Call(uint32_t self);

// sub_820902C8 Framework::OnTick: the input manager's (+88) slot 1 with a
// key of 0 at `key` (InputManager::GetProcessor, the result not used), +133
// cleared, the app's (+120) slot +44; when its low byte is 0, tick handler
// 7 removed through the run loop's slot 4 (the key 7 at `key`) and +134
// set. `key` is a word in the caller's frame (the original's r1 + 80).
struct OnTickCalls {
  std::function<void(uint32_t manager, uint32_t key)> get_processor;
  std::function<uint32_t(uint32_t app)> app_continues;
  std::function<void(uint32_t loop, uint32_t key)> remove_tick_handler;
};
void FrameworkOnTick(uint32_t framework, uint32_t loop, uint32_t key,
                     const OnTickCalls& calls);

// sub_8209AAA8 RunLoop::AddTickHandler (type 0) and sub_8209AB48
// AddListener (type 2): the request {type, the key at `key`, the delegate's
// copy (its slot 2, `clone`)} built at `request` (the original's r1 + 80) and
// pushed on the request vector (+28; RequestVector::PushBack). Whether
// PushBack took Insert, or nullopt when PushBack hands back (the request is
// then built: the caller runs the original PushBack on it).
std::optional<bool> RunLoopAddRequest(uint32_t loop, uint32_t type, uint32_t key,
                                      uint32_t delegate, uint32_t request,
                                      const std::function<uint32_t(uint32_t)>& clone);

// sub_82090350 (main's deletion of the framework): the framework at
// `holder` (none: nothing to call) and its slot 0 (the deleting destructor,
// called with r4 = 1, a tail call): {object, target}, object 0 for none.
VirtualCall FrameworkDeleteCall(uint32_t holder);
// sub_820905E0 Framework::~Framework: the sixteen interfaces' vtable words
// set back store by store as the original does (the framework's own, then
// its bases'), +0 last.
void FrameworkDestruct(uint32_t framework);

// sub_82090A08 Framework::Init (the framework's slot 1, from App::Run): the
// run loop kept at +64 and the services made from blocks in the original's
// 352-byte frame at `frame` (each creator reads its block there): the users
// (+128), the save devices (+124), two worker pools (+68, +72), the frame
// driver (+76), the frame start (+84, in host memory), the scene (+80), the
// input manager (+88), the debug text (+92), the frame passes (+108,
// operator new(44)), the two pool makers (+112, +116, in host memory, also
// at 0x8296B910 and 0x8296B914), the app (+120); then tick handler 7
// (Framework::OnTick through a member delegate at `frame` + 256) added
// through the run loop's slot 2. Every creator and the slot are guest calls
// (`calls`), made with the registers the original leaves. Returns 1.
struct InitCall {
  uint32_t target;
  uint32_t r3;
  // Set when given (else left as the previous call left them).
  std::optional<uint64_t> r4, r5, r9, r10;
  uint32_t return_address;
};
struct InitCalls {
  // The call; its r3.
  std::function<uint32_t(const InitCall& call)> call;
  // A host allocation in place of a lifted operator new (f1 = 0, as the
  // lifted code's host_alloc leaves it).
  std::function<void()> host_alloc;
};
uint32_t FrameworkInit(uint32_t framework, uint32_t loop, uint32_t frame,
                       const InitCalls& calls);

// sub_820925F8 FrameStart::OnTick (FrameStart's tick handler 4, through the
// delegate thunk sub_82096330): the debug text from the frame start's
// interface (its slot 1), its slot 2 (DebugText::SetPosition) with x and y
// 64, then PendingFrees::FreeDue (hooks/framework.cpp).
inline constexpr uint32_t kFrameStartOnTick = 0x820925F8;

// sub_82090420 Framework::Framework: the sixteen vtables (+0 to +60, the
// base classes' first, then the framework's own: only the last stay), the
// services' words and the flags cleared. +84 and +108 to +120 are left.
void FrameworkConstruct(uint32_t framework);
// sub_820909B8 Framework::Create: operator new(136) and the framework built
// there, stored (or 0) at `holder`. nullopt where operator new fails (the
// original's handler path) or without a heap.
std::optional<uint32_t> FrameworkCreate(uint32_t holder);

// sub_820AC8F8 PoolMaker::PoolMaker and sub_820AC848: the vtable
// (0x82002848 or 0x82002840) and at +4 the interface's slot 1 (the second
// worker pool, `pool`, a guest call). Returns the object.
uint32_t PoolMakerConstruct(uint32_t maker, uint32_t vtable, uint32_t interface,
                            const std::function<uint32_t(uint32_t)>& pool);

// sub_82092710 FrameStart::FrameStart: the vtable and the block's interface,
// then tick handler 4 (a delegate calling sub_82096330 with it, built at
// `frame` + 88) and a listener for event 2 (sub_82096340, at `frame` + 104)
// added through the run loop's slots 2 and 1 (`add`, guest calls; the key
// at `frame` + 80). `frame` is the original's 144-byte frame. Returns it.
uint32_t FrameStartConstruct(uint32_t frame_start, uint32_t block, uint32_t frame,
                             const std::function<void(uint32_t loop, uint32_t offset,
                                                      uint32_t key, uint32_t delegate)>& add);

// sub_82090EA8 DebugText::DebugText: the vtable, the block's interface, the
// debug font's load job at +8 (its state, +20, the word the original reads
// from its own frame, `stack_word`, never set: given here), +48 cleared,
// itself into 0x8266D080, and the job posted to the worker pool (the block's
// +4 interface's slot 1, `post`, a guest call with r5 = 1).
uint32_t DebugTextConstruct(uint32_t text, uint32_t block, uint32_t stack_word,
                            const std::function<void(uint32_t interface, uint32_t job)>& post);
// sub_82091160 DebugText::Create: operator new(52) and the debug text built
// there (or 0). nullopt without a heap.
std::optional<uint32_t> DebugTextCreate(
    uint32_t block, uint32_t stack_word,
    const std::function<void(uint32_t interface, uint32_t job)>& post);

}  // namespace framework
