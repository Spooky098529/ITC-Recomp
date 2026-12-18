// The render queue's methods as plain C++ (docs/functions/device-shaders.md,
// "The render queue"): the queue at scene + 64 (vtable 0x8206CB8C), its
// state (+4: +0 the replay index, +4 the primitive drawer, +48 to +64 the
// render targets and depth surface Init keeps, +68 the release list, +84
// the submission sequence) and its two pass lists (+8, +12). The game hands
// the queue chunks of our own draws (draws/draws.h): Add gives each its
// place in the frame's packet, and Replay has the renderer draw them in the
// queue's order (render::DrawQueue); the 360 commands the queue once held,
// and their replay, are gone (docs/shader-rework.md). Calls to code still
// lifted (the drawer's Init, the release list's objects, a vtable slot that
// isn't the queue's own) are guest calls through `call`. Adapters:
// src/hooks/render_queue.cpp (--native_render_queue).

#pragma once

#include "guest.h"

#include <cstdint>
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
// stack pointer `sp`: the queue's places in the frame's packet dropped
// (draws::ClearPlaces; the original emptied the list the queue's slot 7
// returns, which nothing fills now), then the state's +84 = 0.0
// (0x82000A34). Returns r3 as the original leaves it (that list).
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

// RenderQueue::Add (sub_8258EDC8, slot 4): `chunk` (draws::NewChunk's
// number, or 0) into `bucket` with `key` (f1). For a bucket above 2,056 or
// a key above 10,000.0 or below -10,000.0 (never seen in play), first the
// warning: the original's 144-byte frame below `sp` (its back chain, the
// key's double at +40) and DebugPrintf from it (`print`: the format
// 0x8206CB38, the chunk, the bucket and the key's bits, f1 the key), then on
// as below. Nothing more when `chunk` is 0 (r3 the queue, or DebugPrintf's
// r3 after the warning). Otherwise the chunk's place {the queue, the
// bucket, the key as a single, the sequence (state +84)} in the frame's
// packet (draws::AddPlace), refused as PassList::Add refused an item: a
// bucket not below the lists' 1,024, or the queue's 4,096 places taken
// (their item count); then the sequence += 0.1 (0x82001FBC, single
// precision). Returns 1 when placed, else 0 (PassList::Add's answer).
uint64_t Add(uint32_t queue, uint32_t chunk, uint32_t bucket, double key, uint32_t sp,
             const DebugPrintfCall& print);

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

// RenderQueue::Replay (sub_82591238, slot 5): r3 = the queue, r4 = the
// device, r5 = the video output, in its 192-byte frame: the globals the
// original's command handlers read ([0x8296BD90] the device, [0x82970BB8]
// the drawer, [0x82970BBC] state + 12, [0x82970BC0] the render targets,
// [0x8296BD8C] the release list, which is emptied), state +44 = the video
// output, +24 to +36 = 0; then the chunks handed to the queue this frame,
// drawn by the renderer in the queue's order (render::DrawQueue: by bucket,
// key, then sequence, as the original sorted its pass list); then the
// release list's objects' slot 0 with r4 = 1, each element then 0;
// [0x8296BD90] = 0. r3 isn't returned (its caller, Scene::Draw, doesn't
// read it).
void Replay(uint32_t queue, uint32_t device, uint32_t video_output, uint32_t sp,
            const GuestCall& call);

}  // namespace graphics::render_queue
