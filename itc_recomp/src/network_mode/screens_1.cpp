// The type12-1 unit's hand ports (docs/multiplayer.md, "The netcode made native").
//
// See screens_1.h. Each port does what its lifted body did: the same loads,
// stores and calls in the same order. Calls to functions outside this unit go
// by address through the dispatch table (lifted::Call), with the return
// address the original's call set. The originals' jump tables of handlers,
// built in their frames, are constant arrays here (nothing else reads those
// frame words); buffers handed to callees stay in the original's frame on the
// guest stack.

#include "network_mode/screens_1.h"

#include "network_mode/internal.h"

#include "guest.h"
#include "hooks/native_entry.h"
#include "lifted/lifted.h"
#include "lifted/regs.h"
#include "schema/menu_helpers.h"
#include "schema/menu_sounds.h"
#include "schema/network_mode.h"
#include "schema/options_screen.h"
#include "schema/tuning_screen.h"
#include "schema/ui_movies_game.h"

#include <bit>
#include <cstddef>
#include <initializer_list>

namespace network_mode::screens1 {

namespace {

constexpr uint32_t kNone = 0xFFFFFFFFu;

using G = schema::NetworkModeGlobals;

// --- Globals (by address; docs/known-data.md) ---
constexpr uint32_t kSearchResults = 0x826C6AB0;     // the session search's results block (+4 the array)
constexpr uint32_t kLeaderboardResults = 0x826C6AD4;  // the leaderboard read's results
constexpr uint32_t kUserTable = 0x826C7670;         // the network manager's user table
constexpr uint32_t kUserXuids = kUserTable + 144;   // 4 XUIDs
constexpr uint32_t kUserValues332 = kUserTable + 332;  // a word per slot (a property 0x20000005)
constexpr uint32_t kUserValues348 = kUserTable + 348;  // a word per slot (0x20000008)
constexpr uint32_t kUserValues364 = kUserTable + 364;  // a word per slot (0x20000004)
constexpr uint32_t kUserCount = 0x826C72F8;         // the local users counted by the network manager (probably)
constexpr uint32_t kSignedInMask = 0x826C7954;      // the signed-in users' mask
constexpr uint32_t kStandHolder = 0x826D83E0;       // the front end's stand holder (its +0 the stage)
constexpr uint32_t kMovieTable = 0x826C5CCC;        // UiMovies::Find's table

// --- Guest functions called by address ---
constexpr uint32_t kSignedInSlot = 0x8209F658;   // Players::SignedInSlot
constexpr uint32_t kMoviesFind = 0x8211B3F0;     // UiMovies::Find
constexpr uint32_t kMovieRun = 0x8211E1B8;       // UiMovie::Run
constexpr uint32_t kStageIsBusy = 0x82179BE0;    // GarageStage::IsBusy
constexpr uint32_t kMemcpy = 0x825A7410;         // memcpy
constexpr uint32_t kStageReloadModel = 0x8217F880;  // GarageStage::ReloadModel
constexpr uint32_t kCarInit = 0x820CD5D8;        // Car::Init
constexpr uint32_t kCarRefresh = 0x820C4998;     // Car::Refresh
constexpr uint32_t kStageSetPlates = 0x82178DE8;  // GarageStage::SetPlates
constexpr uint32_t kStageSetCar = 0x8217FD58;    // GarageStage::SetCar
constexpr uint32_t kStageSetDrawWord = 0x82178B40;  // GarageStage::SetDrawWord
constexpr uint32_t kStageDraw = 0x8217FE60;      // GarageStage::Draw
constexpr uint32_t kSessionCheck = 0x82293460;   // the session's check (network-mode.md)
constexpr uint32_t kLeaderboardRead = 0x821495E8;  // the network manager's leaderboard read (the swarm's set)
constexpr uint32_t kCarClear = 0x820CD7F0;       // Car::Clear
constexpr uint32_t kMemset = 0x825A71D0;         // memset
constexpr uint32_t kCloseSockets = 0x821489D8;   // the network layer's sockets closed (the swarm's set)
constexpr uint32_t kSendToPeer = 0x8214AA70;     // the network layer's UDP send to a peer
constexpr uint32_t kSetNetworkState = 0x8214B330;  // the network layer's state change (the swarm's set)
constexpr uint32_t kOverlappedResult = 0x82295700;  // the overlapped result's wrapper (calls sub_82295F18)
constexpr uint32_t kDebugPrint = 0x82106540;     // an empty function (a debug print stripped from the release)
constexpr uint32_t kShowNode = 0x8211AC00;       // UiMovie::ShowNode
constexpr uint32_t kHideNode = 0x8211AC48;       // UiMovie::HideNode
constexpr uint32_t kSetNodeTexture = 0x8211A708;  // UiMovie::SetNodeTexture
constexpr uint32_t kFadeOut = 0x8209D0C8;        // ScreenFades::FadeOut
constexpr uint32_t kFinishAll = 0x8211DFF8;      // UiMovie::FinishAll
constexpr uint32_t kOverlapped = 0x826C6080;     // the network layer's XOVERLAPPED (+0 its status: 997 pending)
constexpr uint32_t kPendingFormat = 0x8201179C;  // the pending print's string
constexpr uint32_t kFindNode = 0x8211A578;       // UiMovie::FindNode
constexpr uint32_t kChild = 0x8259D658;          // UiMovie::Child
constexpr uint32_t kSetNodeText = 0x8211C7E8;    // UiMovie::SetNodeText
constexpr uint32_t kSetNodeCharText = 0x8211C8A0;  // UiMovie::SetNodeCharText
constexpr uint32_t kCarLogo = 0x8225FFC8;        // Leaderboard::CarLogo
constexpr uint32_t kSetText = 0x8211C1F8;        // UiMovie::SetText
constexpr uint32_t kSetCharText = 0x8211C2C8;    // UiMovie::SetCharText
constexpr uint32_t kWideCharToMultiByte = 0x82296720;  // WideCharToMultiByte
constexpr uint32_t kMenuSoundPlay = 0x821103F0;  // MenuSound::Play
constexpr uint32_t kMenuStep = 0x82186568;       // Menu::Step
constexpr uint32_t kMenuStepList = 0x821CE1D0;   // Menu::StepList
constexpr uint32_t kMenuPressed = 0x821864C8;    // Menu::Pressed
constexpr uint32_t kShowGamerCard = 0x822952D0;  // XShowGamerCardUI's wrapper
constexpr uint32_t kMappers = 0x826BAB80;        // the action mappers by controller: 8 bytes each (+0 the mapper, +4 1 when off)
constexpr uint32_t kSetTextFloat = 0x8211C4F0;   // UiMovie's text set with a float (f1)
constexpr uint32_t kScrollText = 0x8211C570;     // UiMovie::ScrollText
constexpr uint32_t kPlayNamed = 0x8211DAC8;      // UiMovie::PlayNamed
constexpr uint32_t kLoopNamed = 0x8211DDE0;      // UiMovie::LoopNamed
constexpr uint32_t kFinishNamed = 0x8211DF20;    // UiMovie::FinishNamed
constexpr uint32_t kFadeIn = 0x8209D038;         // ScreenFades::FadeIn
constexpr uint64_t kAllNodes = ~0ull;            // the node lookups' -1 (any sub-scene)
constexpr uint32_t kTextReset = 0x8211C5F8;      // UiMovie's text node set up (a hand port)
constexpr uint32_t kSoundPlay = 0x82175850;      // Sound::Play
constexpr uint32_t kTextScale = 0x82000A30;      // a float the texts' set-up passes (f1)
constexpr uint32_t kMuteListQuery = 0x82576EE0;  // an XMsgInProcessCall wrapper (XUserMuteListQuery, probably)

// The network layer's globals.
constexpr uint32_t kSessionInfo = 0x826C7820;    // +4 hosting (1), +8 the 60-byte session info, +80 flags, +88 a word (sub_82260800 sends only while it's 0)
constexpr uint32_t kPeers = 0x826C7308;          // a vector of 384-byte peers: +4 begin, +8 end
constexpr uint32_t kHostPeer = 0x826C7318;       // the host's peer (a guest's): +8 its address, +144 its XUID
constexpr uint32_t kSessionState = 0x826C6AA8;   // the network state (4096 and up: in a session)

// A guest function by address through the dispatch table: `sp` the stack
// pointer its frame goes below, r13 passed on, r3 and up from `r`, f1, and
// the return address the original's call set.
lifted::Result Call(uint32_t address, uint32_t sp, uint64_t r13, uint32_t lr,
                    std::initializer_list<uint64_t> r = {}, double f1 = 0.0) {
  lifted::Args args;
  args.r1 = sp;
  args.r13 = r13;
  size_t i = 0;
  for (const uint64_t value : r) {
    args.r[i++] = value;
  }
  args.f[0] = f1;
  args.lr = lr;
  return lifted::Call(address, args);
}

// The original's frame of `bytes` below `sp`, its back chain written.
uint32_t Frame(uint32_t sp, uint32_t bytes) {
  const uint32_t frame = sp - bytes;
  guest::StoreU32(frame, sp);
  return frame;
}

// A finished step: the queued step next (its +20 0), else the next page.
void AdvancePages(const schema::PageObject& pages) {
  const uint32_t queued = pages.queued_step();
  if (queued == kNone) {
    pages.set_page(pages.next_page());
    pages.set_step(queued);
  } else {
    pages.set_unknown_20(0);
    pages.set_queued_step(kNone);
    pages.set_step(queued);
  }
  pages.set_step_started(0);
}

// A machine's open state (sub_82261250, sub_82263340): once its movie is
// loaded (+9608), page 0 and state 4, else state 1.
void Opened(uint32_t machine, const schema::PageObject& pages) {
  const schema::NetMachine m(machine);
  if (m.loaded() != 0) {
    const uint32_t page = pages.page();
    if (page != 0) {
      pages.set_previous_page(page);
    }
    pages.set_step(kNone);
    pages.set_page(0);
    pages.set_queued_step(kNone);
    m.set_state(4);
    return;
  }
  m.set_state(1);
}

// The screen 8 machine's page object ([0x82816144]).
schema::PageObject Screen8Pages() { return G::screen8_pages<schema::PageObject>(); }

// The screen 8 machine's menu ([0x82816148]: the ranking list).
schema::FrontEndMenu Screen8Menu() { return G::screen8_menu<schema::FrontEndMenu>(); }

// The menu's cursor moved to `row` (the old one kept as the previous).
void SetCursor(uint32_t row) {
  const schema::FrontEndMenu menu = Screen8Menu();
  const uint32_t old = menu.cursor();
  menu.set_cursor(row);
  menu.set_previous(old);
}

// The visible row and the row before set to `row`.
void SetRows(uint32_t row) {
  Screen8Menu().set_visible_row(row);
  Screen8Menu().set_previous_row(row);
}

// Screen 8's step 1 into page 0 (the page before kept unless 0): the list
// drawn again.
void Screen8StepToPage0() {
  const schema::PageObject pages = Screen8Pages();
  const uint32_t page = pages.page();
  if (page != 0) {
    pages.set_previous_page(page);
  }
  pages.set_queued_step(kNone);
  pages.set_step(1);
  pages.set_next_page(0);
  pages.set_page(kNone);
}

// Posts the message (id, a1, a2) on the dispatcher's ring (its +204: 50
// slots of 12 bytes, +804 the count, +808 the first slot), as the originals
// do inline. Returns the r3 their sums leave: the first slot plus the new
// count, less one.
uint64_t Post(uint32_t dispatcher, uint32_t id, uint32_t a1 = 0, uint32_t a2 = 0) {
  const uint32_t ring = dispatcher + 204;
  const uint64_t count = uint64_t(guest::LoadU32(ring + 600)) + 1;
  const uint64_t last = uint64_t(guest::LoadU32(ring + 604)) + count - 1;
  guest::StoreU32(ring + 600, uint32_t(count));
  const uint32_t slot = ring + (uint32_t(last) - uint32_t(last) / 50 * 50) * 12;
  guest::StoreU32(slot + 0, id);
  guest::StoreU32(slot + 4, a1);
  guest::StoreU32(slot + 8, a2);
  return last;
}

// The player's action mapper entry (8 bytes at 0x826BAB80 by player 1's
// controller).
uint32_t PlayerMapper() {
  return kMappers + (G::player_controller() << 3);
}

// Whether the mapper's button is held: false when the entry is off (+4 1),
// else its vtable slot 12 (+48) asked with the button, the answer's low
// byte.
bool MapperHeld(uint32_t entry, uint32_t frame, uint64_t r13, uint32_t button, uint32_t lr) {
  if (int32_t(guest::LoadU32(entry + 4)) == 1) {
    return false;
  }
  const uint32_t mapper = guest::LoadU32(entry);
  const uint32_t function = guest::LoadU32(lifted::VtableWord(mapper) + 48);
  return (Call(function, frame, r13, lr, {mapper, button}).r3 & 0xFF) != 0;
}

// The search result `index`'s address (92 bytes each).
uint32_t Result(uint32_t index) {
  return guest::LoadU32(guest::LoadU32(kSearchResults) + 4) + index * 92;
}

// The index of the result's property `id` (24 bytes each from its +84), the
// count when none matches (the originals then read past the end).
uint32_t PropertyIndex(uint32_t result, uint32_t id) {
  const uint32_t count = guest::LoadU32(result + 76);
  uint32_t i = 0;
  if (count != 0) {
    uint32_t property = guest::LoadU32(result + 84);
    for (; i < count; i++, property += 24) {
      if (guest::LoadU32(property) == id) {
        break;
      }
    }
  }
  return i;
}

// The address of the property's value (XUSER_DATA's union at +16).
uint32_t PropertyValue(uint32_t result, uint32_t id) {
  const uint32_t index = PropertyIndex(result, id);
  return guest::LoadU32(result + 84) + index * 24 + 16;
}

// The 8 bytes at `from` stored at `to` in order (the originals load the
// doubleword and store its bytes one by one).
void CopyEightBytes(uint32_t to, uint32_t from) {
  const uint64_t value = guest::LoadU64(from);
  const uint8_t first = guest::LoadU8(from);
  guest::StoreU8(to + 7, uint8_t(value));
  guest::StoreU8(to + 0, first);
  guest::StoreU8(to + 1, uint8_t(value >> 48));
  guest::StoreU8(to + 2, uint8_t(value >> 40));
  guest::StoreU8(to + 3, uint8_t(value >> 32));
  guest::StoreU8(to + 4, uint8_t(value >> 24));
  guest::StoreU8(to + 5, uint8_t(value >> 16));
  guest::StoreU8(to + 6, uint8_t(value >> 8));
}

// slw's shift: 0 for shifts of 32 and up.
uint32_t Bit(uint32_t index) {
  return (index & 0x20) ? 0 : (1u << (index & 0x1F));
}

// The slot the leaderboard pages read: with `mode` 1 the signed-in users
// among the first [0x826C72F8] (each clear bit of the mask counted off),
// else Players::SignedInSlot(0). Shared by sub_822601F0 and sub_822603D8
// (the latter without the first call).
uint32_t SignedInUsers() {
  const uint32_t count = guest::LoadU32(kUserCount);
  uint32_t slot = count;
  if (count != 0) {
    const uint32_t mask = guest::LoadU32(kSignedInMask);
    for (uint32_t i = 0; i < count; i++) {
      if ((Bit(i) & mask) == 0) {
        slot--;
      }
    }
  }
  return slot;
}

}  // namespace

// --- Type12Screen3's running state (5, 1): the page's handler, then the
// session check ---

constexpr uint32_t kScreen3PageHandlers[4] = {0x8225EC70, 0x82106540, 0x82106540, 0x8225E2F8};

lifted::Result Screen3Run(uint32_t sp, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5, double f1) {
  const uint32_t frame = Frame(sp, 112);
  // The original's r6 (its r3) and r7 to r10 (the handler table's words,
  // sign-extended as lis/addi leave them) reach both calls as they are.
  const auto word = [](uint32_t i) { return uint64_t(int64_t(int32_t(kScreen3PageHandlers[i]))); };
  lifted::Result result{r4, f1};
  uint64_t a4 = r4;
  const uint32_t page = G::screen3_pages<schema::PageObject>().page();
  if (page != kNone) {
    a4 = r3;
    result = Call(kScreen3PageHandlers[page], frame, r13, 0x8225F0E8,
                  {r4, r3, r5, r3, word(0), word(1), word(2), word(3)},
                  f1);
  }
  return Call(kSessionCheck, frame, r13, 0x8225F0EC,
              {result.r3, a4, r5, r3, word(0), word(1), word(2), word(3)},
              result.f1);
}

// --- Type12Screen3's update (5, 0): the page steps, the movie, the stand's
// car ---

constexpr uint32_t kScreen3Steps[4] = {0x8225E790, 0x8225E998, 0x8225EF18, 0x8225E8D8};

uint64_t Screen3Update(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 6032);
  // UiMovies::Find(table, &32): the movie 32.
  guest::StoreU32(frame + 80, 32);
  uint64_t r3 = Call(kMoviesFind, frame, r13, 0x8225F128, {kMovieTable, frame + 80}).r3;
  const uint32_t movie = schema::UiMovieTableValue(uint32_t(r3)).value();
  const schema::PageObject pages = G::screen3_pages<schema::PageObject>();
  const uint32_t step = pages.step();
  if (step == kNone) {
    if (pages.page() != 3) {
      r3 = Call(kMovieRun, frame, r13, 0x8225F214, {movie, 0}).r3;
    }
  } else {
    bool advance = true;
    if (int32_t(step) >= 0) {
      r3 = Call(kScreen3Steps[step], frame, r13, 0x8225F1A0, {pages.step_started_address()}).r3;
      advance = uint32_t(r3) != 0;
    }
    if (advance) {
      AdvancePages(G::screen3_pages<schema::PageObject>());
    }
  }

  const uint32_t stage = schema::StandHolder(guest::LoadU32(kStandHolder)).stage_block_0_bits();
  r3 = Call(kStageIsBusy, frame, r13, 0x8225F228, {stage}).r3;
  const uint32_t data_global = G::screen3_data_address();
  // The data's +20: the stand's movie part shown (probably).
  const uint32_t shown = guest::LoadU32(guest::LoadU32(data_global) + 20);
  if (uint32_t(r3) != 0) {
    if (shown == 0) {
      r3 = Call(0x8225EAA8, frame, r13, 0).r3;
      guest::StoreU32(guest::LoadU32(data_global) + 20, 1);
    }
  } else if (shown == 1) {
    r3 = Call(0x8225EB40, frame, r13, 0).r3;
    guest::StoreU32(guest::LoadU32(data_global) + 20, 0);
  }

  // The data's +16: the stand's car model loaded.
  if (guest::LoadU32(guest::LoadU32(data_global) + 16) == 0) {
    const uint32_t car_copy = frame + 128;  // the time attack's car (1,968 bytes)
    const uint32_t car = frame + 2096;      // a Car
    Call(kMemcpy, frame, r13, 0x8225F294, {car_copy, G::ta_car_address(), 1968});
    r3 = Call(kStageReloadModel, frame, r13, 0x8225F2A0, {stage, guest::LoadU32(frame + 140)}).r3;
    guest::StoreU32(guest::LoadU32(data_global) + 16, uint32_t(r3));
    if (guest::LoadU32(guest::LoadU32(data_global) + 16) != 0) {
      Call(kCarInit, frame, r13, 0x8225F2C0, {car});
      Call(kMemcpy, frame, r13, 0x8225F2D0, {car, car_copy, 1884});
      guest::StoreU32(frame + 5984, guest::LoadU32(frame + 5984) | 1);  // the car's +3888 flags
      Call(kCarRefresh, frame, r13, 0x8225F2E4, {car});
      Call(kStageSetPlates, frame, r13, 0x8225F2F4, {stage, guest::LoadU32(0x82816E40)});
      r3 = Call(kStageSetCar, frame, r13, 0x8225F304,
                {stage, car, uint64_t(int64_t(int16_t(guest::LoadU16(car))))}).r3;
    }
  } else {
    Call(kStageSetDrawWord, frame, r13, 0x8225F314, {stage, 1});
    r3 = Call(kStageDraw, frame, r13, 0x8225F324, {stage, 0, 1}).r3;
  }
  return r3;
}

// --- The search results' properties ---

void CopyHostName(uint32_t out, uint32_t result_index) {
  const uint32_t result = Result(result_index);
  CopyEightBytes(out, PropertyValue(result, 0x20000010));
  CopyEightBytes(out + 8, PropertyValue(result, 0x20000011));
}

uint64_t HostXuid(uint32_t result_index) {
  return guest::LoadU64(PropertyValue(Result(result_index), 0x20000012));
}

uint32_t PropertyCarLogo(uint32_t result_index) {
  return guest::LoadU32(PropertyValue(Result(result_index), 0x10000002));
}

uint32_t ContextGameMode(uint32_t result_index) {
  const uint32_t result = Result(result_index);
  const uint32_t count = guest::LoadU32(result + 80);
  uint32_t i = 0;
  if (count != 0) {
    uint32_t context = guest::LoadU32(result + 88);
    for (; i < count; i++, context += 8) {
      if (guest::LoadU32(context) == 2) {  // X_CONTEXT_GAME_MODE
        break;
      }
    }
  }
  return guest::LoadU32(guest::LoadU32(result + 88) + (i << 3) + 4);
}

uint32_t PropertyHostSetting(uint32_t result_index) {
  return guest::LoadU32(PropertyValue(Result(result_index), 0x1000000A));
}

// The int64 properties' low words (the originals load the doubleword and keep
// its low half, sign-extended into r3).
int32_t PropertyLowWord(uint32_t result_index, uint32_t id) {
  return int32_t(uint32_t(guest::LoadU64(PropertyValue(Result(result_index), id))));
}

uint32_t Property7(uint32_t result_index) {
  return guest::LoadU32(PropertyValue(Result(result_index), 0x10000007));
}

// The host setting's slot (sub_82260170): 0 -> 1, 1 -> 2, 2 -> 3, else 0.
uint32_t SettingToSlot(uint32_t setting) {
  switch (setting) {
    case 0: return 1;
    case 1: return 2;
    case 2: return 3;
    default: return 0;
  }
}

// Its inverse (sub_822601B0): 0 -> 3, 1 -> 0, 2 -> 1, 3 -> 2, else 0.
uint32_t SlotToSetting(uint32_t slot) {
  switch (slot) {
    case 0: return 3;
    case 1: return 0;
    case 2: return 1;
    case 3: return 2;
    default: return 0;
  }
}

// --- The leaderboard's values for the player (sub_822601F0): the slot (with
// `mode` 1 the signed-in users counted, else Players::SignedInSlot), its row
// in the leaderboard read's results by XUID, and its values copied: the rank
// (probably) to [0x82816120], a word to [0x82816128], the user table's +332,
// +364 and +348 words; [0x82816124] = +332 / +348 (0 when +348 is 0).
// Returns the slot. ---

uint32_t ReadLeaderboardValues(uint32_t sp, uint64_t r13, uint32_t mode) {
  const uint32_t frame = Frame(sp, 112);
  uint32_t slot = uint32_t(Call(kSignedInSlot, frame, r13, 0x82260210, {0}).r3);
  if (int32_t(mode) == 1) {
    slot = SignedInUsers();
  } else {
    slot = uint32_t(Call(kSignedInSlot, frame, r13, 0x82260268, {0}).r3);
  }
  const uint32_t results = guest::LoadU32(kLeaderboardResults);
  const uint32_t read = guest::LoadU32(results + 4);  // XUSER_STATS_READ_RESULTS (probably)
  const uint32_t rows = guest::LoadU32(read + 8);     // its row count
  const uint32_t value332 = kUserValues332 + slot * 4;
  const uint32_t value348 = kUserValues348 + slot * 4;
  if (rows != 0) {
    // The last row whose XUID (+0) is the slot's (48-byte rows from +12).
    uint32_t row_address = guest::LoadU32(read + 12);
    const uint64_t xuid = guest::LoadU64(kUserXuids + slot * 8);
    uint32_t found = 0;
    for (uint32_t i = 0; i < rows; i++, row_address += 48) {
      if (xuid == guest::LoadU64(row_address)) {
        found = i;
      }
    }
    const uint32_t offset = found * 48;
    auto row = [&] { return guest::LoadU32(guest::LoadU32(results + 4) + 12) + offset; };
    guest::StoreU32(0x82816120, guest::LoadU32(row() + 8));  // the row's rank (probably)
    // The row's +44: its columns (probably), their values' low words.
    guest::StoreU32(0x82816128, uint32_t(guest::LoadU64(guest::LoadU32(row() + 44) + 64)));
    guest::StoreU32(value332, uint32_t(guest::LoadU64(row() + 16)));
    guest::StoreU32(kUserValues364 + slot * 4, uint32_t(guest::LoadU64(guest::LoadU32(row() + 44) + 16)));
    guest::StoreU32(value348, uint32_t(guest::LoadU64(guest::LoadU32(row() + 44) + 40)));
  } else {
    guest::StoreU32(0x82816120, 0);
    guest::StoreU32(value332, 0);
    guest::StoreU32(kUserValues364 + slot * 4, 0);
    guest::StoreU32(0x82816128, 0);
    guest::StoreU32(value348, 0);
  }
  const uint32_t divisor = guest::LoadU32(value348);
  guest::StoreU32(0x82816124, divisor != 0 ? guest::LoadU32(value332) / divisor : 0);
  return slot;
}

// --- The leaderboard read for the player (sub_822603D8): the slot as above
// (without the first SignedInSlot call), then the network manager's
// leaderboard read sub_821495E8(0, the slot's XUID). ---

lifted::Result StartLeaderboardRead(uint32_t sp, uint64_t r13, uint32_t mode) {
  const uint32_t frame = Frame(sp, 96);
  uint32_t slot;
  if (int32_t(mode) == 1) {
    slot = SignedInUsers();
  } else {
    slot = uint32_t(Call(kSignedInSlot, frame, r13, 0x82260438, {0}).r3);
  }
  const uint64_t xuid = guest::LoadU64(kUserXuids + slot * 8);
  return Call(kLeaderboardRead, frame, r13, 0x82260454, {0, xuid});
}

// --- A default car (sub_82260468): the car `car` cleared (Car::Clear) and
// filled from the three tables at 0x826C6B18 (764 bytes), 0x826C6FF8 (640)
// and 0x826C6E18 (480), copied into the frame first. Returns the car. ---

uint32_t MakeDefaultCar(uint32_t sp, uint64_t r13, uint32_t car) {
  const uint32_t frame = Frame(sp, 2016);
  const uint32_t a = frame + 80;    // the 764-byte table's copy
  const uint32_t b = frame + 848;   // the 640-byte one's
  const uint32_t c = frame + 1488;  // the 480-byte one's
  Call(kMemcpy, frame, r13, 0x8226048C, {a, 0x826C6B18, 764});
  Call(kMemcpy, frame, r13, 0x822604A0, {c, 0x826C6E18, 480});
  Call(kMemcpy, frame, r13, 0x822604B4, {b, 0x826C6FF8, 640});
  Call(kCarClear, frame, r13, 0x822604BC, {car});
  const uint32_t word8 = (uint32_t(guest::LoadU16(frame + 86)) << 16) | guest::LoadU16(frame + 88);
  const uint16_t half0 = guest::LoadU16(frame + 80);
  const uint16_t half2 = guest::LoadU16(frame + 82);
  const uint16_t half4 = guest::LoadU16(frame + 84);
  const uint32_t word12 = guest::LoadU32(frame + 92);
  guest::StoreU16(car + 0, half0);
  guest::StoreU16(car + 2, half2);
  guest::StoreU16(car + 4, half4);
  guest::StoreU32(car + 8, word8);
  guest::StoreU32(car + 12, word12);
  Call(kMemcpy, frame, r13, 0x82260500, {car + 16, frame + 96, 80});
  Call(kMemcpy, frame, r13, 0x82260510, {car + 96, frame + 176, 192});
  for (uint32_t i = 0; i < 5; i++) {
    guest::StoreU32(car + 1568 + i * 4, guest::LoadU32(frame + 368 + i * 4));
  }
  for (uint32_t i = 0; i < 15; i++) {
    guest::StoreU32(car + 1588 + i * 4, guest::LoadU32(frame + 388 + i * 4));
  }
  Call(kMemcpy, frame, r13, 0x82260568, {car + 1648, frame + 448, 236});
  for (uint32_t i = 0; i < 20; i++) {
    guest::StoreU64(car + 288 + i * 8, guest::LoadU64(frame + 684 + i * 8));
  }
  for (uint32_t i = 0; i < 5; i++) {
    const uint32_t to = car + 608 + i * 32;
    const uint32_t from = frame + 1648 + i * 32;
    Call(kMemcpy, frame, r13, 0x822605A8, {to - 160, from - 160, 32});
    Call(kMemcpy, frame, r13, 0x822605B8, {to, from, 32});
  }
  for (uint32_t i = 0; i < 20; i++) {
    guest::StoreU64(car + 768 + i * 8, guest::LoadU64(frame + 1808 + i * 8));
  }
  for (uint32_t i = 0; i < 20; i++) {
    guest::StoreU64(car + 928 + i * 8, guest::LoadU64(frame + 848 + i * 8));
  }
  for (uint32_t i = 0; i < 20; i++) {
    guest::StoreU64(car + 1088 + i * 8, guest::LoadU64(frame + 1008 + i * 8));
  }
  for (uint32_t i = 0; i < 5; i++) {
    const uint32_t to = car + 1408 + i * 32;
    const uint32_t from = frame + 1328 + i * 32;
    Call(kMemcpy, frame, r13, 0x82260650, {to - 160, from - 160, 32});
    Call(kMemcpy, frame, r13, 0x82260660, {to, from, 32});
  }
  return car;
}

// --- The picked session's record (32 bytes at 0x828160F0): sub_82260680
// sets it (16 bytes from `from`, then a doubleword and a word), sub_822606B8
// copies it out. ---

constexpr uint32_t kPickedSession = 0x828160F0;

void SetPickedSession(uint32_t from, uint64_t value16, uint32_t value24) {
  for (uint32_t i = 0; i < 16; i++) {
    guest::StoreU8(kPickedSession + i, guest::LoadU8(from + i));
  }
  guest::StoreU64(kPickedSession + 16, value16);
  guest::StoreU32(kPickedSession + 24, value24);
}

void GetPickedSession(uint32_t to) {
  const uint64_t w0 = guest::LoadU64(kPickedSession + 0);
  const uint64_t w1 = guest::LoadU64(kPickedSession + 8);
  const uint64_t w2 = guest::LoadU64(kPickedSession + 16);
  const uint64_t w3 = guest::LoadU64(kPickedSession + 24);
  guest::StoreU64(to + 0, w0);
  guest::StoreU64(to + 8, w1);
  guest::StoreU64(to + 16, w2);
  guest::StoreU64(to + 24, w3);
}

// --- An error noted (sub_822606E8): the first code to [0x8281612C] (while
// it's 0, or a 0 code); after it, code 5 sets [0x82816138], 4
// [0x82816134], 6 [0x8281613C], others [0x82816130]. ---

void NoteError(uint32_t code) {
  if (guest::LoadU32(0x8281612C) == 0 || code == 0) {
    guest::StoreU32(0x8281612C, code);
    return;
  }
  switch (int32_t(code)) {
    case 5: guest::StoreU32(0x82816138, 1); return;
    case 4: guest::StoreU32(0x82816134, 1); return;
    case 6: guest::StoreU32(0x8281613C, 1); return;
    default: guest::StoreU32(0x82816130, 1); return;
  }
}

// --- Leaving the session (sub_82260800): while [0x826C7820]+88 is 0 (the
// original's bne skips the sends when it's set), the sockets closed
// (sub_821489D8) and a type 9 message (its byte +2; the rest the frame's)
// sent over UDP: by the host to every peer, by a guest to the host when it
// has its address. Then the session info cleared, the +88 word and
// [0x826C6AE8] 0, the network state 0x100C (sub_8214B330) and the host
// peer's address 0. The asserts the original's vector iteration traps on
// (the 360's debug checks, never met) are left out. ---

lifted::Result LeaveSession(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 1408);
  const uint32_t message = frame + 80;
  if (guest::LoadU32(kSessionInfo + 88) == 0) {
    guest::StoreU8(message + 2, 9);
    Call(kCloseSockets, frame, r13, 0);
    if (int32_t(guest::LoadU32(kSessionInfo + 4)) == 0) {
      const uint32_t host = guest::LoadU32(kHostPeer + 8);
      if (host != 0) {
        Call(kSendToPeer, frame, r13, 0x82260854, {message, host});
      }
    } else {
      uint32_t peer = guest::LoadU32(kPeers + 4);
      while (peer != guest::LoadU32(kPeers + 8)) {
        Call(kSendToPeer, frame, r13, 0x822608E8, {message, guest::LoadU32(peer + 8)});
        peer += 384;
      }
    }
  }
  Call(kMemset, frame, r13, 0x82260864, {kSessionInfo + 8, 0, 60});
  guest::StoreU32(kSessionInfo + 88, 0);
  guest::StoreU32(0x826C6AE8, 0);
  const lifted::Result result = Call(kSetNetworkState, frame, r13, 0, {0x100C});
  guest::StoreU32(kHostPeer + 8, 0);
  return result;
}

// --- The other player muted (sub_82260908): while in a session (state 4096
// to 4108), the mute list query sub_82576EE0(user, the other player's XUID:
// the first peer's for the host, none when it has none; the host's for a
// guest). Returns its answer (0 otherwise). ---

uint32_t OtherPlayerMuted(uint32_t sp, uint64_t r13, uint64_t user) {
  const uint32_t frame = Frame(sp, 96);
  const uint32_t answer = frame + 80;
  guest::StoreU32(answer, 0);
  if (guest::LoadU32(kSessionState) - 4096 <= 12) {
    uint32_t peer = 0;
    if (int32_t(guest::LoadU32(kSessionInfo + 4)) == 1) {
      const uint32_t begin = guest::LoadU32(kPeers + 4);
      if (guest::LoadU32(kPeers + 8) != begin) {
        peer = begin;
      }
    } else {
      peer = kHostPeer;
    }
    if (peer != 0) {
      Call(kMuteListQuery, frame, r13, 0x822609AC, {user, guest::LoadU64(peer + 144), answer});
    }
  }
  return guest::LoadU32(answer);
}

// --- Screen 8's step to page 5 (sub_822609F0): the page before kept unless
// 5, step 3 then page 5; the machine's +9664 1. ---

void Screen8ToPage5(uint32_t machine) {
  const schema::PageObject pages = Screen8Pages();
  const uint32_t page = pages.page();
  if (int32_t(page) != 5) {
    pages.set_previous_page(page);
  }
  pages.set_queued_step(kNone);
  pages.set_step(3);
  pages.set_next_page(5);
  pages.set_page(kNone);
  guest::StoreU32(machine + 9664, 1);
}

// --- Screen 8's leaderboard read (sub_82260A30): [0x826C6E14] 0,
// [0x826C72F4] 1, the session info's flag 16; the machine's +9648 = +9652
// - 50 (not below 0), the read from that rank + 1 (sub_821495E8(rank, 0)),
// +9656 0, then page 2. ---

lifted::Result Screen8ReadRanks(uint32_t sp, uint64_t r13, uint32_t machine) {
  const uint32_t frame = Frame(sp, 112);
  const schema::NetMachine m(machine);
  guest::StoreU32(0x826C6E14, 0);
  guest::StoreU32(0x826C72F4, 1);
  guest::StoreU32(kSessionInfo + 80, guest::LoadU32(kSessionInfo + 80) | 16);
  const int32_t first = int32_t(m.unknown_9652() - 50);
  m.set_unknown_9648(uint32_t(first));
  if (first < 0) {
    m.set_unknown_9648(0);
  }
  const lifted::Result result =
      Call(kLeaderboardRead, frame, r13, 0x82260AA0, {uint64_t(m.unknown_9648()) + 1, 0});
  m.set_unknown_9656(0);
  const schema::PageObject pages = Screen8Pages();
  const uint32_t page = pages.page();
  if (int32_t(page) != 2) {
    pages.set_previous_page(page);
  }
  pages.set_step(kNone);
  pages.set_page(2);
  pages.set_queued_step(kNone);
  return result;
}

// --- Screen 8's ranking list scrolls (the machine's +9640 the rows shown,
// +9644 the rows in all, +9648 the first rank read, +9652 the rank asked
// for). Each answers 1 when a new read is needed (the asked rank set), else
// moves the cursor, draws the list again and answers 0. ---

// Up a page (sub_82260AE8).
uint32_t Screen8PageUp(uint32_t machine) {
  const schema::NetMachine m(machine);
  if (int32_t(m.unknown_9640()) <= 7) {
    return 0;
  }
  const uint32_t cursor = Screen8Menu().cursor();
  const int32_t over = int32_t(cursor - Screen8Menu().visible_row() - 7);
  if (over >= 0) {
    const uint32_t row = cursor - 7;
    m.set_unknown_9652(row);
    SetCursor(row);
  } else {
    const uint32_t first = m.unknown_9648();
    if (first != 0) {
      const int32_t asked = int32_t(first + uint32_t(over));
      m.set_unknown_9652(uint32_t(asked));
      if (asked < 0) {
        m.set_unknown_9652(0);
      }
      return 1;
    }
    m.set_unknown_9652(0);
    SetCursor(0);
    SetRows(0);
  }
  Screen8StepToPage0();
  return 0;
}

// Down a page (sub_82260BC0).
uint32_t Screen8PageDown(uint32_t machine) {
  const schema::NetMachine m(machine);
  if (int32_t(m.unknown_9640()) <= 7) {
    return 0;
  }
  const uint32_t first = m.unknown_9648();
  const uint32_t cursor = Screen8Menu().cursor();
  const uint32_t ahead = cursor - Screen8Menu().visible_row() + 13;
  const uint32_t asked = first + ahead;
  if (int32_t(ahead) >= 100) {
    const uint32_t rows = m.unknown_9644();
    m.set_unknown_9652(int32_t(rows) > int32_t(asked) ? asked - 6 : rows - 7);
    return 1;
  }
  const uint32_t rows = m.unknown_9644();
  if (int32_t(asked) >= int32_t(rows)) {
    const uint32_t last = rows - first - 1;
    m.set_unknown_9652(last);
    SetCursor(last);
    SetRows(6);
  } else {
    const uint32_t row = cursor + 7;
    m.set_unknown_9652(row);
    SetCursor(row);
  }
  Screen8StepToPage0();
  return 0;
}

// To the top (sub_82260CB8).
uint32_t Screen8Top(uint32_t machine) {
  const schema::NetMachine m(machine);
  const uint32_t first = m.unknown_9648();
  m.set_unknown_9652(0);
  if (first != 0) {
    return 1;
  }
  SetCursor(0);
  SetRows(0);
  Screen8StepToPage0();
  return 0;
}

// The last row's visible row (as many rows as there are, at most 7).
void SetLastRows(const schema::NetMachine& m) {
  uint32_t row;
  if (int32_t(m.unknown_9644()) < 7) {
    Screen8Menu().set_visible_row(m.unknown_9652());
    row = m.unknown_9652();
  } else {
    row = 6;
    Screen8Menu().set_visible_row(row);
  }
  Screen8Menu().set_previous_row(row);
}

// To the bottom (sub_82260D38).
uint32_t Screen8Bottom(uint32_t machine) {
  const schema::NetMachine m(machine);
  const uint32_t first = m.unknown_9648();
  const uint32_t rows = m.unknown_9644();
  if (int32_t(rows) > int32_t(first + 100)) {
    m.set_unknown_9652(rows - 1);
    return 1;
  }
  const uint32_t row = m.unknown_9640() - 1;
  m.set_unknown_9652(row);
  SetCursor(row);
  SetLastRows(m);
  Screen8StepToPage0();
  return 0;
}

// Back a read (sub_82260DF0): the rank 100 before.
uint32_t Screen8PreviousRead(uint32_t machine) {
  const schema::NetMachine m(machine);
  const uint32_t first = m.unknown_9648();
  if (first != 0) {
    const int32_t asked = int32_t(first + Screen8Menu().cursor() - 100);
    m.set_unknown_9652(uint32_t(asked));
    if (asked < 0) {
      m.set_unknown_9652(0);
    }
    return 1;
  }
  m.set_unknown_9652(0);
  SetCursor(0);
  SetRows(0);
  Screen8StepToPage0();
  return 0;
}

// On a read (sub_82260E90): the rank 100 after, or the last row when the
// read holds them all.
uint32_t Screen8NextRead(uint32_t machine) {
  const schema::NetMachine m(machine);
  const uint32_t first = m.unknown_9648();
  const uint32_t shown = m.unknown_9640();
  if (int32_t(shown + first) >= int32_t(first + 100)) {
    m.set_unknown_9652(first + Screen8Menu().cursor() + 100);
    return 1;
  }
  const uint32_t row = shown - 1;
  m.set_unknown_9652(row);
  SetCursor(row);
  SetLastRows(m);
  Screen8StepToPage0();
  return 0;
}

// To the player's own rank (sub_82260F58; [0x82816120], from
// sub_822601F0).
uint32_t Screen8OwnRank(uint32_t machine) {
  const int32_t rank = int32_t(guest::LoadU32(0x82816120));
  if (rank <= 0) {
    return 0;
  }
  const schema::NetMachine m(machine);
  const uint32_t first = m.unknown_9648();
  const uint32_t asked = uint32_t(rank - 1);
  if (int32_t(asked) == int32_t(first + Screen8Menu().cursor())) {
    return 0;
  }
  m.set_unknown_9652(asked);
  if (int32_t(first) > int32_t(asked)) {
    return 1;
  }
  if (!(int32_t(first + 100) > int32_t(asked))) {
    return 1;
  }
  const uint32_t shown = m.unknown_9640();
  uint32_t row = 0;
  if (!(int32_t(shown + first) > int32_t(asked + 7))) {
    row = asked - shown - first + 7;
  }
  SetCursor(asked);
  SetRows(row);
  const schema::PageObject pages = Screen8Pages();
  const uint32_t page = pages.page();
  if (page != 0) {
    pages.set_previous_page(page);
  }
  pages.set_step(1);
  pages.set_queued_step(kNone);
  pages.set_page(kNone);
  pages.set_next_page(0);
  return 0;
}

// --- Screen 8's open state (sub_82261250): once its movie is loaded
// (+9608) page 0 and state 4, else state 1. ---

void Screen8Opened(uint32_t machine) {
  Opened(machine, Screen8Pages());
}

// The UI movie `id`'s object (UiMovies::Find(table, &id) in the frame's +80).
uint32_t FindMovie(uint32_t frame, uint64_t r13, uint32_t id, uint32_t lr) {
  guest::StoreU32(frame + 80, id);
  const uint64_t entry = Call(kMoviesFind, frame, r13, lr, {kMovieTable, frame + 80}).r3;
  return schema::UiMovieTableValue(uint32_t(entry)).value();
}

// --- Screen 8's movie finished (sub_822612A0): UiMovie::FinishAll on movie
// 42. ---

lifted::Result Screen8FinishMovie(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 96);
  const uint32_t movie = FindMovie(frame, r13, 42, 0x822612C4);
  return Call(kFinishAll, frame, r13, 0x822612CC, {movie});
}

// --- Screen 8's leave (sub_822612E0): message 13 when +9632 (the mode
// again), else [0x8281615C] 1 and message 12, posted on the dispatcher's
// ring; state 9. ---

void Screen8Leave(uint32_t machine, uint32_t dispatcher) {
  const schema::NetMachine m(machine);
  uint32_t message;
  if (int32_t(m.again()) == 1) {
    message = 13;
  } else {
    guest::StoreU32(0x8281615C, 1);
    message = 12;
  }
  PostRing(dispatcher, message);
  m.set_state(9);
}

// --- Screen 8's movie set up (sub_82261418): on movie 42, node 0 shown,
// nodes 1, 2 and 10 hidden, nodes 4 and 5's texture 1. ---

uint64_t Screen8SetUpMovie(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 112);
  const uint32_t movie = FindMovie(frame, r13, 42, 0x82261440);
  Call(kShowNode, frame, r13, 0x82261454, {movie, 1, 0});
  Call(kHideNode, frame, r13, 0x82261464, {movie, 1, 1});
  Call(kHideNode, frame, r13, 0x82261474, {movie, 1, 2});
  Call(kHideNode, frame, r13, 0x82261484, {movie, 1, 10});
  Call(kSetNodeTexture, frame, r13, 0x82261498, {movie, 1, 4, 1});
  return Call(kSetNodeTexture, frame, r13, 0x822614AC, {movie, 1, 5, 1}).r3;
}

// --- Screen 8's wait for the leaderboard read (sub_822614C0, r4 the
// dispatcher): while the overlapped read is pending (997) the stripped
// print; on a failed result the network state 3 and messages 37 and 40;
// else the player's values (sub_822601F0(0)) and page 3. ---

uint64_t Screen8WaitForRead(uint32_t sp, uint64_t r13, uint32_t dispatcher) {
  const uint32_t frame = Frame(sp, 112);
  if (guest::LoadU32(kOverlapped) == 997) {
    return Call(kDebugPrint, frame, r13, 0x82261504, {500, 300, 2, kPendingFormat}).r3;
  }
  const uint64_t result = Call(kOverlappedResult, frame, r13, 0x8226150C, {kOverlapped}).r3;
  if (int32_t(result) < 0) {
    Call(kSetNetworkState, frame, r13, 0, {3});
    const uint64_t r3 = Post(dispatcher, 37);
    Post(dispatcher, 40);
    return r3;
  }
  const uint32_t slot = ReadLeaderboardValues(frame, r13, 0);
  const schema::PageObject pages = Screen8Pages();
  const uint32_t page = pages.page();
  if (int32_t(page) != 3) {
    pages.set_previous_page(page);
  }
  pages.set_step(kNone);
  pages.set_page(3);
  pages.set_queued_step(kNone);
  return slot;
}

// --- Screen 8's wait for a new read (sub_82261600, r3 the machine, r4 the
// dispatcher): once (+9656 0 until done), while pending the stripped print;
// then messages 37 and 39 (40, with the network state 3, when the result
// failed) and +9656 1. ---

uint64_t Screen8WaitForNewRead(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher) {
  const uint32_t frame = Frame(sp, 128);
  const schema::NetMachine m(machine);
  if (m.unknown_9656() != 0) {
    return machine;
  }
  if (guest::LoadU32(kOverlapped) == 997) {
    return Call(kDebugPrint, frame, r13, 0x8226164C, {500, 300, 2, kPendingFormat}).r3;
  }
  const uint64_t result = Call(kOverlappedResult, frame, r13, 0x82261654, {kOverlapped}).r3;
  uint32_t message = 39;
  if (int32_t(result) < 0) {
    Call(kSetNetworkState, frame, r13, 0, {3});
    message = 40;
  }
  Post(dispatcher, 37);
  Post(dispatcher, message);
  m.set_unknown_9656(1);
  return 0;
}

// --- A page's fade out and movie run (sub_82261710, r4 the page's started
// word): the first time, ScreenFades::FadeOut and the word 1; then
// UiMovie::Run on movie 42. Answers 1 once both fades are done. ---

uint32_t FadeOutAndRun(uint32_t sp, uint64_t r13, uint32_t movie_id, uint32_t started,
                       const uint32_t lr[3]) {
  const uint32_t frame = Frame(sp, 112);
  const uint32_t movie = FindMovie(frame, r13, movie_id, lr[0]);
  if (guest::LoadU32(started) == 0) {
    Call(kFadeOut, frame, r13, lr[1], {G::fades_out(), 0, 0, 0, 0});
    guest::StoreU32(started, 1);
  }
  Call(kMovieRun, frame, r13, lr[2], {movie, 0});
  return (G::fade_count0() | G::fade_count1()) == 0 ? 1 : 0;
}

uint32_t Screen8FadeOut(uint32_t sp, uint64_t r13, uint32_t started) {
  constexpr uint32_t kLr[3] = {0x82261740, 0x8226176C, 0x82261780};
  return FadeOutAndRun(sp, r13, 42, started, kLr);
}

// --- Screen 8's ranking rows drawn (sub_822617C0, r3 the machine, r4 the
// first row, r5 0 to draw row 7 as the row before the first): on movie 42,
// rows 1 to 8 (node 8's children). A row within the read (+9640 rows) shows
// its rank (+9648 + row + 1), the gamertag (+24), the score (capped at
// 9,999,999), the score over the races, a column (capped at 9,999), the
// races (capped at 9,999) and the car logo; the others are hidden. ---

uint64_t Screen8DrawRows(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t first, uint32_t last_before) {
  const uint32_t frame = Frame(sp, 224);
  const schema::NetMachine m(machine);
  const uint32_t movie = FindMovie(frame, r13, 42, 0x822617F0);
  constexpr uint32_t kScoreCap = 9999999;
  uint64_t r3 = 0;
  for (uint32_t i = 0; i < 8; i++) {
    const uint32_t node_index = i + 1;
    const uint32_t row_node = uint32_t(Call(kFindNode, frame, r13, 0x82261818, {movie, 8, node_index}).r3);
    uint32_t index = i + first;
    if (i == 7 && last_before == 0) {
      index = first - 1;
    }
    if (!(int32_t(m.unknown_9640()) > int32_t(index))) {
      r3 = Call(kHideNode, frame, r13, 0x822619F0, {movie, 8, node_index}).r3;
      continue;
    }
    const uint32_t results = guest::LoadU32(kLeaderboardResults);
    const uint32_t offset = index * 48;
    const uint32_t row = guest::LoadU32(guest::LoadU32(results + 4) + 12) + offset;
    const uint32_t columns = guest::LoadU32(row + 44);
    const uint64_t score = guest::LoadU64(row + 16);
    uint64_t races = guest::LoadU64(columns + 40);
    const uint64_t shown_score = uint32_t(score) > kScoreCap ? kScoreCap : score;
    const uint64_t average = uint32_t(races) != 0 ? uint32_t(score) / uint32_t(races) : 0;
    const uint32_t columns2 = guest::LoadU32(guest::LoadU32(guest::LoadU32(results + 4) + 12) + offset + 44);
    int64_t column = int64_t(guest::LoadU64(columns2 + 16));
    if (column > 9999) {
      column = 9999;
    }
    const uint64_t shown_column = uint64_t(int64_t(int32_t(column)));
    if (uint32_t(races) > 9999) {
      races = 9999;
    }
    const uint32_t logo_id = guest::LoadU32(columns2 + 64);
    Call(kShowNode, frame, r13, 0x822618D0, {movie, 8, node_index});
    uint64_t child = Call(kChild, frame, r13, 0x822618DC, {row_node, 0}).r3;
    Call(kSetNodeText, frame, r13, 0x822618F8, {movie, child, 8, uint64_t(m.unknown_9648() + index + 1)});
    child = Call(kChild, frame, r13, 0x82261904, {row_node, 1}).r3;
    const uint32_t name_row = guest::LoadU32(guest::LoadU32(guest::LoadU32(kLeaderboardResults) + 4) + 12) + offset;
    Call(kSetNodeCharText, frame, r13, 0x82261924, {movie, child, name_row + 24});
    child = Call(kChild, frame, r13, 0x82261930, {row_node, 6}).r3;
    Call(kSetNodeText, frame, r13, 0x82261944, {movie, child, 8, shown_score});
    child = Call(kChild, frame, r13, 0x82261950, {row_node, 7}).r3;
    Call(kSetNodeText, frame, r13, 0x82261964, {movie, child, 8, average});
    child = Call(kChild, frame, r13, 0x82261970, {row_node, 8}).r3;
    Call(kSetNodeText, frame, r13, 0x82261984, {movie, child, 326, shown_column});
    child = Call(kChild, frame, r13, 0x82261990, {row_node, 9}).r3;
    Call(kSetNodeText, frame, r13, 0x822619A4, {movie, child, 8, races});
    const uint64_t node = Call(kFindNode, frame, r13, 0x822619B4, {movie, 8, node_index}).r3;
    const uint64_t logo_node = Call(kChild, frame, r13, 0x822619BC, {node, 2}).r3;
    const uint64_t logo = Call(kCarLogo, frame, r13, 0x822619C8, {logo_id}).r3;
    r3 = Call(kChild, frame, r13, 0x822619D8, {logo_node, 0}).r3;
    schema::UiMovieNode(uint32_t(r3)).set_texture_entry(uint32_t(logo));
  }
  return r3;
}

// --- Screen 8's player row (sub_82261A08): on movie 42's node 18, the
// player's rank, score (capped at 9,999,999), average and two columns
// (capped at 9,999) when ranked ([0x82816120] above 0), else the dash
// strings at 0x820117B8 to 0x820117D0; the player's name (the user
// table's, WideCharToMultiByte into the frame) and the car logo of
// [0x826C7288]. ---

uint64_t Screen8DrawPlayer(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 416);
  const uint32_t movie = FindMovie(frame, r13, 42, 0x82261A2C);
  const uint32_t slot = uint32_t(Call(kSignedInSlot, frame, r13, 0x82261A3C, {0}).r3);
  const uint32_t rank = guest::LoadU32(0x82816120);
  if (int32_t(rank) > 0) {
    const uint32_t score = guest::LoadU32(kUserValues332 + slot * 4);
    const uint32_t shown_score = score > 9999999 ? 9999999 : score;
    const uint32_t average = guest::LoadU32(0x82816124);
    const uint32_t value364 = guest::LoadU32(kUserValues364 + slot * 4);
    const uint32_t column = value364 > 9999 ? 9999 : value364;
    uint32_t races = guest::LoadU32(kUserValues348 + slot * 4);
    if (races > 9999) {
      races = 9999;
    }
    Call(kSetText, frame, r13, 0x82261AC4, {movie, 18, 0, 8, rank});
    Call(kSetText, frame, r13, 0x82261ADC, {movie, 18, 6, 8, shown_score});
    Call(kSetText, frame, r13, 0x82261AF4, {movie, 18, 7, 8, average});
    Call(kSetText, frame, r13, 0x82261B0C, {movie, 18, 8, 326, column});
    Call(kSetText, frame, r13, 0x82261B24, {movie, 18, 9, 8, races});
  } else {
    Call(kSetCharText, frame, r13, 0x82261B3C, {movie, 18, 0, 0x820117D0});
    Call(kSetCharText, frame, r13, 0x82261B54, {movie, 18, 6, 0x820117C8});
    Call(kSetCharText, frame, r13, 0x82261B70, {movie, 18, 7, 0x820117C0});
    Call(kSetCharText, frame, r13, 0x82261B88, {movie, 18, 8, 0x820117B8});
    Call(kSetCharText, frame, r13, 0x82261BA0, {movie, 18, 9, 0x820117C0});
  }
  const uint32_t name = frame + 96;  // 256 bytes
  Call(kWideCharToMultiByte, frame, r13, 0x82261BCC,
       {0, 0, kUserTable + 14 + slot * 32, uint64_t(int64_t(-1)), name, 256, 0, 0});
  Call(kSetCharText, frame, r13, 0x82261BE0, {movie, 18, 1, name});
  const uint64_t node = Call(kFindNode, frame, r13, 0x82261BF0, {movie, 18, 2}).r3;
  const uint64_t logo = Call(kCarLogo, frame, r13, 0x82261C00, {guest::LoadU32(0x826C7288)}).r3;
  const uint64_t r3 = Call(kChild, frame, r13, 0x82261C10, {node, 0}).r3;
  schema::UiMovieNode(uint32_t(r3)).set_texture_entry(uint32_t(logo));
  return r3;
}

// --- Screen 8's read started (sub_82261C20, r3 the machine, r4 the
// dispatcher): the player's leaderboard read (sub_822603D8(0)),
// [0x828161DC] 6, message 16, page 1, +9664 0. ---

lifted::Result Screen8StartRead(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher) {
  const uint32_t frame = Frame(sp, 112);
  const lifted::Result result = StartLeaderboardRead(frame, r13, 0);
  guest::StoreU32(G::dialog10_word_address(), 6);
  Post(dispatcher, 16);
  const schema::PageObject pages = Screen8Pages();
  const uint32_t page = pages.page();
  if (int32_t(page) != 1) {
    pages.set_previous_page(page);
  }
  pages.set_step(kNone);
  pages.set_page(1);
  pages.set_queued_step(kNone);
  schema::NetMachine(machine).set_unknown_9664(0);
  return result;
}

// The ranking list menu reset: no wrap, the list scrolling past 7 rows
// (the rows shown 7) or not, every word 0, the last item `last_item`.
// Shared by sub_82261CE8 and sub_82261E38 (their stores in order).
void ResetRankingMenu(uint32_t rows, uint32_t last_item) {
  const schema::FrontEndMenu menu = Screen8Menu();
  if (int32_t(rows) > 7) {
    menu.set_list_wrapped(0);
    menu.set_first_row(0);
    menu.set_rows_shown(7);
  } else {
    menu.set_wrapped(0);
    menu.set_visible_row(0);
    menu.set_previous_row(0);
    menu.set_shoulders_step(0);
  }
  menu.set_left_right_steps(0);
  menu.set_up_down_locked(0);
  menu.set_player(0);
  menu.set_side(0);
  menu.set_last_item(last_item);
  menu.set_moved(0);
  menu.set_previous(0);
  menu.set_cursor(0);
  menu.set_wraps(0);
  menu.set_first_item(0);
}

// --- Screen 8's Enter (sub_82261CE8, its (4, 1) state): the movie set up
// (sub_82261418), the machine's words cleared (+9660 and +9664 1), the
// read's rows (+9640) and rows in all (+9644), step 0 into page 0, and the
// ranking menu reset with the cursor at 0. ---

uint64_t Screen8Enter(uint32_t sp, uint64_t r13, uint32_t machine) {
  const uint32_t frame = Frame(sp, 96);
  const uint64_t r3 = Screen8SetUpMovie(frame, r13);
  const schema::NetMachine m(machine);
  m.set_unknown_9640(0);
  m.set_unknown_9644(0);
  m.set_back(0);
  m.set_race(0);
  m.set_again(0);
  m.set_unknown_9660(1);
  m.set_unknown_9664(1);
  m.set_unknown_9656(0);
  m.set_unknown_9648(0);
  m.set_unknown_9652(0);
  m.set_unknown_9640(guest::LoadU32(guest::LoadU32(guest::LoadU32(kLeaderboardResults) + 4) + 8));
  m.set_unknown_9644(guest::LoadU32(guest::LoadU32(guest::LoadU32(kLeaderboardResults) + 4) + 4));
  const schema::PageObject pages = Screen8Pages();
  const uint32_t page = pages.page();
  if (page != 0) {
    pages.set_previous_page(page);
  }
  pages.set_step(0);
  pages.set_queued_step(1);
  pages.set_next_page(0);
  pages.set_page(kNone);
  const uint32_t rows = m.unknown_9640();
  ResetRankingMenu(rows, rows == 0 ? 0 : rows - 1);
  SetCursor(0);
  SetRows(0);
  return r3;
}

// --- Screen 8's message handler (sub_82261E38): with +9660 1, on page 2
// (a read came) the list set up again at the asked rank (+9652, kept within
// the read) and drawn (sub_822617C0, sub_82261A08), on page 4 step 3 into
// page 5; with +9660 0, on pages 1 and 2, page 4. Then +9664 1, +9656 0. ---

uint64_t Screen8OnRead(uint32_t sp, uint64_t r13, uint32_t machine) {
  const uint32_t frame = Frame(sp, 112);
  const schema::NetMachine m(machine);
  uint64_t r3 = machine;
  const schema::PageObject pages = Screen8Pages();
  const uint32_t page = pages.page();
  if (int32_t(m.unknown_9660()) == 1) {
    if (int32_t(page) == 2) {
      const uint32_t current = pages.page();
      if (current != 0) {
        pages.set_previous_page(current);
      }
      pages.set_step(1);
      pages.set_next_page(0);
      pages.set_queued_step(kNone);
      pages.set_page(kNone);
      const uint32_t rows = guest::LoadU32(guest::LoadU32(guest::LoadU32(kLeaderboardResults) + 4) + 8);
      m.set_unknown_9640(rows);
      m.set_unknown_9644(guest::LoadU32(guest::LoadU32(guest::LoadU32(kLeaderboardResults) + 4) + 4));
      ResetRankingMenu(rows, int32_t(rows) > 7 ? rows - 1 : 6);
      const uint32_t first = m.unknown_9648();
      const uint32_t shown = m.unknown_9640();
      const uint32_t end = first + shown;
      if (!(int32_t(end) > int32_t(m.unknown_9652()))) {
        m.set_unknown_9652(end - 1);
      }
      const uint32_t asked = m.unknown_9652();
      const uint32_t cursor = asked - first;
      uint32_t row = 0;
      if (!(int32_t(end) > int32_t(asked + 7))) {
        row = cursor - shown + 7;
      }
      SetCursor(cursor);
      SetRows(row);
      uint32_t first_row = 0;
      if (int32_t(m.unknown_9640()) > 7) {
        first_row = Screen8Menu().cursor() - Screen8Menu().visible_row();
      }
      Screen8DrawRows(frame, r13, machine, first_row, 1);
      r3 = Screen8DrawPlayer(frame, r13);
    } else if (int32_t(page) == 4) {
      if (int32_t(page) != 5) {
        pages.set_previous_page(page);
      }
      pages.set_step(3);
      pages.set_page(kNone);
      pages.set_next_page(5);
      pages.set_queued_step(kNone);
    }
  } else if (page - 1 <= 1) {
    const uint32_t current = pages.page();
    if (int32_t(current) != 4) {
      pages.set_previous_page(current);
    }
    pages.set_page(4);
    pages.set_step(kNone);
    pages.set_queued_step(kNone);
  }
  m.set_unknown_9664(1);
  m.set_unknown_9656(0);
  return r3;
}

// --- Screen 8's input page (sub_82262040, r3 the machine, r4 the
// dispatcher): up at the list's top (buttons 153, 167) or down at its last
// read row (154, 168) reads the next ranks; else the menu stepped
// (Menu::StepList past 7 rows), 158 back (step 3 into page 5), 159 or 160
// the row's gamer card, page up (155, 169) and down (156, 170) while the
// cursor didn't move, 163 top, 164 bottom, 161 and 162 the reads before
// and after, 157 the player's own rank; a scroll needing a read starts it
// (sub_82261C20). A moved cursor draws the list again (step 2 into page
// 0). ---

uint64_t Screen8Input(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher) {
  const uint32_t frame = Frame(sp, 144);
  const schema::NetMachine m(machine);
  {
    const schema::FrontEndMenu menu = Screen8Menu();
    const uint32_t visible_row = menu.visible_row();
    const uint32_t cursor = menu.cursor();
    Call(kDebugPrint, frame, r13, 0x8226207C, {500, 100, 0, 0x820117D4, cursor, visible_row});
  }
  const uint32_t mapper = PlayerMapper();
  uint64_t r3 = 0;

  // The read before or after, at the list's ends.
  bool at_end = false;
  bool up = false;
  if (MapperHeld(mapper, frame, r13, 153, 0x822620B8) || MapperHeld(mapper, frame, r13, 167, 0x822620E4)) {
    at_end = true;
    up = true;
  } else if (MapperHeld(mapper, frame, r13, 154, 0x82262110) ||
             MapperHeld(mapper, frame, r13, 168, 0x8226213C)) {
    at_end = true;
  }
  if (at_end) {
    const uint32_t cursor = Screen8Menu().cursor();
    bool read = false;
    uint32_t asked = 0;
    if (up) {
      if (cursor == 0 && int32_t(m.unknown_9648()) > 0) {
        Call(kMenuSoundPlay, frame, r13, 0x822621AC, {4});
        asked = m.unknown_9648() + Screen8Menu().cursor() - 1;
        read = true;
      }
    } else if (int32_t(cursor) == 99 && int32_t(m.unknown_9644()) > int32_t(m.unknown_9648() + 100)) {
      Call(kMenuSoundPlay, frame, r13, 0x82262170, {4});
      asked = m.unknown_9648() + Screen8Menu().cursor() + 1;
      read = true;
    }
    if (read) {
      m.set_unknown_9652(asked);
      return Screen8StartRead(frame, r13, machine, dispatcher).r3;
    }
  }

  const uint32_t menu_address = G::screen8_menu_address();
  if (int32_t(m.unknown_9640()) > 7) {
    Call(kMenuStepList, frame, r13, 0x822621F0, {guest::LoadU32(menu_address)});
  } else {
    Call(kMenuStep, frame, r13, 0x822621E8, {guest::LoadU32(menu_address)});
  }
  auto pressed = [&](uint32_t button, uint32_t lr) {
    r3 = Call(kMenuPressed, frame, r13, lr, {guest::LoadU32(menu_address), button}).r3;
    return int32_t(r3) != 0;
  };
  if (pressed(158, 0x822621FC)) {
    r3 = Call(kMenuSoundPlay, frame, r13, 0x82262214, {2}).r3;
    const schema::PageObject pages = Screen8Pages();
    const uint32_t page = pages.page();
    if (int32_t(page) != 5) {
      pages.set_previous_page(page);
    }
    pages.set_queued_step(kNone);
    pages.set_page(kNone);
    pages.set_step(3);
    pages.set_next_page(5);
  } else if (pressed(159, 0x82262250) || pressed(160, 0x82262264)) {
    const uint32_t cursor = Screen8Menu().cursor();
    if (int32_t(m.unknown_9640()) > int32_t(cursor)) {
      const uint32_t rows = guest::LoadU32(guest::LoadU32(guest::LoadU32(kLeaderboardResults) + 4) + 12);
      r3 = Call(kShowGamerCard, frame, r13, 0x82262474,
                {G::player_controller(), guest::LoadU64(rows + cursor * 48)}).r3;
    }
  } else {
    // A scroll: its answer 1 asks for a read.
    bool scrolled = true;
    uint32_t answer = 0;
    bool done = false;
    if (Screen8Menu().moved() == 0 &&
        (MapperHeld(mapper, frame, r13, 155, 0x822622A0) || MapperHeld(mapper, frame, r13, 169, 0x822622CC))) {
      Call(kMenuSoundPlay, frame, r13, 0x822622DC, {4});
      answer = Screen8PageUp(machine);
      done = true;
    }
    if (!done && Screen8Menu().moved() == 0 &&
        (MapperHeld(mapper, frame, r13, 156, 0x8226231C) || MapperHeld(mapper, frame, r13, 170, 0x82262348))) {
      Call(kMenuSoundPlay, frame, r13, 0x82262358, {4});
      answer = Screen8PageDown(machine);
      done = true;
    }
    if (!done) {
      if (pressed(163, 0x82262370)) {
        Call(kMenuSoundPlay, frame, r13, 0x82262380, {0});
        answer = Screen8Top(machine);
      } else if (pressed(164, 0x82262398)) {
        Call(kMenuSoundPlay, frame, r13, 0x822623A8, {0});
        answer = Screen8Bottom(machine);
      } else if (pressed(161, 0x822623C0)) {
        Call(kMenuSoundPlay, frame, r13, 0x822623D0, {0});
        answer = Screen8PreviousRead(machine);
      } else if (pressed(162, 0x822623E8)) {
        Call(kMenuSoundPlay, frame, r13, 0x822623F8, {0});
        answer = Screen8NextRead(machine);
      } else if (pressed(157, 0x82262410)) {
        Call(kMenuSoundPlay, frame, r13, 0x82262420, {0});
        answer = Screen8OwnRank(machine);
      } else {
        scrolled = false;
      }
    }
    if (scrolled) {
      r3 = answer;
      if (int32_t(answer) == 1) {
        r3 = Screen8StartRead(frame, r13, machine, dispatcher).r3;
      }
    }
  }

  if (Screen8Menu().moved() != 0) {
    r3 = Call(kMenuSoundPlay, frame, r13, 0x8226248C, {4}).r3;
    const schema::PageObject pages = Screen8Pages();
    const uint32_t page = pages.page();
    if (page != 0) {
      pages.set_previous_page(page);
    }
    pages.set_queued_step(kNone);
    pages.set_page(kNone);
    pages.set_step(2);
    pages.set_next_page(0);
  }
  return r3;
}

// Both fades done (the fade counts 0), as the originals' cntlzw pair answers.
uint32_t FadesDone() {
  return (G::fade_count0() | G::fade_count1()) == 0 ? 1 : 0;
}

// --- Screen 8's opening page (sub_822624C0, r4 the page's started word):
// the first time, the rows and the player drawn, node 2's text 959 with the
// float at 0x82000A30 and its scroll, sequences 38, 39 and 0 played and
// looped and 37 played, ScreenFades::FadeIn, node 6 shown past 7 rows; then
// the movie run. Answers 1 once the fades are done. ---

uint32_t Screen8Open(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started) {
  const uint32_t frame = Frame(sp, 128);
  const schema::NetMachine m(machine);
  const uint32_t movie = FindMovie(frame, r13, 42, 0x822624EC);
  if (guest::LoadU32(started) == 0) {
    Screen8DrawRows(frame, r13, machine, Screen8Menu().cursor(), 1);
    Screen8DrawPlayer(frame, r13);
    Call(kSetText, frame, r13, 0x82262530, {movie, 2, 0, 959});
    lifted::ScalarFloatMode();
    const double scale = double(std::bit_cast<float>(guest::LoadU32(kTextScale)));
    Call(kSetTextFloat, frame, r13, 0x8226254C, {movie, 2, 0, 300}, scale);
    Call(kScrollText, frame, r13, 0x82262560, {movie, 2, 0, 1});
    Call(kPlayNamed, frame, r13, 0x8226257C, {movie, 38, 0, 0, 0, 0});
    Call(kLoopNamed, frame, r13, 0x82262588, {movie, 38});
    Call(kPlayNamed, frame, r13, 0x822625A4, {movie, 39, 0, 0, 0, 0});
    Call(kLoopNamed, frame, r13, 0x822625B0, {movie, 39});
    Call(kPlayNamed, frame, r13, 0x822625CC, {movie, 0, 0, 0, 0, 0});
    Call(kLoopNamed, frame, r13, 0x822625D8, {movie, 0});
    Call(kPlayNamed, frame, r13, 0x822625F4, {movie, 37, 0, 0, 0, 0});
    Call(kFadeIn, frame, r13, 0x82262610, {G::fades_passes(), 0, 0, 0, 0});
    if (int32_t(m.unknown_9644()) > 7) {
      Call(kShowNode, frame, r13, 0x82262634, {movie, kAllNodes, 6});
    } else {
      Call(kHideNode, frame, r13, 0x8226262C, {movie, kAllNodes, 6});
    }
    guest::StoreU32(started, 1);
  }
  Call(kMovieRun, frame, r13, 0x82262648, {movie, 0});
  return FadesDone();
}

// The list's arrows: node 16 hidden at the first rank (the list at its top
// and the read from rank 0), node 17 at the last (the list at its bottom and
// the read holding the last rank). The calls' return addresses by caller.
void ShowArrows(uint32_t frame, uint64_t r13, const schema::NetMachine& m, uint32_t movie, uint32_t hide16_lr,
                uint32_t show16_lr, uint32_t hide17_lr, uint32_t show17_lr) {
  if (Screen8Menu().cursor() - Screen8Menu().visible_row() == 0 && m.unknown_9648() == 0) {
    Call(kHideNode, frame, r13, hide16_lr, {movie, kAllNodes, 16});
  } else {
    Call(kShowNode, frame, r13, show16_lr, {movie, kAllNodes, 16});
  }
  const uint32_t shown = m.unknown_9640();
  const uint32_t top = Screen8Menu().cursor() - Screen8Menu().visible_row();
  if (int32_t(shown - 7) == int32_t(top) && int32_t(m.unknown_9644()) == int32_t(m.unknown_9648() + shown)) {
    Call(kHideNode, frame, r13, hide17_lr, {movie, kAllNodes, 17});
  } else {
    Call(kShowNode, frame, r13, show17_lr, {movie, kAllNodes, 17});
  }
}

// --- Screen 8's list redrawn (sub_82262678, r4 the step's started word):
// the first time, the row sequences 23 to 29 finished, the rows drawn, the
// cursor row's sequence played and looped, the arrows (nodes 16 and 17)
// shown unless at the list's first or last rank; then the movie run.
// Answers 1. ---

uint32_t Screen8Redraw(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started) {
  const uint32_t frame = Frame(sp, 128);
  const schema::NetMachine m(machine);
  const uint32_t movie = FindMovie(frame, r13, 42, 0x822626A4);
  if (guest::LoadU32(started) == 0) {
    for (uint32_t i = 0; i < 7; i++) {
      Call(kFinishNamed, frame, r13, 0x822626C4, {movie, i + 23});
    }
    uint32_t first = 0;
    if (int32_t(m.unknown_9640()) > 7) {
      first = Screen8Menu().cursor() - Screen8Menu().visible_row();
    }
    Screen8DrawRows(frame, r13, machine, first, 1);
    uint32_t row;
    if (int32_t(m.unknown_9644()) < 7) {
      Call(kPlayNamed, frame, r13, 0x8226274C, {movie, Screen8Menu().cursor() + 23, 0, 0, 0, 0});
      row = Screen8Menu().cursor();
    } else {
      Call(kPlayNamed, frame, r13, 0x82262734, {movie, Screen8Menu().visible_row() + 23, 0, 0, 0, 0});
      row = Screen8Menu().visible_row();
    }
    Call(kLoopNamed, frame, r13, 0x82262760, {movie, row + 23});
    ShowArrows(frame, r13, m, movie, 0x82262790, 0x822627A4, 0x822627E8, 0x822627FC);
    guest::StoreU32(started, 1);
  }
  Call(kMovieRun, frame, r13, 0x82262810, {movie, 0});
  return 1;
}

// --- Screen 8's cursor moved (sub_82262820, r4 the step's started word):
// the first time, the arrows' sequences 30 and 31 and the old row's
// finished, the new row's played and looped; up to 7 rows the rows drawn
// from 0, past 7 the scroll's arrow sequence (30 up, 31 down, when the
// visible row didn't change) played, the rows drawn (row 7 as the row
// before unless scrolled down) and the arrows set; then the movie run.
// Answers 1. ---

uint32_t Screen8CursorMoved(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started) {
  const uint32_t frame = Frame(sp, 144);
  const schema::NetMachine m(machine);
  const uint32_t movie = FindMovie(frame, r13, 42, 0x8226284C);
  if (guest::LoadU32(started) == 0) {
    if (!(int32_t(m.unknown_9640()) > 7)) {
      Call(kFinishNamed, frame, r13, 0x82262874, {movie, 31});
      Call(kFinishNamed, frame, r13, 0x82262880, {movie, 30});
      Call(kFinishNamed, frame, r13, 0x82262898, {movie, Screen8Menu().previous() + 23});
      Call(kPlayNamed, frame, r13, 0x822628BC, {movie, Screen8Menu().cursor() + 23, 0, 0, 0, 0});
      Call(kLoopNamed, frame, r13, 0x822628D0, {movie, Screen8Menu().cursor() + 23});
      Screen8DrawRows(frame, r13, machine, 0, 1);
    } else {
      Call(kFinishNamed, frame, r13, 0x822628E8, {movie, 31});
      Call(kFinishNamed, frame, r13, 0x822628F4, {movie, 30});
      Call(kFinishNamed, frame, r13, 0x8226290C, {movie, Screen8Menu().previous_row() + 23});
      Call(kPlayNamed, frame, r13, 0x82262930, {movie, Screen8Menu().visible_row() + 23, 0, 0, 0, 0});
      Call(kLoopNamed, frame, r13, 0x82262944, {movie, Screen8Menu().visible_row() + 23});
      uint32_t last_before = 1;
      const schema::FrontEndMenu menu = Screen8Menu();
      if (menu.previous_row() == menu.visible_row()) {
        const int32_t moved = int32_t(menu.moved());
        uint32_t sequence = 0;
        if (moved == -1) {
          sequence = 30;
        } else if (moved == 1) {
          sequence = 31;
          last_before = 0;
        }
        if (sequence != 0) {
          Call(kPlayNamed, frame, r13, 0x82262998, {movie, sequence, 0, 0, 0, 0});
        }
      }
      uint32_t first = 0;
      if (int32_t(m.unknown_9640()) > 7) {
        first = Screen8Menu().cursor() - Screen8Menu().visible_row();
      }
      Screen8DrawRows(frame, r13, machine, first, last_before);
      ShowArrows(frame, r13, m, movie, 0x822629F8, 0x82262A0C, 0x82262A50, 0x82262A64);
    }
    guest::StoreU32(started, 1);
  }
  Call(kMovieRun, frame, r13, 0x82262A78, {movie, 0});
  return 1;
}

// --- Screen 8's message step (sub_82262E10, r3 the machine, r4 the
// dispatcher): with +9664 1, on page 0 the input (sub_82262040), on page 4
// [0x828161B0] 8, message 18 and +9664 0, on page 5 message 28; with +9664
// 0, the waits of pages 1 and 2 (sub_822614C0, sub_82261600) and page 3's
// read (sub_82260A30). ---

lifted::Result Screen8Step(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher, double f1) {
  const schema::NetMachine m(machine);
  const uint32_t page = Screen8Pages().page();
  if (int32_t(m.unknown_9664()) == 1) {
    switch (int32_t(page)) {
      case 0:
        return {Screen8Input(sp, r13, machine, dispatcher), f1};
      case 4:
        G::set_dialog12_reason(8);
        Post(dispatcher, 18);
        m.set_unknown_9664(0);
        break;
      case 5:
        Post(dispatcher, 28);
        break;
      default:
        break;
    }
    return {machine, f1};
  }
  switch (int32_t(page)) {
    case 1:
      return {Screen8WaitForRead(sp, r13, dispatcher), f1};
    case 2:
      return {Screen8WaitForNewRead(sp, r13, machine, dispatcher), f1};
    case 3:
      return Screen8ReadRanks(sp, r13, machine);
    default:
      return {machine, f1};
  }
}

// --- Screen 8's update (sub_82262F20, its (5, 0) state): the page's step
// (0 opening, 1 redrawn, 2 the cursor moved, 3 the fade out), the next step
// or page once it answers nonzero; with no step, the movie run unless on
// page 5. ---

uint64_t Screen8Update(uint32_t sp, uint64_t r13, uint32_t machine) {
  const uint32_t frame = Frame(sp, 112);
  guest::StoreU32(frame + 80, 42);
  uint64_t r3 = Call(kMoviesFind, frame, r13, 0x82262F50, {kMovieTable, frame + 80}).r3;
  const schema::PageObject pages = Screen8Pages();
  const uint32_t started = pages.step_started_address();
  const uint32_t step = pages.step();
  if (step == kNone) {
    if (int32_t(pages.page()) != 5) {
      r3 = Call(kMovieRun, frame, r13, 0x82262F80, {schema::UiMovieTableValue(uint32_t(r3)).value(), 0}).r3;
    }
    return r3;
  }
  if (step <= 3) {
    switch (step) {
      case 0: r3 = Screen8Open(frame, r13, machine, started); break;
      case 1: r3 = Screen8Redraw(frame, r13, machine, started); break;
      case 2: r3 = Screen8CursorMoved(frame, r13, machine, started); break;
      default: r3 = Screen8FadeOut(frame, r13, started); break;
    }
    if (int32_t(r3) == 0) {
      return r3;
    }
  }
  AdvancePages(Screen8Pages());
  return r3;
}

// --- Screen 9's words (sub_82263058, sub_82263068): +9644 1 or 0. ---

void Screen9Set9644(uint32_t machine) { schema::NetMachine(machine).set_unknown_9644(1); }
void Screen9Clear9644(uint32_t machine) { schema::NetMachine(machine).set_unknown_9644(0); }

// The screen 9 machine's page object ([0x8281614C]).
schema::PageObject Screen9Pages() { return G::screen9_pages<schema::PageObject>(); }

// --- Screen 9's step to page 2 (sub_82263078): the page before kept unless
// 2, step 5 then page 2; +9648 and +9640 1. ---

void Screen9ToPage2(uint32_t machine) {
  const schema::PageObject pages = Screen9Pages();
  const uint32_t page = pages.page();
  if (int32_t(page) != 2) {
    pages.set_previous_page(page);
  }
  pages.set_queued_step(kNone);
  pages.set_step(5);
  pages.set_next_page(2);
  pages.set_page(kNone);
  const schema::NetMachine m(machine);
  m.set_unknown_9648(1);
  m.set_unknown_9640(1);
}

// --- Screen 9's open state (sub_82263340): as screen 8's. ---

void Screen9Opened(uint32_t machine) {
  Opened(machine, Screen9Pages());
}

// --- Screen 9's movie finished (sub_82263390): UiMovie::FinishAll on movie
// 43. ---

lifted::Result Screen9FinishMovie(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 96);
  const uint32_t movie = FindMovie(frame, r13, 43, 0x822633B4);
  return Call(kFinishAll, frame, r13, 0x822633BC, {movie});
}

// --- Screen 9's leave (sub_822633D0): with +9648 1, [0x8281615C] 1 and
// message 12, else message 13; state 9. ---

void Screen9Leave(uint32_t machine, uint32_t dispatcher) {
  const schema::NetMachine m(machine);
  uint32_t message;
  if (int32_t(m.unknown_9648()) == 1) {
    guest::StoreU32(0x8281615C, 1);
    message = 12;
  } else {
    message = 13;
  }
  Post(dispatcher, message);
  m.set_state(9);
}

// The screen 9 machine's menu ([0x82816150]: its status page's three
// items).
uint32_t Screen9Menu() { return guest::LoadU32(G::screen9_menu_address()); }

// --- Screen 9's status shown (sub_82263508, r4 the page's started word):
// the first time, sequence 45 played and looped; the cursor's item
// sequence (cursor + 7) played and looped, or node 5 of 3 grayed (179)
// when on item 0 with +9680 not 1; the wins against losses sequence (61
// fewer, 62 more with +9676 0, else 64) played and looped; for the slots
// [0x826C7280] counts (up to 3), each side's lamp sequences (50, 52, 54 and
// 56, 58, 60 lit when +9668 and +9672 count past it) and nodes 40 to 45
// shown, the others hidden; then the movie run. Answers 1. ---

uint32_t Screen9ShowStatus(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started) {
  const uint32_t frame = Frame(sp, 160);
  const schema::NetMachine m(machine);
  const uint32_t movie = FindMovie(frame, r13, 43, 0x82263534);
  if (guest::LoadU32(started) == 0) {
    Call(kPlayNamed, frame, r13, 0x82263560, {movie, 45, 0, 0, 0, 0});
    Call(kLoopNamed, frame, r13, 0x8226356C, {movie, 45});
    const uint32_t cursor = schema::FrontEndMenu(Screen9Menu()).cursor();
    if (cursor == 0 && int32_t(m.unknown_9680()) != 1) {
      const uint64_t node = Call(kFindNode, frame, r13, 0x8226359C, {movie, 3, 5}).r3;
      Call(0x821E7DA0, frame, r13, 0x822635B4, {movie, node, 179, 179, 179});  // UiNode::SetRgb
    } else {
      Call(kPlayNamed, frame, r13, 0x822635D4, {movie, cursor + 7, 0, 0, 0, 0});
      Call(kLoopNamed, frame, r13, 0x822635E8, {movie, schema::FrontEndMenu(Screen9Menu()).cursor() + 7});
    }
    const int32_t theirs = int32_t(m.unknown_9672());
    const int32_t ours = int32_t(m.unknown_9668());
    uint32_t sequence;
    if (theirs < ours) {
      sequence = 61;
      Call(kPlayNamed, frame, r13, 0x82263614, {movie, sequence, 0, 0, 0, 0});
    } else if (theirs > ours && m.unknown_9676() == 0) {
      sequence = 62;
      Call(kPlayNamed, frame, r13, 0x82263648, {movie, sequence, 0, 0, 0, 0});
    } else {
      sequence = 64;
      Call(kPlayNamed, frame, r13, 0x8226366C, {movie, sequence, 0, 0, 0, 0});
    }
    Call(kLoopNamed, frame, r13, 0x82263678, {movie, sequence});
    uint32_t slot = 0;
    for (uint32_t lamp = 50; int32_t(lamp) < 56; lamp += 2, slot++) {
      if (guest::LoadU32(0x826C7280) > slot) {
        if (int32_t(m.unknown_9668()) > int32_t(slot)) {
          Call(kPlayNamed, frame, r13, 0x822636B8, {movie, lamp, 0, 0, 0, 0});
          Call(kLoopNamed, frame, r13, 0x822636C4, {movie, lamp});
        } else {
          Call(kPlayNamed, frame, r13, 0x822636D0, {movie, lamp - 1, 0, 0, 0, 0});
        }
        if (int32_t(m.unknown_9672()) > int32_t(slot)) {
          Call(kPlayNamed, frame, r13, 0x822636FC, {movie, lamp + 6, 0, 0, 0, 0});
          Call(kLoopNamed, frame, r13, 0x82263708, {movie, lamp + 6});
        } else {
          Call(kPlayNamed, frame, r13, 0x82263714, {movie, lamp + 5, 0, 0, 0, 0});
        }
        Call(kShowNode, frame, r13, 0x82263728, {movie, kAllNodes, slot + 40});
        Call(kShowNode, frame, r13, 0x82263738, {movie, kAllNodes, slot + 43});
      } else {
        Call(kHideNode, frame, r13, 0x8226374C, {movie, kAllNodes, slot + 40});
        Call(kHideNode, frame, r13, 0x8226375C, {movie, kAllNodes, slot + 43});
      }
    }
    guest::StoreU32(started, 1);
  }
  Call(kMovieRun, frame, r13, 0x82263780, {movie, 0});
  return 1;
}

// --- Screen 9's fade out (sub_82263790): as screen 8's, on movie 43. ---

uint32_t Screen9FadeOut(uint32_t sp, uint64_t r13, uint32_t started) {
  constexpr uint32_t kLr[3] = {0x822637C0, 0x822637EC, 0x82263800};
  return FadeOutAndRun(sp, r13, 43, started, kLr);
}

// --- Screen 9's item text (sub_82263840): node 2's text by the cursor (971
// or, with +9680 not 1, 976 on item 0; 972 on 1; 973 on 2; none past),
// then its set-up (sub_8211C5F8), the float text 300 and its scroll. ---

lifted::Result Screen9ItemText(uint32_t sp, uint64_t r13, uint32_t machine) {
  const uint32_t frame = Frame(sp, 112);
  const uint32_t movie = FindMovie(frame, r13, 43, 0x82263870);
  const uint32_t cursor = schema::FrontEndMenu(Screen9Menu()).cursor();
  uint32_t text = 0;
  if (cursor == 0) {
    text = int32_t(schema::NetMachine(machine).unknown_9680()) == 1 ? 971 : 976;
  } else if (cursor == 1) {
    text = 972;
  } else if (cursor < 3) {
    text = 973;
  }
  if (text != 0) {
    Call(kSetText, frame, r13, 0x822638C8, {movie, 2, 0, text});
  }
  Call(kTextReset, frame, r13, 0x822638D8, {movie, 2, 0});
  lifted::ScalarFloatMode();
  const double scale = double(std::bit_cast<float>(guest::LoadU32(kTextScale)));
  Call(kSetTextFloat, frame, r13, 0x822638F4, {movie, 2, 0, 300}, scale);
  return Call(kScrollText, frame, r13, 0x82263908, {movie, 2, 0, 1});
}

// --- Screen 9's node sets on movie 43 (node 0 shown, 2 and 10 hidden;
// node 1 hidden in the first, shown in the others; the nodes' textures):
// sub_82263920 (4 and 5: 0), sub_822639C8 (4, 5: 0; 6: 2; 7: 8),
// sub_82263A98 (4, 5: 0; 6, 7: 1). ---

uint64_t Screen9NodesA(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 112);
  const uint32_t movie = FindMovie(frame, r13, 43, 0x82263948);
  Call(kShowNode, frame, r13, 0x8226395C, {movie, 1, 0});
  Call(kHideNode, frame, r13, 0x8226396C, {movie, 1, 1});
  Call(kHideNode, frame, r13, 0x8226397C, {movie, 1, 2});
  Call(kHideNode, frame, r13, 0x8226398C, {movie, 1, 10});
  Call(kSetNodeTexture, frame, r13, 0x822639A0, {movie, 1, 4, 0});
  return Call(kSetNodeTexture, frame, r13, 0x822639B4, {movie, 1, 5, 0}).r3;
}

uint64_t Screen9NodesB(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 112);
  const uint32_t movie = FindMovie(frame, r13, 43, 0x822639F0);
  Call(kShowNode, frame, r13, 0x82263A04, {movie, 1, 0});
  Call(kShowNode, frame, r13, 0x82263A14, {movie, 1, 1});
  Call(kHideNode, frame, r13, 0x82263A24, {movie, 1, 2});
  Call(kHideNode, frame, r13, 0x82263A34, {movie, 1, 10});
  Call(kSetNodeTexture, frame, r13, 0x82263A48, {movie, 1, 4, 0});
  Call(kSetNodeTexture, frame, r13, 0x82263A5C, {movie, 1, 5, 0});
  Call(kSetNodeTexture, frame, r13, 0x82263A70, {movie, 1, 6, 2});
  return Call(kSetNodeTexture, frame, r13, 0x82263A84, {movie, 1, 7, 8}).r3;
}

uint64_t Screen9NodesC(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 112);
  const uint32_t movie = FindMovie(frame, r13, 43, 0x82263AC0);
  Call(kShowNode, frame, r13, 0x82263AD4, {movie, 1, 0});
  Call(kShowNode, frame, r13, 0x82263AE4, {movie, 1, 1});
  Call(kHideNode, frame, r13, 0x82263AF4, {movie, 1, 2});
  Call(kHideNode, frame, r13, 0x82263B04, {movie, 1, 10});
  Call(kSetNodeTexture, frame, r13, 0x82263B18, {movie, 1, 4, 0});
  Call(kSetNodeTexture, frame, r13, 0x82263B2C, {movie, 1, 5, 0});
  Call(kSetNodeTexture, frame, r13, 0x82263B40, {movie, 1, 6, 1});
  return Call(kSetNodeTexture, frame, r13, 0x82263B54, {movie, 1, 7, 1}).r3;
}

// --- Screen 9's message step (sub_82263B68): nothing while leaving (+9624,
// +9632, +9628 or +9636 set). With +9644 1 (the other player left,
// probably): on page 0, +9648 1, the sound manager's cue 2 stopped and bank
// 2 released, Sound::Play(1, 1), the session left (sub_82260800) when in
// state 4103 or 4107, the network state 3 and page 2; on page 1, step 4
// into page 0 and the node set B; on page 6, the reset below. With +9644
// not 1: on page 0 the node set B, on page 6 the reset. Page 6's reset:
// step 0 into page 0, the menu cleared (3 items, wrapping),
// ScreenFades::FadeOut(1) and the cursor on item 2. Then +9640 1. ---

uint64_t Screen9Step(uint32_t sp, uint64_t r13, uint32_t machine) {
  const uint32_t frame = Frame(sp, 160);
  const schema::NetMachine m(machine);
  if (int32_t(m.back()) == 1 || int32_t(m.again()) == 1 || int32_t(m.race()) == 1 ||
      int32_t(m.interrupted()) == 1) {
    return machine;
  }
  uint64_t r3 = machine;
  const schema::PageObject pages = Screen9Pages();
  const uint32_t page = pages.page();
  bool nodes_b = false;
  bool reset = false;
  if (int32_t(m.unknown_9644()) == 1) {
    if (page == 0) {
      m.set_unknown_9648(1);
      const uint32_t sound = G::sound_manager_address();
      guest::StoreU32(frame + 80, 0);
      guest::StoreU32(frame + 84, 2);
      uint32_t manager = guest::LoadU32(sound);
      Call(guest::LoadU32(schema::AudioManagerVtable(lifted::VtableWord(manager)).stop_cue_address()), frame, r13,
           0x82263C4C, {manager, frame + 84, frame + 80});
      manager = guest::LoadU32(sound);
      guest::StoreU32(frame + 88, 2);
      Call(guest::LoadU32(schema::AudioManagerVtable(lifted::VtableWord(manager)).release_bank_address()), frame,
           r13, 0x82263C68, {manager, frame + 88});
      guest::StoreU32(frame + 92, 1);
      guest::StoreU32(frame + 96, 1);
      Call(kSoundPlay, frame, r13, 0x82263C7C, {frame + 96, frame + 92});
      const int32_t state = int32_t(guest::LoadU32(kSessionState));
      if (state == 4103 || state == 4107) {
        LeaveSession(frame, r13);
      }
      r3 = Call(kSetNetworkState, frame, r13, 0, {3}).r3;
      const schema::PageObject p = Screen9Pages();
      const uint32_t current = p.page();
      if (int32_t(current) != 2) {
        p.set_previous_page(current);
      }
      p.set_page(2);
      p.set_step(kNone);
      p.set_queued_step(kNone);
    } else if (page == 1) {
      const uint32_t current = pages.page();
      if (current != 0) {
        pages.set_previous_page(current);
      }
      pages.set_queued_step(kNone);
      pages.set_step(4);
      pages.set_next_page(0);
      pages.set_page(kNone);
      nodes_b = true;
    } else if (page == 6) {
      reset = true;
    }
  } else if (page == 0) {
    nodes_b = true;
  } else if (int32_t(page) == 6) {
    reset = true;
  }
  if (nodes_b) {
    r3 = Screen9NodesB(frame, r13);
  }
  if (reset) {
    const uint32_t current = pages.page();
    if (current != 0) {
      pages.set_previous_page(current);
    }
    pages.set_step(0);
    pages.set_queued_step(1);
    pages.set_next_page(0);
    pages.set_page(kNone);
    const schema::FrontEndMenu menu(Screen9Menu());
    menu.set_first_item(0);
    menu.set_last_item(2);
    menu.set_wraps(1);
    menu.set_cursor(0);
    menu.set_previous(0);
    menu.set_moved(0);
    menu.set_wrapped(0);
    menu.set_visible_row(0);
    menu.set_previous_row(0);
    menu.set_side(0);
    menu.set_player(0);
    menu.set_up_down_locked(0);
    menu.set_left_right_steps(0);
    menu.set_shoulders_step(0);
    r3 = Call(kFadeOut, frame, r13, 0x82263D68, {1, 0, 0, 0, 0}).r3;
    const schema::FrontEndMenu after(Screen9Menu());
    after.set_previous(after.cursor());
    after.set_cursor(2);
  }
  m.set_unknown_9640(1);
  return r3;
}

// --- Screen 9's other player left (sub_82263D80, r4 the dispatcher): when
// [0x826C6E14] is 1, [0x828161B0] 6, message 18, the node set A and +9640
// 0. ---

uint64_t Screen9PlayerLeft(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher) {
  const uint32_t frame = Frame(sp, 96);
  if (guest::LoadU32(0x826C6E14) != 1) {
    return machine;
  }
  G::set_dialog12_reason(6);
  Post(dispatcher, 18);
  const uint64_t r3 = Screen9NodesA(frame, r13);
  schema::NetMachine(machine).set_unknown_9640(0);
  return r3;
}

// --- Screen 9's opening page (sub_82263E20, r4 the page's started word):
// the first time, node 3's +16 float (the one at 0x82008654 with
// [0x826C6E14] 0, else 0x82001FAC), the wins against losses texture on
// node 25 (0 fewer, 1 more with +9676 0, else 3), each slot's lamps (nodes
// 40 to 45, textures by +9668 and +9672) for the [0x826C7280] slots, the
// texts 312, 315 and 115 on node 3, node 8's texture, the item text, the
// player's name (node 32) and the picked session's name (node 36), the
// rank texts (nodes 26 to 31 and node 11, only with [0x826C6E14] 0), node
// 3's +16 the cursor times 40, sequences 66 and 0 played and looped, 65
// played, ScreenFades::FadeIn, +9688 0; then the movie run (+9688 1 when
// it answers 0). Answers 1 once the fades are done and +9688 is set. ---

uint32_t Screen9Open(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t started) {
  const uint32_t frame = Frame(sp, 512);
  const schema::NetMachine m(machine);
  const uint32_t slot = uint32_t(Call(kSignedInSlot, frame, r13, 0x82263E3C, {0}).r3);
  const uint32_t movie = FindMovie(frame, r13, 43, 0x82263E5C);
  if (guest::LoadU32(started) == 0) {
    uint32_t node;
    double value;
    if (guest::LoadU32(0x826C6E14) == 0) {
      node = uint32_t(Call(kFindNode, frame, r13, 0x82263E90, {movie, kAllNodes, 3}).r3);
      lifted::ScalarFloatMode();
      value = double(std::bit_cast<float>(guest::LoadU32(0x82008654)));
    } else {
      node = uint32_t(Call(kFindNode, frame, r13, 0x82263EA0, {movie, kAllNodes, 3}).r3);
      lifted::ScalarFloatMode();
      value = double(std::bit_cast<float>(guest::LoadU32(0x82001FAC)));
    }
    lifted::ScalarFloatMode();
    schema::UiMovie(node).set_live_scene_bits(std::bit_cast<uint32_t>(float(value)));
    const int32_t theirs = int32_t(m.unknown_9672());
    const int32_t ours = int32_t(m.unknown_9668());
    uint32_t texture;
    if (theirs < ours) {
      texture = 0;
    } else if (theirs > ours && m.unknown_9676() == 0) {
      texture = 1;
    } else {
      texture = 3;
    }
    Call(kSetNodeTexture, frame, r13, 0x82263EEC, {movie, kAllNodes, 25, texture});
    for (uint32_t lamp = 43; int32_t(lamp - 43) < 3; lamp++) {
      const uint32_t i = lamp - 43;
      if (guest::LoadU32(0x826C7280) > i) {
        uint32_t lit;
        if (int32_t(m.unknown_9668()) > int32_t(i)) {
          Call(kShowNode, frame, r13, 0x82263F24, {movie, lamp - 3, 0});
          lit = 1;
        } else {
          Call(kHideNode, frame, r13, 0x82263F30, {movie, lamp - 3, 0});
          lit = 0;
        }
        Call(kSetNodeTexture, frame, r13, 0x82263F44, {movie, lamp - 3, 1, lit});
        if (int32_t(m.unknown_9672()) > int32_t(i)) {
          Call(kShowNode, frame, r13, 0x82263F60, {movie, lamp, 0});
          lit = 1;
        } else {
          Call(kHideNode, frame, r13, 0x82263F6C, {movie, lamp, 0});
          lit = 0;
        }
        Call(kSetNodeTexture, frame, r13, 0x82263F80, {movie, lamp, 1, lit});
        Call(kShowNode, frame, r13, 0x82263F90, {movie, kAllNodes, lamp - 3});
        Call(kShowNode, frame, r13, 0x82263FA0, {movie, kAllNodes, lamp});
      } else {
        Call(kHideNode, frame, r13, 0x82263FB0, {movie, kAllNodes, lamp - 3});
        Call(kHideNode, frame, r13, 0x82263FC0, {movie, kAllNodes, lamp});
      }
    }
    Call(kSetText, frame, r13, 0x82263FE4, {movie, 3, 5, 312});
    Call(kSetText, frame, r13, 0x82263FF8, {movie, 3, 6, 315});
    Call(kSetText, frame, r13, 0x8226400C, {movie, 3, 7, 115});
    Call(kSetNodeTexture, frame, r13, 0x82264030,
         {movie, kAllNodes, 8, guest::LoadU32(0x826C6E14) != 0 ? 1u : 0u});
    Screen9ItemText(frame, r13, machine);
    // The player's name (the user table's 32-byte names from +14) into a
    // 256-byte buffer at frame+160.
    const uint32_t name = frame + 160;
    Call(kWideCharToMultiByte, frame, r13, 0x8226406C, {0, 0, kUserTable + 14 + slot * 32, ~0ull, name, 256, 0, 0});
    Call(kSetCharText, frame, r13, 0, {movie, kAllNodes, 32, name, name, 256, 0});
    // The picked session's 32 bytes, read to frame+128 and copied to frame+96.
    GetPickedSession(frame + 128);
    for (uint32_t i = 0; i < 32; i += 8) {
      guest::StoreU64(frame + 96 + i, guest::LoadU64(frame + 128 + i));
    }
    Call(kSetCharText, frame, r13, 0, {movie, kAllNodes, 36, frame + 96, name, 256, guest::LoadU64(frame + 128 + 16)});
    if (guest::LoadU32(0x826C6E14) == 0) {
      Call(kSetText, frame, r13, 0x822640E4, {movie, kAllNodes, 26, 324});
      Call(kSetText, frame, r13, 0x822640F8, {movie, kAllNodes, 27, 317});
      Call(kSetText, frame, r13, 0x8226410C, {movie, kAllNodes, 28, 318});
      Call(kSetText, frame, r13, 0x82264124, {movie, kAllNodes, 29, 8, m.unknown_9652()});
      const uint32_t shown = m.unknown_9656() > 9999999 ? 9999999 : m.unknown_9656();
      Call(kSetText, frame, r13, 0x82264154, {movie, kAllNodes, 30, 8, shown});
      Call(kSetText, frame, r13, 0x8226416C, {movie, kAllNodes, 31, 8, m.unknown_9660()});
      Call(kShowNode, frame, r13, 0x8226417C, {movie, kAllNodes, 11});
    } else {
      Call(kHideNode, frame, r13, 0x82264188, {movie, kAllNodes, 11});
    }
    const uint32_t cursor = schema::FrontEndMenu(Screen9Menu()).cursor();
    const uint32_t row = uint32_t(Call(kFindNode, frame, r13, 0x822641A4, {movie, 3, 0}).r3);
    // The original goes through frame+80 (std, lfd, fcfid, frsp).
    const int64_t offset = int64_t(int32_t(cursor * 40));
    guest::StoreU64(frame + 80, uint64_t(offset));
    lifted::ScalarFloatMode();
    schema::UiMovie(row).set_live_scene_bits(std::bit_cast<uint32_t>(float(double(offset))));
    Call(kPlayNamed, frame, r13, 0x822641E0, {movie, 66, 0, 0, 0, 0});
    Call(kLoopNamed, frame, r13, 0x822641EC, {movie, 66});
    Call(kPlayNamed, frame, r13, 0x82264208, {movie, 0, 0, 0, 0, 0});
    Call(kLoopNamed, frame, r13, 0x82264214, {movie, 0});
    Call(kPlayNamed, frame, r13, 0x82264230, {movie, 65, 0, 0, 0, 0});
    Call(kFadeIn, frame, r13, 0x8226424C, {G::fades_passes(), 0, 0, 0, 0});
    m.set_unknown_9688(0);
    guest::StoreU32(started, 1);
  }
  if (int32_t(Call(kMovieRun, frame, r13, 0x82264264, {movie, 0}).r3) == 0) {
    m.set_unknown_9688(1);
  }
  return (FadesDone() != 0 && m.unknown_9688() != 0) ? 1 : 0;
}

}  // namespace network_mode::screens1

// The ports' entries: the original's registers moved into the call, its r3
// (and f1 where the original's last call leaves one) moved back.

namespace s1 = network_mode::screens1;

#define S1_SP ctx.r1.u32, ctx.r13.u64

ITC_NATIVE_ENTRY_ALWAYS(8225F078) {
  const lifted::Result r = s1::Screen3Run(S1_SP, ctx.r3.u64, ctx.r4.u64, ctx.r5.u64, ctx.f1.f64);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}
ITC_NATIVE_ENTRY_ALWAYS(8225F100) { ctx.r3.u64 = s1::Screen3Update(S1_SP); }
ITC_NATIVE_ENTRY_ALWAYS(8225FB88) { s1::CopyHostName(ctx.r3.u32, ctx.r4.u32); }
ITC_NATIVE_ENTRY_ALWAYS(8225FCB8) { ctx.r3.u64 = s1::HostXuid(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(8225FD18) { ctx.r3.u64 = s1::PropertyCarLogo(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(8225FD78) { ctx.r3.u64 = s1::ContextGameMode(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(8225FDD0) { ctx.r3.u64 = s1::PropertyHostSetting(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(8225FE30) { ctx.r3.u64 = uint64_t(int64_t(s1::PropertyLowWord(ctx.r3.u32, 0x20000008))); }
ITC_NATIVE_ENTRY_ALWAYS(8225FE98) { ctx.r3.u64 = uint64_t(int64_t(s1::PropertyLowWord(ctx.r3.u32, 0x20000004))); }
ITC_NATIVE_ENTRY_ALWAYS(8225FF00) { ctx.r3.u64 = uint64_t(int64_t(s1::PropertyLowWord(ctx.r3.u32, 0x20000005))); }
ITC_NATIVE_ENTRY_ALWAYS(8225FF68) { ctx.r3.u64 = s1::Property7(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82260170) { ctx.r3.u64 = s1::SettingToSlot(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(822601B0) { ctx.r3.u64 = s1::SlotToSetting(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(822601F0) { ctx.r3.u64 = s1::ReadLeaderboardValues(S1_SP, ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(822603D8) {
  const lifted::Result r = s1::StartLeaderboardRead(S1_SP, ctx.r3.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}
ITC_NATIVE_ENTRY_ALWAYS(82260468) { ctx.r3.u64 = s1::MakeDefaultCar(S1_SP, ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82260680) { s1::SetPickedSession(ctx.r3.u32, ctx.r4.u64, ctx.r5.u32); }
ITC_NATIVE_ENTRY_ALWAYS(822606B8) { s1::GetPickedSession(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(822606E8) { s1::NoteError(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82260800) {
  const lifted::Result r = s1::LeaveSession(S1_SP);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}
ITC_NATIVE_ENTRY_ALWAYS(82260908) { ctx.r3.u64 = s1::OtherPlayerMuted(S1_SP, ctx.r3.u64); }
ITC_NATIVE_ENTRY_ALWAYS(822609F0) { s1::Screen8ToPage5(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82260A30) {
  const lifted::Result r = s1::Screen8ReadRanks(S1_SP, ctx.r3.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}
ITC_NATIVE_ENTRY_ALWAYS(82260AE8) { ctx.r3.u64 = s1::Screen8PageUp(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82260BC0) { ctx.r3.u64 = s1::Screen8PageDown(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82260CB8) { ctx.r3.u64 = s1::Screen8Top(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82260D38) { ctx.r3.u64 = s1::Screen8Bottom(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82260DF0) { ctx.r3.u64 = s1::Screen8PreviousRead(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82260E90) { ctx.r3.u64 = s1::Screen8NextRead(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82260F58) { ctx.r3.u64 = s1::Screen8OwnRank(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82261250) { s1::Screen8Opened(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(822612A0) {
  const lifted::Result r = s1::Screen8FinishMovie(S1_SP);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}
ITC_NATIVE_ENTRY_ALWAYS(822612E0) { s1::Screen8Leave(ctx.r3.u32, ctx.r4.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82261418) { ctx.r3.u64 = s1::Screen8SetUpMovie(S1_SP); }
ITC_NATIVE_ENTRY_ALWAYS(822614C0) { ctx.r3.u64 = s1::Screen8WaitForRead(S1_SP, ctx.r4.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82261600) { ctx.r3.u64 = s1::Screen8WaitForNewRead(S1_SP, ctx.r3.u32, ctx.r4.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82261710) { ctx.r3.u64 = s1::Screen8FadeOut(S1_SP, ctx.r4.u32); }
ITC_NATIVE_ENTRY_ALWAYS(822617C0) { ctx.r3.u64 = s1::Screen8DrawRows(S1_SP, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82261A08) { ctx.r3.u64 = s1::Screen8DrawPlayer(S1_SP); }
ITC_NATIVE_ENTRY_ALWAYS(82261C20) {
  const lifted::Result r = s1::Screen8StartRead(S1_SP, ctx.r3.u32, ctx.r4.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}
ITC_NATIVE_ENTRY_ALWAYS(82261CE8) { ctx.r3.u64 = s1::Screen8Enter(S1_SP, ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82261E38) { ctx.r3.u64 = s1::Screen8OnRead(S1_SP, ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82262040) { ctx.r3.u64 = s1::Screen8Input(S1_SP, ctx.r3.u32, ctx.r4.u32); }
ITC_NATIVE_ENTRY_ALWAYS(822624C0) { ctx.r3.u64 = s1::Screen8Open(S1_SP, ctx.r3.u32, ctx.r4.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82262678) { ctx.r3.u64 = s1::Screen8Redraw(S1_SP, ctx.r3.u32, ctx.r4.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82262820) { ctx.r3.u64 = s1::Screen8CursorMoved(S1_SP, ctx.r3.u32, ctx.r4.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82262E10) {
  const lifted::Result r = s1::Screen8Step(S1_SP, ctx.r3.u32, ctx.r4.u32, ctx.f1.f64);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}
ITC_NATIVE_ENTRY_ALWAYS(82262F20) { ctx.r3.u64 = s1::Screen8Update(S1_SP, ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82263058) { s1::Screen9Set9644(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82263068) { s1::Screen9Clear9644(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82263078) { s1::Screen9ToPage2(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82263340) { s1::Screen9Opened(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82263390) {
  const lifted::Result r = s1::Screen9FinishMovie(S1_SP);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}
ITC_NATIVE_ENTRY_ALWAYS(822633D0) { s1::Screen9Leave(ctx.r3.u32, ctx.r4.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82263508) { ctx.r3.u64 = s1::Screen9ShowStatus(S1_SP, ctx.r3.u32, ctx.r4.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82263790) { ctx.r3.u64 = s1::Screen9FadeOut(S1_SP, ctx.r4.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82263840) {
  const lifted::Result r = s1::Screen9ItemText(S1_SP, ctx.r3.u32);
  ctx.r3.u64 = r.r3;
  ctx.f1.f64 = r.f1;
}
ITC_NATIVE_ENTRY_ALWAYS(82263920) { ctx.r3.u64 = s1::Screen9NodesA(S1_SP); }
ITC_NATIVE_ENTRY_ALWAYS(822639C8) { ctx.r3.u64 = s1::Screen9NodesB(S1_SP); }
ITC_NATIVE_ENTRY_ALWAYS(82263A98) { ctx.r3.u64 = s1::Screen9NodesC(S1_SP); }
ITC_NATIVE_ENTRY_ALWAYS(82263B68) { ctx.r3.u64 = s1::Screen9Step(S1_SP, ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82263D80) { ctx.r3.u64 = s1::Screen9PlayerLeft(S1_SP, ctx.r3.u32, ctx.r4.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82263E20) { ctx.r3.u64 = s1::Screen9Open(S1_SP, ctx.r3.u32, ctx.r4.u32); }

#undef S1_SP
