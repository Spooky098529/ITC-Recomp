// The type12-4 unit's hand ports (docs/multiplayer.md, "The netcode made native").
// See screens_4.h. Each port does what its lifted body did (the same loads,
// stores and calls in their order); the entries at the end register them.

#include "network_mode/screens_4.h"

#include "hooks/native_entry.h"
#include "lifted/lifted.h"
#include "lifted/names.h"
#include "network_mode/internal.h"
#include "schema/menu_helpers.h"
#include "schema/network_mode.h"
#include "schema/race_event.h"
#include "schema/stand_models.h"
#include "schema/tuning_screen.h"
#include "ui_movies/game.h"

#include <bit>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <initializer_list>

namespace network_mode {

namespace {

using G = schema::NetworkModeGlobals;
using schema::FrontEndMenu;
using schema::NetMachine;
using schema::PageObject;

// The callees, by address (through the dispatch table).
// kFadeIn (ScreenFades::FadeIn, 0x8209D038) is network_mode.h's.
constexpr uint32_t kFadeOut = 0x8209D0C8;            // ScreenFades::FadeOut
constexpr uint32_t kCarDataCtor = 0x820AEF80;        // CarData::Ctor
constexpr uint32_t kVehicleSetupFromCar = 0x820C27E8;
constexpr uint32_t kCarSpecBlock = 0x820C4550;       // the car's spec block (block 2)
constexpr uint32_t kCarRefresh = 0x820C4998;
constexpr uint32_t kScenePoolsGetB = 0x820C5C20;
constexpr uint32_t kGetCarSpec = 0x820C9E98;         // Params::GetCarSpec
constexpr uint32_t kCarInit = 0x820CD5D8;
constexpr uint32_t kCarClear = 0x820CD7F0;
constexpr uint32_t kCarSetModel = 0x820CD8A8;
constexpr uint32_t kPowerCurveShiftPeak = 0x820CE1D8;
constexpr uint32_t kPowerCurveFromEngine = 0x820CE7D8;
constexpr uint32_t kHsvToRgb = 0x820D0D60;           // Color::HsvToRgb
constexpr uint32_t kSaveDataOf = 0x82105620;
constexpr uint32_t kMenuSoundPlay = 0x821103F0;
constexpr uint32_t kGarageCarReset = 0x82110448;
constexpr uint32_t kCarSetModelAndClass = 0x821104D8;
constexpr uint32_t kFindNode = 0x8211A578;           // UiMovie::FindNode
constexpr uint32_t kSetNodeColor = 0x8211A5B8;
constexpr uint32_t kSetNodeTexture = 0x8211A708;
constexpr uint32_t kShowNode = 0x8211AC00;
constexpr uint32_t kHideNode = 0x8211AC48;
constexpr uint32_t kIsNamedActive = 0x8211BC18;
constexpr uint32_t kSetText = 0x8211C1F8;            // UiMovie::SetText (varargs r7 to r10)
constexpr uint32_t kSetCharText = 0x8211C2C8;
constexpr uint32_t kScrollText = 0x8211C570;
constexpr uint32_t kSub8211C5F8 = 0x8211C5F8;        // UiMovie::ResetTextScroll (unnamed row)
constexpr uint32_t kSetNodeText = 0x8211C7E8;
constexpr uint32_t kPlayNamed = 0x8211DAC8;
constexpr uint32_t kLoopNamed = 0x8211DDE0;
constexpr uint32_t kLoopLast = 0x8211DDE8;
constexpr uint32_t kFinishNamed = 0x8211DF20;
constexpr uint32_t kFinishAll = 0x8211DFF8;
constexpr uint32_t kRun = 0x8211E1B8;                // UiMovie::Run
constexpr uint32_t kMoviesDelete = 0x8211E258;
constexpr uint32_t kCarModelsBlockOf = 0x8215AAD0;
constexpr uint32_t kStageSetDrawWord = 0x82178B40;   // GarageStage::SetDrawWord
constexpr uint32_t kStageSetPlates = 0x82178DE8;
constexpr uint32_t kCarDataFromGarageCar = 0x82179A60;
constexpr uint32_t kStageIsBusy = 0x82179BE0;
constexpr uint32_t kStageReloadModel = 0x8217F880;
constexpr uint32_t kStageMakeModel = 0x8217FCB0;
constexpr uint32_t kStageSetCar = 0x8217FD58;
constexpr uint32_t kStageSetCarClass = 0x8217FDC8;
constexpr uint32_t kStageDraw = 0x8217FE60;
constexpr uint32_t kStageCommand = 0x82180108;
constexpr uint32_t kMenuPressed = 0x821864C8;
constexpr uint32_t kMenuStep = 0x82186568;
constexpr uint32_t kLeaderboardCarLogo = 0x8225FFC8;
constexpr uint32_t kSub82293460 = 0x82293460;        // the session's check (network-mode.md)
constexpr uint32_t kXShowGamerCardUI = 0x822952D0;
constexpr uint32_t kVirtualFree = 0x82295330;
constexpr uint32_t kChild = 0x8259D658;              // UiMovie::Child
constexpr uint32_t kMemcpy = 0x825A7410;

// The globals this unit reads by address.
constexpr uint32_t kGlobalsPage = 0x82810000;  // lis r?,-32127, kept as some callers' r31
constexpr uint32_t kStandRecordHolder = 0x826D846C;  // +16 the stand's car record (probably)
constexpr uint32_t kCarScene = 0x826C2E44;      // the car scene (scene.md)
constexpr uint32_t kStandHolder = 0x826D83E0;   // the front end's car scene owners (+0 the stand's)
constexpr uint32_t kTaCar = 0x82816688;         // G::ta_car: the time attack's car
constexpr uint32_t kTaCarIsThird = 0x82816E40;  // set when screen 1's menu 0 is on item 2 (probably)
constexpr uint32_t kFloat820021E8 = 0x820021E8;  // a float constant (a scale, not read)
constexpr uint32_t kFloat82009EC0 = 0x82009EC0;  // a float constant (a scale, not read)

// A call by address from the port's frame: r3 to r10 as given (the rest 0),
// f1, the return address the original's call sets and its r31 (the
// per-object recorder's pairing key).
struct Caller {
  uint32_t sp;
  uint64_t r13;

  lifted::Result Call(uint32_t function, uint32_t lr, uint32_t r31,
                      std::initializer_list<uint64_t> regs, double f1 = 0.0) const {
    lifted::Args args;
    args.r1 = sp;
    args.r13 = r13;
    int i = 0;
    for (const uint64_t r : regs) {
      args.r[i++] = r;
    }
    args.f[0] = f1;
    args.lr = lr;
    args.r31 = r31;
    return lifted::Call(function, args);
  }
  uint64_t operator()(uint32_t function, uint32_t lr, uint32_t r31,
                      std::initializer_list<uint64_t> regs) const {
    return Call(function, lr, r31, regs).r3;
  }
};

// fctiwz's word: truncated toward zero, 0x80000000 for a NaN or below the
// range, 0x7FFFFFFF above it.
uint32_t TruncWord(double value) {
  if (std::isnan(value)) {
    return 0x80000000u;
  }
  if (value >= double(INT_MAX)) {
    return uint32_t(INT_MAX);
  }
  if (value <= double(INT_MIN) - 1.0) {
    return 0x80000000u;
  }
  return uint32_t(int32_t(value));
}

float LoadF(uint32_t at) { return guest::LoadFloat(at); }

// UiMovies::Find for the movie `id`, its key stored at `key` (the
// original's frame word): the movie in the pair's value.
uint32_t FindMovie(uint32_t key, uint32_t id) {
  Store(key, id);
  return Load(ui_movies::PairsFind(ui_movies::kMovieTable, key));
}

// The car type table both record fillers read: a car data's type byte to
// the record's class word. `last` is the original's jump table's last case
// (15 in Sub82271D50, whose entries 8 to 15 repeat 0 to 7; 7 in
// Sub82271E58).
uint32_t ClassWord(uint32_t type, uint32_t last) {
  static constexpr uint32_t kClass[8] = {6, 2, 3, 4, 6, 0, 1, 5};
  if (type > last) {
    std::abort();  // past the original's jump table
  }
  return kClass[type & 7];
}

// A page object shown at `page` at once: the page before kept when it
// differs, no step and none queued.
void ShowPage(const PageObject& pages, uint32_t page) {
  const uint32_t current = pages.page();
  if (current != page) {
    pages.set_previous_page(current);
  }
  pages.set_queued_step(0xFFFFFFFFu);
  pages.set_step(0xFFFFFFFFu);
  pages.set_page(page);
}

// A page object's step `step` run, then `next_page` (the page before kept
// when it differs from it), `queued` after the step.
void StepTo(const PageObject& pages, uint32_t step, uint32_t next_page,
            uint32_t queued = 0xFFFFFFFFu) {
  const uint32_t current = pages.page();
  if (current != next_page) {
    pages.set_previous_page(current);
  }
  pages.set_queued_step(queued);
  pages.set_next_page(next_page);
  pages.set_page(0xFFFFFFFFu);
  pages.set_step(step);
}

}  // namespace

namespace Type12Screen1 {

// sub_82271C78: the page screen 1's data asks for next (+2804): 5 when menu
// 0 is on item 0, else 7; +2808 (its step) -1.
void Sub82271C78() {
  const uint32_t cursor = G::screen1_menu0().cursor();
  const uint32_t page = cursor == 0 ? 5u : 7u;
  Store(G::screen1_data().address + 2804, page);
  Store(G::screen1_data().address + 2808, 0xFFFFFFFFu);
}

// sub_82271CB0: screen 1's asked page (+2804) and step (+2808) handed to its
// page object: the page kept as the previous when it changes; with no step
// the page shown at once, else the step run and the page after it. Both
// asked words -1 after.
void Sub82271CB0() {
  const uint32_t data = G::screen1_data().address;
  const PageObject pages = G::screen1_pages();
  const uint32_t page = Load(data + 2804);
  const uint32_t current = pages.page();
  const uint32_t step = Load(data + 2808);
  if (page != current) {
    pages.set_previous_page(current);
  }
  pages.set_queued_step(0xFFFFFFFFu);
  if (step == 0xFFFFFFFFu) {
    pages.set_page(page);
    pages.set_step(0xFFFFFFFFu);
  } else {
    pages.set_step(step);
    pages.set_next_page(page);
    pages.set_page(0xFFFFFFFFu);
  }
  Store(G::screen1_data().address + 2804, 0xFFFFFFFFu);
  Store(G::screen1_data().address + 2808, 0xFFFFFFFFu);
}

// sub_82271D50: a car record (r3, 60 bytes and +80) from a car data (r4):
// +80 = 1, +4 to +20 the data's +712, +716, +724, +720 and model (+8432),
// +24 and +28 its bytes +769 and +770, +32 the class word of its type
// (+708), +36 its +709 byte set, +40 its +648, +44 and +48 its floats +652
// and +656 truncated, +52 its float +660, +56 its float +664 truncated.
void Sub82271D50(uint32_t record, uint32_t car_data) {
  Store(record + 80, 1);
  Store(record + 4, Load(car_data + 712));
  Store(record + 8, Load(car_data + 716));
  Store(record + 12, Load(car_data + 724));
  Store(record + 16, Load(car_data + 720));
  Store(record + 20, Load(car_data + 8432));
  Store(record + 24, guest::LoadU8(car_data + 769));
  Store(record + 28, guest::LoadU8(car_data + 770));
  Store(record + 32, ClassWord(guest::LoadU8(car_data + 708), 15));
  Store(record + 36, guest::LoadU8(car_data + 709) != 0 ? 1u : 0u);
  Store(record + 40, Load(car_data + 648));
  lifted::ScalarFloatMode();
  Store(record + 44, TruncWord(double(LoadF(car_data + 652))));
  Store(record + 48, TruncWord(double(LoadF(car_data + 656))));
  guest::StoreFloat(record + 52, LoadF(car_data + 660));
  Store(record + 56, TruncWord(double(LoadF(car_data + 664))));
}

// sub_82271E58: the same record (r3) from a car object (r4, a garage car's
// 1,884 bytes): a car data and a car made in a 6,944-byte frame, the car
// set up from r4 and the data from the car, then the record's words from
// the car, its spec block and the power curve.
uint64_t Sub82271E58(uint32_t sp, uint64_t r13, uint32_t record, uint32_t car) {
  const uint32_t frame = Frame(sp, 6944);
  const Caller call{frame, r13};
  const uint32_t data = frame + 1152;
  const uint32_t temp_car = frame + 3008;
  call(kCarDataCtor, 0x82271E78, record, {data});
  call(kCarInit, 0x82271E80, record, {temp_car});
  call(kMemcpy, 0x82271E90, record, {temp_car, car, 1884});
  call(kCarRefresh, 0x82271E98, record, {temp_car});
  const uint32_t spec = uint32_t(call(kCarSpecBlock, 0x82271EA0, record, {temp_car}));
  call(kVehicleSetupFromCar, 0x82271EB0, record, {data, temp_car});
  Store(record + 80, 1);
  for (uint32_t i = 0; i < 5; i++) {
    Store(record + 60 + 4 * i, Load(car + 1568 + 4 * i));
  }
  lifted::ScalarFloatMode();
  const double sum = double(float(double(LoadF(frame + 1552)) + double(LoadF(frame + 1824))));
  Store(record + 0, TruncWord(double(LoadF(car + 1892))));
  const double scaled = base::Fmadds(sum, double(LoadF(kFloat820021E8)), double(LoadF(data)));
  Store(record + 4, TruncWord(scaled));
  Store(record + 8, Load(spec + 76));
  Store(record + 12, Load(spec + 84));
  Store(record + 16, Load(spec + 80));
  Store(record + 20, Load(car + 12));
  Store(record + 24, guest::LoadU8(spec + 129));
  Store(record + 28, guest::LoadU8(spec + 130));
  Store(record + 32, ClassWord(guest::LoadU8(spec + 68), 7));
  Store(record + 36, guest::LoadU8(spec + 69) != 0 ? 1u : 0u);
  Store(record + 40, Load(spec + 8));
  call(kPowerCurveFromEngine, 0x82271FD4, record, {frame + 80, frame + 2420});
  const uint64_t r3 = call(kPowerCurveShiftPeak, 0x82271FE0, record, {frame + 80, 0});
  lifted::ScalarFloatMode();
  const uint32_t word44 = TruncWord(double(LoadF(frame + 1136)));
  const uint32_t word48 = TruncWord(double(LoadF(frame + 1140)));
  const double f52 = double(float(double(LoadF(frame + 1128)) * double(LoadF(kFloat82009EC0))));
  guest::StoreFloat(record + 52, float(f52));
  const double f56 = double(LoadF(frame + 1132));
  Store(record + 44, word44);
  Store(record + 48, word48);
  Store(record + 56, TruncWord(f56));
  return r3;
}

// sub_82272460: (9, 7), the time attack's open: [screen1_data] +804 = 1,
// then the machine's state 4 when its movie is loaded, else 1.
void Sub82272460(uint32_t machine) {
  Store(G::screen1_data().address + 804, 1);
  const NetMachine m(machine);
  m.set_state(m.loaded() != 0 ? 4u : 1u);
}

// sub_82272490: (9, 6), the network battle's open: the same with +804 = 0.
void Sub82272490(uint32_t machine) {
  Store(G::screen1_data().address + 804, 0);
  const NetMachine m(machine);
  m.set_state(m.loaded() != 0 ? 4u : 1u);
}

// sub_822724C0: a car data (r3) from a garage car's model (r4's +8432): a
// cleared car in a 2,000-byte frame given the model, then
// CarData::FromGarageCar([[0x826D83E0]], car, r3). Returns its r3.
uint64_t Sub822724C0(uint32_t sp, uint64_t r13, uint32_t record, uint32_t garage_car) {
  const uint32_t frame = Frame(sp, 2000);
  const Caller call{frame, r13};
  const uint32_t temp_car = frame + 80;
  call(kCarClear, 0x822724E4, record, {temp_car});
  call(kCarSetModel, 0x822724F0, record, {temp_car, Load(garage_car + 8432)});
  const uint32_t holder = Load(Load(kStandHolder));
  return call(kCarDataFromGarageCar, 0x82272508, record, {holder, temp_car, record});
}

// sub_82272520: (5, 36): movie 34's nodes (3, 4) and (3, 5) given texture
// 0, (3, 6) and (3, 7) texture 1 and shown, (3, 8) and (3, 9) hidden; then
// the page object to page 5 (the page before kept when it differs), no
// step. Returns the last HideNode's r3.
uint64_t Sub82272520(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 112);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 34);
  call(kSetNodeTexture, 0x82272560, movie, {movie, 3, 4, 0});
  call(kSetNodeTexture, 0x82272574, movie, {movie, 3, 5, 0});
  call(kSetNodeTexture, 0x82272588, movie, {movie, 3, 6, 1});
  call(kSetNodeTexture, 0x8227259C, movie, {movie, 3, 7, 1});
  call(kShowNode, 0x822725AC, movie, {movie, 3, 6});
  call(kShowNode, 0x822725BC, movie, {movie, 3, 7});
  call(kHideNode, 0x822725CC, movie, {movie, 3, 8});
  const uint64_t r3 = call(kHideNode, 0x822725DC, movie, {movie, 3, 9});
  const PageObject pages = G::screen1_pages();
  const uint32_t page = pages.page();
  if (page != 5) {
    pages.set_previous_page(page);
  }
  pages.set_step(0xFFFFFFFFu);
  pages.set_page(5);
  pages.set_queued_step(0xFFFFFFFFu);
  return r3;
}

// sub_82272620: (5, 21): movies 33 and 34 finished when found; with the
// machine's delete_movie set, both deleted and its loaded word cleared.
uint64_t Sub82272620(uint32_t sp, uint64_t r13, uint32_t machine) {
  const uint32_t frame = Frame(sp, 112);
  const Caller call{frame, r13};
  constexpr uint32_t kTable = ui_movies::kMovieTable;
  uint64_t r3 = FindMovie(frame + 80, 33);
  if (r3 != 0) {
    r3 = call(kFinishAll, 0x82272664, kTable, {r3});
  }
  r3 = FindMovie(frame + 80, 34);
  if (r3 != 0) {
    r3 = call(kFinishAll, 0x82272688, kTable, {r3});
  }
  const NetMachine m(machine);
  if (m.delete_movie() != 0) {
    call(kMoviesDelete, 0x8227269C, kTable, {33});
    r3 = call(kMoviesDelete, 0x822726A4, kTable, {34});
    m.set_loaded(0);
  }
  return r3;
}

// sub_822726C8: (8, 3), screen 1 unloaded: by its data's +804 (the mode
// picked: 0 the network battle, 1 the time attack, 2 another), a message
// posted on the dispatcher's ring: 0, 13 (12 when the session state isn't
// 4096 to 4108); 1, the time attack car copied from the data's +832 (1,968
// bytes) into 0x82816688 when +2816 is set (with 0x82816E40 = menu 0 on
// item 2 and the session's ta_car_word from +844), the session's +160
// cleared, then 9; 2, 5; 3 and up none. The machine's state 9 after.
// Returns the memcpy's r3, else r3 as it came.
uint64_t Sub822726C8(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher,
                     uint64_t r3_in) {
  const uint32_t frame = Frame(sp, 128);
  const Caller call{frame, r13};
  uint64_t r3 = r3_in;
  const uint32_t data = G::screen1_data().address;
  const uint32_t picked = Load(data + 804);
  uint32_t message = 0;
  bool post = true;
  if (picked == 0) {
    message = Load(G::session_state_address()) - 4096 > 12 ? 12u : 13u;
  } else if (picked == 1) {
    if (Load(data + 2816) != 0) {
      const uint32_t cursor = G::screen1_menu0().cursor();
      Store(kTaCarIsThird, cursor == 2 ? 1u : 0u);
      r3 = call(kMemcpy, 0x82272748, dispatcher, {kTaCar, data + 832, 1968});
      const uint32_t car_word = Load(data + 844);
      schema::Session(Load(G::session_address())).set_ta_car_word(car_word);
    }
    schema::Session(Load(G::session_address())).set_unknown_160(0);
    message = 9;
  } else if (picked == 2) {
    message = 5;
  } else {
    post = false;
  }
  if (post) {
    PostRing(dispatcher, message);
  }
  NetMachine(machine).set_state(9);
  return r3;
}

// sub_82272968: page 4 (?)'s menu 0 (the three lists: [screen1_menu0]):
// Menu::Step, then accept (159): an item whose list is enabled (item 0
// always, 1 by the data's +824, 2 by +828) plays sound 0, points the
// data's +800 at its list (+20, +280 or +540), resets menu 1 for it (its
// last item the list's count (+256) - 1, the rest 0, wraps 1) and steps 5
// to page 4; a disabled one plays sound 3 and ends. Back (158): sound 2,
// step 3 to page 8. A cursor move: sound 4, step 2 to page 0. Then movie
// 33's nodes (4, 6) and (4, 7) colored 2 for the disabled lists.
uint64_t Sub82272968(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 144);
  const Caller call{frame, r13};
  uint64_t r3 = call(kMenuStep, 0x82272980, 0, {G::screen1_menu0().address});
  r3 = call(kMenuPressed, 0x8227298C, 0, {G::screen1_menu0().address, 159});
  if (uint32_t(r3) != 0) {
    const uint32_t item = G::screen1_menu0().cursor();
    uint32_t enabled = 1;
    if (item == 1) {
      enabled = Load(G::screen1_data().address + 824);
    } else if (item > 1) {
      enabled = Load(G::screen1_data().address + 828);
    }
    if (enabled == 0) {
      return call(kMenuSoundPlay, 0x82272A84, 0, {3});
    }
    r3 = call(kMenuSoundPlay, 0x822729E0, 0, {0});
    const uint32_t data = G::screen1_data().address;
    const uint32_t list = data + (item == 0 ? 20u : item == 1 ? 280u : 540u);
    Store(data + 800, list);
    const FrontEndMenu menu1 = G::screen1_menu1();
    const uint32_t count = Load(Load(G::screen1_data().address + 800) + 256);
    menu1.set_first_item(0);
    menu1.set_wraps(1);
    menu1.set_cursor(0);
    menu1.set_previous(0);
    menu1.set_moved(0);
    menu1.set_wrapped(0);
    menu1.set_visible_row(0);
    menu1.set_previous_row(0);
    menu1.set_side(0);
    menu1.set_player(0);
    menu1.set_up_down_locked(0);
    menu1.set_left_right_steps(0);
    menu1.set_last_item(count - 1);
    menu1.set_shoulders_step(0);
    StepTo(G::screen1_pages(), 5, 4);
  } else {
    r3 = call(kMenuPressed, 0x82272A94, 0, {G::screen1_menu0().address, 158});
    if (uint32_t(r3) != 0) {
      r3 = call(kMenuSoundPlay, 0x82272AA4, 0, {2});
      StepTo(G::screen1_pages(), 3, 8);
    }
  }
  if (G::screen1_menu0().moved() != 0) {
    r3 = call(kMenuSoundPlay, 0x82272AE8, 0, {4});
    StepTo(G::screen1_pages(), 2, 0);
  }
  const uint32_t movie = FindMovie(frame + 80, 33);
  if (Load(G::screen1_data().address + 824) == 0) {
    r3 = call(kSetNodeColor, 0x82272B50, movie, {movie, 4, 6, 2});
  }
  if (Load(G::screen1_data().address + 828) == 0) {
    r3 = call(kSetNodeColor, 0x82272B74, movie, {movie, 4, 7, 2});
  }
  return r3;
}

// sub_82272B80: the car picked from menu 1's list (r3 the dispatcher): the
// data's car (+832, 1,968 bytes) reset; with menu 0 on item 2 or more the
// car copied from the save data's garage (the save's +0x19920 = the item;
// the garage's list walked from its head (+204) item times, the slot's
// car at +212 + 1,968 x slot); else the car given the list entry's model
// (Car::SetModelAndClass) and menu 3's cursor as its color (+0, the old
// one to +2, +4 set when 0xFFFF). The data's +8 and +12 cleared and
// message 21 posted. Returns the memcpy's or SetModelAndClass's r3.
uint64_t Sub82272B80(uint32_t sp, uint64_t r13, uint32_t dispatcher) {
  const uint32_t frame = Frame(sp, 144);
  const Caller call{frame, r13};
  const uint32_t save = uint32_t(call(kSaveDataOf, 0x82272B98, 0, {0}));
  const uint32_t item = G::screen1_menu1().cursor();
  uint32_t data = G::screen1_data().address;
  const uint32_t list = Load(data + 800);
  const uint32_t color = G::screen1_menu3().cursor();
  const uint32_t model = Load(Load(list + item * 4) + 8432);
  call(kGarageCarReset, 0x82272BD4, kGlobalsPage, {data + 832});
  uint64_t r3 = 0;
  if (G::screen1_menu0().cursor() >= 2) {
    const uint32_t garage = save + 6120;
    Store(save + 0x19920, item);
    uint32_t node = garage + 4 * uint32_t(int32_t(int16_t(guest::LoadU16(garage + 204))));
    for (uint32_t i = item; i != 0; i--) {
      node = garage + 4 * uint32_t(int32_t(int16_t(guest::LoadU16(node + 0))));
    }
    const int32_t slot = int16_t(guest::LoadU16(node + 2));
    data = G::screen1_data().address;
    r3 = call(kMemcpy, 0x82272C48, kGlobalsPage,
              {data + 832, garage + uint32_t(slot * 1968) + 212, 1968});
  } else {
    r3 = call(kCarSetModelAndClass, 0x82272C5C, kGlobalsPage,
              {G::screen1_data().address + 832, model});
    const uint32_t car = G::screen1_data().address + 832;
    const uint16_t new_color = uint16_t(color);
    if (guest::LoadU16(car + 4) == 0xFFFF) {
      guest::StoreU16(car + 4, new_color);
    }
    const uint16_t old_color = guest::LoadU16(car + 0);
    guest::StoreU16(car + 0, new_color);
    guest::StoreU16(car + 2, old_color);
  }
  Store(G::screen1_data().address + 8, 0);
  Store(G::screen1_data().address + 12, 0);
  PostRing(dispatcher, 21);
  return r3;
}

// sub_82272CE8: (r3 the dispatcher) when the data's +8 is set: +804 = 2
// and the sign-in watch's check (0x826BAB50) = 1; then +12 cleared and
// message 21 posted.
void Sub82272CE8(uint32_t dispatcher) {
  const uint32_t data = G::screen1_data().address;
  if (Load(data + 8) != 0) {
    Store(data + 804, 2);
    Store(G::sign_in_live_check_address(), 1);
  }
  Store(G::screen1_data().address + 12, 0);
  PostRing(dispatcher, 21);
}

// sub_82272D70: menu 1 (the car list): Menu::Step; accept (159): sound 0,
// step 8 to page 5 with 10 queued; back (158): sound 2, step 6 to page 0;
// a move: sound 4, step 7 to page 4. Then movie 33's node (5, 3) shown
// when the list is scrolled (+808), (5, 4) hidden at the list's last
// window (+808 == count - 4), else shown.
uint64_t Sub82272D70(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 128);
  const Caller call{frame, r13};
  uint64_t r3 = call(kMenuStep, 0x82272D88, kGlobalsPage, {G::screen1_menu1().address});
  r3 = call(kMenuPressed, 0x82272D94, kGlobalsPage, {G::screen1_menu1().address, 159});
  if (uint32_t(r3) != 0) {
    r3 = call(kMenuSoundPlay, 0x82272DAC, kGlobalsPage, {0});
    StepTo(G::screen1_pages(), 8, 5, 10);
  } else {
    r3 = call(kMenuPressed, 0x82272DE4, kGlobalsPage, {G::screen1_menu1().address, 158});
    if (uint32_t(r3) != 0) {
      r3 = call(kMenuSoundPlay, 0x82272DF4, kGlobalsPage, {2});
      StepTo(G::screen1_pages(), 6, 0);
    }
  }
  if (G::screen1_menu1().moved() != 0) {
    r3 = call(kMenuSoundPlay, 0x82272E38, kGlobalsPage, {4});
    StepTo(G::screen1_pages(), 7, 4);
  }
  const uint32_t movie = FindMovie(frame + 80, 33);
  if (Load(G::screen1_data().address + 808) == 0) {
    r3 = call(kHideNode, 0x82272EA4, kGlobalsPage, {movie, 5, 3});
  } else {
    r3 = call(kShowNode, 0x82272EAC, kGlobalsPage, {movie, 5, 3});
  }
  const uint32_t data = G::screen1_data().address;
  const uint32_t scroll = Load(data + 808);
  const uint32_t count = Load(Load(data + 800) + 256);
  if (scroll == count - 4) {
    r3 = call(kHideNode, 0x82272ED8, kGlobalsPage, {movie, 5, 4});
  } else {
    r3 = call(kShowNode, 0x82272EE0, kGlobalsPage, {movie, 5, 4});
  }
  return r3;
}

// sub_82272EE8: menu 3 (r3 the dispatcher): Menu::Step; accept (159):
// sound 0, then by the data's +804, 0: dialog 13's reason 3 and page 9; 1:
// reason 4 and page 10; then message 19 posted. Back (158): sound 2, step
// 15 to page 5. A move: sound 4, step 16 to page 7.
uint64_t Sub82272EE8(uint32_t sp, uint64_t r13, uint32_t dispatcher) {
  const uint32_t frame = Frame(sp, 128);
  const Caller call{frame, r13};
  uint64_t r3 = call(kMenuStep, 0x82272F04, dispatcher, {G::screen1_menu3().address});
  r3 = call(kMenuPressed, 0x82272F10, dispatcher, {G::screen1_menu3().address, 159});
  if (uint32_t(r3) != 0) {
    r3 = call(kMenuSoundPlay, 0x82272F28, dispatcher, {0});
    const uint32_t picked = Load(G::screen1_data().address + 804);
    if (picked == 0) {
      G::set_dialog13_reason(3);
      ShowPage(G::screen1_pages(), 9);
    } else if (picked == 1) {
      G::set_dialog13_reason(4);
      ShowPage(G::screen1_pages(), 10);
    }
    PostRing(dispatcher, 19);
  } else {
    r3 = call(kMenuPressed, 0x82272FF8, dispatcher, {G::screen1_menu3().address, 158});
    if (uint32_t(r3) != 0) {
      r3 = call(kMenuSoundPlay, 0x82273008, dispatcher, {2});
      StepTo(G::screen1_pages(), 15, 5);
    }
  }
  if (G::screen1_menu3().moved() != 0) {
    r3 = call(kMenuSoundPlay, 0x8227304C, dispatcher, {4});
    StepTo(G::screen1_pages(), 16, 7);
  }
  return r3;
}

// sub_82273080: movie 34's nodes (3, 4) and (3, 5) given textures 0 and 1,
// (3, 6) to (3, 9) hidden. Returns the last HideNode's r3.
uint64_t Sub82273080(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 112);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 34);
  call(kSetNodeTexture, 0x822730C0, movie, {movie, 3, 4, 0});
  call(kSetNodeTexture, 0x822730D4, movie, {movie, 3, 5, 1});
  call(kHideNode, 0x822730E4, movie, {movie, 3, 6});
  call(kHideNode, 0x822730F4, movie, {movie, 3, 7});
  call(kHideNode, 0x82273104, movie, {movie, 3, 8});
  return call(kHideNode, 0x82273114, movie, {movie, 3, 9});
}

// sub_82273128: screen 1's set-up: movie 33's texts (4, 5) to (4, 7) set to
// strings 124 to 126, node textures (1, 4) and (1, 5) 0, (1, 6) and (1, 7)
// 1, (1, 8) and (1, 9) hidden, (7, 0) and (7, 1) texture 0, (0, 1) the
// mode picked (+804), (2, 0) string 930 + menu 0's cursor, scrolled and its
// scroll reset; the data's words reset (+0 1, +4 0, +2804 and +2808 -1,
// +12 0, +2800 1, +808 to +816 0, +2812 and +2816 0) and the four menus
// reset (menu 0: 3 items, menu 1: 3, menus 2 and 3: 2; wrapping). Returns
// the scroll reset's r3.
uint64_t Sub82273128(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 160);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 33);
  for (uint32_t i = 5; i < 8; i++) {
    call(kSetText, 0x8227316C, movie, {movie, 4, i, i + 119});
  }
  call(kSetNodeTexture, 0x8227318C, movie, {movie, 1, 4, 0});
  call(kSetNodeTexture, 0x822731A0, movie, {movie, 1, 5, 0});
  call(kSetNodeTexture, 0x822731B4, movie, {movie, 1, 6, 1});
  call(kSetNodeTexture, 0x822731C8, movie, {movie, 1, 7, 1});
  call(kHideNode, 0x822731D8, movie, {movie, 1, 8});
  call(kHideNode, 0x822731E8, movie, {movie, 1, 9});
  call(kSetNodeTexture, 0x822731FC, movie, {movie, 7, 0, 0});
  call(kSetNodeTexture, 0x82273210, movie, {movie, 7, 1, 0});
  call(kSetNodeTexture, 0x8227322C, movie,
       {movie, 0, 1, Load(G::screen1_data().address + 804)});
  call(kSetText, 0x8227324C, movie, {movie, 2, 0, G::screen1_menu0().cursor() + 930});
  call(kScrollText, 0x82273260, movie, {movie, 2, 0, 1});
  const uint64_t r3 = call(kSub8211C5F8, 0x82273270, movie, {movie, 2, 0});
  Store(G::screen1_data().address + 0, 1);
  // A menu's words built in the frame (+80 to +120), then copied to menu 0.
  Store(frame + 80, 1);
  for (uint32_t at = 84; at <= 120; at += 4) {
    Store(frame + at, 0);
  }
  uint32_t data = G::screen1_data().address;
  Store(data + 4, 0);
  data = G::screen1_data().address;
  Store(data + 2804, 0xFFFFFFFFu);
  Store(data + 2808, 0xFFFFFFFFu);
  Store(data + 12, 0);
  Store(data + 2800, 1);
  Store(data + 808, 0);
  Store(data + 812, 0);
  Store(data + 816, 0);
  Store(data + 2812, 0);
  Store(data + 2816, 0);
  const FrontEndMenu menu0 = G::screen1_menu0();
  menu0.set_first_item(0);
  menu0.set_last_item(2);
  menu0.set_wraps(1);
  menu0.set_cursor(Load(frame + 84));
  menu0.set_previous(Load(frame + 88));
  menu0.set_moved(Load(frame + 92));
  menu0.set_wrapped(Load(frame + 96));
  menu0.set_visible_row(Load(frame + 100));
  menu0.set_previous_row(Load(frame + 104));
  menu0.set_side(int32_t(Load(frame + 108)));
  menu0.set_player(Load(frame + 112));
  menu0.set_up_down_locked(Load(frame + 116));
  menu0.set_left_right_steps(Load(frame + 120));
  menu0.set_shoulders_step(0);
  const auto reset = [](const FrontEndMenu& menu, uint32_t last) {
    menu.set_first_item(0);
    menu.set_last_item(last);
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
  };
  reset(G::screen1_menu1(), 2);
  reset(G::screen1_menu2(), 1);
  reset(G::screen1_menu3(), 1);
  return r3;
}

// The logo index a car model's list row shows (node +108): models below 35
// as they are (2 as 35), 43 as 35, 47 to 56 as 36 to 45, 71 as 44, else -1.
uint32_t ModelLogo(uint32_t model) {
  const int32_t m = int32_t(model);
  if (m < 35) {
    return m == 2 ? 35u : model;
  }
  if (m == 43) {
    return 35;
  }
  if (model - 47 <= 9) {
    return model - 11;
  }
  return m == 71 ? 44u : 0xFFFFFFFFu;
}

// sub_82273418: the car list's rows on movie 33 (scene 5): rows 5 to 8
// shown for the list's entries (count +256 of the data's +800), the more
// arrow (5, 1) when more than 4; then each shown row from the list's
// scroll (+808): its child 3's +108 the model's logo, child 5's text the
// car's +769 byte's string (1934 +), child 6 the model's name (1646 +),
// child 7 the model's maker (1718 +, probably).
uint64_t Sub82273418(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 144);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 33);
  const int32_t count = int32_t(Load(Load(G::screen1_data().address + 800) + 256));
  uint64_t r3 = 0;
  for (int32_t i = 0; i < 4; i++) {
    if (i < count) {
      r3 = call(kShowNode, 0x8227346C, uint32_t(i), {movie, 5, uint32_t(i + 5)});
    } else {
      r3 = call(kHideNode, 0x82273474, uint32_t(i), {movie, 5, uint32_t(i + 5)});
    }
  }
  if (count > 4) {
    r3 = call(kShowNode, 0x82273498, 4, {movie, 5, 1});
  } else {
    r3 = call(kHideNode, 0x822734A0, 4, {movie, 5, 1});
  }
  for (int32_t i = 0; i < count && i < 4; i++) {
    const uint32_t row = uint32_t(i);
    const uint32_t index = Load(G::screen1_data().address + 808) + row;
    const uint32_t node = uint32_t(call(kFindNode, 0x822734C8, row, {movie, 5, row + 5}));
    const uint32_t car = Load(Load(G::screen1_data().address + 800) + index * 4);
    const uint32_t logo_node = uint32_t(call(kChild, 0x822734E4, row, {node, 3}));
    const uint32_t logo = ModelLogo(Load(car + 8432));
    Store(logo_node + 108, logo);  // the node's texture index (probably)
    uint32_t child = uint32_t(call(kChild, 0x82273540, row, {node, 5}));
    call(kSetNodeText, 0x82273554, row, {movie, child, guest::LoadU8(car + 769) + 1934u});
    child = uint32_t(call(kChild, 0x82273560, row, {node, 6}));
    call(kSetNodeText, 0x82273574, row, {movie, child, Load(car + 8432) + 1646});
    child = uint32_t(call(kChild, 0x82273580, row, {node, 7}));
    r3 = call(kSetNodeText, 0x82273594, row, {movie, child, Load(car + 8432) + 1718});
  }
  return r3;
}

// fctidz's low word: truncated to 64 bits (0x8000000000000000 for a NaN or
// below the range, the maximum above it), its low 32 bits.
uint32_t TruncLow64(double value) {
  if (std::isnan(value)) {
    return 0;
  }
  if (value > double(LLONG_MAX)) {
    return 0xFFFFFFFFu;
  }
  // 2^63 itself and below -2^63: the conversion's 0x8000000000000000.
  if (value >= double(LLONG_MAX) || value < double(LLONG_MIN)) {
    return 0;
  }
  return uint32_t(uint64_t(int64_t(value)));
}

// sub_822735A8: the picked car's spec sheet on movie 34 (scene 14): from the
// list entry at menu 1's cursor, its drive (+709: string 427 or 426), its
// +770 string (421 +); its weight (r7), power and torque: with menu 0 on
// item 2 or more from the garage car at that slot, worked out as
// Type12Screen1::Sub82271E58 does (a car data and car in a 6,976-byte
// frame, the power curve), else from the entry's +648, +712, +652 and +660;
// texts (14, 7) to (14, 12) given them as their argument (the power scaled
// by the double at 0x82009F00, the last by 0x82009F08, passed as a
// double), the name rows (16 to 18) and the labels (14, 9), (14, 10),
// (14, 13), (14, 14) strings 438, 440, 437, 439.
uint64_t Sub822735A8(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 6976);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 34);
  const uint32_t car = Load(Load(G::screen1_data().address + 800) +
                            G::screen1_menu1().cursor() * 4);
  call(kSetText, 0x82273620, movie,
       {movie, 14, 6, guest::LoadU8(car + 709) != 0 ? 427u : 426u});
  call(kSetText, 0x82273638, movie, {movie, 14, 5, guest::LoadU8(car + 770) + 421u});
  const uint32_t item = G::screen1_menu1().cursor();
  const uint32_t save = uint32_t(call(kSaveDataOf, 0x82273648, movie, {0}));
  const uint32_t garage = save + 6120;
  uint32_t node = garage + 4 * uint32_t(int32_t(int16_t(guest::LoadU16(garage + 204))));
  for (uint32_t i = item; i != 0; i--) {
    node = garage + 4 * uint32_t(int32_t(int16_t(guest::LoadU16(node + 0))));
  }
  const int32_t slot = int16_t(guest::LoadU16(node + 2));
  const uint32_t garage_car = garage + uint32_t(slot * 1968) + 212;
  uint32_t weight = 0;
  uint32_t power = 0;
  double torque = 0.0;  // f31
  double other = 0.0;   // f30
  if (G::screen1_menu0().cursor() >= 2) {
    const uint32_t data = frame + 1168;
    const uint32_t temp_car = frame + 3024;
    call(kCarDataCtor, 0x822736A4, movie, {data});
    call(kCarInit, 0x822736AC, movie, {temp_car});
    call(kMemcpy, 0x822736BC, movie, {temp_car, garage_car, 1884});
    call(kCarRefresh, 0x822736C4, movie, {temp_car});
    const uint32_t spec = uint32_t(call(kCarSpecBlock, 0x822736CC, movie, {temp_car}));
    call(kVehicleSetupFromCar, 0x822736DC, movie, {data, temp_car});
    call(kPowerCurveFromEngine, 0x822736E8, movie, {frame + 96, frame + 2436});
    call(kPowerCurveShiftPeak, 0x822736F4, movie, {frame + 96, 0});
    lifted::ScalarFloatMode();
    const double sum = double(float(double(LoadF(frame + 1568)) + double(LoadF(frame + 1840))));
    weight = Load(spec + 8);
    torque = double(LoadF(frame + 1152));
    other = double(float(double(LoadF(frame + 1144)) * double(LoadF(kFloat82009EC0))));
    const double scaled =
        base::Fmadds(sum, double(LoadF(kFloat820021E8)), double(LoadF(data)));
    Store(frame + 80, TruncLow64(scaled));
    power = Load(frame + 80);
  } else {
    weight = Load(car + 648);
    lifted::ScalarFloatMode();
    torque = double(LoadF(car + 652));
    power = Load(car + 712);
    other = double(LoadF(car + 660));
  }
  call(kSetText, 0x82273760, movie, {movie, 14, 7, 8, weight});
  guest::StoreU64(frame + 80, power);
  lifted::ScalarFloatMode();
  const double power_scale = std::bit_cast<double>(guest::LoadU64(0x82009F00));
  const double scaled_power = double(float(double(float(double(int64_t(power)))) * power_scale));
  Store(frame + 80, TruncWord(scaled_power));
  call(kSetText, 0x822737A8, movie, {movie, 14, 8, 8, Load(frame + 80)});
  lifted::ScalarFloatMode();
  Store(frame + 80, TruncWord(torque));
  call(kSetText, 0x822737CC, movie, {movie, 14, 11, 8, Load(frame + 80)});
  lifted::ScalarFloatMode();
  const double other_scale = std::bit_cast<double>(guest::LoadU64(0x82009F08));
  const double shown = double(float(other * other_scale));
  guest::StoreU64(frame + 48, std::bit_cast<uint64_t>(shown));
  const uint64_t shown_bits = guest::LoadU64(frame + 48);
  // r7 keeps the double's bits for the calls after (the original's
  // leftover vararg).
  call.Call(kSetText, 0x822737F8, movie, {movie, 14, 12, 436, shown_bits}, shown);
  call(kSetText, 0x82273810, movie,
       {movie, 0xFFFFFFFFFFFFFFFFull, 16, guest::LoadU8(car + 769) + 1934u, shown_bits});
  call(kSetText, 0x82273828, movie,
       {movie, 0xFFFFFFFFFFFFFFFFull, 17, Load(car + 8432) + 1646, shown_bits});
  call(kSetText, 0x82273840, movie,
       {movie, 0xFFFFFFFFFFFFFFFFull, 18, Load(car + 8432) + 1718, shown_bits});
  call(kSetText, 0x82273854, movie, {movie, 14, 9, 438, shown_bits});
  call(kSetText, 0x82273868, movie, {movie, 14, 10, 440, shown_bits});
  call(kSetText, 0x8227387C, movie, {movie, 14, 13, 437, shown_bits});
  return call(kSetText, 0x82273890, movie, {movie, 14, 14, 439, shown_bits});
}

// sub_822738A0: the picked car's colors on movie 34 (scene 22): rows 5 to 13
// hidden, then the list entry's color count (+8376, at most 8) into the
// data's +820, and for each color record (20 bytes from the entry's
// +8116: hue u16 +4, saturation byte +6, kind u16 +0, value byte +7) the
// color made from hue, saturation and value (the value offset by the
// global 0x82002FF4 for kind 1, else 0x82002FF8, kept within 0 to 255;
// saturation and value scaled by 0x82002200, the fourth word 0x82000A30)
// by Color::HsvToRgb, the row's child 2 given it (+56 to +64, scaled by
// 0x82000C44 and truncated) and the row shown.
uint64_t Sub822738A0(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 240);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 34);
  uint64_t r3 = 0;
  for (uint32_t i = 0; i < 9; i++) {
    r3 = call(kHideNode, 0x822738E4, i, {movie, 22, i + 5});
  }
  const uint32_t item = G::screen1_menu1().cursor();
  const uint32_t data = G::screen1_data().address;
  const uint32_t car = Load(Load(data + 800) + item * 4);
  int32_t count = int32_t(Load(car + 8376));
  if (count >= 9) {
    count = 8;
  }
  Store(data + 820, uint32_t(count));
  if (count <= 0) {
    return r3;
  }
  lifted::ScalarFloatMode();
  guest::StoreFloat(frame + 124, LoadF(0x82000A30));
  const double rgb_scale = double(LoadF(0x82000C44));  // f30
  const double hsv_scale = double(LoadF(0x82002200));  // f31
  uint32_t record = car + 8123;
  uint32_t row = 5;
  for (int32_t left = count; left != 0; left--, record += 20, row++) {
    const uint32_t hue = guest::LoadU16(record - 3);
    const uint32_t saturation = guest::LoadU8(record - 1);
    const uint32_t kind = guest::LoadU16(record - 7);
    lifted::ScalarFloatMode();
    guest::StoreFloat(frame + 116,
                      float(double(float(double(int64_t(saturation)))) * hsv_scale));
    guest::StoreFloat(frame + 112, float(double(int64_t(int32_t(hue)))));
    const uint32_t offset = guest::LoadU8(record + 0);
    int32_t value = int32_t(offset + Load(kind == 1 ? 0x82002FF4u : 0x82002FF8u));
    if (value < 0) {
      value = 0;
    } else if (value > 255) {
      value = 255;
    }
    lifted::ScalarFloatMode();
    guest::StoreFloat(frame + 120, float(double(float(double(int64_t(value)))) * hsv_scale));
    guest::StoreU64(frame + 144, guest::LoadU64(frame + 112));
    guest::StoreU64(frame + 152, guest::LoadU64(frame + 120));
    call(kHsvToRgb, 0x82273A34, record, {frame + 128, frame + 144});
    const uint32_t node = uint32_t(call(kFindNode, 0x82273A44, record, {movie, 22, row}));
    const uint32_t swatch = uint32_t(call(kChild, 0x82273A4C, record, {node, 2}));
    lifted::ScalarFloatMode();
    const double red = double(float(double(LoadF(frame + 128)) * rgb_scale));
    const double green = double(float(double(LoadF(frame + 132)) * rgb_scale));
    const double blue = double(float(double(LoadF(frame + 136)) * rgb_scale));
    // The node's color words (+56 red, +60 green, +64 blue, probably).
    Store(swatch + 56, TruncWord(red));
    Store(swatch + 60, TruncWord(green));
    Store(swatch + 64, TruncWord(blue));
    r3 = call(kShowNode, 0x82273A9C, record, {movie, 22, row});
  }
  return r3;
}

// sub_82273AC0: the car list's selected row (movie 33's node (5, 9)) given
// the entry at the list's scroll (+808) modulo its count: the row's logo
// and texts as Type12Screen1::Sub82273418's.
uint64_t Sub82273AC0(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 128);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 33);
  const uint32_t data = G::screen1_data().address;
  const uint32_t count = Load(Load(data + 800) + 256);
  const uint32_t scroll = Load(data + 808);
  const uint32_t quotient = count != 0 ? scroll / count : 0;
  if (int32_t(count) == 0) {
    lifted::Trap(0);  // the original's divide-by-zero check
  }
  const uint32_t index = scroll - uint32_t(int32_t(quotient) * int32_t(count));
  const uint32_t node = uint32_t(call(kFindNode, 0x82273B1C, movie, {movie, 5, 9}));
  const uint32_t car = Load(Load(G::screen1_data().address + 800) + index * 4);
  const uint32_t logo_node = uint32_t(call(kChild, 0x82273B38, movie, {node, 3}));
  Store(logo_node + 108, ModelLogo(Load(car + 8432)));  // the node's texture index (probably)
  uint32_t child = uint32_t(call(kChild, 0x82273B94, movie, {node, 5}));
  call(kSetNodeText, 0x82273BA8, movie, {movie, child, guest::LoadU8(car + 769) + 1934u});
  child = uint32_t(call(kChild, 0x82273BB4, movie, {node, 6}));
  call(kSetNodeText, 0x82273BC8, movie, {movie, child, Load(car + 8432) + 1646});
  child = uint32_t(call(kChild, 0x82273BD4, movie, {node, 7}));
  return call(kSetNodeText, 0x82273BE8, movie, {movie, child, Load(car + 8432) + 1718});
}

// sub_82273BF0: movie 33's node (-1, 4)'s child 0 moved to y = r3 x 40
// (its +16 float, probably the y). Returns the child.
uint64_t Sub82273BF0(uint32_t sp, uint64_t r13, uint32_t index) {
  const uint32_t frame = Frame(sp, 112);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 33);
  const uint32_t node =
      uint32_t(call(kFindNode, 0x82273C30, index, {movie, 0xFFFFFFFFFFFFFFFFull, 4}));
  lifted::ScalarFloatMode();
  const float y = float(double(int64_t(int32_t(index * 40))));
  const uint64_t child = call(kChild, 0x82273C50, index, {node, 0});
  lifted::ScalarFloatMode();
  guest::StoreFloat(uint32_t(child) + 16, y);
  return child;
}

// sub_82273C70: a step (r3 its started word): the first time, movie 33's
// animation 7 + menu 0's cursor and 76 played looping, the word set; then
// the movie run and the disabled lists' nodes colored 2 (as
// Type12Screen1::Sub82272968's). Returns 1.
uint64_t Sub82273C70(uint32_t sp, uint64_t r13, uint32_t started) {
  const uint32_t frame = Frame(sp, 112);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 33);
  if (Load(started) == 0) {
    call(kPlayNamed, 0x82273CD8, movie, {movie, G::screen1_menu0().cursor() + 7, 0, 0, 0, 0});
    call(kLoopLast, 0x82273CE0, movie, {movie});
    call(kPlayNamed, 0x82273CFC, movie, {movie, 76, 0, 0, 0, 0});
    call(kLoopLast, 0x82273D04, movie, {movie});
    Store(started, 1);
  }
  call(kRun, 0x82273D18, movie, {movie, 0});
  if (Load(G::screen1_data().address + 824) == 0) {
    call(kSetNodeColor, 0x82273D40, movie, {movie, 4, 6, 2});
  }
  if (Load(G::screen1_data().address + 828) == 0) {
    call(kSetNodeColor, 0x82273D64, movie, {movie, 4, 7, 2});
  }
  return 1;
}

// sub_82273D80: a step (r3 its started word): the movie (33, or 34 when the
// data's +816 is set) run after a fade out started the first time (the
// fades' word 0x82001BF0); 1 once both fades' counts are 0.
uint64_t Sub82273D80(uint32_t sp, uint64_t r13, uint32_t started) {
  const uint32_t frame = Frame(sp, 112);
  const Caller call{frame, r13};
  const uint32_t which = Load(G::screen1_data().address + 816);
  Store(frame + 80, 33);
  Store(frame + 84, 34);
  Store(frame + 80, Load(frame + 80 + which * 4));
  const uint32_t movie = Load(ui_movies::PairsFind(ui_movies::kMovieTable, frame + 80));
  if (Load(started) == 0) {
    call(kFadeOut, 0x82273E00, started, {G::fades_out(), 0, 0, 0, 0});
    Store(started, 1);
  }
  call(kRun, 0x82273E14, started, {movie, 0});
  return (G::fade_count0() | G::fade_count1()) == 0 ? 1u : 0u;
}

// sub_82273E58: a step (r3 its started word): the first time, the list's
// scroll and +812 cleared and its rows drawn (Sub82273418), movie 33's
// animations 64 to 67 finished, 83 played, the more arrow (6, 1) shown with
// 74 looping when the list has 4 or more, else hidden, the scroll arrows
// (5, 3) and (5, 4) by the scroll, text (2, 0) the picked car's model
// string (1862 +), scrolled and reset; then the movie run, and once it ends
// animation 64 + the data's +812 played looping. Returns 1 once it ended.
uint64_t Sub82273E58(uint32_t sp, uint64_t r13, uint32_t started) {
  const uint32_t frame = Frame(sp, 128);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 33);
  if (Load(started) == 0) {
    Store(G::screen1_data().address + 812, 0);
    Store(G::screen1_data().address + 808, 0);
    Sub82273418(frame, r13);
    for (uint32_t i = 0; i < 4; i++) {
      call(kFinishNamed, 0x82273EB8, movie, {movie, i + 64});
    }
    call(kPlayNamed, 0x82273EE0, movie, {movie, 83, 1, 0, 0, 0});
    const uint32_t count = Load(Load(G::screen1_data().address + 800) + 256);
    if (count >= 4) {
      call(kShowNode, 0x82273F04, movie, {movie, 6, 1});
      call(kFinishNamed, 0x82273F10, movie, {movie, 74});
      call(kPlayNamed, 0x82273F2C, movie, {movie, 74, 1, 0, 0, 0});
      call(kLoopLast, 0x82273F34, movie, {movie});
    } else {
      call(kHideNode, 0x82273F3C, movie, {movie, 6, 1});
    }
    const uint32_t data = G::screen1_data().address;
    const uint32_t scroll = Load(data + 808);
    if (scroll == 0) {
      call(kHideNode, 0x82273F78, movie, {movie, 5, 3});
    } else if (scroll == Load(Load(data + 800) + 256) - 4) {
      call(kHideNode, 0x82273F78, movie, {movie, 5, 4});
    } else {
      call(kShowNode, 0x82273F84, movie, {movie, 5, 3});
      call(kShowNode, 0x82273F94, movie, {movie, 5, 4});
    }
    const uint32_t item = G::screen1_menu1().cursor();
    const uint32_t car = Load(Load(G::screen1_data().address + 800) + item * 4);
    call(kSetText, 0x82273FC8, movie, {movie, 2, 0, Load(car + 8432) + 1862});
    call(kScrollText, 0x82273FDC, movie, {movie, 2, 0, 1});
    call(kSub8211C5F8, 0x82273FEC, movie, {movie, 2, 0});
    Store(started, 1);
  }
  const uint32_t running = uint32_t(call(kRun, 0x82274000, movie, {movie, 0}));
  const uint32_t ended = running == 0 ? 1u : 0u;
  if (ended != 0) {
    const uint32_t animation = Load(G::screen1_data().address + 812) + 64;
    call(kPlayNamed, 0x82274030, movie, {movie, animation, 1, 0, 0, 0});
    call(kLoopLast, 0x82274038, movie, {movie});
  }
  return ended;
}

// sub_82274048: a step (r3 its started word): the first time, movie 33's
// animation 84 played and text (2, 0) string 930 + menu 0's cursor,
// scrolled and reset; then the movie run. Returns 1 once it ended.
uint64_t Sub82274048(uint32_t sp, uint64_t r13, uint32_t started) {
  const uint32_t frame = Frame(sp, 112);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 33);
  if (Load(started) == 0) {
    call(kPlayNamed, 0x822740A4, movie, {movie, 84, 1, 0, 0, 0});
    call(kSetText, 0x822740C4, movie, {movie, 2, 0, G::screen1_menu0().cursor() + 930});
    call(kScrollText, 0x822740D8, movie, {movie, 2, 0, 1});
    call(kSub8211C5F8, 0x822740E8, movie, {movie, 2, 0});
    Store(started, 1);
  }
  const uint32_t running = uint32_t(call(kRun, 0x822740FC, movie, {movie, 0}));
  return running == 0 ? 1u : 0u;
}

// The picked car's model string (1862 + the model) into movie `movie`'s
// text (2, 0), scrolled and its scroll reset (lr the three calls').
void ShowPickedModel(const Caller& call, uint32_t movie, uint32_t r31, uint32_t lr_text,
                     uint32_t lr_scroll, uint32_t lr_reset) {
  const uint32_t item = G::screen1_menu1().cursor();
  const uint32_t car = Load(Load(G::screen1_data().address + 800) + item * 4);
  call(kSetText, lr_text, r31, {movie, 2, 0, Load(car + 8432) + 1862});
  call(kScrollText, lr_scroll, r31, {movie, 2, 0, 1});
  call(kSub8211C5F8, lr_reset, r31, {movie, 2, 0});
}

// The smaller of the list's last index and 3 (the rows' window).
int32_t WindowLast(int32_t last) { return last > 3 ? 3 : last; }

// sub_82274120: a step (r3 its started word) after menu 1 moved: the first
// time, movie 33's animations 64 to 67, 69 and 70 finished, then the list's
// window moved with the cursor: wrapped to the top, scroll (+808) and row
// (+812) 0; wrapped to the bottom, the row the window's last and the
// scroll count - 4 (at least 0); else the row moved by menu 1's step (+8,
// -1 or 1), scrolling up (animation 70) or down (69) past the window's
// ends, the selected row redrawn (Sub82273AC0) then; the rows drawn
// (Sub82273418), the row's highlight (64 + row) looping and the picked
// model's text shown. Then the movie run. Returns 1.
uint64_t Sub82274120(uint32_t sp, uint64_t r13, uint32_t started) {
  const uint32_t frame = Frame(sp, 176);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 33);
  const int32_t last = int32_t(Load(Load(G::screen1_data().address + 800) + 256)) - 1;
  if (Load(started) == 0) {
    const FrontEndMenu menu1 = G::screen1_menu1();
    const int32_t previous = int32_t(menu1.previous());
    const int32_t cursor = int32_t(menu1.cursor());
    const int32_t step = int32_t(menu1.moved());  // -1 or 1 after a move (probably)
    for (uint32_t i = 0; i < 4; i++) {
      call(kFinishNamed, 0x82274194, kGlobalsPage, {movie, i + 64});
    }
    call(kFinishNamed, 0x822741AC, kGlobalsPage, {movie, 69});
    call(kFinishNamed, 0x822741B8, kGlobalsPage, {movie, 70});
    uint32_t animation = 0;
    if (previous == last && cursor == 0) {
      Store(G::screen1_data().address + 812, 0);
      Store(G::screen1_data().address + 808, 0);
    } else if (previous == 0 && cursor == last) {
      Store(G::screen1_data().address + 812, uint32_t(WindowLast(last)));
      const int32_t scroll = last - 3;
      Store(G::screen1_data().address + 808, uint32_t(scroll < 0 ? 0 : scroll));
    } else {
      if (step == -1) {
        const uint32_t data = G::screen1_data().address;
        Store(data + 812, Load(data + 812) - 1);
      } else if (step == 1) {
        const uint32_t data = G::screen1_data().address;
        Store(data + 812, Load(data + 812) + 1);
      }
      const uint32_t data = G::screen1_data().address;
      const int32_t row = int32_t(Load(data + 812));
      if (row < 0) {
        Store(data + 808, Load(data + 808) - 1);
        Store(G::screen1_data().address + 812, 0);
        animation = 70;
      } else if (row > WindowLast(last)) {
        Store(data + 808, Load(data + 808) + 1);
        Store(G::screen1_data().address + 812, uint32_t(WindowLast(last)));
        animation = 69;
      }
    }
    if (animation != 0) {
      call(kPlayNamed, 0x822742D0, kGlobalsPage, {movie, animation, 0, 0, 0, 0});
      Sub82273AC0(frame, r13);
    }
    Sub82273418(frame, r13);
    const uint32_t row = Load(G::screen1_data().address + 812);
    call(kPlayNamed, 0x822742FC, kGlobalsPage, {movie, row + 64, 0, 0, 0, 0});
    call(kLoopLast, 0x82274304, kGlobalsPage, {movie});
    ShowPickedModel(call, movie, kGlobalsPage, 0x82274334, 0x82274348, 0x82274358);
    Store(started, 1);
  }
  call(kRun, 0x8227436C, kGlobalsPage, {movie, 0});
  return 1;
}

// sub_82274378: a step (r3 its started word): a fade out started the first
// time (the fades' word 0x82001BF0), movie 33 run; 1 once both fades'
// counts are 0.
uint64_t Sub82274378(uint32_t sp, uint64_t r13, uint32_t started) {
  const uint32_t frame = Frame(sp, 112);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 33);
  if (Load(started) == 0) {
    call(kFadeOut, 0x822743D4, started, {G::fades_out(), 0, 0, 0, 0});
    Store(started, 1);
  }
  call(kRun, 0x822743E8, started, {movie, 0});
  return (G::fade_count0() | G::fade_count1()) == 0 ? 1u : 0u;
}

// sub_82274428: a step (r3 its started word): the first time a fade in
// (the fades' word 0x82001BEC) and the picked model's text on movie 33;
// then the movie run. 1 once both fades' counts are 0.
uint64_t Sub82274428(uint32_t sp, uint64_t r13, uint32_t started) {
  const uint32_t frame = Frame(sp, 112);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 33);
  if (Load(started) == 0) {
    call(kFadeIn, 0x82274484, movie, {G::fades_passes(), 0, 0, 0, 0});
    ShowPickedModel(call, movie, movie, 0x822744BC, 0x822744D0, 0x822744E0);
    Store(started, 1);
  }
  call(kRun, 0x822744F4, movie, {movie, 0});
  return (G::fade_count0() | G::fade_count1()) == 0 ? 1u : 0u;
}

// sub_82274538: movie 34's node (-1, 6)'s child 0 moved to y = r3 x 40 (its
// +16 float), as Sub82273BF0 on movie 33. Returns the child.
uint64_t Sub82274538(uint32_t sp, uint64_t r13, uint32_t index) {
  const uint32_t frame = Frame(sp, 112);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 34);
  const uint32_t node =
      uint32_t(call(kFindNode, 0x82274578, index, {movie, 0xFFFFFFFFFFFFFFFFull, 6}));
  lifted::ScalarFloatMode();
  const float y = float(double(int64_t(int32_t(index * 40))));
  const uint64_t child = call(kChild, 0x82274598, index, {node, 0});
  lifted::ScalarFloatMode();
  guest::StoreFloat(uint32_t(child) + 16, y);
  return child;
}

// sub_822745B8: a step (r3 its started word): a fade out started the first
// time, movie 34 run; once both fades' counts are 0, back on movie 33: the
// data's +816 cleared, menu 1's +24 to +32 cleared, animations 64 to 67
// finished, the row's highlight (64 + row) looping and the data's +12
// cleared. Returns 1 once the fades ended.
uint64_t Sub822745B8(uint32_t sp, uint64_t r13, uint32_t started) {
  const uint32_t frame = Frame(sp, 144);
  const Caller call{frame, r13};
  if (Load(started) == 0) {
    call(kFadeOut, 0x822745F0, started, {G::fades_out(), 0, 0, 0, 0});
    Store(started, 1);
  }
  constexpr uint32_t kTable = ui_movies::kMovieTable;
  const uint32_t movie34 = FindMovie(frame + 80, 34);
  call(kRun, 0x82274620, kTable, {movie34, 0});
  const uint32_t done = (G::fade_count0() | G::fade_count1()) == 0 ? 1u : 0u;
  if (done == 0) {
    return 0;
  }
  const uint32_t movie33 = FindMovie(frame + 80, 33);
  Store(G::screen1_data().address + 816, 0);
  const FrontEndMenu menu1 = G::screen1_menu1();
  menu1.set_up_down_locked(0);
  menu1.set_left_right_steps(0);
  menu1.set_shoulders_step(0);
  for (uint32_t i = 0; i < 4; i++) {
    call(kFinishNamed, 0x8227468C, 0, {movie33, i + 64});
  }
  const uint32_t row = Load(G::screen1_data().address + 812);
  call(kPlayNamed, 0x822746BC, 0, {movie33, row + 64, 0, 0, 0, 0});
  call(kLoopLast, 0x822746C4, 0, {movie33});
  Store(G::screen1_data().address + 12, 0);
  return done;
}

// A menu reset for `count` items (its last item count - 1), wrapping, the
// rest 0.
void ResetMenu(const FrontEndMenu& menu, uint32_t last_item) {
  menu.set_first_item(0);
  menu.set_wraps(1);
  menu.set_cursor(0);
  menu.set_last_item(last_item);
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
}

// sub_822746D8: a step (r3 its started word) after menu 1 moved, on the
// spec sheet (movie 34): the first time, the list's window moved as
// Sub82274120's (without its animations; the row kept within 0 to 3), the
// rows, spec sheet and colors drawn (Sub82273418, Sub822735A8,
// Sub822738A0), the data's +16 cleared, menu 3 reset for the car's colors
// (+820) and text (4, 0) the picked model's string, scrolled and reset;
// then the movie run. Returns 1.
uint64_t Sub822746D8(uint32_t sp, uint64_t r13, uint32_t started) {
  const uint32_t frame = Frame(sp, 144);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 34);
  if (Load(started) == 0) {
    const uint32_t data = G::screen1_data().address;
    const FrontEndMenu menu1 = G::screen1_menu1();
    const int32_t previous = int32_t(menu1.previous());
    const int32_t cursor = int32_t(menu1.cursor());
    const int32_t step = int32_t(menu1.moved());  // -1 or 1 after a move (probably)
    const int32_t last = int32_t(Load(Load(data + 800) + 256)) - 1;
    if (previous == last && cursor == 0) {
      Store(data + 812, 0);
      Store(G::screen1_data().address + 808, 0);
    } else if (previous == 0 && cursor == last) {
      Store(data + 812, uint32_t(WindowLast(last)));
      const int32_t scroll = last - 3;
      Store(G::screen1_data().address + 808, uint32_t(scroll < 0 ? 0 : scroll));
    } else if (step == -1) {
      Store(data + 812, Load(data + 812) - 1);
      const uint32_t now = G::screen1_data().address;
      if (int32_t(Load(now + 812)) < 0) {
        Store(now + 808, Load(now + 808) - 1);
        Store(G::screen1_data().address + 812, 0);
      }
    } else if (step == 1) {
      Store(data + 812, Load(data + 812) + 1);
      const uint32_t now = G::screen1_data().address;
      if (int32_t(Load(now + 812)) > 3) {
        Store(now + 808, Load(now + 808) + 1);
        Store(G::screen1_data().address + 812, 3);
      }
    }
    Sub82273418(frame, r13);
    Sub822735A8(frame, r13);
    Sub822738A0(frame, r13);
    Store(G::screen1_data().address + 16, 0);
    const uint32_t colors = Load(G::screen1_data().address + 820);
    ResetMenu(G::screen1_menu3(), colors - 1);
    const uint32_t item = G::screen1_menu1().cursor();
    const uint32_t car = Load(Load(G::screen1_data().address + 800) + item * 4);
    call(kSetText, 0x822748A4, 0, {movie, 4, 0, Load(car + 8432) + 1862});
    call(kScrollText, 0x822748B8, 0, {movie, 4, 0, 1});
    call(kSub8211C5F8, 0x822748C8, 0, {movie, 4, 0});
    Store(started, 1);
  }
  call(kRun, 0x822748D8, 0, {movie, 0});
  return 1;
}

// sub_822748E8: a step (r3 its started word): the first time, movie 34's
// nine animations listed at 0x82637B34 finished, 114 played and text
// (4, 0) the picked model's string, scrolled and reset; then the movie run.
// Returns 1 once it ended.
uint64_t Sub822748E8(uint32_t sp, uint64_t r13, uint32_t started) {
  const uint32_t frame = Frame(sp, 128);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 34);
  if (Load(started) == 0) {
    constexpr uint32_t kAnimations = 0x82637B34;  // nine animation ids
    for (uint32_t i = 0; i < 9; i++) {
      call(kFinishNamed, 0x82274938, movie, {movie, Load(kAnimations + 4 * i)});
    }
    call(kPlayNamed, 0x82274960, movie, {movie, 114, 0, 0, 0, 0});
    const uint32_t item = G::screen1_menu1().cursor();
    const uint32_t car = Load(Load(G::screen1_data().address + 800) + item * 4);
    call(kSetText, 0x82274998, movie, {movie, 4, 0, Load(car + 8432) + 1862});
    call(kScrollText, 0x822749AC, movie, {movie, 4, 0, 1});
    call(kSub8211C5F8, 0x822749BC, movie, {movie, 4, 0});
    Store(started, 1);
  }
  const uint32_t running = uint32_t(call(kRun, 0x822749D0, movie, {movie, 0}));
  return running == 0 ? 1u : 0u;
}

// sub_822749E0: movie 34's animations 47 and 48 finished, 47 played and 46
// played looping. Returns LoopLast's r3.
uint64_t Sub822749E0(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 112);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 34);
  call(kFinishNamed, 0x82274A18, movie, {movie, 47});
  call(kFinishNamed, 0x82274A24, movie, {movie, 48});
  call(kPlayNamed, 0x82274A40, movie, {movie, 47, 0, 0, 0, 0});
  call(kPlayNamed, 0x82274A5C, movie, {movie, 46, 0, 0, 0, 0});
  return call(kLoopLast, 0x82274A64, movie, {movie});
}

// sub_82274A78: movie 34's animations 47 and 48 finished, 48 played, 46
// finished. Returns the last FinishNamed's r3.
uint64_t Sub82274A78(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 112);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 34);
  call(kFinishNamed, 0x82274AB0, movie, {movie, 47});
  call(kFinishNamed, 0x82274ABC, movie, {movie, 48});
  call(kPlayNamed, 0x82274AD8, movie, {movie, 48, 0, 0, 0, 0});
  return call(kFinishNamed, 0x82274AE4, movie, {movie, 46});
}

// sub_82274AF8: a step (r3 its started word, set): movie 34 run. Returns 1
// once it ended.
uint64_t Sub82274AF8(uint32_t sp, uint64_t r13, uint32_t started) {
  const uint32_t frame = Frame(sp, 112);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 34);
  if (Load(started) == 0) {
    Store(started, 1);
  }
  const uint32_t running = uint32_t(call(kRun, 0x82274B44, started, {movie, 0}));
  return running == 0 ? 1u : 0u;
}

// The garage slot of the save data's garage car at list position `item`
// (the garage at save +6120: its list walked from the head (+204) item
// times, the node's +2 the slot): the car's address (+212 + 1,968 x slot).
uint32_t GarageCarAt(uint32_t garage, uint32_t item) {
  uint32_t node = garage + 4 * uint32_t(int32_t(int16_t(guest::LoadU16(garage + 204))));
  for (uint32_t i = item; i != 0; i--) {
    node = garage + 4 * uint32_t(int32_t(int16_t(guest::LoadU16(node + 0))));
  }
  const int32_t slot = int16_t(guest::LoadU16(node + 2));
  return garage + uint32_t(slot * 1968) + 212;
}

// sub_82274B60: the stand's car record ([0x826D846C] + 16) from the picked
// car (menu 1's cursor): with menu 0 on item 2 or more the save data's
// garage car at that position (Sub82271E58, then
// CarData::FromGarageCar([[0x826D83E0]], car, record + 96)); else the list
// entry's spec (Sub82271D50, then Sub822724C0 into record + 96). Returns the
// last call's r3.
uint64_t Sub82274B60(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 112);
  const Caller call{frame, r13};
  const uint32_t record = Load(kStandRecordHolder) + 16;
  const uint32_t picked_list = G::screen1_menu0().cursor();
  const uint32_t item = G::screen1_menu1().cursor();
  if (picked_list >= 2) {
    const uint32_t save = uint32_t(call(kSaveDataOf, 0x82274BA8, item, {0}));
    const uint32_t car = GarageCarAt(save + 6120, item);
    Sub82271E58(frame, r13, record, car);
    const uint32_t holder = Load(Load(kStandHolder));
    return call(kCarDataFromGarageCar, 0x82274C0C, car, {holder, car, record + 96});
  }
  const uint32_t entry = Load(Load(G::screen1_data().address + 800) + item * 4);
  Sub82271D50(record, entry);
  return Sub822724C0(frame, r13, record + 96, entry);
}

// A node's +16 float (its position, probably) set to `value` on movie
// `id`'s node (scene, 0) (Sub82274C50, Sub82274CC0, Sub82274D30). Returns
// the node.
uint64_t SetNodeY(uint32_t sp, uint64_t r13, uint32_t id, uint32_t scene, uint32_t value,
                  uint32_t r31, uint32_t lr) {
  const uint32_t frame = Frame(sp, 112);
  const Caller call{frame, r13};
  lifted::ScalarFloatMode();
  const uint32_t movie = FindMovie(frame + 80, id);
  lifted::ScalarFloatMode();
  const float y = float(double(int64_t(uint64_t(value))));
  const uint64_t node = call(kFindNode, lr, r31, {movie, scene, 0});
  lifted::ScalarFloatMode();
  guest::StoreFloat(uint32_t(node) + 16, y);
  return node;
}

// sub_82274C50: movie 33's node (4, 0)'s +16 float = r3. Returns the node.
uint64_t Sub82274C50(uint32_t sp, uint64_t r13, uint32_t value) {
  return SetNodeY(sp, r13, 33, 4, value, value, 0x82274CA4);
}

// sub_82274CC0: movie 34's node (6, 0)'s +16 float = r3. Returns the node.
uint64_t Sub82274CC0(uint32_t sp, uint64_t r13, uint32_t value) {
  return SetNodeY(sp, r13, 34, 6, value, value, 0x82274D14);
}

// sub_82274D30: movie 34's node (22, 0)'s +16 float = r3 + 6. Returns the
// node.
uint64_t Sub82274D30(uint32_t sp, uint64_t r13, uint32_t value) {
  return SetNodeY(sp, r13, 34, 22, value + 6, value, 0x82274D88);
}

// Appends `spec` to one of screen 1's car lists (64 words, the count at
// +256).
void AppendToList(uint32_t list, uint32_t spec) {
  const uint32_t count = Load(list + 256);
  Store(list + 256, count + 1);
  Store(list + count * 4, spec);
}

// sub_82274DA8: screen 1's car lists built (a 98,752-byte frame): the three
// lists' counts (+276, +536, +796) cleared; each of the 72 cars owned (the
// save's bits at +0x19924) copied from its spec (Params::GetCarSpec, 8,432
// bytes) into an 8,448-byte VirtualAlloc with its id at +8432, onto the
// first list (+20) when its +771 byte is 0, the second (+280) when 1, else
// freed; then the save's garage (+6120, 98,612 bytes) copied into the frame
// and each of its cars (the count at +208) copied the same way from its
// model's spec, its id the garage car's model, onto the third list (+540).
// The data's +824 and +828 set when the second and third lists aren't
// empty. Returns the last memcpy's (or VirtualFree's) r3.
uint64_t Sub82274DA8(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 98752);
  const Caller call{frame, r13};
  const uint32_t save = uint32_t(call(kSaveDataOf, 0x82274DC8, 0, {0}));
  Store(G::screen1_data().address + 276, 0);
  Store(G::screen1_data().address + 536, 0);
  Store(G::screen1_data().address + 796, 0);
  uint64_t r3 = 0;
  for (int32_t id = 0; id < 72; id++) {
    const uint32_t bits = Load(save + 4 * uint32_t((id >> 5) + 26185));
    const bool owned = (bits & (1u << (uint32_t(id) & 31))) != 0;
    if (!owned) {
      continue;
    }
    const uint32_t spec = uint32_t(call(kVirtualAlloc, 0x82274E48, 0, {0, 8448, 4096, 4}));
    const uint32_t source = uint32_t(call(kGetCarSpec, 0x82274E54, 0, {uint32_t(id)}));
    r3 = call(kMemcpy, 0x82274E64, 0, {spec, source, 8432});
    const schema::StandModelsSpecCopy copy(spec);
    const int8_t kind = int8_t(copy.unknown_771());
    copy.set_car_id(uint32_t(id));
    if (kind == 0) {
      AppendToList(G::screen1_data().address + 20, spec);
    } else if (kind == 1) {
      AppendToList(G::screen1_data().address + 280, spec);
    } else {
      r3 = call(kVirtualFree, 0x82274EBC, 0, {spec, 0, 0x8000});
    }
  }
  const uint32_t garage = frame + 80;  // the garage's copy
  r3 = call(kMemcpy, 0x82274EDC, 0, {garage, save + 6120, 0x18134});
  const uint32_t count = uint32_t(int32_t(int16_t(guest::LoadU16(frame + 288))));
  if (count != 0) {
    const uint32_t head = garage + 4 * uint32_t(int32_t(int16_t(guest::LoadU16(frame + 284))));
    const auto model_at = [&](uint32_t position) {
      uint32_t node = head;
      for (uint32_t i = position; i != 0; i--) {
        node = garage + 4 * uint32_t(int32_t(int16_t(guest::LoadU16(node + 0))));
      }
      const int32_t slot = int16_t(guest::LoadU16(node + 2));
      return Load(frame + 304 + uint32_t(slot * 1968));
    };
    for (uint32_t position = 0; position < count; position++) {
      const uint32_t spec =
          uint32_t(call(kVirtualAlloc, 0x82274F0C, position, {0, 8448, 4096, 4}));
      const uint32_t source =
          uint32_t(call(kGetCarSpec, 0x82274F4C, position, {model_at(position)}));
      r3 = call(kMemcpy, 0x82274F5C, position, {spec, source, 8432});
      schema::StandModelsSpecCopy(spec).set_car_id(model_at(position));
      AppendToList(G::screen1_data().address + 540, spec);
    }
  }
  uint32_t data = G::screen1_data().address;
  if (Load(data + 536) != 0) {
    Store(data + 824, 1);
    data = G::screen1_data().address;
  }
  if (Load(data + 796) != 0) {
    Store(data + 828, 1);
  }
  return r3;
}

// The stand's garage stage (the stand holder's +0 block).
uint32_t StandStage() {
  return schema::StandHolder(Load(kStandHolder)).stage_block_0_bits();
}

// sub_82274FF0: the stand's car from the picked list entry (r3 the class
// word GarageStage::SetCarClass takes): pool 7's scene model of the car
// scene for the stand's model (ScenePools::GetB), a car in a 4,016-byte
// frame given the entry's model (its +3888 bit 0 set before Car::Refresh),
// the stand's plates (0) and the car set with the class. Returns
// SetCarClass's r3.
uint64_t Sub82274FF0(uint32_t sp, uint64_t r13, uint32_t car_class) {
  const uint32_t frame = Frame(sp, 4016);
  const Caller call{frame, r13};
  const uint32_t holder = Load(Load(kStandHolder));
  const uint32_t model_index = Load(Load(holder + 0) + 8);
  call(kScenePoolsGetB, 0x82275024, holder, {Load(kCarScene), 7, model_index});
  const uint32_t item = G::screen1_menu1().cursor();
  const uint32_t model = Load(Load(Load(G::screen1_data().address + 800) + item * 4) + 8432);
  const uint32_t car = frame + 80;
  call(kCarInit, 0x82275050, holder, {car});
  call(kCarSetModel, 0x8227505C, holder, {car, model});
  Store(car + 3888, Load(car + 3888) | 1);  // a car flag (probably "changed")
  call(kCarRefresh, 0x82275070, holder, {car});
  call(kStageSetPlates, 0x82275088, holder, {holder, 0});
  return call(kStageSetCarClass, 0x82275098, holder, {holder, car, car_class});
}

// sub_822750A0: the stand's car kept up (each update while the data's +12
// is set and the page isn't 1): the garage stage's busy state turns movie
// 34's loading animations on (Sub822749E0) and off (Sub82274A78), kept in
// the data's +2812; with the stand's model ready (+16) the stage drawn
// (GarageStage::SetDrawWord 1, Draw(0, 1)); else the picked model's block
// reloaded into the stage (+16 its answer) and, when ready, a car in a
// 4,032-byte frame (the save's garage car with menu 0 on item 2, its color
// its first word; else the model with menu 3's cursor as the color) set on
// the stand with its plates and command 14 sent. Returns the last call's
// r3 (r3 as it came when nothing ran).
uint64_t Sub822750A0(uint32_t sp, uint64_t r13, uint64_t r3_in) {
  const uint32_t frame = Frame(sp, 4032);
  const Caller call{frame, r13};
  uint64_t r3 = r3_in;
  if (Load(G::screen1_data().address + 12) == 0) {
    return r3;
  }
  if (G::screen1_pages().page() == 1) {
    return r3;
  }
  const uint32_t stage = StandStage();
  r3 = call(kStageIsBusy, 0x822750E8, kGlobalsPage, {stage});
  uint32_t data = G::screen1_data().address;
  const uint32_t loading = Load(data + 2812);
  if (uint32_t(r3) != 0) {
    if (loading == 0) {
      r3 = Sub822749E0(frame, r13);
      Store(G::screen1_data().address + 2812, 1);
      data = G::screen1_data().address;
    }
  } else if (loading == 1) {
    r3 = Sub82274A78(frame, r13);
    Store(G::screen1_data().address + 2812, 0);
    data = G::screen1_data().address;
  }
  if (Load(data + 16) != 0) {
    call(kStageSetDrawWord, 0x82275140, kGlobalsPage, {stage, 1});
    return call(kStageDraw, 0x82275150, kGlobalsPage, {stage, 0, 1});
  }
  const uint32_t item = G::screen1_menu1().cursor();
  const uint32_t model = Load(Load(Load(data + 800) + item * 4) + 8432);
  const uint32_t block = uint32_t(call(kCarModelsBlockOf, 0x82275178, kGlobalsPage, {model}));
  r3 = call(kStageReloadModel, 0x82275184, kGlobalsPage, {stage, block});
  Store(G::screen1_data().address + 16, uint32_t(r3));
  if (Load(G::screen1_data().address + 16) == 0) {
    return r3;
  }
  const uint32_t stand = StandStage();
  const uint32_t car = frame + 80;
  call(kCarInit, 0x822751AC, kGlobalsPage, {car});
  uint32_t color = 0;
  uint32_t plates = 0;
  if (G::screen1_menu0().cursor() == 2) {
    const uint32_t save = uint32_t(call(kSaveDataOf, 0x822751C8, kGlobalsPage, {0}));
    const uint32_t position = G::screen1_menu1().cursor();
    const uint32_t garage_car = GarageCarAt(save + 6120, position);
    call(kMemcpy, 0x82275210, kGlobalsPage, {car, garage_car, 1884});
    color = uint32_t(int32_t(int16_t(guest::LoadU16(car))));
    plates = 1;
  } else {
    call(kCarSetModel, 0x82275228, kGlobalsPage, {car, model});
    color = G::screen1_menu3().cursor();
  }
  call(kStageSetPlates, 0x82275240, color, {stand, plates});
  Store(car + 3888, Load(car + 3888) | 1);  // a car flag (probably "changed")
  call(kCarRefresh, 0x82275254, color, {car});
  call(kStageSetCar, 0x82275264, color, {stand, car, color});
  return call(kStageCommand, 0x82275270, color, {stage, 14});
}

// sub_82275278: (4, 1), screen 1 entered: the stand's model made when its
// stage holds none (GarageStage::MakeModel(stage, 0, 1)), the car lists
// built (Sub82274DA8) and the screen set up (Sub82273128), then step 0 to
// page 0 with 1 queued. Returns the set-up's r3.
uint64_t Sub82275278(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 96);
  const Caller call{frame, r13};
  const uint32_t stage = StandStage();
  const uint32_t index = schema::GarageStage(stage).index();
  if (schema::GarageStage(index).model_claimed() == 0) {
    call(kStageMakeModel, 0x822752AC, 0, {stage, 0, 1});
  }
  Sub82274DA8(frame, r13);
  const uint64_t r3 = Sub82273128(frame, r13);
  StepTo(G::screen1_pages(), 0, 0, 1);
  return r3;
}

// sub_822752F8: menu 2 (the car page's two items; r3 the dispatcher):
// Menu::Step; accept (159) on item 1: sound 0, the stand's record set
// (Sub82274B60), message 34 posted and page 6; on item 0: sound 0, then with
// menu 0 on item 0 step 14 to page 7, else by the data's +804 dialog 13's
// reason 3 and page 9 or reason 4 and page 10, and message 19 posted. Back
// (158): sound 2, step 11 to page 4 with 9 queued. Menu 2 moved: sound 4,
// step 12 to page 5; else menu 1 stepped, and moved: sound 4, step 13 to
// page 5.
uint64_t Sub822752F8(uint32_t sp, uint64_t r13, uint32_t dispatcher) {
  const uint32_t frame = Frame(sp, 112);
  const Caller call{frame, r13};
  uint64_t r3 = call(kMenuStep, 0x8227531C, kGlobalsPage, {G::screen1_menu2().address});
  r3 = call(kMenuPressed, 0x82275328, kGlobalsPage, {G::screen1_menu2().address, 159});
  if (uint32_t(r3) != 0) {
    const uint32_t item = G::screen1_menu2().cursor();
    if (item == 1) {
      call(kMenuSoundPlay, 0x8227534C, kGlobalsPage, {0});
      r3 = Sub82274B60(frame, r13);
      PostRing(dispatcher, 34);
      ShowPage(G::screen1_pages(), 6);
    } else if (item == 0) {
      r3 = call(kMenuSoundPlay, 0x822753D0, kGlobalsPage, {0});
      if (G::screen1_menu0().cursor() == 0) {
        StepTo(G::screen1_pages(), 14, 7);
      } else {
        const uint32_t picked = Load(G::screen1_data().address + 804);
        if (picked == 0) {
          G::set_dialog13_reason(3);
          ShowPage(G::screen1_pages(), 9);
        } else if (picked == 1) {
          G::set_dialog13_reason(4);
          ShowPage(G::screen1_pages(), 10);
        }
        PostRing(dispatcher, 19);
      }
    }
    return r3;
  }
  r3 = call(kMenuPressed, 0x822754E4, kGlobalsPage, {G::screen1_menu2().address, 158});
  if (uint32_t(r3) != 0) {
    r3 = call(kMenuSoundPlay, 0x822754F4, kGlobalsPage, {2});
    StepTo(G::screen1_pages(), 11, 4, 9);
    return r3;
  }
  if (G::screen1_menu2().moved() != 0) {
    r3 = call(kMenuSoundPlay, 0x82275548, kGlobalsPage, {4});
    StepTo(G::screen1_pages(), 12, 5);
    return r3;
  }
  r3 = call(kMenuStep, 0x82275574, kGlobalsPage, {G::screen1_menu1().address});
  if (G::screen1_menu1().moved() != 0) {
    r3 = call(kMenuSoundPlay, 0x8227558C, kGlobalsPage, {4});
    StepTo(G::screen1_pages(), 13, 5);
  }
  return r3;
}

// sub_822755D8: the car page's set-up on movie 34: texts (6, 5) and (6, 6)
// strings 123 and 112, node textures (3, 4) and (3, 5) 0, (3, 6) and (3, 7)
// 1, (3, 8) and (3, 9) hidden, (2, 1) the mode picked (+804); the spec
// sheet and colors drawn (Sub822735A8, Sub822738A0), the data's +16
// cleared and +12 set, menu 3 reset for the car's colors (+820). Returns
// Sub822738A0's r3.
uint64_t Sub822755D8(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 112);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 34);
  call(kSetText, 0x8227561C, movie, {movie, 6, 5, 123});
  call(kSetText, 0x82275630, movie, {movie, 6, 6, 112});
  call(kSetNodeTexture, 0x82275644, movie, {movie, 3, 4, 0});
  call(kSetNodeTexture, 0x82275658, movie, {movie, 3, 5, 0});
  call(kSetNodeTexture, 0x8227566C, movie, {movie, 3, 6, 1});
  call(kSetNodeTexture, 0x82275680, movie, {movie, 3, 7, 1});
  call(kHideNode, 0x82275690, movie, {movie, 3, 8});
  call(kHideNode, 0x822756A0, movie, {movie, 3, 9});
  call(kSetNodeTexture, 0x822756BC, movie,
       {movie, 2, 1, Load(G::screen1_data().address + 804)});
  Sub822735A8(frame, r13);
  const uint64_t r3 = Sub822738A0(frame, r13);
  Store(G::screen1_data().address + 16, 0);
  Store(G::screen1_data().address + 12, 1);
  const uint32_t colors = Load(G::screen1_data().address + 820);
  ResetMenu(G::screen1_menu3(), colors - 1);
  return r3;
}

// sub_82275740: a step (r3 its started word): the first time, movie 33's
// animation 82 played, 0 and 81 played looping when not already running,
// the cursor's node at row 0 (Sub82273BF0) and a fade in (0x82001BEC); then
// the movie run. Once it ended and both fades are done, the disabled
// lists' nodes colored 2. Returns 1 then, else 0.
uint64_t Sub82275740(uint32_t sp, uint64_t r13, uint32_t started) {
  const uint32_t frame = Frame(sp, 128);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 33);
  if (Load(started) == 0) {
    call(kPlayNamed, 0x82275794, movie, {movie, 82, 1, 0, 0, 0});
    if (uint32_t(call(kIsNamedActive, 0x822757A0, movie, {movie, 0})) == 0) {
      call(kPlayNamed, 0x822757C4, movie, {movie, 0, 1, 0, 0, 0});
      call(kLoopLast, 0x822757CC, movie, {movie});
    }
    if (uint32_t(call(kIsNamedActive, 0x822757D8, movie, {movie, 81})) == 0) {
      call(kPlayNamed, 0x822757FC, movie, {movie, 81, 1, 0, 0, 0});
      call(kLoopLast, 0x82275804, movie, {movie});
    }
    Sub82273BF0(frame, r13, 0);
    call(kFadeIn, 0x82275828, movie, {G::fades_passes(), 0, 0, 0, 0});
    Store(started, 1);
  }
  const uint32_t running = uint32_t(call(kRun, 0x8227583C, movie, {movie, 0}));
  const bool fading = (G::fade_count0() | G::fade_count1()) != 0;
  const uint32_t done = (running == 0 && !fading) ? 1u : 0u;
  if (done != 0) {
    if (Load(G::screen1_data().address + 824) == 0) {
      call(kSetNodeColor, 0x822758A4, movie, {movie, 4, 6, 2});
    }
    if (Load(G::screen1_data().address + 828) == 0) {
      call(kSetNodeColor, 0x822758C8, movie, {movie, 4, 7, 2});
    }
  }
  return done;
}


// Whether screen 1's list for menu 0's item is enabled: item 0 always, item
// 1 data +824, item 2 and up +828 (Sub822758D8).
uint32_t ListEnabled(uint32_t cursor) {
  if (cursor < 1) {
    return 1;
  }
  return Load(G::screen1_data().address + (cursor == 1 ? 824u : 828u));
}

// sub_822758D8: screen 1's mode page step (movie 33): on its first pass the
// mode item's highlight moved from menu 0's previous item to its current one
// (named 7 + item; a disabled list plays 31 and 32 instead), the item's two
// textures, named 77, the slide to the list page (Sub82274C50 between items
// 0 and 2) or the arrow (17 or 18) by menu 0's move, and text 2 (930 + item,
// or 584 when disabled); then the movie run and nodes 6 and 7 of group 4
// grayed for disabled lists. `started` the step's first-pass word. Returns 1.
uint64_t Sub822758D8(uint32_t sp, uint64_t r13, uint32_t started) {
  const uint32_t frame = Frame(sp, 144);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 33);
  const uint32_t cursor = G::screen1_menu0().cursor();
  if (Load(started) == 0) {
    call(kFinishNamed, 0x82275930, movie, {movie, G::screen1_menu0().previous() + 7});
    if (ListEnabled(cursor) != 0) {
      call(kPlayNamed, 0x82275980, movie, {movie, G::screen1_menu0().cursor() + 7, 0, 0, 0, 0});
      call(kLoopLast, 0x82275988, movie, {movie});
    } else {
      call(kPlayNamed, 0x82275994, movie, {movie, 31, 0, 0, 0, 0});
      call(kFinishNamed, 0x822759A0, movie, {movie, 31});
      call(kPlayNamed, 0x822759BC, movie, {movie, 32, 1, 1, 0, 0});
      call(kFinishNamed, 0x822759C8, movie, {movie, 32});
    }
    call(kSetNodeTexture, 0x822759DC, movie, {movie, 7, 0, cursor});
    call(kSetNodeTexture, 0x822759F0, movie, {movie, 7, 1, cursor});
    call(kFinishNamed, 0x822759FC, movie, {movie, 77});
    call(kPlayNamed, 0x82275A18, movie, {movie, 77, 1, 0, 0, 0});
    call(kFinishNamed, 0x82275A24, movie, {movie, 17});
    call(kFinishNamed, 0x82275A30, movie, {movie, 18});
    const FrontEndMenu menu = G::screen1_menu0();
    const uint32_t previous = menu.previous();
    if (previous == 0 && menu.cursor() == 2) {
      Sub82274C50(frame, r13, 80);
    } else if (previous == 2 && menu.cursor() == 0) {
      Sub82274C50(frame, r13, 0);
    } else {
      const int32_t moved = int32_t(menu.moved());
      if (moved == -1) {
        call(kPlayNamed, 0x82275AAC, movie, {movie, 17, 1, 0, 0, 0});
      } else if (moved == 1) {
        call(kPlayNamed, 0x82275AAC, movie, {movie, 18, 1, 0, 0, 0});
      }
    }
    const uint32_t text =
        ListEnabled(cursor) != 0 ? G::screen1_menu0().cursor() + 930 : 584u;
    // UiMovie::SetText's varargs: r7 and r8 are 0 here, r9 and r10 unset (0).
    call(kSetText, 0x82275AFC, movie, {movie, 2, 0, text, 0, 0});
    call(kScrollText, 0x82275B10, movie, {movie, 2, 0, 1});
    call(kSub8211C5F8, 0x82275B20, movie, {movie, 2, 0});
    Store(started, 1);
  }
  call(kRun, 0x82275B34, movie, {movie, 0});
  if (Load(G::screen1_data().address + 824) == 0) {
    call(kSetNodeColor, 0x82275B58, movie, {movie, 4, 6, 2});
  }
  if (Load(G::screen1_data().address + 828) == 0) {
    call(kSetNodeColor, 0x82275B7C, movie, {movie, 4, 7, 2});
  }
  return 1;
}

// sub_82275B88: screen 1's list page entry (movie 34): on its first pass
// Sub822755D8's set-up, named 7 to 16 finished, named 0 looped if not
// active, menu 2 reset (last item 1), row 0's node (Sub82274538), data +816
// set, named 112 and 7 + menu 2's item played, named 49 and 50 finished,
// menu 1's steps set (+24 1, +28 0, +32 1), node -1 shown when the list has
// more than one entry, text 4 the list entry's name (+8432, + 1862) and a
// fade in. Then the movie run; once it's done and no fade runs, the list's
// arrows (49, 50) looped when it has more than one entry. Returns whether
// it's done.
uint64_t Sub82275B88(uint32_t sp, uint64_t r13, uint32_t started) {
  const uint32_t frame = Frame(sp, 144);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 34);
  if (Load(started) == 0) {
    Sub822755D8(frame, r13);
    for (uint32_t i = 0; i < 10; ++i) {
      call(kFinishNamed, 0x82275BE0, 0, {movie, i + 7});
    }
    if (uint32_t(call(kIsNamedActive, 0x82275BF8, 0, {movie, 0})) == 0) {
      call(kPlayNamed, 0x82275C1C, 0, {movie, 0, 1, 0, 0, 0});
      call(kLoopLast, 0x82275C24, 0, {movie});
    }
    ResetMenu(G::screen1_menu2(), 1);
    Sub82274538(frame, r13, 0);
    Store(G::screen1_data().address + 816, 1);
    call(kPlayNamed, 0x82275C90, 0, {movie, 112, 0, 0, 0, 0});
    call(kPlayNamed, 0x82275CB4, 0, {movie, G::screen1_menu2().cursor() + 7, 0, 0, 0, 0});
    call(kLoopLast, 0x82275CBC, 0, {movie});
    call(kFinishNamed, 0x82275CC8, 0, {movie, 49});
    call(kFinishNamed, 0x82275CD4, 0, {movie, 50});
    const FrontEndMenu menu1 = G::screen1_menu1();
    menu1.set_up_down_locked(1);
    menu1.set_left_right_steps(0);
    menu1.set_shoulders_step(1);
    const uint32_t list = Load(G::screen1_data().address + 800);
    if (Load(list + 256) > 1) {
      call(kShowNode, 0x82275D0C, 0, {movie, 0xFFFFFFFFFFFFFFFFull, 0});
    } else {
      call(kHideNode, 0x82275D14, 0, {movie, 0xFFFFFFFFFFFFFFFFull, 0});
    }
    const uint32_t item = G::screen1_menu1().cursor();
    const uint32_t entry = Load(Load(G::screen1_data().address + 800) + item * 4);
    // UiMovie::SetText's varargs r7 to r10: unset here (0).
    call(kSetText, 0x82275D44, 0, {movie, 4, 0, Load(entry + 8432) + 1862, 0, 0});
    call(kScrollText, 0x82275D58, 0, {movie, 4, 0, 1});
    call(kSub8211C5F8, 0x82275D68, 0, {movie, 4, 0});
    call(kFadeIn, 0x82275D84, 0, {G::fades_passes(), 0, 0, 0, 0});
    Store(started, 1);
  }
  const uint32_t running = uint32_t(call(kRun, 0x82275D94, 0, {movie, 0}));
  const bool fading = (G::fade_count0() | G::fade_count1()) != 0;
  const uint32_t done = (running == 0 && !fading) ? 1u : 0u;
  if (done != 0 && Load(Load(G::screen1_data().address + 800) + 256) > 1) {
    call(kPlayNamed, 0x82275E00, done, {movie, 49, 1, 0, 0, 0});
    call(kLoopLast, 0x82275E08, done, {movie});
    call(kPlayNamed, 0x82275E24, done, {movie, 50, 1, 0, 0, 0});
    call(kLoopLast, 0x82275E2C, done, {movie});
  }
  return done;
}

// sub_82275E38: screen 1's list page step on menu 2 (movie 34): on its
// first pass named 17 and 18 and 7 + menu 2's previous item finished, 7 +
// its item looped, then the slide (Sub82274CC0, 40 from item 1 to 0, 0
// from 0 to 1) or the arrow (17 up, 18 down) by its move. Then the movie
// run. Returns 1.
uint64_t Sub82275E38(uint32_t sp, uint64_t r13, uint32_t started) {
  const uint32_t frame = Frame(sp, 144);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 34);
  if (Load(started) == 0) {
    const uint32_t cursor = G::screen1_menu2().cursor();
    const uint32_t previous = G::screen1_menu2().previous();
    call(kFinishNamed, 0x82275E8C, movie, {movie, 17});
    call(kFinishNamed, 0x82275E98, movie, {movie, 18});
    call(kFinishNamed, 0x82275EA4, movie, {movie, previous + 7});
    call(kPlayNamed, 0x82275EC0, movie, {movie, cursor + 7, 0, 0, 0, 0});
    call(kLoopLast, 0x82275EC8, movie, {movie});
    const int32_t moved = int32_t(G::screen1_menu2().moved());
    if (moved == -1) {
      if (previous == 0 && cursor == 1) {
        Sub82274CC0(frame, r13, 40);
      } else {
        call(kPlayNamed, 0x82275F38, movie, {movie, 17, 0, 0, 0, 0});
      }
    } else if (moved == 1) {
      if (cursor == 0 && previous == 1) {
        Sub82274CC0(frame, r13, 0);
      } else {
        call(kPlayNamed, 0x82275F38, movie, {movie, 18, 0, 0, 0, 0});
      }
    }
    Store(started, 1);
  }
  call(kRun, 0x82275F4C, movie, {movie, 0});
  return 1;
}

// sub_82275F58: screen 1's color page entry (movie 34): on its first pass
// named 113, text 4 (933 + menu 0's item), the nine color swatches' pairs
// (tables 0x82637B34 and 0x82637B58: the first finished, the second played
// and finished), menu 3's item moved to its previous and set to 0, the
// swatch row's node (Sub82274D30, item * 32), the item's first-table named
// looped and the stand's car class (Sub82274FF0, the item). Then the movie
// run. Returns whether the movie's done.
uint64_t Sub82275F58(uint32_t sp, uint64_t r13, uint32_t started) {
  constexpr uint32_t kSecond = 0x82637B58;  // nine named ids played
  constexpr uint32_t kFirst = kSecond - 36;  // nine named ids finished
  const uint32_t frame = Frame(sp, 128);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 34);
  if (Load(started) == 0) {
    call(kPlayNamed, 0x82275FAC, movie, {movie, 113, 0, 0, 0, 0});
    // UiMovie::SetText's varargs: r7 and r8 0 here, r9 and r10 unset (0).
    call(kSetText, 0x82275FCC, movie,
         {movie, 4, 0, G::screen1_menu0().cursor() + 933, 0, 0});
    call(kScrollText, 0x82275FE0, movie, {movie, 4, 0, 1});
    call(kSub8211C5F8, 0x82275FF0, movie, {movie, 4, 0});
    for (uint32_t offset = 0; offset < 36; offset += 4) {
      call(kFinishNamed, 0x8227600C, movie, {movie, Load(kFirst + offset)});
      call(kPlayNamed, 0x82276028, movie, {movie, Load(kSecond + offset), 0, 0, 0, 0});
      call(kFinishNamed, 0x82276034, movie, {movie, Load(kSecond + offset)});
    }
    const FrontEndMenu menu3 = G::screen1_menu3();
    menu3.set_previous(menu3.cursor());
    menu3.set_cursor(0);
    const uint32_t item = G::screen1_menu3().cursor();
    Sub82274D30(frame, r13, item << 5);
    call(kPlayNamed, 0x8227608C, movie, {movie, Load(kFirst + item * 4), 0, 0, 0, 0});
    call(kLoopLast, 0x82276094, movie, {movie});
    Sub82274FF0(frame, r13, item);
    Store(started, 1);
  }
  const uint32_t running = uint32_t(call(kRun, 0x822760B0, movie, {movie, 0}));
  return running == 0 ? 1u : 0u;
}

// The color page's nine swatches (Sub82275F58, Sub822760C0): each pair's
// first named finished, its second played and finished (tables 0x82637B34
// and 0x82637B58, nine words each).
constexpr uint32_t kSwatchPlayed = 0x82637B58;
constexpr uint32_t kSwatchShown = kSwatchPlayed - 36;

void ResetSwatches(const Caller& call, uint32_t movie, uint32_t lr_finish, uint32_t lr_play,
                   uint32_t lr_finish2) {
  for (uint32_t offset = 0; offset < 36; offset += 4) {
    call(kFinishNamed, lr_finish, movie, {movie, Load(kSwatchShown + offset)});
    call(kPlayNamed, lr_play, movie, {movie, Load(kSwatchPlayed + offset), 0, 0, 0, 0});
    call(kFinishNamed, lr_finish2, movie, {movie, Load(kSwatchPlayed + offset)});
  }
}

// sub_822760C0: screen 1's color page step on menu 3 (movie 34): on its
// first pass named 106 and 107 finished, the swatches reset, menu 3's item's
// swatch looped, then the swatch row's node moved (Sub82274D30: 0 when
// wrapping from the last color to the first, item * 32 from the first to
// the last) or the arrow played (106 up, 107 down) by its move, and the
// stand's car class set to the item (Sub82274FF0). Then the movie run.
// Returns 1.
uint64_t Sub822760C0(uint32_t sp, uint64_t r13, uint32_t started) {
  const uint32_t frame = Frame(sp, 160);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 34);
  if (Load(started) == 0) {
    const uint32_t last = Load(G::screen1_data().address + 820) - 1;
    const uint32_t cursor = G::screen1_menu3().cursor();
    const uint32_t previous = G::screen1_menu3().previous();
    call(kFinishNamed, 0x82276124, movie, {movie, 106});
    call(kFinishNamed, 0x82276130, movie, {movie, 107});
    ResetSwatches(call, movie, 0x8227614C, 0x82276168, 0x82276174);
    call(kPlayNamed, 0x822761A4, movie, {movie, Load(kSwatchShown + cursor * 4), 0, 0, 0, 0});
    call(kLoopLast, 0x822761AC, movie, {movie});
    if (last == previous && cursor == 0) {
      Sub82274D30(frame, r13, 0);
    } else if (last == cursor && previous == 0) {
      Sub82274D30(frame, r13, cursor << 5);
    } else {
      const int32_t moved = int32_t(G::screen1_menu3().moved());
      if (moved == -1) {
        call(kPlayNamed, 0x8227621C, movie, {movie, 106, 0, 0, 0, 0});
      } else if (moved == 1) {
        call(kPlayNamed, 0x8227621C, movie, {movie, 107, 0, 0, 0, 0});
      }
    }
    Sub82274FF0(frame, r13, G::screen1_menu3().cursor());
    Store(started, 1);
  }
  call(kRun, 0x8227623C, movie, {movie, 0});
  return 1;
}

// sub_82276248: Type12Screen1's (5,1) handler: the page handler for screen
// 1's page (a table of 11 in the frame: 0 Sub82272968, 3 Sub82272B80, 4
// Sub82272D70, 5 Sub822752F8, 6 Sub82273080, 7 Sub82272EE8, 8 Sub82272CE8,
// the rest 0x82106540) called by address with (r4, r3) when the page isn't
// -1; then, with the mode picked (data +804) 1, CheckSystemRequest
// (0x82293460). Returns the last call's r3 (r3 as it came when none ran).
uint64_t Sub82276248(uint32_t sp, uint64_t r13, uint64_t r3_in, uint64_t r4_in) {
  static constexpr uint32_t kHandlers[11] = {
      0x82272968, 0x82106540, 0x82106540, 0x82272B80, 0x82272D70, 0x822752F8,
      0x82273080, 0x82272EE8, 0x82272CE8, 0x82106540, 0x82106540};
  const uint32_t frame = Frame(sp, 176);
  const Caller call{frame, r13};
  const uint32_t page = G::screen1_pages().page();
  const uint32_t table = frame + 80;
  for (uint32_t i = 0; i < 11; ++i) {
    Store(table + i * 4, kHandlers[i]);
  }
  uint64_t r3 = r3_in;
  if (int32_t(page) != -1) {
    // r5 to r9 hold table entries in the original, r10 the table.
    r3 = call.Call(Load(table + page * 4), 0x8227630C, 0x82272B80,
                   {r4_in, r3_in, 0x822752F8, 0x82273080, 0x82272EE8, 0x82272CE8,
                    0x82106540, table})
             .r3;
  }
  if (int32_t(Load(G::screen1_data().address + 804)) == 1) {
    r3 = call(kSub82293460, 0x82276324, 0x82272B80, {r3});
  }
  return r3;
}

// sub_82276330: Type12Screen1's (5,0) handler: screen 1's step driver.
// Its movie (33, or 34 with data +816 set) found; with a step running, the
// step's function (a table of 18 in the frame, by step: Sub82275740,
// Sub82273C70, Sub822758D8, Sub82273D80, 0x825C8390, Sub82273E58,
// Sub82274048, Sub82274120, Sub82274378, Sub82274428, Sub82275B88,
// Sub822745B8, Sub82275E38, Sub822746D8, Sub82275F58, Sub822748E8,
// Sub822760C0, Sub82274AF8) called by address with the page object's
// started word; when it returns nonzero (or the step is below -1) the
// queued step runs next, or with none queued the next page with no step,
// and the started word is cleared. With no step the movie run unless on page 3. Then
// Sub822750A0 (the stand) with the last r3. Returns its r3.
uint64_t Sub82276330(uint32_t sp, uint64_t r13) {
  static constexpr uint32_t kSteps[18] = {
      0x82275740, 0x82273C70, 0x822758D8, 0x82273D80, 0x825C8390, 0x82273E58,
      0x82274048, 0x82274120, 0x82274378, 0x82274428, 0x82275B88, 0x822745B8,
      0x82275E38, 0x822746D8, 0x82275F58, 0x822748E8, 0x822760C0, 0x82274AF8};
  const uint32_t frame = Frame(sp, 272);
  const Caller call{frame, r13};
  Store(frame + 80, 33);
  Store(frame + 84, 34);
  const uint32_t id = Load(frame + 80 + Load(G::screen1_data().address + 816) * 4);
  uint64_t r3 = FindMovie(frame + 80, id);
  const uint32_t table = frame + 96;
  for (uint32_t i = 0; i < 18; ++i) {
    Store(table + i * 4, kSteps[i]);
  }
  const PageObject pages = G::screen1_pages();
  const int32_t step = int32_t(pages.step());
  if (step == -1) {
    if (pages.page() != 3) {
      r3 = call(kRun, 0x82276504, kGlobalsPage, {uint32_t(r3), 0});
    }
  } else {
    bool advance = true;
    if (step >= 0) {
      // r4 to r8 hold table entries in the original, r9 the table and r10
      // the step's offset.
      r3 = call(Load(table + uint32_t(step) * 4), 0x82276488, kGlobalsPage,
                {pages.step_started_address(), 0x822745B8, 0x82275E38, 0x822746D8,
                 0x82275F58, 0x822748E8, table, uint32_t(step) * 4});
      advance = uint32_t(r3) != 0;
    }
    if (advance) {
      const PageObject now = G::screen1_pages();
      const uint32_t queued = now.queued_step();
      if (queued == 0xFFFFFFFFu) {
        now.set_page(now.next_page());
        now.set_step(queued);
      } else {
        now.set_queued_step(0xFFFFFFFFu);
        now.set_unknown_20(0);
        now.set_step(queued);
      }
      now.set_step_started(0);
    }
  }
  return Sub822750A0(frame, r13, r3);
}

}  // namespace Type12Screen1

namespace Type12Dialog11 {

// sub_82276E50: Type12Dialog11's (5,37) handler: the machine's +9640 (its
// close asked) set.
void Sub82276E50(uint32_t machine) {
  schema::NetModeBlockAt86880(machine).set_unknown_9640(1);
}

// sub_82277018: Type12Dialog11's open handler ((8,17) and (9,17)): with the
// movie loaded, the dialog's pages shown at page 0 and the machine's state
// 4; else state 1.
void Sub82277018(uint32_t machine) {
  const NetMachine m(machine);
  if (m.loaded() != 0) {
    ShowPage(G::dialog11_pages(), 0);
    m.set_state(4);
  } else {
    m.set_state(1);
  }
}

// sub_82277078: Type12Dialog11's (5,31) handler: movie 41's named all
// finished. Returns UiMovie::FinishAll's r3.
uint64_t Sub82277078(uint32_t sp, uint64_t r13) {
  const uint32_t frame = Frame(sp, 96);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 41);
  return call(kFinishAll, 0x822770A4, 0, {movie});
}

// sub_82277178: dialog 11's input: its menu stepped; A (159) posts 39 (item
// 0) or 40 to the dispatcher, B (158) 40, each with a menu sound and the
// close asked (+9640); X (160) shows the gamer card of the row at
// 0x82816140 (HostXuid, 0x8225FCB8) for player 1's controller. With the
// close asked, sound 5 and the pages to step 2, then page 1; a menu move,
// sound 4 and step 1, then page 0. Returns the last call's r3.
uint64_t Sub82277178(uint32_t sp, uint64_t r13, uint32_t machine, uint32_t dispatcher) {
  constexpr uint32_t kRow = 0x82816140;  // the dialog's leaderboard row (probably)
  constexpr uint32_t kHostXuid = 0x8225FCB8;  // Type12Screen1::HostXuid (screens_1)
  const uint32_t frame = Frame(sp, 128);
  const Caller call{frame, r13};
  const NetMachine m(machine);
  call(kMenuStep, 0x82277198, dispatcher, {G::dialog11_menu().address});
  uint64_t r3 = call(kMenuPressed, 0x822771A4, dispatcher, {G::dialog11_menu().address, 159});
  if (uint32_t(r3) != 0) {
    r3 = call(kMenuSoundPlay, 0x822771B8, dispatcher, {0});
    const uint32_t id = G::dialog11_menu().cursor() == 0 ? 39u : 40u;
    PostRing(dispatcher, id);
    m.set_unknown_9640(1);
  } else {
    r3 = call(kMenuPressed, 0x82277220, dispatcher, {G::dialog11_menu().address, 158});
    if (uint32_t(r3) != 0) {
      r3 = call(kMenuSoundPlay, 0x82277230, dispatcher, {2});
      PostRing(dispatcher, 40);
      m.set_unknown_9640(1);
    } else {
      r3 = call(kMenuPressed, 0x82277290, dispatcher, {G::dialog11_menu().address, 160});
      if (uint32_t(r3) != 0) {
        const uint64_t xuid = call(kHostXuid, 0x822772A4, dispatcher, {Load(kRow)});
        // XShowGamerCardUI's wrapper as the original calls it; its r6 to
        // r10 are the caller's leftovers there, unread by the import (0, as
        // screens_2 passes them).
        r3 = game::XShowGamerCardUI(frame, r13, G::player_controller(), xuid, 0, 0, 0, 0, 0,
                                    0x822772B4)
                 .r3;
      }
    }
  }
  if (m.unknown_9640() == 1) {
    r3 = call(kMenuSoundPlay, 0x822772D0, kGlobalsPage, {5});
    StepTo(G::dialog11_pages(), 2, 1);
  }
  if (G::dialog11_menu().moved() != 0) {
    r3 = call(kMenuSoundPlay, 0x82277310, kGlobalsPage, {4});
    StepTo(G::dialog11_pages(), 1, 0);
  }
  return r3;
}

// sub_82277340: posts 31 and 38 to the dispatcher's ring. Returns the first
// post's slot number before the wrap (ring start + count - 1).
uint64_t Sub82277340(uint32_t dispatcher) {
  const schema::NetModeDispatcher d(dispatcher);
  const uint64_t slot = uint64_t(d.ring_start()) + uint64_t(d.ring_count());
  PostRing(dispatcher, 31);
  PostRing(dispatcher, 38);
  return slot;
}

// sub_822773E8: dialog 11's page 0 step (movie 41): on its first pass the
// row's texts (the labels 36, 23, 26 and 317 to 319; group 8's nodes 10 to
// 12 colored 1, or 2 with 0x82816110 set), the row's name (0x8225FB88 into
// the frame, copied, SetCharText 8/3), the car's logo (0x8225FD18,
// Leaderboard::CarLogo), the numbers (0x8225FE30 capped at 9,999,999, its
// quotient by 0x8225FF00, 0x8225FE98 and 0x8225FF00 each capped at 9,999),
// nodes 7 to 9 of group 8 shown (hidden with 0x82816110 set), text 30 from
// a table of seven by 0x8225FD78, text 31 the rank (0x822601B0 of
// 0x8225FDD0, + 1), text 32 whether 0x8225FF68 is nonzero, and named 0
// played. Then the movie run. Returns whether it's done.
uint64_t Sub822773E8(uint32_t sp, uint64_t r13, uint32_t started) {
  constexpr uint32_t kRow = 0x82816140;   // the dialog's leaderboard row (probably)
  constexpr uint32_t kFlag = 0x82816110;  // set: the numbers' nodes hidden (probably no entry)
  const uint32_t frame = Frame(sp, 224);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 41);
  if (Load(started) == 0) {
    const uint32_t row = Load(kRow);
    // UiMovie::SetText's varargs r7 to r10 unset until the numbers (0).
    call(kSetText, 0x8227743C, movie, {movie, 0xFFFFFFFFFFFFFFFFull, 2, 36, 0, 0});
    call(kSetText, 0x82277450, movie, {movie, 0xFFFFFFFFFFFFFFFFull, 23, 2, 0, 0});
    call(kSetText, 0x82277464, movie, {movie, 0xFFFFFFFFFFFFFFFFull, 26, 3, 0, 0});
    call(kSetText, 0x82277478, movie, {movie, 8, 10, 317, 0, 0});
    call(kSetText, 0x8227748C, movie, {movie, 8, 11, 318, 0, 0});
    call(kSetText, 0x822774A0, movie, {movie, 8, 12, 319, 0, 0});
    if (Load(kFlag) == 0) {
      call(kSetNodeColor, 0x822774C4, movie, {movie, 8, 10, 1});
      call(kSetNodeColor, 0x822774D8, movie, {movie, 8, 11, 1});
      call(kSetNodeColor, 0x82277510, movie, {movie, 8, 12, 1});
    } else {
      call(kSetNodeColor, 0x822774E8, movie, {movie, 8, 10, 2});
      call(kSetNodeColor, 0x822774FC, movie, {movie, 8, 11, 2});
      call(kSetNodeColor, 0x82277510, movie, {movie, 8, 12, 2});
    }
    call(0x8225FB88, 0x8227751C, movie, {frame + 112, row});
    call(kMemcpy, 0x8227752C, movie, {frame + 96, frame + 112, 16});
    call(kSetCharText, 0x82277540, movie, {movie, 8, 3, frame + 96});
    const uint64_t car = call(0x8225FD18, 0x82277548, movie, {row});
    const uint64_t logo = call(kLeaderboardCarLogo, 0x8227754C, movie, {car});
    call(kSetNodeTexture, 0x82277560, movie, {movie, 7, 0, logo});
    const uint32_t total = uint32_t(call(0x8225FE30, 0x82277568, movie, {row}));
    const uint32_t count = uint32_t(call(0x8225FF00, 0x82277574, movie, {row}));
    const uint32_t capped_total = total > 9999999u ? 9999999u : total;
    const uint32_t average = count != 0 ? total / count : 0u;
    uint32_t best;
    if (int32_t(uint32_t(call(0x8225FE98, 0x822775B0, movie, {row}))) > 9999) {
      best = 9999;
    } else {
      best = uint32_t(call(0x8225FE98, 0x822775C8, movie, {row}));
    }
    const uint32_t capped_count = count > 9999u ? 9999u : count;
    call(kSetText, 0x822775F4, movie, {movie, 8, 7, 8, capped_total, 0});
    call(kSetText, 0x8227760C, movie, {movie, 8, 8, 8, average, 0});
    call(kSetText, 0x82277628, movie, {movie, 8, 9, 325, best, capped_count});
    if (Load(kFlag) == 0) {
      call(kShowNode, 0x82277644, movie, {movie, 8, 7});
      call(kShowNode, 0x82277654, movie, {movie, 8, 8});
      call(kShowNode, 0x82277664, movie, {movie, 8, 9});
    } else {
      call(kHideNode, 0x8227766C, movie, {movie, 8, 7});
      call(kHideNode, 0x8227767C, movie, {movie, 8, 8});
      call(kHideNode, 0x8227768C, movie, {movie, 8, 9});
    }
    static constexpr uint32_t kTexts[7] = {395, 396, 397, 398, 401, 402, 420};
    for (uint32_t i = 0; i < 7; ++i) {
      Store(frame + 112 + i * 4, kTexts[i]);
    }
    const uint32_t kind = uint32_t(call(0x8225FD78, 0x822776CC, movie, {row}));
    // The varargs r7 and r8 are left over from the call before (as the
    // original leaves them).
    call(kSetText, 0x822776EC, movie,
         {movie, 0xFFFFFFFFFFFFFFFFull, 30, Load(frame + 112 + kind * 4), best, capped_count});
    const uint64_t rank_of = call(0x8225FDD0, 0x822776F4, movie, {row});
    const uint64_t rank = call(0x822601B0, 0x822776F8, movie, {rank_of});
    call(kSetText, 0x82277714, movie,
         {movie, 0xFFFFFFFFFFFFFFFFull, 31, 8, rank + 1, capped_count});
    const uint32_t flag = uint32_t(call(0x8225FF68, 0x8227771C, movie, {row}));
    call(kSetText, 0x82277740, movie,
         {movie, 0xFFFFFFFFFFFFFFFFull, 32, flag != 0 ? 1u : 0u, rank + 1,
          capped_count});
    call(kPlayNamed, 0x8227775C, movie, {movie, 0, 0, 0, 0, 0});
    Store(started, 1);
  }
  const uint32_t running = uint32_t(call(kRun, 0x82277770, movie, {movie, 0}));
  return running == 0 ? 1u : 0u;
}

// sub_82277780: dialog 11's page 1 step on its menu (movie 41): on its
// first pass named 2 and 3 finished, 2 + the menu's item played and looped.
// Then the movie run. Returns 1.
uint64_t Sub82277780(uint32_t sp, uint64_t r13, uint32_t started) {
  const uint32_t frame = Frame(sp, 128);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 41);
  if (Load(started) == 0) {
    call(kFinishNamed, 0x822777C4, movie, {movie, 2});
    call(kFinishNamed, 0x822777D0, movie, {movie, 3});
    call(kPlayNamed, 0x822777F8, movie, {movie, G::dialog11_menu().cursor() + 2, 0, 0, 0, 0});
    call(kLoopNamed, 0x8227780C, movie, {movie, G::dialog11_menu().cursor() + 2});
    Store(started, 1);
  }
  call(kRun, 0x82277820, movie, {movie, 0});
  return 1;
}

// sub_82277830: dialog 11's closing step (movie 41): on its first pass
// named 1 played. Then the movie run. Returns whether it's done.
uint64_t Sub82277830(uint32_t sp, uint64_t r13, uint32_t started) {
  const uint32_t frame = Frame(sp, 112);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 41);
  if (Load(started) == 0) {
    call(kPlayNamed, 0x8227788C, started, {movie, 1, 0, 0, 0, 0});
    Store(started, 1);
  }
  const uint32_t running = uint32_t(call(kRun, 0x822778A0, started, {movie, 0}));
  return running == 0 ? 1u : 0u;
}

// sub_822778C0: whether dialog 11 has closed: its close asked (+9640) and
// movie 41's named 1 no longer active.
uint64_t Sub822778C0(uint32_t sp, uint64_t r13, uint32_t machine) {
  const uint32_t frame = Frame(sp, 112);
  const Caller call{frame, r13};
  const uint32_t movie = FindMovie(frame + 80, 41);
  if (schema::NetModeBlockAt86880(machine).unknown_9640_bits() == 0) {
    return 0;
  }
  return uint32_t(call(kIsNamedActive, 0x82277904, machine, {movie, 1})) == 0 ? 1u : 0u;
}

}  // namespace Type12Dialog11

}  // namespace network_mode

// --- The entries ---

namespace s1 = network_mode::Type12Screen1;

ITC_NATIVE_ENTRY_ALWAYS(82271C78) { s1::Sub82271C78(); }
ITC_NATIVE_ENTRY_ALWAYS(82271CB0) { s1::Sub82271CB0(); }
ITC_NATIVE_ENTRY_ALWAYS(82271D50) { s1::Sub82271D50(ctx.r3.u32, ctx.r4.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82271E58) {
  ctx.r3.u64 = s1::Sub82271E58(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82272460) { s1::Sub82272460(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82272490) { s1::Sub82272490(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(822724C0) {
  ctx.r3.u64 = s1::Sub822724C0(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82272520) { ctx.r3.u64 = s1::Sub82272520(ctx.r1.u32, ctx.r13.u64); }
ITC_NATIVE_ENTRY_ALWAYS(82272620) {
  ctx.r3.u64 = s1::Sub82272620(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(822726C8) {
  ctx.r3.u64 = s1::Sub822726C8(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32, ctx.r3.u64);
}
ITC_NATIVE_ENTRY_ALWAYS(82272968) { ctx.r3.u64 = s1::Sub82272968(ctx.r1.u32, ctx.r13.u64); }
ITC_NATIVE_ENTRY_ALWAYS(82272B80) {
  ctx.r3.u64 = s1::Sub82272B80(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82272CE8) { s1::Sub82272CE8(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82272D70) { ctx.r3.u64 = s1::Sub82272D70(ctx.r1.u32, ctx.r13.u64); }
ITC_NATIVE_ENTRY_ALWAYS(82272EE8) {
  ctx.r3.u64 = s1::Sub82272EE8(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82273080) { ctx.r3.u64 = s1::Sub82273080(ctx.r1.u32, ctx.r13.u64); }
ITC_NATIVE_ENTRY_ALWAYS(82273128) { ctx.r3.u64 = s1::Sub82273128(ctx.r1.u32, ctx.r13.u64); }
ITC_NATIVE_ENTRY_ALWAYS(82273418) { ctx.r3.u64 = s1::Sub82273418(ctx.r1.u32, ctx.r13.u64); }
ITC_NATIVE_ENTRY_ALWAYS(822735A8) { ctx.r3.u64 = s1::Sub822735A8(ctx.r1.u32, ctx.r13.u64); }
ITC_NATIVE_ENTRY_ALWAYS(822738A0) { ctx.r3.u64 = s1::Sub822738A0(ctx.r1.u32, ctx.r13.u64); }
ITC_NATIVE_ENTRY_ALWAYS(82273AC0) { ctx.r3.u64 = s1::Sub82273AC0(ctx.r1.u32, ctx.r13.u64); }
ITC_NATIVE_ENTRY_ALWAYS(82273BF0) {
  ctx.r3.u64 = s1::Sub82273BF0(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82273C70) {
  ctx.r3.u64 = s1::Sub82273C70(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82273D80) {
  ctx.r3.u64 = s1::Sub82273D80(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82273E58) {
  ctx.r3.u64 = s1::Sub82273E58(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82274048) {
  ctx.r3.u64 = s1::Sub82274048(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82274120) {
  ctx.r3.u64 = s1::Sub82274120(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82274378) {
  ctx.r3.u64 = s1::Sub82274378(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82274428) {
  ctx.r3.u64 = s1::Sub82274428(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82274538) {
  ctx.r3.u64 = s1::Sub82274538(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(822745B8) {
  ctx.r3.u64 = s1::Sub822745B8(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(822746D8) {
  ctx.r3.u64 = s1::Sub822746D8(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(822748E8) {
  ctx.r3.u64 = s1::Sub822748E8(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82274AF8) {
  ctx.r3.u64 = s1::Sub82274AF8(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(822749E0) { ctx.r3.u64 = s1::Sub822749E0(ctx.r1.u32, ctx.r13.u64); }
ITC_NATIVE_ENTRY_ALWAYS(82274A78) { ctx.r3.u64 = s1::Sub82274A78(ctx.r1.u32, ctx.r13.u64); }
ITC_NATIVE_ENTRY_ALWAYS(82274B60) { ctx.r3.u64 = s1::Sub82274B60(ctx.r1.u32, ctx.r13.u64); }
ITC_NATIVE_ENTRY_ALWAYS(82274C50) {
  ctx.r3.u64 = s1::Sub82274C50(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82274CC0) {
  ctx.r3.u64 = s1::Sub82274CC0(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82274D30) {
  ctx.r3.u64 = s1::Sub82274D30(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82274DA8) { ctx.r3.u64 = s1::Sub82274DA8(ctx.r1.u32, ctx.r13.u64); }
ITC_NATIVE_ENTRY_ALWAYS(82274FF0) {
  ctx.r3.u64 = s1::Sub82274FF0(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(822750A0) {
  ctx.r3.u64 = s1::Sub822750A0(ctx.r1.u32, ctx.r13.u64, ctx.r3.u64);
}
ITC_NATIVE_ENTRY_ALWAYS(82275278) { ctx.r3.u64 = s1::Sub82275278(ctx.r1.u32, ctx.r13.u64); }
ITC_NATIVE_ENTRY_ALWAYS(822752F8) {
  ctx.r3.u64 = s1::Sub822752F8(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(822755D8) { ctx.r3.u64 = s1::Sub822755D8(ctx.r1.u32, ctx.r13.u64); }
ITC_NATIVE_ENTRY_ALWAYS(82275740) {
  ctx.r3.u64 = s1::Sub82275740(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}

ITC_NATIVE_ENTRY_ALWAYS(822758D8) {
  ctx.r3.u64 = s1::Sub822758D8(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82275B88) {
  ctx.r3.u64 = s1::Sub82275B88(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82275E38) {
  ctx.r3.u64 = s1::Sub82275E38(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82275F58) {
  ctx.r3.u64 = s1::Sub82275F58(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(822760C0) {
  ctx.r3.u64 = s1::Sub822760C0(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82276248) {
  ctx.r3.u64 = s1::Sub82276248(ctx.r1.u32, ctx.r13.u64, ctx.r3.u64, ctx.r4.u64);
}
ITC_NATIVE_ENTRY_ALWAYS(82276330) { ctx.r3.u64 = s1::Sub82276330(ctx.r1.u32, ctx.r13.u64); }

namespace d11 = network_mode::Type12Dialog11;

ITC_NATIVE_ENTRY_ALWAYS(82276E50) { d11::Sub82276E50(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82277018) { d11::Sub82277018(ctx.r3.u32); }
ITC_NATIVE_ENTRY_ALWAYS(82277078) { ctx.r3.u64 = d11::Sub82277078(ctx.r1.u32, ctx.r13.u64); }
ITC_NATIVE_ENTRY_ALWAYS(82277178) {
  ctx.r3.u64 = d11::Sub82277178(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82277340) { ctx.r3.u64 = d11::Sub82277340(ctx.r4.u32); }
ITC_NATIVE_ENTRY_ALWAYS(822773E8) {
  ctx.r3.u64 = d11::Sub822773E8(ctx.r1.u32, ctx.r13.u64, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82277780) {
  ctx.r3.u64 = d11::Sub82277780(ctx.r1.u32, ctx.r13.u64, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(82277830) {
  ctx.r3.u64 = d11::Sub82277830(ctx.r1.u32, ctx.r13.u64, ctx.r4.u32);
}
ITC_NATIVE_ENTRY_ALWAYS(822778C0) {
  ctx.r3.u64 = d11::Sub822778C0(ctx.r1.u32, ctx.r13.u64, ctx.r3.u32);
}
