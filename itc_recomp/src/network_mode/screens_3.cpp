// The type12-3 unit's hand ports (docs/multiplayer.md, "The netcode made native").
//
// Screen 7's running screen (Type12Screen7::, the machine at +67500, UI
// movie 39) and screen 1's small handlers and sends, from their lifted
// bodies (docs/functions/lifted.md, network-mode.md, system-services.md).
// Every function is plain C++ with an entry at its address. Callees in this
// file are called directly; the swarm's other functions by address through
// the dispatch table (lifted::Call); the UI movie helpers and the other
// named functions through their entries, as the lifted bodies call them.
// The varargs UiMovie::SetText and SetNodeText get 0 for the arguments
// their callers leave unset (the user's call of 2026-10-30). The Xbox Live
// and socket calls (XShowGamerCardUI, the sends sub_8214AB48 and
// sub_8214AA70) are made as the originals make them.

#include "network_mode/screens_3.h"

#include <bit>
#include <initializer_list>

#include "base/log.h"
#include "guest.h"
#include "hooks/native_entry.h"
#include "lifted/lifted.h"
#include "lifted/names.h"
#include "game_modes/game_modes.h"
#include "schema/menu_helpers.h"
#include "schema/menu_sounds.h"
#include "schema/network_mode.h"
#include "schema/options_screen.h"
#include "schema/system_services.h"
#include "schema/tuning_screen.h"
#include "schema/ui_movies_game.h"

namespace network_mode {

namespace {

using Entry = lifted::Result (*)(const lifted::Args&);
using G = schema::NetworkModeGlobals;

inline uint32_t Load(uint32_t at) { return guest::LoadU32(at); }
inline void Store(uint32_t at, uint32_t value) { guest::StoreU32(at, value); }

// The UI movies' table (UiMovies::Find's r3).
constexpr uint32_t kMovieTable = 0x826C5CCC;
// Screen 7's movie.
constexpr uint32_t kMovie39 = 39;

// The original's frame: its stack pointer for its calls (the back chain
// written, as its stwu does) and the thread's block.
struct Frame {
  uint32_t sp;
  uint64_t r13;

  Frame(uint32_t caller_sp, uint64_t block, uint32_t bytes) : sp(caller_sp - bytes), r13(block) {
    Store(sp, caller_sp);
  }

  lifted::Args Args(uint32_t lr, std::initializer_list<uint64_t> r, double f1 = 0.0) const {
    lifted::Args args;
    args.r1 = sp;
    args.r13 = r13;
    size_t i = 0;
    for (const uint64_t v : r) {
      args.r[i++] = v;
    }
    args.f[0] = f1;
    args.lr = lr;
    return args;
  }

  // A named function's entry (outside the swarm's set).
  lifted::Result Call(Entry fn, uint32_t lr, std::initializer_list<uint64_t> r,
                      double f1 = 0.0) const {
    return fn(Args(lr, r, f1));
  }
  uint64_t Call3(Entry fn, uint32_t lr, std::initializer_list<uint64_t> r) const {
    return fn(Args(lr, r)).r3;
  }
  // A function by address through the dispatch table (the swarm's set,
  // vtable slots).
  lifted::Result CallAt(uint32_t address, uint32_t lr, std::initializer_list<uint64_t> r,
                        double f1 = 0.0) const {
    return lifted::Call(address, Args(lr, r, f1));
  }

  // UiMovies::Find for movie `id`, its key at frame +80 as the original's:
  // the movie in the pair's value.
  uint32_t FindMovie(uint32_t lr, uint32_t id) const {
    Store(sp + 80, id);
    const uint32_t pair = uint32_t(Call3(game::UiMovies::Find, lr, {kMovieTable, sp + 80}));
    return Load(schema::UiMovieTableValue(pair).value_address());
  }
};

constexpr uint64_t kMinus1 = ~uint64_t(0);

}  // namespace

// ---------------------------------------------------------------------------
// Screen 7's small helpers.

namespace Type12Screen7 {

// Defined further down.
uint64_t Sub8226EEC8(uint32_t sp, uint64_t r13, uint32_t local, uint32_t show);

// sub_82270790: the index after `index` in a list of `count` (wrapping to
// `first`).
int64_t Sub82270790(uint64_t count, uint64_t first, uint64_t index) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub82270790");
  if (int32_t(count - 1) == int32_t(index)) {
    return int64_t(first);
  }
  return int64_t(index) + 1;
}

// sub_822707A8: the index before `index` (wrapping from `first` to the last).
int64_t Sub822707A8(uint64_t count, uint64_t first, uint64_t index) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub822707A8");
  if (int32_t(first) == int32_t(index)) {
    return int64_t(count) - 1;
  }
  return int64_t(index) - 1;
}

// sub_822707C0: r4 + 416 (a string id: the 2-choice setting's label,
// probably).
uint64_t Sub822707C0(uint64_t value) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub822707C0");
  return value + 416;
}

// sub_822707C8: the string id of a setting's choice: setting 6 gives 420 for
// choice 1, else 416; others index a table of 395, 396, 397, 398, 401, 402
// by the setting (the original builds it below its stack pointer).
uint32_t Sub822707C8(uint32_t sp, uint32_t setting, uint32_t choice) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub822707C8");
  static constexpr uint32_t kLabels[6] = {395, 396, 397, 398, 401, 402};
  for (uint32_t i = 0; i < 6; ++i) {
    Store(sp - 32 + 4 * i, kLabels[i]);
  }
  if (int32_t(setting) == 6) {
    return int32_t(choice) == 1 ? 420 : 416;
  }
  return Load(sp - 32 + 4 * setting);
}

// sub_82270828: 1 for choice 0, 0 for choice 1 (a table below the stack
// pointer, as the original's).
uint32_t Sub82270828(uint32_t sp, uint32_t choice) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub82270828");
  Store(sp - 16, 1);
  Store(sp - 12, 0);
  return Load(sp - 16 + 4 * choice);
}

// sub_82270848: finishes the movie's cursor tracks (the machine's +9680 and
// +9676 names), and with `with_row` 1 the row's (+9672 + the menu's
// previous item).
uint64_t Sub82270848(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t with_row) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub82270848");
  const Frame f(sp, r13, 128);
  const uint32_t movie = f.FindMovie(0x82270874, kMovie39);
  f.Call3(game::UiMovie::FinishNamed, 0x82270884, {movie, Load(machine + 9680)});
  uint64_t r3 = f.Call3(game::UiMovie::FinishNamed, 0x82270890, {movie, Load(machine + 9676)});
  if (int32_t(with_row) == 1) {
    const uint32_t name = Load(machine + 9672) + G::screen7_menu().previous_bits();
    r3 = f.Call3(game::UiMovie::FinishNamed, 0x822708B4, {movie, name});
  }
  return r3;
}

// sub_822708C0: the cursor's move on screen 7's menu: at the list's ends
// (wrapping, or with `lock` 1 at the last row) the cursor node (+9660,
// +9664's node, child +9668) is put at row cursor x 40; otherwise the
// movie's up (+9680) or down (+9676) track is played.
uint64_t Sub822708C0(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t lock) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub822708C0");
  const Frame f(sp, r13, 128);
  const uint32_t movie = f.FindMovie(0x822708EC, kMovie39);
  const schema::FrontEndMenu menu = G::screen7_menu();
  const uint32_t rows = Load(machine + 9656);
  // Puts the cursor node at the cursor's row.
  auto place = [&](uint32_t lr_find, uint32_t lr_child) {
    const uint32_t node =
        uint32_t(f.Call3(game::UiMovie::FindNode, lr_find,
                         {movie, Load(machine + 9660), Load(machine + 9664)}));
    const uint32_t cursor = G::screen7_menu().cursor();
    const uint32_t child =
        uint32_t(f.Call3(game::UiMovie::Child, lr_child, {node, Load(machine + 9668)}));
    // The original converts through its frame's +80.
    guest::StoreU64(f.sp + 80, uint64_t(int64_t(int32_t(cursor * 40))));
    lifted::ScalarFloatMode();
    const float y = float(double(int64_t(int32_t(cursor * 40))));
    guest::StoreU32(schema::UiMovieNode(child).y_address(), std::bit_cast<uint32_t>(y));
    return uint64_t(child);
  };
  auto play = [&](uint32_t name) {
    return f.Call3(game::UiMovie::PlayNamed, 0x82270A18, {movie, name, 0, 0, 0, 0});
  };
  const int32_t moved = int32_t(menu.moved_bits());
  if (moved == -1) {
    const uint32_t last = rows - 1;
    if (last == menu.previous_bits() && menu.cursor_bits() == 0) {
      return place(0x82270930, 0x82270940);
    }
    if (int32_t(lock) == 1 && last == menu.previous_bits()) {
      return place(0x82270970, 0x82270980);
    }
    return play(Load(machine + 9680));
  }
  if (moved == 1) {
    if (menu.previous() == 0 && rows - 1 == menu.cursor()) {
      return place(0x822709D0, 0x822709E0);
    }
    return play(Load(machine + 9676));
  }
  return movie;
}

// sub_82270A20: movie 39's node 11 texture 1 when the ranked/player match
// item [0x82816110] is set, else 0.
uint64_t Sub82270A20(uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub82270A20");
  const Frame f(sp, r13, 96);
  const uint32_t movie = f.FindMovie(0x82270A44, kMovie39);
  const uint32_t item = Load(0x82816110);  // screen 6's page 0 item
  return f.Call3(game::UiMovie::SetNodeTexture, 0x82270A6C,
                 {movie, kMinus1, 11, uint64_t(item != 0 ? 1 : 0)});
}

namespace {

// The buttons' bar of movie 39 (child 1 of the movie's sub 1): `shown`
// children 0..2 and 10 shown or hidden, then textures for children 4 on.
struct ButtonStep {
  bool show;
  uint32_t child;
};

// The call sites' return addresses follow Find's: 20 bytes to the first, 16
// between the node calls and 20 before each texture call.
uint64_t ShowButtons(uint32_t sp, uint64_t r13, uint32_t lr_find,
                     std::initializer_list<ButtonStep> nodes,
                     std::initializer_list<uint32_t> textures) {
  const Frame f(sp, r13, 112);
  const uint32_t movie = f.FindMovie(lr_find, kMovie39);
  uint64_t r3 = 0;
  uint32_t lr = lr_find + 4;
  for (const ButtonStep& step : nodes) {
    lr += 16;
    r3 = f.Call3(step.show ? game::UiMovie::ShowNode : game::UiMovie::HideNode, lr,
                 {movie, 1, step.child});
  }
  uint32_t child = 4;
  for (const uint32_t texture : textures) {
    lr += 20;
    r3 = f.Call3(game::UiMovie::SetNodeTexture, lr, {movie, 1, child++, texture});
  }
  return r3;
}

}  // namespace

// sub_82270A80: the buttons' bar with one button (children 0 shown, 1, 2, 10
// hidden; children 4 and 5 texture 0).
uint64_t Sub82270A80(uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub82270A80");
  return ShowButtons(sp, r13, 0x82270AA8, {{true, 0}, {false, 1}, {false, 2}, {false, 10}},
                     {0, 0});
}

// sub_82270B28: two buttons (children 0, 1 shown; 2, 10 hidden; children 4
// to 7 textures 0, 0, 1, 1).
uint64_t Sub82270B28(uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub82270B28");
  return ShowButtons(sp, r13, 0x82270B50, {{true, 0}, {true, 1}, {false, 2}, {false, 10}},
                     {0, 0, 1, 1});
}

// sub_82270BF8: two buttons (children 4 to 7 textures 0, 0, 2, 8).
uint64_t Sub82270BF8(uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub82270BF8");
  return ShowButtons(sp, r13, 0x82270C20, {{true, 0}, {true, 1}, {false, 2}, {false, 10}},
                     {0, 0, 2, 8});
}

// sub_82270CC8: three buttons (children 0 to 2 shown, 10 hidden; children 4
// to 9 textures 0, 0, 1, 1, 2, 8).
uint64_t Sub82270CC8(uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub82270CC8");
  return ShowButtons(sp, r13, 0x82270CF0, {{true, 0}, {true, 1}, {true, 2}, {false, 10}},
                     {0, 0, 1, 1, 2, 8});
}

namespace {

// The help line (movie 39's sub 2, child 0): string `text` set (none when
// negative), its scroll reset, its scroll speed set (300, the float at
// 0x82000A30) and its scroll started. The call sites' return addresses
// follow SetText's.
uint64_t HelpScroll(const Frame& f, uint32_t movie, uint32_t lr);

uint64_t HelpLine(const Frame& f, uint32_t movie, int32_t text, uint32_t lr) {
  if (text >= 0) {
    f.Call3(game::UiMovie::SetText, lr, {movie, 2, 0, uint64_t(text), 0, 0, 0, 0});
  }
  return HelpScroll(f, movie, lr);
}

// The help line's scroll reset, speed and start (HelpLine after its text).
uint64_t HelpScroll(const Frame& f, uint32_t movie, uint32_t lr) {
  f.Call3(lifted::entry::e8211C5F8, lr + 16, {movie, 2, 0});
  lifted::ScalarFloatMode();
  const double speed = guest::LoadFloat(0x82000A30);
  f.Call(lifted::entry::e8211C4F0, lr + 44, {movie, 2, 0, 300}, speed);
  return f.Call3(game::UiMovie::ScrollText, lr + 64, {movie, 2, 0, 1});
}

}  // namespace

// sub_8226C500: the help line for item `item` of screen 7's host settings
// (probably): 0 953 or 974 (by the machine's +9716), 1 954, 2 955, 3 981
// when [0x826C6E14] is 0, else 975 or 956 (by +9708), 4 957, else none.
uint64_t Sub8226C500(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t item) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226C500");
  const Frame f(sp, r13, 128);
  const uint32_t movie = f.FindMovie(0x8226C52C, kMovie39);
  int32_t text = -1;
  switch (item) {
    case 0: text = Load(machine + 9716) != 0 ? 953 : 974; break;
    case 1: text = 954; break;
    case 2: text = 955; break;
    case 3:
      if (Load(0x826C6E14) == 0) {
        text = 981;
      } else {
        text = Load(machine + 9708) != 0 ? 975 : 956;
      }
      break;
    case 4: text = 957; break;
    default: break;
  }
  return HelpLine(f, movie, text, 0x8226C5CC);
}

// sub_8226C618: the help line for a 3-item menu: 0 958, 1 955, 2 957, else
// none.
uint64_t Sub8226C618(uint32_t sp, uint64_t r13, uint32_t item) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226C618");
  const Frame f(sp, r13, 112);
  const uint32_t movie = f.FindMovie(0x8226C648, kMovie39);
  static constexpr int32_t kTexts[3] = {958, 955, 957};
  return HelpLine(f, movie, item < 3 ? kTexts[item] : -1, 0x8226C684);
}

// sub_8226C6E0: the help line for a list's row: 978 on the last row (the
// machine's +9656 rows), else 944 + the row.
uint64_t Sub8226C6E0(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t row) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226C6E0");
  const Frame f(sp, r13, 112);
  const uint32_t movie = f.FindMovie(0x8226C714, kMovie39);
  const uint32_t rows = Load(machine + 9656);
  // Always set (no skip for a negative text, unlike HelpLine).
  const uint64_t text = rows - 1 == row ? 978 : uint64_t(row) + 944;
  f.Call3(game::UiMovie::SetText, 0x8226C740, {movie, 2, 0, text, 0, 0, 0, 0});
  return HelpScroll(f, movie, 0x8226C740);
}

// sub_8226C798: the help line for the search settings (probably): on the
// last row 977 when `ready` is 0, else 980 or 979 (by the machine's +9700);
// rows 0 to 2 949, 950, 952; else none.
uint64_t Sub8226C798(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t row,
                     uint32_t ready) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226C798");
  const Frame f(sp, r13, 128);
  const uint32_t movie = f.FindMovie(0x8226C7C8, kMovie39);
  int32_t text = -1;
  if (Load(machine + 9656) - 1 == row) {
    if (ready == 0) {
      text = 977;
    } else {
      text = Load(machine + 9700) != 0 ? 980 : 979;
    }
  } else {
    static constexpr int32_t kTexts[3] = {949, 950, 952};
    if (row < 3) {
      text = kTexts[row];
    }
  }
  return HelpLine(f, movie, text, 0x8226C84C);
}

namespace {

// UiMovie::SetNodeText(movie, node, string) with no format arguments.
uint64_t SetNodeString(const Frame& f, uint32_t lr, uint32_t movie, uint32_t node,
                       uint64_t text) {
  return f.Call3(game::UiMovie::SetNodeText, lr, {movie, node, text, 0, 0, 0, 0, 0});
}

// UiMovie::SetNodeText(movie, node, 8, number): string 8 formats a number.
uint64_t SetNodeNumber(const Frame& f, uint32_t lr, uint32_t movie, uint32_t node,
                       uint64_t number) {
  return f.Call3(game::UiMovie::SetNodeText, lr, {movie, node, 8, number, 0, 0, 0, 0});
}

uint32_t ChildOf(const Frame& f, uint32_t lr, uint32_t node, uint32_t index) {
  return uint32_t(f.Call3(game::UiMovie::Child, lr, {node, index}));
}

}  // namespace

// sub_8226C230: a settings row's two values (`left` and `right`, the row
// group the machine's +9660 names, sub 2): row 0 strings 416 + the value
// (children 13 and 16), row 1 sub_822707C8's labels for setting 0 (children
// 19 and 22), row 2 the numbers + 1 or string 416 for 3 (children 25 and 28).
uint64_t Sub8226C230(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t row,
                     uint32_t right, uint32_t left) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226C230");
  const Frame f(sp, r13, 144);
  const uint32_t movie = f.FindMovie(0x8226C264, kMovie39);
  const uint32_t group =
      uint32_t(f.Call3(game::UiMovie::FindNode, 0x8226C278, {movie, Load(machine + 9660), 2}));
  switch (row) {
    case 0: {
      const uint32_t text = Sub822707C0(left);
      SetNodeString(f, 0x8226C378, movie, ChildOf(f, 0x8226C368, group, 13), text);
      const uint32_t text2 = Sub822707C0(right);
      return SetNodeString(f, 0x8226C3A4, movie, ChildOf(f, 0x8226C394, group, 16), text2);
    }
    case 1: {
      const uint32_t text = Sub822707C8(f.sp, left, 0);
      SetNodeString(f, 0x8226C334, movie, ChildOf(f, 0x8226C324, group, 19), text);
      const uint32_t text2 = Sub822707C8(f.sp, right, 0);
      return SetNodeString(f, 0x8226C3A4, movie, ChildOf(f, 0x8226C394, group, 22), text2);
    }
    case 2:
      if (int32_t(left) == 3) {
        SetNodeString(f, 0x8226C2B0, movie, ChildOf(f, 0x8226C2A0, group, 25), 416);
      } else {
        SetNodeNumber(f, 0x8226C2CC, movie, ChildOf(f, 0x8226C2B8, group, 25),
                      uint64_t(int64_t(left) + 1));
      }
      if (int32_t(right) == 3) {
        return SetNodeString(f, 0x8226C3A4, movie, ChildOf(f, 0x8226C2E0, group, 28), 416);
      }
      return SetNodeNumber(f, 0x8226C300, movie, ChildOf(f, 0x8226C2EC, group, 28),
                           uint64_t(int64_t(right) + 1));
    default:
      return group;
  }
}

// sub_8226C3B0: the same for the other settings page: row 0 sub_822707C8's
// labels for setting 1 (children 13 and 16), row 1 the numbers + 1
// (children 19 and 22), row 2 sub_82270828's (children 25 and 28).
uint64_t Sub8226C3B0(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t row,
                     uint32_t right, uint32_t left) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226C3B0");
  const Frame f(sp, r13, 144);
  const uint32_t movie = f.FindMovie(0x8226C3E4, kMovie39);
  const uint32_t group =
      uint32_t(f.Call3(game::UiMovie::FindNode, 0x8226C3F8, {movie, Load(machine + 9660), 2}));
  switch (row) {
    case 0: {
      const uint32_t text = Sub822707C8(f.sp, left, 1);
      SetNodeString(f, 0x8226C4C4, movie, ChildOf(f, 0x8226C4B4, group, 13), text);
      const uint32_t text2 = Sub822707C8(f.sp, right, 1);
      return SetNodeString(f, 0x8226C4F4, movie, ChildOf(f, 0x8226C4E4, group, 16), text2);
    }
    case 1:
      SetNodeNumber(f, 0x8226C470, movie, ChildOf(f, 0x8226C45C, group, 19),
                    uint64_t(int64_t(left) + 1));
      return SetNodeNumber(f, 0x8226C490, movie, ChildOf(f, 0x8226C47C, group, 22),
                           uint64_t(int64_t(right) + 1));
    case 2: {
      const uint32_t text = Sub82270828(f.sp, left);
      SetNodeString(f, 0x8226C43C, movie, ChildOf(f, 0x8226C42C, group, 25), text);
      const uint32_t text2 = Sub82270828(f.sp, right);
      return SetNodeString(f, 0x8226C4F4, movie, ChildOf(f, 0x8226C4E4, group, 28), text2);
    }
    default:
      return group;
  }
}

namespace {

uint32_t Cursor7() { return G::screen7_menu().cursor_bits(); }

uint64_t PlayName(const Frame& f, uint32_t lr, uint32_t movie, uint64_t name) {
  return f.Call3(game::UiMovie::PlayNamed, lr, {movie, name, 0, 0, 0, 0});
}

}  // namespace

// sub_8226C898: a step of the search settings page (probably; r4 the step's
// started word, `down` 1 for the down track): once, the cursor's row values
// redrawn (sub_8226C3B0 rows 0 and 1 from the machine's +9688 and +9692);
// on row 2 tracks 179 and 180 finished and 179 + the machine's +9700 played
// and looped, with the help line (sub_8226C798, ready); else track 168 or
// 172 + the cursor played. Answers 1 on row 2, else whether the movie's run
// ended.
uint64_t Sub8226C898(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started,
                     uint32_t down) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226C898");
  const Frame f(sp, r13, 144);
  const uint32_t movie = f.FindMovie(0x8226C8C8, kMovie39);
  if (Load(started) == 0) {
    const uint32_t base = int32_t(down) == 1 ? 168 : 172;
    const uint32_t cursor = Cursor7();
    if (cursor == 0) {
      const uint32_t value = Load(machine + 9688);
      Sub8226C3B0(f.sp, r13, machine, 0, value, value);
    } else if (cursor == 1) {
      const uint32_t value = Load(machine + 9692);
      Sub8226C3B0(f.sp, r13, machine, 1, value, value);
    }
    const uint32_t row = Cursor7();
    if (int32_t(row) == 2) {
      f.Call3(game::UiMovie::FinishNamed, 0x8226C93C, {movie, 179});
      f.Call3(game::UiMovie::FinishNamed, 0x8226C948, {movie, 180});
      PlayName(f, 0x8226C968, movie, Load(machine + 9700) + 179);
      f.Call3(game::UiMovie::LoopNamed, 0x8226C978, {movie, Load(machine + 9700) + 179});
      Sub8226C798(f.sp, r13, machine, Cursor7(), 1);
    } else {
      PlayName(f, 0x8226C9A8, movie, row + base);
    }
    Store(started, 1);
  }
  const uint64_t running = f.Call3(game::UiMovie::Run, 0x8226C9BC, {movie, 0});
  if (int32_t(Cursor7()) == 2) {
    return 1;
  }
  return uint32_t(running) == 0 ? 1 : 0;
}

// sub_8226C9E0: a step of the settings pages (r4 the step's started word,
// `down` 1 for the down track): once, by screen 6's page 1 item
// ([0x82816114]): 1 redraws the cursor's row with sub_8226C230 (rows 0 to 2
// from +9684, +9688, +9692) and plays track 50 or 54 + the cursor; 2 with
// sub_8226C3B0 (+9688, +9692, +9696) and 109 or 113; otherwise track 0 +
// the cursor. Answers whether the movie's run ended.
uint64_t Sub8226C9E0(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started,
                     uint32_t down) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226C9E0");
  const Frame f(sp, r13, 144);
  const uint32_t movie = f.FindMovie(0x8226CA10, kMovie39);
  if (Load(started) == 0) {
    uint32_t base = 0;
    const uint32_t item = Load(0x82816114);  // screen 6's page 1 item
    if (int32_t(item) == 1) {
      const uint32_t cursor = Cursor7();
      if (cursor < 3) {
        static constexpr uint32_t kValues[3] = {9684, 9688, 9692};
        const uint32_t value = Load(machine + kValues[cursor]);
        Sub8226C230(f.sp, r13, machine, cursor, value, value);
      }
      base = int32_t(down) == 1 ? 50 : 54;
    } else if (int32_t(item) == 2) {
      const uint32_t cursor = Cursor7();
      if (cursor < 3) {
        static constexpr uint32_t kValues[3] = {9688, 9692, 9696};
        const uint32_t value = Load(machine + kValues[cursor]);
        Sub8226C3B0(f.sp, r13, machine, cursor, value, value);
      }
      base = int32_t(down) == 1 ? 109 : 113;
    }
    PlayName(f, 0x8226CB1C, movie, base + Cursor7());
    Store(started, 1);
  }
  const uint64_t running = f.Call3(game::UiMovie::Run, 0x8226CB30, {movie, 0});
  return uint32_t(running) == 0 ? 1 : 0;
}

// sub_8226BBB8: the session panel's settings (movie 39's sub 8): child 6
// sub_822707C8's label for [0x826C727C], child 7 the number
// sub_822601B0([0x826C7280]) + 1, and with [0x826C6E14] 1 child 5 shown and
// child 9 sub_82270828's for [0x826C72E8] (else hidden and cleared).
uint64_t Sub8226BBB8(uint32_t sp, uint64_t r13, uint32_t machine) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226BBB8");
  (void)machine;
  const Frame f(sp, r13, 112);
  const uint32_t movie = f.FindMovie(0x8226BBE8, kMovie39);
  const uint32_t label = Sub822707C8(f.sp, Load(0x826C727C), 1);
  f.Call3(game::UiMovie::SetText, 0x8226BC18, {movie, 8, 6, label, 0, 0, 0, 0});
  const uint64_t value = f.CallAt(0x822601B0, 0x8226BC24, {Load(0x826C7280)}).r3;
  f.Call3(game::UiMovie::SetText, 0x8226BC40,
          {movie, 8, 7, 8, uint64_t(int64_t(value) + 1), 0, 0, 0});
  if (Load(0x826C6E14) == 1) {
    f.Call3(game::UiMovie::ShowNode, 0x8226BC60, {movie, 8, 5});
    const uint32_t text = Sub82270828(f.sp, Load(0x826C72E8));
    return f.Call3(game::UiMovie::SetText, 0x8226BC84, {movie, 8, 9, text, 0, 0, 0, 0});
  }
  f.Call3(game::UiMovie::HideNode, 0x8226BC8C, {movie, 8, 5});
  return f.Call3(game::UiMovie::ClearText, 0x8226BC9C, {movie, 8, 9});
}

namespace {

constexpr uint32_t kPeersBegin7 = 0x826C730C;  // net_peers +4: the 384-byte entries' begin
constexpr uint32_t kPeersEnd7 = 0x826C7310;    // net_peers +8: end

// The player card's two copies (sub_8226BCB8 and sub_8226EEC8): their nodes
// in movie 39's sub 8, their texts, where the peer's entry comes from, and
// their call sites' return addresses (sub_8226BCB8's moved by `before` up to
// the peer's copy, by `after` from it).
struct CardLayout {
  uint32_t panel;
  uint32_t logo;
  uint32_t icon;
  uint32_t texts;
  bool from_peer_list;
  uint32_t before;
  uint32_t after;

  uint32_t Lr(uint32_t lr) const { return lr + (lr < 0x8226BE98 ? before : after); }
};

uint64_t PlayerCard(uint32_t sp, uint64_t r13, uint32_t local, uint32_t show, const CardLayout& c) {
  const Frame f(sp, r13, 832);
  const uint32_t movie = f.FindMovie(c.Lr(0x8226BCE4), kMovie39);
  const uint32_t panel = uint32_t(f.Call3(game::UiMovie::FindNode, c.Lr(0x8226BCF8), {movie, 8, c.panel}));
  const uint32_t user = f.sp + 96;  // the copy of the user table or the peer's entry
  f.Call3(game::memset, c.Lr(0x8226BD0C), {user, 0, 384});
  SetNodeString(f, c.Lr(0x8226BD28), movie, ChildOf(f, c.Lr(0x8226BD18), panel, 10), 317);
  SetNodeString(f, c.Lr(0x8226BD44), movie, ChildOf(f, c.Lr(0x8226BD34), panel, 11), 318);
  SetNodeString(f, c.Lr(0x8226BD60), movie, ChildOf(f, c.Lr(0x8226BD50), panel, 12), 319);
  constexpr uint32_t kMatchItem = 0x82816110;  // screen 6's page 0 item
  if (Load(kMatchItem) == 0) {
    f.Call3(lifted::entry::e8211A630, c.Lr(0x8226BD8C), {movie, ChildOf(f, c.Lr(0x8226BD7C), panel, 10), 1});
    f.Call3(lifted::entry::e8211A630, c.Lr(0x8226BDA8), {movie, ChildOf(f, c.Lr(0x8226BD98), panel, 11), 1});
    f.Call3(lifted::entry::e8211A630, c.Lr(0x8226BE08), {movie, ChildOf(f, c.Lr(0x8226BDB4), panel, 12), 1});
  } else {
    f.Call3(lifted::entry::e8211A630, c.Lr(0x8226BDD0), {movie, ChildOf(f, c.Lr(0x8226BDC0), panel, 10), 2});
    f.Call3(lifted::entry::e8211A630, c.Lr(0x8226BDEC), {movie, ChildOf(f, c.Lr(0x8226BDDC), panel, 11), 2});
    f.Call3(lifted::entry::e8211A630, c.Lr(0x8226BE08), {movie, ChildOf(f, c.Lr(0x8226BDF8), panel, 12), 2});
  }
  if (int32_t(show) != 1) {
    const uint32_t logo_node =
        uint32_t(f.Call3(game::UiMovie::FindNode, c.Lr(0x8226C118), {movie, 8, c.logo}));
    const uint32_t logo = uint32_t(f.Call3(game::Leaderboard::CarLogo, c.Lr(0x8226C124), {kMinus1}));
    const uint32_t logo_child = ChildOf(f, c.Lr(0x8226C134), logo_node, 0);
    guest::StoreU32(schema::UiMovieNode(logo_child).texture_entry_address(), logo);
    f.Call3(game::UiMovie::SetNodeTexture, c.Lr(0x8226C150), {movie, 8, c.icon, 1});
    static constexpr uint32_t kCleared[7] = {3, 7, 8, 9, 10, 11, 12};
    uint32_t lr = c.Lr(0x8226C15C);
    for (const uint32_t child : kCleared) {
      const uint32_t node = ChildOf(f, lr, panel, child);
      f.Call3(game::UiMovie::ClearNodeText, lr + 12, {movie, node});
      lr += 24;
    }
  } else {
    uint32_t slot = 0;
    uint32_t car = 0;
    uint32_t voice = 0;  // 1 (a headset, probably): node 10 texture 0, else 1
    if (int32_t(local) == 1) {
      f.Call3(game::memcpy_825A7410, c.Lr(0x8226BE34), {user, 0x826C7670, 384});
      car = Load(G::screen1_data().address + 844);
      slot = uint32_t(f.Call3(game::Players::SignedInSlot, c.Lr(0x8226BE48), {0}));
      voice = Load(user + 176 + 4 * slot);
      constexpr uint32_t kController = 0x826BABA4;  // player 1's controller
      if (int32_t(f.CallAt(0x82260908, c.Lr(0x8226BE64), {Load(kController)}).r3) == 1) {
        const uint32_t engine = Load(0x826C74A0);  // the voice engine
        const uint32_t vtable = lifted::VtableWord(engine);
        const uint32_t present =
            Load(schema::VoiceEngine(vtable).slot_is_headset_present_address());
        if (int32_t(f.CallAt(present, c.Lr(0x8226BE88), {engine, Load(kController)}).r3) == 1) {
          voice = 1;
        }
      }
    } else {
      uint32_t from = 0x826C7318;  // the host's entry
      if (c.from_peer_list) {
        const uint32_t begin = Load(kPeersBegin7);
        const uint32_t end = Load(kPeersEnd7);
        if (begin > end) {
          lifted::Trap(22);
        }
        if (!(begin < end)) {
          lifted::Trap(22);
        }
        from = begin;
      }
      f.Call3(game::memcpy_825A7410, c.Lr(0x8226BEA4), {user, from, 384});
      slot = 0;
      const uint32_t flag = guest::LoadU8(0x826C6B0C);
      car = Load(0x826C6B24);
      voice = flag == 1 ? 1 : 0;
      if (int32_t(f.CallAt(0x82260908, c.Lr(0x8226BED4), {Load(0x826BABA4)}).r3) == 1) {
        voice = 0;
      }
    }
    const uint32_t logo_node =
        uint32_t(f.Call3(game::UiMovie::FindNode, c.Lr(0x8226BEF0), {movie, 8, c.logo}));
    const uint32_t logo =
        uint32_t(f.Call3(game::Leaderboard::CarLogo, c.Lr(0x8226BF04), {Load(user + 316 + 4 * slot)}));
    const uint32_t logo_child = ChildOf(f, c.Lr(0x8226BF14), logo_node, 0);
    guest::StoreU32(schema::UiMovieNode(logo_child).texture_entry_address(), logo);
    f.Call3(game::UiMovie::SetNodeTexture, c.Lr(0x8226BF3C),
            {movie, 8, c.icon, uint64_t(voice != 1 ? 1 : 0)});
    const uint32_t name = f.sp + 480;
    f.Call3(game::WideCharToMultiByte, c.Lr(0x8226BF68),
            {0, 0, user + 14 + 32 * slot, kMinus1, name, 256, 0, 0});
    f.Call3(game::UiMovie::SetNodeCharText, c.Lr(0x8226BF84),
            {movie, ChildOf(f, c.Lr(0x8226BF74), panel, 3), name});
    const uint32_t points = Load(user + 332 + 4 * slot);
    uint32_t races = Load(user + 348 + 4 * slot);
    const uint32_t shown_points = points > 9999999 ? 9999999 : points;
    const uint32_t average = races != 0 ? points / races : 0;
    uint32_t wins = Load(user + 364 + 4 * slot);
    if (wins > 9999) {
      wins = 9999;
    }
    if (races > 9999) {
      races = 9999;
    }
    f.Call3(game::UiMovie::SetNodeText, c.Lr(0x8226C004),
            {movie, ChildOf(f, c.Lr(0x8226BFF0), panel, 7), 8, shown_points, 0, 0, 0, 0});
    f.Call3(game::UiMovie::SetNodeText, c.Lr(0x8226C024),
            {movie, ChildOf(f, c.Lr(0x8226C010), panel, 8), 8, average, 0, 0, 0, 0});
    f.Call3(game::UiMovie::SetNodeText, c.Lr(0x8226C048),
            {movie, ChildOf(f, c.Lr(0x8226C030), panel, 9), 325, wins, races, 0, 0, 0});
    const uint32_t visible = Load(kMatchItem) == 0 ? 1 : 0;
    const uint32_t lr = visible ? c.Lr(0x8226C060) : c.Lr(0x8226C094);
    for (uint32_t i = 0; i < 3; ++i) {
      const uint32_t node = ChildOf(f, lr + 20 * i, panel, 7 + i);
      guest::StoreU32(schema::UiMovieNode(node).visible_address(), visible);
    }
    if (car <= 71) {
      f.Call3(game::UiMovie::SetText, c.Lr(0x8226C0DC), {movie, 8, c.texts + 0, car + 1646, 0, 0, 0, 0});
      f.Call3(game::UiMovie::SetText, c.Lr(0x8226C0F0), {movie, 8, c.texts + 1, car + 1790, 0, 0, 0, 0});
      return f.Call3(game::UiMovie::SetText, c.Lr(0x8226C104), {movie, 8, c.texts + 2, car + 1718, 0, 0, 0, 0});
    }
  }
  f.Call3(game::UiMovie::ClearText, c.Lr(0x8226C208), {movie, 8, c.texts + 0});
  f.Call3(game::UiMovie::ClearText, c.Lr(0x8226C218), {movie, 8, c.texts + 1});
  return f.Call3(game::UiMovie::ClearText, c.Lr(0x8226C228), {movie, 8, c.texts + 2});
}

}  // namespace

// sub_8226BCB8: the player card (movie 39's sub 8, node 12: labels 317 to
// 319 in children 10 to 12, styled 1 or 2 by [0x82816110]). With `show` 1,
// from the user table (`local` 1: 0x826C7670, the signed-in slot, the
// headset check through the voice engine's +52 when the session's active)
// or the peer's entry (0x826C7318, slot 0): the car logo (node 11's child 0)
// and the voice icon (node 10's texture), the gamertag (child 3), the
// numbers +332 (at most 9,999,999), +332 / +348 and string 325 with +364 and
// +348 (at most 9,999) in children 7 to 9 (shown when [0x82816110] is 0),
// and the strings 1646, 1790 and 1718 + the car (0 to 71; screen 1's data
// +844 or [0x826C6B24]). Otherwise all cleared.
uint64_t Sub8226BCB8(uint32_t sp, uint64_t r13, uint32_t local, uint32_t show) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226BCB8");
  static constexpr CardLayout kLayout{12, 11, 10, 24, false, 0, 0};
  return PlayerCard(sp, r13, local, show, kLayout);
}

// sub_8226EEC8: the other player card, as sub_8226BCB8 (node 19, the logo's
// 18, the icon 17, texts 43 to 45), the peer's entry the peer list's first
// (with the vector's asserts).
uint64_t Sub8226EEC8(uint32_t sp, uint64_t r13, uint32_t local, uint32_t show) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226EEC8");
  static constexpr CardLayout kLayout{19, 18, 17, 43, true, 0x3210, 0x323C};
  return PlayerCard(sp, r13, local, show, kLayout);
}

namespace {

// The cursor node (the machine's +9660 / +9664 node, child +9668) put at
// the menu's cursor row (40 a row).
void PlaceCursor(const Frame& f, uint32_t movie, uint32_t machine, uint32_t lr_find,
                 uint32_t lr_child) {
  const uint32_t node = uint32_t(f.Call3(game::UiMovie::FindNode, lr_find,
                                         {movie, Load(machine + 9660), Load(machine + 9664)}));
  const uint32_t cursor = Cursor7();
  const uint32_t child = ChildOf(f, lr_child, node, Load(machine + 9668));
  // The original converts through its frame's +80.
  guest::StoreU64(f.sp + 80, uint64_t(int64_t(int32_t(cursor * 40))));
  lifted::ScalarFloatMode();
  const float y = float(double(int64_t(int32_t(cursor * 40))));
  guest::StoreU32(schema::UiMovieNode(child).y_address(), std::bit_cast<uint32_t>(y));
}

}  // namespace

// sub_82270DC0: draws the host settings page (probably): node 8 / 1's
// labels 310, 311, 110, 313 and 115 (children 5 to 9), the help line
// (sub_8226C500), the session panel (sub_8226BBB8), the player card
// (sub_8226BCB8 local, shown), sub_8226EEC8(0, 0), the match icon
// (sub_82270A20), the cursor, and tracks 248 finished and 249 played.
uint64_t Sub82270DC0(uint32_t sp, uint64_t r13, uint32_t machine) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub82270DC0");
  const Frame f(sp, r13, 128);
  const uint32_t movie = f.FindMovie(0x82270DE8, kMovie39);
  const uint32_t labels = uint32_t(f.Call3(game::UiMovie::FindNode, 0x82270DFC, {movie, 8, 1}));
  SetNodeString(f, 0x82270E18, movie, ChildOf(f, 0x82270E08, labels, 5), 310);
  SetNodeString(f, 0x82270E34, movie, ChildOf(f, 0x82270E24, labels, 6), 311);
  SetNodeString(f, 0x82270E50, movie, ChildOf(f, 0x82270E40, labels, 7), 110);
  SetNodeString(f, 0x82270E6C, movie, ChildOf(f, 0x82270E5C, labels, 8), 313);
  SetNodeString(f, 0x82270E88, movie, ChildOf(f, 0x82270E78, labels, 9), 115);
  Sub8226C500(f.sp, r13, machine, Cursor7());
  Sub8226BBB8(f.sp, r13, machine);
  Sub8226BCB8(f.sp, r13, 1, 1);
  Sub8226EEC8(f.sp, r13, 0, 0);
  Sub82270A20(f.sp, r13);
  PlaceCursor(f, movie, machine, 0x82270EDC, 0x82270EEC);
  f.Call3(game::UiMovie::FinishNamed, 0x82270F18, {movie, 248});
  return PlayName(f, 0x82270F34, movie, 249);
}

// sub_82270F40: draws the search settings page (probably): the buttons
// (sub_82270BF8), node 8 / 1's labels 308, 110 and 115 (children 5 to 7,
// 8 and 9 cleared), the help line (sub_8226C618), the session panel, the
// player card (sub_8226BCB8 not local, shown), sub_8226EEC8(1, 1), the match
// icon, the cursor, and tracks 248 finished and 249 played.
uint64_t Sub82270F40(uint32_t sp, uint64_t r13, uint32_t machine) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub82270F40");
  const Frame f(sp, r13, 128);
  const uint32_t movie = f.FindMovie(0x82270F68, kMovie39);
  Sub82270BF8(f.sp, r13);
  const uint32_t labels = uint32_t(f.Call3(game::UiMovie::FindNode, 0x82270F88, {movie, 8, 1}));
  SetNodeString(f, 0x82270FA4, movie, ChildOf(f, 0x82270F94, labels, 5), 308);
  SetNodeString(f, 0x82270FC0, movie, ChildOf(f, 0x82270FB0, labels, 6), 110);
  SetNodeString(f, 0x82270FDC, movie, ChildOf(f, 0x82270FCC, labels, 7), 115);
  f.Call3(game::UiMovie::ClearNodeText, 0x82270FF4, {movie, ChildOf(f, 0x82270FE8, labels, 8)});
  f.Call3(game::UiMovie::ClearNodeText, 0x8227100C, {movie, ChildOf(f, 0x82271000, labels, 9)});
  Sub8226C618(f.sp, r13, Cursor7());
  Sub8226BBB8(f.sp, r13, machine);
  Sub8226BCB8(f.sp, r13, 0, 1);
  Sub8226EEC8(f.sp, r13, 1, 1);
  Sub82270A20(f.sp, r13);
  PlaceCursor(f, movie, machine, 0x82271060, 0x82271070);
  f.Call3(game::UiMovie::FinishNamed, 0x8227109C, {movie, 248});
  return PlayName(f, 0x822710B8, movie, 249);
}

namespace {

// Both fades done (their counts 0).
bool FadesDone() { return (G::fade_count0() | G::fade_count1()) == 0; }

// A session result's host gamertag (sub_8225FB88 writes it at frame +112),
// copied to frame +96 (16 bytes) and set as the node's text.
uint64_t SetHostName(const Frame& f, uint32_t movie, uint32_t node_of, uint32_t result,
                     uint32_t lr_name, uint32_t lr_copy, uint32_t lr_child, uint32_t lr_set,
                     uint32_t child) {
  f.CallAt(0x8225FB88, lr_name, {f.sp + 112, result});
  f.Call3(game::memcpy_825A7410, lr_copy, {f.sp + 96, f.sp + 112, 16});
  return f.Call3(game::UiMovie::SetNodeCharText, lr_set,
                 {movie, ChildOf(f, lr_child, node_of, child), f.sp + 96});
}

}  // namespace

// sub_8226B780: a fade-out step (r4 the step's started word): once,
// ScreenFades::FadeOut; then the movie run; answers 1 when both fades are
// done.
uint64_t Sub8226B780(uint32_t sp, uint64_t r13, uint32_t started) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226B780");
  const Frame f(sp, r13, 112);
  const uint32_t movie = f.FindMovie(0x8226B7B0, kMovie39);
  if (Load(started) == 0) {
    f.Call3(game::ScreenFades::FadeOut, 0x8226B7DC, {G::fades_out(), 0, 0, 0, 0});
    Store(started, 1);
  }
  f.Call3(game::UiMovie::Run, 0x8226B7F0, {movie, 0});
  return FadesDone() ? 1 : 0;
}

// sub_8226B830: the session list's seven rows (movie 39's sub 7, nodes 8 to
// 14) from result `first` on: rows past the result count (the machine's
// +9704) hidden and their text cleared; the others shown with the host's car
// logo (sub_8225FD18) and gamertag.
uint64_t Sub8226B830(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t first) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226B830");
  const Frame f(sp, r13, 208);
  const uint32_t movie = f.FindMovie(0x8226B85C, kMovie39);
  uint64_t r3 = 0;
  for (uint32_t row = 0; row < 7; ++row) {
    const uint32_t result = first + row;
    const uint32_t name = 8 + row;
    const uint32_t node = uint32_t(f.Call3(game::UiMovie::FindNode, 0x8226B87C, {movie, 7, name}));
    if (int32_t(Load(machine + 9704)) <= int32_t(result)) {
      f.Call3(game::UiMovie::HideNode, 0x8226B89C, {movie, 7, name});
      r3 = f.Call3(game::UiMovie::ClearNodeText, 0x8226B8B4,
                   {movie, ChildOf(f, 0x8226B8A8, node, 0)});
      continue;
    }
    f.Call3(game::UiMovie::ShowNode, 0x8226B8BC, {movie, 7, name});
    const uint32_t logo_group = ChildOf(f, 0x8226B8C8, node, 1);
    const uint64_t car = f.CallAt(0x8225FD18, 0x8226B8D4, {result}).r3;
    const uint32_t logo = uint32_t(f.Call3(game::Leaderboard::CarLogo, 0x8226B8D8, {car}));
    const uint32_t logo_child = ChildOf(f, 0x8226B8E8, logo_group, 0);
    guest::StoreU32(schema::UiMovieNode(logo_child).texture_entry_address(), logo);
    r3 = SetHostName(f, movie, node, result, 0x8226B8FC, 0x8226B90C, 0x8226B918, 0x8226B928, 0);
  }
  return r3;
}

// sub_8226B940: the picked session's details (movie 39's sub 7, node 4):
// the host's gamertag (child 3), car logo (node 0), the numbers
// sub_8225FE30 (at most 9,999,999), sub_8225FE30 / sub_8225FF00 and string
// 325 with sub_8225FE98 and sub_8225FF00 (at most 9,999) in children 7 to 9
// (shown when [0x82816110] is 0), and texts 17 (sub_822707C8's label for
// sub_8225FD78) and 18 (the number sub_822601B0(sub_8225FDD0) + 1).
uint64_t Sub8226B940(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t result) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226B940");
  (void)machine;
  const Frame f(sp, r13, 224);
  const uint32_t movie = f.FindMovie(0x8226B96C, kMovie39);
  const uint32_t panel = uint32_t(f.Call3(game::UiMovie::FindNode, 0x8226B980, {movie, 7, 4}));
  SetHostName(f, movie, panel, result, 0x8226B990, 0x8226B9A0, 0x8226B9AC, 0x8226B9BC, 3);
  const uint32_t logo_node = uint32_t(f.Call3(game::UiMovie::FindNode, 0x8226B9CC, {movie, 7, 0}));
  const uint64_t car = f.CallAt(0x8225FD18, 0x8226B9D8, {result}).r3;
  const uint32_t logo = uint32_t(f.Call3(game::Leaderboard::CarLogo, 0x8226B9DC, {car}));
  const uint32_t logo_child = ChildOf(f, 0x8226B9EC, logo_node, 0);
  guest::StoreU32(schema::UiMovieNode(logo_child).texture_entry_address(), logo);
  const uint32_t points = uint32_t(f.CallAt(0x8225FE30, 0x8226B9FC, {result}).r3);
  const uint32_t races = uint32_t(f.CallAt(0x8225FF00, 0x8226BA08, {result}).r3);
  const uint32_t shown_points = points > 9999999 ? 9999999 : points;
  const uint32_t average = races != 0 ? points / races : 0;
  uint64_t wins = f.CallAt(0x8225FE98, 0x8226BA48, {result}).r3;
  if (int32_t(wins) > 9999) {
    wins = 9999;
  } else {
    wins = f.CallAt(0x8225FE98, 0x8226BA60, {result}).r3;
  }
  const uint32_t shown_races = races > 9999 ? 9999 : races;
  f.Call3(game::UiMovie::SetNodeText, 0x8226BA94,
          {movie, ChildOf(f, 0x8226BA80, panel, 7), 8, shown_points, 0, 0, 0, 0});
  f.Call3(game::UiMovie::SetNodeText, 0x8226BAB4,
          {movie, ChildOf(f, 0x8226BAA0, panel, 8), 8, average, 0, 0, 0, 0});
  f.Call3(game::UiMovie::SetNodeText, 0x8226BAD8,
          {movie, ChildOf(f, 0x8226BAC0, panel, 9), 325, wins, shown_races, 0, 0, 0});
  const bool visible = Load(0x82816110) == 0;  // screen 6's page 0 item
  static constexpr uint32_t kShownLrs[3] = {0x8226BAF4, 0x8226BB0C, 0x8226BB20};
  static constexpr uint32_t kHiddenLrs[3] = {0x8226BB2C, 0x8226BB40, 0x8226BB54};
  for (uint32_t i = 0; i < 3; ++i) {
    const uint32_t node = ChildOf(f, visible ? kShownLrs[i] : kHiddenLrs[i], panel, 7 + i);
    guest::StoreU32(schema::UiMovieNode(node).visible_address(), visible ? 1 : 0);
  }
  const uint64_t setting = f.CallAt(0x8225FD78, 0x8226BB60, {result}).r3;
  const uint32_t label = Sub822707C8(f.sp, uint32_t(setting), 1);
  f.Call3(game::UiMovie::SetText, 0x8226BB84, {movie, 7, 17, label, 0, 0, 0, 0});
  const uint64_t mode = f.CallAt(0x8225FDD0, 0x8226BB8C, {result}).r3;
  const uint64_t number = f.CallAt(0x822601B0, 0x8226BB90, {mode}).r3;
  return f.Call3(game::UiMovie::SetText, 0x8226BBAC,
                 {movie, 7, 18, 8, uint64_t(int64_t(number) + 1), 0, 0, 0});
}

namespace {

// sub_8226AFD8 and sub_8226B1A8's shared body: their page drawn (`draw`),
// tracks 0 and 255 played and looped and `track` played, the fade in, the
// machine's +9724 cleared; then the movie run (+9724 set when it ended).
// Answers 1 once both fades are done and the run ended. `lr` moves the
// call sites' return addresses (sub_8226AFD8's) to the copy's.
uint64_t OpenPage(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started,
                  uint64_t (*draw)(uint32_t, uint64_t, uint32_t), uint32_t track, uint32_t lr) {
  const Frame f(sp, r13, 128);
  const uint32_t movie = f.FindMovie(0x8226B004 + lr, kMovie39);
  if (Load(started) == 0) {
    game::UiMovie::ResetNodeFields(f.sp, r13, movie, kMinus1, 9);
    draw(f.sp, r13, machine);
    PlayName(f, 0x8226B04C + lr, movie, 0);
    f.Call3(game::UiMovie::LoopNamed, 0x8226B058 + lr, {movie, 0});
    PlayName(f, 0x8226B074 + lr, movie, 255);
    f.Call3(game::UiMovie::LoopNamed, 0x8226B080 + lr, {movie, 255});
    PlayName(f, 0x8226B09C + lr, movie, track);
    f.Call3(game::ScreenFades::FadeIn, 0x8226B0B8 + lr, {G::fades_passes(), 0, 0, 0, 0});
    Store(machine + 9724, 0);
    Store(started, 1);
  }
  if (int32_t(f.Call3(game::UiMovie::Run, 0x8226B0D0 + lr, {movie, 0})) == 0) {
    Store(machine + 9724, 1);
  }
  if (!FadesDone()) {
    return 0;
  }
  return Load(machine + 9724) != 0 ? 1 : 0;
}

// The labels' colors (movie 39's sub 8, node 1, children 5 to 9). The call
// sites' return addresses: Child's at `lr`, SetRgb's 24 bytes on, the next
// 36 bytes on.
void ColorLabels(const Frame& f, uint32_t movie, uint32_t labels, uint32_t red, uint32_t green,
                 uint32_t blue, uint32_t lr) {
  for (uint32_t child = 5; child <= 9; ++child) {
    const uint32_t node = ChildOf(f, lr, labels, child);
    f.Call3(game::UiNode::SetRgb, lr + 24, {movie, node, red, green, blue});
    lr += 36;
  }
}

}  // namespace

// sub_8226AFD8: the host settings page's open step (probably; r4 the step's
// started word): OpenPage with sub_82270DC0 and track 264.
uint64_t Sub8226AFD8(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226AFD8");
  return OpenPage(sp, r13, machine, started, &Sub82270DC0, 264, 0);
}

// sub_8226B1A8: the search settings page's open step (probably): OpenPage
// with sub_82270F40 and track 259.
uint64_t Sub8226B1A8(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226B1A8");
  return OpenPage(sp, r13, machine, started, &Sub82270F40, 259, 0x1D0);
}

// sub_8226B120: a step that draws the search settings page (sub_82270F40)
// and plays track 258 once; answers whether the movie's run ended.
uint64_t Sub8226B120(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226B120");
  const Frame f(sp, r13, 128);
  const uint32_t movie = f.FindMovie(0x8226B14C, kMovie39);
  if (Load(started) == 0) {
    Sub82270F40(f.sp, r13, machine);
    PlayName(f, 0x8226B180, movie, 258);
    Store(started, 1);
  }
  return int32_t(f.Call3(game::UiMovie::Run, 0x8226B194, {movie, 0})) == 0 ? 1 : 0;
}

// sub_8226B2F0: the settings pages' cursor step (r4 the step's started
// word): once, the row tracks (+9672 to +9672 + 3, +9676, +9680) finished,
// the cursor placed, with screen 6's page 1 item 2 the labels 5 (when +9716
// is 0) and 8 (when +9708 is 1 or [0x826C6E14] is 0) grayed (179), and the
// cursor's row track (+9672 + the cursor) played and looped unless +9716 is
// 0 on row 0 of that page. Then the movie run; answers 1.
uint64_t Sub8226B2F0(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226B2F0");
  const Frame f(sp, r13, 144);
  const uint32_t movie = f.FindMovie(0x8226B31C, kMovie39);
  constexpr uint32_t kPageItem = 0x82816114;  // screen 6's page 1 item
  if (Load(started) == 0) {
    for (uint32_t i = 0; i < 4; ++i) {
      f.Call3(game::UiMovie::FinishNamed, 0x8226B340, {movie, Load(machine + 9672) + i});
    }
    f.Call3(game::UiMovie::FinishNamed, 0x8226B358, {movie, Load(machine + 9676)});
    f.Call3(game::UiMovie::FinishNamed, 0x8226B364, {movie, Load(machine + 9680)});
    PlaceCursor(f, movie, machine, 0x8226B374, 0x8226B388);
    if (Load(machine + 9716) == 0 && int32_t(Load(kPageItem)) == 2) {
      const uint32_t labels =
          uint32_t(f.Call3(game::UiMovie::FindNode, 0x8226B3D0, {movie, 8, 1}));
      f.Call3(game::UiNode::SetRgb, 0x8226B3F0,
              {movie, ChildOf(f, 0x8226B3D8, labels, 5), 179, 179, 179});
    }
    if ((int32_t(Load(machine + 9708)) == 1 || Load(0x826C6E14) == 0) &&
        int32_t(Load(kPageItem)) == 2) {
      const uint32_t labels =
          uint32_t(f.Call3(game::UiMovie::FindNode, 0x8226B428, {movie, 8, 1}));
      f.Call3(game::UiNode::SetRgb, 0x8226B448,
              {movie, ChildOf(f, 0x8226B430, labels, 8), 179, 179, 179});
    }
    const bool locked_row = Load(machine + 9716) == 0 && Cursor7() == 0 &&
                            int32_t(Load(kPageItem)) == 2;
    if (!locked_row) {
      PlayName(f, 0x8226B494, movie, Load(machine + 9672) + Cursor7());
      f.Call3(game::UiMovie::LoopNamed, 0x8226B4AC, {movie, Load(machine + 9672) + Cursor7()});
    }
    Store(started, 1);
  }
  f.Call3(game::UiMovie::Run, 0x8226B4C0, {movie, 0});
  return 1;
}

// sub_8226B4D0: a step graying the labels (179): once, track 210 finished,
// children 5 to 9 grayed, track 248 played and looped; then the movie run;
// answers 1.
uint64_t Sub8226B4D0(uint32_t sp, uint64_t r13, uint32_t started) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226B4D0");
  const Frame f(sp, r13, 128);
  const uint32_t movie = f.FindMovie(0x8226B4F8, kMovie39);
  if (Load(started) == 0) {
    f.Call3(game::UiMovie::FinishNamed, 0x8226B514, {movie, 210});
    const uint32_t labels = uint32_t(f.Call3(game::UiMovie::FindNode, 0x8226B524, {movie, 8, 1}));
    ColorLabels(f, movie, labels, 179, 179, 179, 0x8226B530);
    PlayName(f, 0x8226B5F4, movie, 248);
    f.Call3(game::UiMovie::LoopNamed, 0x8226B600, {movie, 248});
    Store(started, 1);
  }
  f.Call3(game::UiMovie::Run, 0x8226B614, {movie, 0});
  return 1;
}

// sub_8226B620: the step coloring the labels back (205, 235, 67): once,
// track 248 finished, children 5 to 9 colored, tracks 249 and 210 played;
// then the movie run; answers 1.
uint64_t Sub8226B620(uint32_t sp, uint64_t r13, uint32_t started) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226B620");
  const Frame f(sp, r13, 128);
  const uint32_t movie = f.FindMovie(0x8226B648, kMovie39);
  if (Load(started) == 0) {
    f.Call3(game::UiMovie::FinishNamed, 0x8226B664, {movie, 248});
    const uint32_t labels = uint32_t(f.Call3(game::UiMovie::FindNode, 0x8226B674, {movie, 8, 1}));
    ColorLabels(f, movie, labels, 205, 235, 67, 0x8226B680);
    PlayName(f, 0x8226B744, movie, 249);
    PlayName(f, 0x8226B760, movie, 210);
    Store(started, 1);
  }
  f.Call3(game::UiMovie::Run, 0x8226B774, {movie, 0});
  return 1;
}

// sub_8226DAD8: the list's cursor step with the row tracks (r4 the step's
// started word): once, sub_82270848(machine, 1), the cursor's row track
// (+9672 + the cursor) played and looped, the cursor placed on the last row
// or moved (sub_822708C0 locked), and the help line (sub_8226C798 not ready
// on screen 6's page 1 item 2, else sub_8226C6E0). Then the movie run;
// answers 1.
uint64_t Sub8226DAD8(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226DAD8");
  const Frame f(sp, r13, 144);
  const uint32_t movie = f.FindMovie(0x8226DB04, kMovie39);
  if (Load(started) == 0) {
    Sub82270848(f.sp, r13, machine, 1);
    PlayName(f, 0x8226DB4C, movie, Cursor7() + Load(machine + 9672));
    f.Call3(game::UiMovie::LoopNamed, 0x8226DB64, {movie, Cursor7() + Load(machine + 9672)});
    if (Load(machine + 9656) - 1 == Cursor7()) {
      PlaceCursor(f, movie, machine, 0x8226DB8C, 0x8226DB9C);
    } else {
      Sub822708C0(f.sp, r13, machine, 1);
    }
    const uint32_t item = Load(0x82816114);  // screen 6's page 1 item
    const uint32_t cursor = Cursor7();
    if (int32_t(item) == 2) {
      Sub8226C798(f.sp, r13, machine, cursor, 0);
    } else {
      Sub8226C6E0(f.sp, r13, machine, cursor);
    }
    Store(started, 1);
  }
  f.Call3(game::UiMovie::Run, 0x8226DC08, {movie, 0});
  return 1;
}

// sub_8226DC18: the search settings' cursor step (probably): unless r4's
// word is set (the original never sets it), sub_82270848(machine, 0), the
// row tracks (+9672 to +9672 + the rows) finished, the cursor's row track
// played (on row 2 track +9672 + +9700 + 2) and +9672 (+ +9700 on row 2) +
// the cursor looped, the cursor placed or moved (sub_822708C0 unlocked), and
// the help line (sub_8226C798 ready). Then the movie run; answers 1.
uint64_t Sub8226DC18(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226DC18");
  const Frame f(sp, r13, 128);
  const uint32_t movie = f.FindMovie(0x8226DC44, kMovie39);
  if (Load(started) == 0) {
    Sub82270848(f.sp, r13, machine, 0);
    if (Load(machine + 9656) + 1 != 0) {
      uint32_t i = 0;
      do {
        f.Call3(game::UiMovie::FinishNamed, 0x8226DC80, {movie, Load(machine + 9672) + i});
        ++i;
      } while (i < Load(machine + 9656) + 1);
    }
    uint32_t loop = 0;
    if (int32_t(Cursor7()) == 2) {
      PlayName(f, 0x8226DCD0, movie, Load(machine + 9672) + Load(machine + 9700) + 2);
      loop = Load(machine + 9672) + Load(machine + 9700) + Cursor7();
    } else {
      PlayName(f, 0x8226DCF4, movie, Load(machine + 9672) + Cursor7());
      loop = Load(machine + 9672) + Cursor7();
    }
    f.Call3(game::UiMovie::LoopNamed, 0x8226DD0C, {movie, loop});
    if (Load(machine + 9656) - 1 == Cursor7()) {
      PlaceCursor(f, movie, machine, 0x8226DD34, 0x8226DD44);
    } else {
      Sub822708C0(f.sp, r13, machine, 0);
    }
    Sub8226C798(f.sp, r13, machine, Cursor7(), 1);
  }
  f.Call3(game::UiMovie::Run, 0x8226DD90, {movie, 0});
  return 1;
}

// sub_8226E3C0: the host settings' first row restored (probably; r4 the
// step's started word): once, on row 0 the help line (sub_8226C500 row 0),
// label 5 colored back (205, 235, 67), on row 0 its track (+9672) played
// and looped, track 248 played and looped. Then the movie run; answers 1.
uint64_t Sub8226E3C0(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226E3C0");
  const Frame f(sp, r13, 128);
  const uint32_t movie = f.FindMovie(0x8226E3EC, kMovie39);
  if (Load(started) == 0) {
    if (Cursor7() == 0) {
      Sub8226C500(f.sp, r13, machine, 0);
    }
    const uint32_t labels = uint32_t(f.Call3(game::UiMovie::FindNode, 0x8226E42C, {movie, 8, 1}));
    f.Call3(game::UiNode::SetRgb, 0x8226E44C,
            {movie, ChildOf(f, 0x8226E434, labels, 5), 205, 235, 67});
    if (Cursor7() == 0) {
      PlayName(f, 0x8226E478, movie, Load(machine + 9672));
      f.Call3(game::UiMovie::LoopNamed, 0x8226E490, {movie, Load(machine + 9672) + Cursor7()});
    }
    PlayName(f, 0x8226E4AC, movie, 248);
    f.Call3(game::UiMovie::LoopNamed, 0x8226E4B8, {movie, 248});
    Store(started, 1);
  }
  f.Call3(game::UiMovie::Run, 0x8226E4CC, {movie, 0});
  return 1;
}

// sub_8226E4D8: the host settings' first row grayed (probably): once, on
// row 0 the help line (sub_8226C500 row 0) and its track (+9672) finished,
// tracks 234 and 235 (with r5 and r6 1) played and finished; track 248
// finished, label 5 grayed (179), track 249 played. Answers whether the
// movie's run ended.
uint64_t Sub8226E4D8(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226E4D8");
  const Frame f(sp, r13, 128);
  const uint32_t movie = f.FindMovie(0x8226E504, kMovie39);
  if (Load(started) == 0) {
    if (Cursor7() == 0) {
      Sub8226C500(f.sp, r13, machine, 0);
    }
    if (Cursor7() == 0) {
      f.Call3(game::UiMovie::FinishNamed, 0x8226E550, {movie, Load(machine + 9672)});
      PlayName(f, 0x8226E56C, movie, 234);
      f.Call3(game::UiMovie::FinishNamed, 0x8226E578, {movie, 234});
      f.Call3(game::UiMovie::PlayNamed, 0x8226E594, {movie, 235, 1, 1, 0, 0});
      f.Call3(game::UiMovie::FinishNamed, 0x8226E5A0, {movie, 235});
    }
    f.Call3(game::UiMovie::FinishNamed, 0x8226E5AC, {movie, 248});
    const uint32_t labels = uint32_t(f.Call3(game::UiMovie::FindNode, 0x8226E5BC, {movie, 8, 1}));
    f.Call3(game::UiNode::SetRgb, 0x8226E5DC,
            {movie, ChildOf(f, 0x8226E5C4, labels, 5), 179, 179, 179});
    PlayName(f, 0x8226E5F8, movie, 249);
    Store(started, 1);
  }
  return int32_t(f.Call3(game::UiMovie::Run, 0x8226E60C, {movie, 0})) == 0 ? 1 : 0;
}

// sub_82270118: the host settings' row 3 grayed (probably; r4 the step's
// started word): once, on row 3 the help line (sub_8226C500 row 3), the
// other player card cleared (sub_8226EEC8(0, 1)), track +9672 + 3 finished
// when active, label 8 grayed (179). Then the movie run; answers 1.
uint64_t Sub82270118(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub82270118");
  const Frame f(sp, r13, 128);
  const uint32_t movie = f.FindMovie(0x82270144, kMovie39);
  if (Load(started) == 0) {
    if (int32_t(Cursor7()) == 3) {
      Sub8226C500(f.sp, r13, machine, 3);
    }
    Sub8226EEC8(f.sp, r13, 0, 1);
    if (int32_t(f.Call3(game::UiMovie::IsNamedActive, 0x82270194,
                        {movie, Load(machine + 9672) + 3})) == 1) {
      f.Call3(game::UiMovie::FinishNamed, 0x822701AC, {movie, Load(machine + 9672) + 3});
    }
    const uint32_t labels = uint32_t(f.Call3(game::UiMovie::FindNode, 0x822701BC, {movie, 8, 1}));
    f.Call3(game::UiNode::SetRgb, 0x822701DC,
            {movie, ChildOf(f, 0x822701C4, labels, 8), 179, 179, 179});
    Store(started, 1);
  }
  f.Call3(game::UiMovie::Run, 0x822701F0, {movie, 0});
  return 1;
}

// sub_82270200: the host settings' row 3 restored (probably): once, on row
// 3 the help line (sub_8226C500 row 3), label 8 colored back (205, 235,
// 67), sub_8226EEC8(0, 0). Then the movie run; answers 1.
uint64_t Sub82270200(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub82270200");
  const Frame f(sp, r13, 128);
  const uint32_t movie = f.FindMovie(0x8227022C, kMovie39);
  if (Load(started) == 0) {
    if (int32_t(Cursor7()) == 3) {
      Sub8226C500(f.sp, r13, machine, 3);
    }
    const uint32_t labels = uint32_t(f.Call3(game::UiMovie::FindNode, 0x8227026C, {movie, 8, 1}));
    f.Call3(game::UiNode::SetRgb, 0x8227028C,
            {movie, ChildOf(f, 0x82270274, labels, 8), 205, 235, 67});
    Sub8226EEC8(f.sp, r13, 0, 0);
    Store(started, 1);
  }
  f.Call3(game::UiMovie::Run, 0x822702B0, {movie, 0});
  return 1;
}

namespace {

constexpr uint32_t kPostMessage7 = 0x822606E8;  // posts a message (r3) to the mode (the swarm's)

// The page object's step set as the screens do: the page kept as the page
// before unless it's `next`, then `step`, `queued`, `next` and page -1.
void SetStep7(uint32_t step, uint32_t queued, uint32_t next) {
  const schema::PageObject pages = G::screen7_pages();
  const uint32_t page = pages.page_bits();
  if (int32_t(page) != int32_t(next)) {
    pages.set_previous_page_bits(page);
  }
  pages.set_step_bits(step);
  pages.set_queued_step_bits(queued);
  pages.set_next_page_bits(next);
  pages.set_page_bits(0xFFFFFFFFu);
}

// Screen 7's menu reset to items 0 to `last` (wrapping).
void ResetMenu7(uint32_t last) {
  const schema::FrontEndMenu menu = G::screen7_menu();
  menu.set_first_item_bits(0);
  menu.set_last_item_bits(last);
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
}

// The menu's cursor moved to `row` (the previous item the cursor).
void SetCursor7(uint32_t row) {
  const schema::FrontEndMenu menu = G::screen7_menu();
  menu.set_previous_bits(menu.cursor_bits());
  menu.set_cursor_bits(row);
}

// The machine's row layout: the row count (+9656), the cursor node
// (+9660, +9664, child +9668) and the row tracks (+9672, down +9676, up
// +9680).
void SetRows7(uint32_t machine, uint32_t rows, uint32_t node_a, uint32_t node_b,
              uint32_t child, uint32_t tracks, uint32_t down, uint32_t up) {
  Store(machine + 9664, node_b);
  Store(machine + 9668, child);
  Store(machine + 9656, rows);
  Store(machine + 9660, node_a);
  Store(machine + 9672, tracks);
  Store(machine + 9676, down);
  Store(machine + 9680, up);
}

}  // namespace

// sub_8226CB40: Type12Screen7's (4, 1) handler, its set-up (InitBase): the
// machine's words cleared (+9640 to +9728; +9644, +9652, +9724 1),
// sub_82269898; then by where the screen comes from: from the mode select
// ([0x8281611C] 1) the garage car reset (screen 1's data +832) and the host
// settings' layout (3 rows, step 16 to page 5) with messages 1 and 6 posted;
// with a session (state 0x1000 to 0x100C) the layout of 5 rows (peer mode,
// step 14 to page 4, the cursor 2 when +9720 is 1) or of 3 rows (no peer
// mode: the sound manager's cue stopped and sound 3 played, step 16 to page
// 5, the cursor 1 when +9720 is 1), posting 1 and 6 first when +9708 is 1 or
// there's no peer mode; otherwise by screen 6's page 1 item: 1 the 4-row
// search settings (step 0 to page 0, the cursor 1 with [0x82816110] set,
// +9684 0, +9688 6, +9692 3), 2 the 4-row host settings (step 25 to page 1,
// +9688 6, +9692 1, +9696 0). +9720 cleared.
uint64_t Sub8226CB40(uint32_t sp, uint64_t r13, uint32_t machine) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226CB40");
  const Frame f(sp, r13, 144);
  for (const uint32_t offset : {9640u, 9648u, 9700u, 9704u, 9712u, 9716u}) {
    Store(machine + offset, 0);
  }
  Store(machine + 9644, 1);
  Store(machine + 9652, 1);
  Store(machine + 9724, 1);
  Store(schema::NetMachine(machine).back_address(), 0);
  Store(schema::NetMachine(machine).race_address(), 0);
  Store(schema::NetMachine(machine).interrupted_address(), 0);
  Store(machine + 9728, 0);
  for (uint32_t offset = 9656; offset <= 9696; offset += 4) {
    Store(machine + offset, 0);
  }
  Store(machine + 9708, 0);
  uint64_t r3 = f.CallAt(0x82269898, 0x8226CBC0, {}).r3;
  auto post = [&](uint64_t message, uint32_t lr) {
    f.CallAt(kPostMessage7, lr, {message});
    r3 = message;  // sub_822606E8 is void: the original's r3 stays the message
  };
  if (int32_t(G::network_state()) == 1) {
    const uint32_t car = G::screen1_data().address + 832;
    f.Call3(game::GarageCar::Reset, 0x8226CBE4, {car});
    f.Call3(game::Car::SetModelAndClass, 0x8226CBF0, {car, 0});
    SetRows7(machine, 3, 8, 1, 0, 210, 221, 220);
    SetStep7(16, 17, 5);
    ResetMenu7(2);
    post(1, 0x8226CCA4);
    post(6, 0x8226CCAC);
    G::set_network_state(0);
    Store(0x82816114, 0);  // screen 6's page 1 item
  } else if (G::session_state() - 0x1000 <= 12) {
    constexpr uint32_t kPeerMode = 0x826C7824;  // net_peer_mode
    uint32_t mode = 0;
    if (int32_t(Load(machine + 9708)) == 1 || (mode = Load(kPeerMode)) == 0) {
      post(1, 0x8226CCFC);
      post(6, 0x8226CD04);
      mode = Load(kPeerMode);
    }
    if (int32_t(mode) == 1) {
      SetRows7(machine, 5, 8, 1, 0, 210, 221, 220);
      SetStep7(14, 17, 4);
      ResetMenu7(4);
      SetCursor7(int32_t(Load(machine + 9720)) == 1 ? 2 : 0);
    } else {
      Store(f.sp + 80, 1);
      Store(f.sp + 84, 1);
      const uint32_t manager = G::sound_manager().address;
      const uint32_t stop_cue =
          Load(schema::AudioManagerVtable(lifted::VtableWord(manager)).stop_cue_address());
      f.CallAt(stop_cue, 0x8226CE04, {manager, f.sp + 84, f.sp + 80});
      Store(f.sp + 92, 1);
      Store(f.sp + 88, 3);
      r3 = f.Call3(game::Sound::Play, 0x8226CE1C, {f.sp + 92, f.sp + 88});
      SetRows7(machine, 3, 8, 1, 0, 210, 221, 220);
      SetStep7(16, 17, 5);
      ResetMenu7(2);
      SetCursor7(int32_t(Load(machine + 9720)) == 1 ? 1 : 0);
    }
  } else {
    const uint32_t item = Load(0x82816114);  // screen 6's page 1 item
    if (int32_t(item) == 1) {
      SetRows7(machine, 4, 4, 0, 0, 59, 18, 17);
      SetStep7(0, 1, 0);
      ResetMenu7(3);
      SetCursor7(Load(0x82816110) != 0 ? 1 : 0);  // screen 6's page 0 item
      Store(machine + 9684, 0);
      Store(machine + 9692, 3);
      Store(machine + 9688, 6);
    } else if (int32_t(item) == 2) {
      SetRows7(machine, 4, 5, 0, 0, 118, 77, 76);
      SetStep7(25, 1, 1);
      ResetMenu7(3);
      Store(machine + 9688, 6);
      Store(machine + 9692, 1);
      Store(machine + 9696, 0);
    }
  }
  Store(machine + 9720, 0);
  return r3;
}

namespace {

// A float word from the image stored as a node's +16 word (its live scene
// word, as the original's stfs: the float through double and back).
void StoreNodeFloat(uint32_t node, uint32_t float_at) {
  lifted::ScalarFloatMode();
  const float value = float(double(guest::LoadFloat(float_at)));
  schema::UiMovie(node).set_live_scene_bits(std::bit_cast<uint32_t>(value));
}

}  // namespace

// sub_8226D7B0: opens the host settings' rules page (probably; r4 the
// step's started word): once, the movie's node fields reset (-1, 9), sub
// 4's nodes 1 and 2 placed at the float at 0x820118AC and node 0 at
// 0x820118A8 with node 2's child 4 shown when screen 6's page 0 item
// (0x82816110) is 0, else at 0x820118A4 / 0x820118A0 with it hidden; node
// 4 / 0's labels 318, 320 and 321 (children 5 to 7), sub 4 string 8 set to
// 314, the help line (sub_8226C6E0), rows 0 to 2's values (sub_8226C230
// from +9684, +9688, +9692), the match icon (sub_82270A20), the cursor,
// tracks 0 and 255 played and looped, 256 played, the passes fade in. Then
// the movie run; answers whether both fades are done.
uint64_t Sub8226D7B0(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226D7B0");
  const Frame f(sp, r13, 144);
  const uint32_t movie = f.FindMovie(0x8226D7E0, kMovie39);
  if (Load(started) == 0) {
    game::UiMovie::ResetNodeFields(f.sp, r13, movie, kMinus1, 9);
    if (Load(0x82816110) == 0) {  // screen 6's page 0 item
      StoreNodeFloat(uint32_t(f.Call3(game::UiMovie::FindNode, 0x8226D824, {movie, 4, 1})),
                     0x820118AC);
      StoreNodeFloat(uint32_t(f.Call3(game::UiMovie::FindNode, 0x8226D844, {movie, 4, 2})),
                     0x820118AC);
      StoreNodeFloat(uint32_t(f.Call3(game::UiMovie::FindNode, 0x8226D85C, {movie, 4, 0})),
                     0x820118A8);
      const uint32_t node = uint32_t(f.Call3(game::UiMovie::FindNode, 0x8226D87C, {movie, 4, 2}));
      guest::StoreU32(schema::UiMovieNode(ChildOf(f, 0x8226D884, node, 4)).visible_address(), 1);
    } else {
      StoreNodeFloat(uint32_t(f.Call3(game::UiMovie::FindNode, 0x8226D890, {movie, 4, 1})),
                     0x820118A4);
      StoreNodeFloat(uint32_t(f.Call3(game::UiMovie::FindNode, 0x8226D8B0, {movie, 4, 2})),
                     0x820118A4);
      StoreNodeFloat(uint32_t(f.Call3(game::UiMovie::FindNode, 0x8226D8C8, {movie, 4, 0})),
                     0x820118A0);
      const uint32_t node = uint32_t(f.Call3(game::UiMovie::FindNode, 0x8226D8E8, {movie, 4, 2}));
      guest::StoreU32(schema::UiMovieNode(ChildOf(f, 0x8226D8F0, node, 4)).visible_address(), 0);
    }
    const uint32_t labels = uint32_t(f.Call3(game::UiMovie::FindNode, 0x8226D908, {movie, 4, 0}));
    SetNodeString(f, 0x8226D924, movie, ChildOf(f, 0x8226D914, labels, 5), 318);
    SetNodeString(f, 0x8226D940, movie, ChildOf(f, 0x8226D930, labels, 6), 320);
    SetNodeString(f, 0x8226D95C, movie, ChildOf(f, 0x8226D94C, labels, 7), 321);
    f.Call3(game::UiMovie::SetText, 0x8226D970, {movie, 4, 8, 314, 0, 0, 0, 0});
    Sub8226C6E0(f.sp, r13, machine, Cursor7());
    Sub8226C230(f.sp, r13, machine, 0, Load(machine + 9684), Load(machine + 9684));
    Sub8226C230(f.sp, r13, machine, 1, Load(machine + 9688), Load(machine + 9688));
    Sub8226C230(f.sp, r13, machine, 2, Load(machine + 9692), Load(machine + 9692));
    Sub82270A20(f.sp, r13);
    PlaceCursor(f, movie, machine, 0x8226D9D8, 0x8226D9E8);
    PlayName(f, 0x8226DA24, movie, 0);
    f.Call3(game::UiMovie::LoopNamed, 0x8226DA30, {movie, 0});
    PlayName(f, 0x8226DA4C, movie, 255);
    f.Call3(game::UiMovie::LoopNamed, 0x8226DA58, {movie, 255});
    PlayName(f, 0x8226DA74, movie, 256);
    f.Call3(game::ScreenFades::FadeIn, 0x8226DA90, {G::fades_passes(), 0, 0, 0, 0});
    Store(started, 1);
  }
  f.Call3(game::UiMovie::Run, 0x8226DAA0, {movie, 0});
  return FadesDone() ? 1 : 0;
}

// sub_8226E620: opens the search settings page (probably; r4 the step's
// started word): once, the movie's node fields reset (-1, 9), node 5 / 2's
// child 3 and node 5 / 0's child 7 shown when screen 6's page 0 item
// (0x82816110) is set, node 5 / 0's labels 320, 321 and 323 (children 5 to
// 7), sub 5 string 8 set to 4, the help line (sub_8226C798, not ready),
// rows 0 to 2's values (sub_8226C3B0 from +9688, +9692, +9696), the match
// icon, the cursor, tracks 0 and 255 played and looped, 261 played, the
// passes fade in. Then the movie run; answers whether both fades are done.
uint64_t Sub8226E620(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226E620");
  const Frame f(sp, r13, 144);
  const uint32_t movie = f.FindMovie(0x8226E64C, kMovie39);
  if (Load(started) == 0) {
    game::UiMovie::ResetNodeFields(f.sp, r13, movie, kMinus1, 9);
    const uint32_t shown = Load(0x82816110) != 0 ? 1 : 0;  // screen 6's page 0 item
    const uint32_t a = uint32_t(f.Call3(game::UiMovie::FindNode, 0x8226E694, {movie, 5, 2}));
    const uint32_t b = uint32_t(f.Call3(game::UiMovie::FindNode, 0x8226E6A8, {movie, 5, 0}));
    guest::StoreU32(schema::UiMovieNode(ChildOf(f, 0x8226E6B8, a, 3)).visible_address(), shown);
    guest::StoreU32(schema::UiMovieNode(ChildOf(f, 0x8226E6CC, b, 7)).visible_address(), shown);
    const uint32_t labels = uint32_t(f.Call3(game::UiMovie::FindNode, 0x8226E6E4, {movie, 5, 0}));
    SetNodeString(f, 0x8226E700, movie, ChildOf(f, 0x8226E6F0, labels, 5), 320);
    SetNodeString(f, 0x8226E71C, movie, ChildOf(f, 0x8226E70C, labels, 6), 321);
    SetNodeString(f, 0x8226E738, movie, ChildOf(f, 0x8226E728, labels, 7), 323);
    f.Call3(game::UiMovie::SetText, 0x8226E74C, {movie, 5, 8, 4, 0, 0, 0, 0});
    Sub8226C798(f.sp, r13, machine, Cursor7(), 0);
    Sub8226C3B0(f.sp, r13, machine, 0, Load(machine + 9688), Load(machine + 9688));
    Sub8226C3B0(f.sp, r13, machine, 1, Load(machine + 9692), Load(machine + 9692));
    Sub8226C3B0(f.sp, r13, machine, 2, Load(machine + 9696), Load(machine + 9696));
    Sub82270A20(f.sp, r13);
    PlaceCursor(f, movie, machine, 0x8226E7B8, 0x8226E7C8);
    PlayName(f, 0x8226E804, movie, 0);
    f.Call3(game::UiMovie::LoopNamed, 0x8226E810, {movie, 0});
    PlayName(f, 0x8226E82C, movie, 255);
    f.Call3(game::UiMovie::LoopNamed, 0x8226E838, {movie, 255});
    PlayName(f, 0x8226E854, movie, 261);
    f.Call3(game::ScreenFades::FadeIn, 0x8226E870, {G::fades_passes(), 0, 0, 0, 0});
    Store(started, 1);
  }
  f.Call3(game::UiMovie::Run, 0x8226E884, {movie, 0});
  return FadesDone() ? 1 : 0;
}

// sub_8226E8B8: shows the search settings' rows (probably; r4 the step's
// started word): once, node 6 / 0's labels 320, 321 and 322 (children 5 to
// 7), sub 6 strings 15 and 18 set to 4 and 5, node 1 / 1 hidden, rows 0 and
// 1's values (sub_8226C3B0 from +9688 and +9692), the help line
// (sub_8226C798, ready), the row tracks (+9672 to +9672 + the rows)
// finished, the cursor placed, track 263 played. Answers whether the
// movie's run ended.
uint64_t Sub8226E8B8(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226E8B8");
  const Frame f(sp, r13, 144);
  const uint32_t movie = f.FindMovie(0x8226E8E4, kMovie39);
  if (Load(started) == 0) {
    const uint32_t labels = uint32_t(f.Call3(game::UiMovie::FindNode, 0x8226E904, {movie, 6, 0}));
    SetNodeString(f, 0x8226E920, movie, ChildOf(f, 0x8226E910, labels, 5), 320);
    SetNodeString(f, 0x8226E93C, movie, ChildOf(f, 0x8226E92C, labels, 6), 321);
    SetNodeString(f, 0x8226E958, movie, ChildOf(f, 0x8226E948, labels, 7), 322);
    f.Call3(game::UiMovie::SetText, 0x8226E96C, {movie, 6, 15, 4, 0, 0, 0, 0});
    f.Call3(game::UiMovie::SetText, 0x8226E980, {movie, 6, 18, 5, 0, 0, 0, 0});
    f.Call3(game::UiMovie::HideNode, 0x8226E990, {movie, 1, 1});
    Sub8226C3B0(f.sp, r13, machine, 0, Load(machine + 9688), Load(machine + 9688));
    Sub8226C3B0(f.sp, r13, machine, 1, Load(machine + 9692), Load(machine + 9692));
    Sub8226C798(f.sp, r13, machine, Cursor7(), 1);
    if (Load(machine + 9656) + 1 != 0) {
      uint32_t i = 0;
      do {
        f.Call3(game::UiMovie::FinishNamed, 0x8226E9F0, {movie, Load(machine + 9672) + i});
        ++i;
      } while (i < Load(machine + 9656) + 1);
    }
    PlaceCursor(f, movie, machine, 0x8226EA14, 0x8226EA24);
    PlayName(f, 0x8226EA60, movie, 263);
    Store(started, 1);
  }
  return int32_t(f.Call3(game::UiMovie::Run, 0x8226EA74, {movie, 0})) == 0 ? 1 : 0;
}

// sub_8226EA88: back to the host settings' rows (probably; r4 the step's
// started word): once, the help line (sub_8226C500), the buttons
// (sub_82270BF8 when the machine's +9708 is 1, else sub_82270A80), the
// session panel (sub_8226BBB8), track 265 played. Answers whether the
// movie's run ended.
uint64_t Sub8226EA88(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226EA88");
  const Frame f(sp, r13, 128);
  const uint32_t movie = f.FindMovie(0x8226EAB4, kMovie39);
  if (Load(started) == 0) {
    Sub8226C500(f.sp, r13, machine, Cursor7());
    if (int32_t(Load(machine + 9708)) == 1) {
      Sub82270BF8(f.sp, r13);
    } else {
      Sub82270A80(f.sp, r13);
    }
    Sub8226BBB8(f.sp, r13, machine);
    PlayName(f, 0x8226EB18, movie, 265);
    Store(started, 1);
  }
  return int32_t(f.Call3(game::UiMovie::Run, 0x8226EB2C, {movie, 0})) == 0 ? 1 : 0;
}

// sub_8226DDA0: shows the search page's results list (probably; r4 the
// step's started word): once, node 7 / 4's labels 317, 318 and 319
// (children 10 to 12) set and colored (sub_8211A630, 1 when screen 6's page
// 0 item, 0x82816110, is 0, else 2), the buttons (sub_82270CC8), help line
// 948, the results' first row and its details (sub_8226B830 and
// sub_8226B940 from the cursor), node 7 / 2 shown when the results (+9704)
// are more than 7, else hidden, track 251 finished when active, track
// +9672 + 3 finished, track 257 played. Answers whether the movie's run
// ended.
uint64_t Sub8226DDA0(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226DDA0");
  const Frame f(sp, r13, 128);
  const uint32_t movie = f.FindMovie(0x8226DDCC, kMovie39);
  if (Load(started) == 0) {
    const uint32_t labels = uint32_t(f.Call3(game::UiMovie::FindNode, 0x8226DDEC, {movie, 7, 4}));
    SetNodeString(f, 0x8226DE08, movie, ChildOf(f, 0x8226DDF8, labels, 10), 317);
    SetNodeString(f, 0x8226DE24, movie, ChildOf(f, 0x8226DE14, labels, 11), 318);
    SetNodeString(f, 0x8226DE40, movie, ChildOf(f, 0x8226DE30, labels, 12), 319);
    uint32_t color = 0;
    uint32_t last = 0;
    if (Load(0x82816110) == 0) {  // screen 6's page 0 item
      f.Call3(lifted::entry::e8211A630, 0x8226DE6C,
              {movie, ChildOf(f, 0x8226DE5C, labels, 10), 1});
      f.Call3(lifted::entry::e8211A630, 0x8226DE88,
              {movie, ChildOf(f, 0x8226DE78, labels, 11), 1});
      last = ChildOf(f, 0x8226DE94, labels, 12);
      color = 1;
    } else {
      f.Call3(lifted::entry::e8211A630, 0x8226DEB0,
              {movie, ChildOf(f, 0x8226DEA0, labels, 10), 2});
      f.Call3(lifted::entry::e8211A630, 0x8226DECC,
              {movie, ChildOf(f, 0x8226DEBC, labels, 11), 2});
      last = ChildOf(f, 0x8226DED8, labels, 12);
      color = 2;
    }
    f.Call3(lifted::entry::e8211A630, 0x8226DEE8, {movie, last, color});
    Sub82270CC8(f.sp, r13);
    HelpLine(f, movie, 948, 0x8226DF04);
    Sub8226B830(f.sp, r13, machine, Cursor7());
    Sub8226B940(f.sp, r13, machine, Cursor7());
    if (int32_t(Load(machine + 9704)) > 7) {
      f.Call3(game::UiMovie::ShowNode, 0x8226DF84, {movie, 7, 2});
    } else {
      f.Call3(game::UiMovie::HideNode, 0x8226DF8C, {movie, 7, 2});
    }
    if (int32_t(f.Call3(game::UiMovie::IsNamedActive, 0x8226DF98, {movie, 251})) == 1) {
      f.Call3(game::UiMovie::FinishNamed, 0x8226DFAC, {movie, 251});
    }
    f.Call3(game::UiMovie::FinishNamed, 0x8226DFBC, {movie, Load(machine + 9672) + 3});
    PlayName(f, 0x8226DFD8, movie, 257);
    Store(started, 1);
  }
  return int32_t(f.Call3(game::UiMovie::Run, 0x8226DFEC, {movie, 0})) == 0 ? 1 : 0;
}

// sub_8226E000: the results list's cursor step (probably; r4 the step's
// started word): once, tracks 207 and 206 finished; with more than 7
// results (+9704) the list scrolled: the previous visible row's track (199
// + the menu's +52) finished, the rows from cursor - the menu's +48 drawn
// (sub_8226B830), the cursor's details (sub_8226B940), 199 + the visible
// row played and looped, and when the visible row didn't change, track 207
// (moved -1) or 206 (moved 1) played; else the previous row's track (199 +
// the menu's +4) finished, the rows from 0, the details, 199 + the cursor
// played and looped. Then the movie run; answers 1.
uint64_t Sub8226E000(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226E000");
  const Frame f(sp, r13, 128);
  const uint32_t movie = f.FindMovie(0x8226E02C, kMovie39);
  if (Load(started) == 0) {
    if (int32_t(Load(machine + 9704)) > 7) {
      f.Call3(game::UiMovie::FinishNamed, 0x8226E054, {movie, 207});
      f.Call3(game::UiMovie::FinishNamed, 0x8226E060, {movie, 206});
      f.Call3(game::UiMovie::FinishNamed, 0x8226E078,
              {movie, G::screen7_menu().previous_row_bits() + 199});
      Sub8226B830(f.sp, r13, machine,
                  G::screen7_menu().cursor_bits() - G::screen7_menu().visible_row_bits());
      Sub8226B940(f.sp, r13, machine, Cursor7());
      PlayName(f, 0x8226E0C4, movie, G::screen7_menu().visible_row_bits() + 199);
      f.Call3(game::UiMovie::LoopNamed, 0x8226E0D8,
              {movie, G::screen7_menu().visible_row_bits() + 199});
      const schema::FrontEndMenu menu = G::screen7_menu();
      if (menu.previous_row_bits() == menu.visible_row_bits()) {
        const int32_t moved = int32_t(menu.moved_bits());
        if (moved == -1) {
          PlayName(f, 0x8226E124, movie, 207);
        } else if (moved == 1) {
          PlayName(f, 0x8226E124, movie, 206);
        }
      }
    } else {
      f.Call3(game::UiMovie::FinishNamed, 0x8226E12C, {movie, 207});
      f.Call3(game::UiMovie::FinishNamed, 0x8226E138, {movie, 206});
      f.Call3(game::UiMovie::FinishNamed, 0x8226E150,
              {movie, G::screen7_menu().previous_bits() + 199});
      Sub8226B830(f.sp, r13, machine, 0);
      Sub8226B940(f.sp, r13, machine, Cursor7());
      PlayName(f, 0x8226E190, movie, Cursor7() + 199);
      f.Call3(game::UiMovie::LoopNamed, 0x8226E1A4, {movie, Cursor7() + 199});
    }
    Store(started, 1);
  }
  f.Call3(game::UiMovie::Run, 0x8226E1B8, {movie, 0});
  return 1;
}

// sub_8226E1C8: a settings page's cursor step (probably; r4 the step's
// started word): once, sub_82270848 with the row (none on the host page,
// screen 6's page 1 item 2, when the previous row is 3 with +9708 1 or
// [0x826C6E14] 0, or row 0 with +9716 0); on those rows (the cursor's)
// tracks 234 and 235 (with r5 and r6 1) played and finished, else the
// cursor's track (+9672 + the cursor) played and looped unless active; the
// cursor moved (sub_822708C0 unlocked) and the help line (sub_8226C500 on
// the host page, else sub_8226C618). Then the movie run; answers 1.
uint64_t Sub8226E1C8(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226E1C8");
  constexpr uint32_t kPageItem = 0x82816114;  // screen 6's page 1 item
  constexpr uint32_t kBoardWord = 0x826C6E14;  // the leaderboard read's word (screens_1.cpp)
  const Frame f(sp, r13, 144);
  const uint32_t movie = f.FindMovie(0x8226E1F4, kMovie39);
  if (Load(started) == 0) {
    uint32_t with_row = 1;
    if (int32_t(Load(kPageItem)) == 2) {
      const int32_t previous = int32_t(G::screen7_menu().previous_bits());
      if (previous == 3 && (int32_t(Load(machine + 9708)) == 1 || Load(kBoardWord) == 0)) {
        with_row = 0;
      } else if (previous == 0 && int32_t(Load(machine + 9716)) == 0) {
        with_row = 0;
      }
    }
    Sub82270848(f.sp, r13, machine, with_row);
    const int32_t item = int32_t(Load(kPageItem));
    const bool row3 = (int32_t(Load(machine + 9708)) == 1 || Load(kBoardWord) == 0) &&
                      int32_t(Cursor7()) == 3 && item == 2;
    if (row3 ||
        (int32_t(Load(machine + 9716)) == 0 && int32_t(Cursor7()) == 0 && item == 2)) {
      PlayName(f, 0x8226E2D8, movie, 234);
      f.Call3(game::UiMovie::FinishNamed, 0x8226E2E4, {movie, 234});
      f.Call3(game::UiMovie::PlayNamed, 0x8226E300, {movie, 235, 1, 1, 0, 0});
      f.Call3(game::UiMovie::FinishNamed, 0x8226E30C, {movie, 235});
    } else if (int32_t(f.Call3(game::UiMovie::IsNamedActive, 0x8226E324,
                       {movie, Cursor7() + Load(machine + 9672)})) == 0) {
      PlayName(f, 0x8226E354, movie, Cursor7() + Load(machine + 9672));
      f.Call3(game::UiMovie::LoopNamed, 0x8226E36C, {movie, Cursor7() + Load(machine + 9672)});
    }
    Sub822708C0(f.sp, r13, machine, 0);
    if (int32_t(Load(kPageItem)) == 2) {
      Sub8226C500(f.sp, r13, machine, Cursor7());
    } else {
      Sub8226C618(f.sp, r13, Cursor7());
    }
    Store(started, 1);
  }
  f.Call3(game::UiMovie::Run, 0x8226E3B0, {movie, 0});
  return 1;
}

namespace {

// The page object sent straight to `page` (the page kept as the page before
// unless it's `page`; no step queued).
void GoToPage7(uint32_t page) {
  const schema::PageObject pages = G::screen7_pages();
  const uint32_t current = pages.page_bits();
  if (int32_t(current) != int32_t(page)) {
    pages.set_previous_page_bits(current);
  }
  pages.set_step_bits(0xFFFFFFFFu);
  pages.set_page_bits(page);
  pages.set_queued_step_bits(0xFFFFFFFFu);
}

// Screen 7's menu reset for the results list (+9704 rows, not wrapping;
// scrolled 7 rows at a time with more than 7).
void ResetList7(uint32_t machine) {
  const uint32_t count = Load(machine + 9704);
  const schema::FrontEndMenu menu = G::screen7_menu();
  menu.set_first_item_bits(0);
  menu.set_wraps_bits(0);
  menu.set_cursor_bits(0);
  menu.set_previous_bits(0);
  menu.set_moved_bits(0);
  menu.set_last_item_bits(count - 1);
  menu.set_side_bits(0);
  menu.set_player_bits(0);
  menu.set_up_down_locked_bits(0);
  menu.set_left_right_steps_bits(0);
  if (int32_t(count) > 7) {
    menu.set_list_wrapped_bits(0);
    menu.set_first_row_bits(0);
    menu.set_rows_shown_bits(7);
  } else {
    menu.set_wrapped_bits(0);
    menu.set_visible_row_bits(0);
    menu.set_previous_row_bits(0);
    menu.set_shoulders_step_bits(0);
  }
}

// The sound manager's cue stopped (its vtable +52 with the words at
// `cue_at`, 1, and `flags_at`, `flags`), then Sound::Play with the words at
// `play_at` (1) and `sound_at` (`sound`). Answers Sound::Play's r3.
uint64_t StopCueAndPlay(const Frame& f, uint32_t cue_at, uint32_t flags_at, uint32_t flags,
                        uint32_t stop_lr, uint32_t play_at, uint32_t sound_at, uint32_t sound,
                        uint32_t play_lr) {
  Store(flags_at, flags);
  Store(cue_at, 1);
  const uint32_t manager = G::sound_manager().address;
  const uint32_t stop_cue =
      Load(schema::AudioManagerVtable(lifted::VtableWord(manager)).stop_cue_address());
  f.CallAt(stop_cue, stop_lr, {manager, cue_at, flags_at});
  Store(play_at, 1);
  Store(sound_at, sound);
  return f.Call3(game::Sound::Play, play_lr, {play_at, sound_at});
}

}  // namespace

// sub_8226D0A0: screen 7's back button (probably; r3 the machine): nothing
// while a step runs (+9624, +9632, +9628 or +9636 1) but, on page 3, +9644
// set and +9648 cleared. On the host's pages (+9652 1) by the page: 3 to
// page 13; 4 and 5 the cue stopped (its flags 3), sound 1, sub_82260800
// and step 28 to page 19; 8 the results list reset with step 9 (queued 10)
// to page 3, or with +9712 set page 3 at once with the rows from 0 (sub_8226B830,
// sub_8226B940), +9712 cleared; 9 the cue stopped, sound 3, the 5-row
// layout, step 13 to page 4 (+9708 cleared); 10 the same with 3 rows and
// step 15 to page 5; 14 step 28 to page 19; 15 page 0 at once, or with
// +9712 set the 4-row search layout and step 11 to page 0 (the cursor 1
// when screen 6's page 0 item is set), +9712 cleared; 16 page 1; 17 the
// search layout as 15's. On the others: 3 the results list reset with the
// cursor at the picked session (0x82816140) and +9640 its visible row; 4
// the buttons (sub_82270BF8 with +9708 1, else sub_82270A80); 5
// sub_82270BF8; 7 and 9 page 16, 8 page 15, 10 page 17, 14 page 19. Then
// +9644 set and +9648 cleared. Answers the last call's r3 (r3 when none).
uint64_t Sub8226D0A0(uint32_t sp, uint64_t r13, uint32_t machine) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226D0A0");
  const Frame f(sp, r13, 176);
  uint64_t r3 = machine;
  if (int32_t(Load(machine + 9624)) == 1 || int32_t(Load(machine + 9632)) == 1 ||
      int32_t(Load(machine + 9628)) == 1 || int32_t(Load(machine + 9636)) == 1) {
    if (int32_t(G::screen7_pages().page_bits()) == 3) {
      Store(machine + 9644, 1);
      Store(machine + 9648, 0);
    }
    return r3;
  }
  // The search settings' layout (4 rows) with step 11 to page 0.
  auto search_layout = [&]() {
    SetRows7(machine, 4, 4, 0, 0, 59, 18, 17);
    SetStep7(11, 1, 0);
    ResetMenu7(3);
    SetCursor7(Load(0x82816110) != 0 ? 1 : 0);  // screen 6's page 0 item
  };
  if (int32_t(Load(machine + 9652)) == 1) {
    switch (G::screen7_pages().page_bits()) {
      case 3:
        GoToPage7(13);
        break;
      case 4:
      case 5:
        r3 = StopCueAndPlay(f, f.sp + 116, f.sp + 112, 3, 0x8226D3E4, f.sp + 124, f.sp + 120,
                            1, 0x8226D3F8);
        // r4 and r5 as the original leaves them (Play's and the stop's).
        r3 = f.CallAt(0x82260800, 0x8226D3FC, {r3, f.sp + 120, f.sp + 112}).r3;
        SetStep7(28, 0xFFFFFFFFu, 19);
        break;
      case 8:
        if (Load(machine + 9712) == 0) {
          SetStep7(9, 10, 3);
        } else {
          GoToPage7(3);
          Sub8226B830(f.sp, r13, machine, 0);
          r3 = Sub8226B940(f.sp, r13, machine, 0);
        }
        ResetList7(machine);
        Store(machine + 9712, 0);
        break;
      case 9:
        r3 = StopCueAndPlay(f, f.sp + 84, f.sp + 80, 1, 0x8226D240, f.sp + 92, f.sp + 88, 3,
                            0x8226D258);
        Store(machine + 9708, 0);
        SetRows7(machine, 5, 8, 1, 0, 210, 221, 220);
        SetStep7(13, 17, 4);
        ResetMenu7(4);
        break;
      case 10:
        r3 = StopCueAndPlay(f, f.sp + 100, f.sp + 96, 1, 0x8226D340, f.sp + 108, f.sp + 104, 3,
                            0x8226D358);
        SetRows7(machine, 3, 8, 1, 0, 210, 221, 220);
        SetStep7(15, 17, 5);
        ResetMenu7(2);
        break;
      case 14:
        SetStep7(28, 0xFFFFFFFFu, 19);
        break;
      case 15:
        if (Load(machine + 9712) == 0) {
          const schema::PageObject pages = G::screen7_pages();
          const uint32_t current = pages.page_bits();
          if (current != 0) {
            pages.set_previous_page_bits(current);
          }
          pages.set_page_bits(0);
          pages.set_step_bits(0xFFFFFFFFu);
          pages.set_queued_step_bits(0xFFFFFFFFu);
        } else {
          search_layout();
        }
        Store(machine + 9712, 0);
        break;
      case 16:
        GoToPage7(1);
        break;
      case 17:
        search_layout();
        break;
      default:
        break;
    }
  } else {
    switch (G::screen7_pages().page_bits()) {
      case 3: {
        ResetList7(machine);
        SetCursor7(Load(0x82816140));  // the picked session's row
        const schema::FrontEndMenu menu = G::screen7_menu();
        menu.set_visible_row_bits(Load(machine + 9640));
        menu.set_previous_row_bits(Load(machine + 9640));
        break;
      }
      case 4:
        if (int32_t(Load(machine + 9708)) == 1) {
          r3 = Sub82270BF8(f.sp, r13);
        } else {
          r3 = Sub82270A80(f.sp, r13);
        }
        break;
      case 5:
        r3 = Sub82270BF8(f.sp, r13);
        break;
      case 7:
      case 9:
        GoToPage7(16);
        break;
      case 8:
        GoToPage7(15);
        break;
      case 10:
        GoToPage7(17);
        break;
      case 14:
        GoToPage7(19);
        break;
      default:
        break;
    }
  }
  Store(machine + 9644, 1);
  Store(machine + 9648, 0);
  return r3;
}

namespace {

constexpr uint32_t kPeerFlag = 0x826C7878;       // net state +88 (0x826C7820): probably a peer joined
constexpr uint32_t kHostReady = 0x826C6AE8;      // 1 while the host's session is ready (probably)
constexpr uint32_t kBoardWord7 = 0x826C6E14;     // the leaderboard read's word (screens_1.cpp)
constexpr uint32_t kRingPicked = 0x828161A4;     // set before message 19 is queued
constexpr uint32_t kHostXuidAt = 0x826C7318 + 144;  // the host entry's XUID (64-bit)

// The mode dispatcher's ring given message `id` (its words 0), as the
// original's push: the count raised, the slot (start + count - 1) mod 50.
void PushRing7(uint32_t dispatcher, uint32_t id) {
  const schema::NetModeDispatcher d(dispatcher);
  const uint32_t count = d.ring_count_bits() + 1;
  const uint32_t start = d.ring_start_bits();
  d.set_ring_count_bits(count);
  const game_modes::RingSlot slot{d.ring() + 12 * ((start + count - 1) % 50)};
  slot.set_id(id);
  slot.set_arg0(0);
  slot.set_arg1(0);
}

// The peer vector's asserts before reading its first entry.
void CheckPeers7(uint32_t begin, uint32_t end) {
  if (begin > end) {
    lifted::Trap(22);
  }
  if (!(begin < end)) {
    lifted::Trap(22);
  }
}

uint64_t MenuSound(const Frame& f, uint32_t lr, uint32_t sound) {
  return f.Call3(game::MenuSound::Play, lr, {sound});
}

uint64_t Pressed7(const Frame& f, uint32_t lr, uint32_t button) {
  return f.Call3(game::Menu::Pressed, lr, {G::screen7_menu().address, button});
}

}  // namespace

// sub_8226F470: the search page's handler (probably; r3 the machine, r4 the
// mode's dispatcher): when a peer joined ([0x826C7878] set) and +9632
// isn't, sub_82260800, page 14 at once, the buttons (sub_82270A80), the flag
// cleared and sub_8214B330(3). Otherwise the menu stepped, the other player
// card (sub_8226EEC8(1, 1)), the player card (sub_8226BCB8 not local,
// shown), the session panel (sub_8226BBB8); on button 159 menu sound 0 and
// by the cursor: 0 step 19 to page 6, 1 +9720 set and step 28 to page 19, 2
// [0x828161A4] 2, message 19 queued, sub_82270B28, +9644 cleared. On
// button 158 menu sound 2 and (cursor not 2) the cursor to 2 with step 17
// to page 5; else on button 160 the host's gamer card (XShowGamerCardUI).
// When the menu moved, menu sound 4 and step 18 to page 5. Answers the last
// call's r3.
uint64_t Sub8226F470(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226F470");
  const Frame f(sp, r13, 128);
  if (Load(kPeerFlag) != 0 && Load(schema::NetMachine(machine).again_address()) == 0) {
    f.CallAt(0x82260800, 0x8226F4A8, {});
    GoToPage7(14);
    Sub82270A80(f.sp, r13);
    Store(kPeerFlag, 0);
    return f.CallAt(0x8214B330, 0x8226F4EC, {3}).r3;
  }
  f.Call3(game::Menu::Step, 0x8226F4FC, {G::screen7_menu().address});
  Sub8226EEC8(f.sp, r13, 1, 1);
  Sub8226BCB8(f.sp, r13, 0, 1);
  Sub8226BBB8(f.sp, r13, machine);
  uint64_t r3 = Pressed7(f, 0x8226F530, 159);
  if (r3 != 0) {
    r3 = MenuSound(f, 0x8226F548, 0);
    const uint32_t cursor = Cursor7();
    if (cursor == 0) {
      SetStep7(19, 0xFFFFFFFFu, 6);
    } else if (cursor == 1) {
      Store(machine + 9720, 1);
      SetStep7(28, 0xFFFFFFFFu, 19);
    } else if (cursor == 2) {
      Store(kRingPicked, 2);
      PushRing7(dispatcher, 19);
      r3 = Sub82270B28(f.sp, r13);
      Store(machine + 9644, 0);
    }
  }
  r3 = Pressed7(f, 0x8226F630, 158);
  if (r3 != 0) {
    r3 = MenuSound(f, 0x8226F644, 2);
    if (int32_t(Cursor7()) != 2) {
      SetCursor7(2);
      SetStep7(17, 0xFFFFFFFFu, 5);
    }
  } else {
    r3 = Pressed7(f, 0x8226F69C, 160);
    if (r3 != 0) {
      r3 = game::XShowGamerCardUI(f.sp, r13, G::player_controller(), guest::LoadU64(kHostXuidAt),
                                  0, 0, 0, 0, 0, 0x8226F6BC)
               .r3;
    }
  }
  if (G::screen7_menu().moved_bits() != 0) {
    r3 = MenuSound(f, 0x8226F6D4, 4);
    SetStep7(18, 0xFFFFFFFFu, 5);
  }
  return r3;
}

// sub_8226F708: the host page's handler (probably; r3 the machine, r4 the
// mode's dispatcher; a 4320-byte frame holding three packets): the menu
// stepped, the player card (sub_8226BCB8 local, shown), the other player's
// card with a peer (sub_8226EEC8(0, 1)), a debug line at (300, 220) (the
// string at 0x820118D8 when [0x826C6AE8] is 1, else 0x820118CC). With it 1,
// +9716 clear and +9708 1: packet 18, 19 or 20 sent to the peer
// (sub_8214AB48) when [0x826C6B24] is 72, [0x826C6F70] or [0x826C7010] is
// -999, else +9716 set with step 21 to page 4; with it 0, +9716 and +9708
// 1: +9716 cleared, step 22 to page 4. Otherwise by the peer list: empty,
// the line at (300, 200) 0x820118BC and with +9716 set both flags and
// [0x826C6AE8] cleared, step 22 (queued 24) to page 4, or with +9708 set
// it cleared, step 24 to page 4, each with the buttons (sub_82270A80); not
// empty, the line 0x820118B0 and with +9708 clear it set, messages 4, 1
// and 6 posted, the buttons (sub_82270BF8), step 23 to page 4. On button
// 159 by the cursor: 0 with +9716 set the peer's name (WideCharToMultiByte)
// and XUID and logo given to sub_82260680, sub_8214AFE8 ([0x826C6E14] 1)
// or sub_8214B0A8, menu sound 0, step 28 to page 18 (else menu sound 3); 1
// the 3-row layout, step 26 to page 2, the menu reset to 0 to 2; 2 +9720
// set, step 28 to page 19; 3 with +9708 clear and [0x826C6E14] 1 menu
// sound 0 and sub_82148F80(the player's controller) (else menu sound 3); 4
// [0x828161A4] 1, message 19 queued, sub_82270B28, +9644 cleared; menu
// sound 0 after 1, 2 and 4. Else on button 158 menu sound 2 and (cursor
// not 4) the cursor to 4 with step 17 to page 4. On button 160 with +9708
// 1 the peer's gamer card. When the menu moved, menu sound 4 and step 21 to
// 24 kept (queued 18) or step 18, to page 4. Answers the last call's r3.
uint64_t Sub8226F708(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226F708");
  const Frame f(sp, r13, 4320);
  f.Call3(game::Menu::Step, 0x8226F72C, {G::screen7_menu().address});
  Sub8226BCB8(f.sp, r13, 1, 1);
  {
    const uint32_t begin = Load(kPeersBegin7);
    const uint32_t end = Load(kPeersEnd7);
    if (begin > end) {
      lifted::Trap(22);
      lifted::Trap(22);
    }
    if (begin != end) {
      Sub8226EEC8(f.sp, r13, 0, 1);
    }
  }
  f.Call3(lifted::entry::e82106540, 0x8226F7B8,
          {300, 220, 0, int32_t(Load(kHostReady)) == 1 ? 0x820118D8u : 0x820118CCu});
  // The peer list's first entry, with the vector's asserts.
  auto first_peer = [&]() {
    const uint32_t begin = Load(kPeersBegin7);
    const uint32_t end = Load(kPeersEnd7);
    CheckPeers7(begin, end);
    return begin;
  };
  const int32_t ready = int32_t(Load(kHostReady));
  bool by_peers = true;
  if (ready == 1) {
    if (Load(machine + 9716) == 0 && int32_t(Load(machine + 9708)) == 1) {
      by_peers = false;
      uint32_t packet = 0;
      if (int32_t(Load(0x826C6B24)) == 72) {
        guest::StoreU8(f.sp + 338, 18);
        packet = f.sp + 336;
      } else if (int32_t(Load(0x826C6F70)) == -999) {
        guest::StoreU8(f.sp + 1618, 19);
        packet = f.sp + 1616;
      } else if (int32_t(Load(0x826C7010)) == -999) {
        guest::StoreU8(f.sp + 2898, 20);
        packet = f.sp + 2896;
      }
      if (packet != 0) {
        const uint32_t begin = first_peer();
        f.Call3(lifted::entry::e8214AB48, 0x8226F8D0, {packet, Load(begin + 8)});
      } else {
        Store(machine + 9716, 1);
        SetStep7(21, 0xFFFFFFFFu, 4);
      }
    }
  } else if (ready == 0) {
    if (int32_t(Load(machine + 9716)) == 1 && int32_t(Load(machine + 9708)) == 1) {
      by_peers = false;
      Store(machine + 9716, 0);
      SetStep7(22, 0xFFFFFFFFu, 4);
    }
  }
  if (by_peers) {
    const uint32_t begin = Load(kPeersBegin7);
    const uint32_t end = Load(kPeersEnd7);
    if (begin > end) {
      lifted::Trap(22);
      lifted::Trap(22);
    }
    if (begin == end) {
      f.Call3(lifted::entry::e82106540, 0x8226F974, {300, 200, 0, 0x820118BC});
      if (int32_t(Load(machine + 9716)) == 1) {
        Store(machine + 9716, 0);
        Store(machine + 9708, 0);
        Store(kHostReady, 0);
        SetStep7(22, 24, 4);
        Sub82270A80(f.sp, r13);
      } else if (int32_t(Load(machine + 9708)) == 1) {
        Store(machine + 9708, 0);
        SetStep7(24, 0xFFFFFFFFu, 4);
        Sub82270A80(f.sp, r13);
      }
    } else {
      f.Call3(lifted::entry::e82106540, 0x8226F9FC, {300, 200, 0, 0x820118B0});
      if (Load(machine + 9708) == 0) {
        Store(machine + 9708, 1);
        f.CallAt(kPostMessage7, 0x8226FA14, {4});
        f.CallAt(kPostMessage7, 0x8226FA1C, {1});
        f.CallAt(kPostMessage7, 0x8226FA24, {6});
        Sub82270BF8(f.sp, r13);
        SetStep7(23, 0xFFFFFFFFu, 4);
      }
    }
  }
  if (Pressed7(f, 0x8226FA5C, 159) != 0) {
    const uint32_t cursor = Cursor7();
    if (cursor == 0) {
      if (int32_t(Load(machine + 9716)) == 1) {
        uint32_t begin = first_peer();
        f.Call3(game::WideCharToMultiByte, 0x8226FC50,
                {0, 0, begin + 14, kMinus1, f.sp + 80, 256, 0, 0});
        begin = Load(kPeersBegin7);
        const uint32_t end = Load(kPeersEnd7);
        CheckPeers7(begin, end);
        CheckPeers7(begin, end);
        f.CallAt(0x82260680, 0x8226FC98,
                 {f.sp + 80, guest::LoadU64(begin + 144), Load(begin + 332)});
        if (Load(kBoardWord7) == 1) {
          f.CallAt(0x8214AFE8, 0x8226FCAC, {});
        } else {
          f.CallAt(0x8214B0A8, 0x8226FCB4, {});
        }
        MenuSound(f, 0x8226FCBC, 0);
        SetStep7(28, 0xFFFFFFFFu, 18);
      } else {
        MenuSound(f, 0x8226FCE4, 3);
      }
    } else if (cursor == 1) {
      SetRows7(machine, 3, 6, 0, 0, 177, 136, 135);
      SetStep7(26, 1, 2);
      ResetMenu7(2);
      MenuSound(f, 0x8226FCE4, 0);
    } else if (cursor == 2) {
      Store(machine + 9720, 1);
      SetStep7(28, 0xFFFFFFFFu, 19);
      MenuSound(f, 0x8226FCE4, 0);
    } else if (cursor == 3) {
      if (Load(machine + 9708) == 0 && Load(kBoardWord7) == 1) {
        MenuSound(f, 0x8226FB20, 0);
        f.CallAt(0x82148F80, 0x8226FB28, {G::player_controller()});
      } else {
        MenuSound(f, 0x8226FCE4, 3);
      }
    } else if (cursor == 4) {
      Store(kRingPicked, 1);
      PushRing7(dispatcher, 19);
      Sub82270B28(f.sp, r13);
      Store(machine + 9644, 0);
      MenuSound(f, 0x8226FCE4, 0);
    }
  } else if (Pressed7(f, 0x8226FCF4, 158) != 0) {
    MenuSound(f, 0x8226FD04, 2);
    if (int32_t(Cursor7()) != 4) {
      SetCursor7(4);
      SetStep7(17, 0xFFFFFFFFu, 4);
    }
  }
  uint64_t r3 = Pressed7(f, 0x8226FD60, 160);
  if (r3 != 0 && int32_t(Load(machine + 9708)) == 1) {
    const uint32_t begin = first_peer();
    r3 = game::XShowGamerCardUI(f.sp, r13, G::player_controller(), guest::LoadU64(begin + 144), 0,
                                0, 0, 0, 0, 0x8226FDA0)
             .r3;
  }
  if (G::screen7_menu().moved_bits() != 0) {
    r3 = MenuSound(f, 0x8226FDB8, 4);
    const int32_t step = int32_t(G::screen7_pages().step_bits());
    if (step >= 21 && step <= 24) {
      SetStep7(uint32_t(step), 18, 4);
    } else {
      SetStep7(18, 0xFFFFFFFFu, 4);
    }
  }
  return r3;
}

// sub_8226FE68: the joining player's page handler (probably; r3 the
// machine; a 6768-byte frame holding five packets): when a peer joined
// ([0x826C7878] set), sub_82260800, page 14 at once, the buttons
// (sub_82270A80), the flag cleared and sub_8214B330(3). Otherwise the other
// player card (sub_8226EEC8(1, 1)), the player card (sub_8226BCB8 not
// local, shown), the session panel; in session state 4102 the host's name
// (WideCharToMultiByte), XUID and logo given to sub_82260680 and step 28 to
// page 18; else packet 18, 19 or 20 sent to the host (sub_8214AB48) when
// [0x826C6B24] is 72, [0x826C6F70] or [0x826C7010] is -999; else with
// [0x826C6AE8] 0 packet 16 sent (when [0x82618B5C] isn't -1) and it set;
// with it set, button 158 plays menu sound 2, sends packet 17, clears it,
// step 20 to page 5, else button 160 shows the host's gamer card. Answers
// the last call's r3.
uint64_t Sub8226FE68(uint32_t sp, uint64_t r13, uint32_t machine) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub8226FE68");
  constexpr uint32_t kHostEntry = 0x826C7318;  // the host's 384-byte peer entry
  const Frame f(sp, r13, 6768);
  if (Load(kPeerFlag) != 0) {
    f.CallAt(0x82260800, 0x8226FE9C, {});
    GoToPage7(14);
    Sub82270A80(f.sp, r13);
    Store(kPeerFlag, 0);
    return f.CallAt(0x8214B330, 0x8226FEE0, {3}).r3;
  }
  Sub8226EEC8(f.sp, r13, 1, 1);
  Sub8226BCB8(f.sp, r13, 0, 1);
  uint64_t r3 = Sub8226BBB8(f.sp, r13, machine);
  // A packet whose type byte is at +2 sent to the host's address.
  auto send = [&](uint32_t packet, uint8_t type, uint32_t lr) {
    const uint32_t address = Load(kHostEntry + 8);
    guest::StoreU8(packet + 2, type);
    return f.Call3(lifted::entry::e8214AB48, lr, {packet, address});
  };
  if (int32_t(G::session_state()) == 4102) {
    f.Call3(game::WideCharToMultiByte, 0x8226FF48,
            {0, 0, kHostEntry + 14, kMinus1, f.sp + 80, 256, 0, 0});
    f.CallAt(0x82260680, 0x8226FF58,
             {f.sp + 80, guest::LoadU64(kHostEntry + 144), Load(kHostEntry + 332)});
    r3 = f.sp + 80;  // sub_82260680 is void: the original's r3 stays its argument
    SetStep7(28, 0xFFFFFFFFu, 18);
  } else if (int32_t(Load(0x826C6B24)) == 72) {
    r3 = send(f.sp + 4176, 18, 0x8227000C);
  } else if (int32_t(Load(0x826C6F70)) == -999) {
    r3 = send(f.sp + 336, 19, 0x8227000C);
  } else if (int32_t(Load(0x826C7010)) == -999) {
    r3 = send(f.sp + 1616, 20, 0x8227000C);
  } else if (Load(kHostReady) == 0) {
    if (int32_t(Load(0x82618B5C)) != -1) {  // the peer's slot (probably)
      r3 = send(f.sp + 2896, 16, 0x8227004C);
      Store(kHostReady, 1);
    }
  } else {
    r3 = Pressed7(f, 0x82270068, 158);
    if (r3 != 0) {
      MenuSound(f, 0x82270078, 2);
      r3 = send(f.sp + 5456, 17, 0x82270094);
      Store(kHostReady, 0);
      SetStep7(20, 0xFFFFFFFFu, 5);
    } else {
      r3 = Pressed7(f, 0x822700E0, 160);
      if (r3 != 0) {
        r3 = game::XShowGamerCardUI(f.sp, r13, G::player_controller(),
                                    guest::LoadU64(kHostXuidAt), 0, 0, 0, 0, 0, 0x82270100)
                 .r3;
      }
    }
  }
  return r3;
}

// sub_822702C0: Type12Screen7's update (probably; r3 the machine, r4 the
// mode's dispatcher): screen 1's sub_822718C0 first; then with +9644 set by
// the page: 0 sub_82269988, 1 sub_82269DD0, 2 sub_822692D8, 3 sub_8226A210,
// 4 the host page's handler (sub_8226F708), 5 the search page's
// (sub_8226F470), 6 the joining page's (sub_8226FE68), 13 sub_8226AA48, 14
// to 17 message 18 queued with [0x828161B0] 5, 2, 3 or 4 and +9644
// cleared, 18 sub_8226AB48, 19 message 27 queued; with it clear: 7
// sub_8226A500, 8 sub_8226A660, 9 sub_8226A940, 10 sub_8226A778, 11
// sub_82268928, 12 sub_82268A78 (each given the machine and dispatcher).
// Answers the last call's r3.
uint64_t Sub822702C0(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub822702C0");
  const Frame f(sp, r13, 112);
  uint64_t r3 = Type12Screen1::Sub822718C0(f.sp, r13, machine);
  const uint32_t ready = Load(machine + 9644);
  const uint32_t page = G::screen7_pages().page_bits();
  auto call = [&](uint32_t address, uint32_t lr) {
    r3 = f.CallAt(address, lr, {machine, dispatcher}).r3;
  };
  // Message 18 queued with the page's choice at 0x828161B0.
  auto queue18 = [&](uint32_t choice) {
    Store(0x828161B0, choice);
    PushRing7(dispatcher, 18);
    Store(machine + 9644, 0);
  };
  if (int32_t(ready) == 1) {
    switch (page) {
      case 0: call(0x82269988, 0x82270334); break;
      case 1: call(0x82269DD0, 0x82270344); break;
      case 2: call(0x822692D8, 0x82270354); break;
      case 3: call(0x8226A210, 0x82270364); break;
      case 4: r3 = Sub8226F708(f.sp, r13, machine, dispatcher); break;
      case 5: r3 = Sub8226F470(f.sp, r13, machine, dispatcher); break;
      case 6: r3 = Sub8226FE68(f.sp, r13, machine); break;
      case 13: call(0x8226AA48, 0x822703A4); break;
      case 14: queue18(5); break;
      case 15: queue18(2); break;
      case 16: queue18(3); break;
      case 17: queue18(4); break;
      case 18: call(0x8226AB48, 0x82270430); break;
      case 19: PushRing7(dispatcher, 27); break;
      default: break;
    }
  } else {
    switch (int32_t(page)) {
      case 7: call(0x8226A500, 0x82270510); break;
      case 8: call(0x8226A660, 0x82270500); break;
      case 9: call(0x8226A940, 0x822704F0); break;
      case 10: call(0x8226A778, 0x822704E0); break;
      case 11: call(0x82268928, 0x822704D0); break;
      case 12: call(0x82268A78, 0x822704C0); break;
      default: break;
    }
  }
  return r3;
}

namespace {

// The page object's step finished: the queued step next (+20 cleared), or
// with none queued the next page with no step. +24 (the step's started
// word) cleared.
void FinishStep7() {
  const schema::PageObject pages = G::screen7_pages();
  if (int32_t(pages.queued_step_bits()) == -1) {
    pages.set_page_bits(pages.next_page_bits());
    pages.set_step_bits(0xFFFFFFFFu);
  } else {
    const uint32_t queued = pages.queued_step_bits();
    pages.set_queued_step_bits(0xFFFFFFFFu);
    pages.set_unknown_20_bits(0);
    pages.set_step_bits(queued);
  }
  pages.set_step_started_bits(0);
}

}  // namespace

// sub_82270528: runs Type12Screen7's step (probably; r3 the machine): with
// no step, the movie run unless on page 18 or 19; else the page object's
// step (0 to 28: the page openings, row steps and transitions of this
// file, sub_8226ABE0, sub_8226ACB0, sub_8226ADB0, sub_8226AE88 and
// sub_8226AF50), given the machine and the step's started word (+24), and
// when it answers nonzero the step finished (FinishStep7); a step above 28
// finished at once. Answers the step's r3 (the movie's pair otherwise, or
// the run's).
uint64_t Sub82270528(uint32_t sp, uint64_t r13, uint32_t machine) {
  ITC_NATIVE_RUNNING("Type12Screen7::Sub82270528");
  const Frame f(sp, r13, 112);
  Store(f.sp + 80, kMovie39);
  uint64_t r3 = f.Call3(game::UiMovies::Find, 0x82270558, {kMovieTable, f.sp + 80});
  const schema::PageObject pages = G::screen7_pages();
  const uint32_t started = pages.address + 24;
  const uint32_t step = pages.step_bits();
  if (int32_t(step) == -1) {
    const int32_t page = int32_t(pages.page_bits());
    if (page != 19 && page != 18) {
      const uint32_t movie = Load(schema::UiMovieTableValue(uint32_t(r3)).value_address());
      r3 = f.Call3(game::UiMovie::Run, 0x82270590, {movie, 0});
    }
    return r3;
  }
  if (step > 28) {
    FinishStep7();
    return r3;
  }
  auto call = [&](uint32_t address, uint32_t lr) {
    return f.CallAt(address, lr, {machine, started}).r3;
  };
  switch (step) {
    case 0: r3 = Sub8226D7B0(f.sp, r13, machine, started); break;
    case 1: r3 = call(0x8226ABE0, 0x822705FC); break;
    case 2: r3 = Sub8226DAD8(f.sp, r13, machine, started); break;
    case 3:
    case 4: r3 = Sub8226C9E0(f.sp, r13, machine, started, 1); break;
    case 5: r3 = call(0x8226ACB0, 0x82270624); break;
    case 6: r3 = Sub8226DC18(f.sp, r13, machine, started); break;
    case 7: r3 = Sub8226C898(f.sp, r13, machine, started, 1); break;
    case 8: r3 = Sub8226C898(f.sp, r13, machine, started, 0); break;
    case 9: r3 = Sub8226DDA0(f.sp, r13, machine, started); break;
    case 10: r3 = call(0x8226ADB0, 0x82270660); break;
    case 11: r3 = call(0x8226AE88, 0x8227066C); break;
    case 12: r3 = Sub8226E000(f.sp, r13, machine, started); break;
    case 13: r3 = call(0x8226AF50, 0x82270684); break;
    case 14: r3 = Sub8226AFD8(f.sp, r13, machine, started); break;
    case 15: r3 = Sub8226B120(f.sp, r13, machine, started); break;
    case 16: r3 = Sub8226B1A8(f.sp, r13, machine, started); break;
    case 17: r3 = Sub8226B2F0(f.sp, r13, machine, started); break;
    case 18: r3 = Sub8226E1C8(f.sp, r13, machine, started); break;
    case 19: r3 = Sub8226B4D0(f.sp, r13, started); break;
    case 20: r3 = Sub8226B620(f.sp, r13, started); break;
    case 21: r3 = Sub8226E3C0(f.sp, r13, machine, started); break;
    case 22: r3 = Sub8226E4D8(f.sp, r13, machine, started); break;
    case 23: r3 = Sub82270118(f.sp, r13, machine, started); break;
    case 24: r3 = Sub82270200(f.sp, r13, machine, started); break;
    case 25: r3 = Sub8226E620(f.sp, r13, machine, started); break;
    case 26: r3 = Sub8226E8B8(f.sp, r13, machine, started); break;
    case 27: r3 = Sub8226EA88(f.sp, r13, machine, started); break;
    case 28: r3 = Sub8226B780(f.sp, r13, started); break;
  }
  if (int32_t(r3) != 0) {
    FinishStep7();
  }
  return r3;
}

}  // namespace Type12Screen7

// ---------------------------------------------------------------------------
// Screen 1's handlers and the network sends its update makes.

namespace Type12Screen1 {

namespace {

constexpr uint32_t kRequestState = 0x8281612C;  // the screen's send state (0 idle)
constexpr uint32_t kAskSend1 = 0x82816130;      // set: post message 1
constexpr uint32_t kAskSend4 = 0x82816134;      // set: post message 4
constexpr uint32_t kAskSend5 = 0x82816138;      // set: post message 5
constexpr uint32_t kAskSend6 = 0x8281613C;      // set: post message 6
constexpr uint32_t kAskSend6b = 0x826C7940;     // set: post message 6 (the manager's)
constexpr uint32_t kSendCar = 0x826C6AF8;       // set: send the car (packet 13)
constexpr uint32_t kSendParts = 0x826C6AFC;     // set: send packet 14
constexpr uint32_t kSendTuning = 0x826C6B00;    // set: send packet 15
constexpr uint32_t kPeerSlotA = 0x82618B60;     // -1 none (probably the peer's slot)
constexpr uint32_t kPeerSlotB = 0x82618B5C;     // -1 none
constexpr uint32_t kSessionHost = 0x826C6AA4;   // 1 with no peer list (probably)
constexpr uint32_t kPeerMode = 0x826C7824;      // net_peer_mode: 1 sends to the peer list
constexpr uint32_t kPeersBegin = 0x826C730C;    // net_peers +4: the 384-byte entries' begin
constexpr uint32_t kPeersEnd = 0x826C7310;      // net_peers +8: end
constexpr uint32_t kHostAddress = 0x826C7320;   // [0x826C7318 + 8]: the address with no list
constexpr uint32_t kUserXuid = 0x826C7670;      // user_table +0: the local XUID (probably)
constexpr uint32_t kSlotXuids = 0x826C7700;     // user_table +144: a XUID per slot
constexpr uint32_t kSlotWords = 0x826C7720;     // user_table +176: a word per slot
constexpr uint32_t kSetting0 = 0x826C727C;      // the host's settings (three words)
constexpr uint32_t kSetting1 = 0x826C7280;
constexpr uint32_t kSetting2 = 0x826C7284;
constexpr uint32_t kPickedSetting = 0x826C6B14;  // the setting picked (random when 6)
constexpr uint32_t kPostMessage = 0x822606E8;    // posts a message (r3) to the mode (the swarm's)
constexpr uint32_t kSendTcp = 0x8214AA70;        // the TCP send (system-services.md)
constexpr uint32_t kSendUdp = 0x8214AB48;        // the UDP send (system-services.md)

uint32_t Data() { return G::screen1_data().address; }

// The vector's assert (begin past end), as the original's twi.
void CheckPeers(uint32_t begin, uint32_t end) {
  if (begin > end) {
    lifted::Trap(22);
  }
  if (!(begin < end)) {
    lifted::Trap(22);
  }
}

// The peer list's begin, or 0 when it's empty (with the vector's asserts).
uint32_t FirstPeer(uint32_t& end) {
  const uint32_t begin = Load(kPeersBegin);
  end = Load(kPeersEnd);
  if (begin > end) {
    lifted::Trap(22);
    lifted::Trap(22);
  }
  return begin == end ? 0 : begin;
}

// A 64-bit value stored big-endian byte by byte at an unaligned address.
void StoreBytes64(uint32_t at, uint64_t value) {
  for (int i = 0; i < 8; ++i) {
    guest::StoreU8(at + i, uint8_t(value >> (56 - 8 * i)));
  }
}

// A packet's header: its type at +2, the local XUID at +3 and the slot's at
// +11 (the data from +19).
void PacketHeader(uint32_t packet, uint8_t type, uint32_t slot) {
  guest::StoreU8(packet + 2, type);
  StoreBytes64(packet + 3, guest::LoadU64(kUserXuid));
  StoreBytes64(packet + 11, guest::LoadU64(kSlotXuids + 8 * slot));
}

void CopyWords64(uint32_t to, uint32_t from, uint32_t count) {
  for (uint32_t i = 0; i < count; ++i) {
    guest::StoreU64(to + 8 * i, guest::LoadU64(from + 8 * i));
  }
}

void CopyWords32(uint32_t to, uint32_t from, uint32_t count) {
  for (uint32_t i = 0; i < count; ++i) {
    Store(to + 4 * i, Load(from + 4 * i));
  }
}

// Sends `packet` over TCP to the peer (the list's first with the peer mode,
// else the one address), as the three senders do; `r3` (the last copy's)
// returned when the list is empty.
uint64_t SendTcp(const Frame& f, uint32_t packet, uint32_t lr, uint64_t r3) {
  uint32_t address_at = kHostAddress - 8;
  if (Load(kPeerMode) == 1) {
    uint32_t end = 0;
    const uint32_t begin = FirstPeer(end);
    if (begin == 0) {
      return r3;
    }
    CheckPeers(begin, end);
    address_at = begin;
  }
  return f.Call3(lifted::entry::e8214AA70, lr, {packet, Load(address_at + 8)});
}

}  // namespace

// sub_822710C0: sends packet 13 over TCP: the car (screen 1's data +832,
// 1,884 bytes, copied into the frame) packed into 764 bytes: its first 16
// bytes without a padding pair, then pieces of 80, 192, 20, 236, 60 and 160
// bytes.
uint64_t Sub822710C0(uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("Type12Screen1::Sub822710C0");
  const Frame f(sp, r13, 4032);
  const uint32_t car = f.sp + 2128;
  const uint32_t out = f.sp + 80;
  f.Call3(game::memcpy_825A7410, 0x822710E8, {car, Data() + 832, 1884});
  const uint32_t slot = uint32_t(f.Call3(game::Players::SignedInSlot, 0x822710F0, {0}));
  guest::StoreU16(out + 0, guest::LoadU16(car + 0));
  guest::StoreU16(out + 2, guest::LoadU16(car + 2));
  guest::StoreU16(out + 4, guest::LoadU16(car + 4));
  const uint32_t word = Load(car + 8);
  guest::StoreU16(out + 8, uint16_t(word));
  guest::StoreU16(out + 6, uint16_t(word >> 16));
  Store(out + 12, Load(car + 12));
  f.Call3(game::memcpy_825A7410, 0x82271134, {f.sp + 96, f.sp + 2144, 80});
  f.Call3(game::memcpy_825A7410, 0x82271144, {f.sp + 176, f.sp + 2224, 192});
  CopyWords32(f.sp + 368, f.sp + 3696, 5);
  f.Call3(game::memcpy_825A7410, 0x82271178, {f.sp + 448, f.sp + 3776, 236});
  CopyWords32(f.sp + 388, f.sp + 3716, 15);
  CopyWords64(f.sp + 684, f.sp + 2416, 20);
  const uint32_t packet = f.sp + 848;
  PacketHeader(packet, 13, slot);
  const uint64_t r3 = f.Call3(game::memcpy_825A7410, 0x82271228, {packet + 19, out, 764});
  return SendTcp(f, packet, 0x822712A4, r3);
}

// sub_822712B8: sends packet 14 over TCP: 480 bytes from the car (five
// 32-byte pairs from its +448 and +608, and 160 bytes from its +768).
uint64_t Sub822712B8(uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("Type12Screen1::Sub822712B8");
  const Frame f(sp, r13, 3760);
  const uint32_t out = f.sp + 80;
  f.Call3(game::memcpy_825A7410, 0x822712E4, {f.sp + 1840, Data() + 832, 1884});
  const uint32_t slot = uint32_t(f.Call3(game::Players::SignedInSlot, 0x822712EC, {0}));
  f.Call3(game::memset, 0x82271300, {out, 0, 480});
  for (uint32_t i = 0; i < 160; i += 32) {
    f.Call3(game::memcpy_825A7410, 0x8227131C, {out + i, f.sp + 2288 + i, 32});
    f.Call3(game::memcpy_825A7410, 0x82271334, {f.sp + 240 + i, f.sp + 2448 + i, 32});
  }
  CopyWords64(f.sp + 400, f.sp + 2608, 20);
  const uint32_t packet = f.sp + 560;
  PacketHeader(packet, 14, slot);
  const uint64_t r3 = f.Call3(game::memcpy_825A7410, 0x822713CC, {packet + 19, out, 480});
  return SendTcp(f, packet, 0x82271448, r3);
}

// sub_82271460: sends packet 15 over TCP: 640 bytes from the car (160 from
// its +928, 160 from its +1088, five 32-byte pairs from its +1248 and
// +1408).
uint64_t Sub82271460(uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("Type12Screen1::Sub82271460");
  const Frame f(sp, r13, 3920);
  const uint32_t out = f.sp + 1360;
  f.Call3(game::memcpy_825A7410, 0x8227148C, {f.sp + 2000, Data() + 832, 1884});
  const uint32_t slot = uint32_t(f.Call3(game::Players::SignedInSlot, 0x82271494, {0}));
  f.Call3(game::memset, 0x822714A8, {out, 0, 640});
  CopyWords64(out, f.sp + 2928, 20);
  CopyWords64(f.sp + 1520, f.sp + 3088, 20);
  for (uint32_t i = 0; i < 160; i += 32) {
    f.Call3(game::memcpy_825A7410, 0x8227150C, {f.sp + 1680 + i, f.sp + 3248 + i, 32});
    f.Call3(game::memcpy_825A7410, 0x82271524, {f.sp + 1840 + i, f.sp + 3408 + i, 32});
  }
  const uint32_t packet = f.sp + 80;
  PacketHeader(packet, 15, slot);
  const uint64_t r3 = f.Call3(game::memcpy_825A7410, 0x82271598, {packet + 19, out, 640});
  return SendTcp(f, packet, 0x82271614, r3);
}

// sub_82271630: with the peer mode and a peer, sends packet 24 over UDP:
// the setting picked ([0x826C727C], or rand() % 6 when it's 6), kept in
// [0x826C6B14].
uint64_t Sub82271630(uint32_t sp, uint64_t r13, uint64_t r3) {
  ITC_NATIVE_RUNNING("Type12Screen1::Sub82271630");
  const Frame f(sp, r13, 1376);
  if (Load(kPeerMode) != 1) {
    return r3;
  }
  uint32_t end = 0;
  const uint32_t begin = FirstPeer(end);
  if (begin == 0) {
    return r3;
  }
  guest::StoreU8(f.sp + 82, 24);
  uint32_t pick = Load(kSetting0);
  if (pick == 6) {
    const int32_t r = int32_t(f.Call3(lifted::entry::e82293568, 0x822716A8, {}));
    pick = uint32_t(r - (r / 6) * 6);
  }
  Store(kPickedSetting, pick);
  guest::StoreU8(f.sp + 83, uint8_t(pick));
  CheckPeers(begin, end);
  return f.Call3(lifted::entry::e8214AB48, 0x82271700, {f.sp + 80, Load(begin + 8)});
}

// sub_82271718: with the peer mode and a peer, sends packet 25 over UDP: the
// host's three settings ([0x826C727C] to [0x826C7284]) as bytes.
uint64_t Sub82271718(uint32_t sp, uint64_t r13, uint64_t r3) {
  ITC_NATIVE_RUNNING("Type12Screen1::Sub82271718");
  const Frame f(sp, r13, 1376);
  if (Load(kPeerMode) != 1) {
    return r3;
  }
  uint32_t end = 0;
  const uint32_t begin = FirstPeer(end);
  if (begin == 0) {
    return r3;
  }
  guest::StoreU8(f.sp + 82, 25);
  guest::StoreU8(f.sp + 83, uint8_t(Load(kSetting0)));
  guest::StoreU8(f.sp + 84, uint8_t(Load(kSetting1)));
  guest::StoreU8(f.sp + 85, uint8_t(Load(kSetting2)));
  CheckPeers(begin, end);
  return f.Call3(lifted::entry::e8214AB48, 0x822717C0, {f.sp + 80, Load(begin + 8)});
}

// sub_822717D0: sends packet 23 over UDP: the signed-in slot's word in the
// user table (+176) to the peer (the list's first with the peer mode, else
// the one address), when its address isn't 0.
uint64_t Sub822717D0(uint32_t sp, uint64_t r13) {
  ITC_NATIVE_RUNNING("Type12Screen1::Sub822717D0");
  const Frame f(sp, r13, 1376);
  const uint64_t slot = f.Call3(game::Players::SignedInSlot, 0x822717E4, {0});
  guest::StoreU8(f.sp + 82, 23);
  guest::StoreU8(f.sp + 83, uint8_t(Load(kSlotWords + 4 * uint32_t(slot))));
  uint32_t address = 0;
  if (Load(kPeerMode) == 1) {
    uint32_t end = 0;
    const uint32_t begin = FirstPeer(end);
    if (begin == 0) {
      return slot;
    }
    CheckPeers(begin, end);
    if (Load(begin + 8) == 0) {
      return slot;
    }
    CheckPeers(begin, end);
    address = Load(begin + 8);
  } else {
    address = Load(kHostAddress);
    if (address == 0) {
      return slot;
    }
  }
  return f.Call3(lifted::entry::e8214AB48, 0x822718B0, {f.sp + 80, address});
}

// sub_822718C0: screen 1's network tick (r3 its machine): in state 0 posts
// the asked messages (1, 4, 5, or 6 every 30 ticks), counting the machine's
// +9728 up to 92; then by the send state sends the car, its parts, its
// tuning, the pick, the settings or the slot's word, posting 0 and the next
// state's message (sub_822606E8); in state 0, the manager's asked sends.
uint64_t Sub822718C0(uint32_t sp, uint64_t r13, uint32_t machine) {
  ITC_NATIVE_RUNNING("Type12Screen1::Sub822718C0");
  const Frame f(sp, r13, 112);
  auto post = [&](uint64_t message, uint32_t lr) {
    f.CallAt(kPostMessage, lr, {message});
    return message;  // sub_822606E8 is void: the original's r3 stays the message
  };
  const uint32_t ticks_at = schema::NetMachine(machine).unknown_9728_address();
  uint64_t r3 = machine;  // returned as the original's r3 when nothing is sent
  if (Load(kRequestState) == 0) {
    int32_t message = -1;
    if (Load(kAskSend1) == 1) {
      Store(kAskSend1, 0);
      message = 1;
    } else if (Load(kAskSend4) == 1) {
      Store(kAskSend4, 0);
      message = 4;
    } else if (Load(kAskSend5) == 1) {
      Store(kAskSend5, 0);
      message = 5;
    } else if (Load(kAskSend6b) == 1 || Load(kAskSend6) == 1 || Load(ticks_at) % 30 == 0) {
      Store(kAskSend6b, 0);
      Store(kAskSend6, 0);
      message = 6;
    }
    if (message >= 0) {
      r3 = post(uint64_t(message), 0x82271994);
    }
    const uint32_t ticks = Load(ticks_at);
    if (ticks < 92) {
      Store(ticks_at, ticks + 1);
    }
  }
  const uint32_t state = Load(kRequestState);
  switch (state) {
    case 0:
      if (Load(kSendCar) == 1) {
        Store(kSendCar, 0);
        return Sub822710C0(f.sp, r13);
      }
      if (Load(kSendParts) == 1) {
        Store(kSendParts, 0);
        return Sub822712B8(f.sp, r13);
      }
      if (Load(kSendTuning) == 1) {
        Store(kSendTuning, 0);
        return Sub82271460(f.sp, r13);
      }
      return r3;
    case 1:
      Sub822710C0(f.sp, r13);
      post(0, 0x82271AA0);
      return post(2, 0x82271AA8);
    case 2:
      Sub822712B8(f.sp, r13);
      post(0, 0x82271A88);
      return post(3, 0x82271AA8);
    case 3:
      Sub82271460(f.sp, r13);
      return post(0, 0x82271AA8);
    case 4:
      if (int32_t(Load(kPeerSlotA)) == -1) {
        return r3;
      }
      Sub82271630(f.sp, r13, machine);
      return post(0, 0x82271AA8);
    case 5:
      if (int32_t(Load(kPeerSlotA)) == -1) {
        return r3;
      }
      Sub82271718(f.sp, r13, machine);
      return post(0, 0x82271AA8);
    case 6: {
      const uint32_t mode = Load(kPeerMode);
      const bool to_list = int32_t(Load(kPeerSlotA)) != -1 && int32_t(mode) == 1;
      const bool to_host = int32_t(Load(kPeerSlotB)) != -1 && mode == 0 &&
                           int32_t(Load(kSessionHost)) == 1;
      if (!to_list && !to_host) {
        return r3;
      }
      Sub822717D0(f.sp, r13);
      return post(0, 0x82271AA8);
    }
    default:
      return r3;
  }
}

// sub_82271B30: screen 1's message 39 (5, 39): on page 9 its data's +2800
// set and copied into the save data (+0x1F870); then +2816 1, +2804 and
// +2808 3, +816 1.
uint64_t Sub82271B30(uint32_t sp, uint64_t r13, uint64_t r3) {
  ITC_NATIVE_RUNNING("Type12Screen1::Sub82271B30");
  const Frame f(sp, r13, 112);
  if (Load(G::screen1_pages().address) == 9) {  // the page object's page
    Store(Data() + 2800, 1);
    r3 = f.Call3(game::SaveData::Of, 0x82271B70, {0});
    Store(uint32_t(r3) + 0x1F870, Load(Data() + 2800));
  }
  Store(Data() + 2816, 1);
  Store(Data() + 2804, 3);
  Store(Data() + 2808, 3);
  Store(Data() + 816, 1);
  return r3;
}

// sub_82271BC0: screen 1's message 40 (5, 40): on page 10 its data's +2804
// is 7 (5 with menu 0's cursor set) and +2808 -1; on page 9 +2800 0 (into
// the save data's +0x1F870), +2804 and +2808 3.
uint64_t Sub82271BC0(uint32_t sp, uint64_t r13, uint64_t r3) {
  ITC_NATIVE_RUNNING("Type12Screen1::Sub82271BC0");
  const Frame f(sp, r13, 96);
  const uint32_t page = Load(G::screen1_pages().address);  // the page object's page
  if (int32_t(page) == 9) {
    Store(Data() + 2800, 0);
    Store(Data() + 2804, 3);
    Store(Data() + 2808, 3);
    r3 = f.Call3(game::SaveData::Of, 0x82271C50, {0});
    Store(uint32_t(r3) + 0x1F870, Load(Data() + 2800));
  } else if (int32_t(page) == 10) {
    const uint32_t cursor = Load(G::screen1_menu0().address);  // menu 0's cursor
    Store(Data() + 2804, cursor == 0 ? 7 : 5);
    Store(Data() + 2808, 0xFFFFFFFFu);
  }
  return r3;
}

}  // namespace Type12Screen1

}  // namespace network_mode

// ---------------------------------------------------------------------------
// Entries.

namespace nm7 = network_mode::Type12Screen7;

ITC_NATIVE_ENTRY_ALWAYS(82270790) {
  ctx.r3.u64 = uint64_t(nm7::Sub82270790(ctx.r4.u64, ctx.r5.u64, ctx.r6.u64));
}
ITC_NATIVE_ENTRY_ALWAYS(822707A8) {
  ctx.r3.u64 = uint64_t(nm7::Sub822707A8(ctx.r4.u64, ctx.r5.u64, ctx.r6.u64));
}
ITC_NATIVE_ENTRY_ALWAYS(822707C0) {
  ctx.r3.u64 = nm7::Sub822707C0(ctx.r4.u64);
}
ITC_NATIVE_ENTRY_ALWAYS(822707C8) {
  ctx.r3.u64 = nm7::Sub822707C8(ctx.r1.u32, ctx.r4.u32, ctx.r5.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82270828) {
  ctx.r3.u64 = nm7::Sub82270828(ctx.r1.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82270848) {
  ctx.r3.u64 = nm7::Sub82270848(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(822708C0) {
  ctx.r3.u64 = nm7::Sub822708C0(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82270A20) {
  ctx.r3.u64 = nm7::Sub82270A20(ctx.r1.u32, ctx.r13.u64);
}
ITC_NATIVE_ENTRY_ALWAYS(82270A80) {
  ctx.r3.u64 = nm7::Sub82270A80(ctx.r1.u32, ctx.r13.u64);
}
ITC_NATIVE_ENTRY_ALWAYS(82270B28) {
  ctx.r3.u64 = nm7::Sub82270B28(ctx.r1.u32, ctx.r13.u64);
}
ITC_NATIVE_ENTRY_ALWAYS(82270BF8) {
  ctx.r3.u64 = nm7::Sub82270BF8(ctx.r1.u32, ctx.r13.u64);
}
ITC_NATIVE_ENTRY_ALWAYS(82270CC8) {
  ctx.r3.u64 = nm7::Sub82270CC8(ctx.r1.u32, ctx.r13.u64);
}

namespace nm1 = network_mode::Type12Screen1;

ITC_NATIVE_ENTRY_ALWAYS(822710C0) {
  ctx.r3.u64 = nm1::Sub822710C0(ctx.r1.u32, ctx.r13.u64);
}
ITC_NATIVE_ENTRY_ALWAYS(822712B8) {
  ctx.r3.u64 = nm1::Sub822712B8(ctx.r1.u32, ctx.r13.u64);
}
ITC_NATIVE_ENTRY_ALWAYS(82271460) {
  ctx.r3.u64 = nm1::Sub82271460(ctx.r1.u32, ctx.r13.u64);
}
ITC_NATIVE_ENTRY_ALWAYS(82271630) {
  ctx.r3.u64 = nm1::Sub82271630(ctx.r1.u32, ctx.r13.u64, ctx.r3.u64);
}
ITC_NATIVE_ENTRY_ALWAYS(82271718) {
  ctx.r3.u64 = nm1::Sub82271718(ctx.r1.u32, ctx.r13.u64, ctx.r3.u64);
}
ITC_NATIVE_ENTRY_ALWAYS(822717D0) {
  ctx.r3.u64 = nm1::Sub822717D0(ctx.r1.u32, ctx.r13.u64);
}
ITC_NATIVE_ENTRY_ALWAYS(822718C0) {
  ctx.r3.u64 = nm1::Sub822718C0(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82271B30) {
  ctx.r3.u64 = nm1::Sub82271B30(ctx.r1.u32, ctx.r13.u64, ctx.r3.u64);
}
ITC_NATIVE_ENTRY_ALWAYS(82271BC0) {
  ctx.r3.u64 = nm1::Sub82271BC0(ctx.r1.u32, ctx.r13.u64, ctx.r3.u64);
}
ITC_NATIVE_ENTRY_ALWAYS(8226C500) {
  ctx.r3.u64 = nm7::Sub8226C500(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226C618) {
  ctx.r3.u64 = nm7::Sub8226C618(ctx.r1.u32, ctx.r13.u64, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226C6E0) {
  ctx.r3.u64 = nm7::Sub8226C6E0(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226C798) {
  ctx.r3.u64 = nm7::Sub8226C798(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226C230) {
  ctx.r3.u64 = nm7::Sub8226C230(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32,
                                ctx.r6.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226C3B0) {
  ctx.r3.u64 = nm7::Sub8226C3B0(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32,
                                ctx.r6.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226C898) {
  ctx.r3.u64 = nm7::Sub8226C898(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226C9E0) {
  ctx.r3.u64 = nm7::Sub8226C9E0(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226BBB8) {
  ctx.r3.u64 = nm7::Sub8226BBB8(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226BCB8) {
  ctx.r3.u64 = nm7::Sub8226BCB8(ctx.r1.u32, ctx.r13.u64, ctx.r4.u32, ctx.r5.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226EEC8) {
  ctx.r3.u64 = nm7::Sub8226EEC8(ctx.r1.u32, ctx.r13.u64, ctx.r4.u32, ctx.r5.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82270DC0) {
  ctx.r3.u64 = nm7::Sub82270DC0(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82270F40) {
  ctx.r3.u64 = nm7::Sub82270F40(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226B780) {
  ctx.r3.u64 = nm7::Sub8226B780(ctx.r1.u32, ctx.r13.u64, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226B830) {
  ctx.r3.u64 = nm7::Sub8226B830(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226B940) {
  ctx.r3.u64 = nm7::Sub8226B940(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226AFD8) {
  ctx.r3.u64 = nm7::Sub8226AFD8(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226B1A8) {
  ctx.r3.u64 = nm7::Sub8226B1A8(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226B120) {
  ctx.r3.u64 = nm7::Sub8226B120(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226B2F0) {
  ctx.r3.u64 = nm7::Sub8226B2F0(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226B4D0) {
  ctx.r3.u64 = nm7::Sub8226B4D0(ctx.r1.u32, ctx.r13.u64, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226B620) {
  ctx.r3.u64 = nm7::Sub8226B620(ctx.r1.u32, ctx.r13.u64, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226DAD8) {
  ctx.r3.u64 = nm7::Sub8226DAD8(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226DC18) {
  ctx.r3.u64 = nm7::Sub8226DC18(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226E3C0) {
  ctx.r3.u64 = nm7::Sub8226E3C0(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226E4D8) {
  ctx.r3.u64 = nm7::Sub8226E4D8(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82270118) {
  ctx.r3.u64 = nm7::Sub82270118(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82270200) {
  ctx.r3.u64 = nm7::Sub82270200(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226CB40) {
  ctx.r3.u64 = nm7::Sub8226CB40(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226D7B0) {
  ctx.r3.u64 = nm7::Sub8226D7B0(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226E620) {
  ctx.r3.u64 = nm7::Sub8226E620(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226E8B8) {
  ctx.r3.u64 = nm7::Sub8226E8B8(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226EA88) {
  ctx.r3.u64 = nm7::Sub8226EA88(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226DDA0) {
  ctx.r3.u64 = nm7::Sub8226DDA0(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226E000) {
  ctx.r3.u64 = nm7::Sub8226E000(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226E1C8) {
  ctx.r3.u64 = nm7::Sub8226E1C8(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226D0A0) {
  ctx.r3.u64 = nm7::Sub8226D0A0(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226F470) {
  ctx.r3.u64 = nm7::Sub8226F470(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226F708) {
  ctx.r3.u64 = nm7::Sub8226F708(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(8226FE68) {
  ctx.r3.u64 = nm7::Sub8226FE68(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(822702C0) {
  ctx.r3.u64 = nm7::Sub822702C0(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82270528) {
  ctx.r3.u64 = nm7::Sub82270528(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
