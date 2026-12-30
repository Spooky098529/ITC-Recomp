// The session screen's lobby and its frame. In place of the original's packets
// (docs/networking/menu-and-lobby.md, "Host lobby" and "Guest lobby"), what
// the opponent did comes from session.h, and the race starts on both sides
// when the server says so.

#include "multiplayer/screens/lobby.h"

#include <algorithm>
#include <chrono>
#include <optional>

#include "base/log.h"
#include "multiplayer/screens/lobby_internal.h"
#include "multiplayer/session.h"
#include "network_mode/internal.h"
#include "ui_movies/game.h"
#include "ui_movies/ui_movies.h"

namespace multiplayer::screens {

namespace {

using Clock = std::chrono::steady_clock;

constexpr uint32_t kMovie = 39;
constexpr uint32_t kMenuStep = 0x82186568;
constexpr uint32_t kMenuStepList = 0x821CE1D0;
constexpr uint32_t kMenuPressed = 0x821864C8;
constexpr uint32_t kMenuSoundPlay = 0x821103F0;
// The lobby's two panels: (machine, own player, shown). The guest sees the
// host on the left and itself on the right.
constexpr uint32_t kLeftPanel = 0x8226BCB8;
constexpr uint32_t kRightPanel = 0x8226EEC8;
constexpr uint32_t kRulesPanel = 0x8226BBB8;
constexpr uint32_t kShowOnePlayer = 0x82270A80;   // the background's halves
constexpr uint32_t kShowTwoPlayers = 0x82270BF8;
constexpr uint32_t kSetUpRace = 0x82269018;
constexpr uint32_t kHideNode = 0x8211AC48;  // (movie, scene, node)

constexpr uint32_t kSessionError = 0x826C7878;
constexpr uint32_t kCourseRule = 0x826C727C;
constexpr uint32_t kWinsRule = 0x826C7280;
constexpr uint32_t kPeersRating = 0x826C6630 + 4;
// The opponent, for the screens after the race.
constexpr uint32_t kRememberedName = 0x828160F0;  // 16 bytes
constexpr uint32_t kRememberedId = 0x82816100;
constexpr uint32_t kRememberedPoints = 0x82816108;
// The original's queue of packets to send: still filled by the screen's Start.
constexpr uint32_t kSendQueue[] = {0x8281612C, 0x82816130, 0x82816134, 0x82816138, 0x8281613C};

constexpr uint32_t kUnavailableGray = 179;  // the original's

// How long the host waits for the server to start the race before the menu
// works again. A start refused shows at once: the guest isn't ready any more.
constexpr auto kStartWait = std::chrono::seconds(5);
std::optional<Clock::time_point> start_asked;
uint32_t raced = 0;  // the last race gone to

bool SessionEnded() { return !InSession() || guest::LoadU32(kSessionError) != 0; }

// The server started a race that wasn't gone to yet.
bool NewRace() { return RaceIsSet() && Race() != raced; }

bool OpponentReady() { return OpponentIsHere() && OpponentIsReady() && OpponentsCarIsHere(); }

// "Session was ended.", then out to the battle's menu.
void EndLobby(const Screen& s) {
  ITC_LOG_INFO("multiplayer: the session ended in the lobby");
  LeaveSession();
  guest::StoreU32(kSessionError, 0);
  start_asked.reset();
  s.GoTo(kPageEnded);
  s.Call(kShowOnePlayer, {s.machine});
}

void ToRace(const Screen& s) {
  raced = Race();
  const net::Player& opponent = Opponent();
  for (uint32_t i = 0; i < 16; i++) {
    guest::StoreU8(kRememberedName + i,
                   i < 15 && i < opponent.name.size() ? uint8_t(opponent.name[i]) : 0);
  }
  guest::StoreU64(kRememberedId, opponent.id);
  guest::StoreU32(kRememberedPoints, opponent.record.points);
  start_asked.reset();
  s.GoThrough(kStepFadeOut, kPageRace);
}

void ToCarSelect(const Screen& s) {
  s.Set(kToCarSelect, 1);
  s.GoThrough(kStepFadeOut, kPageLeave);
}

// Dialog 13's question `text`; its answer comes back through sub_8226D0A0.
void AskToLeave(const Screen& s, uint32_t text) {
  G::set_dialog13_reason(text);
  s.Post(kMessageAsk);
  s.Set(kInputActive, 0);
}

// Dialog 12's message `text`.
void Tell(const Screen& s, uint32_t text) {
  G::set_dialog12_reason(text);
  s.Post(kMessageTell);
  s.Set(kInputActive, 0);
}

// What the opponent did since the host's screen last showed it, one change a
// frame.
void ShowOpponent(const Screen& s) {
  const bool shown = s.Get(kOpponentShown) == 1;
  const bool ready_shown = s.Get(kReadyShown) == 1;
  if (!OpponentIsHere()) {
    if (shown) {
      s.Set(kOpponentShown, 0);
      s.Set(kReadyShown, 0);
      if (ready_shown) {
        s.GoThrough(kStepOpponentNotReady, kPageHost, kStepOpponentLeft);
      } else {
        s.GoThrough(kStepOpponentLeft, kPageHost);
      }
      s.Call(kShowOnePlayer, {s.machine});
    }
  } else if (!shown) {
    s.Set(kOpponentShown, 1);
    s.Call(kShowTwoPlayers, {s.machine});
    s.GoThrough(kStepOpponentJoined, kPageHost);
  } else if (OpponentReady() != ready_shown) {
    s.Set(kReadyShown, ready_shown ? 0 : 1);
    s.GoThrough(ready_shown ? kStepOpponentNotReady : kStepOpponentReady, kPageHost);
  }
}

void OpenRules(const Screen& s) {
  // The rules as they are: the original kept a change that was turned down.
  s.Set(kCourse, std::min<uint32_t>(guest::LoadU32(kCourseRule), net::kAnyCourse));
  const uint32_t wins = guest::LoadU32(kWinsRule);
  s.Set(kMatchPoints, std::clamp<uint32_t>(wins, 1, net::kMostWinsNeeded) - 1);
  s.SetList(3, 6, 0, 177, 136, 135);
  s.GoThrough(kStepRulesOpen, kPageRules, kStepShowCursor);
  s.ResetMenu(2);
}

void RunPage(const Screen& s, uint32_t page) {
  if (s.Get(kInputActive) == 1) {
    switch (page) {
      case kPageCriteria: return CriteriaPage(s);
      case kPageCreate: return CreatePage(s);
      case kPageRules: return RulesPage(s);
      case kPageResults: return ResultsPage(s);
      case kPageHost: return HostPage(s);
      case kPageGuest: return GuestPage(s);
      case kPageGuestReady: return GuestReadyPage(s);
      case kPageJoin: return JoinPage(s);
      case kPageEnded: return Tell(s, 5);         // "Session was ended."
      case kPageNoneFound:
        // "Unable to connect to session." when the server didn't answer, or
        // "Unable to find a session."
        return Tell(s, SearchProgress() == Progress::kFailed ? 4 : 2);
      case kPageCreateFailed: return Tell(s, 3);  // "Failed to create session."
      case kPageJoinFailed: return Tell(s, 4);    // "Unable to connect to session."
      case kPageRace: return RacePage(s);
      case kPageLeave: return s.Post(kMessageUnload);
    }
    return;
  }
  switch (page) {
    case kPageBegin: return BeginPage(s);
    case kPageSearch: return SearchPage(s);
    case kPageSearching: return SearchingPage(s);
    case kPageMakeSession: return MakeSessionPage(s);
    case kPageCreating: return EnteringPage(s);
    case kPageJoining: return EnteringPage(s);
  }
}

uint32_t Movie(uint32_t id = kMovie) {
  return guest::LoadU32(ui_movies::PairsFindKey(ui_movies::kMovieTable, id));
}

// ShowRecord on the player's panel at (scene, node).
void ShowPanelRecord(uint32_t scene, uint32_t node) {
  const uint32_t panel = ui_movies::FindNode(Movie(), scene, node);
  if (panel != 0) {
    ShowRecord([&](uint32_t part) { return ui_movies::Child(panel, part); });
  }
}

}  // namespace

// --- Screen ---

uint32_t Screen::Call(uint32_t function, std::initializer_list<uint32_t> values) const {
  lifted::Args args;
  args.r1 = r1;
  args.r13 = r13;
  std::ranges::copy(values, args.r);
  return uint32_t(lifted::Call(function, args).r3);
}

void Screen::Post(Message message) const { network_mode::PostRing(dispatcher, message); }

void Screen::Play(Cue cue) const { Call(kMenuSoundPlay, {cue}); }

void Screen::StepMenu() const { Call(kMenuStep, {menu().address}); }

void Screen::StepList() const { Call(kMenuStepList, {menu().address}); }

bool Screen::Pressed(Button button) const {
  return Call(kMenuPressed, {menu().address, button}) != 0;
}

int Screen::Sideways() const { return menu().moved() != 0 ? 0 : menu().side(); }

void Screen::SetCursor(uint32_t item) const {
  menu().set_previous(menu().cursor());
  menu().set_cursor(item);
}

void Screen::ResetMenu(uint32_t last_item) const {
  const auto m = menu();
  m.set_first_item(0);
  m.set_last_item(last_item);
  m.set_wraps(1);
  m.set_cursor(0);
  m.set_previous(0);
  m.set_moved(0);
  m.set_wrapped(0);
  m.set_visible_row(0);
  m.set_previous_row(0);
  m.set_side(0);
  m.set_player(0);
  m.set_up_down_locked(0);
  m.set_left_right_steps(0);
  m.set_shoulders_step(0);
}

void Screen::GoTo(Page page) const {
  const auto pages = G::screen7_pages();
  if (pages.page() != page) {
    pages.set_previous_page(pages.page());
  }
  pages.set_page(page);
  pages.set_step(kNoStep);
  pages.set_queued_step(kNoStep);
}

void Screen::GoThrough(Step step, Page page, uint32_t queued) const {
  const auto pages = G::screen7_pages();
  if (pages.page() != page) {
    pages.set_previous_page(pages.page());
  }
  pages.set_page(kNoPage);
  pages.set_next_page(page);
  pages.set_step(step);
  pages.set_queued_step(queued);
}

void Screen::SetList(uint32_t items, uint32_t scene, uint32_t node, uint32_t animations,
                     uint32_t down, uint32_t up) const {
  Set(kItems, items);
  Set(kCursorScene, scene);
  Set(kCursorNode, node);
  Set(kCursorChild, 0);
  Set(kItemAnimations, animations);
  Set(kDownAnimation, down);
  Set(kUpAnimation, up);
}

void Screen::WaitOn(WaitText text, Page page) const {
  G::set_dialog10_word(text);
  Post(kMessageWaitBox);
  GoTo(page);
  Set(kInputActive, 0);
  Set(kWaitDone, 0);
}

void Screen::EndWait(bool good) const {
  Post(kMessageCloseDialog);
  Post(good ? kMessageYes : kMessageNo);
  Set(kWaitDone, 1);
}

void Screen::Gray(uint32_t scene, uint32_t node, uint32_t child) const {
  const uint32_t at = ui_movies::Child(ui_movies::FindNode(Movie(), scene, node), child);
  for (const uint32_t color : {56, 60, 64}) {
    guest::StoreU32(at + color, kUnavailableGray);
  }
}

// --- The lobby ---

// Items: battle, change rules, car select, game invite (never available), exit.
void HostPage(const Screen& s) {
  enum Item : uint32_t { kBattle, kChangeRules, kCarSelect, kInvite, kExit };
  if (SessionEnded()) {
    return EndLobby(s);
  }
  s.StepMenu();
  s.Call(kLeftPanel, {s.machine, 1, 1});
  if (OpponentIsHere()) {
    s.Call(kRightPanel, {s.machine, 0, 1});
  }
  if (start_asked) {
    if (NewRace()) {
      return ToRace(s);
    }
    if (!OpponentReady() || Clock::now() - *start_asked > kStartWait) {
      ITC_LOG_INFO("multiplayer: the race didn't start: {}",
                   OpponentReady() ? "no answer" : "the opponent isn't ready any more");
      start_asked.reset();
    }
  }
  const auto menu = s.menu();
  if (menu.moved() != 0) {
    s.Play(kCueMove);
    s.GoThrough(kStepLobbyCursor, kPageHost);
  } else if (!start_asked && s.Pressed(kButtonA)) {
    switch (menu.cursor()) {
      case kBattle:
        if (s.Get(kReadyShown) == 1 && OpponentReady()) {
          s.Play(kCueAccept);
          start_asked = Clock::now();
          StartRace();
        } else {
          s.Play(kCueRefused);
        }
        break;
      case kChangeRules:
        s.Play(kCueAccept);
        OpenRules(s);
        break;
      case kCarSelect:
        s.Play(kCueAccept);
        ToCarSelect(s);
        break;
      case kExit:
        s.Play(kCueAccept);
        AskToLeave(s, 1);
        break;
      default:
        s.Play(kCueRefused);
    }
  } else if (!start_asked && s.Pressed(kButtonB)) {
    s.Play(kCueBack);
    if (menu.cursor() != kExit) {
      s.SetCursor(kExit);
      s.GoThrough(kStepShowLobbyCursor, kPageHost);
    }
  } else {
    ShowOpponent(s);
  }
}

// Items: course, match points, yes or no.
void RulesPage(const Screen& s) {
  constexpr uint32_t kConfirm = 2;
  constexpr uint32_t kChangeRulesItem = 1;  // of the host's menu
  s.StepMenu();
  const auto menu = s.menu();
  const auto step = [&](Word word, int way, uint32_t count) {
    const uint32_t value = std::min(s.Get(word), count - 1);
    s.Set(word, way > 0 ? std::min(value + 1, count - 1) : value - (value > 0 ? 1 : 0));
  };
  const auto to_confirm = [&](uint32_t answer) {
    s.Set(kRulesConfirm, answer);
    s.SetCursor(kConfirm);
    s.GoThrough(kStepRulesCursor, kPageRules);
  };
  if (const int way = s.Sideways()) {
    s.Play(kCueMove);
    switch (menu.cursor()) {
      case 0: step(kCourse, way, net::kAnyCourse + 1); break;
      case 1: step(kMatchPoints, way, net::kMostWinsNeeded); break;
      case kConfirm: step(kRulesConfirm, way, 2); break;
    }
    s.GoThrough(way < 0 ? kStepRulesLess : kStepRulesMore, kPageRules);
  } else if (s.Pressed(kButtonA)) {
    s.Play(kCueAccept);
    if (menu.cursor() != kConfirm) {
      to_confirm(0);
      return;
    }
    if (s.Get(kRulesConfirm) == 0 && InSession()) {
      net::Rules rules = ChosenRules(s);
      rules.ranked = IsRanked() ? 1 : 0;  // it stays what it was made as
      ChangeRules(rules);
    }
    s.SetList(5, 8, 1, 210, 221, 220);
    s.GoThrough(kStepRulesClose, kPageHost, kStepShowLobbyCursor);
    s.ResetMenu(4);
    s.SetCursor(kChangeRulesItem);
  } else if (s.Pressed(kButtonB)) {
    s.Play(kCueBack);
    if (menu.cursor() != kConfirm || s.Get(kRulesConfirm) != 1) {
      to_confirm(1);
    }
  } else if (menu.moved() != 0) {
    s.Play(kCueMove);
    s.GoThrough(kStepRulesCursor, kPageRules);
  }
}

// Items: ready, car select, exit.
void GuestPage(const Screen& s) {
  enum Item : uint32_t { kReady, kCarSelect, kExit };
  if (SessionEnded() && s.Get(Word(9632)) == 0) {  // 9632: the mode starts again
    return EndLobby(s);
  }
  s.StepMenu();
  s.Call(kRightPanel, {s.machine, 1, 1});
  s.Call(kLeftPanel, {s.machine, 0, 1});
  s.Call(kRulesPanel, {s.machine});
  // The host may have started just as "ready" was taken back.
  if (NewRace()) {
    return ToRace(s);
  }
  const auto menu = s.menu();
  if (menu.moved() != 0) {
    s.Play(kCueMove);
    s.GoThrough(kStepLobbyCursor, kPageGuest);
  } else if (s.Pressed(kButtonA)) {
    if (menu.cursor() == kReady) {
      // Sent now, not after the animation: a change of the host's that comes
      // meanwhile then takes it back. Refused without the host's car.
      SetReady(true);
      if (!OpponentIsReady()) {  // the guest's, on both sides
        return s.Play(kCueRefused);
      }
      s.Play(kCueAccept);
      return s.GoThrough(kStepReady, kPageGuestReady);
    }
    s.Play(kCueAccept);
    if (menu.cursor() == kCarSelect) {
      ToCarSelect(s);
    } else if (menu.cursor() == kExit) {
      AskToLeave(s, 2);
    }
  } else if (s.Pressed(kButtonB)) {
    s.Play(kCueBack);
    if (menu.cursor() != kExit) {
      s.SetCursor(kExit);
      s.GoThrough(kStepShowLobbyCursor, kPageGuest);
    }
  }
}

// Ready, and waiting for the host to start. B takes it back, and so do new
// rules or a new car from the host: the guest agrees to those first.
void GuestReadyPage(const Screen& s) {
  if (SessionEnded()) {
    return EndLobby(s);
  }
  s.Call(kRightPanel, {s.machine, 1, 1});
  s.Call(kLeftPanel, {s.machine, 0, 1});
  s.Call(kRulesPanel, {s.machine});
  if (NewRace()) {
    return ToRace(s);
  }
  if (s.Pressed(kButtonB)) {
    s.Play(kCueBack);
    SetReady(false);
  } else if (OpponentIsReady()) {
    return;
  } else {
    ITC_LOG_INFO("multiplayer: the host changed the match: not ready any more");
    s.Play(kCueBack);
  }
  s.GoThrough(kStepNotReady, kPageGuest);
}

void RacePage(const Screen& s) {
  s.Post(kMessageUnload);
  s.Call(kSetUpRace);
  const schema::NetMachine machine(s.machine);
  machine.set_state(10);
  machine.set_race(1);
  guest::StoreU32(kPeersRating, 0xFFFFFFFF);
}

// --- The question before joining ---

void JoinDialogShowRecord() {
  constexpr uint32_t kJoinMovie = 41;
  const uint32_t movie = Movie(kJoinMovie);
  if (movie != 0) {
    ShowRecord([&](uint32_t part) { return ui_movies::FindNode(movie, 8, part); });
  }
}

// --- The frame ---

void SessionScreenDraw(uint32_t machine, uint32_t dispatcher, const lifted::Args& args) {
  const Screen s{machine, dispatcher, args.r1, args.r13};
  for (const uint32_t word : kSendQueue) {
    guest::StoreU32(word, 0);
  }
  if (!RaceIsSet()) {
    raced = 0;  // another session's races may count from the same number
  }
  if (s.Get(kSeen) == 0) {
    // Back from the car select or a race.
    s.Set(kSeen, 1);
    start_asked.reset();
    if (InSession()) {
      if (RaceIsSet() && !NewRace()) {
        BackToLobby();  // the server hides the match until then
      }
      SendOwnCar();
    }
  }
  const auto pages = G::screen7_pages();
  const uint32_t page = pages.page();
  const uint32_t shown = page == kNoPage ? pages.next_page() : page;
  // "X: gamer card", the Xbox's own screen: after B in the results.
  if (shown == kPageResults) {
    s.Call(kHideNode, {Movie(), 1, 2});
  } else if (shown == kPageHost || shown == kPageGuest || shown == kPageGuestReady) {
    s.Call(kHideNode, {Movie(), 1, 1});
  }
  if (shown == kPageCreate) {
    s.Gray(5, 0, 7);  // private session
  } else if (shown == kPageHost || shown == kPageRules) {
    s.Gray(8, 1, 8);  // game invite
  }
  static uint32_t logged = kNoPage;
  if (page != kNoPage && page != logged) {
    logged = page;
    ITC_LOG_INFO("multiplayer: session screen, page {}", page);
  }
  RunPage(s, page);
  // After the page: the lobby's fills in the panels, and hides these again.
  if (shown == kPageResults) {
    ShowPanelRecord(7, 4);
  } else if (shown == kPageHost || shown == kPageRules || shown == kPageGuest ||
             shown == kPageGuestReady) {
    ShowPanelRecord(8, 12);  // the host's
    ShowPanelRecord(8, 19);
  }
}

}  // namespace multiplayer::screens
