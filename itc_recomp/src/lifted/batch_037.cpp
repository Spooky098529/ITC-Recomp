// Lift sweep batch 037 (docs/loops/lift-sweep.md): written by
// itc_recomp/tools/lift.py from generated/. Don't edit it by hand: run the
// tool again.

#include "lifted/entries.h"
#include "lifted/functions.h"
#include "lifted/names.h"
#include "lifted/sdk.h"
#include "schema/car_physics.h"
#include "schema/menu_helpers.h"
#include "schema/minimap.h"
#include "schema/mode_tick.h"
#include "schema/network_mode.h"
#include "schema/options_screen.h"
#include "schema/race_hud_machine.h"
#include "schema/race_hud_object.h"
#include "schema/race_states.h"
#include "schema/race_world.h"
#include "schema/stand_models.h"
#include "schema/tuning_screen.h"
#include "schema/ui_movies.h"
#include "schema/ui_movies_game.h"

#include "base/flags.h"
#include "base/log.h"

#include <bit>
#include <cstdlib>

#include "helpers/clock.h"

ITC_FLAG_BOOL(native_lifted_037, true, "ITC",
              "Run lift sweep batch 037's functions as lifted C++ (src/lifted/, "
              "docs/loops/lift-sweep.md) instead of the recompiled ones.");

// A call by address or an import passes every argument register and its
// return address and r31 (the per-object recorder's pairing key reads it).
#define LIFTED_ARGS(lr, r31) \
  lifted::Args { r1, r13, {r3, r4, r5, r6, r7, r8, r9, r10}, \
                 {f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12, f13}, {}, uint32_t(lr), \
                 uint32_t(r31) }

namespace lifted {

// sub_8216C798 game::RaceHudMachine::OpenPauseByStage: lifted from generated/ by lift.py.
lifted::Result f8216C798(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r7, uint64_t r8) {
  ITC_NATIVE_RUNNING("sub_8216C798 (lifted)");
  uint64_t r4 = 0, r5 = 0, r6 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r30 = 0, r31 = 0;
  double f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // stw r12,-8(r1)
  guest::StoreU32(uint32_t(r1) + -8, uint32_t(r12));
  // std r30,-24(r1)
  guest::StoreU64(uint32_t(r1) + -24, r30);
  // std r31,-16(r1)
  guest::StoreU64(uint32_t(r1) + -16, r31);
  // stwu r1,-112(r1)
  ea = -112 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r30,r3
  r30 = r3;
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // li r31,0
  r31 = uint64_t(int64_t(0));
  // lwz r11,23340(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 23340);
  // addis r3,r11,6
  r3 = uint64_t(int64_t(int64_t(r11) + 393216));
  // addi r3,r3,-27104
  r3 = uint64_t(int64_t(int64_t(r3) + -27104));
  // bl 0x820ffbe8
  // (left out: dead in C++)
  { const lifted::Result o = game::Stages::Type(LIFTED_ARGS(0x8216C7CC, r31)); r3 = o.r3; f1 = o.f1; }
  // cmplwi cr6,r3,1
  cr6 = lifted::Compare<uint32_t>(uint32_t(r3), 1, so);
  // blt cr6,0x8216c7ec
  if (cr6.lt) goto loc_8216C7EC;
  // beq cr6,0x8216c7e4
  if (cr6.eq) goto loc_8216C7E4;
  // cmplwi cr6,r3,3
  cr6 = lifted::Compare<uint32_t>(uint32_t(r3), 3, so);
  // blt cr6,0x8216c7ec
  if (cr6.lt) goto loc_8216C7EC;
  // bne cr6,0x8216c7f0
  if (!cr6.eq) goto loc_8216C7F0;
loc_8216C7E4:
  // li r31,6
  r31 = uint64_t(int64_t(6));
  // b 0x8216c7f0
  goto loc_8216C7F0;
loc_8216C7EC:
  // li r31,7
  r31 = uint64_t(int64_t(7));
loc_8216C7F0:
  // lwz r11,9608(r30)
  r11 = guest::LoadU32(schema::RaceHudMachine(uint32_t(r30)).holder_address());
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // mr r4,r31
  r4 = r31;
  // lwz r3,1012(r11)
  r3 = schema::RaceScreens(uint32_t(r11)).pause_menu_bits();
  // bl 0x8220fa88
  // (left out: dead in C++)
  { const lifted::Result o = game::PauseMenu::Open(LIFTED_ARGS(0x8216C804, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r1,r1,112
  r1 = uint64_t(int64_t(int64_t(r1) + 112));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // ld r30,-24(r1)
  r30 = guest::LoadU64(uint32_t(r1) + -24);
  // ld r31,-16(r1)
  r31 = guest::LoadU64(uint32_t(r1) + -16);
  // blr
  return {r3, f1};
}

// sub_8216D328 game::RaceHudMachine::ShowSplitResults: lifted from generated/ by lift.py.
lifted::Result f8216D328(uint64_t r1, uint64_t r13, uint64_t r3) {
  ITC_NATIVE_RUNNING("sub_8216D328 (lifted)");
  uint64_t r4 = 0, r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e8c
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-112(r1)
  ea = -112 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r31,r3
  r31 = r3;
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // lwz r11,23340(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 23340);
  // addis r3,r11,6
  r3 = uint64_t(int64_t(int64_t(r11) + 393216));
  // addi r3,r3,-25880
  r3 = uint64_t(int64_t(int64_t(r3) + -25880));
  // bl 0x820ffe58
  // (left out: dead in C++)
  { const lifted::Result o = game::RacerRecords::At(LIFTED_ARGS(0x8216D350, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,9608(r31)
  r11 = guest::LoadU32(schema::RaceHudMachine(uint32_t(r31)).holder_address());
  // mr r29,r3
  r29 = r3;
  // lwz r10,8(r11)
  r10 = schema::RaceScreens(uint32_t(r11)).flags_bits();
  // clrlwi. r10,r10,31
  r10 = uint32_t(r10) & 0x1;
  cr0 = lifted::Compare<int32_t>(int32_t(r10), 0, so);
  // bne 0x8216d3c8
  if (!cr0.eq) goto loc_8216D3C8;
  // addi r3,r11,656
  r3 = uint64_t(int64_t(int64_t(r11) + 656));
  // bl 0x82216830
  // (left out: dead in C++)
  r3 = f82216830(r1, r13, r3);
  // lwz r11,3924(r29)
  r11 = guest::LoadU32(schema::RacerResultsRecord(uint32_t(r29)).finish_address());
  // li r30,0
  r30 = uint64_t(int64_t(0));
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // beq cr6,0x8216d3a0
  if (cr6.eq) goto loc_8216D3A0;
  // cmpwi cr6,r11,2
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 2, so);
  // beq cr6,0x8216d394
  if (cr6.eq) goto loc_8216D394;
  // cmpwi cr6,r11,3
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 3, so);
  // bne cr6,0x8216d3b4
  if (!cr6.eq) goto loc_8216D3B4;
  // li r30,2
  r30 = uint64_t(int64_t(2));
  // b 0x8216d3a4
  goto loc_8216D3A4;
loc_8216D394:
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // li r30,1
  r30 = uint64_t(int64_t(1));
  // b 0x8216d3a8
  goto loc_8216D3A8;
loc_8216D3A0:
  // li r30,0
  r30 = uint64_t(int64_t(0));
loc_8216D3A4:
  // li r4,0
  r4 = uint64_t(int64_t(0));
loc_8216D3A8:
  // lwz r11,9608(r31)
  r11 = guest::LoadU32(schema::RaceHudMachine(uint32_t(r31)).holder_address());
  // addi r3,r11,1004
  r3 = uint64_t(int64_t(int64_t(r11) + 1004));
  // bl 0x82217c70
  // (left out: dead in C++)
  { const lifted::Result o = game::AltHud::SetUp(LIFTED_ARGS(0x8216D3B4, r31)); r3 = o.r3; f1 = o.f1; }
loc_8216D3B4:
  // lwz r11,9608(r31)
  r11 = guest::LoadU32(schema::RaceHudMachine(uint32_t(r31)).holder_address());
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // mr r4,r30
  r4 = r30;
  // lwz r3,1032(r11)
  r3 = schema::RaceScreens(uint32_t(r11)).split_results_screen_bits();
  // bl 0x82220050
  // (left out: dead in C++)
  { const lifted::Result o = game::SplitResults::Open(LIFTED_ARGS(0x8216D3C8, r31)); r3 = o.r3; f1 = o.f1; }
loc_8216D3C8:
  // lwz r11,3920(r29)
  r11 = guest::LoadU32(schema::RacerResultsRecord(uint32_t(r29)).outcome_address());
  // li r4,6
  r4 = uint64_t(int64_t(6));
  // lwz r10,9608(r31)
  r10 = guest::LoadU32(schema::RaceHudMachine(uint32_t(r31)).holder_address());
  // addi r11,r11,-3
  r11 = uint64_t(int64_t(int64_t(r11) + -3));
  // cntlzw r11,r11
  r11 = uint32_t(r11) == 0 ? 32 : __builtin_clz(uint32_t(r11));
  // rlwinm r5,r11,27,31,31
  r5 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 27) & 0x1;
  // lwz r3,1020(r10)
  r3 = schema::RaceScreens(uint32_t(r10)).after_race_menu_bits();
  // bl 0x8221ba68
  // (left out: dead in C++)
  { const lifted::Result o = game::AfterRaceMenu::Open(LIFTED_ARGS(0x8216D3E8, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r1,r1,112
  r1 = uint64_t(int64_t(int64_t(r1) + 112));
  // b 0x825a6edc
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8216D7B8 game::RaceHudMachine::ShowKind6Results: lifted from generated/ by lift.py.
lifted::Result f8216D7B8(uint64_t r1, uint64_t r13, uint64_t r3, double f1) {
  ITC_NATIVE_RUNNING("sub_8216D7B8 (lifted)");
  uint64_t r4 = 0, r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e88
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-144(r1)
  ea = -144 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r31,-32148
  r31 = uint64_t(int64_t(-2106851328));
  // mr r28,r3
  r28 = r3;
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // lwz r11,23340(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 23340);
  // addis r3,r11,6
  r3 = uint64_t(int64_t(int64_t(r11) + 393216));
  // addi r3,r3,-25880
  r3 = uint64_t(int64_t(int64_t(r3) + -25880));
  // bl 0x820ffe58
  // (left out: dead in C++)
  { const lifted::Result o = game::RacerRecords::At(LIFTED_ARGS(0x8216D7E0, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r8,9608(r28)
  r8 = guest::LoadU32(schema::RaceHudMachine(uint32_t(r28)).holder_address());
  // mr r30,r3
  r30 = r3;
  // lwz r11,8(r8)
  r11 = schema::RaceScreens(uint32_t(r8)).flags_bits();
  // lwz r29,3916(r30)
  r29 = guest::LoadU32(schema::RacerResultsRecord(uint32_t(r30)).kind6_result_address());
  // clrlwi. r11,r11,31
  r11 = uint32_t(r11) & 0x1;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne 0x8216d890
  if (!cr0.eq) goto loc_8216D890;
  // cmplwi cr6,r29,1
  cr6 = lifted::Compare<uint32_t>(uint32_t(r29), 1, so);
  // blt cr6,0x8216d81c
  if (cr6.lt) goto loc_8216D81C;
  // beq cr6,0x8216d810
  if (cr6.eq) goto loc_8216D810;
  // cmplwi cr6,r29,3
  cr6 = lifted::Compare<uint32_t>(uint32_t(r29), 3, so);
  // blt cr6,0x8216d81c
  if (cr6.lt) goto loc_8216D81C;
  // bne cr6,0x8216d890
  if (!cr6.eq) goto loc_8216D890;
loc_8216D810:
  // li r5,2
  r5 = uint64_t(int64_t(2));
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // b 0x8216d888
  goto loc_8216D888;
loc_8216D81C:
  // lis r10,-32146
  r10 = uint64_t(int64_t(-2106720256));
  // lwz r11,3924(r30)
  r11 = guest::LoadU32(schema::RacerResultsRecord(uint32_t(r30)).finish_address());
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // lwz r10,-32012(r10)
  r10 = guest::LoadU32(uint32_t(r10) + -32012);
  // lwz r10,2308(r10)
  r10 = guest::LoadU32(schema::RaceManager(uint32_t(r10)).racer0_address());
  // lwz r10,24(r10)
  r10 = guest::LoadU32(schema::MinimapRacerEntry(uint32_t(r10)).record_address());
  // mulli r9,r10,3936
  r9 = uint64_t(int64_t(static_cast<int64_t>(r10 * static_cast<uint64_t>(3936))));
  // lwz r10,23340(r31)
  r10 = guest::LoadU32(uint32_t(r31) + 23340);
  // add r10,r9,r10
  r10 = r9 + r10;
  // lwz r10,3936(r10)
  r10 = guest::LoadU32(uint32_t(r10) + 3936);
  // not r10,r10
  r10 = ~r10;
  // rlwinm r10,r10,22,31,31
  r10 = __builtin_rotateleft64(uint32_t(r10) | (r10 << 32), 22) & 0x1;
  // beq cr6,0x8216d87c
  if (cr6.eq) goto loc_8216D87C;
  // cmpwi cr6,r11,2
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 2, so);
  // beq cr6,0x8216d86c
  if (cr6.eq) goto loc_8216D86C;
  // cmpwi cr6,r11,3
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 3, so);
  // bne cr6,0x8216d884
  if (!cr6.eq) goto loc_8216D884;
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // b 0x8216d884
  goto loc_8216D884;
loc_8216D86C:
  // cntlzw r11,r10
  r11 = uint32_t(r10) == 0 ? 32 : __builtin_clz(uint32_t(r10));
  // rlwinm r11,r11,27,31,31
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 27) & 0x1;
  // xori r4,r11,1
  r4 = r11 ^ 1;
  // b 0x8216d884
  goto loc_8216D884;
loc_8216D87C:
  // cntlzw r11,r10
  r11 = uint32_t(r10) == 0 ? 32 : __builtin_clz(uint32_t(r10));
  // rlwinm r4,r11,27,31,31
  r4 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 27) & 0x1;
loc_8216D884:
  // li r5,1
  r5 = uint64_t(int64_t(1));
loc_8216D888:
  // lwz r3,1032(r8)
  r3 = schema::RaceScreens(uint32_t(r8)).split_results_screen_bits();
  // bl 0x82220050
  // (left out: dead in C++)
  { const lifted::Result o = game::SplitResults::Open(LIFTED_ARGS(0x8216D890, r31)); r3 = o.r3; f1 = o.f1; }
loc_8216D890:
  // cmpwi cr6,r29,1
  cr6 = lifted::Compare<int32_t>(int32_t(r29), 1, so);
  // beq cr6,0x8216d8a0
  if (cr6.eq) goto loc_8216D8A0;
  // cmpwi cr6,r29,3
  cr6 = lifted::Compare<int32_t>(int32_t(r29), 3, so);
  // bne cr6,0x8216d8c0
  if (!cr6.eq) goto loc_8216D8C0;
loc_8216D8A0:
  // lwz r11,9608(r28)
  r11 = guest::LoadU32(schema::RaceHudMachine(uint32_t(r28)).holder_address());
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // lwz r3,1036(r11)
  r3 = schema::RaceScreens(uint32_t(r11)).kind6_menu_bits();
  // lwz r11,20(r30)
  r11 = guest::LoadU32(schema::RacerResultsRecord(uint32_t(r30)).e0_time_address());
  // stw r11,84(r1)
  guest::StoreU32(uint32_t(r1) + 84, uint32_t(r11));
  // lwz r11,4(r30)
  r11 = guest::LoadU32(schema::RacerResultsRecord(uint32_t(r30)).e0_record_index_address());
  // stw r11,92(r1)
  guest::StoreU32(uint32_t(r1) + 92, uint32_t(r11));
  // bl 0x8221ec48
  // (left out: dead in C++)
  { const lifted::Result o = game::Kind6Menu::Open(LIFTED_ARGS(0x8216D8C0, r31)); r3 = o.r3; f1 = o.f1; }
loc_8216D8C0:
  // addi r1,r1,144
  r1 = uint64_t(int64_t(int64_t(r1) + 144));
  // b 0x825a6ed8
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8217A758: lifted from generated/ by lift.py.
lifted::Result f8217A758(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, double f1) {
  ITC_NATIVE_RUNNING("sub_8217A758 (lifted)");
  uint64_t r10 = 0, r11 = 0, r12 = 0, r17 = 0, r18 = 0, r19 = 0, r20 = 0, r21 = 0, r22 = 0, r23 = 0, r24 = 0, r25 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0, ctr = 0;
  double f0 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0;
  uint8_t ca = 0, so = 0;
  lifted::Temp temp{};
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e5c
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-400(r1)
  ea = -400 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32146
  r11 = uint64_t(int64_t(-2106720256));
  // mr r29,r3
  r29 = r3;
  // addi r31,r11,-31792
  r31 = uint64_t(int64_t(int64_t(r11) + -31792));
  // mr r19,r5
  r19 = r5;
  // lwz r3,4(r31)
  r3 = guest::LoadU32(uint32_t(r31) + 4);
  // bl 0x8258c9d0
  // (left out: dead in C++)
  { const lifted::Result o = game::CommandList::OpenChunk(LIFTED_ARGS(0x8217A77C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // lwz r3,4(r31)
  r3 = guest::LoadU32(uint32_t(r31) + 4);
  // bl 0x8258caa0
  // (left out: dead in C++)
  { const lifted::Result o = game::CommandList::AllocateSlots(LIFTED_ARGS(0x8217A788, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r23,r3
  r23 = r3;
  // li r28,5
  r28 = uint64_t(int64_t(5));
  // lwz r3,4(r31)
  r3 = guest::LoadU32(uint32_t(r31) + 4);
  // li r30,0
  r30 = uint64_t(int64_t(0));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // sth r28,2(r23)
  guest::StoreU16(uint32_t(r23) + 2, uint16_t(r28));
  // stw r30,4(r23)
  guest::StoreU32(uint32_t(r23) + 4, uint32_t(r30));
  // bl 0x8258caa0
  // (left out: dead in C++)
  { const lifted::Result o = game::CommandList::AllocateSlots(LIFTED_ARGS(0x8217A7A8, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r11,r3
  r11 = r3;
  // lwz r3,4(r31)
  r3 = guest::LoadU32(uint32_t(r31) + 4);
  // li r10,2
  r10 = uint64_t(int64_t(2));
  // li r22,1
  r22 = uint64_t(int64_t(1));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // stw r30,8(r11)
  guest::StoreU32(uint32_t(r11) + 8, uint32_t(r30));
  // stw r10,4(r11)
  guest::StoreU32(uint32_t(r11) + 4, uint32_t(r10));
  // stw r22,0(r11)
  guest::StoreU32(uint32_t(r11) + 0, uint32_t(r22));
  // bl 0x8258caa0
  // (left out: dead in C++)
  { const lifted::Result o = game::CommandList::AllocateSlots(LIFTED_ARGS(0x8217A7CC, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r11,r3
  r11 = r3;
  // lwz r3,4(r31)
  r3 = guest::LoadU32(uint32_t(r31) + 4);
  // li r10,96
  r10 = uint64_t(int64_t(96));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // stw r30,4(r11)
  guest::StoreU32(uint32_t(r11) + 4, uint32_t(r30));
  // stw r10,0(r11)
  guest::StoreU32(uint32_t(r11) + 0, uint32_t(r10));
  // bl 0x8258caa0
  // (left out: dead in C++)
  { const lifted::Result o = game::CommandList::AllocateSlots(LIFTED_ARGS(0x8217A7E8, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r11,r3
  r11 = r3;
  // lwz r3,4(r31)
  r3 = guest::LoadU32(uint32_t(r31) + 4);
  // li r10,60
  r10 = uint64_t(int64_t(60));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // stw r30,4(r11)
  guest::StoreU32(uint32_t(r11) + 4, uint32_t(r30));
  // stw r10,0(r11)
  guest::StoreU32(uint32_t(r11) + 0, uint32_t(r10));
  // bl 0x8258caa0
  // (left out: dead in C++)
  { const lifted::Result o = game::CommandList::AllocateSlots(LIFTED_ARGS(0x8217A804, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r11,r3
  r11 = r3;
  // lwz r3,4(r31)
  r3 = guest::LoadU32(uint32_t(r31) + 4);
  // li r10,13
  r10 = uint64_t(int64_t(13));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // stw r22,4(r11)
  guest::StoreU32(uint32_t(r11) + 4, uint32_t(r22));
  // stw r10,0(r11)
  guest::StoreU32(uint32_t(r11) + 0, uint32_t(r10));
  // stw r30,8(r11)
  guest::StoreU32(uint32_t(r11) + 8, uint32_t(r30));
  // bl 0x8258caa0
  // (left out: dead in C++)
  { const lifted::Result o = game::CommandList::AllocateSlots(LIFTED_ARGS(0x8217A824, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r11,r3
  r11 = r3;
  // lwz r3,4(r31)
  r3 = guest::LoadU32(uint32_t(r31) + 4);
  // li r10,3
  r10 = uint64_t(int64_t(3));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // stw r22,4(r11)
  guest::StoreU32(uint32_t(r11) + 4, uint32_t(r22));
  // stw r10,0(r11)
  guest::StoreU32(uint32_t(r11) + 0, uint32_t(r10));
  // stw r30,8(r11)
  guest::StoreU32(uint32_t(r11) + 8, uint32_t(r30));
  // bl 0x8258caa0
  // (left out: dead in C++)
  { const lifted::Result o = game::CommandList::AllocateSlots(LIFTED_ARGS(0x8217A844, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r11,r3
  r11 = r3;
  // lwz r3,4(r31)
  r3 = guest::LoadU32(uint32_t(r31) + 4);
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,5
  r4 = uint64_t(int64_t(5));
  // stw r28,0(r11)
  guest::StoreU32(uint32_t(r11) + 0, uint32_t(r28));
  // stw r28,4(r11)
  guest::StoreU32(uint32_t(r11) + 4, uint32_t(r28));
  // stw r30,8(r11)
  guest::StoreU32(uint32_t(r11) + 8, uint32_t(r30));
  // bl 0x8258cb08
  // (left out: dead in C++)
  { const lifted::Result o = game::CommandList::AllocateVertices(LIFTED_ARGS(0x8217A864, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r9,-32256
  r9 = uint64_t(int64_t(-2113929216));
  // li r11,4
  r11 = uint64_t(int64_t(4));
  // addi r10,r1,204
  r10 = uint64_t(int64_t(int64_t(r1) + 204));
  // lfs f0,2608(r9)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r9) + 2608);
  f0 = double(temp.f32);
loc_8217A874:
  // stfs f0,0(r10)
  lifted::ScalarFloatMode();
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r10) + 0, temp.u32);
  // addic. r11,r11,-1
  ca = uint32_t(r11) > 0;
  r11 = uint64_t(int64_t(int64_t(r11) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // addi r10,r10,16
  r10 = uint64_t(int64_t(int64_t(r10) + 16));
  // bge 0x8217a874
  if (!cr0.lt) goto loc_8217A874;
  // lwz r11,80(r29)
  r11 = guest::LoadU32(schema::ColorRect(uint32_t(r29)).x_address());
  // stfs f0,88(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + 88, temp.u32);
  // lwz r10,84(r29)
  r10 = guest::LoadU32(schema::ColorRect(uint32_t(r29)).y_address());
  // stfs f0,92(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + 92, temp.u32);
  // lwz r20,92(r29)
  r20 = guest::LoadU32(schema::ColorRect(uint32_t(r29)).height_address());
  // extsw r18,r11
  r18 = uint64_t(int64_t(int32_t(r11)));
  // extsw r17,r10
  r17 = uint64_t(int64_t(int32_t(r10)));
  // lwz r21,88(r29)
  r21 = guest::LoadU32(schema::ColorRect(uint32_t(r29)).width_address());
  // add r10,r20,r10
  r10 = r20 + r10;
  // stfs f0,104(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + 104, temp.u32);
  // add r11,r21,r11
  r11 = r21 + r11;
  // stfs f0,108(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + 108, temp.u32);
  // extsw r10,r10
  r10 = uint64_t(int64_t(int32_t(r10)));
  // stfs f0,120(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + 120, temp.u32);
  // std r18,168(r1)
  guest::StoreU64(uint32_t(r1) + 168, r18);
  // extsw r11,r11
  r11 = uint64_t(int64_t(int32_t(r11)));
  // std r17,160(r1)
  guest::StoreU64(uint32_t(r1) + 160, r17);
  // stfs f0,124(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + 124, temp.u32);
  // stfs f0,152(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + 152, temp.u32);
  // addi r9,r1,80
  r9 = uint64_t(int64_t(int64_t(r1) + 80));
  // stfs f0,156(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + 156, temp.u32);
  // addi r8,r1,96
  r8 = uint64_t(int64_t(int64_t(r1) + 96));
  // std r10,176(r1)
  guest::StoreU64(uint32_t(r1) + 176, r10);
  // stfs f0,136(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + 136, temp.u32);
  // std r11,184(r1)
  guest::StoreU64(uint32_t(r1) + 184, r11);
  // stfs f0,140(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + 140, temp.u32);
  // addi r7,r1,192
  r7 = uint64_t(int64_t(int64_t(r1) + 192));
  // addi r6,r1,112
  r6 = uint64_t(int64_t(int64_t(r1) + 112));
  // addi r5,r1,208
  r5 = uint64_t(int64_t(int64_t(r1) + 208));
  // addi r4,r1,144
  r4 = uint64_t(int64_t(int64_t(r1) + 144));
  // addi r27,r1,224
  r27 = uint64_t(int64_t(int64_t(r1) + 224));
  // addi r26,r1,128
  r26 = uint64_t(int64_t(int64_t(r1) + 128));
  // addi r25,r1,240
  r25 = uint64_t(int64_t(int64_t(r1) + 240));
  // addi r24,r1,256
  r24 = uint64_t(int64_t(int64_t(r1) + 256));
  // lfd f0,168(r1)
  f0 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 168)));
  // lfd f13,160(r1)
  f13 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 160)));
  // fcfid f0,f0
  f0 = double(std::bit_cast<int64_t>(f0));
  // fcfid f13,f13
  f13 = double(std::bit_cast<int64_t>(f13));
  // lfd f12,176(r1)
  f12 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 176)));
  // fcfid f12,f12
  f12 = double(std::bit_cast<int64_t>(f12));
  // lfd f11,184(r1)
  f11 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 184)));
  // fcfid f11,f11
  f11 = double(std::bit_cast<int64_t>(f11));
  // frsp f0,f0
  f0 = double(float(f0));
  // stfs f0,80(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + 80, temp.u32);
  // frsp f13,f13
  f13 = double(float(f13));
  // stfs f13,84(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + 84, temp.u32);
  // ld r11,0(r9)
  r11 = guest::LoadU64(uint32_t(r9) + 0);
  // stfs f0,96(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + 96, temp.u32);
  // ld r10,8(r9)
  r10 = guest::LoadU64(uint32_t(r9) + 8);
  // stfs f13,148(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + 148, temp.u32);
  // frsp f12,f12
  f12 = double(float(f12));
  // stfs f12,100(r1)
  temp.f32 = float(f12);
  guest::StoreU32(uint32_t(r1) + 100, temp.u32);
  // ld r9,0(r8)
  r9 = guest::LoadU64(uint32_t(r8) + 0);
  // frsp f11,f11
  f11 = double(float(f11));
  // ld r8,8(r8)
  r8 = guest::LoadU64(uint32_t(r8) + 8);
  // stfs f11,112(r1)
  temp.f32 = float(f11);
  guest::StoreU32(uint32_t(r1) + 112, temp.u32);
  // std r11,0(r7)
  guest::StoreU64(uint32_t(r7) + 0, r11);
  // stfs f12,116(r1)
  temp.f32 = float(f12);
  guest::StoreU32(uint32_t(r1) + 116, temp.u32);
  // std r10,8(r7)
  guest::StoreU64(uint32_t(r7) + 8, r10);
  // ld r11,0(r6)
  r11 = guest::LoadU64(uint32_t(r6) + 0);
  // stfs f11,144(r1)
  temp.f32 = float(f11);
  guest::StoreU32(uint32_t(r1) + 144, temp.u32);
  // ld r10,8(r6)
  r10 = guest::LoadU64(uint32_t(r6) + 8);
  // stfs f0,128(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + 128, temp.u32);
  // std r9,0(r5)
  guest::StoreU64(uint32_t(r5) + 0, r9);
  // stfs f13,132(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + 132, temp.u32);
  // std r8,8(r5)
  guest::StoreU64(uint32_t(r5) + 8, r8);
  // ld r9,0(r4)
  r9 = guest::LoadU64(uint32_t(r4) + 0);
  // ld r8,8(r4)
  r8 = guest::LoadU64(uint32_t(r4) + 8);
  // std r11,0(r27)
  guest::StoreU64(uint32_t(r27) + 0, r11);
  // std r10,8(r27)
  guest::StoreU64(uint32_t(r27) + 8, r10);
  // ld r11,0(r26)
  r11 = guest::LoadU64(uint32_t(r26) + 0);
  // ld r10,8(r26)
  r10 = guest::LoadU64(uint32_t(r26) + 8);
  // std r9,0(r25)
  guest::StoreU64(uint32_t(r25) + 0, r9);
  // addi r9,r29,96
  r9 = uint64_t(int64_t(int64_t(r29) + 96));
  // std r8,8(r25)
  guest::StoreU64(uint32_t(r25) + 8, r8);
  // std r11,0(r24)
  guest::StoreU64(uint32_t(r24) + 0, r11);
  // std r10,8(r24)
  guest::StoreU64(uint32_t(r24) + 8, r10);
  // addi r11,r3,8
  r11 = uint64_t(int64_t(int64_t(r3) + 8));
  // addi r10,r1,200
  r10 = uint64_t(int64_t(int64_t(r1) + 200));
loc_8217A9C0:
  // lfs f0,-8(r10)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r10) + -8);
  f0 = double(temp.f32);
  // addic. r28,r28,-1
  ca = uint32_t(r28) > 0;
  r28 = uint64_t(int64_t(int64_t(r28) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r28), 0, so);
  // lfs f13,-4(r10)
  temp.u32 = guest::LoadU32(uint32_t(r10) + -4);
  f13 = double(temp.f32);
  // lfs f12,0(r10)
  temp.u32 = guest::LoadU32(uint32_t(r10) + 0);
  f12 = double(temp.f32);
  // addi r10,r10,16
  r10 = uint64_t(int64_t(int64_t(r10) + 16));
  // stfs f0,-8(r11)
  temp.f32 = float(f0);
  guest::StoreU32(schema::CommandListVertices(uint32_t(r11) - 8).v0_x_address(), temp.u32);
  // stfs f13,-4(r11)
  temp.f32 = float(f13);
  guest::StoreU32(schema::CommandListVertices(uint32_t(r11) - 8).v0_y_address(), temp.u32);
  // stfs f12,0(r11)
  temp.f32 = float(f12);
  guest::StoreU32(schema::CommandListVertices(uint32_t(r11) - 8).v0_z_address(), temp.u32);
  // lwz r8,12(r9)
  r8 = guest::LoadU32(schema::ColorRect(uint32_t(r9) - 96).alpha_address());
  // lbz r7,3(r9)
  r7 = guest::LoadU8(schema::ColorRect(uint32_t(r9) - 96).red_byte_address());
  // rlwinm r8,r8,8,0,23
  r8 = __builtin_rotateleft64(uint32_t(r8) | (r8 << 32), 8) & 0xFFFFFF00;
  // lbz r6,7(r9)
  r6 = guest::LoadU8(schema::ColorRect(uint32_t(r9) - 96).green_byte_address());
  // lbz r5,11(r9)
  r5 = guest::LoadU8(schema::ColorRect(uint32_t(r9) - 96).blue_byte_address());
  // or r8,r7,r8
  r8 = r7 | r8;
  // rlwinm r8,r8,8,0,23
  r8 = __builtin_rotateleft64(uint32_t(r8) | (r8 << 32), 8) & 0xFFFFFF00;
  // or r8,r8,r6
  r8 = r8 | r6;
  // rlwinm r8,r8,8,0,23
  r8 = __builtin_rotateleft64(uint32_t(r8) | (r8 << 32), 8) & 0xFFFFFF00;
  // or r8,r8,r5
  r8 = r8 | r5;
  // stw r8,4(r11)
  guest::StoreU32(schema::CommandListVertices(uint32_t(r11) - 8).v0_color_address(), uint32_t(r8));
  // addi r11,r11,24
  r11 = uint64_t(int64_t(int64_t(r11) + 24));
  // bne 0x8217a9c0
  if (!cr0.eq) goto loc_8217A9C0;
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // lwz r3,4(r31)
  r3 = guest::LoadU32(uint32_t(r31) + 4);
  // bl 0x8258caa0
  // (left out: dead in C++)
  { const lifted::Result o = game::CommandList::AllocateSlots(LIFTED_ARGS(0x8217AA20, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r11,r3
  r11 = r3;
  // li r10,15
  r10 = uint64_t(int64_t(15));
  // lwz r3,4(r31)
  r3 = guest::LoadU32(uint32_t(r31) + 4);
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // stw r22,4(r11)
  guest::StoreU32(uint32_t(r11) + 4, uint32_t(r22));
  // stw r10,0(r11)
  guest::StoreU32(uint32_t(r11) + 0, uint32_t(r10));
  // stw r30,8(r11)
  guest::StoreU32(uint32_t(r11) + 8, uint32_t(r30));
  // bl 0x8258caa0
  // (left out: dead in C++)
  { const lifted::Result o = game::CommandList::AllocateSlots(LIFTED_ARGS(0x8217AA40, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // lwz r3,4(r31)
  r3 = guest::LoadU32(uint32_t(r31) + 4);
  // bl 0x8258caa0
  // (left out: dead in C++)
  { const lifted::Result o = game::CommandList::AllocateSlots(LIFTED_ARGS(0x8217AA4C, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r11,r3
  r11 = r3;
  // li r10,36
  r10 = uint64_t(int64_t(36));
  // lwz r3,4(r31)
  r3 = guest::LoadU32(uint32_t(r31) + 4);
  // stw r30,4(r11)
  guest::StoreU32(uint32_t(r11) + 4, uint32_t(r30));
  // stw r10,0(r11)
  guest::StoreU32(uint32_t(r11) + 0, uint32_t(r10));
  // stw r30,8(r11)
  guest::StoreU32(uint32_t(r11) + 8, uint32_t(r30));
  // bl 0x8258ca50
  // (left out: dead in C++)
  { const lifted::Result o = game::CommandList::CloseChunk(LIFTED_ARGS(0x8217AA68, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r3,0(r31)
  r3 = guest::LoadU32(uint32_t(r31) + 0);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // mr r5,r19
  r5 = r19;
  // mr r4,r23
  r4 = r23;
  // lwz r10,0(r3)
  r10 = guest::LoadU32(uint32_t(r3) + 0);
  // lfs f1,2612(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r11) + 2612);
  f1 = double(temp.f32);
  // lwz r11,16(r10)
  r11 = guest::LoadU32(uint32_t(r10) + 16);
  // mtctr r11
  ctr = r11;
  // bctrl
  // (left out: dead in C++)
  { const lifted::Result o = lifted::Call(uint32_t(uint32_t(ctr)), LIFTED_ARGS(0x8217AA8C, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r1,r1,400
  r1 = uint64_t(int64_t(int64_t(r1) + 400));
  // b 0x825a6eac
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_821B8290: lifted from generated/ by lift.py.
lifted::Result f821B8290(uint64_t r1, uint64_t r13, uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_821B8290 (lifted)");
  uint64_t r3 = 0, r4 = 0, r11 = 0, r12 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // stw r12,-8(r1)
  guest::StoreU32(uint32_t(r1) + -8, uint32_t(r12));
  // std r31,-16(r1)
  guest::StoreU64(uint32_t(r1) + -16, r31);
  // stwu r1,-96(r1)
  ea = -96 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r31,-32146
  r31 = uint64_t(int64_t(-2106720256));
  // lwz r3,-31640(r31)
  r3 = guest::LoadU32(uint32_t(r31) + -31640);
  // bl 0x82186568
  // (left out: dead in C++)
  { const lifted::Result o = game::Menu::Step(LIFTED_ARGS(0x821B82AC, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,158
  r4 = uint64_t(int64_t(158));
  // lwz r3,-31640(r31)
  r3 = guest::LoadU32(uint32_t(r31) + -31640);
  // bl 0x821864c8
  // (left out: dead in C++)
  { const lifted::Result o = game::Menu::Pressed(LIFTED_ARGS(0x821B82B8, r31)); r3 = o.r3; f1 = o.f1; }
  // cmpwi r3,0
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  // bne 0x821b82d4
  if (!cr0.eq) goto loc_821B82D4;
  // li r4,159
  r4 = uint64_t(int64_t(159));
  // lwz r3,-31640(r31)
  r3 = guest::LoadU32(uint32_t(r31) + -31640);
  // bl 0x821864c8
  // (left out: dead in C++)
  { const lifted::Result o = game::Menu::Pressed(LIFTED_ARGS(0x821B82CC, r31)); r3 = o.r3; f1 = o.f1; }
  // cmpwi r3,0
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  // beq 0x821b830c
  if (cr0.eq) goto loc_821B830C;
loc_821B82D4:
  // li r3,2
  r3 = uint64_t(int64_t(2));
  // bl 0x821103f0
  // (left out: dead in C++)
  { const lifted::Result o = game::MenuSound::Play(LIFTED_ARGS(0x821B82DC, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32146
  r11 = uint64_t(int64_t(-2106720256));
  // lwz r11,-31644(r11)
  r11 = guest::LoadU32(uint32_t(r11) + -31644);
  // lwz r10,0(r11)
  r10 = guest::LoadU32(uint32_t(r11) + 0);
  // cmpwi cr6,r10,1
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 1, so);
  // beq cr6,0x821b82f4
  if (cr6.eq) goto loc_821B82F4;
  // stw r10,8(r11)
  guest::StoreU32(uint32_t(r11) + 8, uint32_t(r10));
loc_821B82F4:
  // li r9,1
  r9 = uint64_t(int64_t(1));
  // li r10,-1
  r10 = uint64_t(int64_t(-1));
  // stw r9,12(r11)
  guest::StoreU32(uint32_t(r11) + 12, uint32_t(r9));
  // stw r10,16(r11)
  guest::StoreU32(uint32_t(r11) + 16, uint32_t(r10));
  // stw r9,4(r11)
  guest::StoreU32(uint32_t(r11) + 4, uint32_t(r9));
  // stw r10,0(r11)
  guest::StoreU32(uint32_t(r11) + 0, uint32_t(r10));
loc_821B830C:
  // addi r1,r1,96
  r1 = uint64_t(int64_t(int64_t(r1) + 96));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // ld r31,-16(r1)
  r31 = guest::LoadU64(uint32_t(r1) + -16);
  // blr
  return {r3, f1};
}

// sub_821B8528: lifted from generated/ by lift.py.
void f821B8528(uint64_t r3) {
  ITC_NATIVE_RUNNING("sub_821B8528 (lifted)");
  uint64_t r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0;
  // lis r10,-32146
  r10 = uint64_t(int64_t(-2106720256));
  // li r6,9
  r6 = uint64_t(int64_t(9));
  // addi r11,r3,204
  r11 = uint64_t(int64_t(int64_t(r3) + 204));
  // li r5,50
  r5 = uint64_t(int64_t(50));
  // li r9,36
  r9 = uint64_t(int64_t(36));
  // lwz r10,-31636(r10)
  r10 = guest::LoadU32(uint32_t(r10) + -31636);
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // stw r6,8(r10)
  guest::StoreU32(uint32_t(r10) + 8, uint32_t(r6));
  // lwz r10,600(r11)
  r10 = guest::LoadU32(uint32_t(r11) + 600);
  // lwz r6,604(r11)
  r6 = guest::LoadU32(uint32_t(r11) + 604);
  // addi r10,r10,1
  r10 = uint64_t(int64_t(int64_t(r10) + 1));
  // add r6,r6,r10
  r6 = r6 + r10;
  // addi r6,r6,-1
  r6 = uint64_t(int64_t(int64_t(r6) + -1));
  // stw r10,600(r11)
  guest::StoreU32(uint32_t(r11) + 600, uint32_t(r10));
  // divwu r5,r6,r5
  r5 = uint32_t(uint32_t(r5) ? uint32_t(r6) / uint32_t(r5) : 0);
  // mulli r5,r5,50
  r5 = uint64_t(int64_t(static_cast<int64_t>(r5 * static_cast<uint64_t>(50))));
  // subf r10,r5,r6
  r10 = r6 - r5;
  // mulli r10,r10,12
  r10 = uint64_t(int64_t(static_cast<int64_t>(r10 * static_cast<uint64_t>(12))));
  // add r11,r10,r11
  r11 = r10 + r11;
  // stw r9,0(r11)
  guest::StoreU32(uint32_t(r11) + 0, uint32_t(r9));
  // stw r8,4(r11)
  guest::StoreU32(uint32_t(r11) + 4, uint32_t(r8));
  // stw r7,8(r11)
  guest::StoreU32(uint32_t(r11) + 8, uint32_t(r7));
  // blr
  return;
}

// sub_821B88A0: lifted from generated/ by lift.py.
lifted::Result f821B88A0(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8, double f1) {
  ITC_NATIVE_RUNNING("sub_821B88A0 (lifted)");
  uint64_t r9 = 0, r10 = 0, r11 = 0, r12 = 0, r31 = 0, ctr = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // stw r12,-8(r1)
  guest::StoreU32(uint32_t(r1) + -8, uint32_t(r12));
  // stwu r1,-96(r1)
  ea = -96 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32146
  r11 = uint64_t(int64_t(-2106720256));
  // lis r9,-32228
  r9 = uint64_t(int64_t(-2112094208));
  // lis r10,-32228
  r10 = uint64_t(int64_t(-2112094208));
  // addi r9,r9,-32112
  r9 = uint64_t(int64_t(int64_t(r9) + -32112));
  // addi r10,r10,-31448
  r10 = uint64_t(int64_t(int64_t(r10) + -31448));
  // lwz r11,-31644(r11)
  r11 = guest::LoadU32(uint32_t(r11) + -31644);
  // stw r9,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r9));
  // stw r10,84(r1)
  guest::StoreU32(uint32_t(r1) + 84, uint32_t(r10));
  // lwz r11,0(r11)
  r11 = schema::PageObject(uint32_t(r11)).page_bits();
  // cmpwi cr6,r11,-1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), -1, so);
  // beq cr6,0x821b88f0
  if (cr6.eq) goto loc_821B88F0;
  // rlwinm r11,r11,2,0,29
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 2) & 0xFFFFFFFC;
  // addi r10,r1,80
  r10 = uint64_t(int64_t(int64_t(r1) + 80));
  // mr r3,r4
  r3 = r4;
  // lwzx r11,r11,r10
  r11 = guest::LoadU32(uint32_t(r11) + uint32_t(r10));
  // mtctr r11
  ctr = r11;
  // bctrl
  // (left out: dead in C++)
  { const lifted::Result o = lifted::Call(uint32_t(uint32_t(ctr)), LIFTED_ARGS(0x821B88F0, r31)); r3 = o.r3; f1 = o.f1; }
loc_821B88F0:
  // addi r1,r1,96
  r1 = uint64_t(int64_t(int64_t(r1) + 96));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // blr
  return {r3, f1};
}

// sub_82212100 game::HudBar::Snap: lifted from generated/ by lift.py.
void f82212100(uint64_t r3) {
  ITC_NATIVE_RUNNING("sub_82212100 (lifted)");
  uint64_t r11 = 0;
  double f0 = 0.0;
  lifted::Temp temp{};
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // lfs f0,0(r3)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(schema::RaceHudBar(uint32_t(r3)).value_address());
  f0 = double(temp.f32);
  // stfs f0,8(r3)
  temp.f32 = float(f0);
  guest::StoreU32(schema::RaceHudBar(uint32_t(r3)).trail_address(), temp.u32);
  // stw r11,36(r3)
  guest::StoreU32(schema::RaceHudBar(uint32_t(r3)).touched_address(), uint32_t(r11));
  // blr
  return;
}

// sub_822157E8: lifted from generated/ by lift.py.
void f822157E8(uint64_t r1, uint64_t r3, uint64_t r4, uint64_t r5) {
  ITC_NATIVE_RUNNING("sub_822157E8 (lifted)");
  uint64_t r10 = 0, r11 = 0;
  double f0 = 0.0, f13 = 0.0;
  lifted::Temp temp{};
  // extsw r10,r5
  r10 = uint64_t(int64_t(int32_t(r5)));
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // std r10,-16(r1)
  guest::StoreU64(uint32_t(r1) + -16, r10);
  // lfs f0,2612(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r11) + 2612);
  f0 = double(temp.f32);
  // mulli r11,r4,124
  r11 = uint64_t(int64_t(static_cast<int64_t>(r4 * static_cast<uint64_t>(124))));
  // add r11,r11,r3
  r11 = r11 + r3;
  // stfs f0,120(r11)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r11) + 120, temp.u32);
  // lfd f13,-16(r1)
  f13 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + -16)));
  // fcfid f13,f13
  f13 = double(std::bit_cast<int64_t>(f13));
  // frsp f0,f13
  f0 = double(float(f13));
  // stfs f0,116(r11)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r11) + 116, temp.u32);
  // stfs f0,112(r11)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r11) + 112, temp.u32);
  // blr
  return;
}

// sub_82215870: lifted from generated/ by lift.py.
uint64_t f82215870(uint64_t r1, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_82215870 (lifted)");
  uint64_t r3 = 0, r4 = 0, r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r30 = 0, r31 = 0;
  double f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // stw r12,-8(r1)
  guest::StoreU32(uint32_t(r1) + -8, uint32_t(r12));
  // std r30,-24(r1)
  guest::StoreU64(uint32_t(r1) + -24, r30);
  // std r31,-16(r1)
  guest::StoreU64(uint32_t(r1) + -16, r31);
  // stwu r1,-112(r1)
  ea = -112 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,15
  r11 = uint64_t(int64_t(15));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8221589C, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x822158B0, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r11,r3
  r11 = r3;
  // li r30,0
  r30 = uint64_t(int64_t(0));
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // mr r3,r31
  r3 = r31;
  // stw r30,80(r11)
  schema::UiMovie(uint32_t(r11)).store_at(80, 4, uint32_t(r30));
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x822158CC, r31)); r3 = o.r3; f1 = o.f1; }
  // stw r30,80(r3)
  schema::UiMovie(uint32_t(r3)).store_at(80, 4, uint32_t(r30));
  // addi r1,r1,112
  r1 = uint64_t(int64_t(int64_t(r1) + 112));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // ld r30,-24(r1)
  r30 = guest::LoadU64(uint32_t(r1) + -24);
  // ld r31,-16(r1)
  r31 = guest::LoadU64(uint32_t(r1) + -16);
  // blr
  return r3;
}

// sub_822158E8: lifted from generated/ by lift.py.
lifted::Result f822158E8(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5) {
  ITC_NATIVE_RUNNING("sub_822158E8 (lifted)");
  uint64_t r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Temp temp{};
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e80
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-496(r1)
  ea = -496 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r30,r3
  r30 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,15
  r11 = uint64_t(int64_t(15));
  // mr r29,r4
  r29 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // mr r31,r5
  r31 = r5;
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x82215918, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r11,r3
  r11 = r3;
  // lwz r28,12(r31)
  r28 = guest::LoadU32(schema::RaceDataAt48(uint32_t(r31)).unknown_12_address());
  // mr r4,r31
  r4 = r31;
  // mr r3,r30
  r3 = r30;
  // lwz r27,0(r11)
  r27 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r11)).value_address());
  // bl 0x82216b08
  // (left out: dead in C++)
  { const lifted::Result o = game::AltHud::PowerClass(LIFTED_ARGS(0x82215930, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // mr r26,r3
  r26 = r3;
  // addi r31,r11,-1888
  r31 = uint64_t(int64_t(int64_t(r11) + -1888));
  // addi r3,r1,96
  r3 = uint64_t(int64_t(int64_t(r1) + 96));
  // addi r4,r31,-336
  r4 = uint64_t(int64_t(int64_t(r31) + -336));
  // li r5,112
  r5 = uint64_t(int64_t(112));
  // bl 0x825a7410
  // (left out: dead in C++)
  { const lifted::Result o = game::memcpy_825A7410(LIFTED_ARGS(0x8221594C, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r4,r31,-224
  r4 = uint64_t(int64_t(int64_t(r31) + -224));
  // addi r3,r1,208
  r3 = uint64_t(int64_t(int64_t(r1) + 208));
  // li r5,112
  r5 = uint64_t(int64_t(112));
  // bl 0x825a7410
  // (left out: dead in C++)
  { const lifted::Result o = game::memcpy_825A7410(LIFTED_ARGS(0x8221595C, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r4,r31,-112
  r4 = uint64_t(int64_t(int64_t(r31) + -112));
  // addi r3,r1,320
  r3 = uint64_t(int64_t(int64_t(r1) + 320));
  // li r5,112
  r5 = uint64_t(int64_t(112));
  // bl 0x825a7410
  // (left out: dead in C++)
  { const lifted::Result o = game::memcpy_825A7410(LIFTED_ARGS(0x8221596C, r31)); r3 = o.r3; f1 = o.f1; }
  // mulli r11,r29,124
  r11 = uint64_t(int64_t(static_cast<int64_t>(r29 * static_cast<uint64_t>(124))));
  // rlwinm r9,r28,4,0,27
  r9 = __builtin_rotateleft64(uint32_t(r28) | (r28 << 32), 4) & 0xFFFFFFF0;
  // add r30,r11,r30
  r30 = r11 + r30;
  // rlwinm r11,r28,2,0,29
  r11 = __builtin_rotateleft64(uint32_t(r28) | (r28 << 32), 2) & 0xFFFFFFFC;
  // addi r10,r1,96
  r10 = uint64_t(int64_t(int64_t(r1) + 96));
  // addi r7,r31,4
  r7 = uint64_t(int64_t(int64_t(r31) + 4));
  // add r11,r11,r26
  r11 = r11 + r26;
  // lwzx r9,r9,r31
  r9 = guest::LoadU32(uint32_t(r9) + uint32_t(r31));
  // li r5,112
  r5 = uint64_t(int64_t(112));
  // rlwinm r8,r11,2,0,29
  r8 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 2) & 0xFFFFFFFC;
  // mulli r11,r9,112
  r11 = uint64_t(int64_t(static_cast<int64_t>(r9 * static_cast<uint64_t>(112))));
  // lwzx r31,r8,r7
  r31 = guest::LoadU32(uint32_t(r8) + uint32_t(r7));
  // add r4,r11,r10
  r4 = r11 + r10;
  // li r11,2
  r11 = uint64_t(int64_t(2));
  // mr r3,r30
  r3 = r30;
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // li r11,3
  r11 = uint64_t(int64_t(3));
  // stw r11,84(r1)
  guest::StoreU32(uint32_t(r1) + 84, uint32_t(r11));
  // bl 0x825a7410
  // (left out: dead in C++)
  { const lifted::Result o = game::memcpy_825A7410(LIFTED_ARGS(0x822159B8, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // mr r3,r30
  r3 = r30;
  // lfs f1,2612(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r11) + 2612);
  f1 = double(temp.f32);
  // bl 0x82212118
  // (left out: dead in C++)
  { const lifted::Result o = game::HudCurve::Eval(LIFTED_ARGS(0x822159C8, r31)); r3 = o.r3; f1 = o.f1; }
  // rlwinm r11,r29,2,0,29
  r11 = __builtin_rotateleft64(uint32_t(r29) | (r29 << 32), 2) & 0xFFFFFFFC;
  // addi r10,r1,80
  r10 = uint64_t(int64_t(int64_t(r1) + 80));
  // li r5,8
  r5 = uint64_t(int64_t(8));
  // mr r3,r27
  r3 = r27;
  // lwzx r4,r11,r10
  r4 = guest::LoadU32(uint32_t(r11) + uint32_t(r10));
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x822159E0, r31)); r3 = o.r3; f1 = o.f1; }
  // stw r31,108(r3)
  schema::UiMovie(uint32_t(r3)).store_at(108, 4, uint32_t(r31));
  // addi r1,r1,496
  r1 = uint64_t(int64_t(int64_t(r1) + 496));
  // b 0x825a6ed0
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_82215C68: lifted from generated/ by lift.py.
uint64_t f82215C68(uint64_t r1, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_82215C68 (lifted)");
  uint64_t r3 = 0, r4 = 0, r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r31 = 0;
  double f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // stw r12,-8(r1)
  guest::StoreU32(uint32_t(r1) + -8, uint32_t(r12));
  // stwu r1,-96(r1)
  ea = -96 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,15
  r11 = uint64_t(int64_t(15));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x82215C8C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // lwz r3,0(r3)
  r3 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x82215C9C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,0
  r11 = uint64_t(int64_t(0));
  // stw r11,80(r3)
  schema::UiMovie(uint32_t(r3)).store_at(80, 4, uint32_t(r11));
  // addi r1,r1,96
  r1 = uint64_t(int64_t(int64_t(r1) + 96));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // blr
  return r3;
}

// sub_82215CB8: lifted from generated/ by lift.py.
uint64_t f82215CB8(uint64_t r1, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_82215CB8 (lifted)");
  uint64_t r3 = 0, r4 = 0, r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r31 = 0;
  double f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // stw r12,-8(r1)
  guest::StoreU32(uint32_t(r1) + -8, uint32_t(r12));
  // stwu r1,-96(r1)
  ea = -96 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,15
  r11 = uint64_t(int64_t(15));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x82215CDC, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // lwz r3,0(r3)
  r3 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x82215CEC, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,0
  r11 = uint64_t(int64_t(0));
  // stw r11,80(r3)
  schema::UiMovie(uint32_t(r3)).store_at(80, 4, uint32_t(r11));
  // addi r1,r1,96
  r1 = uint64_t(int64_t(int64_t(r1) + 96));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // blr
  return r3;
}

// sub_82215E58: lifted from generated/ by lift.py.
lifted::Result f82215E58(uint64_t r1, uint64_t r13, uint64_t r4, uint64_t r5, double f1) {
  ITC_NATIVE_RUNNING("sub_82215E58 (lifted)");
  uint64_t r3 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r24 = 0, r25 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f0 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0, f31 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t ca = 0, so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e78
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stfd f31,-80(r1)
  lifted::ScalarFloatMode();
  guest::StoreU64(uint32_t(r1) + -80, std::bit_cast<uint64_t>(f31));
  // stwu r1,-176(r1)
  ea = -176 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r30,r4
  r30 = r4;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,15
  r11 = uint64_t(int64_t(15));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // mr r31,r5
  r31 = r5;
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x82215E88, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,2
  r11 = uint64_t(int64_t(2));
  // lwz r25,0(r3)
  r25 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmplwi cr6,r31,999
  cr6 = lifted::Compare<uint32_t>(uint32_t(r31), 999, so);
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // li r11,3
  r11 = uint64_t(int64_t(3));
  // stw r11,84(r1)
  guest::StoreU32(uint32_t(r1) + 84, uint32_t(r11));
  // bgt cr6,0x82215f54
  if (cr6.gt) goto loc_82215F54;
  // rlwinm r11,r30,2,0,29
  r11 = __builtin_rotateleft64(uint32_t(r30) | (r30 << 32), 2) & 0xFFFFFFFC;
  // addi r10,r1,80
  r10 = uint64_t(int64_t(int64_t(r1) + 80));
  // li r5,2
  r5 = uint64_t(int64_t(2));
  // mr r3,r25
  r3 = r25;
  // lwzx r26,r11,r10
  r26 = guest::LoadU32(uint32_t(r11) + uint32_t(r10));
  // mr r4,r26
  r4 = r26;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x82215EC0, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r28,r3
  r28 = r3;
  // lwz r11,104(r28)
  r11 = uint32_t(schema::UiMovie(uint32_t(r28)).load_at(104, 4));
  // addic. r30,r11,-1
  ca = uint32_t(r11) > 0;
  r30 = uint64_t(int64_t(int64_t(r11) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r30), 0, so);
  // blt 0x82215f54
  if (cr0.lt) goto loc_82215F54;
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // li r24,10
  r24 = uint64_t(int64_t(10));
  // lfd f31,-2264(r11)
  lifted::ScalarFloatMode();
  f31 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r11) + -2264)));
loc_82215EDC:
  // lwz r11,100(r28)
  r11 = uint32_t(schema::UiMovie(uint32_t(r28)).load_at(100, 4));
  // divw r10,r31,r24
  r10 = uint32_t((int32_t(r24) && !(int32_t(r31) == INT32_MIN && int32_t(r24) == -1)) ? int32_t(r31) / int32_t(r24) : 0);
  // mr r4,r26
  r4 = r26;
  // add r5,r11,r30
  r5 = r11 + r30;
  // mulli r11,r10,10
  r11 = uint64_t(int64_t(static_cast<int64_t>(r10 * static_cast<uint64_t>(10))));
  // mr r3,r25
  r3 = r25;
  // subf r29,r11,r31
  r29 = r31 - r11;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x82215EFC, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r27,r3
  r27 = r3;
  // cmpwi cr6,r29,0
  cr6 = lifted::Compare<int32_t>(int32_t(r29), 0, so);
  // bne cr6,0x82215f40
  if (!cr6.eq) goto loc_82215F40;
  // lwz r11,104(r28)
  r11 = uint32_t(schema::UiMovie(uint32_t(r28)).load_at(104, 4));
  // subf r11,r30,r11
  r11 = r11 - r30;
  // addic. r4,r11,-1
  ca = uint32_t(r11) > 0;
  r4 = uint64_t(int64_t(int64_t(r11) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r4), 0, so);
  // ble 0x82215f40
  if (!cr0.gt) goto loc_82215F40;
  // fmr f1,f31
  lifted::ScalarFloatMode();
  f1 = f31;
  // bl 0x82213c40
  // (left out: dead in C++)
  { const lifted::Result o = game::PowInt(LIFTED_ARGS(0x82215F20, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r11,r1,80
  r11 = uint64_t(int64_t(int64_t(r1) + 80));
  // fctiwz f0,f1
  lifted::ScalarFloatMode();
  f0 = std::bit_cast<double>(uint64_t(int64_t(std::isnan(f1) ? int64_t(0x80000000U) : (f1 >= double(INT_MAX)) ? INT_MAX : simde_mm_cvttsd_si32(simde_mm_load_sd(&f1)))));
  // stfiwx f0,0,r11
  guest::StoreU32(uint32_t(r11), uint32_t(std::bit_cast<uint64_t>(f0)));
  // lwz r11,80(r1)
  r11 = guest::LoadU32(uint32_t(r1) + 80);
  // cmpw cr6,r31,r11
  cr6 = lifted::Compare<int32_t>(int32_t(r31), int32_t(r11), so);
  // bge cr6,0x82215f40
  if (!cr6.lt) goto loc_82215F40;
  // li r11,0
  r11 = uint64_t(int64_t(0));
  // b 0x82215f48
  goto loc_82215F48;
loc_82215F40:
  // addi r11,r29,1
  r11 = uint64_t(int64_t(int64_t(r29) + 1));
  // divw r31,r31,r24
  r31 = uint32_t((int32_t(r24) && !(int32_t(r31) == INT32_MIN && int32_t(r24) == -1)) ? int32_t(r31) / int32_t(r24) : 0);
loc_82215F48:
  // stw r11,108(r27)
  schema::UiMovie(uint32_t(r27)).store_at(108, 4, uint32_t(r11));
  // addic. r30,r30,-1
  ca = uint32_t(r30) > 0;
  r30 = uint64_t(int64_t(int64_t(r30) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r30), 0, so);
  // bge 0x82215edc
  if (!cr0.lt) goto loc_82215EDC;
loc_82215F54:
  // addi r1,r1,176
  r1 = uint64_t(int64_t(int64_t(r1) + 176));
  // lfd f31,-80(r1)
  lifted::ScalarFloatMode();
  f31 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + -80)));
  // b 0x825a6ec8
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_82215F60: lifted from generated/ by lift.py.
uint64_t f82215F60(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, double f1) {
  ITC_NATIVE_RUNNING("sub_82215F60 (lifted)");
  uint64_t r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r30 = 0, r31 = 0;
  double f0 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Temp temp{};
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // stw r12,-8(r1)
  guest::StoreU32(uint32_t(r1) + -8, uint32_t(r12));
  // std r30,-24(r1)
  guest::StoreU64(uint32_t(r1) + -24, r30);
  // std r31,-16(r1)
  guest::StoreU64(uint32_t(r1) + -16, r31);
  // stwu r1,-112(r1)
  ea = -112 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // mr r31,r4
  r31 = r4;
  // mulli r11,r31,124
  r11 = uint64_t(int64_t(static_cast<int64_t>(r31 * static_cast<uint64_t>(124))));
  // add r30,r11,r3
  r30 = r11 + r3;
  // mr r3,r30
  r3 = r30;
  // bl 0x82212118
  // (left out: dead in C++)
  { const lifted::Result o = game::HudCurve::Eval(LIFTED_ARGS(0x82215F88, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,15
  r11 = uint64_t(int64_t(15));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x82215FA0, r31)); r3 = o.r3; f1 = o.f1; }
  // li r9,2
  r9 = uint64_t(int64_t(2));
  // lwz r3,0(r3)
  r3 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // rlwinm r11,r31,2,0,29
  r11 = __builtin_rotateleft64(uint32_t(r31) | (r31 << 32), 2) & 0xFFFFFFFC;
  // addi r10,r1,80
  r10 = uint64_t(int64_t(int64_t(r1) + 80));
  // li r5,7
  r5 = uint64_t(int64_t(7));
  // stw r9,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r9));
  // li r9,3
  r9 = uint64_t(int64_t(3));
  // stw r9,84(r1)
  guest::StoreU32(uint32_t(r1) + 84, uint32_t(r9));
  // lwzx r4,r11,r10
  r4 = guest::LoadU32(uint32_t(r11) + uint32_t(r10));
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x82215FC8, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // lfs f13,100(r30)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r30) + 100);
  f13 = double(temp.f32);
  // lfs f0,-2272(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -2272);
  f0 = double(temp.f32);
  // fadds f0,f13,f0
  f0 = double(float(f13 + f0));
  // stfs f0,36(r3)
  temp.f32 = float(f0);
  schema::UiMovie(uint32_t(r3)).set_texture_count_bits(temp.u32);
  // addi r1,r1,112
  r1 = uint64_t(int64_t(int64_t(r1) + 112));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // ld r30,-24(r1)
  r30 = guest::LoadU64(uint32_t(r1) + -24);
  // ld r31,-16(r1)
  r31 = guest::LoadU64(uint32_t(r1) + -16);
  // blr
  return r3;
}

// sub_82215FF8: lifted from generated/ by lift.py.
uint64_t f82215FF8(uint64_t r1, uint64_t r13, uint64_t r4, uint64_t r5) {
  ITC_NATIVE_RUNNING("sub_82215FF8 (lifted)");
  uint64_t r3 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r30 = 0, r31 = 0;
  double f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // stw r12,-8(r1)
  guest::StoreU32(uint32_t(r1) + -8, uint32_t(r12));
  // std r30,-24(r1)
  guest::StoreU64(uint32_t(r1) + -24, r30);
  // std r31,-16(r1)
  guest::StoreU64(uint32_t(r1) + -16, r31);
  // stwu r1,-112(r1)
  ea = -112 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r30,r4
  r30 = r4;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,15
  r11 = uint64_t(int64_t(15));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // mr r31,r5
  r31 = r5;
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8221602C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r9,2
  r9 = uint64_t(int64_t(2));
  // lwz r3,0(r3)
  r3 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // rlwinm r11,r30,2,0,29
  r11 = __builtin_rotateleft64(uint32_t(r30) | (r30 << 32), 2) & 0xFFFFFFFC;
  // addi r10,r1,80
  r10 = uint64_t(int64_t(int64_t(r1) + 80));
  // li r5,4
  r5 = uint64_t(int64_t(4));
  // stw r9,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r9));
  // li r9,3
  r9 = uint64_t(int64_t(3));
  // stw r9,84(r1)
  guest::StoreU32(uint32_t(r1) + 84, uint32_t(r9));
  // lwzx r4,r11,r10
  r4 = guest::LoadU32(uint32_t(r11) + uint32_t(r10));
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x82216054, r31)); r3 = o.r3; f1 = o.f1; }
  // cmpwi cr6,r31,0
  cr6 = lifted::Compare<int32_t>(int32_t(r31), 0, so);
  // ble cr6,0x82216074
  if (!cr6.gt) goto loc_82216074;
  // cmpwi cr6,r31,6
  cr6 = lifted::Compare<int32_t>(int32_t(r31), 6, so);
  // bne cr6,0x8221606c
  if (!cr6.eq) goto loc_8221606C;
  // li r11,7
  r11 = uint64_t(int64_t(7));
  // b 0x82216080
  goto loc_82216080;
loc_8221606C:
  // addi r11,r31,-1
  r11 = uint64_t(int64_t(int64_t(r31) + -1));
  // b 0x82216080
  goto loc_82216080;
loc_82216074:
  // li r11,5
  r11 = uint64_t(int64_t(5));
  // beq cr6,0x82216080
  if (cr6.eq) goto loc_82216080;
  // li r11,6
  r11 = uint64_t(int64_t(6));
loc_82216080:
  // stw r11,108(r3)
  schema::UiMovie(uint32_t(r3)).store_at(108, 4, uint32_t(r11));
  // addi r1,r1,112
  r1 = uint64_t(int64_t(int64_t(r1) + 112));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // ld r30,-24(r1)
  r30 = guest::LoadU64(uint32_t(r1) + -24);
  // ld r31,-16(r1)
  r31 = guest::LoadU64(uint32_t(r1) + -16);
  // blr
  return r3;
}

// sub_822160A0: lifted from generated/ by lift.py.
uint64_t f822160A0(uint64_t r1, uint64_t r13, uint64_t r4, uint64_t r5) {
  ITC_NATIVE_RUNNING("sub_822160A0 (lifted)");
  uint64_t r3 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r30 = 0, r31 = 0;
  double f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // stw r12,-8(r1)
  guest::StoreU32(uint32_t(r1) + -8, uint32_t(r12));
  // std r30,-24(r1)
  guest::StoreU64(uint32_t(r1) + -24, r30);
  // std r31,-16(r1)
  guest::StoreU64(uint32_t(r1) + -16, r31);
  // stwu r1,-112(r1)
  ea = -112 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r31,r4
  r31 = r4;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,15
  r11 = uint64_t(int64_t(15));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // mr r30,r5
  r30 = r5;
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x822160D4, r31)); r3 = o.r3; f1 = o.f1; }
  // li r9,2
  r9 = uint64_t(int64_t(2));
  // lwz r3,0(r3)
  r3 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // rlwinm r11,r31,2,0,29
  r11 = __builtin_rotateleft64(uint32_t(r31) | (r31 << 32), 2) & 0xFFFFFFFC;
  // addi r10,r1,80
  r10 = uint64_t(int64_t(int64_t(r1) + 80));
  // li r5,6
  r5 = uint64_t(int64_t(6));
  // stw r9,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r9));
  // li r9,3
  r9 = uint64_t(int64_t(3));
  // stw r9,84(r1)
  guest::StoreU32(uint32_t(r1) + 84, uint32_t(r9));
  // lwzx r4,r11,r10
  r4 = guest::LoadU32(uint32_t(r11) + uint32_t(r10));
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x822160FC, r31)); r3 = o.r3; f1 = o.f1; }
  // stw r30,80(r3)
  schema::UiMovie(uint32_t(r3)).store_at(80, 4, uint32_t(r30));
  // addi r1,r1,112
  r1 = uint64_t(int64_t(int64_t(r1) + 112));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // ld r30,-24(r1)
  r30 = guest::LoadU64(uint32_t(r1) + -24);
  // ld r31,-16(r1)
  r31 = guest::LoadU64(uint32_t(r1) + -16);
  // blr
  return r3;
}

// sub_82216118: lifted from generated/ by lift.py.
uint64_t f82216118(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, double f1) {
  ITC_NATIVE_RUNNING("sub_82216118 (lifted)");
  uint64_t r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r30 = 0, r31 = 0;
  double f0 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0, f31 = 0.0;
  lifted::Cr cr6;
  lifted::Temp temp{};
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // stw r12,-8(r1)
  guest::StoreU32(uint32_t(r1) + -8, uint32_t(r12));
  // std r30,-24(r1)
  guest::StoreU64(uint32_t(r1) + -24, r30);
  // std r31,-16(r1)
  guest::StoreU64(uint32_t(r1) + -16, r31);
  // stfd f31,-32(r1)
  lifted::ScalarFloatMode();
  guest::StoreU64(uint32_t(r1) + -32, std::bit_cast<uint64_t>(f31));
  // stwu r1,-128(r1)
  ea = -128 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // fmr f31,f1
  f31 = f1;
  // mr r30,r3
  r30 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,15
  r11 = uint64_t(int64_t(15));
  // mr r31,r4
  r31 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x82216154, r31)); r3 = o.r3; f1 = o.f1; }
  // mulli r11,r31,124
  r11 = uint64_t(int64_t(static_cast<int64_t>(r31 * static_cast<uint64_t>(124))));
  // lwz r3,0(r3)
  r3 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // rlwinm r10,r31,2,0,29
  r10 = __builtin_rotateleft64(uint32_t(r31) | (r31 << 32), 2) & 0xFFFFFFFC;
  // add r31,r11,r30
  r31 = r11 + r30;
  // li r11,2
  r11 = uint64_t(int64_t(2));
  // addi r9,r1,80
  r9 = uint64_t(int64_t(int64_t(r1) + 80));
  // li r5,13
  r5 = uint64_t(int64_t(13));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // li r11,3
  r11 = uint64_t(int64_t(3));
  // stw r11,84(r1)
  guest::StoreU32(uint32_t(r1) + 84, uint32_t(r11));
  // lwzx r4,r10,r9
  r4 = guest::LoadU32(uint32_t(r10) + uint32_t(r9));
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x82216184, r31)); r3 = o.r3; f1 = o.f1; }
  // lfs f0,120(r31)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r31) + 120);
  f0 = double(temp.f32);
  // stfs f31,112(r31)
  temp.f32 = float(f31);
  guest::StoreU32(uint32_t(r31) + 112, temp.u32);
  // fcmpu cr6,f31,f0
  cr6 = lifted::CompareFloat(f31, f0);
  // bgt cr6,0x822161a0
  if (cr6.gt) goto loc_822161A0;
  // li r11,0
  r11 = uint64_t(int64_t(0));
  // stw r11,80(r3)
  schema::UiMovie(uint32_t(r3)).store_at(80, 4, uint32_t(r11));
  // b 0x822161b0
  goto loc_822161B0;
loc_822161A0:
  // lfs f13,116(r31)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r31) + 116);
  f13 = double(temp.f32);
  // fsubs f0,f13,f0
  f0 = double(float(f13 - f0));
  // fdivs f0,f31,f0
  f0 = double(float(f31 / f0));
  // stfs f0,28(r3)
  temp.f32 = float(f0);
  schema::UiMovie(uint32_t(r3)).set_textures_bits(temp.u32);
loc_822161B0:
  // addi r1,r1,128
  r1 = uint64_t(int64_t(int64_t(r1) + 128));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // lfd f31,-32(r1)
  lifted::ScalarFloatMode();
  f31 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + -32)));
  // ld r30,-24(r1)
  r30 = guest::LoadU64(uint32_t(r1) + -24);
  // ld r31,-16(r1)
  r31 = guest::LoadU64(uint32_t(r1) + -16);
  // blr
  return r3;
}

// sub_822161D0: lifted from generated/ by lift.py.
lifted::Result f822161D0(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5, uint64_t r7, double f1) {
  ITC_NATIVE_RUNNING("sub_822161D0 (lifted)");
  uint64_t r6 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r23 = 0, r24 = 0, r25 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f0 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t so = 0;
  lifted::Temp temp{};
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e74
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-176(r1)
  ea = -176 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r27,r3
  r27 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,15
  r11 = uint64_t(int64_t(15));
  // mr r29,r4
  r29 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // mr r26,r5
  r26 = r5;
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x82216200, r31)); r3 = o.r3; f1 = o.f1; }
  // mulli r11,r29,40
  r11 = uint64_t(int64_t(static_cast<int64_t>(r29 * static_cast<uint64_t>(40))));
  // lwz r30,0(r3)
  r30 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // add r11,r11,r27
  r11 = r11 + r27;
  // li r28,0
  r28 = uint64_t(int64_t(0));
  // li r24,1
  r24 = uint64_t(int64_t(1));
  // addi r31,r11,248
  r31 = uint64_t(int64_t(int64_t(r11) + 248));
  // li r11,7
  r11 = uint64_t(int64_t(7));
  // stw r28,88(r1)
  guest::StoreU32(uint32_t(r1) + 88, uint32_t(r28));
  // stw r24,92(r1)
  guest::StoreU32(uint32_t(r1) + 92, uint32_t(r24));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // li r11,8
  r11 = uint64_t(int64_t(8));
  // stw r28,32(r31)
  guest::StoreU32(uint32_t(r31) + 32, uint32_t(r28));
  // stw r11,84(r1)
  guest::StoreU32(uint32_t(r1) + 84, uint32_t(r11));
  // lwz r11,36(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 36);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8221625c
  if (!cr6.eq) goto loc_8221625C;
  // mr r4,r29
  r4 = r29;
  // mr r3,r27
  r3 = r27;
  // bl 0x82215820
  // (left out: dead in C++)
  { const lifted::Result o = game::RaceHud::Touching(LIFTED_ARGS(0x8221624C, r31)); r3 = o.r3; f1 = o.f1; }
  // cmpwi r3,0
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  // beq 0x8221625c
  if (cr0.eq) goto loc_8221625C;
  // mr r3,r31
  r3 = r31;
  // bl 0x82212100
  // (left out: dead in C++)
  game::HudBar::Snap(r3);
loc_8221625C:
  // mr r4,r26
  r4 = r26;
  // mr r3,r31
  r3 = r31;
  // bl 0x82211fb8
  // (left out: dead in C++)
  { const lifted::Result o = game::HudBar::Step(LIFTED_ARGS(0x82216268, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r11,r1,80
  r11 = uint64_t(int64_t(int64_t(r1) + 80));
  // rlwinm r25,r29,2,0,29
  r25 = __builtin_rotateleft64(uint32_t(r29) | (r29 << 32), 2) & 0xFFFFFFFC;
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // mr r3,r30
  r3 = r30;
  // lwzx r5,r25,r11
  r5 = guest::LoadU32(uint32_t(r25) + uint32_t(r11));
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x82216280, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r29,r3
  r29 = r3;
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // mr r3,r30
  r3 = r30;
  // lwz r11,100(r29)
  r11 = uint32_t(schema::UiMovie(uint32_t(r29)).load_at(100, 4));
  // addi r5,r11,2
  r5 = uint64_t(int64_t(int64_t(r11) + 2));
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x82216298, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,100(r29)
  r11 = uint32_t(schema::UiMovie(uint32_t(r29)).load_at(100, 4));
  // mr r27,r3
  r27 = r3;
  // addi r5,r11,4
  r5 = uint64_t(int64_t(int64_t(r11) + 4));
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // mr r3,r30
  r3 = r30;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x822162B0, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,100(r29)
  r11 = uint32_t(schema::UiMovie(uint32_t(r29)).load_at(100, 4));
  // mr r26,r3
  r26 = r3;
  // addi r5,r11,3
  r5 = uint64_t(int64_t(int64_t(r11) + 3));
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // mr r3,r30
  r3 = r30;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x822162C8, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,100(r29)
  r11 = uint32_t(schema::UiMovie(uint32_t(r29)).load_at(100, 4));
  // mr r23,r3
  r23 = r3;
  // addi r5,r11,5
  r5 = uint64_t(int64_t(int64_t(r11) + 5));
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // mr r3,r30
  r3 = r30;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x822162E0, r31)); r3 = o.r3; f1 = o.f1; }
  // lfs f13,24(r31)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r31) + 24);
  f13 = double(temp.f32);
  // lfs f0,16(r31)
  temp.u32 = guest::LoadU32(uint32_t(r31) + 16);
  f0 = double(temp.f32);
  // mr r29,r3
  r29 = r3;
  // fcmpu cr6,f13,f0
  cr6 = lifted::CompareFloat(f13, f0);
  // bgt cr6,0x82216320
  if (cr6.gt) goto loc_82216320;
  // stw r28,80(r27)
  schema::UiMovie(uint32_t(r27)).store_at(80, 4, uint32_t(r28));
  // stw r28,80(r26)
  schema::UiMovie(uint32_t(r26)).store_at(80, 4, uint32_t(r28));
  // stw r28,80(r29)
  schema::UiMovie(uint32_t(r29)).store_at(80, 4, uint32_t(r28));
  // lwz r11,32(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 32);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // beq cr6,0x8221636c
  if (cr6.eq) goto loc_8221636C;
  // addi r11,r1,88
  r11 = uint64_t(int64_t(int64_t(r1) + 88));
  // mr r3,r30
  r3 = r30;
  // lwzx r4,r25,r11
  r4 = guest::LoadU32(uint32_t(r25) + uint32_t(r11));
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8221631C, r31)); r3 = o.r3; f1 = o.f1; }
  // b 0x8221636c
  goto loc_8221636C;
loc_82216320:
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // lfs f12,20(r31)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r31) + 20);
  f12 = double(temp.f32);
  // lfd f0,-2248(r11)
  f0 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r11) + -2248)));
  // fmul f0,f12,f0
  f0 = f12 * f0;
  // fcmpu cr6,f13,f0
  cr6 = lifted::CompareFloat(f13, f0);
  // bgt cr6,0x8221634c
  if (cr6.gt) goto loc_8221634C;
  // stw r28,80(r27)
  schema::UiMovie(uint32_t(r27)).store_at(80, 4, uint32_t(r28));
  // stw r28,80(r26)
  schema::UiMovie(uint32_t(r26)).store_at(80, 4, uint32_t(r28));
  // stw r24,80(r29)
  schema::UiMovie(uint32_t(r29)).store_at(80, 4, uint32_t(r24));
  // stw r24,32(r31)
  guest::StoreU32(uint32_t(r31) + 32, uint32_t(r24));
  // b 0x8221636c
  goto loc_8221636C;
loc_8221634C:
  // lwz r11,28(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 28);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // beq cr6,0x82216360
  if (cr6.eq) goto loc_82216360;
  // stw r28,80(r27)
  schema::UiMovie(uint32_t(r27)).store_at(80, 4, uint32_t(r28));
  // b 0x82216364
  goto loc_82216364;
loc_82216360:
  // stw r24,80(r27)
  schema::UiMovie(uint32_t(r27)).store_at(80, 4, uint32_t(r24));
loc_82216364:
  // stw r24,80(r26)
  schema::UiMovie(uint32_t(r26)).store_at(80, 4, uint32_t(r24));
  // stw r28,80(r29)
  schema::UiMovie(uint32_t(r29)).store_at(80, 4, uint32_t(r28));
loc_8221636C:
  // lwz r11,36(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 36);
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // bne cr6,0x82216380
  if (!cr6.eq) goto loc_82216380;
  // stw r24,80(r23)
  schema::UiMovie(uint32_t(r23)).store_at(80, 4, uint32_t(r24));
  // b 0x82216384
  goto loc_82216384;
loc_82216380:
  // stw r28,80(r23)
  schema::UiMovie(uint32_t(r23)).store_at(80, 4, uint32_t(r28));
loc_82216384:
  // lfs f11,20(r31)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r31) + 20);
  f11 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // lfs f13,16(r31)
  temp.u32 = guest::LoadU32(uint32_t(r31) + 16);
  f13 = double(temp.f32);
  // fsubs f13,f11,f13
  f13 = double(float(f11 - f13));
  // lfs f12,0(r31)
  temp.u32 = guest::LoadU32(uint32_t(r31) + 0);
  f12 = double(temp.f32);
  // lfs f0,-2256(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -2256);
  f0 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // fdivs f13,f12,f13
  f13 = double(float(f12 / f13));
  // stfs f13,28(r26)
  temp.f32 = float(f13);
  schema::UiMovie(uint32_t(r26)).set_textures_bits(temp.u32);
  // lfs f12,16(r31)
  temp.u32 = guest::LoadU32(uint32_t(r31) + 16);
  f12 = double(temp.f32);
  // lfs f13,20(r31)
  temp.u32 = guest::LoadU32(uint32_t(r31) + 20);
  f13 = double(temp.f32);
  // fsubs f13,f13,f12
  f13 = double(float(f13 - f12));
  // lfs f12,0(r31)
  temp.u32 = guest::LoadU32(uint32_t(r31) + 0);
  f12 = double(temp.f32);
  // fdivs f13,f12,f13
  f13 = double(float(f12 / f13));
  // stfs f13,28(r27)
  temp.f32 = float(f13);
  schema::UiMovie(uint32_t(r27)).set_textures_bits(temp.u32);
  // lfs f12,0(r31)
  temp.u32 = guest::LoadU32(uint32_t(r31) + 0);
  f12 = double(temp.f32);
  // lfs f13,8(r31)
  temp.u32 = guest::LoadU32(uint32_t(r31) + 8);
  f13 = double(temp.f32);
  // fsubs f13,f13,f12
  f13 = double(float(f13 - f12));
  // lfs f11,20(r31)
  temp.u32 = guest::LoadU32(uint32_t(r31) + 20);
  f11 = double(temp.f32);
  // lfs f12,16(r31)
  temp.u32 = guest::LoadU32(uint32_t(r31) + 16);
  f12 = double(temp.f32);
  // fsubs f12,f11,f12
  f12 = double(float(f11 - f12));
  // fdivs f13,f13,f12
  f13 = double(float(f13 / f12));
  // stfs f13,28(r23)
  temp.f32 = float(f13);
  schema::UiMovie(uint32_t(r23)).set_textures_bits(temp.u32);
  // lfs f12,16(r31)
  temp.u32 = guest::LoadU32(uint32_t(r31) + 16);
  f12 = double(temp.f32);
  // lfs f13,20(r31)
  temp.u32 = guest::LoadU32(uint32_t(r31) + 20);
  f13 = double(temp.f32);
  // fsubs f13,f13,f12
  f13 = double(float(f13 - f12));
  // lfs f12,0(r31)
  temp.u32 = guest::LoadU32(uint32_t(r31) + 0);
  f12 = double(temp.f32);
  // fdivs f13,f12,f13
  f13 = double(float(f12 / f13));
  // stfs f13,28(r29)
  temp.f32 = float(f13);
  schema::UiMovie(uint32_t(r29)).set_textures_bits(temp.u32);
  // lfs f12,16(r31)
  temp.u32 = guest::LoadU32(uint32_t(r31) + 16);
  f12 = double(temp.f32);
  // lfs f13,20(r31)
  temp.u32 = guest::LoadU32(uint32_t(r31) + 20);
  f13 = double(temp.f32);
  // fsubs f13,f13,f12
  f13 = double(float(f13 - f12));
  // lfs f12,8(r31)
  temp.u32 = guest::LoadU32(uint32_t(r31) + 8);
  f12 = double(temp.f32);
  // lfs f11,12(r27)
  temp.u32 = schema::UiMovie(uint32_t(r27)).texture_set_bits();
  f11 = double(temp.f32);
  // fdivs f12,f12,f13
  f12 = double(float(f12 / f13));
  // lfs f13,2608(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 2608);
  f13 = double(temp.f32);
  // fsubs f13,f13,f12
  f13 = double(float(f13 - f12));
  // fmadds f0,f13,f0,f11
  f0 = ((base::Fmadds(f13, f0, f11)));
  // stfs f0,12(r23)
  temp.f32 = float(f0);
  schema::UiMovie(uint32_t(r23)).set_texture_set_bits(temp.u32);
  // addi r1,r1,176
  r1 = uint64_t(int64_t(int64_t(r1) + 176));
  // b 0x825a6ec4
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_82216428: lifted from generated/ by lift.py.
uint64_t f82216428(uint64_t r1, uint64_t r13, uint64_t r4, uint64_t r5) {
  ITC_NATIVE_RUNNING("sub_82216428 (lifted)");
  uint64_t r3 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r25 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t ca = 0, so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e7c
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-160(r1)
  ea = -160 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r30,r4
  r30 = r4;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,15
  r11 = uint64_t(int64_t(15));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // mr r31,r5
  r31 = r5;
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x82216454, r31)); r3 = o.r3; f1 = o.f1; }
  // li r9,32
  r9 = uint64_t(int64_t(32));
  // lwz r26,0(r31)
  r26 = guest::LoadU32(schema::SplitHudTime(uint32_t(r31)).packed_address());
  // lis r11,59
  r11 = uint64_t(int64_t(3866624));
  // lwz r27,0(r3)
  r27 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // rlwinm r10,r26,0,1,15
  r10 = __builtin_rotateleft64(uint32_t(r26) | (r26 << 32), 0) & 0x7FFF0000;
  // cmplw cr6,r10,r11
  cr6 = lifted::Compare<uint32_t>(uint32_t(r10), uint32_t(r11), so);
  // stw r9,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r9));
  // li r9,49
  r9 = uint64_t(int64_t(49));
  // stw r9,84(r1)
  guest::StoreU32(uint32_t(r1) + 84, uint32_t(r9));
  // ble cr6,0x82216488
  if (!cr6.gt) goto loc_82216488;
  // lis r11,59
  r11 = uint64_t(int64_t(3866624));
  // ori r11,r11,61415
  r11 = r11 | 61415;
  // rlwimi r26,r11,0,1,31
  r26 = (__builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 0) & 0x7FFFFFFF) | (r26 & 0xFFFFFFFF80000000);
loc_82216488:
  // rlwinm r31,r26,16,17,31
  r31 = __builtin_rotateleft64(uint32_t(r26) | (r26 << 32), 16) & 0x7FFF;
  // cmpwi cr6,r31,59
  cr6 = lifted::Compare<int32_t>(int32_t(r31), 59, so);
  // ble cr6,0x82216498
  if (!cr6.gt) goto loc_82216498;
  // li r31,59
  r31 = uint64_t(int64_t(59));
loc_82216498:
  // rlwinm r11,r30,2,0,29
  r11 = __builtin_rotateleft64(uint32_t(r30) | (r30 << 32), 2) & 0xFFFFFFFC;
  // addi r10,r1,80
  r10 = uint64_t(int64_t(int64_t(r1) + 80));
  // li r29,1
  r29 = uint64_t(int64_t(1));
  // li r30,10
  r30 = uint64_t(int64_t(10));
  // lwzx r28,r11,r10
  r28 = guest::LoadU32(uint32_t(r11) + uint32_t(r10));
loc_822164AC:
  // divw r11,r31,r30
  r11 = uint32_t((int32_t(r30) && !(int32_t(r31) == INT32_MIN && int32_t(r30) == -1)) ? int32_t(r31) / int32_t(r30) : 0);
  // add r5,r28,r29
  r5 = r28 + r29;
  // mulli r11,r11,10
  r11 = uint64_t(int64_t(static_cast<int64_t>(r11 * static_cast<uint64_t>(10))));
  // subf r11,r11,r31
  r11 = r31 - r11;
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // mr r3,r27
  r3 = r27;
  // addi r25,r11,1
  r25 = uint64_t(int64_t(int64_t(r11) + 1));
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x822164CC, r31)); r3 = o.r3; f1 = o.f1; }
  // addic. r29,r29,-1
  ca = uint32_t(r29) > 0;
  r29 = uint64_t(int64_t(int64_t(r29) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r29), 0, so);
  // divw r31,r31,r30
  r31 = uint32_t((int32_t(r30) && !(int32_t(r31) == INT32_MIN && int32_t(r30) == -1)) ? int32_t(r31) / int32_t(r30) : 0);
  // stw r25,108(r3)
  schema::UiMovie(uint32_t(r3)).store_at(108, 4, uint32_t(r25));
  // bge 0x822164ac
  if (!cr0.lt) goto loc_822164AC;
  // rlwinm r31,r26,22,26,31
  r31 = __builtin_rotateleft64(uint32_t(r26) | (r26 << 32), 22) & 0x3F;
  // cmpwi cr6,r31,59
  cr6 = lifted::Compare<int32_t>(int32_t(r31), 59, so);
  // ble cr6,0x822164ec
  if (!cr6.gt) goto loc_822164EC;
  // li r31,59
  r31 = uint64_t(int64_t(59));
loc_822164EC:
  // li r29,3
  r29 = uint64_t(int64_t(3));
loc_822164F0:
  // divw r11,r31,r30
  r11 = uint32_t((int32_t(r30) && !(int32_t(r31) == INT32_MIN && int32_t(r30) == -1)) ? int32_t(r31) / int32_t(r30) : 0);
  // add r5,r28,r29
  r5 = r28 + r29;
  // mulli r11,r11,10
  r11 = uint64_t(int64_t(static_cast<int64_t>(r11 * static_cast<uint64_t>(10))));
  // subf r11,r11,r31
  r11 = r31 - r11;
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // mr r3,r27
  r3 = r27;
  // addi r25,r11,1
  r25 = uint64_t(int64_t(int64_t(r11) + 1));
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x82216510, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r29,r29,-1
  r29 = uint64_t(int64_t(int64_t(r29) + -1));
  // divw r31,r31,r30
  r31 = uint32_t((int32_t(r30) && !(int32_t(r31) == INT32_MIN && int32_t(r30) == -1)) ? int32_t(r31) / int32_t(r30) : 0);
  // stw r25,108(r3)
  schema::UiMovie(uint32_t(r3)).store_at(108, 4, uint32_t(r25));
  // cmpwi cr6,r29,2
  cr6 = lifted::Compare<int32_t>(int32_t(r29), 2, so);
  // bge cr6,0x822164f0
  if (!cr6.lt) goto loc_822164F0;
  // clrlwi r31,r26,22
  r31 = uint32_t(r26) & 0x3FF;
  // cmpwi cr6,r31,999
  cr6 = lifted::Compare<int32_t>(int32_t(r31), 999, so);
  // ble cr6,0x82216534
  if (!cr6.gt) goto loc_82216534;
  // li r31,999
  r31 = uint64_t(int64_t(999));
loc_82216534:
  // li r29,6
  r29 = uint64_t(int64_t(6));
loc_82216538:
  // divw r11,r31,r30
  r11 = uint32_t((int32_t(r30) && !(int32_t(r31) == INT32_MIN && int32_t(r30) == -1)) ? int32_t(r31) / int32_t(r30) : 0);
  // add r5,r28,r29
  r5 = r28 + r29;
  // mulli r11,r11,10
  r11 = uint64_t(int64_t(static_cast<int64_t>(r11 * static_cast<uint64_t>(10))));
  // subf r11,r11,r31
  r11 = r31 - r11;
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // mr r3,r27
  r3 = r27;
  // addi r26,r11,1
  r26 = uint64_t(int64_t(int64_t(r11) + 1));
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x82216558, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r29,r29,-1
  r29 = uint64_t(int64_t(int64_t(r29) + -1));
  // divw r31,r31,r30
  r31 = uint32_t((int32_t(r30) && !(int32_t(r31) == INT32_MIN && int32_t(r30) == -1)) ? int32_t(r31) / int32_t(r30) : 0);
  // stw r26,108(r3)
  schema::UiMovie(uint32_t(r3)).store_at(108, 4, uint32_t(r26));
  // cmpwi cr6,r29,4
  cr6 = lifted::Compare<int32_t>(int32_t(r29), 4, so);
  // bge cr6,0x82216538
  if (!cr6.lt) goto loc_82216538;
  // addi r1,r1,160
  r1 = uint64_t(int64_t(int64_t(r1) + 160));
  // b 0x825a6ecc
  // (left out: dead in C++)
  return r3;
}

// sub_82216578: lifted from generated/ by lift.py.
lifted::Result f82216578(uint64_t r1, uint64_t r13, uint64_t r4, double f1) {
  ITC_NATIVE_RUNNING("sub_82216578 (lifted)");
  uint64_t r3 = 0, r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r24 = 0, r25 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f0 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0, f31 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t ca = 0, so = 0;
  lifted::Temp temp{};
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e78
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stfd f31,-80(r1)
  lifted::ScalarFloatMode();
  guest::StoreU64(uint32_t(r1) + -80, std::bit_cast<uint64_t>(f31));
  // stwu r1,-176(r1)
  ea = -176 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // mr r31,r4
  r31 = r4;
  // lfs f0,2612(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 2612);
  f0 = double(temp.f32);
  // fcmpu cr6,f1,f0
  cr6 = lifted::CompareFloat(f1, f0);
  // bge cr6,0x822165a0
  if (!cr6.lt) goto loc_822165A0;
  // fmr f1,f0
  f1 = f0;
loc_822165A0:
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // lfs f0,-2240(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r11) + -2240);
  f0 = double(temp.f32);
  // fcmpu cr6,f1,f0
  cr6 = lifted::CompareFloat(f1, f0);
  // ble cr6,0x822165b4
  if (!cr6.gt) goto loc_822165B4;
  // fmr f1,f0
  f1 = f0;
loc_822165B4:
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // fctiwz f12,f1
  lifted::ScalarFloatMode();
  f12 = std::bit_cast<double>(uint64_t(int64_t(std::isnan(f1) ? int64_t(0x80000000U) : (f1 >= double(INT_MAX)) ? INT_MAX : simde_mm_cvttsd_si32(simde_mm_load_sd(&f1)))));
  // addi r10,r1,88
  r10 = uint64_t(int64_t(int64_t(r1) + 88));
  // li r25,10
  r25 = uint64_t(int64_t(10));
  // lfs f0,8152(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 8152);
  f0 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // fmuls f13,f1,f0
  f13 = double(float(f1 * f0));
  // stfiwx f12,0,r10
  guest::StoreU32(uint32_t(r10), uint32_t(std::bit_cast<uint64_t>(f12)));
  // lfs f0,10764(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 10764);
  f0 = double(temp.f32);
  // addi r11,r1,80
  r11 = uint64_t(int64_t(int64_t(r1) + 80));
  // fmuls f0,f1,f0
  f0 = double(float(f1 * f0));
  // fctiwz f13,f13
  f13 = std::bit_cast<double>(uint64_t(int64_t(std::isnan(f13) ? int64_t(0x80000000U) : (f13 >= double(INT_MAX)) ? INT_MAX : simde_mm_cvttsd_si32(simde_mm_load_sd(&f13)))));
  // stfiwx f13,0,r11
  guest::StoreU32(uint32_t(r11), uint32_t(std::bit_cast<uint64_t>(f13)));
  // fctiwz f0,f0
  f0 = std::bit_cast<double>(uint64_t(int64_t(std::isnan(f0) ? int64_t(0x80000000U) : (f0 >= double(INT_MAX)) ? INT_MAX : simde_mm_cvttsd_si32(simde_mm_load_sd(&f0)))));
  // lwz r11,80(r1)
  r11 = guest::LoadU32(uint32_t(r1) + 80);
  // addi r10,r1,80
  r10 = uint64_t(int64_t(int64_t(r1) + 80));
  // divw r9,r11,r25
  r9 = uint32_t((int32_t(r25) && !(int32_t(r11) == INT32_MIN && int32_t(r25) == -1)) ? int32_t(r11) / int32_t(r25) : 0);
  // mulli r9,r9,10
  r9 = uint64_t(int64_t(static_cast<int64_t>(r9 * static_cast<uint64_t>(10))));
  // stfiwx f0,0,r10
  guest::StoreU32(uint32_t(r10), uint32_t(std::bit_cast<uint64_t>(f0)));
  // subf r24,r9,r11
  r24 = r11 - r9;
  // lwz r11,80(r1)
  r11 = guest::LoadU32(uint32_t(r1) + 80);
  // divw r10,r11,r25
  r10 = uint32_t((int32_t(r25) && !(int32_t(r11) == INT32_MIN && int32_t(r25) == -1)) ? int32_t(r11) / int32_t(r25) : 0);
  // mulli r10,r10,10
  r10 = uint64_t(int64_t(static_cast<int64_t>(r10 * static_cast<uint64_t>(10))));
  // subf. r11,r10,r11
  r11 = r11 - r10;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // ble 0x82216634
  if (!cr0.gt) goto loc_82216634;
  // addi r24,r24,1
  r24 = uint64_t(int64_t(int64_t(r24) + 1));
  // cmpwi cr6,r24,10
  cr6 = lifted::Compare<int32_t>(int32_t(r24), 10, so);
  // bne cr6,0x82216634
  if (!cr6.eq) goto loc_82216634;
  // lwz r11,88(r1)
  r11 = guest::LoadU32(uint32_t(r1) + 88);
  // li r24,0
  r24 = uint64_t(int64_t(0));
  // addi r28,r11,1
  r28 = uint64_t(int64_t(int64_t(r11) + 1));
  // b 0x82216638
  goto loc_82216638;
loc_82216634:
  // lwz r28,88(r1)
  r28 = guest::LoadU32(uint32_t(r1) + 88);
loc_82216638:
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // addi r4,r1,88
  r4 = uint64_t(int64_t(int64_t(r1) + 88));
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,15
  r11 = uint64_t(int64_t(15));
  // stw r11,88(r1)
  guest::StoreU32(uint32_t(r1) + 88, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x82216650, r31)); r3 = o.r3; f1 = o.f1; }
  // li r9,27
  r9 = uint64_t(int64_t(27));
  // lwz r26,0(r3)
  r26 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // rlwinm r11,r31,2,0,29
  r11 = __builtin_rotateleft64(uint32_t(r31) | (r31 << 32), 2) & 0xFFFFFFFC;
  // addi r10,r1,88
  r10 = uint64_t(int64_t(int64_t(r1) + 88));
  // li r31,2
  r31 = uint64_t(int64_t(2));
  // stw r9,88(r1)
  guest::StoreU32(uint32_t(r1) + 88, uint32_t(r9));
  // li r9,44
  r9 = uint64_t(int64_t(44));
  // stw r9,92(r1)
  guest::StoreU32(uint32_t(r1) + 92, uint32_t(r9));
  // lwzx r27,r11,r10
  r27 = guest::LoadU32(uint32_t(r11) + uint32_t(r10));
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // lfd f31,-2264(r11)
  lifted::ScalarFloatMode();
  f31 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r11) + -2264)));
loc_8221667C:
  // add r5,r27,r31
  r5 = r27 + r31;
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // mr r3,r26
  r3 = r26;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8221668C, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r29,r3
  r29 = r3;
  // cmpwi cr6,r31,2
  cr6 = lifted::Compare<int32_t>(int32_t(r31), 2, so);
  // bne cr6,0x822166a0
  if (!cr6.eq) goto loc_822166A0;
  // addi r11,r24,1
  r11 = uint64_t(int64_t(int64_t(r24) + 1));
  // b 0x822166ec
  goto loc_822166EC;
loc_822166A0:
  // divw r11,r28,r25
  r11 = uint32_t((int32_t(r25) && !(int32_t(r28) == INT32_MIN && int32_t(r25) == -1)) ? int32_t(r28) / int32_t(r25) : 0);
  // mulli r11,r11,10
  r11 = uint64_t(int64_t(static_cast<int64_t>(r11 * static_cast<uint64_t>(10))));
  // subf. r30,r11,r28
  r30 = r28 - r11;
  cr0 = lifted::Compare<int32_t>(int32_t(r30), 0, so);
  // bne 0x822166e4
  if (!cr0.eq) goto loc_822166E4;
  // subfic r4,r31,1
  ca = uint32_t(r31) <= 1;
  r4 = static_cast<uint64_t>(1) - r31;
  // cmpwi r4,0
  cr0 = lifted::Compare<int32_t>(int32_t(r4), 0, so);
  // ble 0x822166e4
  if (!cr0.gt) goto loc_822166E4;
  // fmr f1,f31
  lifted::ScalarFloatMode();
  f1 = f31;
  // bl 0x82213c40
  // (left out: dead in C++)
  { const lifted::Result o = game::PowInt(LIFTED_ARGS(0x822166C4, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r11,r1,80
  r11 = uint64_t(int64_t(int64_t(r1) + 80));
  // fctiwz f0,f1
  lifted::ScalarFloatMode();
  f0 = std::bit_cast<double>(uint64_t(int64_t(std::isnan(f1) ? int64_t(0x80000000U) : (f1 >= double(INT_MAX)) ? INT_MAX : simde_mm_cvttsd_si32(simde_mm_load_sd(&f1)))));
  // stfiwx f0,0,r11
  guest::StoreU32(uint32_t(r11), uint32_t(std::bit_cast<uint64_t>(f0)));
  // lwz r11,80(r1)
  r11 = guest::LoadU32(uint32_t(r1) + 80);
  // cmpw cr6,r28,r11
  cr6 = lifted::Compare<int32_t>(int32_t(r28), int32_t(r11), so);
  // bge cr6,0x822166e4
  if (!cr6.lt) goto loc_822166E4;
  // li r11,0
  r11 = uint64_t(int64_t(0));
  // b 0x822166ec
  goto loc_822166EC;
loc_822166E4:
  // addi r11,r30,1
  r11 = uint64_t(int64_t(int64_t(r30) + 1));
  // divw r28,r28,r25
  r28 = uint32_t((int32_t(r25) && !(int32_t(r28) == INT32_MIN && int32_t(r25) == -1)) ? int32_t(r28) / int32_t(r25) : 0);
loc_822166EC:
  // stw r11,108(r29)
  schema::UiMovie(uint32_t(r29)).store_at(108, 4, uint32_t(r11));
  // addic. r31,r31,-1
  ca = uint32_t(r31) > 0;
  r31 = uint64_t(int64_t(int64_t(r31) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r31), 0, so);
  // bge 0x8221667c
  if (!cr0.lt) goto loc_8221667C;
  // addi r1,r1,176
  r1 = uint64_t(int64_t(int64_t(r1) + 176));
  // lfd f31,-80(r1)
  lifted::ScalarFloatMode();
  f31 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + -80)));
  // b 0x825a6ec8
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_82216708: lifted from generated/ by lift.py.
lifted::Result f82216708(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5, uint64_t r7, double f1) {
  ITC_NATIVE_RUNNING("sub_82216708 (lifted)");
  uint64_t r6 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e80
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-160(r1)
  ea = -160 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r27,r3
  r27 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,15
  r11 = uint64_t(int64_t(15));
  // mr r29,r4
  r29 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // mr r30,r5
  r30 = r5;
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x82216738, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,11
  r11 = uint64_t(int64_t(11));
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmpwi cr6,r30,0
  cr6 = lifted::Compare<int32_t>(int32_t(r30), 0, so);
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // mr r3,r31
  r3 = r31;
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // li r11,14
  r11 = uint64_t(int64_t(14));
  // stw r11,84(r1)
  guest::StoreU32(uint32_t(r1) + 84, uint32_t(r11));
  // li r11,2
  r11 = uint64_t(int64_t(2));
  // stw r11,88(r1)
  guest::StoreU32(uint32_t(r1) + 88, uint32_t(r11));
  // li r11,4
  r11 = uint64_t(int64_t(4));
  // stw r11,92(r1)
  guest::StoreU32(uint32_t(r1) + 92, uint32_t(r11));
  // blt cr6,0x822167f0
  if (cr6.lt) goto loc_822167F0;
  // addi r11,r1,80
  r11 = uint64_t(int64_t(int64_t(r1) + 80));
  // rlwinm r28,r29,2,0,29
  r28 = __builtin_rotateleft64(uint32_t(r29) | (r29 << 32), 2) & 0xFFFFFFFC;
  // lwzx r5,r28,r11
  r5 = guest::LoadU32(uint32_t(r28) + uint32_t(r11));
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8221677C, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r11,r29,82
  r11 = uint64_t(int64_t(int64_t(r29) + 82));
  // rlwinm r26,r11,2,0,29
  r26 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 2) & 0xFFFFFFFC;
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,80(r3)
  schema::UiMovie(uint32_t(r3)).store_at(80, 4, uint32_t(r11));
  // lwzx r11,r26,r27
  r11 = guest::LoadU32(uint32_t(r26) + uint32_t(r27));
  // cmpw cr6,r11,r30
  cr6 = lifted::Compare<int32_t>(int32_t(r11), int32_t(r30), so);
  // beq cr6,0x82216808
  if (cr6.eq) goto loc_82216808;
  // addi r11,r1,88
  r11 = uint64_t(int64_t(int64_t(r1) + 88));
  // li r29,0
  r29 = uint64_t(int64_t(0));
  // lwzx r28,r28,r11
  r28 = guest::LoadU32(uint32_t(r28) + uint32_t(r11));
loc_822167A4:
  // add r4,r28,r29
  r4 = r28 + r29;
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x822167B0, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r29,r29,1
  r29 = uint64_t(int64_t(int64_t(r29) + 1));
  // cmpwi cr6,r29,2
  cr6 = lifted::Compare<int32_t>(int32_t(r29), 2, so);
  // blt cr6,0x822167a4
  if (cr6.lt) goto loc_822167A4;
  // add r29,r28,r30
  r29 = r28 + r30;
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // mr r4,r29
  r4 = r29;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x822167DC, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r29
  r4 = r29;
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dde0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopNamed(LIFTED_ARGS(0x822167E8, r31)); r3 = o.r3; f1 = o.f1; }
  // stwx r30,r26,r27
  guest::StoreU32(uint32_t(r26) + uint32_t(r27), uint32_t(r30));
  // b 0x82216808
  goto loc_82216808;
loc_822167F0:
  // rlwinm r11,r29,2,0,29
  r11 = __builtin_rotateleft64(uint32_t(r29) | (r29 << 32), 2) & 0xFFFFFFFC;
  // addi r10,r1,80
  r10 = uint64_t(int64_t(int64_t(r1) + 80));
  // lwzx r5,r11,r10
  r5 = guest::LoadU32(uint32_t(r11) + uint32_t(r10));
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x82216800, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,0
  r11 = uint64_t(int64_t(0));
  // stw r11,80(r3)
  schema::UiMovie(uint32_t(r3)).store_at(80, 4, uint32_t(r11));
loc_82216808:
  // addi r1,r1,160
  r1 = uint64_t(int64_t(int64_t(r1) + 160));
  // b 0x825a6ed0
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_82216830: lifted from generated/ by lift.py.
uint64_t f82216830(uint64_t r1, uint64_t r13, uint64_t r3) {
  ITC_NATIVE_RUNNING("sub_82216830 (lifted)");
  uint64_t r11 = 0;
  double f1 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  // lwz r11,340(r3)
  r11 = schema::RaceHudAt656(uint32_t(r3)).unknown_340_bits();
  // cmplwi cr6,r11,1
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 1, so);
  // blt cr6,0x82216844
  if (cr6.lt) goto loc_82216844;
  // bnelr cr6
  if (!cr6.eq) return r3;
  // b 0x82215cb8
  r3 = f82215CB8(r1, r13);
  return r3;
loc_82216844:
  // b 0x82215c68
  r3 = f82215C68(r1, r13);
  return r3;
}

// sub_82216850: lifted from generated/ by lift.py.
lifted::Result f82216850(uint64_t r1, uint64_t r13, uint64_t r3) {
  ITC_NATIVE_RUNNING("sub_82216850 (lifted)");
  uint64_t r4 = 0, r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f0 = 0.0, f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0, f31 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  lifted::Temp temp{};
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e8c
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stfd f31,-40(r1)
  lifted::ScalarFloatMode();
  guest::StoreU64(uint32_t(r1) + -40, std::bit_cast<uint64_t>(f31));
  // stwu r1,-128(r1)
  ea = -128 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // mr r29,r3
  r29 = r3;
  // li r31,0
  r31 = uint64_t(int64_t(0));
  // lfd f31,-23280(r11)
  f31 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r11) + -23280)));
loc_82216870:
  // mr r3,r31
  r3 = r31;
  // bl 0x820c0468
  // (left out: dead in C++)
  { const lifted::Result o = game::Vehicle::Get(LIFTED_ARGS(0x82216878, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r30,r3
  r30 = r3;
  // bl 0x820c0128
  // (left out: dead in C++)
  { const lifted::Result o = game::Vehicle::GetSpeedKmh(LIFTED_ARGS(0x82216880, r31)); r3 = o.r3; f1 = o.f1; }
  // fmul f0,f1,f31
  lifted::ScalarFloatMode();
  f0 = f1 * f31;
  // addi r11,r1,80
  r11 = uint64_t(int64_t(int64_t(r1) + 80));
  // mr r4,r31
  r4 = r31;
  // mr r3,r29
  r3 = r29;
  // frsp f0,f0
  f0 = double(float(f0));
  // fctiwz f0,f0
  f0 = std::bit_cast<double>(uint64_t(int64_t(std::isnan(f0) ? int64_t(0x80000000U) : (f0 >= double(INT_MAX)) ? INT_MAX : simde_mm_cvttsd_si32(simde_mm_load_sd(&f0)))));
  // stfiwx f0,0,r11
  guest::StoreU32(uint32_t(r11), uint32_t(std::bit_cast<uint64_t>(f0)));
  // lwz r5,80(r1)
  r5 = guest::LoadU32(uint32_t(r1) + 80);
  // bl 0x82215e58
  // (left out: dead in C++)
  { const lifted::Result o = f82215E58(r1, r13, r4, r5, f1); r3 = o.r3; f1 = o.f1; }
  // mr r4,r31
  r4 = r31;
  // lwz r5,2252(r30)
  r5 = guest::LoadU32(schema::Vehicle(uint32_t(r30)).gear_address());
  // mr r3,r29
  r3 = r29;
  // bl 0x82215ff8
  // (left out: dead in C++)
  r3 = f82215FF8(r1, r13, r4, r5);
  // mr r3,r30
  r3 = r30;
  // bl 0x820c0140
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e820C0140(LIFTED_ARGS(0x822168BC, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r31
  r4 = r31;
  // mr r3,r29
  r3 = r29;
  // bl 0x82215f60
  // (left out: dead in C++)
  r3 = f82215F60(r1, r13, r3, r4, f1);
  // mr r4,r31
  r4 = r31;
  // mr r3,r29
  r3 = r29;
  // lfs f1,2420(r30)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(schema::Vehicle(uint32_t(r30)).nitrous_value_address());
  f1 = double(temp.f32);
  // bl 0x82216118
  // (left out: dead in C++)
  r3 = f82216118(r1, r13, r3, r4, f1);
  // lwz r11,5712(r30)
  r11 = guest::LoadU32(schema::Vehicle(uint32_t(r30)).car_address());
  // mr r4,r31
  r4 = r31;
  // mr r3,r29
  r3 = r29;
  // lwz r5,3892(r11)
  r5 = guest::LoadU32(schema::RacerResultsRecord(uint32_t(r11)).route_address());
  // bl 0x822160a0
  // (left out: dead in C++)
  r3 = f822160A0(r1, r13, r4, r5);
  // addi r31,r31,1
  r31 = uint64_t(int64_t(int64_t(r31) + 1));
  // cmpwi cr6,r31,2
  cr6 = lifted::Compare<int32_t>(int32_t(r31), 2, so);
  // blt cr6,0x82216870
  if (cr6.lt) goto loc_82216870;
  // addi r1,r1,128
  r1 = uint64_t(int64_t(int64_t(r1) + 128));
  // lfd f31,-40(r1)
  lifted::ScalarFloatMode();
  f31 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + -40)));
  // b 0x825a6edc
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_82216908: lifted from generated/ by lift.py.
lifted::Result f82216908(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r7, double f1) {
  ITC_NATIVE_RUNNING("sub_82216908 (lifted)");
  uint64_t r4 = 0, r5 = 0, r11 = 0, r12 = 0, r29 = 0, r30 = 0, r31 = 0;
  lifted::Cr cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e8c
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-112(r1)
  ea = -112 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // mr r29,r3
  r29 = r3;
  // li r30,0
  r30 = uint64_t(int64_t(0));
  // li r31,0
  r31 = uint64_t(int64_t(0));
loc_82216920:
  // lwz r11,344(r29)
  r11 = schema::SplitHud(uint32_t(r29)).results_bits();
  // mr r4,r30
  r4 = r30;
  // mr r3,r29
  r3 = r29;
  // add r11,r11,r31
  r11 = r11 + r31;
  // lwz r5,788(r11)
  r5 = guest::LoadU32(schema::RacerResultsRecord(uint32_t(r11)).e0_sp_address());
  // bl 0x822161d0
  // (left out: dead in C++)
  { const lifted::Result o = f822161D0(r1, r13, r3, r4, r5, r7, f1); r3 = o.r3; f1 = o.f1; }
  // addi r31,r31,972
  r31 = uint64_t(int64_t(int64_t(r31) + 972));
  // addi r30,r30,1
  r30 = uint64_t(int64_t(int64_t(r30) + 1));
  // cmpwi cr6,r31,1944
  cr6 = lifted::Compare<int32_t>(int32_t(r31), 1944, so);
  // blt cr6,0x82216920
  if (cr6.lt) goto loc_82216920;
  // addi r1,r1,112
  r1 = uint64_t(int64_t(int64_t(r1) + 112));
  // b 0x825a6edc
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_82216950: lifted from generated/ by lift.py.
lifted::Result f82216950(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r7) {
  ITC_NATIVE_RUNNING("sub_82216950 (lifted)");
  uint64_t r4 = 0, r5 = 0, r6 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f0 = 0.0, f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0, f29 = 0.0, f30 = 0.0, f31 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  lifted::Temp temp{};
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e8c
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stfd f29,-56(r1)
  lifted::ScalarFloatMode();
  guest::StoreU64(uint32_t(r1) + -56, std::bit_cast<uint64_t>(f29));
  // stfd f30,-48(r1)
  guest::StoreU64(uint32_t(r1) + -48, std::bit_cast<uint64_t>(f30));
  // stfd f31,-40(r1)
  guest::StoreU64(uint32_t(r1) + -40, std::bit_cast<uint64_t>(f31));
  // stwu r1,-144(r1)
  ea = -144 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // mr r30,r3
  r30 = r3;
  // lwz r11,344(r30)
  r11 = schema::SplitHud(uint32_t(r30)).results_bits();
  // lwz r3,3932(r11)
  r3 = guest::LoadU32(schema::RacerResultsRecord(uint32_t(r11)).ticks_address());
  // bl 0x82101760
  // (left out: dead in C++)
  { const lifted::Result o = game::RaceTime::FromTicks(LIFTED_ARGS(0x82216978, r31)); r3 = o.r3; f1 = o.f1; }
  // li r31,0
  r31 = uint64_t(int64_t(0));
  // stw r3,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r3));
loc_82216980:
  // addi r5,r1,80
  r5 = uint64_t(int64_t(int64_t(r1) + 80));
  // mr r4,r31
  r4 = r31;
  // mr r3,r30
  r3 = r30;
  // bl 0x82216428
  // (left out: dead in C++)
  r3 = f82216428(r1, r13, r4, r5);
  // addi r31,r31,1
  r31 = uint64_t(int64_t(int64_t(r31) + 1));
  // cmpwi cr6,r31,2
  cr6 = lifted::Compare<int32_t>(int32_t(r31), 2, so);
  // blt cr6,0x82216980
  if (cr6.lt) goto loc_82216980;
  // lis r11,-32146
  r11 = uint64_t(int64_t(-2106720256));
  // lis r10,-32255
  r10 = uint64_t(int64_t(-2113863680));
  // li r29,0
  r29 = uint64_t(int64_t(0));
  // li r31,0
  r31 = uint64_t(int64_t(0));
  // lwz r11,-32024(r11)
  r11 = guest::LoadU32(uint32_t(r11) + -32024);
  // lfd f30,-23280(r10)
  lifted::ScalarFloatMode();
  f30 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r10) + -23280)));
  // lfs f29,7156(r11)
  temp.u32 = guest::LoadU32(schema::RaceProgressPart(uint32_t(r11)).unknown_7156_address());
  f29 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // lfs f31,10712(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 10712);
  f31 = double(temp.f32);
loc_822169C0:
  // lwz r11,344(r30)
  r11 = schema::SplitHud(uint32_t(r30)).results_bits();
  // mr r4,r29
  r4 = r29;
  // mr r3,r30
  r3 = r30;
  // add r11,r31,r11
  r11 = r31 + r11;
  // lfs f0,828(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(schema::RacerResultsRecord(uint32_t(r11)).e0_route_distance_address());
  f0 = double(temp.f32);
  // fsubs f0,f29,f0
  f0 = double(float(f29 - f0));
  // fmuls f0,f0,f31
  f0 = double(float(f0 * f31));
  // fmul f0,f0,f30
  f0 = f0 * f30;
  // frsp f1,f0
  f1 = double(float(f0));
  // bl 0x82216578
  // (left out: dead in C++)
  { const lifted::Result o = f82216578(r1, r13, r4, f1); r3 = o.r3; f1 = o.f1; }
  // addi r31,r31,972
  r31 = uint64_t(int64_t(int64_t(r31) + 972));
  // addi r29,r29,1
  r29 = uint64_t(int64_t(int64_t(r29) + 1));
  // cmpwi cr6,r31,1944
  cr6 = lifted::Compare<int32_t>(int32_t(r31), 1944, so);
  // blt cr6,0x822169c0
  if (cr6.lt) goto loc_822169C0;
  // li r29,0
  r29 = uint64_t(int64_t(0));
  // li r31,0
  r31 = uint64_t(int64_t(0));
loc_82216A00:
  // lwz r11,344(r30)
  r11 = schema::SplitHud(uint32_t(r30)).results_bits();
  // mr r4,r29
  r4 = r29;
  // mr r3,r30
  r3 = r30;
  // add r11,r31,r11
  r11 = r31 + r11;
  // lwz r5,12(r11)
  r5 = guest::LoadU32(schema::RacerResultsRecord(uint32_t(r11)).e0_place_address());
  // bl 0x82216708
  // (left out: dead in C++)
  { const lifted::Result o = f82216708(r1, r13, r3, r4, r5, r7, f1); r3 = o.r3; f1 = o.f1; }
  // addi r31,r31,972
  r31 = uint64_t(int64_t(int64_t(r31) + 972));
  // addi r29,r29,1
  r29 = uint64_t(int64_t(int64_t(r29) + 1));
  // cmpwi cr6,r31,1944
  cr6 = lifted::Compare<int32_t>(int32_t(r31), 1944, so);
  // blt cr6,0x82216a00
  if (cr6.lt) goto loc_82216A00;
  // addi r1,r1,144
  r1 = uint64_t(int64_t(int64_t(r1) + 144));
  // lfd f29,-56(r1)
  lifted::ScalarFloatMode();
  f29 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + -56)));
  // lfd f30,-48(r1)
  f30 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + -48)));
  // lfd f31,-40(r1)
  f31 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + -40)));
  // b 0x825a6edc
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_82216A40: lifted from generated/ by lift.py.
lifted::Result f82216A40(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r7, double f1) {
  ITC_NATIVE_RUNNING("sub_82216A40 (lifted)");
  uint64_t r11 = 0;
  lifted::Cr cr6;
  uint8_t so = 0;
  // lwz r11,340(r3)
  r11 = schema::SplitHud(uint32_t(r3)).mode_bits();
  // cmplwi cr6,r11,1
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 1, so);
  // blt cr6,0x82216a54
  if (cr6.lt) goto loc_82216A54;
  // bnelr cr6
  if (!cr6.eq) return {r3, f1};
  // b 0x82216950
  { const lifted::Result o = f82216950(r1, r13, r3, r7); r3 = o.r3; f1 = o.f1; }
  return {r3, f1};
loc_82216A54:
  // b 0x82216908
  { const lifted::Result o = f82216908(r1, r13, r3, r7, f1); r3 = o.r3; f1 = o.f1; }
  return {r3, f1};
}

// sub_8225DF98: lifted from generated/ by lift.py.
void f8225DF98() {
  ITC_NATIVE_RUNNING("sub_8225DF98 (lifted)");
  uint64_t r9 = 0, r10 = 0, r11 = 0;
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // li r9,3
  r9 = uint64_t(int64_t(3));
  // lwz r10,24808(r11)
  r10 = guest::LoadU32(uint32_t(r11) + 24808);
  // stw r9,8(r10)
  guest::StoreU32(uint32_t(r10) + 8, uint32_t(r9));
  // lwz r11,24808(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24808);
  // stw r9,12(r11)
  guest::StoreU32(uint32_t(r11) + 12, uint32_t(r9));
  // blr
  return;
}

// sub_8225DFB8: lifted from generated/ by lift.py.
void f8225DFB8() {
  ITC_NATIVE_RUNNING("sub_8225DFB8 (lifted)");
  uint64_t r8 = 0, r9 = 0, r10 = 0, r11 = 0;
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // li r9,0
  r9 = uint64_t(int64_t(0));
  // li r8,-1
  r8 = uint64_t(int64_t(-1));
  // lwz r10,24808(r11)
  r10 = guest::LoadU32(uint32_t(r11) + 24808);
  // stw r9,8(r10)
  guest::StoreU32(uint32_t(r10) + 8, uint32_t(r9));
  // lwz r11,24808(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24808);
  // stw r8,12(r11)
  guest::StoreU32(uint32_t(r11) + 12, uint32_t(r8));
  // blr
  return;
}

// sub_8225E268: lifted from generated/ by lift.py.
void f8225E268(uint64_t r3) {
  ITC_NATIVE_RUNNING("sub_8225E268 (lifted)");
  uint64_t r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0;
  lifted::Cr cr0, cr6;
  uint8_t so = 0;
  // lwz r11,9608(r3)
  r11 = guest::LoadU32(uint32_t(r3) + 9608);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // beq cr6,0x8225e2e8
  if (cr6.eq) goto loc_8225E2E8;
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // li r9,4
  r9 = uint64_t(int64_t(4));
  // lwz r11,24808(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24808);
  // lwz r11,0(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 0);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // lwz r11,24800(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24800);
  // lwz r10,0(r11)
  r10 = guest::LoadU32(uint32_t(r11) + 0);
  // cmpwi r10,0
  cr0 = lifted::Compare<int32_t>(int32_t(r10), 0, so);
  // beq cr6,0x8225e2bc
  if (cr6.eq) goto loc_8225E2BC;
  // beq 0x8225e2a4
  if (cr0.eq) goto loc_8225E2A4;
  // stw r10,8(r11)
  guest::StoreU32(uint32_t(r11) + 8, uint32_t(r10));
loc_8225E2A4:
  // li r10,1
  r10 = uint64_t(int64_t(1));
  // stw r9,12(r11)
  guest::StoreU32(uint32_t(r11) + 12, uint32_t(r9));
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // stw r10,16(r11)
  guest::StoreU32(uint32_t(r11) + 16, uint32_t(r10));
  // stw r8,4(r11)
  guest::StoreU32(uint32_t(r11) + 4, uint32_t(r8));
  // b 0x8225e2d8
  goto loc_8225E2D8;
loc_8225E2BC:
  // beq 0x8225e2c4
  if (cr0.eq) goto loc_8225E2C4;
  // stw r10,8(r11)
  guest::StoreU32(uint32_t(r11) + 8, uint32_t(r10));
loc_8225E2C4:
  // li r10,0
  r10 = uint64_t(int64_t(0));
  // li r8,1
  r8 = uint64_t(int64_t(1));
  // stw r10,12(r11)
  guest::StoreU32(uint32_t(r11) + 12, uint32_t(r10));
  // stw r8,16(r11)
  guest::StoreU32(uint32_t(r11) + 16, uint32_t(r8));
  // stw r10,4(r11)
  guest::StoreU32(uint32_t(r11) + 4, uint32_t(r10));
loc_8225E2D8:
  // li r7,-1
  r7 = uint64_t(int64_t(-1));
  // stw r7,0(r11)
  guest::StoreU32(uint32_t(r11) + 0, uint32_t(r7));
  // stw r9,9604(r3)
  guest::StoreU32(uint32_t(r3) + 9604, uint32_t(r9));
  // blr
  return;
loc_8225E2E8:
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,9604(r3)
  guest::StoreU32(uint32_t(r3) + 9604, uint32_t(r11));
  // blr
  return;
}

// sub_8225E2F8: lifted from generated/ by lift.py.
void f8225E2F8(uint64_t r4) {
  ITC_NATIVE_RUNNING("sub_8225E2F8 (lifted)");
  uint64_t r11 = 0;
  // li r11,8
  r11 = uint64_t(int64_t(8));
  // stw r11,9604(r4)
  guest::StoreU32(uint32_t(r4) + 9604, uint32_t(r11));
  // blr
  return;
}

// sub_8225E308: lifted from generated/ by lift.py.
uint64_t f8225E308(uint64_t r1, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8225E308 (lifted)");
  uint64_t r3 = 0, r4 = 0, r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r31 = 0;
  double f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // stw r12,-8(r1)
  guest::StoreU32(uint32_t(r1) + -8, uint32_t(r12));
  // stwu r1,-96(r1)
  ea = -96 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r8,-32127
  r8 = uint64_t(int64_t(-2105475072));
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // lwz r10,24808(r8)
  r10 = guest::LoadU32(uint32_t(r8) + 24808);
  // lwz r11,24800(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24800);
  // lwz r9,8(r10)
  r9 = guest::LoadU32(uint32_t(r10) + 8);
  // lwz r7,0(r11)
  r7 = guest::LoadU32(uint32_t(r11) + 0);
  // lwz r6,12(r10)
  r6 = guest::LoadU32(uint32_t(r10) + 12);
  // cmpw cr6,r9,r7
  cr6 = lifted::Compare<int32_t>(int32_t(r9), int32_t(r7), so);
  // beq cr6,0x8225e33c
  if (cr6.eq) goto loc_8225E33C;
  // stw r7,8(r11)
  guest::StoreU32(uint32_t(r11) + 8, uint32_t(r7));
loc_8225E33C:
  // li r10,-1
  r10 = uint64_t(int64_t(-1));
  // cmpwi cr6,r6,-1
  cr6 = lifted::Compare<int32_t>(int32_t(r6), -1, so);
  // stw r10,16(r11)
  guest::StoreU32(uint32_t(r11) + 16, uint32_t(r10));
  // bne cr6,0x8225e358
  if (!cr6.eq) goto loc_8225E358;
  // stw r9,0(r11)
  guest::StoreU32(uint32_t(r11) + 0, uint32_t(r9));
  // stw r10,12(r11)
  guest::StoreU32(uint32_t(r11) + 12, uint32_t(r10));
  // b 0x8225e364
  goto loc_8225E364;
loc_8225E358:
  // stw r6,12(r11)
  guest::StoreU32(uint32_t(r11) + 12, uint32_t(r6));
  // stw r9,4(r11)
  guest::StoreU32(uint32_t(r11) + 4, uint32_t(r9));
  // stw r10,0(r11)
  guest::StoreU32(uint32_t(r11) + 0, uint32_t(r10));
loc_8225E364:
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // lwz r11,24808(r8)
  r11 = guest::LoadU32(uint32_t(r8) + 24808);
  // stw r10,8(r11)
  guest::StoreU32(uint32_t(r11) + 8, uint32_t(r10));
  // li r11,32
  r11 = uint64_t(int64_t(32));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // lwz r11,24808(r8)
  r11 = guest::LoadU32(uint32_t(r8) + 24808);
  // stw r10,12(r11)
  guest::StoreU32(uint32_t(r11) + 12, uint32_t(r10));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8225E38C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // lwz r3,0(r3)
  r3 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // bl 0x8211ac48
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::HideNode(LIFTED_ARGS(0x8225E39C, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r1,r1,96
  r1 = uint64_t(int64_t(int64_t(r1) + 96));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // blr
  return r3;
}

// sub_8225E3B0: lifted from generated/ by lift.py.
lifted::Result f8225E3B0(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_8225E3B0 (lifted)");
  uint64_t r4 = 0, r5 = 0, r11 = 0, r12 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // stw r12,-8(r1)
  guest::StoreU32(uint32_t(r1) + -8, uint32_t(r12));
  // std r31,-16(r1)
  guest::StoreU64(uint32_t(r1) + -16, r31);
  // stwu r1,-112(r1)
  ea = -112 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r31,r3
  r31 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,32
  r11 = uint64_t(int64_t(32));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8225E3DC, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r3,0(r3)
  r3 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // bl 0x8211dff8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishAll(LIFTED_ARGS(0x8225E3E4, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,9616(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 9616);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // beq cr6,0x8225e400
  if (cr6.eq) goto loc_8225E400;
  // li r3,32
  r3 = uint64_t(int64_t(32));
  // bl 0x8211e258
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Delete(LIFTED_ARGS(0x8225E3F8, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,0
  r11 = uint64_t(int64_t(0));
  // stw r11,9608(r31)
  guest::StoreU32(uint32_t(r31) + 9608, uint32_t(r11));
loc_8225E400:
  // addi r1,r1,112
  r1 = uint64_t(int64_t(int64_t(r1) + 112));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // ld r31,-16(r1)
  r31 = guest::LoadU64(uint32_t(r1) + -16);
  // blr
  return {r3, f1};
}

// sub_8225E418: lifted from generated/ by lift.py.
lifted::Result f8225E418(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, double f1) {
  ITC_NATIVE_RUNNING("sub_8225E418 (lifted)");
  uint64_t r5 = 0, r10 = 0, r11 = 0, r12 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // stw r12,-8(r1)
  guest::StoreU32(uint32_t(r1) + -8, uint32_t(r12));
  // std r30,-24(r1)
  guest::StoreU64(uint32_t(r1) + -24, r30);
  // std r31,-16(r1)
  guest::StoreU64(uint32_t(r1) + -16, r31);
  // stwu r1,-112(r1)
  ea = -112 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // mr r31,r3
  r31 = r3;
  // mr r30,r4
  r30 = r4;
  // lwz r11,24804(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24804);
  // lwz r11,0(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 0);
  // cmplwi cr6,r11,1
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 1, so);
  // blt cr6,0x8225e498
  if (cr6.lt) goto loc_8225E498;
  // beq cr6,0x8225e48c
  if (cr6.eq) goto loc_8225E48C;
  // cmplwi cr6,r11,3
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 3, so);
  // blt cr6,0x8225e474
  if (cr6.lt) goto loc_8225E474;
  // bne cr6,0x8225e4fc
  if (!cr6.eq) goto loc_8225E4FC;
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // li r10,3
  r10 = uint64_t(int64_t(3));
  // lwz r11,28220(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 28220);
  // stw r10,160(r11)
  guest::StoreU32(schema::Session(uint32_t(r11)).unknown_160_address(), uint32_t(r10));
  // bl 0x82292710
  // (left out: dead in C++)
  { const lifted::Result o = game::Session::Free(LIFTED_ARGS(0x8225E46C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r9,5
  r9 = uint64_t(int64_t(5));
  // b 0x8225e4ac
  goto loc_8225E4AC;
loc_8225E474:
  // lis r10,-32127
  r10 = uint64_t(int64_t(-2105475072));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r9,10
  r9 = uint64_t(int64_t(10));
  // lwz r10,28220(r10)
  r10 = guest::LoadU32(uint32_t(r10) + 28220);
  // stw r6,244(r10)
  guest::StoreU32(schema::Session(uint32_t(r10)).ranking_after_race_address(), uint32_t(r6));
  // b 0x8225e4ac
  goto loc_8225E4AC;
loc_8225E48C:
  // li r6,1
  r6 = uint64_t(int64_t(1));
  // li r9,7
  r9 = uint64_t(int64_t(7));
  // b 0x8225e4a0
  goto loc_8225E4A0;
loc_8225E498:
  // li r9,11
  r9 = uint64_t(int64_t(11));
  // li r6,0
  r6 = uint64_t(int64_t(0));
loc_8225E4A0:
  // lis r10,-32127
  r10 = uint64_t(int64_t(-2105475072));
  // lwz r10,28220(r10)
  r10 = guest::LoadU32(uint32_t(r10) + 28220);
  // stw r6,160(r10)
  guest::StoreU32(schema::Session(uint32_t(r10)).unknown_160_address(), uint32_t(r6));
loc_8225E4AC:
  // addi r11,r30,204
  r11 = uint64_t(int64_t(int64_t(r30) + 204));
  // li r5,50
  r5 = uint64_t(int64_t(50));
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r4,9
  r4 = uint64_t(int64_t(9));
  // lwz r10,600(r11)
  r10 = schema::NetModeDispatcher(uint32_t(r11) - 204).ring_count_bits();
  // lwz r6,604(r11)
  r6 = schema::NetModeDispatcher(uint32_t(r11) - 204).ring_start_bits();
  // addi r10,r10,1
  r10 = uint64_t(int64_t(int64_t(r10) + 1));
  // add r6,r6,r10
  r6 = r6 + r10;
  // addi r6,r6,-1
  r6 = uint64_t(int64_t(int64_t(r6) + -1));
  // stw r10,600(r11)
  schema::NetModeDispatcher(uint32_t(r11) - 204).set_ring_count_bits(uint32_t(r10));
  // divwu r5,r6,r5
  r5 = uint32_t(uint32_t(r5) ? uint32_t(r6) / uint32_t(r5) : 0);
  // mulli r5,r5,50
  r5 = uint64_t(int64_t(static_cast<int64_t>(r5 * static_cast<uint64_t>(50))));
  // subf r10,r5,r6
  r10 = r6 - r5;
  // mulli r10,r10,12
  r10 = uint64_t(int64_t(static_cast<int64_t>(r10 * static_cast<uint64_t>(12))));
  // add r11,r10,r11
  r11 = r10 + r11;
  // stw r9,0(r11)
  guest::StoreU32(uint32_t(r11) + 0, uint32_t(r9));
  // stw r8,4(r11)
  guest::StoreU32(uint32_t(r11) + 4, uint32_t(r8));
  // stw r7,8(r11)
  guest::StoreU32(uint32_t(r11) + 8, uint32_t(r7));
  // stw r4,9604(r31)
  guest::StoreU32(schema::NetMachine(uint32_t(r31)).state_address(), uint32_t(r4));
loc_8225E4FC:
  // addi r1,r1,112
  r1 = uint64_t(int64_t(int64_t(r1) + 112));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // ld r30,-24(r1)
  r30 = guest::LoadU64(uint32_t(r1) + -24);
  // ld r31,-16(r1)
  r31 = guest::LoadU64(uint32_t(r1) + -16);
  // blr
  return {r3, f1};
}

// sub_8225E5C8: lifted from generated/ by lift.py.
lifted::Result f8225E5C8(uint64_t r1, uint64_t r13, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_8225E5C8 (lifted)");
  uint64_t r3 = 0, r4 = 0, r5 = 0, r6 = 0, r11 = 0, r12 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e88
  // (left out: dead in C++)
  // (left out: dead in C++)
  // ld r12,-4096(r1)
  r12 = guest::LoadU64(uint32_t(r1) + -4096);
  // stwu r1,-6032(r1)
  ea = -6032 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,32
  r11 = uint64_t(int64_t(32));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8225E5F0, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,109
  r11 = uint64_t(int64_t(109));
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // li r29,0
  r29 = uint64_t(int64_t(0));
  // addi r28,r1,96
  r28 = uint64_t(int64_t(int64_t(r1) + 96));
  // mr r30,r29
  r30 = r29;
  // stw r11,96(r1)
  guest::StoreU32(uint32_t(r1) + 96, uint32_t(r11));
  // li r11,110
  r11 = uint64_t(int64_t(110));
  // stw r11,100(r1)
  guest::StoreU32(uint32_t(r1) + 100, uint32_t(r11));
  // li r11,309
  r11 = uint64_t(int64_t(309));
  // stw r11,104(r1)
  guest::StoreU32(uint32_t(r1) + 104, uint32_t(r11));
  // li r11,115
  r11 = uint64_t(int64_t(115));
  // stw r11,108(r1)
  guest::StoreU32(uint32_t(r1) + 108, uint32_t(r11));
loc_8225E620:
  // addi r5,r30,5
  r5 = uint64_t(int64_t(int64_t(r30) + 5));
  // lwz r6,0(r28)
  r6 = guest::LoadU32(uint32_t(r28) + 0);
  // li r4,4
  r4 = uint64_t(int64_t(4));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c1f8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetText(LIFTED_ARGS(0x8225E634, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r30,r30,1
  r30 = uint64_t(int64_t(int64_t(r30) + 1));
  // addi r28,r28,4
  r28 = uint64_t(int64_t(int64_t(r28) + 4));
  // cmplwi cr6,r30,4
  cr6 = lifted::Compare<uint32_t>(uint32_t(r30), 4, so);
  // blt cr6,0x8225e620
  if (cr6.lt) goto loc_8225E620;
  // lis r10,-32146
  r10 = uint64_t(int64_t(-2106720256));
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // addi r3,r1,112
  r3 = uint64_t(int64_t(int64_t(r1) + 112));
  // addi r4,r11,26248
  r4 = uint64_t(int64_t(int64_t(r11) + 26248));
  // li r5,1968
  r5 = uint64_t(int64_t(1968));
  // lwz r10,-31776(r10)
  r10 = guest::LoadU32(uint32_t(r10) + -31776);
  // lwz r30,0(r10)
  r30 = schema::StandHolder(uint32_t(r10)).stage_block_0_bits();
  // bl 0x825a7410
  // (left out: dead in C++)
  { const lifted::Result o = game::memcpy_825A7410(LIFTED_ARGS(0x8225E664, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r3,r1,2080
  r3 = uint64_t(int64_t(int64_t(r1) + 2080));
  // bl 0x820cd5d8
  // (left out: dead in C++)
  { const lifted::Result o = game::Car::Init(LIFTED_ARGS(0x8225E66C, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r3,r1,2080
  r3 = uint64_t(int64_t(int64_t(r1) + 2080));
  // addi r4,r1,112
  r4 = uint64_t(int64_t(int64_t(r1) + 112));
  // li r5,1884
  r5 = uint64_t(int64_t(1884));
  // bl 0x825a7410
  // (left out: dead in C++)
  { const lifted::Result o = game::memcpy_825A7410(LIFTED_ARGS(0x8225E67C, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,5968(r1)
  r11 = guest::LoadU32(uint32_t(r1) + 5968);
  // addi r3,r1,2080
  r3 = uint64_t(int64_t(int64_t(r1) + 2080));
  // ori r11,r11,1
  r11 = r11 | 1;
  // stw r11,5968(r1)
  guest::StoreU32(uint32_t(r1) + 5968, uint32_t(r11));
  // bl 0x820c4998
  // (left out: dead in C++)
  { const lifted::Result o = game::Car::Refresh(LIFTED_ARGS(0x8225E690, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // mr r3,r30
  r3 = r30;
  // lwz r4,28224(r11)
  r4 = guest::LoadU32(uint32_t(r11) + 28224);
  // bl 0x82178de8
  // (left out: dead in C++)
  { const lifted::Result o = game::GarageStage::SetPlates(LIFTED_ARGS(0x8225E6A0, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r4,r1,2080
  r4 = uint64_t(int64_t(int64_t(r1) + 2080));
  // mr r3,r30
  r3 = r30;
  // lha r5,112(r1)
  r5 = uint64_t(int64_t(int16_t(guest::LoadU16(uint32_t(r1) + 112))));
  // bl 0x8217fd58
  // (left out: dead in C++)
  { const lifted::Result o = game::GarageStage::SetCar(LIFTED_ARGS(0x8225E6B0, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r30
  r3 = r30;
  // bl 0x82178b40
  // (left out: dead in C++)
  { const lifted::Result o = game::GarageStage::SetDrawWord(LIFTED_ARGS(0x8225E6BC, r31)); r3 = o.r3; f1 = o.f1; }
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,4
  r5 = uint64_t(int64_t(4));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a708
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeTexture(LIFTED_ARGS(0x8225E6D0, r31)); r3 = o.r3; f1 = o.f1; }
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,5
  r5 = uint64_t(int64_t(5));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a708
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeTexture(LIFTED_ARGS(0x8225E6E4, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211ac48
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::HideNode(LIFTED_ARGS(0x8225E6F4, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,2
  r5 = uint64_t(int64_t(2));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211ac48
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::HideNode(LIFTED_ARGS(0x8225E704, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,10
  r5 = uint64_t(int64_t(10));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211ac48
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::HideNode(LIFTED_ARGS(0x8225E714, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r31
  r3 = r31;
  // lwz r11,24804(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24804);
  // lwz r10,0(r11)
  r10 = guest::LoadU32(uint32_t(r11) + 0);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // addi r11,r11,6016
  r11 = uint64_t(int64_t(int64_t(r11) + 6016));
  // rlwinm r10,r10,2,0,29
  r10 = __builtin_rotateleft64(uint32_t(r10) | (r10 << 32), 2) & 0xFFFFFFFC;
  // lwzx r6,r10,r11
  r6 = guest::LoadU32(uint32_t(r10) + uint32_t(r11));
  // bl 0x8211c1f8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetText(LIFTED_ARGS(0x8225E740, r31)); r3 = o.r3; f1 = o.f1; }
  // li r6,1
  r6 = uint64_t(int64_t(1));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c570
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ScrollText(LIFTED_ARGS(0x8225E754, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c5f8
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8211C5F8(LIFTED_ARGS(0x8225E764, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // li r9,1
  r9 = uint64_t(int64_t(1));
  // lwz r10,24808(r11)
  r10 = guest::LoadU32(uint32_t(r11) + 24808);
  // stw r9,0(r10)
  guest::StoreU32(uint32_t(r10) + 0, uint32_t(r9));
  // lwz r10,24808(r11)
  r10 = guest::LoadU32(uint32_t(r11) + 24808);
  // stw r29,4(r10)
  guest::StoreU32(uint32_t(r10) + 4, uint32_t(r29));
  // lwz r11,24808(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24808);
  // stw r29,16(r11)
  guest::StoreU32(uint32_t(r11) + 16, uint32_t(r29));
  // addi r1,r1,6032
  r1 = uint64_t(int64_t(int64_t(r1) + 6032));
  // b 0x825a6ed8
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8225E790: lifted from generated/ by lift.py.
lifted::Result f8225E790(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r7, uint64_t r8, uint64_t r9, double f1) {
  ITC_NATIVE_RUNNING("sub_8225E790 (lifted)");
  uint64_t r4 = 0, r5 = 0, r6 = 0, r10 = 0, r11 = 0, r12 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // stw r12,-8(r1)
  guest::StoreU32(uint32_t(r1) + -8, uint32_t(r12));
  // std r30,-24(r1)
  guest::StoreU64(uint32_t(r1) + -24, r30);
  // std r31,-16(r1)
  guest::StoreU64(uint32_t(r1) + -16, r31);
  // stwu r1,-112(r1)
  ea = -112 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r30,r3
  r30 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,32
  r11 = uint64_t(int64_t(32));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8225E7C0, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 0);
  // lwz r31,0(r3)
  r31 = guest::LoadU32(uint32_t(r3) + 0);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8225e83c
  if (!cr6.eq) goto loc_8225E83C;
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dff8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishAll(LIFTED_ARGS(0x8225E7D8, r31)); r3 = o.r3; f1 = o.f1; }
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,50
  r4 = uint64_t(int64_t(50));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8225E7F4, r31)); r3 = o.r3; f1 = o.f1; }
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8225E810, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dde8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopLast(LIFTED_ARGS(0x8225E818, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // lwz r3,7148(r11)
  r3 = guest::LoadU32(uint32_t(r11) + 7148);
  // bl 0x8209d038
  // (left out: dead in C++)
  { const lifted::Result o = game::ScreenFades::FadeIn(LIFTED_ARGS(0x8225E834, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,0(r30)
  guest::StoreU32(uint32_t(r30) + 0, uint32_t(r11));
loc_8225E83C:
  // lis r11,-32150
  r11 = uint64_t(int64_t(-2106982400));
  // lis r10,-32150
  r10 = uint64_t(int64_t(-2106982400));
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // lwz r11,20708(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 20708);
  // lwz r10,20700(r10)
  r10 = guest::LoadU32(uint32_t(r10) + 20700);
  // or r11,r11,r10
  r11 = r11 | r10;
  // cntlzw r11,r11
  r11 = uint32_t(r11) == 0 ? 32 : __builtin_clz(uint32_t(r11));
  // rlwinm r30,r11,27,31,31
  r30 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 27) & 0x1;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x8225E864, r31)); r3 = o.r3; f1 = o.f1; }
  // cntlzw r11,r3
  r11 = uint32_t(r3) == 0 ? 32 : __builtin_clz(uint32_t(r3));
  // rlwinm. r11,r11,27,31,31
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 27) & 0x1;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // beq 0x8225e8b8
  if (cr0.eq) goto loc_8225E8B8;
  // cmpwi cr6,r30,0
  cr6 = lifted::Compare<int32_t>(int32_t(r30), 0, so);
  // beq cr6,0x8225e8b8
  if (cr6.eq) goto loc_8225E8B8;
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,45
  r4 = uint64_t(int64_t(45));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8225E894, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dde8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopLast(LIFTED_ARGS(0x8225E89C, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32146
  r11 = uint64_t(int64_t(-2106720256));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // lwz r11,-31776(r11)
  r11 = guest::LoadU32(uint32_t(r11) + -31776);
  // lwz r3,0(r11)
  r3 = guest::LoadU32(uint32_t(r11) + 0);
  // bl 0x82178b40
  // (left out: dead in C++)
  { const lifted::Result o = game::GarageStage::SetDrawWord(LIFTED_ARGS(0x8225E8B0, r31)); r3 = o.r3; f1 = o.f1; }
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // b 0x8225e8bc
  goto loc_8225E8BC;
loc_8225E8B8:
  // li r3,0
  r3 = uint64_t(int64_t(0));
loc_8225E8BC:
  // addi r1,r1,112
  r1 = uint64_t(int64_t(int64_t(r1) + 112));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // ld r30,-24(r1)
  r30 = guest::LoadU64(uint32_t(r1) + -24);
  // ld r31,-16(r1)
  r31 = guest::LoadU64(uint32_t(r1) + -16);
  // blr
  return {r3, f1};
}

// sub_8225E8D8: lifted from generated/ by lift.py.
lifted::Result f8225E8D8(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r8, double f1) {
  ITC_NATIVE_RUNNING("sub_8225E8D8 (lifted)");
  uint64_t r4 = 0, r5 = 0, r6 = 0, r7 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // stw r12,-8(r1)
  guest::StoreU32(uint32_t(r1) + -8, uint32_t(r12));
  // std r30,-24(r1)
  guest::StoreU64(uint32_t(r1) + -24, r30);
  // std r31,-16(r1)
  guest::StoreU64(uint32_t(r1) + -16, r31);
  // stwu r1,-112(r1)
  ea = -112 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r31,r3
  r31 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,32
  r11 = uint64_t(int64_t(32));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8225E908, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 0);
  // lwz r30,0(r3)
  r30 = guest::LoadU32(uint32_t(r3) + 0);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8225e93c
  if (!cr6.eq) goto loc_8225E93C;
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // lwz r3,7152(r11)
  r3 = guest::LoadU32(uint32_t(r11) + 7152);
  // bl 0x8209d0c8
  // (left out: dead in C++)
  { const lifted::Result o = game::ScreenFades::FadeOut(LIFTED_ARGS(0x8225E934, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,0(r31)
  guest::StoreU32(uint32_t(r31) + 0, uint32_t(r11));
loc_8225E93C:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r30
  r3 = r30;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x8225E948, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32150
  r11 = uint64_t(int64_t(-2106982400));
  // lis r10,-32150
  r10 = uint64_t(int64_t(-2106982400));
  // lwz r11,20708(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 20708);
  // lwz r10,20700(r10)
  r10 = guest::LoadU32(uint32_t(r10) + 20700);
  // or r11,r11,r10
  r11 = r11 | r10;
  // cntlzw r11,r11
  r11 = uint32_t(r11) == 0 ? 32 : __builtin_clz(uint32_t(r11));
  // rlwinm. r31,r11,27,31,31
  r31 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 27) & 0x1;
  cr0 = lifted::Compare<int32_t>(int32_t(r31), 0, so);
  // beq 0x8225e97c
  if (cr0.eq) goto loc_8225E97C;
  // lis r11,-32146
  r11 = uint64_t(int64_t(-2106720256));
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // lwz r11,-31776(r11)
  r11 = guest::LoadU32(uint32_t(r11) + -31776);
  // lwz r3,0(r11)
  r3 = guest::LoadU32(uint32_t(r11) + 0);
  // bl 0x82178b40
  // (left out: dead in C++)
  { const lifted::Result o = game::GarageStage::SetDrawWord(LIFTED_ARGS(0x8225E97C, r31)); r3 = o.r3; f1 = o.f1; }
loc_8225E97C:
  // mr r3,r31
  r3 = r31;
  // addi r1,r1,112
  r1 = uint64_t(int64_t(int64_t(r1) + 112));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // ld r30,-24(r1)
  r30 = guest::LoadU64(uint32_t(r1) + -24);
  // ld r31,-16(r1)
  r31 = guest::LoadU64(uint32_t(r1) + -16);
  // blr
  return {r3, f1};
}

// sub_8225E998: lifted from generated/ by lift.py.
lifted::Result f8225E998(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r7, uint64_t r8, double f1) {
  ITC_NATIVE_RUNNING("sub_8225E998 (lifted)");
  uint64_t r4 = 0, r5 = 0, r6 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e8c
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-128(r1)
  ea = -128 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r29,r3
  r29 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,32
  r11 = uint64_t(int64_t(32));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8225E9C0, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 0);
  // lwz r31,0(r3)
  r31 = guest::LoadU32(uint32_t(r3) + 0);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8225ea1c
  if (!cr6.eq) goto loc_8225EA1C;
  // lis r30,-32127
  r30 = uint64_t(int64_t(-2105475072));
  // mr r3,r31
  r3 = r31;
  // lwz r11,24804(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24804);
  // lwz r11,0(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 0);
  // addi r4,r11,7
  r4 = uint64_t(int64_t(int64_t(r11) + 7));
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8225E9E8, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24804(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24804);
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // lwz r11,0(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 0);
  // mr r3,r31
  r3 = r31;
  // addi r4,r11,7
  r4 = uint64_t(int64_t(int64_t(r11) + 7));
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8225EA0C, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dde8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopLast(LIFTED_ARGS(0x8225EA14, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,0(r29)
  guest::StoreU32(uint32_t(r29) + 0, uint32_t(r11));
loc_8225EA1C:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x8225EA28, r31)); r3 = o.r3; f1 = o.f1; }
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // addi r1,r1,128
  r1 = uint64_t(int64_t(int64_t(r1) + 128));
  // b 0x825a6edc
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8225EA38: lifted from generated/ by lift.py.
uint64_t f8225EA38(uint64_t r1, uint64_t r13, uint64_t r3) {
  ITC_NATIVE_RUNNING("sub_8225EA38 (lifted)");
  uint64_t r4 = 0, r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r31 = 0;
  double f0 = 0.0, f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0, f31 = 0.0;
  lifted::Temp temp{};
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // stw r12,-8(r1)
  guest::StoreU32(uint32_t(r1) + -8, uint32_t(r12));
  // std r31,-16(r1)
  guest::StoreU64(uint32_t(r1) + -16, r31);
  // stfd f31,-24(r1)
  lifted::ScalarFloatMode();
  guest::StoreU64(uint32_t(r1) + -24, std::bit_cast<uint64_t>(f31));
  // stwu r1,-112(r1)
  ea = -112 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r31,r3
  r31 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,32
  r11 = uint64_t(int64_t(32));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8225EA68, r31)); r3 = o.r3; f1 = o.f1; }
  // clrldi r11,r31,32
  r11 = r31 & 0xFFFFFFFF;
  // lwz r3,0(r3)
  r3 = guest::LoadU32(uint32_t(r3) + 0);
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,4
  r4 = uint64_t(int64_t(4));
  // std r11,80(r1)
  guest::StoreU64(uint32_t(r1) + 80, r11);
  // lfd f0,80(r1)
  lifted::ScalarFloatMode();
  f0 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 80)));
  // fcfid f0,f0
  f0 = double(std::bit_cast<int64_t>(f0));
  // frsp f31,f0
  f31 = double(float(f0));
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8225EA8C, r31)); r3 = o.r3; f1 = o.f1; }
  // stfs f31,16(r3)
  lifted::ScalarFloatMode();
  temp.f32 = float(f31);
  guest::StoreU32(uint32_t(r3) + 16, temp.u32);
  // addi r1,r1,112
  r1 = uint64_t(int64_t(int64_t(r1) + 112));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // lfd f31,-24(r1)
  f31 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + -24)));
  // ld r31,-16(r1)
  r31 = guest::LoadU64(uint32_t(r1) + -16);
  // blr
  return r3;
}

// sub_8225EAA8: lifted from generated/ by lift.py.
lifted::Result f8225EAA8(uint64_t r1, uint64_t r13, uint64_t r7, double f1) {
  ITC_NATIVE_RUNNING("sub_8225EAA8 (lifted)");
  uint64_t r3 = 0, r4 = 0, r5 = 0, r6 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // stw r12,-8(r1)
  guest::StoreU32(uint32_t(r1) + -8, uint32_t(r12));
  // std r31,-16(r1)
  guest::StoreU64(uint32_t(r1) + -16, r31);
  // stwu r1,-112(r1)
  ea = -112 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,32
  r11 = uint64_t(int64_t(32));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8225EAD0, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // li r4,47
  r4 = uint64_t(int64_t(47));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8225EAE0, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,48
  r4 = uint64_t(int64_t(48));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8225EAEC, r31)); r3 = o.r3; f1 = o.f1; }
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,47
  r4 = uint64_t(int64_t(47));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8225EB08, r31)); r3 = o.r3; f1 = o.f1; }
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,46
  r4 = uint64_t(int64_t(46));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8225EB24, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dde8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopLast(LIFTED_ARGS(0x8225EB2C, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r1,r1,112
  r1 = uint64_t(int64_t(int64_t(r1) + 112));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // ld r31,-16(r1)
  r31 = guest::LoadU64(uint32_t(r1) + -16);
  // blr
  return {r3, f1};
}

// sub_8225EB40: lifted from generated/ by lift.py.
lifted::Result f8225EB40(uint64_t r1, uint64_t r13, uint64_t r7, double f1) {
  ITC_NATIVE_RUNNING("sub_8225EB40 (lifted)");
  uint64_t r3 = 0, r4 = 0, r5 = 0, r6 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // stw r12,-8(r1)
  guest::StoreU32(uint32_t(r1) + -8, uint32_t(r12));
  // std r31,-16(r1)
  guest::StoreU64(uint32_t(r1) + -16, r31);
  // stwu r1,-112(r1)
  ea = -112 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,32
  r11 = uint64_t(int64_t(32));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8225EB68, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // li r4,47
  r4 = uint64_t(int64_t(47));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8225EB78, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,48
  r4 = uint64_t(int64_t(48));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8225EB84, r31)); r3 = o.r3; f1 = o.f1; }
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,48
  r4 = uint64_t(int64_t(48));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8225EBA0, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,46
  r4 = uint64_t(int64_t(46));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8225EBAC, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r1,r1,112
  r1 = uint64_t(int64_t(int64_t(r1) + 112));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // ld r31,-16(r1)
  r31 = guest::LoadU64(uint32_t(r1) + -16);
  // blr
  return {r3, f1};
}

// sub_8225EBC0: lifted from generated/ by lift.py.
lifted::Result f8225EBC0(uint64_t r1, uint64_t r13, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_8225EBC0 (lifted)");
  uint64_t r3 = 0, r4 = 0, r5 = 0, r6 = 0, r11 = 0, r12 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // stw r12,-8(r1)
  guest::StoreU32(uint32_t(r1) + -8, uint32_t(r12));
  // std r31,-16(r1)
  guest::StoreU64(uint32_t(r1) + -16, r31);
  // stwu r1,-96(r1)
  ea = -96 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32146
  r11 = uint64_t(int64_t(-2106720256));
  // lwz r11,-31776(r11)
  r11 = guest::LoadU32(uint32_t(r11) + -31776);
  // lwz r31,0(r11)
  r31 = schema::StandHolder(uint32_t(r11)).stage_block_0_bits();
  // lwz r11,0(r31)
  r11 = guest::LoadU32(schema::GarageStage(uint32_t(r31)).index_address());
  // lwz r11,16(r11)
  r11 = guest::LoadU32(schema::GarageStage(uint32_t(r11)).model_claimed_address());
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8225ec0c
  if (!cr6.eq) goto loc_8225EC0C;
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // addi r11,r11,26248
  r11 = uint64_t(int64_t(int64_t(r11) + 26248));
  // lwz r3,12(r11)
  r3 = guest::LoadU32(uint32_t(r11) + 12);
  // bl 0x8215aad0
  // (left out: dead in C++)
  { const lifted::Result o = game::CarModels::BlockOf(LIFTED_ARGS(0x8225EBFC, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8217fcb0
  // (left out: dead in C++)
  { const lifted::Result o = game::GarageStage::MakeModel(LIFTED_ARGS(0x8225EC0C, r31)); r3 = o.r3; f1 = o.f1; }
loc_8225EC0C:
  // li r4,14
  r4 = uint64_t(int64_t(14));
  // mr r3,r31
  r3 = r31;
  // bl 0x82180108
  // (left out: dead in C++)
  { const lifted::Result o = game::GarageStage::Command(LIFTED_ARGS(0x8225EC18, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x82178de8
  // (left out: dead in C++)
  { const lifted::Result o = game::GarageStage::SetPlates(LIFTED_ARGS(0x8225EC24, r31)); r3 = o.r3; f1 = o.f1; }
  // bl 0x8225e5c8
  // (left out: dead in C++)
  { const lifted::Result o = f8225E5C8(r1, r13, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // lwz r11,24800(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24800);
  // lwz r10,0(r11)
  r10 = guest::LoadU32(uint32_t(r11) + 0);
  // cmpwi r10,0
  cr0 = lifted::Compare<int32_t>(int32_t(r10), 0, so);
  // beq 0x8225ec40
  if (cr0.eq) goto loc_8225EC40;
  // stw r10,8(r11)
  guest::StoreU32(uint32_t(r11) + 8, uint32_t(r10));
loc_8225EC40:
  // li r10,0
  r10 = uint64_t(int64_t(0));
  // li r9,1
  r9 = uint64_t(int64_t(1));
  // li r8,-1
  r8 = uint64_t(int64_t(-1));
  // stw r10,12(r11)
  guest::StoreU32(uint32_t(r11) + 12, uint32_t(r10));
  // stw r9,16(r11)
  guest::StoreU32(uint32_t(r11) + 16, uint32_t(r9));
  // stw r10,4(r11)
  guest::StoreU32(uint32_t(r11) + 4, uint32_t(r10));
  // stw r8,0(r11)
  guest::StoreU32(uint32_t(r11) + 0, uint32_t(r8));
  // addi r1,r1,96
  r1 = uint64_t(int64_t(int64_t(r1) + 96));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // ld r31,-16(r1)
  r31 = guest::LoadU64(uint32_t(r1) + -16);
  // blr
  return {r3, f1};
}

// sub_8225EC70: lifted from generated/ by lift.py.
lifted::Result f8225EC70(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_8225EC70 (lifted)");
  uint64_t r4 = 0, r11 = 0, r12 = 0, r25 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e7c
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-160(r1)
  ea = -160 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r30,-32127
  r30 = uint64_t(int64_t(-2105475072));
  // mr r31,r3
  r31 = r3;
  // lwz r3,24804(r30)
  r3 = guest::LoadU32(uint32_t(r30) + 24804);
  // bl 0x82186568
  // (left out: dead in C++)
  { const lifted::Result o = game::Menu::Step(LIFTED_ARGS(0x8225EC8C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,159
  r4 = uint64_t(int64_t(159));
  // lwz r3,24804(r30)
  r3 = guest::LoadU32(uint32_t(r30) + 24804);
  // bl 0x821864c8
  // (left out: dead in C++)
  { const lifted::Result o = game::Menu::Pressed(LIFTED_ARGS(0x8225EC98, r31)); r3 = o.r3; f1 = o.f1; }
  // li r25,0
  r25 = uint64_t(int64_t(0));
  // li r26,2
  r26 = uint64_t(int64_t(2));
  // li r28,-1
  r28 = uint64_t(int64_t(-1));
  // cmpwi r3,0
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  // lis r27,-32127
  r27 = uint64_t(int64_t(-2105475072));
  // beq 0x8225edd0
  if (cr0.eq) goto loc_8225EDD0;
  // li r3,0
  r3 = uint64_t(int64_t(0));
  // bl 0x821103f0
  // (left out: dead in C++)
  { const lifted::Result o = game::MenuSound::Play(LIFTED_ARGS(0x8225ECB8, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24804(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24804);
  // lwz r11,0(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 0);
  // cmpwi cr6,r11,3
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 3, so);
  // bne cr6,0x8225ed98
  if (!cr6.eq) goto loc_8225ED98;
  // lis r10,-32127
  r10 = uint64_t(int64_t(-2105475072));
  // mr r11,r25
  r11 = r25;
  // stw r11,24996(r10)
  guest::StoreU32(uint32_t(r10) + 24996, uint32_t(r11));
  // lwz r10,24800(r27)
  r10 = guest::LoadU32(uint32_t(r27) + 24800);
  // lwz r11,0(r10)
  r11 = guest::LoadU32(uint32_t(r10) + 0);
  // cmpwi cr6,r11,2
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 2, so);
  // beq cr6,0x8225ece8
  if (cr6.eq) goto loc_8225ECE8;
  // stw r11,8(r10)
  guest::StoreU32(uint32_t(r10) + 8, uint32_t(r11));
loc_8225ECE8:
  // stw r26,0(r10)
  guest::StoreU32(uint32_t(r10) + 0, uint32_t(r26));
  // addi r11,r31,204
  r11 = uint64_t(int64_t(int64_t(r31) + 204));
  // stw r28,12(r10)
  guest::StoreU32(uint32_t(r10) + 12, uint32_t(r28));
  // li r5,50
  r5 = uint64_t(int64_t(50));
  // stw r28,16(r10)
  guest::StoreU32(uint32_t(r10) + 16, uint32_t(r28));
  // lis r10,-32148
  r10 = uint64_t(int64_t(-2106851328));
  // li r9,19
  r9 = uint64_t(int64_t(19));
  // addi r3,r10,23756
  r3 = uint64_t(int64_t(int64_t(r10) + 23756));
  // li r10,32
  r10 = uint64_t(int64_t(32));
  // lwz r6,604(r11)
  r6 = guest::LoadU32(uint32_t(r11) + 604);
  // mr r8,r25
  r8 = r25;
  // mr r7,r25
  r7 = r25;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r10,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r10));
  // lwz r10,600(r11)
  r10 = guest::LoadU32(uint32_t(r11) + 600);
  // addi r10,r10,1
  r10 = uint64_t(int64_t(int64_t(r10) + 1));
  // add r6,r6,r10
  r6 = r6 + r10;
  // addi r6,r6,-1
  r6 = uint64_t(int64_t(int64_t(r6) + -1));
  // stw r10,600(r11)
  guest::StoreU32(uint32_t(r11) + 600, uint32_t(r10));
  // divwu r5,r6,r5
  r5 = uint32_t(uint32_t(r5) ? uint32_t(r6) / uint32_t(r5) : 0);
  // mulli r5,r5,50
  r5 = uint64_t(int64_t(static_cast<int64_t>(r5 * static_cast<uint64_t>(50))));
  // subf r10,r5,r6
  r10 = r6 - r5;
  // mulli r10,r10,12
  r10 = uint64_t(int64_t(static_cast<int64_t>(r10 * static_cast<uint64_t>(12))));
  // add r11,r10,r11
  r11 = r10 + r11;
  // stw r9,0(r11)
  guest::StoreU32(uint32_t(r11) + 0, uint32_t(r9));
  // stw r8,4(r11)
  guest::StoreU32(uint32_t(r11) + 4, uint32_t(r8));
  // stw r7,8(r11)
  guest::StoreU32(uint32_t(r11) + 8, uint32_t(r7));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8225ED58, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r31,0(r3)
  r31 = guest::LoadU32(uint32_t(r3) + 0);
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211ac00
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ShowNode(LIFTED_ARGS(0x8225ED6C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r6,1
  r6 = uint64_t(int64_t(1));
  // li r5,6
  r5 = uint64_t(int64_t(6));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a708
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeTexture(LIFTED_ARGS(0x8225ED80, r31)); r3 = o.r3; f1 = o.f1; }
  // li r6,1
  r6 = uint64_t(int64_t(1));
  // li r5,7
  r5 = uint64_t(int64_t(7));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a708
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeTexture(LIFTED_ARGS(0x8225ED94, r31)); r3 = o.r3; f1 = o.f1; }
  // b 0x8225eed4
  goto loc_8225EED4;
loc_8225ED98:
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // lwz r11,24960(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24960);
  // stw r25,8(r11)
  guest::StoreU32(uint32_t(r11) + 8, uint32_t(r25));
  // lwz r11,24800(r27)
  r11 = guest::LoadU32(uint32_t(r27) + 24800);
  // lwz r10,0(r11)
  r10 = guest::LoadU32(uint32_t(r11) + 0);
  // cmpwi cr6,r10,3
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 3, so);
  // beq cr6,0x8225edb8
  if (cr6.eq) goto loc_8225EDB8;
  // stw r10,8(r11)
  guest::StoreU32(uint32_t(r11) + 8, uint32_t(r10));
loc_8225EDB8:
  // li r10,3
  r10 = uint64_t(int64_t(3));
  // stw r28,16(r11)
  guest::StoreU32(uint32_t(r11) + 16, uint32_t(r28));
  // stw r28,0(r11)
  guest::StoreU32(uint32_t(r11) + 0, uint32_t(r28));
  // stw r10,12(r11)
  guest::StoreU32(uint32_t(r11) + 12, uint32_t(r10));
  // stw r10,4(r11)
  guest::StoreU32(uint32_t(r11) + 4, uint32_t(r10));
  // b 0x8225eed4
  goto loc_8225EED4;
loc_8225EDD0:
  // li r4,158
  r4 = uint64_t(int64_t(158));
  // lwz r3,24804(r30)
  r3 = guest::LoadU32(uint32_t(r30) + 24804);
  // bl 0x821864c8
  // (left out: dead in C++)
  { const lifted::Result o = game::Menu::Pressed(LIFTED_ARGS(0x8225EDDC, r31)); r3 = o.r3; f1 = o.f1; }
  // cmpwi r3,0
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  // beq 0x8225eed4
  if (cr0.eq) goto loc_8225EED4;
  // lwz r11,24804(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24804);
  // li r3,2
  r3 = uint64_t(int64_t(2));
  // lwz r29,16(r11)
  r29 = guest::LoadU32(uint32_t(r11) + 16);
  // bl 0x821103f0
  // (left out: dead in C++)
  { const lifted::Result o = game::MenuSound::Play(LIFTED_ARGS(0x8225EDF4, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24804(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24804);
  // lwz r31,0(r11)
  r31 = guest::LoadU32(uint32_t(r11) + 0);
  // cmpw cr6,r31,r29
  cr6 = lifted::Compare<int32_t>(int32_t(r31), int32_t(r29), so);
  // beq cr6,0x8225eed4
  if (cr6.eq) goto loc_8225EED4;
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,32
  r11 = uint64_t(int64_t(32));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8225EE1C, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r4,r31,7
  r4 = uint64_t(int64_t(int64_t(r31) + 7));
  // lwz r31,0(r3)
  r31 = guest::LoadU32(uint32_t(r3) + 0);
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8225EE2C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // addi r4,r29,7
  r4 = uint64_t(int64_t(int64_t(r29) + 7));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8225EE48, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dde8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopLast(LIFTED_ARGS(0x8225EE50, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,17
  r4 = uint64_t(int64_t(17));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8225EE5C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,18
  r4 = uint64_t(int64_t(18));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8225EE68, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24804(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24804);
  // lwz r10,0(r11)
  r10 = guest::LoadU32(uint32_t(r11) + 0);
  // stw r29,0(r11)
  guest::StoreU32(uint32_t(r11) + 0, uint32_t(r29));
  // stw r10,4(r11)
  guest::StoreU32(uint32_t(r11) + 4, uint32_t(r10));
  // lwz r11,24804(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24804);
  // lwz r11,0(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 0);
  // mulli r3,r11,40
  r3 = uint64_t(int64_t(static_cast<int64_t>(r11 * static_cast<uint64_t>(40))));
  // bl 0x8225ea38
  // (left out: dead in C++)
  r3 = f8225EA38(r1, r13, r3);
  // lwz r11,24804(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24804);
  // lwz r10,0(r11)
  r10 = guest::LoadU32(uint32_t(r11) + 0);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // rlwinm r10,r10,2,0,29
  r10 = __builtin_rotateleft64(uint32_t(r10) | (r10 << 32), 2) & 0xFFFFFFFC;
  // addi r11,r11,6016
  r11 = uint64_t(int64_t(int64_t(r11) + 6016));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r31
  r3 = r31;
  // lwzx r6,r10,r11
  r6 = guest::LoadU32(uint32_t(r10) + uint32_t(r11));
  // bl 0x8211c1f8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetText(LIFTED_ARGS(0x8225EEB0, r31)); r3 = o.r3; f1 = o.f1; }
  // li r6,1
  r6 = uint64_t(int64_t(1));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c570
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ScrollText(LIFTED_ARGS(0x8225EEC4, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c5f8
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8211C5F8(LIFTED_ARGS(0x8225EED4, r31)); r3 = o.r3; f1 = o.f1; }
loc_8225EED4:
  // lwz r11,24804(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24804);
  // lwz r11,8(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 8);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // beq cr6,0x8225ef10
  if (cr6.eq) goto loc_8225EF10;
  // li r3,4
  r3 = uint64_t(int64_t(4));
  // bl 0x821103f0
  // (left out: dead in C++)
  { const lifted::Result o = game::MenuSound::Play(LIFTED_ARGS(0x8225EEEC, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24800(r27)
  r11 = guest::LoadU32(uint32_t(r27) + 24800);
  // lwz r10,0(r11)
  r10 = guest::LoadU32(uint32_t(r11) + 0);
  // cmpwi r10,0
  cr0 = lifted::Compare<int32_t>(int32_t(r10), 0, so);
  // beq 0x8225ef00
  if (cr0.eq) goto loc_8225EF00;
  // stw r10,8(r11)
  guest::StoreU32(uint32_t(r11) + 8, uint32_t(r10));
loc_8225EF00:
  // stw r26,12(r11)
  guest::StoreU32(uint32_t(r11) + 12, uint32_t(r26));
  // stw r28,16(r11)
  guest::StoreU32(uint32_t(r11) + 16, uint32_t(r28));
  // stw r25,4(r11)
  guest::StoreU32(uint32_t(r11) + 4, uint32_t(r25));
  // stw r28,0(r11)
  guest::StoreU32(uint32_t(r11) + 0, uint32_t(r28));
loc_8225EF10:
  // addi r1,r1,160
  r1 = uint64_t(int64_t(int64_t(r1) + 160));
  // b 0x825a6ecc
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8225EF18: lifted from generated/ by lift.py.
lifted::Result f8225EF18(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r7, uint64_t r8, uint64_t r9, double f1) {
  ITC_NATIVE_RUNNING("sub_8225EF18 (lifted)");
  uint64_t r4 = 0, r5 = 0, r6 = 0, r10 = 0, r11 = 0, r12 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e84
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-144(r1)
  ea = -144 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r27,r3
  r27 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,32
  r11 = uint64_t(int64_t(32));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8225EF40, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r27)
  r11 = guest::LoadU32(uint32_t(r27) + 0);
  // lwz r31,0(r3)
  r31 = guest::LoadU32(uint32_t(r3) + 0);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8225f060
  if (!cr6.eq) goto loc_8225F060;
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // mr r3,r31
  r3 = r31;
  // lwz r11,24804(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24804);
  // lwz r30,4(r11)
  r30 = guest::LoadU32(uint32_t(r11) + 4);
  // lwz r29,0(r11)
  r29 = guest::LoadU32(uint32_t(r11) + 0);
  // addi r4,r30,7
  r4 = uint64_t(int64_t(int64_t(r30) + 7));
  // lwz r28,8(r11)
  r28 = guest::LoadU32(uint32_t(r11) + 8);
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8225EF70, r31)); r3 = o.r3; f1 = o.f1; }
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // addi r4,r29,7
  r4 = uint64_t(int64_t(int64_t(r29) + 7));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8225EF8C, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dde8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopLast(LIFTED_ARGS(0x8225EF94, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,17
  r4 = uint64_t(int64_t(17));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8225EFA0, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,18
  r4 = uint64_t(int64_t(18));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8225EFAC, r31)); r3 = o.r3; f1 = o.f1; }
  // cmpwi cr6,r30,0
  cr6 = lifted::Compare<int32_t>(int32_t(r30), 0, so);
  // bne cr6,0x8225efc4
  if (!cr6.eq) goto loc_8225EFC4;
  // cmpwi cr6,r29,3
  cr6 = lifted::Compare<int32_t>(int32_t(r29), 3, so);
  // bne cr6,0x8225efe0
  if (!cr6.eq) goto loc_8225EFE0;
  // li r3,120
  r3 = uint64_t(int64_t(120));
  // b 0x8225efd8
  goto loc_8225EFD8;
loc_8225EFC4:
  // cmpwi cr6,r30,3
  cr6 = lifted::Compare<int32_t>(int32_t(r30), 3, so);
  // bne cr6,0x8225efe0
  if (!cr6.eq) goto loc_8225EFE0;
  // cmpwi cr6,r29,0
  cr6 = lifted::Compare<int32_t>(int32_t(r29), 0, so);
  // bne cr6,0x8225efe0
  if (!cr6.eq) goto loc_8225EFE0;
  // li r3,0
  r3 = uint64_t(int64_t(0));
loc_8225EFD8:
  // bl 0x8225ea38
  // (left out: dead in C++)
  r3 = f8225EA38(r1, r13, r3);
  // b 0x8225f014
  goto loc_8225F014;
loc_8225EFE0:
  // cmpwi cr6,r28,-1
  cr6 = lifted::Compare<int32_t>(int32_t(r28), -1, so);
  // bne cr6,0x8225eff0
  if (!cr6.eq) goto loc_8225EFF0;
  // li r4,17
  r4 = uint64_t(int64_t(17));
  // b 0x8225effc
  goto loc_8225EFFC;
loc_8225EFF0:
  // cmpwi cr6,r28,1
  cr6 = lifted::Compare<int32_t>(int32_t(r28), 1, so);
  // bne cr6,0x8225f014
  if (!cr6.eq) goto loc_8225F014;
  // li r4,18
  r4 = uint64_t(int64_t(18));
loc_8225EFFC:
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8225F014, r31)); r3 = o.r3; f1 = o.f1; }
loc_8225F014:
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // rlwinm r10,r29,2,0,29
  r10 = __builtin_rotateleft64(uint32_t(r29) | (r29 << 32), 2) & 0xFFFFFFFC;
  // addi r11,r11,6016
  r11 = uint64_t(int64_t(int64_t(r11) + 6016));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r31
  r3 = r31;
  // lwzx r6,r10,r11
  r6 = guest::LoadU32(uint32_t(r10) + uint32_t(r11));
  // bl 0x8211c1f8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetText(LIFTED_ARGS(0x8225F034, r31)); r3 = o.r3; f1 = o.f1; }
  // li r6,1
  r6 = uint64_t(int64_t(1));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c570
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ScrollText(LIFTED_ARGS(0x8225F048, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c5f8
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8211C5F8(LIFTED_ARGS(0x8225F058, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,0(r27)
  guest::StoreU32(uint32_t(r27) + 0, uint32_t(r11));
loc_8225F060:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x8225F06C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // addi r1,r1,144
  r1 = uint64_t(int64_t(int64_t(r1) + 144));
  // b 0x825a6ed4
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_82260758: lifted from generated/ by lift.py.
lifted::Result f82260758(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10) {
  ITC_NATIVE_RUNNING("sub_82260758 (lifted)");
  uint64_t r4 = 0, r11 = 0, r12 = 0, r30 = 0, r31 = 0;
  double f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // stw r12,-8(r1)
  guest::StoreU32(uint32_t(r1) + -8, uint32_t(r12));
  // std r30,-24(r1)
  guest::StoreU64(uint32_t(r1) + -24, r30);
  // std r31,-16(r1)
  guest::StoreU64(uint32_t(r1) + -16, r31);
  // stwu r1,-112(r1)
  ea = -112 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // mr r30,r3
  r30 = r3;
  // li r31,0
  r31 = uint64_t(int64_t(0));
  // bl 0x8214d7a0
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8214D7A0(LIFTED_ARGS(0x82260778, r31)); r3 = o.r3; f1 = o.f1; }
  // bl 0x822956f0
  // (left out: dead in C++)
  { const lifted::Result o = game::GetTickCount(LIFTED_ARGS(0x8226077C, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // lwz r11,29420(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 29420);
  // subf r11,r11,r3
  r11 = r3 - r11;
  // cmplwi cr6,r11,10000
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 10000, so);
  // ble cr6,0x822607c4
  if (!cr6.gt) goto loc_822607C4;
  // li r3,3
  r3 = uint64_t(int64_t(3));
  // bl 0x8214b330
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8214B330(LIFTED_ARGS(0x82260798, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,0
  r11 = uint64_t(int64_t(0));
  // lis r10,-32127
  r10 = uint64_t(int64_t(-2105475072));
  // li r31,1
  r31 = uint64_t(int64_t(1));
  // stw r11,0(r30)
  guest::StoreU32(schema::NetTimeoutFlag(uint32_t(r30)).flag_address(), uint32_t(r11));
  // stw r11,24876(r10)
  guest::StoreU32(uint32_t(r10) + 24876, uint32_t(r11));
  // lis r10,-32127
  r10 = uint64_t(int64_t(-2105475072));
  // stw r11,24880(r10)
  guest::StoreU32(uint32_t(r10) + 24880, uint32_t(r11));
  // lis r10,-32127
  r10 = uint64_t(int64_t(-2105475072));
  // stw r11,24884(r10)
  guest::StoreU32(uint32_t(r10) + 24884, uint32_t(r11));
  // lis r10,-32127
  r10 = uint64_t(int64_t(-2105475072));
  // stw r11,24888(r10)
  guest::StoreU32(uint32_t(r10) + 24888, uint32_t(r11));
loc_822607C4:
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // lwz r11,27304(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 27304);
  // cmpwi cr6,r11,4096
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 4096, so);
  // bne cr6,0x822607e0
  if (!cr6.eq) goto loc_822607E0;
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // li r31,1
  r31 = uint64_t(int64_t(1));
  // stw r11,0(r30)
  guest::StoreU32(schema::NetTimeoutFlag(uint32_t(r30)).flag_address(), uint32_t(r11));
loc_822607E0:
  // mr r3,r31
  r3 = r31;
  // addi r1,r1,112
  r1 = uint64_t(int64_t(int64_t(r1) + 112));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // ld r30,-24(r1)
  r30 = guest::LoadU64(uint32_t(r1) + -24);
  // ld r31,-16(r1)
  r31 = guest::LoadU64(uint32_t(r1) + -16);
  // blr
  return {r3, f1};
}

lifted::Result e8216C798(const lifted::Args& a) {
  return f8216C798(a.r1, a.r13, a.r[0], a.r[4], a.r[5]);
}

lifted::Result e8216D328(const lifted::Args& a) {
  return f8216D328(a.r1, a.r13, a.r[0]);
}

lifted::Result e8216D7B8(const lifted::Args& a) {
  return f8216D7B8(a.r1, a.r13, a.r[0], a.f[0]);
}

lifted::Result e8217A758(const lifted::Args& a) {
  return f8217A758(a.r1, a.r13, a.r[0], a.r[1], a.r[2], a.r[3], a.r[4], a.r[5], a.r[6], a.f[0]);
}

lifted::Result e821B8290(const lifted::Args& a) {
  return f821B8290(a.r1, a.r13, a.r[2], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e821B8528(const lifted::Args& a) {
  f821B8528(a.r[0]);
  return {a.r[0], a.f[0]};
}

lifted::Result e821B88A0(const lifted::Args& a) {
  return f821B88A0(a.r1, a.r13, a.r[0], a.r[1], a.r[2], a.r[3], a.r[4], a.r[5], a.f[0]);
}

lifted::Result e82212100(const lifted::Args& a) {
  f82212100(a.r[0]);
  return {a.r[0], a.f[0]};
}

lifted::Result e822157E8(const lifted::Args& a) {
  f822157E8(a.r1, a.r[0], a.r[1], a.r[2]);
  return {a.r[0], a.f[0]};
}

lifted::Result e82215870(const lifted::Args& a) {
  return {f82215870(a.r1, a.r13), a.f[0]};
}

lifted::Result e822158E8(const lifted::Args& a) {
  return f822158E8(a.r1, a.r13, a.r[0], a.r[1], a.r[2]);
}

lifted::Result e82215C68(const lifted::Args& a) {
  return {f82215C68(a.r1, a.r13), a.f[0]};
}

lifted::Result e82215CB8(const lifted::Args& a) {
  return {f82215CB8(a.r1, a.r13), a.f[0]};
}

lifted::Result e82215E58(const lifted::Args& a) {
  return f82215E58(a.r1, a.r13, a.r[1], a.r[2], a.f[0]);
}

lifted::Result e82215F60(const lifted::Args& a) {
  return {f82215F60(a.r1, a.r13, a.r[0], a.r[1], a.f[0]), a.f[0]};
}

lifted::Result e82215FF8(const lifted::Args& a) {
  return {f82215FF8(a.r1, a.r13, a.r[1], a.r[2]), a.f[0]};
}

lifted::Result e822160A0(const lifted::Args& a) {
  return {f822160A0(a.r1, a.r13, a.r[1], a.r[2]), a.f[0]};
}

lifted::Result e82216118(const lifted::Args& a) {
  return {f82216118(a.r1, a.r13, a.r[0], a.r[1], a.f[0]), a.f[0]};
}

lifted::Result e822161D0(const lifted::Args& a) {
  return f822161D0(a.r1, a.r13, a.r[0], a.r[1], a.r[2], a.r[4], a.f[0]);
}

lifted::Result e82216428(const lifted::Args& a) {
  return {f82216428(a.r1, a.r13, a.r[1], a.r[2]), a.f[0]};
}

lifted::Result e82216578(const lifted::Args& a) {
  return f82216578(a.r1, a.r13, a.r[1], a.f[0]);
}

lifted::Result e82216708(const lifted::Args& a) {
  return f82216708(a.r1, a.r13, a.r[0], a.r[1], a.r[2], a.r[4], a.f[0]);
}

lifted::Result e82216830(const lifted::Args& a) {
  return {f82216830(a.r1, a.r13, a.r[0]), a.f[0]};
}

lifted::Result e82216850(const lifted::Args& a) {
  return f82216850(a.r1, a.r13, a.r[0]);
}

lifted::Result e82216908(const lifted::Args& a) {
  return f82216908(a.r1, a.r13, a.r[0], a.r[4], a.f[0]);
}

lifted::Result e82216950(const lifted::Args& a) {
  return f82216950(a.r1, a.r13, a.r[0], a.r[4]);
}

lifted::Result e82216A40(const lifted::Args& a) {
  return f82216A40(a.r1, a.r13, a.r[0], a.r[4], a.f[0]);
}

lifted::Result e8225DF98(const lifted::Args& a) {
  f8225DF98();
  return {a.r[0], a.f[0]};
}

lifted::Result e8225DFB8(const lifted::Args& a) {
  f8225DFB8();
  return {a.r[0], a.f[0]};
}

lifted::Result e8225E268(const lifted::Args& a) {
  f8225E268(a.r[0]);
  return {a.r[0], a.f[0]};
}

lifted::Result e8225E2F8(const lifted::Args& a) {
  f8225E2F8(a.r[1]);
  return {a.r[0], a.f[0]};
}

lifted::Result e8225E308(const lifted::Args& a) {
  return {f8225E308(a.r1, a.r13), a.f[0]};
}

lifted::Result e8225E3B0(const lifted::Args& a) {
  return f8225E3B0(a.r1, a.r13, a.r[0], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e8225E418(const lifted::Args& a) {
  return f8225E418(a.r1, a.r13, a.r[0], a.r[1], a.r[3], a.r[4], a.r[5], a.r[6], a.f[0]);
}

lifted::Result e8225E5C8(const lifted::Args& a) {
  return f8225E5C8(a.r1, a.r13, a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e8225E790(const lifted::Args& a) {
  return f8225E790(a.r1, a.r13, a.r[0], a.r[4], a.r[5], a.r[6], a.f[0]);
}

lifted::Result e8225E8D8(const lifted::Args& a) {
  return f8225E8D8(a.r1, a.r13, a.r[0], a.r[5], a.f[0]);
}

lifted::Result e8225E998(const lifted::Args& a) {
  return f8225E998(a.r1, a.r13, a.r[0], a.r[4], a.r[5], a.f[0]);
}

lifted::Result e8225EA38(const lifted::Args& a) {
  return {f8225EA38(a.r1, a.r13, a.r[0]), a.f[0]};
}

lifted::Result e8225EAA8(const lifted::Args& a) {
  return f8225EAA8(a.r1, a.r13, a.r[4], a.f[0]);
}

lifted::Result e8225EB40(const lifted::Args& a) {
  return f8225EB40(a.r1, a.r13, a.r[4], a.f[0]);
}

lifted::Result e8225EBC0(const lifted::Args& a) {
  return f8225EBC0(a.r1, a.r13, a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e8225EC70(const lifted::Args& a) {
  return f8225EC70(a.r1, a.r13, a.r[0], a.r[2], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e8225EF18(const lifted::Args& a) {
  return f8225EF18(a.r1, a.r13, a.r[0], a.r[4], a.r[5], a.r[6], a.f[0]);
}

lifted::Result e82260758(const lifted::Args& a) {
  return f82260758(a.r1, a.r13, a.r[0], a.r[2], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7]);
}

namespace {

const Registration kEntries[] = {
    {0x8216C798, e8216C798},
    {0x8216D328, e8216D328},
    {0x8216D7B8, e8216D7B8},
    {0x8217A758, e8217A758},
    {0x821B8290, e821B8290},
    {0x821B8528, e821B8528},
    {0x821B88A0, e821B88A0},
    {0x82212100, e82212100},
    {0x822157E8, e822157E8},
    {0x82215870, e82215870},
    {0x822158E8, e822158E8},
    {0x82215C68, e82215C68},
    {0x82215CB8, e82215CB8},
    {0x82215E58, e82215E58},
    {0x82215F60, e82215F60},
    {0x82215FF8, e82215FF8},
    {0x822160A0, e822160A0},
    {0x82216118, e82216118},
    {0x822161D0, e822161D0},
    {0x82216428, e82216428},
    {0x82216578, e82216578},
    {0x82216708, e82216708},
    {0x82216830, e82216830},
    {0x82216850, e82216850},
    {0x82216908, e82216908},
    {0x82216950, e82216950},
    {0x82216A40, e82216A40},
    {0x8225DF98, e8225DF98},
    {0x8225DFB8, e8225DFB8},
    {0x8225E268, e8225E268},
    {0x8225E2F8, e8225E2F8},
    {0x8225E308, e8225E308},
    {0x8225E3B0, e8225E3B0},
    {0x8225E418, e8225E418},
    {0x8225E5C8, e8225E5C8},
    {0x8225E790, e8225E790},
    {0x8225E8D8, e8225E8D8},
    {0x8225E998, e8225E998},
    {0x8225EA38, e8225EA38},
    {0x8225EAA8, e8225EAA8},
    {0x8225EB40, e8225EB40},
    {0x8225EBC0, e8225EBC0},
    {0x8225EC70, e8225EC70},
    {0x8225EF18, e8225EF18},
    {0x82260758, e82260758},
};

const bool kRegistered =
    (Register(kEntries, std::size(kEntries), &ITC_FLAG(native_lifted_037)), true);

}  // namespace

}  // namespace lifted
