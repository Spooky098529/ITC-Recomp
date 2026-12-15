// The render queue's methods as plain C++ (docs/functions/device-shaders.md,
// "The render queue"): the queue at scene + 64 (vtable 0x8206CB8C), its
// state (+4: +0 the replay index, +4 the primitive drawer, +48 to +64 the
// render targets and depth surface Init keeps, +68 the release list, +84
// the submission sequence) and its two pass lists (+8, +12). Every read and
// write is the original's, in its order. Calls to code still recompiled (the
// drawer's Init, the render command handlers of the tables 0x8265EDE0 and
// 0x8265ED48, the release list's objects, a vtable slot that isn't the
// queue's own) are guest calls through `call`, from frames made where the
// originals make theirs. Adapters: src/hooks/render_queue.cpp
// (--native_render_queue).

#pragma once

#include "command_list/command_list.h"
#include "guest.h"

#include <cstdint>
#include <cstring>
#include <functional>
#include <optional>

namespace graphics::render_queue {

constexpr uint32_t kVtable = 0x8206CB8C;

// What a guest call leaves: r3 in full and f1.
struct CallResult {
  uint64_t r3;
  double f1;
};
// A guest call to `function` with r1 = `sp`, lr = `return_address`, and
// the first `count` of r3, r4, r5 set (the others as they are).
using GuestCall = std::function<CallResult(uint32_t function, uint32_t sp, uint32_t return_address,
                                           int count, uint64_t r3, uint64_t r4, uint64_t r5)>;
// DebugPrintf (sub_825A1318, lifted) called with r1 = `frame` (the caller's
// frame, made by the caller), lr = `return_address`, r3 = the format, r4 to
// r6 its arguments and f1 = `f1` (the others as the caller's); its r3 and f1.
using DebugPrintfCall =
    std::function<CallResult(uint32_t frame, uint32_t return_address, uint64_t r3, uint64_t r4,
                             uint64_t r5, uint64_t r6, double f1)>;

// The render command handlers' table, by command id, and the id ending a
// run of commands.
constexpr uint32_t kCommandTable = 0x8265EDE0;
constexpr uint32_t kEndCommand = 36;

// A command's id and arguments, its first 12 bytes: host-order words of the
// command list (command_list.h), read as they are.
struct CommandWords {
  uint32_t id, arg0, arg1;
};
CommandWords ReadCommandSlow(uint32_t at);
inline CommandWords ReadCommand(uint32_t at) {
  CommandWords w;
  std::memcpy(&w, command_list::Bytes(at), 12);
  return w;
}

// The handler of command `id` from the table (the image): translated once
// where the table is in plain memory, else word by word.
class CommandHandlers {
 public:
  uint32_t operator()(uint32_t id) const {
    if (table_ && id < kEndCommand + 2) [[likely]] {
      uint32_t v;
      std::memcpy(&v, table_ + id * 4, 4);
      return __builtin_bswap32(v);
    }
    return guest::LoadU32((id << 2) + kCommandTable);
  }

 private:
  const uint8_t* table_ = guest::PlainRange(kCommandTable, (kEndCommand + 2) * 4);
};

// A direct path for command handlers the replay calls (set by the adapters,
// hooks::DirectReplayCommands): runs the commands from `*command` (r3 the
// payload at +16, r4 and r5 its +4 and +8 words, as `call` would) one after
// another for as long as each is one it takes, stopping before id 36 or a
// command it doesn't take; leaves `*command` at that command and the
// registers the last one's call would have left in `context` (the
// replay's). False when it takes none (`*command` unchanged: then `call`).
// `scalar`: the scalar float mode known to be set (after a command: the
// direct ones leave it, and the replay's `call` puts it back), so the first
// handler's step setting it isn't needed. Saves the std::function call per
// command (~17,500 a frame), and the call into the direct path and the
// registers' writes per command.
using DirectCommands = bool (*)(void* context, uint32_t* command, uint32_t sp,
                                uint32_t return_address, bool scalar);
// The replay running on this thread: its direct path and registers (null
// when none: RunCommands calls `call` for everything).
struct DirectReplay {
  DirectCommands commands = nullptr;
  void* context = nullptr;
};
inline thread_local DirectReplay t_direct_replay;
// A single command's handler (from the table 0x8265ED48) run natively, with
// r3 = `slot` and r1 = `sp`: its answer, or nullopt where the guest call runs
// (a handler that isn't ours, or its flag off). The single commands' plain
// C++: src/graphics/single_commands.h.
using SingleCommand =
    std::function<std::optional<uint32_t>(uint32_t handler, uint32_t slot, uint32_t sp)>;

// RenderQueue::Flip (sub_8258E5E0, slot 6): the state's +0 (the replay
// index) = 1 when it was 0, else 0.
void Flip(uint32_t queue);
// RenderQueue::Recording (sub_8258E5F8, slot 7): the pass list being
// recorded, +12 when the replay index is 0, else +8.
uint32_t Recording(uint32_t queue);
// RenderQueue::Replaying (sub_8258E618, slot 8): the word at +8 + 4 x the
// replay index.
uint32_t Replaying(uint32_t queue);
// QueueEntry::Sequence (sub_8258E5C0): the float at the entry's +8.
float Sequence(uint32_t entry);

// RenderQueue::ClearRecording (sub_8258ED78, slot 2), from its caller's
// stack pointer `sp`: the list the queue's slot 7 returns emptied
// (PassList::Clear), then the state's +84 = 0.0 (0x82000A34). Returns r3
// as the original leaves it (the list).
uint32_t ClearRecording(uint32_t queue, uint32_t sp, const GuestCall& call);

// RenderQueue::Init (sub_8258ED00, slot 0): the drawer's (state + 4) slot
// 0, PrimitiveDrawer::Init, with r4 = the device; state +48 + 4 x i =
// Device::GetRenderTarget(device, i) for i 0 to 3, +64 =
// GetDepthStencilSurface(device). Returns r3 (the depth surface).
uint32_t Init(uint32_t queue, uint32_t device, uint32_t sp, const GuestCall& call);

// PassList::~PassList (sub_82590C48, the pass list's vtable 0x8206CB88 slot
// 0, never seen in play), from its caller's `sp` (a 112-byte frame): the
// items' word (+20) read, +0 = the vtable, operator delete[] (sub_825A71C0)
// of the items and then of the buckets (+24), and operator delete
// (sub_825A70E8) of the list when bit 0 of `flags` is set. Returns the list
// (the original's r3). Host lists are freed by the frees (their handles).
uint32_t PassListDestroy(uint32_t list, uint32_t flags, uint32_t sp, const GuestCall& call);

// RenderQueue::~RenderQueue (sub_82590DE0, never seen in play), in its
// 112-byte frame: +0 = the vtable; the lists (+8, then +12) not 0 destroyed
// through their vtable's slot 0 with r4 = 1; then the state (+4) not 0: its
// release list's memory (+72) freed when not 0 (operator delete), +72, +76,
// +80 = 0, sub_825A13C0 on state + 4 (probably the drawer's destructor),
// the state freed. Returns r3 as the original leaves it.
uint64_t Destroy(uint32_t queue, uint32_t sp, const GuestCall& call);

// PassList::Add (sub_8258EB88), a leaf from its caller's frame `sp`:
// `chunk_key` = {the chunk, the key's bits} and `sequence` = {the
// sequence's bits, a word PassList::Add doesn't read} stored at sp + 32 and
// sp + 40 (the caller's frame, as the original), then read back from there.
// 0 when `bucket` isn't below the bucket count (+12) or the items used (+16)
// aren't below the item count (+8); else the item at +20 + 20 x (+16): +0 =
// 0, +4 = the chunk, +8 = the key, +12 = the sequence, appended to the
// bucket (+24 + 16 x bucket: +0 the first when empty, else the last's +0;
// +4 the last; +12 += 1); +16 += 1; returns 1. On the host structs of a
// host list (hot-path host order, wave B), else through the views.
uint32_t PassListAdd(uint32_t list, uint64_t chunk_key, uint64_t sequence,
                     uint32_t bucket, uint32_t sp);

// RenderQueue::Add (sub_8258EDC8, slot 4): `chunk` (or 0) into `bucket`
// with `key` (f1). For a bucket above 2,056 or a key above 10,000.0 or
// below -10,000.0 (never seen in play), first the warning: the original's
// 144-byte frame below `sp` (its back chain, the key's double at +40) and
// DebugPrintf from it (`print`: the format 0x8206CB38, the chunk, the
// bucket and the key's bits, f1 the key), then on as below. Nothing more
// when `chunk` is 0 (r3 the queue, or DebugPrintf's r3 after the warning).
// Otherwise: {the chunk, the key as a single} and {the sequence (state
// +84), a word PassList::Add doesn't read} handed to PassList::Add on the
// list the queue's slot 7 returns; then the sequence += 0.1 (0x82001FBC,
// single precision). Returns r3 as the original leaves it (PassList::Add's
// answer).
uint64_t Add(uint32_t queue, uint32_t chunk, uint32_t bucket, double key, uint32_t sp,
             const GuestCall& call, const DebugPrintfCall& print);

// PtrVector::PushBack (sub_82591540, std::vector<T*>::push_back): r3 = the
// vector (+4 first, +8 last, +12 end), `value` the value's address. With
// room (first not 0, the size below the capacity) the value stored at last
// and +8 moved on; returns the vector (r3 as given). Otherwise, when
// `may_allocate`, PtrVector::Insert from its 96-byte frame below `sp` (+80 =
// last, where the answer goes); returns that address (the original's r3).
// nullopt where the original must run (no `may_allocate`, or
// TextureProvider::InsertN's refusal, models/texture_provider.h).
std::optional<uint32_t> PushBack(uint32_t vector, uint32_t value, uint32_t sp,
                                 bool may_allocate);
// PtrVector::Insert (sub_825911C8, std::vector<T*>::insert): the index
// (where - first; 0 for an empty vector), TextureProvider::InsertN(vector,
// where, 1, the value at `value`), then [answer] = first + 4 x the index;
// returns `answer`. nullopt (nothing changed) where InsertN refuses.
std::optional<uint32_t> PtrVectorInsert(uint32_t answer, uint32_t vector,
                                        uint32_t where, uint32_t value);

// --- The replay ---

// ChunkChain::Run (sub_8258EE98), in its 96-byte frame: while `item` isn't
// 0, its kind (the first word's low halfword, sign-extended; the slots are
// host order, command_list.h): 0 the single commands (sub_8258E630), 1 and 2
// the original's walkers (never seen in play; lifted code reading the 360's
// order, so the program stops there, command_list::HostOrderStop), 3 the commands at +4 then item + 16 (sub_8258E780),
// 4 the commands at +4 then the end (sub_8258E7E8), 5 the commands inline
// from item + 16 then the end (sub_8258E868), 6 the end; another kind loops
// on the same item, as the original. The commands go to the tables
// 0x8265ED48 (single: r3 = the slot; through `single` first; where it
// answers nullopt, a guest call only for the handlers that read no slot,
// else the program stops) and 0x8265EDE0 (r3 = the payload, r4 and r5 the
// slot's +4 and +8; until id 36) as guest calls, where the native
// renderer's and the stats' wrappers see them.
void ChunkChainRun(uint32_t queue, uint32_t item, uint32_t sp,
                   const GuestCall& call, const SingleCommand& single);
// RenderQueue::Replay (sub_82591238, slot 5): r3 = the queue, r4 = the
// device, r5 = the video output, in its 192-byte frame: the globals the
// command handlers read ([0x8296BD90] the device, [0x82970BB8] the drawer,
// [0x82970BBC] state + 12, [0x82970BC0] the render targets, [0x8296BD8C] the
// release list, which is emptied), state +44 = the video output, +24 to +36
// = 0; then for each bucket of the list the queue's slot 8 returns, its
// items (+0 the next) as item + 4 into the sort array (the original's at
// 0x8296BD98, which nothing else reads: a host array here; the list's +28,
// +32 and byte +4 following along as the original's), sorted by key
// (RigidBody::Mass as the getter) and each run of equal keys by sequence
// (RenderQueue::Partition sub_8258EC38 and QuickSort sub_82590CB0, in the
// .cpp: the getters' floats, the item's +8 and +12, read directly; any
// other getter a guest call), and each one's chunk run (ChunkChain::Run);
// then the release list's objects' slot 0 with
// r4 = 1, each element then 0; [0x8296BD90] = 0. r3 isn't returned (its
// caller, Scene::Draw, doesn't read it).
void Replay(uint32_t queue, uint32_t device, uint32_t video_output, uint32_t sp,
            const GuestCall& call, const SingleCommand& single);

}  // namespace graphics::render_queue
