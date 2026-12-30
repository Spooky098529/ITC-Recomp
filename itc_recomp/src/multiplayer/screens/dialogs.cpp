// The question before joining a session (the mode's dialog 11). The other
// three dialogs of the battle's screens are still the original's: they only
// show a text by number and post the answer.

#include "multiplayer/screens/lobby.h"

#include "multiplayer/screens/lobby_internal.h"
#include "network_mode/internal.h"

namespace multiplayer::screens {

namespace {

constexpr uint32_t kMenuStep = 0x82186568;
constexpr uint32_t kMenuPressed = 0x821864C8;
constexpr uint32_t kMenuSoundPlay = 0x821103F0;
constexpr uint32_t kCueClose = 5;
constexpr uint32_t kUnloadDialog11 = 31;
constexpr uint32_t kDialogClosed = 38;
constexpr uint32_t kClosing = 9640;  // the machine's word: 1 when it's to close
enum : uint32_t { kPageAsk = 0, kPageClosed = 1 };
enum : uint32_t { kStepMove = 1, kStepClose = 2 };

void GoThroughStep(uint32_t step, uint32_t page) {
  const auto pages = G::dialog11_pages();
  if (pages.page() != page) {
    pages.set_previous_page(pages.page());
  }
  pages.set_page(kNoPage);
  pages.set_next_page(page);
  pages.set_step(step);
  pages.set_queued_step(kNoStep);
}

}  // namespace

// The original's X showed the host's gamer card.
void JoinDialogDraw(uint32_t machine, uint32_t dispatcher, const lifted::Args& args) {
  const Screen s{machine, dispatcher, args.r1, args.r13};
  const uint32_t page = G::dialog11_pages().page();
  if (page == kPageClosed) {
    network_mode::PostRing(dispatcher, kUnloadDialog11);
    network_mode::PostRing(dispatcher, kDialogClosed);
    return;
  }
  if (page != kPageAsk) {
    return;
  }
  const auto menu = G::dialog11_menu();
  s.Call(kMenuStep, {menu.address});
  if (s.Call(kMenuPressed, {menu.address, kButtonA}) != 0) {
    s.Call(kMenuSoundPlay, {kCueAccept});
    s.Post(menu.cursor() == 0 ? kMessageYes : kMessageNo);
    guest::StoreU32(machine + kClosing, 1);
  } else if (s.Call(kMenuPressed, {menu.address, kButtonB}) != 0) {
    s.Call(kMenuSoundPlay, {kCueBack});
    s.Post(kMessageNo);
    guest::StoreU32(machine + kClosing, 1);
  }
  if (guest::LoadU32(machine + kClosing) == 1) {
    s.Call(kMenuSoundPlay, {kCueClose});
    GoThroughStep(kStepClose, kPageClosed);
  }
  if (menu.moved() != 0) {
    s.Call(kMenuSoundPlay, {kCueMove});
    GoThroughStep(kStepMove, kPageAsk);
  }
}

}  // namespace multiplayer::screens
