// The game's entry and its main loop natively (docs/functions/framework.md).

#include "framework/main_loop.h"

#include "guest.h"

#include "base/log.h"
#include "framework/framework.h"
#include "framework/run_loop.h"
#include "schema/framework.h"

namespace framework {

namespace {

// The functor std::for_each returns, stored at `result` a word at a time.
void StoreFunctor(uint32_t result, uint64_t functor) {
  const schema::FrameworkMemberFunctor stored(result);
  stored.set_function(uint32_t(functor >> 32));
  stored.set_object(uint32_t(functor));
}

// The original's tw 22 (a failed check), which the recompiled code logs and
// goes on from.
void Trap(const char* function) {
  ITC_LOG_WARN("{}: tw/td trap hit (type 22)", function);
}

// A checked iterator as the originals pass it: the container in the high
// word, the node or element in the low one.
uint64_t Pack(uint32_t container, uint32_t at) { return (uint64_t(container) << 32) | at; }

// The functions App::Run hands ForEachTickHandler and ForEachRequest, and
// the listener call the event send hands ForEachTickHandler.
constexpr uint32_t kTickHandlerInvoke = 0x82099A98;
constexpr uint32_t kApplyRequest = 0x8209A458;
constexpr uint32_t kListenerInvoke = 0x82099AD8;

}  // namespace

uint32_t ForEachTickHandler(uint32_t result, uint64_t first, uint64_t last,
                            uint64_t functor, const MainLoopCalls& calls) {
  ITC_NATIVE_RUNNING("sub_82099D50 ForEachTickHandler");
  const uint32_t function = uint32_t(functor >> 32);
  const uint32_t object = uint32_t(functor);
  const uint32_t last_map = uint32_t(last >> 32);
  const uint32_t last_node = uint32_t(last);
  Iterator it{uint32_t(first >> 32), uint32_t(first)};
  for (;;) {
    if (it.container == 0 || it.container != last_map) {
      Trap("sub_82099D50");
    }
    if (it.node == last_node) {
      break;
    }
    if (it.container == 0) {
      Trap("sub_82099D50");
    }
    if (it.node == MapHead(it.container)) {
      Trap("sub_82099D50");
    }
    const MapEntry entry = MapNodeEntry(it.node);
    calls.call(function, object, Pack(entry.key, entry.delegate), std::nullopt, 0x82099DF4);
    MapIncrementTrapping(it);
  }
  StoreFunctor(result, functor);
  return result;
}

uint32_t ForEachRequest(uint32_t result, uint64_t first, uint64_t last,
                        uint64_t functor, const MainLoopCalls& calls) {
  ITC_NATIVE_RUNNING("sub_82099EE8 ForEachRequest");
  const uint32_t function = uint32_t(functor >> 32);
  const uint32_t object = uint32_t(functor);
  const uint32_t end = uint32_t(last);
  for (uint32_t at = uint32_t(first); at != end; at += kRequestBytes) {
    const schema::Request request(at);
    const uint64_t delegate = uint64_t(request.delegate().address) << 32;
    calls.call(function, object, Pack(request.type(), request.key()), delegate, 0x82099F30);
  }
  StoreFunctor(result, functor);
  return result;
}

uint32_t RunLoopSendEvent(uint32_t loop, uint32_t event, uint32_t frame,
                          const MainLoopCalls& calls) {
  ITC_NATIVE_RUNNING("sub_8209A008 RunLoop::SendEvent");
  const uint32_t value = schema::RunLoopEvent(event).value();
  const schema::RunLoop run_loop(loop);
  run_loop.set_last_event(value);
  const uint32_t map = run_loop.listeners_address();
  const uint32_t head = MapHead(map);
  const uint64_t functor = Pack(kListenerInvoke, loop);
  const uint64_t last = Pack(map, head);
  const uint64_t first = Pack(map, MapNodeLeft(head));
  uint32_t answer = 0;
  calls.in_frame(128, [&](uint32_t) {
    answer = ForEachTickHandler(frame + 88, first, last, functor, calls);
  });
  return answer;
}

uint32_t AppRun(uint32_t loop, uint32_t framework, uint32_t frame,
                const MainLoopCalls& calls) {
  ITC_NATIVE_RUNNING("sub_8209A760 App::Run");
  // The framework's slots (its vtable read for each call).
  using Slot = uint32_t (schema::FrameworkVtable::*)() const;
  const auto slot = [&](Slot target, std::optional<uint64_t> r4, uint32_t return_address) {
    const schema::FrameworkVtable vtable = schema::Framework(framework).vtable();
    return calls.call((vtable.*target)(), framework, r4, std::nullopt, return_address);
  };
  // The run loop's slot 7 (an event: the word at frame + 80, which it reads).
  const schema::RunLoop run_loop(loop);
  const auto event = [&](uint32_t value, uint32_t return_address) {
    guest::StoreU32(frame + 80, value);
    calls.call(run_loop.vtable().send_event(), loop, frame + 80, std::nullopt, return_address);
  };
  if ((slot(&schema::FrameworkVtable::init, loop, 0x8209A78C) & 0xFF) == 0) {
    return 0;
  }
  slot(&schema::FrameworkVtable::start, loop, 0x8209A7AC);
  const uint32_t map = run_loop.tick_handlers_address();
  const uint32_t vector = run_loop.requests_address();
  const uint64_t tick_functor = Pack(kTickHandlerInvoke, loop);
  const uint64_t request_functor = Pack(kApplyRequest, loop);
  do {
    // The tick handlers: begin (the head's left) to end (the head).
    {
      const uint32_t head = MapHead(map);
      const uint64_t last = Pack(map, head);
      const uint64_t first = Pack(map, MapNodeLeft(head));
      calls.in_frame(128, [&](uint32_t) {
        ForEachTickHandler(frame + 136, first, last, tick_functor, calls);
      });
    }
    // The requests: their checked iterators (first past last traps; the
    // original checks twice, last read again each time).
    const uint32_t first_request = RequestsFirst(vector);
    if (first_request > RequestsLast(vector)) {
      Trap("sub_8209A760");
    }
    const uint32_t last_request = RequestsLast(vector);
    if (first_request > RequestsLast(vector)) {
      Trap("sub_8209A760");
    }
    {
      const uint64_t last = Pack(vector, last_request);
      const uint64_t first = Pack(vector, first_request);
      calls.in_frame(128, [&](uint32_t) {
        ForEachRequest(frame + 144, first, last, request_functor, calls);
      });
    }
    if (!RequestsClear(vector)) {
      calls.clear(vector);
    }
    if ((slot(&schema::FrameworkVtable::app_finished, std::nullopt, 0x8209A884) & 0xFF) != 0) {
      event(1, 0x8209A8FC);
    } else if ((slot(&schema::FrameworkVtable::restart_requested, std::nullopt, 0x8209A8BC) &
                0xFF) != 0) {
      event(0, 0x8209A8E4);
      slot(&schema::FrameworkVtable::start, loop, 0x8209A8FC);
    }
  } while (MapSize(map) != 0);
  slot(&schema::FrameworkVtable::release, loop, 0x8209A920);
  return 0;
}

uint32_t RunFramework(uint32_t framework, uint32_t frame,
                      const MainLoopCalls& calls) {
  ITC_NATIVE_RUNNING("sub_8209ABE8 RunFramework");
  // The run loop in host memory (the original's was in this frame at +80).
  (void)frame;
  const schema::RunLoop run_loop = schema::RunLoop::New();
  const uint32_t loop = run_loop.address;
  RunLoopConstruct(loop);
  uint32_t answer = 0;
  calls.in_frame(208, [&](uint32_t inner) { answer = AppRun(loop, framework, inner, calls); });
  calls.destroy_run_loop(loop);
  run_loop.Delete();
  return answer;
}

uint32_t RunFrameworkAt(uint32_t holder, const MainLoopCalls& calls) {
  ITC_NATIVE_RUNNING("sub_82090378 RunFrameworkAt");
  const uint32_t framework = schema::FrameworkHolder(holder).framework().address;
  uint32_t answer = 0;
  calls.in_frame(160, [&](uint32_t frame) { answer = RunFramework(framework, frame, calls); });
  return answer;
}

uint32_t Main(uint32_t frame, const MainLoopCalls& calls) {
  ITC_NATIVE_RUNNING("sub_82090108 main");
  const uint32_t holder = frame + 80;
  calls.create_framework(holder);
  const uint32_t answer = RunFrameworkAt(holder, calls);
  calls.delete_framework(holder);
  return answer;
}

}  // namespace framework
