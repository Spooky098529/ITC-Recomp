// The type12-6 unit's hand ports (docs/multiplayer.md, "The netcode made native"):
// see screens_6.h. Ported from their lifted bodies (2026-12-10, the
// multiplayer netcode swarm), none seen in play. Guest calls (the UI movie
// helpers, MenuSound::Play, Menu::, the session's and the network's
// functions, XUserGetSigninState) go through the dispatch table with the
// argument registers the original sets, from a frame of the original's size
// below the caller's stack pointer (its locals, such as UiMovies::Find's key,
// at the original's offsets); the float register they leave is passed on as
// the lifted code does.

#include "network_mode/screens_6.h"

#include "guest.h"
#include "hooks/native_entry.h"
#include "lifted/entries.h"
#include "lifted/regs.h"
#include "network_mode/internal.h"
#include "schema/menu_helpers.h"
#include "schema/network_mode.h"
#include "schema/options_screen.h"
#include "schema/tuning_screen.h"
#include "schema/ui_movies_game.h"

#include <bit>
#include <initializer_list>
#include <type_traits>

namespace network_mode::screens6 {

namespace {

using G = schema::NetworkModeGlobals;

// The functions called by address.
constexpr uint32_t kUiMoviesFind = 0x8211B3F0;
constexpr uint32_t kFindNode = 0x8211A578;
constexpr uint32_t kFinishAll = 0x8211DFF8;
constexpr uint32_t kMoviesDelete = 0x8211E258;
constexpr uint32_t kXUserGetSigninState = 0x82295028;
constexpr uint32_t kNowLoadingPrint = 0x82106540;  // empty: a debug print

// UiMovies::Find's table (0x826C5CCC) and the ranking's movie.
constexpr uint32_t kMovieTable = 0x826C5CCC;
constexpr uint32_t kRankingMovie = 36;

// The screen fades (ScreenFades::): their passes and counts.
constexpr uint32_t kFadeInPasses = 0x82001BEC;   // ScreenFades::FadeIn's r3
constexpr uint32_t kFadeOutPasses = 0x82001BF0;  // ScreenFades::FadeOut's r3
constexpr uint32_t kFadeInCount = 0x826A50DC;
constexpr uint32_t kFadeOutCount = 0x826A50E4;
constexpr uint32_t kFadeOut = 0x8209D0C8;

// Globals read by address.
constexpr uint32_t kSessionGlobal = 0x82816E3C;          // the session (schema::Session)
constexpr uint32_t kSessionWord13CD30 = 0x13CD30;       // Session +0x13CD30 (unknown_1297712)
constexpr uint32_t kGlobal826C6080 = 0x826C6080;        // compared with 997 (not known)
constexpr uint32_t kAfterRaceTab = 0x82816E44;    // the tab after a race (probably)
constexpr uint32_t kAfterRaceCourse = 0x82816E48;  // the menu's item after a race (probably)

}  // namespace

// A guest call by address: r3 to r10 as given (the rest 0), f1 passed on,
// its return address `lr`; its f1 kept in `g`, its r3 returned.
uint64_t Call(Guest& g, uint32_t sp, uint32_t address, uint32_t lr,
              std::initializer_list<uint64_t> r) {
  lifted::Args args;
  args.r1 = sp;
  args.r13 = g.r13;
  int i = 0;
  for (uint64_t value : r) {
    args.r[i++] = value;
  }
  args.f[0] = g.f1;
  args.lr = lr;
  const lifted::Result o = lifted::Call(address, args);
  g.f1 = o.f1;
  return o.r3;
}

// A call to an entry not in the dispatch table (a hand port's direct
// entry, lifted::entry::e<address>), as `Call`.
uint64_t CallEntry(Guest& g, uint32_t sp, lifted::Entry entry, uint32_t lr,
                   std::initializer_list<uint64_t> r) {
  lifted::Args args;
  args.r1 = sp;
  args.r13 = g.r13;
  int i = 0;
  for (uint64_t value : r) {
    args.r[i++] = value;
  }
  args.f[0] = g.f1;
  args.lr = lr;
  const lifted::Result o = entry(args);
  g.f1 = o.f1;
  return o.r3;
}

// A frame of `bytes` below the caller's stack pointer, its back chain written.
uint32_t MakeFrame(const Guest& g, uint32_t bytes) { return Frame(g.sp, bytes); }

// UiMovies::Find for movie `id` with the key stored at `key` (the frame's
// +80): the movie's address (its table value's word).
uint32_t FindMovie(Guest& g, uint32_t sp, uint32_t key, uint32_t id, uint32_t lr) {
  guest::StoreU32(key, id);
  const uint32_t value = uint32_t(Call(g, sp, kUiMoviesFind, lr, {kMovieTable, key}));
  return guest::LoadU32(schema::UiMovieTableValue(value).value_address());
}

// UiMovie::FindNode(movie, group, index).
uint32_t FindNode(Guest& g, uint32_t sp, uint32_t movie, uint32_t group, uint32_t index,
                  uint32_t lr) {
  return uint32_t(Call(g, sp, kFindNode, lr, {movie, group, index}));
}

// A screen's page set to `page`: the page it leaves kept when it changes,
// the step and queued step cleared (-1).
void SetPage(uint32_t pages, uint32_t page) {
  const schema::PageObject p(pages);
  const uint32_t old = p.page_bits();
  if (old != page) {
    p.set_previous_page_bits(old);
  }
  p.set_step_bits(0xFFFFFFFFu);
  p.set_page_bits(page);
  p.set_queued_step_bits(0xFFFFFFFFu);
}

// The UI movie helpers by address (their varargs left 0, the user's call
// of 2026-10-30 for native callers of SetText and SetNodeText).
constexpr uint32_t kChild = 0x8259D658;
constexpr uint32_t kSetText = 0x8211C1F8;
constexpr uint32_t kSetNodeText = 0x8211C7E8;
constexpr uint32_t kHideNode = 0x8211AC48;
constexpr uint32_t kShowNode = 0x8211AC00;
constexpr uint32_t kResetPose = 0x8211ABA8;
constexpr uint32_t kFinishNamed = 0x8211DF20;
constexpr uint32_t kPlayNamed = 0x8211DAC8;
constexpr uint32_t kLoopLast = 0x8211DDE8;
constexpr uint32_t kScrollText = 0x8211C570;
constexpr uint32_t kSub8211C5F8 = 0x8211C5F8;
constexpr uint32_t kRun = 0x8211E1B8;
constexpr uint32_t kMenuSoundPlay = 0x821103F0;
constexpr uint32_t kMenuPressed = 0x821864C8;
constexpr uint32_t kMenuStep = 0x82186568;

// UiMovie::Child(node, index).
uint32_t Child(Guest& g, uint32_t sp, uint32_t node, uint32_t index, uint32_t lr) {
  return uint32_t(Call(g, sp, kChild, lr, {node, index}));
}
uint64_t SetText(Guest& g, uint32_t sp, uint32_t movie, uint32_t group, uint32_t index,
                 uint32_t text, uint32_t lr) {
  return Call(g, sp, kSetText, lr, {movie, group, index, text});
}
uint64_t SetNodeText(Guest& g, uint32_t sp, uint32_t movie, uint32_t node, uint32_t text,
                     uint32_t lr) {
  return Call(g, sp, kSetNodeText, lr, {movie, node, text});
}

// A word of a node FindNode answered (+80 its visibility, +108 its texture
// entry), stored through the UI movie's view as the lifted code does.
void SetNodeWord(uint32_t node, uint32_t offset, uint32_t value) {
  schema::UiMovie(node).store_at(offset, 4, value);
}
// A child node's visibility (+80) and texture entry (+108).
void SetVisible(uint32_t node, uint32_t value) {
  guest::StoreU32(schema::UiMovieNode(node).visible_address(), value);
}
void SetTextureEntry(uint32_t node, uint32_t value) {
  guest::StoreU32(schema::UiMovieNode(node).texture_entry_address(), value);
}

// A menu's state reset: cursor, steps and flags 0, its last item and wrap.
void ResetMenu(uint32_t address, uint32_t last_item, uint32_t wraps) {
  const schema::FrontEndMenu m(address);
  m.set_last_item_bits(last_item);
  m.set_first_item_bits(0);
  m.set_wraps_bits(wraps);
  m.set_cursor_bits(0);
  m.set_previous_bits(0);
  m.set_moved_bits(0);
  m.set_wrapped_bits(0);
  m.set_visible_row_bits(0);
  m.set_previous_row_bits(0);
  m.set_side_bits(0);
  m.set_player_bits(0);
  m.set_up_down_locked_bits(0);
  m.set_left_right_steps_bits(0);
  m.set_shoulders_step_bits(0);
}

// The ranking's list menu ([0x828161CC]) put on row `cursor` of `last` + 1.
void SetListMenu(uint32_t cursor, uint32_t last) {
  const schema::FrontEndMenu m(guest::LoadU32(G::ranking_menu2_address()));
  m.set_cursor_bits(cursor);
  m.set_previous_bits(cursor);
  m.set_first_item_bits(0);
  m.set_last_item_bits(last);
  m.set_wraps_bits(0);
  m.set_moved_bits(0);
  m.set_list_wrapped_bits(0);
  m.set_first_row_bits(0);
  m.set_rows_shown_bits(8);
  m.set_side_bits(0);
  m.set_player_bits(0);
  m.set_up_down_locked_bits(0);
  m.set_left_right_steps_bits(0);
}
uint32_t ListCursor() {
  return schema::FrontEndMenu(guest::LoadU32(G::ranking_menu2_address())).cursor_bits();
}

// A value kept within 0 to 6 (the seven rows' highlight).
uint32_t Clamp6(uint32_t value) {
  const int32_t v = int32_t(value);
  return v < 0 ? 0 : v > 6 ? 6 : uint32_t(v);
}

// Both screen fades done (their counts 0).
bool FadesDone() {
  return (guest::LoadU32(kFadeOutCount) | guest::LoadU32(kFadeInCount)) == 0;
}

// A nested call to one of this unit's ports, from the frame `sp`. Only a
// port returning lifted::Result leaves its f1 in the caller's (as the
// lifted code takes o.f1); one returning a plain word leaves the caller's
// f1 as it was.
template <typename Fn>
auto Nested(Guest& g, uint32_t sp, Fn fn) {
  Guest inner{sp, g.r13, g.f1};
  auto result = fn(inner);
  if constexpr (std::is_same_v<decltype(result), lifted::Result>) {
    g.f1 = inner.f1;
  }
  return result;
}

// A screen's step `step` queued before page `next` (page -1 meanwhile;
// the page it leaves kept when it isn't `next`).
void SetPageStep(uint32_t pages, uint32_t next, uint32_t step) {
  const schema::PageObject p(pages);
  const uint32_t old = p.page_bits();
  if (old != next) {
    p.set_previous_page_bits(old);
  }
  p.set_queued_step_bits(0xFFFFFFFFu);
  p.set_step_bits(step);
  p.set_next_page_bits(next);
  p.set_page_bits(0xFFFFFFFFu);
}

uint32_t RankingPages() { return guest::LoadU32(G::ranking_pages_address()); }
schema::NetRankingData RankingData() {
  return schema::NetRankingData(guest::LoadU32(G::ranking_data_address()));
}
uint32_t Session() { return guest::LoadU32(kSessionGlobal); }

// The leaderboard read's results (an XUSER_STATS_READ_RESULTS at
// [0x826C6AD4]): its first view's rows (XUSER_STATS_ROW, 48 bytes: +8 the
// rank, +24 the gamertag, +44 the columns), or 0 with no results.
uint32_t Results() { return guest::LoadU32(G::leaderboard_results_address()); }
uint32_t ResultRows(uint32_t results) {
  return guest::LoadU32(guest::LoadU32(results + 4) + 12);
}

}  // namespace network_mode::screens6

namespace network_mode::NetRanking {

using namespace screens6;

// (5, 43): ModeType12::Interrupt's message. The data's +12 set, the page
// kept in +16, page 2, message 37 posted.
void Sub822826E8(uint32_t dispatcher) {
  RankingData().set_unknown_12_bits(1);
  const uint32_t pages = RankingPages();
  RankingData().set_unknown_16_bits(schema::PageObject(pages).page_bits());
  SetPage(pages, 2);
  PostRing(dispatcher, 37);
}

// (5, 24): the ranking's movie finished, and deleted when +9616 is set
// (+9608 cleared then).
uint64_t Sub82282788(Guest& g, uint32_t machine) {
  const uint32_t frame = MakeFrame(g, 112);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x822827B4);
  uint64_t r3 = Call(g, frame, kFinishAll, 0x822827BC, {movie});
  if (guest::LoadU32(machine + 9616) != 0) {
    r3 = Call(g, frame, kMoviesDelete, 0x822827D0, {kRankingMovie});
    guest::StoreU32(machine + 9608, 0);
  }
  return r3;
}

// (8, 3): message 9 posted, +9604 = 9.
void Sub822827F0(uint32_t machine, uint32_t dispatcher) {
  PostRing(dispatcher, 9);
  guest::StoreU32(machine + 9604, 9);
}

// The leaderboard read's poll (probably): the session's read state kept in
// the data's +28; with no signed-in Live user, page 2 and the read
// cleared; else by the state: 1 and 2 the "Now Loading" print (2 after
// message 37, page 2, +20 = 4), 3 and others an error page (+20 = 4 or 5,
// page 2, message 37), 3 with the session's +0x13CD30 set page 13.
uint64_t Sub822828F8(Guest& g, uint32_t dispatcher) {
  g.f1 = 0.0;  // the lifted body has no f1 parameter: its calls start from 0
  const uint32_t frame = MakeFrame(g, 112);
  const uint32_t read_state = guest::LoadU32(schema::Session(Session()).read_state_address());
  RankingData().set_unknown_28_bits(read_state);
  const uint64_t signin = Call(g, frame, kXUserGetSigninState, 0x8228292C,
                               {guest::LoadU32(G::player_controller_address())});
  if (uint32_t(signin) != 2) {
    SetPage(RankingPages(), 2);
    RankingData().set_unknown_40_bits(0);
    RankingData().set_unknown_36_bits(0);
    guest::StoreU32(schema::Session(Session()).read_state_address(), 0);
    return signin;
  }
  const uint32_t state = RankingData().unknown_28_bits();
  // The prints' strings (their 4th argument), 0x82011A6C to 0x82011A8C.
  uint32_t text = 0;
  uint32_t error_page = 0;
  uint64_t r3 = 0;
  if (state == 1) {
    text = 0x82011A6C;
  } else if (state == 2) {
    PostRing(dispatcher, 37);
    SetPage(RankingPages(), 2);
    RankingData().set_unknown_20_bits(4);
    RankingData().set_unknown_24_bits(0xFFFFFFFFu);
    text = 0x82011A74;
  } else if (state == 3) {
    r3 = Call(g, frame, kNowLoadingPrint, 0x822829E0, {100, 200, 1, 0x82011A7C});
    const uint32_t session = Session();
    if (guest::LoadU32(session + kSessionWord13CD30) != 0) {
      guest::StoreU32(schema::Session(session).unknown_160_address(), 0);
      SetPage(RankingPages(), 13);
      return r3;
    }
    error_page = 4;
  } else {
    r3 = Call(g, frame, kNowLoadingPrint, 0x822829CC,
              {100, 200, 1, state == 4 ? 0x82011A84u : 0x82011A8Cu});
    error_page = 5;
  }
  if (error_page != 0) {
    RankingData().set_unknown_20_bits(error_page);
    RankingData().set_unknown_24_bits(0xFFFFFFFFu);
    SetPage(RankingPages(), 2);
    PostRing(dispatcher, 37);
    return r3;
  }
  return Call(g, frame, kNowLoadingPrint, 0x82282B70, {100, 200, 1, text});
}

// (5, ?): message 24 posted (the movie's finish, Sub82282788).
void Sub82282B78(uint32_t dispatcher) { PostRing(dispatcher, 24); }

// Starts the leaderboard read (probably): with no signed-in Live user page
// 2; else (with `post`) dialog 10's word = 7 and message 16, the Live state
// 4109, the read state cleared, sub_8227F9D8(the menu's cursor, the data's
// +8), the session's +160 = 2, and `user_word` in the session's +0x13CD30
// (when 0, `live_context` in its +192 too).
uint64_t Sub82282BC8(Guest& g, uint32_t live_context, uint32_t user_word, uint32_t post,
                     uint32_t dispatcher) {
  g.f1 = 0.0;  // the lifted body has no f1 parameter: its calls start from 0
  const uint32_t frame = MakeFrame(g, 128);
  const uint64_t signin = Call(g, frame, kXUserGetSigninState, 0x82282BF0,
                               {guest::LoadU32(G::player_controller_address())});
  if (uint32_t(signin) != 2) {
    SetPage(RankingPages(), 2);
    return signin;
  }
  if (post != 0) {
    G::set_dialog10_word(7);
    PostRing(dispatcher, 16);
  }
  CallEntry(g, frame, lifted::entry::e822927B0, 0x82282C94, {4109});
  guest::StoreU32(schema::Session(Session()).read_state_address(), 0);
  const uint32_t data_word = RankingData().unknown_8_bits();
  const uint32_t cursor =
      schema::FrontEndMenu(guest::LoadU32(G::ranking_menu_address())).cursor_bits();
  Call(g, frame, 0x8227F9D8, 0x82282CBC, {cursor, data_word});
  guest::StoreU32(schema::Session(Session()).unknown_160_address(), 2);
  const uint32_t session = Session();
  if (user_word != 0) {
    guest::StoreU32(session + kSessionWord13CD30, user_word);
  } else {
    guest::StoreU32(session + kSessionWord13CD30, 0);
    guest::StoreU32(schema::Session(Session()).unknown_192_address(), live_context);
  }
  return cursor;
}

// Unless [0x826C6080] is 997: message 37 posted, sub_82292338(the session)
// asked; the data's +104 = 2 when it answers non-zero, else 3; page 2.
uint64_t Sub82282CF8(Guest& g, uint64_t r3) {
  g.f1 = 0.0;  // the lifted body has no f1 parameter: its calls start from 0
  const uint32_t dispatcher = uint32_t(r3);
  if (guest::LoadU32(kGlobal826C6080) == 997) {
    return r3;  // r3 left as it came
  }
  const uint32_t frame = MakeFrame(g, 96);
  PostRing(dispatcher, 37);
  r3 = Call(g, frame, 0x82292338, 0x82282D64, {Session()});
  RankingData().set_unknown_104_bits(uint32_t(r3) != 0 ? 2 : 3);
  SetPage(RankingPages(), 2);
  return r3;
}

// The ranking movie's nodes for a page (probably): node 0's +80 = 1, nodes
// 4 and 5's +108 = 0, node 1's +80 = 1, nodes 6 and 7's +108 = 1, nodes 2
// and 10's +80 = 0; stops at the first node missing.
uint64_t Sub82282DE8(Guest& g) {
  g.f1 = 0.0;  // the lifted body has no f1 parameter: its calls start from 0
  const uint32_t frame = MakeFrame(g, 128);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x82282E0C);
  uint32_t node = FindNode(g, frame, movie, 1, 0, 0x82282E20);
  if (node == 0) return 0;
  schema::UiMovie(node).store_at(80, 4, 1);
  uint32_t a = FindNode(g, frame, movie, 1, 4, 0x82282E40);
  uint32_t b = FindNode(g, frame, movie, 1, 5, 0x82282E54);
  if (a == 0 || b == 0) return b;
  schema::UiMovie(a).store_at(108, 4, 0);
  schema::UiMovie(b).store_at(108, 4, 0);
  node = FindNode(g, frame, movie, 1, 1, 0x82282E84);
  if (node == 0) return 0;
  schema::UiMovie(node).store_at(80, 4, 1);
  a = FindNode(g, frame, movie, 1, 6, 0x82282EA0);
  b = FindNode(g, frame, movie, 1, 7, 0x82282EB4);
  if (a == 0 || b == 0) return b;
  schema::UiMovie(a).store_at(108, 4, 1);
  schema::UiMovie(b).store_at(108, 4, 1);
  node = FindNode(g, frame, movie, 1, 2, 0x82282EE0);
  if (node == 0) return 0;
  schema::UiMovie(node).store_at(80, 4, 0);
  node = FindNode(g, frame, movie, 1, 10, 0x82282EFC);
  if (node == 0) return 0;
  schema::UiMovie(node).store_at(80, 4, 0);
  return node;
}

// The ranking movie's nodes 0, 1, 2 and 10: +80 = 0 each, up to the first
// missing.
uint64_t Sub82282F10(Guest& g) {
  g.f1 = 0.0;  // the lifted body has no f1 parameter: its calls start from 0
  const uint32_t frame = MakeFrame(g, 160);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x82282F34);
  constexpr uint32_t kNodes[4] = {0, 1, 2, 10};
  uint32_t node = 0;
  for (uint32_t id : kNodes) {
    node = FindNode(g, frame, movie, 1, id, 0x82282F70);
    if (node == 0) break;
    schema::UiMovie(node).store_at(80, 4, 0);
  }
  return node;
}

// Sub82282F10, then node 0's +80 = 1 and nodes 4 and 5's +108 = 0.
uint64_t Sub82282F98(Guest& g) {
  g.f1 = 0.0;  // the lifted body has no f1 parameter: its calls start from 0
  const uint32_t frame = MakeFrame(g, 112);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x82282FC4);
  Nested(g, frame, [](Guest& inner) { return Sub82282F10(inner); });
  const uint32_t node = FindNode(g, frame, movie, 1, 0, 0x82282FDC);
  if (node == 0) return 0;
  schema::UiMovie(node).store_at(80, 4, 1);
  const uint32_t a = FindNode(g, frame, movie, 1, 4, 0x82282FFC);
  const uint32_t b = FindNode(g, frame, movie, 1, 5, 0x82283010);
  if (a == 0 || b == 0) return b;
  schema::UiMovie(a).store_at(108, 4, 0);
  schema::UiMovie(b).store_at(108, 4, 0);
  return b;
}

// Sub82282F10, then node 0's +80 = 1 and nodes 4 and 5's +108 = 1.
uint64_t Sub82283048(Guest& g) {
  g.f1 = 0.0;  // the lifted body has no f1 parameter: its calls start from 0
  const uint32_t frame = MakeFrame(g, 128);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x8228306C);
  Nested(g, frame, [](Guest& inner) { return Sub82282F10(inner); });
  const uint32_t node = FindNode(g, frame, movie, 1, 0, 0x82283084);
  if (node == 0) return 0;
  schema::UiMovie(node).store_at(80, 4, 1);
  const uint32_t a = FindNode(g, frame, movie, 1, 4, 0x822830A4);
  const uint32_t b = FindNode(g, frame, movie, 1, 5, 0x822830B8);
  if (a == 0 || b == 0) return b;
  schema::UiMovie(a).store_at(108, 4, 1);
  schema::UiMovie(b).store_at(108, 4, 1);
  return b;
}

// The ranking's set-up (probably its (4, 1) handler's body): the movie's
// pose reset and finished; the data's rows and state reset (+76, +92,
// +96, +32, +52, +36, +12, +44, +16, +64, +60, +28, +100 = 0; +48, +104,
// +80, +24, +20 = -1; +40 = 1); the second menu reset (1 item, no wrap) and
// the first (7 items, wrapping); the header texts (group 13, 5 to 10, from
// the table at 0x82637C18); rows 1 to 27 hidden (group 6's children 6 to 9
// and group 7's node row + 5); the column texts, Sub82282DE8, group 14's
// labels, the tabs' animations (97 or 98 by the data's +8), the help text;
// the data's +0 = 1 and +4 = 0.
lifted::Result Sub822830D8(Guest& g) {
  const uint32_t frame = MakeFrame(g, 176);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x822830FC);
  Call(g, frame, kResetPose, 0x8228310C, {movie});
  Call(g, frame, kFinishAll, 0x82283114, {movie});
  {
    const schema::NetRankingData d = RankingData();
    d.set_row_limit_bits(0);
    d.set_unknown_48_bits(0xFFFFFFFFu);
    d.set_unknown_96_bits(0);
    d.set_unknown_92_bits(0);
    d.set_unknown_32_bits(0);
    d.set_unknown_52_bits(0);
    d.set_unknown_104_bits(0xFFFFFFFFu);
    d.set_unknown_36_bits(0);
    d.set_unknown_12_bits(0);
    d.set_unknown_40_bits(1);
    d.set_unknown_44_bits(0);
    d.set_row_count_bits(0xFFFFFFFFu);
    d.set_unknown_16_bits(0);
    d.set_unknown_64_bits(0);
    d.set_unknown_60_bits(0);
    d.set_unknown_24_bits(0xFFFFFFFFu);
    d.set_unknown_20_bits(0xFFFFFFFFu);
    d.set_unknown_28_bits(0);
    d.set_unknown_100_bits(0);
  }
  ResetMenu(guest::LoadU32(G::ranking_menu2_address()), 1, 0);
  ResetMenu(guest::LoadU32(G::ranking_menu_address()), 7, 1);
  constexpr uint32_t kHeaderTexts = 0x82637C18;
  for (uint32_t i = 0; i < 6; i++) {
    SetText(g, frame, movie, 13, i + 5, guest::LoadU32(kHeaderTexts + 4 * i), 0x8228325C);
  }
  for (uint32_t row = 1; row <= 27; row++) {
    const uint32_t node = FindNode(g, frame, movie, 6, row, 0x82283284);
    SetVisible(Child(g, frame, node, 6, 0x82283290), 0);
    SetVisible(Child(g, frame, node, 7, 0x822832A4), 0);
    SetVisible(Child(g, frame, node, 8, 0x822832B8), 0);
    SetVisible(Child(g, frame, node, 9, 0x822832CC), 0);
    Call(g, frame, kHideNode, 0x822832E4, {movie, 6, row});
    SetNodeWord(FindNode(g, frame, movie, 7, row + 5, 0x822832F4), 80, 0);
  }
  SetText(g, frame, movie, 7, 55, 402, 0x82283318);
  SetText(g, frame, movie, 7, 56, 401, 0x8228332C);
  SetText(g, frame, movie, 7, 57, 407, 0x82283340);
  SetText(g, frame, movie, 7, 58, 408, 0x82283354);
  Nested(g, frame, [](Guest& inner) { return Sub82282DE8(inner); });
  const uint32_t label0 = FindNode(g, frame, movie, 14, 0, 0x82283368);
  const uint32_t label10 = FindNode(g, frame, movie, 14, 10, 0x8228337C);
  const uint32_t label11 = FindNode(g, frame, movie, 14, 11, 0x82283390);
  SetNodeText(g, frame, movie, label10, 0, 0x822833A4);
  SetNodeText(g, frame, movie, label11, 1, 0x822833B4);
  SetNodeText(g, frame, movie, label0, 322, 0x822833C4);
  Call(g, frame, kFinishNamed, 0x822833D0, {movie, 97});
  Call(g, frame, kFinishNamed, 0x822833DC, {movie, 98});
  const uint32_t tab = RankingData().unknown_8_bits() != 0 ? 97 : 98;
  Call(g, frame, kPlayNamed, 0x82283410, {movie, tab, 0, 0, 0, 0});
  Call(g, frame, kLoopLast, 0x82283418, {movie});
  SetText(g, frame, movie, 2, 0, 965, 0x8228342C);
  Call(g, frame, kScrollText, 0x82283440, {movie, 2, 0, 1});
  const uint64_t r3 = Call(g, frame, kSub8211C5F8, 0x82283450, {movie, 2, 0});
  RankingData().set_unknown_0_bits(1);
  RankingData().set_back_bits(0);
  return {r3, g.f1};
}

// The ranking's eight rows' texts cleared (group 17, rows 1 to 8: children
// 6, 7, 8, 1 and 0 given texts 531, 534, 534, 534 and 533, child 2's child
// 0's texture entry 0), and row 31 of group -1 the same when the data's +44
// is 0.
lifted::Result Sub82283468(Guest& g) {
  const uint32_t frame = MakeFrame(g, 128);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x8228348C);
  // One row's texts; `lr` the first Child call's return address.
  auto clear_row = [&](uint32_t row, uint32_t lr) {
    SetNodeText(g, frame, movie, Child(g, frame, row, 6, lr), 531, lr + 0x10);
    SetNodeText(g, frame, movie, Child(g, frame, row, 7, lr + 0x1C), 534, lr + 0x2C);
    SetNodeText(g, frame, movie, Child(g, frame, row, 8, lr + 0x38), 534, lr + 0x48);
    SetNodeText(g, frame, movie, Child(g, frame, row, 1, lr + 0x54), 534, lr + 0x64);
    SetNodeText(g, frame, movie, Child(g, frame, row, 0, lr + 0x70), 533, lr + 0x80);
    const uint32_t icon = Child(g, frame, Child(g, frame, row, 2, lr + 0x8C), 0, lr + 0x94);
    SetTextureEntry(icon, 0);
    return icon;
  };
  uint32_t r3 = 0;
  for (uint32_t i = 1; i <= 8; i++) {
    r3 = clear_row(FindNode(g, frame, movie, 17, i, 0x822834AC), 0x822834B8);
  }
  if (RankingData().unknown_44_bits() == 0) {
    r3 = clear_row(FindNode(g, frame, movie, 0xFFFFFFFFu, 31, 0x82283580), 0x8228358C);
  }
  return {r3, g.f1};
}

// The ranking's shown rows filled (probably its draw of the list): the
// arrows (group -1's nodes 33 and 34) hidden or shown by the window's place
// (fewer than 7 rows both hidden; at the top 33, at the end 34); then for
// each row from the data's first to last row (group 17's node 1 on): shown,
// its time (sub_82282150 into the frame's +88), its columns' texts (column
// 2's value + 1646 and + 1718), the gamertag, the rank and the car's logo
// (Leaderboard::CarLogo of column 1's value) from the results' row.
lifted::Result Sub82283630(Guest& g) {
  const uint32_t frame = MakeFrame(g, 208);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x82283654);
  const uint32_t first_results = Results();
  const uint32_t first_rank =
      first_results != 0 ? guest::LoadU32(ResultRows(first_results) + 8) : 0xFFFFFFFFu;
  const schema::NetRankingData d = RankingData();
  const uint32_t first = d.first_row_bits();
  const uint32_t last = d.last_row_bits();
  const uint32_t limit = d.row_limit_bits();
  const uint32_t shown = last - first;
  uint64_t r3 = 0;
  if (int32_t(limit) < 7) {
    Call(g, frame, kHideNode, 0x822836B4, {movie, 0xFFFFFFFFu, 33});
    r3 = Call(g, frame, kHideNode, 0x822836E8, {movie, 0xFFFFFFFFu, 34});
  } else if (first + (first_rank - 1) == 0) {
    r3 = Call(g, frame, kHideNode, 0x822836E8, {movie, 0xFFFFFFFFu, 33});
  } else if (last + (first_rank - 1) == d.row_count_bits()) {
    r3 = Call(g, frame, kHideNode, 0x822836E8, {movie, 0xFFFFFFFFu, 34});
  } else {
    Call(g, frame, kShowNode, 0x822836F4, {movie, 0xFFFFFFFFu, 33});
    r3 = Call(g, frame, kShowNode, 0x82283704, {movie, 0xFFFFFFFFu, 34});
  }
  uint32_t index = first;
  for (uint32_t i = 1; i <= shown; i++, index++) {
    const uint32_t offset = index * 48;  // the results' row
    const uint32_t row = FindNode(g, frame, movie, 17, i, 0x8228372C);
    SetNodeWord(row, 80, 1);
    const uint32_t time_node = Child(g, frame, row, 6, 0x82283740);
    uint32_t results = Results();
    const uint32_t car = results != 0
                             ? guest::LoadU32(guest::LoadU32(ResultRows(results) + offset + 44) + 40)
                             : 0xFFFFFFFFu;
    const uint32_t logo = uint32_t(CallEntry(g, frame, lifted::entry::e8225FFC8, 0x82283770, {car}));
    results = Results();
    const uint32_t column2 =
        results != 0 ? guest::LoadU32(guest::LoadU32(ResultRows(results) + offset + 44) + 64)
                     : 0xFFFFFFFFu;
    // NetRankingTime at the frame's +88: milliseconds, seconds, minutes.
    guest::StoreU32(frame + 96, 0);
    guest::StoreU32(frame + 92, 0);
    guest::StoreU32(frame + 88, 0);
    Call(g, frame, 0x82282150, 0x822837B4, {index, frame + 88});
    Call(g, frame, kSetNodeText, 0x822837D0,
         {movie, time_node, 528, guest::LoadU32(frame + 96), guest::LoadU32(frame + 92),
          guest::LoadU32(frame + 88)});
    SetNodeText(g, frame, movie, Child(g, frame, row, 7, 0x822837DC), column2 + 1646, 0x822837EC);
    SetNodeText(g, frame, movie, Child(g, frame, row, 8, 0x822837F8), column2 + 1718, 0x82283808);
    const uint32_t name_node = Child(g, frame, row, 1, 0x82283814);
    results = Results();
    const uint32_t name = results != 0 ? ResultRows(results) + offset + 24 : 0;
    Call(g, frame, 0x8211C8A0, 0x82283844, {movie, name_node, name});  // SetNodeCharText
    const uint32_t rank_node = Child(g, frame, row, 0, 0x82283850);
    results = Results();
    const uint32_t rank = results != 0 ? guest::LoadU32(ResultRows(results) + offset + 8)
                                       : 0xFFFFFFFFu;
    Call(g, frame, kSetNodeText, 0x82283884, {movie, rank_node, 8, rank});
    const uint32_t icon = Child(g, frame, Child(g, frame, row, 2, 0x82283890), 0, 0x82283898);
    SetTextureEntry(icon, logo);
    r3 = icon;
  }
  return {r3, g.f1};
}

// The player's own row (group -1's node 31; probably drawn under the
// list) when the data's +44 is 0: with no rank (+48 -1) the time attack
// car's logo (sub_82291478's car) and column texts from the session's +216,
// the time and rank texts 531 and 533; else the results' row +48 - +52 (its
// time, rank, columns and car), and +44 = 1. Then the columns' texts, the
// session's gamertag (+248) and the logo.
lifted::Result Sub822838B8(Guest& g) {
  const uint32_t frame = MakeFrame(g, 192);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x822838DC);
  const uint32_t index = RankingData().unknown_48_bits() - RankingData().unknown_52_bits() + 1;
  const uint32_t first = FindNode(g, frame, movie, 0xFFFFFFFFu, 31, 0x82283908);
  const uint32_t row = FindNode(g, frame, movie, 0xFFFFFFFFu, 31, 0x8228391C);
  SetNodeWord(first, 80, 1);
  if (RankingData().unknown_44_bits() != 0) {
    return {row, g.f1};
  }
  uint32_t logo = 0;
  uint32_t column2 = 0;
  if (RankingData().unknown_48_bits() == 0xFFFFFFFFu) {
    const uint32_t car = uint32_t(Call(g, frame, 0x82291478, 0x82283A48, {}));
    logo = uint32_t(CallEntry(g, frame, lifted::entry::e8225FFC8, 0x82283A4C, {car}));
    column2 = guest::LoadU32(schema::Session(Session()).ta_car_word_address());
    SetNodeText(g, frame, movie, Child(g, frame, row, 6, 0x82283A64), 531, 0x82283A74);
    SetNodeText(g, frame, movie, Child(g, frame, row, 0, 0x82283A80), 533, 0x82283A90);
  } else {
    const uint32_t offset = index * 48;
    uint32_t results = Results();
    const uint32_t car = results != 0
                             ? guest::LoadU32(guest::LoadU32(ResultRows(results) + offset + 44) + 40)
                             : 0xFFFFFFFFu;
    logo = uint32_t(CallEntry(g, frame, lifted::entry::e8225FFC8, 0x8228397C, {car}));
    results = Results();
    column2 = results != 0
                  ? guest::LoadU32(guest::LoadU32(ResultRows(results) + offset + 44) + 64)
                  : 0xFFFFFFFFu;
    const uint32_t time_node = Child(g, frame, row, 6, 0x822839B8);
    guest::StoreU32(frame + 96, 0);
    guest::StoreU32(frame + 92, 0);
    guest::StoreU32(frame + 88, 0);
    Call(g, frame, 0x82282150, 0x822839D8, {index, frame + 88});
    Call(g, frame, kSetNodeText, 0x822839F4,
         {movie, time_node, 528, guest::LoadU32(frame + 96), guest::LoadU32(frame + 92),
          guest::LoadU32(frame + 88)});
    const uint32_t rank_node = Child(g, frame, row, 0, 0x82283A00);
    results = Results();
    const uint32_t rank = results != 0 ? guest::LoadU32(ResultRows(results) + offset + 8)
                                       : 0xFFFFFFFFu;
    Call(g, frame, kSetNodeText, 0x82283A38, {movie, rank_node, 8, rank});
    RankingData().set_unknown_44_bits(1);
  }
  SetNodeText(g, frame, movie, Child(g, frame, row, 7, 0x82283A9C), column2 + 1646, 0x82283AAC);
  SetNodeText(g, frame, movie, Child(g, frame, row, 8, 0x82283AB8), column2 + 1718, 0x82283AC8);
  const uint32_t name_node = Child(g, frame, row, 1, 0x82283AD4);
  // The session's +248: the player's gamertag (probably).
  Call(g, frame, 0x8211C8A0, 0x82283AE8,
       {movie, name_node, schema::Session(Session()).cleared_address()});
  const uint32_t icon = Child(g, frame, Child(g, frame, row, 2, 0x82283AF4), 0, 0x82283AFC);
  SetTextureEntry(icon, logo);
  return {icon, g.f1};
}

// sub_822822C0(the data, row): scrolls the shown rows to start at `row`.
void ScrollRows(Guest& g, uint32_t sp, uint32_t row) {
  Call(g, sp, 0x822822C0, 0, {RankingData().address, row});
}

// The ranking list's step by the data's +32 (set by the input: 0 to the
// player's own rank, 1 the list menu's row, 2 a page up, 3 a page down, 4
// the top, 5 the end, 6 a hundred up, 7 a hundred down; probably): the
// rows scrolled (sub_822822C0), the highlight (+60, +64) and the list menu
// moved; the data's +84 = the rows a page (up to 7); +32 cleared; the
// highlight's animation (119 + row), the menu's tab text (group -1's 29,
// from the table at 0x82637C18), the tab's +8 (30), the help text.
lifted::Result Sub82283B08(Guest& g) {
  const uint32_t frame = MakeFrame(g, 128);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x82283B2C);
  schema::NetRankingData d = RankingData();
  if (d.unknown_48_bits() != 0xFFFFFFFFu) {
    d.set_unknown_44_bits(0);
    d = RankingData();
  }
  const uint32_t limit = d.row_limit_bits();
  const bool full_page = int32_t(limit) >= 7;
  d.set_unknown_84_bits(full_page ? 7 : limit);
  d = RankingData();
  const uint32_t count = d.row_count_bits();
  const uint32_t last = count - 1;
  const uint32_t action = d.unknown_32_bits();
  // Sets the highlight's two words.
  auto set_highlight = [](uint32_t at60, uint32_t at64) {
    RankingData().set_unknown_64_bits(at64);
    RankingData().set_unknown_60_bits(at60);
  };
  if (action <= 7) {
    switch (action) {
      case 0: {
        const uint32_t rank = d.unknown_48_bits();
        if (rank == 0xFFFFFFFFu) {
          d.set_unknown_60_bits(0);
          d.set_unknown_64_bits(0);
          ScrollRows(g, frame, 0);
          SetListMenu(0, last);
        } else if (!full_page) {
          ScrollRows(g, frame, 0);
          const uint32_t own = RankingData().unknown_48_bits();
          set_highlight(Clamp6(own), Clamp6(own));
          SetListMenu(RankingData().unknown_48_bits(), last);
        } else {
          const uint32_t row = int32_t(rank - 4) < 0 ? 0 : rank - 4;
          ScrollRows(g, frame, row);
          const schema::NetRankingData e = RankingData();
          if (row != 0 && e.first_row_bits() != 0) {
            const uint32_t own = e.unknown_48_bits();
            if (last - own >= 4) {
              e.set_unknown_60_bits(4);
              e.set_unknown_64_bits(4);
            } else {
              const uint32_t at = own - last + 6;
              set_highlight(Clamp6(at), Clamp6(at));
            }
          } else {
            const uint32_t own = e.unknown_48_bits();
            set_highlight(Clamp6(own), Clamp6(own));
          }
          SetListMenu(RankingData().unknown_48_bits(), last);
        }
        break;
      }
      case 1:
      case 2: {
        const uint32_t row = action == 1 ? ListCursor() : ListCursor() - 7;
        ScrollRows(g, frame, row);
        RankingData().set_unknown_60_bits(0);
        RankingData().set_unknown_64_bits(0);
        SetListMenu(row, last);
        break;
      }
      case 3: {
        uint32_t row = ListCursor() + 7;
        if (row >= last) {
          if (row > last) row = last;
          ScrollRows(g, frame, row);
          RankingData().set_unknown_60_bits(6);
          RankingData().set_unknown_64_bits(6);
        } else {
          ScrollRows(g, frame, row - d.unknown_60_bits());
        }
        SetListMenu(row, last);
        break;
      }
      case 4:
        ScrollRows(g, frame, 0);
        RankingData().set_unknown_60_bits(0);
        RankingData().set_unknown_64_bits(0);
        SetListMenu(0, last);
        break;
      case 5: {
        ScrollRows(g, frame, count);
        const schema::NetRankingData e = RankingData();
        uint32_t shown = e.last_row_bits() - e.first_row_bits();
        if (int32_t(e.row_count_bits()) <= 7) shown -= 1;
        e.set_unknown_60_bits(Clamp6(shown));
        e.set_unknown_64_bits(Clamp6(shown));
        SetListMenu(last, last);
        break;
      }
      case 6: {
        const uint32_t row = int32_t(ListCursor() - 100) < 0 ? 0 : ListCursor() - 100;
        ScrollRows(g, frame, row);
        SetListMenu(row, last);
        if (last < 100 || row == 0) {
          ScrollRows(g, frame, 0);
          RankingData().set_unknown_60_bits(0);
          RankingData().set_unknown_64_bits(0);
        } else {
          ScrollRows(g, frame, row - RankingData().unknown_60_bits());
        }
        break;
      }
      case 7: {
        const uint32_t ahead = ListCursor() + 100;
        const uint32_t row = ahead <= last ? ahead : last;
        if (last >= 100) {
          if (row == last) {
            ScrollRows(g, frame, row);
            RankingData().set_unknown_60_bits(6);
            RankingData().set_unknown_64_bits(6);
          } else {
            ScrollRows(g, frame, row - d.unknown_60_bits());
            const uint32_t left = last - row;
            if (left < 6) {
              set_highlight(Clamp6(left), Clamp6(left));
            }
          }
        } else {
          ScrollRows(g, frame, row);
          if (last >= 7) {
            RankingData().set_unknown_60_bits(6);
            RankingData().set_unknown_64_bits(6);
          } else {
            set_highlight(Clamp6(last), Clamp6(last));
          }
        }
        SetListMenu(row, last);
        break;
      }
    }
  }
  RankingData().set_unknown_32_bits(0);
  for (uint32_t i = 0; i < 7; i++) {
    Call(g, frame, kFinishNamed, 0x8228403C, {movie, 119 + i});
  }
  Call(g, frame, kPlayNamed, 0x8228406C, {movie, RankingData().unknown_60_bits() + 119, 0, 0, 0, 0});
  Call(g, frame, kLoopLast, 0x82284074, {movie});
  constexpr uint32_t kTabTexts = 0x82637C18;
  const uint32_t tab =
      schema::FrontEndMenu(guest::LoadU32(G::ranking_menu_address())).cursor_bits();
  SetText(g, frame, movie, 0xFFFFFFFFu, 29, guest::LoadU32(kTabTexts + 4 * tab), 0x822840A0);
  SetText(g, frame, movie, 0xFFFFFFFFu, 30, RankingData().unknown_8_bits() == 1 ? 0 : 1,
          0x822840C8);
  SetText(g, frame, movie, 2, 0, 966, 0x822840DC);
  Call(g, frame, kScrollText, 0x822840F0, {movie, 2, 0, 1});
  const uint64_t r3 = Call(g, frame, kSub8211C5F8, 0x82284100, {movie, 2, 0});
  return {r3, g.f1};
}

// A transition's step (`step` its word, 0 the first pass): the first pass
// fades out (ScreenFades::FadeOut); each runs the movie; 1 once both
// fades are done.
lifted::Result Sub82284108(Guest& g, uint32_t step) {
  const uint32_t frame = MakeFrame(g, 112);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x82284138);
  if (guest::LoadU32(step) == 0) {
    Call(g, frame, kFadeOut, 0x82284164, {guest::LoadU32(kFadeOutPasses), 0, 0, 0, 0});
    guest::StoreU32(step, 1);
  }
  Call(g, frame, kRun, 0x82284178, {movie, 0});
  return {FadesDone() ? 1u : 0u, g.f1};
}

// A transition's step: the first pass plays the menu's tab animation (59 +
// the cursor) and loops it; each runs the movie; answers 1.
lifted::Result Sub822841B8(Guest& g, uint32_t step) {
  const uint32_t frame = MakeFrame(g, 112);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x822841E8);
  if (guest::LoadU32(step) == 0) {
    const uint32_t cursor =
        schema::FrontEndMenu(guest::LoadU32(G::ranking_menu_address())).cursor_bits();
    Call(g, frame, kPlayNamed, 0x82284220, {movie, cursor + 59, 0, 0, 0, 0});
    Call(g, frame, kLoopLast, 0x82284228, {movie});
    guest::StoreU32(step, 1);
  }
  Call(g, frame, kRun, 0x8228423C, {movie, 0});
  return {1, g.f1};
}

// The ranking's intro step: the first pass clears the rows
// (Sub82283468), resets node 18, plays 138, 33 and 132 (looped) and fades
// in; each runs the movie; 1 (the arrows 33 and 34 shown) once the movie's
// Run answers 0 with both fades done.
lifted::Result Sub82284258(Guest& g, uint32_t step) {
  const uint32_t frame = MakeFrame(g, 112);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x82284288);
  if (guest::LoadU32(step) == 0) {
    Nested(g, frame, [](Guest& inner) { return Sub82283468(inner); });
    Call(g, frame, 0x8211A1E0, 0x822842AC, {movie, 0xFFFFFFFFu, 18});  // UiMovie::ResetNode
    Call(g, frame, kPlayNamed, 0x822842C8, {movie, 138, 0, 0, 0, 0});
    Call(g, frame, kPlayNamed, 0x822842E4, {movie, 33, 0, 0, 0, 0});
    Call(g, frame, kFinishNamed, 0x822842F0, {movie, 132});
    Call(g, frame, kPlayNamed, 0x8228430C, {movie, 132, 0, 0, 0, 0});
    Call(g, frame, kLoopLast, 0x82284314, {movie});
    Call(g, frame, kFadeIn, 0x82284330, {guest::LoadU32(kFadeInPasses), 0, 0, 0, 0});
    guest::StoreU32(step, 1);
  }
  const bool fades_done = FadesDone();
  const uint64_t running = Call(g, frame, kRun, 0x82284360, {movie, 0});
  if (uint32_t(running) != 0 || !fades_done) {
    return {0, g.f1};
  }
  Call(g, frame, kShowNode, 0x82284384, {movie, 0xFFFFFFFFu, 33});
  Call(g, frame, kShowNode, 0x82284394, {movie, 0xFFFFFFFFu, 34});
  return {1, g.f1};
}

// The ranking's tab change (probably): the old tab's animation finished
// (36 + the menu's previous) and the new one's played and looped; rows 1
// to 27 hidden; then the new tab's (the menu's cursor) row of group 6 and
// child shown, and its one or two column headers (group 7) shown, from the
// tables the original builds in its frame.
lifted::Result Sub822843B8(Guest& g) {
  const uint32_t frame = MakeFrame(g, 272);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x822843DC);
  auto menu = [] { return schema::FrontEndMenu(guest::LoadU32(G::ranking_menu_address())); };
  Call(g, frame, kFinishNamed, 0x822843F8, {movie, menu().previous_bits() + 36});
  Call(g, frame, kPlayNamed, 0x8228441C, {movie, menu().cursor_bits() + 36, 0, 0, 0, 0});
  Call(g, frame, kLoopLast, 0x82284424, {movie});
  // By tab: its group 6 row - 1, its second row - 1 (-1 none), and which
  // of children 6 to 9 marks it.
  constexpr uint32_t kChildren[4] = {6, 7, 8, 9};
  constexpr uint32_t kRow[8] = {0, 0, 2, 2, 5, 6, 3, 4};
  constexpr uint32_t kSecondRow[8] = {0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu,
                                      25, 26, 0xFFFFFFFFu, 0xFFFFFFFFu};
  constexpr uint32_t kChildPick[8] = {2, 3, 2, 3, 2, 0, 3, 2};
  for (uint32_t row = 1; row <= 27; row++) {
    const uint32_t node = FindNode(g, frame, movie, 6, row, 0x822844E0);
    SetVisible(Child(g, frame, node, 6, 0x822844EC), 0);
    SetVisible(Child(g, frame, node, 7, 0x82284500), 0);
    SetVisible(Child(g, frame, node, 8, 0x82284514), 0);
    SetVisible(Child(g, frame, node, 9, 0x82284528), 0);
    Call(g, frame, kHideNode, 0x82284540, {movie, 6, row});
    SetVisible(FindNode(g, frame, movie, 7, row + 5, 0x82284550), 0);
  }
  const uint32_t node = FindNode(g, frame, movie, 6, kRow[menu().cursor_bits()] + 1, 0x82284584);
  const uint32_t child = kChildren[kChildPick[menu().cursor_bits()]];
  SetVisible(Child(g, frame, node, child, 0x822845A8), 1);
  Call(g, frame, kShowNode, 0x822845D4, {movie, 6, kRow[menu().cursor_bits()] + 1});
  Call(g, frame, kShowNode, 0x822845F8, {movie, 6, kSecondRow[menu().cursor_bits()] + 1});
  uint32_t header = FindNode(g, frame, movie, 7, kRow[menu().cursor_bits()] + 6, 0x8228461C);
  SetVisible(header, 1);
  const uint32_t second = kSecondRow[menu().cursor_bits()];
  if (second != 0xFFFFFFFFu) {
    header = FindNode(g, frame, movie, 7, second + 6, 0x82284658);
    SetVisible(header, 1);
  }
  return {header, g.f1};
}

// The tabs' animation: 97 and 98 finished, 97 (the data's +8 set) or 98
// played and looped.
lifted::Result Sub82284668(Guest& g) {
  const uint32_t frame = MakeFrame(g, 112);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x82284690);
  Call(g, frame, kFinishNamed, 0x822846A0, {movie, 97});
  Call(g, frame, kFinishNamed, 0x822846AC, {movie, 98});
  const uint32_t tab = RankingData().unknown_8_bits() != 0 ? 97 : 98;
  Call(g, frame, kPlayNamed, 0x822846E0, {movie, tab, 0, 0, 0, 0});
  const uint64_t r3 = Call(g, frame, kLoopLast, 0x822846E8, {movie});
  return {r3, g.f1};
}

// A transition's step: the first pass flips the data's +8 (0 <-> 1) and
// plays the tabs' animation (Sub82284668); each runs the movie; answers 1.
lifted::Result Sub82284700(Guest& g, uint32_t step) {
  const uint32_t frame = MakeFrame(g, 112);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x82284730);
  if (guest::LoadU32(step) == 0) {
    const schema::NetRankingData d = RankingData();
    d.set_unknown_8_bits(d.unknown_8_bits() == 0 ? 1 : 0);
    Nested(g, frame, [](Guest& inner) { return Sub82284668(inner); });
    guest::StoreU32(step, 1);
  }
  Call(g, frame, kRun, 0x82284770, {movie, 0});
  return {1, g.f1};
}

// The list's step up or down (the list menu's +8: -1 up, 1 down): the
// first pass moves the highlight (+60, the old in +64), scrolling the rows
// at the window's ends (sub_822822C0; then the arrow's animation, 126 up or
// 127 down), finishes the highlight's animations and fills the rows
// (Sub82283630); each runs the movie, the highlight's animation played
// again once it stops; answers 1 when nothing scrolled (the highlight
// played again), else whether the movie's Run answered 0.
lifted::Result Sub82284790(Guest& g, uint32_t step) {
  const uint32_t frame = MakeFrame(g, 144);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x822847B8);
  bool scrolled = false;
  if (guest::LoadU32(step) == 0) {
    Call(g, frame, kFinishNamed, 0x822847DC, {movie, 127});
    Call(g, frame, kFinishNamed, 0x822847E8, {movie, 126});
    {
      const schema::NetRankingData d = RankingData();
      d.set_unknown_64_bits(d.unknown_60_bits());
    }
    const schema::FrontEndMenu list(guest::LoadU32(G::ranking_menu2_address()));
    const uint32_t direction = list.moved_bits();
    uint32_t arrow = 0;
    if (direction == 0xFFFFFFFFu) {
      RankingData().set_unknown_60_bits(RankingData().unknown_60_bits() - 1);
      const schema::NetRankingData d = RankingData();
      if (int32_t(d.unknown_60_bits()) < 0) {
        d.set_unknown_60_bits(0);
        const uint32_t cursor = ListCursor();
        if (uint32_t(Call(g, frame, 0x822822C0, 0x82284838, {RankingData().address, cursor})) != 0) {
          arrow = 126;
        }
      }
    } else if (direction == 1) {
      RankingData().set_unknown_60_bits(RankingData().unknown_60_bits() + 1);
      const schema::NetRankingData d = RankingData();
      const uint32_t rows = d.unknown_84_bits();
      if (int32_t(d.unknown_60_bits()) >= int32_t(rows)) {
        d.set_unknown_60_bits(rows - 1);
        const uint32_t cursor = ListCursor();
        const schema::NetRankingData e = RankingData();
        if (uint32_t(Call(g, frame, 0x822822C0, 0x82284898,
                          {e.address, cursor - e.unknown_60_bits()})) != 0) {
          arrow = 127;
        }
      }
    }
    if (arrow != 0) {
      Call(g, frame, kPlayNamed, 0x822848C0, {movie, arrow, 0, 0, 0, 0});
      scrolled = true;
    }
    for (uint32_t i = 0; i < 7; i++) {
      Call(g, frame, kFinishNamed, 0x822848D4, {movie, 119 + i});
    }
    Nested(g, frame, [](Guest& inner) { return Sub82283630(inner); });
    guest::StoreU32(step, 1);
  } else {
    scrolled = true;
  }
  const bool stopped = uint32_t(Call(g, frame, kRun, 0x82284900, {movie, 0})) == 0;
  if (stopped) {
    Call(g, frame, kPlayNamed, 0x82284930, {movie, RankingData().unknown_60_bits() + 119, 0, 0, 0, 0});
    Call(g, frame, kLoopLast, 0x82284938, {movie});
  }
  if (scrolled) {
    return {stopped ? 1u : 0u, g.f1};
  }
  for (uint32_t i = 0; i < 7; i++) {
    Call(g, frame, kFinishNamed, 0x82284950, {movie, 119 + i});
  }
  Call(g, frame, kPlayNamed, 0x82284980, {movie, RankingData().unknown_60_bits() + 119, 0, 0, 0, 0});
  Call(g, frame, kLoopLast, 0x82284988, {movie});
  return {1, g.f1};
}

// The list's page step (the list menu's +36: -1 a page up, 1 a page down):
// the first pass moves the list menu by 7 rows, scrolls the rows
// (sub_822822C0) and moves the highlight at the ends, finishes the
// highlight's animations and fills the rows (Sub82283630); each runs the
// movie, the highlight's animation played again once it stops; the first
// pass answers 1 (the highlight played again), the others whether the
// movie's Run answered 0.
lifted::Result Sub822849A0(Guest& g, uint32_t step) {
  const uint32_t frame = MakeFrame(g, 144);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x822849C8);
  bool later_pass = false;
  if (guest::LoadU32(step) == 0) {
    const uint32_t results = Results();
    const uint32_t first_rank =
        results != 0 ? guest::LoadU32(ResultRows(results) + 8) : 0xFFFFFFFFu;
    Call(g, frame, kFinishNamed, 0x82284A18, {movie, 127});
    Call(g, frame, kFinishNamed, 0x82284A24, {movie, 126});
    {
      const schema::NetRankingData d = RankingData();
      d.set_unknown_64_bits(d.unknown_60_bits());
    }
    const schema::FrontEndMenu list(guest::LoadU32(G::ranking_menu2_address()));
    const schema::NetRankingData d = RankingData();
    const uint32_t side = list.side_bits();
    const uint32_t last = d.row_count_bits() - 1;
    if (side == 0xFFFFFFFFu) {
      const uint32_t row = list.cursor_bits() - 7;
      if (int32_t(row) < 0) {
        SetListMenu(0, last);
        ScrollRows(g, frame, 0);
        RankingData().set_unknown_60_bits(0);
        RankingData().set_unknown_64_bits(0);
      } else {
        SetListMenu(row, last);
        ScrollRows(g, frame, ListCursor() - RankingData().unknown_60_bits());
      }
    } else if (side == 1) {
      const uint32_t row = list.cursor_bits() + 7;
      if (last > row) {
        SetListMenu(row, last);
        ScrollRows(g, frame, RankingData().first_row_bits() + (first_rank - 1) + 7);
      } else {
        if (last < 7) {
          d.set_unknown_60_bits(Clamp6(last));
          d.set_unknown_64_bits(Clamp6(last));
        } else {
          d.set_unknown_60_bits(6);
          d.set_unknown_64_bits(6);
        }
        SetListMenu(last, last);
        ScrollRows(g, frame, last);
      }
    }
    for (uint32_t i = 0; i < 7; i++) {
      Call(g, frame, kFinishNamed, 0x82284BF0, {movie, 119 + i});
    }
    Nested(g, frame, [](Guest& inner) { return Sub82283630(inner); });
    guest::StoreU32(step, 1);
  } else {
    later_pass = true;
  }
  const bool stopped = uint32_t(Call(g, frame, kRun, 0x82284C1C, {movie, 0})) == 0;
  if (stopped) {
    Call(g, frame, kPlayNamed, 0x82284C4C, {movie, RankingData().unknown_60_bits() + 119, 0, 0, 0, 0});
    Call(g, frame, kLoopLast, 0x82284C54, {movie});
  }
  if (later_pass) {
    return {stopped ? 1u : 0u, g.f1};
  }
  for (uint32_t i = 0; i < 7; i++) {
    Call(g, frame, kFinishNamed, 0x82284C68, {movie, 119 + i});
  }
  Call(g, frame, kPlayNamed, 0x82284C98, {movie, RankingData().unknown_60_bits() + 119, 0, 0, 0, 0});
  Call(g, frame, kLoopLast, 0x82284CA0, {movie});
  return {1, g.f1};
}

// A transition's step to the player's own row: the first pass puts the
// list menu on the data's +48 (the rank; 0 with none), the window's first
// row (+52) 4 above it and the highlight (+60, +64) on it, plays the
// highlight's animation and fills the rows (Sub82283630); each runs the
// movie; answers 1.
lifted::Result Sub82284CB8(Guest& g, uint32_t step) {
  const uint32_t frame = MakeFrame(g, 128);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x82284CE0);
  if (guest::LoadU32(step) == 0) {
    Call(g, frame, kFinishNamed, 0x82284CFC, {movie, 127});
    Call(g, frame, kFinishNamed, 0x82284D08, {movie, 126});
    const uint32_t rank = RankingData().unknown_48_bits();
    const schema::FrontEndMenu list(guest::LoadU32(G::ranking_menu2_address()));
    list.set_previous_bits(list.cursor_bits());
    if (rank == 0xFFFFFFFFu) {
      list.set_cursor_bits(0);
      RankingData().set_unknown_52_bits(0);
      RankingData().set_unknown_64_bits(0);
      RankingData().set_unknown_60_bits(0);
    } else {
      list.set_cursor_bits(rank);
      const uint32_t own = RankingData().unknown_48_bits();
      RankingData().set_unknown_52_bits(int32_t(own - 4) < 0 ? 0 : own - 4);
      if (RankingData().unknown_52_bits() == 0) {
        RankingData().set_unknown_64_bits(RankingData().unknown_48_bits());
        RankingData().set_unknown_60_bits(RankingData().unknown_64_bits());
      } else {
        RankingData().set_unknown_64_bits(4);
        RankingData().set_unknown_60_bits(4);
      }
    }
    for (uint32_t i = 0; i < 7; i++) {
      Call(g, frame, kFinishNamed, 0x82284DB4, {movie, 119 + i});
    }
    Call(g, frame, kPlayNamed, 0x82284DE4, {movie, RankingData().unknown_60_bits() + 119, 0, 0, 0, 0});
    Call(g, frame, kLoopLast, 0x82284DEC, {movie});
    Nested(g, frame, [](Guest& inner) { return Sub82283630(inner); });
    guest::StoreU32(step, 1);
  }
  Call(g, frame, kRun, 0x82284E04, {movie, 0});
  return {1, g.f1};
}

// A transition's step a hundred rows up: the first pass moves the list
// menu 100 up (to 0 at most), the window's first row (+52) to it and the
// highlight (+60) to the top, its animations swapped; each runs the movie
// and fills the rows (Sub82283630); answers 1.
lifted::Result Sub82284E10(Guest& g, uint32_t step) {
  const uint32_t frame = MakeFrame(g, 128);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x82284E38);
  if (guest::LoadU32(step) == 0) {
    Call(g, frame, kFinishNamed, 0x82284E54, {movie, 127});
    Call(g, frame, kFinishNamed, 0x82284E60, {movie, 126});
    {
      const schema::NetRankingData d = RankingData();
      d.set_unknown_64_bits(d.unknown_60_bits());
    }
    const schema::FrontEndMenu list(guest::LoadU32(G::ranking_menu2_address()));
    const uint32_t up = list.cursor_bits() - 100;
    const uint32_t row = int32_t(up) < 0 ? 0 : up;
    const uint32_t old = list.cursor_bits();
    list.set_cursor_bits(row);
    list.set_previous_bits(old);
    RankingData().set_unknown_52_bits(ListCursor());
    RankingData().set_unknown_60_bits(0);
    Call(g, frame, kFinishNamed, 0x82284EC4, {movie, RankingData().unknown_64_bits() + 119});
    Call(g, frame, kPlayNamed, 0x82284EE8, {movie, RankingData().unknown_60_bits() + 119, 0, 0, 0, 0});
    Call(g, frame, kLoopLast, 0x82284EF0, {movie});
    guest::StoreU32(step, 1);
  }
  Call(g, frame, kRun, 0x82284F04, {movie, 0});
  Nested(g, frame, [](Guest& inner) { return Sub82283630(inner); });
  return {1, g.f1};
}

// A transition's step a hundred rows down: the first pass moves the list
// menu 100 down (to the last row at most; with 7 rows or fewer the
// highlight to the menu's row instead), the window's first row (+52) and
// the highlight (+60, +64) with it, the highlight's animation played and
// looped; each runs the movie and fills the rows (Sub82283630); answers 1.
lifted::Result Sub82284F18(Guest& g, uint32_t step) {
  const uint32_t frame = MakeFrame(g, 128);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x82284F40);
  if (guest::LoadU32(step) == 0) {
    Call(g, frame, kFinishNamed, 0x82284F5C, {movie, 127});
    Call(g, frame, kFinishNamed, 0x82284F68, {movie, 127});
    Call(g, frame, kFinishNamed, 0x82284F74, {movie, 127});
    Call(g, frame, kFinishNamed, 0x82284F80, {movie, 126});
    Call(g, frame, kFinishNamed, 0x82284F8C, {movie, 126});
    const schema::NetRankingData d = RankingData();
    const schema::FrontEndMenu list(guest::LoadU32(G::ranking_menu2_address()));
    const uint32_t limit = d.row_limit_bits();
    const uint32_t down = list.cursor_bits() + 100;
    if (int32_t(limit) <= 7) {
      d.set_unknown_52_bits(0);
      RankingData().set_unknown_60_bits(ListCursor());
    } else if (int32_t(down) < int32_t(limit)) {
      const uint32_t old = list.cursor_bits();
      list.set_cursor_bits(down);
      list.set_previous_bits(old);
      const schema::NetRankingData e = RankingData();
      e.set_unknown_52_bits(e.unknown_60_bits() + ListCursor());
      RankingData().set_unknown_60_bits(0);
    } else {
      const uint32_t old = list.cursor_bits();
      list.set_cursor_bits(limit - 1);
      list.set_previous_bits(old);
      const schema::NetRankingData e = RankingData();
      e.set_unknown_52_bits(e.row_limit_bits() - 7);
      RankingData().set_unknown_60_bits(6);
    }
    {
      const schema::NetRankingData e = RankingData();
      e.set_unknown_64_bits(e.unknown_60_bits());
    }
    for (uint32_t i = 0; i < 7; i++) {
      Call(g, frame, kFinishNamed, 0x82285048, {movie, 119 + i});
    }
    Call(g, frame, kPlayNamed, 0x82285078, {movie, RankingData().unknown_60_bits() + 119, 0, 0, 0, 0});
    Call(g, frame, 0x8211DDE0, 0x8228508C,  // UiMovie::LoopNamed
         {movie, RankingData().unknown_60_bits() + 119});
    guest::StoreU32(step, 1);
  }
  Call(g, frame, kRun, 0x822850A0, {movie, 0});
  Nested(g, frame, [](Guest& inner) { return Sub82283630(inner); });
  return {1, g.f1};
}

// A transition's step to the list's top: the first pass puts the list menu,
// the window's first row (+52) and the highlight (+60) on row 0, its
// animations swapped; each runs the movie and fills the rows
// (Sub82283630); answers 1.
lifted::Result Sub822850B0(Guest& g, uint32_t step) {
  const uint32_t frame = MakeFrame(g, 128);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x822850D8);
  if (guest::LoadU32(step) == 0) {
    Call(g, frame, kFinishNamed, 0x822850F4, {movie, 127});
    Call(g, frame, kFinishNamed, 0x82285100, {movie, 126});
    {
      const schema::NetRankingData d = RankingData();
      d.set_unknown_64_bits(d.unknown_60_bits());
    }
    const schema::FrontEndMenu list(guest::LoadU32(G::ranking_menu2_address()));
    const uint32_t old = list.cursor_bits();
    list.set_cursor_bits(0);
    list.set_previous_bits(old);
    RankingData().set_unknown_52_bits(ListCursor());
    RankingData().set_unknown_60_bits(0);
    Call(g, frame, kFinishNamed, 0x82285154, {movie, RankingData().unknown_64_bits() + 119});
    Call(g, frame, kPlayNamed, 0x82285178, {movie, RankingData().unknown_60_bits() + 119, 0, 0, 0, 0});
    Call(g, frame, kLoopLast, 0x82285180, {movie});
    guest::StoreU32(step, 1);
  }
  Call(g, frame, kRun, 0x82285194, {movie, 0});
  Nested(g, frame, [](Guest& inner) { return Sub82283630(inner); });
  return {1, g.f1};
}

// A transition's step to the list's end: the first pass puts the list
// menu on the last row (+76 - 1), the window (+52) 6 above it and the
// highlight (+60) on it (with 7 rows or fewer: the window at 0, the
// highlight on the row), the highlight's animation played; each runs the
// movie and fills the rows (Sub82283630); answers 1.
lifted::Result Sub822851A8(Guest& g, uint32_t step) {
  const uint32_t frame = MakeFrame(g, 128);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x822851D0);
  if (guest::LoadU32(step) == 0) {
    Call(g, frame, kFinishNamed, 0x822851EC, {movie, 127});
    Call(g, frame, kFinishNamed, 0x822851F8, {movie, 126});
    {
      const schema::NetRankingData d = RankingData();
      d.set_unknown_64_bits(d.unknown_60_bits());
    }
    const schema::FrontEndMenu list(guest::LoadU32(G::ranking_menu2_address()));
    const uint32_t row = RankingData().row_limit_bits() - 1;
    const uint32_t old = list.cursor_bits();
    list.set_cursor_bits(row);
    list.set_previous_bits(old);
    const schema::NetRankingData d = RankingData();
    if (int32_t(d.row_limit_bits()) <= 7) {
      d.set_unknown_52_bits(0);
      RankingData().set_unknown_60_bits(ListCursor());
    } else {
      d.set_unknown_52_bits(ListCursor() - 6);
      RankingData().set_unknown_60_bits(6);
    }
    for (uint32_t i = 0; i < 7; i++) {
      Call(g, frame, kFinishNamed, 0x8228527C, {movie, 119 + i});
    }
    Call(g, frame, kPlayNamed, 0x822852AC, {movie, RankingData().unknown_60_bits() + 119, 0, 0, 0, 0});
    Call(g, frame, kLoopLast, 0x822852B4, {movie});
    guest::StoreU32(step, 1);
  }
  Call(g, frame, kRun, 0x822852C8, {movie, 0});
  Nested(g, frame, [](Guest& inner) { return Sub82283630(inner); });
  return {1, g.f1};
}

// Group 13's node 0 placed at `value` (its +16, the node's y, probably),
// as a float.
uint64_t Sub822852D8(Guest& g, uint32_t value) {
  g.f1 = 0.0;  // the lifted body has no f1 parameter: its calls start from 0
  const uint32_t frame = MakeFrame(g, 112);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x82285308);
  const float position = float(double(int64_t(value)));
  const uint32_t node = FindNode(g, frame, movie, 13, 0, 0x8228532C);
  guest::StoreU32(schema::UiMovieNode(node).y_address(), std::bit_cast<uint32_t>(position));
  return node;
}

// Group -1's nodes 25 and 26 by `mode`: 0 hides 25, 2 hides 26, the
// others show both (the rest shown).
uint64_t Sub82285348(Guest& g, uint32_t mode) {
  g.f1 = 0.0;  // the lifted body has no f1 parameter: its calls start from 0
  const uint32_t frame = MakeFrame(g, 112);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x82285378);
  if (mode == 0) {
    Call(g, frame, kHideNode, 0x82285394, {movie, 0xFFFFFFFFu, 25});
    return Call(g, frame, kShowNode, 0x822853CC, {movie, 0xFFFFFFFFu, 26});
  }
  if (mode == 2) {
    Call(g, frame, kShowNode, 0x822853A4, {movie, 0xFFFFFFFFu, 25});
    return Call(g, frame, kHideNode, 0x822853B4, {movie, 0xFFFFFFFFu, 26});
  }
  Call(g, frame, kShowNode, 0x822853BC, {movie, 0xFFFFFFFFu, 25});
  return Call(g, frame, kShowNode, 0x822853CC, {movie, 0xFFFFFFFFu, 26});
}

// Group -1's nodes 17, 33 and 34 (the list and its arrows) shown when
// `shown`, else hidden.
uint64_t Sub822853E8(Guest& g, uint32_t shown) {
  g.f1 = 0.0;  // the lifted body has no f1 parameter: its calls start from 0
  const uint32_t frame = MakeFrame(g, 112);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x82285414);
  if (shown != 0) {
    Call(g, frame, kShowNode, 0x82285430, {movie, 0xFFFFFFFFu, 17});
    Call(g, frame, kShowNode, 0x82285440, {movie, 0xFFFFFFFFu, 33});
    return Call(g, frame, kShowNode, 0x82285450, {movie, 0xFFFFFFFFu, 34});
  }
  Call(g, frame, kHideNode, 0x82285458, {movie, 0xFFFFFFFFu, 17});
  Call(g, frame, kHideNode, 0x82285468, {movie, 0xFFFFFFFFu, 33});
  return Call(g, frame, kHideNode, 0x82285478, {movie, 0xFFFFFFFFu, 34});
}

// (4, 1): the ranking's set-up (Sub822830D8); after a time attack race
// (the session's +244) the tab ([0x82816E44]) and the menu's item
// ([0x82816E48]) put back, the data's +92, +96 and +100 from it, the
// read started (Sub82282BC8(-1, 1, 0, 0)), page -1 with step 16 and page
// 12 next, +244 cleared; else page -1 with queued step 1 and page 0 next.
lifted::Result Sub82285490(Guest& g) {
  const uint32_t frame = MakeFrame(g, 112);
  lifted::Result r = Nested(g, frame, [](Guest& inner) { return Sub822830D8(inner); });
  const uint32_t session = Session();
  const uint32_t pages = RankingPages();
  if (session == 0 ||
      guest::LoadU32(schema::Session(session).ranking_after_race_address()) == 0) {
    const schema::PageObject p(pages);
    const uint32_t old = p.page_bits();
    if (old != 0) p.set_previous_page_bits(old);
    p.set_step_bits(0);
    p.set_queued_step_bits(1);
    p.set_next_page_bits(0);
    p.set_page_bits(0xFFFFFFFFu);
    return {r.r3, g.f1};
  }
  RankingData().set_unknown_8_bits(guest::LoadU32(kAfterRaceTab));
  const uint32_t menu_address = guest::LoadU32(G::ranking_menu_address());
  ResetMenu(menu_address, 7, 1);
  {
    const schema::FrontEndMenu menu(menu_address);
    const uint32_t old = menu.cursor_bits();
    menu.set_cursor_bits(guest::LoadU32(kAfterRaceCourse));
    menu.set_previous_bits(old);
  }
  RankingData().set_unknown_100_bits(guest::LoadU32(kAfterRaceCourse));
  RankingData().set_unknown_96_bits(guest::LoadU32(kAfterRaceCourse));
  RankingData().set_unknown_92_bits(guest::LoadU32(kAfterRaceCourse) - 5);
  {
    const schema::NetRankingData d = RankingData();
    if (int32_t(d.unknown_92_bits()) < 0) {
      d.set_unknown_92_bits(0);
    } else {
      d.set_unknown_100_bits(5);
      RankingData().set_unknown_96_bits(5);
    }
  }
  const uint64_t r3 = Nested(g, frame, [](Guest& inner) {
    return Sub82282BC8(inner, 0xFFFFFFFFu, 1, 0, 0);
  });
  {
    const schema::PageObject p(RankingPages());
    const uint32_t old = p.page_bits();
    if (old != 12) p.set_previous_page_bits(old);
    p.set_queued_step_bits(0xFFFFFFFFu);
    p.set_step_bits(16);
    p.set_next_page_bits(12);
    p.set_page_bits(0xFFFFFFFFu);
  }
  guest::StoreU32(schema::Session(Session()).ranking_after_race_address(), 0);
  return {r3, g.f1};
}

// (5, 38): the leaderboard read's end (probably): the page back to 2
// unless the data's +40 is set; by the data's +104 (cleared): 1 page 4, 2
// page 11, 3 dialog 12 with reason 12 (message 18, page 2, +104 = 1), 0
// nothing; others the rows reset and, by the read's state (+28), the list
// filled (2: sub_822821D8 then Sub82283B08, Sub82283630 and Sub822838B8),
// hidden (3 with the session's +0x13CD30 clear) or dialog 12 with reason 8
// (4 and up); then the page from +20 and +24, the movie's nodes
// (Sub82282F98 after a dialog, else Sub82282DE8; then Sub82283048 with
// the list hidden), +28 cleared and +20 and +24 = -1.
lifted::Result Sub82285630(Guest& g, uint32_t dispatcher) {
  const uint32_t frame = MakeFrame(g, 144);
  constexpr uint32_t kNone = 0xFFFFFFFFu;
  if (RankingData().unknown_40_bits() == 0) {
    const schema::PageObject p(RankingPages());
    const uint32_t old = p.page_bits();
    if (old != 2) p.set_previous_page_bits(old);
    p.set_page_bits(2);
    p.set_step_bits(kNone);
    p.set_queued_step_bits(kNone);
  }
  const uint32_t kind = RankingData().unknown_104_bits();
  RankingData().set_unknown_104_bits(kNone);
  bool list_hidden = false;
  uint64_t r3 = 0;
  if (kind == 1 || kind == 2) {
    RankingData().set_unknown_20_bits(kind == 1 ? 4 : 11);
    RankingData().set_unknown_24_bits(kNone);
  } else if (kind == 3) {
    G::set_dialog12_reason(12);
    PostRing(dispatcher, 18);
    RankingData().set_unknown_20_bits(2);
    RankingData().set_unknown_24_bits(kNone);
    RankingData().set_unknown_104_bits(1);
  } else if (kind != 0) {
    bool filled = false;
    bool stopped = false;
    RankingData().set_row_count_bits(kNone);
    RankingData().set_row_limit_bits(kNone);
    RankingData().set_unknown_48_bits(kNone);
    RankingData().set_unknown_52_bits(kNone);
    RankingData().set_unknown_56_bits(kNone);
    const uint32_t state = RankingData().unknown_28_bits();
    if (state == 2) {
      filled = true;
      Call(g, frame, 0x822821D8, 0x8228582C, {});
    } else if (state == 3) {
      if (guest::LoadU32(Session() + kSessionWord13CD30) == 0) {
        Nested(g, frame, [](Guest& inner) { return Sub822853E8(inner, 0); });
        list_hidden = true;
        stopped = true;
      }
    } else if (state >= 4) {
      G::set_dialog12_reason(8);
      PostRing(dispatcher, 18);
      stopped = true;
      list_hidden = true;
    }
    Nested(g, frame, [](Guest& inner) { return Sub82283468(inner); });
    if (!stopped && filled) {
      Nested(g, frame, [](Guest& inner) { return Sub82283B08(inner); });
      Nested(g, frame, [](Guest& inner) { return Sub82283630(inner); });
      Nested(g, frame, [](Guest& inner) { return Sub822838B8(inner); });
    }
  }
  {
    const schema::NetRankingData d = RankingData();
    const schema::PageObject p(RankingPages());
    const uint32_t page = d.unknown_20_bits();
    const uint32_t old = p.page_bits();
    const uint32_t step = d.unknown_24_bits();
    if (page != old) p.set_previous_page_bits(old);
    p.set_queued_step_bits(kNone);
    if (step == kNone) {
      p.set_page_bits(page);
      p.set_step_bits(kNone);
    } else {
      p.set_step_bits(step);
      p.set_next_page_bits(page);
      p.set_page_bits(kNone);
    }
  }
  if (kind == 3) {
    r3 = Nested(g, frame, [](Guest& inner) { return Sub82282F98(inner); });
  } else {
    r3 = Nested(g, frame, [](Guest& inner) { return Sub82282DE8(inner); });
  }
  if (list_hidden) {
    r3 = Nested(g, frame, [](Guest& inner) { return Sub82283048(inner); });
  }
  RankingData().set_unknown_28_bits(0);
  RankingData().set_unknown_20_bits(kNone);
  RankingData().set_unknown_24_bits(kNone);
  return {r3, g.f1};
}

// Dialog 10's word 7, message 16, the read started again
// (Sub82282BC8(-1, 1, 0, 0)), step 5 before page 6, the nodes reset
// (Sub82282F10): the read's retry (probably).
uint64_t RetryRead(Guest& g, uint32_t frame, uint32_t dispatcher) {
  G::set_dialog10_word(7);
  PostRing(dispatcher, 16);
  Nested(g, frame, [](Guest& inner) { return Sub82282BC8(inner, 0xFFFFFFFFu, 1, 0, 0); });
  SetPageStep(RankingPages(), 6, 5);
  return Nested(g, frame, [](Guest& inner) { return Sub82282F10(inner); });
}

// (5, 44): ModeType12::Resume's message. The data's +12 cleared; the page
// kept by Sub822826E8 (+16) back, or with 4 the read retried; +16 cleared.
lifted::Result Sub822858D8(Guest& g, uint64_t r3, uint32_t dispatcher) {
  const uint32_t frame = MakeFrame(g, 128);
  RankingData().set_unknown_12_bits(0);
  const uint32_t kept = RankingData().unknown_16_bits();
  if (kept == 4) {
    r3 = RetryRead(g, frame, dispatcher);
  } else {
    SetPage(RankingPages(), kept);
  }
  RankingData().set_unknown_16_bits(0);
  return {r3, g.f1};
}

// The ranking's main page (probably (5, 0)'s page 0 or 1 handler): the
// menu stepped; Y (159) retries the read (sound 0), X (158) step 3 before
// page 3 (sound 2); a move step 2 before page 0, a side step 13 before
// page 0 (sound 4 each).
lifted::Result Sub822859E8(Guest& g, uint32_t dispatcher) {
  const uint32_t frame = MakeFrame(g, 144);
  const uint32_t menu = guest::LoadU32(G::ranking_menu_address());
  uint64_t r3 = Call(g, frame, kMenuStep, 0x82285A04, {menu});
  r3 = Call(g, frame, kMenuPressed, 0x82285A10, {guest::LoadU32(G::ranking_menu_address()), 159});
  if (uint32_t(r3) != 0) {
    Call(g, frame, kMenuSoundPlay, 0x82285A2C, {0});
    r3 = RetryRead(g, frame, dispatcher);
  } else {
    r3 = Call(g, frame, kMenuPressed, 0x82285AD8,
              {guest::LoadU32(G::ranking_menu_address()), 158});
    if (uint32_t(r3) != 0) {
      r3 = Call(g, frame, kMenuSoundPlay, 0x82285AE8, {2});
      SetPageStep(RankingPages(), 3, 3);
    }
  }
  if (schema::FrontEndMenu(guest::LoadU32(G::ranking_menu_address())).moved_bits() != 0) {
    r3 = Call(g, frame, kMenuSoundPlay, 0x82285B28, {4});
    SetPageStep(RankingPages(), 0, 2);
  }
  if (schema::FrontEndMenu(guest::LoadU32(G::ranking_menu_address())).side_bits() != 0) {
    r3 = Call(g, frame, kMenuSoundPlay, 0x82285B68, {4});
    SetPageStep(RankingPages(), 0, 13);
  }
  return {r3, g.f1};
}

// The read's wait (probably page 6's handler): with no signed-in Live user
// page 2 and the read cleared; else after 30 ticks (the data's +36) page 6
// and the read started again (Sub82282BC8(1, 0, 0, 0)), +36 cleared.
lifted::Result Sub82285B98(Guest& g) {
  g.f1 = 0.0;  // the lifted body has no f1 parameter: its calls start from 0
  const uint32_t frame = MakeFrame(g, 96);
  uint64_t r3 = Call(g, frame, kXUserGetSigninState, 0x82285BB4,
                     {guest::LoadU32(G::player_controller_address())});
  if (uint32_t(r3) != 2) {
    SetPage(RankingPages(), 2);
    RankingData().set_unknown_40_bits(0);
    RankingData().set_unknown_36_bits(0);
    guest::StoreU32(schema::Session(Session()).read_state_address(), 0);
    return {r3, g.f1};
  }
  const schema::NetRankingData d = RankingData();
  const uint32_t ticks = d.unknown_36_bits();
  d.set_unknown_36_bits(ticks + 1);
  if (int32_t(ticks) < 30) {
    return {r3, g.f1};
  }
  SetPage(RankingPages(), 6);
  r3 = Nested(g, frame, [](Guest& inner) { return Sub82282BC8(inner, 1, 0, 0, 0); });
  RankingData().set_unknown_36_bits(0);
  return {r3, g.f1};
}

// The highlighted row's gamer card (probably): sub_822923D8(the session,
// the row's XUID from the results, 0 with none); page 9 when it answers
// non-zero, else dialog 12 with reason 14 (message 18, +104 = 1, page 2,
// Sub82282F98).
lifted::Result Sub82285C90(Guest& g, uint32_t dispatcher) {
  const uint32_t frame = MakeFrame(g, 96);
  uint64_t xuid = 0;
  const uint32_t results = Results();
  if (results != 0) {
    const uint32_t rows = guest::LoadU32(guest::LoadU32(results + 4) + 12);
    xuid = guest::LoadU64(rows + ListCursor() * 48);
  }
  uint64_t r3 = Call(g, frame, 0x822923D8, 0x82285CE0, {Session(), xuid});
  if (uint32_t(r3) != 0) {
    SetPage(RankingPages(), 9);
    return {r3, g.f1};
  }
  G::set_dialog12_reason(14);
  PostRing(dispatcher, 18);
  RankingData().set_unknown_104_bits(1);
  SetPage(RankingPages(), 2);
  r3 = Nested(g, frame, [](Guest& inner) { return Sub82282F98(inner); });
  return {r3, g.f1};
}

// The gamer card's wait (probably page 9's handler): sub_822923B8(the
// session) answering non-zero ends it: with the session's +556 set dialog
// 13 with reason 9 (message 19, +104 = 0, page 2, Sub82282DE8), else
// dialog 12 with reason 14 (message 18, +104 = 1, page 2, Sub82282F98).
uint64_t Sub82285DC8(Guest& g, uint32_t dispatcher) {
  g.f1 = 0.0;  // the lifted body has no f1 parameter: its calls start from 0
  const uint32_t frame = MakeFrame(g, 112);
  const uint64_t done = Call(g, frame, 0x822923B8, 0x82285DE0, {Session()});
  if (uint32_t(done) == 0) {
    return done;
  }
  const uint32_t session = Session();
  if (session == 0 || guest::LoadU32(session + 556) == 0) {  // the session's +556
    G::set_dialog12_reason(14);
    PostRing(dispatcher, 18);
    RankingData().set_unknown_104_bits(1);
    SetPage(RankingPages(), 2);
    return Nested(g, frame, [](Guest& inner) { return Sub82282F98(inner); });
  }
  G::set_dialog13_reason(9);
  PostRing(dispatcher, 19);
  RankingData().set_unknown_104_bits(0);
  SetPage(RankingPages(), 2);
  return Nested(g, frame, [](Guest& inner) { return Sub82282DE8(inner); });
}

// The highlighted row's player picked (probably a friend request or the
// player review): sub_82292518(the session, the row's XUID, 0 with no
// results); non-zero: dialog 10's word 8, message 16, page 7, the nodes
// reset (Sub82282F10); else dialog 12 with reason 11 (message 18, +104 =
// 1, page 2, Sub82282F98).
lifted::Result Sub82285F58(Guest& g, uint32_t dispatcher) {
  const uint32_t frame = MakeFrame(g, 96);
  uint64_t xuid = 0;
  const uint32_t results = Results();
  if (results != 0) {
    const uint32_t rows = guest::LoadU32(guest::LoadU32(results + 4) + 12);
    xuid = guest::LoadU64(rows + ListCursor() * 48);
  }
  uint64_t r3 = Call(g, frame, 0x82292518, 0x82285FA8, {Session(), xuid});
  if (uint32_t(r3) != 0) {
    G::set_dialog10_word(8);
    PostRing(dispatcher, 16);
    SetPage(RankingPages(), 7);
    r3 = Nested(g, frame, [](Guest& inner) { return Sub82282F10(inner); });
    return {r3, g.f1};
  }
  G::set_dialog12_reason(11);
  PostRing(dispatcher, 18);
  RankingData().set_unknown_104_bits(1);
  SetPage(RankingPages(), 2);
  r3 = Nested(g, frame, [](Guest& inner) { return Sub82282F98(inner); });
  return {r3, g.f1};
}

// The list page's input (probably page 0's handler of the list): the list
// menu stepped; Y (159) page 8 (sound 0; sound 3 past row 20), X (158)
// step 6 before page 0 (the session's +160 and the data's +44 cleared); a
// row step, a page step (the list menu's +8, +36) and the buttons 163, 164,
// 161, 162 and 157 move within the rows read or read others (Sub82282BC8
// from the row 50 above, the data's +32 the step Sub82283B08 then takes,
// page 6; within the rows step 7 or 14 before page 4); 160 the row's player
// (sub_82292768 with the row's index in the window + 1).
lifted::Result Sub822860D8(Guest& g, uint32_t dispatcher) {
  const uint32_t frame = MakeFrame(g, 144);
  constexpr uint32_t kNone = 0xFFFFFFFFu;
  auto list_address = [] { return guest::LoadU32(G::ranking_menu2_address()); };
  auto no_rows = [] { return RankingData().row_count_bits() == kNone; };
  // At least 1 (a signed compare).
  auto at_least_1 = [](uint32_t v) { return int32_t(v) < 1 ? 1u : v; };
  // Reads from row `from` (the read posting message 16), the step `kind`
  // then shown, page 6.
  enum class End { kNone, kRead, kPage6 };
  uint32_t kind = 0;
  End end = End::kNone;
  uint64_t r3 = Call(g, frame, kMenuStep, 0x822860F4, {list_address()});
  auto read_from = [&](uint32_t from) {
    r3 = Nested(g, frame, [&](Guest& inner) { return Sub82282BC8(inner, from, 0, 1, dispatcher); });
  };
  r3 = Call(g, frame, kMenuPressed, 0x82286100, {list_address(), 159});
  if (uint32_t(r3) != 0) {
    if (no_rows()) return {r3, g.f1};
    if (int32_t(ListCursor()) >= 20) {
      r3 = Call(g, frame, kMenuSoundPlay, 0x82286144, {3});
    } else {
      Call(g, frame, kMenuSoundPlay, 0x82286150, {0});
      SetPage(RankingPages(), 8);
      r3 = Nested(g, frame, [](Guest& inner) { return Sub82282F10(inner); });
    }
  } else {
    r3 = Call(g, frame, kMenuPressed, 0x82286188, {list_address(), 158});
    if (uint32_t(r3) != 0) {
      r3 = Call(g, frame, kMenuSoundPlay, 0x82286198, {2});
      guest::StoreU32(schema::Session(Session()).unknown_160_address(), 0);
      SetPageStep(RankingPages(), 0, 6);
      RankingData().set_unknown_44_bits(0);
    }
  }
  if (no_rows()) return {r3, g.f1};
  const schema::FrontEndMenu list(list_address());
  if (list.moved_bits() != 0) {
    r3 = Call(g, frame, kMenuSoundPlay, 0x822861F8, {4});
    const schema::NetRankingData d = RankingData();
    if (d.row_count_bits() == kNone) return {r3, g.f1};
    const uint32_t row = ListCursor() + 1;
    if (int32_t(d.unknown_52_bits()) <= int32_t(row) && int32_t(d.unknown_56_bits()) >= int32_t(row)) {
      SetPageStep(RankingPages(), 4, 7);
      return {r3, g.f1};
    }
    read_from(at_least_1(row - 50));
    kind = 1;
    end = End::kRead;
  } else if (list.side_bits() == kNone) {
    r3 = Call(g, frame, kMenuSoundPlay, 0x8228628C, {4});
    const schema::NetRankingData d = RankingData();
    if (d.row_count_bits() == kNone) return {r3, g.f1};
    const int32_t first = int32_t(d.unknown_52_bits());
    const int32_t last = int32_t(d.unknown_56_bits());
    const uint32_t row = ListCursor() - 7;
    if (int32_t(row) < 7 || (first <= int32_t(row) && last >= int32_t(row))) {
      SetPageStep(RankingPages(), 4, 14);
      return {r3, g.f1};
    }
    read_from(at_least_1(row - 50));
    kind = 2;
    end = End::kRead;
  } else if (list.side_bits() == 1) {
    r3 = Call(g, frame, kMenuSoundPlay, 0x82286300, {4});
    const schema::NetRankingData d = RankingData();
    const uint32_t count = d.row_count_bits();
    if (count == kNone) return {r3, g.f1};
    const uint32_t last = d.unknown_56_bits();
    const uint32_t cursor = ListCursor();
    if (int32_t(count) <= 100 || int32_t(d.row_limit_bits()) < 100 ||
        int32_t(last - cursor - 7) >= 7) {
      SetPageStep(RankingPages(), 4, 14);
      return {r3, g.f1};
    }
    read_from(last - 50);
    kind = 3;
    end = End::kRead;
  } else if (uint32_t(r3 = Call(g, frame, kMenuPressed, 0x82286394, {list.address, 163})) != 0) {
    r3 = Call(g, frame, kMenuSoundPlay, 0x822863A4, {0});
    if (no_rows()) return {r3, g.f1};
    RankingData().set_unknown_32_bits(4);
    read_from(1);
    end = End::kPage6;
  } else if (uint32_t(r3 = Call(g, frame, kMenuPressed, 0x822863E0, {list_address(), 164})) != 0) {
    r3 = Call(g, frame, kMenuSoundPlay, 0x822863F0, {0});
    const uint32_t count = RankingData().row_count_bits();
    if (count == kNone) return {r3, g.f1};
    read_from(at_least_1(count + 1 - 100));
    kind = 5;
    end = End::kRead;
  } else if (uint32_t(r3 = Call(g, frame, kMenuPressed, 0x82286438, {list_address(), 161})) != 0) {
    r3 = Call(g, frame, kMenuSoundPlay, 0x82286448, {0});
    const schema::NetRankingData d = RankingData();
    if (d.row_count_bits() == kNone) return {r3, g.f1};
    uint32_t from = ListCursor() - 149;
    const uint32_t results = Results();
    // The results' first view's total rows (-1 with no results).
    const uint32_t total = results != 0 ? guest::LoadU32(guest::LoadU32(results + 4) + 4) : kNone;
    if (from >= total) from = 1;
    if (from < 1) from = 1;
    d.set_unknown_32_bits(6);
    read_from(from);
    end = End::kPage6;
  } else if (uint32_t(r3 = Call(g, frame, kMenuPressed, 0x822864B0, {list_address(), 162})) != 0) {
    r3 = Call(g, frame, kMenuSoundPlay, 0x822864C0, {0});
    const schema::NetRankingData d = RankingData();
    const uint32_t count = d.row_count_bits();
    if (count == kNone) return {r3, g.f1};
    const uint32_t rows = count + 1;
    const uint32_t row = ListCursor() + 1;
    uint32_t from = 1;
    if (rows > 100) {
      if (row + 100 < rows) {
        from = row + 50;
      } else {
        from = rows - 100;
        if (from < 1) from = 1;
      }
    }
    d.set_unknown_32_bits(7);
    read_from(from);
    end = End::kPage6;
  } else if (uint32_t(r3 = Call(g, frame, kMenuPressed, 0x82286528, {list_address(), 157})) != 0) {
    r3 = Call(g, frame, kMenuSoundPlay, 0x82286538, {0});
    const schema::NetRankingData d = RankingData();
    if (d.row_count_bits() == kNone || d.unknown_44_bits() == 0) return {r3, g.f1};
    G::set_dialog10_word(7);
    PostRing(dispatcher, 16);
    r3 = Nested(g, frame, [](Guest& inner) { return Sub82282BC8(inner, 0xFFFFFFFFu, 1, 0, 0); });
    RankingData().set_unknown_32_bits(0);
    end = End::kPage6;
  } else if (uint32_t(r3 = Call(g, frame, kMenuPressed, 0x822865FC, {list_address(), 160})) != 0) {
    r3 = Call(g, frame, kMenuSoundPlay, 0x8228660C, {0});
    const schema::NetRankingData d = RankingData();
    if (d.row_count_bits() == kNone) return {r3, g.f1};
    const uint32_t index = ListCursor() - d.unknown_52_bits() + 1;
    r3 = Call(g, frame, 0x82292768, 0x82286634, {index});
    return {r3, g.f1};
  }
  if (end == End::kNone) {
    return {r3, g.f1};
  }
  if (end == End::kRead) {
    RankingData().set_unknown_32_bits(kind);
  }
  SetPage(RankingPages(), 6);
  r3 = Nested(g, frame, [](Guest& inner) { return Sub82282F10(inner); });
  return {r3, g.f1};
}

// Dialog 10's word 7, message 16, page 6 and the nodes reset
// (Sub82282F10, a tail call).
uint64_t Sub82286640(Guest& g, uint32_t dispatcher) {
  g.f1 = 0.0;  // the lifted body has no f1 parameter: its calls start from 0
  G::set_dialog10_word(7);
  PostRing(dispatcher, 16);
  SetPage(RankingPages(), 6);
  return Sub82282F10(g);
}

// The return addresses of the open steps' calls, in order: Find,
// FinishAll, PlayNamed 134, 0 and LoopLast, 133 and LoopLast, FadeIn, Run,
// 100, 137, 32 and 96 with their LoopLasts, ShowNode.
struct OpenStepReturns {
  uint32_t find, finish_all, play134, play0, loop0, play133, loop133, fade_in, run;
  uint32_t looped[8];
  uint32_t show;
};

// The open steps' body (Sub822866C8 with the arrows set, Sub822868B0
// without): the first pass finishes the movie's animations, plays 134, 0
// and 133 (looped), (the arrows by the data's +92, Sub82285348) and fades
// in; each runs the movie; once its Run answers 0 with both fades done
// the tab (Sub822843B8), 100, 137, 32 and 96 looped, the tabs' animation
// (Sub82284668) and group 6's node 1 shown: 1, else 0.
lifted::Result OpenStep(Guest& g, uint32_t step, bool arrows, const OpenStepReturns& lr) {
  const uint32_t frame = MakeFrame(g, 112);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, lr.find);
  if (guest::LoadU32(step) == 0) {
    Call(g, frame, kFinishAll, lr.finish_all, {movie});
    Call(g, frame, kPlayNamed, lr.play134, {movie, 134, 0, 0, 0, 0});
    Call(g, frame, kPlayNamed, lr.play0, {movie, 0, 0, 0, 0, 0});
    Call(g, frame, kLoopLast, lr.loop0, {movie});
    Call(g, frame, kPlayNamed, lr.play133, {movie, 133, 0, 0, 0, 0});
    Call(g, frame, kLoopLast, lr.loop133, {movie});
    if (arrows) {
      const uint32_t mode = RankingData().unknown_92_bits();
      Nested(g, frame, [mode](Guest& inner) { return Sub82285348(inner, mode); });
    }
    Call(g, frame, kFadeIn, lr.fade_in, {guest::LoadU32(kFadeInPasses), 0, 0, 0, 0});
    guest::StoreU32(step, 1);
  }
  const bool fades_done = FadesDone();
  const uint64_t running = Call(g, frame, kRun, lr.run, {movie, 0});
  if (uint32_t(running) != 0 || !fades_done) {
    return {0, g.f1};
  }
  Nested(g, frame, [](Guest& inner) { return Sub822843B8(inner); });
  constexpr uint32_t kLooped[4] = {100, 137, 32, 96};
  for (int i = 0; i < 4; i++) {
    Call(g, frame, kPlayNamed, lr.looped[2 * i], {movie, kLooped[i], 0, 0, 0, 0});
    Call(g, frame, kLoopLast, lr.looped[2 * i + 1], {movie});
  }
  Nested(g, frame, [](Guest& inner) { return Sub82284668(inner); });
  Call(g, frame, kShowNode, lr.show, {movie, 6, 1});
  return {1, g.f1};
}

// The ranking's open step with the arrows set by the data's +92
// (probably after a race): OpenStep.
lifted::Result Sub822866C8(Guest& g, uint32_t step) {
  static constexpr OpenStepReturns kReturns = {
      0x822866F8, 0x82286710, 0x8228672C, 0x82286748, 0x82286750, 0x8228676C, 0x82286774,
      0x822867A0, 0x822867D0,
      {0x82286804, 0x8228680C, 0x82286828, 0x82286830, 0x8228684C, 0x82286854, 0x82286870,
       0x82286878},
      0x8228688C};
  return OpenStep(g, step, true, kReturns);
}

// The ranking's open step: OpenStep without the arrows.
lifted::Result Sub822868B0(Guest& g, uint32_t step) {
  static constexpr OpenStepReturns kReturns = {
      0x822868E0, 0x822868F8, 0x82286914, 0x82286930, 0x82286938, 0x82286954, 0x8228695C,
      0x82286978, 0x822869A8,
      {0x822869DC, 0x822869E4, 0x82286A00, 0x82286A08, 0x82286A24, 0x82286A2C, 0x82286A48,
       0x82286A50},
      0x82286A64};
  return OpenStep(g, step, false, kReturns);
}

// The tab step (the course menu's 8 items shown 6 at a time, probably):
// the first pass finishes the arrows' animations (81, 70, 82, 69), keeps
// the old highlight (+100 = +96) and moves the window (+92, its first item)
// and the highlight (+96) by the menu's move: a wrap from 7 to 0 or back
// jumps the window (Sub822852D8 placing node 13's 0), a step past the
// window's edge scrolls it (81 up, 82 down), others move the highlight (69
// up, 70 down); then the tab (Sub822843B8), the six items' texts (group
// 13, 5 to 10, from the table at 0x82637C18), the highlight's animation
// (59 + it) and the arrows (Sub82285348); each runs the movie; answers 1.
lifted::Result Sub82286A88(Guest& g, uint32_t step) {
  const uint32_t frame = MakeFrame(g, 144);
  const schema::NetRankingData d = RankingData();
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x82286AB8);
  if (guest::LoadU32(step) == 0) {
    Call(g, frame, kFinishNamed, 0x82286AD4, {movie, 81});
    Call(g, frame, kFinishNamed, 0x82286AE0, {movie, 70});
    Call(g, frame, kFinishNamed, 0x82286AEC, {movie, 82});
    Call(g, frame, kFinishNamed, 0x82286AF8, {movie, 69});
    d.set_unknown_100_bits(d.unknown_96_bits());
    const schema::FrontEndMenu menu(guest::LoadU32(G::ranking_menu_address()));
    const uint32_t previous = menu.previous_bits();
    uint32_t arrow = 0;  // the arrow's animation to play, 0 none
    if (previous == 0 && menu.cursor_bits() == 7) {
      d.set_unknown_92_bits(2);
      d.set_unknown_96_bits(5);
      d.set_unknown_100_bits(0);
      Nested(g, frame, [](Guest& inner) { return Sub822852D8(inner, 200); });
    } else if (previous == 7 && menu.cursor_bits() == 0) {
      d.set_unknown_92_bits(0);
      d.set_unknown_96_bits(0);
      d.set_unknown_100_bits(5);
      Nested(g, frame, [](Guest& inner) { return Sub822852D8(inner, 0); });
    } else if (menu.moved_bits() == 0xFFFFFFFFu) {
      const uint32_t window = d.unknown_92_bits();
      if (window == 2 && previous == 2 && menu.cursor_bits() == 1) {
        arrow = 81;
        d.set_unknown_92_bits(1);
      } else if (window == 1 && previous == 1 && menu.cursor_bits() == 0) {
        arrow = 81;
        d.set_unknown_92_bits(0);
      } else {
        arrow = 69;
        d.set_unknown_96_bits(d.unknown_96_bits() - 1);
      }
    } else if (menu.moved_bits() == 1) {
      const uint32_t window = d.unknown_92_bits();
      if (window == 0 && menu.cursor_bits() == 6 && previous == 5) {
        arrow = 82;
        d.set_unknown_92_bits(1);
      } else if (window == 1 && menu.cursor_bits() == 7 && previous == 6) {
        arrow = 82;
        d.set_unknown_92_bits(2);
      } else {
        arrow = 70;
        d.set_unknown_96_bits(d.unknown_96_bits() + 1);
      }
    }
    if (arrow != 0) {
      Call(g, frame, kPlayNamed, 0x82286C68, {movie, arrow, 0, 0, 0, 0});
    }
    Nested(g, frame, [](Guest& inner) { return Sub822843B8(inner); });
    constexpr uint32_t kItemTexts = 0x82637C18;
    for (uint32_t i = 0; i < 6; i++) {
      SetText(g, frame, movie, 13, i + 5, guest::LoadU32(kItemTexts + 4 * (d.unknown_92_bits() + i)),
              0x82286C94);
    }
    Call(g, frame, kFinishNamed, 0x82286CB0, {movie, d.unknown_100_bits() + 59});
    Call(g, frame, kPlayNamed, 0x82286CD0, {movie, d.unknown_96_bits() + 59, 0, 0, 0, 0});
    Call(g, frame, kLoopLast, 0x82286CD8, {movie});
    const uint32_t window = d.unknown_92_bits();
    Nested(g, frame, [window](Guest& inner) { return Sub82285348(inner, window); });
    guest::StoreU32(step, 1);
  }
  Call(g, frame, kRun, 0x82286CF0, {movie, 0});
  return {1, g.f1};
}

// The list's open step: the first pass shows the list (Sub822853E8(1)),
// clears its rows (Sub82283468), resets node 18, plays 135 and 132
// (looped); each runs the movie; once its Run answers 0 the arrows (33,
// 34) shown: answers whether it did.
lifted::Result Sub82286D00(Guest& g, uint32_t step) {
  const uint32_t frame = MakeFrame(g, 112);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x82286D30);
  if (guest::LoadU32(step) == 0) {
    Nested(g, frame, [](Guest& inner) { return Sub822853E8(inner, 1); });
    Nested(g, frame, [](Guest& inner) { return Sub82283468(inner); });
    Call(g, frame, 0x8211A1E0, 0x82286D5C, {movie, 0xFFFFFFFFu, 18});  // UiMovie::ResetNode
    Call(g, frame, kPlayNamed, 0x82286D78, {movie, 135, 0, 0, 0, 0});
    Call(g, frame, kFinishNamed, 0x82286D84, {movie, 132});
    Call(g, frame, kPlayNamed, 0x82286DA0, {movie, 132, 0, 0, 0, 0});
    Call(g, frame, kLoopLast, 0x82286DA8, {movie});
    guest::StoreU32(step, 1);
  }
  const bool stopped = uint32_t(Call(g, frame, kRun, 0x82286DBC, {movie, 0})) == 0;
  if (stopped) {
    Call(g, frame, kShowNode, 0x82286DD8, {movie, 0xFFFFFFFFu, 33});
    Call(g, frame, kShowNode, 0x82286DE8, {movie, 0xFFFFFFFFu, 34});
  }
  return {stopped ? 1u : 0u, g.f1};
}

// The list's close step (back to the tabs): the first pass hides the
// arrows (33, 34), sets the tab arrows (Sub82285348 by +92) and the tab
// highlight's place (Sub822852D8, +96 * 40), plays 136; each runs the
// movie; once its Run answers 0 the movie's animations finished, 100, 32,
// 96, 0 and 137 looped, the help text, the tab (Sub822843B8), the tabs'
// animation (Sub82284668) and the highlight's (59 + the data's +96):
// answers whether it did.
lifted::Result Sub82286E08(Guest& g, uint32_t step) {
  const uint32_t frame = MakeFrame(g, 128);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x82286E30);
  if (guest::LoadU32(step) == 0) {
    Call(g, frame, kHideNode, 0x82286E54, {movie, 0xFFFFFFFFu, 33});
    Call(g, frame, kHideNode, 0x82286E64, {movie, 0xFFFFFFFFu, 34});
    const uint32_t window = RankingData().unknown_92_bits();
    Nested(g, frame, [window](Guest& inner) { return Sub82285348(inner, window); });
    const uint32_t place = RankingData().unknown_96_bits() * 40;
    Nested(g, frame, [place](Guest& inner) { return Sub822852D8(inner, place); });
    Call(g, frame, kPlayNamed, 0x82286E9C, {movie, 136, 0, 0, 0, 0});
    guest::StoreU32(step, 1);
  }
  const bool stopped = uint32_t(Call(g, frame, kRun, 0x82286EB0, {movie, 0})) == 0;
  if (stopped) {
    Call(g, frame, kFinishAll, 0x82286EC4, {movie});
    constexpr uint32_t kLooped[5] = {100, 32, 96, 0, 137};
    constexpr uint32_t kReturns[10] = {0x82286EE0, 0x82286EE8, 0x82286F04, 0x82286F0C,
                                       0x82286F28, 0x82286F30, 0x82286F4C, 0x82286F54,
                                       0x82286F70, 0x82286F78};
    for (int i = 0; i < 5; i++) {
      Call(g, frame, kPlayNamed, kReturns[2 * i], {movie, kLooped[i], 0, 0, 0, 0});
      Call(g, frame, kLoopLast, kReturns[2 * i + 1], {movie});
    }
    SetText(g, frame, movie, 2, 0, 965, 0x82286F8C);
    Call(g, frame, kScrollText, 0x82286FA0, {movie, 2, 0, 1});
    Call(g, frame, kSub8211C5F8, 0x82286FB0, {movie, 2, 0});
    Nested(g, frame, [](Guest& inner) { return Sub822843B8(inner); });
    Nested(g, frame, [](Guest& inner) { return Sub82284668(inner); });
    Call(g, frame, kPlayNamed, 0x82286FDC, {movie, RankingData().unknown_96_bits() + 59, 0, 0, 0, 0});
    Call(g, frame, kLoopLast, 0x82286FE4, {movie});
  }
  return {stopped ? 1u : 0u, g.f1};
}

// The page object's step run (the screens' update idiom): with no step the
// movie run unless on page `no_run_page`; else the step's function (by
// address from `steps`, r3 its word at the pages' +24) until it answers
// non-zero, then the queued step or the next page; a negative step goes on
// at once.
uint64_t RunPageStep(Guest& g, uint32_t frame, uint32_t pages_global, uint32_t movie,
                     const uint32_t* steps, uint32_t no_run_page, uint32_t step_lr,
                     uint32_t run_lr) {
  schema::PageObject p(guest::LoadU32(pages_global));
  const uint32_t step = p.step_bits();
  if (step == 0xFFFFFFFFu) {
    if (p.page_bits() == no_run_page) return movie;
    return Call(g, frame, kRun, run_lr, {movie, 0});
  }
  uint64_t r3 = movie;
  if (int32_t(step) >= 0) {
    r3 = Call(g, frame, steps[step], step_lr, {p.address + 24});
    p = schema::PageObject(guest::LoadU32(pages_global));  // read again after the step
    if (uint32_t(r3) == 0) return r3;
  }
  const uint32_t queued = p.queued_step_bits();
  if (queued == 0xFFFFFFFFu) {
    p.set_page_bits(p.next_page_bits());
    p.set_step_bits(0xFFFFFFFFu);
  } else {
    p.set_queued_step_bits(0xFFFFFFFFu);
    p.set_unknown_20_bits(0);
    p.set_step_bits(queued);
  }
  p.set_step_started_bits(0);
  return r3;
}

// (5, 0): the ranking's update ("TXR_NetworkTaRanking"): the debug prints
// (the empty sub_82106540: the title, the eight tabs, the cursor), then
// the page object's step run over its 17 steps (Sub822866C8 to
// Sub82284258 by number; 4 is DebugSwitchOn, sub_825C8390), the movie run
// with no step unless on page 3.
lifted::Result Sub82286FF0(Guest& g) {
  const uint32_t frame = MakeFrame(g, 272);
  Call(g, frame, kNowLoadingPrint, 0x82287014, {100, 30, 0, 0x82011A98});
  constexpr uint32_t kTabNames = 0x82637C38;
  for (uint32_t i = 0; i < 8; i++) {
    Call(g, frame, kNowLoadingPrint, 0x82287044,
         {150, 50 + 15 * i, 0, 0x8200A040, guest::LoadU32(kTabNames + 4 * i)});
  }
  const uint32_t cursor =
      schema::FrontEndMenu(guest::LoadU32(G::ranking_menu_address())).cursor_bits();
  Call(g, frame, kNowLoadingPrint, 0x82287080, {135, cursor * 15 + 50, 0, 0x8200A044});
  const uint32_t movie = FindMovie(g, frame, frame + 80, kRankingMovie, 0x82287098);
  static constexpr uint32_t kSteps[17] = {
      0x822866C8, 0x822841B8, 0x82286A88, 0x82284108, 0x825C8390, 0x82286D00,
      0x82286E08, 0x82284790, 0x82284CB8, 0x82284E10, 0x82284F18, 0x822850B0,
      0x822851A8, 0x82284700, 0x822849A0, 0x822868B0, 0x82284258};
  const uint64_t r3 =
      RunPageStep(g, frame, G::ranking_pages_address(), movie, kSteps, 3, 0x8228719C, 0x82287218);
  return {r3, g.f1};
}

// Page 11's handler: the time attack race started from the ranking
// (probably): Replay::CopyFrom([0x826C5B50], the session's +1088),
// Replay::SetUpRace([0x826C5B50], [0x826C5B2C], [0x826C5B4C]), the
// machine's +9604 = 11, the session's +244 set (the ranking opens after
// the race) and the tab and the menu's item kept ([0x82816E44],
// [0x82816E48]) for then.
lifted::Result Sub82287220(Guest& g, uint32_t machine) {
  const uint32_t frame = MakeFrame(g, 112);
  constexpr uint32_t kReplay = 0x826C5B50;
  Call(g, frame, 0x821A66A8, 0x82287248,  // Replay::CopyFrom
       {guest::LoadU32(kReplay), Session() + 1088});
  const uint64_t r3 = Call(g, frame, 0x82105228, 0x82287260,  // Replay::SetUpRace
                           {guest::LoadU32(kReplay), guest::LoadU32(0x826C5B2C),
                            guest::LoadU32(0x826C5B4C)});
  guest::StoreU32(machine + 9604, 11);
  guest::StoreU32(schema::Session(Session()).ranking_after_race_address(), 1);
  guest::StoreU32(kAfterRaceTab, RankingData().unknown_8_bits());
  guest::StoreU32(kAfterRaceCourse,
                  schema::FrontEndMenu(guest::LoadU32(G::ranking_menu_address())).cursor_bits());
  return {r3, g.f1};
}

// (5, 1): the ranking's page handler: the page's function by address
// (pages 0 to 13: Sub822859E8, the empty sub_82106540, sub_82282138,
// Sub82282B78, Sub822860D8, sub_82106540, Sub822828F8, Sub82282CF8,
// Sub82285C90, Sub82285DC8, Sub82285F58, Sub82287220, Sub82286640,
// Sub82285B98) with r3 the dispatcher and r4 the machine, none on page -1;
// then sub_82293460 (the system request check).
lifted::Result Sub822872A8(Guest& g, uint32_t machine, uint32_t dispatcher) {
  const uint32_t frame = MakeFrame(g, 208);
  static constexpr uint32_t kPages[14] = {
      0x822859E8, 0x82106540, 0x82282138, 0x82282B78, 0x822860D8, 0x82106540, 0x822828F8,
      0x82282CF8, 0x82285C90, 0x82285DC8, 0x82285F58, 0x82287220, 0x82286640, 0x82285B98};
  const uint32_t page = schema::PageObject(RankingPages()).page_bits();
  if (page != 0xFFFFFFFFu) {
    Call(g, frame, kPages[page], 0x82287390, {dispatcher, machine});
  }
  const uint64_t r3 = CallEntry(g, frame, lifted::entry::e82293460, 0x82287394, {});
  return {r3, g.f1};
}

}  // namespace network_mode::NetRanking

namespace network_mode::Type12Dialog10 {

using namespace screens6;

namespace {

constexpr uint32_t kDialogMovie = 40;

uint32_t Pages() { return guest::LoadU32(G::dialog10_pages_address()); }

// The dialog's machine's words past the screen machine: +9640 a choice
// made (probably), +9644 its tick count to 30.
constexpr uint32_t kChosen = 9640;
constexpr uint32_t kTicks = 9644;

}  // namespace

// Page 0's handler: once a choice is made (+9640 = 1) after 30 ticks,
// sound 5 and step 2 before page 1; the ticks (+9644) counted to 30.
lifted::Result Sub82287CE0(Guest& g, uint64_t r3, uint32_t machine) {
  const uint32_t frame = MakeFrame(g, 96);
  if (guest::LoadU32(machine + kChosen) == 1 && guest::LoadU32(machine + kTicks) >= 30) {
    r3 = Call(g, frame, kMenuSoundPlay, 0x82287D14, {5});
    SetPageStep(Pages(), 1, 2);
  }
  const uint32_t ticks = guest::LoadU32(machine + kTicks);
  if (ticks < 30) {
    guest::StoreU32(machine + kTicks, ticks + 1);
  }
  return {r3, g.f1};
}

// Page 2's handler: once a choice is made (+9640), sound 5 and step 2
// before page 1.
lifted::Result Sub82287D70(Guest& g, uint64_t r3, uint32_t machine) {
  const uint32_t frame = MakeFrame(g, 96);
  if (guest::LoadU32(machine + kChosen) != 0) {
    r3 = Call(g, frame, kMenuSoundPlay, 0x82287D90, {5});
    SetPageStep(Pages(), 1, 2);
  }
  return {r3, g.f1};
}

// (8, 16) and (9, 16): the dialog's open: with its movie loaded (+9608)
// page 0 and state 4, else state 1.
void Sub82287F98(uint32_t machine) {
  if (guest::LoadU32(machine + 9608) == 0) {
    guest::StoreU32(machine + 9604, 1);
    return;
  }
  SetPage(Pages(), 0);
  guest::StoreU32(machine + 9604, 4);
}

// (5, 30): the dialog's movie's animations finished.
lifted::Result Sub82287FE8(Guest& g) {
  const uint32_t frame = MakeFrame(g, 96);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kDialogMovie, 0x8228800C);
  const uint64_t r3 = Call(g, frame, kFinishAll, 0x82288014, {movie});
  return {r3, g.f1};
}

// The dialog movie's group 2 node 0 hidden (+80 = 0).
uint64_t Sub822880E8(Guest& g) {
  g.f1 = 0.0;  // the lifted body has no f1 parameter: its calls start from 0
  const uint32_t frame = MakeFrame(g, 96);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kDialogMovie, 0x8228810C);
  const uint32_t node = FindNode(g, frame, movie, 2, 0, 0x8228811C);
  SetNodeWord(node, 80, 0);
  return node;
}

// Page 1's handler: messages 30 and 38 posted (the dialog closed,
// probably). Answers what the original leaves in r3: the first post's ring
// start plus its old count.
uint64_t Sub82288138(uint32_t dispatcher) {
  const schema::NetModeDispatcher d(dispatcher);
  const uint64_t r3 = uint64_t(d.ring_start()) + uint64_t(d.ring_count());
  PostRing(dispatcher, 30);
  PostRing(dispatcher, 38);
  return r3;
}

// Step 0, the dialog's open: the first pass sets its text by dialog 10's
// word (0 and 3: 34; 1 and 5: 37; 2, 6 and 7: 44; 4: 39; 8: 47; others
// none) and plays 5; each runs the movie; answers whether its Run answered
// 0.
lifted::Result Sub822881E0(Guest& g, uint32_t step) {
  const uint32_t frame = MakeFrame(g, 112);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kDialogMovie, 0x82288210);
  if (guest::LoadU32(step) == 0) {
    static constexpr uint32_t kTexts[9] = {34, 37, 44, 34, 39, 37, 44, 44, 47};
    const uint32_t word = guest::LoadU32(G::dialog10_word_address());
    if (word <= 8) {
      SetText(g, frame, movie, 0xFFFFFFFFu, 0, kTexts[word], 0x8228828C);
    }
    Call(g, frame, kPlayNamed, 0x822882A8, {movie, 5, 0, 0, 0, 0});
    guest::StoreU32(step, 1);
  }
  const uint64_t running = Call(g, frame, kRun, 0x822882BC, {movie, 0});
  return {uint32_t(running) == 0 ? 1u : 0u, g.f1};
}

// Step 1: the first pass plays and loops animation 0; each runs the movie;
// answers 1.
lifted::Result Sub822882E0(Guest& g, uint32_t step) {
  const uint32_t frame = MakeFrame(g, 112);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kDialogMovie, 0x82288310);
  if (guest::LoadU32(step) == 0) {
    Call(g, frame, kPlayNamed, 0x8228833C, {movie, 0, 0, 0, 0, 0});
    Call(g, frame, 0x8211DDE0, 0x82288348, {movie, 0});  // UiMovie::LoopNamed
    guest::StoreU32(step, 1);
  }
  Call(g, frame, kRun, 0x8228835C, {movie, 0});
  return {1, g.f1};
}

// Step 2, the dialog's close: the first pass plays 6; each runs the movie;
// answers whether its Run answered 0.
lifted::Result Sub82288378(Guest& g, uint32_t step) {
  const uint32_t frame = MakeFrame(g, 112);
  const uint32_t movie = FindMovie(g, frame, frame + 80, kDialogMovie, 0x822883A8);
  if (guest::LoadU32(step) == 0) {
    Call(g, frame, kPlayNamed, 0x822883D4, {movie, 6, 0, 0, 0, 0});
    guest::StoreU32(step, 1);
  }
  const uint64_t running = Call(g, frame, kRun, 0x822883E8, {movie, 0});
  return {uint32_t(running) == 0 ? 1u : 0u, g.f1};
}

// (5, 1): the dialog's page handler: page 0 Sub82287CE0, 1 Sub82288138, 2
// Sub82287D70 (tail calls), others nothing.
lifted::Result Sub82288408(Guest& g, uint64_t r3, uint32_t machine, uint32_t dispatcher) {
  const uint32_t page = schema::PageObject(Pages()).page_bits();
  if (page == 0) return Sub82287CE0(g, r3, machine);
  if (page == 1) return {Sub82288138(dispatcher), g.f1};
  if (page == 2) return Sub82287D70(g, r3, machine);
  return {r3, g.f1};
}

// (5, 0): the dialog's update: the page object's step run over steps 0 to
// 2 (Sub822881E0, Sub822882E0, Sub82288378; others go on at once), the
// movie run with no step unless on page 1.
lifted::Result Sub82288438(Guest& g) {
  const uint32_t frame = MakeFrame(g, 112);
  guest::StoreU32(frame + 80, kDialogMovie);
  const uint64_t found = Call(g, frame, kUiMoviesFind, 0x82288468, {kMovieTable, frame + 80});
  const uint32_t value = uint32_t(found);
  const schema::PageObject p(Pages());
  const uint32_t step_word = p.address + 24;
  const uint32_t step = p.step_bits();
  if (step == 0xFFFFFFFFu) {
    if (p.page_bits() == 1) return {found, g.f1};
    const uint32_t movie = guest::LoadU32(schema::UiMovieTableValue(value).value_address());
    const uint64_t r3 = Call(g, frame, kRun, 0x82288498, {movie, 0});
    return {r3, g.f1};
  }
  uint64_t r3 = found;
  if (step < 3) {
    Guest inner{frame, g.r13, g.f1};
    const lifted::Result o = step == 0   ? Sub822881E0(inner, step_word)
                             : step == 1 ? Sub822882E0(inner, step_word)
                                         : Sub82288378(inner, step_word);
    g.f1 = inner.f1;
    r3 = o.r3;
    if (uint32_t(r3) == 0) return {r3, g.f1};
  }
  const schema::PageObject q(Pages());
  const uint32_t queued = q.queued_step_bits();
  if (queued == 0xFFFFFFFFu) {
    q.set_page_bits(q.next_page_bits());
    q.set_step_bits(0xFFFFFFFFu);
  } else {
    q.set_queued_step_bits(0xFFFFFFFFu);
    q.set_unknown_20_bits(0);
    q.set_step_bits(queued);
  }
  q.set_step_started_bits(0);
  return {r3, g.f1};
}

// (4, 1): the dialog's set-up: group 2's node 0 hidden (Sub822880E8), the
// choice and ticks (+9640, +9644) cleared, sound 5; page -1 with queued
// step 1 before page 2 (dialog 10's word 7 or 8) or page 0, step 0.
lifted::Result Sub82288550(Guest& g, uint32_t machine) {
  g.f1 = 0.0;  // the lifted body has no f1 parameter: its calls start from 0
  const uint32_t frame = MakeFrame(g, 112);
  Nested(g, frame, [](Guest& inner) { return Sub822880E8(inner); });
  guest::StoreU32(machine + kTicks, 0);
  guest::StoreU32(machine + kChosen, 0);
  const uint64_t r3 = Call(g, frame, kMenuSoundPlay, 0x82288580, {5});
  const uint32_t word = guest::LoadU32(G::dialog10_word_address());
  const schema::PageObject p(Pages());
  const uint32_t next = word - 7 <= 1 ? 2 : 0;
  const uint32_t old = p.page_bits();
  if (old != next) p.set_previous_page_bits(old);
  p.set_next_page_bits(next);
  p.set_page_bits(0xFFFFFFFFu);
  p.set_queued_step_bits(1);
  p.set_step_bits(0);
  return {r3, g.f1};
}

}  // namespace network_mode::Type12Dialog10

// --- The entries ---

namespace {

namespace nr = network_mode::NetRanking;
namespace d10 = network_mode::Type12Dialog10;
using network_mode::screens6::Guest;

Guest GuestOf(const lifted::Regs& ctx) { return Guest{ctx.r1.u32, ctx.r13.u64, ctx.f1.f64}; }

}  // namespace

ITC_NATIVE_ENTRY_ALWAYS(822826E8) { nr::Sub822826E8(ctx.r4.u32); }

ITC_NATIVE_ENTRY_ALWAYS(82282788) {
  Guest g = GuestOf(ctx);
  ctx.r3.u64 = nr::Sub82282788(g, ctx.r3.u32);
  ctx.f1.f64 = g.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(822827F0) { nr::Sub822827F0(ctx.r3.u32, ctx.r4.u32); }

ITC_NATIVE_ENTRY_ALWAYS(822828F8) {
  Guest g = GuestOf(ctx);
  ctx.r3.u64 = nr::Sub822828F8(g, ctx.r3.u32);
  ctx.f1.f64 = g.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82282B78) { nr::Sub82282B78(ctx.r3.u32); }

ITC_NATIVE_ENTRY_ALWAYS(82282BC8) {
  Guest g = GuestOf(ctx);
  ctx.r3.u64 = nr::Sub82282BC8(g, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32);
  ctx.f1.f64 = g.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82282CF8) {
  Guest g = GuestOf(ctx);
  ctx.r3.u64 = nr::Sub82282CF8(g, ctx.r3.u64);
}

ITC_NATIVE_ENTRY_ALWAYS(82282DE8) {
  Guest g = GuestOf(ctx);
  ctx.r3.u64 = nr::Sub82282DE8(g);
}

ITC_NATIVE_ENTRY_ALWAYS(82282F10) {
  Guest g = GuestOf(ctx);
  ctx.r3.u64 = nr::Sub82282F10(g);
}

ITC_NATIVE_ENTRY_ALWAYS(82282F98) {
  Guest g = GuestOf(ctx);
  ctx.r3.u64 = nr::Sub82282F98(g);
}

ITC_NATIVE_ENTRY_ALWAYS(82283048) {
  Guest g = GuestOf(ctx);
  ctx.r3.u64 = nr::Sub82283048(g);
}

ITC_NATIVE_ENTRY_ALWAYS(822830D8) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub822830D8(g);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82283468) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub82283468(g);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82283630) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub82283630(g);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(822838B8) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub822838B8(g);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82283B08) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub82283B08(g);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82284108) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub82284108(g, ctx.r3.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(822841B8) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub822841B8(g, ctx.r3.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82284258) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub82284258(g, ctx.r3.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(822843B8) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub822843B8(g);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82284668) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub82284668(g);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82284700) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub82284700(g, ctx.r3.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82284790) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub82284790(g, ctx.r3.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(822849A0) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub822849A0(g, ctx.r3.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82284CB8) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub82284CB8(g, ctx.r3.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82284E10) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub82284E10(g, ctx.r3.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82284F18) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub82284F18(g, ctx.r3.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(822850B0) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub822850B0(g, ctx.r3.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(822851A8) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub822851A8(g, ctx.r3.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(822852D8) {
  Guest g = GuestOf(ctx);
  ctx.r3.u64 = nr::Sub822852D8(g, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82285348) {
  Guest g = GuestOf(ctx);
  ctx.r3.u64 = nr::Sub82285348(g, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(822853E8) {
  Guest g = GuestOf(ctx);
  ctx.r3.u64 = nr::Sub822853E8(g, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82285490) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub82285490(g);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82285630) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub82285630(g, ctx.r4.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(822858D8) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub822858D8(g, ctx.r3.u64, ctx.r4.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(822859E8) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub822859E8(g, ctx.r3.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82285B98) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub82285B98(g);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82285C90) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub82285C90(g, ctx.r3.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82285DC8) {
  Guest g = GuestOf(ctx);
  ctx.r3.u64 = nr::Sub82285DC8(g, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(82285F58) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub82285F58(g, ctx.r3.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(822860D8) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub822860D8(g, ctx.r3.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82286640) {
  Guest g = GuestOf(ctx);
  ctx.r3.u64 = nr::Sub82286640(g, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(822866C8) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub822866C8(g, ctx.r3.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(822868B0) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub822868B0(g, ctx.r3.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82286A88) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub82286A88(g, ctx.r3.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82286D00) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub82286D00(g, ctx.r3.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82286E08) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub82286E08(g, ctx.r3.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82286FF0) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub82286FF0(g);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82287220) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub82287220(g, ctx.r4.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(822872A8) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = nr::Sub822872A8(g, ctx.r3.u32, ctx.r4.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82287CE0) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = d10::Sub82287CE0(g, ctx.r3.u64, ctx.r3.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82287D70) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = d10::Sub82287D70(g, ctx.r3.u64, ctx.r3.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82287F98) { d10::Sub82287F98(ctx.r3.u32); }

ITC_NATIVE_ENTRY_ALWAYS(82287FE8) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = d10::Sub82287FE8(g);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(822880E8) {
  Guest g = GuestOf(ctx);
  ctx.r3.u64 = d10::Sub822880E8(g);
}

ITC_NATIVE_ENTRY_ALWAYS(82288138) {
  ctx.r3.u64 = d10::Sub82288138(ctx.r4.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(822881E0) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = d10::Sub822881E0(g, ctx.r4.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(822882E0) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = d10::Sub822882E0(g, ctx.r4.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82288378) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = d10::Sub82288378(g, ctx.r4.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82288408) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = d10::Sub82288408(g, ctx.r3.u64, ctx.r3.u32, ctx.r4.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82288438) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = d10::Sub82288438(g);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}

ITC_NATIVE_ENTRY_ALWAYS(82288550) {
  Guest g = GuestOf(ctx);
  const lifted::Result r = d10::Sub82288550(g, ctx.r3.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}
