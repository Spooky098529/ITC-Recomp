#include "multiplayer/screens/leaderboard.h"

#include <algorithm>
#include <chrono>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/log.h"
#include "guest.h"
#include "multiplayer/screens/leaderboard_window.h"
#include "multiplayer/session.h"
#include "network_mode/internal.h"
#include "schema/system_services.h"
#include "schema/tuning_screen.h"
#include "ui_movies/game.h"
#include "ui_movies/ui_movies.h"

namespace multiplayer::leaderboard {

namespace {

using network_mode::Calls;
using network_mode::Load;
using network_mode::PostRing;
using network_mode::Store;
using schema::FrontEndMenu;
using schema::NetMachine;
using schema::PageObject;
using G = schema::NetworkModeGlobals;
using Clock = std::chrono::steady_clock;

constexpr uint32_t kNone = 0xFFFFFFFFu;
constexpr uint32_t kMovie = 42;
constexpr uint32_t kWholeMovie = 0xFFFFFFFFu;  // for a node that's in no sub-scene

// The game's functions called here.
constexpr uint32_t kFindNode = 0x8211A578;
constexpr uint32_t kSetNodeTexture = 0x8211A708;
constexpr uint32_t kShowNode = 0x8211AC00;
constexpr uint32_t kHideNode = 0x8211AC48;
constexpr uint32_t kSetText = 0x8211C1F8;
constexpr uint32_t kSetNodeText = 0x8211C7E8;
constexpr uint32_t kSetNodeCharText = 0x8211C8A0;
constexpr uint32_t kScrollText = 0x8211C570;
constexpr uint32_t kResetTextScroll = 0x8211C5F8;
constexpr uint32_t kPlayNamed = 0x8211DAC8;
constexpr uint32_t kLoopNamed = 0x8211DDE0;
constexpr uint32_t kFinishNamed = 0x8211DF20;
constexpr uint32_t kFinishAll = 0x8211DFF8;
constexpr uint32_t kRun = 0x8211E1B8;
constexpr uint32_t kFadeIn = 0x8209D038;
constexpr uint32_t kFadeOut = 0x8209D0C8;
constexpr uint32_t kStepList = 0x821CE1D0;
constexpr uint32_t kMenuPressed = 0x821864C8;
constexpr uint32_t kMenuSound = 0x821103F0;
constexpr uint32_t kFlagOf = 0x8225FFC8;  // a region's flag, by its texture's number

enum Button : uint32_t { kY = 157, kB = 158, kLB = 161, kRB = 162, kLT = 163, kRT = 164 };
enum Sound : uint32_t { kSoundJump = 0, kSoundBack = 2, kSoundMove = 4 };

// Messages on the mode's dispatcher.
constexpr uint32_t kOpenBattleMenu = 12, kOpenLobby = 13;
constexpr uint32_t kOpenWaitBox = 16, kOpenMessage = 18;
constexpr uint32_t kUnload = 28, kCloseDialog = 37;

// The texts the shared dialogs show, by their number.
constexpr uint32_t kWaitReading = 6;
constexpr uint32_t kMessageReadFailed = 8;

// The game's strings.
constexpr uint32_t kNumber = 8;          // a number alone
constexpr uint32_t kNumberOf = 326;      // a number and a slash
constexpr uint32_t kDescription = 959;

// The movie: the frame around it, the rows (nodes 1 to 8, the last for the
// one that slides in or out) and the own row.
constexpr uint32_t kFrameScene = 1, kDescriptionScene = 2, kRowsScene = 8, kOwnScene = 18;
constexpr uint32_t kScrollNode = 6, kMoreAbove = 16, kMoreBelow = 17;
// A row's parts.
enum Part : uint32_t {
  kRankPart = 0,
  kNamePart = 1,
  kFlagPart = 2,
  kPointsPart = 6,
  kAveragePart = 7,
  kWinsPart = 8,
  kBattlesPart = 9,
};
// Its named animations.
constexpr uint32_t kFirstHighlight = 23, kSlideUp = 30, kSlideDown = 31, kIntro = 37;
constexpr uint32_t kLoops[] = {38, 39, 0};

constexpr uint32_t kMostPoints = 9999999, kMostRaces = 9999;  // what has room

// The pages, by the original's numbers, and the transitions between them.
enum Page : uint32_t { kList = 0, kReading = 2, kFailed = 4, kLeave = 5 };
enum Step : uint32_t { kFadeInStep = 0, kRefresh = 1, kMoved = 2, kFadeAway = 3 };

// The wait box only comes up when an answer takes this long.
constexpr auto kQuickRead = std::chrono::milliseconds(400);
// A backstop: the session's own limits are shorter.
constexpr auto kReadTimeout = std::chrono::seconds(20);

enum class Box : uint8_t { kDown, kUp, kClosing };

struct State {
  std::vector<net::Player> rows;  // held, from the board's row `first` on
  uint32_t first = 0;
  uint32_t total = 0;
  Place at;
  std::optional<net::Record> own;  // from the rows: newer than the session's
  uint8_t own_flag = 0;

  // The read under way.
  Place wanted;
  uint32_t asked = 0;    // from this row on
  bool to_own = false;   // then to the own row, wherever it is by now
  bool again = false;    // read a second time: the board had changed
  bool good = false;
  Box box = Box::kDown;
  Clock::time_point began;
};
State g_board;

PageObject Pages() { return G::screen8_pages(); }
FrontEndMenu Menu() { return G::screen8_menu(); }

// The original's word: 0 while a dialog has the input.
bool Active(NetMachine m) { return m.unknown_9664() == 1; }
void SetActive(NetMachine m, bool on) { m.set_unknown_9664(on); }
// The mode is being left (the player went offline): it unloads this screen.
bool BeingLeft(NetMachine m) { return m.back() == 1 || m.again() == 1; }

void KeepPage(PageObject pages, uint32_t unless) {
  if (pages.page() != unless) {
    pages.set_previous_page(pages.page());
  }
}
void GoTo(uint32_t page) {
  const PageObject pages = Pages();
  KeepPage(pages, page);
  pages.set_step(kNone);
  pages.set_queued_step(kNone);
  pages.set_page(page);
}
void GoThrough(uint32_t step, uint32_t page) {
  const PageObject pages = Pages();
  KeepPage(pages, page);
  pages.set_step(step);
  pages.set_queued_step(kNone);
  pages.set_next_page(page);
  pages.set_page(kNone);
}

bool FadesDone() { return (G::fade_count0() | G::fade_count1()) == 0; }

// The movie and the calls on it, for one handler. The frame keeps a name's
// bytes from +96 on.
class Ui {
 public:
  Ui(const Calls& calls, uint32_t sp) : calls_(calls), frame_(network_mode::Frame(sp, 160)) {
    Store(frame_ + 80, kMovie);
    movie_ = Load(ui_movies::PairsFind(ui_movies::kMovieTable, frame_ + 80));
  }

  uint32_t Call(uint32_t function, uint64_t a = 0, uint64_t b = 0, uint64_t c = 0,
                uint64_t d = 0) const {
    return uint32_t(calls_.Call(function, frame_, 0, a, b, c, d));
  }
  void Show(uint32_t scene, uint32_t node, bool on) const {
    Call(on ? kShowNode : kHideNode, movie_, scene, node);
  }
  void Texture(uint32_t scene, uint32_t node, uint32_t texture) const {
    Call(kSetNodeTexture, movie_, scene, node, texture);
  }
  uint32_t Node(uint32_t scene, uint32_t node) const {
    return Call(kFindNode, movie_, scene, node);
  }
  void Play(uint32_t named) const { Call(kPlayNamed, movie_, named); }
  void Loop(uint32_t named) const {
    Play(named);
    Call(kLoopNamed, movie_, named);
  }
  void Finish(uint32_t named) const { Call(kFinishNamed, movie_, named); }
  void FinishAll() const { Call(kFinishAll, movie_); }
  void Run() const { Call(kRun, movie_); }
  void Sound(uint32_t sound) const { Call(kMenuSound, sound); }
  void FadeIn() const { Call(kFadeIn, G::fades_passes()); }
  void FadeOut() const { Call(kFadeOut, G::fades_out()); }

  void Description() const {
    Call(kSetText, movie_, kDescriptionScene, 0, kDescription);
    Call(kResetTextScroll, movie_, kDescriptionScene, 0);
    ui_movies::SetTextScrollSpeed(movie_, kDescriptionScene, 0, 300, 1.0);
    Call(kScrollText, movie_, kDescriptionScene, 0, 1);
  }

  void Number(uint32_t text_node, uint32_t string, uint32_t value) const {
    Call(kSetNodeText, movie_, text_node, string, value);
  }
  void Name(uint32_t text_node, const std::string& name) const {
    const uint32_t at = frame_ + 96;
    const uint32_t size = std::min(uint32_t(name.size()), uint32_t(net::kMostNameBytes));
    for (uint32_t i = 0; i < size; i++) {
      guest::StoreU8(at + i, uint8_t(name[i]));
    }
    guest::StoreU8(at + size, 0);
    Call(kSetNodeCharText, movie_, text_node, at);
  }
  void Dashes(uint32_t part, std::u16string_view text) const {
    ui_movies::SetOwnText(movie_, kOwnScene, part, text);
  }
  // The scores and the flag, in a row's node or the own row's scene.
  void Scores(uint32_t row, const net::Record& record) const {
    using ui_movies::Child;
    const uint32_t average = record.battles != 0 ? record.points / record.battles : 0;
    Number(Child(row, kPointsPart), kNumber, std::min(record.points, kMostPoints));
    Number(Child(row, kAveragePart), kNumber, std::min(average, kMostPoints));
    Number(Child(row, kWinsPart), kNumberOf, std::min(record.wins, kMostRaces));
    Number(Child(row, kBattlesPart), kNumber, std::min(record.battles, kMostRaces));
  }
  void Flag(uint32_t row, uint32_t region) const {
    const uint32_t picture = ui_movies::Child(ui_movies::Child(row, kFlagPart), 0);
    schema::UiMovieNode(picture).set_texture_entry(Call(kFlagOf, region));
  }

 private:
  const Calls& calls_;
  uint32_t frame_;
  uint32_t movie_;
};

// ---- The look ----

// The rows from `top` on. The eighth is the one below them, or the one above
// while the list slides down.
void DrawRows(const Ui& ui, uint32_t top, bool eighth_above) {
  for (uint32_t i = 0; i <= kRowsShown; i++) {
    const uint32_t row = i == kRowsShown && eighth_above ? top - 1 : top + i;
    const bool held = row >= g_board.first && row - g_board.first < g_board.rows.size();
    ui.Show(kRowsScene, i + 1, held);
    if (!held) {
      continue;
    }
    const net::Player& player = g_board.rows[row - g_board.first];
    const uint32_t node = ui.Node(kRowsScene, i + 1);
    ui.Number(ui_movies::Child(node, kRankPart), kNumber, row + 1);
    ui.Name(ui_movies::Child(node, kNamePart), player.name);
    ui.Scores(node, player.record);
    ui.Flag(node, player.region);
  }
}

net::Record Own() { return g_board.own.value_or(OwnRecord()); }

void DrawOwnRow(const Ui& ui) {
  const net::Record own = Own();
  const uint32_t scene = ui.Node(kWholeMovie, kOwnScene);
  if (own.rank != 0) {
    ui.Number(ui_movies::Child(scene, kRankPart), kNumber, own.rank);
    ui.Scores(scene, own);
  } else {
    ui.Dashes(kRankPart, u"----");
    ui.Dashes(kPointsPart, u"-------");
    ui.Dashes(kAveragePart, u"----");
    ui.Dashes(kWinsPart, u"----/");
    ui.Dashes(kBattlesPart, u"----");
  }
  ui.Name(ui_movies::Child(scene, kNamePart), PlayerName());
  ui.Flag(scene, g_board.own_flag);
}

void DrawArrows(const Ui& ui) {
  const uint32_t top = g_board.at.top();
  ui.Show(kWholeMovie, kMoreAbove, top != 0);
  ui.Show(kWholeMovie, kMoreBelow, top + kRowsShown < g_board.total);
  ui.Show(kWholeMovie, kScrollNode, g_board.total > kRowsShown);
}

// What a transition does when it starts.
void Begin(const Ui& ui, uint32_t step) {
  switch (step) {
    case kFadeInStep:
      DrawRows(ui, 0, false);
      DrawOwnRow(ui);
      DrawArrows(ui);
      ui.Description();
      for (const uint32_t named : kLoops) {
        ui.Loop(named);
      }
      ui.Play(kIntro);
      ui.FadeIn();
      break;
    case kRefresh:
      for (uint32_t line = 0; line < kRowsShown; line++) {
        ui.Finish(kFirstHighlight + line);
      }
      ui.Finish(kSlideUp);
      ui.Finish(kSlideDown);
      DrawRows(ui, g_board.at.top(), false);
      DrawOwnRow(ui);
      if (g_board.total != 0) {
        ui.Loop(kFirstHighlight + g_board.at.line);
      }
      DrawArrows(ui);
      break;
    case kMoved: {
      ui.Finish(kSlideDown);
      ui.Finish(kSlideUp);
      const uint32_t line = Menu().visible_row(), before = Menu().previous_row();
      ui.Finish(kFirstHighlight + before);
      ui.Loop(kFirstHighlight + line);
      const bool slides = line == before;
      const bool down = int32_t(Menu().moved()) > 0;
      if (slides) {
        ui.Play(down ? kSlideDown : kSlideUp);
      }
      DrawRows(ui, g_board.at.top(), slides && down);
      DrawArrows(ui);
      break;
    }
    case kFadeAway: ui.FadeOut(); break;
    default: break;
  }
}
bool Ended(uint32_t step) {
  return (step != kFadeInStep && step != kFadeAway) || FadesDone();
}

// ---- Reading ----

// The menu's cursor is the board's row, its visible row the line.
void SetCursor(const Place& at) {
  const FrontEndMenu menu = Menu();
  menu.set_first_item(0);
  menu.set_last_item(g_board.total - std::min(g_board.total, 1u));
  menu.set_wraps(0);
  menu.set_wrapped(0);
  menu.set_list_wrapped(0);
  menu.set_first_row(0);
  menu.set_rows_shown(std::clamp(g_board.total, 1u, kRowsShown));
  menu.set_cursor(at.row);
  menu.set_previous(at.row);
  menu.set_visible_row(at.line);
  menu.set_previous_row(at.line);
  menu.set_moved(0);
  menu.set_side(0);
  menu.set_player(0);
  menu.set_up_down_locked(0);
  menu.set_left_right_steps(0);
  menu.set_shoulders_step(0);
}

void Ask(const Place& wanted) {
  g_board.wanted = wanted;
  g_board.asked = ReadFrom(wanted.row, g_board.total);
  g_board.began = Clock::now();
  BoardStart(g_board.asked + 1, kRowsHeld);
}
void Read(const Place& wanted, bool to_own = false) {
  g_board.to_own = to_own;
  g_board.again = false;
  g_board.good = false;
  g_board.box = Box::kDown;
  Ask(wanted);
}

bool Held(const Place& at) {
  return Holds(g_board.first, uint32_t(g_board.rows.size()), at, g_board.total);
}

// To a place: at once when its rows are held, else they're read first.
void MoveTo(const Place& at, bool to_own = false) {
  if (!Held(at)) {
    Read(at, to_own);
    GoTo(kReading);
    return;
  }
  g_board.at = at;
  SetCursor(at);
  GoThrough(kRefresh, kList);
}

std::optional<uint32_t> OwnRow() {
  for (uint32_t i = 0; i < g_board.rows.size(); i++) {
    if (g_board.rows[i].id == PlayerId() && PlayerId() != 0) {
      return g_board.first + i;
    }
  }
  return std::nullopt;
}

// The rows that came. False when the board got so much shorter that others
// are needed: they're asked for.
bool TakeRows() {
  const net::Board& board = Board();
  g_board.rows = board.rows;
  g_board.first = g_board.asked;
  g_board.total = TotalFrom(g_board.asked, uint32_t(board.rows.size()), board.total);
  const std::optional<uint32_t> own = OwnRow();
  if (own) {
    const net::Player& row = g_board.rows[*own - g_board.first];
    g_board.own = row.record;
    g_board.own->rank = *own + 1;
  }
  Place& wanted = g_board.wanted;
  wanted = Fit(g_board.to_own && own ? *own : wanted.row, wanted.line, g_board.total);
  if (Held(wanted)) {
    return true;
  }
  if (!g_board.again) {
    g_board.again = true;
    Ask(wanted);
  } else {
    g_board.good = false;
  }
  return false;
}

// The read is over, and so is its box.
void ShowRead() {
  g_board.box = Box::kDown;
  if (g_board.good) {
    g_board.at = g_board.wanted;
    SetCursor(g_board.at);
    GoThrough(kRefresh, kList);
  } else {
    GoTo(kFailed);
  }
}

// The wait box ignores its message until it runs, so nothing may end a wait
// before then.
bool WaitBoxRuns(NetMachine m) {
  constexpr uint32_t kRunning = 5;
  const uint32_t box = m.address - network_mode::kScreen8At + network_mode::kDialog10At;
  return NetMachine(box).state() == kRunning;
}

void ReadingPage(uint32_t dispatcher, NetMachine m) {
  if (g_board.box == Box::kClosing || (g_board.box == Box::kUp && !WaitBoxRuns(m))) {
    return;
  }
  const auto waited = Clock::now() - g_board.began;
  const Progress progress = BoardProgress();
  if (progress == Progress::kDone) {
    g_board.good = true;
    if (!TakeRows() && g_board.good) {
      return;  // reads again
    }
  } else if (progress == Progress::kBusy && waited < kReadTimeout) {
    if (g_board.box == Box::kDown && waited > kQuickRead) {
      g_board.box = Box::kUp;
      SetActive(m, false);
      G::set_dialog10_word(kWaitReading);
      PostRing(dispatcher, kOpenWaitBox);
    }
    return;
  } else {
    g_board.good = false;
  }
  if (g_board.good) {
    ITC_LOG_INFO("multiplayer: leaderboard: {} rows from rank {} of {}", g_board.rows.size(),
                 g_board.first + 1, g_board.total);
  } else {
    ITC_LOG_WARN("multiplayer: leaderboard: reading from rank {} failed", g_board.asked + 1);
  }
  if (g_board.box == Box::kUp) {
    g_board.box = Box::kClosing;  // DialogClosed goes on
    PostRing(dispatcher, kCloseDialog);
  } else {
    ShowRead();
  }
}

// ---- The list ----

void ListPage(const Ui& ui) {
  const FrontEndMenu menu = Menu();
  const auto pressed = [&](Button button) {
    return ui.Call(kMenuPressed, menu.address, button) != 0;
  };
  const Place at = g_board.at;
  const uint32_t total = g_board.total;
  ui.Call(kStepList, menu.address);
  if (menu.moved() != 0) {
    ui.Sound(kSoundMove);
    const Place next{menu.cursor(), menu.visible_row()};
    if (Held(next)) {
      g_board.at = next;
      GoThrough(kMoved, kList);
    } else {
      MoveTo(next);
    }
  } else if (menu.side() != 0) {
    ui.Sound(kSoundMove);
    MoveTo(menu.side() < 0 ? PageUp(at, total) : PageDown(at, total));
  } else if (pressed(kB)) {
    ui.Sound(kSoundBack);
    GoThrough(kFadeAway, kLeave);
  } else if (pressed(kLT)) {
    ui.Sound(kSoundJump);
    MoveTo(Fit(0, 0, total));
  } else if (pressed(kRT)) {
    ui.Sound(kSoundJump);
    MoveTo(Fit(total, kRowsShown - 1, total));
  } else if (pressed(kLB)) {
    ui.Sound(kSoundJump);
    MoveTo(Fit(at.row - std::min(at.row, kRowsHeld), at.line, total));
  } else if (pressed(kRB)) {
    ui.Sound(kSoundJump);
    MoveTo(Fit(at.row + kRowsHeld, at.line, total));
  } else if (pressed(kY)) {
    ui.Sound(kSoundJump);
    if (const uint32_t rank = Own().rank; rank != 0) {
      MoveTo(Fit(OwnRow().value_or(rank - 1), kRowsShown / 2, total), true);
    }
  }
}

}  // namespace

void Open(uint32_t machine) {
  const NetMachine m(machine);
  if (m.loaded() == 0) {
    m.set_state(1);
    return;
  }
  GoTo(kList);
  m.set_state(4);
}

void Start(uint32_t machine, uint32_t sp, const Calls& calls) {
  ITC_NATIVE_RUNNING("sub_82261CE8 Leaderboard::Start");
  const NetMachine m(machine);
  const Ui ui(calls, sp);
  ui.Show(kFrameScene, 0, true);
  for (const uint32_t node : {1, 2, 10}) {
    ui.Show(kFrameScene, node, false);
  }
  ui.Texture(kFrameScene, 4, 1);
  ui.Texture(kFrameScene, 5, 1);

  m.set_back(0);
  m.set_race(0);
  m.set_again(0);
  SetActive(m, true);
  g_board = State{};
  g_board.own_flag = uint8_t(std::min(schema::SystemServicesGlobals::region_copy_7288(), 255u));
  SetCursor({});
  // The first rows are on their way while the screen fades in.
  Read({});
  GoThrough(kFadeInStep, kReading);
}

void Update(uint32_t sp, const Calls& calls) {
  ITC_NATIVE_RUNNING("sub_82262F20 Leaderboard::Update");
  const Ui ui(calls, sp);
  const PageObject pages = Pages();
  const uint32_t step = pages.step();
  if (step == kNone) {
    if (pages.page() != kLeave) {
      ui.Run();
    }
    return;
  }
  if (pages.step_started() == 0) {
    Begin(ui, step);
    pages.set_step_started(1);
  }
  ui.Run();
  if (Ended(step)) {
    pages.set_step(kNone);
    pages.set_page(pages.next_page());
    pages.set_step_started(0);
  }
}

void Draw(uint32_t machine, uint32_t dispatcher, uint32_t sp, const Calls& calls) {
  ITC_NATIVE_RUNNING("sub_82262E10 Leaderboard::Draw");
  const NetMachine m(machine);
  if (BeingLeft(m)) {
    return;
  }
  const uint32_t page = Pages().page();
  if (page == kReading) {
    ReadingPage(dispatcher, m);
    return;
  }
  if (!Active(m)) {
    return;
  }
  switch (page) {
    case kList: ListPage(Ui(calls, sp)); break;
    case kFailed:
      G::set_dialog12_reason(kMessageReadFailed);
      PostRing(dispatcher, kOpenMessage);
      SetActive(m, false);
      break;
    case kLeave: PostRing(dispatcher, kUnload); break;
    default: break;
  }
}

void DialogClosed(uint32_t machine) {
  ITC_NATIVE_RUNNING("sub_82261E38 Leaderboard::DialogClosed");
  const NetMachine m(machine);
  SetActive(m, true);
  if (BeingLeft(m)) {
    return;
  }
  switch (Pages().page()) {
    case kReading:
      if (g_board.box == Box::kClosing) {
        ShowRead();
      } else {
        g_board.box = Box::kDown;  // closed by the mode: the read goes on
      }
      break;
    case kFailed: GoThrough(kFadeAway, kLeave); break;
    default: break;
  }
}

void Resume(uint32_t machine) {
  GoThrough(kFadeAway, kLeave);
  SetActive(NetMachine(machine), true);
}

void Unload(uint32_t sp, const Calls& calls) { Ui(calls, sp).FinishAll(); }

void Unloaded(uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_822612E0 Leaderboard::Unloaded");
  const NetMachine m(machine);
  g_board = State{};
  if (m.again() == 1) {
    PostRing(dispatcher, kOpenLobby);
  } else {
    G::set_screen6_word(1);  // back to the mode menu, not to the match types
    PostRing(dispatcher, kOpenBattleMenu);
  }
  m.set_state(9);
}

}  // namespace multiplayer::leaderboard
