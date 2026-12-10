// The confirm dialog's save pages and the replay save functions they call
// (docs/functions/race-screens.md, save-interface.md): see
// race_dialog_pages.h. Never seen in play: ported so RaceDialog::Update's
// dispatch by address finds them (docs/known-issues.md, "Calls by address
// with no dispatch entry").

#include "race_screens/race_dialog_pages.h"

#include "base/log.h"
#include "c_runtime/format.h"
#include "guest.h"
#include "save_interface/save_layer.h"
#include "schema/menu_helpers.h"
#include "schema/race_screens.h"
#include "schema/save_interface.h"
#include "strings_and_font/strings_and_font.h"

#include <cstring>

namespace race_screens {

namespace {

constexpr uint64_t kNone = ~uint64_t(0);

using G = schema::RaceScreensGlobals;
using SaveGlobals = schema::SaveInterfaceGlobals;

// The save layer's wrappers by player (save-interface.md), through their
// entries: SaveSlots::State, Device and Pending, the two never seen in play
// (lifted: SaveInterface::Word992 and Request980 on the player's slot),
// Replays::BuildList and SaveSlots::OfController.
constexpr uint32_t kSlotState = 0x8228F9E8;
constexpr uint32_t kSlotDevice = 0x8228FA90;
constexpr uint32_t kSlotPending = 0x8228FAC8;
constexpr uint32_t kWord992 = 0x8228FA20;
constexpr uint32_t kRequest980 = 0x8228FA58;
constexpr uint32_t kBuildList = 0x82290378;
constexpr uint32_t kOfController = 0x8228F780;
// The save interface by slot: SlotState, Pending, FreeBytes and Save, and
// XContentCalculateSize.
constexpr uint32_t kInterfaceSlotState = 0x820A0018;
constexpr uint32_t kInterfacePending = 0x820A0378;
constexpr uint32_t kInterfaceFreeBytes = 0x820A0320;
constexpr uint32_t kInterfaceSave = 0x820A0490;
constexpr uint32_t kContentSize = 0x82295C18;
// sprintf and swprintf through their entries where their plain C++ declines.
constexpr uint32_t kSprintf = 0x825A93D0;
constexpr uint32_t kSwprintf = 0x8210A490;

// Replays::Save's strings: the file name's format
// ("rep_%d_%d_%d_%d_%d_%d_%d_%d_%d_%d_%d_%d"), the display name's
// (L"%ls %02d  %ls  %d/%d/%d %2d:%02d") and title (L"REPLAY DATA"), and
// the modes' names (QUEST, TIME ATTACK, ...).
constexpr uint32_t kFileFormat = 0x82011F84;
constexpr uint32_t kNameFormat = 0x82011F28;
constexpr uint32_t kNameTitle = 0x82011F6C;
constexpr uint32_t kModeNames = 0x826380F8;
// A replay's save size as Replays::CheckRoom and Save pass it (lis 19, ori
// 0xC8F0: 1,296,624 bytes; save_layer.h's kReplayBytes, 0x12C8F0, isn't the
// originals' value).
constexpr uint32_t kReplaySaveBytes = 0x13C8F0;

uint32_t Frame(uint32_t sp, uint32_t bytes) {
  guest::StoreU32(sp - bytes, sp);
  return sp - bytes;
}

// A lis/addi constant as the register holds it (sign-extended).
uint64_t Constant(uint32_t address) { return uint64_t(int64_t(int32_t(address))); }

uint64_t Go(const Calls& calls, uint32_t frame, uint32_t lr, uint64_t page,
            uint64_t transition, uint64_t queued) {
  return calls.Call(kPagesGo, frame, lr, G::dialog_pages().address, page, transition, queued);
}

// The dialog's message (+12) and the next open style (+20), each through
// [0x826D84FC] again as the originals store them.
void SetMessage(uint32_t message, uint32_t next_open_style) {
  G::dialog_data().set_message(message);
  G::dialog_data().set_next_open_style(next_open_style);
}

// +24 counted, then read back through [0x826D84FC] again.
int32_t CountTick() {
  {
    const schema::RaceDialogData data = G::dialog_data();
    data.set_unknown_24(data.unknown_24() + 1);
  }
  return int32_t(G::dialog_data().unknown_24());
}

// A wrapper by player on player 0 through its entry: its r3 as a word.
uint32_t OnPlayer0(const Calls& calls, uint32_t function, uint32_t frame, uint32_t lr) {
  return uint32_t(calls.Call(function, frame, lr, 0));
}

// r5 to r10 spilled into the caller's parameter area (+32, 8-byte slots) as
// sprintf's and swprintf's prologues spill them.
void Spill(uint32_t frame, const uint64_t (&regs)[8]) {
  for (uint32_t i = 0; i < 6; i++) {
    guest::StoreU32(frame + 32 + 8 * i, uint32_t(regs[2 + i] >> 32));
    guest::StoreU32(frame + 36 + 8 * i, uint32_t(regs[2 + i]));
  }
}

}  // namespace

uint64_t RaceDialogNotice(uint32_t sp, const Calls& calls) {
  ITC_NATIVE_RUNNING("sub_82217E20 RaceDialog::Notice");
  const uint32_t frame = Frame(sp, 96);
  // The device asked for: page 3, SaveSlots::RequestDevice(0).
  auto request_device = [&]() {
    Go(calls, frame, 0x82217F30, 3, kNone, kNone);
    calls.Call(kRequestDevice, frame, 0x82217F38, 0);
  };
  if (CountTick() >= 45 && int32_t(G::dialog_data().message()) == 3) {
    request_device();
    return 0;
  }
  if (int32_t(uint32_t(calls.Call(kListAccepted, frame, 0x82217E6C,
                                  G::dialog_list().address))) == 0) {
    return 0;
  }
  calls.Call(kMenuSoundPlay, frame, 0x82217E7C, 0);
  switch (int32_t(G::dialog_data().message())) {
    case 2:
    case 10:
    case 12:
      Go(calls, frame, 0x82217ECC, 5, 1, kNone);
      break;
    case 3:
      request_device();
      break;
    case 7:
    case 11:
      Go(calls, frame, 0x82217EFC, 1, 1, 0);
      SetMessage(6, 1);
      break;
    default:
      break;
  }
  return 0;
}

uint64_t RaceDialogWaitDevice(uint32_t sp, const Calls& calls) {
  ITC_NATIVE_RUNNING("sub_82218168 RaceDialog::WaitDevice");
  const uint32_t frame = Frame(sp, 96);
  const int32_t state = int32_t(OnPlayer0(calls, kSlotState, frame, 0x82218180));
  // Back to the question: page 1, the message 4, +20 1.
  auto ask_device = [&]() {
    Go(calls, frame, 0x82218334, 1, 1, 0);
    SetMessage(4, 1);
  };
  // A note: page 0 with `message` (+20 0), then sub_8228FA58(0).
  auto note_and_request = [&](uint32_t lr, uint32_t message) {
    Go(calls, frame, lr, 0, 1, 0);
    SetMessage(message, 0);
    OnPlayer0(calls, kRequest980, frame, 0x82218278);
  };
  // Saved: page 0 with the message 10.
  auto saved = [&]() {
    Go(calls, frame, 0x822182D4, 0, 1, 0);
    SetMessage(10, 0);
  };
  const int32_t message = int32_t(G::dialog_data().message());
  if (message == 0) {
    // The replays' list made again, then the answer page.
    if (CountTick() < 90) {
      return 0;
    }
    if (state == 1) {
      ask_device();
      return 0;
    }
    if (state != 3 || OnPlayer0(calls, kSlotPending, frame, 0x82218360) != 0) {
      return 0;
    }
    const int32_t built = int32_t(uint32_t(calls.Call(kBuildList, frame, 0x82218370, 1)));
    if (built == 3) {
      note_and_request(0x82218258, 11);
    } else if (built == 7) {
      Go(calls, frame, 0x82218398, 5, 1, kNone);
      G::dialog_data().set_yes(1);
    }
    return 0;
  }
  if (message != 9) {
    return 0;
  }
  // The replay's save.
  if (CountTick() < 90) {
    return 0;
  }
  if (state == 1) {
    ask_device();
    return 0;
  }
  if (int32_t(G::dialog_data().slot()) == 0) {
    if (state == 2) {
      const uint32_t word = OnPlayer0(calls, kWord992, frame, 0x822181DC);
      if (word == 2) {
        note_and_request(0x82218258, 11);
      } else if (word == 3) {
        note_and_request(0x82218204, 7);
      } else {
        OnPlayer0(calls, kRequest980, frame, 0x82218278);
      }
      return 0;
    }
    if (state != 3 || OnPlayer0(calls, kSlotPending, frame, 0x8221821C) != 0) {
      return 0;
    }
    saved();
    return 0;
  }
  if (state == 2) {
    if (OnPlayer0(calls, kWord992, frame, 0x82218238) == 5) {
      note_and_request(0x82218258, 11);
    } else {
      OnPlayer0(calls, kRequest980, frame, 0x82218278);
    }
    return 0;
  }
  if (state != 3 || OnPlayer0(calls, kSlotPending, frame, 0x822182A0) != 0) {
    return 0;
  }
  const uint32_t started = G::dialog_data().unknown_8();
  if (started == 0) {
    G::dialog_data().set_unknown_8(1);
    ReplaysSaveAs(G::dialog_data().slot(), frame, calls);
  } else if (started == 1) {
    saved();
  }
  return 0;
}

uint64_t RaceDialogWaitSlot(uint32_t sp, const Calls& calls) {
  ITC_NATIVE_RUNNING("sub_822183A8 RaceDialog::WaitSlot");
  const uint32_t frame = Frame(sp, 112);
  const int32_t state = int32_t(OnPlayer0(calls, kSlotState, frame, 0x822183C4));
  if (state == 4) {
    return 0;
  }
  if (OnPlayer0(calls, kSlotDevice, frame, 0x822183D8) == 0) {
    Go(calls, frame, 0x82218440, 1, 1, 0);
    SetMessage(8, 1);
    return 0;
  }
  if (state == 1) {
    return 0;
  }
  G::dialog_data().set_unknown_24(0);
  Go(calls, frame, 0x82218410, 2, 1, 0);
  SetMessage(0, 2);
  return 0;
}

uint64_t RaceDialogCheckRoom(uint32_t sp, const Calls& calls) {
  ITC_NATIVE_RUNNING("sub_82218478 RaceDialog::CheckRoom");
  const uint32_t frame = Frame(sp, 96);
  if (int32_t(OnPlayer0(calls, kSlotState, frame, 0x82218490)) == 1) {
    Go(calls, frame, 0x822184B0, 1, 1, 0);
    SetMessage(4, 1);
    return 0;
  }
  const int32_t room = int32_t(ReplaysCheckRoom(0, frame, calls));
  if (room == 0) {
    G::dialog_data().set_unknown_24(0);
    Go(calls, frame, 0x8221857C, 2, 1, 0);
    SetMessage(9, 2);
    ReplaysSaveNew(frame, calls);
  } else if (room == 2) {
    Go(calls, frame, 0x82218534, 0, 1, 0);
    SetMessage(7, 0);
  } else if (room == 3) {
    Go(calls, frame, 0x822184F4, 0, 1, 0);
    SetMessage(11, 0);
    OnPlayer0(calls, kRequest980, frame, 0x82218518);
  }
  return 0;
}

uint32_t ReplaysCheckRoom(uint32_t player, uint32_t sp, const Calls& calls) {
  ITC_NATIVE_RUNNING("sub_82290040 Replays::CheckRoom");
  const uint32_t frame = Frame(sp, 96);
  const uint64_t slot =
      calls.Call(kOfController, frame, 0x82290064, save_interface::ControllerOf(player));
  const int32_t state = int32_t(uint32_t(calls.Call(kInterfaceSlotState, frame, 0x8229006C, slot)));
  if (state == 2) {
    return 3;
  }
  if (state != 3 ||
      uint32_t(calls.Call(kInterfacePending, frame, 0x8229008C, slot)) != 0) {
    return 4;
  }
  const uint32_t free = uint32_t(calls.Call(kInterfaceFreeBytes, frame, 0x8229009C, slot));
  const uint32_t size =
      uint32_t(calls.Call(kContentSize, frame, 0x822900B0, kReplaySaveBytes, 0));
  return free >= size ? 0 : 2;
}

uint64_t ReplaysSave(uint32_t record, uint32_t data, uint32_t sp, const Calls& calls) {
  ITC_NATIVE_RUNNING("sub_8228FE40 Replays::Save");
  const uint32_t frame = Frame(sp, 480);
  const uint32_t file = frame + 128;  // 42 bytes
  const uint32_t name = frame + 176;  // 256 bytes
  for (uint32_t i = 0; i < 10; i++) {
    guest::StoreU32(file + 4 * i, 0);
  }
  guest::StoreU16(file + 40, 0);
  // memset(name, 0, 256): the same bytes.
  guest::ForEachHostPart(name, 256,
                         [](uint8_t* host, uint32_t, uint32_t n) { std::memset(host, 0, n); });
  const schema::SaveReplayRecord r(record);
  uint32_t time = r.time();
  if ((time & 0x7FFF0000) > 0x3B0000) {
    time = 0x3BEFE7 | (time & 0x80000000);  // 59:59.999
  }
  // sprintf(file, format, the number, the date and time, the mode, +24,
  // +32, the time's minutes, seconds and thousandths): the last six in the
  // parameter area (+84 to +124, words) as the original stores them.
  guest::StoreU32(frame + 100, r.result());
  guest::StoreU32(frame + 92, r.course());
  guest::StoreU32(frame + 108, (time >> 16) & 0x7FFF);
  guest::StoreU32(frame + 124, time & 0x3FF);
  guest::StoreU32(frame + 116, (time >> 10) & 0x3F);
  guest::StoreU32(frame + 84, r.mode());
  {
    const uint64_t regs[8] = {file,     Constant(kFileFormat), r.number(), r.year(),
                              r.month(), r.day(),              r.hour(),   r.minute()};
    Spill(frame, regs);
    int32_t count = 0;
    if (!c_runtime::Sprintf(file, kFileFormat, frame + 32, frame - 144 - 1328, &count)) {
      calls.CallArgs(kSprintf, frame, 0x8228FEFC, regs);
    }
  }
  // swprintf(name, format, L"REPLAY DATA", the number, the mode's name, the
  // date and time): the hour and minute at +84 and +92.
  {
    const uint32_t mode_name = guest::LoadU32(kModeNames + (r.mode() << 2));
    guest::StoreU32(frame + 92, r.minute());
    guest::StoreU32(frame + 84, r.hour());
    const uint64_t regs[8] = {name,      Constant(kNameFormat), Constant(kNameTitle), r.number(),
                              mode_name, r.year(),              r.month(),            r.day()};
    Spill(frame, regs);
    int32_t count = 0;
    if (!strings_and_font::Swprintf(name, kNameFormat, frame + 32, frame - 96 - 144 - 2336,
                                    &count)) {
      calls.CallArgs(kSwprintf, frame, 0x8228FF48, regs);
    }
  }
  // SaveInterface::Save on player 0's slot: the names, "TXR360:\TXR_DATA_1",
  // the data and 1,296,624 bytes, no thumbnail.
  const uint64_t slot =
      calls.Call(kOfController, frame, 0x8228FF54, save_interface::ControllerOf(0));
  const uint64_t args[8] = {slot,
                            name,
                            file,
                            Constant(save_interface::kGameDataPath),
                            data,
                            kReplaySaveBytes,
                            0,
                            0};
  return calls.CallArgs(kInterfaceSave, frame, 0x8228FF7C, args);
}

uint64_t ReplaysSaveNew(uint32_t sp, const Calls& calls) {
  ITC_NATIVE_RUNNING("sub_82290530 Replays::SaveNew");
  const schema::SaveBuffers header = SaveGlobals::save_buffers();
  const int32_t end = int32_t(header.count()) + 1;
  // The first number from 1 the sorted records (from index 1) don't hold
  // at their index, else the count + 1.
  int32_t number = end;
  if (end > 1) {
    const uint32_t records = header.records().address;
    for (int32_t i = 1; i < end; i++) {
      if (int32_t(schema::SaveReplayRecord(records + 36 * uint32_t(i)).number()) != i) {
        number = i;
        break;
      }
    }
  }
  header.replay_record().set_number(uint32_t(number));
  const schema::SaveBuffers now = SaveGlobals::save_buffers();
  return ReplaysSave(now.replay_record().address, now.replay(), sp, calls);
}

uint64_t ReplaysSaveAs(uint32_t number, uint32_t sp, const Calls& calls) {
  ITC_NATIVE_RUNNING("sub_822905A0 Replays::SaveAs");
  SaveGlobals::save_buffers().replay_record().set_number(number);
  const schema::SaveBuffers now = SaveGlobals::save_buffers();
  return ReplaysSave(now.replay_record().address, now.replay(), sp, calls);
}

}  // namespace race_screens
