// The battle's results after the race (the network mode's screen 9, UI movie
// 43): its start and its pages, in place of sub_82264B90 and sub_822657D8.
// The movie's steps and the dialogs' answers are still the lifted originals.
// From here the player goes back to the lobby for a rematch or leaves.
//
// Every match is a player match: a ranked one's exchange of points and its
// achievement check aren't here. Left out too: the player review and the
// gamer card, which were the Xbox's own screens, and the voice mark.

#include <initializer_list>

#include "base/log.h"
#include "guest.h"
#include "hooks/native_entry.h"
#include "multiplayer/race/results.h"
#include "multiplayer/session.h"
#include "network_mode/internal.h"
#include "schema/race_hud_machine.h"
#include "schema/race_screens_unseen.h"
#include "schema/race_states.h"
#include "ui_movies/game.h"
#include "vehicle_accessors/vehicle_accessors.h"

namespace multiplayer::race {

namespace {

using G = schema::NetworkModeGlobals;
using RaceGlobals = schema::RaceScreensUnseenGlobals;
using schema::NetMachine;
using schema::PageObject;

constexpr uint32_t kNone = 0xFFFFFFFFu;

// The original's functions this screen calls.
constexpr uint32_t kMusicPlay = 0x821063B0;
constexpr uint32_t kSoundPlay = 0x82175850;
constexpr uint32_t kMenuSoundPlay = 0x821103F0;
constexpr uint32_t kMenuStepList = 0x821CE1D0;
constexpr uint32_t kMenuPressed = 0x821864C8;
constexpr uint32_t kHideNode = 0x8211AC48;  // (movie, scene, node)
constexpr uint32_t kCarReset = 0x82110448;
constexpr uint32_t kMemcpy = 0x825A7410;
constexpr uint32_t kSetFrame = 0x822639C8;
constexpr uint32_t kSetLiveState = 0x8214B330;

constexpr uint32_t kMatchChoice = 0x82816110;   // the session menu's: 1, a player match
constexpr uint32_t kErrorText = 0x826C7878;     // set when the session was lost
constexpr uint32_t kSessionFlag = 0x826C6AE8;   // cleared at the start, as the original
constexpr uint32_t kOwnCar = 0x82816180;        // -> car select's data
constexpr uint32_t kAudioManager = 0x826C5C80;
constexpr uint32_t kWonMusic = 0x82006A48;      // "bgm_tmp_14"
constexpr uint32_t kLostMusic = 0x82006A84;     // "bgm_tmp_08"

constexpr uint32_t kMovie = 43;
constexpr uint32_t kAccept = 159;
constexpr uint32_t kBack = 158;

// The menu's rows. The original's second, the player review, is left out: the
// movie's steps (batch_038.cpp) put Exit's text and description there.
constexpr uint32_t kExit = 1;

// The pages and the movie's steps used here.
constexpr uint32_t kPageMenu = 0;
constexpr uint32_t kPageEnded = 1;
constexpr uint32_t kPageUnload = 2;
constexpr uint32_t kStepIntro = 0;
constexpr uint32_t kStepShowCursor = 1;
constexpr uint32_t kStepJumpCursor = 2;
constexpr uint32_t kStepMoveCursor = 3;
constexpr uint32_t kStepFadeOut = 5;

// The machine's own words.
struct Screen : NetMachine {
  using NetMachine::NetMachine;
  uint32_t Get(uint32_t offset) const { return guest::LoadU32(address + offset); }
  void Set(uint32_t offset, uint32_t value) const { guest::StoreU32(address + offset, value); }
  static constexpr uint32_t kInput = 9640;        // 0 while a dialog is open
  static constexpr uint32_t kAnswer = 9644;       // the dialog's
  static constexpr uint32_t kLeaving = 9648;      // to the session menu, not the lobby
  static constexpr uint32_t kPoints = 9652;       // earned; then the total and the average
  static constexpr uint32_t kTotal = 9656;
  static constexpr uint32_t kAverage = 9660;
  static constexpr uint32_t kRounds = 9664;
  static constexpr uint32_t kOwnWins = 9668;
  static constexpr uint32_t kOpponentWins = 9672;
  static constexpr uint32_t kVoid = 9676;
  static constexpr uint32_t kSession = 9680;      // the lobby can be gone back to
  static constexpr uint32_t kSoundsReady = 9684;
  static constexpr uint32_t kFading = 9688;
  static constexpr uint32_t kVoiceTicks = 9692;
};

// Calls the game's functions from a frame of its own, whose words from +80
// are their pointer arguments.
class Game {
 public:
  explicit Game(lifted::Regs& ctx) : ctx_(ctx), frame_(network_mode::Frame(ctx.r1.u32, 160)) {}

  uint32_t Call(uint32_t function, std::initializer_list<uint32_t> values) const {
    lifted::Args args;
    args.r1 = frame_;
    args.r13 = ctx_.r13.u64;
    size_t i = 0;
    for (const uint32_t value : values) {
      args.r[i++] = value;
    }
    return uint32_t(lifted::Call(function, args).r3);
  }
  // The audio manager's virtual function at `slot`.
  uint32_t CallAudio(uint32_t slot, std::initializer_list<uint32_t> values) const {
    const uint32_t manager = guest::LoadU32(kAudioManager);
    lifted::Args args;
    args.r1 = frame_;
    args.r13 = ctx_.r13.u64;
    args.r[0] = manager;
    size_t i = 1;
    for (const uint32_t value : values) {
      args.r[i++] = value;
    }
    return uint32_t(lifted::Call(guest::LoadU32(lifted::VtableWord(manager) + slot), args).r3);
  }
  // A word in the frame, by its address.
  uint32_t Word(uint32_t index, uint32_t value) const {
    const uint32_t at = frame_ + 80 + 4 * index;
    guest::StoreU32(at, value);
    return at;
  }
  void PlaySound(uint32_t bank, uint32_t sound) const {
    Call(kSoundPlay, {Word(0, bank), Word(1, sound)});
  }

 private:
  lifted::Regs& ctx_;
  uint32_t frame_;
};

PageObject Pages() { return PageObject(guest::LoadU32(G::screen9_pages_address())); }
schema::FrontEndMenu Menu() {
  return schema::FrontEndMenu(guest::LoadU32(G::screen9_menu_address()));
}

void SetMenu(uint32_t cursor, uint32_t previous, uint32_t moved) {
  const schema::FrontEndMenu menu = Menu();
  menu.set_cursor(cursor);
  menu.set_previous(previous);
  menu.set_moved(moved);
}

// Steps the movie, then `page`; `queued` is a step to run after it.
void StepTo(uint32_t step, uint32_t page, uint32_t queued = kNone) {
  const PageObject pages = Pages();
  if (pages.page() != page) {
    pages.set_previous_page(pages.page());
  }
  pages.set_step(step);
  pages.set_queued_step(queued);
  pages.set_next_page(page);
  pages.set_page(kNone);
}

void ShowPage(uint32_t page) {
  const PageObject pages = Pages();
  if (pages.page() != page) {
    pages.set_previous_page(pages.page());
  }
  pages.set_page(page);
  pages.set_step(kNone);
  pages.set_queued_step(kNone);
}

void ResetMenu() {
  const schema::FrontEndMenu menu = Menu();
  menu.set_first_item(0);
  menu.set_last_item(kExit);
  menu.set_wraps(1);
  SetMenu(0, 0, 0);
  menu.set_wrapped(0);
  menu.set_visible_row(0);
  menu.set_previous_row(0);
  menu.set_side(0);
  menu.set_player(0);
  menu.set_up_down_locked(0);
  menu.set_left_right_steps(0);
  menu.set_shoulders_step(0);
}

bool SessionIsHere() { return InSession() && guest::LoadU32(kErrorText) == 0; }

void Start(const Screen& screen, const Game& game) {
  const schema::RaceData race = RaceGlobals::race_data();
  const bool host = IsHost();
  uint32_t own_wins = 0;
  uint32_t opponent_wins = 0;
  const uint32_t rounds = race.results_count();
  for (uint32_t i = 0; i < rounds; i++) {
    const uint32_t record = vehicle_accessors::RacerRecordsAt(race.results_address(), i);
    const Outcome outcome =
        OutcomeFor(WinnerOf(schema::RacerResultsRecord(record).finish()), host);
    own_wins += outcome == Outcome::kWon ? 1 : 0;
    opponent_wins += outcome == Outcome::kLost ? 1 : 0;
  }
  const Record& record = OwnRecord();
  screen.set_back(0);
  screen.set_race(0);
  screen.set_again(0);
  screen.Set(Screen::kInput, 1);
  screen.Set(Screen::kAnswer, 1);
  screen.Set(Screen::kLeaving, 0);
  screen.Set(Screen::kPoints, LastPointsEarned());
  screen.Set(Screen::kTotal, record.points);
  screen.Set(Screen::kAverage, record.battles != 0 ? record.points / record.battles : 0);
  screen.Set(Screen::kRounds, rounds);
  screen.Set(Screen::kOwnWins, own_wins);
  screen.Set(Screen::kOpponentWins, opponent_wins);
  screen.Set(Screen::kVoid, guest::LoadU32(race.results_address() + 303076));
  screen.Set(Screen::kSession, SessionIsHere() ? 1 : 0);
  screen.Set(Screen::kSoundsReady, 0);
  screen.Set(Screen::kFading, 1);
  screen.Set(Screen::kVoiceTicks, 0);
  RaceGlobals::set_net_answer(0);
  guest::StoreU32(kSessionFlag, 0);

  const uint32_t channel = game.Word(0, 2);
  const uint32_t none = game.Word(1, 0);
  game.Call(kMusicPlay, {channel, own_wins > opponent_wins ? kWonMusic : kLostMusic, none});

  StepTo(kStepIntro, kPageMenu, kStepShowCursor);
  ResetMenu();

  // The own car back from the race, for the lobby.
  guest::StoreU32(kMatchChoice, 1);
  const uint32_t own_car = guest::LoadU32(kOwnCar) + 832;
  const uint32_t raced = race.address + (host ? 0 : schema::RacerResultsRecord::kSize) + 48;
  game.Call(kCarReset, {own_car});
  game.Call(kMemcpy, {own_car, raced, uint32_t(net::kCarBytes)});
  game.Call(kSetFrame, {screen.address});
  ITC_LOG_INFO("multiplayer: results screen: {} to {} in {} rounds, the session {}", own_wins,
               opponent_wins, rounds, SessionIsHere() ? "is open" : "is gone");
}

void MenuPage(const Screen& screen, uint32_t dispatcher, const Game& game) {
  if (screen.Get(Screen::kSession) == 1 && !SessionIsHere()) {
    ITC_LOG_INFO("multiplayer: results screen: the session ended");
    LeaveSession();
    game.Call(kSetLiveState, {3});
    screen.Set(Screen::kSession, 0);
    ShowPage(kPageEnded);
    return;
  }
  game.Call(kMenuStepList, {Menu().address});
  if (game.Call(kMenuPressed, {Menu().address, kAccept}) != 0) {
    if (Menu().cursor() == kExit) {
      G::set_dialog13_reason(IsHost() ? 5 : 6);
      network_mode::PostRing(dispatcher, 19);
      screen.Set(Screen::kInput, 0);
      game.Call(kMenuSoundPlay, {0});
    } else if (screen.Get(Screen::kSession) == 1) {
      ITC_LOG_INFO("multiplayer: back to the lobby for a rematch");
      BackToLobby();
      const uint32_t bank = game.Word(2, 2);
      game.CallAudio(52, {bank, game.Word(3, 0)});
      game.CallAudio(20, {bank});
      game.PlaySound(1, 3);
      screen.Set(Screen::kLeaving, 0);
      StepTo(kStepFadeOut, kPageUnload);
      game.Call(kMenuSoundPlay, {0});
      return;
    } else {
      game.Call(kMenuSoundPlay, {3});
    }
  } else if (game.Call(kMenuPressed, {Menu().address, kBack}) != 0) {
    game.Call(kMenuSoundPlay, {2});
    if (Menu().cursor() != kExit) {
      StepTo(kStepJumpCursor, kPageMenu);
      const uint32_t cursor = Menu().cursor();
      Menu().set_cursor(kExit);
      Menu().set_previous(cursor);
      return;
    }
  }
  if (Menu().moved() != 0) {
    game.Call(kMenuSoundPlay, {4});
    StepTo(kStepMoveCursor, kPageMenu);
  }
}

void Draw(const Screen& screen, uint32_t dispatcher, const Game& game) {
  // "X: gamer card", the Xbox's own screen: the dialogs' answers show it again.
  const uint32_t movie =
      guest::LoadU32(ui_movies::PairsFind(ui_movies::kMovieTable, game.Word(0, kMovie)));
  game.Call(kHideNode, {movie, 1, 1});
  if (screen.Get(Screen::kSoundsReady) == 0) {
    if ((game.CallAudio(24, {game.Word(0, 2)}) & 0xFF) == 0) {
      game.PlaySound(2, 0);
      screen.Set(Screen::kSoundsReady, 1);
      return;
    }
  }
  if (screen.Get(Screen::kInput) != 1) {
    return;
  }
  switch (Pages().page()) {
    case kPageMenu:
      MenuPage(screen, dispatcher, game);
      break;
    case kPageEnded:  // "Session was ended.", then the gray first item
      G::set_dialog12_reason(6);
      network_mode::PostRing(dispatcher, 18);
      screen.Set(Screen::kInput, 0);
      break;
    case kPageUnload:
      // The dialog's answer leaves only from the race's own state. The server
      // hides the match until its host is back in the lobby or gone.
      if (screen.Get(Screen::kLeaving) == 1 && InSession()) {
        LeaveSession();
        game.Call(kSetLiveState, {3});
      }
      network_mode::PostRing(dispatcher, 29);
      break;
    default:
      break;
  }
}

}  // namespace

}  // namespace multiplayer::race

ITC_NATIVE_ENTRY_ALWAYS(82264B90) {
  using namespace multiplayer::race;
  ITC_NATIVE_RUNNING("sub_82264B90 Type12Screen9::Start");
  Start(Screen(ctx.r3.u32), Game(ctx));
}

ITC_NATIVE_ENTRY_ALWAYS(822657D8) {
  using namespace multiplayer::race;
  ITC_NATIVE_RUNNING("sub_822657D8 Type12Screen9::Draw");
  Draw(Screen(ctx.r3.u32), ctx.r4.u32, Game(ctx));
}
