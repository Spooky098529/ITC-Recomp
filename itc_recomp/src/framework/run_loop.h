// The run loop's containers natively (docs/functions/framework.md): the
// handler maps (Dinkumware's std::map<unsigned, Delegate*>, with checked
// iterators) and the request vector (std::vector of 12-byte requests), as
// plain C++ over their guest layout, store for store as the recompiled
// functions. Adapters: src/hooks/framework.cpp.
//
// The run loop itself is a host object (schema RunLoop, made by
// sub_8209ABE8's plain C++): its two maps and its request vector are words
// of its host struct, which these functions read and write there directly;
// so are the app's four maps and request vector (schema App, a host object
// too). Any other map or vector (the frame driver's) through the views.
//
// A map (12 bytes): +4 its head node, +8 its size. A node (24 bytes): +0
// left, +4 parent, +8 right, +12 the key, +16 the delegate, +20 the color
// (0 red, 1 black), +21 isnil (1 only for the head, whose parent is the root
// and whose left and right are the leftmost and rightmost nodes; leaves link
// to the head). A checked iterator: the map, then the node.
//
// The vector: +4 first, +8 last, +12 end; its checked iterators the vector,
// then the element.
//
// Nodes come from operator new (the C runtime heap's plain C++,
// memory/c_runtime_heap.h), so the functions that allocate run natively only
// while --native_heap routes the game's heap to the allocation layer (the
// adapters' condition). The paths that never ran in play stay on the
// recompiled code: a function that would take one (AllocateNodes' bad_alloc,
// Insert's length_error, a checked iterator's trap) returns nullopt (or
// false) with nothing changed, and its adapter runs the game's own function
// from the start.

#pragma once

#include <cstdint>
#include <optional>

namespace framework {

// The layouts are the schema's (schema/framework.h: RunLoop, HandlerMap,
// HandlerMapNode, RequestVector, Request). The map head and a node's key and
// delegate offsets stay for app_states/app.cpp.
constexpr uint32_t kMapHead = 4;
constexpr uint32_t kNodeKey = 12;
constexpr uint32_t kNodeDelegate = 16;
constexpr uint32_t kMapMaxSize = 0x1FFFFFFE;  // Insert's length_error from here

constexpr uint32_t kRequestBytes = 12;
constexpr uint32_t kRequestsMaxSize = 0x15555555;

struct Iterator {
  uint32_t container;
  uint32_t node;
};
struct InsertResult {
  Iterator where;
  bool inserted;
};
// A map node's key and delegate.
struct MapEntry {
  uint32_t key;
  uint32_t delegate;
};
// The stack pointer and the thread's block the teardown's guest calls
// (operator delete, HandlerMap::Erase(where)) are made from: the caller's
// r1 and r13; each function's own frame is below it, as the original's.
struct GuestStack {
  uint64_t r1;
  uint64_t r13;
};

// The run loop's base vtable (RunLoop::~RunLoop leaves it).
constexpr uint32_t kRunLoopBaseVtable = 0x82000FC8;

// Whether nodes can be allocated natively (a process heap for operator new).
bool CanAllocate();

// sub_82099B18: the map iterator's operator++ (in key order); false, with
// the iterator unchanged, where the original traps (a null map, or at the
// end).
bool MapIncrement(Iterator& it);
// The same with the original's traps (logged, as the recompiled code's
// tw 22): a null map logged and stepped on, a node at the end logged and
// left.
void MapIncrementTrapping(Iterator& it);
// A map's head and size, a request vector's first and last (the run loop's
// and the app's read from their host structs).
uint32_t MapHead(uint32_t map);
uint32_t MapSize(uint32_t map);
uint32_t RequestsFirst(uint32_t vector);
uint32_t RequestsLast(uint32_t vector);
// A node's key and delegate (its host struct), and its left child.
MapEntry MapNodeEntry(uint32_t node);
uint32_t MapNodeLeft(uint32_t node);
// sub_82091AE8: operator--; false where the original traps (a null map, or
// the end of an empty map).
bool MapDecrement(Iterator& it);
// sub_82092B10 (_Lrotate) and sub_82092A00 (_Rrotate): `node` rotated
// left (its right child up) or right (its left child up).
void MapRotateLeft(uint32_t map, uint32_t node);
void MapRotateRight(uint32_t map, uint32_t node);
// sub_82099C80: operator new(count x 24); nullopt where the original throws
// bad_alloc (count over 0xFFFFFFFF / 24) or operator new fails.
std::optional<uint32_t> MapAllocateNodes(uint32_t count);
// sub_82099E88: the head node (links 0, black, not nil yet).
uint32_t MapNewHead();
// sub_82099FB0 HandlerMap::HandlerMap: the head made, nil, linked to
// itself; size 0. Returns the head (r3 as the original leaves it).
uint32_t MapConstruct(uint32_t map);
// sub_82099E20 (_Buynode): a node with the links, the key and delegate at
// `value` and the color.
uint32_t MapNewNode(uint32_t left, uint32_t parent, uint32_t right, uint32_t value,
                    uint8_t color);
uint32_t MapNewNodeOf(uint32_t left, uint32_t parent, uint32_t right, uint32_t key,
                      uint32_t delegate, uint8_t color);
// sub_82093400 (_Insert): a node for the 8-byte value at `value` linked
// under `where` (on its left when `add_left`) and the tree rebalanced.
// nullopt, with nothing done, at the size limit (the original's
// length_error) or without a heap.
std::optional<Iterator> MapInsert(uint32_t map, bool add_left, uint32_t where,
                                  uint32_t value);
std::optional<Iterator> MapInsertOf(uint32_t map, bool add_left, uint32_t where,
                                    uint32_t key, uint32_t delegate);
// sub_82093740 HandlerMap::Insert (std::map::insert): the value at `value`
// (its key first) added unless its key is there. nullopt, with nothing done,
// where the original would throw or trap.
std::optional<InsertResult> MapInsertUnique(uint32_t map, uint32_t value);
std::optional<InsertResult> MapInsertUniqueOf(uint32_t map, uint32_t key,
                                              uint32_t delegate);

// sub_82092EF8: the vector's erase(first, last), 12-byte elements: the
// elements after the range moved down, last set. false where the original
// traps (a null or mismatched iterator).
bool RequestsErase(uint32_t vector, Iterator first, Iterator last);
// sub_8209A080 RequestVector::Clear: erase(first, last) over everything.
// false where the original traps (first past last).
bool RequestsClear(uint32_t vector);

// sub_8209A0E8 RequestVector::InsertN (_Insert_n): `count` copies of the
// request at `value` inserted before `where` (a reallocation through
// PtrList::AllocateNodes, the 12-byte allocator, when it doesn't fit, the
// old block freed). false, with nothing done, for the length_error, an
// allocation the heap can't give, and a tail at least `count` long (its
// copy_backward, sub_82091CD0, never seen in play).
bool RequestsInsertN(uint32_t vector, uint32_t where, uint32_t count,
                     uint32_t value);
// sub_8209A600 RequestVector::Insert (insert(where, value)): InsertN of one,
// then the iterator at the inserted request. nullopt where the original
// traps or InsertN hands back.
std::optional<Iterator> RequestsInsert(uint32_t vector, Iterator where,
                                       uint32_t value);
// sub_8209A930 RequestVector::PushBack: the request at `value` copied to
// the end, or Insert at the end when full. Whether it took Insert (the
// original's r3 differs), or nullopt where it traps or Insert hands back.
std::optional<bool> RequestsPushBack(uint32_t vector, uint32_t value);
// Where RequestsPushBack hands back (an allocation refused, the vector at
// its size limit, or a broken vector, its first past its last: none can
// happen in play): the program stopped, the vector named (the original
// once ran there; no fallback since the host-order plan's last pass).
[[noreturn]] void RequestsPushBackRefused(uint32_t vector);

// sub_82099BA8 (_Erase): the subtree under `node` freed (each node's right
// subtree first, then the node, then on to its left), by operator delete.
void MapEraseSubtree(const GuestStack& stack, uint32_t map, uint32_t node);
// sub_82099CF8 (clear): every node freed (MapEraseSubtree from the root),
// the head linked to itself, the size 0.
void MapClear(const GuestStack& stack, uint32_t map);
// sub_82093638 HandlerMap::Erase(first, last): the whole map cleared
// (MapClear) when the range is begin to end, the result the new begin;
// else node by node (the iterator stepped, then sub_82093000,
// HandlerMap::Erase(where), on the node it was at), the result `last`. A
// failed check logs and goes on, as the recompiled code's traps.
Iterator MapEraseRange(const GuestStack& stack, uint32_t map, Iterator first, Iterator last);
// sub_82093850 HandlerMap::~HandlerMap: erase(begin, end), the head freed,
// the head and size 0.
void MapDestroy(const GuestStack& stack, uint32_t map);

// sub_8209A9F0 RunLoop::RunLoop: the vtable, the two maps
// (HandlerMap::HandlerMap), the request vector empty, +48 to +50 cleared.
// Returns the run loop.
uint32_t RunLoopConstruct(uint32_t loop);
// sub_8209A6E0 RunLoop::~RunLoop: the vtable, the request vector's block
// freed and its words 0, the listener and tick handler maps destroyed
// (MapDestroy), then the base vtable (kRunLoopBaseVtable).
void RunLoopDestroy(const GuestStack& stack, uint32_t loop);
// sub_8209A458 RunLoop::ApplyRequest: type 0 inserts the delegate under the
// key in the tick handler map, 2 in the listener map (HandlerMap::Insert);
// other types but 1 and 3 do nothing. Whether it inserted (the original's r3
// differs), or nullopt for 1 and 3 (a removal, never seen in play) or an
// insert handed back.
std::optional<bool> RunLoopApplyRequest(uint32_t loop, uint32_t type, uint32_t key,
                                        uint32_t delegate);

}  // namespace framework
