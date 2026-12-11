// Lift sweep batch 036 (docs/loops/lift-sweep.md): written by
// itc_recomp/tools/lift.py from generated/. Don't edit it by hand: run the
// tool again.

#include "lifted/entries.h"
#include "lifted/functions.h"
#include "lifted/names.h"
#include "lifted/sdk.h"
#include "schema/boot_mode.h"
#include "schema/car_physics.h"
#include "schema/career.h"
#include "schema/data_tables.h"
#include "schema/frame_driver.h"
#include "schema/mode_tick.h"
#include "schema/race_event.h"
#include "schema/race_hud_machine.h"
#include "schema/race_states.h"
#include "schema/std_string.h"
#include "schema/strings_and_font.h"
#include "schema/tuning_pages.h"
#include "schema/tuning_screen.h"
#include "schema/ui_movies_game.h"
#include "schema/vehicle_accessors.h"

#include "base/flags.h"
#include "base/log.h"

#include <bit>
#include <cstdlib>

#include "helpers/clock.h"

ITC_FLAG_BOOL(native_lifted_036, true, "ITC",
              "Run lift sweep batch 036's functions as lifted C++ (src/lifted/, "
              "docs/loops/lift-sweep.md) instead of the recompiled ones.");

// A call by address or an import passes every argument register and its
// return address and r31 (the per-object recorder's pairing key reads it).
#define LIFTED_ARGS(lr, r31) \
  lifted::Args { r1, r13, {r3, r4, r5, r6, r7, r8, r9, r10}, \
                 {f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12, f13}, {}, uint32_t(lr), \
                 uint32_t(r31) }

namespace lifted {

// sub_82091398: lifted from generated/ by lift.py.
lifted::Result f82091398(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_82091398 (lifted)");
  uint64_t r11 = 0, r12 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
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
  // mr r31,r3
  r31 = r3;
  // mr r29,r4
  r29 = r4;
  // mr r30,r5
  r30 = r5;
  // lwz r11,20(r31)
  r11 = guest::LoadU32(schema::StdString(uint32_t(r31)).length_address());
  // cmplw cr6,r11,r29
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), uint32_t(r29), so);
  // bge cr6,0x820913c0
  if (!cr6.lt) goto loc_820913C0;
  // bl 0x825a6b18
  // (left out: dead in C++)
  { const lifted::Result o = f825A6B18(r1, r13, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
loc_820913C0:
  // lwz r11,20(r31)
  r11 = guest::LoadU32(schema::StdString(uint32_t(r31)).length_address());
  // subf r9,r29,r11
  r9 = r11 - r29;
  // cmplw cr6,r9,r30
  cr6 = lifted::Compare<uint32_t>(uint32_t(r9), uint32_t(r30), so);
  // bge cr6,0x820913d4
  if (!cr6.lt) goto loc_820913D4;
  // mr r30,r9
  r30 = r9;
loc_820913D4:
  // cmplwi cr6,r30,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r30), 0, so);
  // beq cr6,0x82091448
  if (cr6.eq) goto loc_82091448;
  // lwz r8,24(r31)
  r8 = guest::LoadU32(schema::StdString(uint32_t(r31)).capacity_address());
  // addi r28,r31,4
  r28 = uint64_t(int64_t(int64_t(r31) + 4));
  // cmplwi cr6,r8,16
  cr6 = lifted::Compare<uint32_t>(uint32_t(r8), 16, so);
  // blt cr6,0x820913f4
  if (cr6.lt) goto loc_820913F4;
  // lwz r11,0(r28)
  r11 = guest::LoadU32(schema::StdString(uint32_t(r28) - 4).block_address());
  // b 0x820913f8
  goto loc_820913F8;
loc_820913F4:
  // mr r11,r28
  r11 = r28;
loc_820913F8:
  // cmplwi cr6,r8,16
  cr6 = lifted::Compare<uint32_t>(uint32_t(r8), 16, so);
  // blt cr6,0x82091408
  if (cr6.lt) goto loc_82091408;
  // lwz r10,0(r28)
  r10 = guest::LoadU32(schema::StdString(uint32_t(r28) - 4).block_address());
  // b 0x8209140c
  goto loc_8209140C;
loc_82091408:
  // mr r10,r28
  r10 = r28;
loc_8209140C:
  // add r11,r11,r29
  r11 = r11 + r29;
  // subf r6,r30,r9
  r6 = r9 - r30;
  // add r5,r11,r30
  r5 = r11 + r30;
  // subf r4,r29,r8
  r4 = r8 - r29;
  // add r3,r10,r29
  r3 = r10 + r29;
  // bl 0x825a7348
  // (left out: dead in C++)
  { const lifted::Result o = game::memmove_s(LIFTED_ARGS(0x82091424, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,20(r31)
  r11 = guest::LoadU32(schema::StdString(uint32_t(r31)).length_address());
  // lwz r10,24(r31)
  r10 = guest::LoadU32(schema::StdString(uint32_t(r31)).capacity_address());
  // subf r11,r30,r11
  r11 = r11 - r30;
  // cmplwi cr6,r10,16
  cr6 = lifted::Compare<uint32_t>(uint32_t(r10), 16, so);
  // blt cr6,0x8209143c
  if (cr6.lt) goto loc_8209143C;
  // lwz r28,0(r28)
  r28 = guest::LoadU32(schema::StdString(uint32_t(r28) - 4).block_address());
loc_8209143C:
  // li r10,0
  r10 = uint64_t(int64_t(0));
  // stw r11,20(r31)
  guest::StoreU32(schema::StdString(uint32_t(r31)).length_address(), uint32_t(r11));
  // stbx r10,r28,r11
  guest::StoreU8(uint32_t(r28) + uint32_t(r11), uint8_t(r10));
loc_82091448:
  // mr r3,r31
  r3 = r31;
  // addi r1,r1,128
  r1 = uint64_t(int64_t(int64_t(r1) + 128));
  // b 0x825a6ed8
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_82091BF8: lifted from generated/ by lift.py.
uint64_t f82091BF8(uint64_t r3, uint64_t r4) {
  ITC_NATIVE_RUNNING("sub_82091BF8 (lifted)");
  uint64_t r8 = 0, r9 = 0, r10 = 0, r11 = 0;
  lifted::Cr cr0, cr6;
  uint8_t ca = 0, so = 0;
  lifted::Temp temp{};
  // lwz r10,4(r3)
  r10 = guest::LoadU32(schema::FrameDriverListenerMap(uint32_t(r3)).head_address());
  // lwz r11,4(r10)
  r11 = schema::FrameDriverMapNode(uint32_t(r10)).parent_bits();
  // lbz r9,21(r11)
  r9 = schema::FrameDriverMapNode(uint32_t(r11)).is_nil_bits();
  // cmplwi cr6,r9,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r9), 0, so);
  // bne cr6,0x82091c40
  if (!cr6.eq) goto loc_82091C40;
  // lwz r9,0(r4)
  r9 = guest::LoadU32(schema::FrameDriverListenerKey(uint32_t(r4)).key_address());
loc_82091C10:
  // lwz r8,12(r11)
  r8 = schema::FrameDriverMapNode(uint32_t(r11)).key_bits();
  // subfc r8,r9,r8
  ca = uint32_t(r8) >= uint32_t(r9);
  r8 = r8 - r9;
  // subfe r8,r8,r8
  temp.u8 = (~uint32_t(r8) + uint32_t(r8) < ~uint32_t(r8)) | (~uint32_t(r8) + uint32_t(r8) + ca < ca);
  r8 = ~r8 + r8 + ca;
  ca = temp.u8;
  // clrlwi. r8,r8,31
  r8 = uint32_t(r8) & 0x1;
  cr0 = lifted::Compare<int32_t>(int32_t(r8), 0, so);
  // beq 0x82091c2c
  if (cr0.eq) goto loc_82091C2C;
  // lwz r11,8(r11)
  r11 = schema::FrameDriverMapNode(uint32_t(r11)).right_bits();
  // b 0x82091c34
  goto loc_82091C34;
loc_82091C2C:
  // mr r10,r11
  r10 = r11;
  // lwz r11,0(r11)
  r11 = schema::FrameDriverMapNode(uint32_t(r11)).left_bits();
loc_82091C34:
  // lbz r8,21(r11)
  r8 = schema::FrameDriverMapNode(uint32_t(r11)).is_nil_bits();
  // cmplwi cr6,r8,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r8), 0, so);
  // beq cr6,0x82091c10
  if (cr6.eq) goto loc_82091C10;
loc_82091C40:
  // mr r3,r10
  r3 = r10;
  // blr
  return r3;
}

// sub_82091F58: lifted from generated/ by lift.py.
uint64_t f82091F58(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5) {
  ITC_NATIVE_RUNNING("sub_82091F58 (lifted)");
  uint64_t r9 = 0, r10 = 0, r11 = 0, r12 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f1 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t ca = 0, so = 0;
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
  // mr r29,r3
  r29 = r3;
  // addi r3,r1,80
  r3 = uint64_t(int64_t(int64_t(r1) + 80));
  // mr r31,r4
  r31 = r4;
  // mr r30,r5
  r30 = r5;
  // bl 0x82099f50
  // (left out: dead in C++)
  r3 = f82099F50(r1, r13, r3, r4, r5);
  // lwz r11,80(r1)
  r11 = guest::LoadU32(uint32_t(r1) + 80);
  // lwz r10,4(r31)
  r10 = guest::LoadU32(schema::FrameDriverListenerMap(uint32_t(r31)).head_address());
  // cmplwi cr6,r11,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 0, so);
  // beq cr6,0x82091f90
  if (cr6.eq) goto loc_82091F90;
  // cmplw cr6,r11,r31
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), uint32_t(r31), so);
  // beq cr6,0x82091f94
  if (cr6.eq) goto loc_82091F94;
loc_82091F90:
  // twi 31,r0,22
  lifted::Trap(22);
loc_82091F94:
  // lwz r11,84(r1)
  r11 = guest::LoadU32(uint32_t(r1) + 84);
  // subf r9,r11,r10
  r9 = r10 - r11;
  // cntlzw r9,r9
  r9 = uint32_t(r9) == 0 ? 32 : __builtin_clz(uint32_t(r9));
  // rlwinm. r9,r9,27,31,31
  r9 = __builtin_rotateleft64(uint32_t(r9) | (r9 << 32), 27) & 0x1;
  cr0 = lifted::Compare<int32_t>(int32_t(r9), 0, so);
  // bne 0x82091fc8
  if (!cr0.eq) goto loc_82091FC8;
  // lwz r11,12(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 12);
  // lwz r9,0(r30)
  r9 = guest::LoadU32(schema::FrameDriverListenerKey(uint32_t(r30)).key_address());
  // subfc r11,r11,r9
  ca = uint32_t(r9) >= uint32_t(r11);
  r11 = r9 - r11;
  // subfe r11,r11,r11
  temp.u8 = (~uint32_t(r11) + uint32_t(r11) < ~uint32_t(r11)) | (~uint32_t(r11) + uint32_t(r11) + ca < ca);
  r11 = ~r11 + r11 + ca;
  ca = temp.u8;
  // clrlwi. r11,r11,31
  r11 = uint32_t(r11) & 0x1;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne 0x82091fc8
  if (!cr0.eq) goto loc_82091FC8;
  // addi r11,r1,80
  r11 = uint64_t(int64_t(int64_t(r1) + 80));
  // b 0x82091fd4
  goto loc_82091FD4;
loc_82091FC8:
  // stw r10,92(r1)
  guest::StoreU32(uint32_t(r1) + 92, uint32_t(r10));
  // addi r11,r1,88
  r11 = uint64_t(int64_t(int64_t(r1) + 88));
  // stw r31,88(r1)
  guest::StoreU32(uint32_t(r1) + 88, uint32_t(r31));
loc_82091FD4:
  // lwz r10,0(r11)
  r10 = guest::LoadU32(uint32_t(r11) + 0);
  // mr r3,r29
  r3 = r29;
  // lwz r11,4(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 4);
  // stw r10,0(r29)
  guest::StoreU32(schema::FrameDriverMapIterator(uint32_t(r29)).map_address(), uint32_t(r10));
  // stw r11,4(r29)
  guest::StoreU32(schema::FrameDriverMapIterator(uint32_t(r29)).node_address(), uint32_t(r11));
  // addi r1,r1,128
  r1 = uint64_t(int64_t(int64_t(r1) + 128));
  // b 0x825a6edc
  // (left out: dead in C++)
  return r3;
}

// sub_82099F50: lifted from generated/ by lift.py.
uint64_t f82099F50(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5) {
  ITC_NATIVE_RUNNING("sub_82099F50 (lifted)");
  uint64_t r11 = 0, r12 = 0, r30 = 0, r31 = 0;
  double f1 = 0.0;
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
  // mr r30,r4
  r30 = r4;
  // mr r31,r3
  r31 = r3;
  // mr r4,r5
  r4 = r5;
  // mr r3,r30
  r3 = r30;
  // bl 0x82091bf8
  // (left out: dead in C++)
  r3 = f82091BF8(r3, r4);
  // li r11,0
  r11 = uint64_t(int64_t(0));
  // cmplwi cr6,r30,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r30), 0, so);
  // stw r3,4(r31)
  guest::StoreU32(schema::FrameDriverMapIterator(uint32_t(r31)).node_address(), uint32_t(r3));
  // stw r11,0(r31)
  guest::StoreU32(schema::FrameDriverMapIterator(uint32_t(r31)).map_address(), uint32_t(r11));
  // bne cr6,0x82099f90
  if (!cr6.eq) goto loc_82099F90;
  // twi 31,r0,22
  lifted::Trap(22);
loc_82099F90:
  // mr r3,r31
  r3 = r31;
  // stw r30,0(r31)
  guest::StoreU32(schema::FrameDriverMapIterator(uint32_t(r31)).map_address(), uint32_t(r30));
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

// sub_8209E4F0: lifted from generated/ by lift.py.
void f8209E4F0() {
  ITC_NATIVE_RUNNING("sub_8209E4F0 (lifted)");
  uint64_t r10 = 0, r11 = 0;
  lifted::Cr cr6;
  uint8_t so = 0;
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // lwz r11,-21668(r11)
  r11 = guest::LoadU32(uint32_t(r11) + -21668);
  // cmplwi cr6,r11,4
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 4, so);
  // blt cr6,0x8209e50c
  if (cr6.lt) goto loc_8209E50C;
  // cmplwi cr6,r11,7
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 7, so);
  // bgelr cr6
  if (!cr6.lt) return;
  // b 0x8209e52c
  goto loc_8209E52C;
loc_8209E50C:
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // lwz r11,31072(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 31072);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bnelr cr6
  if (!cr6.eq) return;
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // lwz r11,31076(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 31076);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bnelr cr6
  if (!cr6.eq) return;
loc_8209E52C:
  // lis r10,-32148
  r10 = uint64_t(int64_t(-2106851328));
  // li r11,2
  r11 = uint64_t(int64_t(2));
  // stw r11,-21700(r10)
  guest::StoreU32(uint32_t(r10) + -21700, uint32_t(r11));
  // blr
  return;
}

// sub_8209E540: lifted from generated/ by lift.py.
lifted::Result f8209E540(uint64_t r1, uint64_t r13, uint64_t r4, uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10) {
  ITC_NATIVE_RUNNING("sub_8209E540 (lifted)");
  uint64_t r3 = 0, r11 = 0, r12 = 0, r31 = 0, ctr = 0;
  double f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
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
  // mr r3,r4
  r3 = r4;
  // lis r31,-32148
  r31 = uint64_t(int64_t(-2106851328));
  // lwz r11,0(r3)
  r11 = lifted::VtableWord(uint32_t(r3));
  // lwz r4,-21668(r31)
  r4 = guest::LoadU32(uint32_t(r31) + -21668);
  // lwz r11,0(r11)
  r11 = guest::LoadU32(schema::SignInModeInterfaceVtable(uint32_t(r11)).interrupt_address());
  // mtctr r11
  ctr = r11;
  // bctrl
  // (left out: dead in C++)
  { const lifted::Result o = lifted::Call(uint32_t(uint32_t(ctr)), LIFTED_ARGS(0x8209E56C, r31)); r3 = o.r3; f1 = o.f1; }
  // cmpwi cr6,r3,1
  cr6 = lifted::Compare<int32_t>(int32_t(r3), 1, so);
  // bne cr6,0x8209e5fc
  if (!cr6.eq) goto loc_8209E5FC;
  // lwz r11,-21668(r31)
  r11 = guest::LoadU32(uint32_t(r31) + -21668);
  // cmplwi cr6,r11,1
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 1, so);
  // blt cr6,0x8209e5c4
  if (cr6.lt) goto loc_8209E5C4;
  // beq cr6,0x8209e5bc
  if (cr6.eq) goto loc_8209E5BC;
  // cmplwi cr6,r11,4
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 4, so);
  // blt cr6,0x8209e5b4
  if (cr6.lt) goto loc_8209E5B4;
  // beq cr6,0x8209e5ac
  if (cr6.eq) goto loc_8209E5AC;
  // cmplwi cr6,r11,6
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 6, so);
  // blt cr6,0x8209e5a4
  if (cr6.lt) goto loc_8209E5A4;
  // bne cr6,0x8209e5cc
  if (!cr6.eq) goto loc_8209E5CC;
  // li r3,7
  r3 = uint64_t(int64_t(7));
  // b 0x8209e5c8
  goto loc_8209E5C8;
loc_8209E5A4:
  // li r3,6
  r3 = uint64_t(int64_t(6));
  // b 0x8209e5c8
  goto loc_8209E5C8;
loc_8209E5AC:
  // li r3,5
  r3 = uint64_t(int64_t(5));
  // b 0x8209e5c8
  goto loc_8209E5C8;
loc_8209E5B4:
  // li r3,8
  r3 = uint64_t(int64_t(8));
  // b 0x8209e5c8
  goto loc_8209E5C8;
loc_8209E5BC:
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // b 0x8209e5c8
  goto loc_8209E5C8;
loc_8209E5C4:
  // li r3,0
  r3 = uint64_t(int64_t(0));
loc_8209E5C8:
  // bl 0x82291060
  // (left out: dead in C++)
  { const lifted::Result o = f82291060(r1, r13, r3, r7, r8, r9, f1); r3 = o.r3; f1 = o.f1; }
loc_8209E5CC:
  // lwz r11,-21668(r31)
  r11 = guest::LoadU32(uint32_t(r31) + -21668);
  // cmpwi cr6,r11,2
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 2, so);
  // beq cr6,0x8209e5e8
  if (cr6.eq) goto loc_8209E5E8;
  // rotlwi r11,r11,0
  r11 = __builtin_rotateleft32(uint32_t(r11), 0);
  // cmpwi cr6,r11,3
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 3, so);
  // li r11,4
  r11 = uint64_t(int64_t(4));
  // bne cr6,0x8209e5ec
  if (!cr6.eq) goto loc_8209E5EC;
loc_8209E5E8:
  // li r11,3
  r11 = uint64_t(int64_t(3));
loc_8209E5EC:
  // lis r10,-32148
  r10 = uint64_t(int64_t(-2106851328));
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // stw r11,-21700(r10)
  guest::StoreU32(uint32_t(r10) + -21700, uint32_t(r11));
  // bl 0x8209f318
  // (left out: dead in C++)
  { const lifted::Result o = game::ActionMappers::SetBlocked(LIFTED_ARGS(0x8209E5FC, r31)); r3 = o.r3; f1 = o.f1; }
loc_8209E5FC:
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

// sub_8209E610: lifted from generated/ by lift.py.
lifted::Result f8209E610(uint64_t r1, uint64_t r13, uint64_t r4, uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, double f1) {
  ITC_NATIVE_RUNNING("sub_8209E610 (lifted)");
  uint64_t r3 = 0, r10 = 0, r11 = 0, r12 = 0, r31 = 0, ctr = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0;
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
  // mr r31,r4
  r31 = r4;
  // bl 0x82290ab8
  // (left out: dead in C++)
  r3 = f82290AB8();
  // cmpwi r3,0
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  // bne 0x8209e680
  if (!cr0.eq) goto loc_8209E680;
  // lis r10,-32148
  r10 = uint64_t(int64_t(-2106851328));
  // li r11,0
  r11 = uint64_t(int64_t(0));
  // stw r11,-21700(r10)
  guest::StoreU32(uint32_t(r10) + -21700, uint32_t(r11));
  // bl 0x8209f318
  // (left out: dead in C++)
  { const lifted::Result o = game::ActionMappers::SetBlocked(LIFTED_ARGS(0x8209E640, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // lwz r10,0(r31)
  r10 = lifted::VtableWord(uint32_t(r31));
  // mr r3,r31
  r3 = r31;
  // lwz r4,-21668(r11)
  r4 = guest::LoadU32(uint32_t(r11) + -21668);
  // lwz r11,8(r10)
  r11 = guest::LoadU32(schema::SignInModeInterfaceVtable(uint32_t(r10)).resume_address());
  // mtctr r11
  ctr = r11;
  // bctrl
  // (left out: dead in C++)
  { const lifted::Result o = lifted::Call(uint32_t(uint32_t(ctr)), LIFTED_ARGS(0x8209E65C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,0
  r11 = uint64_t(int64_t(0));
  // lis r10,-32127
  r10 = uint64_t(int64_t(-2105475072));
  // stw r11,24860(r10)
  guest::StoreU32(uint32_t(r10) + 24860, uint32_t(r11));
  // lis r10,-32148
  r10 = uint64_t(int64_t(-2106851328));
  // stw r11,29444(r10)
  guest::StoreU32(uint32_t(r10) + 29444, uint32_t(r11));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // lis r10,-32148
  r10 = uint64_t(int64_t(-2106851328));
  // lwz r11,-21644(r11)
  r11 = guest::LoadU32(uint32_t(r11) + -21644);
  // stw r11,28180(r10)
  guest::StoreU32(uint32_t(r10) + 28180, uint32_t(r11));
loc_8209E680:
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

// sub_8209E698: lifted from generated/ by lift.py.
uint64_t f8209E698(uint64_t r1, uint64_t r13) {
  ITC_NATIVE_RUNNING("sub_8209E698 (lifted)");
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
  // bl 0x82290ab8
  // (left out: dead in C++)
  r3 = f82290AB8();
  // cmpwi cr6,r3,1
  cr6 = lifted::Compare<int32_t>(int32_t(r3), 1, so);
  // bne cr6,0x8209e71c
  if (!cr6.eq) goto loc_8209E71C;
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // lis r10,-32148
  r10 = uint64_t(int64_t(-2106851328));
  // li r7,1
  r7 = uint64_t(int64_t(1));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // lwz r3,7148(r11)
  r3 = guest::LoadU32(uint32_t(r11) + 7148);
  // li r11,9
  r11 = uint64_t(int64_t(9));
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // stw r11,-21700(r10)
  guest::StoreU32(uint32_t(r10) + -21700, uint32_t(r11));
  // bl 0x8209d0c8
  // (left out: dead in C++)
  { const lifted::Result o = game::ScreenFades::FadeOut(LIFTED_ARGS(0x8209E6D8, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // lwz r4,29432(r11)
  r4 = guest::LoadU32(uint32_t(r11) + 29432);
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // lwz r11,-21596(r11)
  r11 = guest::LoadU32(uint32_t(r11) + -21596);
  // cmplw cr6,r4,r11
  cr6 = lifted::Compare<uint32_t>(uint32_t(r4), uint32_t(r11), so);
  // beq cr6,0x8209e6f8
  if (cr6.eq) goto loc_8209E6F8;
  // li r3,0
  r3 = uint64_t(int64_t(0));
  // bl 0x8209f6b8
  // (left out: dead in C++)
  { const lifted::Result o = game::Players::AssignController(LIFTED_ARGS(0x8209E6F8, r31)); r3 = o.r3; f1 = o.f1; }
loc_8209E6F8:
  // lis r10,-32148
  r10 = uint64_t(int64_t(-2106851328));
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,-21648(r10)
  guest::StoreU32(uint32_t(r10) + -21648, uint32_t(r11));
  // lis r10,-32148
  r10 = uint64_t(int64_t(-2106851328));
  // li r11,0
  r11 = uint64_t(int64_t(0));
  // stw r11,29444(r10)
  guest::StoreU32(uint32_t(r10) + 29444, uint32_t(r11));
  // lis r10,-32127
  r10 = uint64_t(int64_t(-2105475072));
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,24848(r10)
  guest::StoreU32(uint32_t(r10) + 24848, uint32_t(r11));
loc_8209E71C:
  // addi r1,r1,96
  r1 = uint64_t(int64_t(int64_t(r1) + 96));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // blr
  return r3;
}

// sub_8209E730: lifted from generated/ by lift.py.
lifted::Result f8209E730(uint64_t r1, uint64_t r13, uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10) {
  ITC_NATIVE_RUNNING("sub_8209E730 (lifted)");
  uint64_t r3 = 0, r11 = 0, r12 = 0;
  double f1 = 0.0;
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
  // li r11,0
  r11 = uint64_t(int64_t(0));
  // addi r3,r1,80
  r3 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r11,80(r1)
  guest::StoreU32(uint32_t(r1) + 80, uint32_t(r11));
  // bl 0x82260758
  // (left out: dead in C++)
  { const lifted::Result o = f82260758(r1, r13, r3, r5, r6, r7, r8, r9, r10); r3 = o.r3; f1 = o.f1; }
  // cmpwi cr6,r3,1
  cr6 = lifted::Compare<int32_t>(int32_t(r3), 1, so);
  // bne cr6,0x8209e77c
  if (!cr6.eq) goto loc_8209E77C;
  // lwz r11,80(r1)
  r11 = guest::LoadU32(uint32_t(r1) + 80);
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // bne cr6,0x8209e768
  if (!cr6.eq) goto loc_8209E768;
  // li r11,8
  r11 = uint64_t(int64_t(8));
  // b 0x8209e774
  goto loc_8209E774;
loc_8209E768:
  // li r3,3
  r3 = uint64_t(int64_t(3));
  // bl 0x822910b0
  // (left out: dead in C++)
  { const lifted::Result o = f822910B0(r1, r13, r3, r7, f1); r3 = o.r3; f1 = o.f1; }
  // li r11,6
  r11 = uint64_t(int64_t(6));
loc_8209E774:
  // lis r10,-32148
  r10 = uint64_t(int64_t(-2106851328));
  // stw r11,-21700(r10)
  guest::StoreU32(uint32_t(r10) + -21700, uint32_t(r11));
loc_8209E77C:
  // addi r1,r1,96
  r1 = uint64_t(int64_t(int64_t(r1) + 96));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // blr
  return {r3, f1};
}

// sub_8209E790: lifted from generated/ by lift.py.
lifted::Result f8209E790(uint64_t r1, uint64_t r13, uint64_t r4, uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, double f1) {
  ITC_NATIVE_RUNNING("sub_8209E790 (lifted)");
  uint64_t r3 = 0, r10 = 0, r11 = 0, r12 = 0, r31 = 0, ctr = 0;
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
  // lis r11,-32150
  r11 = uint64_t(int64_t(-2106982400));
  // mr r3,r4
  r3 = r4;
  // addi r11,r11,20692
  r11 = uint64_t(int64_t(int64_t(r11) + 20692));
  // lwz r11,4(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 4);
  // cmpwi cr6,r11,255
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 255, so);
  // bne cr6,0x8209e7d8
  if (!cr6.eq) goto loc_8209E7D8;
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // lwz r10,0(r3)
  r10 = lifted::VtableWord(uint32_t(r3));
  // lwz r4,-21668(r11)
  r4 = guest::LoadU32(uint32_t(r11) + -21668);
  // lwz r11,4(r10)
  r11 = guest::LoadU32(schema::SignInModeInterfaceVtable(uint32_t(r10)).force_exit_address());
  // mtctr r11
  ctr = r11;
  // bctrl
  // (left out: dead in C++)
  { const lifted::Result o = lifted::Call(uint32_t(uint32_t(ctr)), LIFTED_ARGS(0x8209E7CC, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r10,-32148
  r10 = uint64_t(int64_t(-2106851328));
  // li r11,10
  r11 = uint64_t(int64_t(10));
  // stw r11,-21700(r10)
  guest::StoreU32(uint32_t(r10) + -21700, uint32_t(r11));
loc_8209E7D8:
  // addi r1,r1,96
  r1 = uint64_t(int64_t(int64_t(r1) + 96));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // blr
  return {r3, f1};
}

// sub_8209E860: lifted from generated/ by lift.py.
lifted::Result f8209E860(uint64_t r1, uint64_t r13, uint64_t r5, uint64_t r6, double f1) {
  ITC_NATIVE_RUNNING("sub_8209E860 (lifted)");
  uint64_t r3 = 0, r4 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r29 = 0, r30 = 0, r31 = 0, ctr = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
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
  // li r3,0
  r3 = uint64_t(int64_t(0));
  // bl 0x8209f318
  // (left out: dead in C++)
  { const lifted::Result o = game::ActionMappers::SetBlocked(LIFTED_ARGS(0x8209E874, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r10,-32148
  r10 = uint64_t(int64_t(-2106851328));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // addi r10,r10,-21596
  r10 = uint64_t(int64_t(int64_t(r10) + -21596));
  // addi r11,r11,-21632
  r11 = uint64_t(int64_t(int64_t(r11) + -21632));
  // lwz r8,4(r10)
  r8 = guest::LoadU32(uint32_t(r10) + 4);
  // lwz r9,0(r10)
  r9 = guest::LoadU32(uint32_t(r10) + 0);
  // rlwinm r7,r8,3,0,28
  r7 = __builtin_rotateleft64(uint32_t(r8) | (r8 << 32), 3) & 0xFFFFFFF8;
  // lwz r8,8(r10)
  r8 = guest::LoadU32(uint32_t(r10) + 8);
  // rlwinm r9,r9,3,0,28
  r9 = __builtin_rotateleft64(uint32_t(r9) | (r9 << 32), 3) & 0xFFFFFFF8;
  // lwz r10,12(r10)
  r10 = guest::LoadU32(uint32_t(r10) + 12);
  // rlwinm r8,r8,3,0,28
  r8 = __builtin_rotateleft64(uint32_t(r8) | (r8 << 32), 3) & 0xFFFFFFF8;
  // add r9,r9,r11
  r9 = r9 + r11;
  // rlwinm r10,r10,3,0,28
  r10 = __builtin_rotateleft64(uint32_t(r10) | (r10 << 32), 3) & 0xFFFFFFF8;
  // add r31,r7,r11
  r31 = r7 + r11;
  // add r30,r8,r11
  r30 = r8 + r11;
  // add r29,r10,r11
  r29 = r10 + r11;
  // lwz r11,4(r9)
  r11 = guest::LoadU32(uint32_t(r9) + 4);
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // beq cr6,0x8209e8e0
  if (cr6.eq) goto loc_8209E8E0;
  // lwz r3,0(r9)
  r3 = guest::LoadU32(uint32_t(r9) + 0);
  // li r4,159
  r4 = uint64_t(int64_t(159));
  // lwz r11,0(r3)
  r11 = lifted::VtableWord(uint32_t(r3));
  // lwz r11,40(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 40);
  // mtctr r11
  ctr = r11;
  // bctrl
  // (left out: dead in C++)
  { const lifted::Result o = lifted::Call(uint32_t(uint32_t(ctr)), LIFTED_ARGS(0x8209E8D8, r31)); r3 = o.r3; f1 = o.f1; }
  // clrlwi. r11,r3,24
  r11 = uint32_t(r3) & 0xFF;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne 0x8209e964
  if (!cr0.eq) goto loc_8209E964;
loc_8209E8E0:
  // lwz r11,4(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 4);
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // beq cr6,0x8209e90c
  if (cr6.eq) goto loc_8209E90C;
  // lwz r3,0(r31)
  r3 = guest::LoadU32(uint32_t(r31) + 0);
  // li r4,159
  r4 = uint64_t(int64_t(159));
  // lwz r11,0(r3)
  r11 = lifted::VtableWord(uint32_t(r3));
  // lwz r11,40(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 40);
  // mtctr r11
  ctr = r11;
  // bctrl
  // (left out: dead in C++)
  { const lifted::Result o = lifted::Call(uint32_t(uint32_t(ctr)), LIFTED_ARGS(0x8209E904, r31)); r3 = o.r3; f1 = o.f1; }
  // clrlwi. r11,r3,24
  r11 = uint32_t(r3) & 0xFF;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne 0x8209e964
  if (!cr0.eq) goto loc_8209E964;
loc_8209E90C:
  // lwz r11,4(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 4);
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // beq cr6,0x8209e938
  if (cr6.eq) goto loc_8209E938;
  // lwz r3,0(r30)
  r3 = guest::LoadU32(uint32_t(r30) + 0);
  // li r4,159
  r4 = uint64_t(int64_t(159));
  // lwz r11,0(r3)
  r11 = lifted::VtableWord(uint32_t(r3));
  // lwz r11,40(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 40);
  // mtctr r11
  ctr = r11;
  // bctrl
  // (left out: dead in C++)
  { const lifted::Result o = lifted::Call(uint32_t(uint32_t(ctr)), LIFTED_ARGS(0x8209E930, r31)); r3 = o.r3; f1 = o.f1; }
  // clrlwi. r11,r3,24
  r11 = uint32_t(r3) & 0xFF;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne 0x8209e964
  if (!cr0.eq) goto loc_8209E964;
loc_8209E938:
  // lwz r11,4(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 4);
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // beq cr6,0x8209e998
  if (cr6.eq) goto loc_8209E998;
  // lwz r3,0(r29)
  r3 = guest::LoadU32(uint32_t(r29) + 0);
  // li r4,159
  r4 = uint64_t(int64_t(159));
  // lwz r11,0(r3)
  r11 = lifted::VtableWord(uint32_t(r3));
  // lwz r11,40(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 40);
  // mtctr r11
  ctr = r11;
  // bctrl
  // (left out: dead in C++)
  { const lifted::Result o = lifted::Call(uint32_t(uint32_t(ctr)), LIFTED_ARGS(0x8209E95C, r31)); r3 = o.r3; f1 = o.f1; }
  // clrlwi. r11,r3,24
  r11 = uint32_t(r3) & 0xFF;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // beq 0x8209e998
  if (cr0.eq) goto loc_8209E998;
loc_8209E964:
  // lis r10,-32127
  r10 = uint64_t(int64_t(-2105475072));
  // li r11,0
  r11 = uint64_t(int64_t(0));
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // stw r11,24856(r10)
  guest::StoreU32(uint32_t(r10) + 24856, uint32_t(r11));
  // lis r10,-32127
  r10 = uint64_t(int64_t(-2105475072));
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // stw r11,24860(r10)
  guest::StoreU32(uint32_t(r10) + 24860, uint32_t(r11));
  // bl 0x822603d8
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e822603D8(LIFTED_ARGS(0x8209E984, r31)); r3 = o.r3; f1 = o.f1; }
  // li r3,2
  r3 = uint64_t(int64_t(2));
  // bl 0x822910b0
  // (left out: dead in C++)
  { const lifted::Result o = f822910B0(r1, r13, r3, r7, f1); r3 = o.r3; f1 = o.f1; }
  // lis r10,-32148
  r10 = uint64_t(int64_t(-2106851328));
  // li r11,4
  r11 = uint64_t(int64_t(4));
  // stw r11,-21700(r10)
  guest::StoreU32(uint32_t(r10) + -21700, uint32_t(r11));
loc_8209E998:
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // bl 0x8209f318
  // (left out: dead in C++)
  { const lifted::Result o = game::ActionMappers::SetBlocked(LIFTED_ARGS(0x8209E9A0, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r1,r1,112
  r1 = uint64_t(int64_t(int64_t(r1) + 112));
  // b 0x825a6edc
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8209E9A8: lifted from generated/ by lift.py.
lifted::Result f8209E9A8(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, double f1) {
  ITC_NATIVE_RUNNING("sub_8209E9A8 (lifted)");
  uint64_t r4 = 0, r10 = 0, r11 = 0, r12 = 0, r29 = 0, r30 = 0, r31 = 0, ctr = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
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
  // lwz r11,-21668(r11)
  r11 = guest::LoadU32(uint32_t(r11) + -21668);
  // cmplwi cr6,r11,2
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 2, so);
  // blt cr6,0x8209eb88
  if (cr6.lt) goto loc_8209EB88;
  // cmplwi cr6,r11,4
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 4, so);
  // blt cr6,0x8209eb04
  if (cr6.lt) goto loc_8209EB04;
  // cmplwi cr6,r11,7
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 7, so);
  // bge cr6,0x8209ecbc
  if (!cr6.lt) goto loc_8209ECBC;
  // li r3,0
  r3 = uint64_t(int64_t(0));
  // bl 0x8209f318
  // (left out: dead in C++)
  { const lifted::Result o = game::ActionMappers::SetBlocked(LIFTED_ARGS(0x8209E9DC, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r10,-32148
  r10 = uint64_t(int64_t(-2106851328));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // addi r10,r10,-21596
  r10 = uint64_t(int64_t(int64_t(r10) + -21596));
  // addi r11,r11,-21632
  r11 = uint64_t(int64_t(int64_t(r11) + -21632));
  // lwz r8,4(r10)
  r8 = guest::LoadU32(uint32_t(r10) + 4);
  // lwz r9,0(r10)
  r9 = guest::LoadU32(uint32_t(r10) + 0);
  // rlwinm r7,r8,3,0,28
  r7 = __builtin_rotateleft64(uint32_t(r8) | (r8 << 32), 3) & 0xFFFFFFF8;
  // lwz r8,8(r10)
  r8 = guest::LoadU32(uint32_t(r10) + 8);
  // rlwinm r9,r9,3,0,28
  r9 = __builtin_rotateleft64(uint32_t(r9) | (r9 << 32), 3) & 0xFFFFFFF8;
  // lwz r10,12(r10)
  r10 = guest::LoadU32(uint32_t(r10) + 12);
  // rlwinm r8,r8,3,0,28
  r8 = __builtin_rotateleft64(uint32_t(r8) | (r8 << 32), 3) & 0xFFFFFFF8;
  // add r9,r9,r11
  r9 = r9 + r11;
  // rlwinm r10,r10,3,0,28
  r10 = __builtin_rotateleft64(uint32_t(r10) | (r10 << 32), 3) & 0xFFFFFFF8;
  // add r31,r7,r11
  r31 = r7 + r11;
  // add r30,r8,r11
  r30 = r8 + r11;
  // add r29,r10,r11
  r29 = r10 + r11;
  // lwz r11,4(r9)
  r11 = guest::LoadU32(uint32_t(r9) + 4);
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // beq cr6,0x8209ea48
  if (cr6.eq) goto loc_8209EA48;
  // lwz r3,0(r9)
  r3 = guest::LoadU32(uint32_t(r9) + 0);
  // li r4,159
  r4 = uint64_t(int64_t(159));
  // lwz r11,0(r3)
  r11 = lifted::VtableWord(uint32_t(r3));
  // lwz r11,40(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 40);
  // mtctr r11
  ctr = r11;
  // bctrl
  // (left out: dead in C++)
  { const lifted::Result o = lifted::Call(uint32_t(uint32_t(ctr)), LIFTED_ARGS(0x8209EA40, r31)); r3 = o.r3; f1 = o.f1; }
  // clrlwi. r11,r3,24
  r11 = uint32_t(r3) & 0xFF;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne 0x8209eacc
  if (!cr0.eq) goto loc_8209EACC;
loc_8209EA48:
  // lwz r11,4(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 4);
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // beq cr6,0x8209ea74
  if (cr6.eq) goto loc_8209EA74;
  // lwz r3,0(r31)
  r3 = guest::LoadU32(uint32_t(r31) + 0);
  // li r4,159
  r4 = uint64_t(int64_t(159));
  // lwz r11,0(r3)
  r11 = lifted::VtableWord(uint32_t(r3));
  // lwz r11,40(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 40);
  // mtctr r11
  ctr = r11;
  // bctrl
  // (left out: dead in C++)
  { const lifted::Result o = lifted::Call(uint32_t(uint32_t(ctr)), LIFTED_ARGS(0x8209EA6C, r31)); r3 = o.r3; f1 = o.f1; }
  // clrlwi. r11,r3,24
  r11 = uint32_t(r3) & 0xFF;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne 0x8209eacc
  if (!cr0.eq) goto loc_8209EACC;
loc_8209EA74:
  // lwz r11,4(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 4);
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // beq cr6,0x8209eaa0
  if (cr6.eq) goto loc_8209EAA0;
  // lwz r3,0(r30)
  r3 = guest::LoadU32(uint32_t(r30) + 0);
  // li r4,159
  r4 = uint64_t(int64_t(159));
  // lwz r11,0(r3)
  r11 = lifted::VtableWord(uint32_t(r3));
  // lwz r11,40(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 40);
  // mtctr r11
  ctr = r11;
  // bctrl
  // (left out: dead in C++)
  { const lifted::Result o = lifted::Call(uint32_t(uint32_t(ctr)), LIFTED_ARGS(0x8209EA98, r31)); r3 = o.r3; f1 = o.f1; }
  // clrlwi. r11,r3,24
  r11 = uint32_t(r3) & 0xFF;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne 0x8209eacc
  if (!cr0.eq) goto loc_8209EACC;
loc_8209EAA0:
  // lwz r11,4(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 4);
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // beq cr6,0x8209eaf4
  if (cr6.eq) goto loc_8209EAF4;
  // lwz r3,0(r29)
  r3 = guest::LoadU32(uint32_t(r29) + 0);
  // li r4,159
  r4 = uint64_t(int64_t(159));
  // lwz r11,0(r3)
  r11 = lifted::VtableWord(uint32_t(r3));
  // lwz r11,40(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 40);
  // mtctr r11
  ctr = r11;
  // bctrl
  // (left out: dead in C++)
  { const lifted::Result o = lifted::Call(uint32_t(uint32_t(ctr)), LIFTED_ARGS(0x8209EAC4, r31)); r3 = o.r3; f1 = o.f1; }
  // clrlwi. r11,r3,24
  r11 = uint32_t(r3) & 0xFF;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // beq 0x8209eaf4
  if (cr0.eq) goto loc_8209EAF4;
loc_8209EACC:
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // li r7,1
  r7 = uint64_t(int64_t(1));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // lwz r3,7148(r11)
  r3 = guest::LoadU32(uint32_t(r11) + 7148);
  // bl 0x8209d0c8
  // (left out: dead in C++)
  { const lifted::Result o = game::ScreenFades::FadeOut(LIFTED_ARGS(0x8209EAE8, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r10,-32148
  r10 = uint64_t(int64_t(-2106851328));
  // li r11,9
  r11 = uint64_t(int64_t(9));
  // stw r11,-21700(r10)
  guest::StoreU32(uint32_t(r10) + -21700, uint32_t(r11));
loc_8209EAF4:
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // bl 0x8209f318
  // (left out: dead in C++)
  { const lifted::Result o = game::ActionMappers::SetBlocked(LIFTED_ARGS(0x8209EAFC, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,0
  r11 = uint64_t(int64_t(0));
  // b 0x8209ecb4
  goto loc_8209ECB4;
loc_8209EB04:
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // addi r3,r11,24704
  r3 = uint64_t(int64_t(int64_t(r11) + 24704));
  // lwz r11,0(r3)
  r11 = guest::LoadU32(uint32_t(r3) + 0);
  // cmplwi cr6,r11,997
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 997, so);
  // beq cr6,0x8209ecbc
  if (cr6.eq) goto loc_8209ECBC;
  // bl 0x82295700
  // (left out: dead in C++)
  r3 = f82295700(r1, r13, r3, 0x8209EB1C);
  // cmpwi r3,0
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  // blt 0x8209eb70
  if (cr0.lt) goto loc_8209EB70;
  // lis r10,-32148
  r10 = uint64_t(int64_t(-2106851328));
  // li r11,0
  r11 = uint64_t(int64_t(0));
  // stb r11,27404(r10)
  guest::StoreU8(uint32_t(r10) + 27404, uint8_t(r11));
  // bl 0x822956f0
  // (left out: dead in C++)
  { const lifted::Result o = game::GetTickCount(LIFTED_ARGS(0x8209EB34, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // stw r3,29420(r11)
  guest::StoreU32(uint32_t(r11) + 29420, uint32_t(r3));
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // bl 0x822601f0
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e822601F0(LIFTED_ARGS(0x8209EB44, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // lis r10,-32148
  r10 = uint64_t(int64_t(-2106851328));
  // lwz r11,28180(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 28180);
  // stw r11,-21644(r10)
  guest::StoreU32(uint32_t(r10) + -21644, uint32_t(r11));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // li r10,0
  r10 = uint64_t(int64_t(0));
  // addi r11,r11,30752
  r11 = uint64_t(int64_t(int64_t(r11) + 30752));
  // stw r10,88(r11)
  guest::StoreU32(uint32_t(r11) + 88, uint32_t(r10));
  // bl 0x8214ba60
  // (left out: dead in C++)
  { const lifted::Result o = f8214BA60(r1, r13, r5, r6, r7, r8, r9, f1); r3 = o.r3; f1 = o.f1; }
  // li r11,5
  r11 = uint64_t(int64_t(5));
  // b 0x8209eb7c
  goto loc_8209EB7C;
loc_8209EB70:
  // li r3,3
  r3 = uint64_t(int64_t(3));
  // bl 0x822910b0
  // (left out: dead in C++)
  { const lifted::Result o = f822910B0(r1, r13, r3, r7, f1); r3 = o.r3; f1 = o.f1; }
  // li r11,6
  r11 = uint64_t(int64_t(6));
loc_8209EB7C:
  // lis r10,-32148
  r10 = uint64_t(int64_t(-2106851328));
  // stw r11,-21700(r10)
  guest::StoreU32(uint32_t(r10) + -21700, uint32_t(r11));
  // b 0x8209ecbc
  goto loc_8209ECBC;
loc_8209EB88:
  // li r3,0
  r3 = uint64_t(int64_t(0));
  // bl 0x8209f318
  // (left out: dead in C++)
  { const lifted::Result o = game::ActionMappers::SetBlocked(LIFTED_ARGS(0x8209EB90, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r10,-32148
  r10 = uint64_t(int64_t(-2106851328));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // addi r10,r10,-21596
  r10 = uint64_t(int64_t(int64_t(r10) + -21596));
  // addi r11,r11,-21632
  r11 = uint64_t(int64_t(int64_t(r11) + -21632));
  // lwz r8,4(r10)
  r8 = guest::LoadU32(uint32_t(r10) + 4);
  // lwz r9,0(r10)
  r9 = guest::LoadU32(uint32_t(r10) + 0);
  // rlwinm r7,r8,3,0,28
  r7 = __builtin_rotateleft64(uint32_t(r8) | (r8 << 32), 3) & 0xFFFFFFF8;
  // lwz r8,8(r10)
  r8 = guest::LoadU32(uint32_t(r10) + 8);
  // rlwinm r9,r9,3,0,28
  r9 = __builtin_rotateleft64(uint32_t(r9) | (r9 << 32), 3) & 0xFFFFFFF8;
  // lwz r10,12(r10)
  r10 = guest::LoadU32(uint32_t(r10) + 12);
  // rlwinm r8,r8,3,0,28
  r8 = __builtin_rotateleft64(uint32_t(r8) | (r8 << 32), 3) & 0xFFFFFFF8;
  // add r9,r9,r11
  r9 = r9 + r11;
  // rlwinm r10,r10,3,0,28
  r10 = __builtin_rotateleft64(uint32_t(r10) | (r10 << 32), 3) & 0xFFFFFFF8;
  // add r31,r7,r11
  r31 = r7 + r11;
  // add r30,r8,r11
  r30 = r8 + r11;
  // add r29,r10,r11
  r29 = r10 + r11;
  // lwz r11,4(r9)
  r11 = guest::LoadU32(uint32_t(r9) + 4);
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // beq cr6,0x8209ebfc
  if (cr6.eq) goto loc_8209EBFC;
  // lwz r3,0(r9)
  r3 = guest::LoadU32(uint32_t(r9) + 0);
  // li r4,159
  r4 = uint64_t(int64_t(159));
  // lwz r11,0(r3)
  r11 = lifted::VtableWord(uint32_t(r3));
  // lwz r11,40(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 40);
  // mtctr r11
  ctr = r11;
  // bctrl
  // (left out: dead in C++)
  { const lifted::Result o = lifted::Call(uint32_t(uint32_t(ctr)), LIFTED_ARGS(0x8209EBF4, r31)); r3 = o.r3; f1 = o.f1; }
  // clrlwi. r11,r3,24
  r11 = uint32_t(r3) & 0xFF;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne 0x8209ec80
  if (!cr0.eq) goto loc_8209EC80;
loc_8209EBFC:
  // lwz r11,4(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 4);
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // beq cr6,0x8209ec28
  if (cr6.eq) goto loc_8209EC28;
  // lwz r3,0(r31)
  r3 = guest::LoadU32(uint32_t(r31) + 0);
  // li r4,159
  r4 = uint64_t(int64_t(159));
  // lwz r11,0(r3)
  r11 = lifted::VtableWord(uint32_t(r3));
  // lwz r11,40(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 40);
  // mtctr r11
  ctr = r11;
  // bctrl
  // (left out: dead in C++)
  { const lifted::Result o = lifted::Call(uint32_t(uint32_t(ctr)), LIFTED_ARGS(0x8209EC20, r31)); r3 = o.r3; f1 = o.f1; }
  // clrlwi. r11,r3,24
  r11 = uint32_t(r3) & 0xFF;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne 0x8209ec80
  if (!cr0.eq) goto loc_8209EC80;
loc_8209EC28:
  // lwz r11,4(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 4);
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // beq cr6,0x8209ec54
  if (cr6.eq) goto loc_8209EC54;
  // lwz r3,0(r30)
  r3 = guest::LoadU32(uint32_t(r30) + 0);
  // li r4,159
  r4 = uint64_t(int64_t(159));
  // lwz r11,0(r3)
  r11 = lifted::VtableWord(uint32_t(r3));
  // lwz r11,40(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 40);
  // mtctr r11
  ctr = r11;
  // bctrl
  // (left out: dead in C++)
  { const lifted::Result o = lifted::Call(uint32_t(uint32_t(ctr)), LIFTED_ARGS(0x8209EC4C, r31)); r3 = o.r3; f1 = o.f1; }
  // clrlwi. r11,r3,24
  r11 = uint32_t(r3) & 0xFF;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne 0x8209ec80
  if (!cr0.eq) goto loc_8209EC80;
loc_8209EC54:
  // lwz r11,4(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 4);
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // beq cr6,0x8209eca8
  if (cr6.eq) goto loc_8209ECA8;
  // lwz r3,0(r29)
  r3 = guest::LoadU32(uint32_t(r29) + 0);
  // li r4,159
  r4 = uint64_t(int64_t(159));
  // lwz r11,0(r3)
  r11 = lifted::VtableWord(uint32_t(r3));
  // lwz r11,40(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 40);
  // mtctr r11
  ctr = r11;
  // bctrl
  // (left out: dead in C++)
  { const lifted::Result o = lifted::Call(uint32_t(uint32_t(ctr)), LIFTED_ARGS(0x8209EC78, r31)); r3 = o.r3; f1 = o.f1; }
  // clrlwi. r11,r3,24
  r11 = uint32_t(r3) & 0xFF;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // beq 0x8209eca8
  if (cr0.eq) goto loc_8209ECA8;
loc_8209EC80:
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // li r7,1
  r7 = uint64_t(int64_t(1));
  // li r6,0
  r6 = uint64_t(int64_t(0));
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // lwz r3,7148(r11)
  r3 = guest::LoadU32(uint32_t(r11) + 7148);
  // bl 0x8209d0c8
  // (left out: dead in C++)
  { const lifted::Result o = game::ScreenFades::FadeOut(LIFTED_ARGS(0x8209EC9C, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r10,-32148
  r10 = uint64_t(int64_t(-2106851328));
  // li r11,9
  r11 = uint64_t(int64_t(9));
  // stw r11,-21700(r10)
  guest::StoreU32(uint32_t(r10) + -21700, uint32_t(r11));
loc_8209ECA8:
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // bl 0x8209f318
  // (left out: dead in C++)
  { const lifted::Result o = game::ActionMappers::SetBlocked(LIFTED_ARGS(0x8209ECB0, r31)); r3 = o.r3; f1 = o.f1; }
  // li r11,1
  r11 = uint64_t(int64_t(1));
loc_8209ECB4:
  // lis r10,-32157
  r10 = uint64_t(int64_t(-2107441152));
  // stw r11,25836(r10)
  guest::StoreU32(uint32_t(r10) + 25836, uint32_t(r11));
loc_8209ECBC:
  // addi r1,r1,112
  r1 = uint64_t(int64_t(int64_t(r1) + 112));
  // b 0x825a6edc
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_8209ECC8: lifted from generated/ by lift.py.
lifted::Result f8209ECC8(uint64_t r1, uint64_t r13, uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, double f1) {
  ITC_NATIVE_RUNNING("sub_8209ECC8 (lifted)");
  uint64_t r3 = 0, r4 = 0, r10 = 0, r11 = 0, r12 = 0, r31 = 0, ctr = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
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
  // bl 0x82290ab8
  // (left out: dead in C++)
  r3 = f82290AB8();
  // cmpwi cr6,r3,1
  cr6 = lifted::Compare<int32_t>(int32_t(r3), 1, so);
  // bne cr6,0x8209ed48
  if (!cr6.eq) goto loc_8209ED48;
  // li r3,0
  r3 = uint64_t(int64_t(0));
  // bl 0x8209f318
  // (left out: dead in C++)
  { const lifted::Result o = game::ActionMappers::SetBlocked(LIFTED_ARGS(0x8209ECE8, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r10,-32148
  r10 = uint64_t(int64_t(-2106851328));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // addi r11,r11,-21632
  r11 = uint64_t(int64_t(int64_t(r11) + -21632));
  // lwz r10,-21596(r10)
  r10 = guest::LoadU32(uint32_t(r10) + -21596);
  // rlwinm r10,r10,3,0,28
  r10 = __builtin_rotateleft64(uint32_t(r10) | (r10 << 32), 3) & 0xFFFFFFF8;
  // add r11,r10,r11
  r11 = r10 + r11;
  // lwz r10,4(r11)
  r10 = guest::LoadU32(uint32_t(r11) + 4);
  // cmpwi cr6,r10,1
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 1, so);
  // beq cr6,0x8209ed40
  if (cr6.eq) goto loc_8209ED40;
  // lwz r3,0(r11)
  r3 = guest::LoadU32(uint32_t(r11) + 0);
  // li r4,159
  r4 = uint64_t(int64_t(159));
  // lwz r11,0(r3)
  r11 = lifted::VtableWord(uint32_t(r3));
  // lwz r11,40(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 40);
  // mtctr r11
  ctr = r11;
  // bctrl
  // (left out: dead in C++)
  { const lifted::Result o = lifted::Call(uint32_t(uint32_t(ctr)), LIFTED_ARGS(0x8209ED24, r31)); r3 = o.r3; f1 = o.f1; }
  // clrlwi. r11,r3,24
  r11 = uint32_t(r3) & 0xFF;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // beq 0x8209ed40
  if (cr0.eq) goto loc_8209ED40;
  // li r3,-1
  r3 = uint64_t(int64_t(-1));
  // bl 0x822910b0
  // (left out: dead in C++)
  { const lifted::Result o = f822910B0(r1, r13, r3, r7, f1); r3 = o.r3; f1 = o.f1; }
  // lis r10,-32148
  r10 = uint64_t(int64_t(-2106851328));
  // li r11,7
  r11 = uint64_t(int64_t(7));
  // stw r11,-21700(r10)
  guest::StoreU32(uint32_t(r10) + -21700, uint32_t(r11));
loc_8209ED40:
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // bl 0x8209f318
  // (left out: dead in C++)
  { const lifted::Result o = game::ActionMappers::SetBlocked(LIFTED_ARGS(0x8209ED48, r31)); r3 = o.r3; f1 = o.f1; }
loc_8209ED48:
  // addi r1,r1,96
  r1 = uint64_t(int64_t(int64_t(r1) + 96));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // blr
  return {r3, f1};
}

// sub_820A6E60: lifted from generated/ by lift.py.
lifted::Result f820A6E60(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_820A6E60 (lifted)");
  uint64_t r11 = 0, r12 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t ca = 0, so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e84
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-128(r1)
  ea = -128 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // mr r29,r4
  r29 = r4;
  // mr r28,r5
  r28 = r5;
  // mr r31,r3
  r31 = r3;
  // mr r30,r6
  r30 = r6;
  // lwz r11,20(r29)
  r11 = guest::LoadU32(schema::StdString(uint32_t(r29)).length_address());
  // cmplw cr6,r11,r28
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), uint32_t(r28), so);
  // bge cr6,0x820a6e8c
  if (!cr6.lt) goto loc_820A6E8C;
  // bl 0x825a6b18
  // (left out: dead in C++)
  { const lifted::Result o = f825A6B18(r1, r13, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
loc_820A6E8C:
  // lwz r11,20(r29)
  r11 = guest::LoadU32(schema::StdString(uint32_t(r29)).length_address());
  // subf r11,r28,r11
  r11 = r11 - r28;
  // cmplw cr6,r11,r30
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), uint32_t(r30), so);
  // bge cr6,0x820a6ea0
  if (!cr6.lt) goto loc_820A6EA0;
  // mr r30,r11
  r30 = r11;
loc_820A6EA0:
  // lwz r11,20(r31)
  r11 = guest::LoadU32(schema::StdString(uint32_t(r31)).length_address());
  // subfic r10,r11,-1
  ca = uint32_t(r11) <= 4294967295;
  r10 = static_cast<uint64_t>(-1) - r11;
  // cmplw cr6,r10,r30
  cr6 = lifted::Compare<uint32_t>(uint32_t(r10), uint32_t(r30), so);
  // ble cr6,0x820a6ebc
  if (!cr6.gt) goto loc_820A6EBC;
  // add r10,r11,r30
  r10 = r11 + r30;
  // cmplw cr6,r10,r11
  cr6 = lifted::Compare<uint32_t>(uint32_t(r10), uint32_t(r11), so);
  // bge cr6,0x820a6ec0
  if (!cr6.lt) goto loc_820A6EC0;
loc_820A6EBC:
  // bl 0x825a6a20
  // (left out: dead in C++)
  { const lifted::Result o = f825A6A20(r1, r13, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
loc_820A6EC0:
  // cmplwi cr6,r30,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r30), 0, so);
  // beq cr6,0x820a6f50
  if (cr6.eq) goto loc_820A6F50;
  // lwz r11,20(r31)
  r11 = guest::LoadU32(schema::StdString(uint32_t(r31)).length_address());
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // add r27,r11,r30
  r27 = r11 + r30;
  // mr r4,r27
  r4 = r27;
  // bl 0x82091540
  // (left out: dead in C++)
  { const lifted::Result o = game::Std::string::_Grow(LIFTED_ARGS(0x820A6EE0, r31)); r3 = o.r3; f1 = o.f1; }
  // clrlwi. r11,r3,24
  r11 = uint32_t(r3) & 0xFF;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // beq 0x820a6f50
  if (cr0.eq) goto loc_820A6F50;
  // lwz r11,24(r29)
  r11 = guest::LoadU32(schema::StdString(uint32_t(r29)).capacity_address());
  // cmplwi cr6,r11,16
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 16, so);
  // blt cr6,0x820a6efc
  if (cr6.lt) goto loc_820A6EFC;
  // lwz r8,4(r29)
  r8 = guest::LoadU32(schema::StdString(uint32_t(r29)).block_address());
  // b 0x820a6f00
  goto loc_820A6F00;
loc_820A6EFC:
  // addi r8,r29,4
  r8 = uint64_t(int64_t(int64_t(r29) + 4));
loc_820A6F00:
  // lwz r9,24(r31)
  r9 = guest::LoadU32(schema::StdString(uint32_t(r31)).capacity_address());
  // addi r29,r31,4
  r29 = uint64_t(int64_t(int64_t(r31) + 4));
  // cmplwi cr6,r9,16
  cr6 = lifted::Compare<uint32_t>(uint32_t(r9), 16, so);
  // blt cr6,0x820a6f18
  if (cr6.lt) goto loc_820A6F18;
  // lwz r10,0(r29)
  r10 = guest::LoadU32(schema::StdString(uint32_t(r29) - 4).block_address());
  // b 0x820a6f1c
  goto loc_820A6F1C;
loc_820A6F18:
  // mr r10,r29
  r10 = r29;
loc_820A6F1C:
  // lwz r11,20(r31)
  r11 = guest::LoadU32(schema::StdString(uint32_t(r31)).length_address());
  // mr r6,r30
  r6 = r30;
  // add r5,r8,r28
  r5 = r8 + r28;
  // subf r4,r11,r9
  r4 = r9 - r11;
  // add r3,r11,r10
  r3 = r11 + r10;
  // bl 0x825a7270
  // (left out: dead in C++)
  { const lifted::Result o = game::memcpy_s(LIFTED_ARGS(0x820A6F34, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,24(r31)
  r11 = guest::LoadU32(schema::StdString(uint32_t(r31)).capacity_address());
  // cmplwi cr6,r11,16
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 16, so);
  // blt cr6,0x820a6f44
  if (cr6.lt) goto loc_820A6F44;
  // lwz r29,0(r29)
  r29 = guest::LoadU32(schema::StdString(uint32_t(r29) - 4).block_address());
loc_820A6F44:
  // li r11,0
  r11 = uint64_t(int64_t(0));
  // stw r27,20(r31)
  guest::StoreU32(schema::StdString(uint32_t(r31)).length_address(), uint32_t(r27));
  // stbx r11,r29,r27
  guest::StoreU8(uint32_t(r29) + uint32_t(r27), uint8_t(r11));
loc_820A6F50:
  // mr r3,r31
  r3 = r31;
  // addi r1,r1,128
  r1 = uint64_t(int64_t(int64_t(r1) + 128));
  // b 0x825a6ed4
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_820CC480: lifted from generated/ by lift.py.
uint64_t f820CC480(uint64_t r3) {
  ITC_NATIVE_RUNNING("sub_820CC480 (lifted)");
  uint64_t r11 = 0;
  lifted::Cr cr6;
  uint8_t so = 0;
  // lwz r11,24(r3)
  r11 = guest::LoadU32(schema::CareerCarPart480(uint32_t(r3)).unknown_24_address());
  // cmpwi cr6,r11,61
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 61, so);
  // blt cr6,0x820cc498
  if (cr6.lt) goto loc_820CC498;
  // cmpwi cr6,r11,199
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 199, so);
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // bltlr cr6
  if (cr6.lt) return r3;
loc_820CC498:
  // li r3,0
  r3 = uint64_t(int64_t(0));
  // blr
  return r3;
}

// sub_820CC6A0: lifted from generated/ by lift.py.
uint64_t f820CC6A0(uint64_t r3, uint64_t r4, uint64_t r5) {
  ITC_NATIVE_RUNNING("sub_820CC6A0 (lifted)");
  uint64_t r0 = 0, r11 = 0, r12 = 0, ctr = 0;
  lifted::Cr cr6;
  uint8_t so = 0;
  // cmplwi cr6,r4,7
  cr6 = lifted::Compare<uint32_t>(uint32_t(r4), 7, so);
  // bgtlr cr6
  if (cr6.gt) return r3;
  // lis r12,-32256
  r12 = uint64_t(int64_t(-2113929216));
  // addi r12,r12,13000
  r12 = uint64_t(int64_t(int64_t(r12) + 13000));
  // lbzx r0,r12,r4
  r0 = guest::LoadU8(uint32_t(r12) + uint32_t(r4));
  // lis r12,-32243
  r12 = uint64_t(int64_t(-2113077248));
  // addi r12,r12,-14640
  r12 = uint64_t(int64_t(int64_t(r12) + -14640));
  // add r12,r12,r0
  r12 = r12 + r0;
  // mtctr r12
  ctr = r12;
  // bctr
  switch (uint32_t(r4)) {
  case 0:
  goto loc_820CC6D0;
  case 1:
  goto loc_820CC6E4;
  case 2:
  goto loc_820CC6F8;
  case 3:
  goto loc_820CC70C;
  case 4:
  goto loc_820CC720;
  case 5:
  goto loc_820CC734;
  case 6:
  goto loc_820CC748;
  case 7:
  goto loc_820CC75C;
  default:
  std::abort();
  }
loc_820CC6D0:
  // cmpwi cr6,r5,5
  cr6 = lifted::Compare<int32_t>(int32_t(r5), 5, so);
  // blt cr6,0x820cc6dc
  if (cr6.lt) goto loc_820CC6DC;
  // li r5,4
  r5 = uint64_t(int64_t(4));
loc_820CC6DC:
  // rlwinm r11,r5,5,0,26
  r11 = __builtin_rotateleft64(uint32_t(r5) | (r5 << 32), 5) & 0xFFFFFFE0;
  // b 0x820cc770
  goto loc_820CC770;
loc_820CC6E4:
  // cmpwi cr6,r5,5
  cr6 = lifted::Compare<int32_t>(int32_t(r5), 5, so);
  // blt cr6,0x820cc6f0
  if (cr6.lt) goto loc_820CC6F0;
  // li r5,4
  r5 = uint64_t(int64_t(4));
loc_820CC6F0:
  // addi r11,r5,5
  r11 = uint64_t(int64_t(int64_t(r5) + 5));
  // b 0x820cc76c
  goto loc_820CC76C;
loc_820CC6F8:
  // cmpwi cr6,r5,5
  cr6 = lifted::Compare<int32_t>(int32_t(r5), 5, so);
  // blt cr6,0x820cc704
  if (cr6.lt) goto loc_820CC704;
  // li r5,4
  r5 = uint64_t(int64_t(4));
loc_820CC704:
  // addi r11,r5,10
  r11 = uint64_t(int64_t(int64_t(r5) + 10));
  // b 0x820cc76c
  goto loc_820CC76C;
loc_820CC70C:
  // cmpwi cr6,r5,5
  cr6 = lifted::Compare<int32_t>(int32_t(r5), 5, so);
  // blt cr6,0x820cc718
  if (cr6.lt) goto loc_820CC718;
  // li r5,4
  r5 = uint64_t(int64_t(4));
loc_820CC718:
  // addi r11,r5,15
  r11 = uint64_t(int64_t(int64_t(r5) + 15));
  // b 0x820cc76c
  goto loc_820CC76C;
loc_820CC720:
  // cmpwi cr6,r5,5
  cr6 = lifted::Compare<int32_t>(int32_t(r5), 5, so);
  // blt cr6,0x820cc72c
  if (cr6.lt) goto loc_820CC72C;
  // li r5,4
  r5 = uint64_t(int64_t(4));
loc_820CC72C:
  // addi r11,r5,20
  r11 = uint64_t(int64_t(int64_t(r5) + 20));
  // b 0x820cc76c
  goto loc_820CC76C;
loc_820CC734:
  // cmpwi cr6,r5,5
  cr6 = lifted::Compare<int32_t>(int32_t(r5), 5, so);
  // blt cr6,0x820cc740
  if (cr6.lt) goto loc_820CC740;
  // li r5,4
  r5 = uint64_t(int64_t(4));
loc_820CC740:
  // addi r11,r5,25
  r11 = uint64_t(int64_t(int64_t(r5) + 25));
  // b 0x820cc76c
  goto loc_820CC76C;
loc_820CC748:
  // cmpwi cr6,r5,5
  cr6 = lifted::Compare<int32_t>(int32_t(r5), 5, so);
  // blt cr6,0x820cc754
  if (cr6.lt) goto loc_820CC754;
  // li r5,4
  r5 = uint64_t(int64_t(4));
loc_820CC754:
  // addi r11,r5,30
  r11 = uint64_t(int64_t(int64_t(r5) + 30));
  // b 0x820cc76c
  goto loc_820CC76C;
loc_820CC75C:
  // cmpwi cr6,r5,5
  cr6 = lifted::Compare<int32_t>(int32_t(r5), 5, so);
  // blt cr6,0x820cc768
  if (cr6.lt) goto loc_820CC768;
  // li r5,4
  r5 = uint64_t(int64_t(4));
loc_820CC768:
  // addi r11,r5,35
  r11 = uint64_t(int64_t(int64_t(r5) + 35));
loc_820CC76C:
  // rlwinm r11,r11,5,0,26
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 5) & 0xFFFFFFE0;
loc_820CC770:
  // add r3,r11,r3
  r3 = r11 + r3;
  // blr
  return r3;
}

// sub_820CC778: lifted from generated/ by lift.py.
uint64_t f820CC778(uint64_t r1, uint64_t r3, uint64_t r4) {
  ITC_NATIVE_RUNNING("sub_820CC778 (lifted)");
  uint64_t r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, ctr = 0;
  lifted::Cr cr0, cr6;
  uint8_t ca = 0, so = 0;
  // mr r9,r3
  r9 = r3;
  // li r3,0
  r3 = uint64_t(int64_t(0));
  // addi r10,r1,-560
  r10 = uint64_t(int64_t(int64_t(r1) + -560));
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // li r11,138
  r11 = uint64_t(int64_t(138));
  // mtctr r11
  ctr = r11;
loc_820CC790:
  // stw r8,0(r10)
  guest::StoreU32(uint32_t(r10) + 0, uint32_t(r8));
  // addi r10,r10,4
  r10 = uint64_t(int64_t(int64_t(r10) + 4));
  // bdnz 0x820cc790
  --ctr;
  if (uint32_t(ctr) != 0) goto loc_820CC790;
  // cmpwi cr6,r4,-1
  cr6 = lifted::Compare<int32_t>(int32_t(r4), -1, so);
  // bne cr6,0x820cc96c
  if (!cr6.eq) goto loc_820CC96C;
  // addi r10,r9,24
  r10 = uint64_t(int64_t(int64_t(r9) + 24));
  // li r8,5
  r8 = uint64_t(int64_t(5));
  // li r7,1
  r7 = uint64_t(int64_t(1));
loc_820CC7B0:
  // lwz r11,0(r10)
  r11 = guest::LoadU32(schema::CareerCarParts778(uint32_t(r10) - 24).unknown_24_address());
  // cmpwi cr6,r11,61
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 61, so);
  // blt cr6,0x820cc7d4
  if (cr6.lt) goto loc_820CC7D4;
  // cmpwi cr6,r11,199
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 199, so);
  // bge cr6,0x820cc7d4
  if (!cr6.lt) goto loc_820CC7D4;
  // addi r11,r11,-61
  r11 = uint64_t(int64_t(int64_t(r11) + -61));
  // addi r6,r1,-560
  r6 = uint64_t(int64_t(int64_t(r1) + -560));
  // rlwinm r11,r11,2,0,29
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 2) & 0xFFFFFFFC;
  // stwx r7,r11,r6
  guest::StoreU32(uint32_t(r11) + uint32_t(r6), uint32_t(r7));
loc_820CC7D4:
  // addic. r8,r8,-1
  ca = uint32_t(r8) > 0;
  r8 = uint64_t(int64_t(int64_t(r8) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r8), 0, so);
  // addi r10,r10,32
  r10 = uint64_t(int64_t(int64_t(r10) + 32));
  // bne 0x820cc7b0
  if (!cr0.eq) goto loc_820CC7B0;
  // addi r11,r9,184
  r11 = uint64_t(int64_t(int64_t(r9) + 184));
  // li r8,5
  r8 = uint64_t(int64_t(5));
loc_820CC7E8:
  // lwz r10,0(r11)
  r10 = guest::LoadU32(schema::CareerCarParts778(uint32_t(r11) - 184).unknown_184_address());
  // cmpwi cr6,r10,61
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 61, so);
  // blt cr6,0x820cc80c
  if (cr6.lt) goto loc_820CC80C;
  // cmpwi cr6,r10,199
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 199, so);
  // bge cr6,0x820cc80c
  if (!cr6.lt) goto loc_820CC80C;
  // addi r10,r10,-61
  r10 = uint64_t(int64_t(int64_t(r10) + -61));
  // addi r6,r1,-560
  r6 = uint64_t(int64_t(int64_t(r1) + -560));
  // rlwinm r10,r10,2,0,29
  r10 = __builtin_rotateleft64(uint32_t(r10) | (r10 << 32), 2) & 0xFFFFFFFC;
  // stwx r7,r10,r6
  guest::StoreU32(uint32_t(r10) + uint32_t(r6), uint32_t(r7));
loc_820CC80C:
  // addic. r8,r8,-1
  ca = uint32_t(r8) > 0;
  r8 = uint64_t(int64_t(int64_t(r8) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r8), 0, so);
  // addi r11,r11,32
  r11 = uint64_t(int64_t(int64_t(r11) + 32));
  // bne 0x820cc7e8
  if (!cr0.eq) goto loc_820CC7E8;
  // addi r11,r9,344
  r11 = uint64_t(int64_t(int64_t(r9) + 344));
  // li r8,5
  r8 = uint64_t(int64_t(5));
loc_820CC820:
  // lwz r10,0(r11)
  r10 = guest::LoadU32(schema::CareerCarParts778(uint32_t(r11) - 344).unknown_344_address());
  // cmpwi cr6,r10,61
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 61, so);
  // blt cr6,0x820cc844
  if (cr6.lt) goto loc_820CC844;
  // cmpwi cr6,r10,199
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 199, so);
  // bge cr6,0x820cc844
  if (!cr6.lt) goto loc_820CC844;
  // addi r10,r10,-61
  r10 = uint64_t(int64_t(int64_t(r10) + -61));
  // addi r6,r1,-560
  r6 = uint64_t(int64_t(int64_t(r1) + -560));
  // rlwinm r10,r10,2,0,29
  r10 = __builtin_rotateleft64(uint32_t(r10) | (r10 << 32), 2) & 0xFFFFFFFC;
  // stwx r7,r10,r6
  guest::StoreU32(uint32_t(r10) + uint32_t(r6), uint32_t(r7));
loc_820CC844:
  // addic. r8,r8,-1
  ca = uint32_t(r8) > 0;
  r8 = uint64_t(int64_t(int64_t(r8) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r8), 0, so);
  // addi r11,r11,32
  r11 = uint64_t(int64_t(int64_t(r11) + 32));
  // bne 0x820cc820
  if (!cr0.eq) goto loc_820CC820;
  // addi r11,r9,504
  r11 = uint64_t(int64_t(int64_t(r9) + 504));
  // li r8,5
  r8 = uint64_t(int64_t(5));
loc_820CC858:
  // lwz r10,0(r11)
  r10 = guest::LoadU32(schema::CareerCarParts778(uint32_t(r11) - 504).unknown_504_address());
  // cmpwi cr6,r10,61
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 61, so);
  // blt cr6,0x820cc87c
  if (cr6.lt) goto loc_820CC87C;
  // cmpwi cr6,r10,199
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 199, so);
  // bge cr6,0x820cc87c
  if (!cr6.lt) goto loc_820CC87C;
  // addi r10,r10,-61
  r10 = uint64_t(int64_t(int64_t(r10) + -61));
  // addi r6,r1,-560
  r6 = uint64_t(int64_t(int64_t(r1) + -560));
  // rlwinm r10,r10,2,0,29
  r10 = __builtin_rotateleft64(uint32_t(r10) | (r10 << 32), 2) & 0xFFFFFFFC;
  // stwx r7,r10,r6
  guest::StoreU32(uint32_t(r10) + uint32_t(r6), uint32_t(r7));
loc_820CC87C:
  // addic. r8,r8,-1
  ca = uint32_t(r8) > 0;
  r8 = uint64_t(int64_t(int64_t(r8) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r8), 0, so);
  // addi r11,r11,32
  r11 = uint64_t(int64_t(int64_t(r11) + 32));
  // bne 0x820cc858
  if (!cr0.eq) goto loc_820CC858;
  // addi r11,r9,664
  r11 = uint64_t(int64_t(int64_t(r9) + 664));
  // li r8,5
  r8 = uint64_t(int64_t(5));
loc_820CC890:
  // lwz r10,0(r11)
  r10 = guest::LoadU32(schema::CareerCarParts778(uint32_t(r11) - 664).unknown_664_address());
  // cmpwi cr6,r10,61
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 61, so);
  // blt cr6,0x820cc8b4
  if (cr6.lt) goto loc_820CC8B4;
  // cmpwi cr6,r10,199
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 199, so);
  // bge cr6,0x820cc8b4
  if (!cr6.lt) goto loc_820CC8B4;
  // addi r10,r10,-61
  r10 = uint64_t(int64_t(int64_t(r10) + -61));
  // addi r6,r1,-560
  r6 = uint64_t(int64_t(int64_t(r1) + -560));
  // rlwinm r10,r10,2,0,29
  r10 = __builtin_rotateleft64(uint32_t(r10) | (r10 << 32), 2) & 0xFFFFFFFC;
  // stwx r7,r10,r6
  guest::StoreU32(uint32_t(r10) + uint32_t(r6), uint32_t(r7));
loc_820CC8B4:
  // addic. r8,r8,-1
  ca = uint32_t(r8) > 0;
  r8 = uint64_t(int64_t(int64_t(r8) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r8), 0, so);
  // addi r11,r11,32
  r11 = uint64_t(int64_t(int64_t(r11) + 32));
  // bne 0x820cc890
  if (!cr0.eq) goto loc_820CC890;
  // addi r11,r9,824
  r11 = uint64_t(int64_t(int64_t(r9) + 824));
  // li r8,5
  r8 = uint64_t(int64_t(5));
loc_820CC8C8:
  // lwz r10,0(r11)
  r10 = guest::LoadU32(schema::CareerCarParts778(uint32_t(r11) - 824).unknown_824_address());
  // cmpwi cr6,r10,61
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 61, so);
  // blt cr6,0x820cc8ec
  if (cr6.lt) goto loc_820CC8EC;
  // cmpwi cr6,r10,199
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 199, so);
  // bge cr6,0x820cc8ec
  if (!cr6.lt) goto loc_820CC8EC;
  // addi r10,r10,-61
  r10 = uint64_t(int64_t(int64_t(r10) + -61));
  // addi r6,r1,-560
  r6 = uint64_t(int64_t(int64_t(r1) + -560));
  // rlwinm r10,r10,2,0,29
  r10 = __builtin_rotateleft64(uint32_t(r10) | (r10 << 32), 2) & 0xFFFFFFFC;
  // stwx r7,r10,r6
  guest::StoreU32(uint32_t(r10) + uint32_t(r6), uint32_t(r7));
loc_820CC8EC:
  // addic. r8,r8,-1
  ca = uint32_t(r8) > 0;
  r8 = uint64_t(int64_t(int64_t(r8) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r8), 0, so);
  // addi r11,r11,32
  r11 = uint64_t(int64_t(int64_t(r11) + 32));
  // bne 0x820cc8c8
  if (!cr0.eq) goto loc_820CC8C8;
  // addi r11,r9,984
  r11 = uint64_t(int64_t(int64_t(r9) + 984));
  // li r8,5
  r8 = uint64_t(int64_t(5));
loc_820CC900:
  // lwz r10,0(r11)
  r10 = guest::LoadU32(schema::CareerCarParts778(uint32_t(r11) - 984).unknown_984_address());
  // cmpwi cr6,r10,61
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 61, so);
  // blt cr6,0x820cc924
  if (cr6.lt) goto loc_820CC924;
  // cmpwi cr6,r10,199
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 199, so);
  // bge cr6,0x820cc924
  if (!cr6.lt) goto loc_820CC924;
  // addi r10,r10,-61
  r10 = uint64_t(int64_t(int64_t(r10) + -61));
  // addi r6,r1,-560
  r6 = uint64_t(int64_t(int64_t(r1) + -560));
  // rlwinm r10,r10,2,0,29
  r10 = __builtin_rotateleft64(uint32_t(r10) | (r10 << 32), 2) & 0xFFFFFFFC;
  // stwx r7,r10,r6
  guest::StoreU32(uint32_t(r10) + uint32_t(r6), uint32_t(r7));
loc_820CC924:
  // addic. r8,r8,-1
  ca = uint32_t(r8) > 0;
  r8 = uint64_t(int64_t(int64_t(r8) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r8), 0, so);
  // addi r11,r11,32
  r11 = uint64_t(int64_t(int64_t(r11) + 32));
  // bne 0x820cc900
  if (!cr0.eq) goto loc_820CC900;
  // addi r11,r9,1144
  r11 = uint64_t(int64_t(int64_t(r9) + 1144));
  // li r9,5
  r9 = uint64_t(int64_t(5));
loc_820CC938:
  // lwz r10,0(r11)
  r10 = guest::LoadU32(schema::CareerCarParts778(uint32_t(r11) - 1144).unknown_1144_address());
  // cmpwi cr6,r10,61
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 61, so);
  // blt cr6,0x820cc95c
  if (cr6.lt) goto loc_820CC95C;
  // cmpwi cr6,r10,199
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 199, so);
  // bge cr6,0x820cc95c
  if (!cr6.lt) goto loc_820CC95C;
  // addi r10,r10,-61
  r10 = uint64_t(int64_t(int64_t(r10) + -61));
  // addi r8,r1,-560
  r8 = uint64_t(int64_t(int64_t(r1) + -560));
  // rlwinm r10,r10,2,0,29
  r10 = __builtin_rotateleft64(uint32_t(r10) | (r10 << 32), 2) & 0xFFFFFFFC;
  // stwx r7,r10,r8
  guest::StoreU32(uint32_t(r10) + uint32_t(r8), uint32_t(r7));
loc_820CC95C:
  // addic. r9,r9,-1
  ca = uint32_t(r9) > 0;
  r9 = uint64_t(int64_t(int64_t(r9) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r9), 0, so);
  // addi r11,r11,32
  r11 = uint64_t(int64_t(int64_t(r11) + 32));
  // bne 0x820cc938
  if (!cr0.eq) goto loc_820CC938;
  // b 0x820ccbc4
  goto loc_820CCBC4;
loc_820CC96C:
  // cmpwi cr6,r4,5
  cr6 = lifted::Compare<int32_t>(int32_t(r4), 5, so);
  // mr r11,r4
  r11 = r4;
  // blt cr6,0x820cc97c
  if (cr6.lt) goto loc_820CC97C;
  // li r11,4
  r11 = uint64_t(int64_t(4));
loc_820CC97C:
  // rlwinm r11,r11,5,0,26
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 5) & 0xFFFFFFE0;
  // li r7,1
  r7 = uint64_t(int64_t(1));
  // add r11,r11,r9
  r11 = r11 + r9;
  // lwz r10,24(r11)
  r10 = guest::LoadU32(uint32_t(r11) + 24);
  // cmpwi cr6,r10,61
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 61, so);
  // blt cr6,0x820cc9b0
  if (cr6.lt) goto loc_820CC9B0;
  // cmpwi cr6,r10,199
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 199, so);
  // bge cr6,0x820cc9b0
  if (!cr6.lt) goto loc_820CC9B0;
  // rotlwi r11,r10,0
  r11 = __builtin_rotateleft32(uint32_t(r10), 0);
  // addi r10,r1,-560
  r10 = uint64_t(int64_t(int64_t(r1) + -560));
  // addi r11,r11,-61
  r11 = uint64_t(int64_t(int64_t(r11) + -61));
  // rlwinm r11,r11,2,0,29
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 2) & 0xFFFFFFFC;
  // stwx r7,r11,r10
  guest::StoreU32(uint32_t(r11) + uint32_t(r10), uint32_t(r7));
loc_820CC9B0:
  // cmpwi cr6,r4,5
  cr6 = lifted::Compare<int32_t>(int32_t(r4), 5, so);
  // mr r11,r4
  r11 = r4;
  // blt cr6,0x820cc9c0
  if (cr6.lt) goto loc_820CC9C0;
  // li r11,4
  r11 = uint64_t(int64_t(4));
loc_820CC9C0:
  // addi r10,r11,5
  r10 = uint64_t(int64_t(int64_t(r11) + 5));
  // rlwinm r10,r10,5,0,26
  r10 = __builtin_rotateleft64(uint32_t(r10) | (r10 << 32), 5) & 0xFFFFFFE0;
  // add r10,r10,r9
  r10 = r10 + r9;
  // lwz r10,24(r10)
  r10 = guest::LoadU32(uint32_t(r10) + 24);
  // cmpwi cr6,r10,61
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 61, so);
  // blt cr6,0x820cc9fc
  if (cr6.lt) goto loc_820CC9FC;
  // cmpwi cr6,r10,199
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 199, so);
  // bge cr6,0x820cc9fc
  if (!cr6.lt) goto loc_820CC9FC;
  // rlwinm r11,r11,5,0,26
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 5) & 0xFFFFFFE0;
  // addi r10,r1,-560
  r10 = uint64_t(int64_t(int64_t(r1) + -560));
  // add r11,r11,r9
  r11 = r11 + r9;
  // lwz r11,184(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 184);
  // addi r11,r11,-61
  r11 = uint64_t(int64_t(int64_t(r11) + -61));
  // rlwinm r11,r11,2,0,29
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 2) & 0xFFFFFFFC;
  // stwx r7,r11,r10
  guest::StoreU32(uint32_t(r11) + uint32_t(r10), uint32_t(r7));
loc_820CC9FC:
  // cmpwi cr6,r4,5
  cr6 = lifted::Compare<int32_t>(int32_t(r4), 5, so);
  // mr r11,r4
  r11 = r4;
  // blt cr6,0x820cca0c
  if (cr6.lt) goto loc_820CCA0C;
  // li r11,4
  r11 = uint64_t(int64_t(4));
loc_820CCA0C:
  // addi r10,r11,10
  r10 = uint64_t(int64_t(int64_t(r11) + 10));
  // rlwinm r10,r10,5,0,26
  r10 = __builtin_rotateleft64(uint32_t(r10) | (r10 << 32), 5) & 0xFFFFFFE0;
  // add r10,r10,r9
  r10 = r10 + r9;
  // lwz r10,24(r10)
  r10 = guest::LoadU32(uint32_t(r10) + 24);
  // cmpwi cr6,r10,61
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 61, so);
  // blt cr6,0x820cca48
  if (cr6.lt) goto loc_820CCA48;
  // cmpwi cr6,r10,199
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 199, so);
  // bge cr6,0x820cca48
  if (!cr6.lt) goto loc_820CCA48;
  // rlwinm r11,r11,5,0,26
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 5) & 0xFFFFFFE0;
  // addi r10,r1,-560
  r10 = uint64_t(int64_t(int64_t(r1) + -560));
  // add r11,r11,r9
  r11 = r11 + r9;
  // lwz r11,344(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 344);
  // addi r11,r11,-61
  r11 = uint64_t(int64_t(int64_t(r11) + -61));
  // rlwinm r11,r11,2,0,29
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 2) & 0xFFFFFFFC;
  // stwx r7,r11,r10
  guest::StoreU32(uint32_t(r11) + uint32_t(r10), uint32_t(r7));
loc_820CCA48:
  // cmpwi cr6,r4,5
  cr6 = lifted::Compare<int32_t>(int32_t(r4), 5, so);
  // mr r11,r4
  r11 = r4;
  // blt cr6,0x820cca58
  if (cr6.lt) goto loc_820CCA58;
  // li r11,4
  r11 = uint64_t(int64_t(4));
loc_820CCA58:
  // addi r10,r11,15
  r10 = uint64_t(int64_t(int64_t(r11) + 15));
  // rlwinm r10,r10,5,0,26
  r10 = __builtin_rotateleft64(uint32_t(r10) | (r10 << 32), 5) & 0xFFFFFFE0;
  // add r10,r10,r9
  r10 = r10 + r9;
  // lwz r10,24(r10)
  r10 = guest::LoadU32(uint32_t(r10) + 24);
  // cmpwi cr6,r10,61
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 61, so);
  // blt cr6,0x820cca94
  if (cr6.lt) goto loc_820CCA94;
  // cmpwi cr6,r10,199
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 199, so);
  // bge cr6,0x820cca94
  if (!cr6.lt) goto loc_820CCA94;
  // rlwinm r11,r11,5,0,26
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 5) & 0xFFFFFFE0;
  // addi r10,r1,-560
  r10 = uint64_t(int64_t(int64_t(r1) + -560));
  // add r11,r11,r9
  r11 = r11 + r9;
  // lwz r11,504(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 504);
  // addi r11,r11,-61
  r11 = uint64_t(int64_t(int64_t(r11) + -61));
  // rlwinm r11,r11,2,0,29
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 2) & 0xFFFFFFFC;
  // stwx r7,r11,r10
  guest::StoreU32(uint32_t(r11) + uint32_t(r10), uint32_t(r7));
loc_820CCA94:
  // cmpwi cr6,r4,5
  cr6 = lifted::Compare<int32_t>(int32_t(r4), 5, so);
  // mr r11,r4
  r11 = r4;
  // blt cr6,0x820ccaa4
  if (cr6.lt) goto loc_820CCAA4;
  // li r11,4
  r11 = uint64_t(int64_t(4));
loc_820CCAA4:
  // addi r10,r11,20
  r10 = uint64_t(int64_t(int64_t(r11) + 20));
  // rlwinm r10,r10,5,0,26
  r10 = __builtin_rotateleft64(uint32_t(r10) | (r10 << 32), 5) & 0xFFFFFFE0;
  // add r10,r10,r9
  r10 = r10 + r9;
  // lwz r10,24(r10)
  r10 = guest::LoadU32(uint32_t(r10) + 24);
  // cmpwi cr6,r10,61
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 61, so);
  // blt cr6,0x820ccae0
  if (cr6.lt) goto loc_820CCAE0;
  // cmpwi cr6,r10,199
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 199, so);
  // bge cr6,0x820ccae0
  if (!cr6.lt) goto loc_820CCAE0;
  // rlwinm r11,r11,5,0,26
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 5) & 0xFFFFFFE0;
  // addi r10,r1,-560
  r10 = uint64_t(int64_t(int64_t(r1) + -560));
  // add r11,r11,r9
  r11 = r11 + r9;
  // lwz r11,664(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 664);
  // addi r11,r11,-61
  r11 = uint64_t(int64_t(int64_t(r11) + -61));
  // rlwinm r11,r11,2,0,29
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 2) & 0xFFFFFFFC;
  // stwx r7,r11,r10
  guest::StoreU32(uint32_t(r11) + uint32_t(r10), uint32_t(r7));
loc_820CCAE0:
  // cmpwi cr6,r4,5
  cr6 = lifted::Compare<int32_t>(int32_t(r4), 5, so);
  // mr r11,r4
  r11 = r4;
  // blt cr6,0x820ccaf0
  if (cr6.lt) goto loc_820CCAF0;
  // li r11,4
  r11 = uint64_t(int64_t(4));
loc_820CCAF0:
  // addi r10,r11,25
  r10 = uint64_t(int64_t(int64_t(r11) + 25));
  // rlwinm r10,r10,5,0,26
  r10 = __builtin_rotateleft64(uint32_t(r10) | (r10 << 32), 5) & 0xFFFFFFE0;
  // add r10,r10,r9
  r10 = r10 + r9;
  // lwz r10,24(r10)
  r10 = guest::LoadU32(uint32_t(r10) + 24);
  // cmpwi cr6,r10,61
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 61, so);
  // blt cr6,0x820ccb2c
  if (cr6.lt) goto loc_820CCB2C;
  // cmpwi cr6,r10,199
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 199, so);
  // bge cr6,0x820ccb2c
  if (!cr6.lt) goto loc_820CCB2C;
  // rlwinm r11,r11,5,0,26
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 5) & 0xFFFFFFE0;
  // addi r10,r1,-560
  r10 = uint64_t(int64_t(int64_t(r1) + -560));
  // add r11,r11,r9
  r11 = r11 + r9;
  // lwz r11,824(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 824);
  // addi r11,r11,-61
  r11 = uint64_t(int64_t(int64_t(r11) + -61));
  // rlwinm r11,r11,2,0,29
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 2) & 0xFFFFFFFC;
  // stwx r7,r11,r10
  guest::StoreU32(uint32_t(r11) + uint32_t(r10), uint32_t(r7));
loc_820CCB2C:
  // cmpwi cr6,r4,5
  cr6 = lifted::Compare<int32_t>(int32_t(r4), 5, so);
  // mr r11,r4
  r11 = r4;
  // blt cr6,0x820ccb3c
  if (cr6.lt) goto loc_820CCB3C;
  // li r11,4
  r11 = uint64_t(int64_t(4));
loc_820CCB3C:
  // addi r10,r11,30
  r10 = uint64_t(int64_t(int64_t(r11) + 30));
  // rlwinm r10,r10,5,0,26
  r10 = __builtin_rotateleft64(uint32_t(r10) | (r10 << 32), 5) & 0xFFFFFFE0;
  // add r10,r10,r9
  r10 = r10 + r9;
  // lwz r10,24(r10)
  r10 = guest::LoadU32(uint32_t(r10) + 24);
  // cmpwi cr6,r10,61
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 61, so);
  // blt cr6,0x820ccb78
  if (cr6.lt) goto loc_820CCB78;
  // cmpwi cr6,r10,199
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 199, so);
  // bge cr6,0x820ccb78
  if (!cr6.lt) goto loc_820CCB78;
  // rlwinm r11,r11,5,0,26
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 5) & 0xFFFFFFE0;
  // addi r10,r1,-560
  r10 = uint64_t(int64_t(int64_t(r1) + -560));
  // add r11,r11,r9
  r11 = r11 + r9;
  // lwz r11,984(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 984);
  // addi r11,r11,-61
  r11 = uint64_t(int64_t(int64_t(r11) + -61));
  // rlwinm r11,r11,2,0,29
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 2) & 0xFFFFFFFC;
  // stwx r7,r11,r10
  guest::StoreU32(uint32_t(r11) + uint32_t(r10), uint32_t(r7));
loc_820CCB78:
  // cmpwi cr6,r4,5
  cr6 = lifted::Compare<int32_t>(int32_t(r4), 5, so);
  // mr r11,r4
  r11 = r4;
  // blt cr6,0x820ccb88
  if (cr6.lt) goto loc_820CCB88;
  // li r11,4
  r11 = uint64_t(int64_t(4));
loc_820CCB88:
  // addi r10,r11,35
  r10 = uint64_t(int64_t(int64_t(r11) + 35));
  // rlwinm r10,r10,5,0,26
  r10 = __builtin_rotateleft64(uint32_t(r10) | (r10 << 32), 5) & 0xFFFFFFE0;
  // add r10,r10,r9
  r10 = r10 + r9;
  // lwz r10,24(r10)
  r10 = guest::LoadU32(uint32_t(r10) + 24);
  // cmpwi cr6,r10,61
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 61, so);
  // blt cr6,0x820ccbc4
  if (cr6.lt) goto loc_820CCBC4;
  // cmpwi cr6,r10,199
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 199, so);
  // bge cr6,0x820ccbc4
  if (!cr6.lt) goto loc_820CCBC4;
  // rlwinm r11,r11,5,0,26
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 5) & 0xFFFFFFE0;
  // addi r10,r1,-560
  r10 = uint64_t(int64_t(int64_t(r1) + -560));
  // add r11,r11,r9
  r11 = r11 + r9;
  // lwz r11,1144(r11)
  r11 = guest::LoadU32(uint32_t(r11) + 1144);
  // addi r11,r11,-61
  r11 = uint64_t(int64_t(int64_t(r11) + -61));
  // rlwinm r11,r11,2,0,29
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 2) & 0xFFFFFFFC;
  // stwx r7,r11,r10
  guest::StoreU32(uint32_t(r11) + uint32_t(r10), uint32_t(r7));
loc_820CCBC4:
  // addi r10,r1,-560
  r10 = uint64_t(int64_t(int64_t(r1) + -560));
  // li r11,138
  r11 = uint64_t(int64_t(138));
loc_820CCBCC:
  // lwz r9,0(r10)
  r9 = guest::LoadU32(uint32_t(r10) + 0);
  // cmpwi cr6,r9,0
  cr6 = lifted::Compare<int32_t>(int32_t(r9), 0, so);
  // beq cr6,0x820ccbdc
  if (cr6.eq) goto loc_820CCBDC;
  // addi r3,r3,1
  r3 = uint64_t(int64_t(int64_t(r3) + 1));
loc_820CCBDC:
  // addic. r11,r11,-1
  ca = uint32_t(r11) > 0;
  r11 = uint64_t(int64_t(int64_t(r11) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // addi r10,r10,4
  r10 = uint64_t(int64_t(int64_t(r10) + 4));
  // bne 0x820ccbcc
  if (!cr0.eq) goto loc_820CCBCC;
  // blr
  return r3;
}

// sub_820F2CA8: lifted from generated/ by lift.py.
uint64_t f820F2CA8(uint64_t r1, uint64_t r13, uint64_t r3) {
  ITC_NATIVE_RUNNING("sub_820F2CA8 (lifted)");
  uint64_t r4 = 0, r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r30 = 0, r31 = 0;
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
  // lha r31,92(r3)
  r31 = uint64_t(int64_t(int16_t(guest::LoadU16(schema::OpponentItem(uint32_t(r3)).rival_0_address()))));
  // li r3,-1
  r3 = uint64_t(int64_t(-1));
  // cmpwi cr6,r31,-1
  cr6 = lifted::Compare<int32_t>(int32_t(r31), -1, so);
  // beq cr6,0x820f2d0c
  if (cr6.eq) goto loc_820F2D0C;
  // li r3,0
  r3 = uint64_t(int64_t(0));
  // bl 0x82105620
  // (left out: dead in C++)
  { const lifted::Result o = game::SaveData::Of(LIFTED_ARGS(0x820F2CD4, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r30,r3
  r30 = r3;
  // mr r4,r31
  r4 = r31;
  // addis r3,r30,2
  r3 = uint64_t(int64_t(int64_t(r30) + 131072));
  // addi r3,r3,-26120
  r3 = uint64_t(int64_t(int64_t(r3) + -26120));
  // bl 0x82116da8
  // (left out: dead in C++)
  { const lifted::Result o = game::ItemRecords::Item(LIFTED_ARGS(0x820F2CE8, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r11,r31,8746
  r11 = uint64_t(int64_t(int64_t(r31) + 8746));
  // mulli r11,r11,12
  r11 = uint64_t(int64_t(static_cast<int64_t>(r11 * static_cast<uint64_t>(12))));
  // add r11,r11,r30
  r11 = r11 + r30;
  // lhz r11,2(r11)
  r11 = guest::LoadU16(uint32_t(r11) + 2);
  // cmplwi cr6,r11,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 0, so);
  // bne cr6,0x820f2d08
  if (!cr6.eq) goto loc_820F2D08;
  // li r3,3
  r3 = uint64_t(int64_t(3));
  // b 0x820f2d0c
  goto loc_820F2D0C;
loc_820F2D08:
  // bl 0x820f2ca8
  // (left out: dead in C++)
  r3 = f820F2CA8(r1, r13, r3);
loc_820F2D0C:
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

// sub_821059D0: lifted from generated/ by lift.py.
uint64_t f821059D0(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5, uint64_t r6) {
  ITC_NATIVE_RUNNING("sub_821059D0 (lifted)");
  uint64_t r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r20 = 0, r21 = 0, r22 = 0, r23 = 0, r24 = 0, r25 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e68
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-192(r1)
  ea = -192 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // mr r27,r4
  r27 = r4;
  // mr r22,r3
  r22 = r3;
  // addis r30,r27,5
  r30 = uint64_t(int64_t(int64_t(r27) + 327680));
  // mr r23,r5
  r23 = r5;
  // addi r30,r30,-24608
  r30 = uint64_t(int64_t(int64_t(r30) + -24608));
  // mr r21,r6
  r21 = r6;
  // li r26,0
  r26 = uint64_t(int64_t(0));
  // li r24,0
  r24 = uint64_t(int64_t(0));
  // li r25,0
  r25 = uint64_t(int64_t(0));
  // lwz r11,0(r30)
  r11 = guest::LoadU32(schema::RacerRecordArray(uint32_t(r30) - 303072).count_address());
  // li r29,0
  r29 = uint64_t(int64_t(0));
  // li r28,0
  r28 = uint64_t(int64_t(0));
  // li r20,300
  r20 = uint64_t(int64_t(300));
  // li r31,0
  r31 = uint64_t(int64_t(0));
  // cmpwi r11,0
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // ble 0x82105a78
  if (!cr0.gt) goto loc_82105A78;
loc_82105A1C:
  // mr r4,r31
  r4 = r31;
  // mr r3,r27
  r3 = r27;
  // bl 0x820ffe58
  // (left out: dead in C++)
  { const lifted::Result o = game::RacerRecords::At(LIFTED_ARGS(0x82105A28, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,3920(r3)
  r11 = guest::LoadU32(schema::RacerResultsRecord(uint32_t(r3)).outcome_address());
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // beq cr6,0x82105a78
  if (cr6.eq) goto loc_82105A78;
  // lwz r11,3924(r3)
  r11 = guest::LoadU32(schema::RacerResultsRecord(uint32_t(r3)).finish_address());
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // bne cr6,0x82105a48
  if (!cr6.eq) goto loc_82105A48;
  // addi r24,r24,1
  r24 = uint64_t(int64_t(int64_t(r24) + 1));
  // b 0x82105a54
  goto loc_82105A54;
loc_82105A48:
  // cmpwi cr6,r11,2
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 2, so);
  // bne cr6,0x82105a54
  if (!cr6.eq) goto loc_82105A54;
  // addi r25,r25,1
  r25 = uint64_t(int64_t(int64_t(r25) + 1));
loc_82105A54:
  // lwz r11,0(r30)
  r11 = guest::LoadU32(schema::RacerRecordArray(uint32_t(r30) - 303072).count_address());
  // addi r31,r31,1
  r31 = uint64_t(int64_t(int64_t(r31) + 1));
  // lwz r9,788(r3)
  r9 = guest::LoadU32(schema::RacerResultsRecord(uint32_t(r3)).e0_sp_address());
  // addi r26,r26,1
  r26 = uint64_t(int64_t(int64_t(r26) + 1));
  // lwz r10,1760(r3)
  r10 = guest::LoadU32(schema::RacerResultsRecord(uint32_t(r3)).e1_sp_address());
  // cmpw cr6,r31,r11
  cr6 = lifted::Compare<int32_t>(int32_t(r31), int32_t(r11), so);
  // add r29,r9,r29
  r29 = r9 + r29;
  // add r28,r10,r28
  r28 = r10 + r28;
  // blt cr6,0x82105a1c
  if (cr6.lt) goto loc_82105A1C;
loc_82105A78:
  // cmpwi cr6,r23,0
  cr6 = lifted::Compare<int32_t>(int32_t(r23), 0, so);
  // mr r7,r24
  r7 = r24;
  // bne cr6,0x82105a8c
  if (!cr6.eq) goto loc_82105A8C;
  // mr r7,r25
  r7 = r25;
  // beq cr6,0x82105a94
  if (cr6.eq) goto loc_82105A94;
loc_82105A8C:
  // mulli r11,r29,100
  r11 = uint64_t(int64_t(static_cast<int64_t>(r29 * static_cast<uint64_t>(100))));
  // b 0x82105a98
  goto loc_82105A98;
loc_82105A94:
  // mulli r11,r28,100
  r11 = uint64_t(int64_t(static_cast<int64_t>(r28 * static_cast<uint64_t>(100))));
loc_82105A98:
  // li r10,12000
  r10 = uint64_t(int64_t(12000));
  // twllei r26,0
  if (int32_t(r26) == 0 || uint32_t(r26) < 0u) lifted::Trap(0);
  // divw r11,r11,r10
  r11 = uint32_t((int32_t(r10) && !(int32_t(r11) == INT32_MIN && int32_t(r10) == -1)) ? int32_t(r11) / int32_t(r10) : 0);
  // rotlwi r10,r11,1
  r10 = __builtin_rotateleft32(uint32_t(r11), 1);
  // divw r11,r11,r26
  r11 = uint32_t((int32_t(r26) && !(int32_t(r11) == INT32_MIN && int32_t(r26) == -1)) ? int32_t(r11) / int32_t(r26) : 0);
  // addi r10,r10,-1
  r10 = uint64_t(int64_t(int64_t(r10) + -1));
  // cmpwi cr6,r11,100
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 100, so);
  // andc r10,r26,r10
  r10 = r26 & ~r10;
  // twlgei r10,-1
  if (int32_t(r10) == -1 || uint32_t(r10) > 4294967295u) lifted::Trap(0);
  // bne cr6,0x82105ac8
  if (!cr6.eq) goto loc_82105AC8;
  // li r8,150
  r8 = uint64_t(int64_t(150));
  // b 0x82105ae8
  goto loc_82105AE8;
loc_82105AC8:
  // cmpwi cr6,r11,80
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 80, so);
  // blt cr6,0x82105ad8
  if (cr6.lt) goto loc_82105AD8;
  // li r8,130
  r8 = uint64_t(int64_t(130));
  // b 0x82105ae8
  goto loc_82105AE8;
loc_82105AD8:
  // cmpwi cr6,r11,60
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 60, so);
  // li r8,110
  r8 = uint64_t(int64_t(110));
  // bge cr6,0x82105ae8
  if (!cr6.lt) goto loc_82105AE8;
  // li r8,100
  r8 = uint64_t(int64_t(100));
loc_82105AE8:
  // cmpw cr6,r24,r25
  cr6 = lifted::Compare<int32_t>(int32_t(r24), int32_t(r25), so);
  // ble cr6,0x82105afc
  if (!cr6.gt) goto loc_82105AFC;
  // cmpwi cr6,r23,0
  cr6 = lifted::Compare<int32_t>(int32_t(r23), 0, so);
  // bne cr6,0x82105b08
  if (!cr6.eq) goto loc_82105B08;
  // b 0x82105b04
  goto loc_82105B04;
loc_82105AFC:
  // cmpwi cr6,r23,0
  cr6 = lifted::Compare<int32_t>(int32_t(r23), 0, so);
  // beq cr6,0x82105b08
  if (cr6.eq) goto loc_82105B08;
loc_82105B04:
  // li r20,0
  r20 = uint64_t(int64_t(0));
loc_82105B08:
  // lwz r9,0(r22)
  r9 = guest::LoadU32(schema::DayBlockAt129104(uint32_t(r22)).unknown_0_address());
  // subf. r11,r21,r9
  r11 = r9 - r21;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bge 0x82105b54
  if (!cr0.lt) goto loc_82105B54;
  // cmpwi cr6,r11,-10000
  cr6 = lifted::Compare<int32_t>(int32_t(r11), -10000, so);
  // bgt cr6,0x82105b24
  if (cr6.gt) goto loc_82105B24;
  // li r11,200
  r11 = uint64_t(int64_t(200));
  // b 0x82105b94
  goto loc_82105B94;
loc_82105B24:
  // cmpwi cr6,r11,-5000
  cr6 = lifted::Compare<int32_t>(int32_t(r11), -5000, so);
  // bgt cr6,0x82105b34
  if (cr6.gt) goto loc_82105B34;
  // li r11,150
  r11 = uint64_t(int64_t(150));
  // b 0x82105b94
  goto loc_82105B94;
loc_82105B34:
  // cmpwi cr6,r11,-3000
  cr6 = lifted::Compare<int32_t>(int32_t(r11), -3000, so);
  // bgt cr6,0x82105b44
  if (cr6.gt) goto loc_82105B44;
  // li r11,130
  r11 = uint64_t(int64_t(130));
  // b 0x82105b94
  goto loc_82105B94;
loc_82105B44:
  // cmpwi cr6,r11,-1000
  cr6 = lifted::Compare<int32_t>(int32_t(r11), -1000, so);
  // bgt cr6,0x82105b90
  if (cr6.gt) goto loc_82105B90;
  // li r11,110
  r11 = uint64_t(int64_t(110));
  // b 0x82105b94
  goto loc_82105B94;
loc_82105B54:
  // cmpwi cr6,r11,10000
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 10000, so);
  // blt cr6,0x82105b64
  if (cr6.lt) goto loc_82105B64;
  // li r11,70
  r11 = uint64_t(int64_t(70));
  // b 0x82105b94
  goto loc_82105B94;
loc_82105B64:
  // cmpwi cr6,r11,5000
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 5000, so);
  // blt cr6,0x82105b74
  if (cr6.lt) goto loc_82105B74;
  // li r11,80
  r11 = uint64_t(int64_t(80));
  // b 0x82105b94
  goto loc_82105B94;
loc_82105B74:
  // cmpwi cr6,r11,3000
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 3000, so);
  // blt cr6,0x82105b84
  if (cr6.lt) goto loc_82105B84;
  // li r11,90
  r11 = uint64_t(int64_t(90));
  // b 0x82105b94
  goto loc_82105B94;
loc_82105B84:
  // cmpwi cr6,r11,1000
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1000, so);
  // li r11,95
  r11 = uint64_t(int64_t(95));
  // bge cr6,0x82105b94
  if (!cr6.lt) goto loc_82105B94;
loc_82105B90:
  // li r11,100
  r11 = uint64_t(int64_t(100));
loc_82105B94:
  // mulli r10,r7,100
  r10 = uint64_t(int64_t(static_cast<int64_t>(r7 * static_cast<uint64_t>(100))));
  // add r10,r10,r20
  r10 = r10 + r20;
  // mullw r11,r10,r11
  r11 = uint64_t(int64_t(int64_t(int32_t(r10)) * int64_t(int32_t(r11))));
  // mullw r11,r11,r8
  r11 = uint64_t(int64_t(int64_t(int32_t(r11)) * int64_t(int32_t(r8))));
  // li r10,10000
  r10 = uint64_t(int64_t(10000));
  // divw r3,r11,r10
  r3 = uint32_t((int32_t(r10) && !(int32_t(r11) == INT32_MIN && int32_t(r10) == -1)) ? int32_t(r11) / int32_t(r10) : 0);
  // lwz r11,8(r22)
  r11 = guest::LoadU32(schema::DayBlockAt129104(uint32_t(r22)).unknown_8_address());
  // add r11,r26,r11
  r11 = r26 + r11;
  // stw r11,8(r22)
  guest::StoreU32(schema::DayBlockAt129104(uint32_t(r22)).unknown_8_address(), uint32_t(r11));
  // add r11,r9,r3
  r11 = r9 + r3;
  // stw r11,0(r22)
  guest::StoreU32(schema::DayBlockAt129104(uint32_t(r22)).unknown_0_address(), uint32_t(r11));
  // addi r1,r1,192
  r1 = uint64_t(int64_t(int64_t(r1) + 192));
  // b 0x825a6eb8
  // (left out: dead in C++)
  return r3;
}

// sub_82106BB0 game::ModeType8Member::Dtor: lifted from generated/ by lift.py.
lifted::Result f82106BB0(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_82106BB0 (lifted)");
  uint64_t r4 = 0, r5 = 0, r12 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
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
  // mr r31,r3
  r31 = r3;
  // addis r3,r31,1
  r3 = uint64_t(int64_t(int64_t(r31) + 65536));
  // addi r3,r3,-22796
  r3 = uint64_t(int64_t(int64_t(r3) + -22796));
  // bl 0x82238368
  // (left out: dead in C++)
  { const lifted::Result o = game::Type8PanelScreen::Dtor(LIFTED_ARGS(0x82106BD4, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r30,r31,30912
  r30 = uint64_t(int64_t(int64_t(r31) + 30912));
  // addi r3,r30,11040
  r3 = uint64_t(int64_t(int64_t(r30) + 11040));
  // bl 0x822531f0
  // (left out: dead in C++)
  { const lifted::Result o = game::Type8ColorListPart::Dtor(LIFTED_ARGS(0x82106BE0, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r3,r30
  r3 = r30;
  // bl 0x82255198
  // (left out: dead in C++)
  { const lifted::Result o = game::ColorListScreen::Dtor(LIFTED_ARGS(0x82106BE8, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r30,r31,19544
  r30 = uint64_t(int64_t(int64_t(r31) + 19544));
  // addi r3,r30,10844
  r3 = uint64_t(int64_t(int64_t(r30) + 10844));
  // bl 0x822544e8
  // (left out: dead in C++)
  { const lifted::Result o = game::Type8ListPart::Dtor(LIFTED_ARGS(0x82106BF4, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r3,r30
  r3 = r30;
  // bl 0x82257548
  // (left out: dead in C++)
  { const lifted::Result o = game::Type8ListBase::Dtor(LIFTED_ARGS(0x82106BFC, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r3,r31
  r3 = r31;
  // bl 0x8223bf00
  // (left out: dead in C++)
  { const lifted::Result o = game::Type8Screen0::Dtor(LIFTED_ARGS(0x82106C04, r31)); r3 = o.r3; f1 = o.f1; }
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

// sub_821075E0 game::ModeType8Member::Ctor: lifted from generated/ by lift.py.
uint64_t f821075E0(uint64_t r1, uint64_t r13, uint64_t r3) {
  ITC_NATIVE_RUNNING("sub_821075E0 (lifted)");
  uint64_t r4 = 0, r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r31 = 0;
  double f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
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
  // mr r31,r3
  r31 = r3;
  // bl 0x8223d2f0
  // (left out: dead in C++)
  { const lifted::Result o = game::Type8Screen0::Ctor(LIFTED_ARGS(0x821075F8, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r3,r31,9792
  r3 = uint64_t(int64_t(int64_t(r31) + 9792));
  // bl 0x82107358
  // (left out: dead in C++)
  { const lifted::Result o = game::ScreenMachine::Ctor(LIFTED_ARGS(0x82107600, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r3,r31,19544
  r3 = uint64_t(int64_t(int64_t(r31) + 19544));
  // bl 0x8223f140
  // (left out: dead in C++)
  { const lifted::Result o = game::Type8ListScreen::Ctor(LIFTED_ARGS(0x82107608, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r3,r31,30912
  r3 = uint64_t(int64_t(int64_t(r31) + 30912));
  // bl 0x8223dfc0
  // (left out: dead in C++)
  { const lifted::Result o = game::Type8ColorListScreen::Ctor(LIFTED_ARGS(0x82107610, r31)); r3 = o.r3; f1 = o.f1; }
  // addis r3,r31,1
  r3 = uint64_t(int64_t(int64_t(r31) + 65536));
  // addi r3,r3,-22796
  r3 = uint64_t(int64_t(int64_t(r3) + -22796));
  // bl 0x822386f0
  // (left out: dead in C++)
  { const lifted::Result o = game::Type8PanelScreen::Ctor(LIFTED_ARGS(0x8210761C, r31)); r3 = o.r3; f1 = o.f1; }
  // addis r3,r31,1
  r3 = uint64_t(int64_t(int64_t(r31) + 65536));
  // addi r3,r3,-7544
  r3 = uint64_t(int64_t(int64_t(r3) + -7544));
  // bl 0x82107358
  // (left out: dead in C++)
  { const lifted::Result o = game::ScreenMachine::Ctor(LIFTED_ARGS(0x82107628, r31)); r3 = o.r3; f1 = o.f1; }
  // addis r3,r31,1
  r3 = uint64_t(int64_t(int64_t(r31) + 65536));
  // addi r3,r3,2096
  r3 = uint64_t(int64_t(int64_t(r3) + 2096));
  // bl 0x82107358
  // (left out: dead in C++)
  { const lifted::Result o = game::ScreenMachine::Ctor(LIFTED_ARGS(0x82107634, r31)); r3 = o.r3; f1 = o.f1; }
  // addis r3,r31,1
  r3 = uint64_t(int64_t(int64_t(r31) + 65536));
  // addi r3,r3,11736
  r3 = uint64_t(int64_t(int64_t(r3) + 11736));
  // bl 0x82107358
  // (left out: dead in C++)
  { const lifted::Result o = game::ScreenMachine::Ctor(LIFTED_ARGS(0x82107640, r31)); r3 = o.r3; f1 = o.f1; }
  // addis r11,r31,1
  r11 = uint64_t(int64_t(int64_t(r31) + 65536));
  // li r10,0
  r10 = uint64_t(int64_t(0));
  // addi r11,r11,21376
  r11 = uint64_t(int64_t(int64_t(r11) + 21376));
  // mr r3,r31
  r3 = r31;
  // stw r10,4(r11)
  guest::StoreU32(schema::ModeType8Member(uint32_t(r11) - 86912).answer_next_type_address(), uint32_t(r10));
  // stb r10,0(r11)
  guest::StoreU8(schema::ModeType8Member(uint32_t(r11) - 86912).answer_changed_address(), uint8_t(r10));
  // addi r1,r1,96
  r1 = uint64_t(int64_t(int64_t(r1) + 96));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // ld r31,-16(r1)
  r31 = guest::LoadU64(uint32_t(r1) + -16);
  // blr
  return r3;
}

// sub_82107670 game::ModeType8::Ctor: lifted from generated/ by lift.py.
uint64_t f82107670(uint64_t r1, uint64_t r13, uint64_t r3) {
  ITC_NATIVE_RUNNING("sub_82107670 (lifted)");
  uint64_t r4 = 0, r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r31 = 0;
  double f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0;
  uint8_t ca = 0, so = 0;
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
  // mr r31,r3
  r31 = r3;
  // bl 0x82106c20
  // (left out: dead in C++)
  { const lifted::Result o = game::Mode::Ctor(LIFTED_ARGS(0x82107688, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r9,r31,36
  r9 = uint64_t(int64_t(int64_t(r31) + 36));
  // li r11,0
  r11 = uint64_t(int64_t(0));
  // addi r10,r9,204
  r10 = uint64_t(int64_t(int64_t(r9) + 204));
  // li r8,49
  r8 = uint64_t(int64_t(49));
  // stw r11,200(r9)
  guest::StoreU32(schema::ModeType8(uint32_t(r9) - 36).handler_count_address(), uint32_t(r11));
  // addi r9,r10,8
  r9 = uint64_t(int64_t(int64_t(r10) + 8));
loc_821076A0:
  // stw r11,-8(r9)
  guest::StoreU32(schema::ModeType8(uint32_t(r9) - 248).ring_address(), uint32_t(r11));
  // addic. r8,r8,-1
  ca = uint32_t(r8) > 0;
  r8 = uint64_t(int64_t(int64_t(r8) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r8), 0, so);
  // stw r11,-4(r9)
  guest::StoreU32(schema::ModeType8(uint32_t(r9) - 248).ring_address() + 4, uint32_t(r11));
  // stw r11,0(r9)
  guest::StoreU32(schema::ModeType8(uint32_t(r9) - 248).ring_address() + 8, uint32_t(r11));
  // addi r9,r9,12
  r9 = uint64_t(int64_t(int64_t(r9) + 12));
  // bge 0x821076a0
  if (!cr0.lt) goto loc_821076A0;
  // lis r9,-32256
  r9 = uint64_t(int64_t(-2113929216));
  // stw r11,600(r10)
  guest::StoreU32(schema::ModeType8(uint32_t(r10) - 240).ring_count_address(), uint32_t(r11));
  // lis r8,-32256
  r8 = uint64_t(int64_t(-2113929216));
  // stw r11,604(r10)
  guest::StoreU32(schema::ModeType8(uint32_t(r10) - 240).ring_start_address(), uint32_t(r11));
  // addi r9,r9,28000
  r9 = uint64_t(int64_t(int64_t(r9) + 28000));
  // addi r8,r8,27988
  r8 = uint64_t(int64_t(int64_t(r8) + 27988));
  // addi r3,r31,848
  r3 = uint64_t(int64_t(int64_t(r31) + 848));
  // stw r9,0(r31)
  guest::StoreU32(schema::ModeType8(uint32_t(r31)).vtable_address(), uint32_t(r9));
  // stw r8,32(r31)
  guest::StoreU32(schema::ModeType8(uint32_t(r31)).vtable32_address(), uint32_t(r8));
  // bl 0x821075e0
  // (left out: dead in C++)
  r3 = game::ModeType8Member::Ctor(r1, r13, r3);
  // mr r3,r31
  r3 = r31;
  // addi r1,r1,96
  r1 = uint64_t(int64_t(int64_t(r1) + 96));
  // lwz r12,-8(r1)
  r12 = guest::LoadU32(uint32_t(r1) + -8);
  // mtlr r12
  // (left out: dead in C++)
  // ld r31,-16(r1)
  r31 = guest::LoadU64(uint32_t(r1) + -16);
  // blr
  return r3;
}

// sub_821076F8 game::ModeType8::Dtor: lifted from generated/ by lift.py.
lifted::Result f821076F8(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, double f1) {
  ITC_NATIVE_RUNNING("sub_821076F8 (lifted)");
  uint64_t r10 = 0, r11 = 0, r12 = 0, r31 = 0;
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
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // lis r10,-32256
  r10 = uint64_t(int64_t(-2113929216));
  // mr r31,r3
  r31 = r3;
  // addi r11,r11,28000
  r11 = uint64_t(int64_t(int64_t(r11) + 28000));
  // addi r10,r10,27988
  r10 = uint64_t(int64_t(int64_t(r10) + 27988));
  // addi r3,r31,848
  r3 = uint64_t(int64_t(int64_t(r31) + 848));
  // stw r11,0(r31)
  guest::StoreU32(uint32_t(r31) + 0, uint32_t(r11));
  // stw r10,32(r31)
  guest::StoreU32(uint32_t(r31) + 32, uint32_t(r10));
  // bl 0x82106bb0
  // (left out: dead in C++)
  { const lifted::Result o = game::ModeType8Member::Dtor(r1, r13, r3, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // lis r10,-32256
  r10 = uint64_t(int64_t(-2113929216));
  // addi r11,r11,27116
  r11 = uint64_t(int64_t(int64_t(r11) + 27116));
  // addi r10,r10,27148
  r10 = uint64_t(int64_t(int64_t(r10) + 27148));
  // stw r11,0(r31)
  guest::StoreU32(uint32_t(r31) + 0, uint32_t(r11));
  // stw r10,32(r31)
  guest::StoreU32(uint32_t(r31) + 32, uint32_t(r10));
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

// sub_82107758 game::ModeType8::DeletingDestructor: lifted from generated/ by lift.py.
lifted::Result f82107758(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, uint64_t r10, double f1) {
  ITC_NATIVE_RUNNING("sub_82107758 (lifted)");
  uint64_t r5 = 0, r11 = 0, r12 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0;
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
  // mr r31,r3
  r31 = r3;
  // mr r30,r4
  r30 = r4;
  // bl 0x821076f8
  // (left out: dead in C++)
  { const lifted::Result o = game::ModeType8::Dtor(r1, r13, r3, r6, r7, r8, r9, f1); r3 = o.r3; f1 = o.f1; }
  // clrlwi. r11,r30,31
  r11 = uint32_t(r30) & 0x1;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // beq 0x82107788
  if (cr0.eq) goto loc_82107788;
  // mr r3,r31
  r3 = r31;
  // bl 0x825a70e8
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e825A70E8(LIFTED_ARGS(0x82107788, r31)); r3 = o.r3; f1 = o.f1; }
loc_82107788:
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

// sub_821097F0: lifted from generated/ by lift.py.
uint64_t f821097F0(uint64_t r1, uint64_t r13, uint64_t r3) {
  ITC_NATIVE_RUNNING("sub_821097F0 (lifted)");
  uint64_t r0 = 0, r4 = 0, r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r29 = 0, r30 = 0, r31 = 0, ctr = 0;
  double f0 = 0.0, f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0, f30 = 0.0, f31 = 0.0;
  lifted::Vec v0{}, v11{}, v12{}, v13{}, v127{};
  lifted::Temp temp{};
  lifted::Vec vTemp{};
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e8c
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stfd f30,-48(r1)
  lifted::ScalarFloatMode();
  guest::StoreU64(uint32_t(r1) + -48, std::bit_cast<uint64_t>(f30));
  // stfd f31,-40(r1)
  guest::StoreU64(uint32_t(r1) + -40, std::bit_cast<uint64_t>(f31));
  // li r12,-64
  r12 = uint64_t(int64_t(-64));
  // stvx128 v127,r1,r12
  ea = (uint32_t(r1) + uint32_t(r12)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)guest::Pointer(ea), simde_mm_shuffle_epi8(simde_mm_load_si128((simde__m128i*)v127.u8), simde_mm_load_si128((simde__m128i*)VectorMaskL)));
  // stwu r1,-368(r1)
  ea = -368 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r10,-32256
  r10 = uint64_t(int64_t(-2113929216));
  // vspltisw128 v127,0
  simde_mm_store_si128((simde__m128i*)v127.u32, simde_mm_set1_epi32(int(0x0)));
  // lwz r11,16(r3)
  r11 = schema::Font(uint32_t(r3)).params_bits();
  // addi r31,r3,16464
  r31 = uint64_t(int64_t(int64_t(r3) + 16464));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // li r5,64
  r5 = uint64_t(int64_t(64));
  // vupkd3d128 v0,v127,4
  temp.f32 = 3.0f;
  temp.s32 += v127.s16[1];
  vTemp.f32[3] = temp.f32;
  temp.f32 = 3.0f;
  temp.s32 += v127.s16[0];
  vTemp.f32[2] = temp.f32;
  vTemp.f32[1] = 0.0f;
  vTemp.f32[0] = 1.0f;
  v0 = vTemp;
  // mr r3,r31
  r3 = r31;
  // lfs f0,2608(r10)
  temp.u32 = guest::LoadU32(uint32_t(r10) + 2608);
  f0 = double(temp.f32);
  // lis r10,-32256
  r10 = uint64_t(int64_t(-2113929216));
  // stfs f0,188(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + 188, temp.u32);
  // stfs f0,204(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + 204, temp.u32);
  // stfs f0,220(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + 220, temp.u32);
  // vpermwi128 v13,v0,234
  simde_mm_store_si128((simde__m128i*)v13.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v0.u32), 0x15));
  // stfs f0,236(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + 236, temp.u32);
  // lwz r9,8(r11)
  r9 = guest::LoadU32(schema::FontDrawParams(uint32_t(r11)).origin_x_address());
  // lfs f0,10568(r10)
  temp.u32 = guest::LoadU32(uint32_t(r10) + 10568);
  f0 = double(temp.f32);
  // lwz r8,0(r11)
  r8 = guest::LoadU32(schema::FontDrawParams(uint32_t(r11)).x_address());
  // lfs f13,16(r11)
  temp.u32 = guest::LoadU32(schema::FontDrawParams(uint32_t(r11)).angle_address());
  f13 = double(temp.f32);
  // lwz r10,12(r11)
  r10 = guest::LoadU32(schema::FontDrawParams(uint32_t(r11)).origin_y_address());
  // lwz r11,4(r11)
  r11 = guest::LoadU32(schema::FontDrawParams(uint32_t(r11)).y_address());
  // vpermwi128 v12,v0,186
  simde_mm_store_si128((simde__m128i*)v12.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v0.u32), 0x45));
  // vpermwi128 v11,v0,174
  simde_mm_store_si128((simde__m128i*)v11.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v0.u32), 0x51));
  // fmuls f30,f13,f0
  f30 = double(float(f13 * f0));
  // add r29,r10,r11
  r29 = r10 + r11;
  // vpermwi128 v0,v0,171
  simde_mm_store_si128((simde__m128i*)v0.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v0.u32), 0x54));
  // addi r11,r1,80
  r11 = uint64_t(int64_t(int64_t(r1) + 80));
  // add r30,r9,r8
  r30 = r9 + r8;
  // stvx v13,r0,r11
  ea = (uint32_t(r11)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)guest::Pointer(ea), simde_mm_shuffle_epi8(simde_mm_load_si128((simde__m128i*)v13.u8), simde_mm_load_si128((simde__m128i*)VectorMaskL)));
  // addi r11,r1,96
  r11 = uint64_t(int64_t(int64_t(r1) + 96));
  // stvx v12,r0,r11
  ea = (uint32_t(r11)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)guest::Pointer(ea), simde_mm_shuffle_epi8(simde_mm_load_si128((simde__m128i*)v12.u8), simde_mm_load_si128((simde__m128i*)VectorMaskL)));
  // addi r11,r1,112
  r11 = uint64_t(int64_t(int64_t(r1) + 112));
  // stvx v11,r0,r11
  ea = (uint32_t(r11)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)guest::Pointer(ea), simde_mm_shuffle_epi8(simde_mm_load_si128((simde__m128i*)v11.u8), simde_mm_load_si128((simde__m128i*)VectorMaskL)));
  // addi r11,r1,128
  r11 = uint64_t(int64_t(int64_t(r1) + 128));
  // stvx v0,r0,r11
  ea = (uint32_t(r11)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)guest::Pointer(ea), simde_mm_shuffle_epi8(simde_mm_load_si128((simde__m128i*)v0.u8), simde_mm_load_si128((simde__m128i*)VectorMaskL)));
  // bl 0x825a7410
  // (left out: dead in C++)
  { const lifted::Result o = game::memcpy_825A7410(LIFTED_ARGS(0x8210989C, r31)); r3 = o.r3; f1 = o.f1; }
  // vupkd3d128 v0,v127,4
  temp.f32 = 3.0f;
  temp.s32 += v127.s16[1];
  vTemp.f32[3] = temp.f32;
  temp.f32 = 3.0f;
  temp.s32 += v127.s16[0];
  vTemp.f32[2] = temp.f32;
  vTemp.f32[1] = 0.0f;
  vTemp.f32[0] = 1.0f;
  v0 = vTemp;
  // addi r8,r1,80
  r8 = uint64_t(int64_t(int64_t(r1) + 80));
  // addi r9,r1,176
  r9 = uint64_t(int64_t(int64_t(r1) + 176));
  // addi r10,r1,80
  r10 = uint64_t(int64_t(int64_t(r1) + 80));
  // li r11,8
  r11 = uint64_t(int64_t(8));
  // vpermwi128 v13,v0,234
  simde_mm_store_si128((simde__m128i*)v13.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v0.u32), 0x15));
  // vpermwi128 v12,v0,186
  simde_mm_store_si128((simde__m128i*)v12.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v0.u32), 0x45));
  // vpermwi128 v11,v0,174
  simde_mm_store_si128((simde__m128i*)v11.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v0.u32), 0x51));
  // vpermwi128 v0,v0,171
  simde_mm_store_si128((simde__m128i*)v0.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v0.u32), 0x54));
  // stvx v13,r0,r8
  ea = (uint32_t(r8)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)guest::Pointer(ea), simde_mm_shuffle_epi8(simde_mm_load_si128((simde__m128i*)v13.u8), simde_mm_load_si128((simde__m128i*)VectorMaskL)));
  // addi r8,r1,96
  r8 = uint64_t(int64_t(int64_t(r1) + 96));
  // stvx v12,r0,r8
  ea = (uint32_t(r8)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)guest::Pointer(ea), simde_mm_shuffle_epi8(simde_mm_load_si128((simde__m128i*)v12.u8), simde_mm_load_si128((simde__m128i*)VectorMaskL)));
  // addi r8,r1,112
  r8 = uint64_t(int64_t(int64_t(r1) + 112));
  // stvx v11,r0,r8
  ea = (uint32_t(r8)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)guest::Pointer(ea), simde_mm_shuffle_epi8(simde_mm_load_si128((simde__m128i*)v11.u8), simde_mm_load_si128((simde__m128i*)VectorMaskL)));
  // addi r8,r1,128
  r8 = uint64_t(int64_t(int64_t(r1) + 128));
  // stvx v0,r0,r8
  ea = (uint32_t(r8)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)guest::Pointer(ea), simde_mm_shuffle_epi8(simde_mm_load_si128((simde__m128i*)v0.u8), simde_mm_load_si128((simde__m128i*)VectorMaskL)));
  // mtctr r11
  ctr = r11;
loc_821098E0:
  // ld r11,0(r10)
  r11 = guest::LoadU64(uint32_t(r10) + 0);
  // addi r10,r10,8
  r10 = uint64_t(int64_t(int64_t(r10) + 8));
  // std r11,0(r9)
  guest::StoreU64(uint32_t(r9) + 0, r11);
  // addi r9,r9,8
  r9 = uint64_t(int64_t(int64_t(r9) + 8));
  // bdnz 0x821098e0
  --ctr;
  if (uint32_t(ctr) != 0) goto loc_821098E0;
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f30,160(r1)
  lifted::ScalarFloatMode();
  temp.f32 = float(f30);
  guest::StoreU32(uint32_t(r1) + 160, temp.u32);
  // neg r10,r30
  r10 = uint64_t(int64_t(static_cast<int64_t>(-r30)));
  // neg r9,r29
  r9 = uint64_t(int64_t(static_cast<int64_t>(-r29)));
  // addi r5,r1,160
  r5 = uint64_t(int64_t(int64_t(r1) + 160));
  // addi r4,r1,176
  r4 = uint64_t(int64_t(int64_t(r1) + 176));
  // lfs f31,2612(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 2612);
  f31 = double(temp.f32);
  // extsw r11,r10
  r11 = uint64_t(int64_t(int32_t(r10)));
  // extsw r10,r9
  r10 = uint64_t(int64_t(int32_t(r9)));
  // stfs f31,232(r1)
  temp.f32 = float(f31);
  guest::StoreU32(uint32_t(r1) + 232, temp.u32);
  // addi r3,r1,176
  r3 = uint64_t(int64_t(int64_t(r1) + 176));
  // std r11,152(r1)
  guest::StoreU64(uint32_t(r1) + 152, r11);
  // std r10,144(r1)
  guest::StoreU64(uint32_t(r1) + 144, r10);
  // lfd f0,152(r1)
  f0 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 152)));
  // lfd f13,144(r1)
  f13 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 144)));
  // fcfid f0,f0
  f0 = double(std::bit_cast<int64_t>(f0));
  // fcfid f13,f13
  f13 = double(std::bit_cast<int64_t>(f13));
  // frsp f0,f0
  f0 = double(float(f0));
  // stfs f0,224(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + 224, temp.u32);
  // frsp f0,f13
  f0 = double(float(f13));
  // stfs f0,228(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + 228, temp.u32);
  // bl 0x820a2d30
  // (left out: dead in C++)
  { const lifted::Result o = game::Matrix::RotateZ(LIFTED_ARGS(0x8210994C, r31)); r3 = o.r3; f1 = o.f1; }
  // vupkd3d128 v0,v127,4
  temp.f32 = 3.0f;
  temp.s32 += v127.s16[1];
  vTemp.f32[3] = temp.f32;
  temp.f32 = 3.0f;
  temp.s32 += v127.s16[0];
  vTemp.f32[2] = temp.f32;
  vTemp.f32[1] = 0.0f;
  vTemp.f32[0] = 1.0f;
  v0 = vTemp;
  // addi r8,r1,80
  r8 = uint64_t(int64_t(int64_t(r1) + 80));
  // addi r9,r1,240
  r9 = uint64_t(int64_t(int64_t(r1) + 240));
  // addi r10,r1,80
  r10 = uint64_t(int64_t(int64_t(r1) + 80));
  // vpermwi128 v13,v0,234
  simde_mm_store_si128((simde__m128i*)v13.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v0.u32), 0x15));
  // li r11,8
  r11 = uint64_t(int64_t(8));
  // vpermwi128 v12,v0,186
  simde_mm_store_si128((simde__m128i*)v12.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v0.u32), 0x45));
  // vpermwi128 v11,v0,174
  simde_mm_store_si128((simde__m128i*)v11.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v0.u32), 0x51));
  // vpermwi128 v0,v0,171
  simde_mm_store_si128((simde__m128i*)v0.u32, simde_mm_shuffle_epi32(simde_mm_load_si128((simde__m128i*)v0.u32), 0x54));
  // stvx v13,r0,r8
  ea = (uint32_t(r8)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)guest::Pointer(ea), simde_mm_shuffle_epi8(simde_mm_load_si128((simde__m128i*)v13.u8), simde_mm_load_si128((simde__m128i*)VectorMaskL)));
  // addi r8,r1,96
  r8 = uint64_t(int64_t(int64_t(r1) + 96));
  // stvx v12,r0,r8
  ea = (uint32_t(r8)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)guest::Pointer(ea), simde_mm_shuffle_epi8(simde_mm_load_si128((simde__m128i*)v12.u8), simde_mm_load_si128((simde__m128i*)VectorMaskL)));
  // addi r8,r1,112
  r8 = uint64_t(int64_t(int64_t(r1) + 112));
  // stvx v11,r0,r8
  ea = (uint32_t(r8)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)guest::Pointer(ea), simde_mm_shuffle_epi8(simde_mm_load_si128((simde__m128i*)v11.u8), simde_mm_load_si128((simde__m128i*)VectorMaskL)));
  // addi r8,r1,128
  r8 = uint64_t(int64_t(int64_t(r1) + 128));
  // stvx v0,r0,r8
  ea = (uint32_t(r8)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)guest::Pointer(ea), simde_mm_shuffle_epi8(simde_mm_load_si128((simde__m128i*)v0.u8), simde_mm_load_si128((simde__m128i*)VectorMaskL)));
  // mtctr r11
  ctr = r11;
loc_82109990:
  // ld r11,0(r10)
  r11 = guest::LoadU64(uint32_t(r10) + 0);
  // addi r10,r10,8
  r10 = uint64_t(int64_t(int64_t(r10) + 8));
  // std r11,0(r9)
  guest::StoreU64(uint32_t(r9) + 0, r11);
  // addi r9,r9,8
  r9 = uint64_t(int64_t(int64_t(r9) + 8));
  // bdnz 0x82109990
  --ctr;
  if (uint32_t(ctr) != 0) goto loc_82109990;
  // extsw r11,r30
  r11 = uint64_t(int64_t(int32_t(r30)));
  // stfs f31,296(r1)
  lifted::ScalarFloatMode();
  temp.f32 = float(f31);
  guest::StoreU32(uint32_t(r1) + 296, temp.u32);
  // extsw r10,r29
  r10 = uint64_t(int64_t(int32_t(r29)));
  // addi r5,r1,240
  r5 = uint64_t(int64_t(int64_t(r1) + 240));
  // addi r4,r1,176
  r4 = uint64_t(int64_t(int64_t(r1) + 176));
  // mr r3,r31
  r3 = r31;
  // std r11,144(r1)
  guest::StoreU64(uint32_t(r1) + 144, r11);
  // std r10,152(r1)
  guest::StoreU64(uint32_t(r1) + 152, r10);
  // lfd f0,144(r1)
  f0 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 144)));
  // lfd f13,152(r1)
  f13 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 152)));
  // fcfid f0,f0
  f0 = double(std::bit_cast<int64_t>(f0));
  // fcfid f13,f13
  f13 = double(std::bit_cast<int64_t>(f13));
  // frsp f0,f0
  f0 = double(float(f0));
  // stfs f0,288(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + 288, temp.u32);
  // frsp f0,f13
  f0 = double(float(f13));
  // stfs f0,292(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + 292, temp.u32);
  // bl 0x8209bd50
  // (left out: dead in C++)
  { const lifted::Result o = game::Matrix::Multiply(LIFTED_ARGS(0x821099E8, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r1,r1,368
  r1 = uint64_t(int64_t(int64_t(r1) + 368));
  // li r0,-64
  r0 = uint64_t(int64_t(-64));
  // lvx128 v127,r1,r0
  ea = (uint32_t(r1) + uint32_t(r0)) & ~0xF;
  simde_mm_store_si128((simde__m128i*)v127.u8, simde_mm_shuffle_epi8(simde_mm_load_si128((simde__m128i*)guest::Pointer(ea)), simde_mm_load_si128((simde__m128i*)VectorMaskL)));
  // lfd f30,-48(r1)
  lifted::ScalarFloatMode();
  f30 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + -48)));
  // lfd f31,-40(r1)
  f31 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + -40)));
  // b 0x825a6edc
  // (left out: dead in C++)
  return r3;
}

// sub_82109D80: lifted from generated/ by lift.py.
lifted::Result f82109D80(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4) {
  ITC_NATIVE_RUNNING("sub_82109D80 (lifted)");
  uint64_t r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f0 = 0.0, f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t ca = 0, so = 0;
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
  // mr r31,r4
  r31 = r4;
  // mr r30,r3
  r30 = r3;
  // mr r3,r31
  r3 = r31;
  // bl 0x825a9958
  // (left out: dead in C++)
  r3 = game::wcslen(r3);
  // lhz r11,0(r31)
  r11 = guest::LoadU16(schema::FontText(uint32_t(r31)).unit_address());
  // mr r28,r3
  r28 = r3;
  // mr r10,r31
  r10 = r31;
  // li r29,1
  r29 = uint64_t(int64_t(1));
  // b 0x82109dd4
  goto loc_82109DD4;
loc_82109DB0:
  // cmplwi cr6,r11,65489
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 65489, so);
  // beq cr6,0x82109ddc
  if (cr6.eq) goto loc_82109DDC;
  // cmplwi cr6,r11,10
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 10, so);
  // bne cr6,0x82109dcc
  if (!cr6.eq) goto loc_82109DCC;
  // clrlwi r11,r29,16
  r11 = uint32_t(r29) & 0xFFFF;
  // addi r11,r11,1
  r11 = uint64_t(int64_t(int64_t(r11) + 1));
  // clrlwi r29,r11,16
  r29 = uint32_t(r11) & 0xFFFF;
loc_82109DCC:
  // addi r10,r10,2
  r10 = uint64_t(int64_t(int64_t(r10) + 2));
  // lhz r11,0(r10)
  r11 = guest::LoadU16(schema::FontText(uint32_t(r10) - 2).next_unit_address());
loc_82109DD4:
  // cmplwi r11,0
  cr0 = lifted::Compare<uint32_t>(uint32_t(r11), 0, so);
  // bne 0x82109db0
  if (!cr0.eq) goto loc_82109DB0;
loc_82109DDC:
  // lwz r11,16(r30)
  r11 = schema::Font(uint32_t(r30)).params_bits();
  // lis r10,-32256
  r10 = uint64_t(int64_t(-2113929216));
  // mr r4,r31
  r4 = r31;
  // mr r3,r30
  r3 = r30;
  // lfs f0,3140(r10)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r10) + 3140);
  f0 = double(temp.f32);
  // lbz r9,92(r11)
  r9 = guest::LoadU8(schema::FontDrawParams(uint32_t(r11)).unknown_92_address());
  // lfs f13,104(r11)
  temp.u32 = guest::LoadU32(schema::FontDrawParams(uint32_t(r11)).unknown_104_address());
  f13 = double(temp.f32);
  // lbz r10,93(r11)
  r10 = guest::LoadU8(schema::FontDrawParams(uint32_t(r11)).unknown_93_address());
  // fmuls f0,f13,f0
  f0 = double(float(f13 * f0));
  // lbz r11,94(r11)
  r11 = guest::LoadU8(schema::FontDrawParams(uint32_t(r11)).unknown_94_address());
  // fctidz f0,f0
  f0 = std::bit_cast<double>(uint64_t(int64_t(std::isnan(f0) ? int64_t(0x8000000000000000ULL) : (f0 > double(LLONG_MAX)) ? LLONG_MAX : simde_mm_cvttsd_si64(simde_mm_load_sd(&f0)))));
  // stfd f0,80(r1)
  guest::StoreU64(uint32_t(r1) + 80, std::bit_cast<uint64_t>(f0));
  // lbz r8,87(r1)
  r8 = guest::LoadU8(uint32_t(r1) + 87);
  // rotlwi r8,r8,8
  r8 = __builtin_rotateleft32(uint32_t(r8), 8);
  // or r9,r8,r9
  r9 = r8 | r9;
  // rlwinm r9,r9,8,0,23
  r9 = __builtin_rotateleft64(uint32_t(r9) | (r9 << 32), 8) & 0xFFFFFF00;
  // or r10,r9,r10
  r10 = r9 | r10;
  // rlwinm r10,r10,8,0,23
  r10 = __builtin_rotateleft64(uint32_t(r10) | (r10 << 32), 8) & 0xFFFFFF00;
  // or r27,r10,r11
  r27 = r10 | r11;
  // bl 0x82108fe0
  // (left out: dead in C++)
  { const lifted::Result o = game::Font::LineX(LIFTED_ARGS(0x82109E2C, r31)); r3 = o.r3; f1 = o.f1; }
  // li r5,0
  r5 = uint64_t(int64_t(0));
  // mr r4,r29
  r4 = r29;
  // mr r3,r30
  r3 = r30;
  // bl 0x82108568
  // (left out: dead in C++)
  { const lifted::Result o = game::Font::LineY(LIFTED_ARGS(0x82109E3C, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,16(r30)
  r11 = schema::Font(uint32_t(r30)).params_bits();
  // addi r10,r1,80
  r10 = uint64_t(int64_t(int64_t(r1) + 80));
  // lfs f13,16(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(schema::FontDrawParams(uint32_t(r11)).angle_address());
  f13 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // lfd f0,31864(r11)
  f0 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r11) + 31864)));
  // fmul f0,f13,f0
  f0 = f13 * f0;
  // frsp f0,f0
  f0 = double(float(f0));
  // fctiwz f13,f0
  f13 = std::bit_cast<double>(uint64_t(int64_t(std::isnan(f0) ? int64_t(0x80000000U) : (f0 >= double(INT_MAX)) ? INT_MAX : simde_mm_cvttsd_si32(simde_mm_load_sd(&f0)))));
  // stfiwx f13,0,r10
  guest::StoreU32(uint32_t(r10), uint32_t(std::bit_cast<uint64_t>(f13)));
  // lwa r11,80(r1)
  r11 = uint64_t(int64_t(int32_t(guest::LoadU32(uint32_t(r1) + 80))));
  // std r11,80(r1)
  guest::StoreU64(uint32_t(r1) + 80, r11);
  // lfd f13,80(r1)
  f13 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + 80)));
  // fcfid f13,f13
  f13 = double(std::bit_cast<int64_t>(f13));
  // frsp f13,f13
  f13 = double(float(f13));
  // fcmpu cr6,f0,f13
  cr6 = lifted::CompareFloat(f0, f13);
  // beq cr6,0x82109e80
  if (cr6.eq) goto loc_82109E80;
  // bl 0x821097f0
  // (left out: dead in C++)
  r3 = f821097F0(r1, r13, r3);
loc_82109E80:
  // cmplwi cr6,r28,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r28), 0, so);
  // beq cr6,0x82109ee0
  if (cr6.eq) goto loc_82109EE0;
  // addi r29,r30,64
  r29 = uint64_t(int64_t(int64_t(r30) + 64));
loc_82109E8C:
  // lhz r6,0(r31)
  r6 = guest::LoadU16(schema::FontText(uint32_t(r31)).unit_address());
  // mr r11,r6
  r11 = r6;
  // cmplwi cr6,r11,32
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 32, so);
  // beq cr6,0x82109ed0
  if (cr6.eq) goto loc_82109ED0;
  // cmplwi cr6,r11,10
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 10, so);
  // beq cr6,0x82109ed0
  if (cr6.eq) goto loc_82109ED0;
  // cmplwi cr6,r11,65494
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 65494, so);
  // beq cr6,0x82109ed0
  if (cr6.eq) goto loc_82109ED0;
  // cmplwi cr6,r11,65535
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 65535, so);
  // bgt cr6,0x82109ebc
  if (cr6.gt) goto loc_82109EBC;
  // cmplwi cr6,r11,65525
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 65525, so);
  // bgt cr6,0x82109ed0
  if (cr6.gt) goto loc_82109ED0;
loc_82109EBC:
  // mr r7,r27
  r7 = r27;
  // lfs f2,4(r29)
  lifted::ScalarFloatMode();
  temp.u32 = uint32_t(schema::Font(uint32_t(r29) - 64).load_at(68, 4));
  f2 = double(temp.f32);
  // mr r3,r30
  r3 = r30;
  // lfs f1,0(r29)
  temp.u32 = uint32_t(schema::Font(uint32_t(r29) - 64).load_at(64, 4));
  f1 = double(temp.f32);
  // bl 0x82109560
  // (left out: dead in C++)
  { const lifted::Result o = game::Font::AddGlyph(LIFTED_ARGS(0x82109ED0, r31)); r3 = o.r3; f1 = o.f1; }
loc_82109ED0:
  // addic. r28,r28,-1
  ca = uint32_t(r28) > 0;
  r28 = uint64_t(int64_t(int64_t(r28) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r28), 0, so);
  // addi r31,r31,2
  r31 = uint64_t(int64_t(int64_t(r31) + 2));
  // addi r29,r29,8
  r29 = uint64_t(int64_t(int64_t(r29) + 8));
  // bne 0x82109e8c
  if (!cr0.eq) goto loc_82109E8C;
loc_82109EE0:
  // li r3,0
  r3 = uint64_t(int64_t(0));
  // addi r1,r1,144
  r1 = uint64_t(int64_t(int64_t(r1) + 144));
  // b 0x825a6ed4
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_821105A8 game::Results::MeanWord0: lifted from generated/ by lift.py.
double f821105A8(uint64_t r1, uint64_t r3) {
  ITC_NATIVE_RUNNING("sub_821105A8 (lifted)");
  uint64_t r8 = 0, r9 = 0, r10 = 0, r11 = 0;
  double f0 = 0.0, f1 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t ca = 0, so = 0;
  lifted::Temp temp{};
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // lwz r9,0(r3)
  r9 = guest::LoadU32(schema::CareerResults(uint32_t(r3)).count_address());
  // cmpwi r9,0
  cr0 = lifted::Compare<int32_t>(int32_t(r9), 0, so);
  // lfs f1,2612(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r11) + 2612);
  f1 = double(temp.f32);
  // fmr f0,f1
  f0 = f1;
  // ble 0x821105ec
  if (!cr0.gt) goto loc_821105EC;
  // addi r10,r3,4
  r10 = uint64_t(int64_t(int64_t(r3) + 4));
  // mr r11,r9
  r11 = r9;
loc_821105C8:
  // lwa r8,0(r10)
  r8 = uint64_t(int64_t(int32_t(guest::LoadU32(schema::CareerResults(uint32_t(r10) - 4).records_address()))));
  // addic. r11,r11,-1
  ca = uint32_t(r11) > 0;
  r11 = uint64_t(int64_t(int64_t(r11) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // addi r10,r10,48
  r10 = uint64_t(int64_t(int64_t(r10) + 48));
  // std r8,-16(r1)
  guest::StoreU64(uint32_t(r1) + -16, r8);
  // lfd f13,-16(r1)
  lifted::ScalarFloatMode();
  f13 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + -16)));
  // fcfid f13,f13
  f13 = double(std::bit_cast<int64_t>(f13));
  // frsp f13,f13
  f13 = double(float(f13));
  // fadds f0,f13,f0
  f0 = double(float(f13 + f0));
  // bne 0x821105c8
  if (!cr0.eq) goto loc_821105C8;
loc_821105EC:
  // cmpwi cr6,r9,0
  cr6 = lifted::Compare<int32_t>(int32_t(r9), 0, so);
  // beqlr cr6
  if (cr6.eq) return f1;
  // extsw r11,r9
  r11 = uint64_t(int64_t(int32_t(r9)));
  // std r11,-16(r1)
  guest::StoreU64(uint32_t(r1) + -16, r11);
  // lfd f13,-16(r1)
  lifted::ScalarFloatMode();
  f13 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + -16)));
  // fcfid f13,f13
  f13 = double(std::bit_cast<int64_t>(f13));
  // frsp f13,f13
  f13 = double(float(f13));
  // fdivs f1,f0,f13
  f1 = double(float(f0 / f13));
  // blr
  return f1;
}

// sub_82110610 game::Results::MeanWord4: lifted from generated/ by lift.py.
double f82110610(uint64_t r1, uint64_t r3) {
  ITC_NATIVE_RUNNING("sub_82110610 (lifted)");
  uint64_t r8 = 0, r9 = 0, r10 = 0, r11 = 0;
  double f0 = 0.0, f1 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t ca = 0, so = 0;
  lifted::Temp temp{};
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // lwz r9,0(r3)
  r9 = guest::LoadU32(schema::CareerResults(uint32_t(r3)).count_address());
  // cmpwi r9,0
  cr0 = lifted::Compare<int32_t>(int32_t(r9), 0, so);
  // lfs f1,2612(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r11) + 2612);
  f1 = double(temp.f32);
  // fmr f0,f1
  f0 = f1;
  // ble 0x82110654
  if (!cr0.gt) goto loc_82110654;
  // addi r10,r3,8
  r10 = uint64_t(int64_t(int64_t(r3) + 8));
  // mr r11,r9
  r11 = r9;
loc_82110630:
  // lwa r8,0(r10)
  r8 = uint64_t(int64_t(int32_t(guest::LoadU32(schema::CareerResults(uint32_t(r10) - 8).records_address() + 4))));
  // addic. r11,r11,-1
  ca = uint32_t(r11) > 0;
  r11 = uint64_t(int64_t(int64_t(r11) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // addi r10,r10,48
  r10 = uint64_t(int64_t(int64_t(r10) + 48));
  // std r8,-16(r1)
  guest::StoreU64(uint32_t(r1) + -16, r8);
  // lfd f13,-16(r1)
  lifted::ScalarFloatMode();
  f13 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + -16)));
  // fcfid f13,f13
  f13 = double(std::bit_cast<int64_t>(f13));
  // frsp f13,f13
  f13 = double(float(f13));
  // fadds f0,f13,f0
  f0 = double(float(f13 + f0));
  // bne 0x82110630
  if (!cr0.eq) goto loc_82110630;
loc_82110654:
  // cmpwi cr6,r9,0
  cr6 = lifted::Compare<int32_t>(int32_t(r9), 0, so);
  // beqlr cr6
  if (cr6.eq) return f1;
  // extsw r11,r9
  r11 = uint64_t(int64_t(int32_t(r9)));
  // std r11,-16(r1)
  guest::StoreU64(uint32_t(r1) + -16, r11);
  // lfd f13,-16(r1)
  lifted::ScalarFloatMode();
  f13 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + -16)));
  // fcfid f13,f13
  f13 = double(std::bit_cast<int64_t>(f13));
  // frsp f13,f13
  f13 = double(float(f13));
  // fdivs f1,f0,f13
  f1 = double(float(f0 / f13));
  // blr
  return f1;
}

// sub_82110678 game::Results::MeanFloat8: lifted from generated/ by lift.py.
double f82110678(uint64_t r1, uint64_t r3) {
  ITC_NATIVE_RUNNING("sub_82110678 (lifted)");
  uint64_t r9 = 0, r10 = 0, r11 = 0;
  double f0 = 0.0, f1 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t ca = 0, so = 0;
  lifted::Temp temp{};
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // lwz r9,0(r3)
  r9 = guest::LoadU32(schema::CareerResults(uint32_t(r3)).count_address());
  // cmpwi r9,0
  cr0 = lifted::Compare<int32_t>(int32_t(r9), 0, so);
  // lfs f1,2612(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r11) + 2612);
  f1 = double(temp.f32);
  // fmr f0,f1
  f0 = f1;
  // ble 0x821106ac
  if (!cr0.gt) goto loc_821106AC;
  // addi r10,r3,12
  r10 = uint64_t(int64_t(int64_t(r3) + 12));
  // mr r11,r9
  r11 = r9;
loc_82110698:
  // lfs f13,0(r10)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(schema::CareerResults(uint32_t(r10) - 12).records_address() + 8);
  f13 = double(temp.f32);
  // addic. r11,r11,-1
  ca = uint32_t(r11) > 0;
  r11 = uint64_t(int64_t(int64_t(r11) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // fadds f0,f13,f0
  f0 = double(float(f13 + f0));
  // addi r10,r10,48
  r10 = uint64_t(int64_t(int64_t(r10) + 48));
  // bne 0x82110698
  if (!cr0.eq) goto loc_82110698;
loc_821106AC:
  // cmpwi cr6,r9,0
  cr6 = lifted::Compare<int32_t>(int32_t(r9), 0, so);
  // beqlr cr6
  if (cr6.eq) return f1;
  // extsw r11,r9
  r11 = uint64_t(int64_t(int32_t(r9)));
  // std r11,-16(r1)
  guest::StoreU64(uint32_t(r1) + -16, r11);
  // lfd f13,-16(r1)
  lifted::ScalarFloatMode();
  f13 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + -16)));
  // fcfid f13,f13
  f13 = double(std::bit_cast<int64_t>(f13));
  // frsp f13,f13
  f13 = double(float(f13));
  // fdivs f1,f0,f13
  f1 = double(float(f0 / f13));
  // blr
  return f1;
}

// sub_821106D0 game::Results::WonPercent: lifted from generated/ by lift.py.
double f821106D0(uint64_t r1, uint64_t r3) {
  ITC_NATIVE_RUNNING("sub_821106D0 (lifted)");
  uint64_t r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0;
  double f0 = 0.0, f1 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t ca = 0, so = 0;
  lifted::Temp temp{};
  // lwz r11,0(r3)
  r11 = guest::LoadU32(schema::CareerResults(uint32_t(r3)).count_address());
  // li r8,0
  r8 = uint64_t(int64_t(0));
  // cmpwi r11,0
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // ble 0x82110704
  if (!cr0.gt) goto loc_82110704;
  // addi r9,r3,20
  r9 = uint64_t(int64_t(int64_t(r3) + 20));
  // mr r10,r11
  r10 = r11;
loc_821106E8:
  // lwz r7,0(r9)
  r7 = guest::LoadU32(schema::CareerResults(uint32_t(r9) - 20).records_address() + 16);
  // cmpwi cr6,r7,0
  cr6 = lifted::Compare<int32_t>(int32_t(r7), 0, so);
  // beq cr6,0x821106f8
  if (cr6.eq) goto loc_821106F8;
  // addi r8,r8,1
  r8 = uint64_t(int64_t(int64_t(r8) + 1));
loc_821106F8:
  // addic. r10,r10,-1
  ca = uint32_t(r10) > 0;
  r10 = uint64_t(int64_t(int64_t(r10) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r10), 0, so);
  // addi r9,r9,48
  r9 = uint64_t(int64_t(int64_t(r9) + 48));
  // bne 0x821106e8
  if (!cr0.eq) goto loc_821106E8;
loc_82110704:
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // beq cr6,0x82110740
  if (cr6.eq) goto loc_82110740;
  // mulli r10,r8,100
  r10 = uint64_t(int64_t(static_cast<int64_t>(r8 * static_cast<uint64_t>(100))));
  // divw r9,r10,r11
  r9 = uint32_t((int32_t(r11) && !(int32_t(r10) == INT32_MIN && int32_t(r11) == -1)) ? int32_t(r10) / int32_t(r11) : 0);
  // rotlwi r10,r10,1
  r10 = __builtin_rotateleft32(uint32_t(r10), 1);
  // extsw r9,r9
  r9 = uint64_t(int64_t(int32_t(r9)));
  // addi r10,r10,-1
  r10 = uint64_t(int64_t(int64_t(r10) + -1));
  // twllei r11,0
  if (int32_t(r11) == 0 || uint32_t(r11) < 0u) lifted::Trap(0);
  // andc r11,r11,r10
  r11 = r11 & ~r10;
  // std r9,-16(r1)
  guest::StoreU64(uint32_t(r1) + -16, r9);
  // twlgei r11,-1
  if (int32_t(r11) == -1 || uint32_t(r11) > 4294967295u) lifted::Trap(0);
  // lfd f0,-16(r1)
  lifted::ScalarFloatMode();
  f0 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + -16)));
  // fcfid f0,f0
  f0 = double(std::bit_cast<int64_t>(f0));
  // frsp f1,f0
  f1 = double(float(f0));
  // blr
  return f1;
loc_82110740:
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // lfs f1,2612(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r11) + 2612);
  f1 = double(temp.f32);
  // blr
  return f1;
}

// sub_82110750 game::Results::AllWord40Are: lifted from generated/ by lift.py.
uint64_t f82110750(uint64_t r3, uint64_t r4) {
  ITC_NATIVE_RUNNING("sub_82110750 (lifted)");
  uint64_t r8 = 0, r9 = 0, r10 = 0, r11 = 0;
  lifted::Cr cr0, cr6;
  uint8_t so = 0;
  // lwz r9,0(r3)
  r9 = guest::LoadU32(schema::CareerResults(uint32_t(r3)).count_address());
  // li r10,0
  r10 = uint64_t(int64_t(0));
  // cmpwi r9,0
  cr0 = lifted::Compare<int32_t>(int32_t(r9), 0, so);
  // ble 0x82110780
  if (!cr0.gt) goto loc_82110780;
  // addi r11,r3,44
  r11 = uint64_t(int64_t(int64_t(r3) + 44));
loc_82110764:
  // lwz r8,0(r11)
  r8 = guest::LoadU32(schema::CareerResults(uint32_t(r11) - 44).records_address() + 40);
  // cmpw cr6,r8,r4
  cr6 = lifted::Compare<int32_t>(int32_t(r8), int32_t(r4), so);
  // bne cr6,0x82110790
  if (!cr6.eq) goto loc_82110790;
  // addi r10,r10,1
  r10 = uint64_t(int64_t(int64_t(r10) + 1));
  // addi r11,r11,48
  r11 = uint64_t(int64_t(int64_t(r11) + 48));
  // cmpw cr6,r10,r9
  cr6 = lifted::Compare<int32_t>(int32_t(r10), int32_t(r9), so);
  // blt cr6,0x82110764
  if (cr6.lt) goto loc_82110764;
loc_82110780:
  // addi r11,r9,-15
  r11 = uint64_t(int64_t(int64_t(r9) + -15));
  // cntlzw r11,r11
  r11 = uint32_t(r11) == 0 ? 32 : __builtin_clz(uint32_t(r11));
  // rlwinm r3,r11,27,31,31
  r3 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 27) & 0x1;
  // blr
  return r3;
loc_82110790:
  // li r3,0
  r3 = uint64_t(int64_t(0));
  // blr
  return r3;
}

// sub_82110798 game::Results::AnyRepeated: lifted from generated/ by lift.py.
uint64_t f82110798(uint64_t r1, uint64_t r3, uint64_t r4) {
  ITC_NATIVE_RUNNING("sub_82110798 (lifted)");
  uint64_t r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r31 = 0;
  lifted::Cr cr0, cr6;
  uint8_t ca = 0, so = 0;
  // std r31,-8(r1)
  guest::StoreU64(uint32_t(r1) + -8, r31);
  // lwz r31,0(r3)
  r31 = guest::LoadU32(schema::CareerResults(uint32_t(r3)).count_address());
  // li r11,0
  r11 = uint64_t(int64_t(0));
  // cmpwi r31,0
  cr0 = lifted::Compare<int32_t>(int32_t(r31), 0, so);
  // ble 0x82110810
  if (!cr0.gt) goto loc_82110810;
  // addi r8,r1,-68
  r8 = uint64_t(int64_t(int64_t(r1) + -68));
  // addi r10,r3,24
  r10 = uint64_t(int64_t(int64_t(r3) + 24));
loc_821107B4:
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // ble cr6,0x821107ec
  if (!cr6.gt) goto loc_821107EC;
  // lwz r5,0(r10)
  r5 = guest::LoadU32(schema::CareerResults(uint32_t(r10) - 24).records_address() + 20);
  // addi r9,r1,-68
  r9 = uint64_t(int64_t(int64_t(r1) + -68));
  // mr r7,r11
  r7 = r11;
loc_821107C8:
  // lwz r6,-60(r9)
  r6 = guest::LoadU32(uint32_t(r9) + -60);
  // cmpw cr6,r6,r5
  cr6 = lifted::Compare<int32_t>(int32_t(r6), int32_t(r5), so);
  // bne cr6,0x821107e0
  if (!cr6.eq) goto loc_821107E0;
  // lwz r6,0(r9)
  r6 = guest::LoadU32(uint32_t(r9) + 0);
  // addi r6,r6,1
  r6 = uint64_t(int64_t(int64_t(r6) + 1));
  // stw r6,0(r9)
  guest::StoreU32(uint32_t(r9) + 0, uint32_t(r6));
loc_821107E0:
  // addic. r7,r7,-1
  ca = uint32_t(r7) > 0;
  r7 = uint64_t(int64_t(int64_t(r7) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r7), 0, so);
  // addi r9,r9,4
  r9 = uint64_t(int64_t(int64_t(r9) + 4));
  // bne 0x821107c8
  if (!cr0.eq) goto loc_821107C8;
loc_821107EC:
  // lwz r9,0(r10)
  r9 = guest::LoadU32(schema::CareerResults(uint32_t(r10) - 24).records_address() + 20);
  // addi r11,r11,1
  r11 = uint64_t(int64_t(int64_t(r11) + 1));
  // addi r10,r10,48
  r10 = uint64_t(int64_t(int64_t(r10) + 48));
  // cmpw cr6,r11,r31
  cr6 = lifted::Compare<int32_t>(int32_t(r11), int32_t(r31), so);
  // stw r9,-60(r8)
  guest::StoreU32(uint32_t(r8) + -60, uint32_t(r9));
  // li r9,0
  r9 = uint64_t(int64_t(0));
  // stw r9,0(r8)
  guest::StoreU32(uint32_t(r8) + 0, uint32_t(r9));
  // addi r8,r8,4
  r8 = uint64_t(int64_t(int64_t(r8) + 4));
  // blt cr6,0x821107b4
  if (cr6.lt) goto loc_821107B4;
loc_82110810:
  // li r10,0
  r10 = uint64_t(int64_t(0));
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // ble cr6,0x8211083c
  if (!cr6.gt) goto loc_8211083C;
  // addi r9,r1,-68
  r9 = uint64_t(int64_t(int64_t(r1) + -68));
loc_82110820:
  // lwz r8,0(r9)
  r8 = guest::LoadU32(uint32_t(r9) + 0);
  // cmpw cr6,r8,r4
  cr6 = lifted::Compare<int32_t>(int32_t(r8), int32_t(r4), so);
  // bge cr6,0x82110848
  if (!cr6.lt) goto loc_82110848;
  // addi r10,r10,1
  r10 = uint64_t(int64_t(int64_t(r10) + 1));
  // addi r9,r9,4
  r9 = uint64_t(int64_t(int64_t(r9) + 4));
  // cmpw cr6,r10,r11
  cr6 = lifted::Compare<int32_t>(int32_t(r10), int32_t(r11), so);
  // blt cr6,0x82110820
  if (cr6.lt) goto loc_82110820;
loc_8211083C:
  // li r3,0
  r3 = uint64_t(int64_t(0));
loc_82110840:
  // ld r31,-8(r1)
  r31 = guest::LoadU64(uint32_t(r1) + -8);
  // blr
  return r3;
loc_82110848:
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // b 0x82110840
  goto loc_82110840;
}

// sub_82110928 game::DayLog::SumRaces: lifted from generated/ by lift.py.
double f82110928(uint64_t r1, uint64_t r3) {
  ITC_NATIVE_RUNNING("sub_82110928 (lifted)");
  uint64_t r9 = 0, r10 = 0, r11 = 0;
  double f0 = 0.0, f1 = 0.0, f13 = 0.0;
  lifted::Cr cr0;
  uint8_t ca = 0, so = 0;
  lifted::Temp temp{};
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // addi r10,r3,16
  r10 = uint64_t(int64_t(int64_t(r3) + 16));
  // lfs f0,2612(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r11) + 2612);
  f0 = double(temp.f32);
  // li r11,9
  r11 = uint64_t(int64_t(9));
loc_82110938:
  // lwa r9,0(r10)
  r9 = uint64_t(int64_t(int32_t(guest::LoadU32(schema::CareerDayLog(uint32_t(r10) - 16).records_address() + 12))));
  // addic. r11,r11,-1
  ca = uint32_t(r11) > 0;
  r11 = uint64_t(int64_t(int64_t(r11) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // addi r10,r10,12
  r10 = uint64_t(int64_t(int64_t(r10) + 12));
  // std r9,-16(r1)
  guest::StoreU64(uint32_t(r1) + -16, r9);
  // lfd f13,-16(r1)
  lifted::ScalarFloatMode();
  f13 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + -16)));
  // fcfid f13,f13
  f13 = double(std::bit_cast<int64_t>(f13));
  // frsp f13,f13
  f13 = double(float(f13));
  // fadds f0,f13,f0
  f0 = double(float(f13 + f0));
  // bne 0x82110938
  if (!cr0.eq) goto loc_82110938;
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // lfs f13,8124(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 8124);
  f13 = double(temp.f32);
  // fmuls f1,f0,f13
  f1 = double(float(f0 * f13));
  // blr
  return f1;
}

// sub_82110970 game::DayLog::SumWord8: lifted from generated/ by lift.py.
double f82110970(uint64_t r1, uint64_t r3) {
  ITC_NATIVE_RUNNING("sub_82110970 (lifted)");
  uint64_t r9 = 0, r10 = 0, r11 = 0;
  double f0 = 0.0, f1 = 0.0, f13 = 0.0;
  lifted::Cr cr0;
  uint8_t ca = 0, so = 0;
  lifted::Temp temp{};
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // addi r10,r3,24
  r10 = uint64_t(int64_t(int64_t(r3) + 24));
  // lfs f0,2612(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r11) + 2612);
  f0 = double(temp.f32);
  // li r11,9
  r11 = uint64_t(int64_t(9));
loc_82110980:
  // lwa r9,0(r10)
  r9 = uint64_t(int64_t(int32_t(guest::LoadU32(schema::CareerDayLog(uint32_t(r10) - 24).records_address() + 20))));
  // addic. r11,r11,-1
  ca = uint32_t(r11) > 0;
  r11 = uint64_t(int64_t(int64_t(r11) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // addi r10,r10,12
  r10 = uint64_t(int64_t(int64_t(r10) + 12));
  // std r9,-16(r1)
  guest::StoreU64(uint32_t(r1) + -16, r9);
  // lfd f13,-16(r1)
  lifted::ScalarFloatMode();
  f13 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + -16)));
  // fcfid f13,f13
  f13 = double(std::bit_cast<int64_t>(f13));
  // frsp f13,f13
  f13 = double(float(f13));
  // fadds f0,f13,f0
  f0 = double(float(f13 + f0));
  // bne 0x82110980
  if (!cr0.eq) goto loc_82110980;
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // lfs f13,8124(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 8124);
  f13 = double(temp.f32);
  // fmuls f1,f0,f13
  f1 = double(float(f0 * f13));
  // blr
  return f1;
}

// sub_82110B40 game::Items::AllWonKind5Or4: lifted from generated/ by lift.py.
uint64_t f82110B40(uint64_t r1, uint64_t r13, uint64_t r3) {
  ITC_NATIVE_RUNNING("sub_82110B40 (lifted)");
  uint64_t r4 = 0, r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r30 = 0, r31 = 0;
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
  // stwu r1,-3120(r1)
  ea = -3120 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lwz r11,6048(r3)
  r11 = guest::LoadU32(schema::CareerSave(uint32_t(r3)).kind5_won_address());
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // beq cr6,0x82110b68
  if (cr6.eq) goto loc_82110B68;
loc_82110B60:
  // li r3,0
  r3 = uint64_t(int64_t(0));
  // b 0x82110bd0
  goto loc_82110BD0;
loc_82110B68:
  // addis r30,r3,2
  r30 = uint64_t(int64_t(int64_t(r3) + 131072));
  // li r31,0
  r31 = uint64_t(int64_t(0));
  // addi r30,r30,-26118
  r30 = uint64_t(int64_t(int64_t(r30) + -26118));
loc_82110B74:
  // mr r3,r31
  r3 = r31;
  // bl 0x82117178
  // (left out: dead in C++)
  { const lifted::Result o = game::DataTables::Item(LIFTED_ARGS(0x82110B7C, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // addi r3,r1,80
  r3 = uint64_t(int64_t(int64_t(r1) + 80));
  // li r5,3008
  r5 = uint64_t(int64_t(3008));
  // bl 0x825a7410
  // (left out: dead in C++)
  { const lifted::Result o = game::memcpy_825A7410(LIFTED_ARGS(0x82110B8C, r31)); r3 = o.r3; f1 = o.f1; }
  // lbz r11,115(r1)
  r11 = guest::LoadU8(uint32_t(r1) + 115);
  // extsb r11,r11
  r11 = uint64_t(int64_t(int8_t(r11)));
  // cmpwi cr6,r11,5
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 5, so);
  // beq cr6,0x82110bbc
  if (cr6.eq) goto loc_82110BBC;
  // cmpwi cr6,r11,4
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 4, so);
  // bne cr6,0x82110bb0
  if (!cr6.eq) goto loc_82110BB0;
  // lhz r11,122(r1)
  r11 = guest::LoadU16(uint32_t(r1) + 122);
  // cmplwi cr6,r11,4
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 4, so);
  // beq cr6,0x82110bbc
  if (cr6.eq) goto loc_82110BBC;
loc_82110BB0:
  // lhz r11,0(r30)
  r11 = guest::LoadU16(uint32_t(r30) + 0);
  // cmplwi cr6,r11,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 0, so);
  // beq cr6,0x82110b60
  if (cr6.eq) goto loc_82110B60;
loc_82110BBC:
  // addi r31,r31,1
  r31 = uint64_t(int64_t(int64_t(r31) + 1));
  // addi r30,r30,12
  r30 = uint64_t(int64_t(int64_t(r30) + 12));
  // cmpwi cr6,r31,400
  cr6 = lifted::Compare<int32_t>(int32_t(r31), 400, so);
  // blt cr6,0x82110b74
  if (cr6.lt) goto loc_82110B74;
  // li r3,1
  r3 = uint64_t(int64_t(1));
loc_82110BD0:
  // addi r1,r1,3120
  r1 = uint64_t(int64_t(int64_t(r1) + 3120));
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

// sub_82110BE8 game::Progress::TablesDoneAtLeast: lifted from generated/ by lift.py.
uint64_t f82110BE8(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4) {
  ITC_NATIVE_RUNNING("sub_82110BE8 (lifted)");
  uint64_t r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r25 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e7c
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-144(r1)
  ea = -144 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // addis r27,r3,2
  r27 = uint64_t(int64_t(int64_t(r3) + 131072));
  // mr r25,r4
  r25 = r4;
  // li r26,0
  r26 = uint64_t(int64_t(0));
  // li r28,0
  r28 = uint64_t(int64_t(0));
  // li r31,2
  r31 = uint64_t(int64_t(2));
  // addi r27,r27,-19080
  r27 = uint64_t(int64_t(int64_t(r27) + -19080));
loc_82110C0C:
  // li r4,0
  r4 = uint64_t(int64_t(0));
  // mr r3,r31
  r3 = r31;
  // li r30,0
  r30 = uint64_t(int64_t(0));
  // bl 0x82117190
  // (left out: dead in C++)
  { const lifted::Result o = game::DataTables::Entry56(LIFTED_ARGS(0x82110C1C, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r3)
  r11 = guest::LoadU32(schema::CareerEntry56(uint32_t(r3)).kind_address());
  // cmpwi cr6,r11,-1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), -1, so);
  // beq cr6,0x82110c60
  if (cr6.eq) goto loc_82110C60;
  // mr r29,r27
  r29 = r27;
loc_82110C2C:
  // lwz r11,0(r29)
  r11 = guest::LoadU32(schema::CareerSave(uint32_t(r29) - 111992).table_words_address() + 1536);
  // addi r28,r28,1
  r28 = uint64_t(int64_t(int64_t(r28) + 1));
  // cmpwi cr6,r11,2
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 2, so);
  // bne cr6,0x82110c40
  if (!cr6.eq) goto loc_82110C40;
  // addi r26,r26,1
  r26 = uint64_t(int64_t(int64_t(r26) + 1));
loc_82110C40:
  // addi r30,r30,1
  r30 = uint64_t(int64_t(int64_t(r30) + 1));
  // mr r3,r31
  r3 = r31;
  // mr r4,r30
  r4 = r30;
  // addi r29,r29,4
  r29 = uint64_t(int64_t(int64_t(r29) + 4));
  // bl 0x82117190
  // (left out: dead in C++)
  { const lifted::Result o = game::DataTables::Entry56(LIFTED_ARGS(0x82110C54, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,0(r3)
  r11 = guest::LoadU32(schema::CareerEntry56(uint32_t(r3)).kind_address());
  // cmpwi cr6,r11,-1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), -1, so);
  // bne cr6,0x82110c2c
  if (!cr6.eq) goto loc_82110C2C;
loc_82110C60:
  // addi r31,r31,1
  r31 = uint64_t(int64_t(int64_t(r31) + 1));
  // addi r27,r27,768
  r27 = uint64_t(int64_t(int64_t(r27) + 768));
  // cmpwi cr6,r31,8
  cr6 = lifted::Compare<int32_t>(int32_t(r31), 8, so);
  // blt cr6,0x82110c0c
  if (cr6.lt) goto loc_82110C0C;
  // mulli r10,r26,100
  r10 = uint64_t(int64_t(static_cast<int64_t>(r26 * static_cast<uint64_t>(100))));
  // rotlwi r11,r10,1
  r11 = __builtin_rotateleft32(uint32_t(r10), 1);
  // divw r10,r10,r28
  r10 = uint32_t((int32_t(r28) && !(int32_t(r10) == INT32_MIN && int32_t(r28) == -1)) ? int32_t(r10) / int32_t(r28) : 0);
  // addi r11,r11,-1
  r11 = uint64_t(int64_t(int64_t(r11) + -1));
  // twllei r28,0
  if (int32_t(r28) == 0 || uint32_t(r28) < 0u) lifted::Trap(0);
  // andc r11,r28,r11
  r11 = r28 & ~r11;
  // cmpw cr6,r10,r25
  cr6 = lifted::Compare<int32_t>(int32_t(r10), int32_t(r25), so);
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // twlgei r11,-1
  if (int32_t(r11) == -1 || uint32_t(r11) > 4294967295u) lifted::Trap(0);
  // bge cr6,0x82110c9c
  if (!cr6.lt) goto loc_82110C9C;
  // li r3,0
  r3 = uint64_t(int64_t(0));
loc_82110C9C:
  // addi r1,r1,144
  r1 = uint64_t(int64_t(int64_t(r1) + 144));
  // b 0x825a6ecc
  // (left out: dead in C++)
  return r3;
}

// sub_82110CA8: lifted from generated/ by lift.py.
uint64_t f82110CA8(uint64_t r1, uint64_t r3, uint64_t r4, uint64_t r5) {
  ITC_NATIVE_RUNNING("sub_82110CA8 (lifted)");
  uint64_t r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r31 = 0;
  double f0 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t ca = 0, so = 0;
  lifted::Temp temp{};
  // std r31,-8(r1)
  guest::StoreU64(uint32_t(r1) + -8, r31);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // li r31,11
  r31 = uint64_t(int64_t(11));
  // li r6,13
  r6 = uint64_t(int64_t(13));
  // li r7,15
  r7 = uint64_t(int64_t(15));
  // li r8,18
  r8 = uint64_t(int64_t(18));
  // lfs f0,-32208(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32208);
  f0 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f0,-144(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -144, temp.u32);
  // li r9,21
  r9 = uint64_t(int64_t(21));
  // li r10,24
  r10 = uint64_t(int64_t(24));
  // stw r31,-332(r1)
  guest::StoreU32(uint32_t(r1) + -332, uint32_t(r31));
  // stw r6,-324(r1)
  guest::StoreU32(uint32_t(r1) + -324, uint32_t(r6));
  // stw r7,-316(r1)
  guest::StoreU32(uint32_t(r1) + -316, uint32_t(r7));
  // lfs f0,-32212(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32212);
  f0 = double(temp.f32);
  // li r11,10
  r11 = uint64_t(int64_t(10));
  // stfs f0,-140(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -140, temp.u32);
  // stw r8,-304(r1)
  guest::StoreU32(uint32_t(r1) + -304, uint32_t(r8));
  // stw r9,-292(r1)
  guest::StoreU32(uint32_t(r1) + -292, uint32_t(r9));
  // stw r10,-280(r1)
  guest::StoreU32(uint32_t(r1) + -280, uint32_t(r10));
  // stw r11,-336(r1)
  guest::StoreU32(uint32_t(r1) + -336, uint32_t(r11));
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // lfs f0,8676(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 8676);
  f0 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f0,-136(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -136, temp.u32);
  // lfs f0,-32216(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32216);
  f0 = double(temp.f32);
  // li r11,12
  r11 = uint64_t(int64_t(12));
  // stfs f0,-132(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -132, temp.u32);
  // stw r11,-328(r1)
  guest::StoreU32(uint32_t(r1) + -328, uint32_t(r11));
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // lfs f0,10576(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 10576);
  f0 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f0,-128(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -128, temp.u32);
  // lfs f0,-32220(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32220);
  f0 = double(temp.f32);
  // li r11,14
  r11 = uint64_t(int64_t(14));
  // stfs f0,-124(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -124, temp.u32);
  // stw r11,-320(r1)
  guest::StoreU32(uint32_t(r1) + -320, uint32_t(r11));
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // lfs f0,-32224(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32224);
  f0 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f0,-120(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -120, temp.u32);
  // lfs f0,-32228(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32228);
  f0 = double(temp.f32);
  // li r11,16
  r11 = uint64_t(int64_t(16));
  // stfs f0,-116(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -116, temp.u32);
  // stw r11,-312(r1)
  guest::StoreU32(uint32_t(r1) + -312, uint32_t(r11));
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // lfs f0,-32232(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32232);
  f0 = double(temp.f32);
  // li r11,17
  r11 = uint64_t(int64_t(17));
  // stfs f0,-112(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -112, temp.u32);
  // stw r11,-308(r1)
  guest::StoreU32(uint32_t(r1) + -308, uint32_t(r11));
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // lfs f0,-32236(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32236);
  f0 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f0,-108(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -108, temp.u32);
  // lfs f0,-32240(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32240);
  f0 = double(temp.f32);
  // li r11,19
  r11 = uint64_t(int64_t(19));
  // stfs f0,-104(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -104, temp.u32);
  // stw r11,-300(r1)
  guest::StoreU32(uint32_t(r1) + -300, uint32_t(r11));
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // lfs f0,-32244(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32244);
  f0 = double(temp.f32);
  // li r11,20
  r11 = uint64_t(int64_t(20));
  // stfs f0,-100(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -100, temp.u32);
  // stw r11,-296(r1)
  guest::StoreU32(uint32_t(r1) + -296, uint32_t(r11));
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // lfs f0,-32248(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32248);
  f0 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f0,-96(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -96, temp.u32);
  // lfs f0,-32252(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32252);
  f0 = double(temp.f32);
  // li r11,22
  r11 = uint64_t(int64_t(22));
  // stfs f0,-92(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -92, temp.u32);
  // stw r11,-288(r1)
  guest::StoreU32(uint32_t(r1) + -288, uint32_t(r11));
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // lfs f0,9844(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 9844);
  f0 = double(temp.f32);
  // li r11,23
  r11 = uint64_t(int64_t(23));
  // stfs f0,-88(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -88, temp.u32);
  // stw r11,-284(r1)
  guest::StoreU32(uint32_t(r1) + -284, uint32_t(r11));
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // lfs f0,-32256(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32256);
  f0 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f0,-272(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -272, temp.u32);
  // lfs f0,8696(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 8696);
  f0 = double(temp.f32);
  // stfs f0,-268(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -268, temp.u32);
  // li r11,5
  r11 = uint64_t(int64_t(5));
  // stw r31,-68(r1)
  guest::StoreU32(uint32_t(r1) + -68, uint32_t(r31));
  // stw r6,-64(r1)
  guest::StoreU32(uint32_t(r1) + -64, uint32_t(r6));
  // stw r11,-80(r1)
  guest::StoreU32(uint32_t(r1) + -80, uint32_t(r11));
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // lfs f0,-32260(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32260);
  f0 = double(temp.f32);
  // li r11,7
  r11 = uint64_t(int64_t(7));
  // stfs f0,-264(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -264, temp.u32);
  // stw r11,-76(r1)
  guest::StoreU32(uint32_t(r1) + -76, uint32_t(r11));
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // lfs f0,-32264(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32264);
  f0 = double(temp.f32);
  // li r11,9
  r11 = uint64_t(int64_t(9));
  // stfs f0,-260(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -260, temp.u32);
  // stw r11,-72(r1)
  guest::StoreU32(uint32_t(r1) + -72, uint32_t(r11));
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // lfs f0,-32268(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32268);
  f0 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f0,-256(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -256, temp.u32);
  // lfs f0,26892(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 26892);
  f0 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f0,-252(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -252, temp.u32);
  // lfs f0,8692(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 8692);
  f0 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f0,-248(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -248, temp.u32);
  // lfs f13,-32272(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32272);
  f13 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f13,-244(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + -244, temp.u32);
  // lfs f13,-32276(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32276);
  f13 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f13,-240(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + -240, temp.u32);
  // lfs f13,-32280(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32280);
  f13 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f13,-236(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + -236, temp.u32);
  // lfs f13,-32284(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32284);
  f13 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f13,-232(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + -232, temp.u32);
  // lfs f13,-32288(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32288);
  f13 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f13,-228(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + -228, temp.u32);
  // lfs f13,13744(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 13744);
  f13 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f13,-224(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + -224, temp.u32);
  // lfs f13,-32292(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32292);
  f13 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f13,-220(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + -220, temp.u32);
  // lfs f13,3124(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 3124);
  f13 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f13,-216(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + -216, temp.u32);
  // lfs f13,8120(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 8120);
  f13 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f13,-400(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + -400, temp.u32);
  // lfs f13,26160(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 26160);
  f13 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f13,-396(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + -396, temp.u32);
  // lfs f13,-32296(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32296);
  f13 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f13,-392(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + -392, temp.u32);
  // lfs f13,-32300(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32300);
  f13 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f13,-388(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + -388, temp.u32);
  // lfs f13,-32304(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32304);
  f13 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f13,-384(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + -384, temp.u32);
  // lfs f13,-32308(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32308);
  f13 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f13,-380(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + -380, temp.u32);
  // lfs f13,11316(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 11316);
  f13 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f13,-376(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + -376, temp.u32);
  // lfs f13,-32312(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32312);
  f13 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f13,-372(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + -372, temp.u32);
  // lfs f13,-32316(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32316);
  f13 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f13,-368(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + -368, temp.u32);
  // lfs f13,-32320(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32320);
  f13 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f13,-364(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + -364, temp.u32);
  // lfs f13,10148(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 10148);
  f13 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f13,-360(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + -360, temp.u32);
  // lfs f13,-32324(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32324);
  f13 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f13,-356(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + -356, temp.u32);
  // stw r10,-48(r1)
  guest::StoreU32(uint32_t(r1) + -48, uint32_t(r10));
  // stfs f0,-208(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -208, temp.u32);
  // li r10,27
  r10 = uint64_t(int64_t(27));
  // stw r7,-60(r1)
  guest::StoreU32(uint32_t(r1) + -60, uint32_t(r7));
  // stw r8,-56(r1)
  guest::StoreU32(uint32_t(r1) + -56, uint32_t(r8));
  // lfs f13,-32328(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32328);
  f13 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f13,-352(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + -352, temp.u32);
  // stw r9,-52(r1)
  guest::StoreU32(uint32_t(r1) + -52, uint32_t(r9));
  // stw r10,-44(r1)
  guest::StoreU32(uint32_t(r1) + -44, uint32_t(r10));
  // li r10,30
  r10 = uint64_t(int64_t(30));
  // lfs f13,-32332(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32332);
  f13 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f13,-348(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + -348, temp.u32);
  // stw r10,-40(r1)
  guest::StoreU32(uint32_t(r1) + -40, uint32_t(r10));
  // li r10,33
  r10 = uint64_t(int64_t(33));
  // lfs f13,-32336(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32336);
  f13 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f13,-344(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + -344, temp.u32);
  // stw r10,-36(r1)
  guest::StoreU32(uint32_t(r1) + -36, uint32_t(r10));
  // li r10,37
  r10 = uint64_t(int64_t(37));
  // lfs f0,8152(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 8152);
  f0 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f0,-204(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -204, temp.u32);
  // stw r10,-32(r1)
  guest::StoreU32(uint32_t(r1) + -32, uint32_t(r10));
  // li r10,41
  r10 = uint64_t(int64_t(41));
  // lfs f0,10704(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 10704);
  f0 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f0,-200(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -200, temp.u32);
  // stw r10,-28(r1)
  guest::StoreU32(uint32_t(r1) + -28, uint32_t(r10));
  // li r10,45
  r10 = uint64_t(int64_t(45));
  // lfs f0,9576(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 9576);
  f0 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f0,-196(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -196, temp.u32);
  // stw r10,-24(r1)
  guest::StoreU32(uint32_t(r1) + -24, uint32_t(r10));
  // lfs f0,-32716(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32716);
  f0 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f0,-192(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -192, temp.u32);
  // lfs f0,3396(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 3396);
  f0 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f0,-188(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -188, temp.u32);
  // lfs f0,-32340(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32340);
  f0 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f0,-184(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -184, temp.u32);
  // lfs f0,8112(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 8112);
  f0 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f0,-180(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -180, temp.u32);
  // lfs f0,9572(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 9572);
  f0 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f0,-176(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -176, temp.u32);
  // lfs f0,9596(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 9596);
  f0 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f0,-172(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -172, temp.u32);
  // lfs f0,-32344(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32344);
  f0 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f0,-168(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -168, temp.u32);
  // lfs f0,3860(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 3860);
  f0 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f0,-164(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -164, temp.u32);
  // lfs f0,-32348(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32348);
  f0 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f0,-160(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -160, temp.u32);
  // lfs f0,10784(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 10784);
  f0 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f0,-156(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -156, temp.u32);
  // lfs f0,11324(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 11324);
  f0 = double(temp.f32);
  // addic. r11,r5,-1
  ca = uint32_t(r5) > 0;
  r11 = uint64_t(int64_t(int64_t(r5) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // stfs f0,-152(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -152, temp.u32);
  // blt 0x821110f8
  if (cr0.lt) goto loc_821110F8;
  // lfs f0,5960(r3)
  temp.u32 = guest::LoadU32(schema::CareerSave(uint32_t(r3)).stats_address() + 5912);
  f0 = double(temp.f32);
  // rlwinm r10,r11,2,0,29
  r10 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 2) & 0xFFFFFFFC;
loc_8211105C:
  // addi r9,r1,-144
  r9 = uint64_t(int64_t(int64_t(r1) + -144));
  // lfsx f13,r10,r9
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r10) + uint32_t(r9));
  f13 = double(temp.f32);
  // fcmpu cr6,f13,f0
  cr6 = lifted::CompareFloat(f13, f0);
  // bgt cr6,0x82111104
  if (cr6.gt) goto loc_82111104;
  // addi r9,r1,-272
  r9 = uint64_t(int64_t(int64_t(r1) + -272));
  // lfsx f13,r10,r9
  temp.u32 = guest::LoadU32(uint32_t(r10) + uint32_t(r9));
  f13 = double(temp.f32);
  // fcmpu cr6,f13,f0
  cr6 = lifted::CompareFloat(f13, f0);
  // ble cr6,0x82111118
  if (!cr6.gt) goto loc_82111118;
  // addi r9,r1,-400
  r9 = uint64_t(int64_t(int64_t(r1) + -400));
  // lfs f13,5952(r3)
  temp.u32 = guest::LoadU32(schema::CareerSave(uint32_t(r3)).stats_address() + 5904);
  f13 = double(temp.f32);
  // lfsx f12,r10,r9
  temp.u32 = guest::LoadU32(uint32_t(r10) + uint32_t(r9));
  f12 = double(temp.f32);
  // fcmpu cr6,f12,f13
  cr6 = lifted::CompareFloat(f12, f13);
  // ble cr6,0x82111120
  if (!cr6.gt) goto loc_82111120;
  // lha r9,66(r3)
  r9 = uint64_t(int64_t(int16_t(guest::LoadU16(schema::CareerSave(uint32_t(r3)).stats_address() + 18))));
  // addi r7,r1,-336
  r7 = uint64_t(int64_t(int64_t(r1) + -336));
  // lha r8,70(r3)
  r8 = uint64_t(int64_t(int16_t(guest::LoadU16(schema::CareerSave(uint32_t(r3)).stats_address() + 22))));
  // mulli r6,r9,100
  r6 = uint64_t(int64_t(static_cast<int64_t>(r9 * static_cast<uint64_t>(100))));
  // lwzx r7,r10,r7
  r7 = guest::LoadU32(uint32_t(r10) + uint32_t(r7));
  // rotlwi r9,r6,1
  r9 = __builtin_rotateleft32(uint32_t(r6), 1);
  // divw r6,r6,r8
  r6 = uint32_t((int32_t(r8) && !(int32_t(r6) == INT32_MIN && int32_t(r8) == -1)) ? int32_t(r6) / int32_t(r8) : 0);
  // addi r9,r9,-1
  r9 = uint64_t(int64_t(int64_t(r9) + -1));
  // twllei r8,0
  if (int32_t(r8) == 0 || uint32_t(r8) < 0u) lifted::Trap(0);
  // andc r9,r8,r9
  r9 = r8 & ~r9;
  // cmpw cr6,r7,r6
  cr6 = lifted::Compare<int32_t>(int32_t(r7), int32_t(r6), so);
  // twlgei r9,-1
  if (int32_t(r9) == -1 || uint32_t(r9) > 4294967295u) lifted::Trap(0);
  // ble cr6,0x82111128
  if (!cr6.gt) goto loc_82111128;
  // addi r9,r1,-208
  r9 = uint64_t(int64_t(int64_t(r1) + -208));
  // lfs f13,5968(r3)
  temp.u32 = guest::LoadU32(schema::CareerSave(uint32_t(r3)).stats_address() + 5920);
  f13 = double(temp.f32);
  // lfsx f12,r10,r9
  temp.u32 = guest::LoadU32(uint32_t(r10) + uint32_t(r9));
  f12 = double(temp.f32);
  // fcmpu cr6,f12,f13
  cr6 = lifted::CompareFloat(f12, f13);
  // ble cr6,0x82111130
  if (!cr6.gt) goto loc_82111130;
  // addi r9,r1,-80
  r9 = uint64_t(int64_t(int64_t(r1) + -80));
  // lha r8,6016(r3)
  r8 = uint64_t(int64_t(int16_t(guest::LoadU16(schema::CareerSave(uint32_t(r3)).stats_address() + 5968))));
  // lwzx r9,r10,r9
  r9 = guest::LoadU32(uint32_t(r10) + uint32_t(r9));
  // cmpw cr6,r9,r8
  cr6 = lifted::Compare<int32_t>(int32_t(r9), int32_t(r8), so);
  // ble cr6,0x82111138
  if (!cr6.gt) goto loc_82111138;
  // addic. r11,r11,-1
  ca = uint32_t(r11) > 0;
  r11 = uint64_t(int64_t(int64_t(r11) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // addi r10,r10,-4
  r10 = uint64_t(int64_t(int64_t(r10) + -4));
  // bge 0x8211105c
  if (!cr0.lt) goto loc_8211105C;
loc_821110F8:
  // li r3,0
  r3 = uint64_t(int64_t(0));
loc_821110FC:
  // ld r31,-8(r1)
  r31 = guest::LoadU64(uint32_t(r1) + -8);
  // blr
  return r3;
loc_82111104:
  // li r10,0
  r10 = uint64_t(int64_t(0));
  // sth r11,8(r4)
  guest::StoreU16(schema::CareerPick(uint32_t(r4)).first_value_address(), uint16_t(r11));
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // stw r10,4(r4)
  guest::StoreU32(schema::CareerPick(uint32_t(r4)).first_kind_address(), uint32_t(r10));
  // b 0x821110fc
  goto loc_821110FC;
loc_82111118:
  // addi r11,r11,15
  r11 = uint64_t(int64_t(int64_t(r11) + 15));
  // b 0x82111104
  goto loc_82111104;
loc_82111120:
  // addi r11,r11,30
  r11 = uint64_t(int64_t(int64_t(r11) + 30));
  // b 0x82111104
  goto loc_82111104;
loc_82111128:
  // addi r11,r11,45
  r11 = uint64_t(int64_t(int64_t(r11) + 45));
  // b 0x82111104
  goto loc_82111104;
loc_82111130:
  // addi r11,r11,60
  r11 = uint64_t(int64_t(int64_t(r11) + 60));
  // b 0x82111104
  goto loc_82111104;
loc_82111138:
  // addi r11,r11,75
  r11 = uint64_t(int64_t(int64_t(r11) + 75));
  // b 0x82111104
  goto loc_82111104;
}

// sub_82111140: lifted from generated/ by lift.py.
lifted::Result f82111140(uint64_t r1, uint64_t r3, uint64_t r4, uint64_t r5) {
  ITC_NATIVE_RUNNING("sub_82111140 (lifted)");
  uint64_t r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0;
  double f0 = 0.0, f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0, f31 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t ca = 0, so = 0;
  lifted::Temp temp{};
  // stfd f31,-8(r1)
  lifted::ScalarFloatMode();
  guest::StoreU64(uint32_t(r1) + -8, std::bit_cast<uint64_t>(f31));
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // lfs f0,8696(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 8696);
  f0 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f0,-336(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -336, temp.u32);
  // lfs f0,10720(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 10720);
  f0 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f0,-332(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -332, temp.u32);
  // lfs f0,-32212(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32212);
  f0 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f0,-328(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -328, temp.u32);
  // stfs f0,-140(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -140, temp.u32);
  // lfs f13,10576(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 10576);
  f13 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f13,-324(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + -324, temp.u32);
  // lfs f13,9844(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 9844);
  f13 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f13,-320(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + -320, temp.u32);
  // stfs f13,-128(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + -128, temp.u32);
  // lfs f12,-32108(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32108);
  f12 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f12,-316(r1)
  temp.f32 = float(f12);
  guest::StoreU32(uint32_t(r1) + -316, temp.u32);
  // lfs f12,8680(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 8680);
  f12 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f12,-312(r1)
  temp.f32 = float(f12);
  guest::StoreU32(uint32_t(r1) + -312, temp.u32);
  // lfs f12,-32112(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32112);
  f12 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f12,-308(r1)
  temp.f32 = float(f12);
  guest::StoreU32(uint32_t(r1) + -308, temp.u32);
  // lfs f12,11328(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 11328);
  f12 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f12,-304(r1)
  temp.f32 = float(f12);
  guest::StoreU32(uint32_t(r1) + -304, temp.u32);
  // lfs f12,10152(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 10152);
  f12 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f12,-300(r1)
  temp.f32 = float(f12);
  guest::StoreU32(uint32_t(r1) + -300, temp.u32);
  // stfs f12,-108(r1)
  temp.f32 = float(f12);
  guest::StoreU32(uint32_t(r1) + -108, temp.u32);
  // lfs f11,11448(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 11448);
  f11 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f11,-296(r1)
  temp.f32 = float(f11);
  guest::StoreU32(uint32_t(r1) + -296, temp.u32);
  // stfs f11,-104(r1)
  temp.f32 = float(f11);
  guest::StoreU32(uint32_t(r1) + -104, temp.u32);
  // lfs f10,10736(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 10736);
  f10 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f10,-292(r1)
  temp.f32 = float(f10);
  guest::StoreU32(uint32_t(r1) + -292, temp.u32);
  // stfs f10,-100(r1)
  temp.f32 = float(f10);
  guest::StoreU32(uint32_t(r1) + -100, temp.u32);
  // lfs f9,10708(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 10708);
  f9 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f9,-288(r1)
  temp.f32 = float(f9);
  guest::StoreU32(uint32_t(r1) + -288, temp.u32);
  // stfs f9,-96(r1)
  temp.f32 = float(f9);
  guest::StoreU32(uint32_t(r1) + -96, temp.u32);
  // lfs f8,11440(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 11440);
  f8 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f8,-284(r1)
  temp.f32 = float(f8);
  guest::StoreU32(uint32_t(r1) + -284, temp.u32);
  // stfs f8,-92(r1)
  temp.f32 = float(f8);
  guest::StoreU32(uint32_t(r1) + -92, temp.u32);
  // lfs f7,2608(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 2608);
  f7 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f7,-280(r1)
  temp.f32 = float(f7);
  guest::StoreU32(uint32_t(r1) + -280, temp.u32);
  // stfs f7,-88(r1)
  temp.f32 = float(f7);
  guest::StoreU32(uint32_t(r1) + -88, temp.u32);
  // lfs f6,9588(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 9588);
  f6 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f6,-144(r1)
  temp.f32 = float(f6);
  guest::StoreU32(uint32_t(r1) + -144, temp.u32);
  // lfs f0,-32216(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32216);
  f0 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f0,-136(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -136, temp.u32);
  // lfs f0,-32224(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32224);
  f0 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f0,-132(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -132, temp.u32);
  // lfs f0,-32116(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32116);
  f0 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f0,-124(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -124, temp.u32);
  // lfs f0,-32120(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32120);
  f0 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f0,-120(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -120, temp.u32);
  // lfs f0,-32124(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32124);
  f0 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f0,-116(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -116, temp.u32);
  // lfs f0,11504(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 11504);
  f0 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f0,-112(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -112, temp.u32);
  // lfs f0,3860(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 3860);
  f0 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f0,-400(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -400, temp.u32);
  // lfs f0,26544(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 26544);
  f0 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f0,-396(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -396, temp.u32);
  // lfs f0,-32128(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32128);
  f0 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f0,-392(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -392, temp.u32);
  // lfs f0,26548(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 26548);
  f0 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f0,-388(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -388, temp.u32);
  // lfs f0,-32132(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32132);
  f0 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f0,-384(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -384, temp.u32);
  // lfs f0,7820(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 7820);
  f0 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f0,-380(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -380, temp.u32);
  // lfs f0,-32136(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32136);
  f0 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f0,-376(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -376, temp.u32);
  // lfs f0,-32140(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32140);
  f0 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f0,-372(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -372, temp.u32);
  // lfs f0,-32144(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32144);
  f0 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f0,-368(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -368, temp.u32);
  // lfs f0,-32148(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32148);
  f0 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f0,-364(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -364, temp.u32);
  // lfs f0,7816(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 7816);
  f0 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f0,-360(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -360, temp.u32);
  // lfs f0,-32152(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32152);
  f0 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f0,-356(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -356, temp.u32);
  // lfs f0,-32156(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32156);
  f0 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f0,-352(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -352, temp.u32);
  // lfs f0,-32160(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32160);
  f0 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f0,-348(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -348, temp.u32);
  // lfs f0,-32164(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32164);
  f0 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f0,-344(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -344, temp.u32);
  // lfs f0,8692(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 8692);
  f0 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f0,-208(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -208, temp.u32);
  // lfs f13,-32168(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32168);
  f13 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f13,-204(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + -204, temp.u32);
  // lfs f12,11436(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 11436);
  f12 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f12,-200(r1)
  temp.f32 = float(f12);
  guest::StoreU32(uint32_t(r1) + -200, temp.u32);
  // lfs f11,-32288(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32288);
  f11 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f11,-196(r1)
  temp.f32 = float(f11);
  guest::StoreU32(uint32_t(r1) + -196, temp.u32);
  // lfs f10,13744(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 13744);
  f10 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f10,-192(r1)
  temp.f32 = float(f10);
  guest::StoreU32(uint32_t(r1) + -192, temp.u32);
  // lfs f9,-32292(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32292);
  f9 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f9,-188(r1)
  temp.f32 = float(f9);
  guest::StoreU32(uint32_t(r1) + -188, temp.u32);
  // lfs f8,3124(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 3124);
  f8 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f8,-184(r1)
  temp.f32 = float(f8);
  guest::StoreU32(uint32_t(r1) + -184, temp.u32);
  // lfs f7,26692(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 26692);
  f7 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f7,-180(r1)
  temp.f32 = float(f7);
  guest::StoreU32(uint32_t(r1) + -180, temp.u32);
  // lfs f6,8152(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 8152);
  f6 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f6,-176(r1)
  temp.f32 = float(f6);
  guest::StoreU32(uint32_t(r1) + -176, temp.u32);
  // lfs f5,11396(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 11396);
  f5 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f5,-172(r1)
  temp.f32 = float(f5);
  guest::StoreU32(uint32_t(r1) + -172, temp.u32);
  // lfs f4,11384(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 11384);
  f4 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f4,-168(r1)
  temp.f32 = float(f4);
  guest::StoreU32(uint32_t(r1) + -168, temp.u32);
  // lfs f3,11372(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 11372);
  f3 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f3,-164(r1)
  temp.f32 = float(f3);
  guest::StoreU32(uint32_t(r1) + -164, temp.u32);
  // lfs f2,8684(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 8684);
  f2 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f2,-160(r1)
  temp.f32 = float(f2);
  guest::StoreU32(uint32_t(r1) + -160, temp.u32);
  // lfs f1,13736(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 13736);
  f1 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f1,-156(r1)
  temp.f32 = float(f1);
  guest::StoreU32(uint32_t(r1) + -156, temp.u32);
  // lfs f31,9576(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 9576);
  f31 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f0,-80(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -80, temp.u32);
  // lis r10,-32255
  r10 = uint64_t(int64_t(-2113863680));
  // stfs f31,-152(r1)
  temp.f32 = float(f31);
  guest::StoreU32(uint32_t(r1) + -152, temp.u32);
  // stfs f13,-76(r1)
  temp.f32 = float(f13);
  guest::StoreU32(uint32_t(r1) + -76, temp.u32);
  // stfs f12,-72(r1)
  temp.f32 = float(f12);
  guest::StoreU32(uint32_t(r1) + -72, temp.u32);
  // lfs f0,10764(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 10764);
  f0 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f0,-272(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -272, temp.u32);
  // stfs f11,-68(r1)
  temp.f32 = float(f11);
  guest::StoreU32(uint32_t(r1) + -68, temp.u32);
  // stfs f10,-64(r1)
  temp.f32 = float(f10);
  guest::StoreU32(uint32_t(r1) + -64, temp.u32);
  // stfs f9,-60(r1)
  temp.f32 = float(f9);
  guest::StoreU32(uint32_t(r1) + -60, temp.u32);
  // lfs f0,12200(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 12200);
  f0 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f0,-268(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -268, temp.u32);
  // stfs f8,-56(r1)
  temp.f32 = float(f8);
  guest::StoreU32(uint32_t(r1) + -56, temp.u32);
  // stfs f7,-52(r1)
  temp.f32 = float(f7);
  guest::StoreU32(uint32_t(r1) + -52, temp.u32);
  // stfs f6,-48(r1)
  temp.f32 = float(f6);
  guest::StoreU32(uint32_t(r1) + -48, temp.u32);
  // lfs f0,8128(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 8128);
  f0 = double(temp.f32);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // stfs f0,-264(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -264, temp.u32);
  // stfs f5,-44(r1)
  temp.f32 = float(f5);
  guest::StoreU32(uint32_t(r1) + -44, temp.u32);
  // stfs f4,-40(r1)
  temp.f32 = float(f4);
  guest::StoreU32(uint32_t(r1) + -40, temp.u32);
  // stfs f3,-36(r1)
  temp.f32 = float(f3);
  guest::StoreU32(uint32_t(r1) + -36, temp.u32);
  // lfs f0,-32176(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32176);
  f0 = double(temp.f32);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // stfs f0,-260(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -260, temp.u32);
  // stfs f2,-32(r1)
  temp.f32 = float(f2);
  guest::StoreU32(uint32_t(r1) + -32, temp.u32);
  // stfs f1,-28(r1)
  temp.f32 = float(f1);
  guest::StoreU32(uint32_t(r1) + -28, temp.u32);
  // stfs f31,-24(r1)
  temp.f32 = float(f31);
  guest::StoreU32(uint32_t(r1) + -24, temp.u32);
  // lfs f0,7132(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 7132);
  f0 = double(temp.f32);
  // addic. r11,r5,-1
  ca = uint32_t(r5) > 0;
  r11 = uint64_t(int64_t(int64_t(r5) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // stfs f0,-256(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -256, temp.u32);
  // lfs f0,-32172(r10)
  temp.u32 = guest::LoadU32(uint32_t(r10) + -32172);
  f0 = double(temp.f32);
  // lis r10,-32255
  r10 = uint64_t(int64_t(-2113863680));
  // stfs f0,-252(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -252, temp.u32);
  // lfs f0,-32180(r10)
  temp.u32 = guest::LoadU32(uint32_t(r10) + -32180);
  f0 = double(temp.f32);
  // lis r10,-32255
  r10 = uint64_t(int64_t(-2113863680));
  // stfs f0,-248(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -248, temp.u32);
  // lfs f0,-32184(r10)
  temp.u32 = guest::LoadU32(uint32_t(r10) + -32184);
  f0 = double(temp.f32);
  // lis r10,-32255
  r10 = uint64_t(int64_t(-2113863680));
  // stfs f0,-244(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -244, temp.u32);
  // lfs f0,-32188(r10)
  temp.u32 = guest::LoadU32(uint32_t(r10) + -32188);
  f0 = double(temp.f32);
  // lis r10,-32255
  r10 = uint64_t(int64_t(-2113863680));
  // stfs f0,-240(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -240, temp.u32);
  // lfs f0,-32192(r10)
  temp.u32 = guest::LoadU32(uint32_t(r10) + -32192);
  f0 = double(temp.f32);
  // lis r10,-32256
  r10 = uint64_t(int64_t(-2113929216));
  // stfs f0,-236(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -236, temp.u32);
  // lfs f0,8136(r10)
  temp.u32 = guest::LoadU32(uint32_t(r10) + 8136);
  f0 = double(temp.f32);
  // lis r10,-32255
  r10 = uint64_t(int64_t(-2113863680));
  // stfs f0,-232(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -232, temp.u32);
  // lfs f0,-32196(r10)
  temp.u32 = guest::LoadU32(uint32_t(r10) + -32196);
  f0 = double(temp.f32);
  // lis r10,-32256
  r10 = uint64_t(int64_t(-2113929216));
  // stfs f0,-228(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -228, temp.u32);
  // lfs f0,26980(r10)
  temp.u32 = guest::LoadU32(uint32_t(r10) + 26980);
  f0 = double(temp.f32);
  // lis r10,-32255
  r10 = uint64_t(int64_t(-2113863680));
  // stfs f0,-224(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -224, temp.u32);
  // lfs f0,-32200(r10)
  temp.u32 = guest::LoadU32(uint32_t(r10) + -32200);
  f0 = double(temp.f32);
  // lis r10,-32255
  r10 = uint64_t(int64_t(-2113863680));
  // stfs f0,-220(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -220, temp.u32);
  // lfs f0,-32204(r10)
  temp.u32 = guest::LoadU32(uint32_t(r10) + -32204);
  f0 = double(temp.f32);
  // stfs f0,-216(r1)
  temp.f32 = float(f0);
  guest::StoreU32(uint32_t(r1) + -216, temp.u32);
  // blt 0x82111580
  if (cr0.lt) goto loc_82111580;
  // lfs f13,5936(r3)
  temp.u32 = guest::LoadU32(schema::CareerSave(uint32_t(r3)).stats_address() + 5888);
  f13 = double(temp.f32);
  // rlwinm r10,r11,2,0,29
  r10 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 2) & 0xFFFFFFFC;
loc_821114D4:
  // addi r9,r1,-336
  r9 = uint64_t(int64_t(int64_t(r1) + -336));
  // lfsx f0,r10,r9
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r10) + uint32_t(r9));
  f0 = double(temp.f32);
  // fcmpu cr6,f0,f13
  cr6 = lifted::CompareFloat(f0, f13);
  // bgt cr6,0x8211158c
  if (cr6.gt) goto loc_8211158C;
  // addi r9,r1,-144
  r9 = uint64_t(int64_t(int64_t(r1) + -144));
  // lfs f0,5928(r3)
  temp.u32 = guest::LoadU32(schema::CareerSave(uint32_t(r3)).stats_address() + 5880);
  f0 = double(temp.f32);
  // lfsx f12,r10,r9
  temp.u32 = guest::LoadU32(uint32_t(r10) + uint32_t(r9));
  f12 = double(temp.f32);
  // fcmpu cr6,f12,f0
  cr6 = lifted::CompareFloat(f12, f0);
  // bgt cr6,0x821115a0
  if (cr6.gt) goto loc_821115A0;
  // addi r7,r1,-400
  r7 = uint64_t(int64_t(int64_t(r1) + -400));
  // lha r9,60(r3)
  r9 = uint64_t(int64_t(int16_t(guest::LoadU16(schema::CareerSave(uint32_t(r3)).stats_address() + 12))));
  // lha r8,70(r3)
  r8 = uint64_t(int64_t(int16_t(guest::LoadU16(schema::CareerSave(uint32_t(r3)).stats_address() + 22))));
  // mulli r9,r9,100
  r9 = uint64_t(int64_t(static_cast<int64_t>(r9 * static_cast<uint64_t>(100))));
  // lfsx f12,r10,r7
  temp.u32 = guest::LoadU32(uint32_t(r10) + uint32_t(r7));
  f12 = double(temp.f32);
  // divw r7,r9,r8
  r7 = uint32_t((int32_t(r8) && !(int32_t(r9) == INT32_MIN && int32_t(r8) == -1)) ? int32_t(r9) / int32_t(r8) : 0);
  // rotlwi r9,r9,1
  r9 = __builtin_rotateleft32(uint32_t(r9), 1);
  // extsw r7,r7
  r7 = uint64_t(int64_t(int32_t(r7)));
  // addi r9,r9,-1
  r9 = uint64_t(int64_t(int64_t(r9) + -1));
  // twllei r8,0
  if (int32_t(r8) == 0 || uint32_t(r8) < 0u) lifted::Trap(0);
  // andc r9,r8,r9
  r9 = r8 & ~r9;
  // std r7,-16(r1)
  guest::StoreU64(uint32_t(r1) + -16, r7);
  // twlgei r9,-1
  if (int32_t(r9) == -1 || uint32_t(r9) > 4294967295u) lifted::Trap(0);
  // lfd f11,-16(r1)
  f11 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + -16)));
  // fcfid f11,f11
  f11 = double(std::bit_cast<int64_t>(f11));
  // frsp f11,f11
  f11 = double(float(f11));
  // fcmpu cr6,f12,f11
  cr6 = lifted::CompareFloat(f12, f11);
  // ble cr6,0x821115a8
  if (!cr6.gt) goto loc_821115A8;
  // addi r9,r1,-208
  r9 = uint64_t(int64_t(int64_t(r1) + -208));
  // lfsx f12,r10,r9
  temp.u32 = guest::LoadU32(uint32_t(r10) + uint32_t(r9));
  f12 = double(temp.f32);
  // fcmpu cr6,f12,f13
  cr6 = lifted::CompareFloat(f12, f13);
  // ble cr6,0x821115b0
  if (!cr6.gt) goto loc_821115B0;
  // addi r9,r1,-80
  r9 = uint64_t(int64_t(int64_t(r1) + -80));
  // lfsx f12,r10,r9
  temp.u32 = guest::LoadU32(uint32_t(r10) + uint32_t(r9));
  f12 = double(temp.f32);
  // fcmpu cr6,f12,f0
  cr6 = lifted::CompareFloat(f12, f0);
  // ble cr6,0x821115b8
  if (!cr6.gt) goto loc_821115B8;
  // addi r9,r1,-272
  r9 = uint64_t(int64_t(int64_t(r1) + -272));
  // lfs f0,6040(r3)
  temp.u32 = guest::LoadU32(schema::CareerSave(uint32_t(r3)).stats_address() + 5992);
  f0 = double(temp.f32);
  // lfsx f12,r10,r9
  temp.u32 = guest::LoadU32(uint32_t(r10) + uint32_t(r9));
  f12 = double(temp.f32);
  // fcmpu cr6,f12,f0
  cr6 = lifted::CompareFloat(f12, f0);
  // ble cr6,0x821115c0
  if (!cr6.gt) goto loc_821115C0;
  // addic. r11,r11,-1
  ca = uint32_t(r11) > 0;
  r11 = uint64_t(int64_t(int64_t(r11) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // addi r10,r10,-4
  r10 = uint64_t(int64_t(int64_t(r10) + -4));
  // bge 0x821114d4
  if (!cr0.lt) goto loc_821114D4;
loc_82111580:
  // li r3,0
  r3 = uint64_t(int64_t(0));
loc_82111584:
  // lfd f31,-8(r1)
  lifted::ScalarFloatMode();
  f31 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + -8)));
  // blr
  return {r3, f1};
loc_8211158C:
  // li r10,2
  r10 = uint64_t(int64_t(2));
  // sth r11,16(r4)
  guest::StoreU16(schema::CareerPick(uint32_t(r4)).second_value_address(), uint16_t(r11));
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // stw r10,12(r4)
  guest::StoreU32(schema::CareerPick(uint32_t(r4)).second_kind_address(), uint32_t(r10));
  // b 0x82111584
  goto loc_82111584;
loc_821115A0:
  // addi r11,r11,15
  r11 = uint64_t(int64_t(int64_t(r11) + 15));
  // b 0x8211158c
  goto loc_8211158C;
loc_821115A8:
  // addi r11,r11,30
  r11 = uint64_t(int64_t(int64_t(r11) + 30));
  // b 0x8211158c
  goto loc_8211158C;
loc_821115B0:
  // addi r11,r11,45
  r11 = uint64_t(int64_t(int64_t(r11) + 45));
  // b 0x8211158c
  goto loc_8211158C;
loc_821115B8:
  // addi r11,r11,60
  r11 = uint64_t(int64_t(int64_t(r11) + 60));
  // b 0x8211158c
  goto loc_8211158C;
loc_821115C0:
  // addi r11,r11,75
  r11 = uint64_t(int64_t(int64_t(r11) + 75));
  // b 0x8211158c
  goto loc_8211158C;
}

// sub_821115C8 game::Pick::IsSpecial: lifted from generated/ by lift.py.
uint64_t f821115C8(uint64_t r1, uint64_t r3, uint64_t r4, uint64_t r5) {
  ITC_NATIVE_RUNNING("sub_821115C8 (lifted)");
  uint64_t r11 = 0;
  lifted::Cr cr6;
  uint8_t so = 0;
  // std r3,16(r1)
  guest::StoreU64(uint32_t(r1) + 16, r3);
  // std r4,24(r1)
  guest::StoreU64(uint32_t(r1) + 24, r4);
  // std r5,32(r1)
  guest::StoreU64(uint32_t(r1) + 32, r5);
  // lwz r11,20(r1)
  r11 = guest::LoadU32(uint32_t(r1) + 20);
  // cmpwi cr6,r11,5
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 5, so);
  // bne cr6,0x821115fc
  if (!cr6.eq) goto loc_821115FC;
  // lha r11,24(r1)
  r11 = uint64_t(int64_t(int16_t(guest::LoadU16(uint32_t(r1) + 24))));
  // cmpwi cr6,r11,17
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 17, so);
  // blt cr6,0x82111620
  if (cr6.lt) goto loc_82111620;
  // cmpwi cr6,r11,71
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 71, so);
  // bge cr6,0x82111620
  if (!cr6.lt) goto loc_82111620;
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // blr
  return r3;
loc_821115FC:
  // lwz r11,28(r1)
  r11 = guest::LoadU32(uint32_t(r1) + 28);
  // cmpwi cr6,r11,3
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 3, so);
  // bne cr6,0x82111620
  if (!cr6.eq) goto loc_82111620;
  // lha r11,32(r1)
  r11 = uint64_t(int64_t(int16_t(guest::LoadU16(uint32_t(r1) + 32))));
  // cmpwi cr6,r11,4
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 4, so);
  // blt cr6,0x82111620
  if (cr6.lt) goto loc_82111620;
  // cmpwi cr6,r11,6
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 6, so);
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // bltlr cr6
  if (cr6.lt) return r3;
loc_82111620:
  // li r3,0
  r3 = uint64_t(int64_t(0));
  // blr
  return r3;
}

// sub_82112260: lifted from generated/ by lift.py.
lifted::Result f82112260(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5, double f1) {
  ITC_NATIVE_RUNNING("sub_82112260 (lifted)");
  uint64_t r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0, ctr = 0;
  double f0 = 0.0, f12 = 0.0, f13 = 0.0, f31 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t ca = 0, so = 0;
  lifted::Temp temp{};
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e80
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stfd f31,-64(r1)
  lifted::ScalarFloatMode();
  guest::StoreU64(uint32_t(r1) + -64, std::bit_cast<uint64_t>(f31));
  // stwu r1,-176(r1)
  ea = -176 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // mr r29,r3
  r29 = r3;
  // mr r31,r4
  r31 = r4;
  // addi r11,r29,48
  r11 = uint64_t(int64_t(int64_t(r29) + 48));
  // mr r26,r5
  r26 = r5;
  // addi r27,r11,5672
  r27 = uint64_t(int64_t(int64_t(r11) + 5672));
  // addi r28,r11,4948
  r28 = uint64_t(int64_t(int64_t(r11) + 4948));
  // lwz r11,0(r27)
  r11 = guest::LoadU32(schema::CareerSave(uint32_t(r27) - 5720).stats_address() + 5672);
  // cmpwi cr6,r11,10
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 10, so);
  // bne cr6,0x82112824
  if (!cr6.eq) goto loc_82112824;
  // lwz r11,0(r28)
  r11 = guest::LoadU32(schema::CareerSave(uint32_t(r28) - 4996).stats_address() + 4948);
  // cmpwi cr6,r11,15
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 15, so);
  // bne cr6,0x82112824
  if (!cr6.eq) goto loc_82112824;
  // lwz r11,6048(r29)
  r11 = guest::LoadU32(schema::CareerSave(uint32_t(r29)).kind5_won_address());
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // beq cr6,0x821122f4
  if (cr6.eq) goto loc_821122F4;
  // lhz r11,60(r29)
  r11 = guest::LoadU16(schema::CareerSave(uint32_t(r29)).stats_address() + 12);
  // cmplwi cr6,r11,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 0, so);
  // bne cr6,0x821122f4
  if (!cr6.eq) goto loc_821122F4;
  // li r30,0
  r30 = uint64_t(int64_t(0));
  // li r29,6
  r29 = uint64_t(int64_t(6));
  // li r6,1
  r6 = uint64_t(int64_t(1));
  // li r11,5
  r11 = uint64_t(int64_t(5));
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // stb r30,0(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).level_address(), uint8_t(r30));
  // stw r29,4(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).first_kind_address(), uint32_t(r29));
  // sth r30,8(r31)
  guest::StoreU16(schema::CareerPick(uint32_t(r31)).first_value_address(), uint16_t(r30));
  // stb r6,10(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).first_set_address(), uint8_t(r6));
  // stw r29,12(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).second_kind_address(), uint32_t(r29));
  // sth r30,16(r31)
  guest::StoreU16(schema::CareerPick(uint32_t(r31)).second_value_address(), uint16_t(r30));
  // stb r6,18(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).second_set_address(), uint8_t(r6));
  // stw r11,4(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).first_kind_address(), uint32_t(r11));
  // sth r30,8(r31)
  guest::StoreU16(schema::CareerPick(uint32_t(r31)).first_value_address(), uint16_t(r30));
  // b 0x82112828
  goto loc_82112828;
loc_821122F4:
  // lha r11,60(r29)
  r11 = uint64_t(int64_t(int16_t(guest::LoadU16(uint32_t(r29) + 60))));
  // lha r10,70(r29)
  r10 = uint64_t(int64_t(int16_t(guest::LoadU16(uint32_t(r29) + 70))));
  // mulli r9,r11,100
  r9 = uint64_t(int64_t(static_cast<int64_t>(r11 * static_cast<uint64_t>(100))));
  // rotlwi r11,r9,1
  r11 = __builtin_rotateleft32(uint32_t(r9), 1);
  // divw r9,r9,r10
  r9 = uint32_t((int32_t(r10) && !(int32_t(r9) == INT32_MIN && int32_t(r10) == -1)) ? int32_t(r9) / int32_t(r10) : 0);
  // addi r11,r11,-1
  r11 = uint64_t(int64_t(int64_t(r11) + -1));
  // twllei r10,0
  if (int32_t(r10) == 0 || uint32_t(r10) < 0u) lifted::Trap(0);
  // andc r11,r10,r11
  r11 = r10 & ~r11;
  // cmpwi cr6,r9,95
  cr6 = lifted::Compare<int32_t>(int32_t(r9), 95, so);
  // twlgei r11,-1
  if (int32_t(r11) == -1 || uint32_t(r11) > 4294967295u) lifted::Trap(0);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // lfs f31,8152(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r11) + 8152);
  f31 = double(temp.f32);
  // blt cr6,0x82112394
  if (cr6.lt) goto loc_82112394;
  // mr r3,r28
  r3 = r28;
  // bl 0x82110610
  // (left out: dead in C++)
  f1 = game::Results::MeanWord4(r1, r3);
  // fmr f12,f1
  lifted::ScalarFloatMode();
  f12 = f1;
  // bl 0x821105a8
  // (left out: dead in C++)
  f1 = game::Results::MeanWord0(r1, r3);
  // fadds f0,f1,f12
  lifted::ScalarFloatMode();
  f0 = double(float(f1 + f12));
  // fcmpu cr6,f0,f31
  cr6 = lifted::CompareFloat(f0, f31);
  // bge cr6,0x82112394
  if (!cr6.lt) goto loc_82112394;
  // li r4,80
  r4 = uint64_t(int64_t(80));
  // mr r3,r29
  r3 = r29;
  // bl 0x82110be8
  // (left out: dead in C++)
  r3 = game::Progress::TablesDoneAtLeast(r1, r13, r3, r4);
  // cmpwi r3,0
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  // beq 0x82112394
  if (cr0.eq) goto loc_82112394;
  // li r30,0
  r30 = uint64_t(int64_t(0));
  // li r6,1
  r6 = uint64_t(int64_t(1));
  // li r29,6
  r29 = uint64_t(int64_t(6));
  // li r11,5
  r11 = uint64_t(int64_t(5));
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // stb r30,0(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).level_address(), uint8_t(r30));
  // sth r30,8(r31)
  guest::StoreU16(schema::CareerPick(uint32_t(r31)).first_value_address(), uint16_t(r30));
  // stw r29,4(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).first_kind_address(), uint32_t(r29));
  // stb r6,10(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).first_set_address(), uint8_t(r6));
  // stw r29,12(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).second_kind_address(), uint32_t(r29));
  // sth r30,16(r31)
  guest::StoreU16(schema::CareerPick(uint32_t(r31)).second_value_address(), uint16_t(r30));
  // stb r6,18(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).second_set_address(), uint8_t(r6));
  // stw r11,4(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).first_kind_address(), uint32_t(r11));
  // sth r6,8(r31)
  guest::StoreU16(schema::CareerPick(uint32_t(r31)).first_value_address(), uint16_t(r6));
  // b 0x82112828
  goto loc_82112828;
loc_82112394:
  // lha r7,60(r29)
  r7 = uint64_t(int64_t(int16_t(guest::LoadU16(uint32_t(r29) + 60))));
  // cmpwi cr6,r7,400
  cr6 = lifted::Compare<int32_t>(int32_t(r7), 400, so);
  // blt cr6,0x82112414
  if (cr6.lt) goto loc_82112414;
  // mulli r10,r7,100
  r10 = uint64_t(int64_t(static_cast<int64_t>(r7 * static_cast<uint64_t>(100))));
  // lha r9,70(r29)
  r9 = uint64_t(int64_t(int16_t(guest::LoadU16(uint32_t(r29) + 70))));
  // rotlwi r11,r10,1
  r11 = __builtin_rotateleft32(uint32_t(r10), 1);
  // divw r10,r10,r9
  r10 = uint32_t((int32_t(r9) && !(int32_t(r10) == INT32_MIN && int32_t(r9) == -1)) ? int32_t(r10) / int32_t(r9) : 0);
  // addi r11,r11,-1
  r11 = uint64_t(int64_t(int64_t(r11) + -1));
  // twllei r9,0
  if (int32_t(r9) == 0 || uint32_t(r9) < 0u) lifted::Trap(0);
  // andc r11,r9,r11
  r11 = r9 & ~r11;
  // cmpwi cr6,r10,90
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 90, so);
  // twlgei r11,-1
  if (int32_t(r11) == -1 || uint32_t(r11) > 4294967295u) lifted::Trap(0);
  // blt cr6,0x82112414
  if (cr6.lt) goto loc_82112414;
  // lha r11,6018(r29)
  r11 = uint64_t(int64_t(int16_t(guest::LoadU16(uint32_t(r29) + 6018))));
  // cmpwi cr6,r11,45
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 45, so);
  // blt cr6,0x82112414
  if (cr6.lt) goto loc_82112414;
  // li r10,2
  r10 = uint64_t(int64_t(2));
loc_821123D8:
  // li r30,0
  r30 = uint64_t(int64_t(0));
loc_821123DC:
  // li r29,6
  r29 = uint64_t(int64_t(6));
  // stb r30,0(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).level_address(), uint8_t(r30));
  // li r6,1
  r6 = uint64_t(int64_t(1));
  // stw r29,4(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).first_kind_address(), uint32_t(r29));
  // sth r30,8(r31)
  guest::StoreU16(schema::CareerPick(uint32_t(r31)).first_value_address(), uint16_t(r30));
  // stb r6,10(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).first_set_address(), uint8_t(r6));
  // stw r29,12(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).second_kind_address(), uint32_t(r29));
  // sth r30,16(r31)
  guest::StoreU16(schema::CareerPick(uint32_t(r31)).second_value_address(), uint16_t(r30));
  // stb r6,18(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).second_set_address(), uint8_t(r6));
loc_82112400:
  // li r11,5
  r11 = uint64_t(int64_t(5));
  // sth r10,8(r31)
  guest::StoreU16(schema::CareerPick(uint32_t(r31)).first_value_address(), uint16_t(r10));
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // stw r11,4(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).first_kind_address(), uint32_t(r11));
  // b 0x82112828
  goto loc_82112828;
loc_82112414:
  // lha r8,70(r29)
  r8 = uint64_t(int64_t(int16_t(guest::LoadU16(uint32_t(r29) + 70))));
  // cmpwi cr6,r8,400
  cr6 = lifted::Compare<int32_t>(int32_t(r8), 400, so);
  // blt cr6,0x82112484
  if (cr6.lt) goto loc_82112484;
  // mulli r10,r7,100
  r10 = uint64_t(int64_t(static_cast<int64_t>(r7 * static_cast<uint64_t>(100))));
  // rotlwi r11,r10,1
  r11 = __builtin_rotateleft32(uint32_t(r10), 1);
  // divw r10,r10,r8
  r10 = uint32_t((int32_t(r8) && !(int32_t(r10) == INT32_MIN && int32_t(r8) == -1)) ? int32_t(r10) / int32_t(r8) : 0);
  // addi r11,r11,-1
  r11 = uint64_t(int64_t(int64_t(r11) + -1));
  // twllei r8,0
  if (int32_t(r8) == 0 || uint32_t(r8) < 0u) lifted::Trap(0);
  // andc r11,r8,r11
  r11 = r8 & ~r11;
  // cmpwi cr6,r10,88
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 88, so);
  // twlgei r11,-1
  if (int32_t(r11) == -1 || uint32_t(r11) > 4294967295u) lifted::Trap(0);
  // blt cr6,0x82112484
  if (cr6.lt) goto loc_82112484;
  // lha r11,66(r29)
  r11 = uint64_t(int64_t(int16_t(guest::LoadU16(uint32_t(r29) + 66))));
  // twllei r8,0
  if (int32_t(r8) == 0 || uint32_t(r8) < 0u) lifted::Trap(0);
  // mulli r10,r11,100
  r10 = uint64_t(int64_t(static_cast<int64_t>(r11 * static_cast<uint64_t>(100))));
  // rotlwi r11,r10,1
  r11 = __builtin_rotateleft32(uint32_t(r10), 1);
  // divw r10,r10,r8
  r10 = uint32_t((int32_t(r8) && !(int32_t(r10) == INT32_MIN && int32_t(r8) == -1)) ? int32_t(r10) / int32_t(r8) : 0);
  // addi r11,r11,-1
  r11 = uint64_t(int64_t(int64_t(r11) + -1));
  // cmpwi cr6,r10,15
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 15, so);
  // andc r11,r8,r11
  r11 = r8 & ~r11;
  // twlgei r11,-1
  if (int32_t(r11) == -1 || uint32_t(r11) > 4294967295u) lifted::Trap(0);
  // bgt cr6,0x82112484
  if (cr6.gt) goto loc_82112484;
  // mr r3,r27
  r3 = r27;
  // bl 0x82110928
  // (left out: dead in C++)
  f1 = game::DayLog::SumRaces(r1, r3);
  // fcmpu cr6,f1,f31
  lifted::ScalarFloatMode();
  cr6 = lifted::CompareFloat(f1, f31);
  // blt cr6,0x82112484
  if (cr6.lt) goto loc_82112484;
  // li r10,3
  r10 = uint64_t(int64_t(3));
  // b 0x821123d8
  goto loc_821123D8;
loc_82112484:
  // mulli r10,r7,100
  r10 = uint64_t(int64_t(static_cast<int64_t>(r7 * static_cast<uint64_t>(100))));
  // rotlwi r11,r10,1
  r11 = __builtin_rotateleft32(uint32_t(r10), 1);
  // divw r10,r10,r8
  r10 = uint32_t((int32_t(r8) && !(int32_t(r10) == INT32_MIN && int32_t(r8) == -1)) ? int32_t(r10) / int32_t(r8) : 0);
  // addi r11,r11,-1
  r11 = uint64_t(int64_t(int64_t(r11) + -1));
  // twllei r8,0
  if (int32_t(r8) == 0 || uint32_t(r8) < 0u) lifted::Trap(0);
  // andc r11,r8,r11
  r11 = r8 & ~r11;
  // cmpwi cr6,r10,90
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 90, so);
  // twlgei r11,-1
  if (int32_t(r11) == -1 || uint32_t(r11) > 4294967295u) lifted::Trap(0);
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // lfs f12,-32716(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32716);
  f12 = double(temp.f32);
  // blt cr6,0x82112500
  if (cr6.lt) goto loc_82112500;
  // lfs f0,5936(r29)
  temp.u32 = guest::LoadU32(uint32_t(r29) + 5936);
  f0 = double(temp.f32);
  // fcmpu cr6,f0,f12
  cr6 = lifted::CompareFloat(f0, f12);
  // blt cr6,0x82112500
  if (cr6.lt) goto loc_82112500;
  // li r4,6
  r4 = uint64_t(int64_t(6));
  // mr r3,r28
  r3 = r28;
  // bl 0x82110750
  // (left out: dead in C++)
  r3 = game::Results::AllWord40Are(r3, r4);
  // cmpwi r3,0
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  // bne 0x821124f8
  if (!cr0.eq) goto loc_821124F8;
  // li r4,19
  r4 = uint64_t(int64_t(19));
  // mr r3,r28
  r3 = r28;
  // bl 0x82110750
  // (left out: dead in C++)
  r3 = game::Results::AllWord40Are(r3, r4);
  // cmpwi r3,0
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  // bne 0x821124f8
  if (!cr0.eq) goto loc_821124F8;
  // li r4,16
  r4 = uint64_t(int64_t(16));
  // mr r3,r28
  r3 = r28;
  // bl 0x82110750
  // (left out: dead in C++)
  r3 = game::Results::AllWord40Are(r3, r4);
  // cmpwi r3,0
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  // beq 0x82112500
  if (cr0.eq) goto loc_82112500;
loc_821124F8:
  // li r10,4
  r10 = uint64_t(int64_t(4));
  // b 0x821123d8
  goto loc_821123D8;
loc_82112500:
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // lfs f13,5992(r29)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r29) + 5992);
  f13 = double(temp.f32);
  // li r30,0
  r30 = uint64_t(int64_t(0));
  // lfs f0,3396(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 3396);
  f0 = double(temp.f32);
  // fcmpu cr6,f13,f0
  cr6 = lifted::CompareFloat(f13, f0);
  // ble cr6,0x82112550
  if (!cr6.gt) goto loc_82112550;
  // li r29,6
  r29 = uint64_t(int64_t(6));
  // stb r30,0(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).level_address(), uint8_t(r30));
  // li r6,1
  r6 = uint64_t(int64_t(1));
  // sth r30,8(r31)
  guest::StoreU16(schema::CareerPick(uint32_t(r31)).first_value_address(), uint16_t(r30));
  // li r11,5
  r11 = uint64_t(int64_t(5));
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // stw r29,4(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).first_kind_address(), uint32_t(r29));
  // stb r6,10(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).first_set_address(), uint8_t(r6));
  // stw r29,12(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).second_kind_address(), uint32_t(r29));
  // sth r30,16(r31)
  guest::StoreU16(schema::CareerPick(uint32_t(r31)).second_value_address(), uint16_t(r30));
  // stb r6,18(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).second_set_address(), uint8_t(r6));
  // stw r11,4(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).first_kind_address(), uint32_t(r11));
  // sth r11,8(r31)
  guest::StoreU16(schema::CareerPick(uint32_t(r31)).first_value_address(), uint16_t(r11));
  // b 0x82112828
  goto loc_82112828;
loc_82112550:
  // lwz r11,0(r28)
  r11 = guest::LoadU32(schema::CareerSave(uint32_t(r28) - 4996).stats_address() + 4948);
  // mr r9,r30
  r9 = r30;
  // cmpwi r11,0
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // ble 0x821125b8
  if (!cr0.gt) goto loc_821125B8;
  // addi r10,r28,48
  r10 = uint64_t(int64_t(int64_t(r28) + 48));
loc_82112564:
  // lwz r8,0(r10)
  r8 = guest::LoadU32(schema::CareerSave(uint32_t(r10) - 5044).stats_address() + 4996);
  // addic. r11,r11,-1
  ca = uint32_t(r11) > 0;
  r11 = uint64_t(int64_t(int64_t(r11) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // addi r10,r10,48
  r10 = uint64_t(int64_t(int64_t(r10) + 48));
  // add r9,r8,r9
  r9 = r8 + r9;
  // bne 0x82112564
  if (!cr0.eq) goto loc_82112564;
  // cmpwi cr6,r9,8
  cr6 = lifted::Compare<int32_t>(int32_t(r9), 8, so);
  // blt cr6,0x821125b8
  if (cr6.lt) goto loc_821125B8;
  // li r29,6
  r29 = uint64_t(int64_t(6));
  // stb r30,0(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).level_address(), uint8_t(r30));
  // li r6,1
  r6 = uint64_t(int64_t(1));
  // sth r30,8(r31)
  guest::StoreU16(schema::CareerPick(uint32_t(r31)).first_value_address(), uint16_t(r30));
  // li r11,5
  r11 = uint64_t(int64_t(5));
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // stw r29,4(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).first_kind_address(), uint32_t(r29));
  // stb r6,10(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).first_set_address(), uint8_t(r6));
  // stw r29,12(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).second_kind_address(), uint32_t(r29));
  // sth r30,16(r31)
  guest::StoreU16(schema::CareerPick(uint32_t(r31)).second_value_address(), uint16_t(r30));
  // stb r6,18(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).second_set_address(), uint8_t(r6));
  // stw r11,4(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).first_kind_address(), uint32_t(r11));
  // sth r29,8(r31)
  guest::StoreU16(schema::CareerPick(uint32_t(r31)).first_value_address(), uint16_t(r29));
  // b 0x82112828
  goto loc_82112828;
loc_821125B8:
  // lfs f0,8(r27)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(schema::CareerSave(uint32_t(r27) - 5720).stats_address() + 5680);
  f0 = double(temp.f32);
  // fcmpu cr6,f0,f31
  cr6 = lifted::CompareFloat(f0, f31);
  // ble cr6,0x82112608
  if (!cr6.gt) goto loc_82112608;
  // lwz r11,4(r27)
  r11 = guest::LoadU32(schema::CareerSave(uint32_t(r27) - 5720).stats_address() + 5676);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x82112608
  if (!cr6.eq) goto loc_82112608;
  // lfs f0,20(r27)
  temp.u32 = guest::LoadU32(schema::CareerSave(uint32_t(r27) - 5720).stats_address() + 5692);
  f0 = double(temp.f32);
  // fcmpu cr6,f0,f31
  cr6 = lifted::CompareFloat(f0, f31);
  // ble cr6,0x82112608
  if (!cr6.gt) goto loc_82112608;
  // lwz r11,16(r27)
  r11 = guest::LoadU32(schema::CareerSave(uint32_t(r27) - 5720).stats_address() + 5688);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x82112608
  if (!cr6.eq) goto loc_82112608;
  // lfs f0,32(r27)
  temp.u32 = guest::LoadU32(schema::CareerSave(uint32_t(r27) - 5720).stats_address() + 5704);
  f0 = double(temp.f32);
  // fcmpu cr6,f0,f31
  cr6 = lifted::CompareFloat(f0, f31);
  // ble cr6,0x82112608
  if (!cr6.gt) goto loc_82112608;
  // lwz r11,28(r27)
  r11 = guest::LoadU32(schema::CareerSave(uint32_t(r27) - 5720).stats_address() + 5700);
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // bne cr6,0x82112608
  if (!cr6.eq) goto loc_82112608;
  // li r10,7
  r10 = uint64_t(int64_t(7));
  // b 0x821123dc
  goto loc_821123DC;
loc_82112608:
  // mr r3,r27
  r3 = r27;
  // bl 0x82110970
  // (left out: dead in C++)
  f1 = game::DayLog::SumWord8(r1, r3);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // lfs f0,10704(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r11) + 10704);
  f0 = double(temp.f32);
  // fcmpu cr6,f1,f0
  cr6 = lifted::CompareFloat(f1, f0);
  // blt cr6,0x82112648
  if (cr6.lt) goto loc_82112648;
  // lfs f0,5936(r29)
  temp.u32 = guest::LoadU32(uint32_t(r29) + 5936);
  f0 = double(temp.f32);
  // fcmpu cr6,f0,f12
  cr6 = lifted::CompareFloat(f0, f12);
  // blt cr6,0x82112648
  if (cr6.lt) goto loc_82112648;
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // lfs f13,5928(r29)
  temp.u32 = guest::LoadU32(uint32_t(r29) + 5928);
  f13 = double(temp.f32);
  // lfs f0,8112(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 8112);
  f0 = double(temp.f32);
  // fcmpu cr6,f13,f0
  cr6 = lifted::CompareFloat(f13, f0);
  // blt cr6,0x82112648
  if (cr6.lt) goto loc_82112648;
  // li r10,8
  r10 = uint64_t(int64_t(8));
  // b 0x821123dc
  goto loc_821123DC;
loc_82112648:
  // mr r3,r29
  r3 = r29;
  // bl 0x82110b40
  // (left out: dead in C++)
  r3 = game::Items::AllWonKind5Or4(r1, r13, r3);
  // cmpwi r3,0
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  // beq 0x82112660
  if (cr0.eq) goto loc_82112660;
  // li r10,9
  r10 = uint64_t(int64_t(9));
  // b 0x821123dc
  goto loc_821123DC;
loc_82112660:
  // mr r3,r28
  r3 = r28;
  // bl 0x82110678
  // (left out: dead in C++)
  f1 = game::Results::MeanFloat8(r1, r3);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // lfs f0,11320(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r11) + 11320);
  f0 = double(temp.f32);
  // fcmpu cr6,f1,f0
  cr6 = lifted::CompareFloat(f1, f0);
  // bgt cr6,0x821126a8
  if (cr6.gt) goto loc_821126A8;
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // lfs f13,5936(r29)
  temp.u32 = guest::LoadU32(uint32_t(r29) + 5936);
  f13 = double(temp.f32);
  // lfs f0,-32100(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32100);
  f0 = double(temp.f32);
  // fcmpu cr6,f13,f0
  cr6 = lifted::CompareFloat(f13, f0);
  // blt cr6,0x821126a8
  if (cr6.lt) goto loc_821126A8;
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // lfs f13,5928(r29)
  temp.u32 = guest::LoadU32(uint32_t(r29) + 5928);
  f13 = double(temp.f32);
  // lfs f0,-32104(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32104);
  f0 = double(temp.f32);
  // fcmpu cr6,f13,f0
  cr6 = lifted::CompareFloat(f13, f0);
  // blt cr6,0x821126a8
  if (cr6.lt) goto loc_821126A8;
  // li r10,10
  r10 = uint64_t(int64_t(10));
  // b 0x821123dc
  goto loc_821123DC;
loc_821126A8:
  // mr r3,r28
  r3 = r28;
  // bl 0x821106d0
  // (left out: dead in C++)
  f1 = game::Results::WonPercent(r1, r3);
  // fcmpu cr6,f1,f31
  lifted::ScalarFloatMode();
  cr6 = lifted::CompareFloat(f1, f31);
  // bge cr6,0x821126c0
  if (!cr6.lt) goto loc_821126C0;
  // li r10,11
  r10 = uint64_t(int64_t(11));
  // b 0x821123dc
  goto loc_821123DC;
loc_821126C0:
  // lha r11,6020(r29)
  r11 = uint64_t(int64_t(int16_t(guest::LoadU16(uint32_t(r29) + 6020))));
  // cmpwi cr6,r11,10
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 10, so);
  // blt cr6,0x821126d4
  if (cr6.lt) goto loc_821126D4;
  // li r10,12
  r10 = uint64_t(int64_t(12));
  // b 0x821123dc
  goto loc_821123DC;
loc_821126D4:
  // mr r3,r27
  r3 = r27;
  // bl 0x82110928
  // (left out: dead in C++)
  f1 = game::DayLog::SumRaces(r1, r3);
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // lfs f0,2608(r11)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r11) + 2608);
  f0 = double(temp.f32);
  // fcmpu cr6,f1,f0
  cr6 = lifted::CompareFloat(f1, f0);
  // bgt cr6,0x82112714
  if (cr6.gt) goto loc_82112714;
  // lis r11,-32255
  r11 = uint64_t(int64_t(-2113863680));
  // lfs f13,6040(r29)
  temp.u32 = guest::LoadU32(uint32_t(r29) + 6040);
  f13 = double(temp.f32);
  // lfs f0,-32172(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + -32172);
  f0 = double(temp.f32);
  // fcmpu cr6,f13,f0
  cr6 = lifted::CompareFloat(f13, f0);
  // blt cr6,0x82112714
  if (cr6.lt) goto loc_82112714;
  // lha r11,6076(r29)
  r11 = uint64_t(int64_t(int16_t(guest::LoadU16(uint32_t(r29) + 6076))));
  // cmpwi cr6,r11,20
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 20, so);
  // ble cr6,0x82112714
  if (!cr6.gt) goto loc_82112714;
  // li r10,13
  r10 = uint64_t(int64_t(13));
  // b 0x821123dc
  goto loc_821123DC;
loc_82112714:
  // lwz r11,0(r28)
  r11 = guest::LoadU32(schema::CareerSave(uint32_t(r28) - 4996).stats_address() + 4948);
  // mr r9,r30
  r9 = r30;
  // cmpwi r11,0
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // ble 0x8211274c
  if (!cr0.gt) goto loc_8211274C;
  // addi r10,r28,36
  r10 = uint64_t(int64_t(int64_t(r28) + 36));
loc_82112728:
  // lwz r8,0(r10)
  r8 = guest::LoadU32(schema::CareerSave(uint32_t(r10) - 5032).stats_address() + 4984);
  // cmpwi cr6,r8,0
  cr6 = lifted::Compare<int32_t>(int32_t(r8), 0, so);
  // beq cr6,0x82112738
  if (cr6.eq) goto loc_82112738;
  // addi r9,r9,1
  r9 = uint64_t(int64_t(int64_t(r9) + 1));
loc_82112738:
  // addic. r11,r11,-1
  ca = uint32_t(r11) > 0;
  r11 = uint64_t(int64_t(int64_t(r11) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // addi r10,r10,48
  r10 = uint64_t(int64_t(int64_t(r10) + 48));
  // bne 0x82112728
  if (!cr0.eq) goto loc_82112728;
  // cmpwi cr6,r9,0
  cr6 = lifted::Compare<int32_t>(int32_t(r9), 0, so);
  // bne cr6,0x821127d0
  if (!cr6.eq) goto loc_821127D0;
loc_8211274C:
  // mr r3,r29
  r3 = r29;
  // stb r30,80(r1)
  guest::StoreU8(uint32_t(r1) + 80, uint8_t(r30));
  // li r6,1
  r6 = uint64_t(int64_t(1));
  // sth r30,96(r1)
  guest::StoreU16(uint32_t(r1) + 96, uint16_t(r30));
  // li r29,6
  r29 = uint64_t(int64_t(6));
  // sth r30,88(r1)
  guest::StoreU16(uint32_t(r1) + 88, uint16_t(r30));
  // mr r5,r26
  r5 = r26;
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stb r6,90(r1)
  guest::StoreU8(uint32_t(r1) + 90, uint8_t(r6));
  // stw r29,92(r1)
  guest::StoreU32(uint32_t(r1) + 92, uint32_t(r29));
  // stb r6,98(r1)
  guest::StoreU8(uint32_t(r1) + 98, uint8_t(r6));
  // stw r6,84(r1)
  guest::StoreU32(uint32_t(r1) + 84, uint32_t(r6));
  // bl 0x82111140
  // (left out: dead in C++)
  { const lifted::Result o = f82111140(r1, r3, r4, r5); r3 = o.r3; f1 = o.f1; }
  // cmpwi r3,0
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  // beq 0x82112824
  if (cr0.eq) goto loc_82112824;
  // stb r30,0(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).level_address(), uint8_t(r30));
  // addi r10,r1,80
  r10 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r29,4(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).first_kind_address(), uint32_t(r29));
  // mr r9,r31
  r9 = r31;
  // sth r30,8(r31)
  guest::StoreU16(schema::CareerPick(uint32_t(r31)).first_value_address(), uint16_t(r30));
  // li r11,5
  r11 = uint64_t(int64_t(5));
  // stb r6,10(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).first_set_address(), uint8_t(r6));
  // stw r29,12(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).second_kind_address(), uint32_t(r29));
  // sth r30,16(r31)
  guest::StoreU16(schema::CareerPick(uint32_t(r31)).second_value_address(), uint16_t(r30));
  // stb r6,18(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).second_set_address(), uint8_t(r6));
  // mtctr r11
  ctr = r11;
loc_821127B4:
  // lwz r11,0(r10)
  r11 = guest::LoadU32(uint32_t(r10) + 0);
  // addi r10,r10,4
  r10 = uint64_t(int64_t(int64_t(r10) + 4));
  // stw r11,0(r9)
  guest::StoreU32(schema::CareerPick(uint32_t(r9)).head_address(), uint32_t(r11));
  // addi r9,r9,4
  r9 = uint64_t(int64_t(int64_t(r9) + 4));
  // bdnz 0x821127b4
  --ctr;
  if (uint32_t(ctr) != 0) goto loc_821127B4;
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // b 0x82112828
  goto loc_82112828;
loc_821127D0:
  // li r4,10
  r4 = uint64_t(int64_t(10));
  // mr r3,r28
  r3 = r28;
  // bl 0x82110798
  // (left out: dead in C++)
  r3 = game::Results::AnyRepeated(r1, r3, r4);
  // cmpwi r3,0
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  // beq 0x821127ec
  if (cr0.eq) goto loc_821127EC;
  // li r10,14
  r10 = uint64_t(int64_t(14));
  // b 0x82112400
  goto loc_82112400;
loc_821127EC:
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // lfs f13,5976(r29)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r29) + 5976);
  f13 = double(temp.f32);
  // lfs f0,9596(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 9596);
  f0 = double(temp.f32);
  // fcmpu cr6,f13,f0
  cr6 = lifted::CompareFloat(f13, f0);
  // blt cr6,0x82112808
  if (cr6.lt) goto loc_82112808;
  // li r10,15
  r10 = uint64_t(int64_t(15));
  // b 0x82112400
  goto loc_82112400;
loc_82112808:
  // lis r11,-32256
  r11 = uint64_t(int64_t(-2113929216));
  // lfs f13,5984(r29)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(uint32_t(r29) + 5984);
  f13 = double(temp.f32);
  // lfs f0,9576(r11)
  temp.u32 = guest::LoadU32(uint32_t(r11) + 9576);
  f0 = double(temp.f32);
  // fcmpu cr6,f13,f0
  cr6 = lifted::CompareFloat(f13, f0);
  // blt cr6,0x82112824
  if (cr6.lt) goto loc_82112824;
  // li r10,16
  r10 = uint64_t(int64_t(16));
  // b 0x82112400
  goto loc_82112400;
loc_82112824:
  // li r3,0
  r3 = uint64_t(int64_t(0));
loc_82112828:
  // addi r1,r1,176
  r1 = uint64_t(int64_t(int64_t(r1) + 176));
  // lfd f31,-64(r1)
  lifted::ScalarFloatMode();
  f31 = std::bit_cast<double>(uint64_t(guest::LoadU64(uint32_t(r1) + -64)));
  // b 0x825a6ed0
  // (left out: dead in C++)
  return {r3, f1};
}

// sub_82115550: lifted from generated/ by lift.py.
uint64_t f82115550(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4) {
  ITC_NATIVE_RUNNING("sub_82115550 (lifted)");
  uint64_t r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t ca = 0, so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e80
  // (left out: dead in C++)
  // (left out: dead in C++)
  // ld r12,-4096(r1)
  r12 = guest::LoadU64(uint32_t(r1) + -4096);
  // stwu r1,-7088(r1)
  ea = -7088 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // mr r31,r3
  r31 = r3;
  // mr r28,r4
  r28 = r4;
  // lhz r11,6328(r31)
  r11 = guest::LoadU16(schema::CareerSave(uint32_t(r31)).garage_count_address());
  // cmplwi cr6,r11,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 0, so);
  // beq cr6,0x82115640
  if (cr6.eq) goto loc_82115640;
  // addi r3,r1,3120
  r3 = uint64_t(int64_t(int64_t(r1) + 3120));
  // bl 0x820cd5d8
  // (left out: dead in C++)
  { const lifted::Result o = game::Car::Init(LIFTED_ARGS(0x8211557C, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r11,r31,6120
  r11 = uint64_t(int64_t(int64_t(r31) + 6120));
  // lis r10,1
  r10 = uint64_t(int64_t(65536));
  // ori r10,r10,39200
  r10 = r10 | 39200;
  // lwzx r10,r31,r10
  r10 = guest::LoadU32(uint32_t(r31) + uint32_t(r10));
  // cmplwi r10,0
  cr0 = lifted::Compare<uint32_t>(uint32_t(r10), 0, so);
  // lha r9,204(r11)
  r9 = uint64_t(int64_t(int16_t(guest::LoadU16(schema::CareerSave(uint32_t(r11) - 6120).garage_head_address()))));
  // b 0x821155a0
  goto loc_821155A0;
loc_82115598:
  // lha r9,0(r9)
  r9 = uint64_t(int64_t(int16_t(guest::LoadU16(uint32_t(r9) + 0))));
  // addic. r10,r10,-1
  ca = uint32_t(r10) > 0;
  r10 = uint64_t(int64_t(int64_t(r10) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r10), 0, so);
loc_821155A0:
  // rlwinm r9,r9,2,0,29
  r9 = __builtin_rotateleft64(uint32_t(r9) | (r9 << 32), 2) & 0xFFFFFFFC;
  // add r9,r9,r11
  r9 = r9 + r11;
  // bne 0x82115598
  if (!cr0.eq) goto loc_82115598;
  // lha r10,2(r9)
  r10 = uint64_t(int64_t(int16_t(guest::LoadU16(uint32_t(r9) + 2))));
  // addi r3,r1,3120
  r3 = uint64_t(int64_t(int64_t(r1) + 3120));
  // li r5,1884
  r5 = uint64_t(int64_t(1884));
  // mulli r10,r10,1968
  r10 = uint64_t(int64_t(static_cast<int64_t>(r10 * static_cast<uint64_t>(1968))));
  // add r11,r10,r11
  r11 = r10 + r11;
  // addi r4,r11,212
  r4 = uint64_t(int64_t(int64_t(r11) + 212));
  // bl 0x825a7410
  // (left out: dead in C++)
  { const lifted::Result o = game::memcpy_825A7410(LIFTED_ARGS(0x821155C8, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // addi r3,r1,3408
  r3 = uint64_t(int64_t(int64_t(r1) + 3408));
  // bl 0x820cc778
  // (left out: dead in C++)
  r3 = f820CC778(r1, r3, r4);
  // cmpwi cr6,r3,1
  cr6 = lifted::Compare<int32_t>(int32_t(r3), 1, so);
  // bne cr6,0x82115640
  if (!cr6.eq) goto loc_82115640;
  // li r26,0
  r26 = uint64_t(int64_t(0));
  // mr r30,r26
  r30 = r26;
loc_821155E4:
  // mr r31,r26
  r31 = r26;
loc_821155E8:
  // mr r5,r31
  r5 = r31;
  // mr r4,r30
  r4 = r30;
  // addi r3,r1,3408
  r3 = uint64_t(int64_t(int64_t(r1) + 3408));
  // bl 0x820cc6a0
  // (left out: dead in C++)
  r3 = f820CC6A0(r3, r4, r5);
  // mr r4,r3
  r4 = r3;
  // addi r3,r1,80
  r3 = uint64_t(int64_t(int64_t(r1) + 80));
  // li r5,32
  r5 = uint64_t(int64_t(32));
  // bl 0x825a7410
  // (left out: dead in C++)
  { const lifted::Result o = game::memcpy_825A7410(LIFTED_ARGS(0x82115608, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r3,r1,80
  r3 = uint64_t(int64_t(int64_t(r1) + 80));
  // bl 0x820cc480
  // (left out: dead in C++)
  r3 = f820CC480(r3);
  // cmpwi r3,0
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  // bne 0x82115628
  if (!cr0.eq) goto loc_82115628;
  // addi r31,r31,1
  r31 = uint64_t(int64_t(int64_t(r31) + 1));
  // cmpwi cr6,r31,5
  cr6 = lifted::Compare<int32_t>(int32_t(r31), 5, so);
  // blt cr6,0x821155e8
  if (cr6.lt) goto loc_821155E8;
  // b 0x82115634
  goto loc_82115634;
loc_82115628:
  // lwz r10,104(r1)
  r10 = guest::LoadU32(uint32_t(r1) + 104);
  // cmpwi cr6,r10,-1
  cr6 = lifted::Compare<int32_t>(int32_t(r10), -1, so);
  // bne cr6,0x8211564c
  if (!cr6.eq) goto loc_8211564C;
loc_82115634:
  // addi r30,r30,1
  r30 = uint64_t(int64_t(int64_t(r30) + 1));
  // cmpwi cr6,r30,8
  cr6 = lifted::Compare<int32_t>(int32_t(r30), 8, so);
  // blt cr6,0x821155e4
  if (cr6.lt) goto loc_821155E4;
loc_82115640:
  // li r3,0
  r3 = uint64_t(int64_t(0));
loc_82115644:
  // addi r1,r1,7088
  r1 = uint64_t(int64_t(int64_t(r1) + 7088));
  // b 0x825a6ed0
  // (left out: dead in C++)
  return r3;
loc_8211564C:
  // lis r30,-32148
  r30 = uint64_t(int64_t(-2106851328));
  // addi r29,r10,-61
  r29 = uint64_t(int64_t(int64_t(r10) + -61));
  // mr r27,r26
  r27 = r26;
  // mr r31,r26
  r31 = r26;
  // lwz r11,23712(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 23712);
  // lwz r11,8(r11)
  r11 = schema::DataTables(uint32_t(r11)).item_count_bits();
  // cmpwi r11,0
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // ble 0x821156bc
  if (!cr0.gt) goto loc_821156BC;
loc_8211566C:
  // mr r3,r31
  r3 = r31;
  // bl 0x82117178
  // (left out: dead in C++)
  { const lifted::Result o = game::DataTables::Item(LIFTED_ARGS(0x82115674, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r3
  r4 = r3;
  // addi r3,r1,112
  r3 = uint64_t(int64_t(int64_t(r1) + 112));
  // li r5,3008
  r5 = uint64_t(int64_t(3008));
  // bl 0x825a7410
  // (left out: dead in C++)
  { const lifted::Result o = game::memcpy_825A7410(LIFTED_ARGS(0x82115684, r31)); r3 = o.r3; f1 = o.f1; }
  // lbz r11,147(r1)
  r11 = guest::LoadU8(uint32_t(r1) + 147);
  // cmplwi cr6,r11,2
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 2, so);
  // bne cr6,0x821156a0
  if (!cr6.eq) goto loc_821156A0;
  // lbz r11,146(r1)
  r11 = guest::LoadU8(uint32_t(r1) + 146);
  // extsb r11,r11
  r11 = uint64_t(int64_t(int8_t(r11)));
  // cmpw cr6,r11,r29
  cr6 = lifted::Compare<int32_t>(int32_t(r11), int32_t(r29), so);
  // beq cr6,0x821156b8
  if (cr6.eq) goto loc_821156B8;
loc_821156A0:
  // lwz r11,23712(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 23712);
  // addi r31,r31,1
  r31 = uint64_t(int64_t(int64_t(r31) + 1));
  // lwz r11,8(r11)
  r11 = schema::DataTables(uint32_t(r11)).item_count_bits();
  // cmpw cr6,r31,r11
  cr6 = lifted::Compare<int32_t>(int32_t(r31), int32_t(r11), so);
  // blt cr6,0x8211566c
  if (cr6.lt) goto loc_8211566C;
  // b 0x821156bc
  goto loc_821156BC;
loc_821156B8:
  // lwz r27,3060(r1)
  r27 = guest::LoadU32(uint32_t(r1) + 3060);
loc_821156BC:
  // lwz r11,3132(r1)
  r11 = guest::LoadU32(uint32_t(r1) + 3132);
  // cmpw cr6,r27,r11
  cr6 = lifted::Compare<int32_t>(int32_t(r27), int32_t(r11), so);
  // bne cr6,0x82115640
  if (!cr6.eq) goto loc_82115640;
  // li r10,6
  r10 = uint64_t(int64_t(6));
  // stb r26,0(r28)
  guest::StoreU8(schema::CareerPick(uint32_t(r28)).level_address(), uint8_t(r26));
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // sth r26,8(r28)
  guest::StoreU16(schema::CareerPick(uint32_t(r28)).first_value_address(), uint16_t(r26));
  // addi r9,r29,17
  r9 = uint64_t(int64_t(int64_t(r29) + 17));
  // li r8,5
  r8 = uint64_t(int64_t(5));
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // stw r10,4(r28)
  guest::StoreU32(schema::CareerPick(uint32_t(r28)).first_kind_address(), uint32_t(r10));
  // stb r11,10(r28)
  guest::StoreU8(schema::CareerPick(uint32_t(r28)).first_set_address(), uint8_t(r11));
  // stw r10,12(r28)
  guest::StoreU32(schema::CareerPick(uint32_t(r28)).second_kind_address(), uint32_t(r10));
  // sth r26,16(r28)
  guest::StoreU16(schema::CareerPick(uint32_t(r28)).second_value_address(), uint16_t(r26));
  // stb r11,18(r28)
  guest::StoreU8(schema::CareerPick(uint32_t(r28)).second_set_address(), uint8_t(r11));
  // stw r8,4(r28)
  guest::StoreU32(schema::CareerPick(uint32_t(r28)).first_kind_address(), uint32_t(r8));
  // sth r9,8(r28)
  guest::StoreU16(schema::CareerPick(uint32_t(r28)).first_value_address(), uint16_t(r9));
  // b 0x82115644
  goto loc_82115644;
}

// sub_82115708: lifted from generated/ by lift.py.
uint64_t f82115708(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5) {
  ITC_NATIVE_RUNNING("sub_82115708 (lifted)");
  uint64_t r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r24 = 0, r25 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0, ctr = 0;
  double f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t ca = 0, so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e78
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-4096(r1)
  ea = -4096 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // mr r31,r4
  r31 = r4;
  // li r30,0
  r30 = uint64_t(int64_t(0));
  // li r28,6
  r28 = uint64_t(int64_t(6));
  // li r29,1
  r29 = uint64_t(int64_t(1));
  // mr r25,r3
  r25 = r3;
  // mr r24,r5
  r24 = r5;
  // stb r30,0(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).level_address(), uint8_t(r30));
  // stw r28,4(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).first_kind_address(), uint32_t(r28));
  // sth r30,8(r31)
  guest::StoreU16(schema::CareerPick(uint32_t(r31)).first_value_address(), uint16_t(r30));
  // stb r29,10(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).first_set_address(), uint8_t(r29));
  // stw r28,12(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).second_kind_address(), uint32_t(r28));
  // sth r30,16(r31)
  guest::StoreU16(schema::CareerPick(uint32_t(r31)).second_value_address(), uint16_t(r30));
  // stb r29,18(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).second_set_address(), uint8_t(r29));
  // lhz r11,6328(r25)
  r11 = guest::LoadU16(schema::CareerSave(uint32_t(r25)).garage_count_address());
  // cmplwi cr6,r11,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 0, so);
  // beq cr6,0x8211581c
  if (cr6.eq) goto loc_8211581C;
  // addi r3,r1,112
  r3 = uint64_t(int64_t(int64_t(r1) + 112));
  // bl 0x820cd5d8
  // (left out: dead in C++)
  { const lifted::Result o = game::Car::Init(LIFTED_ARGS(0x8211575C, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r11,r25,6120
  r11 = uint64_t(int64_t(int64_t(r25) + 6120));
  // lis r10,1
  r10 = uint64_t(int64_t(65536));
  // ori r10,r10,39200
  r10 = r10 | 39200;
  // lwzx r10,r25,r10
  r10 = guest::LoadU32(uint32_t(r25) + uint32_t(r10));
  // cmplwi r10,0
  cr0 = lifted::Compare<uint32_t>(uint32_t(r10), 0, so);
  // lha r9,204(r11)
  r9 = uint64_t(int64_t(int16_t(guest::LoadU16(schema::CareerSave(uint32_t(r11) - 6120).garage_head_address()))));
  // b 0x82115780
  goto loc_82115780;
loc_82115778:
  // lha r9,0(r9)
  r9 = uint64_t(int64_t(int16_t(guest::LoadU16(uint32_t(r9) + 0))));
  // addic. r10,r10,-1
  ca = uint32_t(r10) > 0;
  r10 = uint64_t(int64_t(int64_t(r10) + -1));
  cr0 = lifted::Compare<int32_t>(int32_t(r10), 0, so);
loc_82115780:
  // rlwinm r9,r9,2,0,29
  r9 = __builtin_rotateleft64(uint32_t(r9) | (r9 << 32), 2) & 0xFFFFFFFC;
  // add r9,r9,r11
  r9 = r9 + r11;
  // bne 0x82115778
  if (!cr0.eq) goto loc_82115778;
  // lha r10,2(r9)
  r10 = uint64_t(int64_t(int16_t(guest::LoadU16(uint32_t(r9) + 2))));
  // addi r3,r1,112
  r3 = uint64_t(int64_t(int64_t(r1) + 112));
  // li r5,1884
  r5 = uint64_t(int64_t(1884));
  // mulli r10,r10,1968
  r10 = uint64_t(int64_t(static_cast<int64_t>(r10 * static_cast<uint64_t>(1968))));
  // add r11,r10,r11
  r11 = r10 + r11;
  // addi r4,r11,212
  r4 = uint64_t(int64_t(int64_t(r11) + 212));
  // bl 0x825a7410
  // (left out: dead in C++)
  { const lifted::Result o = game::memcpy_825A7410(LIFTED_ARGS(0x821157A8, r31)); r3 = o.r3; f1 = o.f1; }
  // li r4,-1
  r4 = uint64_t(int64_t(-1));
  // addi r3,r1,400
  r3 = uint64_t(int64_t(int64_t(r1) + 400));
  // bl 0x820cc778
  // (left out: dead in C++)
  r3 = f820CC778(r1, r3, r4);
  // cmpwi cr6,r3,1
  cr6 = lifted::Compare<int32_t>(int32_t(r3), 1, so);
  // bne cr6,0x8211581c
  if (!cr6.eq) goto loc_8211581C;
  // mr r26,r30
  r26 = r30;
loc_821157C0:
  // mr r27,r30
  r27 = r30;
loc_821157C4:
  // mr r5,r27
  r5 = r27;
  // mr r4,r26
  r4 = r26;
  // addi r3,r1,400
  r3 = uint64_t(int64_t(int64_t(r1) + 400));
  // bl 0x820cc6a0
  // (left out: dead in C++)
  r3 = f820CC6A0(r3, r4, r5);
  // mr r4,r3
  r4 = r3;
  // addi r3,r1,80
  r3 = uint64_t(int64_t(int64_t(r1) + 80));
  // li r5,32
  r5 = uint64_t(int64_t(32));
  // bl 0x825a7410
  // (left out: dead in C++)
  { const lifted::Result o = game::memcpy_825A7410(LIFTED_ARGS(0x821157E4, r31)); r3 = o.r3; f1 = o.f1; }
  // addi r3,r1,80
  r3 = uint64_t(int64_t(int64_t(r1) + 80));
  // bl 0x820cc480
  // (left out: dead in C++)
  r3 = f820CC480(r3);
  // cmpwi r3,0
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  // bne 0x82115804
  if (!cr0.eq) goto loc_82115804;
  // addi r27,r27,1
  r27 = uint64_t(int64_t(int64_t(r27) + 1));
  // cmpwi cr6,r27,5
  cr6 = lifted::Compare<int32_t>(int32_t(r27), 5, so);
  // blt cr6,0x821157c4
  if (cr6.lt) goto loc_821157C4;
  // b 0x82115810
  goto loc_82115810;
loc_82115804:
  // lwz r11,104(r1)
  r11 = guest::LoadU32(uint32_t(r1) + 104);
  // cmpwi cr6,r11,-1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), -1, so);
  // bne cr6,0x82115828
  if (!cr6.eq) goto loc_82115828;
loc_82115810:
  // addi r26,r26,1
  r26 = uint64_t(int64_t(int64_t(r26) + 1));
  // cmpwi cr6,r26,8
  cr6 = lifted::Compare<int32_t>(int32_t(r26), 8, so);
  // blt cr6,0x821157c0
  if (cr6.lt) goto loc_821157C0;
loc_8211581C:
  // li r3,0
  r3 = uint64_t(int64_t(0));
loc_82115820:
  // addi r1,r1,4096
  r1 = uint64_t(int64_t(int64_t(r1) + 4096));
  // b 0x825a6ec8
  // (left out: dead in C++)
  return r3;
loc_82115828:
  // cmpwi cr6,r11,131
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 131, so);
  // bne cr6,0x82115844
  if (!cr6.eq) goto loc_82115844;
  // lwz r11,124(r1)
  r11 = guest::LoadU32(uint32_t(r1) + 124);
  // cmpwi cr6,r11,12
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 12, so);
  // bne cr6,0x8211581c
  if (!cr6.eq) goto loc_8211581C;
  // mr r11,r29
  r11 = r29;
  // b 0x8211585c
  goto loc_8211585C;
loc_82115844:
  // cmpwi cr6,r11,124
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 124, so);
  // bne cr6,0x8211581c
  if (!cr6.eq) goto loc_8211581C;
  // lwz r11,124(r1)
  r11 = guest::LoadU32(uint32_t(r1) + 124);
  // cmpwi cr6,r11,21
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 21, so);
  // bne cr6,0x8211581c
  if (!cr6.eq) goto loc_8211581C;
  // mr r11,r30
  r11 = r30;
loc_8211585C:
  // lha r10,60(r25)
  r10 = uint64_t(int64_t(int16_t(guest::LoadU16(schema::CareerSave(uint32_t(r25)).stats_address() + 12))));
  // lha r9,62(r25)
  r9 = uint64_t(int64_t(int16_t(guest::LoadU16(schema::CareerSave(uint32_t(r25)).stats_address() + 14))));
  // cmpw cr6,r10,r9
  cr6 = lifted::Compare<int32_t>(int32_t(r10), int32_t(r9), so);
  // bge cr6,0x821158ac
  if (!cr6.lt) goto loc_821158AC;
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // stb r30,0(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).level_address(), uint8_t(r30));
  // li r11,5
  r11 = uint64_t(int64_t(5));
  // stw r28,4(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).first_kind_address(), uint32_t(r28));
  // sth r30,8(r31)
  guest::StoreU16(schema::CareerPick(uint32_t(r31)).first_value_address(), uint16_t(r30));
  // li r10,68
  r10 = uint64_t(int64_t(68));
  // stb r29,10(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).first_set_address(), uint8_t(r29));
  // stw r28,12(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).second_kind_address(), uint32_t(r28));
  // sth r30,16(r31)
  guest::StoreU16(schema::CareerPick(uint32_t(r31)).second_value_address(), uint16_t(r30));
  // stb r29,18(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).second_set_address(), uint8_t(r29));
  // stw r11,4(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).first_kind_address(), uint32_t(r11));
  // bne cr6,0x821158a0
  if (!cr6.eq) goto loc_821158A0;
  // li r10,65
  r10 = uint64_t(int64_t(65));
loc_821158A0:
  // sth r10,8(r31)
  guest::StoreU16(schema::CareerPick(uint32_t(r31)).first_value_address(), uint16_t(r10));
loc_821158A4:
  // li r3,1
  r3 = uint64_t(int64_t(1));
  // b 0x82115820
  goto loc_82115820;
loc_821158AC:
  // cmpwi cr6,r10,200
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 200, so);
  // bge cr6,0x821158ec
  if (!cr6.lt) goto loc_821158EC;
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // stb r30,0(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).level_address(), uint8_t(r30));
  // li r11,5
  r11 = uint64_t(int64_t(5));
  // stw r28,4(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).first_kind_address(), uint32_t(r28));
  // sth r30,8(r31)
  guest::StoreU16(schema::CareerPick(uint32_t(r31)).first_value_address(), uint16_t(r30));
  // li r10,69
  r10 = uint64_t(int64_t(69));
  // stb r29,10(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).first_set_address(), uint8_t(r29));
  // stw r28,12(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).second_kind_address(), uint32_t(r28));
  // sth r30,16(r31)
  guest::StoreU16(schema::CareerPick(uint32_t(r31)).second_value_address(), uint16_t(r30));
  // stb r29,18(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).second_set_address(), uint8_t(r29));
  // stw r11,4(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).first_kind_address(), uint32_t(r11));
  // bne cr6,0x821158a0
  if (!cr6.eq) goto loc_821158A0;
  // li r10,66
  r10 = uint64_t(int64_t(66));
  // b 0x821158a0
  goto loc_821158A0;
loc_821158EC:
  // cmpwi cr6,r10,300
  cr6 = lifted::Compare<int32_t>(int32_t(r10), 300, so);
  // blt cr6,0x8211592c
  if (cr6.lt) goto loc_8211592C;
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // stb r30,0(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).level_address(), uint8_t(r30));
  // li r11,5
  r11 = uint64_t(int64_t(5));
  // stw r28,4(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).first_kind_address(), uint32_t(r28));
  // sth r30,8(r31)
  guest::StoreU16(schema::CareerPick(uint32_t(r31)).first_value_address(), uint16_t(r30));
  // li r10,70
  r10 = uint64_t(int64_t(70));
  // stb r29,10(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).first_set_address(), uint8_t(r29));
  // stw r28,12(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).second_kind_address(), uint32_t(r28));
  // sth r30,16(r31)
  guest::StoreU16(schema::CareerPick(uint32_t(r31)).second_value_address(), uint16_t(r30));
  // stb r29,18(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).second_set_address(), uint8_t(r29));
  // stw r11,4(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).first_kind_address(), uint32_t(r11));
  // bne cr6,0x821158a0
  if (!cr6.eq) goto loc_821158A0;
  // li r10,67
  r10 = uint64_t(int64_t(67));
  // b 0x821158a0
  goto loc_821158A0;
loc_8211592C:
  // addi r11,r11,4
  r11 = uint64_t(int64_t(int64_t(r11) + 4));
  // stb r30,80(r1)
  guest::StoreU8(uint32_t(r1) + 80, uint8_t(r30));
  // li r10,3
  r10 = uint64_t(int64_t(3));
  // stw r28,84(r1)
  guest::StoreU32(uint32_t(r1) + 84, uint32_t(r28));
  // mr r5,r24
  r5 = r24;
  // sth r30,88(r1)
  guest::StoreU16(uint32_t(r1) + 88, uint16_t(r30));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // stb r29,90(r1)
  guest::StoreU8(uint32_t(r1) + 90, uint8_t(r29));
  // mr r3,r25
  r3 = r25;
  // stb r29,98(r1)
  guest::StoreU8(uint32_t(r1) + 98, uint8_t(r29));
  // sth r11,96(r1)
  guest::StoreU16(uint32_t(r1) + 96, uint16_t(r11));
  // stw r10,92(r1)
  guest::StoreU32(uint32_t(r1) + 92, uint32_t(r10));
  // bl 0x82110ca8
  // (left out: dead in C++)
  r3 = f82110CA8(r1, r3, r4, r5);
  // cmpwi r3,0
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  // beq 0x8211581c
  if (cr0.eq) goto loc_8211581C;
  // stb r30,0(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).level_address(), uint8_t(r30));
  // addi r10,r1,80
  r10 = uint64_t(int64_t(int64_t(r1) + 80));
  // stw r28,4(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).first_kind_address(), uint32_t(r28));
  // mr r9,r31
  r9 = r31;
  // sth r30,8(r31)
  guest::StoreU16(schema::CareerPick(uint32_t(r31)).first_value_address(), uint16_t(r30));
  // li r11,5
  r11 = uint64_t(int64_t(5));
  // stb r29,10(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).first_set_address(), uint8_t(r29));
  // stw r28,12(r31)
  guest::StoreU32(schema::CareerPick(uint32_t(r31)).second_kind_address(), uint32_t(r28));
  // sth r30,16(r31)
  guest::StoreU16(schema::CareerPick(uint32_t(r31)).second_value_address(), uint16_t(r30));
  // stb r29,18(r31)
  guest::StoreU8(schema::CareerPick(uint32_t(r31)).second_set_address(), uint8_t(r29));
  // mtctr r11
  ctr = r11;
loc_82115994:
  // lwz r11,0(r10)
  r11 = guest::LoadU32(uint32_t(r10) + 0);
  // addi r10,r10,4
  r10 = uint64_t(int64_t(int64_t(r10) + 4));
  // stw r11,0(r9)
  guest::StoreU32(schema::CareerPick(uint32_t(r9)).head_address(), uint32_t(r11));
  // addi r9,r9,4
  r9 = uint64_t(int64_t(int64_t(r9) + 4));
  // bdnz 0x82115994
  --ctr;
  if (uint32_t(ctr) != 0) goto loc_82115994;
  // b 0x821158a4
  goto loc_821158A4;
}

// sub_82119EA8 game::UiNode::CopyFields: lifted from generated/ by lift.py.
uint64_t f82119EA8(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5) {
  ITC_NATIVE_RUNNING("sub_82119EA8 (lifted)");
  uint64_t r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r25 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f0 = 0.0, f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr6;
  uint8_t so = 0;
  lifted::Temp temp{};
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e7c
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-144(r1)
  ea = -144 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r9,20553
  r9 = uint64_t(int64_t(1346961408));
  // mr r30,r4
  r30 = r4;
  // ori r8,r9,17152
  r8 = r9 | 17152;
  // lis r9,20562
  r9 = uint64_t(int64_t(1347551232));
  // lis r10,18258
  r10 = uint64_t(int64_t(1196556288));
  // ori r7,r9,19712
  r7 = r9 | 19712;
  // lwz r11,0(r30)
  r11 = schema::UiMovie(uint32_t(r30)).file_0_bits();
  // ori r10,r10,20480
  r10 = r10 | 20480;
  // lis r9,21592
  r9 = uint64_t(int64_t(1415053312));
  // mr r31,r5
  r31 = r5;
  // ori r6,r9,21504
  r6 = r9 | 21504;
  // cmplw cr6,r11,r10
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), uint32_t(r10), so);
  // beq cr6,0x82119f20
  if (cr6.eq) goto loc_82119F20;
  // cmplw cr6,r11,r8
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), uint32_t(r8), so);
  // beq cr6,0x82119f20
  if (cr6.eq) goto loc_82119F20;
  // cmplw cr6,r11,r7
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), uint32_t(r7), so);
  // beq cr6,0x82119f20
  if (cr6.eq) goto loc_82119F20;
  // lis r10,21315
  r10 = uint64_t(int64_t(1396899840));
  // ori r10,r10,17664
  r10 = r10 | 17664;
  // cmplw cr6,r11,r10
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), uint32_t(r10), so);
  // beq cr6,0x82119f20
  if (cr6.eq) goto loc_82119F20;
  // lis r10,21574
  r10 = uint64_t(int64_t(1413873664));
  // ori r10,r10,19712
  r10 = r10 | 19712;
  // cmplw cr6,r11,r10
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), uint32_t(r10), so);
  // beq cr6,0x82119f20
  if (cr6.eq) goto loc_82119F20;
  // cmplw cr6,r11,r6
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), uint32_t(r6), so);
  // bne cr6,0x82119fd8
  if (!cr6.eq) goto loc_82119FD8;
loc_82119F20:
  // addi r5,r31,12
  r5 = uint64_t(int64_t(int64_t(r31) + 12));
  // addi r4,r30,12
  r4 = uint64_t(int64_t(int64_t(r30) + 12));
  // addi r29,r31,20
  r29 = uint64_t(int64_t(int64_t(r31) + 20));
  // addi r28,r30,20
  r28 = uint64_t(int64_t(int64_t(r30) + 20));
  // addi r27,r31,28
  r27 = uint64_t(int64_t(int64_t(r31) + 28));
  // lwz r3,0(r5)
  r3 = schema::UiMovie(uint32_t(r5) - 12).texture_set_bits();
  // addi r26,r30,28
  r26 = uint64_t(int64_t(int64_t(r30) + 28));
  // addi r10,r31,40
  r10 = uint64_t(int64_t(int64_t(r31) + 40));
  // addi r9,r30,40
  r9 = uint64_t(int64_t(int64_t(r30) + 40));
  // addi r25,r31,56
  r25 = uint64_t(int64_t(int64_t(r31) + 56));
  // stw r3,0(r4)
  schema::UiMovie(uint32_t(r4) - 12).set_texture_set_bits(uint32_t(r3));
  // addi r3,r30,56
  r3 = uint64_t(int64_t(int64_t(r30) + 56));
  // lwz r5,4(r5)
  r5 = schema::UiMovie(uint32_t(r5) - 12).live_scene_bits();
  // stw r5,4(r4)
  schema::UiMovie(uint32_t(r4) - 12).set_live_scene_bits(uint32_t(r5));
  // lwz r5,0(r29)
  r5 = schema::UiMovie(uint32_t(r29) - 20).saved_scene_bits();
  // stw r5,0(r28)
  schema::UiMovie(uint32_t(r28) - 20).set_saved_scene_bits(uint32_t(r5));
  // lwz r5,4(r29)
  r5 = schema::UiMovie(uint32_t(r29) - 20).file_scene_bits();
  // stw r5,4(r28)
  schema::UiMovie(uint32_t(r28) - 20).set_file_scene_bits(uint32_t(r5));
  // lwz r5,0(r27)
  r5 = schema::UiMovie(uint32_t(r27) - 28).textures_bits();
  // stw r5,0(r26)
  schema::UiMovie(uint32_t(r26) - 28).set_textures_bits(uint32_t(r5));
  // lwz r5,4(r27)
  r5 = schema::UiMovie(uint32_t(r27) - 28).texture_capacity_bits();
  // stw r5,4(r26)
  schema::UiMovie(uint32_t(r26) - 28).set_texture_capacity_bits(uint32_t(r5));
  // lfs f0,36(r31)
  lifted::ScalarFloatMode();
  temp.u32 = schema::UiMovie(uint32_t(r31)).texture_count_bits();
  f0 = double(temp.f32);
  // stfs f0,36(r30)
  temp.f32 = float(f0);
  schema::UiMovie(uint32_t(r30)).set_texture_count_bits(temp.u32);
  // lwz r5,0(r10)
  r5 = schema::UiMovie(uint32_t(r10) - 40).text_items_bits();
  // stw r5,0(r9)
  schema::UiMovie(uint32_t(r9) - 40).set_text_items_bits(uint32_t(r5));
  // lwz r5,4(r10)
  r5 = schema::UiMovie(uint32_t(r10) - 40).text_item_capacity_bits();
  // stw r5,4(r9)
  schema::UiMovie(uint32_t(r9) - 40).set_text_item_capacity_bits(uint32_t(r5));
  // lwz r5,8(r10)
  r5 = schema::UiMovie(uint32_t(r10) - 40).text_item_count_bits();
  // stw r5,8(r9)
  schema::UiMovie(uint32_t(r9) - 40).set_text_item_count_bits(uint32_t(r5));
  // lwz r10,12(r10)
  r10 = schema::UiMovie(uint32_t(r10) - 40).unknown_52_bits();
  // stw r10,12(r9)
  schema::UiMovie(uint32_t(r9) - 40).set_unknown_52_bits(uint32_t(r10));
  // lwz r10,0(r25)
  r10 = schema::UiMovie(uint32_t(r25) - 56).unknown_56_bits();
  // stw r10,0(r3)
  schema::UiMovie(uint32_t(r3) - 56).set_unknown_56_bits(uint32_t(r10));
  // lwz r10,4(r25)
  r10 = schema::UiMovie(uint32_t(r25) - 56).unknown_60_bits();
  // stw r10,4(r3)
  schema::UiMovie(uint32_t(r3) - 56).set_unknown_60_bits(uint32_t(r10));
  // lwz r10,8(r25)
  r10 = uint32_t(schema::UiMovie(uint32_t(r25) - 56).load_at(64, 4));
  // stw r10,8(r3)
  schema::UiMovie(uint32_t(r3) - 56).store_at(64, 4, uint32_t(r10));
  // lfs f0,68(r31)
  temp.u32 = uint32_t(schema::UiMovie(uint32_t(r31)).load_at(68, 4));
  f0 = double(temp.f32);
  // stfs f0,68(r30)
  temp.f32 = float(f0);
  schema::UiMovie(uint32_t(r30)).store_at(68, 4, temp.u32);
  // lwz r10,72(r31)
  r10 = uint32_t(schema::UiMovie(uint32_t(r31)).load_at(72, 4));
  // stw r10,72(r30)
  schema::UiMovie(uint32_t(r30)).store_at(72, 4, uint32_t(r10));
  // lwz r10,76(r31)
  r10 = uint32_t(schema::UiMovie(uint32_t(r31)).load_at(76, 4));
  // stw r10,76(r30)
  schema::UiMovie(uint32_t(r30)).store_at(76, 4, uint32_t(r10));
  // lwz r10,80(r31)
  r10 = uint32_t(schema::UiMovie(uint32_t(r31)).load_at(80, 4));
  // stw r10,80(r30)
  schema::UiMovie(uint32_t(r30)).store_at(80, 4, uint32_t(r10));
loc_82119FD8:
  // cmplw cr6,r11,r8
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), uint32_t(r8), so);
  // beq cr6,0x8211a0cc
  if (cr6.eq) goto loc_8211A0CC;
  // cmplw cr6,r11,r7
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), uint32_t(r7), so);
  // beq cr6,0x8211a024
  if (cr6.eq) goto loc_8211A024;
  // cmplw cr6,r11,r6
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), uint32_t(r6), so);
  // bne cr6,0x8211a124
  if (!cr6.eq) goto loc_8211A124;
  // lfs f0,100(r31)
  lifted::ScalarFloatMode();
  temp.u32 = uint32_t(schema::UiMovie(uint32_t(r31)).load_at(100, 4));
  f0 = double(temp.f32);
  // stfs f0,100(r30)
  temp.f32 = float(f0);
  schema::UiMovie(uint32_t(r30)).store_at(100, 4, temp.u32);
  // lfs f0,104(r31)
  temp.u32 = uint32_t(schema::UiMovie(uint32_t(r31)).load_at(104, 4));
  f0 = double(temp.f32);
  // stfs f0,104(r30)
  temp.f32 = float(f0);
  schema::UiMovie(uint32_t(r30)).store_at(104, 4, temp.u32);
  // lfs f0,116(r31)
  temp.u32 = uint32_t(schema::UiMovie(uint32_t(r31)).load_at(116, 4));
  f0 = double(temp.f32);
  // stfs f0,116(r30)
  temp.f32 = float(f0);
  schema::UiMovie(uint32_t(r30)).store_at(116, 4, temp.u32);
  // lfs f0,120(r31)
  temp.u32 = uint32_t(schema::UiMovie(uint32_t(r31)).load_at(120, 4));
  f0 = double(temp.f32);
  // stfs f0,120(r30)
  temp.f32 = float(f0);
  schema::UiMovie(uint32_t(r30)).store_at(120, 4, temp.u32);
  // lwz r11,124(r31)
  r11 = uint32_t(schema::UiMovie(uint32_t(r31)).load_at(124, 4));
  // stw r11,124(r30)
  schema::UiMovie(uint32_t(r30)).store_at(124, 4, uint32_t(r11));
  // lwz r11,128(r31)
  r11 = uint32_t(schema::UiMovie(uint32_t(r31)).load_at(128, 4));
  // stw r11,128(r30)
  schema::UiMovie(uint32_t(r30)).store_at(128, 4, uint32_t(r11));
  // b 0x8211a114
  goto loc_8211A114;
loc_8211A024:
  // lwz r11,100(r31)
  r11 = uint32_t(schema::UiMovie(uint32_t(r31)).load_at(100, 4));
  // li r28,0
  r28 = uint64_t(int64_t(0));
  // stw r11,100(r30)
  schema::UiMovie(uint32_t(r30)).store_at(100, 4, uint32_t(r11));
  // lwz r11,104(r31)
  r11 = uint32_t(schema::UiMovie(uint32_t(r31)).load_at(104, 4));
  // stw r11,104(r30)
  schema::UiMovie(uint32_t(r30)).store_at(104, 4, uint32_t(r11));
  // lwz r11,108(r31)
  r11 = uint32_t(schema::UiMovie(uint32_t(r31)).load_at(108, 4));
  // stw r11,108(r30)
  schema::UiMovie(uint32_t(r30)).store_at(108, 4, uint32_t(r11));
  // lwz r11,116(r31)
  r11 = uint32_t(schema::UiMovie(uint32_t(r31)).load_at(116, 4));
  // cmplwi cr6,r11,0
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 0, so);
  // ble cr6,0x8211a124
  if (!cr6.gt) goto loc_8211A124;
loc_8211A04C:
  // mr r4,r28
  r4 = r28;
  // mr r3,r30
  r3 = r30;
  // bl 0x8259d628
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8259D628(LIFTED_ARGS(0x8211A058, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r29,r3
  r29 = r3;
  // mr r4,r28
  r4 = r28;
  // mr r3,r31
  r3 = r31;
  // bl 0x8259d628
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8259D628(LIFTED_ARGS(0x8211A068, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r9,0(r3)
  r9 = guest::LoadU32(schema::UiMovieVertex(uint32_t(r3)).x_address());
  // addi r8,r3,8
  r8 = uint64_t(int64_t(int64_t(r3) + 8));
  // addi r11,r29,8
  r11 = uint64_t(int64_t(int64_t(r29) + 8));
  // addi r7,r3,24
  r7 = uint64_t(int64_t(int64_t(r3) + 24));
  // addi r10,r29,24
  r10 = uint64_t(int64_t(int64_t(r29) + 24));
  // stw r9,0(r29)
  guest::StoreU32(schema::UiMovieVertex(uint32_t(r29)).x_address(), uint32_t(r9));
  // addi r28,r28,1
  r28 = uint64_t(int64_t(int64_t(r28) + 1));
  // lwz r9,4(r3)
  r9 = guest::LoadU32(schema::UiMovieVertex(uint32_t(r3)).y_address());
  // stw r9,4(r29)
  guest::StoreU32(schema::UiMovieVertex(uint32_t(r29)).y_address(), uint32_t(r9));
  // lwz r9,0(r8)
  r9 = guest::LoadU32(schema::UiMovieVertex(uint32_t(r8) - 8).red_address());
  // stw r9,0(r11)
  guest::StoreU32(schema::UiMovieVertex(uint32_t(r11) - 8).red_address(), uint32_t(r9));
  // lwz r9,4(r8)
  r9 = guest::LoadU32(schema::UiMovieVertex(uint32_t(r8) - 8).green_address());
  // stw r9,4(r11)
  guest::StoreU32(schema::UiMovieVertex(uint32_t(r11) - 8).green_address(), uint32_t(r9));
  // lwz r9,8(r8)
  r9 = guest::LoadU32(schema::UiMovieVertex(uint32_t(r8) - 8).blue_address());
  // stw r9,8(r11)
  guest::StoreU32(schema::UiMovieVertex(uint32_t(r11) - 8).blue_address(), uint32_t(r9));
  // lfs f0,20(r3)
  lifted::ScalarFloatMode();
  temp.u32 = guest::LoadU32(schema::UiMovieVertex(uint32_t(r3)).alpha_address());
  f0 = double(temp.f32);
  // stfs f0,20(r29)
  temp.f32 = float(f0);
  guest::StoreU32(schema::UiMovieVertex(uint32_t(r29)).alpha_address(), temp.u32);
  // lwz r11,0(r7)
  r11 = guest::LoadU32(schema::UiMovieVertex(uint32_t(r7) - 24).unknown_24_address());
  // stw r11,0(r10)
  guest::StoreU32(schema::UiMovieVertex(uint32_t(r10) - 24).unknown_24_address(), uint32_t(r11));
  // lwz r11,4(r7)
  r11 = guest::LoadU32(schema::UiMovieVertex(uint32_t(r7) - 24).unknown_28_address());
  // stw r11,4(r10)
  guest::StoreU32(schema::UiMovieVertex(uint32_t(r10) - 24).unknown_28_address(), uint32_t(r11));
  // lwz r11,116(r31)
  r11 = uint32_t(schema::UiMovie(uint32_t(r31)).load_at(116, 4));
  // cmplw cr6,r28,r11
  cr6 = lifted::Compare<uint32_t>(uint32_t(r28), uint32_t(r11), so);
  // blt cr6,0x8211a04c
  if (cr6.lt) goto loc_8211A04C;
  // b 0x8211a124
  goto loc_8211A124;
loc_8211A0CC:
  // lfs f0,100(r31)
  lifted::ScalarFloatMode();
  temp.u32 = uint32_t(schema::UiMovie(uint32_t(r31)).load_at(100, 4));
  f0 = double(temp.f32);
  // addi r11,r31,116
  r11 = uint64_t(int64_t(int64_t(r31) + 116));
  // stfs f0,100(r30)
  temp.f32 = float(f0);
  schema::UiMovie(uint32_t(r30)).store_at(100, 4, temp.u32);
  // addi r10,r30,116
  r10 = uint64_t(int64_t(int64_t(r30) + 116));
  // lfs f0,104(r31)
  temp.u32 = uint32_t(schema::UiMovie(uint32_t(r31)).load_at(104, 4));
  f0 = double(temp.f32);
  // stfs f0,104(r30)
  temp.f32 = float(f0);
  schema::UiMovie(uint32_t(r30)).store_at(104, 4, temp.u32);
  // lwz r9,108(r31)
  r9 = uint32_t(schema::UiMovie(uint32_t(r31)).load_at(108, 4));
  // stw r9,108(r30)
  schema::UiMovie(uint32_t(r30)).store_at(108, 4, uint32_t(r9));
  // lwz r9,112(r31)
  r9 = uint32_t(schema::UiMovie(uint32_t(r31)).load_at(112, 4));
  // stw r9,112(r30)
  schema::UiMovie(uint32_t(r30)).store_at(112, 4, uint32_t(r9));
  // lwz r9,0(r11)
  r9 = uint32_t(schema::UiMovie(uint32_t(r11) - 116).load_at(116, 4));
  // stw r9,0(r10)
  schema::UiMovie(uint32_t(r10) - 116).store_at(116, 4, uint32_t(r9));
  // lwz r9,4(r11)
  r9 = uint32_t(schema::UiMovie(uint32_t(r11) - 116).load_at(120, 4));
  // stw r9,4(r10)
  schema::UiMovie(uint32_t(r10) - 116).store_at(120, 4, uint32_t(r9));
  // lwz r9,8(r11)
  r9 = uint32_t(schema::UiMovie(uint32_t(r11) - 116).load_at(124, 4));
  // stw r9,8(r10)
  schema::UiMovie(uint32_t(r10) - 116).store_at(124, 4, uint32_t(r9));
  // lwz r11,12(r11)
  r11 = uint32_t(schema::UiMovie(uint32_t(r11) - 116).load_at(128, 4));
  // stw r11,12(r10)
  schema::UiMovie(uint32_t(r10) - 116).store_at(128, 4, uint32_t(r11));
loc_8211A114:
  // lwz r11,132(r31)
  r11 = uint32_t(schema::UiMovie(uint32_t(r31)).load_at(132, 4));
  // stw r11,132(r30)
  schema::UiMovie(uint32_t(r30)).store_at(132, 4, uint32_t(r11));
  // lwz r11,136(r31)
  r11 = uint32_t(schema::UiMovie(uint32_t(r31)).load_at(136, 4));
  // stw r11,136(r30)
  schema::UiMovie(uint32_t(r30)).store_at(136, 4, uint32_t(r11));
loc_8211A124:
  // addi r1,r1,144
  r1 = uint64_t(int64_t(int64_t(r1) + 144));
  // b 0x825a6ecc
  // (left out: dead in C++)
  return r3;
}

// sub_8211A130 game::UiMovie::ResetNodeFields: lifted from generated/ by lift.py.
uint64_t f8211A130(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4, uint64_t r5) {
  ITC_NATIVE_RUNNING("sub_8211A130 (lifted)");
  uint64_t r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r12 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0;
  double f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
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
  // mr r31,r3
  r31 = r3;
  // mr r29,r4
  r29 = r4;
  // mr r30,r5
  r30 = r5;
  // cmpwi cr6,r29,-1
  cr6 = lifted::Compare<int32_t>(int32_t(r29), -1, so);
  // lwz r3,24(r31)
  r3 = schema::UiMovie(uint32_t(r31)).file_scene_bits();
  // beq cr6,0x8211a18c
  if (cr6.eq) goto loc_8211A18C;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8211A158, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r30
  r4 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8211A160, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r29
  r4 = r29;
  // mr r28,r3
  r28 = r3;
  // lwz r3,16(r31)
  r3 = schema::UiMovie(uint32_t(r31)).live_scene_bits();
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8211A170, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r30
  r4 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8211A178, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r29
  r4 = r29;
  // mr r29,r3
  r29 = r3;
  // lwz r3,20(r31)
  r3 = schema::UiMovie(uint32_t(r31)).saved_scene_bits();
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8211A188, r31)); r3 = o.r3; f1 = o.f1; }
  // b 0x8211a1ac
  goto loc_8211A1AC;
loc_8211A18C:
  // mr r4,r30
  r4 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8211A194, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r4,r30
  r4 = r30;
  // mr r28,r3
  r28 = r3;
  // lwz r3,16(r31)
  r3 = schema::UiMovie(uint32_t(r31)).live_scene_bits();
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8211A1A4, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r29,r3
  r29 = r3;
  // lwz r3,20(r31)
  r3 = schema::UiMovie(uint32_t(r31)).saved_scene_bits();
loc_8211A1AC:
  // mr r4,r30
  r4 = r30;
  // bl 0x8259d658
  // (left out: dead in C++)
  { const lifted::Result o = game::UiMovie::Child(LIFTED_ARGS(0x8211A1B4, r31)); r3 = o.r3; f1 = o.f1; }
  // mr r30,r3
  r30 = r3;
  // mr r5,r28
  r5 = r28;
  // mr r4,r29
  r4 = r29;
  // mr r3,r31
  r3 = r31;
  // bl 0x82119ea8
  // (left out: dead in C++)
  r3 = game::UiNode::CopyFields(r1, r13, r3, r4, r5);
  // mr r5,r28
  r5 = r28;
  // mr r4,r30
  r4 = r30;
  // mr r3,r31
  r3 = r31;
  // bl 0x82119ea8
  // (left out: dead in C++)
  r3 = game::UiNode::CopyFields(r1, r13, r3, r4, r5);
  // addi r1,r1,128
  r1 = uint64_t(int64_t(int64_t(r1) + 128));
  // b 0x825a6ed8
  // (left out: dead in C++)
  return r3;
}

// sub_8214BA60: lifted from generated/ by lift.py.
lifted::Result f8214BA60(uint64_t r1, uint64_t r13, uint64_t r5, uint64_t r6, uint64_t r7, uint64_t r8, uint64_t r9, double f1) {
  ITC_NATIVE_RUNNING("sub_8214BA60 (lifted)");
  uint64_t r3 = 0, r4 = 0, r10 = 0, r11 = 0, r12 = 0, r30 = 0, r31 = 0;
  double f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0;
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
  // stwu r1,-192(r1)
  ea = -192 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r10,-32148
  r10 = uint64_t(int64_t(-2106851328));
  // li r11,1
  r11 = uint64_t(int64_t(1));
  // li r3,3
  r3 = uint64_t(int64_t(3));
  // stw r11,28180(r10)
  guest::StoreU32(uint32_t(r10) + 28180, uint32_t(r11));
  // lis r11,-32148
  r11 = uint64_t(int64_t(-2106851328));
  // addi r31,r11,30752
  r31 = uint64_t(int64_t(int64_t(r11) + 30752));
  // lwz r11,80(r31)
  r11 = guest::LoadU32(uint32_t(r31) + 80);
  // rlwinm r11,r11,0,28,26
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 0) & 0xFFFFFFFFFFFFFFEF;
  // stw r11,80(r31)
  guest::StoreU32(uint32_t(r31) + 80, uint32_t(r11));
  // bl 0x8214b330
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e8214B330(LIFTED_ARGS(0x8214BA9C, r31)); r3 = o.r3; f1 = o.f1; }
  // lis r30,-32148
  r30 = uint64_t(int64_t(-2106851328));
  // addi r4,r1,80
  r4 = uint64_t(int64_t(int64_t(r1) + 80));
  // lwz r3,29432(r30)
  r3 = guest::LoadU32(uint32_t(r30) + 29432);
  // bl 0x825767d0
  // (left out: dead in C++)
  { const lifted::Result o = f825767D0(r1, r13, r3, r4, r5, r6, r7, r8, r9, r10, f1); r3 = o.r3; f1 = o.f1; }
  // addi r4,r1,100
  r4 = uint64_t(int64_t(int64_t(r1) + 100));
  // mr r3,r31
  r3 = r31;
  // bl 0x8214e818
  // (left out: dead in C++)
  r3 = f8214E818(r3, r4);
  // cmpwi r3,0
  cr0 = lifted::Compare<int32_t>(int32_t(r3), 0, so);
  // beq 0x8214bae0
  if (cr0.eq) goto loc_8214BAE0;
  // addi r4,r1,100
  r4 = uint64_t(int64_t(int64_t(r1) + 100));
  // li r5,60
  r5 = uint64_t(int64_t(60));
  // addi r3,r31,8
  r3 = uint64_t(int64_t(int64_t(r31) + 8));
  // bl 0x825a7410
  // (left out: dead in C++)
  { const lifted::Result o = game::memcpy_825A7410(LIFTED_ARGS(0x8214BAD0, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,29432(r30)
  r11 = guest::LoadU32(uint32_t(r30) + 29432);
  // lwz r3,160(r1)
  r3 = guest::LoadU32(uint32_t(r1) + 160);
  // stw r11,84(r31)
  guest::StoreU32(uint32_t(r31) + 84, uint32_t(r11));
  // bl 0x82148fd8
  // (left out: dead in C++)
  { const lifted::Result o = lifted::entry::e82148FD8(LIFTED_ARGS(0x8214BAE0, r31)); r3 = o.r3; f1 = o.f1; }
loc_8214BAE0:
  // addi r1,r1,192
  r1 = uint64_t(int64_t(int64_t(r1) + 192));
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

// sub_8214E818: lifted from generated/ by lift.py.
uint64_t f8214E818(uint64_t r3, uint64_t r4) {
  ITC_NATIVE_RUNNING("sub_8214E818 (lifted)");
  uint64_t r8 = 0, r9 = 0, r10 = 0, r11 = 0;
  lifted::Cr cr0, cr6;
  uint8_t so = 0;
  // addi r11,r3,8
  r11 = uint64_t(int64_t(int64_t(r3) + 8));
  // addi r9,r4,8
  r9 = uint64_t(int64_t(int64_t(r4) + 8));
loc_8214E820:
  // lbz r10,0(r4)
  r10 = guest::LoadU8(schema::NetId(uint32_t(r4)).id_address());
  // lbz r8,0(r11)
  r8 = guest::LoadU8(schema::NetIdRecord(uint32_t(r11) - 8).id_address());
  // subf. r10,r8,r10
  r10 = r10 - r8;
  cr0 = lifted::Compare<int32_t>(int32_t(r10), 0, so);
  // bne 0x8214e840
  if (!cr0.eq) goto loc_8214E840;
  // addi r4,r4,1
  r4 = uint64_t(int64_t(int64_t(r4) + 1));
  // addi r11,r11,1
  r11 = uint64_t(int64_t(int64_t(r11) + 1));
  // cmpw cr6,r4,r9
  cr6 = lifted::Compare<int32_t>(int32_t(r4), int32_t(r9), so);
  // bne cr6,0x8214e820
  if (!cr6.eq) goto loc_8214E820;
loc_8214E840:
  // cntlzw r11,r10
  r11 = uint32_t(r10) == 0 ? 32 : __builtin_clz(uint32_t(r10));
  // rlwinm r11,r11,27,31,31
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 27) & 0x1;
  // xori r3,r11,1
  r3 = r11 ^ 1;
  // blr
  return r3;
}

// sub_821653E8: lifted from generated/ by lift.py.
uint64_t f821653E8(uint64_t r1, uint64_t r13, uint64_t r3, uint64_t r4) {
  ITC_NATIVE_RUNNING("sub_821653E8 (lifted)");
  uint64_t r5 = 0, r6 = 0, r7 = 0, r8 = 0, r9 = 0, r10 = 0, r11 = 0, r12 = 0, r24 = 0, r25 = 0, r26 = 0, r27 = 0, r28 = 0, r29 = 0, r30 = 0, r31 = 0, ctr = 0;
  double f1 = 0.0, f2 = 0.0, f3 = 0.0, f4 = 0.0, f5 = 0.0, f6 = 0.0, f7 = 0.0, f8 = 0.0, f9 = 0.0, f10 = 0.0, f11 = 0.0, f12 = 0.0, f13 = 0.0;
  lifted::Cr cr0, cr6;
  uint8_t so = 0;
  uint32_t ea{};
  // mflr r12
  r12 = 0;
  // bl 0x825a6e78
  // (left out: dead in C++)
  // (left out: dead in C++)
  // stwu r1,-160(r1)
  ea = -160 + uint32_t(r1);
  guest::StoreU32(ea, uint32_t(r1));
  r1 = (r1 & 0xFFFFFFFF00000000ull) | uint32_t(uint32_t(ea));
  // lis r26,-32148
  r26 = uint64_t(int64_t(-2106851328));
  // lis r11,10
  r11 = uint64_t(int64_t(655360));
  // mr r25,r3
  r25 = r3;
  // ori r10,r11,15088
  r10 = r11 | 15088;
  // mr r30,r4
  r30 = r4;
  // lwz r11,23340(r26)
  r11 = guest::LoadU32(uint32_t(r26) + 23340);
  // li r24,0
  r24 = uint64_t(int64_t(0));
  // lwzx r11,r11,r10
  r11 = guest::LoadU32(uint32_t(r11) + uint32_t(r10));
  // cmpwi cr6,r11,1
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 1, so);
  // bne cr6,0x821654a8
  if (!cr6.eq) goto loc_821654A8;
  // lwz r11,2184(r30)
  r11 = guest::LoadU32(schema::RaceProgress(uint32_t(r30)).results_count_address());
  // mr r27,r24
  r27 = r24;
  // cmpwi cr6,r11,0
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // ble cr6,0x821654a8
  if (!cr6.gt) goto loc_821654A8;
  // addi r31,r30,2972
  r31 = uint64_t(int64_t(int64_t(r30) + 2972));
  // addi r28,r30,48
  r28 = uint64_t(int64_t(int64_t(r30) + 48));
loc_82165434:
  // lwz r11,0(r28)
  r11 = guest::LoadU32(schema::RaceProgress(uint32_t(r28) - 48).slot0_entry_address());
  // lwz r3,20(r11)
  r3 = guest::LoadU32(uint32_t(r11) + 20);
  // bl 0x820c0468
  // (left out: dead in C++)
  { const lifted::Result o = game::Vehicle::Get(LIFTED_ARGS(0x82165440, r31)); r3 = o.r3; f1 = o.f1; }
  // lwz r11,6148(r3)
  r11 = guest::LoadU32(schema::Vehicle(uint32_t(r3)).car_flags_address());
  // rlwinm. r11,r11,31,31,31
  r11 = __builtin_rotateleft64(uint32_t(r11) | (r11 << 32), 31) & 0x1;
  cr0 = lifted::Compare<int32_t>(int32_t(r11), 0, so);
  // beq 0x82165490
  if (cr0.eq) goto loc_82165490;
  // lwz r11,-784(r31)
  r11 = guest::LoadU32(schema::RaceProgress(uint32_t(r31) - 2972).e0_record_index_address());
  // mulli r10,r11,3936
  r10 = uint64_t(int64_t(static_cast<int64_t>(r11 * static_cast<uint64_t>(3936))));
  // lwz r11,23340(r26)
  r11 = guest::LoadU32(uint32_t(r26) + 23340);
  // add r29,r10,r11
  r29 = r10 + r11;
  // lwz r3,3960(r29)
  r3 = guest::LoadU32(uint32_t(r29) + 3960);
  // cmpwi cr6,r3,-1
  cr6 = lifted::Compare<int32_t>(int32_t(r3), -1, so);
  // beq cr6,0x82165490
  if (cr6.eq) goto loc_82165490;
  // bl 0x82117178
  // (left out: dead in C++)
  { const lifted::Result o = game::DataTables::Item(LIFTED_ARGS(0x8216546C, r31)); r3 = o.r3; f1 = o.f1; }
  // lhz r11,88(r3)
  r11 = guest::LoadU16(schema::OpponentItem(uint32_t(r3)).race_kind_address());
  // cmplwi cr6,r11,1
  cr6 = lifted::Compare<uint32_t>(uint32_t(r11), 1, so);
  // bne cr6,0x82165490
  if (!cr6.eq) goto loc_82165490;
  // lwz r11,0(r31)
  r11 = guest::LoadU32(schema::RaceProgress(uint32_t(r31) - 2972).e0_sp_address());
  // li r10,12000
  r10 = uint64_t(int64_t(12000));
  // mulli r11,r11,100
  r11 = uint64_t(int64_t(static_cast<int64_t>(r11 * static_cast<uint64_t>(100))));
  // divw r11,r11,r10
  r11 = uint32_t((int32_t(r10) && !(int32_t(r11) == INT32_MIN && int32_t(r10) == -1)) ? int32_t(r11) / int32_t(r10) : 0);
  // cmpwi cr6,r11,50
  cr6 = lifted::Compare<int32_t>(int32_t(r11), 50, so);
  // ble cr6,0x821654bc
  if (!cr6.gt) goto loc_821654BC;
loc_82165490:
  // lwz r11,2184(r30)
  r11 = guest::LoadU32(schema::RaceProgress(uint32_t(r30)).results_count_address());
  // addi r27,r27,1
  r27 = uint64_t(int64_t(int64_t(r27) + 1));
  // addi r28,r28,536
  r28 = uint64_t(int64_t(int64_t(r28) + 536));
  // addi r31,r31,972
  r31 = uint64_t(int64_t(int64_t(r31) + 972));
  // cmpw cr6,r27,r11
  cr6 = lifted::Compare<int32_t>(int32_t(r27), int32_t(r11), so);
  // blt cr6,0x82165434
  if (cr6.lt) goto loc_82165434;
loc_821654A8:
  // stw r24,0(r25)
  guest::StoreU32(schema::RaceCheckResult(uint32_t(r25)).end_address(), uint32_t(r24));
  // stw r24,4(r25)
  guest::StoreU32(schema::RaceCheckResult(uint32_t(r25)).reason_address(), uint32_t(r24));
loc_821654B0:
  // mr r3,r25
  r3 = r25;
  // addi r1,r1,160
  r1 = uint64_t(int64_t(int64_t(r1) + 160));
  // b 0x825a6ec8
  // (left out: dead in C++)
  return r3;
loc_821654BC:
  // mr r11,r30
  r11 = r30;
  // li r9,-1
  r9 = uint64_t(int64_t(-1));
  // li r10,10
  r10 = uint64_t(int64_t(10));
  // mtctr r10
  ctr = r10;
loc_821654CC:
  // stw r9,0(r11)
  guest::StoreU32(schema::RaceProgress(uint32_t(r11)).racer_record_0_address(), uint32_t(r9));
  // addi r11,r11,4
  r11 = uint64_t(int64_t(int64_t(r11) + 4));
  // bdnz 0x821654cc
  --ctr;
  if (uint32_t(ctr) != 0) goto loc_821654CC;
  // lwz r11,3960(r29)
  r11 = guest::LoadU32(uint32_t(r29) + 3960);
  // li r10,9
  r10 = uint64_t(int64_t(9));
  // li r9,4
  r9 = uint64_t(int64_t(4));
  // stw r11,0(r30)
  guest::StoreU32(schema::RaceProgress(uint32_t(r30)).racer_record_0_address(), uint32_t(r11));
  // stw r10,0(r25)
  guest::StoreU32(schema::RaceCheckResult(uint32_t(r25)).end_address(), uint32_t(r10));
  // stw r9,4(r25)
  guest::StoreU32(schema::RaceCheckResult(uint32_t(r25)).reason_address(), uint32_t(r9));
  // b 0x821654b0
  goto loc_821654B0;
}

lifted::Result e82091398(const lifted::Args& a) {
  return f82091398(a.r1, a.r13, a.r[0], a.r[1], a.r[2], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e82091BF8(const lifted::Args& a) {
  return {f82091BF8(a.r[0], a.r[1]), a.f[0]};
}

lifted::Result e82091F58(const lifted::Args& a) {
  return {f82091F58(a.r1, a.r13, a.r[0], a.r[1], a.r[2]), a.f[0]};
}

lifted::Result e82099F50(const lifted::Args& a) {
  return {f82099F50(a.r1, a.r13, a.r[0], a.r[1], a.r[2]), a.f[0]};
}

lifted::Result e8209E4F0(const lifted::Args& a) {
  f8209E4F0();
  return {a.r[0], a.f[0]};
}

lifted::Result e8209E540(const lifted::Args& a) {
  return f8209E540(a.r1, a.r13, a.r[1], a.r[2], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7]);
}

lifted::Result e8209E610(const lifted::Args& a) {
  return f8209E610(a.r1, a.r13, a.r[1], a.r[2], a.r[3], a.r[4], a.r[5], a.r[6], a.f[0]);
}

lifted::Result e8209E698(const lifted::Args& a) {
  return {f8209E698(a.r1, a.r13), a.f[0]};
}

lifted::Result e8209E730(const lifted::Args& a) {
  return f8209E730(a.r1, a.r13, a.r[2], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7]);
}

lifted::Result e8209E790(const lifted::Args& a) {
  return f8209E790(a.r1, a.r13, a.r[1], a.r[2], a.r[3], a.r[4], a.r[5], a.r[6], a.f[0]);
}

lifted::Result e8209E860(const lifted::Args& a) {
  return f8209E860(a.r1, a.r13, a.r[2], a.r[3], a.f[0]);
}

lifted::Result e8209E9A8(const lifted::Args& a) {
  return f8209E9A8(a.r1, a.r13, a.r[0], a.r[2], a.r[3], a.r[4], a.r[5], a.r[6], a.f[0]);
}

lifted::Result e8209ECC8(const lifted::Args& a) {
  return f8209ECC8(a.r1, a.r13, a.r[2], a.r[3], a.r[4], a.r[5], a.r[6], a.f[0]);
}

lifted::Result e820A6E60(const lifted::Args& a) {
  return f820A6E60(a.r1, a.r13, a.r[0], a.r[1], a.r[2], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e820CC480(const lifted::Args& a) {
  return {f820CC480(a.r[0]), a.f[0]};
}

lifted::Result e820CC6A0(const lifted::Args& a) {
  return {f820CC6A0(a.r[0], a.r[1], a.r[2]), a.f[0]};
}

lifted::Result e820CC778(const lifted::Args& a) {
  return {f820CC778(a.r1, a.r[0], a.r[1]), a.f[0]};
}

lifted::Result e820F2CA8(const lifted::Args& a) {
  return {f820F2CA8(a.r1, a.r13, a.r[0]), a.f[0]};
}

lifted::Result e821059D0(const lifted::Args& a) {
  return {f821059D0(a.r1, a.r13, a.r[0], a.r[1], a.r[2], a.r[3]), a.f[0]};
}

lifted::Result e82106BB0(const lifted::Args& a) {
  return f82106BB0(a.r1, a.r13, a.r[0], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e821075E0(const lifted::Args& a) {
  return {f821075E0(a.r1, a.r13, a.r[0]), a.f[0]};
}

lifted::Result e82107670(const lifted::Args& a) {
  return {f82107670(a.r1, a.r13, a.r[0]), a.f[0]};
}

lifted::Result e821076F8(const lifted::Args& a) {
  return f821076F8(a.r1, a.r13, a.r[0], a.r[3], a.r[4], a.r[5], a.r[6], a.f[0]);
}

lifted::Result e82107758(const lifted::Args& a) {
  return f82107758(a.r1, a.r13, a.r[0], a.r[1], a.r[3], a.r[4], a.r[5], a.r[6], a.r[7], a.f[0]);
}

lifted::Result e821097F0(const lifted::Args& a) {
  return {f821097F0(a.r1, a.r13, a.r[0]), a.f[0]};
}

lifted::Result e82109D80(const lifted::Args& a) {
  return f82109D80(a.r1, a.r13, a.r[0], a.r[1]);
}

lifted::Result e821105A8(const lifted::Args& a) {
  return {a.r[0], f821105A8(a.r1, a.r[0])};
}

lifted::Result e82110610(const lifted::Args& a) {
  return {a.r[0], f82110610(a.r1, a.r[0])};
}

lifted::Result e82110678(const lifted::Args& a) {
  return {a.r[0], f82110678(a.r1, a.r[0])};
}

lifted::Result e821106D0(const lifted::Args& a) {
  return {a.r[0], f821106D0(a.r1, a.r[0])};
}

lifted::Result e82110750(const lifted::Args& a) {
  return {f82110750(a.r[0], a.r[1]), a.f[0]};
}

lifted::Result e82110798(const lifted::Args& a) {
  return {f82110798(a.r1, a.r[0], a.r[1]), a.f[0]};
}

lifted::Result e82110928(const lifted::Args& a) {
  return {a.r[0], f82110928(a.r1, a.r[0])};
}

lifted::Result e82110970(const lifted::Args& a) {
  return {a.r[0], f82110970(a.r1, a.r[0])};
}

lifted::Result e82110B40(const lifted::Args& a) {
  return {f82110B40(a.r1, a.r13, a.r[0]), a.f[0]};
}

lifted::Result e82110BE8(const lifted::Args& a) {
  return {f82110BE8(a.r1, a.r13, a.r[0], a.r[1]), a.f[0]};
}

lifted::Result e82110CA8(const lifted::Args& a) {
  return {f82110CA8(a.r1, a.r[0], a.r[1], a.r[2]), a.f[0]};
}

lifted::Result e82111140(const lifted::Args& a) {
  return f82111140(a.r1, a.r[0], a.r[1], a.r[2]);
}

lifted::Result e821115C8(const lifted::Args& a) {
  return {f821115C8(a.r1, a.r[0], a.r[1], a.r[2]), a.f[0]};
}

lifted::Result e82112260(const lifted::Args& a) {
  return f82112260(a.r1, a.r13, a.r[0], a.r[1], a.r[2], a.f[0]);
}

lifted::Result e82115550(const lifted::Args& a) {
  return {f82115550(a.r1, a.r13, a.r[0], a.r[1]), a.f[0]};
}

lifted::Result e82115708(const lifted::Args& a) {
  return {f82115708(a.r1, a.r13, a.r[0], a.r[1], a.r[2]), a.f[0]};
}

lifted::Result e82119EA8(const lifted::Args& a) {
  return {f82119EA8(a.r1, a.r13, a.r[0], a.r[1], a.r[2]), a.f[0]};
}

lifted::Result e8211A130(const lifted::Args& a) {
  return {f8211A130(a.r1, a.r13, a.r[0], a.r[1], a.r[2]), a.f[0]};
}

lifted::Result e8214BA60(const lifted::Args& a) {
  return f8214BA60(a.r1, a.r13, a.r[2], a.r[3], a.r[4], a.r[5], a.r[6], a.f[0]);
}

lifted::Result e8214E818(const lifted::Args& a) {
  return {f8214E818(a.r[0], a.r[1]), a.f[0]};
}

lifted::Result e821653E8(const lifted::Args& a) {
  return {f821653E8(a.r1, a.r13, a.r[0], a.r[1]), a.f[0]};
}

namespace {

const Registration kEntries[] = {
    {0x82091398, e82091398},
    {0x82091BF8, e82091BF8},
    {0x82091F58, e82091F58},
    {0x82099F50, e82099F50},
    {0x8209E4F0, e8209E4F0},
    {0x8209E540, e8209E540},
    {0x8209E610, e8209E610},
    {0x8209E698, e8209E698},
    {0x8209E730, e8209E730},
    {0x8209E790, e8209E790},
    {0x8209E860, e8209E860},
    {0x8209E9A8, e8209E9A8},
    {0x8209ECC8, e8209ECC8},
    {0x820A6E60, e820A6E60},
    {0x820CC480, e820CC480},
    {0x820CC6A0, e820CC6A0},
    {0x820CC778, e820CC778},
    {0x820F2CA8, e820F2CA8},
    {0x821059D0, e821059D0},
    {0x82106BB0, e82106BB0},
    {0x821075E0, e821075E0},
    {0x82107670, e82107670},
    {0x821076F8, e821076F8},
    {0x82107758, e82107758},
    {0x821097F0, e821097F0},
    {0x82109D80, e82109D80},
    {0x821105A8, e821105A8},
    {0x82110610, e82110610},
    {0x82110678, e82110678},
    {0x821106D0, e821106D0},
    {0x82110750, e82110750},
    {0x82110798, e82110798},
    {0x82110928, e82110928},
    {0x82110970, e82110970},
    {0x82110B40, e82110B40},
    {0x82110BE8, e82110BE8},
    {0x82110CA8, e82110CA8},
    {0x82111140, e82111140},
    {0x821115C8, e821115C8},
    {0x82112260, e82112260},
    {0x82115550, e82115550},
    {0x82115708, e82115708},
    {0x82119EA8, e82119EA8},
    {0x8211A130, e8211A130},
    {0x8214BA60, e8214BA60},
    {0x8214E818, e8214E818},
    {0x821653E8, e821653E8},
};

const bool kRegistered =
    (Register(kEntries, std::size(kEntries), &ITC_FLAG(native_lifted_036)), true);

}  // namespace

}  // namespace lifted
