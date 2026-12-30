#include "multiplayer/screens/battle_menu.h"

#include <chrono>

#include "base/log.h"
#include "guest.h"
#include "multiplayer/session.h"
#include "network_mode/internal.h"
#include "schema/build_screen.h"
#include "schema/tuning_screen.h"
#include "ui_movies/game.h"

namespace multiplayer::battle_menu {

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
constexpr uint32_t kMovie = 38;

// The game's functions called here.
constexpr uint32_t kFindNode = 0x8211A578;
constexpr uint32_t kSetNodeTexture = 0x8211A708;
constexpr uint32_t kShowNode = 0x8211AC00;
constexpr uint32_t kHideNode = 0x8211AC48;
constexpr uint32_t kSetText = 0x8211C1F8;
constexpr uint32_t kClearText = 0x8211C470;
constexpr uint32_t kScrollText = 0x8211C570;
constexpr uint32_t kResetTextScroll = 0x8211C5F8;
constexpr uint32_t kPlayNamed = 0x8211DAC8;
constexpr uint32_t kLoopNamed = 0x8211DDE0;
constexpr uint32_t kFinishNamed = 0x8211DF20;
constexpr uint32_t kFinishAll = 0x8211DFF8;
constexpr uint32_t kRun = 0x8211E1B8;
constexpr uint32_t kFadeIn = 0x8209D038;
constexpr uint32_t kFadeOut = 0x8209D0C8;
constexpr uint32_t kMenuStep = 0x82186568;
constexpr uint32_t kMenuPressed = 0x821864C8;
constexpr uint32_t kMenuSound = 0x821103F0;
constexpr uint32_t kModelBlockOf = 0x8215AAD0;
constexpr uint32_t kStageMakeModel = 0x8217FCB0;
constexpr uint32_t kStageReloadModel = 0x8217F880;
constexpr uint32_t kStageSetDrawWord = 0x82178B40;
constexpr uint32_t kStageSetPlates = 0x82178DE8;
constexpr uint32_t kStageSetCar = 0x8217FD58;
constexpr uint32_t kStageDraw = 0x8217FE60;
constexpr uint32_t kStageCommand = 0x82180108;
constexpr uint32_t kStageIsBusy = 0x82179BE0;
constexpr uint32_t kCarInit = 0x820CD5D8;
constexpr uint32_t kCarRefresh = 0x820C4998;
constexpr uint32_t kMemcpy = 0x825A7410;

constexpr uint32_t kAccept = 159, kBack = 158;
enum Sound : uint32_t { kSoundAccept = 0, kSoundBack = 2, kSoundMove = 4 };

// Messages on the mode's dispatcher.
constexpr uint32_t kOpenModeSelect = 5, kOpenCarSelect = 6, kOpenLobby = 13, kOpenBoard = 14;
constexpr uint32_t kOpenWaitBox = 16, kOpenJoinQuestion = 17, kOpenMessage = 18, kOpenChoice = 19;
constexpr uint32_t kUnload = 26, kCloseDialog = 37, kYes = 39, kNo = 40;

// The texts the shared dialogs show, by their number.
constexpr uint32_t kWaitSearching = 0, kWaitConnecting = 1;
constexpr uint32_t kMessageNoSession = 0, kMessageNoConnection = 1;
constexpr uint32_t kChoiceEndMode = 0;

// Words of the game's without a name in the schema.
constexpr uint32_t kMatchType = 0x82816110;      // 0 ranked, 1 player match
constexpr uint32_t kChosenItem = 0x82816114;     // screen 7 reads which item opened it
constexpr uint32_t kQuestionResult = 0x82816140; // the search result dialog 11 shows
constexpr uint32_t kSearchResults = 0x826C6AB0;  // a pointer: the count, then the results
constexpr uint32_t kGaragePlates = 0x82816E40;
constexpr uint32_t kRankedMatch = 0, kPlayerMatch = 1;

// The match types' rows (their numbers the types'), and the mode menu's
// items: the leaderboard only in ranked matches.
constexpr uint32_t kRankedRow = kRankedMatch, kPlayerRow = kPlayerMatch, kExitRow = 2;
constexpr uint32_t kQuickMatch = 0, kCustomMatch = 1, kCreateSession = 2, kCarSelect = 3;
constexpr uint32_t kLeaderboard = 4;

// The pages, by the original's numbers. Its pages 2, 3, 6 and 10 are left
// out: they read the leaderboard before screen 8 opens, which reads it itself
// here. Page 7 waits for the server first.
enum Page : uint32_t {
  kTypePage = 0,
  kModePage = 1,
  kSearching = 4,
  kJoining = 5,
  kConnecting = 7,
  kAskToJoin = 8,
  kJoin = 9,
  kNoSession = 11,
  kNoConnection = 12,
  kLeave = 13,
};
// Transitions, by the original's numbers.
enum Step : uint32_t {
  kTypeIntro = 0,
  kTypeCursor = 1,
  kTypeMove = 2,
  kTypeToMode = 3,
  kModeToType = 4,
  kModeIntro = 5,
  kModeCursor = 6,
  kModeMove = 7,
  kAfterDialog = 9,
  kFadeAway = 10,
};

// Named animations of the movie: a menu's rows and its cursor bar.
struct MenuLook {
  uint32_t scene;      // its sub-scene; node 0 is the bar, the rows from node 5
  uint32_t first_row;  // the rows' highlights
  uint32_t rows;
  uint32_t bar_up, bar_down;
};
constexpr MenuLook kTypeLook{5, 7, 3, 17, 18};
constexpr MenuLook kModeLook{6, 46, 5, 56, 57};
constexpr uint32_t kMenuShown = 84, kGarageHidden = 85;
constexpr float kRowHeight = 40.0f;

// Backstops: the client and the session have their own, shorter or equal.
constexpr auto kConnectTimeout = std::chrono::seconds(20);
constexpr auto kSearchTimeout = std::chrono::seconds(10);
constexpr auto kJoinTimeout = std::chrono::seconds(10);

Clock::time_point g_wait_began;

uint32_t MatchType() { return Load(kMatchType) == kRankedMatch ? kRankedMatch : kPlayerMatch; }
bool Ranked() { return MatchType() == kRankedMatch; }
uint32_t LastModeItem() { return Ranked() ? kLeaderboard : kCarSelect; }

PageObject Pages() { return G::screen6_pages(); }
FrontEndMenu Menu() { return G::screen6_menu(); }

// What the original kept in the machine's own words.
bool Active(NetMachine m) { return m.unknown_9640() == 1; }  // input is read, no dialog up
void SetActive(NetMachine m, bool on) { m.set_unknown_9640(on); }
bool AnsweredYes(NetMachine m) { return m.unknown_9644() == 1; }
bool Exiting(NetMachine m) { return m.unknown_9648() == 1; }
void SetExiting(NetMachine m, bool on) { m.set_unknown_9648(on); }
bool WaitOver(NetMachine m) { return m.unknown_9652() != 0; }
void SetWaitOver(NetMachine m, bool on) { m.set_unknown_9652(on); }
bool CarPending(NetMachine m) { return m.unknown_9656() != 0; }
void SetCarPending(NetMachine m, bool on) { m.set_unknown_9656(on); }

void KeepPage(PageObject pages, uint32_t unless) {
  if (pages.page() != unless) {
    pages.set_previous_page(pages.page());
  }
}
// To `page` at once.
void GoTo(uint32_t page) {
  const PageObject pages = Pages();
  KeepPage(pages, page);
  pages.set_step(kNone);
  pages.set_queued_step(kNone);
  pages.set_page(page);
}
// To `page` through one transition or two.
void GoThrough(uint32_t step, uint32_t page, uint32_t then = kNone) {
  const PageObject pages = Pages();
  KeepPage(pages, page);
  pages.set_step(step);
  pages.set_queued_step(then);
  pages.set_next_page(page);
  pages.set_page(kNone);
}

void ResetMenu(uint32_t last_item, uint32_t cursor) {
  const FrontEndMenu menu = Menu();
  menu.set_first_item(0);
  menu.set_last_item(last_item);
  menu.set_wraps(1);
  menu.set_cursor(cursor);
  menu.set_previous(cursor);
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

bool FadesDone() { return (G::fade_count0() | G::fade_count1()) == 0; }

// The movie and the calls on it, for one handler.
class Ui {
 public:
  Ui(const Calls& calls, uint32_t frame) : calls_(calls), frame_(frame) {
    Store(frame + 80, kMovie);
    movie_ = Load(ui_movies::PairsFind(ui_movies::kMovieTable, frame + 80));
  }

  uint32_t Call(uint32_t function, uint64_t a = 0, uint64_t b = 0, uint64_t c = 0,
                uint64_t d = 0) const {
    return uint32_t(calls_.Call(function, frame_, 0, a, b, c, d));
  }
  void Text(uint32_t scene, uint32_t node, uint32_t string) const {
    Call(kSetText, movie_, scene, node, string);
  }
  void NoText(uint32_t scene, uint32_t node) const { Call(kClearText, movie_, scene, node); }
  void Description(uint32_t string) const {
    Text(2, 0, string);
    Call(kResetTextScroll, movie_, 2, 0);
    ui_movies::SetTextScrollSpeed(movie_, 2, 0, 300, 1.0);
    Call(kScrollText, movie_, 2, 0, 1);
  }
  void NoDescription() const { NoText(2, 0); }
  void Show(uint32_t node) const { Call(kShowNode, movie_, 1, node); }
  void Hide(uint32_t node) const { Call(kHideNode, movie_, 1, node); }
  void Texture(uint32_t node, uint32_t texture) const {
    Call(kSetNodeTexture, movie_, 1, node, texture);
  }
  void Y(uint32_t scene, uint32_t node, float y) const {
    schema::UiMovieNode(Call(kFindNode, movie_, scene, node)).set_y(y);
  }
  bool Playing(uint32_t named) const { return ui_movies::IsNamedActive(movie_, named) != 0; }
  void Play(uint32_t named) const { Call(kPlayNamed, movie_, named); }
  void Loop(uint32_t named) const {
    Play(named);
    Call(kLoopNamed, movie_, named);
  }
  void PlayAfter(uint32_t named) const { Call(kPlayNamed, movie_, named, 1); }
  void Finish(uint32_t named) const { Call(kFinishNamed, movie_, named); }
  void FinishAll() const { Call(kFinishAll, movie_); }
  bool Run() const { return Call(kRun, movie_) != 0; }  // whether something still plays
  void Sound(uint32_t sound) const { Call(kMenuSound, sound); }
  void FadeIn() const { Call(kFadeIn, G::fades_passes()); }
  void FadeOut() const { Call(kFadeOut, G::fades_out()); }

 private:
  const Calls& calls_;
  uint32_t frame_;
  uint32_t movie_;
};

// ---- The look of the two menus ----

void TypeTexts(const Ui& ui) {
  ui.Text(5, 5, 300);  // Ranked Match
  ui.Text(5, 6, 301);  // Player Match
  ui.Text(5, 7, 115);  // Exit
}
void TypeDescription(const Ui& ui) {
  switch (Menu().cursor()) {
    case kRankedRow: ui.Description(937); break;
    case kPlayerRow: ui.Description(938); break;
    case kExitRow: ui.Description(918); break;
    default: ui.NoDescription(); break;
  }
}
void ModeTexts(const Ui& ui) {
  // The match type stays as the heading.
  if (Ranked()) {
    ui.Text(5, 5, 300);
    ui.NoText(5, 6);
  } else {
    ui.NoText(5, 5);
    ui.Text(5, 6, 301);
  }
  ui.NoText(5, 7);
  ui.Text(6, 5, 302);  // Quick Match
  ui.Text(6, 6, 304);  // Custom Match
  ui.Text(6, 7, 303);  // Create Session
  ui.Text(6, 8, 110);  // Car Select
  if (Ranked()) {
    ui.Text(6, 9, 309);  // Leaderboard
  } else {
    ui.NoText(6, 9);
  }
}
void ModeDescription(const Ui& ui) { ui.Description(Menu().cursor() + 939); }

void HighlightRow(const Ui& ui, const MenuLook& look) {
  if (!ui.Playing(kMenuShown)) {
    ui.Loop(kMenuShown);
  }
  ui.Loop(look.first_row + Menu().cursor());
}
void MoveHighlight(const Ui& ui, const MenuLook& look) {
  const uint32_t item = Menu().cursor(), before = Menu().previous();
  ui.Finish(look.bar_up);
  ui.Finish(look.bar_down);
  ui.Finish(look.first_row + before);
  ui.Loop(look.first_row + item);
  // The bar slides one row; over more (a wrap, a skipped row) it jumps.
  if (item + 1 == before) {
    ui.Play(look.bar_up);
  } else if (item == before + 1) {
    ui.Play(look.bar_down);
  } else {
    ui.Y(look.scene, 0, float(item) * kRowHeight);
  }
}
void ClearHighlight(const Ui& ui, const MenuLook& look) {
  ui.Finish(look.bar_up);
  ui.Finish(look.bar_down);
  for (uint32_t row = 0; row < look.rows; row++) {
    ui.Finish(look.first_row + row);
  }
}

// What a transition does when it starts.
void Begin(const Ui& ui, uint32_t step) {
  switch (step) {
    case kTypeIntro:
      TypeTexts(ui);
      TypeDescription(ui);
      ui.Y(5, 0, float(Menu().cursor()) * kRowHeight);
      ui.Play(89);
      ui.FadeIn();
      break;
    case kTypeCursor:
      ClearHighlight(ui, kTypeLook);
      TypeDescription(ui);
      ui.Y(5, 0, float(Menu().cursor()) * kRowHeight);
      HighlightRow(ui, kTypeLook);
      break;
    case kTypeMove:
      MoveHighlight(ui, kTypeLook);
      TypeDescription(ui);
      break;
    case kTypeToMode:
      ModeTexts(ui);
      ModeDescription(ui);
      ui.Show(1);
      ui.Finish(kTypeLook.first_row + MatchType());
      ui.Y(6, 0, float(Menu().cursor()) * kRowHeight);
      ui.Play(Ranked() ? 90 : 93);
      break;
    case kModeToType:
      ClearHighlight(ui, kModeLook);
      TypeTexts(ui);
      ui.Hide(1);
      ui.Y(5, 0, float(MatchType()) * kRowHeight);
      ui.Play(Ranked() ? 92 : 95);
      break;
    case kModeIntro:
      ModeTexts(ui);
      ModeDescription(ui);
      ui.Show(1);
      ui.Y(5, 6, float(kPlayerRow) * kRowHeight);
      ui.Y(6, 0, float(Menu().cursor()) * kRowHeight);
      ui.Play(Ranked() ? 91 : 94);
      ui.FadeIn();
      break;
    case kModeCursor: HighlightRow(ui, kModeLook); break;
    case kModeMove:
      MoveHighlight(ui, kModeLook);
      ModeDescription(ui);
      break;
    case kAfterDialog: ui.Hide(2); break;
    case kFadeAway: ui.FadeOut(); break;
    default: break;
  }
}
bool Ended(uint32_t step, bool playing) {
  switch (step) {
    case kTypeIntro:
    case kModeIntro:
    case kFadeAway: return FadesDone();
    case kTypeToMode:
    case kModeToType: return !playing;
    default: return true;
  }
}

// ---- The car on the stand behind the menu ----

uint32_t Stage() { return schema::BuildScreenGlobals::stand_holder().stage_block_0_bits(); }
uint32_t OwnCar() { return G::screen1_data().address + 832; }
uint32_t OwnCarModel() { return Load(G::screen1_data().address + 844); }

void DrawStand(NetMachine m, const Ui& ui, uint32_t car) {
  const uint32_t stage = Stage();
  if (CarPending(m) &&
      ui.Call(kStageReloadModel, stage, ui.Call(kModelBlockOf, OwnCarModel())) == 1) {
    ui.Call(kCarInit, car);
    ui.Call(kMemcpy, car, OwnCar(), net::kCarBytes);
    Store(car + 3888, Load(car + 3888) | 1);
    ui.Call(kCarRefresh, car);
    ui.Call(kStageSetDrawWord, stage, 1);
    ui.Call(kStageSetPlates, stage, Load(kGaragePlates));
    ui.Call(kStageSetCar, stage, car, uint64_t(int64_t(int16_t(guest::LoadU16(OwnCar())))));
    SetCarPending(m, false);
  } else {
    ui.Call(kStageDraw, stage, 0, 1);
  }
  if (!CarPending(m) && ui.Call(kStageIsBusy, stage) == 0 && ui.Playing(kGarageHidden)) {
    ui.Finish(kGarageHidden);
    ui.Play(87);
  }
}

// ---- The pages ----

void Accepted(uint32_t dispatcher, NetMachine m, const Ui& ui) {
  ui.Sound(kSoundAccept);
  if (Menu().cursor() == kRankedRow || Menu().cursor() == kPlayerRow) {
    Store(kMatchType, Menu().cursor());
    GoThrough(kTypeToMode, kModePage, kModeCursor);
    ResetMenu(LastModeItem(), 0);
  } else if (Menu().cursor() == kExitRow) {
    G::set_dialog13_reason(kChoiceEndMode);
    PostRing(dispatcher, kOpenChoice);
    SetActive(m, false);
  }
}

void TypePage(uint32_t dispatcher, NetMachine m, const Ui& ui) {
  const uint32_t menu = Menu().address;
  ui.Call(kMenuStep, menu);
  if (Menu().moved() != 0) {
    ui.Sound(kSoundMove);
    GoThrough(kTypeMove, kTypePage);
  } else if (ui.Call(kMenuPressed, menu, kAccept) != 0) {
    Accepted(dispatcher, m, ui);
  } else if (ui.Call(kMenuPressed, menu, kBack) != 0) {
    ui.Sound(kSoundBack);
    if (Menu().cursor() != kExitRow) {
      ResetMenu(kExitRow, kExitRow);
      GoThrough(kTypeCursor, kTypePage);
    }
  }
}

// A wait box up, and the page that waits with it.
void Wait(uint32_t dispatcher, NetMachine m, uint32_t text, uint32_t page) {
  G::set_dialog10_word(text);
  PostRing(dispatcher, kOpenWaitBox);
  SetActive(m, false);
  SetWaitOver(m, false);
  g_wait_began = Clock::now();
  GoTo(page);
}

void ModePage(uint32_t dispatcher, NetMachine m, const Ui& ui) {
  const uint32_t menu = Menu().address;
  ui.Call(kMenuStep, menu);
  if (Menu().moved() != 0) {
    ui.Sound(kSoundMove);
    GoThrough(kModeMove, kModePage);
  } else if (ui.Call(kMenuPressed, menu, kAccept) != 0) {
    ui.Sound(kSoundAccept);
    const uint32_t item = Menu().cursor();
    G::set_screen6_word(1);  // back here, not to the match types
    Store(kChosenItem, item);
    if (item == kQuickMatch) {
      Wait(dispatcher, m, kWaitSearching, kConnecting);
    } else if (item != kCarSelect && State() != Online::kYes) {
      Wait(dispatcher, m, kWaitConnecting, kConnecting);
    } else {
      GoThrough(kFadeAway, kLeave);
    }
  } else if (ui.Call(kMenuPressed, menu, kBack) != 0) {
    ui.Sound(kSoundBack);
    G::set_screen6_word(0);
    GoThrough(kModeToType, kTypePage, kTypeCursor);
    ResetMenu(kExitRow, MatchType());
  }
}

// The wait box ignores its message until it runs, so nothing may end a wait
// before then.
bool WaitBoxUp(NetMachine m) {
  constexpr uint32_t kRunning = 5;
  const uint32_t box = m.address - network_mode::kScreen6At + network_mode::kDialog10At;
  return NetMachine(box).state() == kRunning;
}
bool WaitedFor(Clock::duration time) { return Clock::now() - g_wait_began > time; }

// Closes the wait box; DialogClosed goes on by the answer.
void EndWait(uint32_t dispatcher, NetMachine m, bool good) {
  PostRing(dispatcher, kCloseDialog);
  PostRing(dispatcher, good ? kYes : kNo);
  SetWaitOver(m, true);
}

void ConnectingPage(uint32_t dispatcher, NetMachine m) {
  if (State() == Online::kYes) {
    if (Load(kChosenItem) == kQuickMatch) {
      SearchStart({.ranked = Ranked()});  // any level, course and rules, as the original
      g_wait_began = Clock::now();
      GoTo(kSearching);
    } else {
      EndWait(dispatcher, m, true);
    }
  } else if (State() == Online::kFailed || WaitedFor(kConnectTimeout)) {
    ITC_LOG_WARN("multiplayer: no connection to the server (failure {})", int(WhyFailed()));
    EndWait(dispatcher, m, false);
  }
}

void SearchingPage(uint32_t dispatcher, NetMachine m) {
  switch (SearchProgress()) {
    case Progress::kDone: {
      const uint32_t results = Load(kSearchResults);
      const uint32_t count = results != 0 ? Load(results) : 0;
      ITC_LOG_INFO("multiplayer: quick match found {} matches", count);
      EndWait(dispatcher, m, count != 0);
      break;
    }
    case Progress::kBusy:
      if (!WaitedFor(kSearchTimeout)) {
        break;
      }
      [[fallthrough]];
    default:
      ITC_LOG_WARN("multiplayer: the quick match's search failed");
      EndWait(dispatcher, m, false);
      break;
  }
}

void JoiningPage(uint32_t dispatcher, NetMachine m) {
  switch (HostOrJoinProgress()) {
    case Progress::kDone: EndWait(dispatcher, m, true); break;
    case Progress::kBusy:
      if (!WaitedFor(kJoinTimeout)) {
        break;
      }
      LeaveSession();  // an answer that still comes must not put us in the match
      [[fallthrough]];
    default:
      ITC_LOG_WARN("multiplayer: joining the quick match's session failed");
      EndWait(dispatcher, m, false);
      break;
  }
}

}  // namespace

std::u16string_view FailureText(Failure why) {
  switch (why) {
    case Failure::kNone: return {};
    case Failure::kNoServer: return u"The multiplayer server doesn't answer.";
    case Failure::kVersion: return u"The multiplayer server needs another version of the game.";
    case Failure::kFull: return u"The multiplayer server is full.";
    case Failure::kBadName: return u"The multiplayer server doesn't accept your player name.";
    case Failure::kNameTaken:
      return u"Your player name belongs to someone else on this server. Choose another one in "
             u"the settings.";
    case Failure::kElsewhere: return u"You logged in from another copy of the game.";
    case Failure::kKeyFile: return u"The file multiplayer.key can't be read or made.";
    case Failure::kLost: return u"The connection to the multiplayer server was lost.";
  }
  return {};
}

void Open(uint32_t machine) {
  const NetMachine m(machine);
  if (m.loaded() == 0) {
    m.set_state(1);
    return;
  }
  GoTo(kTypePage);
  m.set_state(4);
}

void Start(uint32_t machine, uint32_t sp, const Calls& calls) {
  ITC_NATIVE_RUNNING("sub_82267CD0 BattleMenu::Start");
  const NetMachine m(machine);
  const Ui ui(calls, network_mode::Frame(sp, 160));
  const uint32_t stage = Stage();
  if (Load(Load(stage) + 16) == 0) {  // no model claimed yet
    ui.Call(kStageMakeModel, stage, ui.Call(kModelBlockOf, OwnCarModel()), 1);
  }
  SetCarPending(m, true);

  // The background, and the stand hidden until the car is there.
  if (!ui.Playing(0)) {
    ui.Loop(0);
  }
  ui.Show(0);
  for (const uint32_t node : {1, 2, 10}) {
    ui.Hide(node);
  }
  ui.Texture(4, 0);
  ui.Texture(5, 0);
  ui.Texture(6, 1);
  ui.Texture(7, 1);
  ui.Call(kStageSetDrawWord, stage, 0);
  ui.Call(kStageDraw, stage, 0, 1);
  ui.Call(kStageCommand, stage, 14);
  if (!ui.Playing(kGarageHidden)) {
    ui.PlayAfter(86);
    ui.Loop(kGarageHidden);
  }

  SetActive(m, true);
  SetExiting(m, false);
  SetWaitOver(m, false);
  m.set_back(0);
  m.set_race(0);
  m.set_again(0);
  m.set_interrupted(0);
  // The connection may have been lost since the mode select.
  GoOnline();
  if (G::screen6_word() == 1) {
    const uint32_t item = Load(kChosenItem);
    ResetMenu(LastModeItem(), item <= LastModeItem() ? item : 0);
    GoThrough(kModeIntro, kModePage, kModeCursor);
  } else {
    ResetMenu(kExitRow, kRankedRow);
    GoThrough(kTypeIntro, kTypePage, kTypeCursor);
  }
}

void Update(uint32_t machine, uint32_t sp, const Calls& calls) {
  ITC_NATIVE_RUNNING("sub_82267A48 BattleMenu::Update");
  // Room for a car (as big as in the original's frame) above the callees'.
  const uint32_t frame = network_mode::Frame(sp, 4064);
  const Ui ui(calls, frame);
  const PageObject pages = Pages();
  const uint32_t step = pages.step();
  if (step != kNone) {
    if (pages.step_started() == 0) {
      Begin(ui, step);
      pages.set_step_started(1);
    }
    const bool playing = ui.Run();
    if (Ended(step, playing)) {
      const uint32_t then = pages.queued_step();
      pages.set_step(then);
      if (then == kNone) {
        pages.set_page(pages.next_page());
      } else {
        pages.set_queued_step(kNone);
        pages.set_unknown_20(0);
      }
      pages.set_step_started(0);
    }
  } else if (pages.page() != kLeave) {
    ui.Run();
  }
  DrawStand(NetMachine(machine), ui, frame + 96);
}

void Draw(uint32_t machine, uint32_t dispatcher, uint32_t sp, const Calls& calls) {
  ITC_NATIVE_RUNNING("sub_82268720 BattleMenu::Draw");
  const NetMachine m(machine);
  if (m.back() == 1) {
    return;
  }
  const uint32_t page = Pages().page();
  if (!Active(m)) {
    if (WaitOver(m) || !WaitBoxUp(m)) {
      return;
    }
    switch (page) {
      case kConnecting: ConnectingPage(dispatcher, m); break;
      case kSearching: SearchingPage(dispatcher, m); break;
      case kJoining: JoiningPage(dispatcher, m); break;
      default: break;
    }
    return;
  }
  const Ui ui(calls, network_mode::Frame(sp, 160));
  switch (page) {
    case kTypePage: TypePage(dispatcher, m, ui); break;
    case kModePage: ModePage(dispatcher, m, ui); break;
    case kAskToJoin:
      Store(kQuestionResult, 0);
      PostRing(dispatcher, kOpenJoinQuestion);
      SetActive(m, false);
      break;
    case kJoin:
      JoinStart(0);
      Wait(dispatcher, m, kWaitConnecting, kJoining);
      break;
    case kNoSession:
    case kNoConnection:
      G::set_dialog12_reason(page == kNoSession ? kMessageNoSession : kMessageNoConnection);
      PostRing(dispatcher, kOpenMessage);
      SetActive(m, false);
      break;
    case kLeave: PostRing(dispatcher, kUnload); break;
    default: break;
  }
}

void DialogClosed(uint32_t machine, uint32_t sp, const Calls& calls) {
  ITC_NATIVE_RUNNING("sub_82267EA0 BattleMenu::DialogClosed");
  const NetMachine m(machine);
  const Ui ui(calls, network_mode::Frame(sp, 160));
  const uint32_t page = Pages().page();
  const bool yes = AnsweredYes(m);
  const auto back_to_modes = [] { GoThrough(kAfterDialog, kModePage); };
  SetActive(m, true);
  SetWaitOver(m, false);
  if (m.back() == 1 || m.again() == 1 || m.race() == 1 || m.interrupted() == 1) {
    // The mode is being left: only the pages with nothing behind them move.
    if (page == kAskToJoin || page == kNoSession || page == kNoConnection) {
      back_to_modes();
    }
    return;
  }
  switch (page) {
    case kTypePage:
      if (yes) {
        SetExiting(m, true);
        GoThrough(kFadeAway, kLeave);
      } else {
        ui.Show(0);
        for (const uint32_t node : {1, 2, 10}) {
          ui.Hide(node);
        }
        ui.Texture(4, 0);
        ui.Texture(5, 0);
      }
      break;
    case kConnecting:
      if (yes) {
        GoThrough(kFadeAway, kLeave);
      } else {
        GoTo(kNoConnection);
      }
      break;
    case kSearching:
      if (yes) {
        GoTo(kAskToJoin);
      } else {
        GoTo(State() == Online::kYes ? kNoSession : kNoConnection);
      }
      break;
    case kAskToJoin:
      if (yes) {
        GoThrough(kAfterDialog, kJoin);
      } else {
        back_to_modes();
      }
      break;
    case kJoining:
      if (yes) {
        GoThrough(kFadeAway, kLeave);
      } else {
        GoTo(kNoConnection);
      }
      break;
    case kNoSession:
    case kNoConnection:
      GoOnline();  // tries again if that was the trouble
      back_to_modes();
      break;
    default: break;
  }
}

void Unload(uint32_t sp, const Calls& calls) {
  Ui(calls, network_mode::Frame(sp, 160)).FinishAll();
}

void Unloaded(uint32_t machine, uint32_t dispatcher) {
  ITC_NATIVE_RUNNING("sub_82265CE8 BattleMenu::Unloaded");
  const NetMachine m(machine);
  const uint32_t came_from_menu = G::screen1_data().address + 8;
  uint32_t open = kOpenLobby;
  if (m.again() != 1) {
    if (Exiting(m)) {
      Store(came_from_menu, 1);
      G::set_sign_in_live_check(1);
      open = kOpenModeSelect;
    } else if (Menu().cursor() == kCarSelect) {
      Store(came_from_menu, 0);
      open = kOpenCarSelect;
    } else if (Menu().cursor() == kLeaderboard) {
      open = kOpenBoard;
    }
  }
  PostRing(dispatcher, open);
  m.set_state(9);
}

}  // namespace multiplayer::battle_menu
