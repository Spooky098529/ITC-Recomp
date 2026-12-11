// The type12-2 unit's hand ports (docs/multiplayer.md, "The netcode made native").
//
// The type 12 mode's screens 6, 7 and 9 (docs/functions/network-mode.md):
// their pages, steps, draws and message handlers, ported from their lifted
// bodies (no behavior change). Each is plain C++ over the stack pointer and
// r13 it was entered with (for its guest calls: the frame it makes below
// `sp`, as the original's stwu, with its back chain), registered at its
// address by an entry. Calls to the rest of the swarm's set and to vtables or
// function pointers go through the dispatch table (lifted::Call); calls to
// named functions outside the set as the lifted bodies made them. Argument
// registers the lifted bodies passed on without setting (left over from
// earlier calls) are passed as 0, as native callers have done since the
// varargs calls (UiMovie::SetText).

#include "network_mode/screens_2.h"

#include "base/log.h"
#include "guest.h"
#include "hooks/lifted_call.h"
#include "hooks/native_entry.h"
#include "lifted/functions.h"
#include "lifted/lifted.h"
#include "lifted/names.h"
#include "network_mode/internal.h"
#include "schema/menu_sounds.h"
#include "schema/menu_helpers.h"
#include "schema/mode_tick.h"
#include "schema/car_makers.h"
#include "schema/race_hud_machine.h"
#include "schema/stand_models.h"
#include "schema/system_services.h"
#include "schema/tuning_screen.h"
#include "schema/network_mode.h"
#include "schema/options_screen.h"
#include "schema/ui_movies_game.h"

#include <bit>
#include <climits>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <utility>

namespace network_mode::screens2 {

namespace {

constexpr uint32_t kNone = 0xFFFFFFFFu;
// UiMovies::Find's table (r3 = 0x826C5CCC).
constexpr uint32_t kMovieTable = 0x826C5CCCu;

using G = schema::NetworkModeGlobals;
using schema::FrontEndMenu;
using schema::PageObject;

lifted::Args A(const Cx& c, std::initializer_list<uint64_t> r, double f1 = 0.0) {
  return lifted_call::Args(c.sp, c.r13, r, f1);
}

// A frame of `bytes` below `sp` (its back chain stored).
Cx Push(uint32_t sp, uint64_t r13, uint32_t bytes) {
  return {lifted_call::PushFrame(sp, bytes), r13};
}

// A call through the dispatch table (the swarm's set, vtables, pointers).
uint64_t Call(uint32_t address, const Cx& c, std::initializer_list<uint64_t> r) {
  return lifted::Call(address, A(c, r)).r3;
}

// UiMovies::Find of movie `id` (its key in the frame's word at +`slot`):
// the table entry's address (the call's r3) and the movie in it.
struct Found {
  uint64_t entry;
  uint32_t movie;
};
Found FindMovie(const Cx& c, uint32_t id, uint32_t slot = 80) {
  guest::StoreU32(c.sp + slot, id);
  const uint64_t entry = game::UiMovies::Find(A(c, {kMovieTable, c.sp + slot})).r3;
  return {entry, guest::LoadU32(schema::UiMovieTableValue(uint32_t(entry)).value_address())};
}

uint64_t Play(const Cx& c, uint32_t movie, uint32_t name, uint32_t r5 = 0, uint32_t r6 = 0,
              uint32_t r7 = 0, uint32_t r8 = 0) {
  return game::UiMovie::PlayNamed(A(c, {movie, name, r5, r6, r7, r8})).r3;
}
uint64_t Finish(const Cx& c, uint32_t movie, uint32_t name) {
  return game::UiMovie::FinishNamed(A(c, {movie, name})).r3;
}
uint64_t Loop(const Cx& c, uint32_t movie, uint32_t name) {
  return game::UiMovie::LoopNamed(A(c, {movie, name})).r3;
}
uint64_t Run(const Cx& c, uint32_t movie, uint32_t r4 = 0) {
  return game::UiMovie::Run(A(c, {movie, r4})).r3;
}
uint32_t FindNode(const Cx& c, uint32_t movie, uint32_t r4, uint32_t r5) {
  return uint32_t(game::UiMovie::FindNode(A(c, {movie, r4, r5})).r3);
}

// A node's +16 as a float (the lift's view calls it UiMovie's live_scene;
// probably the node's y position).
void SetNodeY(uint32_t node, float y) {
  lifted::ScalarFloatMode();
  schema::UiMovie(node).set_live_scene_bits(std::bit_cast<uint32_t>(y));
}

float LoadFloat(uint32_t address) {
  lifted::ScalarFloatMode();
  return std::bit_cast<float>(guest::LoadU32(address));
}

// The page object's step done: the queued step next, else the next page.
void EndStep(PageObject p) {
  const uint32_t queued = p.queued_step();
  if (queued == kNone) {
    const uint32_t next = p.next_page();
    p.set_step(kNone);
    p.set_page(next);
  } else {
    p.set_unknown_20(0);
    p.set_queued_step(kNone);
    p.set_step(queued);
  }
  p.set_step_started(0);
}


// [0x826C7820]: the network's state block (+4 our side, 1 the host,
// probably; +88 a word checked before sending).
constexpr uint32_t kNet = 0x826C7820;
// The user table (0x826C7670): per slot words at +176, +332, +348, +364.
constexpr uint32_t kUsers = 0x826C7670;
// Set in a ranked match (probably; [0x826C6E14]).
constexpr uint32_t kRanked = 0x826C6E14;

// The peer a message goes to: the host's first peer (the vector at
// 0x826C7308, +4 begin, +8 end) or the guest's host record (0x826C7318);
// its +8 is sub_8214AB48's r4. False when the host has no peer. The
// vector's bounds traps (twi 22) kept.
bool PeerOf(uint32_t& peer) {
  if (int32_t(guest::LoadU32(kNet + 4)) != 1) {
    peer = 0x826C7318;
    return true;
  }
  const uint32_t begin = guest::LoadU32(0x826C7308 + 4);
  const uint32_t end = guest::LoadU32(0x826C7308 + 8);
  if (begin > end) {
    lifted::Trap(22);
    lifted::Trap(22);
  }
  if (end - begin == 0) {
    return false;
  }
  if (begin > end) {
    lifted::Trap(22);
  }
  if (!(begin < end)) {
    lifted::Trap(22);
  }
  peer = begin;
  return true;
}

// sub_822606B8's 32 bytes at `at`, copied 32 bytes on (+`to`); the u64 at
// the copy's +16 (a XUID, probably) returned.
uint64_t CopyXuidRecord(const Cx& c, uint32_t at, uint32_t to) {
  lifted::Call(0x822606B8, A(c, {at}));
  for (uint32_t k = 0; k < 32; k += 8) {
    guest::StoreU64(to + k, guest::LoadU64(at + k));
  }
  return guest::LoadU64(to + 16);
}

// Moves the page object to `page` with no step: the old page kept as the
// previous unless it's `page`.
void JumpTo(PageObject p, uint32_t page) {
  const uint32_t old = p.page();
  if (old != page) {
    p.set_previous_page(old);
  }
  p.set_step(kNone);
  p.set_page(page);
  p.set_queued_step(kNone);
}

// A menu's words reset as its Create leaves them (+16 2, probably its
// items, or `word16`; +20 1; the rest 0), in the originals' order.
void ResetMenu(uint32_t global, uint32_t word16 = 2) {
  const uint32_t at = guest::LoadU32(global);
  for (const auto& [offset, value] :
       {std::pair{12u, 0u}, {16u, word16}, {20u, 1u}, {0u, 0u}, {4u, 0u}, {8u, 0u}, {40u, 0u},
        {48u, 0u}, {52u, 0u}, {36u, 0u}, {64u, 0u}, {24u, 0u}, {28u, 0u}, {32u, 0u}}) {
    guest::StoreU32(at + offset, value);
  }
}

uint64_t ShowNode(const Cx& c, uint32_t movie, uint32_t r4, uint32_t r5) {
  return game::UiMovie::ShowNode(A(c, {movie, r4, r5})).r3;
}
uint64_t HideNode(const Cx& c, uint32_t movie, uint32_t r4, uint32_t r5) {
  return game::UiMovie::HideNode(A(c, {movie, r4, r5})).r3;
}
uint64_t SetNodeTexture(const Cx& c, uint32_t movie, uint32_t r4, uint32_t r5, uint32_t r6) {
  return game::UiMovie::SetNodeTexture(A(c, {movie, r4, r5, r6})).r3;
}
uint64_t IsActive(const Cx& c, uint32_t movie, uint32_t name) {
  return game::UiMovie::IsNamedActive(A(c, {movie, name})).r3;
}

// The stand holder's stage block 0 (the garage stage the screens draw).
constexpr uint32_t kStandHolder = 0x826D83E0;
uint32_t Stage() {
  return schema::StandHolder(guest::LoadU32(kStandHolder)).stage_block_0_bits();
}

// The overlapped request the network pages wait on ([0x82816080]: its
// first word 997, ERROR_IO_PENDING, while it runs).
constexpr uint32_t kOverlapped = 0x82816080;
// The search results ([0x826C6AB0]: +0 the count, +4 the results, 92
// bytes each, the first 60 copied into the session info when joining).
constexpr uint32_t kSearchResults = 0x826C6AB0;

// "Now Loading" while the request runs (sub_82106540(500, 300, 2,
// 0x8201179C), empty in the game).
uint64_t PrintPending(const Cx& c) {
  return lifted::entry::e82106540(A(c, {500, 300, 2, 0x8201179C})).r3;
}

// sub_82295700 on the overlapped request (its result, probably through
// XGetOverlappedResult), with the original's return address.
int32_t OverlappedResult(const Cx& c, uint32_t lr) {
  return int32_t(lifted::f82295700(c.sp, c.r13, kOverlapped, lr));
}

uint64_t SetText(const Cx& c, uint32_t movie, uint32_t r4, uint32_t r5, uint32_t text) {
  return game::UiMovie::SetText(A(c, {movie, r4, r5, text})).r3;
}
uint64_t ClearText(const Cx& c, uint32_t movie, uint32_t r4, uint32_t r5) {
  return game::UiMovie::ClearText(A(c, {movie, r4, r5})).r3;
}

// The help text (group 2, node 0) scrolled in: sub_8211C5F8, sub_8211C4F0
// (300, f1 from 0x82000A30) and ScrollText(1).
void ScrollHelp(const Cx& c, uint32_t movie) {
  lifted::entry::e8211C5F8(A(c, {movie, 2, 0}));
  const float speed = LoadFloat(0x82000A30);
  lifted::entry::e8211C4F0(A(c, {movie, 2, 0, 300}, double(speed)));
  game::UiMovie::ScrollText(A(c, {movie, 2, 0, 1}));
}

// The cursor bar (node (`group`, 0)) to the menu's row (40 a row); with
// `menu_global` 0, the pick's row ([0x82816110]).
void CursorBar(const Cx& c, uint32_t movie, uint32_t menu_global, uint32_t group) {
  const uint32_t cursor =
      menu_global == 0 ? guest::LoadU32(0x82816110) : guest::LoadU32(guest::LoadU32(menu_global));
  const uint32_t node = FindNode(c, movie, group, 0);
  SetNodeY(node, float(int32_t(cursor * 40)));
}

// Both fades done (their counts 0): 1.
uint64_t FadesDone() {
  return (guest::LoadU32(G::fade_count0_address()) | guest::LoadU32(G::fade_count1_address())) == 0
             ? 1
             : 0;
}

// The arrows after a move (the menu's +8): up from item 0 to 2 or down
// from 2 to 0 puts the cursor bar (node (`group`, 0)) at its wrapped row
// (the floats at 0x82000A34 and 0x82001E8C); other moves play 17 (up) or
// 18 (down).
void MoveArrows(const Cx& c, uint32_t movie, uint32_t menu_global, uint32_t group) {
  const FrontEndMenu menu{guest::LoadU32(menu_global)};
  const int32_t moved = int32_t(menu.moved());
  if (moved == -1) {
    if (int32_t(menu.previous()) == 2 && int32_t(menu.cursor()) == 0) {
      const uint32_t node = FindNode(c, movie, group, 0);
      SetNodeY(node, LoadFloat(0x82000A34));
    } else {
      Play(c, movie, 17);
    }
  } else if (moved == 1) {
    if (int32_t(menu.previous()) == 0 && int32_t(menu.cursor()) == 2) {
      const uint32_t node = FindNode(c, movie, group, 0);
      SetNodeY(node, LoadFloat(0x82001E8C));
    } else {
      Play(c, movie, 18);
    }
  }
}

// Page 0's pick (0 ranked, 1 player match; [0x82816110]).
constexpr uint32_t kPick = 0x82816110;

// Page 1's texts: group 5 by the pick (300 or 301, 7 cleared); group 6:
// 302, 304, 303, 110, 309 (ranked only).
void MatchTexts(const Cx& c, uint32_t movie) {
  const uint32_t pick = guest::LoadU32(kPick);
  if (int32_t(pick) == 0) {
    SetText(c, movie, 5, 5, pick + 300);
    ClearText(c, movie, 5, 6);
  } else {
    ClearText(c, movie, 5, 5);
    SetText(c, movie, 5, 6, 301);
  }
  ClearText(c, movie, 5, 7);
  SetText(c, movie, 6, 5, 302);
  SetText(c, movie, 6, 6, 304);
  SetText(c, movie, 6, 7, 303);
  SetText(c, movie, 6, 8, 110);
  if (int32_t(guest::LoadU32(kPick)) == 0) {
    SetText(c, movie, 6, 9, 309);
  } else {
    ClearText(c, movie, 6, 9);
  }
}

// PostRing with the message's two words.
void PostRingArgs(uint32_t dispatcher, uint32_t id, uint32_t arg0, uint32_t arg1) {
  const schema::NetModeDispatcher d(dispatcher);
  const uint32_t count = d.ring_count() + 1;
  const uint32_t start = d.ring_start();
  d.set_ring_count(count);
  const game_modes::RingSlot slot{d.ring() + 12 * ((start + count - 1) % 50)};
  slot.set_id(id);
  slot.set_arg0(arg0);
  slot.set_arg1(arg1);
}

// The ring index the next post computes before its % 50 (the originals
// leave it in r6, or return it in r3).
uint64_t NextRingIndex(uint32_t dispatcher) {
  const schema::NetModeDispatcher d(dispatcher);
  return uint64_t(d.ring_start()) + (uint64_t(d.ring_count()) + 1) - 1;
}

// fctiwz: a double truncated to an int32, saturating (NaN the minimum).
int32_t Fctiwz(double v) {
  if (std::isnan(v) || v <= -2147483649.0) {
    return INT32_MIN;
  }
  if (v >= double(INT32_MAX)) {
    return INT32_MAX;
  }
  return int32_t(v);
}

// The ranked flag from the pick (1 the player match: ranked 1 there,
// probably the other way round in the data) and [0x826C7820] +80's bit 16.
uint32_t SetRankedFlags(uint32_t ranked) {
  uint32_t flags = guest::LoadU32(kNet + 80);
  flags = ranked == 1 ? (flags & ~16u) : (flags | 16u);
  guest::StoreU32(kNet + 80, flags);
  return flags;
}
}  // namespace

// --- Type12Screen9 (the machine at +106192; pages [0x8281614C], menu
// [0x82816150], movie 43) ---

namespace {
FrontEndMenu Screen9Menu() { return G::screen9_menu(); }
PageObject Screen9Pages() { return G::screen9_pages(); }

// Page 0 (step 0, then step 1 queued) and the menu's words cleared (+16 2
// items, probably; +20 1).
void Screen9BackToMenu() {
  const PageObject pages = Screen9Pages();
  const uint32_t page = pages.page();
  if (int32_t(page) != 0) {
    pages.set_previous_page(page);
  }
  pages.set_step(0);
  pages.set_queued_step(1);
  pages.set_next_page(0);
  pages.set_page(kNone);
  ResetMenu(G::screen9_menu_address());
}
}  // namespace

// Step 2: the cursor's move (the old item's name finished, items 17 and 18,
// sub_82263840, the cursor bar to the item's row, the new item played and
// looped). `started` the page object's +24.
uint64_t Screen9Step2(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started) {
  ITC_NATIVE_RUNNING("sub_822642B8 Type12Screen9::Step2");
  const Cx c = Push(sp, r13, 128);
  const uint32_t movie = FindMovie(c, 43).movie;
  if (int32_t(guest::LoadU32(started)) == 0) {
    Finish(c, movie, Screen9Menu().previous() + 7);
    Finish(c, movie, 17);
    Finish(c, movie, 18);
    Call(0x82263840, c, {machine});
    const uint32_t cursor = Screen9Menu().cursor();
    const uint32_t node = FindNode(c, movie, 3, 0);
    SetNodeY(node, float(int32_t(cursor * 40)));
    Play(c, movie, Screen9Menu().cursor() + 7);
    Loop(c, movie, Screen9Menu().cursor() + 7);
    guest::StoreU32(started, 1);
  }
  Run(c, movie, 0);
  return 1;
}

// Step 3: the cursor's move with the arrows (items 17 and 18, 31 and 32).
uint64_t Screen9Step3(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started) {
  ITC_NATIVE_RUNNING("sub_822643C0 Type12Screen9::Step3");
  const Cx c = Push(sp, r13, 128);
  const uint32_t movie = FindMovie(c, 43).movie;
  if (int32_t(guest::LoadU32(started)) == 0) {
    Finish(c, movie, 17);
    Finish(c, movie, 18);
    const int32_t previous = int32_t(Screen9Menu().previous());
    if (previous != 0 || int32_t(guest::LoadU32(machine + 9680)) == 1) {
      Finish(c, movie, uint32_t(previous + 7));
    }
    const int32_t cursor = int32_t(Screen9Menu().cursor());
    if (cursor == 0 && int32_t(guest::LoadU32(machine + 9680)) != 1) {
      Play(c, movie, 31);
      Finish(c, movie, 31);
      Play(c, movie, 32, 1, 1);
      Finish(c, movie, 32);
    } else {
      Play(c, movie, uint32_t(cursor + 7));
      Loop(c, movie, Screen9Menu().cursor() + 7);
    }
    MoveArrows(c, movie, G::screen9_menu_address(), 3);
    Call(0x82263840, c, {machine});
    guest::StoreU32(started, 1);
  }
  Run(c, movie, 0);
  return 1;
}

// Step 4: item 7 finished and 31, 32 played (when the cursor is on item 0),
// then node (3, 5) grayed (SetRgb 179, 179, 179).
uint64_t Screen9Step4(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started) {
  ITC_NATIVE_RUNNING("sub_822645B0 Type12Screen9::Step4");
  const Cx c = Push(sp, r13, 128);
  const uint32_t movie = FindMovie(c, 43).movie;
  if (int32_t(guest::LoadU32(started)) == 0) {
    if (int32_t(Screen9Menu().cursor()) == 0) {
      Finish(c, movie, 7);
      Play(c, movie, 31);
      Finish(c, movie, 31);
      Play(c, movie, 32, 1, 1);
      Finish(c, movie, 32);
      Call(0x82263840, c, {machine});
    }
    const uint32_t node = FindNode(c, movie, 3, 5);
    game::UiNode::SetRgb(A(c, {movie, node, 179, 179, 179}));
    guest::StoreU32(started, 1);
  }
  Run(c, movie, 0);
  return 1;
}

// Update (5, 0): runs the page object's step (0 sub_82263E20, 1
// sub_82263508, 2 to 4 the steps above, 5 sub_82263790; their r4 the page
// object's +24) and on its 1 moves on; with no step, runs the movie unless
// on page 2 (pages 5 and 6 nothing).
uint64_t Screen9Update(uint32_t sp, uint64_t r13, uint32_t machine) {
  ITC_NATIVE_RUNNING("sub_82264A38 Type12Screen9::Update");
  const Cx c = Push(sp, r13, 128);
  const PageObject pages = Screen9Pages();
  const int32_t page = int32_t(pages.page());
  if (page == 5 || page == 6) {
    return machine;
  }
  const uint64_t entry = FindMovie(c, 43).entry;
  const uint32_t step = pages.step();
  const uint32_t started = pages.address + 24;
  if (step == kNone) {
    if (page == 2) {
      return entry;
    }
    return Run(c, guest::LoadU32(schema::UiMovieTableValue(uint32_t(entry)).value_address()), 0);
  }
  uint64_t r3;
  switch (step) {
    case 0:
      r3 = Call(0x82263E20, c, {machine, started});
      break;
    case 1:
      r3 = Call(0x82263508, c, {machine, started});
      break;
    case 2:
      r3 = Screen9Step2(c.sp, r13, machine, started);
      break;
    case 3:
      r3 = Screen9Step3(c.sp, r13, machine, started);
      break;
    case 4:
      r3 = Screen9Step4(c.sp, r13, machine, started);
      break;
    case 5:
      r3 = Call(0x82263790, c, {machine, started});
      break;
    default: {
      // No step there: the queued one next, else the next page.
      const uint32_t queued = pages.queued_step();
      if (queued == kNone) {
        const uint32_t next = pages.next_page();
        pages.set_step(kNone);
        pages.set_page(next);
      } else {
        pages.set_unknown_20(0);
        pages.set_queued_step(kNone);
        pages.set_step(queued);
      }
      pages.set_step_started(0);
      return entry;
    }
  }
  if (int32_t(r3) != 0) {
    EndStep(Screen9Pages());
  }
  return r3;
}


// Enter (4, 1): the screen after a network race. Clears the machine's
// words, counts the racers' wins and losses from the race data's results
// (+0x59AE8; +9668 our wins, +9672 the other side's, by
// [0x826C7824]), plays the music (0x82006A48 won, 0x82006A84 not), the
// achievement 2 when won (unless [0x826C6E14]), the points from
// sub_821059D0 (+9652, +9656, +9660); when signed in on Live sends message
// 26 with the points to the peer, posts message 16 and fades in to page 5;
// else (or after a lost ranked race) back to page 0's menu. Then copies the
// racer's car (race data +48, by side, 1,884 bytes) into screen 1's data
// +832 and runs sub_822639C8. `dispatcher` the mode's dispatcher (r4).
uint64_t Screen9Enter(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_82264B90 Type12Screen9::Enter");
  const Cx c = Push(sp, r13, 1664);
  const schema::ModeTickNet9Machine m(machine);
  auto set = [](uint32_t address, uint32_t value) { guest::StoreU32(address, value); };
  auto get = [](uint32_t address) { return guest::LoadU32(address); };
  const uint32_t controller = guest::LoadU32(G::player_controller_address());
  const uint32_t slot = uint32_t(game::Players::SignedInSlot(A(c, {0})).r3);
  constexpr uint32_t kResults = 0x59AE8;  // the race data's racer results
  set(m.unknown_9664_address(), 0);
  set(m.unknown_9676_address(), 0);
  set(m.unknown_9648_address(), 0);
  set(m.unknown_9640_address(), 1);
  set(m.unknown_9644_address(), 1);
  set(m.back_address(), 0);
  set(m.race_address(), 0);
  set(m.leave_address(), 0);
  set(m.unknown_9684_address(), 0);
  set(m.unknown_9688_address(), 1);
  set(m.unknown_9692_address(), 0);
  set(m.save_data_a_address(), 0);
  set(m.save_data_b_address(), 0);
  set(m.unknown_9660_address(), 0);
  set(m.unknown_9668_address(), 0);
  set(m.unknown_9672_address(), 0);
  set(m.unknown_9680_address(), 1);
  const uint32_t results = guest::LoadU32(G::race_data_address()) + kResults;
  guest::StoreU8(0x826C6B0C, 0);
  guest::StoreU32(0x826C6AE8, 0);
  // The results' count (+0x49FE0) and +0x49FE4 (probably a ranked flag).
  set(m.unknown_9664_address(), guest::LoadU32(results + 0x49FE0));
  set(m.unknown_9676_address(), guest::LoadU32(results + 0x49FE4));
  for (int32_t i = 0; i < int32_t(get(m.unknown_9664_address())); i++) {
    const uint32_t record = uint32_t(game::RacerRecords::At(A(c, {results, uint32_t(i)})).r3);
    const int32_t finish =
        int32_t(guest::LoadU32(schema::RacerResultsRecord(record).finish_address()));
    const int32_t side = int32_t(guest::LoadU32(kNet + 4));
    if ((finish == 1 && side == 1) || (finish == 2 && side == 0)) {
      set(m.unknown_9668_address(), get(m.unknown_9668_address()) + 1);
    } else if ((finish == 1 && side == 0) || (finish == 2 && side == 1)) {
      set(m.unknown_9672_address(), get(m.unknown_9672_address()) + 1);
    }
  }
  guest::StoreU8(c.sp + 80, 0);
  guest::StoreU32(c.sp + 84, 2);
  bool skip = false;  // [0x826C6E14] set: the points left out
  if (int32_t(get(m.unknown_9672_address())) < int32_t(get(m.unknown_9668_address()))) {
    game::Music::Play(A(c, {c.sp + 84, 0x82006A48, c.sp + 80}));
    if (guest::LoadU32(kRanked) != 0) {
      skip = true;
    } else if (int32_t(game::Achievements::Check(A(c, {2, c.sp + 160})).r3) == 1) {
      game::Achievements::Write(A(c, {c.sp + 160}));
    }
  } else {
    game::Music::Play(A(c, {c.sp + 84, 0x82006A84, c.sp + 80}));
  }
  if (!skip && guest::LoadU32(kRanked) != 0) {
    skip = true;
  }
  if (!skip) {
    const uint32_t save = uint32_t(game::SaveData::Of(A(c, {0})).r3) + 0x1F850;
    // sub_822606B8's 32 bytes at +128, copied to +96.
    CopyXuidRecord(c, c.sp + 128, c.sp + 96);
    const bool lost = !(int32_t(get(m.unknown_9672_address())) <
                        int32_t(get(m.unknown_9668_address())));
    uint32_t value;
    if (lost && get(m.unknown_9676_address()) != 0) {
      set(m.save_data_a_address(), 0);
      set(m.save_data_b_address(), guest::LoadU32(kUsers + 332 + slot * 4));
      value = guest::LoadU32(0x82816124);
    } else {
      const uint32_t points =
          uint32_t(lifted::f821059D0(c.sp, r13, save,
                                     guest::LoadU32(G::race_data_address()) + kResults,
                                     guest::LoadU32(kNet + 4), guest::LoadU32(c.sp + 120)));
      set(m.save_data_a_address(), points);
      const uint32_t total = guest::LoadU32(kUsers + 332 + slot * 4) + points;
      set(m.save_data_b_address(), total);
      const uint32_t divisor = guest::LoadU32(kUsers + 348 + slot * 4) + 1;
      if (divisor == 0) {
        lifted::Trap(0);
      }
      value = divisor != 0 ? total / divisor : 0;
    }
    set(m.unknown_9660_address(), value);
    const uint32_t bit = (controller & 0x20) ? 0 : (1u << (controller & 0x1F));
    const bool live = (bit & guest::LoadU32(G::live_mask_address())) != 0;
    const bool won = int32_t(get(m.unknown_9672_address())) < int32_t(get(m.unknown_9668_address()));
    if (live && (won || get(m.unknown_9676_address()) == 0)) {
      constexpr uint32_t kResult = 0x826C6630;  // probably the race's result words
      if (guest::LoadU32(kNet + 88) == 0) {
        // Message 26 (the points, big-endian at +3) at +272 to the peer.
        const uint32_t a = get(m.save_data_a_address());
        guest::StoreU8(c.sp + 278, uint8_t(a));
        guest::StoreU8(c.sp + 275, uint8_t(a >> 24));
        guest::StoreU16(c.sp + 276, uint16_t(a >> 8));
        guest::StoreU8(c.sp + 274, 26);
        uint32_t peer = 0;
        const bool send = PeerOf(peer);
        if (send) {
          lifted::entry::e8214AB48(A(c, {c.sp + 272, guest::LoadU32(peer + 8)}));
        }
      } else {
        guest::StoreU32(kResult + 4, 0);
      }
      const uint32_t won_flag =
          int32_t(get(m.unknown_9668_address())) > int32_t(get(m.unknown_9672_address())) ? 1 : 0;
      guest::StoreU32(0x826C62C4, won_flag);
      guest::StoreU32(kResult, get(m.save_data_a_address()));
      guest::StoreU8(0x826C6B12, 0);
      guest::StoreU32(0x826C62C8, won_flag == 0 ? 1 : 0);
      guest::StoreU32(0x826C6AEC, 0);
      guest::StoreU32(0x826C6AAC, 0);
      guest::StoreU32(G::dialog10_word_address(), 2);
      PostRing(dispatcher, 16);
      game::ScreenFades::FadeIn(A(c, {1, 0, 0, 0, 0}));
      const PageObject pages = Screen9Pages();
      const uint32_t page = pages.page();
      if (int32_t(page) != 5) {
        pages.set_previous_page(page);
      }
      pages.set_step(kNone);
      pages.set_page(5);
      pages.set_queued_step(kNone);
    } else {
      const uint32_t state = guest::LoadU32(G::session_state_address());
      if (int32_t(state) == 4103 || int32_t(state) == 4107) {
        lifted::Call(0x82260800, A(c, {}));
      }
      Screen9BackToMenu();
      // The cursor on item 2 (the old item kept as the previous).
      const FrontEndMenu menu = Screen9Menu();
      const uint32_t old = menu.cursor();
      menu.set_cursor(2);
      menu.set_previous(old);
    }
  } else {
    const uint32_t state = guest::LoadU32(G::session_state_address());
    if (int32_t(state) == 4103 || int32_t(state) == 4107) {
      lifted::Call(0x8214B330, A(c, {4104}));
    } else {
      set(m.unknown_9680_address(), 0);
    }
    Screen9BackToMenu();
  }
  // The racer's car (race data +48, 3,936 bytes a side) into screen 1's
  // data +832.
  const uint32_t car = guest::LoadU32(G::screen1_data_address()) + 832;
  const uint32_t side = guest::LoadU32(kNet + 4) == 0 ? 1 : 0;
  guest::StoreU32(0x82816110, guest::LoadU32(kRanked) - 1 == 0 ? 1 : 0);
  const uint32_t source = guest::LoadU32(G::race_data_address()) + side * 3936 + 48;
  game::GarageCar::Reset(A(c, {car}));
  game::memcpy_825A7410(A(c, {car, source, 1884}));
  return lifted::Call(0x822639C8, A(c, {machine})).r3;
}

// Page 0's menu (5, 1's page 0, from sub_822657D8): every 30 calls sends
// message 23 (the user's +176 byte) to the peer while +9680 is set and
// [0x82618B60] (host) or [0x82618B5C] (guest) isn't -1; steps the list
// (the cursor kept off item 0 in a player match); accept on item 0 stops
// the music and plays sound 3 then goes to page 2 by step 5, on item 1
// shows the player review UI, on item 2 posts message 19 (dialog 13, reason
// 5 or 6) and runs sub_82263A98; back goes to item 2; button 160 shows the
// peer's gamer card. When the session ended (+88 and state 4103 or 4107)
// leaves it (sub_82260800, network state 3). `dispatcher` the mode's (r4).
uint64_t Screen9MenuPage(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_822651A0 Type12Screen9::MenuPage");
  const Cx c = Push(sp, r13, 1552);
  const schema::NetMachine m(machine);
  uint64_t r3 = machine;
  if (guest::LoadU32(kNet + 88) != 0) {
    const int32_t state = int32_t(guest::LoadU32(G::session_state_address()));
    if (state == 4103 || state == 4107) {
      lifted::Call(0x82260800, A(c, {}));
      r3 = Call(0x8214B330, c, {3});
      guest::StoreU32(m.unknown_9680_address(), 0);
      if (guest::LoadU32(kRanked) != 1) {
        return r3;
      }
      const PageObject pages = Screen9Pages();
      const uint32_t page = pages.page();
      if (int32_t(page) != 1) {
        pages.set_previous_page(page);
      }
      pages.set_page(1);
      pages.set_step(kNone);
      pages.set_queued_step(kNone);
      return r3;
    }
  }
  if (guest::LoadU32(m.unknown_9692_address()) == 0 &&
      int32_t(guest::LoadU32(m.unknown_9680_address())) == 1) {
    const int32_t side = int32_t(guest::LoadU32(kNet + 4));
    const bool host_ready = int32_t(guest::LoadU32(0x82618B60)) != -1 && side == 1;
    if (host_ready || (int32_t(guest::LoadU32(0x82618B5C)) != -1 && side == 0)) {
      const uint32_t slot = uint32_t(game::Players::SignedInSlot(A(c, {0})).r3);
      guest::StoreU8(c.sp + 178, 23);
      guest::StoreU8(c.sp + 179, uint8_t(guest::LoadU32(kUsers + 176 + slot * 4)));
      uint32_t peer = 0;
      if (PeerOf(peer)) {
        r3 = lifted::entry::e8214AB48(A(c, {c.sp + 176, guest::LoadU32(peer + 8)})).r3;
      }
    }
  }
  guest::StoreU32(m.unknown_9692_address(), (guest::LoadU32(m.unknown_9692_address()) + 1) % 30);
  game::Menu::StepList(A(c, {guest::LoadU32(G::screen9_menu_address())}));
  r3 = guest::LoadU32(G::screen9_menu_address());
  if (guest::LoadU32(kRanked) == 0 && int32_t(FrontEndMenu(uint32_t(r3)).cursor()) == 0) {
    // Item 0 is skipped: moved past it to item 1 or 2.
    const FrontEndMenu menu{uint32_t(r3)};
    const bool from_2 = int32_t(menu.previous()) == 2;
    menu.set_previous(menu.cursor());
    if (from_2) {
      menu.set_cursor(2);
      FrontEndMenu again = Screen9Menu();
      const uint32_t old = again.cursor();
      again.set_cursor(1);
      again.set_previous(old);
      Screen9Menu().set_moved(kNone);
    } else {
      menu.set_cursor(1);
      FrontEndMenu again = Screen9Menu();
      const uint32_t old = again.cursor();
      again.set_cursor(2);
      again.set_previous(old);
      Screen9Menu().set_moved(1);
    }
    r3 = guest::LoadU32(G::screen9_menu_address());
  }
  r3 = game::Menu::Pressed(A(c, {r3, 159})).r3;
  if (int32_t(r3) != 0) {
    const uint32_t item = Screen9Menu().cursor();
    if (item < 3) {
      uint32_t sound;
      if (item == 0) {
        if (int32_t(guest::LoadU32(m.unknown_9680_address())) == 1) {
          // The music stopped (the audio manager's StopCue and ReleaseBank,
          // through its vtable), sound 3 played, step 5 to page 2.
          guest::StoreU32(c.sp + 92, 0);
          guest::StoreU32(c.sp + 88, 2);
          uint32_t audio = guest::LoadU32(G::sound_manager_address());
          lifted::Call(guest::LoadU32(
                           schema::AudioManagerVtable(lifted::VtableWord(audio)).stop_cue_address()),
                       A(c, {audio, c.sp + 88, c.sp + 92}));
          audio = guest::LoadU32(G::sound_manager_address());
          guest::StoreU32(c.sp + 96, 2);
          lifted::Call(guest::LoadU32(schema::AudioManagerVtable(lifted::VtableWord(audio))
                                          .release_bank_address()),
                       A(c, {audio, c.sp + 96}));
          guest::StoreU32(c.sp + 80, 3);
          guest::StoreU32(c.sp + 84, 1);
          game::Sound::Play(A(c, {c.sp + 84, c.sp + 80}));
          guest::StoreU32(m.unknown_9648_address(), 0);
          const PageObject pages = Screen9Pages();
          const uint32_t page = pages.page();
          if (int32_t(page) != 2) {
            pages.set_previous_page(page);
          }
          pages.set_queued_step(kNone);
          pages.set_next_page(2);
          pages.set_page(kNone);
          pages.set_step(5);
          sound = 0;
        } else {
          sound = 3;
        }
      } else if (item == 1) {
        const uint64_t xuid = CopyXuidRecord(c, c.sp + 144, c.sp + 112);
        game::XShowPlayerReviewUI(c.sp, r13, guest::LoadU32(G::player_controller_address()), xuid,
                                  0, 0, 0, 0, 0, 0, 0x822654C0);
        sound = 0;
      } else {
        const uint32_t reason =
            (int32_t(guest::LoadU32(kNet + 4)) == 1 && guest::LoadU32(kRanked) == 1) ? 5 : 6;
        guest::StoreU32(G::dialog13_reason_address(), reason);
        PostRing(dispatcher, 19);
        lifted::Call(0x82263A98, A(c, {machine}));
        sound = 0;
        guest::StoreU32(m.unknown_9640_address(), 0);
      }
      r3 = game::MenuSound::Play(A(c, {sound})).r3;
    }
  } else {
    r3 = game::Menu::Pressed(A(c, {guest::LoadU32(G::screen9_menu_address()), 158})).r3;
    if (int32_t(r3) != 0) {
      r3 = game::MenuSound::Play(A(c, {2})).r3;
      if (int32_t(Screen9Menu().cursor()) != 2) {
        const PageObject pages = Screen9Pages();
        const uint32_t page = pages.page();
        if (int32_t(page) != 0) {
          pages.set_previous_page(page);
        }
        pages.set_step(2);
        pages.set_queued_step(kNone);
        pages.set_next_page(0);
        pages.set_page(kNone);
        const FrontEndMenu menu = Screen9Menu();
        const uint32_t old = menu.cursor();
        menu.set_cursor(2);
        menu.set_previous(old);
      }
    } else {
      r3 = game::Menu::Pressed(A(c, {guest::LoadU32(G::screen9_menu_address()), 160})).r3;
      if (int32_t(r3) != 0) {
        const uint64_t xuid = CopyXuidRecord(c, c.sp + 144, c.sp + 112);
        r3 = game::XShowGamerCardUI(c.sp, r13, guest::LoadU32(G::player_controller_address()),
                                    xuid, 0, 0, 0, 0, 0, 0x82265624)
                 .r3;
      }
    }
  }
  if (int32_t(Screen9Menu().moved()) != 0) {
    r3 = game::MenuSound::Play(A(c, {4})).r3;
    const PageObject pages = Screen9Pages();
    const uint32_t page = pages.page();
    if (int32_t(page) != 0) {
      pages.set_previous_page(page);
    }
    pages.set_step(3);
    pages.set_next_page(0);
    pages.set_page(kNone);
    pages.set_queued_step(kNone);
  }
  return r3;
}

// Page 5: waits for the race's result to go out ([0x826C6630] +4 -1 while
// waiting; cleared when the session ended or the host has no peer) and
// sub_8214A728 (r8 = 0x826C6630) to answer 0, then network state 4106,
// page 6 and messages 37 and 40.
uint64_t Screen9ResultPage(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_82265668 Type12Screen9::ResultPage");
  const Cx c = Push(sp, r13, 112);
  constexpr uint32_t kResult = 0x826C6630;
  uint32_t waiting;
  bool cleared = guest::LoadU32(kNet + 88) != 0;
  if (!cleared) {
    const uint32_t begin = guest::LoadU32(0x826C7308 + 4);
    const uint32_t end = guest::LoadU32(0x826C7308 + 8);
    if (begin > end) {
      lifted::Trap(22);
      lifted::Trap(22);
    }
    cleared = end - begin == 0 && int32_t(guest::LoadU32(kNet + 4)) == 1;
  }
  if (cleared) {
    waiting = 0;
    guest::StoreU32(kResult + 4, 0);
  } else {
    waiting = guest::LoadU32(kResult + 4);
  }
  if (int32_t(waiting) == -1) {
    return machine;
  }
  uint64_t r3 = lifted::Call(0x8214A728, A(c, {machine, dispatcher, 0, 0, 0, kResult})).r3;
  if (int32_t(r3) != 0) {
    return r3;
  }
  Call(0x8214B330, c, {4106});
  JumpTo(Screen9Pages(), 6);
  // The r3 the original leaves: the first slot's ring index before % 50.
  const schema::NetModeDispatcher d(dispatcher);
  r3 = uint64_t(d.ring_start()) + (uint64_t(d.ring_count()) + 1) - 1;
  PostRing(dispatcher, 37);
  PostRing(dispatcher, 40);
  return r3;
}

// (5, 1): once, when the sound bank 2 isn't loading, plays sound (2, 0) and
// sets +9684; then while +9640 is set runs the page: 0 MenuPage, 1
// sub_82263D80, 2 posts message 29, 5 ResultPage, 6 leaves the session
// (sub_82260800) when the network state is 4107.
uint64_t Screen9Pages5(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_822657D8 Type12Screen9::Run");
  const Cx c = Push(sp, r13, 128);
  const schema::NetMachine m(machine);
  uint64_t r3 = machine;
  if (int32_t(guest::LoadU32(m.unknown_9684_address())) == 0) {
    const uint32_t audio = guest::LoadU32(G::sound_manager_address());
    guest::StoreU32(c.sp + 80, 2);
    r3 = lifted::Call(guest::LoadU32(schema::AudioManagerVtable(lifted::VtableWord(audio))
                                         .is_bank_loading_address()),
                      A(c, {audio, c.sp + 80}))
             .r3;
    if ((uint32_t(r3) & 0xFF) == 0) {
      guest::StoreU32(c.sp + 88, 2);
      guest::StoreU32(c.sp + 84, 0);
      r3 = game::Sound::Play(A(c, {c.sp + 88, c.sp + 84})).r3;
      guest::StoreU32(m.unknown_9684_address(), 1);
      return r3;
    }
  }
  if (int32_t(guest::LoadU32(m.unknown_9640_address())) != 1) {
    return r3;
  }
  switch (Screen9Pages().page()) {
    case 0:
      return Screen9MenuPage(c.sp, r13, machine, dispatcher);
    case 1:
      return Call(0x82263D80, c, {machine, dispatcher});
    case 2:
      PostRing(dispatcher, 29);
      return r3;
    case 5:
      return Screen9ResultPage(c.sp, r13, machine, dispatcher);
    case 6:
      if (int32_t(guest::LoadU32(G::session_state_address())) == 4107) {
        return lifted::Call(0x82260800, A(c, {})).r3;
      }
      return r3;
    default:
      return r3;
  }
}

// --- Type12Screen6 (the machine at +57840; pages [0x82816154], menu
// [0x82816158], movie 38) ---

namespace {
FrontEndMenu Screen6Menu() { return G::screen6_menu(); }
PageObject Screen6Pages() { return G::screen6_pages(); }
}  // namespace

// A search started (page 1's quick or custom match): [0x826C7820] +88 = 0,
// the ranked flag from [0x82816110], +80's bit 16 set unless ranked, +84
// the controller, network state 9, +9652 = 0, page 4.
uint64_t Screen6StartSearch(uint32_t sp, uint64_t r13, uint32_t machine) {
  ITC_NATIVE_RUNNING("sub_82265930 Type12Screen6::StartSearch");
  const Cx c = Push(sp, r13, 112);
  const uint32_t controller = guest::LoadU32(G::player_controller_address());
  game::Players::SignedInSlot(A(c, {0}));
  guest::StoreU32(kNet + 88, 0);
  const uint32_t ranked = guest::LoadU32(0x82816110);
  guest::StoreU32(kRanked, ranked);
  uint32_t flags = guest::LoadU32(kNet + 80);
  flags = ranked == 1 ? (flags & ~16u) : (flags | 16u);
  guest::StoreU32(kNet + 80, flags);
  guest::StoreU32(kNet + 84, controller);
  const uint64_t r3 = Call(0x8214B330, c, {9});
  guest::StoreU32(schema::NetMachine(machine).unknown_9652_address(), 0);
  JumpTo(Screen6Pages(), 4);
  return r3;
}

// The create path's start: unranked, [0x826C72F4] = 1, +80's bit 16 set,
// sub_821495E8(1, 0), +9652 = 0, page 3.
uint64_t Screen6StartCreate(uint32_t sp, uint64_t r13, uint32_t machine) {
  ITC_NATIVE_RUNNING("sub_822659F0 Type12Screen6::StartCreate");
  const Cx c = Push(sp, r13, 96);
  guest::StoreU32(kRanked, 0);
  guest::StoreU32(0x826C72F4, 1);
  const uint32_t flags = guest::LoadU32(kNet + 80) | 16;
  guest::StoreU32(kNet + 80, flags);
  const uint64_t r3 = lifted::Call(0x821495E8, A(c, {1, 0, 0, 0, 0, 0, 0, flags})).r3;
  guest::StoreU32(machine + 9652, 0);
  JumpTo(Screen6Pages(), 3);
  return r3;
}

// Open (9, 12): page 4 when its movie is loaded (the page object reset),
// else state 1.
void Screen6Open(uint32_t machine) {
  ITC_NATIVE_RUNNING("sub_82265C58 Type12Screen6::Open");
  if (int32_t(guest::LoadU32(machine + 9608)) == 0) {
    guest::StoreU32(machine + 9604, 1);
    return;
  }
  JumpTo(Screen6Pages(), 0);
  guest::StoreU32(machine + 9604, 4);
}

// (5, 26): movie 38's animations finished.
uint64_t Screen6FinishMovie(uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_82265CA8 Type12Screen6::FinishMovie");
  const Cx c = Push(sp, r13, 96);
  return game::UiMovie::FinishAll(A(c, {guest::LoadU32(
                                           schema::UiMovieTableValue(uint32_t(FindMovie(c, 38).entry))
                                               .value_address())}))
      .r3;
}

// Leave (8, 3): posts the next screen's message (13 the mode again, 5 to
// the race from +9648, else by the menu's item: 0 to 2 13, 3 6, 4 14, 5 on
// the word below the caller's frame as the original reads it) and state 9.
void Screen6Leave(uint32_t sp, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_82265CE8 Type12Screen6::Leave");
  uint32_t message;
  if (int32_t(guest::LoadU32(machine + 9632)) == 1) {
    message = 13;
  } else if (int32_t(guest::LoadU32(machine + 9648)) == 1) {
    guest::StoreU32(guest::LoadU32(G::screen1_data_address()) + 8, 1);
    guest::StoreU32(G::sign_in_live_check_address(), 1);
    message = 5;
  } else {
    const uint32_t item = Screen6Menu().cursor();
    if (item < 3) {
      message = 13;
    } else if (item == 3) {
      guest::StoreU32(guest::LoadU32(G::screen1_data_address()) + 8, 0);
      message = 6;
    } else if (item < 5) {
      message = 14;
    } else {
      message = guest::LoadU32(sp - 16);  // never set: the stack's word
    }
  }
  PostRing(dispatcher, message);
  guest::StoreU32(machine + 9604, 9);
}

// The hub's look: movie 38's item 0 played and looped (unless active),
// group 1's nodes 0 shown and 1, 2, 10 hidden, its textures 4 to 7 (0, 0,
// 1, 1), the garage stage's draw word 0, its draw (0, 1) and command 14,
// then 86 and 85 played (85 looped) unless 85 is active.
uint64_t Screen6ShowHub(uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_82265E80 Type12Screen6::ShowHub");
  const Cx c = Push(sp, r13, 112);
  const uint32_t movie = FindMovie(c, 38).movie;
  if (int32_t(IsActive(c, movie, 0)) == 0) {
    Play(c, movie, 0);
    Loop(c, movie, 0);
  }
  ShowNode(c, movie, 1, 0);
  HideNode(c, movie, 1, 1);
  HideNode(c, movie, 1, 2);
  HideNode(c, movie, 1, 10);
  SetNodeTexture(c, movie, 1, 4, 0);
  SetNodeTexture(c, movie, 1, 5, 0);
  SetNodeTexture(c, movie, 1, 6, 1);
  SetNodeTexture(c, movie, 1, 7, 1);
  game::GarageStage::SetDrawWord(A(c, {Stage(), 0}));
  game::GarageStage::Draw(A(c, {Stage(), 0, 1}));
  game::GarageStage::Command(A(c, {Stage(), 14}));
  uint64_t r3 = IsActive(c, movie, 85);
  if (int32_t(r3) == 0) {
    Play(c, movie, 86, 1);
    Play(c, movie, 85);
    r3 = Loop(c, movie, 85);
  }
  return r3;
}

// Page 1: the match menu (5 items, the cursor into [0x82816114],
// [0x8281615C] 1 on accept): 0 quick match (message 16, dialog 10's word
// 0, page 2, sub_822603D8(0)), 1 to 3 step 10 to page 13, 4 the dialog
// (sub_822603D8(0), word 2, message 16, page 2); back to page 0 by step 4
// (the menu reset, its cursor from [0x82816110]); a move step 7 to page 1.
uint64_t Screen6MatchPage(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_82266028 Type12Screen6::MatchPage");
  const Cx c = Push(sp, r13, 144);
  const schema::NetMachine m(machine);
  game::Menu::Step(A(c, {guest::LoadU32(G::screen6_menu_address())}));
  uint64_t r3 = game::Menu::Pressed(A(c, {guest::LoadU32(G::screen6_menu_address()), 159})).r3;
  auto to_page_2 = [&] {
    const PageObject pages = Screen6Pages();
    const uint32_t page = pages.page();
    if (int32_t(page) != 2) {
      pages.set_previous_page(page);
    }
    pages.set_step(kNone);
    pages.set_queued_step(kNone);
    pages.set_page(2);
    guest::StoreU32(m.unknown_9640_address(), 0);
    guest::StoreU32(m.unknown_9652_address(), 0);
  };
  if (int32_t(r3) != 0) {
    r3 = game::MenuSound::Play(A(c, {0})).r3;
    guest::StoreU32(G::screen6_word_address(), 1);
    guest::StoreU32(0x82816114, Screen6Menu().cursor());
    const uint32_t item = Screen6Menu().cursor();
    if (item == 0) {
      guest::StoreU32(G::dialog10_word_address(), 0);
      // r6 to r9 as the original leaves them: the ring index, 0, 16, 2.
      const uint64_t index = NextRingIndex(dispatcher);
      PostRing(dispatcher, 16);
      to_page_2();
      r3 = Call(0x822603D8, c, {0, 0, 0, index, 0, 16, 2});
    } else if (item <= 3) {
      const PageObject pages = Screen6Pages();
      const uint32_t page = pages.page();
      if (int32_t(page) != 13) {
        pages.set_previous_page(page);
      }
      pages.set_step(10);
      pages.set_queued_step(kNone);
      pages.set_page(kNone);
      pages.set_next_page(13);
    } else if (item < 5) {
      r3 = Call(0x822603D8, c, {0});
      guest::StoreU32(G::dialog10_word_address(), 2);
      PostRing(dispatcher, 16);
      to_page_2();
    }
  } else {
    r3 = game::Menu::Pressed(A(c, {guest::LoadU32(G::screen6_menu_address()), 158})).r3;
    if (int32_t(r3) != 0) {
      r3 = game::MenuSound::Play(A(c, {2})).r3;
      guest::StoreU32(G::screen6_word_address(), 0);
      const PageObject pages = Screen6Pages();
      const uint32_t page = pages.page();
      if (int32_t(page) != 0) {
        pages.set_previous_page(page);
      }
      pages.set_queued_step(1);
      pages.set_next_page(0);
      pages.set_page(kNone);
      pages.set_step(4);
      ResetMenu(G::screen6_menu_address());
      const uint32_t cursor = guest::LoadU32(0x82816110);
      const FrontEndMenu menu = Screen6Menu();
      const uint32_t old = menu.cursor();
      menu.set_cursor(cursor);
      menu.set_previous(old);
    }
  }
  if (int32_t(Screen6Menu().moved()) != 0) {
    r3 = game::MenuSound::Play(A(c, {4})).r3;
    const PageObject pages = Screen6Pages();
    const uint32_t page = pages.page();
    if (int32_t(page) != 1) {
      pages.set_previous_page(page);
    }
    pages.set_queued_step(kNone);
    pages.set_next_page(1);
    pages.set_page(kNone);
    pages.set_step(7);
  }
  return r3;
}

// Page 9: joins search result 0 (quick match): dialog 10's word 1, message
// 16, page 5, +9640 and +9652 0, the controller into [0x826C7820] +84, the
// result's 60 bytes into the session info (0x826C7828), sub_82148FD8(0).
uint64_t Screen6JoinFirst(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_822662F0 Type12Screen6::JoinFirst");
  const Cx c = Push(sp, r13, 112);
  const schema::NetMachine m(machine);
  const uint32_t controller = guest::LoadU32(G::player_controller_address());
  game::Players::SignedInSlot(A(c, {0}));
  guest::StoreU32(G::dialog10_word_address(), 1);
  PostRing(dispatcher, 16);
  JumpTo(Screen6Pages(), 5);
  guest::StoreU32(m.unknown_9640_address(), 0);
  guest::StoreU32(m.unknown_9652_address(), 0);
  guest::StoreU8(0x826C6B0C, 0);
  guest::StoreU32(kNet + 84, controller);
  game::memcpy_825A7410(
      A(c, {kNet + 8, guest::LoadU32(guest::LoadU32(kSearchResults) + 4), 60}));
  return Call(0x82148FD8, c, {0});
}

// Page 2 (after page 1's quick match or item 4, sub_822603D8(0)): waits
// once (+9652) for the request: pending prints "Now Loading"; failed:
// network state 3, messages 37 and 40; else sub_822601F0(0) and page 7
// (the search, item 0 in [0x82816114]) or 6 (the create).
uint64_t Screen6WaitRequest(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_822663E0 Type12Screen6::WaitRequest");
  const Cx c = Push(sp, r13, 128);
  const schema::NetMachine m(machine);
  if (int32_t(guest::LoadU32(m.unknown_9652_address())) != 0) {
    return machine;
  }
  if (guest::LoadU32(kOverlapped) == 997) {
    return PrintPending(c);
  }
  if (OverlappedResult(c, 0x82266434) < 0) {
    Call(0x8214B330, c, {3});
    const schema::NetModeDispatcher d(dispatcher);
    const uint64_t r3 = uint64_t(d.ring_start()) + uint64_t(d.ring_count() + 1) - 1;
    PostRing(dispatcher, 37);
    PostRing(dispatcher, 40);
    guest::StoreU32(m.unknown_9652_address(), 1);
    return r3;
  }
  const uint64_t r3 = Call(0x822601F0, c, {0});
  const uint32_t page = int32_t(guest::LoadU32(0x82816114)) == 0 ? 7 : 6;
  const PageObject pages = Screen6Pages();
  const uint32_t old = pages.page();
  if (old != page) {
    pages.set_previous_page(old);
  }
  pages.set_queued_step(kNone);
  pages.set_step(kNone);
  pages.set_page(page);
  guest::StoreU32(m.unknown_9652_address(), 1);
  return r3;
}

// Page 3 (after StartCreate): waits once (+9652) for the request: pending
// prints "Now Loading"; then messages 37 and 39, or 40 when it failed
// (network state 3).
uint64_t Screen6WaitRequest2(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_82266548 Type12Screen6::WaitRequest2");
  const Cx c = Push(sp, r13, 128);
  const schema::NetMachine m(machine);
  if (int32_t(guest::LoadU32(m.unknown_9652_address())) != 0) {
    return machine;
  }
  if (guest::LoadU32(kOverlapped) == 997) {
    return PrintPending(c);
  }
  uint32_t message = 39;
  if (OverlappedResult(c, 0x8226659C) < 0) {
    Call(0x8214B330, c, {3});
    message = 40;
  }
  PostRing(dispatcher, 37);
  PostRing(dispatcher, message);
  guest::StoreU32(m.unknown_9652_address(), 1);
  return 0;
}

// Page 4: waits once (+9652) for the search: messages 37 and 39 (results)
// or 40 (failed or none).
uint64_t Screen6WaitSearch(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_82266658 Type12Screen6::WaitSearch");
  const Cx c = Push(sp, r13, 128);
  const schema::NetMachine m(machine);
  if (int32_t(guest::LoadU32(m.unknown_9652_address())) != 0) {
    return machine;
  }
  if (guest::LoadU32(kOverlapped) == 997) {
    return kOverlapped;
  }
  uint32_t message = 40;
  if (OverlappedResult(c, 0x82266690) >= 0 &&
      guest::LoadU32(guest::LoadU32(kSearchResults)) != 0) {
    message = 39;
  }
  PostRing(dispatcher, 37);
  PostRing(dispatcher, message);
  guest::StoreU32(m.unknown_9652_address(), 1);
  return 0;
}

// Page 5: waits for the join (sub_8214D7A0 each call): after 10 s from
// [0x826C72EC] gives up (network state 3, messages 37 and 40,
// sub_822606E8(0), [0x82816130] to [0x82816138] 0); on network state 4096
// messages 37 and 39. Once (+9652).
uint64_t Screen6WaitJoin(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_82266750 Type12Screen6::WaitJoin");
  const Cx c = Push(sp, r13, 144);
  const schema::NetMachine m(machine);
  if (int32_t(guest::LoadU32(m.unknown_9652_address())) != 0) {
    return machine;
  }
  lifted::Call(0x8214D7A0, A(c, {machine, dispatcher}));
  uint64_t r3 = game::GetTickCount(A(c, {})).r3;
  if (uint32_t(r3) - guest::LoadU32(0x826C72EC) > 10000) {
    guest::StoreU32(kNet + 88, 0);
    Call(0x8214B330, c, {3});
    PostRing(dispatcher, 37);
    PostRing(dispatcher, 40);
    guest::StoreU32(m.unknown_9652_address(), 1);
    r3 = 0;
    lifted::Call(0x822606E8, A(c, {0}));
    guest::StoreU32(0x82816130, 0);
    guest::StoreU32(0x82816134, 0);
    guest::StoreU32(0x82816138, 0);
  }
  if (int32_t(guest::LoadU32(G::session_state_address())) == 4096) {
    const schema::NetModeDispatcher d(dispatcher);
    r3 = uint64_t(d.ring_start()) + uint64_t(d.ring_count() + 1) - 1;
    PostRing(dispatcher, 37);
    PostRing(dispatcher, 39);
    guest::StoreU32(m.unknown_9652_address(), 1);
  }
  return r3;
}

// Step 0 (probably the screen's intro): the texts (group 5's 5, 6, 7: 300,
// 301, 115; the help text by item: 937, 938, none for 2, kept for 3 on),
// the help scrolled in, the cursor bar, 89 played and the fade in once;
// then runs the movie and answers 1 when the fades are done.
uint64_t Screen6Step0(uint32_t sp, uint64_t r13, uint32_t started) {
  ITC_NATIVE_RUNNING("sub_82266908 Type12Screen6::Step0");
  const Cx c = Push(sp, r13, 128);
  const uint32_t movie = FindMovie(c, 38).movie;
  if (int32_t(guest::LoadU32(started)) == 0) {
    SetText(c, movie, 5, 5, 300);
    SetText(c, movie, 5, 6, 301);
    SetText(c, movie, 5, 7, 115);
    const uint32_t item = Screen6Menu().cursor();
    if (item == 0) {
      SetText(c, movie, 2, 0, 937);
    } else if (item == 1) {
      SetText(c, movie, 2, 0, 938);
    } else if (item < 3) {
      ClearText(c, movie, 2, 0);
    }
    ScrollHelp(c, movie);
    CursorBar(c, movie, G::screen6_menu_address(), 5);
    Play(c, movie, 89);
    game::ScreenFades::FadeIn(A(c, {guest::LoadU32(G::fades_passes_address()), 0, 0, 0, 0}));
    guest::StoreU32(started, 1);
  }
  Run(c, movie, 0);
  return FadesDone();
}

// Step 1 (probably back from page 0's hub): items 17, 18 and 7 to 9
// finished, the help text by item (937, 938, 918), the help scrolled in,
// the cursor bar, 84 played and looped (unless active), the item's name
// played and looped; answers 1.
uint64_t Screen6Step1(uint32_t sp, uint64_t r13, uint32_t started) {
  ITC_NATIVE_RUNNING("sub_82266AC0 Type12Screen6::Step1");
  const Cx c = Push(sp, r13, 128);
  const uint32_t movie = FindMovie(c, 38).movie;
  if (int32_t(guest::LoadU32(started)) == 0) {
    Finish(c, movie, 17);
    Finish(c, movie, 18);
    for (int32_t i = 0; i < 3; i++) {
      Finish(c, movie, uint32_t(i + 7));
    }
    const uint32_t item = Screen6Menu().cursor();
    if (item < 3) {
      SetText(c, movie, 2, 0, item == 0 ? 937 : item == 1 ? 938 : 918);
    }
    ScrollHelp(c, movie);
    CursorBar(c, movie, G::screen6_menu_address(), 5);
    if (int32_t(IsActive(c, movie, 84)) == 0) {
      Play(c, movie, 84);
      Loop(c, movie, 84);
    }
    Play(c, movie, Screen6Menu().cursor() + 7);
    Loop(c, movie, Screen6Menu().cursor() + 7);
    guest::StoreU32(started, 1);
  }
  Run(c, movie, 0);
  return 1;
}

// Step 2 (a move on page 0): 17, 18 and the old item finished, the new
// item played and looped, the arrows, the help text by item (937, 938,
// 918), scrolled in; answers 1.
uint64_t Screen6Step2(uint32_t sp, uint64_t r13, uint32_t started) {
  ITC_NATIVE_RUNNING("sub_82266C80 Type12Screen6::Step2");
  const Cx c = Push(sp, r13, 128);
  const uint32_t movie = FindMovie(c, 38).movie;
  if (int32_t(guest::LoadU32(started)) == 0) {
    Finish(c, movie, 17);
    Finish(c, movie, 18);
    Finish(c, movie, Screen6Menu().previous() + 7);
    Play(c, movie, Screen6Menu().cursor() + 7);
    Loop(c, movie, Screen6Menu().cursor() + 7);
    MoveArrows(c, movie, G::screen6_menu_address(), 5);
    const uint32_t item = Screen6Menu().cursor();
    if (item < 3) {
      SetText(c, movie, 2, 0, item == 0 ? 937 : item == 1 ? 938 : 918);
    }
    ScrollHelp(c, movie);
    guest::StoreU32(started, 1);
  }
  Run(c, movie, 0);
  return 1;
}

// Step 3 (into page 1, the match menu): its texts (group 5 by the ranked
// pick [0x82816110]: 300 or 301; group 6: 302, 304, 303, 110, 309 unranked),
// the help text 939 + item, scrolled in, node (1, 1) shown, the pick's
// name finished, the cursor bar (group 6), 90 (ranked 93) played and the
// fade in when [0x8281615C] is 1; answers 1 when the movie's run answered
// 0, or (with [0x8281615C] 1) when the fades are done.
uint64_t Screen6Step3(uint32_t sp, uint64_t r13, uint32_t started) {
  ITC_NATIVE_RUNNING("sub_82266E68 Type12Screen6::Step3");
  const Cx c = Push(sp, r13, 144);
  const uint32_t movie = FindMovie(c, 38).movie;
  if (int32_t(guest::LoadU32(started)) == 0) {
    MatchTexts(c, movie);
    SetText(c, movie, 2, 0, Screen6Menu().cursor() + 939);
    ScrollHelp(c, movie);
    ShowNode(c, movie, 1, 1);
    Finish(c, movie, guest::LoadU32(kPick) + 7);
    CursorBar(c, movie, G::screen6_menu_address(), 6);
    Play(c, movie, int32_t(guest::LoadU32(kPick)) == 0 ? 90 : 93);
    if (int32_t(guest::LoadU32(G::screen6_word_address())) == 1) {
      game::ScreenFades::FadeIn(A(c, {guest::LoadU32(G::fades_passes_address()), 0, 0, 0, 0}));
    }
    guest::StoreU32(started, 1);
  }
  uint64_t r3 = uint32_t(Run(c, movie, 0)) == 0 ? 1 : 0;
  if (int32_t(guest::LoadU32(G::screen6_word_address())) == 1) {
    r3 = FadesDone();
  }
  return r3;
}

// Step 4 (back from page 1 to page 0): 46 to 50, 56 and 57 finished, page
// 0's texts (300, 301, 115), node (1, 1) hidden, the cursor bar (group 5)
// at the pick's row, 92 (player match 95) played; answers 1 when the
// movie's run answered 0.
uint64_t Screen6Step4(uint32_t sp, uint64_t r13, uint32_t started) {
  ITC_NATIVE_RUNNING("sub_822670D0 Type12Screen6::Step4");
  const Cx c = Push(sp, r13, 128);
  const uint32_t movie = FindMovie(c, 38).movie;
  if (int32_t(guest::LoadU32(started)) == 0) {
    for (uint32_t i = 0; i < 5; i++) {
      Finish(c, movie, i + 46);
    }
    Finish(c, movie, 56);
    Finish(c, movie, 57);
    SetText(c, movie, 5, 5, 300);
    SetText(c, movie, 5, 6, 301);
    SetText(c, movie, 5, 7, 115);
    HideNode(c, movie, 1, 1);
    CursorBar(c, movie, 0, 5);
    Play(c, movie, int32_t(guest::LoadU32(kPick)) == 0 ? 92 : 95);
    guest::StoreU32(started, 1);
  }
  return uint32_t(Run(c, movie, 0)) == 0 ? 1 : 0;
}

// Step 5 (into page 1 from page 0): page 1's texts, the help 939 + item,
// scrolled in, node (1, 1) shown, node (5, 6) at the float at 0x82001FB0,
// the cursor bar (group 6), 91 (player match 94) played, the fade in;
// answers 1 when the fades are done.
uint64_t Screen6Step5(uint32_t sp, uint64_t r13, uint32_t started) {
  ITC_NATIVE_RUNNING("sub_82267210 Type12Screen6::Step5");
  const Cx c = Push(sp, r13, 128);
  const uint32_t movie = FindMovie(c, 38).movie;
  if (int32_t(guest::LoadU32(started)) == 0) {
    MatchTexts(c, movie);
    SetText(c, movie, 2, 0, Screen6Menu().cursor() + 939);
    ScrollHelp(c, movie);
    ShowNode(c, movie, 1, 1);
    const uint32_t node = FindNode(c, movie, 5, 6);
    SetNodeY(node, LoadFloat(0x82001FB0));
    CursorBar(c, movie, G::screen6_menu_address(), 6);
    Play(c, movie, int32_t(guest::LoadU32(kPick)) == 0 ? 91 : 94);
    game::ScreenFades::FadeIn(A(c, {guest::LoadU32(G::fades_passes_address()), 0, 0, 0, 0}));
    guest::StoreU32(started, 1);
  }
  Run(c, movie, 0);
  return FadesDone();
}

// Step 6 (probably page 1's return from a sub-page): 84 played and looped
// (unless active), the item's name (46 + item) played and looped;
// answers 1.
uint64_t Screen6Step6(uint32_t sp, uint64_t r13, uint32_t started) {
  ITC_NATIVE_RUNNING("sub_82267470 Type12Screen6::Step6");
  const Cx c = Push(sp, r13, 128);
  const uint32_t movie = FindMovie(c, 38).movie;
  if (int32_t(guest::LoadU32(started)) == 0) {
    if (int32_t(IsActive(c, movie, 84)) == 0) {
      Play(c, movie, 84);
      Loop(c, movie, 84);
    }
    Play(c, movie, Screen6Menu().cursor() + 46);
    Loop(c, movie, Screen6Menu().cursor() + 46);
    guest::StoreU32(started, 1);
  }
  Run(c, movie, 0);
  return 1;
}

// Step 7 (a move on page 1; 5 items ranked, 4 in a player match): 56, 57
// and the old item (46 + item) finished, the new one played and looped,
// the arrows (56 up, 57 down; the wrap puts the cursor bar, group 6, at
// the float at 0x82000A34 or the item's row), the help 939 + item
// scrolled in; answers 1.
uint64_t Screen6Step7(uint32_t sp, uint64_t r13, uint32_t started) {
  ITC_NATIVE_RUNNING("sub_82267540 Type12Screen6::Step7");
  const Cx c = Push(sp, r13, 144);
  const uint32_t movie = FindMovie(c, 38).movie;
  const int32_t count = (guest::LoadU32(kPick) == 0 ? 1 : 0) + 4;
  if (int32_t(guest::LoadU32(started)) == 0) {
    Finish(c, movie, 56);
    Finish(c, movie, 57);
    Finish(c, movie, Screen6Menu().previous() + 46);
    Play(c, movie, Screen6Menu().cursor() + 46);
    Loop(c, movie, Screen6Menu().cursor() + 46);
    const FrontEndMenu menu = Screen6Menu();
    const int32_t moved = int32_t(menu.moved());
    if (moved == -1) {
      if (count - 1 == int32_t(menu.previous()) && int32_t(menu.cursor()) == 0) {
        const uint32_t node = FindNode(c, movie, 6, 0);
        SetNodeY(node, LoadFloat(0x82000A34));
      } else {
        Play(c, movie, 56);
      }
    } else if (moved == 1) {
      const uint32_t cursor = menu.cursor();
      if (int32_t(menu.previous()) == 0 && count - 1 == int32_t(cursor)) {
        const uint32_t node = FindNode(c, movie, 6, 0);
        SetNodeY(node, float(int32_t(cursor * 40)));
      } else {
        Play(c, movie, 57);
      }
    }
    SetText(c, movie, 2, 0, Screen6Menu().cursor() + 939);
    ScrollHelp(c, movie);
    guest::StoreU32(started, 1);
  }
  Run(c, movie, 0);
  return 1;
}

// Step 8 (probably the dialog's backdrop shown): node (1, 2) shown, its
// textures 8 and 9 (2, 8); answers 1.
uint64_t Screen6Step8(uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_82267738 Type12Screen6::Step8");
  const Cx c = Push(sp, r13, 112);
  const uint32_t movie = FindMovie(c, 38).movie;
  ShowNode(c, movie, 1, 2);
  SetNodeTexture(c, movie, 1, 8, 2);
  SetNodeTexture(c, movie, 1, 9, 8);
  Run(c, movie, 0);
  return 1;
}

// Step 9 (probably the backdrop hidden): node (1, 2) hidden; answers 1.
uint64_t Screen6Step9(uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_822677C0 Type12Screen6::Step9");
  const Cx c = Push(sp, r13, 112);
  const uint32_t movie = FindMovie(c, 38).movie;
  HideNode(c, movie, 1, 2);
  Run(c, movie, 0);
  return 1;
}

// Step 10 (leaving for another screen): the fade out once; answers 1 when
// the fades are done.
uint64_t Screen6Step10(uint32_t sp, uint64_t r13, uint32_t started) {
  ITC_NATIVE_RUNNING("sub_82267820 Type12Screen6::Step10");
  const Cx c = Push(sp, r13, 112);
  const uint32_t movie = FindMovie(c, 38).movie;
  if (int32_t(guest::LoadU32(started)) == 0) {
    game::ScreenFades::FadeOut(A(c, {guest::LoadU32(G::fades_out_address()), 0, 0, 0, 0}));
    guest::StoreU32(started, 1);
  }
  Run(c, movie, 0);
  return FadesDone();
}

// Page 1's nodes: group 1's 0 and 1 shown, 2 and 10 hidden, textures 4 to
// 7 (0, 0, 1, 1).
uint64_t Screen6ShowMatchNodes(uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_822678D0 Type12Screen6::ShowMatchNodes");
  const Cx c = Push(sp, r13, 112);
  const uint32_t movie = FindMovie(c, 38).movie;
  ShowNode(c, movie, 1, 0);
  ShowNode(c, movie, 1, 1);
  HideNode(c, movie, 1, 2);
  HideNode(c, movie, 1, 10);
  SetNodeTexture(c, movie, 1, 4, 0);
  SetNodeTexture(c, movie, 1, 5, 0);
  SetNodeTexture(c, movie, 1, 6, 1);
  return SetNodeTexture(c, movie, 1, 7, 1);
}

// Page 0's nodes: group 1's 0 shown, 1, 2 and 10 hidden, textures 4 and 5
// (0, 0).
uint64_t Screen6ShowMenuNodes(uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_822679A0 Type12Screen6::ShowMenuNodes");
  const Cx c = Push(sp, r13, 112);
  const uint32_t movie = FindMovie(c, 38).movie;
  ShowNode(c, movie, 1, 0);
  HideNode(c, movie, 1, 1);
  HideNode(c, movie, 1, 2);
  HideNode(c, movie, 1, 10);
  SetNodeTexture(c, movie, 1, 4, 0);
  return SetNodeTexture(c, movie, 1, 5, 0);
}

// Update (5, 0): runs the page object's step (0 to 10: Step0 to Step10;
// their r4 the page object's +24) and on its 1 moves on; with no step, runs
// the movie unless on page 13. Then the garage stage: with +9656 set and
// the car's model reloaded (CarModels::BlockOf of screen 1's data +844),
// screen 1's car (+832, 1,884 bytes) is made (Car::Init, its +3888 bit 1,
// Car::Refresh) and set on the stage (draw word 1, the plates
// [0x82816E40], its +832 half) and +9656 cleared; else the stage drawn
// (0, 1). When the stage is idle, 85 finished and 87 played.
uint64_t Screen6Update(uint32_t sp, uint64_t r13, uint32_t machine) {
  ITC_NATIVE_RUNNING("sub_82267A48 Type12Screen6::Update");
  const Cx c = Push(sp, r13, 4064);
  const Found found = FindMovie(c, 38);
  const uint32_t movie = found.movie;
  uint64_t r3 = found.entry;
  const PageObject pages = Screen6Pages();
  const uint32_t started = pages.address + 24;
  const uint32_t step = pages.step();
  if (step == kNone) {
    if (int32_t(pages.page()) != 13) {
      r3 = Run(c, movie, 0);
    }
  } else if (step > 10) {
    EndStep(pages);
  } else {
    switch (step) {
      case 0: r3 = Screen6Step0(c.sp, r13, started); break;
      case 1: r3 = Screen6Step1(c.sp, r13, started); break;
      case 2: r3 = Screen6Step2(c.sp, r13, started); break;
      case 3: r3 = Screen6Step3(c.sp, r13, started); break;
      case 4: r3 = Screen6Step4(c.sp, r13, started); break;
      case 5: r3 = Screen6Step5(c.sp, r13, started); break;
      case 6: r3 = Screen6Step6(c.sp, r13, started); break;
      case 7: r3 = Screen6Step7(c.sp, r13, started); break;
      case 8: r3 = Screen6Step8(c.sp, r13); break;
      case 9: r3 = Screen6Step9(c.sp, r13); break;
      default: r3 = Screen6Step10(c.sp, r13, started); break;
    }
    if (int32_t(r3) != 0) {
      EndStep(Screen6Pages());
    }
  }
  const uint32_t stage = Stage();
  bool made = false;
  if (int32_t(guest::LoadU32(machine + 9656)) == 1) {
    const uint32_t block = uint32_t(
        game::CarModels::BlockOf(A(c, {guest::LoadU32(guest::LoadU32(G::screen1_data_address()) + 844)}))
            .r3);
    r3 = game::GarageStage::ReloadModel(A(c, {stage, block})).r3;
    if (int32_t(r3) == 1) {
      const uint32_t car = c.sp + 96;
      game::Car::Init(A(c, {car}));
      game::memcpy_825A7410(A(c, {car, guest::LoadU32(G::screen1_data_address()) + 832, 1884}));
      guest::StoreU32(car + 3888, guest::LoadU32(car + 3888) | 1);
      game::Car::Refresh(A(c, {car}));
      game::GarageStage::SetDrawWord(A(c, {stage, 1}));
      game::GarageStage::SetPlates(A(c, {stage, guest::LoadU32(0x82816E40)}));
      const int16_t kind = int16_t(guest::LoadU16(guest::LoadU32(G::screen1_data_address()) + 832));
      r3 = game::GarageStage::SetCar(A(c, {stage, car, uint64_t(int64_t(kind))})).r3;
      guest::StoreU32(machine + 9656, 0);
      made = true;
    }
  }
  if (!made) {
    r3 = game::GarageStage::Draw(A(c, {stage, 0, 1})).r3;
  }
  if (int32_t(guest::LoadU32(machine + 9656)) == 0) {
    r3 = game::GarageStage::IsBusy(A(c, {Stage()})).r3;
    if (int32_t(r3) == 0) {
      r3 = IsActive(c, movie, 85);
      if (int32_t(r3) == 1) {
        Finish(c, movie, 85);
        r3 = Play(c, movie, 87);
      }
    }
  }
  return r3;
}

// Enter (4, 1): the garage car's model made when unclaimed (MakeModel of
// screen 1's data +844's block), +9656 1 (the car set on the stage by
// Update), the hub's look, the machine's words; then by [0x8281615C]:
// 0 page 0 by step 0 (step 1 queued, the menu reset), 1 page 1 by step 5
// (step 6 queued; the menu's 4 or 3 items, its cursor from [0x82816114]).
uint64_t Screen6Enter(uint32_t sp, uint64_t r13, uint32_t machine) {
  ITC_NATIVE_RUNNING("sub_82267CD0 Type12Screen6::Enter");
  const Cx c = Push(sp, r13, 112);
  const schema::CarMakersNetMachine m(machine);
  const uint32_t index = guest::LoadU32(schema::GarageStage(Stage()).index_address());
  if (int32_t(guest::LoadU32(schema::GarageStage(index).model_claimed_address())) == 0) {
    const uint32_t block = uint32_t(
        game::CarModels::BlockOf(A(c, {guest::LoadU32(guest::LoadU32(G::screen1_data_address()) + 844)}))
            .r3);
    game::GarageStage::MakeModel(A(c, {Stage(), block, 1}));
  }
  guest::StoreU32(m.unknown_9656_address(), 1);
  const uint64_t r3 = Screen6ShowHub(c.sp, r13);
  guest::StoreU32(m.unknown_9640_address(), 1);
  guest::StoreU32(m.unknown_9648_address(), 0);
  guest::StoreU32(m.back_address(), 0);
  guest::StoreU32(m.unknown_9628_address(), 0);
  guest::StoreU32(m.leave_address(), 0);
  guest::StoreU32(m.unknown_9652_address(), 0);
  guest::StoreU32(m.shown_address(), 0);
  const uint32_t word = guest::LoadU32(G::screen6_word_address());
  if (word == 0) {
    const PageObject pages = Screen6Pages();
    const uint32_t page = pages.page();
    if (int32_t(page) != 0) {
      pages.set_previous_page(page);
    }
    pages.set_step(0);
    pages.set_queued_step(1);
    pages.set_next_page(0);
    pages.set_page(kNone);
    ResetMenu(G::screen6_menu_address());
  } else if (word == 1) {
    const bool ranked = int32_t(guest::LoadU32(kPick)) == 0;
    const uint32_t menu = guest::LoadU32(G::screen6_menu_address());
    for (const uint32_t offset : {12u, 0u, 4u, 8u, 40u, 48u, 52u, 36u, 64u, 24u, 28u, 32u}) {
      guest::StoreU32(menu + offset, 0);
    }
    guest::StoreU32(menu + 20, 1);
    guest::StoreU32(menu + 16, ranked ? 4 : 3);  // its items (probably)
    const uint32_t cursor = guest::LoadU32(0x82816114);
    const FrontEndMenu again = Screen6Menu();
    const uint32_t old = again.cursor();
    again.set_cursor(cursor);
    again.set_previous(old);
    const PageObject pages = Screen6Pages();
    const uint32_t page = pages.page();
    if (int32_t(page) != 1) {
      pages.set_previous_page(page);
    }
    pages.set_next_page(1);
    pages.set_step(5);
    pages.set_queued_step(6);
    pages.set_page(kNone);
  }
  return r3;
}

// Message 38 (5, 38; probably a dialog closed or the session's end): with
// +9624, +9632, +9628 or +9636 set, pages 8 and 10 to 12 go back to page
// 1 by step 9 (10 to 12 with the menu reset to 4 or 3 items); else with
// +9644 set the page leaves by its step (0, 3, 5 step 10 to page 13, 0
// also setting +9648; 4 step 8 to page 8; 8 step 9 to page 9; 10 to 12
// step 9 to page 1), without it 0 shows page 0's nodes, 2 and 3 go to
// page 10, 4 to 11, 5 to 12, 8 back to page 1 by step 9. +9640 1 and
// +9652 0.
uint64_t Screen6Message38(uint32_t sp, uint64_t r13, uint32_t machine) {
  ITC_NATIVE_RUNNING("sub_82267EA0 Type12Screen6::Message38");
  const Cx c = Push(sp, r13, 112);
  uint64_t r3 = machine;
  auto get = [machine](uint32_t offset) { return int32_t(guest::LoadU32(machine + offset)); };
  // The step to `next` by `step` (page -1, no queued step).
  auto leave = [](PageObject p, uint32_t step, uint32_t next) {
    const uint32_t page = p.page();
    if (page != next) {
      p.set_previous_page(page);
    }
    p.set_step(step);
    p.set_queued_step(kNone);
    p.set_next_page(next);
    p.set_page(kNone);
  };
  // Straight to `target` (no step).
  auto jump = [](PageObject p, uint32_t target) {
    const uint32_t page = p.page();
    if (page != target) {
      p.set_previous_page(page);
    }
    p.set_page(target);
    p.set_step(kNone);
    p.set_queued_step(kNone);
  };
  if (get(9624) == 1 || get(9632) == 1 || get(9628) == 1 || get(9636) == 1) {
    const int32_t page = int32_t(Screen6Pages().page());
    if (page == 0) {
      guest::StoreU32(machine + 9640, 1);
      guest::StoreU32(machine + 9652, 0);
    } else if (page == 8) {
      guest::StoreU32(machine + 9652, 0);
      guest::StoreU32(machine + 9640, 1);
      const PageObject p = Screen6Pages();
      const uint32_t old = p.page();
      if (int32_t(old) != 1) {
        p.set_previous_page(old);
      }
      p.set_next_page(1);
      p.set_queued_step(kNone);
      p.set_step(9);
      p.set_page(kNone);
    } else if (uint32_t(page - 10) <= 2) {
      guest::StoreU32(machine + 9640, 1);
      guest::StoreU32(machine + 9652, 0);
      const PageObject p = Screen6Pages();
      const uint32_t old = p.page();
      if (int32_t(old) != 1) {
        p.set_previous_page(old);
      }
      p.set_next_page(1);
      p.set_queued_step(kNone);
      p.set_page(kNone);
      p.set_step(9);
      const bool ranked = int32_t(guest::LoadU32(kPick)) == 0;
      const uint32_t menu = guest::LoadU32(G::screen6_menu_address());
      guest::StoreU32(menu + 12, 0);
      guest::StoreU32(menu + 20, 1);
      for (const uint32_t offset : {0u, 4u, 8u, 40u, 48u, 52u, 36u, 64u, 24u, 28u, 32u}) {
        guest::StoreU32(menu + offset, 0);
      }
      guest::StoreU32(menu + 16, ranked ? 4 : 3);
    }
    return r3;
  }
  const bool leaving = get(9644) == 1;
  const PageObject p = Screen6Pages();
  const int32_t page = int32_t(p.page());
  if (leaving) {
    if (page == 0) {
      const uint32_t old = p.page();
      if (int32_t(old) != 13) {
        p.set_previous_page(old);
      }
      p.set_queued_step(kNone);
      p.set_step(10);
      p.set_next_page(13);
      p.set_page(kNone);
      guest::StoreU32(machine + 9648, 1);
    } else if (page == 3 || page == 5) {
      leave(p, 10, 13);
    } else if (page == 4) {
      leave(p, 8, 8);
    } else if (page == 8) {
      leave(p, 9, 9);
    } else if (uint32_t(page - 10) <= 2) {
      leave(p, 9, 1);
    }
  } else {
    if (page == 0) {
      r3 = Screen6ShowMenuNodes(c.sp, r13);
    } else if (page > 1) {
      if (page <= 3) {
        jump(p, 10);
      } else if (page == 4) {
        jump(p, 11);
      } else if (page == 5) {
        jump(p, 12);
      } else if (page == 8) {
        leave(p, 9, 1);
      }
    }
  }
  guest::StoreU32(machine + 9640, 1);
  guest::StoreU32(machine + 9652, 0);
  return r3;
}

// Page 0's menu (ranked match, player match, back): a move steps 2 on page
// 0; accept stores the item in [0x82816110] and on 0 or 1 goes to page 1
// by step 3 (step 6 queued; the menu reset to 4 or 3 items), on 2 posts
// message 19 (dialog 13, reason 0) and shows page 1's nodes; back moves the
// cursor to item 2 by step 1.
uint64_t Screen6MenuPage(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_822681D0 Type12Screen6::MenuPage");
  const Cx c = Push(sp, r13, 112);
  game::Menu::Step(A(c, {guest::LoadU32(G::screen6_menu_address())}));
  uint64_t r3 = guest::LoadU32(G::screen6_menu_address());
  if (int32_t(FrontEndMenu(uint32_t(r3)).moved()) != 0) {
    r3 = game::MenuSound::Play(A(c, {4})).r3;
    const PageObject p = Screen6Pages();
    const uint32_t page = p.page();
    if (int32_t(page) != 0) {
      p.set_previous_page(page);
    }
    p.set_queued_step(kNone);
    p.set_step(2);
    p.set_next_page(0);
    p.set_page(kNone);
    return r3;
  }
  r3 = game::Menu::Pressed(A(c, {r3, 159})).r3;
  if (int32_t(r3) != 0) {
    r3 = game::MenuSound::Play(A(c, {0})).r3;
    const uint32_t cursor = Screen6Menu().cursor();
    guest::StoreU32(kPick, cursor);
    const uint32_t item = Screen6Menu().cursor();
    if (item < 2) {
      const PageObject p = Screen6Pages();
      const uint32_t page = p.page();
      if (int32_t(page) != 1) {
        p.set_previous_page(page);
      }
      p.set_step(3);
      p.set_queued_step(6);
      p.set_next_page(1);
      p.set_page(kNone);
      ResetMenu(G::screen6_menu_address(), item == 0 ? 4 : 3);
    } else if (item == 2) {
      guest::StoreU32(G::dialog13_reason_address(), 0);
      PostRing(dispatcher, 19);
      r3 = Screen6ShowMatchNodes(c.sp, r13);
      guest::StoreU32(schema::NetMachine(machine).unknown_9640_address(), 0);
    }
    return r3;
  }
  r3 = game::Menu::Pressed(A(c, {guest::LoadU32(G::screen6_menu_address()), 158})).r3;
  if (int32_t(r3) != 0) {
    r3 = game::MenuSound::Play(A(c, {2})).r3;
    if (int32_t(Screen6Menu().cursor()) != 2) {
      const PageObject p = Screen6Pages();
      const uint32_t page = p.page();
      if (int32_t(page) != 0) {
        p.set_previous_page(page);
      }
      p.set_queued_step(kNone);
      p.set_step(1);
      p.set_next_page(0);
      p.set_page(kNone);
      const FrontEndMenu menu = Screen6Menu();
      const uint32_t old = menu.cursor();
      menu.set_cursor(2);
      menu.set_previous(old);
    }
  }
  return r3;
}

// Run (5, 1): unless +9624 is set, runs the page: with +9640 set, 0
// MenuPage, 1 MatchPage, 9 JoinFirst, 8 message 17 ([0x82816140] 0), 10
// and 11 message 18 (dialog 12, reason 0), 12 message 18 (reason 1), 13
// message 26 (17 and 18 clear +9640); without it, 2 WaitRequest, 3
// WaitRequest2, 4 WaitSearch, 5 WaitJoin, 6 StartCreate, 7 StartSearch.
// A leaf with tail calls: the pages get the caller's stack pointer.
uint64_t Screen6Run(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_82268720 Type12Screen6::Run");
  const schema::NetMachine m(machine);
  if (int32_t(guest::LoadU32(m.back_address())) == 1) {
    return machine;
  }
  const bool menus = int32_t(guest::LoadU32(m.unknown_9640_address())) == 1;
  const int32_t page = int32_t(Screen6Pages().page());
  if (!menus) {
    switch (page) {
      case 2: return Screen6WaitRequest(sp, r13, machine, dispatcher);
      case 3: return Screen6WaitRequest2(sp, r13, machine, dispatcher);
      case 4: return Screen6WaitSearch(sp, r13, machine, dispatcher);
      case 5: return Screen6WaitJoin(sp, r13, machine, dispatcher);
      case 6: return Screen6StartCreate(sp, r13, machine);
      case 7: return Screen6StartSearch(sp, r13, machine);
      default: return machine;
    }
  }
  uint32_t message;
  switch (page) {
    case 0:
      return Screen6MenuPage(sp, r13, machine, dispatcher);
    case 1:
      return Screen6MatchPage(sp, r13, machine, dispatcher);
    case 9:
      return Screen6JoinFirst(sp, r13, machine, dispatcher);
    case 8:
      guest::StoreU32(0x82816140, 0);
      message = 17;
      break;
    case 10:
    case 11:
      guest::StoreU32(G::dialog12_reason_address(), 0);
      message = 18;
      break;
    case 12:
      guest::StoreU32(G::dialog12_reason_address(), 1);
      message = 18;
      break;
    case 13:
      PostRing(dispatcher, 26);
      return machine;
    default:
      return machine;
  }
  PostRing(dispatcher, message);
  guest::StoreU32(m.unknown_9640_address(), 0);
  return machine;
}

// --- Type12Screen7 (the machine at +67500; pages [0x82816160], menu
// [0x82816164], movie 39) ---

namespace {
FrontEndMenu Screen7Menu() { return G::screen7_menu(); }
PageObject Screen7Pages() { return G::screen7_pages(); }
}  // namespace

// Page 11: the custom match's search (network state 8) with screen 7's
// settings: the game mode (+9688) into [0x826C727C], sub_82260170(+9692)
// into [0x826C7280], [0x82816124] into [0x826C72C0] and scaled by the
// floats at 0x82001070 and 0x820029D4 (truncated) into [0x826C72C8] and
// [0x826C72D0], +9684 into [0x826C728C]; page 8.
uint64_t Screen7Search(uint32_t sp, uint64_t r13, uint32_t machine) {
  ITC_NATIVE_RUNNING("sub_82268928 Type12Screen7::Search");
  const Cx c = Push(sp, r13, 144);
  const schema::NetMachine m(machine);
  const uint32_t controller = guest::LoadU32(G::player_controller_address());
  game::Players::SignedInSlot(A(c, {0}));
  guest::StoreU32(0x826C7318 + 8, 0);
  guest::StoreU32(kNet + 88, 0);
  guest::StoreU32(kRanked, guest::LoadU32(kPick));
  guest::StoreU32(0x826C727C, guest::LoadU32(m.unknown_9688_address()));
  const uint32_t setting =
      uint32_t(lifted::Call(0x82260170, A(c, {guest::LoadU32(m.unknown_9692_address())})).r3);
  guest::StoreU32(0x826C7280, setting);
  guest::StoreU32(0x826C7284, 0);
  SetRankedFlags(guest::LoadU32(kRanked));
  const int64_t value = int32_t(guest::LoadU32(0x82816124));
  guest::StoreU64(0x826C72C0, uint64_t(value));
  const double converted = game::__ultod(A(c, {uint64_t(value)})).f1;
  lifted::ScalarFloatMode();
  const double v = double(float(converted));
  const double low = double(float(v * double(LoadFloat(0x82001070))));
  const double high = double(float(v * double(LoadFloat(0x820029D4))));
  guest::StoreU32(c.sp + 80, uint32_t(Fctiwz(low)));
  const int64_t low_word = int32_t(guest::LoadU32(c.sp + 80));
  guest::StoreU32(c.sp + 80, uint32_t(Fctiwz(high)));
  guest::StoreU64(0x826C72C8, uint64_t(low_word));
  guest::StoreU64(0x826C72D0, uint64_t(int64_t(int32_t(guest::LoadU32(c.sp + 80)))));
  guest::StoreU32(kNet + 84, controller);
  guest::StoreU32(0x826C728C, guest::LoadU32(m.unknown_9684_address()));
  const uint64_t r3 = Call(0x8214B330, c, {8});
  JumpTo(Screen7Pages(), 8);
  guest::StoreU32(m.unknown_9644_address(), 0);
  guest::StoreU32(m.unknown_9648_address(), 0);
  return r3;
}

// Page 12: creates the session (network state 5) with screen 7's host
// settings (+9688 the game mode, sub_82260170(+9692), +9696) and the
// host's per-user values (the user table's +332, +348, +364, its gamertag
// at +14 through WideCharToMultiByte as two big-endian 8-byte words, its
// XUID at +144), [0x82816124], the start time ([0x826C72EC]); page 9.
uint64_t Screen7Create(uint32_t sp, uint64_t r13, uint32_t machine) {
  ITC_NATIVE_RUNNING("sub_82268A78 Type12Screen7::Create");
  const Cx c = Push(sp, r13, 208);
  const schema::NetMachine m(machine);
  const uint32_t controller = guest::LoadU32(G::player_controller_address());
  const uint32_t slot = uint32_t(game::Players::SignedInSlot(A(c, {0})).r3);
  guest::StoreU32(kNet + 88, 0);
  if (int32_t(guest::LoadU32(kPick)) == 1) {
    guest::StoreU32(kRanked, 1);
  } else {
    guest::StoreU32(kRanked, 0);
  }
  SetRankedFlags(int32_t(guest::LoadU32(kPick)) == 1 ? 1 : 0);
  guest::StoreU32(0x826C727C, guest::LoadU32(m.unknown_9688_address()));
  const uint32_t setting =
      uint32_t(lifted::Call(0x82260170, A(c, {guest::LoadU32(m.unknown_9692_address())})).r3);
  const uint32_t name = c.sp + 80;
  guest::StoreU32(0x826C7280, setting);
  guest::StoreU64(name + 0, 0);
  guest::StoreU64(name + 8, 0);
  const uint32_t points = guest::LoadU32(kUsers + 332 + slot * 4);
  guest::StoreU32(0x826C7284, 0);
  const int64_t value = int32_t(guest::LoadU32(0x82816124));
  guest::StoreU32(0x826C72E8, guest::LoadU32(m.unknown_9696_address()));
  guest::StoreU64(0x826C72C0, uint64_t(value));
  guest::StoreU64(0x826C72A0, points);
  guest::StoreU64(0x826C7290, guest::LoadU32(kUsers + 348 + slot * 4));
  guest::StoreU64(0x826C7298, guest::LoadU32(kUsers + 364 + slot * 4));
  game::WideCharToMultiByte(
      A(c, {0, 0, kUsers + 14 + slot * 32, ~uint64_t(0), name, 16, 0, 0}));
  // The 16 bytes as two words, each byte sign-extended and added as the
  // original's shifts do.
  auto word = [](uint32_t at) {
    uint64_t v = 0;
    for (uint32_t k = 0; k < 8; k++) {
      v = (v << 8) + uint64_t(int64_t(int8_t(guest::LoadU8(at + k))));
    }
    return v;
  };
  const uint64_t first = word(name);
  const uint64_t second = word(name + 8);
  guest::StoreU64(0x826C72A8, first);
  guest::StoreU64(0x826C72B0, second);
  guest::StoreU64(0x826C72B8, guest::LoadU64(kUsers + 144 + slot * 8));
  const uint32_t now = uint32_t(game::GetTickCount(A(c, {})).r3);
  guest::StoreU32(kNet + 84, controller);
  guest::StoreU32(0x826C72EC, now);
  guest::StoreU8(0x826C6B0C, 0);
  const uint64_t r3 = Call(0x8214B330, c, {5});
  JumpTo(Screen7Pages(), 9);
  guest::StoreU32(m.unknown_9644_address(), 0);
  guest::StoreU32(m.unknown_9648_address(), 0);
  return r3;
}

// Open (9, 13): page 0 when its movie is loaded (state 4), else state 1.
void Screen7Open(uint32_t machine) {
  ITC_NATIVE_RUNNING("sub_82268FC8 Type12Screen7::Open");
  if (int32_t(guest::LoadU32(machine + 9608)) == 0) {
    guest::StoreU32(machine + 9604, 1);
    return;
  }
  JumpTo(Screen7Pages(), 0);
  guest::StoreU32(machine + 9604, 4);
}

// (5, 27): movie 39's animations finished.
uint64_t Screen7FinishMovie(uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_82269710 Type12Screen7::FinishMovie");
  const Cx c = Push(sp, r13, 96);
  return game::UiMovie::FinishAll(A(c, {FindMovie(c, 39).movie})).r3;
}

// Leave (8, 3): message 12 (back to screen 6, [0x8281615C] 1) or, with
// +9720 set, 6 (screen 1's data +8 cleared); state 9. The slot's words
// written last to first, as the original.
void Screen7Leave(uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_82269750 Type12Screen7::Leave");
  uint32_t message;
  if (int32_t(guest::LoadU32(machine + 9720)) == 0) {
    guest::StoreU32(G::screen6_word_address(), 1);
    message = 12;
  } else {
    message = 6;
    guest::StoreU32(guest::LoadU32(G::screen1_data_address()) + 8, 0);
  }
  const schema::NetModeDispatcher d(dispatcher);
  const uint32_t count = d.ring_count() + 1;
  const uint32_t start = d.ring_start();
  d.set_ring_count(count);
  const game_modes::RingSlot slot{d.ring() + 12 * ((start + count - 1) % 50)};
  slot.set_arg1(0);
  slot.set_arg0(0);
  slot.set_id(message);
  guest::StoreU32(machine + 9604, 9);
}

// The network race's set-up: the race data reset, its stages cleared,
// +0xA3AF0 6 and +0xA3AF4 8, the route from [0x826C6B14] (1 to 5, else 0;
// Race::SetRoute(route, 48)), sub_820FF968(0); the two racers by side
// ([0x826C7820] +4): our car (screen 1's data +832, its +3892 from the save
// data's +0x1F870) and the peer's (sub_82260468's record), each made
// (Car::Init, the copy, Car::Refresh) and added (Race::AddRacer, the float
// at 0x82000A34; r5 1 for the peer's); sub_820FF918(0), sub_820FFAB0(stages,
// 1); [0x826C7280] * 2 + 3 stages (two stage racers and the route each,
// Race::AddStage(0)); Race::PlaceRacers. A 19,536-byte frame (its stack
// probes read as the original).
uint64_t Screen7SetUpRace(uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_82269018 Type12Screen7::SetUpRace");
  for (uint32_t probe = 4096; probe <= 16384; probe += 4096) {
    guest::LoadU64(sp - probe);
  }
  const Cx c = Push(sp, r13, 19536);
  game::RaceData::ResetGlobal(A(c, {}));
  constexpr uint32_t kStages = 0x59620;  // the race data's stages
  game::Stages::Clear(A(c, {guest::LoadU32(G::race_data_address()) + kStages}));
  guest::StoreU32(guest::LoadU32(G::race_data_address()) + 0xA3AF0, 6);
  guest::StoreU32(guest::LoadU32(G::race_data_address()) + 0xA3AF4, 8);
  const uint32_t course = guest::LoadU32(0x826C6B14);
  const uint32_t route = (course >= 1 && course <= 5) ? course : 0;
  game::Race::SetRoute(A(c, {route, 48}));
  lifted::entry::e820FF968(A(c, {0}));
  const int32_t side = int32_t(guest::LoadU32(kNet + 4));
  constexpr uint32_t kSaveWord = 0x1F870;  // the save data's word copied into the car's +3892
  const float scale = LoadFloat(0x82000A34);
  const double f31 = double(scale);
  // Our car at `car` (its +3892 at `word`); the peer's at `car` through +80.
  auto ours = [&](uint32_t car) {
    game::Car::Init(A(c, {car}));
    const uint32_t save = uint32_t(game::SaveData::Of(A(c, {0})).r3);
    guest::StoreU32(car + 3892, guest::LoadU32(save + kSaveWord));
    game::memcpy_825A7410(A(c, {car, guest::LoadU32(G::screen1_data_address()) + 832, 1884}));
    game::Car::Refresh(A(c, {car}));
    game::Race::AddRacer(A(c, {car, 0, 0, 0}, f31));
  };
  auto peer = [&](uint32_t car) {
    const uint32_t record = uint32_t(lifted::Call(0x82260468, A(c, {c.sp + 13680})).r3);
    game::memcpy_825A7410(A(c, {c.sp + 80, record, 1884}));
    game::Car::Init(A(c, {car}));
    game::memcpy_825A7410(A(c, {car, c.sp + 80, 1884}));
    game::Car::Refresh(A(c, {car}));
    game::Race::AddRacer(A(c, {car, 0, 1, 0}, f31));
  };
  if (side != 0) {
    ours(c.sp + 1968);
    peer(c.sp + 15568);
  } else {
    peer(c.sp + 9776);
    ours(c.sp + 5872);
  }
  lifted::entry::e820FF918(A(c, {0}));
  lifted::entry::e820FFAB0(A(c, {guest::LoadU32(G::race_data_address()) + kStages, 1}));
  uint64_t count = uint64_t(uint32_t(guest::LoadU32(0x826C7280) << 1)) + 3;
  if (int32_t(count) > 0) {
    do {
      const uint64_t all = ~uint64_t(0);
      game::Stages::AddRacer(A(c, {guest::LoadU32(G::race_data_address()) + kStages, 0, 2, all}));
      game::Stages::AddRacer(A(c, {guest::LoadU32(G::race_data_address()) + kStages, 1, 2, all}));
      game::Stages::SetRoute(
          A(c, {guest::LoadU32(G::race_data_address()) + kStages, route, 48, all}));
      game::Race::AddStage(A(c, {0}));
      count--;
    } while (int32_t(count) != 0);
  }
  return game::Race::PlaceRacers(A(c, {})).r3;
}

// Page 2: the host settings with the last row an OK/back toggle (+9700):
// player 1's pad ([0x826BAB80] + controller * 8: +0 its mapper, its slot
// 48 asked for buttons 155 or 169, left, and 156 or 170, right; +4 1 when
// locked) steps the item's setting down (sub_822707A8) or up
// (sub_82270790): item 0 +9688 of 7, 1 +9692 of 3, 2 +9700 of 2, with step
// 8 or 7; accept on item 2 with +9700 0 sets up the session's settings
// ([0x826C727C], [0x826C7280], sub_82148B60, sub_8214E778 with the
// network flags, sub_822606E8(5) and (4)) and goes to page 4 by step 27
// (17 queued; its words +9656 to +9680, the menu reset to 5 items on item
// 1); accept elsewhere or back puts the cursor on item 2 (+9700 0 or 1) by
// step 6; a move steps 6. `entry_r8` and `entry_r9` the registers the
// original passes on to sub_82148B60 and sub_8214E778 unset.
uint64_t Screen7HostPage(uint32_t sp, uint64_t r13, uint32_t machine, uint64_t entry_r8,
                         uint64_t entry_r9) {
  ITC_NATIVE_RUNNING("sub_822692D8 Type12Screen7::HostPage");
  const Cx c = Push(sp, r13, 144);
  const schema::NetMachine m(machine);
  const uint32_t pad = 0x826BAB80 + (guest::LoadU32(G::player_controller_address()) << 3);
  uint64_t r3 = game::Menu::Step(A(c, {guest::LoadU32(G::screen7_menu_address())})).r3;
  // The pad's mapper asked for `button` (unless locked).
  auto pressed = [&](uint32_t button) {
    if (int32_t(guest::LoadU32(pad + 4)) == 1) {
      return false;
    }
    const uint32_t mapper = guest::LoadU32(pad);
    r3 = lifted::Call(guest::LoadU32(lifted::VtableWord(mapper) + 48), A(c, {mapper, button})).r3;
    return (uint32_t(r3) & 0xFF) != 0;
  };
  auto step_setting = [&](uint32_t function) {
    r3 = game::MenuSound::Play(A(c, {4})).r3;
    const uint32_t item = Screen7Menu().cursor();
    uint32_t field;
    uint32_t count;
    if (item == 0) {
      field = m.unknown_9688_address();
      count = 7;
    } else if (item == 1) {
      field = m.unknown_9692_address();
      count = 3;
    } else if (item == 2) {
      field = m.unknown_9700_address();
      count = 2;
    } else {
      return;
    }
    r3 = lifted::Call(function, A(c, {machine, count, 0, guest::LoadU32(field)})).r3;
    guest::StoreU32(field, uint32_t(r3));
  };
  // Step `step` back to page 2.
  auto to_page_2 = [](uint32_t step) {
    const PageObject p = Screen7Pages();
    const uint32_t page = p.page();
    if (int32_t(page) != 2) {
      p.set_previous_page(page);
    }
    p.set_step(step);
    p.set_page(kNone);
    p.set_next_page(2);
    p.set_queued_step(kNone);
  };
  bool done = false;
  if (Screen7Menu().moved() == 0 && (pressed(155) || pressed(169))) {
    step_setting(0x822707A8);
    to_page_2(8);
    done = true;
  }
  if (!done && Screen7Menu().moved() == 0 && (pressed(156) || pressed(170))) {
    step_setting(0x82270790);
    to_page_2(7);
    done = true;
  }
  if (!done) {
    r3 = game::Menu::Pressed(A(c, {guest::LoadU32(G::screen7_menu_address()), 159})).r3;
    uint32_t toggle = 2;  // none
    if (int32_t(r3) != 0) {
      r3 = game::MenuSound::Play(A(c, {0})).r3;
      if (int32_t(Screen7Menu().cursor()) == 2) {
        if (int32_t(guest::LoadU32(m.unknown_9700_address())) == 0) {
          guest::StoreU32(0x826C727C, guest::LoadU32(m.unknown_9688_address()));
          r3 = lifted::Call(0x82260170, A(c, {guest::LoadU32(m.unknown_9692_address())})).r3;
          guest::StoreU32(0x826C7280, uint32_t(r3));
          guest::StoreU32(0x826C7284, 0);
          lifted::Call(0x82148B60, A(c, {0, 0, 0, 0, 0, entry_r8}));
          r3 = lifted::Call(0x8214E778, A(c, {kNet, guest::LoadU32(kNet + 80), 0, 0, 0, entry_r8,
                                              entry_r9}))
                   .r3;
          lifted::Call(0x822606E8, A(c, {5}));
          lifted::Call(0x822606E8, A(c, {4}));
          r3 = 4;
        }
        guest::StoreU32(m.unknown_9668_address(), 0);
        guest::StoreU32(m.unknown_9656_address(), 5);
        guest::StoreU32(m.unknown_9660_address(), 8);
        guest::StoreU32(m.unknown_9664_address(), 1);
        guest::StoreU32(m.unknown_9672_address(), 210);
        guest::StoreU32(m.unknown_9676_address(), 221);
        guest::StoreU32(m.unknown_9680_address(), 220);
        const PageObject p = Screen7Pages();
        const uint32_t page = p.page();
        if (int32_t(page) != 4) {
          p.set_previous_page(page);
        }
        p.set_page(kNone);
        p.set_next_page(4);
        p.set_step(27);
        p.set_queued_step(17);
        const FrontEndMenu menu = Screen7Menu();
        menu.set_first_item_bits(0);
        menu.set_last_item_bits(4);
        menu.set_wraps_bits(1);
        menu.set_cursor_bits(0);
        menu.set_previous_bits(0);
        menu.set_moved_bits(0);
        menu.set_wrapped_bits(0);
        menu.set_visible_row_bits(0);
        menu.set_previous_row_bits(0);
        menu.set_side_bits(0);
        menu.set_player_bits(0);
        menu.set_up_down_locked_bits(0);
        menu.set_left_right_steps_bits(0);
        menu.set_shoulders_step_bits(0);
        const FrontEndMenu again = Screen7Menu();
        const uint32_t old = again.cursor_bits();
        again.set_cursor_bits(1);
        again.set_previous_bits(old);
      } else {
        toggle = 0;
      }
    } else {
      r3 = game::Menu::Pressed(A(c, {guest::LoadU32(G::screen7_menu_address()), 158})).r3;
      if (int32_t(r3) != 0) {
        r3 = game::MenuSound::Play(A(c, {2})).r3;
        if (!(int32_t(Screen7Menu().cursor()) == 2 &&
              int32_t(guest::LoadU32(m.unknown_9700_address())) == 1)) {
          toggle = 1;
        }
      }
    }
    if (toggle != 2) {
      guest::StoreU32(m.unknown_9700_address(), toggle);
      const FrontEndMenu menu = Screen7Menu();
      menu.set_previous_bits(menu.cursor_bits());
      menu.set_cursor_bits(2);
      const PageObject p = Screen7Pages();
      const uint32_t page = p.page();
      if (int32_t(page) != 2) {
        p.set_previous_page(page);
      }
      p.set_step(6);
      p.set_page(kNone);
      p.set_next_page(2);
      p.set_queued_step(kNone);
    }
  }
  if (Screen7Menu().moved() != 0) {
    r3 = game::MenuSound::Play(A(c, {4})).r3;
    const PageObject p = Screen7Pages();
    const uint32_t page = p.page();
    if (int32_t(page) != 2) {
      p.set_previous_page(page);
    }
    p.set_step(6);
    p.set_queued_step(kNone);
    p.set_next_page(2);
    p.set_page(kNone);
  }
  return r3;
}

// (5, 39): +9652 1.
void Screen7Message39(uint32_t machine) {
  ITC_NATIVE_RUNNING("sub_822688B8 Type12Screen7::Message39");
  guest::StoreU32(schema::NetMachine(machine).unknown_9652_address(), 1);
}

// (5, 40): +9652 0.
void Screen7Message40(uint32_t machine) {
  ITC_NATIVE_RUNNING("sub_822688C8 Type12Screen7::Message40");
  guest::StoreU32(schema::NetMachine(machine).unknown_9652_address(), 0);
}

// (5, 44): from page 2 or later, page 19 by step 28; +9644 1.
void Screen7Message44(uint32_t machine) {
  ITC_NATIVE_RUNNING("sub_822688D8 Type12Screen7::Message44");
  const PageObject p = Screen7Pages();
  const uint32_t page = p.page_bits();
  if (page >= 2) {
    if (int32_t(page) != 19) {
      p.set_previous_page_bits(page);
    }
    p.set_queued_step_bits(kNone);
    p.set_step_bits(28);
    p.set_next_page_bits(19);
    p.set_page_bits(kNone);
  }
  guest::StoreU32(machine + 9644, 1);
}

// Probably page 0's nodes: movie 39's group 1 node 0 shown, 1, 2 and 10 hidden,
// nodes 4 and 5 texture 0, 6 and 7 texture 1; [0x82816168] +0 1, +4 0.
uint64_t Screen7ShowSearchNodes(uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_82269898 Type12Screen7::ShowSearchNodes");
  const Cx c = Push(sp, r13, 112);
  const uint32_t movie = FindMovie(c, 39).movie;
  ShowNode(c, movie, 1, 0);
  HideNode(c, movie, 1, 1);
  HideNode(c, movie, 1, 2);
  HideNode(c, movie, 1, 10);
  SetNodeTexture(c, movie, 1, 4, 0);
  SetNodeTexture(c, movie, 1, 5, 0);
  SetNodeTexture(c, movie, 1, 6, 1);
  const uint64_t r3 = SetNodeTexture(c, movie, 1, 7, 1);
  schema::NetScreen7Data(guest::LoadU32(G::screen7_data_address())).set_unknown_0_bits(1);
  schema::NetScreen7Data(guest::LoadU32(G::screen7_data_address())).set_unknown_4_bits(0);
  return r3;
}

// Pages 0 and 1 (the search and the custom match's settings): items 0 to
// 2 stepped by player 1's pad as on page 2 (left sub_822707A8 by step 4,
// right sub_82270790 by step 3), item 3 the search: accept there asks the
// dialog (`reason` in [0x828161DC], message 16, page 7, sub_822603D8);
// accept elsewhere puts the cursor on item 3 (step 2); back goes to page 19
// by step 28; a move steps 2. `skip` moves the cursor past an item the
// pick leaves out (before the rest, after Menu::Step).
struct SettingsItem {
  uint32_t offset;  // the machine's word
  uint32_t count;
};
template <typename Skip>
uint64_t Screen7SettingsPage(const Cx& c, uint32_t machine, uint32_t dispatcher, uint32_t own_page,
                             const SettingsItem (&items)[3], uint32_t reason, Skip skip) {
  const schema::NetMachine m(machine);
  const uint32_t pad = 0x826BAB80 + (guest::LoadU32(G::player_controller_address()) << 3);
  uint64_t r3 = game::Menu::Step(A(c, {guest::LoadU32(G::screen7_menu_address())})).r3;
  skip();
  // The pad's mapper asked for `button` (unless locked).
  auto pressed = [&](uint32_t button) {
    if (int32_t(guest::LoadU32(pad + 4)) == 1) {
      return false;
    }
    const uint32_t mapper = guest::LoadU32(pad);
    r3 = lifted::Call(guest::LoadU32(lifted::VtableWord(mapper) + 48), A(c, {mapper, button})).r3;
    return (uint32_t(r3) & 0xFF) != 0;
  };
  auto step_setting = [&](uint32_t function) {
    if (int32_t(Screen7Menu().cursor_bits()) != 3) {
      r3 = game::MenuSound::Play(A(c, {4})).r3;
    }
    const uint32_t item = Screen7Menu().cursor_bits();
    if (item >= 3) {
      return;
    }
    const uint32_t field = machine + items[item].offset;
    r3 = lifted::Call(function, A(c, {machine, items[item].count, 0, guest::LoadU32(field)})).r3;
    guest::StoreU32(field, uint32_t(r3));
  };
  // Back to this page by `step`.
  auto to_own_page = [own_page](uint32_t step) {
    const PageObject p = Screen7Pages();
    const uint32_t page = p.page_bits();
    if (page != own_page) {
      p.set_previous_page_bits(page);
    }
    p.set_step_bits(step);
    p.set_queued_step_bits(kNone);
    p.set_next_page_bits(own_page);
    p.set_page_bits(kNone);
  };
  if (Screen7Menu().moved_bits() == 0 && (pressed(155) || pressed(169))) {
    step_setting(0x822707A8);
    const PageObject p = Screen7Pages();
    const uint32_t page = p.page_bits();
    if (page != own_page) {
      p.set_previous_page_bits(page);
    }
    p.set_next_page_bits(own_page);
    p.set_page_bits(kNone);
    p.set_queued_step_bits(kNone);
    p.set_step_bits(4);
  } else if (Screen7Menu().moved_bits() == 0 && (pressed(156) || pressed(170))) {
    step_setting(0x82270790);
    to_own_page(3);
  } else {
    r3 = game::Menu::Pressed(A(c, {guest::LoadU32(G::screen7_menu_address()), 159})).r3;
    if (int32_t(r3) != 0) {
      r3 = game::MenuSound::Play(A(c, {0})).r3;
      const FrontEndMenu menu = Screen7Menu();
      if (int32_t(menu.cursor_bits()) == 3) {
        guest::StoreU32(G::dialog10_word_address(), reason);
        const schema::NetModeDispatcher d(dispatcher);
        // The register the original passes on: the slot's ring index
        // before % 50.
        const uint64_t index = uint64_t(d.ring_start()) + uint64_t(d.ring_count() + 1) - 1;
        PostRingArgs(dispatcher, 16, 0, 0);
        const PageObject p = Screen7Pages();
        const uint32_t page = p.page_bits();
        if (int32_t(page) != 7) {
          p.set_previous_page_bits(page);
        }
        p.set_step_bits(kNone);
        p.set_queued_step_bits(kNone);
        p.set_page_bits(7);
        guest::StoreU32(m.unknown_9644_address(), 0);
        guest::StoreU32(m.unknown_9648_address(), 0);
        r3 = lifted::Call(0x822603D8, A(c, {0, 0, 0, index, 0, 0, 16})).r3;
      } else {
        const uint32_t old = menu.cursor_bits();
        menu.set_cursor_bits(3);
        menu.set_previous_bits(old);
        to_own_page(2);
      }
    } else {
      r3 = game::Menu::Pressed(A(c, {guest::LoadU32(G::screen7_menu_address()), 158})).r3;
      if (int32_t(r3) != 0) {
        r3 = game::MenuSound::Play(A(c, {2})).r3;
        const PageObject p = Screen7Pages();
        const uint32_t page = p.page_bits();
        if (int32_t(page) != 19) {
          p.set_previous_page_bits(page);
        }
        p.set_next_page_bits(19);
        p.set_page_bits(kNone);
        p.set_queued_step_bits(kNone);
        p.set_step_bits(28);
      }
    }
  }
  if (Screen7Menu().moved_bits() != 0) {
    r3 = game::MenuSound::Play(A(c, {4})).r3;
    to_own_page(2);
  }
  return r3;
}

// The cursor put on `first`, then on `second`, the item before it the
// previous.
void Screen7CursorTwice(uint32_t first, uint32_t second) {
  Screen7Menu().set_cursor_bits(first);
  const FrontEndMenu again = Screen7Menu();
  const uint32_t old = again.cursor_bits();
  again.set_cursor_bits(second);
  again.set_previous_bits(old);
}

// Page 0: the search settings (+9684 of 4, +9688 of 7, +9692 of 4; the
// dialog's reason 3). With the pick 1 (the ranked match), item 0 is
// skipped (the cursor between 1 and 3 by the previous item).
uint64_t Screen7SearchPage(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_82269988 Type12Screen7::SearchPage");
  const Cx c = Push(sp, r13, 160);
  static constexpr SettingsItem kItems[3] = {{9684, 4}, {9688, 7}, {9692, 4}};
  return Screen7SettingsPage(c, machine, dispatcher, 0, kItems, 3, [] {
    const FrontEndMenu menu = Screen7Menu();
    if (int32_t(guest::LoadU32(kPick)) != 1 || int32_t(menu.cursor_bits()) != 0) {
      return;
    }
    const uint32_t previous = menu.previous_bits();
    menu.set_previous_bits(menu.cursor_bits());
    if (int32_t(previous) == 1) {
      Screen7CursorTwice(1, 3);
    } else {
      Screen7CursorTwice(3, 1);
    }
  });
}

// Page 1: the custom match's settings (+9688 of 7, +9692 of 3, +9696 of
// 2; the dialog's reason 4). With the pick 0, item 2 is skipped (the
// cursor between 1 and 3 by the move's direction).
uint64_t Screen7CustomPage(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_82269DD0 Type12Screen7::CustomPage");
  const Cx c = Push(sp, r13, 160);
  static constexpr SettingsItem kItems[3] = {{9688, 7}, {9692, 3}, {9696, 2}};
  return Screen7SettingsPage(c, machine, dispatcher, 1, kItems, 4, [] {
    const FrontEndMenu menu = Screen7Menu();
    if (int32_t(guest::LoadU32(kPick)) != 0 || int32_t(menu.cursor_bits()) != 2) {
      return;
    }
    const uint32_t moved = menu.moved_bits();
    menu.set_previous_bits(menu.cursor_bits());
    if (int32_t(moved) == -1) {
      Screen7CursorTwice(3, 1);
    } else {
      Screen7CursorTwice(1, 3);
    }
  });
}

// Page 3: the search's results (a list when +9704, the count, is over 7):
// accept picks the session ([0x82816140] the cursor, +9640 its visible
// row, message 17, the menu reset to one item, +9644 0); back goes to
// page 0 by step 11 (1 queued; the menu reset to 4 items, the cursor on
// item 0, or 1 with the pick set); button 157 asks the dialog (reason 3
// in [0x828161DC], message 16, page 7, +9712 1, sub_822603D8); button
// 160 shows the result's host's gamer card (sub_8225FCB8, then
// XShowGamerCardUI's wrapper); a move steps 12.
uint64_t Screen7ResultsPage(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_8226A210 Type12Screen7::ResultsPage");
  const Cx c = Push(sp, r13, 144);
  const schema::NetMachine m(machine);
  const uint32_t menu_global = G::screen7_menu_address();
  uint64_t r3;
  if (int32_t(guest::LoadU32(m.unknown_9704_address())) > 7) {
    r3 = game::Menu::StepList(A(c, {guest::LoadU32(menu_global)})).r3;
  } else {
    r3 = game::Menu::Step(A(c, {guest::LoadU32(menu_global)})).r3;
  }
  r3 = game::Menu::Pressed(A(c, {guest::LoadU32(menu_global), 159})).r3;
  if (int32_t(r3) != 0) {
    r3 = game::MenuSound::Play(A(c, {0})).r3;
    const FrontEndMenu menu = Screen7Menu();
    guest::StoreU32(0x82816140, menu.cursor_bits());
    guest::StoreU32(m.unknown_9640_address(), menu.visible_row_bits());
    PostRingArgs(dispatcher, 17, 0, 0);
    ResetMenu(menu_global, 0);
    guest::StoreU32(m.unknown_9644_address(), 0);
  } else {
    r3 = game::Menu::Pressed(A(c, {guest::LoadU32(menu_global), 158})).r3;
    if (int32_t(r3) != 0) {
      r3 = game::MenuSound::Play(A(c, {2})).r3;
      const PageObject p = Screen7Pages();
      const uint32_t page = p.page_bits();
      if (int32_t(page) != 0) {
        p.set_previous_page_bits(page);
      }
      p.set_page_bits(kNone);
      p.set_next_page_bits(0);
      p.set_queued_step_bits(1);
      p.set_step_bits(11);
      ResetMenu(menu_global, 3);
      const FrontEndMenu menu = Screen7Menu();
      const uint32_t old = menu.cursor_bits();
      menu.set_cursor_bits(int32_t(guest::LoadU32(kPick)) == 0 ? 0 : 1);
      menu.set_previous_bits(old);
    } else {
      r3 = game::Menu::Pressed(A(c, {guest::LoadU32(menu_global), 157})).r3;
      if (int32_t(r3) != 0) {
        guest::StoreU32(G::dialog10_word_address(), 3);
        const schema::NetModeDispatcher d(dispatcher);
        // The register the original passes on: the slot's ring index
        // before % 50.
        const uint64_t index = uint64_t(d.ring_start()) + uint64_t(d.ring_count() + 1) - 1;
        PostRingArgs(dispatcher, 16, 0, 0);
        const PageObject p = Screen7Pages();
        const uint32_t page = p.page_bits();
        if (int32_t(page) != 7) {
          p.set_previous_page_bits(page);
        }
        p.set_step_bits(kNone);
        p.set_queued_step_bits(kNone);
        p.set_page_bits(7);
        guest::StoreU32(m.unknown_9644_address(), 0);
        guest::StoreU32(m.unknown_9648_address(), 0);
        guest::StoreU32(m.unknown_9712_address(), 1);
        r3 = lifted::Call(0x822603D8, A(c, {0, 0, 0, index, 0, 1, 7})).r3;
      } else {
        r3 = game::Menu::Pressed(A(c, {guest::LoadU32(menu_global), 160})).r3;
        if (int32_t(r3) != 0) {
          const uint64_t xuid =
              lifted::Call(0x8225FCB8, A(c, {Screen7Menu().cursor_bits()})).r3;
          r3 = game::XShowGamerCardUI(c.sp, r13, guest::LoadU32(G::player_controller_address()),
                                      xuid, 0, 0, 0, 0, 0, 0x8226A4B8)
                   .r3;
        }
      }
    }
  }
  if (Screen7Menu().moved_bits() != 0) {
    r3 = game::MenuSound::Play(A(c, {4})).r3;
    const PageObject p = Screen7Pages();
    const uint32_t page = p.page_bits();
    if (int32_t(page) != 3) {
      p.set_previous_page_bits(page);
    }
    p.set_queued_step_bits(kNone);
    p.set_next_page_bits(3);
    p.set_page_bits(kNone);
    p.set_step_bits(12);
  }
  return r3;
}

// A page waiting once (+9648) for the request: pending prints "Now
// Loading"; failed: network state 3, messages 37 and 40; else
// sub_822601F0(0) and page 12 (the create, item 2 in [0x82816114]) or 11
// (the search).
uint64_t Screen7WaitRequest(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_8226A500 Type12Screen7::WaitRequest");
  const Cx c = Push(sp, r13, 128);
  const schema::NetMachine m(machine);
  if (int32_t(guest::LoadU32(m.unknown_9648_address())) != 0) {
    return machine;
  }
  if (guest::LoadU32(kOverlapped) == 997) {
    return PrintPending(c);
  }
  if (OverlappedResult(c, 0x8226A554) < 0) {
    Call(0x8214B330, c, {3});
    const schema::NetModeDispatcher d(dispatcher);
    const uint64_t r3 = uint64_t(d.ring_start()) + uint64_t(d.ring_count() + 1) - 1;
    PostRing(dispatcher, 37);
    PostRing(dispatcher, 40);
    guest::StoreU32(m.unknown_9648_address(), 1);
    return r3;
  }
  const uint64_t r3 = Call(0x822601F0, c, {0});
  const uint32_t page = int32_t(guest::LoadU32(0x82816114)) == 2 ? 12 : 11;
  const PageObject pages = Screen7Pages();
  const uint32_t old = pages.page_bits();
  if (old != page) {
    pages.set_previous_page_bits(old);
  }
  pages.set_queued_step_bits(kNone);
  pages.set_step_bits(kNone);
  pages.set_page_bits(page);
  return r3;
}

// Page 8 (after Search): waits once (+9648) for the search: messages 37
// and 39 with results (their count into +9704), else 40; nothing while
// pending or when the second result read fails.
uint64_t Screen7WaitSearch(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_8226A660 Type12Screen7::WaitSearch");
  const Cx c = Push(sp, r13, 128);
  const schema::NetMachine m(machine);
  if (int32_t(guest::LoadU32(m.unknown_9648_address())) != 0 ||
      guest::LoadU32(kOverlapped) == 997) {
    return machine;
  }
  uint32_t message = 40;
  if (OverlappedResult(c, 0x8226A69C) >= 0) {
    const int32_t result = OverlappedResult(c, 0x8226A6B4);
    if (result < 0) {
      return uint32_t(result);  // the call's word, as the original's r3
    }
    const uint32_t count = guest::LoadU32(guest::LoadU32(kSearchResults));
    if (count != 0) {
      guest::StoreU32(m.unknown_9704_address(), count);
      message = 39;
    }
  }
  PostRing(dispatcher, 37);
  PostRing(dispatcher, message);
  guest::StoreU32(m.unknown_9648_address(), 1);
  return 0;
}

// Page 9 (after Create): waits for the session (sub_8214D7A0 each call):
// after 10 s from [0x826C72EC] gives up (network state 3, messages 37 and
// 40, sub_822606E8(0), [0x82816130] to [0x82816138] 0); on network state
// 4096 sub_822606E8(1), messages 37 and 39, +9728 0. Once (+9648).
uint64_t Screen7WaitCreate(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_8226A778 Type12Screen7::WaitCreate");
  const Cx c = Push(sp, r13, 144);
  const schema::NetMachine m(machine);
  if (int32_t(guest::LoadU32(m.unknown_9648_address())) != 0) {
    return machine;
  }
  lifted::Call(0x8214D7A0, A(c, {machine, dispatcher}));
  uint64_t r3 = game::GetTickCount(A(c, {})).r3;
  if (uint32_t(r3) - guest::LoadU32(0x826C72EC) > 10000) {
    guest::StoreU32(kNet + 88, 0);
    Call(0x8214B330, c, {3});
    PostRing(dispatcher, 37);
    PostRing(dispatcher, 40);
    guest::StoreU32(m.unknown_9648_address(), 1);
    r3 = 0;
    lifted::Call(0x822606E8, A(c, {0}));
    guest::StoreU32(0x82816130, 0);
    guest::StoreU32(0x82816134, 0);
    guest::StoreU32(0x82816138, 0);
  }
  if (int32_t(guest::LoadU32(G::session_state_address())) == 4096) {
    lifted::Call(0x822606E8, A(c, {1}));
    const schema::NetModeDispatcher d(dispatcher);
    r3 = uint64_t(d.ring_start()) + uint64_t(d.ring_count() + 1) - 1;
    PostRing(dispatcher, 37);
    PostRing(dispatcher, 39);
    guest::StoreU32(m.unknown_9648_address(), 1);
    guest::StoreU32(m.unknown_9728_address(), 0);
  }
  return r3;
}

// Page 10 (after JoinPicked): waits once (+9648) for the join: messages 37
// and 39 on network state 4096; 40 when [0x826C7820] +88 is set or after
// 10 s from [0x826C72EC].
uint64_t Screen7WaitJoin(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_8226A940 Type12Screen7::WaitJoin");
  const Cx c = Push(sp, r13, 128);
  const schema::NetMachine m(machine);
  if (int32_t(guest::LoadU32(m.unknown_9648_address())) != 0) {
    return machine;
  }
  uint32_t message = 39;
  if (int32_t(guest::LoadU32(G::session_state_address())) != 4096) {
    if (guest::LoadU32(kNet + 88) == 0) {
      const uint64_t now = game::GetTickCount(A(c, {})).r3;
      if (uint32_t(now) - guest::LoadU32(0x826C72EC) <= 10000) {
        return now;
      }
    }
    message = 40;
  }
  PostRing(dispatcher, 37);
  PostRing(dispatcher, message);
  guest::StoreU32(m.unknown_9648_address(), 1);
  return 0;
}

// Page 13: joins the picked search result ([0x82816140], 92 bytes each):
// dialog 10's word 5, message 16, page 10, +9644 and +9648 0, the
// controller into [0x826C7820] +84, the result's first 60 bytes into the
// session info (0x826C7828), sub_82148FD8(0).
uint64_t Screen7JoinPicked(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_8226AA48 Type12Screen7::JoinPicked");
  const Cx c = Push(sp, r13, 112);
  const schema::NetMachine m(machine);
  const uint32_t controller = guest::LoadU32(G::player_controller_address());
  game::Players::SignedInSlot(A(c, {0}));
  guest::StoreU32(G::dialog10_word_address(), 5);
  PostRing(dispatcher, 16);
  JumpTo(Screen7Pages(), 10);
  guest::StoreU32(m.unknown_9644_address(), 0);
  guest::StoreU32(m.unknown_9648_address(), 0);
  guest::StoreU8(0x826C6B0C, 0);
  guest::StoreU32(kNet + 84, controller);
  const uint32_t result =
      guest::LoadU32(guest::LoadU32(kSearchResults) + 4) + guest::LoadU32(0x82816140) * 92;
  game::memcpy_825A7410(A(c, {kNet + 8, result, 60}));
  return Call(0x82148FD8, c, {0});
}

// Page 18: message 27, the network race set up (SetUpRace), state 10,
// +9628 1, [0x826C6630] +4 -1.
uint64_t Screen7StartRace(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_8226AB48 Type12Screen7::StartRace");
  const Cx c = Push(sp, r13, 96);
  const schema::NetMachine m(machine);
  PostRing(dispatcher, 27);
  const uint64_t r3 = Screen7SetUpRace(c.sp, c.r13);
  guest::StoreU32(m.state_address(), 10);
  guest::StoreU32(m.race_address(), 1);
  guest::StoreU32(0x826C6630 + 4, kNone);
  return r3;
}

// A step (probably the menu's cursor): once (`*started` 0, then 1)
// finishes movie 39's +9656 animations from +9672, plays and loops the
// cursor's (+9672 + the cursor); runs the movie each call. Returns 1.
uint64_t Screen7CursorStep(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started) {
  ITC_NATIVE_RUNNING("sub_8226ABE0 Type12Screen7::CursorStep");
  const Cx c = Push(sp, r13, 128);
  const uint32_t movie = FindMovie(c, 39).movie;
  if (int32_t(guest::LoadU32(started)) == 0) {
    for (uint32_t i = 0; i < guest::LoadU32(machine + 9656); i++) {
      Finish(c, movie, guest::LoadU32(machine + 9672) + i);
    }
    Play(c, movie, guest::LoadU32(machine + 9672) + Screen7Menu().cursor_bits());
    Loop(c, movie, guest::LoadU32(machine + 9672) + Screen7Menu().cursor_bits());
    guest::StoreU32(started, 1);
  }
  Run(c, movie, 0);
  return 1;
}

// Page 2's cursor step: as CursorStep over +9656 + 1 animations, the last
// row (item 2) playing +9672 + 2 + the OK/back toggle (+9700) and looping
// +9672 + +9700 + the cursor; no run. Returns 1.
uint64_t Screen7HostCursorStep(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started) {
  ITC_NATIVE_RUNNING("sub_8226ACB0 Type12Screen7::HostCursorStep");
  const Cx c = Push(sp, r13, 128);
  const uint32_t movie = FindMovie(c, 39).movie;
  if (int32_t(guest::LoadU32(started)) != 0) {
    return 1;
  }
  if (int32_t(guest::LoadU32(machine + 9656) + 1) != 0) {
    uint32_t i = 0;
    do {
      Finish(c, movie, guest::LoadU32(machine + 9672) + i);
      i++;
    } while (i < guest::LoadU32(machine + 9656) + 1);
  }
  const uint32_t first = guest::LoadU32(machine + 9672);
  if (int32_t(Screen7Menu().cursor_bits()) == 2) {
    Play(c, movie, first + guest::LoadU32(machine + 9700) + 2);
    Loop(c, movie,
         guest::LoadU32(machine + 9672) + guest::LoadU32(machine + 9700) +
             Screen7Menu().cursor_bits());
  } else {
    Play(c, movie, first + Screen7Menu().cursor_bits());
    Loop(c, movie, guest::LoadU32(machine + 9672) + Screen7Menu().cursor_bits());
  }
  guest::StoreU32(started, 1);
  return 1;
}

// A step (probably the result list's cursor): once (`*started` 0, then 1)
// finishes movie 39's 199 to 205, plays and loops 251 and 199 + the
// cursor; runs the movie each call. Returns 1.
uint64_t Screen7ListCursorStep(uint32_t sp, uint64_t r13, uint32_t started) {
  ITC_NATIVE_RUNNING("sub_8226ADB0 Type12Screen7::ListCursorStep");
  const Cx c = Push(sp, r13, 128);
  const uint32_t movie = FindMovie(c, 39).movie;
  if (int32_t(guest::LoadU32(started)) == 0) {
    for (uint32_t i = 0; int32_t(i) < 7; i++) {
      Finish(c, movie, 199 + i);
    }
    Play(c, movie, 251);
    Loop(c, movie, 251);
    Play(c, movie, Screen7Menu().cursor_bits() + 199);
    Loop(c, movie, Screen7Menu().cursor_bits() + 199);
    guest::StoreU32(started, 1);
  }
  Run(c, movie, 0);
  return 1;
}

// A step: once (`*started` 0, then 1) sub_82270A80, the cursor bar (node
// (+9660, +9664)'s child +9668) to the cursor's row (40 a row), animation
// 260 played; runs movie 39 each call. Returns 1 when the run returns 0.
uint64_t Screen7BarStep(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started) {
  ITC_NATIVE_RUNNING("sub_8226AE88 Type12Screen7::BarStep");
  const Cx c = Push(sp, r13, 128);
  const uint32_t movie = FindMovie(c, 39).movie;
  if (int32_t(guest::LoadU32(started)) == 0) {
    lifted::Call(0x82270A80, A(c, {machine}));
    const uint32_t node =
        FindNode(c, movie, guest::LoadU32(machine + 9660), guest::LoadU32(machine + 9664));
    const uint32_t which = guest::LoadU32(machine + 9668);
    const uint32_t cursor = Screen7Menu().cursor_bits();
    const uint32_t child = uint32_t(game::UiMovie::Child(A(c, {node, which})).r3);
    // The row as the original converts it, through its stack word.
    guest::StoreU64(c.sp + 80, uint64_t(int64_t(int32_t(cursor * 40))));
    lifted::ScalarFloatMode();
    const double row = double(int64_t(guest::LoadU64(c.sp + 80)));
    guest::StoreU32(schema::UiMovieNode(child).y_address(),
                    std::bit_cast<uint32_t>(float(row)));
    Play(c, movie, 260);
    guest::StoreU32(started, 1);
  }
  return uint32_t(Run(c, movie, 0)) == 0 ? 1 : 0;
}

// A step: once (`*started` 0, then 1) sub_82270DC0(machine) and animation
// 262 played; runs movie 39 each call. Returns 1 when the run returns 0.
uint64_t Screen7ResultStep(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started) {
  ITC_NATIVE_RUNNING("sub_8226AF50 Type12Screen7::ResultStep");
  const Cx c = Push(sp, r13, 128);
  const uint32_t movie = FindMovie(c, 39).movie;
  if (int32_t(guest::LoadU32(started)) == 0) {
    lifted::Call(0x82270DC0, A(c, {machine}));
    Play(c, movie, 262);
    guest::StoreU32(started, 1);
  }
  return uint32_t(Run(c, movie, 0)) == 0 ? 1 : 0;
}

}  // namespace network_mode::screens2

namespace s2 = network_mode::screens2;

ITC_NATIVE_ENTRY_ALWAYS(822642B8) {
  ctx.r3.u64 = s2::Screen9Step2(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(822643C0) {
  ctx.r3.u64 = s2::Screen9Step3(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(822645B0) {
  ctx.r3.u64 = s2::Screen9Step4(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82264A38) {
  ctx.r3.u64 = s2::Screen9Update(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82264B90) {
  ctx.r3.u64 = s2::Screen9Enter(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(822651A0) {
  ctx.r3.u64 = s2::Screen9MenuPage(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82265668) {
  ctx.r3.u64 = s2::Screen9ResultPage(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(822657D8) {
  ctx.r3.u64 = s2::Screen9Pages5(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82265930) {
  ctx.r3.u64 = s2::Screen6StartSearch(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(822659F0) {
  ctx.r3.u64 = s2::Screen6StartCreate(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82265C58) {
  s2::Screen6Open(ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82265CA8) {
  ctx.r3.u64 = s2::Screen6FinishMovie(ctx.r1.u32, ctx.r13.u64);
}
ITC_NATIVE_ENTRY_ALWAYS(82265CE8) {
  s2::Screen6Leave(ctx.r1.u32, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82265E80) {
  ctx.r3.u64 = s2::Screen6ShowHub(ctx.r1.u32, ctx.r13.u64);
}
ITC_NATIVE_ENTRY_ALWAYS(82266028) {
  ctx.r3.u64 = s2::Screen6MatchPage(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(822662F0) {
  ctx.r3.u64 = s2::Screen6JoinFirst(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(822663E0) {
  ctx.r3.u64 = s2::Screen6WaitRequest(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82266548) {
  ctx.r3.u64 = s2::Screen6WaitRequest2(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82266658) {
  ctx.r3.u64 = s2::Screen6WaitSearch(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82266750) {
  ctx.r3.u64 = s2::Screen6WaitJoin(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82266908) {
  ctx.r3.u64 = s2::Screen6Step0(ctx.r1.u32, ctx.r13.u64, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82266AC0) {
  ctx.r3.u64 = s2::Screen6Step1(ctx.r1.u32, ctx.r13.u64, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82266C80) {
  ctx.r3.u64 = s2::Screen6Step2(ctx.r1.u32, ctx.r13.u64, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82266E68) {
  ctx.r3.u64 = s2::Screen6Step3(ctx.r1.u32, ctx.r13.u64, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(822670D0) {
  ctx.r3.u64 = s2::Screen6Step4(ctx.r1.u32, ctx.r13.u64, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82267210) {
  ctx.r3.u64 = s2::Screen6Step5(ctx.r1.u32, ctx.r13.u64, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82267470) {
  ctx.r3.u64 = s2::Screen6Step6(ctx.r1.u32, ctx.r13.u64, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82267540) {
  ctx.r3.u64 = s2::Screen6Step7(ctx.r1.u32, ctx.r13.u64, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82267738) {
  ctx.r3.u64 = s2::Screen6Step8(ctx.r1.u32, ctx.r13.u64);
}
ITC_NATIVE_ENTRY_ALWAYS(822677C0) {
  ctx.r3.u64 = s2::Screen6Step9(ctx.r1.u32, ctx.r13.u64);
}
ITC_NATIVE_ENTRY_ALWAYS(82267820) {
  ctx.r3.u64 = s2::Screen6Step10(ctx.r1.u32, ctx.r13.u64, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(822678D0) {
  ctx.r3.u64 = s2::Screen6ShowMatchNodes(ctx.r1.u32, ctx.r13.u64);
}
ITC_NATIVE_ENTRY_ALWAYS(822679A0) {
  ctx.r3.u64 = s2::Screen6ShowMenuNodes(ctx.r1.u32, ctx.r13.u64);
}
ITC_NATIVE_ENTRY_ALWAYS(82267A48) {
  ctx.r3.u64 = s2::Screen6Update(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82267CD0) {
  ctx.r3.u64 = s2::Screen6Enter(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82267EA0) {
  ctx.r3.u64 = s2::Screen6Message38(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(822681D0) {
  ctx.r3.u64 = s2::Screen6MenuPage(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82268720) {
  ctx.r3.u64 = s2::Screen6Run(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82268928) {
  ctx.r3.u64 = s2::Screen7Search(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82268A78) {
  ctx.r3.u64 = s2::Screen7Create(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82268FC8) {
  s2::Screen7Open(ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82269710) {
  ctx.r3.u64 = s2::Screen7FinishMovie(ctx.r1.u32, ctx.r13.u64);
}
ITC_NATIVE_ENTRY_ALWAYS(82269750) {
  s2::Screen7Leave(ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82269018) {
  ctx.r3.u64 = s2::Screen7SetUpRace(ctx.r1.u32, ctx.r13.u64);
}
ITC_NATIVE_ENTRY_ALWAYS(822692D8) {
  ctx.r3.u64 = s2::Screen7HostPage(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r8.u64, ctx.r9.u64);
}
ITC_NATIVE_ENTRY_ALWAYS(822688B8) {
  s2::Screen7Message39(ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(822688C8) {
  s2::Screen7Message40(ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(822688D8) {
  s2::Screen7Message44(ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82269898) {
  ctx.r3.u64 = s2::Screen7ShowSearchNodes(ctx.r1.u32, ctx.r13.u64);
}
ITC_NATIVE_ENTRY_ALWAYS(82269988) {
  ctx.r3.u64 = s2::Screen7SearchPage(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82269DD0) {
  ctx.r3.u64 = s2::Screen7CustomPage(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226A210) {
  ctx.r3.u64 = s2::Screen7ResultsPage(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226A500) {
  ctx.r3.u64 = s2::Screen7WaitRequest(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226A660) {
  ctx.r3.u64 = s2::Screen7WaitSearch(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226A778) {
  ctx.r3.u64 = s2::Screen7WaitCreate(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226A940) {
  ctx.r3.u64 = s2::Screen7WaitJoin(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226AA48) {
  ctx.r3.u64 = s2::Screen7JoinPicked(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226AB48) {
  ctx.r3.u64 = s2::Screen7StartRace(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226ABE0) {
  ctx.r3.u64 = s2::Screen7CursorStep(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226ACB0) {
  ctx.r3.u64 = s2::Screen7HostCursorStep(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226ADB0) {
  ctx.r3.u64 = s2::Screen7ListCursorStep(ctx.r1.u32, ctx.r13.u64, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226AE88) {
  ctx.r3.u64 = s2::Screen7BarStep(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226AF50) {
  ctx.r3.u64 = s2::Screen7ResultStep(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
