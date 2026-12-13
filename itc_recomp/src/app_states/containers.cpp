// The containers the app's update and its state stack use, natively
// (containers.h, docs/functions/app-states.md).

#include "app_states/containers.h"

#include "guest.h"

#include "base/log.h"
#include "hooks/lifted_call.h"
#include "memory/c_runtime_heap.h"
#include "std_list/ptr_list.h"
#include "schema/app_states.h"
#include "schema/cameras.h"

namespace app_states {

namespace {

uint32_t Load(uint32_t address) { return guest::LoadU32(address); }
void Store(uint32_t address, uint32_t value) {
  guest::StoreU32(address, value);
}

void Delete(uint32_t block, const char* what) {
  if (!memory::crt::OperatorDelete(block)) {
    ITC_LOG_ERROR("{}: operator delete refused {:08X}", what, block);
  }
}

}  // namespace

bool MessagesErase(uint32_t vector, uint32_t first_vector, uint32_t first,
                   uint32_t last_vector, uint32_t last) {
  if (first_vector == 0 || first_vector != last_vector) {
    return false;
  }
  ITC_NATIVE_RUNNING("sub_82092E70 MessageVector::Erase");
  const schema::MessageVector v(vector);
  if (first != last) {
    const uint32_t end = v.last().address;
    const uint32_t moved = uint32_t(int32_t(end - last) >> 2) << 2;
    const uint32_t new_last = first + moved;
    if (last != end) {
      const uint32_t delta = first - last;
      for (uint32_t from = last; from != end; from += 4) {
        Store(from + delta, Load(from));
      }
    }
    v.set_last(new_last);
  }
  return true;
}

bool MessagesClear(uint32_t vector) {
  const schema::MessageVector v(vector);
  const uint32_t first = v.first().address;
  const uint32_t last = v.last().address;
  if (first > last || vector == 0) {
    return false;
  }
  ITC_NATIVE_RUNNING("sub_82092F98 MessageVector::Clear");
  return MessagesErase(vector, vector, first, vector, last);
}

std::optional<uint32_t> MessagesAllocate(uint32_t count) {
  if (count != 0 && 0xFFFFFFFFu / count < 4) {
    return std::nullopt;
  }
  ITC_NATIVE_RUNNING("sub_82092B78 MessageVector::Allocate");
  // A blob in PC memory (E5 step 5): the words by address, in the guest's
  // byte order; operator delete frees it.
  return std::optional<uint32_t>(schema::NewAny_MessageVector_Allocate::New(count * 4).address);
}

std::optional<uint32_t> OpAllocateNodes(uint32_t count) {
  constexpr uint32_t kNodeBytes = schema::AppOpListNode::kSize;
  if (count != 0 && 0xFFFFFFFFu / count < kNodeBytes) {
    return std::nullopt;
  }
  ITC_NATIVE_RUNNING("sub_820ACF10 OpList::AllocateNodes");
  if (count == 1) {
    // A node in host memory (E5 step 4): the list's only use (OpList::OpList
    // and BuyNode ask for one).
    return std::optional<uint32_t>(schema::AppOpListNode::New().address);
  }
  return memory::crt::OperatorNew(count * kNodeBytes);
}

bool OpIncSize(uint32_t list, uint32_t count) {
  const schema::OpList ops(list);
  const uint32_t size = ops.size();
  if (kOpListMaxSize - size < count) {
    return false;
  }
  ITC_NATIVE_RUNNING("sub_820AD768 OpList::IncSize");
  ops.set_size(size + count);
  return true;
}

bool OpConstruct(uint32_t list) {
  if (memory::crt::GetProcessHeap() == 0) {
    return false;
  }
  const auto head = OpAllocateNodes(1);
  if (!head) {
    return false;
  }
  ITC_NATIVE_RUNNING("sub_820AD0B8 OpList::OpList");
  // The original's null checks on the node and its +4.
  const schema::AppOpListNode node(*head);
  if (*head != 0) {
    node.set_next(*head);
  }
  if (*head + 4 != 0) {
    node.set_previous(*head);
  }
  const schema::OpList ops(list);
  ops.set_head(*head);
  ops.set_size(0);
  return true;
}

std::optional<uint32_t> OpBuyNode(uint32_t next, uint32_t previous, uint32_t type,
                                  uint32_t state) {
  if (memory::crt::GetProcessHeap() == 0) {
    return std::nullopt;
  }
  const auto node = OpAllocateNodes(1);
  if (!node) {
    return std::nullopt;
  }
  ITC_NATIVE_RUNNING("sub_820ACFF8 OpList::BuyNode");
  const schema::AppOpListNode n(*node);
  if (*node != 0) {
    n.set_next(next);
  }
  if (*node + 4 != 0) {
    n.set_previous(previous);
  }
  if (*node + 8 != 0) {
    n.set_op_type(type);
    n.set_op_state(state);
  }
  return *node;
}

bool LayerPush(uint32_t layer, uint32_t state) {
  const uint32_t list = schema::StateLayer(layer).ops_list().address;
  const schema::OpList ops(list);
  if (kOpListMaxSize - ops.size() < 1) {
    return false;
  }
  const auto head = ops.head();
  const auto node = OpBuyNode(head.address, head.previous().address, 2, state);
  if (!node) {
    return false;
  }
  ITC_NATIVE_RUNNING("sub_820ADAD0 StateLayer::Push");
  OpIncSize(list, 1);
  head.set_previous(*node);
  schema::AppOpListNode(*node).previous().set_next(*node);
  return true;
}

uint64_t LayerQueueOp(uint32_t layer, uint32_t type, uint32_t state, uint32_t frame,
                      uint64_t r13, bool native_heap) {
  if (type == 1) {
    ITC_NATIVE_RUNNING("sub_820ADA70 StateLayer::Pop");
  } else if (type == 3) {
    ITC_NATIVE_RUNNING("sub_820ADB28 StateLayer::Replace");
  } else {
    ITC_NATIVE_RUNNING("sub_820ADB80 StateLayer::AddLayer");
  }
  const uint32_t list = schema::StateLayer(layer).ops_list().address;
  const schema::OpList ops(list);
  const auto head = ops.head();
  const uint32_t previous = head.previous().address;
  std::optional<uint32_t> node;
  if (native_heap) {
    node = OpBuyNode(head.address, previous, type, state);
  }
  if (!node) {
    // The game's BuyNode reads the operation from the frame.
    lifted_call::PushFrame(frame + 128, 128);
    Store(frame + 80, type);
    Store(frame + 84, state);
    node = uint32_t(
        lifted_call::Call(0x820ACFF8, frame, r13, {list, head.address, previous, frame + 80}).r3);
  }
  uint64_t r3 = list;
  if (!OpIncSize(list, 1)) {
    lifted_call::PushFrame(frame + 128, 128);
    r3 = lifted_call::Call(0x820AD768, frame, r13, {list, 1}).r3;
  }
  head.set_previous(*node);
  schema::AppOpListNode(*node).previous().set_next(*node);
  return r3;
}

namespace {

// PtrList::Erase (sub_82098E80) of the iterator (`iterator_list`, `node`)
// from a remove's frame (`frame`, the result at `frame` + 88): its plain C++
// while `native_heap`, else the game's. The result iterator; `r3` as Erase
// leaves it.
uint64_t EraseAt(uint32_t list, uint32_t iterator_list, uint32_t node, uint32_t frame,
                 uint64_t r13, bool native_heap, uint64_t& r3) {
  std::optional<uint32_t> next;
  if (native_heap) {
    next = std_list::Erase(list, iterator_list, node);
  }
  if (next) {
    r3 = frame + 88;
    return (uint64_t(iterator_list) << 32) | *next;
  }
  r3 = lifted_call::Call(0x82098E80, frame, r13,
                         {frame + 88, list, (uint64_t(iterator_list) << 32) | node})
           .r3;
  return (uint64_t(Load(frame + 88)) << 32) | Load(frame + 92);
}

// The removes' walk (sub_82118850, sub_82118790): `test(iterator_list,
// node, r3)` answers whether the node goes (r3 the original's after it),
// each checked iterator's trap logged and run past.
template <typename Test>
uint64_t RemoveWhere(uint32_t list, uint32_t frame, uint64_t r13, bool native_heap,
                     Test test) {
  uint64_t r3 = list;
  uint32_t iterator_list = list;
  const uint32_t head = schema::PtrList(list).head().address;
  uint32_t node = schema::StateListNode(head).next().address;
  for (;;) {
    if (iterator_list == 0 || iterator_list != list) {
      lifted::Trap(22);
    }
    if (node == head) {
      return r3;
    }
    if (iterator_list == 0) {
      lifted::Trap(22);
    }
    const uint32_t iterator_head = schema::PtrList(iterator_list).head().address;
    if (node == iterator_head) {
      lifted::Trap(22);
    }
    if (test(iterator_list, node, r3)) {
      const uint64_t next =
          EraseAt(list, iterator_list, node, frame, r13, native_heap, r3);
      iterator_list = uint32_t(next >> 32);
      node = uint32_t(next);
      continue;
    }
    if (node == iterator_head) {
      lifted::Trap(22);
    }
    node = schema::StateListNode(node).next().address;
  }
}

}  // namespace

uint64_t ListRemoveIf(uint32_t list, uint64_t functor, uint64_t adjust, uint32_t sp,
                      uint64_t r13, bool native_heap) {
  ITC_NATIVE_RUNNING("sub_82118850 PtrList::RemoveIf");
  const uint32_t frame = lifted_call::PushFrame(sp, 144);
  const uint32_t function = uint32_t(functor >> 32);
  const uint32_t object = uint32_t(adjust >> 32) + uint32_t(functor);
  // r5 and r10 as the original hands them on (its functor's word, then the
  // erased iterator).
  uint64_t r5 = adjust;
  const uint64_t r10 = uint32_t(functor);
  return RemoveWhere(list, frame, r13, native_heap,
                     [&](uint32_t iterator_list, uint32_t node, uint64_t& r3) {
                       const uint32_t value = schema::StateListNode(node).value();
                       r3 = lifted_call::Call(function, frame, r13,
                                              {object, value, r5, 0, 0, 0, 0, r10})
                                .r3;
                       if ((r3 & 0xFF) == 0) {
                         return false;
                       }
                       r5 = (uint64_t(iterator_list) << 32) | node;
                       return true;
                     });
}

uint64_t ListRemoveValue(uint32_t list, uint32_t value, uint32_t sp, uint64_t r13,
                         bool native_heap) {
  ITC_NATIVE_RUNNING("sub_82118790 HandleList::Remove");
  const uint32_t frame = lifted_call::PushFrame(sp, 128);
  return RemoveWhere(list, frame, r13, native_heap, [&](uint32_t, uint32_t node, uint64_t&) {
    return schema::StateListNode(node).value() == Load(value);
  });
}

namespace {

// (to - from) / 4 as the original's srawi.
uint32_t Words(uint32_t from, uint32_t to) { return uint32_t(int32_t(to - from) >> 2); }

}  // namespace

bool MessagesInsertN(uint32_t vector, uint32_t where, uint32_t count,
                     uint32_t value) {
  const schema::MessageVector v(vector);
  const uint32_t first = v.first().address;
  const uint32_t capacity = first == 0 ? 0 : Words(first, v.end().address);
  if (count == 0) {
    ITC_NATIVE_RUNNING("sub_820938C0 MessageVector::InsertN");
    return true;
  }
  const uint32_t last = v.last().address;
  const uint32_t size = first == 0 ? 0 : Words(first, last);
  if (kMessagesMaxSize - size < count) {
    return false;  // the length_error
  }
  if (capacity < size + count) {
    uint32_t new_capacity =
        kMessagesMaxSize - (capacity >> 1) < capacity ? 0 : capacity + (capacity >> 1);
    if (new_capacity < size + count) {
      new_capacity = size + count;
    }
    if (memory::crt::GetProcessHeap() == 0) {
      return false;
    }
    const auto allocated = MessagesAllocate(new_capacity);
    if (!allocated) {
      return false;
    }
    ITC_NATIVE_RUNNING("sub_820938C0 MessageVector::InsertN");
    const uint32_t block = *allocated;
    uint32_t to = block;
    for (uint32_t from = first; from != where; from += 4, to += 4) {
      if (to != 0) {
        Store(to, Load(from));
      }
    }
    uint32_t fill = to;
    for (uint32_t i = count; i != 0; i--, fill += 4) {
      if (fill != 0) {
        Store(fill, value);
      }
    }
    const uint32_t old_last = v.last().address;
    if (where != old_last) {
      uint32_t moved = to + 4 * count;
      for (uint32_t from = where; from != old_last; from += 4, moved += 4) {
        if (moved != 0) {
          Store(moved, Load(from));
        }
      }
    }
    const uint32_t old_first = v.first().address;
    const uint32_t new_size = (old_first == 0 ? 0 : Words(old_first, v.last().address)) + count;
    if (old_first != 0) {
      Delete(old_first, "MessageVector::InsertN");
    }
    v.set_first(block);
    v.set_end(block + 4 * new_capacity);
    v.set_last(block + 4 * new_size);
    return true;
  }
  ITC_NATIVE_RUNNING("sub_820938C0 MessageVector::InsertN");
  if (Words(where, last) < count) {
    // The tail moved past the new words, the rest of them after the old
    // last, then the tail's old place filled.
    uint32_t to = where + 4 * count;
    for (uint32_t from = where; from != last; from += 4, to += 4) {
      if (to != 0) {
        Store(to, Load(from));
      }
    }
    uint32_t fill = v.last().address;
    for (uint32_t left = count - Words(where, fill); left != 0; left--, fill += 4) {
      if (fill != 0) {
        Store(fill, value);
      }
    }
    const uint32_t new_last = v.last().address + 4 * count;
    v.set_last(new_last);
    for (uint32_t at = where; at != new_last - 4 * count; at += 4) {
      Store(at, value);
    }
    return true;
  }
  // The last `count` words copied past the end, the rest of the tail moved
  // back by `count` (copy_backward), then the gap filled.
  const uint32_t bytes = 4 * count;
  const uint32_t split = last - bytes;
  uint32_t to = v.last().address;
  for (uint32_t from = split; from != last; from += 4, to += 4) {
    if (to != 0) {
      Store(to, Load(from));
    }
  }
  v.set_last(to);
  if (where != split) {
    uint32_t at = split;
    do {
      at -= 4;
      Store(at + bytes, Load(at));
    } while (at != where);
  }
  for (uint32_t at = where; at != where + bytes; at += 4) {
    Store(at, value);
  }
  return true;
}

std::optional<uint32_t> MessagesInsert(uint32_t vector, uint32_t where_vector,
                                       uint32_t where, uint32_t value) {
  const schema::MessageVector v(vector);
  const uint32_t first = v.first().address;
  const uint32_t last = v.last().address;
  int32_t offset = 0;
  if (first != 0 && Words(first, last) != 0) {
    if (first > last || where_vector == 0 || where_vector != vector) {
      return std::nullopt;  // the traps
    }
    offset = int32_t(Words(first, where));
  }
  const int32_t size = first == 0 ? 0 : int32_t(Words(first, last));
  if (offset < 0 || offset > size + 1) {
    return std::nullopt;  // the result's traps, after the insert
  }
  if (!MessagesInsertN(vector, where, 1, schema::AppMessageWord(value).value())) {
    return std::nullopt;
  }
  ITC_NATIVE_RUNNING("sub_82094110 MessageVector::Insert");
  return v.first().address + uint32_t(offset) * 4;
}

std::optional<bool> MessagesPushBack(uint32_t vector, uint32_t value) {
  const schema::MessageVector v(vector);
  const uint32_t first = v.first().address;
  const uint32_t last = v.last().address;
  if (first != 0 && Words(first, last) < Words(first, v.end().address)) {
    ITC_NATIVE_RUNNING("sub_820944E0 MessageVector::PushBack");
    if (last != 0) {
      schema::AppMessageWord(last).set_value(schema::AppMessageWord(value).value());
    }
    v.set_last(last + 4);
    return false;
  }
  if (first > last || !MessagesInsert(vector, vector, last, value)) {
    return std::nullopt;
  }
  ITC_NATIVE_RUNNING("sub_820944E0 MessageVector::PushBack");
  return true;
}

namespace {

// List::Clear over nodes of type `Node` (a list of pointers' StateListNode in
// guest memory, or an operation list's AppOpListNode in host memory).
template <typename Node>
uint32_t ClearNodes(const schema::PtrList& l) {
  auto head = l.head<Node>();
  uint32_t node = head.next().address;
  head.set_next(head.address);
  head = l.head<Node>();
  head.set_previous(head.address);
  head = l.head<Node>();
  l.set_size(0);
  while (node != head.address) {
    const uint32_t next = Node(node).next().address;
    Delete(node, "List::Clear");
    head = l.head<Node>();
    node = next;
  }
  return node;
}

}  // namespace

uint32_t ListClear(uint32_t list) {
  ITC_NATIVE_RUNNING("sub_820ACF88 List::Clear");
  // Any list with 16-byte or other nodes: the layout of a list of pointers
  // (+4 the head, +8 the size; a node +0 next, +4 previous). The operation
  // lists' nodes are in host memory (E5 step 4), told by their handles.
  const schema::PtrList l(list);
  if (memory::IsHandle(l.head<schema::View>().address)) {
    return ClearNodes<schema::AppOpListNode>(l);
  }
  return ClearNodes<schema::StateListNode>(l);
}

std::optional<uint32_t> DelegateClone(uint32_t delegate) {
  const auto block = std::optional<uint32_t>(schema::AppDelegate::New().address);  // host memory (E5 step 4)
  if (!block) {
    return std::nullopt;
  }
  ITC_NATIVE_RUNNING("sub_820ACA48 Delegate::Clone");
  if (*block == 0) {
    return 0;
  }
  const schema::AppDelegate copy(*block), from(delegate);
  copy.set_vtable(kDelegateVtable);
  copy.set_object(from.object());
  copy.set_function(from.function());
  return *block;
}

uint32_t LayerIsEmpty(uint32_t state) {
  ITC_NATIVE_RUNNING("sub_820ACE50 StateLayer::IsEmpty");
  const schema::StateLayer layer(state - 4);
  return layer.states_size() == 0 && layer.children_size() == 0 ? 1 : 0;
}

}  // namespace app_states
