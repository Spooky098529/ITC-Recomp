// Lift sweep batch 038 (docs/archived_docs/loops/lift-sweep.md): written by
// itc_recomp/tools/lift.py from generated/. Don't edit it by hand: run the
// tool again.

#include "lifted/entries.h"
#include "lifted/functions.h"
#include "lifted/names.h"
#include "lifted/sdk.h"
#include "multiplayer/race/results.h"
#include "schema/boot_mode.h"
#include "schema/car_makers.h"
#include "schema/menu_helpers.h"
#include "schema/menu_sounds.h"
#include "schema/mode_tick.h"
#include "schema/network_mode.h"
#include "schema/options_screen.h"
#include "schema/race_hud_machine.h"
#include "schema/stand_models.h"
#include "schema/system_services.h"
#include "schema/tuning_screen.h"
#include "schema/ui_movies_game.h"
#include "ui_movies/game.h"

#include "base/flags.h"
#include "base/log.h"

#include <bit>
#include <cstdlib>

#include "helpers/clock.h"

ITC_FLAG_BOOL(native_lifted_038, true, "ITC",
              "Run lift sweep batch 038's functions as lifted C++ (src/lifted/, "
              "docs/archived_docs/loops/lift-sweep.md) instead of the recompiled ones.");

// A call by address or an import passes every argument register and its
// return address and r31 (the per-object recorder's pairing key reads it).
#define LIFTED_ARGS(lr, r31) \
  lifted::Args { r1, r13, {r3, r4, r5, r6, r7, r8, r9, r10}, \
                 {f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12, f13}, {}, uint32_t(lr), \
                 uint32_t(r31) }

namespace lifted {

// sub_82263840: lifted from generated/ by lift.py.
lifted::Result f82263840(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_82263840 (lifted)");
  uint64_t r4 = 0, r5 = 0, r11 = 0, r12 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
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
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r30,r3
  r30 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,43
  r11 = uint64_t(int64_t(43));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x82263870, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // lwz r11,24912(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24912);
  // lwz r11,0(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 0);
  // cmplwi cr6,r11,1
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 1, so);
  // blt cr6,0x822638a4
  if (cr6.lt) goto loc_822638A4;
  // beq cr6,0x8226389c
  if (cr6.eq) goto loc_8226389C;
  // cmplwi cr6,r11,3
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 3, so);
  // bge cr6,0x822638c8
  if (!cr6.lt) goto loc_822638C8;
  // li r6,973
  r6 = uint64_t(int64_t(973));
  // b 0x822638b8
  goto loc_822638B8;
loc_8226389C:
  // li r6,972
  // By hand: Exit's (973), the second row since the player review's is gone.
  r6 = uint64_t(int64_t(973));
  // b 0x822638b8
  goto loc_822638B8;
loc_822638A4:
  // lwz r11,9680(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 9680);
  // li r6,971
  r6 = uint64_t(int64_t(971));
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // beq cr6,0x822638b8
  if (cr6.eq) goto loc_822638B8;
  // li r6,976
  r6 = uint64_t(int64_t(976));
loc_822638B8:
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c1f8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetText(LIFTED_ARGS(0x822638C8, r31)); r3 = o.r3; f1 = o.f1; }
loc_822638C8:
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c5f8
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8211C5F8(LIFTED_ARGS(0x822638D8, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // li r6,300
  r6 = uint64_t(int64_t(300));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r31
  r3 = r31;
  // lfs f1,2608(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r11) + 2608);
  f1 = double(temp.f32);
  // bl 0x8211c4f0
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8211C4F0(LIFTED_ARGS(0x822638F4, r31)); r3 = o.r3; f1 = o.f1; }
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
  { const lifted::Result o = game::UiMovie::ScrollText(LIFTED_ARGS(0x82263908, r31)); r3 = o.r3; f1 = o.f1; }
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

// sub_82263920: lifted from generated/ by lift.py.
uint64_t f82263920(uint64_t r1, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_82263920 (lifted)");
  uint64_t r3 = 0, r4 = 0, r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r31 = 0;
  double f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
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
  // li r11,43
  r11 = uint64_t(int64_t(43));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x82263948, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211ac00
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ShowNode(LIFTED_ARGS(0x8226395C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211ac48
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::HideNode(LIFTED_ARGS(0x8226396C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,2
  r5 = uint64_t(int64_t(2));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211ac48
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::HideNode(LIFTED_ARGS(0x8226397C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,10
  r5 = uint64_t(int64_t(10));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211ac48
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::HideNode(LIFTED_ARGS(0x8226398C, r31)); r3 = o.r3; f1 = o.f1; }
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
  { const lifted::Result o = game::UiMovie::SetNodeTexture(LIFTED_ARGS(0x822639A0, r31)); r3 = o.r3; f1 = o.f1; }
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
  { const lifted::Result o = game::UiMovie::SetNodeTexture(LIFTED_ARGS(0x822639B4, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r1,r1,112
  r1 = uint64_t(int64_t(int64_t(r1) + 112));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // ld r31,-16(r1)
  r31 = guest::LoadU64(uint32_t(r1) + -16);
  // blr
  return r3;
}

// sub_822639C8: lifted from generated/ by lift.py.
uint64_t f822639C8(uint64_t r1, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_822639C8 (lifted)");
  uint64_t r3 = 0, r4 = 0, r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r31 = 0;
  double f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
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
  // li r11,43
  r11 = uint64_t(int64_t(43));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x822639F0, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211ac00
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ShowNode(LIFTED_ARGS(0x82263A04, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211ac00
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ShowNode(LIFTED_ARGS(0x82263A14, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,2
  r5 = uint64_t(int64_t(2));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211ac48
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::HideNode(LIFTED_ARGS(0x82263A24, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,10
  r5 = uint64_t(int64_t(10));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211ac48
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::HideNode(LIFTED_ARGS(0x82263A34, r31)); r3 = o.r3; f1 = o.f1; }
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
  { const lifted::Result o = game::UiMovie::SetNodeTexture(LIFTED_ARGS(0x82263A48, r31)); r3 = o.r3; f1 = o.f1; }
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
  { const lifted::Result o = game::UiMovie::SetNodeTexture(LIFTED_ARGS(0x82263A5C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r6,2
  r6 = uint64_t(int64_t(2));
  // li r5,6
  r5 = uint64_t(int64_t(6));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a708
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeTexture(LIFTED_ARGS(0x82263A70, r31)); r3 = o.r3; f1 = o.f1; }
  // li r6,8
  r6 = uint64_t(int64_t(8));
  // li r5,7
  r5 = uint64_t(int64_t(7));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a708
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeTexture(LIFTED_ARGS(0x82263A84, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r1,r1,112
  r1 = uint64_t(int64_t(int64_t(r1) + 112));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // ld r31,-16(r1)
  r31 = guest::LoadU64(uint32_t(r1) + -16);
  // blr
  return r3;
}

// sub_82263A98: lifted from generated/ by lift.py.
uint64_t f82263A98(uint64_t r1, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_82263A98 (lifted)");
  uint64_t r3 = 0, r4 = 0, r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r31 = 0;
  double f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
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
  // li r11,43
  r11 = uint64_t(int64_t(43));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x82263AC0, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211ac00
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ShowNode(LIFTED_ARGS(0x82263AD4, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211ac00
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ShowNode(LIFTED_ARGS(0x82263AE4, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,2
  r5 = uint64_t(int64_t(2));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211ac48
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::HideNode(LIFTED_ARGS(0x82263AF4, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,10
  r5 = uint64_t(int64_t(10));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211ac48
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::HideNode(LIFTED_ARGS(0x82263B04, r31)); r3 = o.r3; f1 = o.f1; }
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
  { const lifted::Result o = game::UiMovie::SetNodeTexture(LIFTED_ARGS(0x82263B18, r31)); r3 = o.r3; f1 = o.f1; }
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
  { const lifted::Result o = game::UiMovie::SetNodeTexture(LIFTED_ARGS(0x82263B2C, r31)); r3 = o.r3; f1 = o.f1; }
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
  { const lifted::Result o = game::UiMovie::SetNodeTexture(LIFTED_ARGS(0x82263B40, r31)); r3 = o.r3; f1 = o.f1; }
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
  { const lifted::Result o = game::UiMovie::SetNodeTexture(LIFTED_ARGS(0x82263B54, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r1,r1,112
  r1 = uint64_t(int64_t(int64_t(r1) + 112));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // ld r31,-16(r1)
  r31 = guest::LoadU64(uint32_t(r1) + -16);
  // blr
  return r3;
}

// sub_82263B68: lifted from generated/ by lift.py.
lifted::Result f82263B68(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, double f1) {
  ITC_NATIVE_RUNNING("sub_82263B68 (lifted)");
  uint64_t r4 = 0, r5 = 0, r10 = 0, r11 = 0, r12 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0, ctr = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e84
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-160(r1)
  ea = -160 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // mr r27,r3
  r27 = r3;
  // lwz r11,9624(r27)
  r11 = guest::LoadU32(uint32_t(r27) + 9624);
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // beq cr6,0x82263c10
  if (cr6.eq) goto loc_82263C10;
  // lwz r11,9632(r27)
  r11 = guest::LoadU32(uint32_t(r27) + 9632);
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // beq cr6,0x82263c10
  if (cr6.eq) goto loc_82263C10;
  // lwz r11,9628(r27)
  r11 = guest::LoadU32(uint32_t(r27) + 9628);
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // beq cr6,0x82263c10
  if (cr6.eq) goto loc_82263C10;
  // lwz r11,9636(r27)
  r11 = guest::LoadU32(uint32_t(r27) + 9636);
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // beq cr6,0x82263c10
  if (cr6.eq) goto loc_82263C10;
  // lwz r11,9644(r27)
  r11 = guest::LoadU32(uint32_t(r27) + 9644);
  // li r29,1
  r29 = uint64_t(int64_t(1));
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // bne cr6,0x82263cc8
  if (!cr6.eq) goto loc_82263CC8;
  // lis r28,-32127
  r28 = uint64_t(int64_t(-2105475072));
  // lwz r10,24908(r28)
  r10 = guest::LoadU32(uint32_t(r28) + 24908);
  // lwz r11,0(r10)
  r11 = schema::PageObject(uint32_t(r10)).page_bits();
  // cmplwi cr6,r11,1
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 1, so);
  // blt cr6,0x82263c18
  if (cr6.lt) goto loc_82263C18;
  // beq cr6,0x82263bd8
  if (cr6.eq) goto loc_82263BD8;
  // cmplwi cr6,r11,6
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 6, so);
  // b 0x82263ce0
  goto loc_82263CE0;
loc_82263BD8:
  // lwz r11,0(r10)
  r11 = schema::PageObject(uint32_t(r10)).page_bits();
  // cmpwi r11,0
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // beq 0x82263be8
  if (cr0.eq) goto loc_82263BE8;
  // stw r11,8(r10)
  schema::PageObject(uint32_t(r10)).set_previous_page_bits(uint32_t(r11));
loc_82263BE8:
  // li r9,-1
  r9 = uint64_t(int64_t(-1));
  // li r11,4
  r11 = uint64_t(int64_t(4));
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // stw r9,16(r10)
  schema::PageObject(uint32_t(r10)).set_queued_step_bits(uint32_t(r9));
  // stw r11,12(r10)
  schema::PageObject(uint32_t(r10)).set_step_bits(uint32_t(r11));
  // stw r8,4(r10)
  schema::PageObject(uint32_t(r10)).set_next_page_bits(uint32_t(r8));
  // stw r9,0(r10)
  schema::PageObject(uint32_t(r10)).set_page_bits(uint32_t(r9));
loc_82263C04:
  // mr r3,r27
  r3 = r27;
  // bl 0x822639c8
  // (left out: dead in C++)
  r3 = f822639C8(r1, r13);
loc_82263C0C:
  // stw r29,9640(r27)
  guest::StoreU32(uint32_t(r27) + 9640, uint32_t(r29));
loc_82263C10:
  // addi r1,r1,160
  r1 = uint64_t(int64_t(int64_t(r1) + 160));
  // b 0x825a6ed4
  // (left out: dead in C++)
  return {r3, f1};
loc_82263C18:
  // lis r30,-32148
  r30 = uint64_t(int64_t(-2106851328));
  // stw r29,9648(r27)
  guest::StoreU32(uint32_t(r27) + 9648, uint32_t(r29));
  // li r11,0
  r11 = uint64_t(int64_t(0));
  // li r31,2
  r31 = uint64_t(int64_t(2));
  // addi r5,r1,80
  r5 = uint64_t(int64_t(int64_t(r1) + 80));
  // addi r4,r1,84
  r4 = uint64_t(int64_t(int64_t(r1) + 84));
  // lwz r3,23680(r30)
  r3 = guest::LoadU32(uint32_t(r30) + 23680);
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // stw r31,84(r1)
  guest::StoreU32(uint32_t(r1) + 84, uint32_t(r31));
  // lwz r11,0(r3)
  r11 = lifted::VtableWord(uint32_t(r3));
  // lwz r11,52(r11)
  r11 = guest::LoadU32(schema::AudioManagerVtable(uint32_t(r11)).stop_cue_address());
  // mtctr r11
  ctr = r11;
  // bctrl
  // (left out: dead in C++)
  { const lifted::Result o = lifted::Call(uint32_t(uint32_t(ctr)), LIFTED_ARGS(0x82263C4C, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r3,23680(r30)
  r3 = guest::LoadU32(uint32_t(r30) + 23680);
  // stw r31,88(r1)
  guest::StoreU32(uint32_t(r1) + 88, uint32_t(r31));
  // addi r4,r1,88
  r4 = uint64_t(int64_t(int64_t(r1) + 88));
  // lwz r11,0(r3)
  r11 = lifted::VtableWord(uint32_t(r3));
  // lwz r11,20(r11)
  r11 = guest::LoadU32(schema::AudioManagerVtable(uint32_t(r11)).release_bank_address());
  // mtctr r11
  ctr = r11;
  // bctrl
  // (left out: dead in C++)
  { const lifted::Result o = lifted::Call(uint32_t(uint32_t(ctr)), LIFTED_ARGS(0x82263C68, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r4,r1,92
  r4 = uint64_t(int64_t(int64_t(r1) + 92));
  // addi r3,r1,96
  r3 = uint64_t(int64_t(int64_t(r1) + 96));
  // stw r29,92(r1)
  guest::StoreU32(uint32_t(r1) + 92, uint32_t(r29));
  // stw r29,96(r1)
  guest::StoreU32(uint32_t(r1) + 96, uint32_t(r29));
  // bl 0x82175850
  // (left out: dead in C++)
  { const lifted::Result o = game::Sound::Play(LIFTED_ARGS(0x82263C7C, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // lwz r11,27304(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 27304);
  // cmpwi cr6,r11,4103
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 4103, so);
  // beq cr6,0x82263c94
  if (cr6.eq) goto loc_82263C94;
  // cmpwi cr6,r11,4107
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 4107, so);
  // bne cr6,0x82263c98
  if (!cr6.eq) goto loc_82263C98;
loc_82263C94:
  // bl 0x82260800
  // (left out: dead in C++)
  { const lifted::Result o = f82260800(r1, r13, r5, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
loc_82263C98:
  // li r3,3
  r3 = uint64_t(int64_t(3));
  // bl 0x8214b330
  // (left out: dead in C++)
  { const lifted::Result o = f8214B330(r1, r13, r3, r5, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24908(r28)
  r11 = guest::LoadU32(uint32_t(r28) + 24908);
  // lwz r10,0(r11)
  r10 = schema::PageObject(uint32_t(r11)).page_bits();
  // cmpwi cr6,r10,2
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 2, so);
  // beq cr6,0x82263cb4
  if (cr6.eq) goto loc_82263CB4;
  // stw r10,8(r11)
  schema::PageObject(uint32_t(r11)).set_previous_page_bits(uint32_t(r10));
loc_82263CB4:
  // li r9,-1
  r9 = uint64_t(int64_t(-1));
  // stw r31,0(r11)
  schema::PageObject(uint32_t(r11)).set_page_bits(uint32_t(r31));
  // stw r9,12(r11)
  schema::PageObject(uint32_t(r11)).set_step_bits(uint32_t(r9));
  // stw r9,16(r11)
  schema::PageObject(uint32_t(r11)).set_queued_step_bits(uint32_t(r9));
  // b 0x82263c0c
  goto loc_82263C0C;
loc_82263CC8:
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // lwz r10,24908(r11)
  r10 = guest::LoadU32(uint32_t(r11) + 24908);
  // lwz r11,0(r10)
  r11 = schema::PageObject(uint32_t(r10)).page_bits();
  // cmpwi r11,0
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // beq 0x82263c04
  if (cr0.eq) goto loc_82263C04;
  // cmpwi cr6,r11,6
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 6, so);
loc_82263CE0:
  // bne cr6,0x82263c0c
  if (!cr6.eq) goto loc_82263C0C;
  // lwz r11,0(r10)
  r11 = schema::PageObject(uint32_t(r10)).page_bits();
  // cmpwi r11,0
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // beq 0x82263cf4
  if (cr0.eq) goto loc_82263CF4;
  // stw r11,8(r10)
  schema::PageObject(uint32_t(r10)).set_previous_page_bits(uint32_t(r11));
loc_82263CF4:
  // li r11,0
  r11 = uint64_t(int64_t(0));
  // li r9,-1
  r9 = uint64_t(int64_t(-1));
  // lis r30,-32127
  r30 = uint64_t(int64_t(-2105475072));
  // li r31,2
  r31 = uint64_t(int64_t(2));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // stw r11,12(r10)
  schema::PageObject(uint32_t(r10)).set_step_bits(uint32_t(r11));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // stw r29,16(r10)
  schema::PageObject(uint32_t(r10)).set_queued_step_bits(uint32_t(r29));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // stw r11,4(r10)
  schema::PageObject(uint32_t(r10)).set_next_page_bits(uint32_t(r11));
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // stw r9,0(r10)
  schema::PageObject(uint32_t(r10)).set_page_bits(uint32_t(r9));
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // lwz r10,24912(r30)
  r10 = guest::LoadU32(uint32_t(r30) + 24912);
  // stw r11,12(r10)
  guest::StoreU32(uint32_t(r10) + 12, uint32_t(r11));
  // stw r31,16(r10)
  guest::StoreU32(uint32_t(r10) + 16, uint32_t(r31));
  // stw r29,20(r10)
  guest::StoreU32(uint32_t(r10) + 20, uint32_t(r29));
  // stw r11,0(r10)
  guest::StoreU32(uint32_t(r10) + 0, uint32_t(r11));
  // stw r11,4(r10)
  guest::StoreU32(uint32_t(r10) + 4, uint32_t(r11));
  // stw r11,8(r10)
  guest::StoreU32(uint32_t(r10) + 8, uint32_t(r11));
  // stw r11,40(r10)
  guest::StoreU32(uint32_t(r10) + 40, uint32_t(r11));
  // stw r11,48(r10)
  guest::StoreU32(uint32_t(r10) + 48, uint32_t(r11));
  // stw r11,52(r10)
  guest::StoreU32(uint32_t(r10) + 52, uint32_t(r11));
  // stw r11,36(r10)
  guest::StoreU32(uint32_t(r10) + 36, uint32_t(r11));
  // stw r11,64(r10)
  guest::StoreU32(uint32_t(r10) + 64, uint32_t(r11));
  // stw r11,24(r10)
  guest::StoreU32(uint32_t(r10) + 24, uint32_t(r11));
  // stw r11,28(r10)
  guest::StoreU32(uint32_t(r10) + 28, uint32_t(r11));
  // stw r11,32(r10)
  guest::StoreU32(uint32_t(r10) + 32, uint32_t(r11));
  // bl 0x8209d0c8
  // (left out: dead in C++)
  { const lifted::Result o = game::ScreenFades::FadeOut(LIFTED_ARGS(0x82263D68, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24912(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24912);
  // lwz r10,0(r11)
  r10 = guest::LoadU32(uint32_t(r11) + 0);
  // stw r10,4(r11)
  guest::StoreU32(uint32_t(r11) + 4, uint32_t(r10));
  // stw r31,0(r11)
  guest::StoreU32(uint32_t(r11) + 0, uint32_t(r31));
  // b 0x82263c0c
  goto loc_82263C0C;
}

// sub_82263E20: lifted from generated/ by lift.py.
lifted::Result f82263E20(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r7, uint64_t r8, uint64_t r9, double f1) {
  ITC_NATIVE_RUNNING("sub_82263E20 (lifted)");
  uint64_t r5 = 0, r6 = 0, r10 = 0, r11 = 0, r12 = 0, r22 = 0, r23 = 0, r24 = 0, r25 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f0 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t so = 0;
  lifted::Temp temp{};
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e70
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-512(r1)
  ea = -512 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // mr r28,r3
  r28 = r3;
  // li r3,0
  r3 = uint64_t(int64_t(0));
  // mr r23,r4
  r23 = r4;
  // bl 0x8209f658
  // (left out: dead in C++)
  { const lifted::Result o = game::Players::SignedInSlot(LIFTED_ARGS(0x82263E3C, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // li r30,43
  r30 = uint64_t(int64_t(43));
  // addi r11,r11,23756
  r11 = uint64_t(int64_t(int64_t(r11) + 23756));
  // mr r24,r3
  r24 = r3;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // mr r3,r11
  r3 = r11;
  // stw r30,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r30));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x82263E5C, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r23)
  r11 = guest::LoadU32(uint32_t(r23) + 0);
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // li r22,1
  r22 = uint64_t(int64_t(1));
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x82264258
  if (!cr6.eq) goto loc_82264258;
  // lis r25,-32148
  r25 = uint64_t(int64_t(-2106851328));
  // li r5,3
  r5 = uint64_t(int64_t(3));
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // mr r3,r31
  r3 = r31;
  // lwz r11,28180(r25)
  r11 = guest::LoadU32(uint32_t(r25) + 28180);
  // cmplwi cr6,r11,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 0, so);
  // bne cr6,0x82263e9c
  if (!cr6.eq) goto loc_82263E9C;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x82263E90, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // lfs f0,-31148(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r11) + -31148);
  f0 = double(temp.f32);
  // b 0x82263ea8
  goto loc_82263EA8;
loc_82263E9C:
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x82263EA0, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // lfs f0,8108(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r11) + 8108);
  f0 = double(temp.f32);
loc_82263EA8:
  // stfs f0,16(r3)
  lifted::ScalarFloatMode();
  temp.f32 = float(f0);
  schema::UiMovie(uint32_t(r3)).set_live_scene_bits(temp.u32);
  // By hand: the mark is the match's, not the rounds': a ranked one is also won
  // by the opponent leaving.
  r11 = multiplayer::race::MarkIsLost();
  r10 = multiplayer::race::MarkIsWon();
  // cmpw cr6,r11,r10
  cr6 = lifted::Compare<int32_t>(int32_t(r11), int32_t(r10), so);
  // bge cr6,0x82263ec4
  if (!cr6.lt) goto loc_82263EC4;
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // b 0x82263edc
  goto loc_82263EDC;
loc_82263EC4:
  // ble cr6,0x82263ed8
  if (!cr6.gt) goto loc_82263ED8;
  // lwz r11,9676(r28)
  r11 = guest::LoadU32(uint32_t(r28) + 9676);
  // li r6,1
  r6 = uint64_t(int64_t(1));
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // beq cr6,0x82263edc
  if (cr6.eq) goto loc_82263EDC;
loc_82263ED8:
  // li r6,3
  r6 = uint64_t(int64_t(3));
loc_82263EDC:
  // li r5,25
  r5 = uint64_t(int64_t(25));
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a708
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeTexture(LIFTED_ARGS(0x82263EEC, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r26,-32148
  r26 = uint64_t(int64_t(-2106851328));
loc_82263EF0:
  // lwz r11,29312(r26)
  r11 = guest::LoadU32(uint32_t(r26) + 29312);
  // addi r10,r30,-43
  r10 = uint64_t(int64_t(int64_t(r30) + -43));
  // mr r3,r31
  r3 = r31;
  // cmplw cr6,r11,r10
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), uint32_t(r10), so);
  // ble cr6,0x82263fa4
  if (!cr6.gt) goto loc_82263FA4;
  // lwz r11,9668(r28)
  r11 = guest::LoadU32(uint32_t(r28) + 9668);
  // addi r27,r30,-43
  r27 = uint64_t(int64_t(int64_t(r30) + -43));
  // addi r29,r30,-3
  r29 = uint64_t(int64_t(int64_t(r30) + -3));
  // cmpw cr6,r11,r27
  cr6 = lifted::Compare<int32_t>(int32_t(r11), int32_t(r27), so);
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // mr r4,r29
  r4 = r29;
  // ble cr6,0x82263f2c
  if (!cr6.gt) goto loc_82263F2C;
  // bl 0x8211ac00
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ShowNode(LIFTED_ARGS(0x82263F24, r31)); r3 = o.r3; f1 = o.f1; }
  // li r6,1
  r6 = uint64_t(int64_t(1));
  // b 0x82263f34
  goto loc_82263F34;
loc_82263F2C:
  // bl 0x8211ac48
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::HideNode(LIFTED_ARGS(0x82263F30, r31)); r3 = o.r3; f1 = o.f1; }
  // li r6,0
  r6 = uint64_t(int64_t(0));
loc_82263F34:
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // mr r4,r29
  r4 = r29;
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a708
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeTexture(LIFTED_ARGS(0x82263F44, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,9672(r28)
  r11 = guest::LoadU32(uint32_t(r28) + 9672);
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // cmpw cr6,r11,r27
  cr6 = lifted::Compare<int32_t>(int32_t(r11), int32_t(r27), so);
  // mr r4,r30
  r4 = r30;
  // mr r3,r31
  r3 = r31;
  // ble cr6,0x82263f68
  if (!cr6.gt) goto loc_82263F68;
  // bl 0x8211ac00
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ShowNode(LIFTED_ARGS(0x82263F60, r31)); r3 = o.r3; f1 = o.f1; }
  // li r6,1
  r6 = uint64_t(int64_t(1));
  // b 0x82263f70
  goto loc_82263F70;
loc_82263F68:
  // bl 0x8211ac48
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::HideNode(LIFTED_ARGS(0x82263F6C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r6,0
  r6 = uint64_t(int64_t(0));
loc_82263F70:
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // mr r4,r30
  r4 = r30;
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a708
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeTexture(LIFTED_ARGS(0x82263F80, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r5,r29
  r5 = r29;
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211ac00
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ShowNode(LIFTED_ARGS(0x82263F90, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r5,r30
  r5 = r30;
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211ac00
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ShowNode(LIFTED_ARGS(0x82263FA0, r31)); r3 = o.r3; f1 = o.f1; }
  // b 0x82263fc0
  goto loc_82263FC0;
loc_82263FA4:
  // addi r5,r30,-3
  r5 = uint64_t(int64_t(int64_t(r30) + -3));
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // bl 0x8211ac48
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::HideNode(LIFTED_ARGS(0x82263FB0, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r5,r30
  r5 = r30;
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211ac48
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::HideNode(LIFTED_ARGS(0x82263FC0, r31)); r3 = o.r3; f1 = o.f1; }
loc_82263FC0:
  // addi r30,r30,1
  r30 = uint64_t(int64_t(int64_t(r30) + 1));
  // addi r11,r30,-43
  r11 = uint64_t(int64_t(int64_t(r30) + -43));
  // cmpwi cr6,r11,3
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 3, so);
  // blt cr6,0x82263ef0
  if (cr6.lt) goto loc_82263EF0;
  // li r6,312
  r6 = uint64_t(int64_t(312));
  // li r5,5
  r5 = uint64_t(int64_t(5));
  // li r4,3
  r4 = uint64_t(int64_t(3));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c1f8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetText(LIFTED_ARGS(0x82263FE4, r31)); r3 = o.r3; f1 = o.f1; }
  // li r6,315
  // By hand: Exit, in the row of the player review, which was Xbox Live's.
  r6 = uint64_t(int64_t(115));
  // li r5,6
  r5 = uint64_t(int64_t(6));
  // li r4,3
  r4 = uint64_t(int64_t(3));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c1f8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetText(LIFTED_ARGS(0x82263FF8, r31)); r3 = o.r3; f1 = o.f1; }
  // By hand: the third row stays empty (Exit's in the original).
  ui_movies::ClearText(uint32_t(r31), 3, 7);
  // lwz r11,28180(r25)
  r11 = guest::LoadU32(uint32_t(r25) + 28180);
  // li r5,8
  r5 = uint64_t(int64_t(8));
  // cmplwi cr6,r11,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 0, so);
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // mr r3,r31
  r3 = r31;
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // beq cr6,0x8226402c
  if (cr6.eq) goto loc_8226402C;
  // li r6,1
  r6 = uint64_t(int64_t(1));
loc_8226402C:
  // bl 0x8211a708
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeTexture(LIFTED_ARGS(0x82264030, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r3,r28
  r3 = r28;
  // bl 0x82263840
  // (left out: dead in C++)
  { const lifted::Result o = f82263840(r1, r13, r3, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // rlwinm r5,r24,5,0,26
  r5 = __builtin_rotateleft64(uint32_t(r24) | (r24 << 32), 5) & 0xFFFFFFE0;
  // addi r11,r11,30320
  r11 = uint64_t(int64_t(int64_t(r11) + 30320));
  // li r10,0
  r10 = uint64_t(int64_t(0));
  // addi r11,r11,14
  r11 = uint64_t(int64_t(int64_t(r11) + 14));
  // li r9,0
  r9 = uint64_t(int64_t(0));
  // li r8,256
  r8 = uint64_t(int64_t(256));
  // addi r7,r1,160
  r7 = uint64_t(int64_t(int64_t(r1) + 160));
  // li r6,-1
  r6 = uint64_t(int64_t(-1));
  // add r5,r5,r11
  r5 = r5 + r11;
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // li r3,0
  r3 = uint64_t(int64_t(0));
  // bl 0x82296720
  // (left out: dead in C++)
  { const lifted::Result o = game::WideCharToMultiByte(LIFTED_ARGS(0x8226406C, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r6,r1,160
  r6 = uint64_t(int64_t(int64_t(r1) + 160));
  // li r5,32
  r5 = uint64_t(int64_t(32));
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c2c8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetCharText(r1, r13, r3, r4, r5, r6, r7, r8, r9, f1); r3 = o.r3; f1 = o.f1; }
  // addi r3,r1,128
  r3 = uint64_t(int64_t(int64_t(r1) + 128));
  // bl 0x822606b8
  // (left out: dead in C++)
  f822606B8(r3);
  // mr r11,r3
  r11 = r3;
  // addi r10,r1,96
  r10 = uint64_t(int64_t(int64_t(r1) + 96));
  // addi r6,r1,96
  r6 = uint64_t(int64_t(int64_t(r1) + 96));
  // li r5,36
  r5 = uint64_t(int64_t(36));
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // ld r9,0(r11)
  r9 = guest::LoadU64(uint32_t(r11) + 0);
  // mr r3,r31
  r3 = r31;
  // std r9,0(r10)
  guest::StoreU64(uint32_t(r10) + 0, r9);
  // ld r9,8(r11)
  r9 = guest::LoadU64(uint32_t(r11) + 8);
  // std r9,8(r10)
  guest::StoreU64(uint32_t(r10) + 8, r9);
  // ld r9,16(r11)
  r9 = guest::LoadU64(uint32_t(r11) + 16);
  // std r9,16(r10)
  guest::StoreU64(uint32_t(r10) + 16, r9);
  // ld r11,24(r11)
  r11 = guest::LoadU64(uint32_t(r11) + 24);
  // std r11,24(r10)
  guest::StoreU64(uint32_t(r10) + 24, r11);
  // bl 0x8211c2c8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetCharText(r1, r13, r3, r4, r5, r6, r7, r8, r9, f1); r3 = o.r3; f1 = o.f1; }
  // lwz r11,28180(r25)
  r11 = guest::LoadU32(uint32_t(r25) + 28180);
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // cmplwi cr6,r11,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 0, so);
  // mr r3,r31
  r3 = r31;
  // bne cr6,0x82264180
  if (!cr6.eq) goto loc_82264180;
  // li r6,324
  r6 = uint64_t(int64_t(324));
  // li r5,26
  r5 = uint64_t(int64_t(26));
  // bl 0x8211c1f8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetText(LIFTED_ARGS(0x822640E4, r31)); r3 = o.r3; f1 = o.f1; }
  // li r6,317
  r6 = uint64_t(int64_t(317));
  // li r5,27
  r5 = uint64_t(int64_t(27));
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c1f8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetText(LIFTED_ARGS(0x822640F8, r31)); r3 = o.r3; f1 = o.f1; }
  // li r6,318
  r6 = uint64_t(int64_t(318));
  // li r5,28
  r5 = uint64_t(int64_t(28));
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c1f8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetText(LIFTED_ARGS(0x8226410C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r6,8
  r6 = uint64_t(int64_t(8));
  // li r5,29
  r5 = uint64_t(int64_t(29));
  // lwz r7,9652(r28)
  r7 = guest::LoadU32(uint32_t(r28) + 9652);
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c1f8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetText(LIFTED_ARGS(0x82264124, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r10,152
  r10 = uint64_t(int64_t(9961472));
  // lwz r11,9656(r28)
  r11 = guest::LoadU32(uint32_t(r28) + 9656);
  // ori r10,r10,38527
  r10 = r10 | 38527;
  // cmplw cr6,r11,r10
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), uint32_t(r10), so);
  // ble cr6,0x8226413c
  if (!cr6.gt) goto loc_8226413C;
  // mr r11,r10
  r11 = r10;
loc_8226413C:
  // mr r7,r11
  r7 = r11;
  // li r6,8
  r6 = uint64_t(int64_t(8));
  // li r5,30
  r5 = uint64_t(int64_t(30));
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c1f8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetText(LIFTED_ARGS(0x82264154, r31)); r3 = o.r3; f1 = o.f1; }
  // li r6,8
  r6 = uint64_t(int64_t(8));
  // li r5,31
  r5 = uint64_t(int64_t(31));
  // lwz r7,9660(r28)
  r7 = guest::LoadU32(uint32_t(r28) + 9660);
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c1f8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetText(LIFTED_ARGS(0x8226416C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,11
  r5 = uint64_t(int64_t(11));
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211ac00
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ShowNode(LIFTED_ARGS(0x8226417C, r31)); r3 = o.r3; f1 = o.f1; }
  // b 0x82264188
  goto loc_82264188;
loc_82264180:
  // li r5,11
  r5 = uint64_t(int64_t(11));
  // bl 0x8211ac48
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::HideNode(LIFTED_ARGS(0x82264188, r31)); r3 = o.r3; f1 = o.f1; }
loc_82264188:
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,3
  r4 = uint64_t(int64_t(3));
  // mr r3,r31
  r3 = r31;
  // lwz r11,24912(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24912);
  // lwz r30,0(r11)
  r30 = guest::LoadU32(uint32_t(r11) + 0);
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x822641A4, r31)); r3 = o.r3; f1 = o.f1; }
  // mulli r11,r30,40
  r11 = uint64_t(int64_t(static_cast<int64_t>(r30 * static_cast<uint64_t>(40))));
  // extsw r10,r11
  r10 = uint64_t(int64_t(int32_t(r11)));
  // mr r11,r3
  r11 = r3;
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // std r10,80(r1)
  guest::StoreU64(uint32_t(r1) + 80, r10);
  // lfd f0,80(r1)
  lifted::ScalarFloatMode();
  f0 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 80)));
  // fcfid f0,f0
  f0 = double(std::bit_cast<int64_t>(f0));
  // li r4,66
  r4 = uint64_t(int64_t(66));
  // mr r3,r31
  r3 = r31;
  // frsp f0,f0
  f0 = double(float(f0));
  // stfs f0,16(r11)
  temp.f32 = float(f0);
  schema::UiMovie(uint32_t(r11)).set_live_scene_bits(temp.u32);
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x822641E0, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,66
  r4 = uint64_t(int64_t(66));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dde0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopNamed(LIFTED_ARGS(0x822641EC, r31)); r3 = o.r3; f1 = o.f1; }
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
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x82264208, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dde0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopNamed(LIFTED_ARGS(0x82264214, r31)); r3 = o.r3; f1 = o.f1; }
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,65
  r4 = uint64_t(int64_t(65));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x82264230, r31)); r3 = o.r3; f1 = o.f1; }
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
  { const lifted::Result o = game::ScreenFades::FadeIn(LIFTED_ARGS(0x8226424C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,0
  r11 = uint64_t(int64_t(0));
  // stw r11,9688(r28)
  guest::StoreU32(uint32_t(r28) + 9688, uint32_t(r11));
  // stw r22,0(r23)
  guest::StoreU32(uint32_t(r23) + 0, uint32_t(r22));
loc_82264258:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x82264264, r31)); r3 = o.r3; f1 = o.f1; }
  // cmpwi r3,0
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  // bne 0x82264270
  if (!cr0.eq) goto loc_82264270;
  // stw r22,9688(r28)
  guest::StoreU32(uint32_t(r28) + 9688, uint32_t(r22));
loc_82264270:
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
  // rlwinm r11,r11,27,31,31
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 27) & 0x1;
  // xori r11,r11,1
  r11 = r11 ^ 1;
  // cmpwi r11,0
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne 0x822642a8
  if (!cr0.eq) goto loc_822642A8;
  // lwz r11,9688(r28)
  r11 = guest::LoadU32(uint32_t(r28) + 9688);
  // mr r3,r22
  r3 = r22;
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x822642ac
  if (!cr6.eq) goto loc_822642AC;
loc_822642A8:
  // li r3,0
  r3 = uint64_t(int64_t(0));
loc_822642AC:
  // addi r1,r1,512
  r1 = uint64_t(int64_t(int64_t(r1) + 512));
  // b 0x825a6ec0
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_822642B8: lifted from generated/ by lift.py.
lifted::Result f822642B8(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_822642B8 (lifted)");
  uint64_t r5 = 0, r11 = 0, r12 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f0 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  lifted::Temp temp{};
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e88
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
  // li r11,43
  r11 = uint64_t(int64_t(43));
  // mr r28,r4
  r28 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x822642E4, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r28)
  r11 = guest::LoadU32(uint32_t(r28) + 0);
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x822643a4
  if (!cr6.eq) goto loc_822643A4;
  // lis r30,-32127
  r30 = uint64_t(int64_t(-2105475072));
  // mr r3,r31
  r3 = r31;
  // lwz r11,24912(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24912);
  // lwz r11,4(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 4);
  // addi r4,r11,7
  r4 = uint64_t(int64_t(int64_t(r11) + 7));
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8226430C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,17
  r4 = uint64_t(int64_t(17));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x82264318, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,18
  r4 = uint64_t(int64_t(18));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x82264324, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r3,r29
  r3 = r29;
  // bl 0x82263840
  // (left out: dead in C++)
  { const lifted::Result o = f82263840(r1, r13, r3, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24912(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24912);
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,3
  r4 = uint64_t(int64_t(3));
  // mr r3,r31
  r3 = r31;
  // lwz r29,0(r11)
  r29 = guest::LoadU32(uint32_t(r11) + 0);
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x82264344, r31)); r3 = o.r3; f1 = o.f1; }
  // mulli r11,r29,40
  r11 = uint64_t(int64_t(static_cast<int64_t>(r29 * static_cast<uint64_t>(40))));
  // extsw r10,r11
  r10 = uint64_t(int64_t(int32_t(r11)));
  // mr r11,r3
  r11 = r3;
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // std r10,80(r1)
  guest::StoreU64(uint32_t(r1) + 80, r10);
  // lfd f0,80(r1)
  lifted::ScalarFloatMode();
  f0 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 80)));
  // fcfid f0,f0
  f0 = double(std::bit_cast<int64_t>(f0));
  // mr r3,r31
  r3 = r31;
  // frsp f0,f0
  f0 = double(float(f0));
  // stfs f0,16(r11)
  temp.f32 = float(f0);
  schema::UiMovie(uint32_t(r11)).set_live_scene_bits(temp.u32);
  // lwz r11,24912(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24912);
  // lwz r11,0(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 0);
  // addi r4,r11,7
  r4 = uint64_t(int64_t(int64_t(r11) + 7));
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x82264388, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24912(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24912);
  // mr r3,r31
  r3 = r31;
  // lwz r11,0(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 0);
  // addi r4,r11,7
  r4 = uint64_t(int64_t(int64_t(r11) + 7));
  // bl 0x8211dde0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopNamed(LIFTED_ARGS(0x8226439C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,0(r28)
  guest::StoreU32(uint32_t(r28) + 0, uint32_t(r11));
loc_822643A4:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x822643B0, r31)); r3 = o.r3; f1 = o.f1; }
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // addi r1,r1,128
  r1 = uint64_t(int64_t(int64_t(r1) + 128));
  // b 0x825a6ed8
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_822643C0: lifted from generated/ by lift.py.
lifted::Result f822643C0(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r7, uint64_t r8, uint64_t r9, double f1) {
  ITC_NATIVE_RUNNING("sub_822643C0 (lifted)");
  uint64_t r5 = 0, r6 = 0, r10 = 0, r11 = 0, r12 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f0 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t so = 0;
  lifted::Temp temp{};
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e88
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-128(r1)
  ea = -128 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r28,r3
  r28 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,43
  r11 = uint64_t(int64_t(43));
  // mr r29,r4
  r29 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x822643EC, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 0);
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x82264598
  if (!cr6.eq) goto loc_82264598;
  // li r4,17
  r4 = uint64_t(int64_t(17));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x82264408, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,18
  r4 = uint64_t(int64_t(18));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x82264414, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r30,-32127
  r30 = uint64_t(int64_t(-2105475072));
  // lwz r11,24912(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24912);
  // lwz r10,4(r11)
  r10 = guest::LoadU32(uint32_t(r11) + 4);
  // cmpwi r10,0
  cr0 = lifted::Compare<int32_t>(int32_t(r10), 0, so);
  // bne 0x82264434
  if (!cr0.eq) goto loc_82264434;
  // lwz r9,9680(r28)
  r9 = guest::LoadU32(uint32_t(r28) + 9680);
  // cmpwi cr6,r9,1
  cr6 = lifted::Compare<int32_t>(int32_t(r9), 1, so);
  // bne cr6,0x82264444
  if (!cr6.eq) goto loc_82264444;
loc_82264434:
  // addi r4,r10,7
  r4 = uint64_t(int64_t(int64_t(r10) + 7));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x82264440, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24912(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24912);
loc_82264444:
  // lwz r11,0(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 0);
  // cmpwi r11,0
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne 0x822644b0
  if (!cr0.eq) goto loc_822644B0;
  // lwz r10,9680(r28)
  r10 = guest::LoadU32(uint32_t(r28) + 9680);
  // cmpwi cr6,r10,1
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 1, so);
  // beq cr6,0x822644b0
  if (cr6.eq) goto loc_822644B0;
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,31
  r4 = uint64_t(int64_t(31));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x82264478, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,31
  r4 = uint64_t(int64_t(31));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x82264484, r31)); r3 = o.r3; f1 = o.f1; }
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,1
  r6 = uint64_t(int64_t(1));
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // li r4,32
  r4 = uint64_t(int64_t(32));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x822644A0, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,32
  r4 = uint64_t(int64_t(32));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x822644AC, r31)); r3 = o.r3; f1 = o.f1; }
  // b 0x822644e0
  goto loc_822644E0;
loc_822644B0:
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // addi r4,r11,7
  r4 = uint64_t(int64_t(int64_t(r11) + 7));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x822644CC, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24912(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24912);
  // mr r3,r31
  r3 = r31;
  // lwz r11,0(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 0);
  // addi r4,r11,7
  r4 = uint64_t(int64_t(int64_t(r11) + 7));
  // bl 0x8211dde0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopNamed(LIFTED_ARGS(0x822644E0, r31)); r3 = o.r3; f1 = o.f1; }
loc_822644E0:
  // lwz r11,24912(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24912);
  // lwz r10,8(r11)
  r10 = guest::LoadU32(uint32_t(r11) + 8);
  // cmpwi cr6,r10,-1
  cr6 = lifted::Compare<int32_t>(int32_t(r10), -1, so);
  // bne cr6,0x8226452c
  if (!cr6.eq) goto loc_8226452C;
  // lwz r10,4(r11)
  r10 = guest::LoadU32(uint32_t(r11) + 4);
  // cmpwi cr6,r10,2
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 2, so);
  // bne cr6,0x82264524
  if (!cr6.eq) goto loc_82264524;
  // lwz r11,0(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 0);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x82264524
  if (!cr6.eq) goto loc_82264524;
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,3
  r4 = uint64_t(int64_t(3));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x82264518, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // lfs f0,2612(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r11) + 2612);
  f0 = double(temp.f32);
  // b 0x82264564
  goto loc_82264564;
loc_82264524:
  // li r4,17
  r4 = uint64_t(int64_t(17));
  // b 0x82264570
  goto loc_82264570;
loc_8226452C:
  // cmpwi cr6,r10,1
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 1, so);
  // bne cr6,0x82264588
  if (!cr6.eq) goto loc_82264588;
  // lwz r10,4(r11)
  r10 = guest::LoadU32(uint32_t(r11) + 4);
  // cmpwi cr6,r10,0
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 0, so);
  // bne cr6,0x8226456c
  if (!cr6.eq) goto loc_8226456C;
  // lwz r11,0(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 0);
  // cmpwi cr6,r11,2
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 2, so);
  // bne cr6,0x8226456c
  if (!cr6.eq) goto loc_8226456C;
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,3
  r4 = uint64_t(int64_t(3));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226455C, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // lfs f0,7820(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r11) + 7820);
  f0 = double(temp.f32);
loc_82264564:
  // stfs f0,16(r3)
  lifted::ScalarFloatMode();
  temp.f32 = float(f0);
  schema::UiMovie(uint32_t(r3)).set_live_scene_bits(temp.u32);
  // b 0x82264588
  goto loc_82264588;
loc_8226456C:
  // li r4,18
  r4 = uint64_t(int64_t(18));
loc_82264570:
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
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x82264588, r31)); r3 = o.r3; f1 = o.f1; }
loc_82264588:
  // mr r3,r28
  r3 = r28;
  // bl 0x82263840
  // (left out: dead in C++)
  { const lifted::Result o = f82263840(r1, r13, r3, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,0(r29)
  guest::StoreU32(uint32_t(r29) + 0, uint32_t(r11));
loc_82264598:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x822645A4, r31)); r3 = o.r3; f1 = o.f1; }
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // addi r1,r1,128
  r1 = uint64_t(int64_t(int64_t(r1) + 128));
  // b 0x825a6ed8
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_822645B0: lifted from generated/ by lift.py.
lifted::Result f822645B0(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_822645B0 (lifted)");
  uint64_t r5 = 0, r6 = 0, r11 = 0, r12 = 0, r29 = 0, r30 = 0, r31 = 0;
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
  // li r11,43
  r11 = uint64_t(int64_t(43));
  // mr r30,r4
  r30 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x822645DC, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 0);
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x82264694
  if (!cr6.eq) goto loc_82264694;
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // lwz r11,24912(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24912);
  // lwz r11,0(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 0);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x82264664
  if (!cr6.eq) goto loc_82264664;
  // li r4,7
  r4 = uint64_t(int64_t(7));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8226460C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,31
  r4 = uint64_t(int64_t(31));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x82264628, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,31
  r4 = uint64_t(int64_t(31));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x82264634, r31)); r3 = o.r3; f1 = o.f1; }
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,1
  r6 = uint64_t(int64_t(1));
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // li r4,32
  r4 = uint64_t(int64_t(32));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x82264650, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,32
  r4 = uint64_t(int64_t(32));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8226465C, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r3,r29
  r3 = r29;
  // bl 0x82263840
  // (left out: dead in C++)
  { const lifted::Result o = f82263840(r1, r13, r3, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
loc_82264664:
  // li r5,5
  r5 = uint64_t(int64_t(5));
  // li r4,3
  r4 = uint64_t(int64_t(3));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x82264674, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r7,179
  r7 = uint64_t(int64_t(179));
  // li r6,179
  r6 = uint64_t(int64_t(179));
  // li r5,179
  r5 = uint64_t(int64_t(179));
  // mr r3,r31
  r3 = r31;
  // bl 0x821e7da0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiNode::SetRgb(LIFTED_ARGS(0x8226468C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,0(r30)
  guest::StoreU32(uint32_t(r30) + 0, uint32_t(r11));
loc_82264694:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x822646A0, r31)); r3 = o.r3; f1 = o.f1; }
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // addi r1,r1,128
  r1 = uint64_t(int64_t(int64_t(r1) + 128));
  // b 0x825a6edc
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_82264A38: lifted from generated/ by lift.py.
lifted::Result f82264A38(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_82264A38 (lifted)");
  uint64_t r4 = 0, r5 = 0, r11 = 0, r12 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e88
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-128(r1)
  ea = -128 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r30,-32127
  r30 = uint64_t(int64_t(-2105475072));
  // mr r29,r3
  r29 = r3;
  // lwz r31,24908(r30)
  r31 = guest::LoadU32(uint32_t(r30) + 24908);
  // lwz r28,0(r31)
  r28 = schema::PageObject(uint32_t(r31)).page_bits();
  // cmpwi cr6,r28,5
  cr6 = lifted::Compare<int32_t>(int32_t(r28), 5, so);
  // beq cr6,0x82264b88
  if (cr6.eq) goto loc_82264B88;
  // cmpwi cr6,r28,6
  cr6 = lifted::Compare<int32_t>(int32_t(r28), 6, so);
  // beq cr6,0x82264b88
  if (cr6.eq) goto loc_82264B88;
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,43
  r11 = uint64_t(int64_t(43));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x82264A7C, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,12(r31)
  r11 = schema::PageObject(uint32_t(r31)).step_bits();
  // addi r4,r31,24
  r4 = uint64_t(int64_t(int64_t(r31) + 24));
  // cmpwi cr6,r11,-1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), -1, so);
  // bne cr6,0x82264aa4
  if (!cr6.eq) goto loc_82264AA4;
  // cmpwi cr6,r28,2
  cr6 = lifted::Compare<int32_t>(int32_t(r28), 2, so);
  // beq cr6,0x82264b88
  if (cr6.eq) goto loc_82264B88;
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // lwz r3,0(r3)
  r3 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x82264AA0, r31)); r3 = o.r3; f1 = o.f1; }
  // b 0x82264b88
  goto loc_82264B88;
loc_82264AA4:
  // cmplwi cr6,r11,1
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 1, so);
  // blt cr6,0x82264b64
  if (cr6.lt) goto loc_82264B64;
  // beq cr6,0x82264b58
  if (cr6.eq) goto loc_82264B58;
  // cmplwi cr6,r11,3
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 3, so);
  // blt cr6,0x82264b4c
  if (cr6.lt) goto loc_82264B4C;
  // beq cr6,0x82264b40
  if (cr6.eq) goto loc_82264B40;
  // cmplwi cr6,r11,5
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 5, so);
  // blt cr6,0x82264b34
  if (cr6.lt) goto loc_82264B34;
  // beq cr6,0x82264b04
  if (cr6.eq) goto loc_82264B04;
  // lwz r10,16(r31)
  r10 = schema::PageObject(uint32_t(r31)).queued_step_bits();
  // li r11,0
  r11 = uint64_t(int64_t(0));
  // li r9,-1
  r9 = uint64_t(int64_t(-1));
  // cmpwi cr6,r10,-1
  cr6 = lifted::Compare<int32_t>(int32_t(r10), -1, so);
  // bne cr6,0x82264aec
  if (!cr6.eq) goto loc_82264AEC;
  // lwz r10,4(r31)
  r10 = schema::PageObject(uint32_t(r31)).next_page_bits();
  // stw r9,12(r31)
  schema::PageObject(uint32_t(r31)).set_step_bits(uint32_t(r9));
  // stw r10,0(r31)
  schema::PageObject(uint32_t(r31)).set_page_bits(uint32_t(r10));
  // b 0x82264afc
  goto loc_82264AFC;
loc_82264AEC:
  // lwz r10,16(r31)
  r10 = schema::PageObject(uint32_t(r31)).queued_step_bits();
  // stw r11,20(r31)
  schema::PageObject(uint32_t(r31)).set_unknown_20_bits(uint32_t(r11));
  // stw r9,16(r31)
  schema::PageObject(uint32_t(r31)).set_queued_step_bits(uint32_t(r9));
  // stw r10,12(r31)
  schema::PageObject(uint32_t(r31)).set_step_bits(uint32_t(r10));
loc_82264AFC:
  // stw r11,24(r31)
  schema::PageObject(uint32_t(r31)).set_step_started_bits(uint32_t(r11));
  // b 0x82264b88
  goto loc_82264B88;
loc_82264B04:
  // mr r3,r29
  r3 = r29;
  // bl 0x82263790
  // (left out: dead in C++)
  { const lifted::Result o = f82263790(r1, r13, r4, r8, f1); r3 = o.r3; f1 = o.f1; }
loc_82264B0C:
  // lwz r10,24908(r30)
  r10 = guest::LoadU32(uint32_t(r30) + 24908);
  // cmpwi r3,0
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  // beq 0x82264b88
  if (cr0.eq) goto loc_82264B88;
  // lwz r9,16(r10)
  r9 = schema::PageObject(uint32_t(r10)).queued_step_bits();
  // li r11,0
  r11 = uint64_t(int64_t(0));
  // cmpwi cr6,r9,-1
  cr6 = lifted::Compare<int32_t>(int32_t(r9), -1, so);
  // bne cr6,0x82264b70
  if (!cr6.eq) goto loc_82264B70;
  // lwz r8,4(r10)
  r8 = schema::PageObject(uint32_t(r10)).next_page_bits();
  // stw r8,0(r10)
  schema::PageObject(uint32_t(r10)).set_page_bits(uint32_t(r8));
  // b 0x82264b80
  goto loc_82264B80;
loc_82264B34:
  // mr r3,r29
  r3 = r29;
  // bl 0x822645b0
  // (left out: dead in C++)
  { const lifted::Result o = f822645B0(r1, r13, r3, r4, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // b 0x82264b0c
  goto loc_82264B0C;
loc_82264B40:
  // mr r3,r29
  r3 = r29;
  // bl 0x822643c0
  // (left out: dead in C++)
  { const lifted::Result o = f822643C0(r1, r13, r3, r4, r7, r8, r9, f1); r3 = o.r3; f1 = o.f1; }
  // b 0x82264b0c
  goto loc_82264B0C;
loc_82264B4C:
  // mr r3,r29
  r3 = r29;
  // bl 0x822642b8
  // (left out: dead in C++)
  { const lifted::Result o = f822642B8(r1, r13, r3, r4, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // b 0x82264b0c
  goto loc_82264B0C;
loc_82264B58:
  // mr r3,r29
  r3 = r29;
  // bl 0x82263508
  // (left out: dead in C++)
  { const lifted::Result o = f82263508(r1, r13, r3, r4, r8, f1); r3 = o.r3; f1 = o.f1; }
  // b 0x82264b0c
  goto loc_82264B0C;
loc_82264B64:
  // mr r3,r29
  r3 = r29;
  // bl 0x82263e20
  // (left out: dead in C++)
  { const lifted::Result o = f82263E20(r1, r13, r3, r4, r7, r8, r9, f1); r3 = o.r3; f1 = o.f1; }
  // b 0x82264b0c
  goto loc_82264B0C;
loc_82264B70:
  // li r8,-1
  r8 = uint64_t(int64_t(-1));
  // lwz r9,16(r10)
  r9 = guest::LoadU32(uint32_t(r10) + 16);
  // stw r8,16(r10)
  guest::StoreU32(uint32_t(r10) + 16, uint32_t(r8));
  // stw r11,20(r10)
  guest::StoreU32(uint32_t(r10) + 20, uint32_t(r11));
loc_82264B80:
  // stw r9,12(r10)
  guest::StoreU32(uint32_t(r10) + 12, uint32_t(r9));
  // stw r11,24(r10)
  guest::StoreU32(uint32_t(r10) + 24, uint32_t(r11));
loc_82264B88:
  // addi r1,r1,128
  r1 = uint64_t(int64_t(int64_t(r1) + 128));
  // b 0x825a6ed8
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_822688B8: lifted from generated/ by lift.py.
void f822688B8(uint64_t r3) {
  ITC_NATIVE_RUNNING("sub_822688B8 (lifted)");
  uint64_t r11 = 0;
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,9652(r3)
  guest::StoreU32(uint32_t(r3) + 9652, uint32_t(r11));
  // blr
  return;
}

// sub_822688C8: lifted from generated/ by lift.py.
void f822688C8(uint64_t r3) {
  ITC_NATIVE_RUNNING("sub_822688C8 (lifted)");
  uint64_t r11 = 0;
  // li r11,0
  r11 = uint64_t(int64_t(0));
  // stw r11,9652(r3)
  guest::StoreU32(uint32_t(r3) + 9652, uint32_t(r11));
  // blr
  return;
}

// sub_822688D8: lifted from generated/ by lift.py.
void f822688D8(uint64_t r3) {
  ITC_NATIVE_RUNNING("sub_822688D8 (lifted)");
  uint64_t r8 = 0, r9 = 0, r10 = 0, r11 = 0;
  lifted::Cr cr6;
  uint8_t so = 0;
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // lwz r11,24928(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24928);
  // lwz r10,0(r11)
  r10 = schema::PageObject(uint32_t(r11)).page_bits();
  // cmplwi cr6,r10,2
  cr6 = lifted::Compare<uint32_t>(uint32_t(r10), 2, so);
  // blt cr6,0x82268918
  if (cr6.lt) goto loc_82268918;
  // rotlwi r10,r10,0
  r10 = __builtin_rotateleft32(uint32_t(r10), 0);
  // cmpwi cr6,r10,19
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 19, so);
  // beq cr6,0x822688fc
  if (cr6.eq) goto loc_822688FC;
  // stw r10,8(r11)
  schema::PageObject(uint32_t(r11)).set_previous_page_bits(uint32_t(r10));
loc_822688FC:
  // li r10,-1
  r10 = uint64_t(int64_t(-1));
  // li r9,28
  r9 = uint64_t(int64_t(28));
  // li r8,19
  r8 = uint64_t(int64_t(19));
  // stw r10,16(r11)
  schema::PageObject(uint32_t(r11)).set_queued_step_bits(uint32_t(r10));
  // stw r9,12(r11)
  schema::PageObject(uint32_t(r11)).set_step_bits(uint32_t(r9));
  // stw r8,4(r11)
  schema::PageObject(uint32_t(r11)).set_next_page_bits(uint32_t(r8));
  // stw r10,0(r11)
  schema::PageObject(uint32_t(r11)).set_page_bits(uint32_t(r10));
loc_82268918:
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,9644(r3)
  guest::StoreU32(uint32_t(r3) + 9644, uint32_t(r11));
  // blr
  return;
}

// sub_82268FC8: lifted from generated/ by lift.py.
void f82268FC8(uint64_t r3) {
  ITC_NATIVE_RUNNING("sub_82268FC8 (lifted)");
  uint64_t r8 = 0, r9 = 0, r10 = 0, r11 = 0;
  lifted::Cr cr0, cr6;
  uint8_t so = 0;
  // lwz r11,9608(r3)
  r11 = guest::LoadU32(uint32_t(r3) + 9608);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // beq cr6,0x8226900c
  if (cr6.eq) goto loc_8226900C;
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // lwz r11,24928(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24928);
  // lwz r10,0(r11)
  r10 = schema::PageObject(uint32_t(r11)).page_bits();
  // cmpwi r10,0
  cr0 = lifted::Compare<int32_t>(int32_t(r10), 0, so);
  // beq 0x82268fec
  if (cr0.eq) goto loc_82268FEC;
  // stw r10,8(r11)
  schema::PageObject(uint32_t(r11)).set_previous_page_bits(uint32_t(r10));
loc_82268FEC:
  // li r10,-1
  r10 = uint64_t(int64_t(-1));
  // li r9,0
  r9 = uint64_t(int64_t(0));
  // li r8,4
  r8 = uint64_t(int64_t(4));
  // stw r10,12(r11)
  schema::PageObject(uint32_t(r11)).set_step_bits(uint32_t(r10));
  // stw r9,0(r11)
  schema::PageObject(uint32_t(r11)).set_page_bits(uint32_t(r9));
  // stw r10,16(r11)
  schema::PageObject(uint32_t(r11)).set_queued_step_bits(uint32_t(r10));
  // stw r8,9604(r3)
  guest::StoreU32(uint32_t(r3) + 9604, uint32_t(r8));
  // blr
  return;
loc_8226900C:
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,9604(r3)
  guest::StoreU32(uint32_t(r3) + 9604, uint32_t(r11));
  // blr
  return;
}

// sub_82269710: lifted from generated/ by lift.py.
lifted::Result f82269710(uint64_t r1, uint64_t r13, uint64_t r7, uint64_t r8, uint64_t r9, double f1) {
  ITC_NATIVE_RUNNING("sub_82269710 (lifted)");
  uint64_t r3 = 0, r4 = 0, r5 = 0, r6 = 0, r10 = 0, r11 = 0, r12 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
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
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x82269734, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r3,0(r3)
  r3 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // bl 0x8211dff8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishAll(LIFTED_ARGS(0x8226973C, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r1,r1,96
  r1 = uint64_t(int64_t(int64_t(r1) + 96));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // blr
  return {r3, f1};
}

// sub_82269750: lifted from generated/ by lift.py.
void f82269750(uint64_t r3, uint64_t r4) {
  ITC_NATIVE_RUNNING("sub_82269750 (lifted)");
  uint64_t r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0;
  lifted::Cr cr6;
  uint8_t so = 0;
  // lwz r11,9720(r3)
  r11 = guest::LoadU32(uint32_t(r3) + 9720);
  // li r5,50
  r5 = uint64_t(int64_t(50));
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // addi r11,r4,204
  r11 = uint64_t(int64_t(int64_t(r4) + 204));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // bne cr6,0x82269780
  if (!cr6.eq) goto loc_82269780;
  // lis r9,-32127
  r9 = uint64_t(int64_t(-2105475072));
  // li r10,1
  r10 = uint64_t(int64_t(1));
  // stw r10,24924(r9)
  guest::StoreU32(uint32_t(r9) + 24924, uint32_t(r10));
  // li r9,12
  r9 = uint64_t(int64_t(12));
  // b 0x82269794
  goto loc_82269794;
loc_82269780:
  // lis r10,-32127
  r10 = uint64_t(int64_t(-2105475072));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r9,6
  r9 = uint64_t(int64_t(6));
  // lwz r10,24960(r10)
  r10 = guest::LoadU32(uint32_t(r10) + 24960);
  // stw r6,8(r10)
  guest::StoreU32(uint32_t(r10) + 8, uint32_t(r6));
loc_82269794:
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
  // stw r7,8(r11)
  guest::StoreU32(uint32_t(r11) + 8, uint32_t(r7));
  // stw r8,4(r11)
  guest::StoreU32(uint32_t(r11) + 4, uint32_t(r8));
  // stw r9,0(r11)
  guest::StoreU32(uint32_t(r11) + 0, uint32_t(r9));
  // li r11,9
  r11 = uint64_t(int64_t(9));
  // stw r11,9604(r3)
  guest::StoreU32(uint32_t(r3) + 9604, uint32_t(r11));
  // blr
  return;
}

// sub_82269898: lifted from generated/ by lift.py.
uint64_t f82269898(uint64_t r1, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_82269898 (lifted)");
  uint64_t r3 = 0, r4 = 0, r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r31 = 0;
  double f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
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
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x822698C0, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211ac00
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ShowNode(LIFTED_ARGS(0x822698D4, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211ac48
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::HideNode(LIFTED_ARGS(0x822698E4, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,2
  r5 = uint64_t(int64_t(2));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211ac48
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::HideNode(LIFTED_ARGS(0x822698F4, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,10
  r5 = uint64_t(int64_t(10));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211ac48
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::HideNode(LIFTED_ARGS(0x82269904, r31)); r3 = o.r3; f1 = o.f1; }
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
  { const lifted::Result o = game::UiMovie::SetNodeTexture(LIFTED_ARGS(0x82269918, r31)); r3 = o.r3; f1 = o.f1; }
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
  { const lifted::Result o = game::UiMovie::SetNodeTexture(LIFTED_ARGS(0x8226992C, r31)); r3 = o.r3; f1 = o.f1; }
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
  { const lifted::Result o = game::UiMovie::SetNodeTexture(LIFTED_ARGS(0x82269940, r31)); r3 = o.r3; f1 = o.f1; }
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
  { const lifted::Result o = game::UiMovie::SetNodeTexture(LIFTED_ARGS(0x82269954, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // li r9,1
  r9 = uint64_t(int64_t(1));
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // lwz r10,24936(r11)
  r10 = guest::LoadU32(uint32_t(r11) + 24936);
  // stw r9,0(r10)
  schema::NetScreen7Data(uint32_t(r10)).set_unknown_0_bits(uint32_t(r9));
  // lwz r11,24936(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24936);
  // stw r8,4(r11)
  schema::NetScreen7Data(uint32_t(r11)).set_unknown_4_bits(uint32_t(r8));
  // addi r1,r1,112
  r1 = uint64_t(int64_t(int64_t(r1) + 112));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // ld r31,-16(r1)
  r31 = guest::LoadU64(uint32_t(r1) + -16);
  // blr
  return r3;
}

// sub_8226ABE0: lifted from generated/ by lift.py.
lifted::Result f8226ABE0(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r7, uint64_t r8, double f1) {
  ITC_NATIVE_RUNNING("sub_8226ABE0 (lifted)");
  uint64_t r5 = 0, r6 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e88
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-128(r1)
  ea = -128 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r31,r3
  r31 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // mr r28,r4
  r28 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226AC0C, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r28)
  r11 = guest::LoadU32(uint32_t(r28) + 0);
  // lwz r29,0(r3)
  r29 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226ac98
  if (!cr6.eq) goto loc_8226AC98;
  // lwz r11,9656(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 9656);
  // li r30,0
  r30 = uint64_t(int64_t(0));
  // cmplwi cr6,r11,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 0, so);
  // ble cr6,0x8226ac4c
  if (!cr6.gt) goto loc_8226AC4C;
loc_8226AC2C:
  // lwz r11,9672(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 9672);
  // mr r3,r29
  r3 = r29;
  // add r4,r11,r30
  r4 = r11 + r30;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8226AC3C, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,9656(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 9656);
  // addi r30,r30,1
  r30 = uint64_t(int64_t(int64_t(r30) + 1));
  // cmplw cr6,r30,r11
  cr6 = lifted::Compare<uint32_t>(uint32_t(r30), uint32_t(r11), so);
  // blt cr6,0x8226ac2c
  if (cr6.lt) goto loc_8226AC2C;
loc_8226AC4C:
  // lis r30,-32127
  r30 = uint64_t(int64_t(-2105475072));
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // lwz r11,24932(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24932);
  // mr r3,r29
  r3 = r29;
  // lwz r10,0(r11)
  r10 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // lwz r11,9672(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 9672);
  // add r4,r11,r10
  r4 = r11 + r10;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226AC78, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24932(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24932);
  // lwz r10,9672(r31)
  r10 = guest::LoadU32(uint32_t(r31) + 9672);
  // mr r3,r29
  r3 = r29;
  // lwz r11,0(r11)
  r11 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // add r4,r10,r11
  r4 = r10 + r11;
  // bl 0x8211dde0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopNamed(LIFTED_ARGS(0x8226AC90, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,0(r28)
  guest::StoreU32(uint32_t(r28) + 0, uint32_t(r11));
loc_8226AC98:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r29
  r3 = r29;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x8226ACA4, r31)); r3 = o.r3; f1 = o.f1; }
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // addi r1,r1,128
  r1 = uint64_t(int64_t(int64_t(r1) + 128));
  // b 0x825a6ed8
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226ACB0: lifted from generated/ by lift.py.
lifted::Result f8226ACB0(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r7, double f1) {
  ITC_NATIVE_RUNNING("sub_8226ACB0 (lifted)");
  uint64_t r5 = 0, r6 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t ca = 0, so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e88
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-128(r1)
  ea = -128 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r31,r3
  r31 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // mr r28,r4
  r28 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226ACDC, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r28)
  r11 = guest::LoadU32(uint32_t(r28) + 0);
  // lwz r30,0(r3)
  r30 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226ada0
  if (!cr6.eq) goto loc_8226ADA0;
  // lwz r11,9656(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 9656);
  // li r29,0
  r29 = uint64_t(int64_t(0));
  // addic. r11,r11,1
  ca = uint32_t(r11) > 4294967294;
  r11 = uint64_t(int64_t(int64_t(r11) + 1));
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // beq 0x8226ad20
  if (cr0.eq) goto loc_8226AD20;
loc_8226ACFC:
  // lwz r11,9672(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 9672);
  // mr r3,r30
  r3 = r30;
  // add r4,r11,r29
  r4 = r11 + r29;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8226AD0C, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,9656(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 9656);
  // addi r29,r29,1
  r29 = uint64_t(int64_t(int64_t(r29) + 1));
  // addi r11,r11,1
  r11 = uint64_t(int64_t(int64_t(r11) + 1));
  // cmplw cr6,r29,r11
  cr6 = lifted::Compare<uint32_t>(uint32_t(r29), uint32_t(r11), so);
  // blt cr6,0x8226acfc
  if (cr6.lt) goto loc_8226ACFC;
loc_8226AD20:
  // lis r29,-32127
  r29 = uint64_t(int64_t(-2105475072));
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // lwz r11,24932(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 24932);
  // mr r3,r30
  r3 = r30;
  // lwz r10,0(r11)
  r10 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // lwz r11,9672(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 9672);
  // cmpwi cr6,r10,2
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 2, so);
  // bne cr6,0x8226ad78
  if (!cr6.eq) goto loc_8226AD78;
  // lwz r10,9700(r31)
  r10 = guest::LoadU32(uint32_t(r31) + 9700);
  // add r11,r11,r10
  r11 = r11 + r10;
  // addi r4,r11,2
  r4 = uint64_t(int64_t(int64_t(r11) + 2));
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226AD5C, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24932(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 24932);
  // lwz r9,9672(r31)
  r9 = guest::LoadU32(uint32_t(r31) + 9672);
  // lwz r8,9700(r31)
  r8 = guest::LoadU32(uint32_t(r31) + 9700);
  // lwz r10,0(r11)
  r10 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // add r11,r9,r8
  r11 = r9 + r8;
  // add r4,r11,r10
  r4 = r11 + r10;
  // b 0x8226ad90
  goto loc_8226AD90;
loc_8226AD78:
  // add r4,r11,r10
  r4 = r11 + r10;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226AD80, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24932(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 24932);
  // lwz r10,9672(r31)
  r10 = guest::LoadU32(uint32_t(r31) + 9672);
  // lwz r11,0(r11)
  r11 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // add r4,r10,r11
  r4 = r10 + r11;
loc_8226AD90:
  // mr r3,r30
  r3 = r30;
  // bl 0x8211dde0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopNamed(LIFTED_ARGS(0x8226AD98, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,0(r28)
  guest::StoreU32(uint32_t(r28) + 0, uint32_t(r11));
loc_8226ADA0:
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // addi r1,r1,128
  r1 = uint64_t(int64_t(int64_t(r1) + 128));
  // b 0x825a6ed8
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226ADB0: lifted from generated/ by lift.py.
lifted::Result f8226ADB0(uint64_t r1, uint64_t r13, uint64_t r4, uint64_t r7, uint64_t r8, double f1) {
  ITC_NATIVE_RUNNING("sub_8226ADB0 (lifted)");
  uint64_t r3 = 0, r5 = 0, r6 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r29 = 0, r30 = 0, r31 = 0;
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
  // mr r29,r4
  r29 = r4;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226ADD8, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 0);
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226ae70
  if (!cr6.eq) goto loc_8226AE70;
  // li r30,0
  r30 = uint64_t(int64_t(0));
loc_8226ADEC:
  // addi r4,r30,199
  r4 = uint64_t(int64_t(int64_t(r30) + 199));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8226ADF8, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r30,r30,1
  r30 = uint64_t(int64_t(int64_t(r30) + 1));
  // cmpwi cr6,r30,7
  cr6 = lifted::Compare<int32_t>(int32_t(r30), 7, so);
  // blt cr6,0x8226adec
  if (cr6.lt) goto loc_8226ADEC;
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,251
  r4 = uint64_t(int64_t(251));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226AE20, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,251
  r4 = uint64_t(int64_t(251));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dde0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopNamed(LIFTED_ARGS(0x8226AE2C, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r30,-32127
  r30 = uint64_t(int64_t(-2105475072));
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // lwz r11,24932(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24932);
  // mr r3,r31
  r3 = r31;
  // lwz r11,0(r11)
  r11 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // addi r4,r11,199
  r4 = uint64_t(int64_t(int64_t(r11) + 199));
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226AE54, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24932(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24932);
  // mr r3,r31
  r3 = r31;
  // lwz r11,0(r11)
  r11 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // addi r4,r11,199
  r4 = uint64_t(int64_t(int64_t(r11) + 199));
  // bl 0x8211dde0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopNamed(LIFTED_ARGS(0x8226AE68, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,0(r29)
  guest::StoreU32(uint32_t(r29) + 0, uint32_t(r11));
loc_8226AE70:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x8226AE7C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // addi r1,r1,128
  r1 = uint64_t(int64_t(int64_t(r1) + 128));
  // b 0x825a6edc
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226AE88: lifted from generated/ by lift.py.
lifted::Result f8226AE88(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r8, double f1) {
  ITC_NATIVE_RUNNING("sub_8226AE88 (lifted)");
  uint64_t r5 = 0, r6 = 0, r7 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f0 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  lifted::Temp temp{};
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e88
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-128(r1)
  ea = -128 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r31,r3
  r31 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // mr r29,r4
  r29 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226AEB4, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 0);
  // lwz r30,0(r3)
  r30 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226af34
  if (!cr6.eq) goto loc_8226AF34;
  // mr r3,r31
  r3 = r31;
  // bl 0x82270a80
  // (left out: dead in C++)
  r3 = f82270A80(r1, r13);
  // mr r3,r30
  r3 = r30;
  // lwz r5,9664(r31)
  r5 = guest::LoadU32(uint32_t(r31) + 9664);
  // lwz r4,9660(r31)
  r4 = guest::LoadU32(uint32_t(r31) + 9660);
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226AEDC, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // lwz r4,9668(r31)
  r4 = guest::LoadU32(uint32_t(r31) + 9668);
  // lwz r11,24932(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24932);
  // lwz r28,0(r11)
  r28 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226AEF0, r31)); r3 = o.r3; f1 = o.f1; }
  // mulli r11,r28,40
  r11 = uint64_t(int64_t(static_cast<int64_t>(r28 * static_cast<uint64_t>(40))));
  // extsw r10,r11
  r10 = uint64_t(int64_t(int32_t(r11)));
  // mr r11,r3
  r11 = r3;
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // std r10,80(r1)
  guest::StoreU64(uint32_t(r1) + 80, r10);
  // lfd f0,80(r1)
  lifted::ScalarFloatMode();
  f0 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 80)));
  // fcfid f0,f0
  f0 = double(std::bit_cast<int64_t>(f0));
  // li r4,260
  r4 = uint64_t(int64_t(260));
  // mr r3,r30
  r3 = r30;
  // frsp f0,f0
  f0 = double(float(f0));
  // stfs f0,16(r11)
  temp.f32 = float(f0);
  guest::StoreU32(schema::UiMovieNode(uint32_t(r11)).y_address(), temp.u32);
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226AF2C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,0(r29)
  guest::StoreU32(uint32_t(r29) + 0, uint32_t(r11));
loc_8226AF34:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r30
  r3 = r30;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x8226AF40, r31)); r3 = o.r3; f1 = o.f1; }
  // cntlzw r11,r3
  r11 = uint32_t(r3) == 0 ? 32 : __builtin_clz(uint32_t(r3));
  // rlwinm r3,r11,27,31,31
  r3 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 27) & 0x1;
  // addi r1,r1,128
  r1 = uint64_t(int64_t(int64_t(r1) + 128));
  // b 0x825a6ed8
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226AF50: lifted from generated/ by lift.py.
lifted::Result f8226AF50(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_8226AF50 (lifted)");
  uint64_t r5 = 0, r11 = 0, r12 = 0, r29 = 0, r30 = 0, r31 = 0;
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
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // mr r31,r4
  r31 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226AF7C, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 0);
  // lwz r30,0(r3)
  r30 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226afb8
  if (!cr6.eq) goto loc_8226AFB8;
  // mr r3,r29
  r3 = r29;
  // bl 0x82270dc0
  // (left out: dead in C++)
  { const lifted::Result o = f82270DC0(r1, r13, r3, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,262
  r4 = uint64_t(int64_t(262));
  // mr r3,r30
  r3 = r30;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226AFB0, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,0(r31)
  guest::StoreU32(uint32_t(r31) + 0, uint32_t(r11));
loc_8226AFB8:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r30
  r3 = r30;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x8226AFC4, r31)); r3 = o.r3; f1 = o.f1; }
  // cntlzw r11,r3
  r11 = uint32_t(r3) == 0 ? 32 : __builtin_clz(uint32_t(r3));
  // rlwinm r3,r11,27,31,31
  r3 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 27) & 0x1;
  // addi r1,r1,128
  r1 = uint64_t(int64_t(int64_t(r1) + 128));
  // b 0x825a6edc
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226AFD8: lifted from generated/ by lift.py.
lifted::Result f8226AFD8(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_8226AFD8 (lifted)");
  uint64_t r5 = 0, r11 = 0, r12 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e88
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
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // mr r30,r4
  r30 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226B004, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 0);
  // li r28,1
  r28 = uint64_t(int64_t(1));
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226b0c4
  if (!cr6.eq) goto loc_8226B0C4;
  // li r5,9
  r5 = uint64_t(int64_t(9));
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a130
  // (left out: dead in C++)
  r3 = game::UiMovie::ResetNodeFields(r1, r13, r3, r4, r5);
  // mr r3,r29
  r3 = r29;
  // bl 0x82270dc0
  // (left out: dead in C++)
  { const lifted::Result o = f82270DC0(r1, r13, r3, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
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
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226B04C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dde0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopNamed(LIFTED_ARGS(0x8226B058, r31)); r3 = o.r3; f1 = o.f1; }
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,255
  r4 = uint64_t(int64_t(255));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226B074, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,255
  r4 = uint64_t(int64_t(255));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dde0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopNamed(LIFTED_ARGS(0x8226B080, r31)); r3 = o.r3; f1 = o.f1; }
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,264
  r4 = uint64_t(int64_t(264));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226B09C, r31)); r3 = o.r3; f1 = o.f1; }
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
  { const lifted::Result o = game::ScreenFades::FadeIn(LIFTED_ARGS(0x8226B0B8, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,0
  r11 = uint64_t(int64_t(0));
  // stw r11,9724(r29)
  guest::StoreU32(uint32_t(r29) + 9724, uint32_t(r11));
  // stw r28,0(r30)
  guest::StoreU32(uint32_t(r30) + 0, uint32_t(r28));
loc_8226B0C4:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x8226B0D0, r31)); r3 = o.r3; f1 = o.f1; }
  // cmpwi r3,0
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  // bne 0x8226b0dc
  if (!cr0.eq) goto loc_8226B0DC;
  // stw r28,9724(r29)
  guest::StoreU32(uint32_t(r29) + 9724, uint32_t(r28));
loc_8226B0DC:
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
  // rlwinm r11,r11,27,31,31
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 27) & 0x1;
  // xori r11,r11,1
  r11 = r11 ^ 1;
  // cmpwi r11,0
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne 0x8226b114
  if (!cr0.eq) goto loc_8226B114;
  // lwz r11,9724(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 9724);
  // mr r3,r28
  r3 = r28;
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226b118
  if (!cr6.eq) goto loc_8226B118;
loc_8226B114:
  // li r3,0
  r3 = uint64_t(int64_t(0));
loc_8226B118:
  // addi r1,r1,128
  r1 = uint64_t(int64_t(int64_t(r1) + 128));
  // b 0x825a6ed8
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226B120: lifted from generated/ by lift.py.
lifted::Result f8226B120(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_8226B120 (lifted)");
  uint64_t r5 = 0, r11 = 0, r12 = 0, r29 = 0, r30 = 0, r31 = 0;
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
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // mr r31,r4
  r31 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226B14C, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 0);
  // lwz r30,0(r3)
  r30 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226b188
  if (!cr6.eq) goto loc_8226B188;
  // mr r3,r29
  r3 = r29;
  // bl 0x82270f40
  // (left out: dead in C++)
  { const lifted::Result o = f82270F40(r1, r13, r3, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,258
  r4 = uint64_t(int64_t(258));
  // mr r3,r30
  r3 = r30;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226B180, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,0(r31)
  guest::StoreU32(uint32_t(r31) + 0, uint32_t(r11));
loc_8226B188:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r30
  r3 = r30;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x8226B194, r31)); r3 = o.r3; f1 = o.f1; }
  // cntlzw r11,r3
  r11 = uint32_t(r3) == 0 ? 32 : __builtin_clz(uint32_t(r3));
  // rlwinm r3,r11,27,31,31
  r3 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 27) & 0x1;
  // addi r1,r1,128
  r1 = uint64_t(int64_t(int64_t(r1) + 128));
  // b 0x825a6edc
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226B1A8: lifted from generated/ by lift.py.
lifted::Result f8226B1A8(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_8226B1A8 (lifted)");
  uint64_t r5 = 0, r11 = 0, r12 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e88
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
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // mr r30,r4
  r30 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226B1D4, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 0);
  // li r28,1
  r28 = uint64_t(int64_t(1));
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226b294
  if (!cr6.eq) goto loc_8226B294;
  // li r5,9
  r5 = uint64_t(int64_t(9));
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a130
  // (left out: dead in C++)
  r3 = game::UiMovie::ResetNodeFields(r1, r13, r3, r4, r5);
  // mr r3,r29
  r3 = r29;
  // bl 0x82270f40
  // (left out: dead in C++)
  { const lifted::Result o = f82270F40(r1, r13, r3, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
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
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226B21C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dde0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopNamed(LIFTED_ARGS(0x8226B228, r31)); r3 = o.r3; f1 = o.f1; }
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,255
  r4 = uint64_t(int64_t(255));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226B244, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,255
  r4 = uint64_t(int64_t(255));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dde0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopNamed(LIFTED_ARGS(0x8226B250, r31)); r3 = o.r3; f1 = o.f1; }
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,259
  r4 = uint64_t(int64_t(259));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226B26C, r31)); r3 = o.r3; f1 = o.f1; }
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
  { const lifted::Result o = game::ScreenFades::FadeIn(LIFTED_ARGS(0x8226B288, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,0
  r11 = uint64_t(int64_t(0));
  // stw r11,9724(r29)
  guest::StoreU32(uint32_t(r29) + 9724, uint32_t(r11));
  // stw r28,0(r30)
  guest::StoreU32(uint32_t(r30) + 0, uint32_t(r28));
loc_8226B294:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x8226B2A0, r31)); r3 = o.r3; f1 = o.f1; }
  // cmpwi r3,0
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  // bne 0x8226b2ac
  if (!cr0.eq) goto loc_8226B2AC;
  // stw r28,9724(r29)
  guest::StoreU32(uint32_t(r29) + 9724, uint32_t(r28));
loc_8226B2AC:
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
  // rlwinm r11,r11,27,31,31
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 27) & 0x1;
  // xori r11,r11,1
  r11 = r11 ^ 1;
  // cmpwi r11,0
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne 0x8226b2e4
  if (!cr0.eq) goto loc_8226B2E4;
  // lwz r11,9724(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 9724);
  // mr r3,r28
  r3 = r28;
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226b2e8
  if (!cr6.eq) goto loc_8226B2E8;
loc_8226B2E4:
  // li r3,0
  r3 = uint64_t(int64_t(0));
loc_8226B2E8:
  // addi r1,r1,128
  r1 = uint64_t(int64_t(int64_t(r1) + 128));
  // b 0x825a6ed8
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226B2F0: lifted from generated/ by lift.py.
lifted::Result f8226B2F0(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r7, uint64_t r8, double f1) {
  ITC_NATIVE_RUNNING("sub_8226B2F0 (lifted)");
  uint64_t r5 = 0, r6 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f0 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  lifted::Temp temp{};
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
  // mr r31,r3
  r31 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // mr r27,r4
  r27 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226B31C, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r27)
  r11 = guest::LoadU32(uint32_t(r27) + 0);
  // lwz r30,0(r3)
  r30 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226b4b4
  if (!cr6.eq) goto loc_8226B4B4;
  // li r29,0
  r29 = uint64_t(int64_t(0));
loc_8226B330:
  // lwz r11,9672(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 9672);
  // mr r3,r30
  r3 = r30;
  // add r4,r11,r29
  r4 = r11 + r29;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8226B340, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r29,r29,1
  r29 = uint64_t(int64_t(int64_t(r29) + 1));
  // cmpwi cr6,r29,4
  cr6 = lifted::Compare<int32_t>(int32_t(r29), 4, so);
  // blt cr6,0x8226b330
  if (cr6.lt) goto loc_8226B330;
  // mr r3,r30
  r3 = r30;
  // lwz r4,9676(r31)
  r4 = guest::LoadU32(uint32_t(r31) + 9676);
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8226B358, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r3,r30
  r3 = r30;
  // lwz r4,9680(r31)
  r4 = guest::LoadU32(uint32_t(r31) + 9680);
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8226B364, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r3,r30
  r3 = r30;
  // lwz r5,9664(r31)
  r5 = guest::LoadU32(uint32_t(r31) + 9664);
  // lwz r4,9660(r31)
  r4 = guest::LoadU32(uint32_t(r31) + 9660);
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226B374, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r28,-32127
  r28 = uint64_t(int64_t(-2105475072));
  // lwz r4,9668(r31)
  r4 = guest::LoadU32(uint32_t(r31) + 9668);
  // lwz r11,24932(r28)
  r11 = guest::LoadU32(uint32_t(r28) + 24932);
  // lwz r29,0(r11)
  r29 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226B388, r31)); r3 = o.r3; f1 = o.f1; }
  // mulli r11,r29,40
  r11 = uint64_t(int64_t(static_cast<int64_t>(r29 * static_cast<uint64_t>(40))));
  // extsw r11,r11
  r11 = uint64_t(int64_t(int32_t(r11)));
  // lis r29,-32127
  r29 = uint64_t(int64_t(-2105475072));
  // std r11,80(r1)
  guest::StoreU64(uint32_t(r1) + 80, r11);
  // lfd f0,80(r1)
  lifted::ScalarFloatMode();
  f0 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 80)));
  // fcfid f0,f0
  f0 = double(std::bit_cast<int64_t>(f0));
  // frsp f0,f0
  f0 = double(float(f0));
  // stfs f0,16(r3)
  temp.f32 = float(f0);
  guest::StoreU32(schema::UiMovieNode(uint32_t(r3)).y_address(), temp.u32);
  // lwz r11,9716(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 9716);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226b3f0
  if (!cr6.eq) goto loc_8226B3F0;
  // lwz r11,24852(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 24852);
  // cmpwi cr6,r11,2
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 2, so);
  // bne cr6,0x8226b3f0
  if (!cr6.eq) goto loc_8226B3F0;
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r30
  r3 = r30;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226B3D0, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,5
  r4 = uint64_t(int64_t(5));
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226B3D8, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r7,179
  r7 = uint64_t(int64_t(179));
  // li r6,179
  r6 = uint64_t(int64_t(179));
  // li r5,179
  r5 = uint64_t(int64_t(179));
  // mr r3,r30
  r3 = r30;
  // bl 0x821e7da0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiNode::SetRgb(LIFTED_ARGS(0x8226B3F0, r31)); r3 = o.r3; f1 = o.f1; }
loc_8226B3F0:
  // lwz r11,9708(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 9708);
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // beq cr6,0x8226b40c
  if (cr6.eq) goto loc_8226B40C;
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // lwz r11,28180(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 28180);
  // cmplwi cr6,r11,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 0, so);
  // bne cr6,0x8226b448
  if (!cr6.eq) goto loc_8226B448;
loc_8226B40C:
  // lwz r11,24852(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 24852);
  // cmpwi cr6,r11,2
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 2, so);
  // bne cr6,0x8226b448
  if (!cr6.eq) goto loc_8226B448;
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r30
  r3 = r30;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226B428, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226B430, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r7,179
  r7 = uint64_t(int64_t(179));
  // li r6,179
  r6 = uint64_t(int64_t(179));
  // li r5,179
  r5 = uint64_t(int64_t(179));
  // mr r3,r30
  r3 = r30;
  // bl 0x821e7da0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiNode::SetRgb(LIFTED_ARGS(0x8226B448, r31)); r3 = o.r3; f1 = o.f1; }
loc_8226B448:
  // lwz r11,9716(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 9716);
  // lwz r10,24932(r28)
  r10 = guest::LoadU32(uint32_t(r28) + 24932);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226b470
  if (!cr6.eq) goto loc_8226B470;
  // lwz r11,0(r10)
  r11 = schema::FrontEndMenu(uint32_t(r10)).cursor_bits();
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226b470
  if (!cr6.eq) goto loc_8226B470;
  // lwz r11,24852(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 24852);
  // cmpwi cr6,r11,2
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 2, so);
  // beq cr6,0x8226b4ac
  if (cr6.eq) goto loc_8226B4AC;
loc_8226B470:
  // lwz r11,9672(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 9672);
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // lwz r10,0(r10)
  r10 = schema::FrontEndMenu(uint32_t(r10)).cursor_bits();
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // add r4,r11,r10
  r4 = r11 + r10;
  // mr r3,r30
  r3 = r30;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226B494, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24932(r28)
  r11 = guest::LoadU32(uint32_t(r28) + 24932);
  // lwz r10,9672(r31)
  r10 = guest::LoadU32(uint32_t(r31) + 9672);
  // mr r3,r30
  r3 = r30;
  // lwz r11,0(r11)
  r11 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // add r4,r10,r11
  r4 = r10 + r11;
  // bl 0x8211dde0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopNamed(LIFTED_ARGS(0x8226B4AC, r31)); r3 = o.r3; f1 = o.f1; }
loc_8226B4AC:
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,0(r27)
  guest::StoreU32(uint32_t(r27) + 0, uint32_t(r11));
loc_8226B4B4:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r30
  r3 = r30;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x8226B4C0, r31)); r3 = o.r3; f1 = o.f1; }
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // addi r1,r1,144
  r1 = uint64_t(int64_t(int64_t(r1) + 144));
  // b 0x825a6ed4
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226B4D0: lifted from generated/ by lift.py.
lifted::Result f8226B4D0(uint64_t r1, uint64_t r13, uint64_t r4, uint64_t r7, uint64_t r8, double f1) {
  ITC_NATIVE_RUNNING("sub_8226B4D0 (lifted)");
  uint64_t r3 = 0, r5 = 0, r6 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r29 = 0, r30 = 0, r31 = 0;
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
  // mr r29,r4
  r29 = r4;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226B4F8, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 0);
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226b608
  if (!cr6.eq) goto loc_8226B608;
  // li r4,210
  r4 = uint64_t(int64_t(210));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8226B514, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226B524, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,5
  r4 = uint64_t(int64_t(5));
  // mr r30,r3
  r30 = r3;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226B530, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r7,179
  r7 = uint64_t(int64_t(179));
  // li r6,179
  r6 = uint64_t(int64_t(179));
  // li r5,179
  r5 = uint64_t(int64_t(179));
  // mr r3,r31
  r3 = r31;
  // bl 0x821e7da0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiNode::SetRgb(LIFTED_ARGS(0x8226B548, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,6
  r4 = uint64_t(int64_t(6));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226B554, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r7,179
  r7 = uint64_t(int64_t(179));
  // li r6,179
  r6 = uint64_t(int64_t(179));
  // li r5,179
  r5 = uint64_t(int64_t(179));
  // mr r3,r31
  r3 = r31;
  // bl 0x821e7da0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiNode::SetRgb(LIFTED_ARGS(0x8226B56C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,7
  r4 = uint64_t(int64_t(7));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226B578, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r7,179
  r7 = uint64_t(int64_t(179));
  // li r6,179
  r6 = uint64_t(int64_t(179));
  // li r5,179
  r5 = uint64_t(int64_t(179));
  // mr r3,r31
  r3 = r31;
  // bl 0x821e7da0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiNode::SetRgb(LIFTED_ARGS(0x8226B590, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226B59C, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r7,179
  r7 = uint64_t(int64_t(179));
  // li r6,179
  r6 = uint64_t(int64_t(179));
  // li r5,179
  r5 = uint64_t(int64_t(179));
  // mr r3,r31
  r3 = r31;
  // bl 0x821e7da0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiNode::SetRgb(LIFTED_ARGS(0x8226B5B4, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,9
  r4 = uint64_t(int64_t(9));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226B5C0, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r7,179
  r7 = uint64_t(int64_t(179));
  // li r6,179
  r6 = uint64_t(int64_t(179));
  // li r5,179
  r5 = uint64_t(int64_t(179));
  // mr r3,r31
  r3 = r31;
  // bl 0x821e7da0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiNode::SetRgb(LIFTED_ARGS(0x8226B5D8, r31)); r3 = o.r3; f1 = o.f1; }
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,248
  r4 = uint64_t(int64_t(248));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226B5F4, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,248
  r4 = uint64_t(int64_t(248));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dde0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopNamed(LIFTED_ARGS(0x8226B600, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,0(r29)
  guest::StoreU32(uint32_t(r29) + 0, uint32_t(r11));
loc_8226B608:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x8226B614, r31)); r3 = o.r3; f1 = o.f1; }
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // addi r1,r1,128
  r1 = uint64_t(int64_t(int64_t(r1) + 128));
  // b 0x825a6edc
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226B620: lifted from generated/ by lift.py.
lifted::Result f8226B620(uint64_t r1, uint64_t r13, uint64_t r4, uint64_t r7, uint64_t r8, double f1) {
  ITC_NATIVE_RUNNING("sub_8226B620 (lifted)");
  uint64_t r3 = 0, r5 = 0, r6 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r29 = 0, r30 = 0, r31 = 0;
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
  // mr r29,r4
  r29 = r4;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226B648, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 0);
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226b768
  if (!cr6.eq) goto loc_8226B768;
  // li r4,248
  r4 = uint64_t(int64_t(248));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8226B664, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226B674, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,5
  r4 = uint64_t(int64_t(5));
  // mr r30,r3
  r30 = r3;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226B680, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r7,67
  r7 = uint64_t(int64_t(67));
  // li r6,235
  r6 = uint64_t(int64_t(235));
  // li r5,205
  r5 = uint64_t(int64_t(205));
  // mr r3,r31
  r3 = r31;
  // bl 0x821e7da0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiNode::SetRgb(LIFTED_ARGS(0x8226B698, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,6
  r4 = uint64_t(int64_t(6));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226B6A4, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r7,67
  r7 = uint64_t(int64_t(67));
  // li r6,235
  r6 = uint64_t(int64_t(235));
  // li r5,205
  r5 = uint64_t(int64_t(205));
  // mr r3,r31
  r3 = r31;
  // bl 0x821e7da0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiNode::SetRgb(LIFTED_ARGS(0x8226B6BC, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,7
  r4 = uint64_t(int64_t(7));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226B6C8, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r7,67
  r7 = uint64_t(int64_t(67));
  // li r6,235
  r6 = uint64_t(int64_t(235));
  // li r5,205
  r5 = uint64_t(int64_t(205));
  // mr r3,r31
  r3 = r31;
  // bl 0x821e7da0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiNode::SetRgb(LIFTED_ARGS(0x8226B6E0, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226B6EC, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r7,67
  r7 = uint64_t(int64_t(67));
  // li r6,235
  r6 = uint64_t(int64_t(235));
  // li r5,205
  r5 = uint64_t(int64_t(205));
  // mr r3,r31
  r3 = r31;
  // bl 0x821e7da0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiNode::SetRgb(LIFTED_ARGS(0x8226B704, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,9
  r4 = uint64_t(int64_t(9));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226B710, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r7,67
  r7 = uint64_t(int64_t(67));
  // li r6,235
  r6 = uint64_t(int64_t(235));
  // li r5,205
  r5 = uint64_t(int64_t(205));
  // mr r3,r31
  r3 = r31;
  // bl 0x821e7da0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiNode::SetRgb(LIFTED_ARGS(0x8226B728, r31)); r3 = o.r3; f1 = o.f1; }
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,249
  r4 = uint64_t(int64_t(249));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226B744, r31)); r3 = o.r3; f1 = o.f1; }
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,210
  r4 = uint64_t(int64_t(210));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226B760, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,0(r29)
  guest::StoreU32(uint32_t(r29) + 0, uint32_t(r11));
loc_8226B768:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x8226B774, r31)); r3 = o.r3; f1 = o.f1; }
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // addi r1,r1,128
  r1 = uint64_t(int64_t(int64_t(r1) + 128));
  // b 0x825a6edc
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226B780: lifted from generated/ by lift.py.
lifted::Result f8226B780(uint64_t r1, uint64_t r13, uint64_t r4, uint64_t r8, double f1) {
  ITC_NATIVE_RUNNING("sub_8226B780 (lifted)");
  uint64_t r3 = 0, r5 = 0, r6 = 0, r7 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r30 = 0, r31 = 0;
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
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r31,r4
  r31 = r4;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226B7B0, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 0);
  // lwz r30,0(r3)
  r30 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226b7e4
  if (!cr6.eq) goto loc_8226B7E4;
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
  { const lifted::Result o = game::ScreenFades::FadeOut(LIFTED_ARGS(0x8226B7DC, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,0(r31)
  guest::StoreU32(uint32_t(r31) + 0, uint32_t(r11));
loc_8226B7E4:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r30
  r3 = r30;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x8226B7F0, r31)); r3 = o.r3; f1 = o.f1; }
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
  // rlwinm r11,r11,27,31,31
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 27) & 0x1;
  // xori r11,r11,1
  r11 = r11 ^ 1;
  // cntlzw r11,r11
  r11 = uint32_t(r11) == 0 ? 32 : __builtin_clz(uint32_t(r11));
  // rlwinm r3,r11,27,31,31
  r3 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 27) & 0x1;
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

// sub_8226B830: lifted from generated/ by lift.py.
lifted::Result f8226B830(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_8226B830 (lifted)");
  uint64_t r5 = 0, r11 = 0, r12 = 0, r24 = 0, r25 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t ca = 0, so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e78
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-208(r1)
  ea = -208 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r26,r3
  r26 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // mr r31,r4
  r31 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226B85C, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r30,0(r3)
  r30 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // subfic r25,r31,8
  ca = uint32_t(r31) <= 8;
  r25 = static_cast<uint64_t>(8) - r31;
  // li r24,7
  r24 = uint64_t(int64_t(7));
loc_8226B868:
  // add r28,r25,r31
  r28 = r25 + r31;
  // li r4,7
  r4 = uint64_t(int64_t(7));
  // mr r3,r30
  r3 = r30;
  // mr r5,r28
  r5 = r28;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226B87C, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,9704(r26)
  r11 = guest::LoadU32(uint32_t(r26) + 9704);
  // mr r29,r3
  r29 = r3;
  // cmpw cr6,r11,r31
  cr6 = lifted::Compare<int32_t>(int32_t(r11), int32_t(r31), so);
  // mr r5,r28
  r5 = r28;
  // li r4,7
  r4 = uint64_t(int64_t(7));
  // mr r3,r30
  r3 = r30;
  // bgt cr6,0x8226b8b8
  if (cr6.gt) goto loc_8226B8B8;
  // bl 0x8211ac48
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::HideNode(LIFTED_ARGS(0x8226B89C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r29
  r3 = r29;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226B8A8, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // mr r3,r30
  r3 = r30;
  // bl 0x8211cc50
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ClearNodeText(LIFTED_ARGS(0x8226B8B4, r31)); r3 = o.r3; f1 = o.f1; }
  // b 0x8226b928
  goto loc_8226B928;
loc_8226B8B8:
  // bl 0x8211ac00
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ShowNode(LIFTED_ARGS(0x8226B8BC, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r29
  r3 = r29;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226B8C8, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r28,r3
  r28 = r3;
  // mr r3,r31
  r3 = r31;
  // bl 0x8225fd18
  // (left out: dead in C++)
  r3 = f8225FD18(r3);
  // bl 0x8225ffc8
  // (left out: dead in C++)
  { const lifted::Result o = game::Leaderboard::CarLogo(LIFTED_ARGS(0x8226B8D8, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r27,r3
  r27 = r3;
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r28
  r3 = r28;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226B8E8, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r11,r3
  r11 = r3;
  // mr r4,r31
  r4 = r31;
  // addi r3,r1,112
  r3 = uint64_t(int64_t(int64_t(r1) + 112));
  // stw r27,108(r11)
  guest::StoreU32(schema::UiMovieNode(uint32_t(r11)).texture_entry_address(), uint32_t(r27));
  // bl 0x8225fb88
  // (left out: dead in C++)
  f8225FB88(r1, r3, r4);
  // mr r4,r3
  r4 = r3;
  // addi r3,r1,96
  r3 = uint64_t(int64_t(int64_t(r1) + 96));
  // li r5,16
  r5 = uint64_t(int64_t(16));
  // bl 0x825a7410
  // (left out: dead in C++)
  { const lifted::Result o = game::memcpy_825A7410(LIFTED_ARGS(0x8226B90C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r29
  r3 = r29;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226B918, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // addi r5,r1,96
  r5 = uint64_t(int64_t(int64_t(r1) + 96));
  // mr r3,r30
  r3 = r30;
  // bl 0x8211c8a0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeCharText(LIFTED_ARGS(0x8226B928, r31)); r3 = o.r3; f1 = o.f1; }
loc_8226B928:
  // addic. r24,r24,-1
  ca = uint32_t(r24) > 0;
  r24 = uint64_t(int64_t(int64_t(r24) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r24), 0, so);
  // addi r31,r31,1
  r31 = uint64_t(int64_t(int64_t(r31) + 1));
  // bne 0x8226b868
  if (!cr0.eq) goto loc_8226B868;
  // addi r1,r1,208
  r1 = uint64_t(int64_t(int64_t(r1) + 208));
  // b 0x825a6ec8
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226B940: lifted from generated/ by lift.py.
lifted::Result f8226B940(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_8226B940 (lifted)");
  uint64_t r5 = 0, r11 = 0, r12 = 0, r22 = 0, r23 = 0, r24 = 0, r25 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e70
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-224(r1)
  ea = -224 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r22,r3
  r22 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // mr r29,r4
  r29 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226B96C, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // li r5,4
  r5 = uint64_t(int64_t(4));
  // li r4,7
  r4 = uint64_t(int64_t(7));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226B980, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r30,r3
  r30 = r3;
  // mr r4,r29
  r4 = r29;
  // addi r3,r1,112
  r3 = uint64_t(int64_t(int64_t(r1) + 112));
  // bl 0x8225fb88
  // (left out: dead in C++)
  f8225FB88(r1, r3, r4);
  // mr r4,r3
  r4 = r3;
  // addi r3,r1,96
  r3 = uint64_t(int64_t(int64_t(r1) + 96));
  // li r5,16
  r5 = uint64_t(int64_t(16));
  // bl 0x825a7410
  // (left out: dead in C++)
  { const lifted::Result o = game::memcpy_825A7410(LIFTED_ARGS(0x8226B9A0, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,3
  r4 = uint64_t(int64_t(3));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226B9AC, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // addi r5,r1,96
  r5 = uint64_t(int64_t(int64_t(r1) + 96));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c8a0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeCharText(LIFTED_ARGS(0x8226B9BC, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,7
  r4 = uint64_t(int64_t(7));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226B9CC, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r28,r3
  r28 = r3;
  // mr r3,r29
  r3 = r29;
  // bl 0x8225fd18
  // (left out: dead in C++)
  r3 = f8225FD18(r3);
  // bl 0x8225ffc8
  // (left out: dead in C++)
  { const lifted::Result o = game::Leaderboard::CarLogo(LIFTED_ARGS(0x8226B9DC, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r27,r3
  r27 = r3;
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r28
  r3 = r28;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226B9EC, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r11,r3
  r11 = r3;
  // mr r3,r29
  r3 = r29;
  // stw r27,108(r11)
  guest::StoreU32(schema::UiMovieNode(uint32_t(r11)).texture_entry_address(), uint32_t(r27));
  // bl 0x8225fe30
  // (left out: dead in C++)
  r3 = f8225FE30(r3);
  // mr r28,r3
  r28 = r3;
  // mr r3,r29
  r3 = r29;
  // bl 0x8225ff00
  // (left out: dead in C++)
  r3 = f8225FF00(r3);
  // lis r11,152
  r11 = uint64_t(int64_t(9961472));
  // mr r27,r3
  r27 = r3;
  // ori r11,r11,38527
  r11 = r11 | 38527;
  // cmplw cr6,r28,r11
  cr6 = lifted::Compare<uint32_t>(uint32_t(r28), uint32_t(r11), so);
  // mr r24,r11
  r24 = r11;
  // bgt cr6,0x8226ba24
  if (cr6.gt) goto loc_8226BA24;
  // mr r24,r28
  r24 = r28;
loc_8226BA24:
  // li r23,0
  r23 = uint64_t(int64_t(0));
  // cmplwi cr6,r27,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r27), 0, so);
  // beq cr6,0x8226ba3c
  if (cr6.eq) goto loc_8226BA3C;
  // divwu r25,r28,r27
  r25 = uint32_t(uint32_t(r27) ? uint32_t(r28) / uint32_t(r27) : 0);
  // twllei r27,0
  if (int32_t(r27) == 0 || uint32_t(r27) < 0u) lifted::Trap(0);
  // b 0x8226ba40
  goto loc_8226BA40;
loc_8226BA3C:
  // mr r25,r23
  r25 = r23;
loc_8226BA40:
  // mr r3,r29
  r3 = r29;
  // bl 0x8225fe98
  // (left out: dead in C++)
  r3 = f8225FE98(r3);
  // cmpwi cr6,r3,9999
  cr6 = lifted::Compare<int32_t>(int32_t(r3), 9999, so);
  // ble cr6,0x8226ba58
  if (!cr6.gt) goto loc_8226BA58;
  // li r26,9999
  r26 = uint64_t(int64_t(9999));
  // b 0x8226ba64
  goto loc_8226BA64;
loc_8226BA58:
  // mr r3,r29
  r3 = r29;
  // bl 0x8225fe98
  // (left out: dead in C++)
  r3 = f8225FE98(r3);
  // mr r26,r3
  r26 = r3;
loc_8226BA64:
  // cmplwi cr6,r27,9999
  cr6 = lifted::Compare<uint32_t>(uint32_t(r27), 9999, so);
  // li r28,9999
  r28 = uint64_t(int64_t(9999));
  // bgt cr6,0x8226ba74
  if (cr6.gt) goto loc_8226BA74;
  // mr r28,r27
  r28 = r27;
loc_8226BA74:
  // li r4,7
  r4 = uint64_t(int64_t(7));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226BA80, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // mr r6,r24
  r6 = r24;
  // li r5,8
  r5 = uint64_t(int64_t(8));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c7e8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeText(LIFTED_ARGS(0x8226BA94, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226BAA0, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // mr r6,r25
  r6 = r25;
  // li r5,8
  r5 = uint64_t(int64_t(8));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c7e8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeText(LIFTED_ARGS(0x8226BAB4, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,9
  r4 = uint64_t(int64_t(9));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226BAC0, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // mr r7,r28
  r7 = r28;
  // mr r6,r26
  r6 = r26;
  // li r5,325
  r5 = uint64_t(int64_t(325));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c7e8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeText(LIFTED_ARGS(0x8226BAD8, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // li r4,7
  r4 = uint64_t(int64_t(7));
  // mr r3,r30
  r3 = r30;
  // lwz r11,24848(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24848);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226bb28
  if (!cr6.eq) goto loc_8226BB28;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226BAF4, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r11,r3
  r11 = r3;
  // li r28,1
  r28 = uint64_t(int64_t(1));
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r30
  r3 = r30;
  // stw r28,80(r11)
  guest::StoreU32(schema::UiMovieNode(uint32_t(r11)).visible_address(), uint32_t(r28));
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226BB0C, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r11,r3
  r11 = r3;
  // li r4,9
  r4 = uint64_t(int64_t(9));
  // mr r3,r30
  r3 = r30;
  // stw r28,80(r11)
  guest::StoreU32(schema::UiMovieNode(uint32_t(r11)).visible_address(), uint32_t(r28));
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226BB20, r31)); r3 = o.r3; f1 = o.f1; }
  // stw r28,80(r3)
  guest::StoreU32(schema::UiMovieNode(uint32_t(r3)).visible_address(), uint32_t(r28));
  // b 0x8226bb58
  goto loc_8226BB58;
loc_8226BB28:
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226BB2C, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r11,r3
  r11 = r3;
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r30
  r3 = r30;
  // stw r23,80(r11)
  guest::StoreU32(schema::UiMovieNode(uint32_t(r11)).visible_address(), uint32_t(r23));
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226BB40, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r11,r3
  r11 = r3;
  // li r4,9
  r4 = uint64_t(int64_t(9));
  // mr r3,r30
  r3 = r30;
  // stw r23,80(r11)
  guest::StoreU32(schema::UiMovieNode(uint32_t(r11)).visible_address(), uint32_t(r23));
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226BB54, r31)); r3 = o.r3; f1 = o.f1; }
  // stw r23,80(r3)
  guest::StoreU32(schema::UiMovieNode(uint32_t(r3)).visible_address(), uint32_t(r23));
loc_8226BB58:
  // mr r3,r29
  r3 = r29;
  // bl 0x8225fd78
  // (left out: dead in C++)
  r3 = f8225FD78(r3);
  // mr r4,r3
  r4 = r3;
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // mr r3,r22
  r3 = r22;
  // bl 0x822707c8
  // (left out: dead in C++)
  r3 = f822707C8(r1, r4, r5);
  // mr r6,r3
  r6 = r3;
  // li r5,17
  r5 = uint64_t(int64_t(17));
  // li r4,7
  r4 = uint64_t(int64_t(7));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c1f8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetText(LIFTED_ARGS(0x8226BB84, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r3,r29
  r3 = r29;
  // bl 0x8225fdd0
  // (left out: dead in C++)
  r3 = f8225FDD0(r3);
  // bl 0x822601b0
  // (left out: dead in C++)
  r3 = f822601B0(r3);
  // mr r11,r3
  r11 = r3;
  // li r6,8
  r6 = uint64_t(int64_t(8));
  // li r5,18
  r5 = uint64_t(int64_t(18));
  // li r4,7
  r4 = uint64_t(int64_t(7));
  // mr r3,r31
  r3 = r31;
  // addi r7,r11,1
  r7 = uint64_t(int64_t(int64_t(r11) + 1));
  // bl 0x8211c1f8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetText(LIFTED_ARGS(0x8226BBAC, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r1,r1,224
  r1 = uint64_t(int64_t(int64_t(r1) + 224));
  // b 0x825a6ec0
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226BBB8: lifted from generated/ by lift.py.
lifted::Result f8226BBB8(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r7, uint64_t r8, uint64_t r9, double f1) {
  ITC_NATIVE_RUNNING("sub_8226BBB8 (lifted)");
  uint64_t r4 = 0, r5 = 0, r6 = 0, r10 = 0, r11 = 0, r12 = 0, r30 = 0, r31 = 0;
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
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r30,r3
  r30 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226BBE8, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r11,r3
  r11 = r3;
  // lis r10,-32148
  r10 = uint64_t(int64_t(-2106851328));
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // mr r3,r30
  r3 = r30;
  // lwz r31,0(r11)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r11)).value_address());
  // lwz r4,29308(r10)
  r4 = guest::LoadU32(uint32_t(r10) + 29308);
  // bl 0x822707c8
  // (left out: dead in C++)
  r3 = f822707C8(r1, r4, r5);
  // mr r6,r3
  r6 = r3;
  // li r5,6
  r5 = uint64_t(int64_t(6));
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c1f8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetText(LIFTED_ARGS(0x8226BC18, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // lwz r3,29312(r11)
  r3 = guest::LoadU32(uint32_t(r11) + 29312);
  // bl 0x822601b0
  // (left out: dead in C++)
  r3 = f822601B0(r3);
  // mr r11,r3
  r11 = r3;
  // li r6,8
  r6 = uint64_t(int64_t(8));
  // li r5,7
  r5 = uint64_t(int64_t(7));
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r31
  r3 = r31;
  // addi r7,r11,1
  r7 = uint64_t(int64_t(int64_t(r11) + 1));
  // bl 0x8211c1f8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetText(LIFTED_ARGS(0x8226BC40, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // li r5,5
  r5 = uint64_t(int64_t(5));
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r31
  r3 = r31;
  // lwz r11,28180(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 28180);
  // cmplwi cr6,r11,1
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 1, so);
  // bne cr6,0x8226bc88
  if (!cr6.eq) goto loc_8226BC88;
  // bl 0x8211ac00
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ShowNode(LIFTED_ARGS(0x8226BC60, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r3,r30
  r3 = r30;
  // lwz r4,29416(r11)
  r4 = guest::LoadU32(uint32_t(r11) + 29416);
  // bl 0x82270828
  // (left out: dead in C++)
  r3 = f82270828(r1, r4);
  // mr r6,r3
  r6 = r3;
  // li r5,9
  r5 = uint64_t(int64_t(9));
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c1f8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetText(LIFTED_ARGS(0x8226BC84, r31)); r3 = o.r3; f1 = o.f1; }
  // b 0x8226bc9c
  goto loc_8226BC9C;
loc_8226BC88:
  // bl 0x8211ac48
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::HideNode(LIFTED_ARGS(0x8226BC8C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,9
  r5 = uint64_t(int64_t(9));
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c470
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ClearText(LIFTED_ARGS(0x8226BC9C, r31)); r3 = o.r3; f1 = o.f1; }
loc_8226BC9C:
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

// sub_8226BCB8: lifted from generated/ by lift.py.
lifted::Result f8226BCB8(uint64_t r1, uint64_t r13, uint64_t r4, uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_8226BCB8 (lifted)");
  uint64_t r3 = 0, r11 = 0, r12 = 0, r21 = 0, r22 = 0, r23 = 0, r24 = 0, r25 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0, ctr = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e6c
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-832(r1)
  ea = -832 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r29,r4
  r29 = r4;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // mr r28,r5
  r28 = r5;
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226BCE4, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // li r5,12
  r5 = uint64_t(int64_t(12));
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226BCF8, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r30,r3
  r30 = r3;
  // li r5,384
  r5 = uint64_t(int64_t(384));
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // addi r3,r1,96
  r3 = uint64_t(int64_t(int64_t(r1) + 96));
  // bl 0x825a71d0
  // (left out: dead in C++)
  { const lifted::Result o = game::memset(LIFTED_ARGS(0x8226BD0C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,10
  r4 = uint64_t(int64_t(10));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226BD18, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r5,317
  r5 = uint64_t(int64_t(317));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c7e8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeText(LIFTED_ARGS(0x8226BD28, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,11
  r4 = uint64_t(int64_t(11));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226BD34, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r5,318
  r5 = uint64_t(int64_t(318));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c7e8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeText(LIFTED_ARGS(0x8226BD44, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,12
  r4 = uint64_t(int64_t(12));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226BD50, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r5,319
  r5 = uint64_t(int64_t(319));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c7e8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeText(LIFTED_ARGS(0x8226BD60, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r21,-32127
  r21 = uint64_t(int64_t(-2105475072));
  // li r4,10
  r4 = uint64_t(int64_t(10));
  // mr r3,r30
  r3 = r30;
  // lwz r11,24848(r21)
  r11 = guest::LoadU32(uint32_t(r21) + 24848);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226bdbc
  if (!cr6.eq) goto loc_8226BDBC;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226BD7C, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a630
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8211A630(LIFTED_ARGS(0x8226BD8C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,11
  r4 = uint64_t(int64_t(11));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226BD98, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a630
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8211A630(LIFTED_ARGS(0x8226BDA8, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,12
  r4 = uint64_t(int64_t(12));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226BDB4, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // b 0x8226bdfc
  goto loc_8226BDFC;
loc_8226BDBC:
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226BDC0, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r5,2
  r5 = uint64_t(int64_t(2));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a630
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8211A630(LIFTED_ARGS(0x8226BDD0, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,11
  r4 = uint64_t(int64_t(11));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226BDDC, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r5,2
  r5 = uint64_t(int64_t(2));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a630
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8211A630(LIFTED_ARGS(0x8226BDEC, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,12
  r4 = uint64_t(int64_t(12));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226BDF8, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,2
  r5 = uint64_t(int64_t(2));
loc_8226BDFC:
  // mr r4,r3
  r4 = r3;
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a630
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8211A630(LIFTED_ARGS(0x8226BE08, r31)); r3 = o.r3; f1 = o.f1; }
  // cmpwi cr6,r28,1
  cr6 = lifted::Compare<int32_t>(int32_t(r28), 1, so);
  // bne cr6,0x8226c108
  if (!cr6.eq) goto loc_8226C108;
  // li r22,0
  r22 = uint64_t(int64_t(0));
  // li r24,1
  r24 = uint64_t(int64_t(1));
  // cmpwi cr6,r29,1
  cr6 = lifted::Compare<int32_t>(int32_t(r29), 1, so);
  // addi r3,r1,96
  r3 = uint64_t(int64_t(int64_t(r1) + 96));
  // li r5,384
  r5 = uint64_t(int64_t(384));
  // bne cr6,0x8226be98
  if (!cr6.eq) goto loc_8226BE98;
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // addi r4,r11,30320
  r4 = uint64_t(int64_t(int64_t(r11) + 30320));
  // bl 0x825a7410
  // (left out: dead in C++)
  { const lifted::Result o = game::memcpy_825A7410(LIFTED_ARGS(0x8226BE34, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // li r3,0
  r3 = uint64_t(int64_t(0));
  // lwz r11,24960(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24960);
  // lwz r23,844(r11)
  r23 = guest::LoadU32(uint32_t(r11) + 844);
  // bl 0x8209f658
  // (left out: dead in C++)
  { const lifted::Result o = game::Players::SignedInSlot(LIFTED_ARGS(0x8226BE48, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r29,r3
  r29 = r3;
  // addi r11,r1,272
  r11 = uint64_t(int64_t(int64_t(r1) + 272));
  // rlwinm r10,r29,2,0,29
  r10 = __builtin_rotateleft64(uint32_t(r29) | (r29 << 32), 2) & 0xFFFFFFFC;
  // lis r28,-32148
  r28 = uint64_t(int64_t(-2106851328));
  // lwzx r27,r10,r11
  r27 = guest::LoadU32(uint32_t(r10) + uint32_t(r11));
  // lwz r3,-21596(r28)
  r3 = guest::LoadU32(uint32_t(r28) + -21596);
  // bl 0x82260908
  // (left out: dead in C++)
  { const lifted::Result o = game::Session::IsActive(r1, r13, r3, r7, r8, r9, f1); r3 = o.r3; f1 = o.f1; }
  // cmpwi cr6,r3,1
  cr6 = lifted::Compare<int32_t>(int32_t(r3), 1, so);
  // bne cr6,0x8226bee0
  if (!cr6.eq) goto loc_8226BEE0;
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // lwz r4,-21596(r28)
  r4 = guest::LoadU32(uint32_t(r28) + -21596);
  // lwz r3,29856(r11)
  r3 = guest::LoadU32(uint32_t(r11) + 29856);
  // lwz r11,0(r3)
  r11 = lifted::VtableWord(uint32_t(r3));
  // lwz r11,52(r11)
  r11 = guest::LoadU32(schema::VoiceEngine(uint32_t(r11)).slot_is_headset_present_address());
  // mtctr r11
  ctr = r11;
  // bctrl
  // (left out: dead in C++)
  { const lifted::Result o = lifted::Call(uint32_t(uint32_t(ctr)), LIFTED_ARGS(0x8226BE88, r31)); r3 = o.r3; f1 = o.f1; }
  // cmpwi cr6,r3,1
  cr6 = lifted::Compare<int32_t>(int32_t(r3), 1, so);
  // bne cr6,0x8226bee0
  if (!cr6.eq) goto loc_8226BEE0;
  // mr r27,r24
  r27 = r24;
  // b 0x8226bee0
  goto loc_8226BEE0;
loc_8226BE98:
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // addi r4,r11,29464
  r4 = uint64_t(int64_t(int64_t(r11) + 29464));
  // bl 0x825a7410
  // (left out: dead in C++)
  { const lifted::Result o = game::memcpy_825A7410(LIFTED_ARGS(0x8226BEA4, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r29,r22
  r29 = r22;
  // lbz r10,27404(r11)
  r10 = guest::LoadU8(uint32_t(r11) + 27404);
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // subf r10,r24,r10
  r10 = r10 - r24;
  // lwz r3,-21596(r11)
  r3 = guest::LoadU32(uint32_t(r11) + -21596);
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // addi r11,r11,27416
  r11 = uint64_t(int64_t(int64_t(r11) + 27416));
  // lwz r23,12(r11)
  r23 = guest::LoadU32(uint32_t(r11) + 12);
  // cntlzw r11,r10
  r11 = uint32_t(r10) == 0 ? 32 : __builtin_clz(uint32_t(r10));
  // rlwinm r27,r11,27,31,31
  r27 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 27) & 0x1;
  // bl 0x82260908
  // (left out: dead in C++)
  { const lifted::Result o = game::Session::IsActive(r1, r13, r3, r7, r8, r9, f1); r3 = o.r3; f1 = o.f1; }
  // cmpwi cr6,r3,1
  cr6 = lifted::Compare<int32_t>(int32_t(r3), 1, so);
  // bne cr6,0x8226bee0
  if (!cr6.eq) goto loc_8226BEE0;
  // mr r27,r22
  r27 = r22;
loc_8226BEE0:
  // li r5,11
  r5 = uint64_t(int64_t(11));
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226BEF0, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r11,r1,412
  r11 = uint64_t(int64_t(int64_t(r1) + 412));
  // rlwinm r28,r29,2,0,29
  r28 = __builtin_rotateleft64(uint32_t(r29) | (r29 << 32), 2) & 0xFFFFFFFC;
  // mr r26,r3
  r26 = r3;
  // lwzx r3,r28,r11
  r3 = guest::LoadU32(uint32_t(r28) + uint32_t(r11));
  // bl 0x8225ffc8
  // (left out: dead in C++)
  { const lifted::Result o = game::Leaderboard::CarLogo(LIFTED_ARGS(0x8226BF04, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r25,r3
  r25 = r3;
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r26
  r3 = r26;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226BF14, r31)); r3 = o.r3; f1 = o.f1; }
  // subf r10,r24,r27
  r10 = r27 - r24;
  // mr r11,r3
  r11 = r3;
  // cntlzw r10,r10
  r10 = uint32_t(r10) == 0 ? 32 : __builtin_clz(uint32_t(r10));
  // li r5,10
  r5 = uint64_t(int64_t(10));
  // rlwinm r10,r10,27,31,31
  r10 = __builtin_rotateleft64(uint32_t(r10) | (r10 << 32), 27) & 0x1;
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r31
  r3 = r31;
  // stw r25,108(r11)
  guest::StoreU32(schema::UiMovieNode(uint32_t(r11)).texture_entry_address(), uint32_t(r25));
  // xori r6,r10,1
  r6 = r10 ^ 1;
  // bl 0x8211a708
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeTexture(LIFTED_ARGS(0x8226BF3C, r31)); r3 = o.r3; f1 = o.f1; }
  // rlwinm r11,r29,5,0,26
  r11 = __builtin_rotateleft64(uint32_t(r29) | (r29 << 32), 5) & 0xFFFFFFE0;
  // addi r5,r1,110
  r5 = uint64_t(int64_t(int64_t(r1) + 110));
  // li r10,0
  r10 = uint64_t(int64_t(0));
  // li r9,0
  r9 = uint64_t(int64_t(0));
  // li r8,256
  r8 = uint64_t(int64_t(256));
  // addi r7,r1,480
  r7 = uint64_t(int64_t(int64_t(r1) + 480));
  // li r6,-1
  r6 = uint64_t(int64_t(-1));
  // add r5,r11,r5
  r5 = r11 + r5;
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // li r3,0
  r3 = uint64_t(int64_t(0));
  // bl 0x82296720
  // (left out: dead in C++)
  { const lifted::Result o = game::WideCharToMultiByte(LIFTED_ARGS(0x8226BF68, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,3
  r4 = uint64_t(int64_t(3));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226BF74, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // addi r5,r1,480
  r5 = uint64_t(int64_t(int64_t(r1) + 480));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c8a0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeCharText(LIFTED_ARGS(0x8226BF84, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r11,r1,428
  r11 = uint64_t(int64_t(int64_t(r1) + 428));
  // addi r9,r1,444
  r9 = uint64_t(int64_t(int64_t(r1) + 444));
  // lis r10,152
  r10 = uint64_t(int64_t(9961472));
  // ori r10,r10,38527
  r10 = r10 | 38527;
  // lwzx r11,r28,r11
  r11 = guest::LoadU32(uint32_t(r28) + uint32_t(r11));
  // lwzx r29,r28,r9
  r29 = guest::LoadU32(uint32_t(r28) + uint32_t(r9));
  // mr r26,r10
  r26 = r10;
  // cmplw cr6,r11,r10
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), uint32_t(r10), so);
  // bgt cr6,0x8226bfac
  if (cr6.gt) goto loc_8226BFAC;
  // mr r26,r11
  r26 = r11;
loc_8226BFAC:
  // cmplwi cr6,r29,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r29), 0, so);
  // beq cr6,0x8226bfc0
  if (cr6.eq) goto loc_8226BFC0;
  // divwu r27,r11,r29
  r27 = uint32_t(uint32_t(r29) ? uint32_t(r11) / uint32_t(r29) : 0);
  // twllei r29,0
  if (int32_t(r29) == 0 || uint32_t(r29) < 0u) lifted::Trap(0);
  // b 0x8226bfc4
  goto loc_8226BFC4;
loc_8226BFC0:
  // mr r27,r22
  r27 = r22;
loc_8226BFC4:
  // addi r11,r1,460
  r11 = uint64_t(int64_t(int64_t(r1) + 460));
  // lwzx r28,r28,r11
  r28 = guest::LoadU32(uint32_t(r28) + uint32_t(r11));
  // cmplwi cr6,r28,9999
  cr6 = lifted::Compare<uint32_t>(uint32_t(r28), 9999, so);
  // ble cr6,0x8226bfd8
  if (!cr6.gt) goto loc_8226BFD8;
  // li r28,9999
  r28 = uint64_t(int64_t(9999));
loc_8226BFD8:
  // cmplwi cr6,r29,9999
  cr6 = lifted::Compare<uint32_t>(uint32_t(r29), 9999, so);
  // ble cr6,0x8226bfe4
  if (!cr6.gt) goto loc_8226BFE4;
  // li r29,9999
  r29 = uint64_t(int64_t(9999));
loc_8226BFE4:
  // li r4,7
  r4 = uint64_t(int64_t(7));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226BFF0, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // mr r6,r26
  r6 = r26;
  // li r5,8
  r5 = uint64_t(int64_t(8));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c7e8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeText(LIFTED_ARGS(0x8226C004, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226C010, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // mr r6,r27
  r6 = r27;
  // li r5,8
  r5 = uint64_t(int64_t(8));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c7e8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeText(LIFTED_ARGS(0x8226C024, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,9
  r4 = uint64_t(int64_t(9));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226C030, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // mr r7,r29
  r7 = r29;
  // mr r6,r28
  r6 = r28;
  // li r5,325
  r5 = uint64_t(int64_t(325));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c7e8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeText(LIFTED_ARGS(0x8226C048, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24848(r21)
  r11 = guest::LoadU32(uint32_t(r21) + 24848);
  // li r4,7
  r4 = uint64_t(int64_t(7));
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // mr r3,r30
  r3 = r30;
  // bne cr6,0x8226c090
  if (!cr6.eq) goto loc_8226C090;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226C060, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r11,r3
  r11 = r3;
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r30
  r3 = r30;
  // stw r24,80(r11)
  guest::StoreU32(schema::UiMovieNode(uint32_t(r11)).visible_address(), uint32_t(r24));
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226C074, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r11,r3
  r11 = r3;
  // li r4,9
  r4 = uint64_t(int64_t(9));
  // mr r3,r30
  r3 = r30;
  // stw r24,80(r11)
  guest::StoreU32(schema::UiMovieNode(uint32_t(r11)).visible_address(), uint32_t(r24));
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226C088, r31)); r3 = o.r3; f1 = o.f1; }
  // stw r24,80(r3)
  guest::StoreU32(schema::UiMovieNode(uint32_t(r3)).visible_address(), uint32_t(r24));
  // b 0x8226c0c0
  goto loc_8226C0C0;
loc_8226C090:
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226C094, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r11,r3
  r11 = r3;
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r30
  r3 = r30;
  // stw r22,80(r11)
  guest::StoreU32(schema::UiMovieNode(uint32_t(r11)).visible_address(), uint32_t(r22));
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226C0A8, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r11,r3
  r11 = r3;
  // li r4,9
  r4 = uint64_t(int64_t(9));
  // mr r3,r30
  r3 = r30;
  // stw r22,80(r11)
  guest::StoreU32(schema::UiMovieNode(uint32_t(r11)).visible_address(), uint32_t(r22));
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226C0BC, r31)); r3 = o.r3; f1 = o.f1; }
  // stw r22,80(r3)
  guest::StoreU32(schema::UiMovieNode(uint32_t(r3)).visible_address(), uint32_t(r22));
loc_8226C0C0:
  // cmplwi cr6,r23,71
  cr6 = lifted::Compare<uint32_t>(uint32_t(r23), 71, so);
  // li r5,24
  r5 = uint64_t(int64_t(24));
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r31
  r3 = r31;
  // bgt cr6,0x8226c204
  if (cr6.gt) goto loc_8226C204;
  // addi r6,r23,1646
  r6 = uint64_t(int64_t(int64_t(r23) + 1646));
  // bl 0x8211c1f8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetText(LIFTED_ARGS(0x8226C0DC, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r6,r23,1790
  r6 = uint64_t(int64_t(int64_t(r23) + 1790));
  // li r5,25
  r5 = uint64_t(int64_t(25));
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c1f8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetText(LIFTED_ARGS(0x8226C0F0, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r6,r23,1718
  r6 = uint64_t(int64_t(int64_t(r23) + 1718));
  // li r5,26
  r5 = uint64_t(int64_t(26));
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c1f8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetText(LIFTED_ARGS(0x8226C104, r31)); r3 = o.r3; f1 = o.f1; }
  // b 0x8226c228
  goto loc_8226C228;
loc_8226C108:
  // li r5,11
  r5 = uint64_t(int64_t(11));
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226C118, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r29,r3
  r29 = r3;
  // li r3,-1
  r3 = uint64_t(int64_t(-1));
  // bl 0x8225ffc8
  // (left out: dead in C++)
  { const lifted::Result o = game::Leaderboard::CarLogo(LIFTED_ARGS(0x8226C124, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r28,r3
  r28 = r3;
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r29
  r3 = r29;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226C134, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r11,r3
  r11 = r3;
  // li r6,1
  r6 = uint64_t(int64_t(1));
  // li r5,10
  r5 = uint64_t(int64_t(10));
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r31
  r3 = r31;
  // stw r28,108(r11)
  guest::StoreU32(schema::UiMovieNode(uint32_t(r11)).texture_entry_address(), uint32_t(r28));
  // bl 0x8211a708
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeTexture(LIFTED_ARGS(0x8226C150, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,3
  r4 = uint64_t(int64_t(3));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226C15C, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // mr r3,r31
  r3 = r31;
  // bl 0x8211cc50
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ClearNodeText(LIFTED_ARGS(0x8226C168, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,7
  r4 = uint64_t(int64_t(7));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226C174, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // mr r3,r31
  r3 = r31;
  // bl 0x8211cc50
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ClearNodeText(LIFTED_ARGS(0x8226C180, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226C18C, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // mr r3,r31
  r3 = r31;
  // bl 0x8211cc50
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ClearNodeText(LIFTED_ARGS(0x8226C198, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,9
  r4 = uint64_t(int64_t(9));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226C1A4, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // mr r3,r31
  r3 = r31;
  // bl 0x8211cc50
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ClearNodeText(LIFTED_ARGS(0x8226C1B0, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,10
  r4 = uint64_t(int64_t(10));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226C1BC, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // mr r3,r31
  r3 = r31;
  // bl 0x8211cc50
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ClearNodeText(LIFTED_ARGS(0x8226C1C8, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,11
  r4 = uint64_t(int64_t(11));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226C1D4, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // mr r3,r31
  r3 = r31;
  // bl 0x8211cc50
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ClearNodeText(LIFTED_ARGS(0x8226C1E0, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,12
  r4 = uint64_t(int64_t(12));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226C1EC, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // mr r3,r31
  r3 = r31;
  // bl 0x8211cc50
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ClearNodeText(LIFTED_ARGS(0x8226C1F8, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,24
  r5 = uint64_t(int64_t(24));
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r31
  r3 = r31;
loc_8226C204:
  // bl 0x8211c470
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ClearText(LIFTED_ARGS(0x8226C208, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,25
  r5 = uint64_t(int64_t(25));
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c470
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ClearText(LIFTED_ARGS(0x8226C218, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,26
  r5 = uint64_t(int64_t(26));
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c470
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ClearText(LIFTED_ARGS(0x8226C228, r31)); r3 = o.r3; f1 = o.f1; }
loc_8226C228:
  // addi r1,r1,832
  r1 = uint64_t(int64_t(int64_t(r1) + 832));
  // b 0x825a6ebc
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226C230: lifted from generated/ by lift.py.
lifted::Result f8226C230(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_8226C230 (lifted)");
  uint64_t r11 = 0, r12 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e80
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-144(r1)
  ea = -144 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r29,r3
  r29 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // mr r26,r4
  r26 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // mr r27,r5
  r27 = r5;
  // mr r28,r6
  r28 = r6;
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226C264, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // li r5,2
  r5 = uint64_t(int64_t(2));
  // lwz r4,9660(r29)
  r4 = guest::LoadU32(uint32_t(r29) + 9660);
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226C278, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r30,r3
  r30 = r3;
  // cmplwi cr6,r26,1
  cr6 = lifted::Compare<uint32_t>(uint32_t(r26), 1, so);
  // blt cr6,0x8226c34c
  if (cr6.lt) goto loc_8226C34C;
  // beq cr6,0x8226c304
  if (cr6.eq) goto loc_8226C304;
  // cmplwi cr6,r26,3
  cr6 = lifted::Compare<uint32_t>(uint32_t(r26), 3, so);
  // bge cr6,0x8226c3a4
  if (!cr6.lt) goto loc_8226C3A4;
  // cmpwi cr6,r28,3
  cr6 = lifted::Compare<int32_t>(int32_t(r28), 3, so);
  // li r4,25
  r4 = uint64_t(int64_t(25));
  // bne cr6,0x8226c2b4
  if (!cr6.eq) goto loc_8226C2B4;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226C2A0, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r5,416
  r5 = uint64_t(int64_t(416));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c7e8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeText(LIFTED_ARGS(0x8226C2B0, r31)); r3 = o.r3; f1 = o.f1; }
  // b 0x8226c2cc
  goto loc_8226C2CC;
loc_8226C2B4:
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226C2B8, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // addi r6,r28,1
  r6 = uint64_t(int64_t(int64_t(r28) + 1));
  // li r5,8
  r5 = uint64_t(int64_t(8));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c7e8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeText(LIFTED_ARGS(0x8226C2CC, r31)); r3 = o.r3; f1 = o.f1; }
loc_8226C2CC:
  // cmpwi cr6,r27,3
  cr6 = lifted::Compare<int32_t>(int32_t(r27), 3, so);
  // li r4,28
  r4 = uint64_t(int64_t(28));
  // mr r3,r30
  r3 = r30;
  // bne cr6,0x8226c2e8
  if (!cr6.eq) goto loc_8226C2E8;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226C2E0, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,416
  r5 = uint64_t(int64_t(416));
  // b 0x8226c398
  goto loc_8226C398;
loc_8226C2E8:
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226C2EC, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // addi r6,r27,1
  r6 = uint64_t(int64_t(int64_t(r27) + 1));
  // li r5,8
  r5 = uint64_t(int64_t(8));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c7e8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeText(LIFTED_ARGS(0x8226C300, r31)); r3 = o.r3; f1 = o.f1; }
  // b 0x8226c3a4
  goto loc_8226C3A4;
loc_8226C304:
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // mr r4,r28
  r4 = r28;
  // mr r3,r29
  r3 = r29;
  // bl 0x822707c8
  // (left out: dead in C++)
  r3 = f822707C8(r1, r4, r5);
  // mr r28,r3
  r28 = r3;
  // li r4,19
  r4 = uint64_t(int64_t(19));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226C324, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // mr r5,r28
  r5 = r28;
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c7e8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeText(LIFTED_ARGS(0x8226C334, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // mr r4,r27
  r4 = r27;
  // mr r3,r29
  r3 = r29;
  // bl 0x822707c8
  // (left out: dead in C++)
  r3 = f822707C8(r1, r4, r5);
  // li r4,22
  r4 = uint64_t(int64_t(22));
  // b 0x8226c388
  goto loc_8226C388;
loc_8226C34C:
  // mr r4,r28
  r4 = r28;
  // mr r3,r29
  r3 = r29;
  // bl 0x822707c0
  // (left out: dead in C++)
  r3 = f822707C0(r4);
  // mr r28,r3
  r28 = r3;
  // li r4,13
  r4 = uint64_t(int64_t(13));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226C368, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // mr r5,r28
  r5 = r28;
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c7e8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeText(LIFTED_ARGS(0x8226C378, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r27
  r4 = r27;
  // mr r3,r29
  r3 = r29;
  // bl 0x822707c0
  // (left out: dead in C++)
  r3 = f822707C0(r4);
  // li r4,16
  r4 = uint64_t(int64_t(16));
loc_8226C388:
  // mr r29,r3
  r29 = r3;
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226C394, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r5,r29
  r5 = r29;
loc_8226C398:
  // mr r4,r3
  r4 = r3;
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c7e8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeText(LIFTED_ARGS(0x8226C3A4, r31)); r3 = o.r3; f1 = o.f1; }
loc_8226C3A4:
  // addi r1,r1,144
  r1 = uint64_t(int64_t(int64_t(r1) + 144));
  // b 0x825a6ed0
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226C3B0: lifted from generated/ by lift.py.
lifted::Result f8226C3B0(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_8226C3B0 (lifted)");
  uint64_t r11 = 0, r12 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e80
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-144(r1)
  ea = -144 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r29,r3
  r29 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // mr r26,r4
  r26 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // mr r28,r5
  r28 = r5;
  // mr r27,r6
  r27 = r6;
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226C3E4, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // li r5,2
  r5 = uint64_t(int64_t(2));
  // lwz r4,9660(r29)
  r4 = guest::LoadU32(uint32_t(r29) + 9660);
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226C3F8, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r30,r3
  r30 = r3;
  // cmplwi cr6,r26,1
  cr6 = lifted::Compare<uint32_t>(uint32_t(r26), 1, so);
  // blt cr6,0x8226c494
  if (cr6.lt) goto loc_8226C494;
  // beq cr6,0x8226c450
  if (cr6.eq) goto loc_8226C450;
  // cmplwi cr6,r26,3
  cr6 = lifted::Compare<uint32_t>(uint32_t(r26), 3, so);
  // bge cr6,0x8226c4f4
  if (!cr6.lt) goto loc_8226C4F4;
  // mr r4,r27
  r4 = r27;
  // mr r3,r29
  r3 = r29;
  // bl 0x82270828
  // (left out: dead in C++)
  r3 = f82270828(r1, r4);
  // mr r27,r3
  r27 = r3;
  // li r4,25
  r4 = uint64_t(int64_t(25));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226C42C, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // mr r5,r27
  r5 = r27;
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c7e8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeText(LIFTED_ARGS(0x8226C43C, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r28
  r4 = r28;
  // mr r3,r29
  r3 = r29;
  // bl 0x82270828
  // (left out: dead in C++)
  r3 = f82270828(r1, r4);
  // li r4,28
  r4 = uint64_t(int64_t(28));
  // b 0x8226c4d8
  goto loc_8226C4D8;
loc_8226C450:
  // li r4,19
  r4 = uint64_t(int64_t(19));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226C45C, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // addi r6,r27,1
  r6 = uint64_t(int64_t(int64_t(r27) + 1));
  // li r5,8
  r5 = uint64_t(int64_t(8));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c7e8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeText(LIFTED_ARGS(0x8226C470, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,22
  r4 = uint64_t(int64_t(22));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226C47C, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // addi r6,r28,1
  r6 = uint64_t(int64_t(int64_t(r28) + 1));
  // li r5,8
  r5 = uint64_t(int64_t(8));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c7e8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeText(LIFTED_ARGS(0x8226C490, r31)); r3 = o.r3; f1 = o.f1; }
  // b 0x8226c4f4
  goto loc_8226C4F4;
loc_8226C494:
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // mr r4,r27
  r4 = r27;
  // mr r3,r29
  r3 = r29;
  // bl 0x822707c8
  // (left out: dead in C++)
  r3 = f822707C8(r1, r4, r5);
  // mr r27,r3
  r27 = r3;
  // li r4,13
  r4 = uint64_t(int64_t(13));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226C4B4, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // mr r5,r27
  r5 = r27;
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c7e8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeText(LIFTED_ARGS(0x8226C4C4, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // mr r4,r28
  r4 = r28;
  // mr r3,r29
  r3 = r29;
  // bl 0x822707c8
  // (left out: dead in C++)
  r3 = f822707C8(r1, r4, r5);
  // li r4,16
  r4 = uint64_t(int64_t(16));
loc_8226C4D8:
  // mr r29,r3
  r29 = r3;
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226C4E4, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // mr r5,r29
  r5 = r29;
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c7e8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeText(LIFTED_ARGS(0x8226C4F4, r31)); r3 = o.r3; f1 = o.f1; }
loc_8226C4F4:
  // addi r1,r1,144
  r1 = uint64_t(int64_t(int64_t(r1) + 144));
  // b 0x825a6ed0
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226C500: lifted from generated/ by lift.py.
lifted::Result f8226C500(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_8226C500 (lifted)");
  uint64_t r5 = 0, r11 = 0, r12 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  lifted::Temp temp{};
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
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // mr r31,r4
  r31 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226C52C, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r30,0(r3)
  r30 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmplwi cr6,r31,1
  cr6 = lifted::Compare<uint32_t>(uint32_t(r31), 1, so);
  // blt cr6,0x8226c5a8
  if (cr6.lt) goto loc_8226C5A8;
  // beq cr6,0x8226c5a0
  if (cr6.eq) goto loc_8226C5A0;
  // cmplwi cr6,r31,3
  cr6 = lifted::Compare<uint32_t>(uint32_t(r31), 3, so);
  // blt cr6,0x8226c598
  if (cr6.lt) goto loc_8226C598;
  // beq cr6,0x8226c558
  if (cr6.eq) goto loc_8226C558;
  // cmplwi cr6,r31,5
  cr6 = lifted::Compare<uint32_t>(uint32_t(r31), 5, so);
  // bge cr6,0x8226c5cc
  if (!cr6.lt) goto loc_8226C5CC;
  // li r6,957
  r6 = uint64_t(int64_t(957));
  // b 0x8226c5bc
  goto loc_8226C5BC;
loc_8226C558:
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // lwz r11,28180(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 28180);
  // cmplwi cr6,r11,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 0, so);
  // bne cr6,0x8226c570
  if (!cr6.eq) goto loc_8226C570;
  // li r6,981
  r6 = uint64_t(int64_t(981));
  // b 0x8226c5bc
  goto loc_8226C5BC;
loc_8226C570:
  // lwz r11,9708(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 9708);
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // mr r3,r30
  r3 = r30;
  // bne cr6,0x8226c590
  if (!cr6.eq) goto loc_8226C590;
  // li r6,956
  r6 = uint64_t(int64_t(956));
  // b 0x8226c5c8
  goto loc_8226C5C8;
loc_8226C590:
  // li r6,975
  r6 = uint64_t(int64_t(975));
  // b 0x8226c5c8
  goto loc_8226C5C8;
loc_8226C598:
  // li r6,955
  r6 = uint64_t(int64_t(955));
  // b 0x8226c5bc
  goto loc_8226C5BC;
loc_8226C5A0:
  // li r6,954
  r6 = uint64_t(int64_t(954));
  // b 0x8226c5bc
  goto loc_8226C5BC;
loc_8226C5A8:
  // lwz r11,9716(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 9716);
  // li r6,974
  r6 = uint64_t(int64_t(974));
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // beq cr6,0x8226c5bc
  if (cr6.eq) goto loc_8226C5BC;
  // li r6,953
  r6 = uint64_t(int64_t(953));
loc_8226C5BC:
  // mr r3,r30
  r3 = r30;
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // li r5,0
  r5 = uint64_t(int64_t(0));
loc_8226C5C8:
  // bl 0x8211c1f8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetText(LIFTED_ARGS(0x8226C5CC, r31)); r3 = o.r3; f1 = o.f1; }
loc_8226C5CC:
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r30
  r3 = r30;
  // bl 0x8211c5f8
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8211C5F8(LIFTED_ARGS(0x8226C5DC, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // li r6,300
  r6 = uint64_t(int64_t(300));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r30
  r3 = r30;
  // lfs f1,2608(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r11) + 2608);
  f1 = double(temp.f32);
  // bl 0x8211c4f0
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8211C4F0(LIFTED_ARGS(0x8226C5F8, r31)); r3 = o.r3; f1 = o.f1; }
  // li r6,1
  r6 = uint64_t(int64_t(1));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r30
  r3 = r30;
  // bl 0x8211c570
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ScrollText(LIFTED_ARGS(0x8226C60C, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r1,r1,128
  r1 = uint64_t(int64_t(int64_t(r1) + 128));
  // b 0x825a6edc
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226C618: lifted from generated/ by lift.py.
lifted::Result f8226C618(uint64_t r1, uint64_t r13, uint64_t r4, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_8226C618 (lifted)");
  uint64_t r3 = 0, r5 = 0, r11 = 0, r12 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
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
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r31,r4
  r31 = r4;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226C648, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r30,0(r3)
  r30 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmplwi cr6,r31,1
  cr6 = lifted::Compare<uint32_t>(uint32_t(r31), 1, so);
  // blt cr6,0x8226c670
  if (cr6.lt) goto loc_8226C670;
  // beq cr6,0x8226c668
  if (cr6.eq) goto loc_8226C668;
  // cmplwi cr6,r31,3
  cr6 = lifted::Compare<uint32_t>(uint32_t(r31), 3, so);
  // bge cr6,0x8226c684
  if (!cr6.lt) goto loc_8226C684;
  // li r6,957
  r6 = uint64_t(int64_t(957));
  // b 0x8226c674
  goto loc_8226C674;
loc_8226C668:
  // li r6,955
  r6 = uint64_t(int64_t(955));
  // b 0x8226c674
  goto loc_8226C674;
loc_8226C670:
  // li r6,958
  r6 = uint64_t(int64_t(958));
loc_8226C674:
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r30
  r3 = r30;
  // bl 0x8211c1f8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetText(LIFTED_ARGS(0x8226C684, r31)); r3 = o.r3; f1 = o.f1; }
loc_8226C684:
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r30
  r3 = r30;
  // bl 0x8211c5f8
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8211C5F8(LIFTED_ARGS(0x8226C694, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // li r6,300
  r6 = uint64_t(int64_t(300));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r30
  r3 = r30;
  // lfs f1,2608(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r11) + 2608);
  f1 = double(temp.f32);
  // bl 0x8211c4f0
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8211C4F0(LIFTED_ARGS(0x8226C6B0, r31)); r3 = o.r3; f1 = o.f1; }
  // li r6,1
  r6 = uint64_t(int64_t(1));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r30
  r3 = r30;
  // bl 0x8211c570
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ScrollText(LIFTED_ARGS(0x8226C6C4, r31)); r3 = o.r3; f1 = o.f1; }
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

// sub_8226C6E0: lifted from generated/ by lift.py.
lifted::Result f8226C6E0(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_8226C6E0 (lifted)");
  uint64_t r5 = 0, r6 = 0, r11 = 0, r12 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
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
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r30,r3
  r30 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // mr r31,r4
  r31 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226C714, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,9656(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 9656);
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // lwz r30,0(r3)
  r30 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // addi r11,r11,-1
  r11 = uint64_t(int64_t(int64_t(r11) + -1));
  // mr r3,r30
  r3 = r30;
  // cmplw cr6,r11,r31
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), uint32_t(r31), so);
  // li r6,978
  r6 = uint64_t(int64_t(978));
  // beq cr6,0x8226c73c
  if (cr6.eq) goto loc_8226C73C;
  // addi r6,r31,944
  r6 = uint64_t(int64_t(int64_t(r31) + 944));
loc_8226C73C:
  // bl 0x8211c1f8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetText(LIFTED_ARGS(0x8226C740, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r30
  r3 = r30;
  // bl 0x8211c5f8
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8211C5F8(LIFTED_ARGS(0x8226C750, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // li r6,300
  r6 = uint64_t(int64_t(300));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r30
  r3 = r30;
  // lfs f1,2608(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r11) + 2608);
  f1 = double(temp.f32);
  // bl 0x8211c4f0
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8211C4F0(LIFTED_ARGS(0x8226C76C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r6,1
  r6 = uint64_t(int64_t(1));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r30
  r3 = r30;
  // bl 0x8211c570
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ScrollText(LIFTED_ARGS(0x8226C780, r31)); r3 = o.r3; f1 = o.f1; }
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

// sub_8226C798: lifted from generated/ by lift.py.
lifted::Result f8226C798(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_8226C798 (lifted)");
  uint64_t r11 = 0, r12 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  lifted::Temp temp{};
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e88
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-128(r1)
  ea = -128 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r30,r3
  r30 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // mr r31,r4
  r31 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // mr r28,r5
  r28 = r5;
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226C7C8, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,9656(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 9656);
  // lwz r29,0(r3)
  r29 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // addi r11,r11,-1
  r11 = uint64_t(int64_t(int64_t(r11) + -1));
  // cmplw cr6,r11,r31
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), uint32_t(r31), so);
  // bne cr6,0x8226c814
  if (!cr6.eq) goto loc_8226C814;
  // cmpwi cr6,r28,0
  cr6 = lifted::Compare<int32_t>(int32_t(r28), 0, so);
  // bne cr6,0x8226c7ec
  if (!cr6.eq) goto loc_8226C7EC;
  // li r6,977
  r6 = uint64_t(int64_t(977));
  // b 0x8226c83c
  goto loc_8226C83C;
loc_8226C7EC:
  // lwz r11,9700(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 9700);
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // mr r3,r29
  r3 = r29;
  // bne cr6,0x8226c80c
  if (!cr6.eq) goto loc_8226C80C;
  // li r6,979
  r6 = uint64_t(int64_t(979));
  // b 0x8226c848
  goto loc_8226C848;
loc_8226C80C:
  // li r6,980
  r6 = uint64_t(int64_t(980));
  // b 0x8226c848
  goto loc_8226C848;
loc_8226C814:
  // cmplwi cr6,r31,1
  cr6 = lifted::Compare<uint32_t>(uint32_t(r31), 1, so);
  // blt cr6,0x8226c838
  if (cr6.lt) goto loc_8226C838;
  // beq cr6,0x8226c830
  if (cr6.eq) goto loc_8226C830;
  // cmplwi cr6,r31,3
  cr6 = lifted::Compare<uint32_t>(uint32_t(r31), 3, so);
  // bge cr6,0x8226c84c
  if (!cr6.lt) goto loc_8226C84C;
  // li r6,952
  r6 = uint64_t(int64_t(952));
  // b 0x8226c83c
  goto loc_8226C83C;
loc_8226C830:
  // li r6,950
  r6 = uint64_t(int64_t(950));
  // b 0x8226c83c
  goto loc_8226C83C;
loc_8226C838:
  // li r6,949
  r6 = uint64_t(int64_t(949));
loc_8226C83C:
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r29
  r3 = r29;
loc_8226C848:
  // bl 0x8211c1f8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetText(LIFTED_ARGS(0x8226C84C, r31)); r3 = o.r3; f1 = o.f1; }
loc_8226C84C:
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r29
  r3 = r29;
  // bl 0x8211c5f8
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8211C5F8(LIFTED_ARGS(0x8226C85C, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // li r6,300
  r6 = uint64_t(int64_t(300));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r29
  r3 = r29;
  // lfs f1,2608(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r11) + 2608);
  f1 = double(temp.f32);
  // bl 0x8211c4f0
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8211C4F0(LIFTED_ARGS(0x8226C878, r31)); r3 = o.r3; f1 = o.f1; }
  // li r6,1
  r6 = uint64_t(int64_t(1));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r29
  r3 = r29;
  // bl 0x8211c570
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ScrollText(LIFTED_ARGS(0x8226C88C, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r1,r1,128
  r1 = uint64_t(int64_t(int64_t(r1) + 128));
  // b 0x825a6ed8
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226C898: lifted from generated/ by lift.py.
lifted::Result f8226C898(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_8226C898 (lifted)");
  uint64_t r6 = 0, r11 = 0, r12 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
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
  // mr r31,r3
  r31 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // mr r27,r4
  r27 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // mr r28,r5
  r28 = r5;
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226C8C8, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r27)
  r11 = guest::LoadU32(uint32_t(r27) + 0);
  // lis r29,-32127
  r29 = uint64_t(int64_t(-2105475072));
  // lwz r30,0(r3)
  r30 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226c9b0
  if (!cr6.eq) goto loc_8226C9B0;
  // cmpwi cr6,r28,1
  cr6 = lifted::Compare<int32_t>(int32_t(r28), 1, so);
  // li r28,168
  r28 = uint64_t(int64_t(168));
  // beq cr6,0x8226c8ec
  if (cr6.eq) goto loc_8226C8EC;
  // li r28,172
  r28 = uint64_t(int64_t(172));
loc_8226C8EC:
  // lwz r11,24932(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 24932);
  // lwz r11,0(r11)
  r11 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // cmplwi cr6,r11,1
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 1, so);
  // blt cr6,0x8226c90c
  if (cr6.lt) goto loc_8226C90C;
  // bne cr6,0x8226c920
  if (!cr6.eq) goto loc_8226C920;
  // lwz r6,9692(r31)
  r6 = guest::LoadU32(uint32_t(r31) + 9692);
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // b 0x8226c914
  goto loc_8226C914;
loc_8226C90C:
  // lwz r6,9688(r31)
  r6 = guest::LoadU32(uint32_t(r31) + 9688);
  // li r4,0
  r4 = uint64_t(int64_t(0));
loc_8226C914:
  // mr r5,r6
  r5 = r6;
  // mr r3,r31
  r3 = r31;
  // bl 0x8226c3b0
  // (left out: dead in C++)
  { const lifted::Result o = f8226C3B0(r1, r13, r3, r4, r5, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
loc_8226C920:
  // lwz r11,24932(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 24932);
  // mr r3,r30
  r3 = r30;
  // lwz r11,0(r11)
  r11 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // cmpwi cr6,r11,2
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 2, so);
  // bne cr6,0x8226c990
  if (!cr6.eq) goto loc_8226C990;
  // li r4,179
  r4 = uint64_t(int64_t(179));
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8226C93C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,180
  r4 = uint64_t(int64_t(180));
  // mr r3,r30
  r3 = r30;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8226C948, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,9700(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 9700);
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // mr r3,r30
  r3 = r30;
  // addi r4,r11,179
  r4 = uint64_t(int64_t(int64_t(r11) + 179));
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226C968, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,9700(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 9700);
  // mr r3,r30
  r3 = r30;
  // addi r4,r11,179
  r4 = uint64_t(int64_t(int64_t(r11) + 179));
  // bl 0x8211dde0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopNamed(LIFTED_ARGS(0x8226C978, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24932(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 24932);
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // lwz r4,0(r11)
  r4 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // bl 0x8226c798
  // (left out: dead in C++)
  { const lifted::Result o = f8226C798(r1, r13, r3, r4, r5, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // b 0x8226c9a8
  goto loc_8226C9A8;
loc_8226C990:
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // add r4,r11,r28
  r4 = r11 + r28;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226C9A8, r31)); r3 = o.r3; f1 = o.f1; }
loc_8226C9A8:
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,0(r27)
  guest::StoreU32(uint32_t(r27) + 0, uint32_t(r11));
loc_8226C9B0:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r30
  r3 = r30;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x8226C9BC, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24932(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 24932);
  // lwz r11,0(r11)
  r11 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // cmpwi cr6,r11,2
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 2, so);
  // cntlzw r11,r3
  r11 = uint32_t(r3) == 0 ? 32 : __builtin_clz(uint32_t(r3));
  // rlwinm r3,r11,27,31,31
  r3 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 27) & 0x1;
  // bne cr6,0x8226c9d8
  if (!cr6.eq) goto loc_8226C9D8;
  // li r3,1
  r3 = uint64_t(int64_t(1));
loc_8226C9D8:
  // addi r1,r1,144
  r1 = uint64_t(int64_t(int64_t(r1) + 144));
  // b 0x825a6ed4
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226C9E0: lifted from generated/ by lift.py.
lifted::Result f8226C9E0(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5, uint64_t r7, uint64_t r8, uint64_t r9, double f1) {
  ITC_NATIVE_RUNNING("sub_8226C9E0 (lifted)");
  uint64_t r6 = 0, r10 = 0, r11 = 0, r12 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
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
  // mr r31,r3
  r31 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // mr r30,r4
  r30 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // mr r28,r5
  r28 = r5;
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226CA10, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r10,0(r30)
  r10 = guest::LoadU32(uint32_t(r30) + 0);
  // li r11,0
  r11 = uint64_t(int64_t(0));
  // lwz r27,0(r3)
  r27 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmpwi cr6,r10,0
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 0, so);
  // bne cr6,0x8226cb24
  if (!cr6.eq) goto loc_8226CB24;
  // lis r10,-32127
  r10 = uint64_t(int64_t(-2105475072));
  // lis r29,-32127
  r29 = uint64_t(int64_t(-2105475072));
  // lwz r10,24852(r10)
  r10 = guest::LoadU32(uint32_t(r10) + 24852);
  // cmpwi cr6,r10,1
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 1, so);
  // bne cr6,0x8226ca98
  if (!cr6.eq) goto loc_8226CA98;
  // lwz r11,24932(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 24932);
  // lwz r11,0(r11)
  r11 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // cmplwi cr6,r11,1
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 1, so);
  // blt cr6,0x8226ca6c
  if (cr6.lt) goto loc_8226CA6C;
  // beq cr6,0x8226ca60
  if (cr6.eq) goto loc_8226CA60;
  // cmplwi cr6,r11,3
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 3, so);
  // bge cr6,0x8226ca80
  if (!cr6.lt) goto loc_8226CA80;
  // lwz r6,9692(r31)
  r6 = guest::LoadU32(uint32_t(r31) + 9692);
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // b 0x8226ca74
  goto loc_8226CA74;
loc_8226CA60:
  // lwz r6,9688(r31)
  r6 = guest::LoadU32(uint32_t(r31) + 9688);
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // b 0x8226ca74
  goto loc_8226CA74;
loc_8226CA6C:
  // lwz r6,9684(r31)
  r6 = guest::LoadU32(uint32_t(r31) + 9684);
  // li r4,0
  r4 = uint64_t(int64_t(0));
loc_8226CA74:
  // mr r5,r6
  r5 = r6;
  // mr r3,r31
  r3 = r31;
  // bl 0x8226c230
  // (left out: dead in C++)
  { const lifted::Result o = f8226C230(r1, r13, r3, r4, r5, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
loc_8226CA80:
  // cmpwi cr6,r28,1
  cr6 = lifted::Compare<int32_t>(int32_t(r28), 1, so);
  // bne cr6,0x8226ca90
  if (!cr6.eq) goto loc_8226CA90;
  // li r11,50
  r11 = uint64_t(int64_t(50));
  // b 0x8226caf8
  goto loc_8226CAF8;
loc_8226CA90:
  // li r11,54
  r11 = uint64_t(int64_t(54));
  // b 0x8226caf8
  goto loc_8226CAF8;
loc_8226CA98:
  // cmpwi cr6,r10,2
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 2, so);
  // bne cr6,0x8226caf8
  if (!cr6.eq) goto loc_8226CAF8;
  // lwz r11,24932(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 24932);
  // lwz r11,0(r11)
  r11 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // cmplwi cr6,r11,1
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 1, so);
  // blt cr6,0x8226cad4
  if (cr6.lt) goto loc_8226CAD4;
  // beq cr6,0x8226cac8
  if (cr6.eq) goto loc_8226CAC8;
  // cmplwi cr6,r11,3
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 3, so);
  // bge cr6,0x8226cae8
  if (!cr6.lt) goto loc_8226CAE8;
  // lwz r6,9696(r31)
  r6 = guest::LoadU32(uint32_t(r31) + 9696);
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // b 0x8226cadc
  goto loc_8226CADC;
loc_8226CAC8:
  // lwz r6,9692(r31)
  r6 = guest::LoadU32(uint32_t(r31) + 9692);
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // b 0x8226cadc
  goto loc_8226CADC;
loc_8226CAD4:
  // lwz r6,9688(r31)
  r6 = guest::LoadU32(uint32_t(r31) + 9688);
  // li r4,0
  r4 = uint64_t(int64_t(0));
loc_8226CADC:
  // mr r5,r6
  r5 = r6;
  // mr r3,r31
  r3 = r31;
  // bl 0x8226c3b0
  // (left out: dead in C++)
  { const lifted::Result o = f8226C3B0(r1, r13, r3, r4, r5, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
loc_8226CAE8:
  // cmpwi cr6,r28,1
  cr6 = lifted::Compare<int32_t>(int32_t(r28), 1, so);
  // li r11,109
  r11 = uint64_t(int64_t(109));
  // beq cr6,0x8226caf8
  if (cr6.eq) goto loc_8226CAF8;
  // li r11,113
  r11 = uint64_t(int64_t(113));
loc_8226CAF8:
  // lwz r10,24932(r29)
  r10 = guest::LoadU32(uint32_t(r29) + 24932);
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // mr r3,r27
  r3 = r27;
  // lwz r10,0(r10)
  r10 = schema::FrontEndMenu(uint32_t(r10)).cursor_bits();
  // add r4,r11,r10
  r4 = r11 + r10;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226CB1C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,0(r30)
  guest::StoreU32(uint32_t(r30) + 0, uint32_t(r11));
loc_8226CB24:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r27
  r3 = r27;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x8226CB30, r31)); r3 = o.r3; f1 = o.f1; }
  // cntlzw r11,r3
  r11 = uint32_t(r3) == 0 ? 32 : __builtin_clz(uint32_t(r3));
  // rlwinm r3,r11,27,31,31
  r3 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 27) & 0x1;
  // addi r1,r1,144
  r1 = uint64_t(int64_t(int64_t(r1) + 144));
  // b 0x825a6ed4
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226CB40: lifted from generated/ by lift.py.
lifted::Result f8226CB40(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_8226CB40 (lifted)");
  uint64_t r4 = 0, r5 = 0, r11 = 0, r12 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0, ctr = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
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
  // mr r30,r3
  r30 = r3;
  // li r31,0
  r31 = uint64_t(int64_t(0));
  // li r29,1
  r29 = uint64_t(int64_t(1));
  // stw r31,9640(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9640_address(), uint32_t(r31));
  // stw r29,9644(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9644_address(), uint32_t(r29));
  // stw r31,9648(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9648_address(), uint32_t(r31));
  // stw r29,9652(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9652_address(), uint32_t(r29));
  // stw r31,9700(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9700_address(), uint32_t(r31));
  // stw r31,9704(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9704_address(), uint32_t(r31));
  // stw r31,9712(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9712_address(), uint32_t(r31));
  // stw r31,9716(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9716_address(), uint32_t(r31));
  // stw r29,9724(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9724_address(), uint32_t(r29));
  // stw r31,9624(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).back_address(), uint32_t(r31));
  // stw r31,9628(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).race_address(), uint32_t(r31));
  // stw r31,9636(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).interrupted_address(), uint32_t(r31));
  // stw r31,9728(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9728_address(), uint32_t(r31));
  // stw r31,9656(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9656_address(), uint32_t(r31));
  // stw r31,9660(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9660_address(), uint32_t(r31));
  // stw r31,9664(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9664_address(), uint32_t(r31));
  // stw r31,9668(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9668_address(), uint32_t(r31));
  // stw r31,9672(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9672_address(), uint32_t(r31));
  // stw r31,9676(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9676_address(), uint32_t(r31));
  // stw r31,9680(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9680_address(), uint32_t(r31));
  // stw r31,9684(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9684_address(), uint32_t(r31));
  // stw r31,9688(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9688_address(), uint32_t(r31));
  // stw r31,9692(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9692_address(), uint32_t(r31));
  // stw r31,9696(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9696_address(), uint32_t(r31));
  // stw r31,9708(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9708_address(), uint32_t(r31));
  // bl 0x82269898
  // (left out: dead in C++)
  r3 = f82269898(r1, r13);
  // lis r27,-32127
  r27 = uint64_t(int64_t(-2105475072));
  // lwz r11,24860(r27)
  r11 = guest::LoadU32(uint32_t(r27) + 24860);
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // bne cr6,0x8226ccc0
  if (!cr6.eq) goto loc_8226CCC0;
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // lwz r11,24960(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24960);
  // addi r28,r11,832
  r28 = uint64_t(int64_t(int64_t(r11) + 832));
  // mr r3,r28
  r3 = r28;
  // bl 0x82110448
  // (left out: dead in C++)
  { const lifted::Result o = game::GarageCar::Reset(LIFTED_ARGS(0x8226CBE4, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r28
  r3 = r28;
  // bl 0x821104d8
  // (left out: dead in C++)
  { const lifted::Result o = game::Car::SetModelAndClass(LIFTED_ARGS(0x8226CBF0, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,3
  r11 = uint64_t(int64_t(3));
  // li r10,8
  r10 = uint64_t(int64_t(8));
  // stw r29,9664(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9664_address(), uint32_t(r29));
  // li r9,210
  r9 = uint64_t(int64_t(210));
  // stw r31,9668(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9668_address(), uint32_t(r31));
  // li r8,221
  r8 = uint64_t(int64_t(221));
  // stw r11,9656(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9656_address(), uint32_t(r11));
  // li r11,220
  r11 = uint64_t(int64_t(220));
  // stw r10,9660(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9660_address(), uint32_t(r10));
  // stw r9,9672(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9672_address(), uint32_t(r9));
  // stw r8,9676(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9676_address(), uint32_t(r8));
  // stw r11,9680(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9680_address(), uint32_t(r11));
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // lwz r11,24928(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24928);
  // lwz r10,0(r11)
  r10 = schema::PageObject(uint32_t(r11)).page_bits();
  // cmpwi cr6,r10,5
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 5, so);
  // beq cr6,0x8226cc38
  if (cr6.eq) goto loc_8226CC38;
  // stw r10,8(r11)
  schema::PageObject(uint32_t(r11)).set_previous_page_bits(uint32_t(r10));
loc_8226CC38:
  // li r10,16
  r10 = uint64_t(int64_t(16));
  // li r9,17
  r9 = uint64_t(int64_t(17));
  // li r8,5
  r8 = uint64_t(int64_t(5));
  // li r7,-1
  r7 = uint64_t(int64_t(-1));
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // stw r10,12(r11)
  schema::PageObject(uint32_t(r11)).set_step_bits(uint32_t(r10));
  // li r10,2
  r10 = uint64_t(int64_t(2));
  // stw r9,16(r11)
  schema::PageObject(uint32_t(r11)).set_queued_step_bits(uint32_t(r9));
  // stw r8,4(r11)
  schema::PageObject(uint32_t(r11)).set_next_page_bits(uint32_t(r8));
  // stw r7,0(r11)
  schema::PageObject(uint32_t(r11)).set_page_bits(uint32_t(r7));
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // lwz r11,24932(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24932);
  // stw r31,12(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_first_item_bits(uint32_t(r31));
  // stw r10,16(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_last_item_bits(uint32_t(r10));
  // stw r29,20(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_wraps_bits(uint32_t(r29));
  // stw r31,0(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_cursor_bits(uint32_t(r31));
  // stw r31,4(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_previous_bits(uint32_t(r31));
  // stw r31,8(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_moved_bits(uint32_t(r31));
  // stw r31,40(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_wrapped_bits(uint32_t(r31));
  // stw r31,48(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_visible_row_bits(uint32_t(r31));
  // stw r31,52(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_previous_row_bits(uint32_t(r31));
  // stw r31,36(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_side_bits(uint32_t(r31));
  // stw r31,64(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_player_bits(uint32_t(r31));
  // stw r31,24(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_up_down_locked_bits(uint32_t(r31));
  // stw r31,28(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_left_right_steps_bits(uint32_t(r31));
  // stw r31,32(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_shoulders_step_bits(uint32_t(r31));
  // bl 0x822606e8
  // (left out: dead in C++)
  f822606E8(r3);
  // li r3,6
  r3 = uint64_t(int64_t(6));
  // bl 0x822606e8
  // (left out: dead in C++)
  f822606E8(r3);
  // mr r11,r31
  r11 = r31;
  // lis r10,-32127
  r10 = uint64_t(int64_t(-2105475072));
  // stw r11,24860(r27)
  guest::StoreU32(uint32_t(r27) + 24860, uint32_t(r11));
  // stw r11,24852(r10)
  guest::StoreU32(uint32_t(r10) + 24852, uint32_t(r11));
  // b 0x8226d090
  goto loc_8226D090;
loc_8226CCC0:
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // lwz r11,27304(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 27304);
  // addi r11,r11,-4096
  r11 = uint64_t(int64_t(int64_t(r11) + -4096));
  // cmplwi cr6,r11,12
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 12, so);
  // bgt cr6,0x8226ceec
  if (cr6.gt) goto loc_8226CEEC;
  // lwz r11,9708(r30)
  r11 = guest::LoadU32(schema::NetMachine(uint32_t(r30)).unknown_9708_address());
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // addi r28,r11,30752
  r28 = uint64_t(int64_t(int64_t(r11) + 30752));
  // beq cr6,0x8226ccf4
  if (cr6.eq) goto loc_8226CCF4;
  // lwz r11,4(r28)
  r11 = guest::LoadU32(uint32_t(r28) + 4);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226cd08
  if (!cr6.eq) goto loc_8226CD08;
loc_8226CCF4:
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // bl 0x822606e8
  // (left out: dead in C++)
  f822606E8(r3);
  // li r3,6
  r3 = uint64_t(int64_t(6));
  // bl 0x822606e8
  // (left out: dead in C++)
  f822606E8(r3);
  // lwz r11,4(r28)
  r11 = guest::LoadU32(uint32_t(r28) + 4);
loc_8226CD08:
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // bne cr6,0x8226cddc
  if (!cr6.eq) goto loc_8226CDDC;
  // li r11,5
  r11 = uint64_t(int64_t(5));
  // stw r29,9664(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9664_address(), uint32_t(r29));
  // li r10,8
  r10 = uint64_t(int64_t(8));
  // stw r31,9668(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9668_address(), uint32_t(r31));
  // li r9,210
  r9 = uint64_t(int64_t(210));
  // li r8,221
  r8 = uint64_t(int64_t(221));
  // stw r11,9656(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9656_address(), uint32_t(r11));
  // li r11,220
  r11 = uint64_t(int64_t(220));
  // stw r10,9660(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9660_address(), uint32_t(r10));
  // stw r9,9672(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9672_address(), uint32_t(r9));
  // stw r8,9676(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9676_address(), uint32_t(r8));
  // stw r11,9680(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9680_address(), uint32_t(r11));
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // lwz r11,24928(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24928);
  // lwz r10,0(r11)
  r10 = schema::PageObject(uint32_t(r11)).page_bits();
  // cmpwi cr6,r10,4
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 4, so);
  // beq cr6,0x8226cd58
  if (cr6.eq) goto loc_8226CD58;
  // stw r10,8(r11)
  schema::PageObject(uint32_t(r11)).set_previous_page_bits(uint32_t(r10));
loc_8226CD58:
  // li r9,14
  r9 = uint64_t(int64_t(14));
  // li r10,4
  r10 = uint64_t(int64_t(4));
  // li r8,17
  r8 = uint64_t(int64_t(17));
  // li r7,-1
  r7 = uint64_t(int64_t(-1));
  // stw r9,12(r11)
  schema::PageObject(uint32_t(r11)).set_step_bits(uint32_t(r9));
  // lis r9,-32127
  r9 = uint64_t(int64_t(-2105475072));
  // stw r10,4(r11)
  schema::PageObject(uint32_t(r11)).set_next_page_bits(uint32_t(r10));
  // stw r8,16(r11)
  schema::PageObject(uint32_t(r11)).set_queued_step_bits(uint32_t(r8));
  // stw r7,0(r11)
  schema::PageObject(uint32_t(r11)).set_page_bits(uint32_t(r7));
  // lwz r11,24932(r9)
  r11 = guest::LoadU32(uint32_t(r9) + 24932);
  // stw r31,12(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_first_item_bits(uint32_t(r31));
  // stw r10,16(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_last_item_bits(uint32_t(r10));
  // stw r29,20(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_wraps_bits(uint32_t(r29));
  // stw r31,0(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_cursor_bits(uint32_t(r31));
  // stw r31,4(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_previous_bits(uint32_t(r31));
  // stw r31,8(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_moved_bits(uint32_t(r31));
  // stw r31,40(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_wrapped_bits(uint32_t(r31));
  // stw r31,48(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_visible_row_bits(uint32_t(r31));
  // stw r31,52(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_previous_row_bits(uint32_t(r31));
  // stw r31,36(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_side_bits(uint32_t(r31));
  // stw r31,64(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_player_bits(uint32_t(r31));
  // stw r31,24(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_up_down_locked_bits(uint32_t(r31));
  // stw r31,28(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_left_right_steps_bits(uint32_t(r31));
  // stw r31,32(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_shoulders_step_bits(uint32_t(r31));
  // lwz r11,9720(r30)
  r11 = guest::LoadU32(schema::NetMachine(uint32_t(r30)).unknown_9720_address());
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // lwz r11,24932(r9)
  r11 = guest::LoadU32(uint32_t(r9) + 24932);
  // lwz r10,0(r11)
  r10 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // stw r10,4(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_previous_bits(uint32_t(r10));
  // bne cr6,0x8226cee4
  if (!cr6.eq) goto loc_8226CEE4;
  // li r9,2
  r9 = uint64_t(int64_t(2));
  // stw r9,0(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_cursor_bits(uint32_t(r9));
  // b 0x8226d090
  goto loc_8226D090;
loc_8226CDDC:
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // stw r29,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r29));
  // stw r29,84(r1)
  guest::StoreU32(uint32_t(r1) + 84, uint32_t(r29));
  // addi r5,r1,80
  r5 = uint64_t(int64_t(int64_t(r1) + 80));
  // addi r4,r1,84
  r4 = uint64_t(int64_t(int64_t(r1) + 84));
  // lwz r3,23680(r11)
  r3 = guest::LoadU32(uint32_t(r11) + 23680);
  // lwz r11,0(r3)
  r11 = lifted::VtableWord(uint32_t(r3));
  // lwz r11,52(r11)
  r11 = guest::LoadU32(schema::AudioManagerVtable(uint32_t(r11)).stop_cue_address());
  // mtctr r11
  ctr = r11;
  // bctrl
  // (left out: dead in C++)
  { const lifted::Result o = lifted::Call(uint32_t(uint32_t(ctr)), LIFTED_ARGS(0x8226CE04, r31)); r3 = o.r3; f1 = o.f1; }
  // li r28,3
  r28 = uint64_t(int64_t(3));
  // addi r4,r1,88
  r4 = uint64_t(int64_t(int64_t(r1) + 88));
  // stw r29,92(r1)
  guest::StoreU32(uint32_t(r1) + 92, uint32_t(r29));
  // addi r3,r1,92
  r3 = uint64_t(int64_t(int64_t(r1) + 92));
  // stw r28,88(r1)
  guest::StoreU32(uint32_t(r1) + 88, uint32_t(r28));
  // bl 0x82175850
  // (left out: dead in C++)
  { const lifted::Result o = game::Sound::Play(LIFTED_ARGS(0x8226CE1C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,8
  r11 = uint64_t(int64_t(8));
  // stw r28,9656(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9656_address(), uint32_t(r28));
  // li r10,210
  r10 = uint64_t(int64_t(210));
  // stw r29,9664(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9664_address(), uint32_t(r29));
  // li r9,221
  r9 = uint64_t(int64_t(221));
  // stw r31,9668(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9668_address(), uint32_t(r31));
  // li r8,220
  r8 = uint64_t(int64_t(220));
  // stw r11,9660(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9660_address(), uint32_t(r11));
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // stw r10,9672(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9672_address(), uint32_t(r10));
  // stw r9,9676(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9676_address(), uint32_t(r9));
  // stw r8,9680(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9680_address(), uint32_t(r8));
  // lwz r11,24928(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24928);
  // lwz r10,0(r11)
  r10 = schema::PageObject(uint32_t(r11)).page_bits();
  // cmpwi cr6,r10,5
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 5, so);
  // beq cr6,0x8226ce60
  if (cr6.eq) goto loc_8226CE60;
  // stw r10,8(r11)
  schema::PageObject(uint32_t(r11)).set_previous_page_bits(uint32_t(r10));
loc_8226CE60:
  // li r10,16
  r10 = uint64_t(int64_t(16));
  // li r9,17
  r9 = uint64_t(int64_t(17));
  // li r8,5
  r8 = uint64_t(int64_t(5));
  // li r7,-1
  r7 = uint64_t(int64_t(-1));
  // li r6,2
  r6 = uint64_t(int64_t(2));
  // stw r10,12(r11)
  schema::PageObject(uint32_t(r11)).set_step_bits(uint32_t(r10));
  // lis r10,-32127
  r10 = uint64_t(int64_t(-2105475072));
  // stw r9,16(r11)
  schema::PageObject(uint32_t(r11)).set_queued_step_bits(uint32_t(r9));
  // stw r8,4(r11)
  schema::PageObject(uint32_t(r11)).set_next_page_bits(uint32_t(r8));
  // stw r7,0(r11)
  schema::PageObject(uint32_t(r11)).set_page_bits(uint32_t(r7));
  // lwz r11,24932(r10)
  r11 = guest::LoadU32(uint32_t(r10) + 24932);
  // stw r31,12(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_first_item_bits(uint32_t(r31));
  // stw r6,16(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_last_item_bits(uint32_t(r6));
  // stw r29,20(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_wraps_bits(uint32_t(r29));
  // stw r31,0(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_cursor_bits(uint32_t(r31));
  // stw r31,4(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_previous_bits(uint32_t(r31));
  // stw r31,8(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_moved_bits(uint32_t(r31));
  // stw r31,40(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_wrapped_bits(uint32_t(r31));
  // stw r31,48(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_visible_row_bits(uint32_t(r31));
  // stw r31,52(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_previous_row_bits(uint32_t(r31));
  // stw r31,36(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_side_bits(uint32_t(r31));
  // stw r31,64(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_player_bits(uint32_t(r31));
  // stw r31,24(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_up_down_locked_bits(uint32_t(r31));
  // stw r31,28(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_left_right_steps_bits(uint32_t(r31));
  // stw r31,32(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_shoulders_step_bits(uint32_t(r31));
  // lwz r11,9720(r30)
  r11 = guest::LoadU32(schema::NetMachine(uint32_t(r30)).unknown_9720_address());
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // lwz r11,24932(r10)
  r11 = guest::LoadU32(uint32_t(r10) + 24932);
  // lwz r10,0(r11)
  r10 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // stw r10,4(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_previous_bits(uint32_t(r10));
  // bne cr6,0x8226cee4
  if (!cr6.eq) goto loc_8226CEE4;
  // stw r29,0(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_cursor_bits(uint32_t(r29));
  // b 0x8226d090
  goto loc_8226D090;
loc_8226CEE4:
  // stw r31,0(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_cursor_bits(uint32_t(r31));
  // b 0x8226d090
  goto loc_8226D090;
loc_8226CEEC:
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // lwz r11,24852(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24852);
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // beq cr6,0x8226cfbc
  if (cr6.eq) goto loc_8226CFBC;
  // cmpwi cr6,r11,2
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 2, so);
  // bne cr6,0x8226d090
  if (!cr6.eq) goto loc_8226D090;
  // li r11,4
  r11 = uint64_t(int64_t(4));
  // stw r31,9664(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9664_address(), uint32_t(r31));
  // li r10,5
  r10 = uint64_t(int64_t(5));
  // stw r31,9668(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9668_address(), uint32_t(r31));
  // li r9,118
  r9 = uint64_t(int64_t(118));
  // li r8,77
  r8 = uint64_t(int64_t(77));
  // stw r11,9656(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9656_address(), uint32_t(r11));
  // li r11,76
  r11 = uint64_t(int64_t(76));
  // stw r10,9660(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9660_address(), uint32_t(r10));
  // stw r9,9672(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9672_address(), uint32_t(r9));
  // stw r8,9676(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9676_address(), uint32_t(r8));
  // stw r11,9680(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9680_address(), uint32_t(r11));
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // lwz r11,24928(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24928);
  // lwz r10,0(r11)
  r10 = schema::PageObject(uint32_t(r11)).page_bits();
  // cmpwi cr6,r10,1
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 1, so);
  // beq cr6,0x8226cf4c
  if (cr6.eq) goto loc_8226CF4C;
  // stw r10,8(r11)
  schema::PageObject(uint32_t(r11)).set_previous_page_bits(uint32_t(r10));
loc_8226CF4C:
  // li r10,25
  r10 = uint64_t(int64_t(25));
  // stw r29,16(r11)
  schema::PageObject(uint32_t(r11)).set_queued_step_bits(uint32_t(r29));
  // li r9,-1
  r9 = uint64_t(int64_t(-1));
  // stw r29,4(r11)
  schema::PageObject(uint32_t(r11)).set_next_page_bits(uint32_t(r29));
  // stw r10,12(r11)
  schema::PageObject(uint32_t(r11)).set_step_bits(uint32_t(r10));
  // li r10,3
  r10 = uint64_t(int64_t(3));
  // stw r9,0(r11)
  schema::PageObject(uint32_t(r11)).set_page_bits(uint32_t(r9));
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // li r9,6
  r9 = uint64_t(int64_t(6));
  // lwz r11,24932(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24932);
  // stw r31,12(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_first_item_bits(uint32_t(r31));
  // stw r10,16(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_last_item_bits(uint32_t(r10));
  // stw r29,20(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_wraps_bits(uint32_t(r29));
  // stw r31,0(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_cursor_bits(uint32_t(r31));
  // stw r31,4(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_previous_bits(uint32_t(r31));
  // stw r31,8(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_moved_bits(uint32_t(r31));
  // stw r31,40(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_wrapped_bits(uint32_t(r31));
  // stw r31,48(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_visible_row_bits(uint32_t(r31));
  // stw r31,52(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_previous_row_bits(uint32_t(r31));
  // stw r31,36(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_side_bits(uint32_t(r31));
  // stw r31,64(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_player_bits(uint32_t(r31));
  // stw r31,24(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_up_down_locked_bits(uint32_t(r31));
  // stw r31,28(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_left_right_steps_bits(uint32_t(r31));
  // stw r31,32(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_shoulders_step_bits(uint32_t(r31));
  // stw r9,9688(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9688_address(), uint32_t(r9));
  // stw r29,9692(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9692_address(), uint32_t(r29));
  // stw r31,9696(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9696_address(), uint32_t(r31));
  // b 0x8226d090
  goto loc_8226D090;
loc_8226CFBC:
  // li r11,59
  r11 = uint64_t(int64_t(59));
  // stw r31,9664(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9664_address(), uint32_t(r31));
  // li r10,4
  r10 = uint64_t(int64_t(4));
  // stw r31,9668(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9668_address(), uint32_t(r31));
  // li r9,18
  r9 = uint64_t(int64_t(18));
  // li r8,17
  r8 = uint64_t(int64_t(17));
  // stw r11,9672(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9672_address(), uint32_t(r11));
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // stw r10,9656(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9656_address(), uint32_t(r10));
  // stw r10,9660(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9660_address(), uint32_t(r10));
  // stw r9,9676(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9676_address(), uint32_t(r9));
  // stw r8,9680(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9680_address(), uint32_t(r8));
  // lwz r11,24928(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24928);
  // lwz r10,0(r11)
  r10 = schema::PageObject(uint32_t(r11)).page_bits();
  // cmpwi r10,0
  cr0 = lifted::Compare<int32_t>(int32_t(r10), 0, so);
  // beq 0x8226d000
  if (cr0.eq) goto loc_8226D000;
  // stw r10,8(r11)
  schema::PageObject(uint32_t(r11)).set_previous_page_bits(uint32_t(r10));
loc_8226D000:
  // li r10,-1
  r10 = uint64_t(int64_t(-1));
  // stw r31,12(r11)
  schema::PageObject(uint32_t(r11)).set_step_bits(uint32_t(r31));
  // stw r29,16(r11)
  schema::PageObject(uint32_t(r11)).set_queued_step_bits(uint32_t(r29));
  // li r28,3
  r28 = uint64_t(int64_t(3));
  // stw r31,4(r11)
  schema::PageObject(uint32_t(r11)).set_next_page_bits(uint32_t(r31));
  // stw r10,0(r11)
  schema::PageObject(uint32_t(r11)).set_page_bits(uint32_t(r10));
  // lis r10,-32127
  r10 = uint64_t(int64_t(-2105475072));
  // lwz r11,24932(r10)
  r11 = guest::LoadU32(uint32_t(r10) + 24932);
  // stw r31,12(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_first_item_bits(uint32_t(r31));
  // stw r28,16(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_last_item_bits(uint32_t(r28));
  // stw r29,20(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_wraps_bits(uint32_t(r29));
  // stw r31,0(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_cursor_bits(uint32_t(r31));
  // stw r31,4(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_previous_bits(uint32_t(r31));
  // stw r31,8(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_moved_bits(uint32_t(r31));
  // stw r31,40(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_wrapped_bits(uint32_t(r31));
  // stw r31,48(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_visible_row_bits(uint32_t(r31));
  // stw r31,52(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_previous_row_bits(uint32_t(r31));
  // stw r31,36(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_side_bits(uint32_t(r31));
  // stw r31,64(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_player_bits(uint32_t(r31));
  // stw r31,24(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_up_down_locked_bits(uint32_t(r31));
  // stw r31,28(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_left_right_steps_bits(uint32_t(r31));
  // stw r31,32(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_shoulders_step_bits(uint32_t(r31));
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // lwz r11,24848(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24848);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // lwz r11,24932(r10)
  r11 = guest::LoadU32(uint32_t(r10) + 24932);
  // lwz r10,0(r11)
  r10 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // stw r10,4(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_previous_bits(uint32_t(r10));
  // bne cr6,0x8226d07c
  if (!cr6.eq) goto loc_8226D07C;
  // stw r31,0(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_cursor_bits(uint32_t(r31));
  // b 0x8226d080
  goto loc_8226D080;
loc_8226D07C:
  // stw r29,0(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_cursor_bits(uint32_t(r29));
loc_8226D080:
  // li r11,6
  r11 = uint64_t(int64_t(6));
  // stw r31,9684(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9684_address(), uint32_t(r31));
  // stw r28,9692(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9692_address(), uint32_t(r28));
  // stw r11,9688(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9688_address(), uint32_t(r11));
loc_8226D090:
  // stw r31,9720(r30)
  guest::StoreU32(schema::NetMachine(uint32_t(r30)).unknown_9720_address(), uint32_t(r31));
  // addi r1,r1,144
  r1 = uint64_t(int64_t(int64_t(r1) + 144));
  // b 0x825a6ed4
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226D0A0: lifted from generated/ by lift.py.
lifted::Result f8226D0A0(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, double f1) {
  ITC_NATIVE_RUNNING("sub_8226D0A0 (lifted)");
  uint64_t r0 = 0, r4 = 0, r5 = 0, r10 = 0, r11 = 0, r12 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0, ctr = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e84
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-176(r1)
  ea = -176 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // mr r30,r3
  r30 = r3;
  // lwz r11,9624(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 9624);
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // beq cr6,0x8226d784
  if (cr6.eq) goto loc_8226D784;
  // lwz r11,9632(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 9632);
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // beq cr6,0x8226d784
  if (cr6.eq) goto loc_8226D784;
  // lwz r11,9628(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 9628);
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // beq cr6,0x8226d784
  if (cr6.eq) goto loc_8226D784;
  // lwz r11,9636(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 9636);
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // beq cr6,0x8226d784
  if (cr6.eq) goto loc_8226D784;
  // lwz r11,9652(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 9652);
  // li r31,0
  r31 = uint64_t(int64_t(0));
  // li r27,1
  r27 = uint64_t(int64_t(1));
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // bne cr6,0x8226d60c
  if (!cr6.eq) goto loc_8226D60C;
  // lis r29,-32127
  r29 = uint64_t(int64_t(-2105475072));
  // lwz r11,24928(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 24928);
  // lwz r10,0(r11)
  r10 = schema::PageObject(uint32_t(r11)).page_bits();
  // addi r10,r10,-3
  r10 = uint64_t(int64_t(int64_t(r10) + -3));
  // cmplwi cr6,r10,14
  cr6 = lifted::Compare<uint32_t>(uint32_t(r10), 14, so);
  // bgt cr6,0x8226d778
  if (cr6.gt) goto loc_8226D778;
  // lis r12,-32255
  r12 = uint64_t(int64_t(-2113863680));
  // addi r12,r12,6216
  r12 = uint64_t(int64_t(int64_t(r12) + 6216));
  // rlwinm r0,r10,1,0,30
  r0 = __builtin_rotateleft64(uint32_t(r10) | (r10 << 32), 1) & 0xFFFFFFFE;
  // lhzx r0,r12,r0
  r0 = guest::LoadU16(uint32_t(r12) + uint32_t(r0));
  // lis r12,-32217
  r12 = uint64_t(int64_t(-2111373312));
  // addi r12,r12,-11980
  r12 = uint64_t(int64_t(int64_t(r12) + -11980));
  // add r12,r12,r0
  r12 = r12 + r0;
  // mtctr r12
  ctr = r12;
  // bctr
  switch (uint32_t(r10)) {
  case 0:
  goto loc_8226D300;
  case 1:
  goto loc_8226D3B8;
  case 2:
  goto loc_8226D3B8;
  case 3:
  goto loc_8226D778;
  case 4:
  goto loc_8226D778;
  case 5:
  goto loc_frag_8226D134;
  return {r3, f1};
  case 6:
  goto loc_8226D218;
  case 7:
  goto loc_8226D318;
  case 8:
  goto loc_8226D778;
  case 9:
  goto loc_8226D778;
  case 10:
  goto loc_8226D778;
  case 11:
  goto loc_8226D400;
  case 12:
  goto loc_8226D42C;
  case 13:
  goto loc_8226D524;
  case 14:
  goto loc_8226D544;
  default:
  std::abort();
  }
loc_8226D210:
  // stw r31,9712(r30)
  guest::StoreU32(uint32_t(r30) + 9712, uint32_t(r31));
  // b 0x8226d778
  goto loc_8226D778;
loc_8226D218:
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // stw r27,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r27));
  // stw r27,84(r1)
  guest::StoreU32(uint32_t(r1) + 84, uint32_t(r27));
  // addi r5,r1,80
  r5 = uint64_t(int64_t(int64_t(r1) + 80));
  // addi r4,r1,84
  r4 = uint64_t(int64_t(int64_t(r1) + 84));
  // lwz r3,23680(r11)
  r3 = guest::LoadU32(uint32_t(r11) + 23680);
  // lwz r11,0(r3)
  r11 = lifted::VtableWord(uint32_t(r3));
  // lwz r11,52(r11)
  r11 = guest::LoadU32(schema::AudioManagerVtable(uint32_t(r11)).stop_cue_address());
  // mtctr r11
  ctr = r11;
  // bctrl
  // (left out: dead in C++)
  { const lifted::Result o = lifted::Call(uint32_t(uint32_t(ctr)), LIFTED_ARGS(0x8226D240, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,3
  r11 = uint64_t(int64_t(3));
  // addi r4,r1,88
  r4 = uint64_t(int64_t(int64_t(r1) + 88));
  // stw r27,92(r1)
  guest::StoreU32(uint32_t(r1) + 92, uint32_t(r27));
  // addi r3,r1,92
  r3 = uint64_t(int64_t(int64_t(r1) + 92));
  // stw r11,88(r1)
  guest::StoreU32(uint32_t(r1) + 88, uint32_t(r11));
  // bl 0x82175850
  // (left out: dead in C++)
  { const lifted::Result o = game::Sound::Play(LIFTED_ARGS(0x8226D258, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,5
  r11 = uint64_t(int64_t(5));
  // stw r31,9708(r30)
  guest::StoreU32(uint32_t(r30) + 9708, uint32_t(r31));
  // li r10,8
  r10 = uint64_t(int64_t(8));
  // stw r27,9664(r30)
  guest::StoreU32(uint32_t(r30) + 9664, uint32_t(r27));
  // li r9,210
  r9 = uint64_t(int64_t(210));
  // stw r31,9668(r30)
  guest::StoreU32(uint32_t(r30) + 9668, uint32_t(r31));
  // li r8,221
  r8 = uint64_t(int64_t(221));
  // stw r11,9656(r30)
  guest::StoreU32(uint32_t(r30) + 9656, uint32_t(r11));
  // li r11,220
  r11 = uint64_t(int64_t(220));
  // stw r10,9660(r30)
  guest::StoreU32(uint32_t(r30) + 9660, uint32_t(r10));
  // stw r9,9672(r30)
  guest::StoreU32(uint32_t(r30) + 9672, uint32_t(r9));
  // stw r8,9676(r30)
  guest::StoreU32(uint32_t(r30) + 9676, uint32_t(r8));
  // stw r11,9680(r30)
  guest::StoreU32(uint32_t(r30) + 9680, uint32_t(r11));
  // lwz r11,24928(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 24928);
  // lwz r10,0(r11)
  r10 = schema::PageObject(uint32_t(r11)).page_bits();
  // cmpwi cr6,r10,4
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 4, so);
  // beq cr6,0x8226d2a0
  if (cr6.eq) goto loc_8226D2A0;
  // stw r10,8(r11)
  schema::PageObject(uint32_t(r11)).set_previous_page_bits(uint32_t(r10));
loc_8226D2A0:
  // li r9,13
  r9 = uint64_t(int64_t(13));
  // li r8,17
  r8 = uint64_t(int64_t(17));
  // li r10,4
  r10 = uint64_t(int64_t(4));
  // stw r9,12(r11)
  schema::PageObject(uint32_t(r11)).set_step_bits(uint32_t(r9));
  // stw r8,16(r11)
  schema::PageObject(uint32_t(r11)).set_queued_step_bits(uint32_t(r8));
  // stw r10,4(r11)
  schema::PageObject(uint32_t(r11)).set_next_page_bits(uint32_t(r10));
loc_8226D2B8:
  // li r7,-1
  r7 = uint64_t(int64_t(-1));
  // stw r7,0(r11)
  schema::PageObject(uint32_t(r11)).set_page_bits(uint32_t(r7));
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // lwz r11,24932(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24932);
  // stw r31,12(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_first_item_bits(uint32_t(r31));
  // stw r27,20(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_wraps_bits(uint32_t(r27));
  // stw r31,0(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_cursor_bits(uint32_t(r31));
  // stw r31,4(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_previous_bits(uint32_t(r31));
  // stw r31,8(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_moved_bits(uint32_t(r31));
  // stw r31,40(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_wrapped_bits(uint32_t(r31));
  // stw r31,48(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_visible_row_bits(uint32_t(r31));
  // stw r31,52(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_previous_row_bits(uint32_t(r31));
  // stw r31,36(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_side_bits(uint32_t(r31));
  // stw r31,64(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_player_bits(uint32_t(r31));
  // stw r31,24(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_up_down_locked_bits(uint32_t(r31));
  // stw r31,28(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_left_right_steps_bits(uint32_t(r31));
  // stw r31,32(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_shoulders_step_bits(uint32_t(r31));
  // b 0x8226d774
  goto loc_8226D774;
loc_8226D300:
  // lwz r10,0(r11)
  r10 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // cmpwi cr6,r10,13
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 13, so);
  // beq cr6,0x8226d310
  if (cr6.eq) goto loc_8226D310;
  // stw r10,8(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_moved_bits(uint32_t(r10));
loc_8226D310:
  // li r9,13
  r9 = uint64_t(int64_t(13));
  // b 0x8226d768
  goto loc_8226D768;
loc_8226D318:
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // stw r27,96(r1)
  guest::StoreU32(uint32_t(r1) + 96, uint32_t(r27));
  // stw r27,100(r1)
  guest::StoreU32(uint32_t(r1) + 100, uint32_t(r27));
  // addi r5,r1,96
  r5 = uint64_t(int64_t(int64_t(r1) + 96));
  // addi r4,r1,100
  r4 = uint64_t(int64_t(int64_t(r1) + 100));
  // lwz r3,23680(r11)
  r3 = guest::LoadU32(uint32_t(r11) + 23680);
  // lwz r11,0(r3)
  r11 = lifted::VtableWord(uint32_t(r3));
  // lwz r11,52(r11)
  r11 = guest::LoadU32(schema::AudioManagerVtable(uint32_t(r11)).stop_cue_address());
  // mtctr r11
  ctr = r11;
  // bctrl
  // (left out: dead in C++)
  { const lifted::Result o = lifted::Call(uint32_t(uint32_t(ctr)), LIFTED_ARGS(0x8226D340, r31)); r3 = o.r3; f1 = o.f1; }
  // li r28,3
  r28 = uint64_t(int64_t(3));
  // addi r4,r1,104
  r4 = uint64_t(int64_t(int64_t(r1) + 104));
  // stw r27,108(r1)
  guest::StoreU32(uint32_t(r1) + 108, uint32_t(r27));
  // addi r3,r1,108
  r3 = uint64_t(int64_t(int64_t(r1) + 108));
  // stw r28,104(r1)
  guest::StoreU32(uint32_t(r1) + 104, uint32_t(r28));
  // bl 0x82175850
  // (left out: dead in C++)
  { const lifted::Result o = game::Sound::Play(LIFTED_ARGS(0x8226D358, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,8
  r11 = uint64_t(int64_t(8));
  // stw r28,9656(r30)
  guest::StoreU32(uint32_t(r30) + 9656, uint32_t(r28));
  // li r10,210
  r10 = uint64_t(int64_t(210));
  // stw r27,9664(r30)
  guest::StoreU32(uint32_t(r30) + 9664, uint32_t(r27));
  // li r9,221
  r9 = uint64_t(int64_t(221));
  // stw r31,9668(r30)
  guest::StoreU32(uint32_t(r30) + 9668, uint32_t(r31));
  // li r8,220
  r8 = uint64_t(int64_t(220));
  // stw r11,9660(r30)
  guest::StoreU32(uint32_t(r30) + 9660, uint32_t(r11));
  // stw r10,9672(r30)
  guest::StoreU32(uint32_t(r30) + 9672, uint32_t(r10));
  // stw r9,9676(r30)
  guest::StoreU32(uint32_t(r30) + 9676, uint32_t(r9));
  // stw r8,9680(r30)
  guest::StoreU32(uint32_t(r30) + 9680, uint32_t(r8));
  // lwz r11,24928(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 24928);
  // lwz r10,0(r11)
  r10 = schema::PageObject(uint32_t(r11)).page_bits();
  // cmpwi cr6,r10,5
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 5, so);
  // beq cr6,0x8226d398
  if (cr6.eq) goto loc_8226D398;
  // stw r10,8(r11)
  schema::PageObject(uint32_t(r11)).set_previous_page_bits(uint32_t(r10));
loc_8226D398:
  // li r10,15
  r10 = uint64_t(int64_t(15));
  // li r9,17
  r9 = uint64_t(int64_t(17));
  // li r8,5
  r8 = uint64_t(int64_t(5));
  // stw r10,12(r11)
  schema::PageObject(uint32_t(r11)).set_step_bits(uint32_t(r10));
  // li r10,2
  r10 = uint64_t(int64_t(2));
  // stw r9,16(r11)
  schema::PageObject(uint32_t(r11)).set_queued_step_bits(uint32_t(r9));
  // stw r8,4(r11)
  schema::PageObject(uint32_t(r11)).set_next_page_bits(uint32_t(r8));
  // b 0x8226d2b8
  goto loc_8226D2B8;
loc_8226D3B8:
  // li r11,3
  r11 = uint64_t(int64_t(3));
  // stw r27,116(r1)
  guest::StoreU32(uint32_t(r1) + 116, uint32_t(r27));
  // addi r5,r1,112
  r5 = uint64_t(int64_t(int64_t(r1) + 112));
  // addi r4,r1,116
  r4 = uint64_t(int64_t(int64_t(r1) + 116));
  // stw r11,112(r1)
  guest::StoreU32(uint32_t(r1) + 112, uint32_t(r11));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // lwz r3,23680(r11)
  r3 = guest::LoadU32(uint32_t(r11) + 23680);
  // lwz r11,0(r3)
  r11 = lifted::VtableWord(uint32_t(r3));
  // lwz r11,52(r11)
  r11 = guest::LoadU32(schema::AudioManagerVtable(uint32_t(r11)).stop_cue_address());
  // mtctr r11
  ctr = r11;
  // bctrl
  // (left out: dead in C++)
  { const lifted::Result o = lifted::Call(uint32_t(uint32_t(ctr)), LIFTED_ARGS(0x8226D3E4, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r4,r1,120
  r4 = uint64_t(int64_t(int64_t(r1) + 120));
  // addi r3,r1,124
  r3 = uint64_t(int64_t(int64_t(r1) + 124));
  // stw r27,120(r1)
  guest::StoreU32(uint32_t(r1) + 120, uint32_t(r27));
  // stw r27,124(r1)
  guest::StoreU32(uint32_t(r1) + 124, uint32_t(r27));
  // bl 0x82175850
  // (left out: dead in C++)
  { const lifted::Result o = game::Sound::Play(LIFTED_ARGS(0x8226D3F8, r31)); r3 = o.r3; f1 = o.f1; }
  // bl 0x82260800
  // (left out: dead in C++)
  { const lifted::Result o = f82260800(r1, r13, r5, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24928(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 24928);
loc_8226D400:
  // lwz r10,0(r11)
  r10 = schema::PageObject(uint32_t(r11)).page_bits();
  // cmpwi cr6,r10,19
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 19, so);
  // beq cr6,0x8226d410
  if (cr6.eq) goto loc_8226D410;
  // stw r10,8(r11)
  schema::PageObject(uint32_t(r11)).set_previous_page_bits(uint32_t(r10));
loc_8226D410:
  // li r9,28
  r9 = uint64_t(int64_t(28));
  // li r8,19
  r8 = uint64_t(int64_t(19));
  // li r10,-1
  r10 = uint64_t(int64_t(-1));
  // stw r9,12(r11)
  schema::PageObject(uint32_t(r11)).set_step_bits(uint32_t(r9));
  // stw r8,4(r11)
  schema::PageObject(uint32_t(r11)).set_next_page_bits(uint32_t(r8));
  // stw r10,0(r11)
  schema::PageObject(uint32_t(r11)).set_page_bits(uint32_t(r10));
  // b 0x8226d774
  goto loc_8226D774;
loc_8226D42C:
  // lwz r10,9712(r30)
  r10 = guest::LoadU32(uint32_t(r30) + 9712);
  // cmpwi cr6,r10,0
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 0, so);
  // bne cr6,0x8226d45c
  if (!cr6.eq) goto loc_8226D45C;
  // lwz r10,0(r11)
  r10 = schema::PageObject(uint32_t(r11)).page_bits();
  // cmpwi r10,0
  cr0 = lifted::Compare<int32_t>(int32_t(r10), 0, so);
  // beq 0x8226d448
  if (cr0.eq) goto loc_8226D448;
  // stw r10,8(r11)
  schema::PageObject(uint32_t(r11)).set_previous_page_bits(uint32_t(r10));
loc_8226D448:
  // li r10,-1
  r10 = uint64_t(int64_t(-1));
  // stw r31,0(r11)
  schema::PageObject(uint32_t(r11)).set_page_bits(uint32_t(r31));
  // stw r10,12(r11)
  schema::PageObject(uint32_t(r11)).set_step_bits(uint32_t(r10));
  // stw r10,16(r11)
  schema::PageObject(uint32_t(r11)).set_queued_step_bits(uint32_t(r10));
  // b 0x8226d210
  goto loc_8226D210;
loc_8226D45C:
  // li r10,4
  r10 = uint64_t(int64_t(4));
  // stw r31,9664(r30)
  guest::StoreU32(uint32_t(r30) + 9664, uint32_t(r31));
  // li r11,59
  r11 = uint64_t(int64_t(59));
  // stw r31,9668(r30)
  guest::StoreU32(uint32_t(r30) + 9668, uint32_t(r31));
  // li r9,18
  r9 = uint64_t(int64_t(18));
  // li r8,17
  r8 = uint64_t(int64_t(17));
  // stw r10,9656(r30)
  guest::StoreU32(uint32_t(r30) + 9656, uint32_t(r10));
  // stw r10,9660(r30)
  guest::StoreU32(uint32_t(r30) + 9660, uint32_t(r10));
  // stw r11,9672(r30)
  guest::StoreU32(uint32_t(r30) + 9672, uint32_t(r11));
  // stw r9,9676(r30)
  guest::StoreU32(uint32_t(r30) + 9676, uint32_t(r9));
  // stw r8,9680(r30)
  guest::StoreU32(uint32_t(r30) + 9680, uint32_t(r8));
  // lwz r11,24928(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 24928);
  // lwz r10,0(r11)
  r10 = schema::PageObject(uint32_t(r11)).page_bits();
  // cmpwi r10,0
  cr0 = lifted::Compare<int32_t>(int32_t(r10), 0, so);
  // beq 0x8226d49c
  if (cr0.eq) goto loc_8226D49C;
  // stw r10,8(r11)
  schema::PageObject(uint32_t(r11)).set_previous_page_bits(uint32_t(r10));
loc_8226D49C:
  // li r10,11
  r10 = uint64_t(int64_t(11));
  // stw r27,16(r11)
  schema::PageObject(uint32_t(r11)).set_queued_step_bits(uint32_t(r27));
  // li r9,-1
  r9 = uint64_t(int64_t(-1));
  // stw r31,4(r11)
  schema::PageObject(uint32_t(r11)).set_next_page_bits(uint32_t(r31));
  // li r8,3
  r8 = uint64_t(int64_t(3));
  // stw r10,12(r11)
  schema::PageObject(uint32_t(r11)).set_step_bits(uint32_t(r10));
  // lis r10,-32127
  r10 = uint64_t(int64_t(-2105475072));
  // stw r9,0(r11)
  schema::PageObject(uint32_t(r11)).set_page_bits(uint32_t(r9));
  // lwz r11,24932(r10)
  r11 = guest::LoadU32(uint32_t(r10) + 24932);
  // stw r31,12(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_first_item_bits(uint32_t(r31));
  // stw r8,16(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_last_item_bits(uint32_t(r8));
  // stw r27,20(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_wraps_bits(uint32_t(r27));
  // stw r31,0(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_cursor_bits(uint32_t(r31));
  // stw r31,4(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_previous_bits(uint32_t(r31));
  // stw r31,8(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_moved_bits(uint32_t(r31));
  // stw r31,40(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_wrapped_bits(uint32_t(r31));
  // stw r31,48(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_visible_row_bits(uint32_t(r31));
  // stw r31,52(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_previous_row_bits(uint32_t(r31));
  // stw r31,36(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_side_bits(uint32_t(r31));
  // stw r31,64(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_player_bits(uint32_t(r31));
  // stw r31,24(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_up_down_locked_bits(uint32_t(r31));
  // stw r31,28(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_left_right_steps_bits(uint32_t(r31));
  // stw r31,32(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_shoulders_step_bits(uint32_t(r31));
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // lwz r11,24848(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24848);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // lwz r11,24932(r10)
  r11 = guest::LoadU32(uint32_t(r10) + 24932);
  // lwz r10,0(r11)
  r10 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // stw r10,4(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_previous_bits(uint32_t(r10));
  // bne cr6,0x8226d51c
  if (!cr6.eq) goto loc_8226D51C;
  // stw r31,0(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_cursor_bits(uint32_t(r31));
  // b 0x8226d210
  goto loc_8226D210;
loc_8226D51C:
  // stw r27,0(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_cursor_bits(uint32_t(r27));
  // b 0x8226d210
  goto loc_8226D210;
loc_8226D524:
  // lwz r10,0(r11)
  r10 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // cmpwi cr6,r10,1
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 1, so);
  // beq cr6,0x8226d534
  if (cr6.eq) goto loc_8226D534;
  // stw r10,8(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_moved_bits(uint32_t(r10));
loc_8226D534:
  // li r10,-1
  r10 = uint64_t(int64_t(-1));
  // stw r27,0(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_cursor_bits(uint32_t(r27));
  // stw r10,12(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_first_item_bits(uint32_t(r10));
  // b 0x8226d774
  goto loc_8226D774;
loc_8226D544:
  // li r10,4
  r10 = uint64_t(int64_t(4));
  // stw r31,9664(r30)
  guest::StoreU32(uint32_t(r30) + 9664, uint32_t(r31));
  // li r11,59
  r11 = uint64_t(int64_t(59));
  // stw r31,9668(r30)
  guest::StoreU32(uint32_t(r30) + 9668, uint32_t(r31));
  // li r9,18
  r9 = uint64_t(int64_t(18));
  // li r8,17
  r8 = uint64_t(int64_t(17));
  // stw r10,9656(r30)
  guest::StoreU32(uint32_t(r30) + 9656, uint32_t(r10));
  // stw r10,9660(r30)
  guest::StoreU32(uint32_t(r30) + 9660, uint32_t(r10));
  // stw r11,9672(r30)
  guest::StoreU32(uint32_t(r30) + 9672, uint32_t(r11));
  // stw r9,9676(r30)
  guest::StoreU32(uint32_t(r30) + 9676, uint32_t(r9));
  // stw r8,9680(r30)
  guest::StoreU32(uint32_t(r30) + 9680, uint32_t(r8));
  // lwz r11,24928(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 24928);
  // lwz r10,0(r11)
  r10 = schema::PageObject(uint32_t(r11)).page_bits();
  // cmpwi r10,0
  cr0 = lifted::Compare<int32_t>(int32_t(r10), 0, so);
  // beq 0x8226d584
  if (cr0.eq) goto loc_8226D584;
  // stw r10,8(r11)
  schema::PageObject(uint32_t(r11)).set_previous_page_bits(uint32_t(r10));
loc_8226D584:
  // li r10,11
  r10 = uint64_t(int64_t(11));
  // stw r27,16(r11)
  schema::PageObject(uint32_t(r11)).set_queued_step_bits(uint32_t(r27));
  // li r9,-1
  r9 = uint64_t(int64_t(-1));
  // stw r31,4(r11)
  schema::PageObject(uint32_t(r11)).set_next_page_bits(uint32_t(r31));
  // li r8,3
  r8 = uint64_t(int64_t(3));
  // stw r10,12(r11)
  schema::PageObject(uint32_t(r11)).set_step_bits(uint32_t(r10));
  // lis r10,-32127
  r10 = uint64_t(int64_t(-2105475072));
  // stw r9,0(r11)
  schema::PageObject(uint32_t(r11)).set_page_bits(uint32_t(r9));
  // lwz r11,24932(r10)
  r11 = guest::LoadU32(uint32_t(r10) + 24932);
  // stw r31,12(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_first_item_bits(uint32_t(r31));
  // stw r8,16(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_last_item_bits(uint32_t(r8));
  // stw r27,20(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_wraps_bits(uint32_t(r27));
  // stw r31,0(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_cursor_bits(uint32_t(r31));
  // stw r31,4(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_previous_bits(uint32_t(r31));
  // stw r31,8(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_moved_bits(uint32_t(r31));
  // stw r31,40(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_wrapped_bits(uint32_t(r31));
  // stw r31,48(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_visible_row_bits(uint32_t(r31));
  // stw r31,52(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_previous_row_bits(uint32_t(r31));
  // stw r31,36(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_side_bits(uint32_t(r31));
  // stw r31,64(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_player_bits(uint32_t(r31));
  // stw r31,24(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_up_down_locked_bits(uint32_t(r31));
  // stw r31,28(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_left_right_steps_bits(uint32_t(r31));
  // stw r31,32(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_shoulders_step_bits(uint32_t(r31));
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // lwz r11,24848(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24848);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // lwz r11,24932(r10)
  r11 = guest::LoadU32(uint32_t(r10) + 24932);
  // lwz r10,0(r11)
  r10 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // stw r10,4(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_previous_bits(uint32_t(r10));
  // bne cr6,0x8226d604
  if (!cr6.eq) goto loc_8226D604;
  // stw r31,0(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_cursor_bits(uint32_t(r31));
  // b 0x8226d778
  goto loc_8226D778;
loc_8226D604:
  // stw r27,0(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_cursor_bits(uint32_t(r27));
  // b 0x8226d778
  goto loc_8226D778;
loc_8226D60C:
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // lwz r11,24928(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24928);
  // lwz r10,0(r11)
  r10 = schema::PageObject(uint32_t(r11)).page_bits();
  // addi r10,r10,-3
  r10 = uint64_t(int64_t(int64_t(r10) + -3));
  // cmplwi cr6,r10,11
  cr6 = lifted::Compare<uint32_t>(uint32_t(r10), 11, so);
  // bgt cr6,0x8226d778
  if (cr6.gt) goto loc_8226D778;
  // lis r12,-32255
  r12 = uint64_t(int64_t(-2113863680));
  // addi r12,r12,6200
  r12 = uint64_t(int64_t(int64_t(r12) + 6200));
  // lbzx r0,r12,r10
  r0 = guest::LoadU8(uint32_t(r12) + uint32_t(r10));
  // rlwinm r0,r0,2,0,29
  r0 = __builtin_rotateleft64(uint32_t(r0) | (r0 << 32), 2) & 0xFFFFFFFC;
  // lis r12,-32217
  r12 = uint64_t(int64_t(-2111373312));
  // addi r12,r12,-10676
  r12 = uint64_t(int64_t(int64_t(r12) + -10676));
  // add r12,r12,r0
  r12 = r12 + r0;
  // mtctr r12
  ctr = r12;
  // bctr
  switch (uint32_t(r10)) {
  case 0:
  goto loc_8226D6B8;
  case 1:
  goto loc_frag_8226D64C;
  return {r3, f1};
  case 2:
  goto loc_8226D664;
  case 3:
  goto loc_8226D778;
  case 4:
  goto loc_8226D688;
  case 5:
  goto loc_8226D670;
  case 6:
  goto loc_8226D688;
  case 7:
  goto loc_8226D6A0;
  case 8:
  goto loc_8226D778;
  case 9:
  goto loc_8226D778;
  case 10:
  goto loc_8226D778;
  case 11:
  goto loc_8226D754;
  default:
  std::abort();
  }
loc_8226D664:
  // mr r3,r30
  r3 = r30;
  // bl 0x82270bf8
  // (left out: dead in C++)
  r3 = f82270BF8(r1, r13);
  // b 0x8226d778
  goto loc_8226D778;
loc_8226D670:
  // lwz r10,0(r11)
  r10 = guest::LoadU32(uint32_t(r11) + 0);
  // cmpwi cr6,r10,15
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 15, so);
  // beq cr6,0x8226d680
  if (cr6.eq) goto loc_8226D680;
  // stw r10,8(r11)
  guest::StoreU32(uint32_t(r11) + 8, uint32_t(r10));
loc_8226D680:
  // li r9,15
  r9 = uint64_t(int64_t(15));
  // b 0x8226d768
  goto loc_8226D768;
loc_8226D688:
  // lwz r10,0(r11)
  r10 = guest::LoadU32(uint32_t(r11) + 0);
  // cmpwi cr6,r10,16
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 16, so);
  // beq cr6,0x8226d698
  if (cr6.eq) goto loc_8226D698;
  // stw r10,8(r11)
  guest::StoreU32(uint32_t(r11) + 8, uint32_t(r10));
loc_8226D698:
  // li r9,16
  r9 = uint64_t(int64_t(16));
  // b 0x8226d768
  goto loc_8226D768;
loc_8226D6A0:
  // lwz r10,0(r11)
  r10 = guest::LoadU32(uint32_t(r11) + 0);
  // cmpwi cr6,r10,17
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 17, so);
  // beq cr6,0x8226d6b0
  if (cr6.eq) goto loc_8226D6B0;
  // stw r10,8(r11)
  guest::StoreU32(uint32_t(r11) + 8, uint32_t(r10));
loc_8226D6B0:
  // li r9,17
  r9 = uint64_t(int64_t(17));
  // b 0x8226d768
  goto loc_8226D768;
loc_8226D6B8:
  // lwz r11,9704(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 9704);
  // addi r9,r11,-1
  r9 = uint64_t(int64_t(int64_t(r11) + -1));
  // cmpwi cr6,r11,7
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 7, so);
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // addi r10,r11,24932
  r10 = uint64_t(int64_t(int64_t(r11) + 24932));
  // lwz r11,0(r10)
  r11 = guest::LoadU32(uint32_t(r10) + 0);
  // stw r31,12(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_first_item_bits(uint32_t(r31));
  // stw r31,20(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_wraps_bits(uint32_t(r31));
  // stw r31,0(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_cursor_bits(uint32_t(r31));
  // stw r31,4(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_previous_bits(uint32_t(r31));
  // stw r31,8(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_moved_bits(uint32_t(r31));
  // stw r9,16(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_last_item_bits(uint32_t(r9));
  // stw r31,36(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_side_bits(uint32_t(r31));
  // stw r31,64(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_player_bits(uint32_t(r31));
  // stw r31,24(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_up_down_locked_bits(uint32_t(r31));
  // stw r31,28(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_left_right_steps_bits(uint32_t(r31));
  // ble cr6,0x8226d710
  if (!cr6.gt) goto loc_8226D710;
  // li r8,7
  r8 = uint64_t(int64_t(7));
  // stw r31,44(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_list_wrapped_bits(uint32_t(r31));
  // stw r31,56(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_first_row_bits(uint32_t(r31));
  // stw r8,60(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_rows_shown_bits(uint32_t(r8));
  // b 0x8226d720
  goto loc_8226D720;
loc_8226D710:
  // stw r31,40(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_wrapped_bits(uint32_t(r31));
  // stw r31,48(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_visible_row_bits(uint32_t(r31));
  // stw r31,52(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_previous_row_bits(uint32_t(r31));
  // stw r31,32(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_shoulders_step_bits(uint32_t(r31));
loc_8226D720:
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // lwz r9,24896(r11)
  r9 = guest::LoadU32(uint32_t(r11) + 24896);
  // lwz r11,0(r10)
  r11 = guest::LoadU32(uint32_t(r10) + 0);
  // lwz r8,0(r11)
  r8 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // stw r9,0(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_cursor_bits(uint32_t(r9));
  // stw r8,4(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_previous_bits(uint32_t(r8));
  // lwz r9,9640(r30)
  r9 = guest::LoadU32(uint32_t(r30) + 9640);
  // lwz r11,0(r10)
  r11 = guest::LoadU32(uint32_t(r10) + 0);
  // stw r9,48(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_visible_row_bits(uint32_t(r9));
  // lwz r9,9640(r30)
  r9 = guest::LoadU32(uint32_t(r30) + 9640);
  // lwz r11,0(r10)
  r11 = guest::LoadU32(uint32_t(r10) + 0);
  // stw r9,52(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_previous_row_bits(uint32_t(r9));
  // b 0x8226d778
  goto loc_8226D778;
loc_8226D754:
  // lwz r10,0(r11)
  r10 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // cmpwi cr6,r10,19
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 19, so);
  // beq cr6,0x8226d764
  if (cr6.eq) goto loc_8226D764;
  // stw r10,8(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_moved_bits(uint32_t(r10));
loc_8226D764:
  // li r9,19
  r9 = uint64_t(int64_t(19));
loc_8226D768:
  // li r10,-1
  r10 = uint64_t(int64_t(-1));
  // stw r10,12(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_first_item_bits(uint32_t(r10));
  // stw r9,0(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_cursor_bits(uint32_t(r9));
loc_8226D774:
  // stw r10,16(r11)
  schema::FrontEndMenu(uint32_t(r11)).set_last_item_bits(uint32_t(r10));
loc_8226D778:
  // stw r27,9644(r30)
  guest::StoreU32(uint32_t(r30) + 9644, uint32_t(r27));
  // stw r31,9648(r30)
  guest::StoreU32(uint32_t(r30) + 9648, uint32_t(r31));
  // b 0x8226d7a8
  goto loc_8226D7A8;
loc_8226D784:
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // lwz r11,24928(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24928);
  // lwz r11,0(r11)
  r11 = schema::PageObject(uint32_t(r11)).page_bits();
  // cmpwi cr6,r11,3
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 3, so);
  // bne cr6,0x8226d7a8
  if (!cr6.eq) goto loc_8226D7A8;
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // li r10,0
  r10 = uint64_t(int64_t(0));
  // stw r11,9644(r30)
  guest::StoreU32(uint32_t(r30) + 9644, uint32_t(r11));
  // stw r10,9648(r30)
  guest::StoreU32(uint32_t(r30) + 9648, uint32_t(r10));
loc_8226D7A8:
  // addi r1,r1,176
  r1 = uint64_t(int64_t(int64_t(r1) + 176));
  // b 0x825a6ed4
  // (left out: dead in C++)
  return {r3, f1};
loc_frag_8226D64C:
  // lwz r11,9708(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 9708);
  // mr r3,r30
  r3 = r30;
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // beq cr6,0x8226d668
  if (cr6.eq) goto loc_8226D668_8226D64C;
  // bl 0x82270a80
  // (left out: dead in C++)
  r3 = f82270A80(r1, r13);
  // b 0x8226d778
  goto loc_8226D778_8226D64C;
loc_8226D668_8226D64C:
  // bl 0x82270bf8
  // (left out: dead in C++)
  r3 = f82270BF8(r1, r13);
  // b 0x8226d778
  goto loc_8226D778_8226D64C;
loc_8226D778_8226D64C:
  // stw r27,9644(r30)
  guest::StoreU32(uint32_t(r30) + 9644, uint32_t(r27));
  // stw r31,9648(r30)
  guest::StoreU32(uint32_t(r30) + 9648, uint32_t(r31));
  // b 0x8226d7a8
  goto loc_8226D7A8_8226D64C;
loc_8226D7A8_8226D64C:
  // addi r1,r1,176
  r1 = uint64_t(int64_t(int64_t(r1) + 176));
  // b 0x825a6ed4
  // (left out: dead in C++)
  return {r3, f1};
loc_frag_8226D134:
  // lwz r10,9712(r30)
  r10 = guest::LoadU32(uint32_t(r30) + 9712);
  // cmpwi cr6,r10,0
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 0, so);
  // lwz r10,0(r11)
  r10 = guest::LoadU32(uint32_t(r11) + 0);
  // bne cr6,0x8226d174
  if (!cr6.eq) goto loc_8226D174_8226D134;
  // cmpwi cr6,r10,3
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 3, so);
  // beq cr6,0x8226d150
  if (cr6.eq) goto loc_8226D150_8226D134;
  // stw r10,8(r11)
  guest::StoreU32(uint32_t(r11) + 8, uint32_t(r10));
loc_8226D150_8226D134:
  // li r10,9
  r10 = uint64_t(int64_t(9));
  // li r9,10
  r9 = uint64_t(int64_t(10));
  // li r8,3
  r8 = uint64_t(int64_t(3));
  // li r7,-1
  r7 = uint64_t(int64_t(-1));
  // stw r10,12(r11)
  guest::StoreU32(uint32_t(r11) + 12, uint32_t(r10));
  // stw r9,16(r11)
  guest::StoreU32(uint32_t(r11) + 16, uint32_t(r9));
  // stw r8,4(r11)
  guest::StoreU32(uint32_t(r11) + 4, uint32_t(r8));
  // stw r7,0(r11)
  guest::StoreU32(uint32_t(r11) + 0, uint32_t(r7));
  // b 0x8226d1ac
  goto loc_8226D1AC_8226D134;
loc_8226D174_8226D134:
  // cmpwi cr6,r10,3
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 3, so);
  // beq cr6,0x8226d180
  if (cr6.eq) goto loc_8226D180_8226D134;
  // stw r10,8(r11)
  guest::StoreU32(uint32_t(r11) + 8, uint32_t(r10));
loc_8226D180_8226D134:
  // li r10,-1
  r10 = uint64_t(int64_t(-1));
  // li r9,3
  r9 = uint64_t(int64_t(3));
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r30
  r3 = r30;
  // stw r10,12(r11)
  guest::StoreU32(uint32_t(r11) + 12, uint32_t(r10));
  // stw r9,0(r11)
  guest::StoreU32(uint32_t(r11) + 0, uint32_t(r9));
  // stw r10,16(r11)
  guest::StoreU32(uint32_t(r11) + 16, uint32_t(r10));
  // bl 0x8226b830
  // (left out: dead in C++)
  { const lifted::Result o = f8226B830(r1, r13, r3, r4, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r30
  r3 = r30;
  // bl 0x8226b940
  // (left out: dead in C++)
  { const lifted::Result o = f8226B940(r1, r13, r3, r4, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
loc_8226D1AC_8226D134:
  // lwz r11,9704(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 9704);
  // addi r10,r11,-1
  r10 = uint64_t(int64_t(int64_t(r11) + -1));
  // cmpwi cr6,r11,7
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 7, so);
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // lwz r11,24932(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24932);
  // stw r31,12(r11)
  guest::StoreU32(uint32_t(r11) + 12, uint32_t(r31));
  // stw r31,20(r11)
  guest::StoreU32(uint32_t(r11) + 20, uint32_t(r31));
  // stw r31,0(r11)
  guest::StoreU32(uint32_t(r11) + 0, uint32_t(r31));
  // stw r31,4(r11)
  guest::StoreU32(uint32_t(r11) + 4, uint32_t(r31));
  // stw r31,8(r11)
  guest::StoreU32(uint32_t(r11) + 8, uint32_t(r31));
  // stw r10,16(r11)
  guest::StoreU32(uint32_t(r11) + 16, uint32_t(r10));
  // stw r31,36(r11)
  guest::StoreU32(uint32_t(r11) + 36, uint32_t(r31));
  // stw r31,64(r11)
  guest::StoreU32(uint32_t(r11) + 64, uint32_t(r31));
  // stw r31,24(r11)
  guest::StoreU32(uint32_t(r11) + 24, uint32_t(r31));
  // stw r31,28(r11)
  guest::StoreU32(uint32_t(r11) + 28, uint32_t(r31));
  // ble cr6,0x8226d200
  if (!cr6.gt) goto loc_8226D200_8226D134;
  // li r9,7
  r9 = uint64_t(int64_t(7));
  // stw r31,44(r11)
  guest::StoreU32(uint32_t(r11) + 44, uint32_t(r31));
  // stw r31,56(r11)
  guest::StoreU32(uint32_t(r11) + 56, uint32_t(r31));
  // stw r9,60(r11)
  guest::StoreU32(uint32_t(r11) + 60, uint32_t(r9));
  // b 0x8226d210
  goto loc_8226D210_8226D134;
loc_8226D200_8226D134:
  // stw r31,40(r11)
  guest::StoreU32(uint32_t(r11) + 40, uint32_t(r31));
  // stw r31,48(r11)
  guest::StoreU32(uint32_t(r11) + 48, uint32_t(r31));
  // stw r31,52(r11)
  guest::StoreU32(uint32_t(r11) + 52, uint32_t(r31));
  // stw r31,32(r11)
  guest::StoreU32(uint32_t(r11) + 32, uint32_t(r31));
loc_8226D210_8226D134:
  // stw r31,9712(r30)
  guest::StoreU32(uint32_t(r30) + 9712, uint32_t(r31));
  // b 0x8226d778
  goto loc_8226D778_8226D134;
loc_8226D778_8226D134:
  // stw r27,9644(r30)
  guest::StoreU32(uint32_t(r30) + 9644, uint32_t(r27));
  // stw r31,9648(r30)
  guest::StoreU32(uint32_t(r30) + 9648, uint32_t(r31));
  // b 0x8226d7a8
  goto loc_8226D7A8_8226D134;
loc_8226D7A8_8226D134:
  // addi r1,r1,176
  r1 = uint64_t(int64_t(int64_t(r1) + 176));
  // b 0x825a6ed4
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226D7B0: lifted from generated/ by lift.py.
lifted::Result f8226D7B0(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, double f1) {
  ITC_NATIVE_RUNNING("sub_8226D7B0 (lifted)");
  uint64_t r5 = 0, r10 = 0, r11 = 0, r12 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f0 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0, f31 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  lifted::Temp temp{};
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e84
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stfd f31,-56(r1)
  lifted::ScalarFloatMode();
  guest::StoreU64(uint32_t(r1) + -56, std::bit_cast<uint64_t>(f31));
  // stwu r1,-144(r1)
  ea = -144 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r30,r3
  r30 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // mr r27,r4
  r27 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226D7E0, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r27)
  r11 = guest::LoadU32(uint32_t(r27) + 0);
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226da94
  if (!cr6.eq) goto loc_8226DA94;
  // li r5,9
  r5 = uint64_t(int64_t(9));
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a130
  // (left out: dead in C++)
  r3 = game::UiMovie::ResetNodeFields(r1, r13, r3, r4, r5);
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // li r28,1
  r28 = uint64_t(int64_t(1));
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // li r4,4
  r4 = uint64_t(int64_t(4));
  // mr r3,r31
  r3 = r31;
  // lwz r11,24848(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24848);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226d88c
  if (!cr6.eq) goto loc_8226D88C;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226D824, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r10,-32255
  r10 = uint64_t(int64_t(-2113863680));
  // mr r11,r3
  r11 = r3;
  // li r5,2
  r5 = uint64_t(int64_t(2));
  // li r4,4
  r4 = uint64_t(int64_t(4));
  // mr r3,r31
  r3 = r31;
  // lfs f31,6316(r10)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r10) + 6316);
  f31 = double(temp.f32);
  // stfs f31,16(r11)
  temp.f32 = float(f31);
  schema::UiMovie(uint32_t(r11)).set_live_scene_bits(temp.u32);
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226D844, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r11,r3
  r11 = r3;
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,4
  r4 = uint64_t(int64_t(4));
  // mr r3,r31
  r3 = r31;
  // stfs f31,16(r11)
  lifted::ScalarFloatMode();
  temp.f32 = float(f31);
  schema::UiMovie(uint32_t(r11)).set_live_scene_bits(temp.u32);
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226D85C, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r10,-32255
  r10 = uint64_t(int64_t(-2113863680));
  // mr r11,r3
  r11 = r3;
  // li r5,2
  r5 = uint64_t(int64_t(2));
  // li r4,4
  r4 = uint64_t(int64_t(4));
  // mr r3,r31
  r3 = r31;
  // lfs f0,6312(r10)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r10) + 6312);
  f0 = double(temp.f32);
  // stfs f0,16(r11)
  temp.f32 = float(f0);
  schema::UiMovie(uint32_t(r11)).set_live_scene_bits(temp.u32);
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226D87C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,4
  r4 = uint64_t(int64_t(4));
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226D884, r31)); r3 = o.r3; f1 = o.f1; }
  // stw r28,80(r3)
  guest::StoreU32(schema::UiMovieNode(uint32_t(r3)).visible_address(), uint32_t(r28));
  // b 0x8226d8f8
  goto loc_8226D8F8;
loc_8226D88C:
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226D890, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r10,-32255
  r10 = uint64_t(int64_t(-2113863680));
  // mr r11,r3
  r11 = r3;
  // li r5,2
  r5 = uint64_t(int64_t(2));
  // li r4,4
  r4 = uint64_t(int64_t(4));
  // mr r3,r31
  r3 = r31;
  // lfs f31,6308(r10)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r10) + 6308);
  f31 = double(temp.f32);
  // stfs f31,16(r11)
  temp.f32 = float(f31);
  schema::UiMovie(uint32_t(r11)).set_live_scene_bits(temp.u32);
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226D8B0, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r11,r3
  r11 = r3;
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,4
  r4 = uint64_t(int64_t(4));
  // mr r3,r31
  r3 = r31;
  // stfs f31,16(r11)
  lifted::ScalarFloatMode();
  temp.f32 = float(f31);
  schema::UiMovie(uint32_t(r11)).set_live_scene_bits(temp.u32);
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226D8C8, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r10,-32255
  r10 = uint64_t(int64_t(-2113863680));
  // mr r11,r3
  r11 = r3;
  // li r5,2
  r5 = uint64_t(int64_t(2));
  // li r4,4
  r4 = uint64_t(int64_t(4));
  // mr r3,r31
  r3 = r31;
  // lfs f0,6304(r10)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r10) + 6304);
  f0 = double(temp.f32);
  // stfs f0,16(r11)
  temp.f32 = float(f0);
  schema::UiMovie(uint32_t(r11)).set_live_scene_bits(temp.u32);
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226D8E8, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,4
  r4 = uint64_t(int64_t(4));
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226D8F0, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,0
  r11 = uint64_t(int64_t(0));
  // stw r11,80(r3)
  guest::StoreU32(schema::UiMovieNode(uint32_t(r3)).visible_address(), uint32_t(r11));
loc_8226D8F8:
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,4
  r4 = uint64_t(int64_t(4));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226D908, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,5
  r4 = uint64_t(int64_t(5));
  // mr r29,r3
  r29 = r3;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226D914, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r5,318
  r5 = uint64_t(int64_t(318));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c7e8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeText(LIFTED_ARGS(0x8226D924, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,6
  r4 = uint64_t(int64_t(6));
  // mr r3,r29
  r3 = r29;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226D930, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r5,320
  r5 = uint64_t(int64_t(320));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c7e8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeText(LIFTED_ARGS(0x8226D940, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,7
  r4 = uint64_t(int64_t(7));
  // mr r3,r29
  r3 = r29;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226D94C, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r5,321
  r5 = uint64_t(int64_t(321));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c7e8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeText(LIFTED_ARGS(0x8226D95C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r6,314
  r6 = uint64_t(int64_t(314));
  // li r5,8
  r5 = uint64_t(int64_t(8));
  // li r4,4
  r4 = uint64_t(int64_t(4));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c1f8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetText(LIFTED_ARGS(0x8226D970, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r29,-32127
  r29 = uint64_t(int64_t(-2105475072));
  // mr r3,r30
  r3 = r30;
  // lwz r11,24932(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 24932);
  // lwz r4,0(r11)
  r4 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // bl 0x8226c6e0
  // (left out: dead in C++)
  { const lifted::Result o = f8226C6E0(r1, r13, r3, r4, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // lwz r6,9684(r30)
  r6 = guest::LoadU32(uint32_t(r30) + 9684);
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r30
  r3 = r30;
  // mr r5,r6
  r5 = r6;
  // bl 0x8226c230
  // (left out: dead in C++)
  { const lifted::Result o = f8226C230(r1, r13, r3, r4, r5, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // lwz r6,9688(r30)
  r6 = guest::LoadU32(uint32_t(r30) + 9688);
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r30
  r3 = r30;
  // mr r5,r6
  r5 = r6;
  // bl 0x8226c230
  // (left out: dead in C++)
  { const lifted::Result o = f8226C230(r1, r13, r3, r4, r5, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // lwz r6,9692(r30)
  r6 = guest::LoadU32(uint32_t(r30) + 9692);
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r30
  r3 = r30;
  // mr r5,r6
  r5 = r6;
  // bl 0x8226c230
  // (left out: dead in C++)
  { const lifted::Result o = f8226C230(r1, r13, r3, r4, r5, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // mr r3,r30
  r3 = r30;
  // bl 0x82270a20
  // (left out: dead in C++)
  r3 = f82270A20(r1, r13);
  // mr r3,r31
  r3 = r31;
  // lwz r5,9664(r30)
  r5 = guest::LoadU32(uint32_t(r30) + 9664);
  // lwz r4,9660(r30)
  r4 = guest::LoadU32(uint32_t(r30) + 9660);
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226D9D8, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24932(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 24932);
  // lwz r4,9668(r30)
  r4 = guest::LoadU32(uint32_t(r30) + 9668);
  // lwz r29,0(r11)
  r29 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226D9E8, r31)); r3 = o.r3; f1 = o.f1; }
  // mulli r11,r29,40
  r11 = uint64_t(int64_t(static_cast<int64_t>(r29 * static_cast<uint64_t>(40))));
  // extsw r10,r11
  r10 = uint64_t(int64_t(int32_t(r11)));
  // mr r11,r3
  r11 = r3;
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // std r10,80(r1)
  guest::StoreU64(uint32_t(r1) + 80, r10);
  // lfd f0,80(r1)
  lifted::ScalarFloatMode();
  f0 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 80)));
  // fcfid f0,f0
  f0 = double(std::bit_cast<int64_t>(f0));
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // frsp f0,f0
  f0 = double(float(f0));
  // stfs f0,16(r11)
  temp.f32 = float(f0);
  guest::StoreU32(schema::UiMovieNode(uint32_t(r11)).y_address(), temp.u32);
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226DA24, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dde0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopNamed(LIFTED_ARGS(0x8226DA30, r31)); r3 = o.r3; f1 = o.f1; }
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,255
  r4 = uint64_t(int64_t(255));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226DA4C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,255
  r4 = uint64_t(int64_t(255));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dde0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopNamed(LIFTED_ARGS(0x8226DA58, r31)); r3 = o.r3; f1 = o.f1; }
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,256
  r4 = uint64_t(int64_t(256));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226DA74, r31)); r3 = o.r3; f1 = o.f1; }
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
  { const lifted::Result o = game::ScreenFades::FadeIn(LIFTED_ARGS(0x8226DA90, r31)); r3 = o.r3; f1 = o.f1; }
  // stw r28,0(r27)
  guest::StoreU32(uint32_t(r27) + 0, uint32_t(r28));
loc_8226DA94:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x8226DAA0, r31)); r3 = o.r3; f1 = o.f1; }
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
  // rlwinm r11,r11,27,31,31
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 27) & 0x1;
  // xori r11,r11,1
  r11 = r11 ^ 1;
  // cntlzw r11,r11
  r11 = uint32_t(r11) == 0 ? 32 : __builtin_clz(uint32_t(r11));
  // rlwinm r3,r11,27,31,31
  r3 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 27) & 0x1;
  // addi r1,r1,144
  r1 = uint64_t(int64_t(int64_t(r1) + 144));
  // lfd f31,-56(r1)
  lifted::ScalarFloatMode();
  f31 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + -56)));
  // b 0x825a6ed4
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226DAD8: lifted from generated/ by lift.py.
lifted::Result f8226DAD8(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r7, uint64_t r8, uint64_t r9, double f1) {
  ITC_NATIVE_RUNNING("sub_8226DAD8 (lifted)");
  uint64_t r5 = 0, r6 = 0, r10 = 0, r11 = 0, r12 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f0 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  lifted::Temp temp{};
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
  // mr r31,r3
  r31 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // mr r27,r4
  r27 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226DB04, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r27)
  r11 = guest::LoadU32(uint32_t(r27) + 0);
  // lwz r29,0(r3)
  r29 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226dbfc
  if (!cr6.eq) goto loc_8226DBFC;
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x82270848
  // (left out: dead in C++)
  { const lifted::Result o = f82270848(r1, r13, r3, r4, r7, f1); r3 = o.r3; f1 = o.f1; }
  // lis r30,-32127
  r30 = uint64_t(int64_t(-2105475072));
  // lwz r10,9672(r31)
  r10 = guest::LoadU32(uint32_t(r31) + 9672);
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // lwz r11,24932(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24932);
  // mr r3,r29
  r3 = r29;
  // lwz r11,0(r11)
  r11 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // add r4,r11,r10
  r4 = r11 + r10;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226DB4C, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24932(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24932);
  // lwz r10,9672(r31)
  r10 = guest::LoadU32(uint32_t(r31) + 9672);
  // mr r3,r29
  r3 = r29;
  // lwz r11,0(r11)
  r11 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // add r4,r11,r10
  r4 = r11 + r10;
  // bl 0x8211dde0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopNamed(LIFTED_ARGS(0x8226DB64, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24932(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24932);
  // lwz r10,9656(r31)
  r10 = guest::LoadU32(uint32_t(r31) + 9656);
  // addi r10,r10,-1
  r10 = uint64_t(int64_t(int64_t(r10) + -1));
  // lwz r11,0(r11)
  r11 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // cmplw cr6,r10,r11
  cr6 = lifted::Compare<uint32_t>(uint32_t(r10), uint32_t(r11), so);
  // bne cr6,0x8226dbbc
  if (!cr6.eq) goto loc_8226DBBC;
  // mr r3,r29
  r3 = r29;
  // lwz r5,9664(r31)
  r5 = guest::LoadU32(uint32_t(r31) + 9664);
  // lwz r4,9660(r31)
  r4 = guest::LoadU32(uint32_t(r31) + 9660);
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226DB8C, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24932(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24932);
  // lwz r4,9668(r31)
  r4 = guest::LoadU32(uint32_t(r31) + 9668);
  // lwz r28,0(r11)
  r28 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226DB9C, r31)); r3 = o.r3; f1 = o.f1; }
  // mulli r11,r28,40
  r11 = uint64_t(int64_t(static_cast<int64_t>(r28 * static_cast<uint64_t>(40))));
  // extsw r11,r11
  r11 = uint64_t(int64_t(int32_t(r11)));
  // std r11,80(r1)
  guest::StoreU64(uint32_t(r1) + 80, r11);
  // lfd f0,80(r1)
  lifted::ScalarFloatMode();
  f0 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 80)));
  // fcfid f0,f0
  f0 = double(std::bit_cast<int64_t>(f0));
  // frsp f0,f0
  f0 = double(float(f0));
  // stfs f0,16(r3)
  temp.f32 = float(f0);
  guest::StoreU32(schema::UiMovieNode(uint32_t(r3)).y_address(), temp.u32);
  // b 0x8226dbc8
  goto loc_8226DBC8;
loc_8226DBBC:
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x822708c0
  // (left out: dead in C++)
  r3 = f822708C0(r1, r13, r3, r4);
loc_8226DBC8:
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // mr r3,r31
  r3 = r31;
  // lwz r11,24852(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24852);
  // cmpwi cr6,r11,2
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 2, so);
  // lwz r11,24932(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24932);
  // lwz r4,0(r11)
  r4 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // bne cr6,0x8226dbf0
  if (!cr6.eq) goto loc_8226DBF0;
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // bl 0x8226c798
  // (left out: dead in C++)
  { const lifted::Result o = f8226C798(r1, r13, r3, r4, r5, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // b 0x8226dbf4
  goto loc_8226DBF4;
loc_8226DBF0:
  // bl 0x8226c6e0
  // (left out: dead in C++)
  { const lifted::Result o = f8226C6E0(r1, r13, r3, r4, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
loc_8226DBF4:
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,0(r27)
  guest::StoreU32(uint32_t(r27) + 0, uint32_t(r11));
loc_8226DBFC:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r29
  r3 = r29;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x8226DC08, r31)); r3 = o.r3; f1 = o.f1; }
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // addi r1,r1,144
  r1 = uint64_t(int64_t(int64_t(r1) + 144));
  // b 0x825a6ed4
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226DC18: lifted from generated/ by lift.py.
lifted::Result f8226DC18(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r7, uint64_t r8, uint64_t r9, double f1) {
  ITC_NATIVE_RUNNING("sub_8226DC18 (lifted)");
  uint64_t r5 = 0, r6 = 0, r10 = 0, r11 = 0, r12 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f0 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t ca = 0, so = 0;
  lifted::Temp temp{};
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e88
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-128(r1)
  ea = -128 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r31,r3
  r31 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // mr r30,r4
  r30 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226DC44, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 0);
  // lwz r30,0(r3)
  r30 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226dd84
  if (!cr6.eq) goto loc_8226DD84;
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // bl 0x82270848
  // (left out: dead in C++)
  { const lifted::Result o = f82270848(r1, r13, r3, r4, r7, f1); r3 = o.r3; f1 = o.f1; }
  // lwz r11,9656(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 9656);
  // li r29,0
  r29 = uint64_t(int64_t(0));
  // addic. r11,r11,1
  ca = uint32_t(r11) > 4294967294;
  r11 = uint64_t(int64_t(int64_t(r11) + 1));
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // beq 0x8226dc94
  if (cr0.eq) goto loc_8226DC94;
loc_8226DC70:
  // lwz r11,9672(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 9672);
  // mr r3,r30
  r3 = r30;
  // add r4,r11,r29
  r4 = r11 + r29;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8226DC80, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,9656(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 9656);
  // addi r29,r29,1
  r29 = uint64_t(int64_t(int64_t(r29) + 1));
  // addi r11,r11,1
  r11 = uint64_t(int64_t(int64_t(r11) + 1));
  // cmplw cr6,r29,r11
  cr6 = lifted::Compare<uint32_t>(uint32_t(r29), uint32_t(r11), so);
  // blt cr6,0x8226dc70
  if (cr6.lt) goto loc_8226DC70;
loc_8226DC94:
  // lis r29,-32127
  r29 = uint64_t(int64_t(-2105475072));
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // lwz r11,24932(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 24932);
  // mr r3,r30
  r3 = r30;
  // lwz r10,0(r11)
  r10 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // lwz r11,9672(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 9672);
  // cmpwi cr6,r10,2
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 2, so);
  // bne cr6,0x8226dcec
  if (!cr6.eq) goto loc_8226DCEC;
  // lwz r10,9700(r31)
  r10 = guest::LoadU32(uint32_t(r31) + 9700);
  // add r11,r11,r10
  r11 = r11 + r10;
  // addi r4,r11,2
  r4 = uint64_t(int64_t(int64_t(r11) + 2));
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226DCD0, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24932(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 24932);
  // lwz r9,9672(r31)
  r9 = guest::LoadU32(uint32_t(r31) + 9672);
  // lwz r8,9700(r31)
  r8 = guest::LoadU32(uint32_t(r31) + 9700);
  // lwz r10,0(r11)
  r10 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // add r11,r9,r8
  r11 = r9 + r8;
  // add r4,r11,r10
  r4 = r11 + r10;
  // b 0x8226dd04
  goto loc_8226DD04;
loc_8226DCEC:
  // add r4,r11,r10
  r4 = r11 + r10;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226DCF4, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24932(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 24932);
  // lwz r10,9672(r31)
  r10 = guest::LoadU32(uint32_t(r31) + 9672);
  // lwz r11,0(r11)
  r11 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // add r4,r10,r11
  r4 = r10 + r11;
loc_8226DD04:
  // mr r3,r30
  r3 = r30;
  // bl 0x8211dde0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopNamed(LIFTED_ARGS(0x8226DD0C, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24932(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 24932);
  // lwz r10,9656(r31)
  r10 = guest::LoadU32(uint32_t(r31) + 9656);
  // addi r10,r10,-1
  r10 = uint64_t(int64_t(int64_t(r10) + -1));
  // lwz r11,0(r11)
  r11 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // cmplw cr6,r10,r11
  cr6 = lifted::Compare<uint32_t>(uint32_t(r10), uint32_t(r11), so);
  // bne cr6,0x8226dd64
  if (!cr6.eq) goto loc_8226DD64;
  // mr r3,r30
  r3 = r30;
  // lwz r5,9664(r31)
  r5 = guest::LoadU32(uint32_t(r31) + 9664);
  // lwz r4,9660(r31)
  r4 = guest::LoadU32(uint32_t(r31) + 9660);
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226DD34, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24932(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 24932);
  // lwz r4,9668(r31)
  r4 = guest::LoadU32(uint32_t(r31) + 9668);
  // lwz r28,0(r11)
  r28 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226DD44, r31)); r3 = o.r3; f1 = o.f1; }
  // mulli r11,r28,40
  r11 = uint64_t(int64_t(static_cast<int64_t>(r28 * static_cast<uint64_t>(40))));
  // extsw r11,r11
  r11 = uint64_t(int64_t(int32_t(r11)));
  // std r11,80(r1)
  guest::StoreU64(uint32_t(r1) + 80, r11);
  // lfd f0,80(r1)
  lifted::ScalarFloatMode();
  f0 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 80)));
  // fcfid f0,f0
  f0 = double(std::bit_cast<int64_t>(f0));
  // frsp f0,f0
  f0 = double(float(f0));
  // stfs f0,16(r3)
  temp.f32 = float(f0);
  guest::StoreU32(schema::UiMovieNode(uint32_t(r3)).y_address(), temp.u32);
  // b 0x8226dd70
  goto loc_8226DD70;
loc_8226DD64:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // bl 0x822708c0
  // (left out: dead in C++)
  r3 = f822708C0(r1, r13, r3, r4);
loc_8226DD70:
  // lwz r11,24932(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 24932);
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // lwz r4,0(r11)
  r4 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // bl 0x8226c798
  // (left out: dead in C++)
  { const lifted::Result o = f8226C798(r1, r13, r3, r4, r5, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
loc_8226DD84:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r30
  r3 = r30;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x8226DD90, r31)); r3 = o.r3; f1 = o.f1; }
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // addi r1,r1,128
  r1 = uint64_t(int64_t(int64_t(r1) + 128));
  // b 0x825a6ed8
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226DDA0: lifted from generated/ by lift.py.
lifted::Result f8226DDA0(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_8226DDA0 (lifted)");
  uint64_t r5 = 0, r11 = 0, r12 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  lifted::Temp temp{};
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e88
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
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // mr r28,r4
  r28 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226DDCC, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r28)
  r11 = guest::LoadU32(uint32_t(r28) + 0);
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226dfe0
  if (!cr6.eq) goto loc_8226DFE0;
  // li r5,4
  r5 = uint64_t(int64_t(4));
  // li r4,7
  r4 = uint64_t(int64_t(7));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226DDEC, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,10
  r4 = uint64_t(int64_t(10));
  // mr r30,r3
  r30 = r3;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226DDF8, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r5,317
  r5 = uint64_t(int64_t(317));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c7e8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeText(LIFTED_ARGS(0x8226DE08, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,11
  r4 = uint64_t(int64_t(11));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226DE14, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r5,318
  r5 = uint64_t(int64_t(318));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c7e8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeText(LIFTED_ARGS(0x8226DE24, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,12
  r4 = uint64_t(int64_t(12));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226DE30, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r5,319
  r5 = uint64_t(int64_t(319));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c7e8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeText(LIFTED_ARGS(0x8226DE40, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // li r4,10
  r4 = uint64_t(int64_t(10));
  // mr r3,r30
  r3 = r30;
  // lwz r11,24848(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24848);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226de9c
  if (!cr6.eq) goto loc_8226DE9C;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226DE5C, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a630
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8211A630(LIFTED_ARGS(0x8226DE6C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,11
  r4 = uint64_t(int64_t(11));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226DE78, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a630
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8211A630(LIFTED_ARGS(0x8226DE88, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,12
  r4 = uint64_t(int64_t(12));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226DE94, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // b 0x8226dedc
  goto loc_8226DEDC;
loc_8226DE9C:
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226DEA0, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r5,2
  r5 = uint64_t(int64_t(2));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a630
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8211A630(LIFTED_ARGS(0x8226DEB0, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,11
  r4 = uint64_t(int64_t(11));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226DEBC, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r5,2
  r5 = uint64_t(int64_t(2));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a630
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8211A630(LIFTED_ARGS(0x8226DECC, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,12
  r4 = uint64_t(int64_t(12));
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226DED8, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,2
  r5 = uint64_t(int64_t(2));
loc_8226DEDC:
  // mr r4,r3
  r4 = r3;
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a630
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8211A630(LIFTED_ARGS(0x8226DEE8, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r3,r29
  r3 = r29;
  // bl 0x82270cc8
  // (left out: dead in C++)
  r3 = f82270CC8(r1, r13);
  // li r6,948
  r6 = uint64_t(int64_t(948));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c1f8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetText(LIFTED_ARGS(0x8226DF04, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c5f8
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8211C5F8(LIFTED_ARGS(0x8226DF14, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // li r6,300
  r6 = uint64_t(int64_t(300));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r31
  r3 = r31;
  // lfs f1,2608(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r11) + 2608);
  f1 = double(temp.f32);
  // bl 0x8211c4f0
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8211C4F0(LIFTED_ARGS(0x8226DF30, r31)); r3 = o.r3; f1 = o.f1; }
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
  { const lifted::Result o = game::UiMovie::ScrollText(LIFTED_ARGS(0x8226DF44, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r30,-32127
  r30 = uint64_t(int64_t(-2105475072));
  // mr r3,r29
  r3 = r29;
  // lwz r11,24932(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24932);
  // lwz r4,0(r11)
  r4 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // bl 0x8226b830
  // (left out: dead in C++)
  { const lifted::Result o = f8226B830(r1, r13, r3, r4, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24932(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24932);
  // mr r3,r29
  r3 = r29;
  // lwz r4,0(r11)
  r4 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // bl 0x8226b940
  // (left out: dead in C++)
  { const lifted::Result o = f8226B940(r1, r13, r3, r4, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // lwz r11,9704(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 9704);
  // li r5,2
  r5 = uint64_t(int64_t(2));
  // li r4,7
  r4 = uint64_t(int64_t(7));
  // cmpwi cr6,r11,7
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 7, so);
  // mr r3,r31
  r3 = r31;
  // ble cr6,0x8226df88
  if (!cr6.gt) goto loc_8226DF88;
  // bl 0x8211ac00
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::ShowNode(LIFTED_ARGS(0x8226DF84, r31)); r3 = o.r3; f1 = o.f1; }
  // b 0x8226df8c
  goto loc_8226DF8C;
loc_8226DF88:
  // bl 0x8211ac48
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::HideNode(LIFTED_ARGS(0x8226DF8C, r31)); r3 = o.r3; f1 = o.f1; }
loc_8226DF8C:
  // li r4,251
  r4 = uint64_t(int64_t(251));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211bc18
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::IsNamedActive(LIFTED_ARGS(0x8226DF98, r31)); r3 = o.r3; f1 = o.f1; }
  // cmpwi cr6,r3,1
  cr6 = lifted::Compare<int32_t>(int32_t(r3), 1, so);
  // bne cr6,0x8226dfac
  if (!cr6.eq) goto loc_8226DFAC;
  // li r4,251
  r4 = uint64_t(int64_t(251));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8226DFAC, r31)); r3 = o.r3; f1 = o.f1; }
loc_8226DFAC:
  // lwz r11,9672(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 9672);
  // mr r3,r31
  r3 = r31;
  // addi r4,r11,3
  r4 = uint64_t(int64_t(int64_t(r11) + 3));
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8226DFBC, r31)); r3 = o.r3; f1 = o.f1; }
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,257
  r4 = uint64_t(int64_t(257));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226DFD8, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,0(r28)
  guest::StoreU32(uint32_t(r28) + 0, uint32_t(r11));
loc_8226DFE0:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x8226DFEC, r31)); r3 = o.r3; f1 = o.f1; }
  // cntlzw r11,r3
  r11 = uint32_t(r3) == 0 ? 32 : __builtin_clz(uint32_t(r3));
  // rlwinm r3,r11,27,31,31
  r3 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 27) & 0x1;
  // addi r1,r1,128
  r1 = uint64_t(int64_t(int64_t(r1) + 128));
  // b 0x825a6ed8
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226E000: lifted from generated/ by lift.py.
lifted::Result f8226E000(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_8226E000 (lifted)");
  uint64_t r5 = 0, r11 = 0, r12 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e88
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
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // mr r28,r4
  r28 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226E02C, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r28)
  r11 = guest::LoadU32(uint32_t(r28) + 0);
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226e1ac
  if (!cr6.eq) goto loc_8226E1AC;
  // lwz r11,9704(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 9704);
  // li r4,207
  r4 = uint64_t(int64_t(207));
  // mr r3,r31
  r3 = r31;
  // cmpwi cr6,r11,7
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 7, so);
  // ble cr6,0x8226e128
  if (!cr6.gt) goto loc_8226E128;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8226E054, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,206
  r4 = uint64_t(int64_t(206));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8226E060, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r30,-32127
  r30 = uint64_t(int64_t(-2105475072));
  // mr r3,r31
  r3 = r31;
  // lwz r11,24932(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24932);
  // lwz r11,52(r11)
  r11 = schema::FrontEndMenu(uint32_t(r11)).previous_row_bits();
  // addi r4,r11,199
  r4 = uint64_t(int64_t(int64_t(r11) + 199));
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8226E078, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24932(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24932);
  // mr r3,r29
  r3 = r29;
  // lwz r10,0(r11)
  r10 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // lwz r11,48(r11)
  r11 = schema::FrontEndMenu(uint32_t(r11)).visible_row_bits();
  // subf r4,r11,r10
  r4 = r10 - r11;
  // bl 0x8226b830
  // (left out: dead in C++)
  { const lifted::Result o = f8226B830(r1, r13, r3, r4, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24932(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24932);
  // mr r3,r29
  r3 = r29;
  // lwz r4,0(r11)
  r4 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // bl 0x8226b940
  // (left out: dead in C++)
  { const lifted::Result o = f8226B940(r1, r13, r3, r4, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24932(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24932);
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
  // lwz r11,48(r11)
  r11 = schema::FrontEndMenu(uint32_t(r11)).visible_row_bits();
  // addi r4,r11,199
  r4 = uint64_t(int64_t(int64_t(r11) + 199));
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226E0C4, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24932(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24932);
  // mr r3,r31
  r3 = r31;
  // lwz r11,48(r11)
  r11 = schema::FrontEndMenu(uint32_t(r11)).visible_row_bits();
  // addi r4,r11,199
  r4 = uint64_t(int64_t(int64_t(r11) + 199));
  // bl 0x8211dde0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopNamed(LIFTED_ARGS(0x8226E0D8, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24932(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24932);
  // lwz r10,52(r11)
  r10 = schema::FrontEndMenu(uint32_t(r11)).previous_row_bits();
  // lwz r9,48(r11)
  r9 = schema::FrontEndMenu(uint32_t(r11)).visible_row_bits();
  // cmpw cr6,r10,r9
  cr6 = lifted::Compare<int32_t>(int32_t(r10), int32_t(r9), so);
  // bne cr6,0x8226e1a4
  if (!cr6.eq) goto loc_8226E1A4;
  // lwz r11,8(r11)
  r11 = schema::FrontEndMenu(uint32_t(r11)).moved_bits();
  // cmpwi cr6,r11,-1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), -1, so);
  // bne cr6,0x8226e100
  if (!cr6.eq) goto loc_8226E100;
  // li r4,207
  r4 = uint64_t(int64_t(207));
  // b 0x8226e10c
  goto loc_8226E10C;
loc_8226E100:
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // bne cr6,0x8226e1a4
  if (!cr6.eq) goto loc_8226E1A4;
  // li r4,206
  r4 = uint64_t(int64_t(206));
loc_8226E10C:
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226E124, r31)); r3 = o.r3; f1 = o.f1; }
  // b 0x8226e1a4
  goto loc_8226E1A4;
loc_8226E128:
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8226E12C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,206
  r4 = uint64_t(int64_t(206));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8226E138, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r30,-32127
  r30 = uint64_t(int64_t(-2105475072));
  // mr r3,r31
  r3 = r31;
  // lwz r11,24932(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24932);
  // lwz r11,4(r11)
  r11 = schema::FrontEndMenu(uint32_t(r11)).previous_bits();
  // addi r4,r11,199
  r4 = uint64_t(int64_t(int64_t(r11) + 199));
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8226E150, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r29
  r3 = r29;
  // bl 0x8226b830
  // (left out: dead in C++)
  { const lifted::Result o = f8226B830(r1, r13, r3, r4, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24932(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24932);
  // mr r3,r29
  r3 = r29;
  // lwz r4,0(r11)
  r4 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // bl 0x8226b940
  // (left out: dead in C++)
  { const lifted::Result o = f8226B940(r1, r13, r3, r4, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24932(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24932);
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
  // lwz r11,0(r11)
  r11 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // addi r4,r11,199
  r4 = uint64_t(int64_t(int64_t(r11) + 199));
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226E190, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24932(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24932);
  // mr r3,r31
  r3 = r31;
  // lwz r11,0(r11)
  r11 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // addi r4,r11,199
  r4 = uint64_t(int64_t(int64_t(r11) + 199));
  // bl 0x8211dde0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopNamed(LIFTED_ARGS(0x8226E1A4, r31)); r3 = o.r3; f1 = o.f1; }
loc_8226E1A4:
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,0(r28)
  guest::StoreU32(uint32_t(r28) + 0, uint32_t(r11));
loc_8226E1AC:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x8226E1B8, r31)); r3 = o.r3; f1 = o.f1; }
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // addi r1,r1,128
  r1 = uint64_t(int64_t(int64_t(r1) + 128));
  // b 0x825a6ed8
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226E1C8: lifted from generated/ by lift.py.
lifted::Result f8226E1C8(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r6, uint64_t r7, uint64_t r8, double f1) {
  ITC_NATIVE_RUNNING("sub_8226E1C8 (lifted)");
  uint64_t r5 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e80
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-144(r1)
  ea = -144 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r31,r3
  r31 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // mr r26,r4
  r26 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226E1F4, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r26)
  r11 = guest::LoadU32(uint32_t(r26) + 0);
  // lwz r28,0(r3)
  r28 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226e3a4
  if (!cr6.eq) goto loc_8226E3A4;
  // lis r27,-32127
  r27 = uint64_t(int64_t(-2105475072));
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // lis r29,-32148
  r29 = uint64_t(int64_t(-2106851328));
  // lis r30,-32127
  r30 = uint64_t(int64_t(-2105475072));
  // lwz r11,24852(r27)
  r11 = guest::LoadU32(uint32_t(r27) + 24852);
  // cmpwi cr6,r11,2
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 2, so);
  // bne cr6,0x8226e260
  if (!cr6.eq) goto loc_8226E260;
  // lwz r11,24932(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24932);
  // lwz r10,4(r11)
  r10 = schema::FrontEndMenu(uint32_t(r11)).previous_bits();
  // cmpwi cr6,r10,3
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 3, so);
  // bne cr6,0x8226e248
  if (!cr6.eq) goto loc_8226E248;
  // lwz r11,9708(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 9708);
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // beq cr6,0x8226e25c
  if (cr6.eq) goto loc_8226E25C;
  // lwz r11,28180(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 28180);
  // cmplwi cr6,r11,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 0, so);
  // beq cr6,0x8226e25c
  if (cr6.eq) goto loc_8226E25C;
loc_8226E248:
  // cmpwi cr6,r10,0
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 0, so);
  // bne cr6,0x8226e260
  if (!cr6.eq) goto loc_8226E260;
  // lwz r11,9716(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 9716);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226e260
  if (!cr6.eq) goto loc_8226E260;
loc_8226E25C:
  // li r4,0
  r4 = uint64_t(int64_t(0));
loc_8226E260:
  // mr r3,r31
  r3 = r31;
  // bl 0x82270848
  // (left out: dead in C++)
  { const lifted::Result o = f82270848(r1, r13, r3, r4, r7, f1); r3 = o.r3; f1 = o.f1; }
  // lwz r11,9708(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 9708);
  // lwz r9,24852(r27)
  r9 = guest::LoadU32(uint32_t(r27) + 24852);
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // lwz r11,24932(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24932);
  // beq cr6,0x8226e288
  if (cr6.eq) goto loc_8226E288;
  // lwz r10,28180(r29)
  r10 = guest::LoadU32(uint32_t(r29) + 28180);
  // cmplwi cr6,r10,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r10), 0, so);
  // bne cr6,0x8226e29c
  if (!cr6.eq) goto loc_8226E29C;
loc_8226E288:
  // lwz r10,0(r11)
  r10 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // cmpwi cr6,r10,3
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 3, so);
  // bne cr6,0x8226e29c
  if (!cr6.eq) goto loc_8226E29C;
  // cmpwi cr6,r9,2
  cr6 = lifted::Compare<int32_t>(int32_t(r9), 2, so);
  // beq cr6,0x8226e2bc
  if (cr6.eq) goto loc_8226E2BC;
loc_8226E29C:
  // lwz r10,9716(r31)
  r10 = guest::LoadU32(uint32_t(r31) + 9716);
  // cmpwi cr6,r10,0
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 0, so);
  // bne cr6,0x8226e310
  if (!cr6.eq) goto loc_8226E310;
  // lwz r10,0(r11)
  r10 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // cmpwi cr6,r10,0
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 0, so);
  // bne cr6,0x8226e310
  if (!cr6.eq) goto loc_8226E310;
  // cmpwi cr6,r9,2
  cr6 = lifted::Compare<int32_t>(int32_t(r9), 2, so);
  // bne cr6,0x8226e310
  if (!cr6.eq) goto loc_8226E310;
loc_8226E2BC:
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,234
  r4 = uint64_t(int64_t(234));
  // mr r3,r28
  r3 = r28;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226E2D8, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,234
  r4 = uint64_t(int64_t(234));
  // mr r3,r28
  r3 = r28;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8226E2E4, r31)); r3 = o.r3; f1 = o.f1; }
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,1
  r6 = uint64_t(int64_t(1));
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // li r4,235
  r4 = uint64_t(int64_t(235));
  // mr r3,r28
  r3 = r28;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226E300, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,235
  r4 = uint64_t(int64_t(235));
  // mr r3,r28
  r3 = r28;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8226E30C, r31)); r3 = o.r3; f1 = o.f1; }
  // b 0x8226e36c
  goto loc_8226E36C;
loc_8226E310:
  // lwz r11,0(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 0);
  // mr r3,r28
  r3 = r28;
  // lwz r10,9672(r31)
  r10 = guest::LoadU32(uint32_t(r31) + 9672);
  // add r4,r11,r10
  r4 = r11 + r10;
  // bl 0x8211bc18
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::IsNamedActive(LIFTED_ARGS(0x8226E324, r31)); r3 = o.r3; f1 = o.f1; }
  // cmpwi r3,0
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  // bne 0x8226e36c
  if (!cr0.eq) goto loc_8226E36C;
  // lwz r11,24932(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24932);
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // lwz r10,9672(r31)
  r10 = guest::LoadU32(uint32_t(r31) + 9672);
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // mr r3,r28
  r3 = r28;
  // lwz r11,0(r11)
  r11 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // add r4,r11,r10
  r4 = r11 + r10;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226E354, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24932(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24932);
  // lwz r10,9672(r31)
  r10 = guest::LoadU32(uint32_t(r31) + 9672);
  // mr r3,r28
  r3 = r28;
  // lwz r11,0(r11)
  r11 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // add r4,r11,r10
  r4 = r11 + r10;
  // bl 0x8211dde0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopNamed(LIFTED_ARGS(0x8226E36C, r31)); r3 = o.r3; f1 = o.f1; }
loc_8226E36C:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // bl 0x822708c0
  // (left out: dead in C++)
  r3 = f822708C0(r1, r13, r3, r4);
  // lwz r11,24852(r27)
  r11 = guest::LoadU32(uint32_t(r27) + 24852);
  // mr r3,r31
  r3 = r31;
  // cmpwi cr6,r11,2
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 2, so);
  // lwz r11,24932(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24932);
  // lwz r4,0(r11)
  r4 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // bne cr6,0x8226e398
  if (!cr6.eq) goto loc_8226E398;
  // bl 0x8226c500
  // (left out: dead in C++)
  { const lifted::Result o = f8226C500(r1, r13, r3, r4, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // b 0x8226e39c
  goto loc_8226E39C;
loc_8226E398:
  // bl 0x8226c618
  // (left out: dead in C++)
  { const lifted::Result o = f8226C618(r1, r13, r4, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
loc_8226E39C:
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,0(r26)
  guest::StoreU32(uint32_t(r26) + 0, uint32_t(r11));
loc_8226E3A4:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r28
  r3 = r28;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x8226E3B0, r31)); r3 = o.r3; f1 = o.f1; }
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // addi r1,r1,144
  r1 = uint64_t(int64_t(int64_t(r1) + 144));
  // b 0x825a6ed0
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226E3C0: lifted from generated/ by lift.py.
lifted::Result f8226E3C0(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_8226E3C0 (lifted)");
  uint64_t r5 = 0, r11 = 0, r12 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e88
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
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // mr r28,r4
  r28 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226E3EC, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r28)
  r11 = guest::LoadU32(uint32_t(r28) + 0);
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226e4c0
  if (!cr6.eq) goto loc_8226E4C0;
  // lis r30,-32127
  r30 = uint64_t(int64_t(-2105475072));
  // lwz r11,24932(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24932);
  // lwz r11,0(r11)
  r11 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226e41c
  if (!cr6.eq) goto loc_8226E41C;
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r29
  r3 = r29;
  // bl 0x8226c500
  // (left out: dead in C++)
  { const lifted::Result o = f8226C500(r1, r13, r3, r4, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
loc_8226E41C:
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226E42C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,5
  r4 = uint64_t(int64_t(5));
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226E434, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r7,67
  r7 = uint64_t(int64_t(67));
  // li r6,235
  r6 = uint64_t(int64_t(235));
  // li r5,205
  r5 = uint64_t(int64_t(205));
  // mr r3,r31
  r3 = r31;
  // bl 0x821e7da0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiNode::SetRgb(LIFTED_ARGS(0x8226E44C, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24932(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24932);
  // lwz r11,0(r11)
  r11 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226e490
  if (!cr6.eq) goto loc_8226E490;
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // lwz r4,9672(r29)
  r4 = guest::LoadU32(uint32_t(r29) + 9672);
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
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226E478, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24932(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 24932);
  // lwz r10,9672(r29)
  r10 = guest::LoadU32(uint32_t(r29) + 9672);
  // mr r3,r31
  r3 = r31;
  // lwz r11,0(r11)
  r11 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // add r4,r10,r11
  r4 = r10 + r11;
  // bl 0x8211dde0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopNamed(LIFTED_ARGS(0x8226E490, r31)); r3 = o.r3; f1 = o.f1; }
loc_8226E490:
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,248
  r4 = uint64_t(int64_t(248));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226E4AC, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,248
  r4 = uint64_t(int64_t(248));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dde0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopNamed(LIFTED_ARGS(0x8226E4B8, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,0(r28)
  guest::StoreU32(uint32_t(r28) + 0, uint32_t(r11));
loc_8226E4C0:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x8226E4CC, r31)); r3 = o.r3; f1 = o.f1; }
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // addi r1,r1,128
  r1 = uint64_t(int64_t(int64_t(r1) + 128));
  // b 0x825a6ed8
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226E4D8: lifted from generated/ by lift.py.
lifted::Result f8226E4D8(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, double f1) {
  ITC_NATIVE_RUNNING("sub_8226E4D8 (lifted)");
  uint64_t r5 = 0, r10 = 0, r11 = 0, r12 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e88
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-128(r1)
  ea = -128 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r30,r3
  r30 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // mr r29,r4
  r29 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226E504, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 0);
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226e600
  if (!cr6.eq) goto loc_8226E600;
  // lis r28,-32127
  r28 = uint64_t(int64_t(-2105475072));
  // lwz r11,24932(r28)
  r11 = guest::LoadU32(uint32_t(r28) + 24932);
  // lwz r10,0(r11)
  r10 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // cmpwi cr6,r10,0
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 0, so);
  // bne cr6,0x8226e538
  if (!cr6.eq) goto loc_8226E538;
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r30
  r3 = r30;
  // bl 0x8226c500
  // (left out: dead in C++)
  { const lifted::Result o = f8226C500(r1, r13, r3, r4, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24932(r28)
  r11 = guest::LoadU32(uint32_t(r28) + 24932);
loc_8226E538:
  // lwz r11,0(r11)
  r11 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226e5a0
  if (!cr6.eq) goto loc_8226E5A0;
  // mr r3,r31
  r3 = r31;
  // lwz r4,9672(r30)
  r4 = guest::LoadU32(uint32_t(r30) + 9672);
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8226E550, r31)); r3 = o.r3; f1 = o.f1; }
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,234
  r4 = uint64_t(int64_t(234));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226E56C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,234
  r4 = uint64_t(int64_t(234));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8226E578, r31)); r3 = o.r3; f1 = o.f1; }
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,1
  r6 = uint64_t(int64_t(1));
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // li r4,235
  r4 = uint64_t(int64_t(235));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226E594, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,235
  r4 = uint64_t(int64_t(235));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8226E5A0, r31)); r3 = o.r3; f1 = o.f1; }
loc_8226E5A0:
  // li r4,248
  r4 = uint64_t(int64_t(248));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211df20
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FinishNamed(LIFTED_ARGS(0x8226E5AC, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,1
  r5 = uint64_t(int64_t(1));
  // li r4,8
  r4 = uint64_t(int64_t(8));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226E5BC, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,5
  r4 = uint64_t(int64_t(5));
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226E5C4, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r7,179
  r7 = uint64_t(int64_t(179));
  // li r6,179
  r6 = uint64_t(int64_t(179));
  // li r5,179
  r5 = uint64_t(int64_t(179));
  // mr r3,r31
  r3 = r31;
  // bl 0x821e7da0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiNode::SetRgb(LIFTED_ARGS(0x8226E5DC, r31)); r3 = o.r3; f1 = o.f1; }
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,249
  r4 = uint64_t(int64_t(249));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226E5F8, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,0(r29)
  guest::StoreU32(uint32_t(r29) + 0, uint32_t(r11));
loc_8226E600:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x8226E60C, r31)); r3 = o.r3; f1 = o.f1; }
  // cntlzw r11,r3
  r11 = uint32_t(r3) == 0 ? 32 : __builtin_clz(uint32_t(r3));
  // rlwinm r3,r11,27,31,31
  r3 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 27) & 0x1;
  // addi r1,r1,128
  r1 = uint64_t(int64_t(int64_t(r1) + 128));
  // b 0x825a6ed8
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8226E620: lifted from generated/ by lift.py.
lifted::Result f8226E620(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_8226E620 (lifted)");
  uint64_t r5 = 0, r11 = 0, r12 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f0 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  lifted::Temp temp{};
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e80
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-144(r1)
  ea = -144 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // mr r30,r3
  r30 = r3;
  // addi r3,r11,23756
  r3 = uint64_t(int64_t(int64_t(r11) + 23756));
  // li r11,39
  r11 = uint64_t(int64_t(39));
  // mr r26,r4
  r26 = r4;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x8211b3f0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovies::Find(LIFTED_ARGS(0x8226E64C, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r26)
  r11 = guest::LoadU32(uint32_t(r26) + 0);
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::UiMovieTableValue(uint32_t(r3)).value_address());
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x8226e878
  if (!cr6.eq) goto loc_8226E878;
  // li r5,9
  r5 = uint64_t(int64_t(9));
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a130
  // (left out: dead in C++)
  r3 = game::UiMovie::ResetNodeFields(r1, r13, r3, r4, r5);
  // lis r11,-32127
  r11 = uint64_t(int64_t(-2105475072));
  // li r5,2
  r5 = uint64_t(int64_t(2));
  // li r4,5
  r4 = uint64_t(int64_t(5));
  // mr r3,r31
  r3 = r31;
  // lwz r11,24848(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 24848);
  // addi r11,r11,0
  r11 = uint64_t(int64_t(int64_t(r11) + 0));
  // cntlzw r11,r11
  r11 = uint32_t(r11) == 0 ? 32 : __builtin_clz(uint32_t(r11));
  // rlwinm r11,r11,27,31,31
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 27) & 0x1;
  // xori r29,r11,1
  r29 = r11 ^ 1;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226E694, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r28,r3
  r28 = r3;
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,5
  r4 = uint64_t(int64_t(5));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226E6A8, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r27,r3
  r27 = r3;
  // li r4,3
  r4 = uint64_t(int64_t(3));
  // mr r3,r28
  r3 = r28;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226E6B8, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r11,r3
  r11 = r3;
  // li r4,7
  r4 = uint64_t(int64_t(7));
  // mr r3,r27
  r3 = r27;
  // stw r29,80(r11)
  guest::StoreU32(schema::UiMovieNode(uint32_t(r11)).visible_address(), uint32_t(r29));
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226E6CC, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r11,r3
  r11 = r3;
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,5
  r4 = uint64_t(int64_t(5));
  // mr r3,r31
  r3 = r31;
  // stw r29,80(r11)
  guest::StoreU32(schema::UiMovieNode(uint32_t(r11)).visible_address(), uint32_t(r29));
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226E6E4, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,5
  r4 = uint64_t(int64_t(5));
  // mr r29,r3
  r29 = r3;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226E6F0, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r5,320
  r5 = uint64_t(int64_t(320));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c7e8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeText(LIFTED_ARGS(0x8226E700, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,6
  r4 = uint64_t(int64_t(6));
  // mr r3,r29
  r3 = r29;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226E70C, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r5,321
  r5 = uint64_t(int64_t(321));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c7e8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeText(LIFTED_ARGS(0x8226E71C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,7
  r4 = uint64_t(int64_t(7));
  // mr r3,r29
  r3 = r29;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226E728, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // li r5,323
  r5 = uint64_t(int64_t(323));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c7e8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetNodeText(LIFTED_ARGS(0x8226E738, r31)); r3 = o.r3; f1 = o.f1; }
  // li r6,4
  r6 = uint64_t(int64_t(4));
  // li r5,8
  r5 = uint64_t(int64_t(8));
  // li r4,5
  r4 = uint64_t(int64_t(5));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211c1f8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::SetText(LIFTED_ARGS(0x8226E74C, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r29,-32127
  r29 = uint64_t(int64_t(-2105475072));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // mr r3,r30
  r3 = r30;
  // lwz r11,24932(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 24932);
  // lwz r4,0(r11)
  r4 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // bl 0x8226c798
  // (left out: dead in C++)
  { const lifted::Result o = f8226C798(r1, r13, r3, r4, r5, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // lwz r6,9688(r30)
  r6 = guest::LoadU32(uint32_t(r30) + 9688);
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r30
  r3 = r30;
  // mr r5,r6
  r5 = r6;
  // bl 0x8226c3b0
  // (left out: dead in C++)
  { const lifted::Result o = f8226C3B0(r1, r13, r3, r4, r5, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // lwz r6,9692(r30)
  r6 = guest::LoadU32(uint32_t(r30) + 9692);
  // li r4,1
  r4 = uint64_t(int64_t(1));
  // mr r3,r30
  r3 = r30;
  // mr r5,r6
  r5 = r6;
  // bl 0x8226c3b0
  // (left out: dead in C++)
  { const lifted::Result o = f8226C3B0(r1, r13, r3, r4, r5, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // lwz r6,9696(r30)
  r6 = guest::LoadU32(uint32_t(r30) + 9696);
  // li r4,2
  r4 = uint64_t(int64_t(2));
  // mr r3,r30
  r3 = r30;
  // mr r5,r6
  r5 = r6;
  // bl 0x8226c3b0
  // (left out: dead in C++)
  { const lifted::Result o = f8226C3B0(r1, r13, r3, r4, r5, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // mr r3,r30
  r3 = r30;
  // bl 0x82270a20
  // (left out: dead in C++)
  r3 = f82270A20(r1, r13);
  // mr r3,r31
  r3 = r31;
  // lwz r5,9664(r30)
  r5 = guest::LoadU32(uint32_t(r30) + 9664);
  // lwz r4,9660(r30)
  r4 = guest::LoadU32(uint32_t(r30) + 9660);
  // bl 0x8211a578
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::FindNode(LIFTED_ARGS(0x8226E7B8, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24932(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 24932);
  // lwz r4,9668(r30)
  r4 = guest::LoadU32(uint32_t(r30) + 9668);
  // lwz r29,0(r11)
  r29 = schema::FrontEndMenu(uint32_t(r11)).cursor_bits();
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8226E7C8, r31)); r3 = o.r3; f1 = o.f1; }
  // mulli r11,r29,40
  r11 = uint64_t(int64_t(static_cast<int64_t>(r29 * static_cast<uint64_t>(40))));
  // extsw r10,r11
  r10 = uint64_t(int64_t(int32_t(r11)));
  // mr r11,r3
  r11 = r3;
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // std r10,80(r1)
  guest::StoreU64(uint32_t(r1) + 80, r10);
  // lfd f0,80(r1)
  lifted::ScalarFloatMode();
  f0 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 80)));
  // fcfid f0,f0
  f0 = double(std::bit_cast<int64_t>(f0));
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // frsp f0,f0
  f0 = double(float(f0));
  // stfs f0,16(r11)
  temp.f32 = float(f0);
  guest::StoreU32(schema::UiMovieNode(uint32_t(r11)).y_address(), temp.u32);
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226E804, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dde0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopNamed(LIFTED_ARGS(0x8226E810, r31)); r3 = o.r3; f1 = o.f1; }
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,255
  r4 = uint64_t(int64_t(255));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226E82C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,255
  r4 = uint64_t(int64_t(255));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dde0
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::LoopNamed(LIFTED_ARGS(0x8226E838, r31)); r3 = o.r3; f1 = o.f1; }
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r7,0
  r7 = uint64_t(int64_t(0));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,261
  r4 = uint64_t(int64_t(261));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211dac8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::PlayNamed(LIFTED_ARGS(0x8226E854, r31)); r3 = o.r3; f1 = o.f1; }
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
  { const lifted::Result o = game::ScreenFades::FadeIn(LIFTED_ARGS(0x8226E870, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,0(r26)
  guest::StoreU32(uint32_t(r26) + 0, uint32_t(r11));
loc_8226E878:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // bl 0x8211e1b8
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Run(LIFTED_ARGS(0x8226E884, r31)); r3 = o.r3; f1 = o.f1; }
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
  // rlwinm r11,r11,27,31,31
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 27) & 0x1;
  // xori r11,r11,1
  r11 = r11 ^ 1;
  // cntlzw r11,r11
  r11 = uint32_t(r11) == 0 ? 32 : __builtin_clz(uint32_t(r11));
  // rlwinm r3,r11,27,31,31
  r3 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 27) & 0x1;
  // addi r1,r1,144
  r1 = uint64_t(int64_t(int64_t(r1) + 144));
  // b 0x825a6ed0
  // (left out: dead in C++)
  return {r3, f1};
}

lifted::Result e82263840(const lifted::Args& a) {
  return f82263840(a.r1, a.r13, a.r[0], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e82263920(const lifted::Args& a) {
  return {f82263920(a.r1, a.r13), a.f[0]};
}

lifted::Result e822639C8(const lifted::Args& a) {
  return {f822639C8(a.r1, a.r13), a.f[0]};
}

lifted::Result e82263A98(const lifted::Args& a) {
  return {f82263A98(a.r1, a.r13), a.f[0]};
}

lifted::Result e82263B68(const lifted::Args& a) {
  return f82263B68(a.r1, a.r13, a.r[0], a.r[3], a.r[4], a.r[5], a.r[6], a.f[0]);
}

lifted::Result e82263E20(const lifted::Args& a) {
  return f82263E20(a.r1, a.r13, a.r[0], a.r[1], a.r[4], a.r[5], a.r[6], a.f[0]);
}

lifted::Result e822642B8(const lifted::Args& a) {
  return f822642B8(a.r1, a.r13, a.r[0], a.r[1], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e822643C0(const lifted::Args& a) {
  return f822643C0(a.r1, a.r13, a.r[0], a.r[1], a.r[4], a.r[5], a.r[6], a.f[0]);
}

lifted::Result e822645B0(const lifted::Args& a) {
  return f822645B0(a.r1, a.r13, a.r[0], a.r[1], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e82264A38(const lifted::Args& a) {
  return f82264A38(a.r1, a.r13, a.r[0], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e822688B8(const lifted::Args& a) {
  f822688B8(a.r[0]);
  return {a.r[0], a.f[0]};
}

lifted::Result e822688C8(const lifted::Args& a) {
  f822688C8(a.r[0]);
  return {a.r[0], a.f[0]};
}

lifted::Result e822688D8(const lifted::Args& a) {
  f822688D8(a.r[0]);
  return {a.r[0], a.f[0]};
}

lifted::Result e82268FC8(const lifted::Args& a) {
  f82268FC8(a.r[0]);
  return {a.r[0], a.f[0]};
}

lifted::Result e82269710(const lifted::Args& a) {
  return f82269710(a.r1, a.r13, a.r[4], a.r[5], a.r[6], a.f[0]);
}

lifted::Result e82269750(const lifted::Args& a) {
  f82269750(a.r[0], a.r[1]);
  return {a.r[0], a.f[0]};
}

lifted::Result e82269898(const lifted::Args& a) {
  return {f82269898(a.r1, a.r13), a.f[0]};
}

lifted::Result e8226ABE0(const lifted::Args& a) {
  return f8226ABE0(a.r1, a.r13, a.r[0], a.r[1], a.r[4], a.r[5], a.f[0]);
}

lifted::Result e8226ACB0(const lifted::Args& a) {
  return f8226ACB0(a.r1, a.r13, a.r[0], a.r[1], a.r[4], a.f[0]);
}

lifted::Result e8226ADB0(const lifted::Args& a) {
  return f8226ADB0(a.r1, a.r13, a.r[1], a.r[4], a.r[5], a.f[0]);
}

lifted::Result e8226AE88(const lifted::Args& a) {
  return f8226AE88(a.r1, a.r13, a.r[0], a.r[1], a.r[5], a.f[0]);
}

lifted::Result e8226AF50(const lifted::Args& a) {
  return f8226AF50(a.r1, a.r13, a.r[0], a.r[1], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e8226AFD8(const lifted::Args& a) {
  return f8226AFD8(a.r1, a.r13, a.r[0], a.r[1], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e8226B120(const lifted::Args& a) {
  return f8226B120(a.r1, a.r13, a.r[0], a.r[1], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e8226B1A8(const lifted::Args& a) {
  return f8226B1A8(a.r1, a.r13, a.r[0], a.r[1], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e8226B2F0(const lifted::Args& a) {
  return f8226B2F0(a.r1, a.r13, a.r[0], a.r[1], a.r[4], a.r[5], a.f[0]);
}

lifted::Result e8226B4D0(const lifted::Args& a) {
  return f8226B4D0(a.r1, a.r13, a.r[1], a.r[4], a.r[5], a.f[0]);
}

lifted::Result e8226B620(const lifted::Args& a) {
  return f8226B620(a.r1, a.r13, a.r[1], a.r[4], a.r[5], a.f[0]);
}

lifted::Result e8226B780(const lifted::Args& a) {
  return f8226B780(a.r1, a.r13, a.r[1], a.r[5], a.f[0]);
}

lifted::Result e8226B830(const lifted::Args& a) {
  return f8226B830(a.r1, a.r13, a.r[0], a.r[1], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e8226B940(const lifted::Args& a) {
  return f8226B940(a.r1, a.r13, a.r[0], a.r[1], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e8226BBB8(const lifted::Args& a) {
  return f8226BBB8(a.r1, a.r13, a.r[0], a.r[4], a.r[5], a.r[6], a.f[0]);
}

lifted::Result e8226BCB8(const lifted::Args& a) {
  return f8226BCB8(a.r1, a.r13, a.r[1], a.r[2], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e8226C230(const lifted::Args& a) {
  return f8226C230(a.r1, a.r13, a.r[0], a.r[1], a.r[2], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e8226C3B0(const lifted::Args& a) {
  return f8226C3B0(a.r1, a.r13, a.r[0], a.r[1], a.r[2], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e8226C500(const lifted::Args& a) {
  return f8226C500(a.r1, a.r13, a.r[0], a.r[1], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e8226C618(const lifted::Args& a) {
  return f8226C618(a.r1, a.r13, a.r[1], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e8226C6E0(const lifted::Args& a) {
  return f8226C6E0(a.r1, a.r13, a.r[0], a.r[1], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e8226C798(const lifted::Args& a) {
  return f8226C798(a.r1, a.r13, a.r[0], a.r[1], a.r[2], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e8226C898(const lifted::Args& a) {
  return f8226C898(a.r1, a.r13, a.r[0], a.r[1], a.r[2], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e8226C9E0(const lifted::Args& a) {
  return f8226C9E0(a.r1, a.r13, a.r[0], a.r[1], a.r[2], a.r[4], a.r[5], a.r[6], a.f[0]);
}

lifted::Result e8226CB40(const lifted::Args& a) {
  return f8226CB40(a.r1, a.r13, a.r[0], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e8226D0A0(const lifted::Args& a) {
  return f8226D0A0(a.r1, a.r13, a.r[0], a.r[3], a.r[4], a.r[5], a.r[6], a.f[0]);
}

lifted::Result e8226D7B0(const lifted::Args& a) {
  return f8226D7B0(a.r1, a.r13, a.r[0], a.r[1], a.r[3], a.r[4], a.r[5], a.r[6], a.f[0]);
}

lifted::Result e8226DAD8(const lifted::Args& a) {
  return f8226DAD8(a.r1, a.r13, a.r[0], a.r[1], a.r[4], a.r[5], a.r[6], a.f[0]);
}

lifted::Result e8226DC18(const lifted::Args& a) {
  return f8226DC18(a.r1, a.r13, a.r[0], a.r[1], a.r[4], a.r[5], a.r[6], a.f[0]);
}

lifted::Result e8226DDA0(const lifted::Args& a) {
  return f8226DDA0(a.r1, a.r13, a.r[0], a.r[1], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e8226E000(const lifted::Args& a) {
  return f8226E000(a.r1, a.r13, a.r[0], a.r[1], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e8226E1C8(const lifted::Args& a) {
  return f8226E1C8(a.r1, a.r13, a.r[0], a.r[1], a.r[3], a.r[4], a.r[5], a.f[0]);
}

lifted::Result e8226E3C0(const lifted::Args& a) {
  return f8226E3C0(a.r1, a.r13, a.r[0], a.r[1], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e8226E4D8(const lifted::Args& a) {
  return f8226E4D8(a.r1, a.r13, a.r[0], a.r[1], a.r[3], a.r[4], a.r[5], a.r[6], a.f[0]);
}

lifted::Result e8226E620(const lifted::Args& a) {
  return f8226E620(a.r1, a.r13, a.r[0], a.r[1], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

namespace {

const Registration kEntries[] = {
    {0x82263840, e82263840},
    {0x82263920, e82263920},
    {0x822639C8, e822639C8},
    {0x82263A98, e82263A98},
    {0x82263B68, e82263B68},
    {0x82263E20, e82263E20},
    {0x822642B8, e822642B8},
    {0x822643C0, e822643C0},
    {0x822645B0, e822645B0},
    {0x82264A38, e82264A38},
    {0x822688B8, e822688B8},
    {0x822688C8, e822688C8},
    {0x822688D8, e822688D8},
    {0x82268FC8, e82268FC8},
    {0x82269710, e82269710},
    {0x82269750, e82269750},
    {0x82269898, e82269898},
    {0x8226ABE0, e8226ABE0},
    {0x8226ACB0, e8226ACB0},
    {0x8226ADB0, e8226ADB0},
    {0x8226AE88, e8226AE88},
    {0x8226AF50, e8226AF50},
    {0x8226AFD8, e8226AFD8},
    {0x8226B120, e8226B120},
    {0x8226B1A8, e8226B1A8},
    {0x8226B2F0, e8226B2F0},
    {0x8226B4D0, e8226B4D0},
    {0x8226B620, e8226B620},
    {0x8226B780, e8226B780},
    {0x8226B830, e8226B830},
    {0x8226B940, e8226B940},
    {0x8226BBB8, e8226BBB8},
    {0x8226BCB8, e8226BCB8},
    {0x8226C230, e8226C230},
    {0x8226C3B0, e8226C3B0},
    {0x8226C500, e8226C500},
    {0x8226C618, e8226C618},
    {0x8226C6E0, e8226C6E0},
    {0x8226C798, e8226C798},
    {0x8226C898, e8226C898},
    {0x8226C9E0, e8226C9E0},
    {0x8226CB40, e8226CB40},
    {0x8226D0A0, e8226D0A0},
    {0x8226D7B0, e8226D7B0},
    {0x8226DAD8, e8226DAD8},
    {0x8226DC18, e8226DC18},
    {0x8226DDA0, e8226DDA0},
    {0x8226E000, e8226E000},
    {0x8226E1C8, e8226E1C8},
    {0x8226E3C0, e8226E3C0},
    {0x8226E4D8, e8226E4D8},
    {0x8226E620, e8226E620},
};

const bool kRegistered =
    (Register(kEntries, std::size(kEntries), &ITC_FLAG(native_lifted_038)), true);

}  // namespace

}  // namespace lifted
