// The type12-5 unit's hand ports (docs/multiplayer.md, "The netcode made native").
//
// The type 12 mode's dialogs 11, 12 and 13, the +32 slot Interrupt, the
// time attack's course screen (NetTaCourse) and the ranking screen's first
// handlers (docs/functions/network-mode.md): see screens_5.h. Ported
// 2026-12-10 from their lifted bodies (the multiplayer netcode swarm), none
// seen in play. Each keeps its original's frame (the back chain written)
// so its callees' frames sit where they did; the callee-saved registers'
// spills, which only the original's epilogue read, are left out. Guest
// calls go through the dispatch table by address with the registers the
// original sets for them; leftover registers it passes on unset (the
// varargs UiMovie::SetText's r7 to r10, a tail call's r5 to r10) are 0, as
// native callers pass (the user's call, 2026-10-30). UiMovies::Find is its
// plain C++ (ui_movies::PairsFind) on the original's frame word.

#include "network_mode/screens_5.h"

#include "base/log.h"
#include "guest.h"
#include "hooks/native_entry.h"
#include "lifted/lifted.h"
#include "network_mode/internal.h"
#include "schema/menu_helpers.h"
#include "schema/network_mode.h"
#include "schema/tuning_screen.h"
#include "schema/ui_movies_game.h"
#include "ui_movies/game.h"

#include <bit>
#include <initializer_list>

namespace network_mode::screens5 {

namespace {

constexpr uint32_t kNone = 0xFFFFFFFFu;

using G = schema::NetworkModeGlobals;
using PageObject = schema::PageObject;
using FrontEndMenu = schema::FrontEndMenu;
using NetMachine = schema::NetMachine;

// --- Callees by address (through the dispatch table) ---
constexpr uint32_t kMenuSoundPlay = 0x821103F0;
constexpr uint32_t kMenuStep = 0x82186568;
constexpr uint32_t kMenuPressed = 0x821864C8;
constexpr uint32_t kSetText = 0x8211C1F8;
constexpr uint32_t kPlayNamed = 0x8211DAC8;
constexpr uint32_t kLoopNamed = 0x8211DDE0;
constexpr uint32_t kFinishNamed = 0x8211DF20;
constexpr uint32_t kFinishAll = 0x8211DFF8;
constexpr uint32_t kRun = 0x8211E1B8;
constexpr uint32_t kIsNamedActive = 0x8211BC18;
constexpr uint32_t kSaveDataOf = 0x82105620;
constexpr uint32_t kAllLoaded = 0x82277EE0;
constexpr uint32_t kFindShown = 0x82277FF0;
constexpr uint32_t kMachine = 0x82277E10;
// Dialog 11's handlers (other units of the swarm).
constexpr uint32_t kDialog11Page0 = 0x82277178;
constexpr uint32_t kDialog11Page1 = 0x82277340;
constexpr uint32_t kDialog11Step0 = 0x822773E8;
constexpr uint32_t kDialog11Step1 = 0x82277780;
constexpr uint32_t kDialog11Step2 = 0x82277830;
constexpr uint32_t kDialog11Closed = 0x822778C0;
// The session's teardown before the mode select (another unit's).
constexpr uint32_t kLeaveSession = 0x82260800;

// The UI movies' ids.
constexpr uint32_t kDialog11Movie = 41;
constexpr uint32_t kDialog13Movie = 16;
constexpr uint32_t kDialog12Movie = 17;

// The machines' offsets in the mode's block (their +9604 the state).
constexpr uint32_t kShownAt = 135180;
constexpr uint32_t kSessionMadeAt = 135204;
constexpr uint32_t kStateAt = 9604;

// Menu::Pressed's buttons.
constexpr uint32_t kAccept = 159;
constexpr uint32_t kBack = 158;

// --- Helpers ---

// The original's frame of `bytes` below the caller's stack, its back
// chain written.
Stack Push(Stack stack, uint32_t bytes) {
  const uint32_t sp = stack.sp - bytes;
  guest::StoreU32(sp, stack.sp);
  return {sp, stack.r13};
}

// A guest call by address from `frame` with return address `lr` and the
// argument registers r3 on (the rest 0).
lifted::Result CallAt(uint32_t address, Stack frame, uint32_t lr,
                      std::initializer_list<uint64_t> regs = {}, double f1 = 0.0) {
  lifted::Args args;
  args.r1 = frame.sp;
  args.r13 = frame.r13;
  size_t i = 0;
  for (const uint64_t value : regs) {
    args.r[i++] = value;
  }
  args.f[0] = f1;
  args.lr = lr;
  return lifted::Call(address, args);
}
uint64_t Call(uint32_t address, Stack frame, uint32_t lr, std::initializer_list<uint64_t> regs = {}) {
  return CallAt(address, frame, lr, regs).r3;
}

// UiMovies::Find for the movie `id` (stored at the frame's +80, as the
// original does): the movie.
uint32_t FindMovie(Stack frame, uint32_t id) {
  const uint32_t key = frame.sp + 80;
  guest::StoreU32(key, id);
  return guest::LoadU32(ui_movies::PairsFind(ui_movies::kMovieTable, key));
}

// cntlzw/rlwinm's "is zero": 1 when `value` is 0.
uint32_t IsZero(uint64_t value) { return uint32_t(value) == 0 ? 1 : 0; }

// The message (id, 0, 0) on the dispatcher's ring (its +204: 50 slots of
// 12 bytes, the count at +804 and the start at +808), as the originals do
// inline: the index start + count - 1 (before the modulo) is what they
// leave in a register some return.
uint32_t PostMessage(uint32_t dispatcher, uint32_t id) {
  const uint32_t ring = dispatcher + 204;
  const uint32_t count = guest::LoadU32(ring + 600) + 1;
  const uint32_t index = guest::LoadU32(ring + 604) + count - 1;
  guest::StoreU32(ring + 600, count);
  const uint32_t slot = ring + (index - (index / 50) * 50) * 12;
  guest::StoreU32(slot + 0, id);
  guest::StoreU32(slot + 4, 0);
  guest::StoreU32(slot + 8, 0);
  return index;
}

// The page object's previous page = its page, unless that is `unless`.
void KeepPage(const PageObject& pages, uint32_t unless) {
  const uint32_t page = pages.page();
  if (page != unless) {
    pages.set_previous_page(page);
  }
}

// The step done (or a step past the page's: the same): the queued step
// next (+20 cleared, the queue emptied), else the next page with no step;
// the step not started.
void StepDone(const PageObject& pages) {
  const uint32_t queued = pages.queued_step();
  if (int32_t(queued) != -1) {
    pages.set_unknown_20(0);
    pages.set_queued_step(kNone);
    pages.set_step(queued);
  } else {
    pages.set_page(pages.next_page());
    pages.set_step(kNone);
  }
  pages.set_step_started(0);
}

// A dialog's menu reset as its Open makes it (two items, wrapping).
void ResetMenu(const FrontEndMenu& menu) {
  menu.set_first_item(0);
  menu.set_last_item(1);
  menu.set_wraps(1);
  menu.set_cursor(0);
  menu.set_previous(0);
  menu.set_moved(0);
  menu.set_wrapped(0);
  menu.set_visible_row(0);
  menu.set_previous_row(0);
  menu.set_side(0);
  menu.set_player(0);
  menu.set_up_down_locked(0);
  menu.set_left_right_steps(0);
  menu.set_shoulders_step(0);
}

// The cursor put on `item`, the item before kept.
void SetCursor(const FrontEndMenu& menu, uint32_t item) {
  const uint32_t before = menu.cursor();
  menu.set_cursor(item);
  menu.set_previous(before);
}

// A dialog's Update: its movie found; with no step, the movie run (unless
// `skip_page` is the page: 0xFFFFFFFF none); else the page's step 0 to 2
// (`steps`, each given the page object's +24, the step started) until it
// answers nonzero, then the step done; a step past them done at once.
using StepFn = uint32_t (*)(Stack, uint32_t machine, uint32_t started);
uint64_t DialogUpdate(Stack stack, uint32_t machine, uint32_t movie_id, uint32_t pages_global,
                      uint32_t skip_page, const StepFn steps[3], uint32_t step_count) {
  const Stack frame = Push(stack, 112);
  const uint32_t key = frame.sp + 80;
  guest::StoreU32(key, movie_id);
  const uint32_t pair = ui_movies::PairsFind(ui_movies::kMovieTable, key);
  uint64_t r3 = pair;
  const PageObject pages(guest::LoadU32(pages_global));
  const uint32_t started = pages.address + 24;
  const uint32_t step = pages.step();
  if (int32_t(step) == -1) {
    if (skip_page != kNone && pages.page() == skip_page) {
      return r3;
    }
    return Call(kRun, frame, 0, {guest::LoadU32(pair), 0});
  }
  if (step >= step_count) {
    StepDone(pages);
    return r3;
  }
  r3 = steps[step](frame, machine, started);
  const PageObject now(guest::LoadU32(pages_global));
  if (uint32_t(r3) != 0) {
    StepDone(now);
  }
  return r3;
}

}  // namespace

// ---------------------------------------------------------------------------
// Dialog 11

uint64_t Dialog11Pages(Stack stack, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_82277928 Type12Dialog11::Pages");
  const uint32_t page = G::dialog11_pages().page();
  if (page < 1) {
    return Call(kDialog11Page0, stack, 0, {machine, dispatcher});
  }
  if (page != 1) {
    return machine;
  }
  return Call(kDialog11Page1, stack, 0, {machine, dispatcher});
}

namespace {
uint32_t Dialog11Step(uint32_t address, Stack frame, uint32_t machine, uint32_t started) {
  return uint32_t(Call(address, frame, 0, {machine, started}));
}
uint32_t Dialog11Step0(Stack f, uint32_t m, uint32_t s) { return Dialog11Step(kDialog11Step0, f, m, s); }
uint32_t Dialog11Step1(Stack f, uint32_t m, uint32_t s) { return Dialog11Step(kDialog11Step1, f, m, s); }
uint32_t Dialog11Step2(Stack f, uint32_t m, uint32_t s) { return Dialog11Step(kDialog11Step2, f, m, s); }
}  // namespace

uint64_t Dialog11Update(Stack stack, uint32_t machine) {
  ITC_NATIVE_RUNNING("sub_82277950 Type12Dialog11::Update");
  static constexpr StepFn kSteps[3] = {Dialog11Step0, Dialog11Step1, Dialog11Step2};
  return DialogUpdate(stack, machine, kDialog11Movie, G::dialog11_pages_address(), kNone, kSteps, 3);
}

uint64_t Dialog11Enter(Stack stack, uint32_t machine) {
  ITC_NATIVE_RUNNING("sub_82277A58 Type12Dialog11::Enter");
  const Stack frame = Push(stack, 96);
  const NetMachine m(machine);
  m.set_back(0);
  m.set_race(0);
  m.set_unknown_9640(0);
  const uint64_t r3 = Call(kMenuSoundPlay, frame, 0x82277A84, {5});
  const PageObject pages = G::dialog11_pages();
  const uint32_t page = pages.page();
  if (page != 0) {
    pages.set_previous_page(page);
  }
  pages.set_step(0);
  pages.set_next_page(0);
  pages.set_page(kNone);
  pages.set_queued_step(1);
  ResetMenu(G::dialog11_menu());
  SetCursor(G::dialog11_menu(), 0);
  return r3;
}

// ---------------------------------------------------------------------------
// The +32 slot 0

uint32_t ModeType12Interrupt(Stack stack, uint32_t mode32, uint32_t reason) {
  ITC_NATIVE_RUNNING("sub_822785E0 ModeType12::Interrupt");
  const Stack frame = Push(stack, 128);
  auto block = [&] { return uint32_t(schema::ModeType12(mode32).load_at(816, 4)); };
  // The mode's dispatcher (the mode's +4; its ring at the mode's +208).
  const uint32_t dispatcher = mode32 + 4;
  auto shown_machine = [&](uint32_t lr) {
    const uint32_t b = block();
    return uint32_t(Call(kMachine, frame, lr, {b, guest::LoadU32(b + kShownAt)}));
  };
  auto state_of = [&](uint32_t at) { return int32_t(guest::LoadU32(block() + at + kStateAt)); };

  // The answer (1: the screen may leave now); a dialog still closing
  // answers 0 and the shown machine is marked interrupted.
  uint32_t answer = 1;
  bool leave = true;
  if (Call(kAllLoaded, frame, 0x82278608, {block()}) == 0) {
    answer = 0;
  } else {
    Call(kFindShown, frame, 0x82278618, {block()});
    G::select_data().set_sign_in_continues(0);
    if (state_of(kRankingAt) == 5 &&
        schema::NetRankingData(guest::LoadU32(G::ranking_data_address())).unknown_12() == 0) {
      // The ranking screen running: message 43, the answer 0, nothing marked.
      PostMessage(dispatcher, 43);
      return 0;
    }
    if (state_of(kDialog10At) == 5) {
      answer = 0;
      leave = false;
    } else if (state_of(kDialog13At) == 5) {
      PostMessage(dispatcher, 37);
      answer = Dialog13Closed(frame, block() + kDialog13At);
    } else if (state_of(kDialog11At) == 5) {
      PostMessage(dispatcher, 37);
      answer = uint32_t(Call(kDialog11Closed, frame, 0, {block() + kDialog11At}));
    } else if (state_of(kDialog12At) != 9) {
      PostMessage(dispatcher, 37);
      answer = Dialog12Closed(frame, block() + kDialog12At);
    }
    // (dialog 12's state 9: straight to the leave with the answer 1)
  }
  if (leave && int32_t(answer) == 1) {
    const int32_t shown = int32_t(guest::LoadU32(block() + kShownAt));
    if (shown == 7 || shown == 9) {
      Call(kLeaveSession, frame, 0x82278874);
    }
    if (reason == 0 || reason == 1 || reason == 4) {
      NetMachine(shown_machine(0x822788AC)).set_back(1);
      guest::StoreU32(block() + kSessionMadeAt, 1);
    } else {
      NetMachine(shown_machine(0x82278898)).set_again(1);
    }
    NetMachine(shown_machine(0x822788CC)).set_interrupted(0);
    return answer;
  }
  NetMachine(shown_machine(0x822786D4)).set_interrupted(1);
  return answer;
}

// ---------------------------------------------------------------------------
// Dialogs 12 and 13: their shared pieces

namespace {

// A dialog's Start: with its movie loaded, the page object at page 0 with
// no step (state 4); else state 1.
void DialogStart(uint32_t machine, const PageObject& pages) {
  const NetMachine m(machine);
  if (m.loaded() != 0) {
    KeepPage(pages, 0);
    pages.set_step(kNone);
    pages.set_page(0);
    pages.set_queued_step(kNone);
    m.set_state(4);
  } else {
    m.set_state(1);
  }
}

// A dialog's Leave: its movie's animations finished.
uint64_t DialogLeave(Stack stack, uint32_t movie_id, uint32_t lr) {
  const Stack frame = Push(stack, 96);
  const uint32_t movie = FindMovie(frame, movie_id);
  return Call(kFinishAll, frame, lr, {movie});
}

// The jump to page `next` through step `step` (the page before kept
// unless it is `next`).
void Jump(const PageObject& pages, uint32_t next, uint32_t step) {
  KeepPage(pages, next);
  pages.set_step(step);
  pages.set_queued_step(kNone);
  pages.set_next_page(next);
  pages.set_page(kNone);
}

}  // namespace

// ---------------------------------------------------------------------------
// Dialog 13

void Dialog13Open(uint32_t machine) {
  ITC_NATIVE_RUNNING("sub_8227E088 Type12Dialog13::Open");
  DialogStart(machine, G::dialog13_pages());
}

uint64_t Dialog13OnMessage33(Stack stack) {
  ITC_NATIVE_RUNNING("sub_8227E0D8 Type12Dialog13::OnMessage33");
  return DialogLeave(stack, kDialog13Movie, 0x8227E104);
}

void Dialog13OnMessage37(uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_8227E1D8 Type12Dialog13::OnMessage37");
  PostMessage(dispatcher, G::dialog13_reason() != 0 ? 41 : 40);
  NetMachine(machine).set_unknown_9640(1);
}

uint64_t Dialog13Page0(Stack stack, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_8227E248 Type12Dialog13::Page0");
  const Stack frame = Push(stack, 128);
  const NetMachine m(machine);
  uint64_t r3 = Call(kMenuStep, frame, 0x8227E268, {guest::LoadU32(G::dialog13_menu_address())});
  r3 = Call(kMenuPressed, frame, 0x8227E274, {guest::LoadU32(G::dialog13_menu_address()), kAccept});
  if (int32_t(r3) != 0) {
    r3 = Call(kMenuSoundPlay, frame, 0x8227E288, {0});
    PostMessage(dispatcher, G::dialog13_menu().cursor() != 0 ? 40 : 39);
    m.set_unknown_9640(1);
  } else {
    r3 = Call(kMenuPressed, frame, 0x8227E2F0, {guest::LoadU32(G::dialog13_menu_address()), kBack});
    if (int32_t(r3) != 0) {
      r3 = Call(kMenuSoundPlay, frame, 0x8227E300, {2});
      const uint32_t reason = G::dialog13_reason();
      if (reason == 3 || reason == 9) {
        PostMessage(dispatcher, 41);
      } else if (reason < 9) {
        PostMessage(dispatcher, 40);
      }
      m.set_unknown_9640(1);
    }
  }
  if (int32_t(m.unknown_9640()) == 1) {
    r3 = Call(kMenuSoundPlay, frame, 0x8227E3D8, {5});
    Jump(G::dialog13_pages(), 1, 2);
  }
  if (G::dialog13_menu().moved() != 0) {
    r3 = Call(kMenuSoundPlay, frame, 0x8227E418, {4});
    Jump(G::dialog13_pages(), 0, 1);
  }
  return r3;
}

uint32_t Dialog13Page1(uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_8227E448 Type12Dialog13::Page1");
  const uint32_t index = PostMessage(dispatcher, 33);
  PostMessage(dispatcher, 38);
  return index;
}

uint32_t Dialog13Step0(Stack stack, uint32_t started) {
  ITC_NATIVE_RUNNING("sub_8227E4F0 Type12Dialog13::Step0");
  const Stack frame = Push(stack, 128);
  const uint32_t movie = FindMovie(frame, kDialog13Movie);
  if (guest::LoadU32(started) == 0) {
    // The two items' labels by the reason (3: texts 0 and 1, 8 and above
    // 9 none, else 2 and 3).
    uint32_t reason = G::dialog13_reason();
    if (reason != 3 && reason != 8 && reason <= 9) {
      Call(kSetText, frame, 0x8227E560, {movie, 1, 3, 2});
      Call(kSetText, frame, 0x8227E574, {movie, 1, 4, 3});
    } else if (reason == 3) {
      Call(kSetText, frame, 0x8227E5BC, {movie, 1, 3, 0});
      Call(kSetText, frame, 0x8227E574, {movie, 1, 4, 1});
    }
    // The message's text by the reason (8 and above 9 none).
    reason = G::dialog13_reason();
    static constexpr uint32_t kTexts[10] = {45, 41, 42, 10, 54, 41, 42, 55, 0, 46};
    if (reason <= 9 && reason != 8) {
      Call(kSetText, frame, 0x8227E608, {movie, kNone, 0, kTexts[reason]});
    }
    Call(kPlayNamed, frame, 0x8227E624, {movie, 5, 0, 0, 0, 0});
    if (int32_t(G::dialog13_reason()) == 3) {
      const uint32_t save = uint32_t(Call(kSaveDataOf, frame, 0x8227E63C, {0}));
      // The save data's +0x1F870, probably whether a save exists: none puts
      // the cursor on the second item.
      if (guest::LoadU32(save + 0x1F870) == 0) {
        SetCursor(G::dialog13_menu(), 1);
      }
    }
    guest::StoreU32(started, 1);
  }
  return IsZero(Call(kRun, frame, 0x8227E674, {movie, 0}));
}

uint32_t Dialog13Step1(Stack stack, uint32_t started) {
  ITC_NATIVE_RUNNING("sub_8227E688 Type12Dialog13::Step1");
  const Stack frame = Push(stack, 128);
  const uint32_t movie = FindMovie(frame, kDialog13Movie);
  if (guest::LoadU32(started) == 0) {
    Call(kFinishNamed, frame, 0x8227E6CC, {movie, 1});
    Call(kFinishNamed, frame, 0x8227E6D8, {movie, 2});
    Call(kPlayNamed, frame, 0x8227E700, {movie, G::dialog13_menu().cursor() + 1, 0, 0, 0, 0});
    Call(kLoopNamed, frame, 0x8227E714, {movie, G::dialog13_menu().cursor() + 1, 0, 0, 0, 0});
    guest::StoreU32(started, 1);
  }
  Call(kRun, frame, 0x8227E728, {movie, 0});
  return 1;
}

uint32_t Dialog13Step2(Stack stack, uint32_t started) {
  ITC_NATIVE_RUNNING("sub_8227E738 Type12Dialog13::Step2");
  const Stack frame = Push(stack, 112);
  const uint32_t movie = FindMovie(frame, kDialog13Movie);
  if (guest::LoadU32(started) == 0) {
    Call(kPlayNamed, frame, 0x8227E794, {movie, 6, 0, 0, 0, 0});
    guest::StoreU32(started, 1);
  }
  return IsZero(Call(kRun, frame, 0x8227E7A8, {movie, 0}));
}

uint32_t Dialog13Closed(Stack stack, uint32_t machine) {
  ITC_NATIVE_RUNNING("sub_8227E7C8 Type12Dialog13::Closed");
  const Stack frame = Push(stack, 112);
  const uint32_t movie = FindMovie(frame, kDialog13Movie);
  if (schema::NetModeBlockAt125536(machine).unknown_9640() == 0) {
    return 0;
  }
  return Call(kIsNamedActive, frame, 0x8227E80C, {movie, 6}) == 0 ? 1 : 0;
}

uint64_t Dialog13Pages(Stack stack, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_8227E830 Type12Dialog13::Pages");
  const uint32_t page = G::dialog13_pages().page();
  if (page < 1) {
    return Dialog13Page0(stack, machine, dispatcher);
  }
  if (page != 1) {
    return machine;
  }
  return Dialog13Page1(dispatcher);
}

namespace {
uint32_t D13Step0(Stack f, uint32_t, uint32_t s) { return Dialog13Step0(f, s); }
uint32_t D13Step1(Stack f, uint32_t, uint32_t s) { return Dialog13Step1(f, s); }
uint32_t D13Step2(Stack f, uint32_t, uint32_t s) { return Dialog13Step2(f, s); }
}  // namespace

uint64_t Dialog13Update(Stack stack, uint32_t machine) {
  ITC_NATIVE_RUNNING("sub_8227E858 Type12Dialog13::Update");
  static constexpr StepFn kSteps[3] = {D13Step0, D13Step1, D13Step2};
  return DialogUpdate(stack, machine, kDialog13Movie, G::dialog13_pages_address(), 1, kSteps, 3);
}

uint64_t Dialog13Enter(Stack stack, uint32_t machine) {
  ITC_NATIVE_RUNNING("sub_8227E970 Type12Dialog13::Enter");
  const Stack frame = Push(stack, 96);
  NetMachine(machine).set_unknown_9640(0);
  const uint64_t r3 = Call(kMenuSoundPlay, frame, 0x8227E994, {5});
  const PageObject pages = G::dialog13_pages();
  const uint32_t page = pages.page();
  if (page != 0) {
    pages.set_previous_page(page);
  }
  pages.set_step(0);
  pages.set_next_page(0);
  pages.set_page(kNone);
  pages.set_queued_step(1);
  ResetMenu(G::dialog13_menu());
  // Reasons 0 to 2, 5 and 6 put the cursor on the second item.
  const int32_t reason = int32_t(G::dialog13_reason());
  if (reason >= 0 && (reason <= 2 || uint32_t(reason - 5) <= 1)) {
    SetCursor(G::dialog13_menu(), 1);
  }
  return r3;
}

// ---------------------------------------------------------------------------
// Dialog 12

uint64_t Dialog12Page3(Stack stack, uint32_t machine) {
  ITC_NATIVE_RUNNING("sub_8227ECF8 Type12Dialog12::Page3");
  const Stack frame = Push(stack, 96);
  if (NetMachine(machine).unknown_9640() == 0) {
    return machine;
  }
  const uint64_t r3 = Call(kMenuSoundPlay, frame, 0x8227ED18, {5});
  Jump(G::dialog12_pages(), 1, 1);
  return r3;
}

void Dialog12Open(uint32_t machine) {
  ITC_NATIVE_RUNNING("sub_8227EF18 Type12Dialog12::Open");
  DialogStart(machine, G::dialog12_pages());
}

uint64_t Dialog12OnMessage32(Stack stack) {
  ITC_NATIVE_RUNNING("sub_8227EF68 Type12Dialog12::OnMessage32");
  return DialogLeave(stack, kDialog12Movie, 0x8227EF94);
}

void Dialog12OnMessage42(uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_8227EFA8 Type12Dialog12::OnMessage42");
  if (NetMachine(machine).unknown_9640() != 0) {
    return;
  }
  PostMessage(dispatcher, 39);
  Jump(G::dialog12_pages(), 1, 1);
}

void Dialog12OnMessage37(uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_8227F0F8 Type12Dialog12::OnMessage37");
  PostMessage(dispatcher, 41);
  NetMachine(machine).set_unknown_9640(1);
}

uint64_t Dialog12Page0(Stack stack, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_8227F150 Type12Dialog12::Page0");
  const Stack frame = Push(stack, 128);
  const NetMachine m(machine);
  uint64_t r3 = Call(kMenuPressed, frame, 0x8227F174, {guest::LoadU32(G::dialog12_menu_address()), kAccept});
  bool pressed = int32_t(r3) != 0;
  if (!pressed) {
    r3 = Call(kMenuPressed, frame, 0x8227F18C, {guest::LoadU32(G::dialog12_menu_address()), kBack});
    pressed = int32_t(r3) != 0;
  }
  if (pressed) {
    r3 = Call(kMenuSoundPlay, frame, 0x8227F19C, {0});
    PostMessage(dispatcher, 39);
    m.set_unknown_9640(1);
  }
  if (int32_t(m.unknown_9640()) == 1) {
    r3 = Call(kMenuSoundPlay, frame, 0x8227F200, {5});
    Jump(G::dialog12_pages(), 1, 1);
  }
  return r3;
}

uint32_t Dialog12Page1(uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_8227F238 Type12Dialog12::Page1");
  const uint32_t index = PostMessage(dispatcher, 32);
  PostMessage(dispatcher, 38);
  return index;
}

uint32_t Dialog12Step0(Stack stack, uint32_t machine, uint32_t started) {
  ITC_NATIVE_RUNNING("sub_8227F2E0 Type12Dialog12::Step0");
  const Stack frame = Push(stack, 128);
  const uint32_t movie = FindMovie(frame, kDialog12Movie);
  if (guest::LoadU32(started) == 0) {
    // The message's text by the reason (above 14 none).
    static constexpr uint32_t kTexts[15] = {35, 38, 35, 40, 38, 43, 43, 44,
                                            57, 47, 56, 95, 53, 53, 91};
    const uint32_t reason = G::dialog12_reason();
    if (reason <= 14) {
      Call(kSetText, frame, 0x8227F3B8, {movie, kNone, 1, kTexts[reason]});
    }
    Call(kPlayNamed, frame, 0x8227F3D4, {movie, 2, 0, 0, 0, 0});
    NetMachine(machine).set_unknown_9644(0);
    guest::StoreU32(started, 1);
  }
  return IsZero(Call(kRun, frame, 0x8227F3F0, {movie, 0}));
}

uint32_t Dialog12Step1(Stack stack, uint32_t machine, uint32_t started) {
  ITC_NATIVE_RUNNING("sub_8227F400 Type12Dialog12::Step1");
  const Stack frame = Push(stack, 128);
  const uint32_t movie = FindMovie(frame, kDialog12Movie);
  if (guest::LoadU32(started) == 0) {
    Call(kPlayNamed, frame, 0x8227F458, {movie, 3, 0, 0, 0, 0});
    NetMachine(machine).set_unknown_9644(1);
    guest::StoreU32(started, 1);
  }
  return IsZero(Call(kRun, frame, 0x8227F470, {movie, 0}));
}

uint32_t Dialog12Closed(Stack stack, uint32_t machine) {
  ITC_NATIVE_RUNNING("sub_8227F480 Type12Dialog12::Closed");
  const Stack frame = Push(stack, 112);
  const uint32_t movie = FindMovie(frame, kDialog12Movie);
  if (schema::NetModeBlockAt115888(machine).unknown_9644() == 0) {
    return 0;
  }
  return Call(kIsNamedActive, frame, 0x8227F4C4, {movie, 3}) == 0 ? 1 : 0;
}

uint64_t Dialog12Pages(Stack stack, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_8227F4E8 Type12Dialog12::Pages");
  const uint32_t page = G::dialog12_pages().page();
  if (page < 1) {
    return Dialog12Page0(stack, machine, dispatcher);
  }
  if (page == 1) {
    return Dialog12Page1(dispatcher);
  }
  if (page == 3) {
    return Dialog12Page3(stack, machine);
  }
  return machine;
}

uint64_t Dialog12Update(Stack stack, uint32_t machine) {
  ITC_NATIVE_RUNNING("sub_8227F518 Type12Dialog12::Update");
  static constexpr StepFn kSteps[2] = {Dialog12Step0, Dialog12Step1};
  return DialogUpdate(stack, machine, kDialog12Movie, G::dialog12_pages_address(), 1, kSteps, 2);
}

uint64_t Dialog12Enter(Stack stack, uint32_t machine) {
  ITC_NATIVE_RUNNING("sub_8227F618 Type12Dialog12::Enter");
  const Stack frame = Push(stack, 96);
  const NetMachine m(machine);
  m.set_unknown_9640(0);
  m.set_unknown_9644(0);
  const uint64_t r3 = Call(kMenuSoundPlay, frame, 0x8227F640, {5});
  // Reasons 7, 9 and 13 open on page 3, the others on page 0.
  const int32_t reason = int32_t(G::dialog12_reason());
  const PageObject pages = G::dialog12_pages();
  const uint32_t next = (reason == 7 || reason == 9 || reason == 13) ? 3 : 0;
  KeepPage(pages, next);
  pages.set_next_page(next);
  pages.set_page(kNone);
  pages.set_queued_step(kNone);
  pages.set_step(0);
  return r3;
}

// ---------------------------------------------------------------------------
// The time attack's course pick (NetTaCourse, machine 5, movie 37)

namespace {

constexpr uint32_t kTaCourseMovie = 37;
constexpr uint32_t kFindNode = 0x8211A578;
constexpr uint32_t kChild = 0x8259D658;
constexpr uint32_t kHideNode = 0x8211AC48;
constexpr uint32_t kShowNode = 0x8211AC00;
constexpr uint32_t kLoopLast = 0x8211DDE8;
constexpr uint32_t kScrollText = 0x8211C570;
constexpr uint32_t kResetTextScroll = 0x8211C5F8;
constexpr uint32_t kResetPose = 0x8211ABA8;
constexpr uint32_t kSetNodeTexture = 0x8211A708;
constexpr uint32_t kSetNodeText = 0x8211C7E8;
constexpr uint32_t kMoviesDelete = 0x8211E258;
constexpr uint32_t kScreenFadeIn = 0x8209D038;
constexpr uint32_t kScreenFadeOut = 0x8209D0C8;
constexpr uint32_t kDebugPrint = 0x82106540;  // the empty debug print
constexpr uint32_t kSessionCheck = 0x82293460;  // CheckSystemRequest (race-loading.md)
// The course names' string ids (8 words, "ALL RIGHT" to "C1 INSIDE"'s), and
// the six rows' from +0 on.
constexpr uint32_t kCourseNames = 0x82637BCC;
constexpr uint32_t kCourseNamesForPrint = 0x82637BEC;
// The input objects by controller (8 bytes each: +0 the object, +4 a flag,
// 1 none) and the players' controllers.
constexpr uint32_t kInputs = 0x826BAB80;
constexpr uint32_t kPlayerControllers = 0x826BABA4;

// The course pick's data ([0x828161BC]): +0 shown once, +4 cleared with it,
// +8 the leaderboard kind (0 or 1, a toggle), +12 a 3-choice setting
// (0 to 2), +16 the course picked, +20 a flag copied to the save data's
// +0x1F870, +24 a flag (the race starts), +28 the rows' scroll (0 to 2),
// +32 and +36 the scroll animation's now and before, +40 and +44 the page
// and step to go back to (-1 none). Names probable.
uint32_t TaData() { return guest::LoadU32(G::ta_course_data_address()); }
uint32_t TaWord(uint32_t offset) { return guest::LoadU32(TaData() + offset); }
void SetTaWord(uint32_t offset, uint32_t value) { guest::StoreU32(TaData() + offset, value); }

uint32_t TaMenuAddress() { return guest::LoadU32(G::ta_course_menu_address()); }

// The course pick's jump to page `next` through step `step`.
void TaJump(uint32_t next, uint32_t step) {
  const PageObject pages = G::ta_course_pages();
  KeepPage(pages, next);
  pages.set_step(step);
  pages.set_queued_step(kNone);
  pages.set_next_page(next);
  pages.set_page(kNone);
}

}  // namespace

void TaCourseSetLeaderboardView(uint32_t course, uint32_t kind) {
  ITC_NATIVE_RUNNING("sub_8227F9D8 NetTaCourse::SetLeaderboardView");
  // The session's +188 (its leaderboard view, probably) by the course and
  // the kind (nonzero: the first of each pair).
  static constexpr uint32_t kViews[8][2] = {{8, 1},  {9, 2},  {10, 16}, {11, 3},
                                            {12, 4}, {13, 5}, {15, 7},  {14, 6}};
  if (course > 7) {
    return;
  }
  const uint32_t session = guest::LoadU32(G::session_address());
  guest::StoreU32(schema::Session(session).view_id_address(), kViews[course][int32_t(kind) != 0 ? 1 : 0]);
}

uint32_t TaCourseOnMessage39(Stack stack) {
  ITC_NATIVE_RUNNING("sub_8227FB08 NetTaCourse::OnMessage39");
  const Stack frame = Push(stack, 96);
  SetTaWord(20, 1);
  SetTaWord(40, 3);
  SetTaWord(44, 3);
  SetTaWord(24, 1);
  const uint32_t save = uint32_t(Call(kSaveDataOf, frame, 0x8227FB4C, {0}));
  guest::StoreU32(save + 0x1F870, TaWord(20));
  return save;
}

uint32_t TaCourseOnMessage40(Stack stack) {
  ITC_NATIVE_RUNNING("sub_8227FB78 NetTaCourse::OnMessage40");
  const Stack frame = Push(stack, 96);
  SetTaWord(20, 0);
  SetTaWord(40, 3);
  SetTaWord(44, 3);
  SetTaWord(24, 1);
  const uint32_t save = uint32_t(Call(kSaveDataOf, frame, 0x8227FBC0, {0}));
  guest::StoreU32(save + 0x1F870, TaWord(20));
  return save;
}

void TaCourseOnMessage41() {
  ITC_NATIVE_RUNNING("sub_8227FBE8 NetTaCourse::OnMessage41");
  SetTaWord(40, 0);
  SetTaWord(44, kNone);
}

void TaCourseOnMessage38() {
  ITC_NATIVE_RUNNING("sub_8227FC08 NetTaCourse::OnMessage38");
  const uint32_t back_page = TaWord(40);
  const PageObject pages = G::ta_course_pages();
  const uint32_t page = pages.page();
  const uint32_t back_step = TaWord(44);
  if (back_page != page) {
    pages.set_previous_page(page);
  }
  pages.set_queued_step(kNone);
  if (int32_t(back_step) == -1) {
    pages.set_page(back_page);
    pages.set_step(kNone);
  } else {
    pages.set_step(back_step);
    pages.set_next_page(back_page);
    pages.set_page(kNone);
  }
  SetTaWord(40, kNone);
  SetTaWord(44, kNone);
}

int32_t TaCourseHorizontal(Stack stack, uint32_t menu) {
  ITC_NATIVE_RUNNING("sub_8227FC80 NetTaCourse::Horizontal");
  const Stack frame = Push(stack, 112);
  // The menu's player's controller's input object: its slot 10 (+40)
  // answers whether a button is held (161 left, 162 right; probably).
  const uint32_t player = FrontEndMenu(menu).player();
  const uint32_t controller = guest::LoadU32(kPlayerControllers + player * 4);
  const uint32_t input = kInputs + controller * 8;
  auto held = [&](uint32_t button, uint32_t lr) {
    const uint32_t object = guest::LoadU32(input);
    const uint32_t slot = guest::LoadU32(lifted::VtableWord(object) + 40);
    return (Call(slot, frame, lr, {object, button}) & 0xFF) != 0;
  };
  if (int32_t(guest::LoadU32(input + 4)) != 1 && held(161, 0x8227FCE0)) {
    return -1;
  }
  if (int32_t(guest::LoadU32(input + 4)) != 1 && held(162, 0x8227FD14)) {
    return 1;
  }
  return 0;
}

void TaCourseOpen(uint32_t machine) {
  ITC_NATIVE_RUNNING("sub_8227FFC8 NetTaCourse::Open");
  const NetMachine m(machine);
  if (m.loaded() == 0) {
    m.set_state(1);
    return;
  }
  // Shown before: back on step 4; else step 0.
  const bool shown = int32_t(TaWord(0)) != 0;
  const PageObject pages = G::ta_course_pages();
  KeepPage(pages, 0);
  pages.set_step(shown ? 4 : 0);
  pages.set_queued_step(1);
  pages.set_next_page(0);
  pages.set_page(kNone);
  m.set_state(4);
}

uint64_t TaCourseOnMessage25(Stack stack, uint32_t machine) {
  ITC_NATIVE_RUNNING("sub_82280058 NetTaCourse::OnMessage25");
  const Stack frame = Push(stack, 112);
  const uint32_t movie = FindMovie(frame, kTaCourseMovie);
  uint64_t r3 = Call(kFinishAll, frame, 0x8228008C, {movie});
  const NetMachine m(machine);
  if (m.delete_movie() != 0) {
    r3 = Call(kMoviesDelete, frame, 0x822800A0, {kTaCourseMovie});
    m.set_loaded(0);
  }
  return r3;
}

uint64_t TaCourseLeave(Stack stack, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_822800C0 NetTaCourse::Leave");
  const Stack frame = Push(stack, 112);
  (void)frame;
  const NetMachine m(machine);
  if (TaWord(24) == 0) {
    // Back out: the session's +160 set, message 9, state 9.
    const uint32_t session = guest::LoadU32(G::session_address());
    guest::StoreU32(schema::Session(session).unknown_160_address(), 1);
    PostMessage(dispatcher, 9);
    m.set_state(9);
    return machine;
  }
  // The race: the time attack's setting, flag and kind, the leaderboard
  // view, the route (the course) and the course picked; state 11.
  G::set_ta_kind(TaWord(12));
  G::set_ta_car_word(TaWord(20));
  G::set_ta_has_kind(TaWord(8));
  const uint32_t kind = TaWord(8);
  const uint32_t course = FrontEndMenu(TaMenuAddress()).cursor();
  TaCourseSetLeaderboardView(course, kind);
  const uint32_t menu = TaMenuAddress();
  const uint32_t picked = FrontEndMenu(menu).cursor();
  if (picked <= 7) {
    G::set_ta_route(picked);
  }
  SetTaWord(16, FrontEndMenu(menu).cursor());
  m.set_state(11);
  return course;
}

uint64_t TaCoursePage0(Stack stack, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_822802C8 NetTaCourse::Page0");
  const Stack frame = Push(stack, 144);
  uint64_t r3 = Call(kMenuStep, frame, 0x822802E4, {TaMenuAddress()});
  r3 = Call(kMenuPressed, frame, 0x822802F0, {TaMenuAddress(), kAccept});
  if (int32_t(r3) != 0) {
    // Accept: dialog 13 with reason 3, page 2, message 19.
    r3 = Call(kMenuSoundPlay, frame, 0x82280310, {0});
    G::set_dialog13_reason(3);
    const PageObject pages = G::ta_course_pages();
    KeepPage(pages, 2);
    pages.set_page(2);
    pages.set_step(kNone);
    pages.set_queued_step(kNone);
    PostMessage(dispatcher, 19);
  } else {
    r3 = Call(kMenuPressed, frame, 0x82280398, {TaMenuAddress(), kBack});
    if (int32_t(r3) != 0) {
      r3 = Call(kMenuSoundPlay, frame, 0x822803A8, {2});
      TaJump(3, 3);
    }
  }
  uint32_t menu = TaMenuAddress();
  r3 = menu;
  if (FrontEndMenu(menu).moved() != 0) {
    r3 = Call(kMenuSoundPlay, frame, 0x822803E8, {4});
    TaJump(0, 2);
    menu = TaMenuAddress();
    r3 = menu;
  }
  if (FrontEndMenu(menu).side() != 0) {
    // The side buttons: the leaderboard kind toggled, step 5.
    r3 = Call(kMenuSoundPlay, frame, 0x82280428, {4});
    SetTaWord(8, IsZero(TaWord(8)));
    TaJump(0, 5);
    menu = TaMenuAddress();
    r3 = menu;
  }
  r3 = uint64_t(int64_t(TaCourseHorizontal(frame, menu)));
  if (int32_t(r3) != 0) {
    // Left or right: the 3-choice setting stepped (wrapping), step 6.
    r3 = Call(kMenuSoundPlay, frame, 0x8228047C, {4});
    r3 = uint64_t(int64_t(TaCourseHorizontal(frame, TaMenuAddress())));
    uint32_t value = TaWord(12) + uint32_t(r3);
    if (int32_t(value) < 0) {
      value = 2;
    } else {
      r3 = uint64_t(int64_t(TaCourseHorizontal(frame, TaMenuAddress())));
      value = TaWord(12) + uint32_t(r3);
      if (int32_t(value) > 2) {
        value = 0;
      } else {
        r3 = uint64_t(int64_t(TaCourseHorizontal(frame, TaMenuAddress())));
        value = TaWord(12) + uint32_t(r3);
      }
    }
    SetTaWord(12, value);
    TaJump(0, 6);
  }
  return r3;
}

void TaCoursePage3(uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_82280518 NetTaCourse::Page3");
  PostMessage(dispatcher, 25);
}

uint32_t TaCourseFadeOutStep(Stack stack, uint32_t started) {
  ITC_NATIVE_RUNNING("sub_82280568 NetTaCourse::FadeOutStep");
  const Stack frame = Push(stack, 112);
  const uint32_t movie = FindMovie(frame, kTaCourseMovie);
  if (guest::LoadU32(started) == 0) {
    Call(kScreenFadeOut, frame, 0x822805C4, {G::fades_out(), 0, 0, 0, 0});
    guest::StoreU32(started, 1);
  }
  Call(kRun, frame, 0x822805D8, {movie, 0});
  // Done once both fades are done.
  return (G::fade_count0() | G::fade_count1()) == 0 ? 1 : 0;
}

uint32_t TaCourseCursorStep(Stack stack, uint32_t started) {
  ITC_NATIVE_RUNNING("sub_82280618 NetTaCourse::CursorStep");
  const Stack frame = Push(stack, 112);
  const uint32_t movie = FindMovie(frame, kTaCourseMovie);
  if (guest::LoadU32(started) == 0) {
    const uint32_t cursor = FrontEndMenu(TaMenuAddress()).cursor();
    Call(kPlayNamed, frame, 0x82280680, {movie, cursor + 12, 0, 0, 0, 0});
    Call(kLoopLast, frame, 0x82280688, {movie});
    guest::StoreU32(started, 1);
  }
  Call(kRun, frame, 0x8228069C, {movie, 0});
  return 1;
}

uint64_t TaCourseShowKind(Stack stack) {
  ITC_NATIVE_RUNNING("sub_822806B8 NetTaCourse::ShowKind");
  const Stack frame = Push(stack, 128);
  const uint32_t movie = FindMovie(frame, kTaCourseMovie);
  const uint32_t first = uint32_t(Call(kFindNode, frame, 0x822806F0, {movie, 7, 8}));
  const uint32_t second = uint32_t(Call(kFindNode, frame, 0x82280704, {movie, 7, 9}));
  uint32_t first_shown, second_shown;
  if (TaWord(8) != 0) {
    Call(kFinishNamed, frame, 0x82280728, {movie, 9});
    Call(kPlayNamed, frame, 0x82280744, {movie, 8, 0, 0, 0, 0});
    first_shown = 0;
    second_shown = 1;
  } else {
    Call(kFinishNamed, frame, 0x82280758, {movie, 8});
    Call(kPlayNamed, frame, 0x82280774, {movie, 9, 0, 0, 0, 0});
    first_shown = 1;
    second_shown = 0;
  }
  guest::StoreU32(first + 108, first_shown);  // the node's +108 (probably its frame or shown flag)
  guest::StoreU32(second + 108, second_shown);
  return Call(kLoopLast, frame, 0x8228078C, {movie});
}

uint32_t TaCourseShowSetting(Stack stack) {
  ITC_NATIVE_RUNNING("sub_82280798 NetTaCourse::ShowSetting");
  const Stack frame = Push(stack, 112);
  const uint32_t movie = FindMovie(frame, kTaCourseMovie);
  const uint32_t a = uint32_t(Call(kFindNode, frame, 0x822807D8, {movie, 15, 3}));
  guest::StoreU32(a + 108, TaWord(12));  // the node's +108: the setting's frame (probably)
  const uint32_t b = uint32_t(Call(kFindNode, frame, 0x822807FC, {movie, 15, 4}));
  guest::StoreU32(b + 80, 0);  // the node's +80: hidden
  const uint32_t c = uint32_t(Call(kFindNode, frame, 0x82280818, {movie, kNone, 19}));
  guest::StoreU32(c + 108, TaWord(12));
  return c;
}

uint64_t TaCourseShowCourse(Stack stack) {
  ITC_NATIVE_RUNNING("sub_82280840 NetTaCourse::ShowCourse");
  const Stack frame = Push(stack, 272);
  const uint32_t movie = FindMovie(frame, kTaCourseMovie);
  Call(kFinishNamed, frame, 0x82280880, {movie, FrontEndMenu(TaMenuAddress()).previous() + 79});
  Call(kPlayNamed, frame, 0x822808A4, {movie, FrontEndMenu(TaMenuAddress()).cursor() + 79, 0, 0, 0, 0});
  Call(kLoopLast, frame, 0x822808AC, {movie});
  // The map's 27 sections (node 9, 1 to 27) and their labels (node 10,
  // 6 on) hidden.
  for (uint32_t section = 1; section <= 27; ++section) {
    const uint32_t node = uint32_t(Call(kFindNode, frame, 0x82280964, {movie, 9, section}));
    static constexpr uint32_t kChildLr[4] = {0x82280970, 0x82280984, 0x82280998, 0x822809AC};
    for (uint32_t child = 6; child <= 9; ++child) {
      const uint32_t c = uint32_t(Call(kChild, frame, kChildLr[child - 6], {node, child}));
      guest::StoreU32(c + 80, 0);  // the node's +80 (0: hidden, probably)
    }
    Call(kHideNode, frame, 0x822809C4, {movie, 9, section});
    const uint32_t label = uint32_t(Call(kFindNode, frame, 0x822809D4, {movie, 10, section + 5}));
    guest::StoreU32(label + 80, 0);
  }
  // The course's section (and a second for courses 4 and 5) shown, with
  // its child by the course (the original's frame tables; the cursor is the
  // menu's, 0 to 7).
  static constexpr uint32_t kSection[8] = {0, 0, 2, 2, 5, 6, 3, 4};
  static constexpr uint32_t kSecond[8] = {kNone, kNone, kNone, kNone, 25, 26, kNone, kNone};
  static constexpr uint32_t kChildPick[8] = {2, 3, 2, 3, 2, 0, 3, 2};
  static constexpr uint32_t kChildOf[4] = {6, 7, 8, 9};
  uint32_t cursor = FrontEndMenu(TaMenuAddress()).cursor();
  const uint32_t node = uint32_t(Call(kFindNode, frame, 0x82280A08, {movie, 9, kSection[cursor] + 1}));
  cursor = FrontEndMenu(TaMenuAddress()).cursor();
  const uint32_t child = uint32_t(Call(kChild, frame, 0x82280A2C, {node, kChildOf[kChildPick[cursor]]}));
  guest::StoreU32(child + 80, 1);
  cursor = FrontEndMenu(TaMenuAddress()).cursor();
  uint64_t r3 = Call(kShowNode, frame, 0x82280A5C, {movie, 9, kSection[cursor] + 1});
  cursor = FrontEndMenu(TaMenuAddress()).cursor();
  r3 = Call(kShowNode, frame, 0x82280A80, {movie, 10, kSection[cursor] + 6});
  cursor = FrontEndMenu(TaMenuAddress()).cursor();
  const uint32_t second = kSecond[cursor];
  if (int32_t(second) != -1) {
    r3 = Call(kShowNode, frame, 0x82280AAC, {movie, 9, second + 1});
    cursor = FrontEndMenu(TaMenuAddress()).cursor();
    r3 = Call(kShowNode, frame, 0x82280AD0, {movie, 10, kSecond[cursor] + 6});
  }
  return r3;
}

uint32_t TaCourseSetScrollBar(Stack stack, uint32_t value) {
  ITC_NATIVE_RUNNING("sub_82280AD8 NetTaCourse::SetScrollBar");
  const Stack frame = Push(stack, 112);
  const uint32_t movie = FindMovie(frame, kTaCourseMovie);
  lifted::ScalarFloatMode();
  const float position = float(double(int64_t(uint64_t(value))));
  const uint32_t node = uint32_t(Call(kFindNode, frame, 0x82280B2C, {movie, 8, 0}));
  lifted::ScalarFloatMode();
  guest::StoreU32(node + 16, std::bit_cast<uint32_t>(position));  // the node's +16 (a float: its position, probably)
  return node;
}

uint64_t TaCourseSetHelp(Stack stack, uint32_t text) {
  ITC_NATIVE_RUNNING("sub_82280B48 NetTaCourse::SetHelp");
  const Stack frame = Push(stack, 112);
  const uint32_t movie = FindMovie(frame, kTaCourseMovie);
  Call(kSetText, frame, 0x82280B8C, {movie, 2, 0, text});
  Call(kResetTextScroll, frame, 0x82280B9C, {movie, 2, 0, text});
  return Call(kScrollText, frame, 0x82280BB0, {movie, 2, 0, 1});
}

uint32_t TaCourseShowArrows(Stack stack, uint32_t scroll) {
  ITC_NATIVE_RUNNING("sub_82280BC8 NetTaCourse::ShowArrows");
  const Stack frame = Push(stack, 112);
  const uint32_t movie = FindMovie(frame, kTaCourseMovie);
  // The scroll arrows (nodes 17 and 18): the first hidden at the top, the
  // second at the bottom (2).
  if (int32_t(scroll) == 0) {
    Call(kHideNode, frame, 0x82280C14, {movie, kNone, 17});
  } else if (int32_t(scroll) == 2) {
    Call(kShowNode, frame, 0x82280C24, {movie, kNone, 17});
    return uint32_t(Call(kHideNode, frame, 0x82280C34, {movie, kNone, 18}));
  } else {
    Call(kShowNode, frame, 0x82280C3C, {movie, kNone, 17});
  }
  return uint32_t(Call(kShowNode, frame, 0x82280C4C, {movie, kNone, 18}));
}

uint64_t TaCoursePages(Stack stack, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_82280C68 NetTaCourse::Pages");
  const Stack frame = Push(stack, 112);
  // The pages' handlers in the original's frame (+80): Page0, the empty
  // print twice, Page3; called by address with (dispatcher, machine).
  static constexpr uint32_t kPages[4] = {0x822802C8, kDebugPrint, kDebugPrint, 0x82280518};
  for (uint32_t i = 0; i < 4; ++i) {
    guest::StoreU32(frame.sp + 80 + 4 * i, kPages[i]);
  }
  const uint32_t page = G::ta_course_pages().page();
  uint64_t r3 = dispatcher;
  uint32_t r4 = dispatcher;
  if (int32_t(page) != -1) {
    const uint32_t handler = guest::LoadU32(frame.sp + 80 + page * 4);
    r4 = machine;
    r3 = Call(handler, frame, 0x82280CD8, {dispatcher, machine});
  }
  return Call(kSessionCheck, frame, 0x82280CDC, {r3, r4});
}

uint64_t TaCourseSetUp(Stack stack) {
  ITC_NATIVE_RUNNING("sub_82280CF0 NetTaCourse::SetUp");
  const Stack frame = Push(stack, 176);
  const uint32_t movie = FindMovie(frame, kTaCourseMovie);
  Call(kResetPose, frame, 0x82280D24, {movie});
  Call(kFinishAll, frame, 0x82280D2C, {movie});
  // The data reset (the original builds it in its frame first).
  const uint32_t data = TaData();
  guest::StoreU32(data + 0, 0);
  guest::StoreU32(data + 4, 0);
  guest::StoreU32(data + 16, 0);
  guest::StoreU32(data + 28, 0);
  guest::StoreU32(data + 32, 0);
  guest::StoreU32(data + 40, kNone);
  guest::StoreU32(data + 8, 0);
  guest::StoreU32(data + 44, kNone);
  guest::StoreU32(data + 20, 1);
  guest::StoreU32(data + 24, 0);
  guest::StoreU32(data + 12, 0);
  const PageObject pages = G::ta_course_pages();
  pages.set_next_page(0);
  pages.set_page(0);
  pages.set_previous_page(0);
  pages.set_unknown_20(kNone);
  pages.set_step(kNone);
  pages.set_step_started(0);
  const FrontEndMenu menu = G::ta_course_menu();
  ResetMenu(menu);
  menu.set_last_item(7);
  // The six rows' course names.
  for (uint32_t row = 0; row < 6; ++row) {
    Call(kSetText, frame, 0x82280E44, {movie, 8, row + 5, guest::LoadU32(kCourseNames + row * 4)});
  }
  Call(kSetText, frame, 0x82280E68, {movie, 10, 55, 402});
  Call(kSetText, frame, 0x82280E7C, {movie, 10, 56, 401});
  Call(kSetText, frame, 0x82280E90, {movie, 10, 57, 407});
  Call(kSetText, frame, 0x82280EA4, {movie, 10, 58, 408});
  for (uint32_t section = 1; section <= 27; ++section) {
    const uint32_t node = uint32_t(Call(kFindNode, frame, 0x82280EBC, {movie, 9, section}));
    static constexpr uint32_t kChildLr[4] = {0x82280EC8, 0x82280EDC, 0x82280EF0, 0x82280F04};
    for (uint32_t child = 6; child <= 9; ++child) {
      const uint32_t c = uint32_t(Call(kChild, frame, kChildLr[child - 6], {node, child}));
      guest::StoreU32(schema::UiMovieNode(c).visible_address(), 0);
    }
    Call(kHideNode, frame, 0x82280F1C, {movie, 9, section});
    Call(kHideNode, frame, 0x82280F2C, {movie, 10, section + 5});
  }
  Call(kSetNodeTexture, frame, 0x82280F4C, {movie, 1, 4, 0});
  Call(kSetNodeTexture, frame, 0x82280F60, {movie, 1, 7, 0});
  Call(kSetNodeTexture, frame, 0x82280F74, {movie, 1, 6, 1});
  Call(kSetNodeTexture, frame, 0x82280F88, {movie, 1, 5, 1});
  Call(kHideNode, frame, 0x82280F98, {movie, 1, 2});
  Call(kHideNode, frame, 0x82280FA8, {movie, 1, 10});
  const uint32_t a = uint32_t(Call(kFindNode, frame, 0x82280FB8, {movie, 7, 10}));
  const uint32_t b = uint32_t(Call(kFindNode, frame, 0x82280FCC, {movie, 7, 11}));
  const uint32_t c = uint32_t(Call(kFindNode, frame, 0x82280FE0, {movie, 7, 0}));
  Call(kSetNodeText, frame, 0x82280FF4, {movie, a, 0});
  Call(kSetNodeText, frame, 0x82281004, {movie, b, 1});
  Call(kSetNodeText, frame, 0x82281014, {movie, c, 322});
  const uint32_t d = uint32_t(Call(kFindNode, frame, 0x82281024, {movie, 7, 8}));
  const uint32_t e = uint32_t(Call(kFindNode, frame, 0x82281038, {movie, 7, 9}));
  schema::UiMovie(d).store_at(108, 4, 1);
  schema::UiMovie(e).store_at(108, 4, 1);
  const uint64_t r3 = TaCourseSetHelp(frame, 549);
  SetTaWord(0, 1);
  SetTaWord(4, 0);
  return r3;
}

uint32_t TaCourseIntro(Stack stack, uint32_t started) {
  ITC_NATIVE_RUNNING("sub_82281068 NetTaCourse::Intro");
  const Stack frame = Push(stack, 112);
  const uint32_t movie = FindMovie(frame, kTaCourseMovie);
  if (guest::LoadU32(started) == 0) {
    Call(kPlayNamed, frame, 0x822810C4, {movie, 109, 0, 0, 0, 0});
    Call(kPlayNamed, frame, 0x822810E0, {movie, 0, 0, 0, 0, 0});
    Call(kLoopLast, frame, 0x822810E8, {movie});
    Call(kPlayNamed, frame, 0x82281104, {movie, 101, 0, 0, 0, 0});
    Call(kLoopLast, frame, 0x8228110C, {movie});
    Call(kPlayNamed, frame, 0x82281128, {movie, 102, 0, 0, 0, 0});
    Call(kLoopLast, frame, 0x82281130, {movie});
    Call(kPlayNamed, frame, 0x8228114C, {movie, 103, 0, 0, 0, 0});
    Call(kLoopLast, frame, 0x82281154, {movie});
    TaCourseShowSetting(frame);
    TaCourseShowArrows(frame, TaWord(28));
    Call(kScreenFadeIn, frame, 0x82281184, {G::fades_passes(), 0, 0, 0, 0});
    guest::StoreU32(started, 1);
  }
  const bool fades_done = (G::fade_count0() | G::fade_count1()) == 0;
  const uint64_t running = Call(kRun, frame, 0x822811B4, {movie, 0});
  if (uint32_t(running) != 0 || !fades_done) {
    return 0;
  }
  static constexpr struct {
    uint32_t named, play_lr, loop_lr;
  } kLoops[6] = {{100, 0x822811E4, 0x822811EC}, {107, 0x82281208, 0x82281210},
                 {108, 0x8228122C, 0x82281234}, {79, 0x82281250, 0x82281258},
                 {75, 0x82281274, 0x8228127C},  {7, 0x82281298, 0x822812A0}};
  for (const auto& loop : kLoops) {
    Call(kPlayNamed, frame, loop.play_lr, {movie, loop.named, 0, 0, 0, 0});
    Call(kLoopLast, frame, loop.loop_lr, {movie});
  }
  Call(kShowNode, frame, 0x822812B0, {movie, 9, 1});
  TaCourseShowCourse(frame);
  TaCourseShowKind(frame);
  return 1;
}

uint32_t TaCourseKindStep(Stack stack, uint32_t started) {
  ITC_NATIVE_RUNNING("sub_822812E0 NetTaCourse::KindStep");
  const Stack frame = Push(stack, 112);
  const uint32_t movie = FindMovie(frame, kTaCourseMovie);
  if (guest::LoadU32(started) == 0) {
    TaCourseShowKind(frame);
    guest::StoreU32(started, 1);
  }
  Call(kRun, frame, 0x82281338, {movie, 0});
  return 1;
}

uint32_t TaCourseSettingStep(Stack stack, uint32_t started) {
  ITC_NATIVE_RUNNING("sub_82281358 NetTaCourse::SettingStep");
  const Stack frame = Push(stack, 112);
  const uint32_t movie = FindMovie(frame, kTaCourseMovie);
  if (guest::LoadU32(started) == 0) {
    TaCourseShowSetting(frame);
    guest::StoreU32(started, 1);
  }
  Call(kRun, frame, 0x822813B0, {movie, 0});
  return 1;
}

uint32_t TaCourseScrollStep(Stack stack, uint32_t started) {
  ITC_NATIVE_RUNNING("sub_822813D0 NetTaCourse::ScrollStep");
  const Stack frame = Push(stack, 144);
  const uint32_t data = TaData();
  const uint32_t movie = FindMovie(frame, kTaCourseMovie);
  if (guest::LoadU32(started) == 0) {
    Call(kFinishNamed, frame, 0x8228141C, {movie, 34});
    Call(kFinishNamed, frame, 0x82281428, {movie, 23});
    Call(kFinishNamed, frame, 0x82281434, {movie, 35});
    Call(kFinishNamed, frame, 0x82281440, {movie, 22});
    guest::StoreU32(data + 36, guest::LoadU32(data + 32));
    const uint32_t menu_address = TaMenuAddress();
    const FrontEndMenu menu(menu_address);
    const int32_t previous = int32_t(menu.previous());
    // The six rows show courses scroll .. scroll + 5 (scroll 0 to 2); the
    // scroll animation's frame at +32 (0 to 5).
    if (previous == 0 && int32_t(menu.cursor()) == 7) {
      // Wrapped from the first to the last: the bottom.
      guest::StoreU32(data + 28, 2);
      guest::StoreU32(data + 32, 5);
      guest::StoreU32(data + 36, 0);
      TaCourseSetScrollBar(frame, 200);
    } else if (previous == 7 && int32_t(menu.cursor()) == 0) {
      // Wrapped from the last to the first: the top.
      guest::StoreU32(data + 28, 0);
      guest::StoreU32(data + 32, 0);
      guest::StoreU32(data + 36, 5);
      TaCourseSetScrollBar(frame, 0);
    } else {
      const int32_t moved = int32_t(menu.moved());
      bool play = true;
      uint32_t named = 0;
      if (moved == -1) {
        const int32_t scroll = int32_t(guest::LoadU32(data + 28));
        if (scroll == 2 && previous == 2 && int32_t(menu.cursor()) == 1) {
          named = 34;
          guest::StoreU32(data + 28, 1);
        } else if (scroll == 1 && previous == 1 && int32_t(menu.cursor()) == 0) {
          named = 34;
          guest::StoreU32(data + 28, 0);
        } else {
          named = 22;
          guest::StoreU32(data + 32, guest::LoadU32(data + 32) - 1);
        }
      } else if (moved == 1) {
        const int32_t scroll = int32_t(guest::LoadU32(data + 28));
        if (scroll == 0 && int32_t(menu.cursor()) == 6 && previous == 5) {
          named = 35;
          guest::StoreU32(data + 28, 1);
        } else if (scroll == 1 && int32_t(menu.cursor()) == 7 && previous == 6) {
          named = 35;
          guest::StoreU32(data + 28, 2);
        } else {
          named = 23;
          guest::StoreU32(data + 32, guest::LoadU32(data + 32) + 1);
        }
      } else {
        play = false;
      }
      if (play) {
        Call(kPlayNamed, frame, 0x822815B0, {movie, named, 0, 0, 0, 0});
      }
    }
    TaCourseShowCourse(frame);
    for (uint32_t row = 0; row < 6; ++row) {
      const uint32_t name = guest::LoadU32(kCourseNames + (guest::LoadU32(data + 28) + row) * 4);
      Call(kSetText, frame, 0x822815DC, {movie, 8, row + 5, name});
    }
    Call(kFinishNamed, frame, 0x822815F8, {movie, guest::LoadU32(data + 36) + 12});
    Call(kPlayNamed, frame, 0x82281618, {movie, guest::LoadU32(data + 32) + 12, 0, 0, 0, 0});
    Call(kLoopLast, frame, 0x82281620, {movie});
    TaCourseShowArrows(frame, guest::LoadU32(data + 28));
    guest::StoreU32(started, 1);
  }
  Call(kRun, frame, 0x82281638, {movie, 0});
  return 1;
}

uint64_t TaCourseUpdate(Stack stack) {
  ITC_NATIVE_RUNNING("sub_82281648 NetTaCourse::Update");
  const Stack frame = Push(stack, 176);
  // The debug prints (the empty sub_82106540): the title, the 8 course
  // names, the cursor.
  Call(kDebugPrint, frame, 0x8228166C, {100, 30, 0, 0x82011A20});
  uint32_t y = 50;
  for (uint32_t i = 0; i < 8; ++i) {
    Call(kDebugPrint, frame, 0x8228169C, {150, y, 0, 0x8200A040, guest::LoadU32(kCourseNamesForPrint + i * 4)});
    y += 15;
  }
  Call(kDebugPrint, frame, 0x822816D8, {135, FrontEndMenu(TaMenuAddress()).cursor() * 15 + 50, 0, 0x8200A044});
  const uint32_t key = frame.sp + 80;
  guest::StoreU32(key, kTaCourseMovie);
  const uint32_t pair = ui_movies::PairsFind(ui_movies::kMovieTable, key);
  uint64_t r3 = guest::LoadU32(pair);
  // The steps' table in the original's frame (+96): Intro, CursorStep,
  // ScrollStep, FadeOutStep, sub_825C8390, KindStep, SettingStep; called
  // by address with the page object's +24 (the step started).
  static constexpr uint32_t kSteps[7] = {0x82281068, 0x82280618, 0x822813D0, 0x82280568,
                                         0x825C8390, 0x822812E0, 0x82281358};
  for (uint32_t i = 0; i < 7; ++i) {
    guest::StoreU32(frame.sp + 96 + 4 * i, kSteps[i]);
  }
  const PageObject pages = G::ta_course_pages();
  const uint32_t step = pages.step();
  if (int32_t(step) == -1) {
    if (int32_t(pages.page()) != 3) {
      r3 = Call(kRun, frame, 0x822817F8, {r3, 0});
    }
    return r3;
  }
  if (int32_t(step) < 0) {
    StepDone(pages);
    return r3;
  }
  const uint32_t function = guest::LoadU32(frame.sp + 96 + step * 4);
  r3 = Call(function, frame, 0x8228177C, {pages.address + 24});
  if (int32_t(r3) != 0) {
    StepDone(G::ta_course_pages());
  }
  return r3;
}

uint64_t TaCourseEnter(Stack stack) {
  ITC_NATIVE_RUNNING("sub_82281800 NetTaCourse::Enter");
  const Stack frame = Push(stack, 96);
  const uint64_t r3 = TaCourseSetUp(frame);
  const PageObject pages = G::ta_course_pages();
  KeepPage(pages, 0);
  pages.set_step(0);
  pages.set_queued_step(1);
  pages.set_next_page(0);
  pages.set_page(kNone);
  return r3;
}

// ---------------------------------------------------------------------------
// The time attack's ranking (NetRanking, machine 4): its first handlers

namespace {

using RankingData = schema::NetRankingData;
RankingData Ranking() { return RankingData(guest::LoadU32(G::ranking_data_address())); }

constexpr uint32_t kRankingLoad = 0x82291520;   // the leaderboard read's start (another unit's)
constexpr uint32_t kLeaderboardRank = 0x822914A8;  // Leaderboard::Rank

// The leaderboard read's results ([0x826C6AD4]; 0 none): its +4 the
// results block, +4 the rows read, +8 the total, +12 the rows (48 bytes
// each; +8 of the first the first row's rank, +44 a pointer to the row's
// columns, +16 there the time in milliseconds). Names probable.
uint32_t Results() { return guest::LoadU32(G::leaderboard_results_address()); }

}  // namespace

void RankingOnMessage39() {
  ITC_NATIVE_RUNNING("sub_822820A8 NetRanking::OnMessage39");
  RankingData data = Ranking();
  uint32_t value20, value24;
  if (int32_t(data.unknown_104()) == 0) {
    value20 = 10;
    value24 = kNone;
  } else {
    if (int32_t(G::ranking_pages().page()) != 5) {
      return;
    }
    value20 = 0;
    value24 = 6;
  }
  data.set_unknown_20(value20);
  Ranking().set_unknown_24(value24);
}

void RankingOnMessage40() {
  ITC_NATIVE_RUNNING("sub_822820F8 NetRanking::OnMessage40");
  const RankingData data = Ranking();
  if (int32_t(data.unknown_104()) == 0) {
    data.set_unknown_20(4);
    Ranking().set_unknown_24(kNone);
  } else {
    data.set_unknown_20(kNone);
    Ranking().set_unknown_24(kNone);
  }
}

uint64_t RankingPrint(Stack stack, uint32_t lr) {
  ITC_NATIVE_RUNNING("sub_82282138 NetRanking::Print");
  // The empty debug print, tail-called with the caller's return address.
  return Call(kDebugPrint, stack, lr, {100, 300, 1, 0x82011A60});
}

void RankingTimeOf(uint32_t index, uint32_t out) {
  ITC_NATIVE_RUNNING("sub_82282150 NetRanking::TimeOf");
  // Row `index`'s time (milliseconds) as minutes, seconds and milliseconds,
  // capped at 59:59.999.
  uint64_t time = 0;
  if (const uint32_t results = Results(); results != 0) {
    const uint32_t block = guest::LoadU32(results + 4);
    const uint32_t row = guest::LoadU32(block + 12) + index * 48;
    const uint32_t columns = guest::LoadU32(row + 44);
    time = guest::LoadU64(columns + 16);
  }
  const uint64_t seconds_total = time / 1000;
  const schema::NetRankingTime t(out);
  guest::StoreU32(t.milliseconds_address(), uint32_t(time - (time / 1000) * 1000));
  const uint32_t minutes = uint32_t(seconds_total / 60);
  guest::StoreU32(t.minutes_address(), minutes);
  guest::StoreU32(t.seconds_address(), uint32_t(seconds_total - (seconds_total / 60) * 60));
  if (int32_t(minutes) < 60) {
    return;
  }
  guest::StoreU32(t.minutes_address(), 59);
  guest::StoreU32(t.seconds_address(), 59);
  guest::StoreU32(t.milliseconds_address(), 999);
}

uint64_t RankingReadCounts(Stack stack) {
  ITC_NATIVE_RUNNING("sub_822821D8 NetRanking::ReadCounts");
  const Stack frame = Push(stack, 112);
  auto block = [] { return guest::LoadU32(Results() + 4); };
  Ranking().set_row_count(Results() != 0 ? guest::LoadU32(block() + 4) : kNone);
  Ranking().set_row_limit(Results() != 0 ? guest::LoadU32(block() + 8) : kNone);
  const uint64_t rank = Call(kLeaderboardRank, frame, 0x82282240);
  Ranking().set_unknown_48(uint32_t(rank));  // the player's rank (probably)
  // The first row's rank.
  Ranking().set_unknown_52(Results() != 0 ? guest::LoadU32(guest::LoadU32(block() + 12) + 8) : kNone);
  // The last row's word at -40 from the rows' end (its rank, probably).
  uint32_t last = kNone;
  if (Results() != 0) {
    const uint32_t b = block();
    const uint32_t count = guest::LoadU32(b + 8);
    const uint32_t rows = guest::LoadU32(b + 12);
    last = guest::LoadU32(count * 48 + rows - 40);
  }
  Ranking().set_unknown_56(last);
  return rank;
}

uint32_t RankingScrollTo(uint32_t data_address, uint32_t rank) {
  ITC_NATIVE_RUNNING("sub_822822C0 NetRanking::ScrollTo");
  // The eight rows shown around `rank` (counted from the first row read):
  // first and last row clamped to the rows; 1 when clamped.
  const RankingData data(data_address);
  uint32_t base = kNone;
  if (const uint32_t results = Results(); results != 0) {
    base = guest::LoadU32(guest::LoadU32(guest::LoadU32(results + 4) + 12) + 8);
  }
  const uint32_t first = rank - base + 1;
  const uint32_t row_count = data.row_count();
  const uint32_t last = first + 7;
  data.set_first_row(first);
  data.set_last_row(last);
  if (int32_t(row_count) <= 7) {
    data.set_last_row(row_count);
    data.set_first_row(0);
    return 1;
  }
  uint32_t clamped = 0;
  const uint32_t limit = data.row_limit();
  if (int32_t(last) > int32_t(limit)) {
    data.set_last_row(limit);
    clamped = 1;
    data.set_first_row(limit - 7);
  }
  if (int32_t(data.first_row()) >= 0) {
    return clamped;
  }
  data.set_last_row(7);
  data.set_first_row(0);
  return clamped;
}

uint64_t RankingOpen(Stack stack, uint32_t machine) {
  ITC_NATIVE_RUNNING("sub_82282630 NetRanking::Open");
  const Stack frame = Push(stack, 96);
  const uint64_t r3 = Call(kRankingLoad, frame, 0x82282648, {0});
  const NetMachine m(machine);
  if (m.loaded() == 0) {
    m.set_state(1);
    return r3;
  }
  // The data's +0 set: back on step 4; else step 0.
  const bool again = int32_t(Ranking().unknown_0()) != 0;
  const PageObject pages = G::ranking_pages();
  KeepPage(pages, 0);
  pages.set_step(again ? 4 : 0);
  pages.set_queued_step(1);
  pages.set_next_page(0);
  pages.set_page(kNone);
  m.set_state(4);
  return r3;
}

}  // namespace network_mode::screens5

// ---------------------------------------------------------------------------
// The entries: each port registered at its address (the registers its
// lifted body read moved into the call, its answer into r3).

using namespace network_mode;

ITC_NATIVE_ENTRY_ALWAYS(82277928) {
  ctx.r3.u64 = screens5::Dialog11Pages({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32, ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82277950) {
  ctx.r3.u64 = screens5::Dialog11Update({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82277A58) {
  ctx.r3.u64 = screens5::Dialog11Enter({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(822785E0) {
  ctx.r3.u64 = screens5::ModeType12Interrupt({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32, ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8227E088) {
  screens5::Dialog13Open(ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8227E0D8) {
  ctx.r3.u64 = screens5::Dialog13OnMessage33({ctx.r1.u32, ctx.r13.u32});
}

ITC_NATIVE_ENTRY_ALWAYS(8227E1D8) {
  screens5::Dialog13OnMessage37(ctx.r3.u32, ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8227E248) {
  ctx.r3.u64 = screens5::Dialog13Page0({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32, ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8227E448) {
  ctx.r3.u64 = screens5::Dialog13Page1(ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8227E4F0) {
  ctx.r3.u64 = screens5::Dialog13Step0({ctx.r1.u32, ctx.r13.u32}, ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8227E688) {
  ctx.r3.u64 = screens5::Dialog13Step1({ctx.r1.u32, ctx.r13.u32}, ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8227E738) {
  ctx.r3.u64 = screens5::Dialog13Step2({ctx.r1.u32, ctx.r13.u32}, ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8227E7C8) {
  ctx.r3.u64 = screens5::Dialog13Closed({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8227E830) {
  ctx.r3.u64 = screens5::Dialog13Pages({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32, ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8227E858) {
  ctx.r3.u64 = screens5::Dialog13Update({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8227E970) {
  ctx.r3.u64 = screens5::Dialog13Enter({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8227ECF8) {
  ctx.r3.u64 = screens5::Dialog12Page3({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8227EF18) {
  screens5::Dialog12Open(ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8227EF68) {
  ctx.r3.u64 = screens5::Dialog12OnMessage32({ctx.r1.u32, ctx.r13.u32});
}

ITC_NATIVE_ENTRY_ALWAYS(8227EFA8) {
  screens5::Dialog12OnMessage42(ctx.r3.u32, ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8227F0F8) {
  screens5::Dialog12OnMessage37(ctx.r3.u32, ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8227F150) {
  ctx.r3.u64 = screens5::Dialog12Page0({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32, ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8227F238) {
  ctx.r3.u64 = screens5::Dialog12Page1(ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8227F2E0) {
  ctx.r3.u64 = screens5::Dialog12Step0({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32, ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8227F400) {
  ctx.r3.u64 = screens5::Dialog12Step1({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32, ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8227F480) {
  ctx.r3.u64 = screens5::Dialog12Closed({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8227F4E8) {
  ctx.r3.u64 = screens5::Dialog12Pages({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32, ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8227F518) {
  ctx.r3.u64 = screens5::Dialog12Update({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8227F618) {
  ctx.r3.u64 = screens5::Dialog12Enter({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8227F9D8) {
  screens5::TaCourseSetLeaderboardView(ctx.r3.u32, ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(8227FB08) {
  ctx.r3.u64 = screens5::TaCourseOnMessage39({ctx.r1.u32, ctx.r13.u32});
}

ITC_NATIVE_ENTRY_ALWAYS(8227FB78) {
  ctx.r3.u64 = screens5::TaCourseOnMessage40({ctx.r1.u32, ctx.r13.u32});
}

ITC_NATIVE_ENTRY_ALWAYS(8227FBE8) {
  screens5::TaCourseOnMessage41();
}

ITC_NATIVE_ENTRY_ALWAYS(8227FC08) {
  screens5::TaCourseOnMessage38();
}

ITC_NATIVE_ENTRY_ALWAYS(8227FC80) {
  ctx.r3.u64 = uint64_t(int64_t(screens5::TaCourseHorizontal({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32)));
}

ITC_NATIVE_ENTRY_ALWAYS(8227FFC8) {
  screens5::TaCourseOpen(ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82280058) {
  ctx.r3.u64 = screens5::TaCourseOnMessage25({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(822800C0) {
  ctx.r3.u64 = screens5::TaCourseLeave({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32, ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(822802C8) {
  ctx.r3.u64 = screens5::TaCoursePage0({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82280518) {
  screens5::TaCoursePage3(ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82280568) {
  ctx.r3.u64 = screens5::TaCourseFadeOutStep({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82280618) {
  ctx.r3.u64 = screens5::TaCourseCursorStep({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(822806B8) {
  ctx.r3.u64 = screens5::TaCourseShowKind({ctx.r1.u32, ctx.r13.u32});
}

ITC_NATIVE_ENTRY_ALWAYS(82280798) {
  ctx.r3.u64 = screens5::TaCourseShowSetting({ctx.r1.u32, ctx.r13.u32});
}

ITC_NATIVE_ENTRY_ALWAYS(82280840) {
  ctx.r3.u64 = screens5::TaCourseShowCourse({ctx.r1.u32, ctx.r13.u32});
}

ITC_NATIVE_ENTRY_ALWAYS(82280AD8) {
  ctx.r3.u64 = screens5::TaCourseSetScrollBar({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82280B48) {
  ctx.r3.u64 = screens5::TaCourseSetHelp({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82280BC8) {
  ctx.r3.u64 = screens5::TaCourseShowArrows({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82280C68) {
  ctx.r3.u64 = screens5::TaCoursePages({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32, ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82280CF0) {
  ctx.r3.u64 = screens5::TaCourseSetUp({ctx.r1.u32, ctx.r13.u32});
}

ITC_NATIVE_ENTRY_ALWAYS(82281068) {
  ctx.r3.u64 = screens5::TaCourseIntro({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(822812E0) {
  ctx.r3.u64 = screens5::TaCourseKindStep({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82281358) {
  ctx.r3.u64 = screens5::TaCourseSettingStep({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(822813D0) {
  ctx.r3.u64 = screens5::TaCourseScrollStep({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82281648) {
  ctx.r3.u64 = screens5::TaCourseUpdate({ctx.r1.u32, ctx.r13.u32});
}

ITC_NATIVE_ENTRY_ALWAYS(82281800) {
  ctx.r3.u64 = screens5::TaCourseEnter({ctx.r1.u32, ctx.r13.u32});
}

ITC_NATIVE_ENTRY_ALWAYS(822820A8) {
  screens5::RankingOnMessage39();
}

ITC_NATIVE_ENTRY_ALWAYS(822820F8) {
  screens5::RankingOnMessage40();
}

ITC_NATIVE_ENTRY_ALWAYS(82282138) {
  ctx.r3.u64 = screens5::RankingPrint({ctx.r1.u32, ctx.r13.u32}, uint32_t(ctx.lr));
}

ITC_NATIVE_ENTRY_ALWAYS(82282150) {
  screens5::RankingTimeOf(ctx.r3.u32, ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(822821D8) {
  ctx.r3.u64 = screens5::RankingReadCounts({ctx.r1.u32, ctx.r13.u32});
}

ITC_NATIVE_ENTRY_ALWAYS(822822C0) {
  ctx.r3.u64 = screens5::RankingScrollTo(ctx.r3.u32, ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82282630) {
  ctx.r3.u64 = screens5::RankingOpen({ctx.r1.u32, ctx.r13.u32}, ctx.r3.u32);
}
