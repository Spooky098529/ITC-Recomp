// The game's entry and its main loop natively (docs/functions/framework.md):
// `main` (sub_82090108), the framework's run (sub_82090378, sub_8209ABE8),
// App::Run (sub_8209A760) and its helpers ForEachTickHandler (sub_82099D50)
// and ForEachRequest (sub_82099EE8), and the run loop's event send
// (sub_8209A008). Every virtual call and functor stays a guest call (the
// tick handlers, the framework's slots and the run loop's), made through
// MainLoopCalls by the adapters (src/hooks/framework.cpp), from frames as
// deep as the originals' (their back chains stored).
//
// The run loop is a host object (schema RunLoop, made by RunFramework): its
// maps' and request vector's words are read from its host struct
// (framework/run_loop.h), and the iterators and functors the originals keep
// in their frames are locals here.
//
// Where an original traps (a checked iterator's tw 22, which the
// recompiled code only logs before going on), these log a warning and go on
// the same way. None was seen in play.

#pragma once

#include <cstdint>
#include <functional>
#include <optional>

namespace framework {

struct MainLoopCalls {
  // A guest call of `target` with r3 = `r3`, r4 and r5 when given (else left
  // as they are) and the link register `return_address`; its r3.
  std::function<uint32_t(uint32_t target, uint32_t r3, std::optional<uint64_t> r4,
                         std::optional<uint64_t> r5, uint32_t return_address)>
      call;
  // `body(frame)` run in a guest frame of `bytes` below the stack pointer
  // (its back chain stored), the calls in it made from there.
  std::function<void(uint32_t bytes, const std::function<void(uint32_t frame)>& body)> in_frame;
  // RequestVector::Clear (sub_8209A080) where RequestsClear hands back.
  std::function<void(uint32_t vector)> clear;
  // Framework::Create (sub_820909B8): its plain C++ where the heap allows
  // (its adapter's condition), else the original.
  std::function<void(uint32_t holder)> create_framework;
  // The run loop's destructor (sub_8209A6E0, RunLoopDestroy) and the
  // framework's deletion (sub_82090350, FrameworkDelete) from the caller's
  // stack: never ran (App::Run doesn't return in play).
  std::function<void(uint32_t loop)> destroy_run_loop;
  std::function<void(uint32_t holder)> delete_framework;
};

// sub_82099D50 ForEachTickHandler (std::for_each over a handler map with a
// member functor): `first` and `last` the checked iterators (map, node),
// `functor` its function (high word) and object; each node's key (high
// word) and delegate passed in r4 to the function (r3 the object), the
// iterator stepped in key order. Called inside the original's 128-byte
// frame (the calls are made from it). The functor stored at `result`;
// returns `result`.
uint32_t ForEachTickHandler(uint32_t result, uint64_t first, uint64_t last,
                            uint64_t functor, const MainLoopCalls& calls);
// sub_82099EE8 ForEachRequest (std::for_each over the request vector):
// `first` and `last` the checked iterators (vector, element), 12-byte
// steps; each request's type and key in r4 and its delegate in r5's high
// word passed to the functor's function (r3 its object). Called inside the
// original's 128-byte frame. The functor stored at `result`; returns it.
uint32_t ForEachRequest(uint32_t result, uint64_t first, uint64_t last,
                        uint64_t functor, const MainLoopCalls& calls);
// sub_8209A008 (the run loop's slot 7, never seen in play): the event (the
// word at `event`) kept at +44, then ForEachTickHandler over the listener
// map with sub_82099AD8 on the run loop, from the original's 112-byte frame
// at `frame` (the result there at +88; the walk's own 128-byte frame below
// it, made through calls.in_frame). Returns ForEachTickHandler's result.
uint32_t RunLoopSendEvent(uint32_t loop, uint32_t event, uint32_t frame,
                          const MainLoopCalls& calls);
// sub_8209A760 App::Run: the framework's slot 1 (Framework::Init; 0
// answers 0), slot 2 (Framework::Start), then each pass the tick handlers
// (TickHandler::Invoke on the run loop), the requests applied
// (RunLoop::ApplyRequest) and cleared, slot 5 (an event of 1 through the
// run loop's slot 7) or slot 4 (an event of 0, then slot 2 again), while
// the tick handler map isn't empty; then slot 3. `frame` is the original's
// 208-byte frame. Returns 0.
uint32_t AppRun(uint32_t loop, uint32_t framework, uint32_t frame,
                const MainLoopCalls& calls);
// sub_8209ABE8: the run loop made (in host memory: the original's was at
// `frame` + 80, its 160-byte frame) and built (RunLoopConstruct), App::Run
// with the framework, the run loop destroyed and freed; App::Run's answer.
uint32_t RunFramework(uint32_t framework, uint32_t frame,
                      const MainLoopCalls& calls);
// sub_82090378: the framework at `holder`, run by sub_8209ABE8 (a tail
// call: its frame directly below the caller's).
uint32_t RunFrameworkAt(uint32_t holder, const MainLoopCalls& calls);
// sub_82090108 main: the framework made into the holder at `frame` + 80
// (the original's 112-byte frame), run, then deleted; the run's answer.
uint32_t Main(uint32_t frame, const MainLoopCalls& calls);

}  // namespace framework
