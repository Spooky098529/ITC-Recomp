// Diagnostics (--log_slow_frames, with --log_level=info): where the main
// thread's passes go in a race. Each pass well over the usual (1.4 times the
// median of the last 64 of its kind and 5 ms over it) is logged as "long pass"
// with its longest parts, each beside its mean; every 10 s the means are
// logged ("usual pass").
//
// A part is a span of the main thread's time, named or known by the address of
// the game's function; parts nest, and each counts only its own time. A scope
// on another thread, or with the flag off, does nothing.

#pragma once

#include <cstdint>

namespace debug::tick_parts {

inline constexpr char kWaitForRender[] = "waiting for the render thread";

// `name` a string literal, or null for a function of the game's; `message` the
// message a handler was given (0xFFFFFFFF: none).
class Scope {
 public:
  // kWaitForRender isn't work: no part of a pass's time.
  explicit Scope(const char* name) : Scope(name, 0, 0xFFFFFFFFu) {}
  explicit Scope(uint32_t function, uint32_t message = 0xFFFFFFFFu)
      : Scope(nullptr, function, message) {}
  ~Scope();
  Scope(const Scope&) = delete;
  Scope& operator=(const Scope&) = delete;

 private:
  Scope(const char* name, uint32_t function, uint32_t message);
  bool on_;
};

// The main thread, around its wait for the render thread and the frame cap
// (inside a part): a pass's work ends, and the next one's starts. `logic`: with
// a tick's Update, not only a frame's drawing.
void PassEnds(bool in_race);
void PassStarts(bool logic);

}  // namespace debug::tick_parts
