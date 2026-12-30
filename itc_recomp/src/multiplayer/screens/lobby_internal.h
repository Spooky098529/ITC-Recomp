// What the battle's session screen (the mode's machine for search, creating
// and the lobby, "screen 7" in docs/networking/menu-and-lobby.md) shares
// between its pages: search.cpp and lobby.cpp only. Its transitions and
// panels are still the original's (src/lifted/), called by address.

#pragma once

#include <cstdint>
#include <initializer_list>
#include <string_view>

#include "guest.h"
#include "lifted/lifted.h"
#include "multiplayer/net/messages.h"
#include "schema/menu_helpers.h"
#include "schema/network_mode.h"
#include "ui_movies/game.h"

namespace multiplayer::screens {

using G = schema::NetworkModeGlobals;

// The pages, by the original's numbers: the transitions and the dialogs'
// answers (sub_8226D0A0) still pick them by these.
enum Page : uint32_t {
  kPageCriteria = 0,
  kPageCreate = 1,
  kPageRules = 2,
  kPageResults = 3,
  kPageHost = 4,
  kPageGuest = 5,
  kPageGuestReady = 6,
  kPageBegin = 7,  // waited for the own stats; now only passes on
  kPageSearching = 8,
  kPageCreating = 9,
  kPageJoining = 10,
  kPageSearch = 11,
  kPageMakeSession = 12,
  kPageJoin = 13,
  kPageEnded = 14,
  kPageNoneFound = 15,
  kPageCreateFailed = 16,
  kPageJoinFailed = 17,
  kPageRace = 18,
  kPageLeave = 19,
  kNoPage = 0xFFFFFFFF,
};

// The transitions the pages start.
enum Step : uint32_t {
  kStepShowCursor = 1,
  kStepCursor = 2,  // the criteria's and the settings'
  kStepMore = 3,
  kStepLess = 4,
  kStepRulesCursor = 6,
  kStepRulesMore = 7,
  kStepRulesLess = 8,
  kStepResultsToCriteria = 11,
  kStepResultsCursor = 12,
  kStepShowLobbyCursor = 17,
  kStepLobbyCursor = 18,
  kStepReady = 19,
  kStepNotReady = 20,
  kStepOpponentReady = 21,
  kStepOpponentNotReady = 22,
  kStepOpponentJoined = 23,
  kStepOpponentLeft = 24,
  kStepRulesOpen = 26,
  kStepRulesClose = 27,
  kStepFadeOut = 28,
  kNoStep = 0xFFFFFFFF,
};

// The mode's messages (menu-and-lobby.md, "The shared shape").
enum Message : uint32_t {
  kMessageWaitBox = 16,
  kMessageAskJoin = 17,
  kMessageTell = 18,
  kMessageAsk = 19,
  kMessageUnload = 27,
  kMessageCloseDialog = 37,
  kMessageYes = 39,
  kMessageNo = 40,
};
enum WaitText : uint32_t { kWaitSearching = 3, kWaitCreating = 4, kWaitJoining = 5 };

enum Button : uint32_t { kButtonA = 159, kButtonB = 158, kButtonY = 157 };
enum Cue : uint32_t { kCueAccept = 0, kCueBack = 2, kCueRefused = 3, kCueMove = 4 };

// The machine's own words, from +9640.
enum Word : uint32_t {
  kListTop = 9640,
  kInputActive = 9644,
  kWaitDone = 9648,
  kItems = 9656,         // for the transitions: the list and its animations
  kCursorScene = 9660,
  kCursorNode = 9664,
  kCursorChild = 9668,
  kItemAnimations = 9672,
  kDownAnimation = 9676,
  kUpAnimation = 9680,
  kRankChoice = 9684,
  kCourse = 9688,
  kMatchPoints = 9692,   // 0 to 2: that plus one wins; 3 any (searching)
  kPrivate = 9696,
  kRulesConfirm = 9700,  // 0 yes, 1 no
  kResultCount = 9704,
  kOpponentShown = 9708,
  kSearchedAgain = 9712,
  kReadyShown = 9716,
  kToCarSelect = 9720,
  kSeen = 9728,          // 0 until the screen's first frame
};
constexpr uint32_t kMatchPointsAny = 3;

// One frame of the screen: its machine, the mode's dispatcher and the
// registers calls into lifted code need.
struct Screen {
  uint32_t machine;
  uint32_t dispatcher;
  uint64_t r1;
  uint64_t r13;

  uint32_t Get(Word word) const { return guest::LoadU32(machine + word); }
  void Set(Word word, uint32_t value) const { guest::StoreU32(machine + word, value); }

  // A function of the game's by address, with r3 on.
  uint32_t Call(uint32_t function, std::initializer_list<uint32_t> values = {}) const;
  void Post(Message message) const;
  void Play(Cue cue) const;

  // The menu, after this frame's StepMenu (or the long list's).
  schema::FrontEndMenu menu() const { return G::screen7_menu(); }
  void StepMenu() const;
  void StepList() const;
  bool Pressed(Button button) const;
  int Sideways() const;  // -1 left, 1 right, 0 neither
  void SetCursor(uint32_t item) const;
  void ResetMenu(uint32_t last_item) const;

  // Runs `page` from the next frame; or `step` first, then `queued` (if any).
  void GoTo(Page page) const;
  void GoThrough(Step step, Page page, uint32_t queued = kNoStep) const;

  // Which of the movie's animations the list's transitions use.
  void SetList(uint32_t items, uint32_t scene, uint32_t node, uint32_t animations, uint32_t down,
               uint32_t up) const;
  // The wait box (dialog 10), then `page` with its input off.
  void WaitOn(WaitText text, Page page) const;
  // A wait's end: the box closes, and the dialogs' handler goes on by this.
  void EndWait(bool good) const;
  // An item that can't be chosen, drawn as the original draws one.
  void Gray(uint32_t scene, uint32_t node, uint32_t child) const;
};

// A panel with a player's points, average and wins: `node(i)` is its part i.
// The original hid the numbers and grayed their labels in player matches; here
// they're the player's ranked record, shown in both.
template <class Node>
void ShowRecord(const Node& node) {
  constexpr uint32_t kVisible = 80;
  constexpr uint32_t kLabelColor = 1;  // the original's in ranked matches
  for (const uint32_t number : {7, 8, 9}) {
    if (const uint32_t at = node(number)) {
      guest::StoreU32(at + kVisible, 1);
    }
  }
  for (const uint32_t label : {10, 11, 12}) {
    if (const uint32_t at = node(label)) {
      ui_movies::SetColor(at, kLabelColor);
    }
  }
}

// search.cpp
void CriteriaPage(const Screen& s);
void CreatePage(const Screen& s);
void BeginPage(const Screen& s);
void SearchPage(const Screen& s);
void SearchingPage(const Screen& s);
void ResultsPage(const Screen& s);
void MakeSessionPage(const Screen& s);
void JoinPage(const Screen& s);
void EnteringPage(const Screen& s);
net::Rules ChosenRules(const Screen& s);  // course and match points, to host with

// lobby.cpp
void HostPage(const Screen& s);
void RulesPage(const Screen& s);
void GuestPage(const Screen& s);
void GuestReadyPage(const Screen& s);
void RacePage(const Screen& s);

}  // namespace multiplayer::screens
