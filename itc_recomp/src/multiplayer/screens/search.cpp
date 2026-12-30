// The session screen's search and creating: the criteria, the settings, the
// results and the waits. The original's went through Xbox Live
// (docs/networking/menu-and-lobby.md); here session.h asks the server, and
// gives up on it.

#include <algorithm>

#include "multiplayer/screens/lobby_internal.h"
#include "multiplayer/session.h"

namespace multiplayer::screens {

namespace {

constexpr uint32_t kSearchResults = 0x826C6AB0;
constexpr uint32_t kMatchType = 0x826C6E14;     // 0 ranked, 1 player match
constexpr uint32_t kChosenType = 0x82816110;
constexpr uint32_t kPrivateSession = 0x826C72E8;
constexpr uint32_t kPickedResult = 0x82816140;
constexpr uint32_t kChosenMode = 0x82816114;    // the battle menu's item
constexpr uint32_t kCreateSession = 2;

bool PlayerMatch() { return guest::LoadU32(kChosenType) == 1; }

// Left or right on a setting of `count` values: no wrap, and a sound also at
// the ends, as the original.
void Change(const Screen& s, Word word, int way, uint32_t count) {
  const uint32_t value = std::min(s.Get(word), count - 1);
  s.Play(kCueMove);
  if (way > 0 && value + 1 < count) {
    s.Set(word, value + 1);
  } else if (way < 0 && value > 0) {
    s.Set(word, value - 1);
  } else {
    s.Set(word, value);
  }
}

}  // namespace

net::Rules ChosenRules(const Screen& s) {
  net::Rules rules;
  rules.course = uint8_t(std::min<uint32_t>(s.Get(kCourse), net::kAnyCourse));
  rules.wins_needed = uint8_t(std::min<uint32_t>(s.Get(kMatchPoints) + 1, net::kMostWinsNeeded));
  rules.ranked = PlayerMatch() ? 0 : 1;
  return rules;
}

// Items: rank (ranked matches only), course, match points, search.
void CriteriaPage(const Screen& s) {
  constexpr uint32_t kSearchItem = 3;
  s.StepMenu();
  const auto menu = s.menu();
  if (PlayerMatch() && menu.cursor() == 0) {
    menu.set_cursor(menu.previous() == 1 ? kSearchItem : 1);
  }
  if (const int way = s.Sideways()) {
    switch (menu.cursor()) {
      case 0: Change(s, kRankChoice, way, 4); break;
      case 1: Change(s, kCourse, way, net::kAnyCourse + 1); break;
      case 2: Change(s, kMatchPoints, way, kMatchPointsAny + 1); break;
    }
    s.GoThrough(way < 0 ? kStepLess : kStepMore, kPageCriteria);
  } else if (s.Pressed(kButtonA)) {
    s.Play(kCueAccept);
    if (menu.cursor() == kSearchItem) {
      s.WaitOn(kWaitSearching, kPageBegin);
    } else {
      s.SetCursor(kSearchItem);
      s.GoThrough(kStepCursor, kPageCriteria);
    }
  } else if (s.Pressed(kButtonB)) {
    s.Play(kCueBack);
    s.GoThrough(kStepFadeOut, kPageLeave);
  }
  if (menu.moved() != 0) {
    s.Play(kCueMove);
    s.GoThrough(kStepCursor, kPageCriteria);
  }
}

// Items: course, match points, private session, create. A private session
// can't be joined without invites, so its setting stays off, grayed out.
void CreatePage(const Screen& s) {
  constexpr uint32_t kPrivateItem = 2;
  constexpr uint32_t kCreateItem = 3;
  s.StepMenu();
  const auto menu = s.menu();
  if (!PlayerMatch() && menu.cursor() == kPrivateItem) {
    menu.set_cursor(menu.previous() == kCreateItem ? 1 : kCreateItem);
  }
  if (const int way = s.Sideways()) {
    switch (menu.cursor()) {
      case 0: Change(s, kCourse, way, net::kAnyCourse + 1); break;
      case 1: Change(s, kMatchPoints, way, net::kMostWinsNeeded); break;
      case kPrivateItem: s.Play(kCueRefused); return;
    }
    s.GoThrough(way < 0 ? kStepLess : kStepMore, kPageCreate);
  } else if (s.Pressed(kButtonA)) {
    s.Play(kCueAccept);
    if (menu.cursor() == kCreateItem) {
      s.WaitOn(kWaitCreating, kPageBegin);
    } else {
      s.SetCursor(kCreateItem);
      s.GoThrough(kStepCursor, kPageCreate);
    }
  } else if (s.Pressed(kButtonB)) {
    s.Play(kCueBack);
    s.GoThrough(kStepFadeOut, kPageLeave);
  }
  if (menu.moved() != 0) {
    s.Play(kCueMove);
    s.GoThrough(kStepCursor, kPageCreate);
  }
}

// The original read the player's own record from Live here first.
void BeginPage(const Screen& s) {
  s.GoTo(guest::LoadU32(kChosenMode) == kCreateSession ? kPageMakeSession : kPageSearch);
}

void SearchPage(const Screen& s) {
  net::Search search;
  search.course = uint8_t(std::min<uint32_t>(s.Get(kCourse), net::kAnyCourse));
  const uint32_t points = s.Get(kMatchPoints);
  search.wins_needed = uint8_t(points >= kMatchPointsAny ? 0 : points + 1);
  search.other_cars = 0;  // what the original's custom match asked for
  if (!PlayerMatch()) {
    search.ranked = 1;
    // The item's order is Level's: any, close to me, higher, lower than me.
    search.level = net::Level(std::min<uint32_t>(s.Get(kRankChoice), uint32_t(net::Level::kLower)));
  }
  guest::StoreU32(kMatchType, guest::LoadU32(kChosenType));
  SearchStart(search);
  s.GoTo(kPageSearching);
  s.Set(kInputActive, 0);
  s.Set(kWaitDone, 0);
}

void SearchingPage(const Screen& s) {
  if (s.Get(kWaitDone) != 0) {
    return;
  }
  const Progress progress = SearchProgress();
  if (progress == Progress::kBusy) {
    return;
  }
  const uint32_t results = guest::LoadU32(kSearchResults);
  const uint32_t count =
      progress == Progress::kDone && results != 0 ? guest::LoadU32(results) : 0;
  s.Set(kResultCount, count);
  s.EndWait(count > 0);
}

// A joins, B back to the criteria, Y searches again. (X showed the host's
// gamer card.)
void ResultsPage(const Screen& s) {
  constexpr uint32_t kRowsShown = 7;
  if (s.Get(kResultCount) > kRowsShown) {
    s.StepList();
  } else {
    s.StepMenu();
  }
  const auto menu = s.menu();
  if (s.Pressed(kButtonA)) {
    s.Play(kCueAccept);
    guest::StoreU32(kPickedResult, menu.cursor());
    s.Set(kListTop, menu.visible_row());
    s.Post(kMessageAskJoin);
    s.ResetMenu(0);
    s.Set(kInputActive, 0);
  } else if (s.Pressed(kButtonB)) {
    s.Play(kCueBack);
    s.GoThrough(kStepResultsToCriteria, kPageCriteria, kStepShowCursor);
    s.ResetMenu(3);
    s.SetCursor(PlayerMatch() ? 1 : 0);
  } else if (s.Pressed(kButtonY)) {
    s.WaitOn(kWaitSearching, kPageBegin);
    s.Set(kSearchedAgain, 1);
  }
  if (menu.moved() != 0) {
    s.Play(kCueMove);
    s.GoThrough(kStepResultsCursor, kPageResults);
  }
}

void MakeSessionPage(const Screen& s) {
  guest::StoreU32(kMatchType, guest::LoadU32(kChosenType));
  guest::StoreU32(kPrivateSession, 0);
  HostStart(ChosenRules(s));
  s.GoTo(kPageCreating);
  s.Set(kInputActive, 0);
  s.Set(kWaitDone, 0);
}

void JoinPage(const Screen& s) {
  guest::StoreU32(kMatchType, guest::LoadU32(kChosenType));
  guest::StoreU32(kPrivateSession, 0);
  s.WaitOn(kWaitJoining, kPageJoining);
  JoinStart(guest::LoadU32(kPickedResult));
}

// Creating's wait and joining's: both end in the lobby.
void EnteringPage(const Screen& s) {
  if (s.Get(kWaitDone) != 0) {
    return;
  }
  const Progress progress = HostOrJoinProgress();
  if (progress == Progress::kBusy) {
    return;
  }
  const bool good = progress == Progress::kDone;
  if (!good) {
    LeaveSession();
  }
  s.EndWait(good);
}

}  // namespace multiplayer::screens
